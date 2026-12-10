#!/usr/bin/env python3
# Copyright 2026 The Lynx Authors. All rights reserved.
# Licensed under the Apache License Version 2.0 that can be found in the
# LICENSE file in the root directory of this source tree.
"""Install and link the release XCFramework in an independent iOS consumer.

Run from the repository root or the iOS demo directory. Verify an explicit
binary Podspec before publication, or install a version through a Specs index
after publication. No checkout source files are used.
Build logs and a machine-readable report remain in --output-dir (or a new
temporary directory). This checks packaging and linking, not device rendering.
"""

import argparse
from functools import partial
from http.server import SimpleHTTPRequestHandler, ThreadingHTTPServer
import json
import os
from pathlib import Path
import plistlib
import re
import subprocess
import sys
import tempfile
from threading import Thread
from urllib.parse import quote, urlsplit

from release_utils import check_deployment_targets


ROOT = Path(__file__).resolve().parents[2]
DEFAULT_GEMFILE = ROOT / "demos/darwin/ios/TextlayoutDemo/Gemfile"
DEFAULT_SPECS_URL = "https://github.com/lynx-family/Specs.git"
PROJECT_SCRIPT = """\
require 'xcodeproj'
project = Xcodeproj::Project.new('BinaryConsumer.xcodeproj')
target = project.new_target(:application, 'BinaryConsumer', :ios, ARGV.fetch(0))
source = project.main_group.new_file('main.mm')
target.source_build_phase.add_file_reference(source)
target.build_configurations.each do |config|
  config.build_settings['PRODUCT_BUNDLE_IDENTIFIER'] = 'dev.textra.binary-consumer'
  config.build_settings['GENERATE_INFOPLIST_FILE'] = 'YES'
  config.build_settings['CLANG_CXX_LANGUAGE_STANDARD'] = 'c++17'
  config.build_settings['CLANG_ENABLE_MODULES'] = 'YES'
  config.build_settings['CODE_SIGNING_ALLOWED'] = 'NO'
  config.build_settings['TARGETED_DEVICE_FAMILY'] = '1,2'
end
project.save
scheme = Xcodeproj::XCScheme.new
scheme.add_build_target(target)
scheme.save_as(project.path, 'BinaryConsumer', true)
"""

CONSUMER_SOURCE = """\
#import <Foundation/Foundation.h>
#include <textra/textra.h>
#include <string.h>

int main() {
  @autoreleasepool {
    textra_font_manager_options_t manager = {};
    manager.struct_size = sizeof(manager);
    textra_text_layout_options_t options = {};
    options.struct_size = sizeof(options);
    options.backend = TEXTRA_RENDERING_BACKEND_IOS;
    options.default_font_manager = &manager;
    textra_text_layout_t* layout = nullptr;
    textra_paragraph_t* paragraph = nullptr;
    textra_style_t* style = nullptr;
    textra_text_context_t* context = nullptr;
    textra_layout_region_t* region = nullptr;
    textra_paragraph_options_t paragraph_options = {};
    paragraph_options.struct_size = sizeof(paragraph_options);
    textra_layout_region_options_t region_options = {};
    region_options.struct_size = sizeof(region_options);
    region_options.width = 320;
    region_options.height = 160;
    region_options.width_mode = TEXTRA_LAYOUT_MODE_DEFINITE;
    region_options.height_mode = TEXTRA_LAYOUT_MODE_DEFINITE;
    const char text[] = "LynxTextra binary $👨‍🦰🥰😈 👩‍🦱🧶🐻";
    textra_layout_flow_t flow;
    textra_layout_region_metrics_t metrics = {};
    metrics.struct_size = sizeof(metrics);
    const bool failed =
        textra_text_layout_create(&options, &layout) ||
        textra_paragraph_create(&paragraph_options, &paragraph) ||
        textra_style_create(&style) || textra_style_set_text_size(style, 14) ||
        textra_paragraph_add_text_run(paragraph, style, text, static_cast<uint32_t>(strlen(text))) ||
        textra_text_context_create(&context) ||
        textra_layout_region_create(&region_options, &region) ||
        textra_text_layout_layout(layout, paragraph, region, context, &flow) ||
        textra_layout_region_get_metrics(region, &metrics) ||
        metrics.line_count == 0;
    textra_layout_region_destroy(region);
    textra_text_context_destroy(context);
    textra_style_destroy(style);
    textra_paragraph_destroy(paragraph);
    textra_text_layout_destroy(layout);
    return failed;
  }
}
"""

SPECS_RESOLUTION_SCRIPT = """\
require 'cocoapods'
require 'json'
sources = Pod::Config.instance.sources_manager.all.select do |candidate|
  candidate.url.to_s.sub(%r{/$}, '') == ARGV.fetch(0).sub(%r{/$}, '')
end
abort 'The requested Specs index was not installed unambiguously' unless sources.one?
source = sources.first
spec = source.specification('LynxTextra', ARGV.fetch(1))
puts JSON.generate({'spec' => spec.to_hash, 'checksum' => spec.checksum,
                    'source_url' => source.url})
"""


def check_spec(spec):
    """Reject source-pod input so the smoke cannot accidentally pass on source."""
    if spec.get("name") != "LynxTextra":
        raise ValueError("The binary consumer requires a LynxTextra podspec")
    if not isinstance(spec.get("version"), str) or not spec["version"]:
        raise ValueError("The podspec must contain a version")
    source = spec.get("source", {})
    url = urlsplit(source.get("http", ""))
    local_http = url.scheme == "http" and url.hostname in ("127.0.0.1", "localhost", "::1")
    if not (url.scheme == "https" or local_http) or not url.netloc:
        raise ValueError("The podspec source must be an HTTPS binary archive (HTTP localhost is allowed for local checks)")
    if url.username or url.password or set(source) - {"http", "sha256", "type"}:
        raise ValueError("The podspec source must not contain credentials or source checkout options")
    if not re.fullmatch(r"[0-9a-fA-F]{64}", source.get("sha256", "")):
        raise ValueError("The binary archive must have a SHA256 checksum")
    frameworks = spec.get("vendored_frameworks", [])
    if isinstance(frameworks, str):
        frameworks = [frameworks]
    if "LynxTextra.xcframework" not in frameworks:
        raise ValueError("The podspec must vend LynxTextra.xcframework")
    for key in ("source_files", "subspecs", "prepare_command", "script_phases"):
        if key in spec:
            raise ValueError("The binary consumer does not accept podspec field " + key)


def ruby_string(value):
    # JSON strings are valid Ruby strings; escaping '#' also prevents Ruby
    # interpolation if a temporary path contains '#{...}'.
    return json.dumps(str(value), ensure_ascii=False).replace("#", "\\#")


def canonical_spec(spec):
    return json.dumps(spec, sort_keys=True, separators=(",", ":"), ensure_ascii=False)


def check_installed_spec(installed, expected, version):
    check_spec(installed)
    if installed["version"] != version:
        raise ValueError("CocoaPods installed a different version")
    if canonical_spec(installed) != canonical_spec(expected):
        raise ValueError("CocoaPods installed a different Podspec than the expected release")


def check_specs_lock(lock, version, specs_url, checksum):
    """Require proof that CocoaPods resolved the root Pod from this index."""
    if "LynxTextra" in lock.get("EXTERNAL SOURCES", {}):
        raise ValueError("Specs validation must not resolve an external or local Podspec")
    selected_sources = [url for url, pods in lock.get("SPEC REPOS", {}).items()
                        if "LynxTextra" in pods]
    if selected_sources != [specs_url.rstrip("/")]:
        raise ValueError("Podfile.lock does not resolve LynxTextra from the requested Specs index")
    if "LynxTextra (" + version + ")" not in lock.get("PODS", []):
        raise ValueError("Podfile.lock does not contain the exact requested version")
    if lock.get("SPEC CHECKSUMS", {}).get("LynxTextra") != checksum:
        raise ValueError("The installed lock checksum does not match the requested index Podspec")


def make_podfile(deployment_target, *, direct_spec=None, specs_version=None,
                 specs_url=DEFAULT_SPECS_URL):
    lines = []
    if specs_version:
        lines.append("source " + ruby_string(specs_url))
    lines.extend([
        "source 'https://cdn.cocoapods.org/'",
        "platform :ios, " + ruby_string(deployment_target),
        "use_frameworks! :linkage => :static",
        "project 'BinaryConsumer.xcodeproj'",
        "target 'BinaryConsumer' do",
    ])
    if specs_version:
        lines.append("  pod 'LynxTextra', " + ruby_string(specs_version)
                     + ", :source => " + ruby_string(specs_url))
    elif direct_spec:
        lines.append("  pod 'LynxTextra', :podspec => " + ruby_string(direct_spec))
    else:
        raise ValueError("A binary Podspec or Specs version is required")
    return "\n".join(lines + ["end", ""])


def check_specs_url(value):
    url = urlsplit(value)
    if (url.scheme != "https" or not url.netloc or url.username or url.password
            or url.query or url.fragment or any(char.isspace() for char in value)):
        raise ValueError("The Specs index must use an HTTPS URL without credentials")


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__)
    mode = parser.add_mutually_exclusive_group(required=True)
    mode.add_argument("--spec", type=Path,
                      help="Binary Podspec to validate before publication")
    mode.add_argument("--specs-version",
                      help="Exact released version to install from the Specs index")
    parser.add_argument("--specs-url", default=DEFAULT_SPECS_URL)
    parser.add_argument("--expected-spec", type=Path,
                        help="Expected release Podspec JSON (required with --specs-version)")
    parser.add_argument("--archive", type=Path,
                        help="Serve the staged XCFramework archive locally for --spec validation")
    parser.add_argument("--output-dir", type=Path)
    parser.add_argument("--gemfile", type=Path, default=DEFAULT_GEMFILE)
    parser.add_argument("--deployment-target", default="15.0")
    args = parser.parse_args(argv)
    if not re.fullmatch(r"[0-9]+(?:\.[0-9]+){1,2}", args.deployment_target):
        parser.error("--deployment-target must be an iOS version")
    if args.specs_version:
        if args.archive is not None:
            parser.error("--archive requires --spec")
        if not re.fullmatch(r"[0-9]+\.[0-9]+\.[0-9]+(?:-[A-Za-z0-9-]+(?:\.[A-Za-z0-9-]+)*)?",
                            args.specs_version):
            parser.error("--specs-version must be an exact release version")
        if args.expected_spec is None:
            parser.error("--expected-spec is required with --specs-version")
        try:
            check_specs_url(args.specs_url)
        except ValueError as error:
            parser.error(str(error))
        args.expected_spec = args.expected_spec.resolve(strict=True)
    else:
        args.spec = args.spec.resolve(strict=True)
        if args.expected_spec is not None:
            parser.error("--expected-spec is only used with --specs-version")
    args.gemfile = args.gemfile.resolve(strict=True)
    if args.archive is not None:
        args.archive = args.archive.resolve(strict=True)
    output = args.output_dir or Path(tempfile.mkdtemp(prefix="textra-ios-binary-"))
    output = output.resolve()
    output.mkdir(parents=True, exist_ok=True)
    if any(output.iterdir()):
        parser.error("--output-dir must be empty")
    print("Binary consumer workspace: " + str(output), flush=True)
    env = os.environ.copy()
    env["BUNDLE_GEMFILE"] = str(args.gemfile)
    env["CP_HOME_DIR"] = str(output / "cocoapods-home")
    env["CP_REPOS_DIR"] = str(output / "cocoapods-repos")
    env["CP_CACHE_DIR"] = str(output / "cocoapods-cache")
    report = {
        "mode": "specs" if args.specs_version else "podspec",
        "input_spec": str(args.spec) if args.spec else None,
        "expected_spec": str(args.expected_spec) if args.expected_spec else None,
        "specs_url": args.specs_url if args.specs_version else None,
        "deployment_target": args.deployment_target,
        "architectures": {"iphoneos": "arm64", "iphonesimulator": "arm64"},
        "checks": [],
        "success": False,
        "scope": "Independent binary Pod install and device/simulator compile/link; no runtime rendering assertion",
    }

    def run(command, label, capture=False):
        log = output / (label + ".log")
        print("Running " + label + " (" + str(log) + ")", flush=True)
        with log.open("w", encoding="utf-8") as stream:
            result = subprocess.run(command, cwd=output, env=env, text=True,
                                    stdout=subprocess.PIPE if capture else stream,
                                    stderr=stream if capture else subprocess.STDOUT)
            if capture:
                stream.write(result.stdout)
        report["checks"].append({"name": label, "exit_code": result.returncode,
                                 "log": str(log)})
        if result.returncode:
            raise RuntimeError(label + " failed; see " + str(log))
        return result.stdout if capture else None

    archive_server = None
    try:
        if args.specs_version:
            spec = json.loads(args.expected_spec.read_text(encoding="utf-8"))
        elif args.spec.suffix == ".json":
            spec = json.loads(args.spec.read_text(encoding="utf-8"))
        else:
            spec = json.loads(run(["bundle", "exec", "pod", "ipc", "spec", str(args.spec)],
                                  "read-spec", capture=True))
        check_spec(spec)
        if args.specs_version and spec["version"] != args.specs_version:
            raise ValueError("The expected Podspec does not have the requested Specs version")
        report["name"] = spec["name"]
        report["version"] = spec["version"]
        report["source"] = spec["source"]
        if args.archive is not None:
            handler = partial(SimpleHTTPRequestHandler,
                              directory=str(args.archive.parent))
            archive_server = ThreadingHTTPServer(("127.0.0.1", 0), handler)
            Thread(target=archive_server.serve_forever, daemon=True).start()
            spec["source"] = dict(
                spec["source"],
                http=f"http://127.0.0.1:{archive_server.server_port}/{quote(args.archive.name)}",
            )
            report["validation_source"] = spec["source"]
        normalized_spec = None
        if not args.specs_version:
            normalized_spec = output / "LynxTextra.podspec.json"
            normalized_spec.write_text(json.dumps(spec, ensure_ascii=False, indent=2) + "\n", encoding="utf-8")
        (output / "create_project.rb").write_text(PROJECT_SCRIPT, encoding="utf-8")
        (output / "main.mm").write_text(CONSUMER_SOURCE, encoding="utf-8")
        podfile = make_podfile(args.deployment_target, direct_spec=normalized_spec,
                              specs_version=args.specs_version, specs_url=args.specs_url)
        (output / "Podfile").write_text(podfile, encoding="utf-8")
        run(["bundle", "exec", "ruby", "create_project.rb", args.deployment_target], "create-project")
        install = ["bundle", "exec", "pod", "install"]
        if args.specs_version:
            install.append("--repo-update")
        run(install, "pod-install")
        if args.specs_version:
            resolution = json.loads(run([
                "bundle", "exec", "ruby", "-e", SPECS_RESOLUTION_SCRIPT,
                args.specs_url, args.specs_version,
            ], "read-resolved-spec", capture=True))
            if resolution["source_url"].rstrip("/") != args.specs_url.rstrip("/"):
                raise ValueError("CocoaPods read the Podspec from a different index URL")
            installed = resolution["spec"]
            lock = json.loads(run([
                "bundle", "exec", "ruby", "-rjson", "-ryaml", "-e",
                "puts JSON.generate(YAML.safe_load_file('Podfile.lock'))",
            ], "read-installed-lock", capture=True))
            check_specs_lock(lock, args.specs_version, args.specs_url, resolution["checksum"])
            report["resolved_specs_source"] = args.specs_url
            report["resolved_spec_checksum"] = resolution["checksum"]
        else:
            installed_spec = output / "Pods/Local Podspecs/LynxTextra.podspec.json"
            installed = json.loads(installed_spec.read_text(encoding="utf-8"))
        check_installed_spec(installed, spec, args.specs_version or spec["version"])
        framework = output / "Pods/LynxTextra/LynxTextra.xcframework"

        def load_plist(path):
            return plistlib.loads((framework / path).read_bytes())

        check_deployment_targets(load_plist("Info.plist")["AvailableLibraries"], load_plist, spec)
        for sdk, destination in (("iphoneos", "generic/platform=iOS"),
                                 ("iphonesimulator", "generic/platform=iOS Simulator")):
            run(["xcodebuild", "-workspace", "BinaryConsumer.xcworkspace", "-scheme", "BinaryConsumer",
                 "-configuration", "Release", "-sdk", sdk, "-destination", destination,
                 "-derivedDataPath", str(output / ("build-" + sdk)), "ARCHS=arm64",
                 "ONLY_ACTIVE_ARCH=YES", "CODE_SIGNING_ALLOWED=NO",
                 "IPHONEOS_DEPLOYMENT_TARGET=" + args.deployment_target, "build"], "build-" + sdk)
        report["success"] = True
    except (OSError, ValueError, RuntimeError, KeyError, TypeError) as error:
        report["error"] = str(error)
        print("Binary consumer verification failed: " + str(error), file=sys.stderr)
    finally:
        if archive_server is not None:
            archive_server.shutdown()
            archive_server.server_close()
        (output / "report.json").write_text(json.dumps(report, ensure_ascii=False, indent=2) + "\n", encoding="utf-8")
    if report["success"]:
        print("Binary consumer install and both architecture builds passed", flush=True)
    return 0 if report["success"] else 1


if __name__ == "__main__":
    sys.exit(main())

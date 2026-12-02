#!/usr/bin/env python3
# Copyright 2026 The Lynx Authors. All rights reserved.
# Licensed under the Apache License Version 2.0 that can be found in the
# LICENSE file in the root directory of this source tree.
"""Install and link the release XCFramework in an independent iOS consumer.

Run from the repository root or the iOS demo directory. The supplied spec must
reference the downloadable binary archive; no checkout source files are used.
Build logs and a machine-readable report remain in --output-dir (or a new
temporary directory). This checks packaging and linking, not device rendering.
"""

import argparse
import json
import os
from pathlib import Path
import plistlib
import re
import subprocess
import sys
import tempfile
from urllib.parse import urlsplit

from release_utils import check_deployment_targets


ROOT = Path(__file__).resolve().parents[2]
DEFAULT_GEMFILE = ROOT / "demos/darwin/ios/TextlayoutDemo/Gemfile"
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
#include <textra/capi/textra_platform.h>
#include <textra/fontmgr_collection.h>
#include <textra/layout_region.h>
#include <textra/paragraph.h>
#include <textra/platform_helper.h>
#include <textra/style.h>
#include <textra/text_layout.h>

int main() {
  @autoreleasepool {
    namespace tt = ttoffice::tttext;
    auto manager = tt::PlatformHelper::CreateFontManager(tt::RenderingBackend::kIOS);
    tt::FontmgrCollection fonts(manager);
    tt::TextLayout layout(&fonts, tt::RenderingBackend::kIOS);
    auto paragraph = tt::Paragraph::Create();
    tt::Style style;
    style.SetTextSize(14);
    paragraph->AddTextRun(&style, "LynxTextra binary $👨‍🦰🥰😈 👩‍🦱🧶🐻");
    tt::LayoutRegion region(320, 160);
    tt::TTTextContext context;
    layout.LayoutEx(paragraph.get(), &region, context);
    const auto backend = textra_get_self_rendering_backend(
        TEXTRA_RENDERING_BACKEND_SKITY);
    return !layout.IsValid() || region.GetLineCount() == 0 ||
           backend == TEXTRA_RENDERING_BACKEND_INVALID;
  }
}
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


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--spec", type=Path, required=True)
    parser.add_argument("--output-dir", type=Path)
    parser.add_argument("--gemfile", type=Path, default=DEFAULT_GEMFILE)
    parser.add_argument("--deployment-target", default="15.0")
    args = parser.parse_args(argv)
    if not re.fullmatch(r"[0-9]+(?:\.[0-9]+){1,2}", args.deployment_target):
        parser.error("--deployment-target must be an iOS version")
    args.spec = args.spec.resolve(strict=True)
    args.gemfile = args.gemfile.resolve(strict=True)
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
        "input_spec": str(args.spec),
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

    try:
        if args.spec.suffix == ".json":
            spec = json.loads(args.spec.read_text(encoding="utf-8"))
        else:
            spec = json.loads(run(["bundle", "exec", "pod", "ipc", "spec", str(args.spec)],
                                  "read-spec", capture=True))
        check_spec(spec)
        report["name"] = spec["name"]
        report["version"] = spec["version"]
        report["source"] = spec["source"]
        normalized_spec = output / "LynxTextra.podspec.json"
        normalized_spec.write_text(json.dumps(spec, ensure_ascii=False, indent=2) + "\n", encoding="utf-8")
        (output / "create_project.rb").write_text(PROJECT_SCRIPT, encoding="utf-8")
        (output / "main.mm").write_text(CONSUMER_SOURCE, encoding="utf-8")
        podfile = "\n".join([
            "source 'https://cdn.cocoapods.org/'",
            "platform :ios, " + ruby_string(args.deployment_target),
            "use_frameworks! :linkage => :static",
            "project 'BinaryConsumer.xcodeproj'",
            "target 'BinaryConsumer' do",
            "  pod 'LynxTextra', :podspec => " + ruby_string(normalized_spec),
            "end", "",
        ])
        (output / "Podfile").write_text(podfile, encoding="utf-8")
        run(["bundle", "exec", "ruby", "create_project.rb", args.deployment_target], "create-project")
        run(["bundle", "exec", "pod", "install"], "pod-install")
        installed_spec = output / "Pods/Local Podspecs/LynxTextra.podspec.json"
        if json.loads(installed_spec.read_text(encoding="utf-8"))["source"] != spec["source"]:
            raise RuntimeError("CocoaPods installed a different archive source")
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
        (output / "report.json").write_text(json.dumps(report, ensure_ascii=False, indent=2) + "\n", encoding="utf-8")
    if report["success"]:
        print("Binary consumer install and both architecture builds passed", flush=True)
    return 0 if report["success"] else 1


if __name__ == "__main__":
    sys.exit(main())

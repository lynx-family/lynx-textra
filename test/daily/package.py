#!/usr/bin/env python3
# Copyright 2026 The Lynx Authors. All rights reserved.
# Licensed under the Apache License, Version 2.0.
"""Build release SDKs and package hosts linked only against those SDK bytes."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tarfile
import zipfile
import urllib.request

HERE = Path(__file__).resolve().parent
ROOT = Path(os.environ.get("TEXTRA_SOURCE_ROOT", HERE.parents[1]))
sys.path.insert(0, str(ROOT / "test/perf"))
from fetch_fonts import fetch
from run_platform import android_tools, ios_app

ANDROID_SKITY_LIBRARIES = ("libskity.so", "libskity-capi.so")


def execute(command, **kwargs):
    subprocess.run(list(map(str, command)), check=True, **kwargs)


def digest(path):
    return hashlib.sha256(Path(path).read_bytes()).hexdigest()


def contract():
    names = [
        "benchmark.cc",
        "benchmark.h",
        "rendering_benchmark.cc",
        "rendering_benchmark.h",
        "hosts/PerfActivity.java",
        "hosts/android_jni.cc",
        "hosts/ios_main.mm",
        "compare.py",
        "transport.py",
    ]
    return hashlib.sha256(
        (
            "".join(digest(HERE / name) for name in names)
            + digest(ROOT / "test/perf/cases.json")
            + digest(ROOT / "src/ports/skity_coretext/textra_skity_coretext_bridge.cc")
        ).encode()
    ).hexdigest()


def archive(directory, destination):
    with tarfile.open(destination, "w:gz", dereference=True) as output:
        for path in sorted(directory.rglob("*")):
            if path.is_file():
                output.add(path, arcname=path.relative_to(directory))


def require_font(path):
    if Path(path).read_bytes()[:4] not in (b"\x00\x01\x00\x00", b"OTTO", b"ttcf"):
        raise ValueError("Invalid font payload: " + str(path))


def fonts(output):
    paths = [
        ROOT / "fonts" / name
        for name in [
            "Inter/Inter-VariableFont_opsz,wght.ttf",
            "Noto_Sans_SC/NotoSansSC-VariableFont_wght.ttf",
            "Noto_Kufi_Arabic/NotoKufiArabic-VariableFont_wght.ttf",
            "Noto_Sans_Thai/NotoSansThai-VariableFont_wdth,wght.ttf",
            "Noto_Color_Emoji/NotoColorEmoji-Regular.ttf",
            "Noto_Sans_Hebrew/NotoSansHebrew-VariableFont_wdth,wght.ttf",
        ]
    ]
    paths += fetch(output)
    for path in paths:
        require_font(path)
        destination = output / path.name
        if path.resolve() != destination.resolve():
            shutil.copyfile(path, destination)
        license_file = path.parent / "OFL.txt"
        if license_file.exists():
            shutil.copyfile(license_file, output / (path.stem + ".LICENSE.txt"))
    lock_path = ROOT / "test/perf/fonts.lock.json"
    for record in json.loads(lock_path.read_text())["fonts"]:
        license_path = output / (record["name"] + ".LICENSE.txt")
        if not license_path.exists():
            license_path.write_bytes(
                urllib.request.urlopen(record["license_url"], timeout=120).read()
            )
    return [output / path.name for path in paths]


def compile_host(target, sdk, output, abi, skity):
    compiler = [
        "xcrun",
        "--sdk",
        "iphonesimulator" if target == "ios" else "macosx",
        "clang++",
    ]
    flags = [
        "-std=c++17",
        "-O2",
        "-fno-rtti",
        "-I" + str(HERE.parents[1]),
        "-I" + str(sdk / "public"),
        "-I" + str(ROOT / "third_party/rapidjson/include"),
    ]
    sources = [HERE / "benchmark.cc", HERE / "rendering_benchmark.cc"]
    libraries = []
    runtime = output / "runtime"
    runtime.mkdir()
    sdk_records = []
    if target == "macos":
        sdk_lib = sdk / "lib/liblynxtextra.dylib"
        copied = runtime / sdk_lib.name
        shutil.copyfile(sdk_lib, copied)
        sdk_records.append(dict(path="runtime/" + copied.name, sha256=digest(sdk_lib)))
        libraries += [copied, skity / "skity.framework/skity"]
        flags += [
            "-arch",
            abi,
            "-mmacosx-version-min=12.0",
            "-F" + str(skity),
            "-Wl,-rpath,@loader_path/runtime",
            "-Wl,-rpath," + str(skity),
        ]
        libraries += [
            "-framework",
            "CoreText",
            "-framework",
            "CoreGraphics",
            "-framework",
            "Foundation",
            "-framework",
            "AppKit",
            "-framework",
            "Metal",
            "-framework",
            "ImageIO",
            "-framework",
            "CoreVideo",
            "-framework",
            "QuartzCore",
        ]
        binary = output / "perf_host"
    elif target == "ios":
        info = json.loads(
            subprocess.check_output(
                [
                    "plutil",
                    "-convert",
                    "json",
                    "-o",
                    "-",
                    str(sdk / "LynxTextra.xcframework/Info.plist"),
                ],
                text=True,
            )
        )
        entry = next(
            x
            for x in info["AvailableLibraries"]
            if x.get("SupportedPlatformVariant") == "simulator"
            and abi in x["SupportedArchitectures"]
        )
        framework = (
            sdk
            / "LynxTextra.xcframework"
            / entry["LibraryIdentifier"]
            / "LynxTextra.framework"
        )
        sdk_binary = framework / "LynxTextra"
        # The published XCFramework is static. Linking its exact archive bytes
        # requires no production source/object rebuild.
        if "archive" not in subprocess.check_output(
            ["file", str(sdk_binary)], text=True
        ):
            raise ValueError(
                "Daily iOS host currently requires the published static XCFramework"
            )
        sdk_records.append(dict(path="sdk-slice", sha256=digest(sdk_binary)))
        flags += [
            "-arch",
            abi,
            "-mios-simulator-version-min=12.0",
            "-DTEXTRA_PERF_NO_MAIN",
            "-fobjc-arc",
            "-F" + str(skity),
        ]
        # This optional host adapter links against the same published SDKs.
        sources += [
            HERE / "hosts/ios_main.mm",
            ROOT / "src/ports/skity_coretext/textra_skity_coretext_bridge.cc",
        ]
        libraries += [
            sdk_binary,
            skity / "skity.framework/skity",
            "-framework",
            "UIKit",
            "-framework",
            "Foundation",
            "-framework",
            "CoreText",
            "-framework",
            "CoreGraphics",
            "-framework",
            "Metal",
            "-framework",
            "ImageIO",
            "-framework",
            "CoreVideo",
            "-framework",
            "QuartzCore",
        ]
        binary = output / "perf_host"
    else:
        tools = android_tools()
        ndk = tools[3]
        toolchain = next(
            p
            for p in (ndk / "toolchains/llvm/prebuilt").iterdir()
            if (p / "bin/clang++").is_file()
        )
        triple = {
            "x86": "i686-linux-android",
            "x86_64": "x86_64-linux-android",
            "arm64-v8a": "aarch64-linux-android",
            "armeabi-v7a": "armv7a-linux-androideabi",
        }[abi]
        compiler = [toolchain / "bin/clang++"]
        flags += [
            "--target=" + triple + "28",
            "-DTEXTRA_PERF_NO_MAIN",
            "-fPIC",
            "-shared",
            "-I" + str(skity / "prefab/modules/skity/include"),
            "-I" + str(skity / "prefab/modules/skity-capi/include"),
        ]
        sources += [HERE / "hosts/android_jni.cc"]
        with zipfile.ZipFile(sdk / "lynxtextra.aar") as package:
            for name in package.namelist():
                if name.startswith("jni/" + abi + "/") and name.endswith(".so"):
                    path = runtime / Path(name).name
                    path.write_bytes(package.read(name))
                    sdk_records.append(
                        dict(path="runtime/" + path.name, sha256=digest(path))
                    )
        libraries += [
            runtime / "liblynxtextra.so",
            *(skity / "jni" / abi / name for name in ANDROID_SKITY_LIBRARIES),
            "-Wl,-rpath,$ORIGIN",
            "-llog",
            "-ljnigraphics",
        ]
        binary = output / "libperf_host.so"
    execute(compiler + flags + sources + libraries + ["-o", binary])
    if target == "macos":
        # Resolve the SDK install name from the copied SDK, never a build-tree path.
        identity = (
            subprocess.check_output(
                ["otool", "-D", str(runtime / "liblynxtextra.dylib")], text=True
            )
            .splitlines()[-1]
            .strip()
        )
        execute(
            [
                "install_name_tool",
                "-change",
                identity,
                "@loader_path/runtime/liblynxtextra.dylib",
                binary,
            ]
        )
        render = skity / "skity.framework/skity"
        if "archive" not in subprocess.check_output(["file", str(render)], text=True):
            copied_render = runtime / "skity"
            shutil.copyfile(render, copied_render)
            identity = (
                subprocess.check_output(["otool", "-D", str(render)], text=True)
                .splitlines()[-1]
                .strip()
            )
            execute(
                [
                    "install_name_tool",
                    "-change",
                    identity,
                    "@loader_path/runtime/skity",
                    binary,
                ]
            )
        execute(["codesign", "--force", "--sign", "-", binary])
    return binary, sdk_records


def android_app(sdk, binary, metadata, output, package, abi, skity, font_paths):
    tools = android_tools()
    android_platform, build_tools, ndk = tools[1:]
    build = output / "apk"
    build.mkdir()
    classes = build / "classes"
    classes.mkdir()
    dex = build / "dex"
    dex.mkdir()
    with zipfile.ZipFile(sdk / "lynxtextra.aar") as aar:
        (build / "sdk.jar").write_bytes(aar.read("classes.jar"))
    execute(
        [
            "javac",
            "-source",
            "8",
            "-target",
            "8",
            "-classpath",
            str(android_platform / "android.jar") + os.pathsep + str(build / "sdk.jar"),
            "-d",
            classes,
            HERE / "hosts/PerfActivity.java",
        ]
    )
    execute(["jar", "cf", build / "host.jar", "-C", classes, "."])
    execute(
        [
            build_tools / "d8",
            "--lib",
            android_platform / "android.jar",
            "--min-api",
            "28",
            "--output",
            dex,
            build / "host.jar",
            build / "sdk.jar",
        ]
    )
    manifest = build / "AndroidManifest.xml"
    manifest.write_text(
        '<manifest xmlns:android="http://schemas.android.com/apk/res/android" package="'
        + package
        + '"><uses-sdk android:minSdkVersion="28" android:targetSdkVersion="28"/><application android:debuggable="true" android:extractNativeLibs="true"><activity android:name="com.lynx.textra.perf.PerfActivity" android:exported="true" android:launchMode="singleTask"/></application></manifest>'
    )
    assets = build / "assets"
    assets.mkdir()
    shutil.copyfile(metadata, assets / "metadata.json")
    (assets / "fonts").mkdir()
    for f in font_paths:
        shutil.copyfile(f, assets / "fonts" / f.name)
    unsigned = build / "unsigned.apk"
    execute(
        [
            build_tools / "aapt",
            "package",
            "-f",
            "-M",
            manifest,
            "-I",
            android_platform / "android.jar",
            "-A",
            assets,
            "-F",
            unsigned,
        ]
    )
    with zipfile.ZipFile(unsigned, "a") as apk:
        apk.write(dex / "classes.dex", "classes.dex")
        apk.write(binary, "lib/" + abi + "/libperf_host.so")
        for f in (output / "runtime").glob("*.so"):
            apk.write(f, "lib/" + abi + "/" + f.name)
        for name in ANDROID_SKITY_LIBRARIES:
            apk.write(skity / "jni" / abi / name, "lib/" + abi + "/" + name)
        runtime = ndk / "sources/cxx-stl/llvm-libc++/libs" / abi / "libc++_shared.so"
        if not (output / "runtime/libc++_shared.so").exists():
            apk.write(runtime, "lib/" + abi + "/libc++_shared.so")
    aligned = build / "aligned.apk"
    execute([build_tools / "zipalign", "-f", "4", unsigned, aligned])
    key = build / "debug.keystore"
    execute(
        [
            "keytool",
            "-genkeypair",
            "-keystore",
            key,
            "-storepass",
            "android",
            "-keypass",
            "android",
            "-alias",
            "androiddebugkey",
            "-dname",
            "CN=Android Debug,O=Android,C=US",
            "-keyalg",
            "RSA",
            "-validity",
            "10000",
        ]
    )
    target = output / "app.apk"
    execute(
        [
            build_tools / "apksigner",
            "sign",
            "--ks",
            key,
            "--ks-pass",
            "pass:android",
            "--out",
            target,
            aligned,
        ]
    )
    return target


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument(
        "--platform", choices=["macos", "ios", "android"], required=True
    )
    parser.add_argument("--sdk", type=Path, required=True)
    parser.add_argument("--skity", type=Path, required=True)
    parser.add_argument("--source-sha", required=True)
    parser.add_argument("--abi", required=True)
    parser.add_argument("--output", type=Path, required=True)
    args = parser.parse_args()
    args.output.mkdir(parents=True, exist_ok=False)
    target = args.platform
    identity = json.loads((args.sdk / "sdk.json").read_text())
    if (
        identity.get("source_sha") != args.source_sha
        or identity.get("platform") != target
    ):
        raise ValueError("Host SDK identity differs from requested Daily source")
    host = args.output / "host"
    host.mkdir()
    font_paths = [] if target == "ios" else fonts(host / "fonts")
    binary, records = compile_host(target, args.sdk, host, args.abi, args.skity)
    shutil.copyfile(ROOT / "test/perf/cases.json", host / "cases.json")
    skity_hash = (
        hashlib.sha256(
            "".join(
                digest(args.skity / "jni" / args.abi / name)
                for name in ANDROID_SKITY_LIBRARIES
            ).encode()
        ).hexdigest()
        if target == "android"
        else digest(args.skity / "skity.framework" / "skity")
    )
    metadata = dict(
        revision=args.source_sha,
        benchmark=contract(),
        dependencies=skity_hash,
        fonts=hashlib.sha256(
            "".join(digest(f) for f in font_paths).encode()
        ).hexdigest(),
        arch=args.abi,
        font_files=[f.name for f in font_paths],
    )
    if target == "macos":
        metadata["font_root"] = str((host / "fonts").resolve())
    meta = host / "metadata.json"
    meta.write_text(json.dumps(metadata))
    package = "com.lynx.textra.daily.s" + args.source_sha[:16]
    if target == "ios":
        app = ios_app(binary, meta, package, host / "app.app")
    elif target == "android":
        app = android_app(
            args.sdk, binary, meta, host, package, args.abi, args.skity, font_paths
        )
    else:
        app = binary
    if target == "android":
        shutil.rmtree(host / "apk")
    elif target == "ios":
        shutil.rmtree(host / "app.app")
    # Preserve SDK identity records independently of app packaging/signing.
    data = dict(
        schema=1,
        platform=target,
        source_sha=args.source_sha,
        contract=metadata["benchmark"],
        textra_api="c",
        arch=args.abi,
        package=package,
        executable=app.name,
        sdk_records=records,
        metadata=metadata,
        files={
            str(p.relative_to(host)): digest(p) for p in host.rglob("*") if p.is_file()
        },
    )
    (host / "host.json").write_text(json.dumps(data, indent=2))
    archive(host, args.output / ("performance-" + target + ".tar.gz"))


if __name__ == "__main__":
    main()

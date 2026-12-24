#!/usr/bin/env python3
# Copyright 2026 The Lynx Authors. All rights reserved.
# Licensed under the Apache License Version 2.0 that can be found in the
# LICENSE file in the root directory of this source tree.

"""Host adapter headers stay private; renderer SDKs stay outside core."""
import re
import unittest
from pathlib import Path
ROOT = Path(__file__).resolve().parents[1]
class PlatformHeaderBoundaryTest(unittest.TestCase):
    def podspec_files(self, attribute, next_attribute):
        spec = (ROOT / "LynxTextra.podspec").read_text()
        block = spec.split("sp." + attribute, 1)[1].split("sp." + next_attribute, 1)[0]
        result = set()
        for pattern in re.findall(r'"([^"\n]+)"', block):
            patterns = [pattern]
            if "{h,hpp}" in pattern:
                patterns = [pattern.replace("{h,hpp}", extension)
                            for extension in ("h", "hpp")]
            for expanded in patterns:
                result.update(path.relative_to(ROOT).as_posix()
                              for path in ROOT.glob(expanded) if path.is_file())
        return result

    def test_podspec_capi_sources_survive_cleanup(self):
        packaged = self.podspec_files("source_files", "pod_target_xcconfig")
        required = {path.relative_to(ROOT).as_posix()
                    for path in (ROOT / "src/capi").iterdir()
                    if path.is_file() and path.suffix in (".h", ".hpp", ".c", ".cc")}
        self.assertTrue(required <= packaged, required - packaged)

    def test_podspec_source_paths_exist(self):
        spec = (ROOT / "LynxTextra.podspec").read_text()
        block = spec.split("sp.source_files", 1)[1].split("sp.pod_target_xcconfig", 1)[0]
        for pattern in re.findall(r'"([^"\n]+)"', block):
            with self.subTest(pattern=pattern):
                self.assertTrue(any(path.is_file() for path in ROOT.glob(pattern)), pattern)

    def test_only_c_platform_adapters_are_published(self):
        self.assertFalse((ROOT / "public/textra/capi").exists())
        spec = (ROOT / "LynxTextra.podspec").read_text()
        public = spec.split("sp.public_header_files", 1)[1].split("sp.private_header_files", 1)[0]
        published = self.podspec_files("public_header_files", "private_header_files")
        expected = {path.relative_to(ROOT).as_posix()
                    for path in (ROOT / "public/textra").glob("*.h")}
        self.assertEqual(published, expected)
        self.assertNotIn("public/textra/paragraph.h", published)
        self.assertNotIn("public/textra/capi/", spec)
        self.assertTrue((ROOT / "public/textra/platform").is_dir())
    def test_cpp_engine_headers_are_private(self):
        headers = {
            "platform_helper.h": "src/ports/platform_helper.h",
            "backend_resources.h": "src/textlayout/backend_resources.h",
            "layout_definition.h": "src/textlayout/layout_definition.h",
            "layout_page_listener.h": "src/textlayout/layout_page_listener.h",
            "layout_drawer_listener.h": "src/textlayout/layout_drawer_listener.h",
            "macro.h": "src/textlayout/macro.h",
            "fontmgr_collection.h": "src/textlayout/fontmgr_collection.h",
        }
        gn = (ROOT / "src/BUILD.gn").read_text()
        public_headers = gn.split("textlayout_public_headers = [", 1)[1].split("]", 1)[0]
        for name, internal_path in headers.items():
            self.assertFalse((ROOT / "public/textra" / name).exists())
            self.assertTrue((ROOT / internal_path).is_file())
            self.assertNotIn(internal_path, public_headers)
        for path in (ROOT / "public/textra").glob("*.h"):
            self.assertNotIn('#include "src/', path.read_text(), str(path))

    def test_native_platforms_are_private(self):
        platforms = ("ios", "mac", "java", "ark_graphics", "lvgl")
        for platform in platforms:
            self.assertFalse((ROOT / "public/textra/platform" / platform).exists())
            self.assertTrue((ROOT / "src/ports/native" / platform).is_dir())
        for root in (ROOT / "public", ROOT / "demos", ROOT / "platform/harmony"):
            for path in root.rglob("*"):
                if path.suffix not in (".h", ".hpp", ".cc", ".mm") or not path.is_file():
                    continue
                text = path.read_text()
                self.assertNotIn('include "src/ports/native/', text, str(path))
                self.assertNotIn('include <src/ports/native/', text, str(path))
                for platform in platforms:
                    self.assertNotIn('include <textra/platform/' + platform + '/', text, str(path))
        spec = (ROOT / "LynxTextra.podspec").read_text()
        public = spec.split("sp.public_header_files", 1)[1].split("sp.private_header_files", 1)[0]
        self.assertNotIn("src/ports/native", public)
        private = self.podspec_files("private_header_files", "source_files")
        for header in (ROOT / "src/ports/native/ios").glob("*.h"):
            self.assertIn(header.relative_to(ROOT).as_posix(), private)

    def test_core_boundary(self):
        paths = list((ROOT / "src/capi").glob("*.cc")) + [ROOT / "src/ports/platform_helper.c"]
        for path in paths:
            self.assertNotIn("#include <textra/platform/", path.read_text(), str(path))
        cmake = (ROOT / "CMakeLists.txt").read_text()
        self.assertNotIn("TEXTRA_ENABLE_SKIA_BACKEND", cmake)
        self.assertNotIn("find_library", cmake)
    def test_backend_records_do_not_restore_cpp_interfaces(self):
        for name in ("i_canvas_helper.h", "i_font_manager.h", "i_typeface_helper.h"):
            self.assertFalse((ROOT / "public/textra" / name).exists())
            self.assertNotIn(name, (ROOT / "LynxTextra.podspec").read_text())
        records = (ROOT / "src/textlayout/backend_resources.h").read_text()
        self.assertNotRegex(records, r"\b(?:DrawGlyphs|DrawRect|matchFamilyStyle|GetHorizontalAdvance)\s*\(")
        self.assertNotIn("ResourcePointer", records)
        drawer = (ROOT / "src/textlayout/layout_drawer.cc").read_text()
        self.assertIn("TEXTRA_CANVAS_CALLBACK(canvas_, draw_glyphs)(", drawer)
        self.assertNotIn("CanvasDrawGlyphs(", drawer)
        self.assertNotRegex(drawer, r"canvas_->[A-Z]\w*\s*\(")

    def test_native_c_backend_boundary(self):
        self.assertTrue((ROOT / "public/textra/platform").is_dir())
        self.assertFalse((ROOT / "examples/capi/platform").exists())
        spec = (ROOT / "LynxTextra.podspec").read_text()
        public = spec.split("sp.public_header_files", 1)[1].split("sp.private_header_files", 1)[0]
        private = spec.split("sp.private_header_files", 1)[1].split("sp.source_files", 1)[0]
        public_files = self.podspec_files("public_header_files", "private_header_files")
        private_files = self.podspec_files("private_header_files", "source_files")
        source_files = self.podspec_files("source_files", "pod_target_xcconfig")
        adapters = {path.relative_to(ROOT).as_posix()
                    for path in (ROOT / "public/textra/platform").rglob("*")
                    if path.suffix in (".h", ".hpp")}
        self.assertTrue(adapters)
        self.assertTrue(adapters.isdisjoint(public_files))
        self.assertTrue(adapters <= private_files, adapters - private_files)
        self.assertTrue(adapters <= source_files, adapters - source_files)
        root = ROOT / "public/textra/platform"
        self.assertFalse((ROOT / "public/textra/platform/capi").exists())
        for path in list(root.rglob("*.hpp")) + list(root.rglob("*.h")):
            text = path.read_text()
            self.assertNotIn("#include <textra/i_", text, str(path))
            for name in ("ICanvasHelper", "IFontManager", "ITypefaceHelper", "BackendFactories"):
                self.assertNotIn(name, text, str(path))

    def test_independent_skity_platforms(self):
        root = ROOT / "public/textra/platform"
        for platform in ("apple", "ios", "mac", "android", "ohos", "lvgl"):
            self.assertFalse((root / platform).exists())
        adapter = root / "skity_coretext/textra_skity_coretext_backend"
        path = adapter.with_suffix(".h")
        self.assertTrue(path.is_file())
        self.assertNotRegex(path.read_text(),
                            r"TargetConditionals|TARGET_OS_|TTTEXT_OS_|__APPLE__")
        self.assertFalse((root / "skity/textra_skity_coretext_impl.hpp").exists())
        self.assertFalse((root / "skity/textra_skity_backend_internal.h").exists())
        for platform, other in (("skity", "skity_coretext"),
                                ("skity_coretext", "skity")):
            for path in (root / platform).glob("*"):
                if path.suffix in (".cc", ".h", ".hpp"):
                    self.assertNotIn("platform/" + other + "/", path.read_text())

    def test_header_only_backends(self):
        root = ROOT / "public/textra/platform"
        self.assertFalse(list(root.rglob("*.cc")))
        for path in root.rglob("*_backend.h"):
            self.assertNotIn("BACKEND_IMPLEMENTATION", path.read_text())
            self.assertIn("static inline", path.read_text())

    def test_header_only_skia(self):
        import os
        import subprocess
        root = ROOT / "public/textra/platform"
        sdk = os.environ.get("SKIA_INCLUDE_DIR")
        if not sdk:
            candidates = list((ROOT / "third_party/skia_release/linux-x64/headers").glob(
                "skia-*/include/core/SkCanvas.h"))
            if candidates:
                sdk = str(candidates[0].parents[2])
        if not sdk:
            self.skipTest("Skia SDK unavailable; set SKIA_INCLUDE_DIR")
        headers = ["textra/platform/textra_capi_skia.h"]
        headers += [path.relative_to(ROOT / "public").as_posix()
                    for path in sorted((root / "skia").glob("*.hpp"))]
        for header in headers:
            source = f'#include <{header}>\n#include <{header}>\n'
            subprocess.run(["clang++", "-std=c++17", "-Werror", "-fno-rtti",
                            "-fsyntax-only", "-x", "c++", "-I"+str(ROOT / "public"),
                            "-isystem", sdk, "-"], input=source, text=True,
                           check=True, capture_output=True)

    def test_header_only_skity(self):
        import os
        import subprocess
        root = ROOT / "public/textra/platform"
        common = root / "skity_common"
        self.assertFalse((common / "textra_skity_backend_impl.h").exists())
        for folder in ("skity", "skity_coretext", "skity_common"):
            self.assertFalse(list((root / folder).glob("*.cc")))
            self.assertFalse(list((root / folder).glob("*.hpp")))
        # Compile against the actual renderer SDK when available. No SDK stubs.
        sdk = os.environ.get("SKITY_CAPI_INCLUDE_DIR")
        framework = ROOT / "third_party/skity_release/apple/skity.xcframework/macos-arm64_x86_64"
        if sdk:
            sdk_flags = ["-isystem", sdk]
        elif (framework / "skity.framework/Headers/c/skity.h").is_file():
            sdk_flags = ["-F" + str(framework)]
        else:
            self.skipTest("Skity C API SDK unavailable; set SKITY_CAPI_INCLUDE_DIR")
        headers = sorted(path.relative_to(root).as_posix()
                         for path in common.glob("*.h"))
        headers += [backend + "/textra_" + backend + "_backend.h"
                    for backend in ("skity", "skity_coretext")]
        headers += ["textra_capi_skity.h", "textra_capi_skity_coretext.h"]
        for header in headers:
            header = "textra/platform/" + header
            source = f'#include <{header}>\n#include <{header}>\n'
            for compiler, standard, language in (("clang", "c11", "c"),
                                                  ("clang++", "c++17", "c++")):
                subprocess.run([compiler, "-std=" + standard, "-Wall", "-Wextra",
                                "-Werror", "-fsyntax-only", "-x", language,
                                "-I" + str(ROOT / "public"), "-I" + str(root),
                                *sdk_flags, "-"], input=source, text=True,
                               check=True, capture_output=True)

    def test_public_headers(self):
        import subprocess

        headers = sorted((ROOT / "public/textra").glob("*.h"))
        self.assertTrue(headers)
        for path in headers:
            source = f"#include <textra/{path.name}>\n" * 2
            for compiler, standard, language in (("clang", "c11", "c"),
                                                  ("clang++", "c++17", "c++")):
                with self.subTest(header=path.name, standard=standard):
                    subprocess.run(
                        [compiler, "-std=" + standard, "-Werror", "-fsyntax-only",
                         "-x", language, "-I" + str(ROOT / "public"), "-"],
                        input=source, text=True, check=True,
                    )


if __name__ == "__main__":
    unittest.main()

# Copyright 2026 The Lynx Authors. All rights reserved.
# Licensed under the Apache License Version 2.0 that can be found in the
# LICENSE file in the root directory of this source tree.

import contextlib
import io
import os
from pathlib import Path
import sys
import tempfile
import unittest
from unittest.mock import patch

from tools.ci.check_capi_names import violations
from tools.ci.check_sources import copyright_notice, gn_paths, include_error
from tools.ci.run_static_checks import run


class StaticChecksTest(unittest.TestCase):
    def test_boundaries(self):
        for caller, header in (
            ("src/a.cc", '"test/mocks.h"'),
            ("src/textlayout/a.cc", '"paragraph.h"'),
            ("public/textra/a.h", '"../../src/secret.h"'),
            ("demos/app/a.mm", '"../../test/helper.h"'),
            ("examples/a.cc", '<src/secret.h>'),
            ("examples/a.cc", '"textra/textra.h"'),
            ("examples/a.cc", '<public/textra/textra.h>'),
        ):
            with self.subTest(caller=caller, header=header):
                self.assertTrue(include_error(Path(caller), "# include " + header))
        for caller, header in (
            ("src/a.cc", '"src/textlayout/paragraph.h"'),
            ("test/a.cc", '"src/textlayout/paragraph.h"'),
            ("demos/a.cc", '<textra/textra.h>'),
            ("examples/a.cc", '"rapidjson/document.h"'),
        ):
            self.assertIsNone(include_error(Path(caller), "#include " + header))

    def test_api_names_and_linkage(self):
        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp) / "bad.h"
            path.write_text("""
                #define BAD_MACRO 1
                typedef int BadType;
                enum { badConstant = 0 };
                void BadName(void);
                int textra_missing_export(int x);
            """)
            errors = "\n".join(violations(path))
            for name in ("BAD_MACRO", "BadType", "badConstant", "BadName",
                         "textra_missing_export"):
                self.assertIn(name, errors)

    def test_failure_does_not_stop_remaining_checks(self):
        with tempfile.TemporaryDirectory() as tmp, contextlib.redirect_stdout(io.StringIO()):
            summary = Path(tmp) / "summary"
            with patch.dict(os.environ, GITHUB_STEP_SUMMARY=str(summary)):
                failed = run([("first", [sys.executable, "-c", "exit(1)"]),
                              ("last", [sys.executable, "-c", "pass"])])
            self.assertTrue(failed)
            self.assertIn("| first | Failed |", summary.read_text())
            self.assertIn("| last | Passed |", summary.read_text())

    def test_shared_fixers_never_edit_sources(self):
        with patch.object(sys, "path", [str(Path("tools_shared").resolve()), *sys.path]):
            with tempfile.TemporaryDirectory() as tmp, contextlib.redirect_stdout(io.StringIO()):
                source = Path(tmp) / "test.c"
                source.write_text("void test(void);\n")
                self.assertTrue(copyright_notice([source]))
                self.assertEqual(source.read_text(), "void test(void);\n")
                source.write_text(Path(__file__).read_text().split("\n\n")[0].replace("# ", "// "))
                self.assertFalse(copyright_notice([source]))
                gn = Path("src/BUILD.gn")
                original = gn.read_bytes()
                with patch("tools.ci.check_sources.added_lines",
                           return_value=[(4, 'deps = [ "//src:core" ]')]):
                    self.assertTrue(gn_paths([gn]))
                self.assertEqual(original, gn.read_bytes())

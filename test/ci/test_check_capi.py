# Copyright 2026 The Lynx Authors. All rights reserved.
# Licensed under the Apache License Version 2.0 that can be found in the
# LICENSE file in the root directory of this source tree.

import tempfile
import unittest
from pathlib import Path

from tools.ci.check_capi import compare


class CompatibilityTest(unittest.TestCase):
    def comparison(self, before, after):
        with tempfile.TemporaryDirectory() as tmp:
            base, head = Path(tmp) / "base", Path(tmp) / "head"
            for root, text in ((base, before), (head, after)):
                folder = root / "public/textra"
                folder.mkdir(parents=True)
                (folder / "textra.h").write_text(text)
            return compare(base, head)

    def changes(self, before, after):
        changes, _ = self.comparison(before, after)
        return {name: (old, new) for name, old, new in changes}

    def test_callback_abi_version_only(self):
        old = """
        #define TEXTRA_ABI_VERSION_MAJOR 1u
        #define TEXTRA_ABI_VERSION_MINOR 0u
        #define TEXTRA_ABI_VERSION ((TEXTRA_ABI_VERSION_MAJOR << 16) | TEXTRA_ABI_VERSION_MINOR)
        """
        newer = old.replace("0u", "1u")
        self.assertEqual(self.comparison(old, newer), ([], [1, 0, 1]))
        self.assertIn("TEXTRA_ABI_VERSION_MINOR", self.changes(newer, old))
        changes, update = self.comparison(old + "void textra_old(void);", newer)
        self.assertIsNone(update)
        self.assertIn("textra_old", [row[0] for row in changes])
        for name, before, after in (
            ("TEXTRA_ABI_VERSION_MINOR", "0u", "65536u"),
            ("TEXTRA_ABI_VERSION_MINOR", "0u", "010u"),
            ("TEXTRA_ABI_VERSION_MAJOR", "1u", "2u"),
            ("TEXTRA_ABI_VERSION", "<< 16", "<< 15"),
        ):
            with self.subTest(name=name):
                self.assertEqual(list(self.changes(old, old.replace(before, after))), [name])

    def test_functions_and_constants(self):
        old = """
        #define TEXTRA_OK 0
        typedef unsigned textra_id_t;
        void textra_destroy(void *);
        int textra_set(int);
        """
        new = """
        #define TEXTRA_OK 1
        typedef unsigned long long textra_id_t;
        int textra_set(float);
        """
        changes = self.changes(old, new)
        self.assertIsNone(changes["textra_destroy"][1])
        self.assertEqual(changes["textra_set"], ("int (int)", "int (float)"))
        self.assertEqual(changes["TEXTRA_OK"], ("0", "1"))
        self.assertIn("textra_id_t", changes)

    def test_compatible_additions(self):
        self.assertFalse(self.changes(
            "void textra_set(int x); struct textra_ops { unsigned struct_size; };",
            "void textra_set(int y); void textra_new(void);"
            "struct textra_ops { unsigned struct_size; int value; };",
        ))

    def test_canvas_record_is_frozen(self):
        old = "struct textra_canvas { unsigned struct_size; };"
        new = "struct textra_canvas { unsigned struct_size; int value; };"
        self.assertIn("textra_canvas", self.changes(old, new))

    def test_record_layout_and_callbacks(self):
        old = """
        struct textra_ops { unsigned struct_size; void (*draw)(int); char flag; };
        struct textra_point { int x; int y; };
        """
        new = """
        struct textra_ops { unsigned struct_size; void (*draw)(long); char flag, extra; };
        struct textra_point { int y; int x; int z; };
        """
        changes = self.changes(old, new)
        self.assertIn("textra_ops.draw", changes)
        self.assertIn("textra_ops", changes)  # Reused tail padding.
        self.assertIn("textra_point.x", changes)
        self.assertIn("textra_point", changes)

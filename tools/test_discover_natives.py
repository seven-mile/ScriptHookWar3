#!/usr/bin/env python3
import unittest
from pathlib import Path

from test.support.import_helper import import_module

try:
    import_module("capstone")
except ImportError:
    raise unittest.SkipTest("Install Capstone into artifacts/python to run native discovery tests")

from discover_natives import PEFile, select_game_sequence


ROOTS = (
    ("1.20.4.6074",
     "6b5b406861a56449c604c15cf0971df7d6d26f679eff7aa69a34946c7d91764b",
     Path(r"D:\Local\General\Warcraft III Classic\Game.dll"), 1064),
    ("1.24.4.6387",
     "c7c958174bde30961a41fa91827e78a800e473efdd8d1de8d6c94abf0b0024bf",
     Path(r"D:\Local\General\Warcraft III Frozen Throne\Game.dll"), 1167),
    ("1.27.0.52240",
     "1a4d41eb650f9c0d3e260f6c3d53592c2418c0c66cff76d6ccb7e1341c7ab80e",
     Path(r"D:\Local\General\Warcraft III 1.27\Game.dll"), 1167),
)


class RegistrationTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.samples = []
        missing = [str(item[2]) for item in ROOTS if not item[2].is_file()]
        if missing:
            raise unittest.SkipTest("Local Warcraft III test binaries absent: " + ", ".join(missing))
        for version, sha256, path, game_count in ROOTS:
            pe = PEFile(path)
            if pe.sha256 != sha256:
                raise AssertionError(f"Hash changed at {path}; revalidate before testing")
            cls.samples.append((version, sha256, pe.registration_sequences(), game_count))

    def test_hashes_and_complete_game_blocks(self):
        for version, expected_hash, sequences, game_count in self.samples:
            with self.subTest(version=version):
                candidate = select_game_sequence(sequences)
                self.assertIsNotNone(candidate)
                self.assertEqual(candidate["count"], game_count)
                self.assertEqual(len(candidate["sample"]), 6)
                for item in candidate["sample"].values():
                    self.assertTrue(item["name"])
                    self.assertTrue(item["signature"].startswith("("))

    def test_same_game_schema_in_124_and_127(self):
        names = []
        signatures = {}
        for version, unused, sequences, unused_count in self.samples[1:]:
            game = next(sequence for sequence in sequences
                        if select_game_sequence([sequence]) is not None)
            table = {entry["name"]: entry["signature"] for entry in game["natives"]}
            signatures[version] = table
            names.append(set(table))
        self.assertEqual(names[0], names[1])
        self.assertEqual(signatures["1.24.4.6387"], signatures["1.27.0.52240"])

    def test_rejects_editor_only_and_ambiguous_results(self):
        for version, unused, sequences, unused_count in self.samples[:1]:
            editor = [sequence for sequence in sequences
                      if len({entry["function_rva"] for entry in sequence["natives"]}) == 1]
            self.assertEqual(len(editor), 1)
            self.assertIsNone(select_game_sequence(editor))
            game = [sequence for sequence in sequences if sequence not in editor]
            self.assertIsNone(select_game_sequence(editor + game[:1] + game))

    def test_documented_signature_shapes(self):
        from discover_natives import SIGNATURE_PATTERN
        for signature in ("(R)R", "(Hhandle;)I", "(Hhandle;Hunit;)I", "(I)Hrace;", "()V", "(S)V"):
            with self.subTest(signature=signature):
                self.assertIsNotNone(SIGNATURE_PATTERN.fullmatch(signature))
        for invalid in ("garbage", "(R R", "", "()"):
            with self.subTest(invalid=invalid):
                self.assertIsNone(SIGNATURE_PATTERN.fullmatch(invalid))

    def test_rejects_non_registration_code_and_missing_strings(self):
        pe = PEFile(ROOTS[1][2])
        register = select_game_sequence(pe.registration_sequences())["start_register_rva"]
        self.assertIsNone(pe.registration_at(register + 4))
        self.assertIsNone(pe.c_string(0xFFFFFFFF))

    def test_signature_extraction(self):
        signature_sets = [
            {(entry["name"], entry["signature"]) for sequence in version[2]
             for entry in sequence["natives"]}
            for version in self.samples[1:]
        ]
        self.assertEqual(signature_sets[0], signature_sets[1])


if __name__ == "__main__":
    unittest.main(verbosity=2)

#!/usr/bin/env python3
"""ap/loop.py helpers and the entry point. python3 tools/agent/tests/test_loop.py"""
import json, os, sys, tempfile, unittest
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
import autopilot
from ap import loop, directive
class T(unittest.TestCase):
    def test_no_hands_flag(self):
        with self.assertRaises(SystemExit):
            autopilot.build_parser().parse_args(["--save", "x", "--dir", "y", "--no-hands"])
    def test_entry_point_is_thin(self):
        self.assertLess(open(os.path.join(loop.HERE, "autopilot.py")).read().count("\n"), 150)
    def test_load_directive_default_and_bad_file(self):
        d, bad = loop.load_directive(None)
        self.assertEqual(d["class_order"], directive.DEFAULT["class_order"])
        d2, _ = loop.load_directive("/nonexistent/file.json")      # a missing file never stops the run
        self.assertEqual(d2["reserve_dn"], directive.DEFAULT["reserve_dn"])
    def test_load_directive_file_changes_order(self):
        with tempfile.NamedTemporaryFile("w", suffix=".json", delete=False) as f:
            json.dump({"class_order": ["survival", "safety", "growth", "gating"]}, f)
        d, _ = loop.load_directive(f.name); os.unlink(f.name)
        self.assertEqual(d["class_order"][2], "growth")
    def test_hist_last(self):
        with tempfile.TemporaryDirectory() as t:
            self.assertEqual(loop.hist_last(t), {})
            open(os.path.join(t, "history.jsonl"), "w").write('{"treasury": 1}\n{"treasury": 7}\n')
            self.assertEqual(loop.hist_last(t)["treasury"], 7)
if __name__ == "__main__":
    unittest.main()

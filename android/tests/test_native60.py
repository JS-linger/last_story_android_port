"""Synthetic instruction and field trace checks. No extracted game needed."""
import csv
import io
from pathlib import Path
import sys
import tempfile
import unittest
import zipfile

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools"))
sys.path.insert(0, str(ROOT / "android/tools"))
import speed60
import compare_ticks as ticks


class MovementTest(unittest.TestCase):
    def test_strict_site_checks(self):
        self.assertEqual(len(speed60.MOTION), 12)
        for pc, expected in speed60.MOTION.items():
            op, dst, *_ = expected.split()
            expr = "a + b" if op == "fadds" else "a * cc"
            line = f"fp_single(c, {int(dst[1:-1])}, {expr}); }}  // {pc:08X} {expected}\n"
            neighbour = line.replace(f"{pc:08X}", "80000010")
            seen = set()
            result = speed60.patch_motion(line + neighbour, seen)
            self.assertEqual(seen, {pc})
            self.assertTrue(result.endswith(neighbour))
            self.assertIn(f"tls_motion60(0x{pc:08X}u, a, " + expr[4:] + ")", result)
            for text, previous in [(line + line, set()), (line, {pc}),
                                   (line.replace(expected, "unexpected"), set())]:
                with self.assertRaisesRegex(SystemExit, f"{pc:08X}"):
                    speed60.patch_motion(text, previous)


class TickComparisonTest(unittest.TestCase):
    @staticmethod
    def capture(hz):
        out = io.StringIO()
        writer = csv.writer(out, lineterminator="\n")
        writer.writerow(ticks.Tick._fields)
        for i in range(2 * hz):
            held = i < hz
            writer.writerow([hz, i, round(1e6 * i / hz), 8000, 1, 0, 0, 1,
                             min(i / hz, 1), 0, 0, 0, .74375 ** (30 * max(0, i / hz - 1)),
                             0, 0, int(held)])
        return out.getvalue().encode()

    def test_paired_exports(self):
        with tempfile.TemporaryDirectory() as tmp:
            for hz in (30, 60):
                path = Path(tmp) / f"{hz}.zip"
                with zipfile.ZipFile(path, "w") as archive:
                    archive.writestr("ticks.csv", self.capture(hz))
                    archive.writestr("metadata.txt", f"hz={hz}\n")
                rows = ticks.read_ticks(path, hz)
                data = ticks.metrics(rows)
                self.assertAlmostEqual(data["Mean updates/s"], hz, places=3)
                self.assertEqual(data["Clean stick releases"], 1)
                self.assertAlmostEqual(data["Median XZ speed (units/game s)"], 1)
                self.assertAlmostEqual(data["Median inertia left after 100 game ms (%)"],
                                       100 * .74375 ** 3)
                # A cut or leader change cannot be counted as a release.
                for change in ({"actor": 2}, {"event": 1}, {"cinematic": 1}, {"field": 0}):
                    edited = list(rows)
                    edited[hz] = rows[hz]._replace(**change)
                    self.assertEqual(ticks.metrics(edited)["Clean stick releases"], 0)
                with self.assertRaisesRegex(ValueError, "Hz capture"):
                    ticks.read_ticks(path, 90 - hz)

    def test_reject_incomplete_or_discontinuous(self):
        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp) / "ticks.csv"
            raw = self.capture(30)
            path.write_bytes(raw)
            self.assertEqual(len(ticks.read_ticks(path, 30)), 60)
            for bad in (raw[:-1], raw.replace(b"30,3,", b"30,2,", 1)):
                path.write_bytes(bad)
                with self.assertRaises(ValueError):
                    ticks.read_ticks(path, 30)

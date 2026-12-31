#!/usr/bin/env python3
"""Actual native engine MIDI trace CLI; local synthetic/project fixtures only."""
import csv
import io
import re
import subprocess
import tempfile
import unittest
from pathlib import Path

BIN = Path(__file__).resolve().parents[1] / "build" / "midi-trace"
RATE = 22050
PATTERN = "tempo 240; kick1 808 techno4; bass1 303 house1"


class Trace(unittest.TestCase):
    def run_trace(self, *args, ok=True):
        result = subprocess.run([BIN, *map(str, args)], capture_output=True, text=True)
        if not ok:
            self.assertNotEqual(result.returncode, 0, result.stderr)
            self.assertEqual(result.stdout, "")
            return result
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertTrue(result.stdout.startswith("frame,due_ms,status,channel,data1,data2\n"))
        rows = [dict((k, int(v)) for k, v in row.items()) for row in csv.DictReader(io.StringIO(result.stdout))]
        summary = dict(re.findall(r"(\w+)=([\w]+)", result.stderr))
        self.assertEqual(int(summary["events"]), len(rows))
        self.assertEqual(int(summary["rate"]), RATE)
        self.assertEqual([r["frame"] for r in rows], sorted(r["frame"] for r in rows))
        self.assertTrue(all(r["due_ms"] == 24 + r["frame"] * 1000 // RATE for r in rows))
        self.assertTrue(all(0 <= r["frame"] <= int(summary["frames"]) for r in rows))
        self.assertEqual(int(summary["clocks"]), sum(r["status"] == 248 for r in rows))
        self.assertEqual(int(summary["starts"]), sum(r["status"] == 250 for r in rows))
        self.assertEqual(int(summary["continues"]), sum(r["status"] == 251 for r in rows))
        self.assertEqual(int(summary["stops"]), sum(r["status"] == 252 for r in rows))
        held = set()
        ons = offs = 0
        for r in rows:
            if r["status"] & 0xf0 in (0x80, 0x90):
                key = (r["channel"], r["data1"])
                self.assertEqual(r["channel"], 1 + (r["status"] & 15))
                if r["status"] & 0xf0 == 0x90 and r["data2"]:
                    self.assertNotIn(key, held)
                    held.add(key)
                    ons += 1
                else:
                    self.assertIn(key, held)
                    held.remove(key)
                    offs += 1
            else:
                self.assertIn(r["status"], (248, 250, 251, 252))
                self.assertEqual((r["channel"], r["data1"], r["data2"]), (0, 0, 0))
        self.assertEqual((ons, offs, len(held)), tuple(int(summary[k]) for k in ("note_on", "note_off", "held")))
        return rows, summary, result

    def test_exact_clock_gate_and_explicit_final_stop(self):
        rows, summary, _ = self.run_trace(PATTERN, RATE, "--lanes", "1", "--stop")
        self.assertEqual([(r["status"], r["frame"]) for r in rows[:3]], [(250, 0), (248, 0), (144, 0)])
        self.assertEqual(rows[2]["data1"], 36)
        expected = [(n * RATE * 60 + 240 * 24 - 1) // (240 * 24) for n in range(97)]
        self.assertEqual([r["frame"] for r in rows if r["status"] == 248], expected)
        self.assertTrue(all(r["channel"] in (0, 1) for r in rows))
        first_release = next(r for r in rows if r["status"] == 128 and r["data1"] == 36)
        self.assertEqual(first_release["frame"], RATE * 60 // (240 * 4))
        self.assertEqual((rows[-1]["status"], rows[-1]["frame"]), (252, RATE))
        self.assertEqual(summary["held"], "0")
        self.assertEqual(summary["note_on"], summary["note_off"])

    def test_pause_resume_actual_clock_and_gate(self):
        frames, pause, resume = 32768, 4097, 8193
        rows, summary, _ = self.run_trace(PATTERN, frames, "--pause", pause, "--resume", resume, "--stop")
        self.assertEqual([(r["status"], r["frame"]) for r in rows if r["status"] in (250, 251, 252)],
                         [(250, 0), (252, pause), (251, resume), (252, frames)])
        active = frames - (resume - pause)
        expected = []
        for n in range(active * 240 * 24 // (RATE * 60) + 1):
            position = (n * RATE * 60 + 240 * 24 - 1) // (240 * 24)
            expected.append(position if position <= pause else position + resume - pause)
        self.assertEqual([r["frame"] for r in rows if r["status"] == 248], expected)
        self.assertFalse(any(pause < r["frame"] < resume and r["status"] == 248 for r in rows))
        self.assertEqual(summary["held"], "0")

    def test_no_implicit_stop_clock_only_and_determinism(self):
        rows, summary, run = self.run_trace("study D1", 32768, "--lanes", "4")
        self.assertEqual(summary["stops"], "0")
        self.assertEqual(summary["stop_at_end"], "0")
        self.assertTrue(all(r["channel"] in (0, 4) for r in rows))
        repeat = self.run_trace("study D1", 32768, "--lanes", "4")[2]
        self.assertEqual(repeat.stdout, run.stdout)
        self.assertEqual(repeat.stderr, run.stderr)
        clock_rows, clock_summary, _ = self.run_trace("study D1", 32768, "--clock-only")
        self.assertEqual([r for r in rows if r["status"] >= 0xf0], clock_rows)
        self.assertEqual(clock_summary["pcm"], summary["pcm"])
        self.assertEqual(clock_summary["note_on"], "0")
        self.assertEqual(clock_summary["lanes"], "off")
        # Independent existing block renderer/console owner, no external take.
        with tempfile.TemporaryDirectory() as root:
            shell = subprocess.run([BIN.parent / "take-shell", root, "study D1", "drain", "render 32768"],
                                   capture_output=True, text=True, check=True)
        self.assertEqual(summary["pcm"], re.search(r"pcm=(\w+)", shell.stdout).group(1))

    def test_reject_invalid_fixture_before_csv(self):
        for args in (
            ("help", 100), ("drone off", 100), (PATTERN, 0), (PATTERN, 176401),
            (PATTERN, "9999999999999999999"), (PATTERN, "-1"), (PATTERN, 100, "--lanes", "3"),
            (PATTERN, 100, "--lanes", "11"), (PATTERN, 100, "--clock-only", "--lanes", "1"),
            (PATTERN, 100, "--pause", 10), (PATTERN, 100, "--resume", 20),
            (PATTERN, 100, "--pause", 20, "--resume", 10),
            (PATTERN, 100, "--pause", 10, "--resume", 100),
            (PATTERN, 100, "--pause", 0, "--resume", 10),
            (PATTERN, 100, "--stop", "--stop"), (PATTERN, 100, "--unknown"),
            ("x" * 256, 100),
        ):
            self.run_trace(*args, ok=False)


if __name__ == "__main__":
    unittest.main()

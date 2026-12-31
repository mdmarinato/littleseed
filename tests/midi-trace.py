#!/usr/bin/env python3
"""Actual native engine MIDI trace CLI; local synthetic/project fixtures only."""
import csv
import io
import re
import subprocess
import struct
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
        anchor = int(summary["anchor_ms"])
        self.assertEqual(summary["format"], "csv")
        self.assertEqual(summary["packets"], "0")
        self.assertTrue(all(r["due_ms"] == (anchor + 24 + r["frame"] * 1000 // RATE) & 0xffffffff for r in rows))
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

    def compare_packets(self, *args):
        rows, summary, _ = self.run_trace(*args)
        result = subprocess.run([BIN, *map(str, args), "--ble-packets"], capture_output=True, text=True, check=True)
        self.assertTrue(result.stdout.startswith("first_frame,last_frame,due_ms,event_count,packet_hex\n"))
        manifest = list(csv.DictReader(io.StringIO(result.stdout)))
        reported = dict(re.findall(r"(\w+)=([\w]+)", result.stderr))
        self.assertEqual(reported["format"], "ble")
        self.assertEqual(int(reported["packets"]), len(manifest))
        self.assertLessEqual(len(manifest), len(rows))
        self.assertEqual({k: v for k, v in reported.items() if k not in ("format", "packets")},
                         {k: v for k, v in summary.items() if k not in ("format", "packets")})
        pos = 0
        for entry in manifest:
            first, last, due, count = (int(entry[k]) for k in ("first_frame", "last_frame", "due_ms", "event_count"))
            data = bytes.fromhex(entry["packet_hex"])
            self.assertEqual(entry["packet_hex"], data.hex())
            self.assertGreaterEqual(len(data), 3)
            self.assertLessEqual(len(data), 20)
            self.assertGreater(count, 0)
            group = rows[pos:pos + count]
            self.assertEqual(len(group), count)
            self.assertEqual((first, last), (group[0]["frame"], group[-1]["frame"]))
            self.assertTrue(all(event["due_ms"] == due for event in group))
            # Independent explicit-status BLE-MIDI packet decoder.
            timestamp = due & 8191
            self.assertEqual(data[0], 0x80 | (timestamp >> 7))
            at = 1
            for event in group:
                self.assertEqual(data[at], 0x80 | (timestamp & 127))
                self.assertEqual(data[at + 1], event["status"])
                at += 2
                if event["status"] < 240:
                    self.assertEqual(data[at:at + 2], bytes((event["data1"], event["data2"])))
                    self.assertEqual(event["channel"], (event["status"] & 15) + 1)
                    at += 2
            self.assertEqual(at, len(data))
            pos += count
            # Given the next event shares the full due time, splitting is
            # allowed only when the next complete MIDI message did not fit.
            if pos < len(rows) and rows[pos]["due_ms"] == due:
                extra = 4 if rows[pos]["status"] < 240 else 2
                self.assertGreater(len(data) + extra, 20)
        self.assertEqual(pos, len(rows))
        repeat = subprocess.run([BIN, *map(str, args), "--ble-packets"], capture_output=True, text=True, check=True)
        self.assertEqual((result.stdout, result.stderr), (repeat.stdout, repeat.stderr))
        return rows, manifest

    def test_ble_packets_exact_roundtrip_and_dense_split(self):
        dense = "tempo 240; chords c; kick1 808 techno4; bass1 303 house1; lead1 sine house1; pad1 sine house1; pad2 sine house1"
        rows, manifest = self.compare_packets(dense, 32768, "--pause", 4097, "--resume", 8193, "--stop")
        # Dense first downbeat contains more than one 20-byte ATT payload.
        self.assertGreater(sum(int(r["due_ms"]) == 24 for r in manifest), 1)
        self.assertGreater(len(rows), len(manifest))
        self.compare_packets("study D1", 32768, "--lanes", "4")

    def test_ble_packet_wrap_and_clock_only_max_bound(self):
        for anchor in (8150, 4294967000, 4294967295):
            rows, manifest = self.compare_packets(PATTERN, RATE, "--anchor-ms", anchor, "--lanes", "2", "--stop")
            self.assertEqual(rows[0]["due_ms"], (anchor + 24) & 0xffffffff)
            self.assertEqual(rows[-1]["due_ms"], (anchor + 1024) & 0xffffffff)
            if anchor != 4294967295:
                self.assertTrue(any((rows[i]["due_ms"] & 8191) < (rows[i-1]["due_ms"] & 8191)
                                    for i in range(1, len(rows))))
                if anchor > 0xffff0000:
                    self.assertTrue(any(rows[i]["due_ms"] < rows[i-1]["due_ms"] for i in range(1, len(rows))))
        rows, manifest = self.compare_packets("study D1", 176400, "--clock-only", "--anchor-ms", 0)
        self.assertLessEqual(len(manifest), 32768)

    def compare_smf(self, bpm, *args):
        rows, summary, _ = self.run_trace(*args)
        result = subprocess.run([BIN, *map(str, args), "--smf", str(bpm)], capture_output=True, check=True)
        data = result.stdout
        self.assertLessEqual(len(data), 14 + 8 + 7 + 32768 * 7 + 7)
        self.assertEqual(struct.unpack(">4sIHHH", data[:14]), (b"MThd", 6, 0, 1, 960))
        self.assertEqual(struct.unpack(">4sI", data[14:22]), (b"MTrk", len(data) - 22))
        reported = dict(re.findall(r"(\w+)=(\w+)", result.stderr.decode()))
        self.assertEqual(reported["format"], "smf")
        self.assertEqual(int(reported["smf_bytes"]), len(data))
        self.assertEqual(int(reported["smf_bpm"]), bpm)
        self.assertEqual(int(reported["smf_ppqn"]), 960)
        self.assertEqual(summary, {k: v for k, v in reported.items() if k not in ("smf_bpm", "smf_ppqn", "smf_bytes")} | {"format": "csv"})
        # Independent strict SMF parser; only full-status note events,
        # exactly one tempo meta and end-of-track at the chosen frame.
        pos, tick = 22, 0

        def delta():
            nonlocal pos
            n = 0
            for i in range(4):
                self.assertLess(pos, len(data))
                byte = data[pos]
                pos += 1
                if i == 0 and byte & 0x80:
                    self.assertNotEqual(byte, 0x80)
                n = n * 128 + (byte & 127)
                if not byte & 0x80:
                    return n
            self.fail("overlong SMF VLQ")

        tempo = (60_000_000 + bpm // 2) // bpm
        self.assertEqual(delta(), 0)
        self.assertEqual(data[pos:pos+3], bytes((0xff, 0x51, 3)))
        self.assertEqual(int.from_bytes(data[pos+3:pos+6], "big"), tempo)
        pos += 6

        def at(frame):
            denominator = RATE * tempo
            return (frame * 960 * 1_000_000 + denominator // 2) // denominator

        expected = [(at(r["frame"]), r["status"], r["data1"], r["data2"])
                    for r in rows if r["status"] & 0xf0 in (0x80, 0x90)]
        actual, held = [], set()
        while pos < len(data):
            tick += delta()
            if data[pos] == 0xff:
                self.assertEqual(data[pos:], bytes((0xff, 0x2f, 0)))
                self.assertEqual(tick, at(int(summary["frames"])))
                pos += 3
                break
            status, a, b = data[pos:pos+3]
            self.assertIn(status & 0xf0, (0x80, 0x90))
            self.assertLessEqual(max(a, b), 127)
            key = (status & 15, a)
            if status & 0xf0 == 0x90 and b:
                self.assertNotIn(key, held)
                held.add(key)
            else:
                self.assertIn(key, held)
                held.remove(key)
            actual.append((tick, status, a, b))
            pos += 3
        self.assertEqual(pos, len(data))
        self.assertFalse(held)
        self.assertEqual(actual, expected)
        self.assertGreater(len(actual), 0)
        repeat = subprocess.run([BIN, *map(str, args), "--smf", str(bpm)], capture_output=True, check=True)
        self.assertEqual((result.stdout, result.stderr), (repeat.stdout, repeat.stderr))
        return rows, actual

    def test_smf_matches_native_notes_and_explicit_stop(self):
        rows, notes = self.compare_smf(240, PATTERN, RATE, "--lanes", "12", "--stop")
        self.assertEqual(notes[0], (0, 0x90, 36, rows[2]["data2"]))
        self.assertTrue(all(status & 15 in (0, 1) for _, status, _, _ in notes))
        dense = "tempo 240; chords c; kick1 808 techno4; bass1 303 house1; lead1 sine house1; pad1 sine house1; pad2 sine house1"
        self.compare_smf(137, dense, 32768, "--pause", 4097, "--resume", 8193, "--stop")
        self.compare_smf(40, "study D1", 176400, "--lanes", "4", "--stop")
        # A one-frame stop may round an on/off to the same tick. Preserve
        # event ordering; do not invent a minimum gate or extend duration.
        _, tiny = self.compare_smf(40, PATTERN, 1, "--lanes", "1", "--stop")
        self.assertEqual([n[0] for n in tiny], [0, 0])

    def test_reject_invalid_smf_without_binary_output(self):
        for args in (
            (PATTERN, 100, "--smf", 120),
            (PATTERN, 100, "--smf", 120, "--stop", "--clock-only"),
            (PATTERN, 100, "--smf", 120, "--stop", "--ble-packets"),
            (PATTERN, 100, "--smf", 120, "--stop", "--usb-packets"),
            (PATTERN, 100, "--usb-packets", "--smf", 120, "--stop"),
            (PATTERN, 100, "--smf", 120, "--stop", "--anchor-ms", 0),
            (PATTERN, 100, "--smf", 120, "--smf", 120, "--stop"),
            (PATTERN, 100, "--smf", 39, "--stop"),
            (PATTERN, 100, "--smf", 241, "--stop"),
            (PATTERN, 100, "--smf", "--stop"),
            (PATTERN, 100, "--smf", 120, "--stop", "--lanes", "5"),
            ("help", 100, "--smf", 120, "--stop"),
        ):
            result = subprocess.run([BIN, *map(str,args)], capture_output=True)
            self.assertNotEqual(result.returncode, 0)
            self.assertEqual(result.stdout, b"")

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
            ("x" * 256, 100), (PATTERN, 100, "--anchor-ms"), (PATTERN, 100, "--anchor-ms", -1),
            (PATTERN, 100, "--anchor-ms", 4294967296), (PATTERN, 100, "--anchor-ms", 0, "--anchor-ms", 1),
            (PATTERN, 100, "--ble-packets", "--ble-packets"), ("help", 100, "--ble-packets"),
        ):
            self.run_trace(*args, ok=False)


if __name__ == "__main__":
    unittest.main()

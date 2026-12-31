#!/usr/bin/env python3
"""Exercise the real renderer's take audition entry point with generated PCM."""
import math
from pathlib import Path
import struct
import subprocess
import tempfile
import unittest
import wave

TOOL = Path(__file__).resolve().parents[1] / "build/render"
RATE = 22050


class RenderTake(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.root = Path(self.tmp.name)
        self.take = self.root / "take.wav"
        with wave.open(str(self.take), "wb") as wav:
            wav.setparams((1, 2, RATE, 8192, "NONE", "not compressed"))
            wav.writeframes(struct.pack("<8192h", *(round(18000 * math.sin(2 * math.pi * 440 * i / RATE)) for i in range(8192))))

    def tearDown(self):
        self.tmp.cleanup()

    def render(self, name, command, *options, ok=True):
        dest = self.root / name
        r = subprocess.run([TOOL, dest, "2", command, *options], capture_output=True, text=True)
        self.assertEqual(r.returncode == 0, ok, r.stderr)
        if not ok:
            self.assertFalse(dest.exists())
            return
        with wave.open(str(dest), "rb") as wav:
            self.assertEqual((wav.getnchannels(), wav.getsampwidth(), wav.getframerate(), wav.getnframes()), (1, 2, RATE, RATE * 2))
            return wav.readframes(wav.getnframes())

    def test_actual_oscillator_paths(self):
        for oscillator in (6, 7):
            with self.subTest(oscillator=oscillator):
                options = ("--edit", f"patch 1 osc {oscillator}")
                builtin = self.render(f"builtin{oscillator}.wav", "bass1 303 house1", *options)
                imported = self.render(f"take{oscillator}.wav", "bass1 303 house1", "--take", self.take, *options)
                self.assertNotEqual(builtin, imported)
                self.assertGreater(max(map(abs, struct.unpack(f"<{RATE * 2}h", imported))), 100)
        dry = self.render("dry.wav", "kick1 808 house1")
        actual = self.render("dry-imported.wav", "kick1 808 house1", "--take", self.take)
        self.assertEqual(dry, actual)

    def test_rejections_before_output(self):
        bad = self.root / "bad.wav"
        bad.write_bytes(self.take.read_bytes()[:-1])
        self.render("missing.wav", "bass1 303 house1", "--take", bad, ok=False)
        self.render("edit.wav", "bass1 303 house1", "--edit", "patch 1 osc 99", ok=False)
        self.render("duplicate.wav", "bass1 303 house1", "--take", self.take, "--take", self.take, ok=False)
        previous = self.take.read_bytes()
        r = subprocess.run([TOOL, self.take, "1", "bass1 303 house1", "--take", self.take], capture_output=True)
        self.assertNotEqual(r.returncode, 0)
        self.assertEqual(self.take.read_bytes(), previous)


if __name__ == "__main__":
    unittest.main()

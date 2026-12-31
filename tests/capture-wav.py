#!/usr/bin/env python3
"""Local WAV import regression: generated test tones only."""
import math
from pathlib import Path
import struct
import subprocess
import tempfile
import unittest
import wave

TOOL = Path(__file__).resolve().parents[1] / "build/capture-wav"
FRAMES = 8192
RATE = 22050


def chunk(name, payload):
    return name + struct.pack("<I", len(payload)) + payload + (b"\0" if len(payload) % 2 else b"")


def riff(*chunks):
    body = b"WAVE" + b"".join(chunks)
    return b"RIFF" + struct.pack("<I", len(body)) + body


def fmt(rate=RATE, channels=1, encoding=1, bits=16):
    stride = channels * (bits // 8)
    return chunk(b"fmt ", struct.pack("<HHIIHH", encoding, channels, rate, rate * stride, stride, bits))


def pcm(values):
    return chunk(b"data", struct.pack("<" + "h" * len(values), *values))


class NativeTake(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.root = Path(self.tmp.name)
        self.source = self.root / "source.wav"
        self.out = self.root / "take.wav"

    def tearDown(self):
        self.tmp.cleanup()

    def run_tool(self, action="import", *args, ok=True):
        r = subprocess.run([TOOL, action, self.source, self.out, *args], capture_output=True, text=True)
        self.assertEqual(r.returncode == 0, ok, r.stderr)
        if not ok:
            self.assertFalse(self.out.exists())
            return
        with wave.open(str(self.out), "rb") as wav:
            self.assertEqual((wav.getnchannels(), wav.getsampwidth(), wav.getframerate(), wav.getnframes()),
                             (1, 2, RATE, FRAMES))
            return struct.unpack("<" + "h" * FRAMES, wav.readframes(FRAMES))

    def test_record_export_from_engine(self):
        result = subprocess.run([TOOL, "record", self.source, "preset acid"], capture_output=True, text=True)
        self.assertEqual(result.returncode, 0, result.stderr)
        received = self.run_tool("copy")
        self.assertTrue(any(received))
        self.assertEqual(self.source.read_bytes(), self.out.read_bytes())

    def test_exact_native_and_metadata(self):
        samples = [-32768, -123, 0, 32767] * (FRAMES // 4)
        self.source.write_bytes(riff(chunk(b"JUNK", b"odd"), pcm(samples), fmt()))
        self.assertEqual(self.run_tool(), tuple(samples))
        dest = self.root / "copy.wav"
        subprocess.run([TOOL, "copy", self.out, dest], check=True, capture_output=True)
        self.assertEqual(dest.read_bytes(), self.out.read_bytes())
        previous = self.out.read_bytes()
        r = subprocess.run([TOOL, "import", self.source, self.out], capture_output=True)
        self.assertNotEqual(r.returncode, 0)
        self.assertEqual(self.out.read_bytes(), previous)

    def test_stereo_offset_and_padding(self):
        stereo = [a for i in range(30) for a in (i * 100, i * 100 + 200)]
        self.source.write_bytes(riff(fmt(RATE, 2), pcm(stereo)))
        received = self.run_tool("import", "1")
        self.assertEqual(received[:8], tuple(range(2300, 3100, 100)))
        self.assertEqual(received[8:], (0,) * (FRAMES - 8))

    def test_resample_lowpass(self):
        rate = 48000
        vals = []
        for i in range(rate // 2):
            # 1 kHz passes; the above-Nyquist 16 kHz component must be suppressed.
            low = 6000 * math.sin(2 * math.pi * 1000 * i / rate)
            high = 9000 * math.sin(2 * math.pi * 16000 * i / rate)
            vals.extend((round(low + high), round(low + high)))
        self.source.write_bytes(riff(fmt(rate, 2), pcm(vals)))
        received = self.run_tool("import", "20")
        error = [v - 6000 * math.sin(2 * math.pi * 1000 * i / RATE)
                 for i, v in enumerate(received) if 100 < i < FRAMES - 100]
        self.assertLess(math.sqrt(sum(v*v for v in error) / len(error)), 80)

    def test_malformed_and_limits(self):
        valid = riff(fmt(), pcm([100] * 16))
        cases = [
            valid[:-1], valid + b"extra", riff(fmt(encoding=3, bits=32), pcm([1, 2])),
            riff(fmt(channels=3), pcm([1, 2, 3])), riff(fmt(rate=4000), pcm([1, 2])),
            riff(fmt(), fmt(), pcm([1])), riff(fmt(), pcm([1]), pcm([2])),
            riff(fmt(channels=2), pcm([1])), riff(fmt()),
            riff(fmt(), b"data" + struct.pack("<I", 0xFFFFFFFF) + b"x"),
        ]
        for contents in cases:
            with self.subTest(contents=contents[:28]):
                self.source.write_bytes(contents)
                self.run_tool(ok=False)
        self.source.write_bytes(valid)
        for offset in ("-1", "4294967296", "1.5", "1000000"):
            self.run_tool("import", offset, ok=False)
        self.run_tool("copy", ok=False)


if __name__ == "__main__":
    unittest.main()

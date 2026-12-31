#!/usr/bin/env python3
"""File-backed transaction and recovery integration; synthetic PCM fixtures only."""
import concurrent.futures
import os
from pathlib import Path
import signal
import struct
import subprocess
import tempfile
import unittest
import wave
import zlib

try:
    import resource
except ImportError:
    resource = None

TOOL = Path(__file__).resolve().parents[1] / "build/capture-wav"
FRAMES = 8192


def fixture(path, value):
    with wave.open(str(path), "wb") as f:
        f.setparams((1, 2, 22050, FRAMES, "NONE", "not compressed"))
        f.writeframes(struct.pack("<h", value) * FRAMES)
    return path.read_bytes()


def marker(data):
    return b"LSTAKE01" + struct.pack("<II", len(data), zlib.crc32(data))


class TakeStore(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.root = Path(self.tmp.name)
        self.source = self.root / "input.wav"
        self.other = self.root / "other.wav"
        self.out = self.root / "take.wav"
        self.pending = self.root / "take.wav.ls-pending"
        self.data = fixture(self.source, -12345)
        self.second = fixture(self.other, 5432)

    def tearDown(self):
        self.tmp.cleanup()

    def tool(self, *args, ok=True, **kwargs):
        r = subprocess.run([TOOL, *args], capture_output=True, text=True, **kwargs)
        self.assertEqual(r.returncode == 0, ok, r.stderr)
        return r

    def stage(self, data=None, record=None):
        self.pending.mkdir()
        if data is not None:
            (self.pending / "take.wav").write_bytes(data)
        if record is not None:
            (self.pending / "verified.bin").write_bytes(record)

    def recover(self, ok=True):
        return self.tool("recover", self.out, ok=ok)

    def test_success_no_intermediate_and_no_replace(self):
        self.tool("copy", self.source, self.out)
        self.assertEqual(self.out.read_bytes(), self.data)
        self.assertFalse(self.pending.exists())
        self.tool("copy", self.other, self.out, ok=False)
        self.assertEqual(self.out.read_bytes(), self.data)
        self.assertFalse(self.pending.exists())

    def test_record_controller_preserves_existing_output(self):
        self.tool("record", self.out, "preset acid")
        previous = self.out.read_bytes()
        self.assertNotEqual(previous, self.data)
        self.assertFalse(self.pending.exists())
        self.tool("record", self.out, "preset acid", ok=False)
        self.assertEqual(self.out.read_bytes(), previous)
        self.assertFalse(self.pending.exists())

    def test_missing_parent_and_stale_stage(self):
        self.tool("copy", self.source, self.root / "missing" / "take.wav", ok=False)
        self.assertFalse((self.root / "missing").exists())
        self.stage()
        information = self.pending / "notes.txt"
        information.write_text("unrelated")
        self.tool("copy", self.source, self.out, ok=False)
        self.recover(ok=False)
        self.assertFalse(self.out.exists())
        self.assertEqual(information.read_text(), "unrelated")
        self.assertEqual(list(self.pending.iterdir()), [information])

    def test_truncation_missing_marker_and_bad_crc_never_publish(self):
        self.stage(self.data[:-1], marker(self.data))
        self.recover(ok=False)
        self.assertFalse(self.out.exists())
        (self.pending / "take.wav").write_bytes(self.data)
        (self.pending / "verified.bin").unlink()
        self.recover(ok=False)
        self.assertFalse(self.out.exists())
        (self.pending / "verified.bin").write_bytes(marker(self.data)[:-1])
        self.recover(ok=False)
        self.assertFalse(self.out.exists())
        (self.pending / "verified.bin").write_bytes(marker(self.data))
        damaged = bytearray(self.data)
        damaged[100] ^= 1  # valid canonical WAV shape, invalid content CRC
        (self.pending / "take.wav").write_bytes(damaged)
        self.recover(ok=False)
        self.assertFalse(self.out.exists())
        self.assertEqual((self.pending / "take.wav").read_bytes(), damaged)
        damaged[0] ^= 1  # even a matching CRC cannot validate a malformed header
        (self.pending / "take.wav").write_bytes(damaged)
        (self.pending / "verified.bin").write_bytes(marker(damaged))
        self.recover(ok=False)
        self.assertFalse(self.out.exists())

    def test_recover_valid_stage_before_publish(self):
        self.stage(self.data, marker(self.data))
        self.recover()
        self.assertEqual(self.out.read_bytes(), self.data)
        self.assertFalse(self.pending.exists())

    def test_recover_after_publish_and_partial_cleanup(self):
        self.stage(self.data, marker(self.data))
        os.link(self.pending / "take.wav", self.out)
        self.recover()
        self.assertEqual(self.out.read_bytes(), self.data)
        self.assertFalse(self.pending.exists())
        self.stage(record=marker(self.data))
        self.recover()
        self.assertEqual(self.out.read_bytes(), self.data)
        self.assertFalse(self.pending.exists())

    def test_recover_conflicting_destination(self):
        self.stage(self.data, marker(self.data))
        self.out.write_bytes(self.second)
        self.recover(ok=False)
        self.assertEqual(self.out.read_bytes(), self.second)
        self.assertEqual((self.pending / "take.wav").read_bytes(), self.data)
        self.assertEqual((self.pending / "verified.bin").read_bytes(), marker(self.data))
        (self.pending / "take.wav").unlink()
        self.recover(ok=False)
        self.assertEqual(self.out.read_bytes(), self.second)
        self.assertTrue((self.pending / "verified.bin").exists())

    def test_unknown_file_in_valid_stage_is_never_removed(self):
        self.stage(self.data, marker(self.data))
        unexpected = self.pending / "notes.txt"
        unexpected.write_text("keep")
        self.recover(ok=False)  # an unexpected path prevents publication
        self.assertFalse(self.out.exists())
        self.assertEqual(unexpected.read_text(), "keep")
        self.assertTrue((self.pending / "verified.bin").exists())

    @unittest.skipIf(resource is None or not hasattr(resource, "RLIMIT_FSIZE"), "POSIX file limit unavailable")
    def test_actual_short_write(self):
        def file_limit():
            signal.signal(signal.SIGXFSZ, signal.SIG_IGN)
            resource.setrlimit(resource.RLIMIT_FSIZE, (4096, 4096))
        self.tool("copy", self.source, self.out, ok=False, preexec_fn=file_limit)
        self.assertFalse(self.out.exists())
        incomplete = self.pending / "take.wav"
        self.assertTrue(incomplete.exists())
        self.assertLess(incomplete.stat().st_size, len(self.data))
        self.assertFalse((self.pending / "verified.bin").exists())
        self.recover(ok=False)
        self.assertFalse(self.out.exists())

    @unittest.skipIf(resource is None or not hasattr(resource, "RLIMIT_FSIZE"), "POSIX file limit unavailable")
    def test_record_controller_propagates_storage_failure(self):
        def file_limit():
            signal.signal(signal.SIGXFSZ, signal.SIG_IGN)
            resource.setrlimit(resource.RLIMIT_FSIZE, (4096, 4096))
        self.tool("record", self.out, "preset acid", ok=False, preexec_fn=file_limit)
        self.assertFalse(self.out.exists())
        self.assertTrue((self.pending / "take.wav").exists())
        self.assertLess((self.pending / "take.wav").stat().st_size, len(self.data))
        self.assertFalse((self.pending / "verified.bin").exists())
        self.recover(ok=False)
        self.assertFalse(self.out.exists())

    def test_concurrent_publication_has_single_winner(self):
        def publish(source):
            return subprocess.run([TOOL, "copy", source, self.out], capture_output=True)
        with concurrent.futures.ThreadPoolExecutor(2) as workers:
            results = list(workers.map(publish, (self.source, self.other)))
        self.assertEqual(sum(r.returncode == 0 for r in results), 1)
        winner = self.data if results[0].returncode == 0 else self.second
        self.assertEqual(self.out.read_bytes(), winner)

    def test_symlink_staging_and_destination_are_not_followed(self):
        actual = self.root / "unrelated"
        actual.mkdir()
        try:
            self.pending.symlink_to(actual, target_is_directory=True)
        except (OSError, NotImplementedError):
            self.skipTest("Symlinks unavailable")
        self.tool("copy", self.source, self.out, ok=False)
        self.recover(ok=False)
        self.assertFalse(self.out.exists())
        self.assertEqual(list(actual.iterdir()), [])
        self.pending.unlink()
        self.out.symlink_to(self.other)
        self.tool("copy", self.source, self.out, ok=False)
        self.assertTrue(self.out.is_symlink())
        self.assertEqual(self.other.read_bytes(), self.second)


if __name__ == "__main__":
    unittest.main()

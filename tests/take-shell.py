#!/usr/bin/env python3
"""Real host slot grammar + FIFO + transactional file backend."""
from pathlib import Path
import re
import struct
import subprocess
import tempfile
import unittest
import wave

BIN = Path(__file__).resolve().parents[1] / "build"
TOOL = BIN / "take-shell"
FRAMES = 8192
RATE = 22050


def write_take(path, samples):
    with wave.open(str(path), "wb") as f:
        f.setparams((1, 2, RATE, FRAMES, "NONE", "not compressed"))
        f.writeframes(struct.pack("<8192h", *samples))
    return path.read_bytes()


def fixture(path):
    return write_take(path, (12000 if i%64 < 32 else -15000 for i in range(FRAMES)))


class TakeShell(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.root = Path(self.tmp.name)
        self.bank = self.root / "takes"
        self.bank.mkdir()

    def tearDown(self):
        self.tmp.cleanup()

    def shell(self, *commands, ok=True):
        result = subprocess.run([TOOL, self.bank, *commands], capture_output=True, text=True)
        self.assertEqual(result.returncode == 0, ok, result.stdout + result.stderr)
        return result.stdout

    def captured(self):
        return ("preset acid", "drain", "sample capture", "drain", "render 8192")

    def ram(self, *commands, ok=True):
        result = subprocess.run([TOOL, "--ram", *commands], cwd=self.root, capture_output=True, text=True)
        self.assertEqual(result.returncode == 0, ok, result.stdout + result.stderr)
        self.assertEqual(list(self.root.iterdir()), [self.bank])
        self.assertEqual(list(self.bank.iterdir()), [])
        return result.stdout

    def test_ram_mixed_fifo_session_and_take_are_isolated(self):
        out = self.ram(*self.captured(), "stop", "sample save 1", "save 1", "drain", "inspect",
                       "sample reverse", "sample save 2", "drain", "inspect",
                       "load 1", "drain", "inspect",
                       "sample load 1", "drain", "inspect")
        self.assertLess(out.index("owner: Stopped"), out.index("owner: take"))
        self.assertLess(out.index("take[1]: saved"), out.index("session: saved"))
        reports = [line for line in out.splitlines() if line.startswith("inspect: ")]
        self.assertEqual(len(reports), 4)
        self.assertNotEqual(reports[0], reports[1])
        self.assertEqual(reports[1], reports[2]) # session load never replaces PCM
        self.assertEqual(reports[0], reports[3]) # RAM take load restores original
        out = self.ram("sample load 1", ok=False)
        self.assertIn("take[1]: missing", out) # fresh process, no persistence
        self.assertIn("session: missing", self.ram("load 1", ok=False))

    def test_ram_session_restore_replays_exact_mix(self):
        out = self.ram("kick1 808 house1", "stop", "save 1", "drain",
                       "load 1", "drain", "play", "drain", "render 4096",
                       "stop", "drain", "preset acid", "stop", "load 1", "drain",
                       "play", "drain", "render 4096")
        pcm = re.findall(r"pcm=(\w+)", out)
        self.assertEqual(len(pcm), 2)
        self.assertEqual(pcm[0], pcm[1])
        self.assertEqual(out.count("session: loaded"), 2)

    def test_native_set_rehearsal_exact_saved_and_factory_segments(self):
        out = self.ram("tempo 137; kick1 808 house1", "stop", "save 1", "drain",
                       "preset house", "stop", "save 2", "drain",
                       "set plan mix1:4 studyA7:1 mix2:1", "set show", "set rehearse",
                       "load 1", "play", "drain", "render 154511",
                       "study A7", "drain", "render 37800",
                       "load 2", "play", "drain", "render 42678")
        sections = re.findall(r"set\[(\d+)\]: (\w+) bars=(\d+) bpm=(\d+) start=(\d+) end=(\d+) bytes=(\d+) source=(\w+)(?: pcm=(\w+))?", out)
        self.assertEqual(len(sections), 6)
        self.assertEqual([row[:8] for row in sections[:3]], [row[:8] for row in sections[3:]])
        self.assertEqual([(r[1], int(r[3]), int(r[4]), int(r[5])) for r in sections[3:]],
                         [("mix1", 137, 0, 154511), ("studyA7", 140, 154511, 192311),
                          ("mix2", 124, 192311, 234989)])
        direct = re.findall(r"render: \d+ frames pcm=(\w+)", out)
        self.assertEqual([r[8] for r in sections[3:]], direct)
        self.assertEqual(len(set(direct)), 3)
        self.assertRegex(out, r"set: 3 entries 234989 frames pcm=[0-9a-f]{8}")
        chain = self.ram("set plan studyA7:4 studyA8:4", "set rehearse",
                         "chain study A7 A8", "drain", "render 151200", "render 151200")
        planned = re.findall(r"set\[\d+\]: .* pcm=(\w+)", chain)
        rendered = re.findall(r"render: \d+ frames pcm=(\w+)", chain)
        self.assertEqual(planned, rendered)
        self.assertEqual(len(planned), 2)

    def test_native_set_snapshot_and_live_state_preserved(self):
        setup = ("tempo 120; kick1 808 house1", "stop", "save 1", "drain",
                 "preset acid", "drain", "render 4096")
        no_set = self.ram(*setup, "render 4096")
        with_set = self.ram(*setup, "set plan mix1:1 studyA7:1", "set show", "set rehearse",
                            "render 4096",
                            "preset house", "stop", "save 1", "drain",
                            "set rehearse", "set plan mix1:1 studyA7:1", "set rehearse")
        self.assertEqual(re.findall(r"render: \d+ frames pcm=(\w+)", no_set),
                         re.findall(r"render: \d+ frames pcm=(\w+)", with_set))
        totals = re.findall(r"set: 2 entries \d+ frames pcm=(\w+)", with_set)
        self.assertEqual(len(totals), 3)
        self.assertEqual(totals[0], totals[1])  # later slot overwrite cannot change admitted bytes
        self.assertNotEqual(totals[1], totals[2])  # explicit replan takes new bytes
        self.assertIn("set: cleared", self.ram("set plan studyA7:1", "set clear"))

    def test_native_set_rejection_is_atomic_and_bounded(self):
        out = self.ram("set plan studyA7:1", "set rehearse",
                       "set plan studyA8:1 mix1:1", "set rehearse",
                       "set plan studyA1:5", "set plan genreH5:1", "set plan crossA1:1x",
                       "set plan " + "studyA7:1 " * 9,
                       "tempo 40; kick1 808 house1", "stop", "save 1", "drain",
                       "set plan mix1:4 mix1:4 mix1:4", "set rehearse",
                       "preset empty", "save 2", "drain", "set plan mix2:1",
                       "preset acid", "stop", "patch 1 osc 6", "save 3", "drain", "set plan mix3:1",
                       "preset acid", "stop", "lock 1 1 osc 7", "save 4", "drain", "set plan mix4:1",
                       "set rehearse", ok=False)
        self.assertIn("set: missing mix slot", out)
        self.assertIn("set: set exceeds 60 seconds", out)
        self.assertIn("set: source has no sequencer clock", out)
        self.assertEqual(out.count("set: saved mix has sample reference; PCM not in session"), 2)
        totals = re.findall(r"set: 1 entries 37800 frames pcm=(\w+)", out)
        self.assertEqual(len(totals), 4)
        self.assertEqual(len(set(totals)), 1)
        self.assertIn("drain FIFO", self.ram("preset acid", "save 1", "set plan mix1:1", "drain", ok=False))
        self.assertIn("available only in --ram", self.shell("set plan studyA7:1", ok=False))
        # Factory sample studies are explicit builtin sources on scratch, not unknown saved takes.
        self.assertIn("set: 2 entries 75409 frames pcm=", self.ram("set plan studyD2:1 studyD4:1", "set rehearse"))

    def set_export(self, *commands, ok=True):
        result = subprocess.run([TOOL, "--ram", *commands], cwd=self.root, capture_output=True, text=True)
        self.assertEqual(result.returncode == 0, ok, result.stdout + result.stderr)
        return result.stdout

    def wav_pcm(self, path, frames):
        with wave.open(str(path), "rb") as wav:
            self.assertEqual((wav.getnchannels(), wav.getsampwidth(), wav.getframerate(), wav.getnframes()),
                             (1, 2, RATE, frames))
            pcm = wav.readframes(frames)
        self.assertEqual(len(pcm), frames * 2)
        self.assertEqual(path.stat().st_size, 44 + len(pcm))
        return pcm

    @staticmethod
    def pcm_hash(pcm):
        h = 2166136261
        for (sample,) in struct.iter_unpack("<H", pcm):
            h = ((h ^ sample) * 16777619) & 0xffffffff
        return f"{h:08x}"

    def test_native_set_export_matches_rehearsal_and_independent_pcm(self):
        target = self.root / "new set.wav"
        first = "tempo 120; kick1 808 house1"
        second = "tempo 80; bass1 303 house1"
        out = self.set_export(first, "stop", "save 1", "drain",
                              "preset empty", second, "stop", "save 2", "drain",
                              "set plan mix1:1 mix2:1", "set rehearse",
                              "preset dusk", "stop", "save 1", "drain",
                              f"set export {target}", "set rehearse")
        pcm = self.wav_pcm(target, 110250)
        totals = re.findall(r"set: 2 entries 110250 frames pcm=(\w+)", out)
        self.assertEqual(totals, [self.pcm_hash(pcm)] * 3)
        sections = re.findall(r"set\[\d+\]: .* pcm=(\w+)", out)
        self.assertEqual(sections, [self.pcm_hash(pcm[:88200]), self.pcm_hash(pcm[88200:])] * 3)
        self.assertIn("set: exported 220544 bytes", out)
        one, two = self.root / "one.wav", self.root / "two.wav"
        subprocess.run([BIN / "render", one, "2", first], check=True, capture_output=True)
        subprocess.run([BIN / "render", two, "3", second], check=True, capture_output=True)
        self.assertEqual(pcm, self.wav_pcm(one, 44100) + self.wav_pcm(two, 66150))
        self.assertFalse(Path(str(target) + ".ls-set-pending").exists())
        self.assertEqual(list(self.bank.iterdir()), [])
        # Export while a separate live engine is playing does not consume
        # any of its samples or change its transport/mixer.
        setup = ("preset acid", "drain", "render 4096")
        expected = self.set_export(*setup, "render 4096")
        live = self.set_export(*setup, "set plan studyA7:1", f"set export {self.root / 'isolated.wav'}", "render 4096")
        self.assertEqual(re.findall(r"render: \d+ frames pcm=(\w+)", expected),
                         re.findall(r"render: \d+ frames pcm=(\w+)", live))

    def test_native_set_export_refuses_conflicts_invalid_and_pending(self):
        existing = self.root / "exists.wav"
        existing.write_bytes(b"untouched")
        staged = self.root / "stage.wav"
        pending = Path(str(staged) + ".ls-set-pending")
        pending.mkdir()
        sentinel = pending / "other.txt"
        sentinel.write_bytes(b"keep me")
        missing = self.root / "missing" / "none.wav"
        invalid = self.root / "not-wave.txt"
        no_plan = self.root / "no-plan.wav"
        out = self.set_export(f"set export {no_plan}", "set plan studyA7:1",
                              f"set export {existing}", f"set export {staged}",
                              f"set export {missing}", f"set export {invalid}",
                              "preset acid", "save 1", f"set export {no_plan}", "drain", ok=False)
        self.assertIn("no admitted plan", out)
        self.assertIn("drain FIFO", out)
        self.assertEqual(out.count("choose new .wav"), 4)
        self.assertEqual(existing.read_bytes(), b"untouched")
        self.assertEqual(sentinel.read_bytes(), b"keep me")
        self.assertEqual(list(pending.iterdir()), [sentinel])
        self.assertFalse(staged.exists())
        self.assertFalse(missing.exists())
        self.assertFalse(invalid.exists())
        self.assertFalse(no_plan.exists())
        self.assertFalse(Path(str(existing) + ".ls-set-pending").exists())
        symlink = self.root / "symlink.wav"
        try:
            symlink.symlink_to(existing)
        except (OSError, NotImplementedError):
            return
        self.set_export("set plan studyA7:1", f"set export {symlink}", ok=False)
        self.assertTrue(symlink.is_symlink())
        self.assertEqual(existing.read_bytes(), b"untouched")

    def test_native_set_export_failed_stage_never_publishes_partial_wav(self):
        # POSIX child-only file limit; do not alter parent limits or disk.
        try:
            import resource
            import signal
            limit = resource.RLIMIT_FSIZE
            sig = signal.SIGXFSZ
        except (ImportError, AttributeError):
            self.skipTest("file-size fault injection unavailable")

        def short_write():
            signal.signal(sig, signal.SIG_IGN)
            resource.setrlimit(limit, (1024, 1024))

        target = self.root / "short.wav"
        result = subprocess.run([TOOL, "--ram", "set plan studyA7:1", f"set export {target}"],
                                cwd=self.root, capture_output=True, text=True, preexec_fn=short_write)
        self.assertNotEqual(result.returncode, 0)
        self.assertFalse(target.exists())
        stage = Path(str(target) + ".ls-set-pending")
        partial = stage / "set.wav"
        self.assertTrue(partial.is_file())
        self.assertLessEqual(partial.stat().st_size, 1024)
        self.assertIn("No final was published", result.stderr)
        before = partial.read_bytes()
        self.set_export("set plan studyA7:1", f"set export {target}", ok=False)
        self.assertFalse(target.exists())
        self.assertEqual(partial.read_bytes(), before)

    def test_native_set_export_race_and_duration_limit(self):
        target = self.root / "race.wav"
        commands = [["set plan studyA7:1", f"set export {target}"],
                    ["set plan studyD2:1", f"set export {target}"]]
        processes = [subprocess.Popen([TOOL, "--ram", *cmd], cwd=self.root, stdout=subprocess.PIPE,
                                      stderr=subprocess.PIPE, text=True) for cmd in commands]
        outputs = [p.communicate(timeout=30) for p in processes]
        self.assertEqual(sorted(p.returncode for p in processes), [0, 1])
        winner = next(i for i,p in enumerate(processes) if p.returncode == 0)
        result = outputs[winner][0]
        frames = 37800 if winner == 0 else 38912
        pcm = self.wav_pcm(target, frames)
        self.assertIn(f"set: 1 entries {frames} frames pcm={self.pcm_hash(pcm)}", result)
        self.assertFalse(Path(str(target) + ".ls-set-pending").exists())
        long = self.root / "max.wav"
        out = self.set_export("tempo 40; kick1 808 house1", "stop", "save 1", "drain",
                              "set plan mix1:4 mix1:4 mix1:2", f"set export {long}")
        self.assertIn("set: exported 2646044 bytes", out)
        self.assertIn(f"set: 3 entries 1323000 frames pcm={self.pcm_hash(self.wav_pcm(long,1323000))}", out)

    def test_ram_mixed_fifo_full_cancel_and_conflict(self):
        out = self.ram(*self.captured(), "stop", "drain", "clear", "clear", "clear", "save 1",
                       "sample save 2", "save 2", "tick", "sample retry", "drain",
                       "sample save 3", "sample cancel", "poll", "sample load 2", "drain")
        for token in ("take[2]: queue-full", "session: busy", "session: saved",
                      "take[2]: saved", "take[3]: cancelled", "owner: stale", "take[2]: loaded"):
            self.assertIn(token, out)
        out = self.ram(*self.captured(), "stop", "sample save 1", "drain", "sample reverse",
                       "sample save 1", "drain", ok=False)
        self.assertIn("take[1]: conflict", out)
        out = self.ram("clear", "clear", "clear", "clear", "save 1", "drain", ok=False)
        self.assertIn("session: queue-full", out)
        out = self.ram(*self.captured(), "stop", "sample save 1", "drain", "sample builtin",
                       "preset acid", "sample load 1", "drain", ok=False)
        self.assertIn("take[1]: stop-first", out)

    def test_record_save_and_reopen_through_real_player(self):
        # Save ticket follows stop in exactly the same FIFO.
        out = self.shell(*self.captured(), "stop", "sample save 1", "drain", "sample status")
        self.assertIn("take[1]: saved", out)
        slot = self.bank / "take1.wav"
        expected = self.root / "expected.wav"
        subprocess.run([BIN / "capture-wav", "record", expected, "preset acid"], check=True, capture_output=True)
        self.assertEqual(slot.read_bytes(), expected.read_bytes())
        self.assertFalse((self.bank / "take1.wav.ls-pending").exists())

        # Separate host invocation: slot import drives the actual Player
        # grain/slice factory scenes, not just byte validation.
        for scene in ("study D2", "study D4"):
            with self.subTest(scene=scene):
                builtin = self.shell(scene, "drain", "render 22050")
                loaded = self.shell("sample load 1", "drain", scene, "drain", "render 22050")
                self.assertIn("take[1]: loaded", loaded)
                self.assertNotEqual(re.findall(r"pcm=(\w+)", builtin), re.findall(r"pcm=(\w+)", loaded))
        self.assertEqual(slot.read_bytes(), expected.read_bytes())

    def test_queue_full_retry_without_switching_slot(self):
        out = self.shell(*self.captured(), "stop", "drain",
                         "clear", "clear", "clear", "clear",
                         "sample save 2", "sample save 3", "tick", "sample retry", "drain")
        self.assertIn("take[2]: queue-full", out)
        self.assertIn("take[2]: busy", out)
        self.assertIn("take[2]: saved", out)
        self.assertTrue((self.bank / "take2.wav").exists())
        self.assertFalse((self.bank / "take3.wav").exists())

    def test_cancel_stale_fifo_event_then_reuse(self):
        out = self.shell(*self.captured(), "stop", "drain",
                         "sample save 1", "sample cancel", "poll",
                         "sample save 4", "drain")
        self.assertIn("take[1]: cancel-pending", out)
        self.assertIn("take[1]: cancelled", out)
        self.assertIn("owner: stale", out)
        self.assertIn("take[4]: saved", out)
        self.assertFalse((self.bank / "take1.wav").exists())
        self.assertTrue((self.bank / "take4.wav").exists())

    def test_transport_fifo_order_and_missing_slot(self):
        slot = self.bank / "take1.wav"
        data = fixture(slot)
        out = self.shell("kick1 808 house1", "sample load 1", "drain", ok=False)
        self.assertIn("take[1]: stop-first", out)
        out = self.shell("kick1 808 house1", "stop", "sample load 1", "drain")
        self.assertIn("take[1]: loaded", out)
        self.assertEqual(slot.read_bytes(), data)
        out = self.shell("sample load 4", "sample status", ok=False)
        self.assertIn("take[4]: missing", out)
        self.assertNotIn("owner: take", out)

    def test_existing_slot_and_pending_transaction_not_replaced(self):
        slot = self.bank / "take1.wav"
        previous = fixture(slot)
        out = self.shell(*self.captured(), "stop", "sample save 1", "drain", "sample retry", ok=False)
        self.assertIn("take[1]: conflict", out)
        self.assertIn("take[1]: nothing", out)
        self.assertEqual(slot.read_bytes(), previous)
        pending = self.bank / "take2.wav.ls-pending"
        pending.mkdir()
        sentinel = pending / "notes.txt"
        sentinel.write_text("keep")
        out = self.shell(*self.captured(), "stop", "sample save 2", "drain", "sample retry", ok=False)
        self.assertIn("take[2]: recovery-pending", out)
        self.assertIn("take[2]: nothing", out)
        self.assertEqual(sentinel.read_text(), "keep")
        self.assertFalse((self.bank / "take2.wav").exists())

    def test_slot_grammar_and_symlinks(self):
        external = self.root / "outside.wav"
        previous = fixture(external)
        out = self.shell("sample load ../outside.wav", "sample save 5", "sample load 1;play", ok=False)
        self.assertEqual(out.count(": usage"), 3)
        self.assertEqual(list(self.bank.iterdir()), [])
        slot = self.bank / "take1.wav"
        try:
            slot.symlink_to(external)
        except (OSError, NotImplementedError):
            self.skipTest("Symlinks unavailable")
        out = self.shell("sample load 1", ok=False)
        self.assertIn("take[1]: invalid-take", out)
        out = self.shell(*self.captured(), "stop", "sample save 1", "drain", ok=False)
        self.assertIn("take[1]: conflict", out)
        self.assertTrue(slot.is_symlink())
        self.assertEqual(external.read_bytes(), previous)

    def test_reverse_roundtrip_and_playback(self):
        slot1 = self.bank / "take1.wav"
        original = fixture(slot1)
        out = self.shell("sample load 1", "drain", "sample reverse", "sample save 2", "drain")
        self.assertIn("take[2]: saved", out)
        slot2 = self.bank / "take2.wav"
        transformed = slot2.read_bytes()
        frames = struct.unpack("<8192h", original[44:])
        self.assertEqual(transformed, original[:44] + struct.pack("<8192h", *reversed(frames)))
        self.shell("sample load 2", "drain", "sample reverse", "sample save 3", "drain")
        self.assertEqual((self.bank / "take3.wav").read_bytes(), original)
        for scene in ("study D2", "study D4"):
            a = self.shell("sample load 1", "drain", scene, "drain", "render 22050")
            b = self.shell("sample load 2", "drain", scene, "drain", "render 22050")
            self.assertNotEqual(re.findall(r"pcm=(\w+)", a), re.findall(r"pcm=(\w+)", b))
        # An active voice cannot be edited; the subsequent stopped save
        # therefore still contains the unmodified source.
        self.shell("sample load 1", "drain", "preset acid", "sample reverse",
                   "stop", "sample save 4", "drain")
        self.assertEqual((self.bank / "take4.wav").read_bytes(), original)
        self.assertEqual(slot1.read_bytes(), original)

    def test_trim_and_rotate_keep_every_sample(self):
        slot1 = self.bank / "take1.wav"
        zeros = 64
        samples = [0] * zeros + [1, -32768, 32767] + [900 if i % 2 else -500 for i in range(FRAMES - zeros - 3)]
        original = write_take(slot1, samples)
        out = self.shell("sample load 1", "drain", "sample trim", "sample save 2", "drain")
        self.assertIn("take[2]: saved", out)
        expected = samples[zeros:] + samples[:zeros]
        self.assertEqual((self.bank / "take2.wav").read_bytes(), original[:44] + struct.pack("<8192h", *expected))
        self.shell("sample load 2", "drain", "sample rotate -64", "sample save 3", "drain")
        self.assertEqual((self.bank / "take3.wav").read_bytes(), original)
        self.assertEqual(slot1.read_bytes(), original)

    def test_normalize_explicit_peak_and_native_playback(self):
        slot1 = self.bank / "take1.wav"
        samples = [-5000 if i % 64 < 32 else 2000 for i in range(FRAMES)]
        samples[17] = 0
        original = write_take(slot1, samples)
        self.shell("sample load 1", "drain", "sample normalize", "sample save 2", "drain")
        slot2 = self.bank / "take2.wav"
        target = (32767 * 80 + 50) // 100
        peak = max(map(abs, samples))
        expected = [((abs(v) * target + peak // 2) // peak) * (-1 if v < 0 else 1) for v in samples]
        self.assertEqual(slot2.read_bytes(), original[:44] + struct.pack("<8192h", *expected))
        self.assertEqual(max(map(abs, expected)), target)
        self.shell("sample load 2", "drain", "sample normalize 80", "sample save 3", "drain")
        self.assertEqual((self.bank / "take3.wav").read_bytes(), slot2.read_bytes())
        for scene in ("study D2", "study D4"):
            a = self.shell("sample load 1", "drain", scene, "drain", "render 22050")
            b = self.shell("sample load 2", "drain", scene, "drain", "render 22050")
            self.assertNotEqual(re.findall(r"pcm=(\w+)", a), re.findall(r"pcm=(\w+)", b))
        self.assertEqual(slot1.read_bytes(), original)

    def test_take_edit_failures_leave_source_and_active_take_intact(self):
        slot1 = self.bank / "take1.wav"
        original = write_take(slot1, [0] * 64 + [1] * (FRAMES - 64))
        out = self.shell("sample load 1", "drain", "sample normalize 1", "sample rotate 8192",
                         "sample save 2", "drain")
        self.assertEqual(out.count("owner: Check channel, step and value"), 2)
        self.assertEqual((self.bank / "take2.wav").read_bytes(), original)
        out = self.shell("sample load 1", "drain", "preset acid", "sample trim", "sample rotate 1",
                         "sample normalize", "drain", "stop", "sample save 3", "drain")
        self.assertEqual(out.count("owner: Check channel, step and value"), 3)
        self.assertEqual((self.bank / "take3.wav").read_bytes(), original)
        self.assertEqual(slot1.read_bytes(), original)

    def test_fade_and_read_only_inspection_through_native_owner(self):
        slot1 = self.bank / "take1.wav"
        original = fixture(slot1)
        file_stats = subprocess.run([BIN / "capture-wav", "inspect", slot1], check=True, capture_output=True, text=True).stdout.strip()
        out = self.shell("sample load 1", "drain", "inspect", "sample fade 4096 4096", "sample save 2", "drain", "inspect")
        reports = [line for line in out.splitlines() if line.startswith("inspect: ")]
        self.assertEqual(reports[0], file_stats)
        self.assertIn("first=0 last=0", reports[1])
        slot2 = self.bank / "take2.wav"
        samples = struct.unpack("<8192h", original[44:])
        expected = []
        for i, value in enumerate(samples):
            numerator = min(i, FRAMES-1-i)
            level = (abs(value)*numerator + 4095//2)//4095
            expected.append(level if value >= 0 else -level)
        self.assertEqual(slot2.read_bytes(), original[:44] + struct.pack("<8192h", *expected))
        self.assertEqual(reports[1], subprocess.run([BIN / "capture-wav", "inspect", slot2], check=True, capture_output=True, text=True).stdout.strip())
        for scene in ("study D2", "study D4"):
            a = self.shell("sample load 1", "drain", scene, "drain", "render 22050")
            b = self.shell("sample load 2", "drain", scene, "drain", "render 22050")
            self.assertNotEqual(re.findall(r"pcm=(\w+)", a), re.findall(r"pcm=(\w+)", b))
        self.assertEqual(slot1.read_bytes(), original)

    def test_inspect_and_fade_reject_unsafe_states(self):
        original = fixture(self.bank / "take1.wav")
        self.shell("inspect", ok=False)
        self.shell("sample load 1", "inspect", "drain", ok=False)
        self.shell("sample load 1", "drain", "preset acid", "drain", "inspect", ok=False)
        out = self.shell("sample load 1", "drain", "preset acid", "sample fade 64 128",
                         "stop", "sample save 2", "drain")
        self.assertIn("owner: Check channel, step and value", out)
        self.assertEqual((self.bank / "take2.wav").read_bytes(), original)
        self.assertEqual((self.bank / "take1.wav").read_bytes(), original)

    def test_waveform_fifo_zoom_matches_file_and_preserves_pcm(self):
        slot1 = self.bank / "take1.wav"
        original = fixture(slot1)
        for args, words in (((), "waveform"), (("91","723"), "waveform 91 723"), (("8191","8192"), "waveform 8191 8192")):
            expected = subprocess.run([BIN / "capture-wav", "waveform", slot1, *args], check=True, capture_output=True, text=True).stdout.splitlines()
            output = self.shell("sample load 1", "drain", words)
            actual = [line for line in output.splitlines() if line.startswith(("waveform: ", "bin: "))]
            self.assertEqual(actual, expected)
        self.shell("waveform", ok=False)
        self.shell("sample load 1", "waveform", "drain", ok=False)
        self.shell("sample load 1", "drain", "preset acid", "drain", "waveform", ok=False)
        self.shell("sample load 1", "drain", "waveform 1 1", ok=False)
        self.shell("sample load 1", "drain", "waveform 1 2 extra", ok=False)
        self.shell("sample load 1", "drain", "waveform 32 64", "sample save 2", "drain")
        self.assertEqual((self.bank / "take2.wav").read_bytes(), original)
        self.assertEqual(slot1.read_bytes(), original)

    def test_loop_fifo_tiles_selected_range_and_auditions(self):
        slot1 = self.bank / "take1.wav"
        original = fixture(slot1)
        out = self.shell("sample load 1", "drain", "sample loop 14 1095 32", "sample save 2", "drain")
        self.assertIn("take[2]: saved", out)
        samples = list(struct.unpack("<8192h",original[44:]))
        start,end,fade = 14,1095,32
        period = end-start-fade
        chunk = samples[start:start+period]
        for i in range(fade):
            total = chunk[i]*i + samples[start+period+i]*(fade-1-i)
            chunk[i] = ((abs(total)+(fade-1)//2)//(fade-1)) * (-1 if total<0 else 1)
        expected = [chunk[i%period] for i in range(FRAMES)]
        self.assertEqual((self.bank/"take2.wav").read_bytes(),original[:44]+struct.pack("<8192h",*expected))
        self.assertEqual(slot1.read_bytes(),original)
        out = self.shell("sample load 1", "drain", "preset acid", "sample loop 14 1095 32", "stop", "sample save 3", "drain")
        self.assertIn("owner: Check channel, step and value", out)
        self.assertEqual((self.bank/"take3.wav").read_bytes(),original)
        for scene in ("study D2","study D4"):
            a = self.shell("sample load 1","drain",scene,"drain","render 22050")
            b = self.shell("sample load 2","drain",scene,"drain","render 22050")
            self.assertNotEqual(re.findall(r"pcm=(\w+)",a),re.findall(r"pcm=(\w+)",b))

    def test_cutpoints_fifo_matches_file_and_does_not_mutate(self):
        slot1 = self.bank/"take1.wav"
        original = fixture(slot1)
        expected = subprocess.run([BIN/"capture-wav","cutpoints",slot1,"50","1000","64"],
                                  capture_output=True,text=True,check=True).stdout.splitlines()
        out = self.shell("sample load 1","drain","cutpoints 50 1000","sample save 2","drain")
        actual = [line for line in out.splitlines() if line.startswith(("cutpoints: ","cut-start: ","cut-end: "))]
        self.assertEqual(actual,expected)
        self.assertEqual((self.bank/"take2.wav").read_bytes(),original)
        self.assertEqual(slot1.read_bytes(),original)
        self.shell("cutpoints 50 1000",ok=False)
        self.shell("sample load 1","cutpoints 50 1000","drain",ok=False)
        self.shell("sample load 1","drain","preset acid","drain","cutpoints 50 1000",ok=False)
        self.shell("sample load 1","drain","cutpoints 50 1000 513",ok=False)
        self.shell("sample load 1","drain","cutpoints 50 1000 2 extra",ok=False)

    def test_crop_fifo_retains_original_and_exact_segment(self):
        slot1 = self.bank / "take1.wav"
        original = fixture(slot1)
        out = self.shell("sample load 1", "drain", "sample crop 128 4096 8", "sample save 2", "drain", "inspect")
        self.assertIn("take[2]: saved", out)
        self.assertIn("first=0 last=0", out)
        kept = list(struct.unpack("<8192h", original[44:])[128:4096])
        for i in range(8):
            for j in (i, len(kept)-1-i):
                level = (abs(kept[j])*i + 3)//7
                kept[j] = -level if kept[j] < 0 else level
        expected = kept + [0]*(FRAMES-len(kept))
        self.assertEqual((self.bank / "take2.wav").read_bytes(), original[:44] + struct.pack("<8192h", *expected))
        self.assertEqual(slot1.read_bytes(), original)
        out = self.shell("sample load 1", "drain", "preset acid", "sample crop 128 4096", "stop", "sample save 3", "drain")
        self.assertIn("owner: Check channel, step and value", out)
        self.assertEqual((self.bank / "take3.wav").read_bytes(), original)
        for scene in ("study D2", "study D4"):
            a = self.shell("sample load 1", "drain", scene, "drain", "render 22050")
            b = self.shell("sample load 2", "drain", scene, "drain", "render 22050")
            self.assertNotEqual(re.findall(r"pcm=(\w+)", a), re.findall(r"pcm=(\w+)", b))

    def test_measure_uses_whole_blocks_and_matches_render(self):
        baseline = self.shell("preset acid", "drain", "render 1024")
        measured = self.shell("preset acid", "drain", "measure 1024")
        self.assertEqual(re.findall(r"pcm=(\w+)", baseline), re.findall(r"pcm=(\w+)", measured))
        self.assertIn("frames=1024 blocks=4", measured)
        self.assertRegex(measured, r"mean_us=\d+\.\d+ p99_us=\d+\.\d+ max_us=\d+\.\d+")
        self.assertIn("goal_us=8707 deadline_us=11609", measured)
        self.shell("measure 257", ok=False)
        self.shell("preset acid", "measure 1024", ok=False)

    def test_no_implicit_drain_or_save_on_exit(self):
        self.shell(*self.captured(), "stop", "sample save 1", ok=False)
        self.assertEqual(list(self.bank.iterdir()), [])


if __name__ == "__main__":
    unittest.main()

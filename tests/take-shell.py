#!/usr/bin/env python3
"""Real host slot grammar + FIFO + transactional file backend."""
from pathlib import Path
import re
import csv
import io
import json
import hashlib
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

    def read_set_midi(self, path):
        data = path.read_bytes()
        self.assertEqual(struct.unpack(">4sIHHH", data[:14]), (b"MThd", 6, 0, 1, 960))
        self.assertEqual(struct.unpack(">4sI", data[14:22]), (b"MTrk", len(data) - 22))
        self.assertLessEqual(len(data), 14 + 8 + 8*10 + 32768*7 + 7)
        pos, tick = 22, 0
        events, held = [], set()
        while pos < len(data):
            delta = 0
            for i in range(4):
                value = data[pos]
                pos += 1
                if i == 0:
                    self.assertNotEqual(value, 0x80)
                delta = (delta << 7) | (value & 127)
                if not value & 128:
                    break
            else:
                self.fail("overlong MIDI VLQ")
            tick += delta
            status = data[pos]
            if status == 0xff:
                self.assertFalse(held)  # releases before every scene tempo or EOT
                if data[pos+1] == 0x51:
                    self.assertEqual(data[pos+2], 3)
                    events.append((tick, "tempo", int.from_bytes(data[pos+3:pos+6], "big")))
                    pos += 6
                    continue
                self.assertEqual(data[pos:], bytes((0xff, 0x2f, 0)))
                events.append((tick, "end"))
                pos += 3
                break
            status, a, b = data[pos:pos+3]
            self.assertIn(status & 0xf0, (0x80, 0x90))
            self.assertLessEqual(max(a,b), 127)
            key = (status & 15, a)
            if status & 0xf0 == 0x90 and b:
                self.assertNotIn(key, held); held.add(key)
            else:
                self.assertIn(key, held); held.remove(key)
            events.append((tick,status,a,b))
            pos += 3
        self.assertEqual(pos, len(data))
        self.assertFalse(held)
        self.assertEqual(events[-1][1], "end")
        return events

    def compare_set_midi(self, path, sources):
        expected = []
        start_tick = 0
        counts, hashes = [], []
        for command, frames, bpm in sources:
            result = subprocess.run([BIN / "midi-trace", command, str(frames), "--stop"],
                                    capture_output=True, text=True, check=True)
            rows = list(csv.DictReader(io.StringIO(result.stdout)))
            tempo = (60000000 + bpm // 2) // bpm
            denominator = RATE * tempo
            def tick(frame):
                return start_tick + (frame*960*1000000 + denominator//2)//denominator
            expected.append((start_tick, "tempo", tempo))
            segment = [(tick(int(row["frame"])), int(row["status"]), int(row["data1"]), int(row["data2"]))
                       for row in rows if int(row["status"]) & 0xf0 in (0x80,0x90)]
            expected += segment
            counts.append(len(segment))
            hashes.append(re.search(r"pcm=(\w+)",result.stderr).group(1))
            start_tick = tick(frames)
        expected.append((start_tick,"end"))
        self.assertEqual(self.read_set_midi(path), expected)
        return counts, hashes, start_tick

    def test_native_set_midi_tempo_map_matches_independent_native_trace(self):
        target = self.root / "set edit.mid"
        first = "tempo 137; kick1 808 house1"
        output = self.set_export(first, "stop", "save 1", "drain",
                                 "preset house", "stop", "save 2", "drain",
                                 "set plan mix1:4 studyA7:1 mix2:1", "set rehearse",
                                 "preset dusk", "stop", "save 1", "drain",
                                 f"set export-midi {target}",
                                 f"set export {self.root / 'set audio.wav'}", "set rehearse")
        counts, hashes, end_tick = self.compare_set_midi(target, [
            (first,154511,137), ("study A7",37800,140), ("preset house",42678,124)])
        self.assertEqual((counts, end_tick), ([32,48,60],23040))
        self.assertIn("set: exported MIDI 671 bytes notes=140 tempos=3 end_tick=23040 ppqn=960", output)
        sections = re.findall(r"set\[\d+\]: .* pcm=(\w+)", output)
        self.assertEqual(sections, hashes*4)
        pcm = self.wav_pcm(self.root / "set audio.wav",234989)
        self.assertEqual(re.findall(r"set: 3 entries 234989 frames pcm=(\w+)",output), [self.pcm_hash(pcm)]*4)
        self.assertFalse(Path(str(target)+".ls-set-pending").exists())
        # Deterministic same source rebuild with a second name.
        another = self.root / "second.mid"
        self.set_export(first,"stop","save 1","drain","preset house","stop","save 2","drain",
                        "set plan mix1:4 studyA7:1 mix2:1",f"set export-midi {another}")
        self.assertEqual(target.read_bytes(),another.read_bytes())

    def test_native_set_midi_boundary_order_and_failure_no_publish(self):
        path = self.root / "repeat.mid"
        self.set_export("preset house","stop","save 1","drain","set plan mix1:1 mix1:1",
                        f"set export-midi {path}")
        counts, _, _ = self.compare_set_midi(path,[("preset house",42678,124)]*2)
        events = self.read_set_midi(path)
        boundary = [e for e in events if e[0]==3840]
        marker = next(i for i,e in enumerate(boundary) if e[1]=="tempo")
        # There can be genuine old gate releases exactly at the cue.
        # No stale note remains held when new tempo is written.
        self.assertTrue(any(isinstance(e[1],int) and e[1]&0xf0==0x80 for e in boundary[:marker]))
        self.assertTrue(any(isinstance(e[1],int) and e[1]&0xf0==0x90 and e[3] for e in boundary[marker+1:]))
        self.assertEqual(counts,[60,60])
        original = path.read_bytes()
        empty = self.root / "empty.mid"
        wrong = self.root / "wrong.wav"
        pending = self.root / "stage.mid"
        Path(str(pending)+".ls-set-pending").mkdir()
        out = self.set_export("set plan studyA7:1",f"set export-midi {path}",f"set export-midi {wrong}",
                              f"set export-midi {pending}", "tempo 120; kick1 808 house1","kick1 mute","stop","save 1","drain",
                              "set plan mix1:1",f"set export-midi {empty}",ok=False)
        self.assertEqual(original,path.read_bytes())
        self.assertFalse(empty.exists())
        self.assertFalse(wrong.exists())
        self.assertFalse(pending.exists())
        self.assertIn("no MIDI published",out)
        self.assertEqual(out.count("choose new .mid"),3)

    def test_native_set_midi_max_duration_silent_segment_and_failed_stage(self):
        target = self.root / "max.mid"
        output = self.set_export("tempo 40; kick1 808 house1","stop","save 1","drain",
                                 "set plan mix1:4 mix1:4 mix1:2","set rehearse",f"set export-midi {target}")
        events = self.read_set_midi(target)
        self.assertEqual([e for e in events if e[1]=="tempo"],
                         [(0,"tempo",1500000),(15360,"tempo",1500000),(30720,"tempo",1500000)])
        self.assertEqual(events[-1],(38400,"end"))
        hashes = re.findall(r"set: 3 entries 1323000 frames pcm=(\w+)",output)
        self.assertEqual(hashes,["021953d8"]*2)
        silent = self.root / "silent-first.mid"
        self.set_export("tempo 120; kick1 808 house1","kick1 mute","stop","save 1","drain",
                        "set plan mix1:1 studyA7:1",f"set export-midi {silent}")
        events = self.read_set_midi(silent)
        self.assertEqual(events[:2],[(0,"tempo",500000),(3840,"tempo",428571)])
        # Use the same real atomic writer under a child-only short-write
        # failure. The MIDI final must not become visible.
        try:
            import resource
            import signal
            limit = resource.RLIMIT_FSIZE
            sig = signal.SIGXFSZ
        except (ImportError, AttributeError):
            return
        def limit_file():
            signal.signal(sig,signal.SIG_IGN)
            resource.setrlimit(limit,(64,64))
        short = self.root / "short.mid"
        result = subprocess.run([TOOL,"--ram","set plan studyA7:1",f"set export-midi {short}"],
                                cwd=self.root,capture_output=True,text=True,preexec_fn=limit_file)
        self.assertNotEqual(result.returncode,0)
        self.assertFalse(short.exists())
        stage=Path(str(short)+".ls-set-pending")/"set.mid"
        self.assertTrue(stage.is_file())
        self.assertLessEqual(stage.stat().st_size,64)
        self.assertIn("No final was published",result.stderr)

    def test_native_set_cues_matches_independent_wav_midi_and_snapshot(self):
        first = "tempo 137; kick1 808 house1"
        cue, again = self.root / "edit cues.json", self.root / "again.json"
        wav, midi = self.root / "audio.wav", self.root / "notes.mid"
        output = self.set_export(first,"stop","save 1","drain",
                                 "preset house","stop","save 2","drain",
                                 "set plan mix1:4 studyA7:1 mix2:1","set show",
                                 f"set export-cues {cue}",
                                 "preset dusk","stop","save 1","drain",
                                 f"set export {wav}",f"set export-midi {midi}",f"set export-cues {again}")
        self.assertEqual(cue.read_bytes(),again.read_bytes())
        self.assertLessEqual(cue.stat().st_size,8192)
        self.assertNotIn(str(self.root),cue.read_text())
        data=json.loads(cue.read_text())
        self.assertEqual(set(data),{"schema","sample_rate_hz","midi_ppqn","frames",
                                    "duration_ms_rounded","end_tick","pcm_hash32","segments"})
        self.assertEqual((data["schema"],data["sample_rate_hz"],data["midi_ppqn"]),("littleseed.set-cues.v1",RATE,960))
        self.assertEqual((data["frames"],data["duration_ms_rounded"],data["end_tick"]), (234989,10657,23040))
        pcm=self.wav_pcm(wav,data["frames"])
        self.assertEqual(data["pcm_hash32"],self.pcm_hash(pcm))
        self.assertEqual(re.findall(r"set: 3 entries 234989 frames pcm=(\w+)",output),
                         [data["pcm_hash32"]]*4)
        metadata=re.findall(r"set\[\d+\]: (\w+) bars=\d+ bpm=\d+ start=\d+ end=\d+ bytes=(\d+) source=(\w+)",output)
        self.assertEqual(len(metadata),15)
        self.assertEqual(len(data["segments"]),3)
        start_frame,start_tick=0,0
        tempos=[]
        for i,(seg,source,bpm,bars) in enumerate(zip(data["segments"],["mix1","studyA7","mix2"],[137,140,124],[4,1,1])):
            self.assertEqual(set(seg),{"index","source_ref","source_hash32","snapshot_bytes","bars","bpm","tempo_us_per_quarter",
                                      "start_frame","end_frame_exclusive","duration_frames","start_ms_rounded","end_ms_rounded",
                                      "duration_ms_rounded","start_tick","end_tick","pcm_hash32"})
            self.assertEqual((seg["index"],seg["source_ref"],seg["bpm"],seg["bars"]),(i+1,source,bpm,bars))
            self.assertEqual((seg["source_ref"],str(seg["snapshot_bytes"]),seg["source_hash32"]),metadata[i])
            for j in range(5):
                self.assertEqual((source,str(seg["snapshot_bytes"]),seg["source_hash32"]),metadata[i+3*j])
            frames=(RATE*240*bars+bpm-1)//bpm
            tempo=(60000000+bpm//2)//bpm
            ticks=(frames*960*1000000+(RATE*tempo)//2)//(RATE*tempo)
            end_frame,end_tick=start_frame+frames,start_tick+ticks
            self.assertEqual((seg["start_frame"],seg["end_frame_exclusive"],seg["duration_frames"]),(start_frame,end_frame,frames))
            self.assertEqual((seg["start_tick"],seg["end_tick"],seg["tempo_us_per_quarter"]),(start_tick,end_tick,tempo))
            ms=lambda x:(x*1000+RATE//2)//RATE
            self.assertEqual((seg["start_ms_rounded"],seg["end_ms_rounded"],seg["duration_ms_rounded"]),
                             (ms(start_frame),ms(end_frame),ms(frames)))
            self.assertEqual(seg["pcm_hash32"],self.pcm_hash(pcm[start_frame*2:end_frame*2]))
            tempos.append((start_tick,"tempo",tempo))
            start_frame,start_tick=end_frame,end_tick
        events=self.read_set_midi(midi)
        self.assertEqual([e for e in events if e[1]=="tempo"],tempos)
        self.assertEqual(events[-1],(data["end_tick"],"end"))
        self.assertEqual((start_frame,start_tick),(data["frames"],data["end_tick"]))
        self.assertFalse(Path(str(cue)+".ls-set-pending").exists())

    def test_native_set_cues_silent_max_duration_and_no_overwrite(self):
        cue=self.root/"max.json"
        midi=self.root/"empty.mid"
        no_plan=self.root/"no-plan.json"
        wrong=self.root/"wrong.txt"
        stage=self.root/"stage.json"
        pending=Path(str(stage)+".ls-set-pending")
        pending.mkdir()
        sentinel=pending/"other.txt"
        sentinel.write_bytes(b"intact")
        output=self.set_export(f"set export-cues {no_plan}","tempo 40; kick1 808 house1","kick1 mute","stop","save 1","drain",
                               "set plan mix1:2 mix1:2 mix1:1 mix1:1 mix1:1 mix1:1 mix1:1 mix1:1",
                               f"set export-cues {cue}",f"set export-midi {midi}",
                               f"set export-cues {cue}",f"set export-cues {wrong}",f"set export-cues {stage}",ok=False)
        data=json.loads(cue.read_text())
        self.assertLessEqual(cue.stat().st_size,8192)
        self.assertEqual((data["frames"],data["duration_ms_rounded"],data["end_tick"],len(data["segments"])),
                         (1323000,60000,38400,8))
        self.assertFalse(midi.exists())
        self.assertFalse(no_plan.exists())
        self.assertFalse(wrong.exists())
        self.assertFalse(stage.exists())
        self.assertEqual(sentinel.read_bytes(),b"intact")
        self.assertEqual(output.count("choose new .json"),3)
        self.assertIn("no admitted plan",output)
        self.assertIn("no MIDI published",output)
        self.assertEqual(data["segments"][-1]["end_frame_exclusive"],1323000)
        self.assertEqual(data["segments"][-1]["end_tick"],38400)
        self.assertTrue(all(seg["source_ref"]=="mix1" for seg in data["segments"]))
        original=cue.read_bytes()
        self.set_export("set plan studyA7:1",f"set export-cues {cue}",ok=False)
        self.assertEqual(cue.read_bytes(),original)

    def test_native_set_cues_failed_stage_no_partial_json(self):
        try:
            import resource
            import signal
            limit=resource.RLIMIT_FSIZE
            sig=signal.SIGXFSZ
        except (ImportError,AttributeError):
            self.skipTest("file-size fault injection unavailable")
        def child_limit():
            signal.signal(sig,signal.SIG_IGN)
            resource.setrlimit(limit,(64,64))
        target=self.root/"short.json"
        result=subprocess.run([TOOL,"--ram","set plan studyA7:1",f"set export-cues {target}"],
                              cwd=self.root,capture_output=True,text=True,preexec_fn=child_limit)
        self.assertNotEqual(result.returncode,0)
        self.assertFalse(target.exists())
        partial=Path(str(target)+".ls-set-pending")/"cues.json"
        self.assertTrue(partial.is_file())
        self.assertLessEqual(partial.stat().st_size,64)
        self.assertIn("No final was published",result.stderr)
        before=partial.read_bytes()
        self.set_export("set plan studyA7:1",f"set export-cues {target}",ok=False)
        self.assertEqual(partial.read_bytes(),before)
        self.assertFalse(target.exists())

    def test_slot_info_is_read_only_owner_ack_and_set_metadata(self):
        setup=("tempo 137; kick1 808 house1","stop","save 1","drain","preset house","stop","drain")
        out=self.ram(*setup,"slot info 1","drain","set plan mix1:1","set show","play","drain","render 4096",
                     "stop","drain","slot info 1","drain")
        reports=re.findall(r"slot-info: slot=1 bytes=(\d+) version=(\d+) bpm=(\d+) tracks=(\d+) sample_ref=(\d+) source=(\w+)",out)
        self.assertEqual(len(reports),2)
        self.assertEqual(reports[0],reports[1])
        self.assertEqual(reports[0][1:5],("2","137","1","0"))
        plan=re.search(r"set\[1\]: mix1 bars=1 bpm=137 start=0 end=\d+ bytes=(\d+) source=(\w+)",out)
        self.assertEqual((reports[0][0],reports[0][5]),plan.groups())
        baseline=self.ram(*setup,"play","drain","render 4096")
        self.assertEqual(re.findall(r"render: \d+ frames pcm=(\w+)",out),re.findall(r"render: \d+ frames pcm=(\w+)",baseline))
        denied=self.ram("preset acid","drain","slot info 1","stop","drain","slot info 1",
                        "patch 1 osc 6","save 2","slot info 2","drain","slot info 2","drain",ok=False)
        self.assertIn("slot-info: drain FIFO and stop first",denied)
        self.assertIn("slot-info: missing",denied)
        self.assertRegex(denied,r"slot-info: slot=2 bytes=\d+ version=2 bpm=136 tracks=\d+ sample_ref=1")
        self.assertIn("available only in --ram",self.shell("slot info 1",ok=False))

    def test_slot_info_two_phase_cancel_and_deferred_stop(self):
        setup=("tempo 137; kick1 808 house1","stop","save 1","drain")
        out=self.ram(*setup,"slot info 1","slot cancel","drain","slot info 1","tick",
                     " stop \t","drain","slot info 1","drain","play","drain","render 4096")
        self.assertEqual(out.count("slot-info: cancelled"),2)
        self.assertEqual(out.count("slot-info: slot=1"),1)
        self.assertIn("slot-info: closing",out)
        baseline=self.ram(*setup,"play","drain","render 4096")
        self.assertEqual(re.findall(r"render: \d+ frames pcm=(\w+)",out),
                         re.findall(r"render: \d+ frames pcm=(\w+)",baseline))
        guarded=self.ram(*setup,"slot info 1","play","drain","slot info 1","drain",ok=False)
        self.assertIn("slot-info: drain reservation first",guarded)
        self.assertEqual(guarded.count("slot-info: slot=1"),2)

    @staticmethod
    def mix_rehash(data):
        value=2166136261
        for byte in data:
            value=((value^byte)*16777619)&0xffffffff
        return bytes(data)+struct.pack("<I",value)

    def test_mix_files_exact_cross_process_v2_v1_and_daw_exports(self):
        original=self.root/"original mix.lsm"
        output=self.root/"copy.lsm"
        wav1,mid1,cues1=(self.root/f"before.{s}" for s in ("wav","mid","json"))
        wav2,mid2,cues2=(self.root/f"after.{s}" for s in ("wav","mid","json"))
        setup=("tempo 137; kick1 808 house1","stop","save 1","drain")
        first=self.set_export(*setup,f"mix export 1 {original}","set plan mix1:1","set rehearse",
                              f"set export {wav1}",f"set export-midi {mid1}",f"set export-cues {cues1}")
        raw=original.read_bytes()
        self.assertEqual(raw[:4],b"LSD\x02")
        self.assertEqual(raw,self.mix_rehash(raw[:-4]))
        self.assertIn(f"mix-file: exported slot=1 bytes={len(raw)} version=2 bpm=137 tracks=1 sample_ref=0",first)
        source=re.search(r"mix-file: exported .*source=(\w+)",first).group(1)
        sha=hashlib.sha256(raw).hexdigest()
        self.assertIn(f"source={source} sha256={sha}",first)
        second=self.set_export("stop","drain",f"mix import 1 {original}","slot info 1","drain",
                               f"mix export 1 {output}","set plan mix1:1","set rehearse",
                               f"set export {wav2}",f"set export-midi {mid2}",f"set export-cues {cues2}")
        self.assertRegex(second,rf"mix-file: imported slot=1 bytes={len(raw)} version=2 .*source={source} sha256={sha}")
        self.assertRegex(second,rf"slot-info: slot=1 .*source={source}")
        self.assertEqual(output.read_bytes(),raw)
        self.assertEqual(original.read_bytes(),raw)
        for before,after in ((wav1,wav2),(mid1,mid2),(cues1,cues2)):
            self.assertEqual(before.read_bytes(),after.read_bytes())

        # Synthetic v1-compatible equivalent: default studio v2 tail is
        # bus(7)+8 lanes*(20 base params+8 zero bitmaps)+lock-count(1).
        # This mirrors the existing Session v1 regression; no external file.
        v1=self.root/"legacy.lsm"
        v1copy=self.root/"legacy-copy.lsm"
        legacy=bytearray(raw[:-4-(7+8*(20+8)+1)])
        legacy[3]=1
        v1.write_bytes(self.mix_rehash(legacy))
        legacywav,legacymid=self.root/"legacy.wav",self.root/"legacy.mid"
        out=self.set_export("stop","drain",f"mix import 1 {v1}","slot info 1","drain",
                            f"mix export 1 {v1copy}","set plan mix1:1",
                            f"set export {legacywav}",f"set export-midi {legacymid}")
        self.assertIn(f"mix-file: imported slot=1 bytes={v1.stat().st_size} version=1 bpm=137 tracks=1",out)
        self.assertEqual(v1.read_bytes(),v1copy.read_bytes())
        self.assertEqual(wav1.read_bytes(),legacywav.read_bytes())
        self.assertEqual(mid1.read_bytes(),legacymid.read_bytes())

    def test_mix_files_failure_keeps_slots_plans_and_live_mix(self):
        original=self.root/"source.lsm"
        setup=("tempo 137; kick1 808 house1","stop","save 1","drain")
        self.set_export(*setup,f"mix export 1 {original}")
        raw=original.read_bytes()
        invalids=[]
        # Valid checksum is insufficient: reject invalid range and version.
        invalid=bytearray(raw[:-4]);invalid[3]=3
        invalids.append(self.mix_rehash(invalid))
        invalid=bytearray(raw[:-4]);pos=4
        for _ in range(12): pos+=4+invalid[pos+3]
        invalid[pos]=0 # BPM outside 40..240
        invalids.append(self.mix_rehash(invalid))
        invalids += [raw[:-1],raw[:-1]+bytes([raw[-1]^1]),raw+b"x",b"x"*12289,b""]
        files=[]
        for i,data in enumerate(invalids):
            path=self.root/f"invalid{i}.lsm"
            path.write_bytes(data);files.append(path)
        symlink=self.root/"symlink.lsm"
        try:
            symlink.symlink_to(original);files.append(symlink)
        except (OSError,NotImplementedError):
            pass
        # A FIFO may replace an untrusted path; never block reading it.
        import os
        fifo=self.root/"pipe.lsm"
        if hasattr(os,"mkfifo"):
            os.mkfifo(fifo);files.append(fifo)
        copy=self.root/"copy.lsm"
        commands=[*setup,"set plan mix1:1","set show",f"mix import 1 {original}",
                  *(f"mix import 2 {path}" for path in files),"set show",
                  f"mix import 2 {original}",f"mix export 2 {copy}",
                  "play","drain","render 4096"]
        result=subprocess.run([TOOL,"--ram",*commands],cwd=self.root,capture_output=True,text=True,timeout=20)
        self.assertNotEqual(result.returncode,0,result.stdout+result.stderr)
        out=result.stdout
        self.assertIn("RAM slot occupied",out)
        self.assertEqual(out.count("invalid, unavailable or oversized record"),len(files))
        self.assertEqual(out.count("mix-file: imported slot=2"),1)
        self.assertEqual(copy.read_bytes(),raw)
        plans=re.findall(r"set\[1\]: mix1 .*source=\w+",out)
        self.assertEqual(len(plans),2);self.assertEqual(plans[0],plans[1])
        control=self.set_export(*setup,"play","drain","render 4096")
        self.assertEqual(re.findall(r"render: \d+ frames pcm=(\w+)",out),
                         re.findall(r"render: \d+ frames pcm=(\w+)",control))
        self.set_export("preset acid","drain",f"mix import 1 {original}",ok=False)
        self.set_export("stop",f"mix import 1 {original}","drain",ok=False)
        self.assertIn("available only in --ram",self.shell(f"mix import 1 {original}",ok=False))
        self.assertEqual(original.read_bytes(),raw)
        existing=self.root/"existing.lsm";existing.write_bytes(b"untouched")
        self.set_export(*setup,f"mix export 1 {existing}",ok=False)
        self.assertEqual(existing.read_bytes(),b"untouched")
        if symlink.is_symlink():
            self.set_export(*setup,f"mix export 1 {symlink}",ok=False)
            self.assertTrue(symlink.is_symlink());self.assertEqual(original.read_bytes(),raw)
        pending=self.root/"pending.lsm"
        stage=Path(str(pending)+".ls-mix-pending");stage.mkdir()
        sentinel=stage/"keep";sentinel.write_bytes(b"untouched")
        self.set_export(*setup,f"mix export 1 {pending}",ok=False)
        self.assertFalse(pending.exists());self.assertEqual(sentinel.read_bytes(),b"untouched")
        sample=self.root/"sample-ref.lsm";samplecopy=self.root/"sample-ref-copy.lsm"
        out=self.set_export("preset acid","stop","patch 1 osc 6","save 1","drain",f"mix export 1 {sample}")
        self.assertRegex(out,r"mix-file: exported .*sample_ref=1")
        out=self.set_export("stop","drain",f"mix import 1 {sample}",f"mix export 1 {samplecopy}",
                            "set plan mix1:1",ok=False)
        self.assertRegex(out,r"mix-file: imported .*sample_ref=1")
        self.assertIn("PCM not in session",out)
        self.assertEqual(sample.read_bytes(),samplecopy.read_bytes())

    def test_mix_files_publish_race_and_short_write(self):
        setups=[("tempo 137; kick1 808 house1","stop","save 1","drain"),
                ("tempo 124; kick1 909 house1","stop","save 1","drain")]
        candidates=[]
        for i,setup in enumerate(setups):
            path=self.root/f"candidate{i}.lsm"
            self.set_export(*setup,f"mix export 1 {path}")
            candidates.append(path.read_bytes())
        self.assertNotEqual(candidates[0],candidates[1])
        target=self.root/"race.lsm"
        processes=[subprocess.Popen([TOOL,"--ram",*setup,f"mix export 1 {target}"],
                                    cwd=self.root,stdout=subprocess.PIPE,stderr=subprocess.PIPE,text=True)
                   for setup in setups]
        for p in processes:p.communicate(timeout=20)
        self.assertEqual(sorted(p.returncode for p in processes),[0,1])
        winner=next(i for i,p in enumerate(processes) if p.returncode==0)
        self.assertEqual(target.read_bytes(),candidates[winner])
        self.assertFalse(Path(str(target)+".ls-mix-pending").exists())
        try:
            import resource,signal
            limit=resource.RLIMIT_FSIZE;sig=signal.SIGXFSZ
        except (ImportError,AttributeError):
            self.skipTest("file-size fault injection unavailable")
        def short_write():
            signal.signal(sig,signal.SIG_IGN)
            resource.setrlimit(limit,(64,64))
        failed=self.root/"short.lsm"
        result=subprocess.run([TOOL,"--ram",*setups[0],f"mix export 1 {failed}"],
                              cwd=self.root,capture_output=True,text=True,preexec_fn=short_write)
        self.assertNotEqual(result.returncode,0)
        self.assertFalse(failed.exists());self.assertIn("No final was published",result.stderr)
        partial=Path(str(failed)+".ls-mix-pending")/"mix.lsm"
        self.assertTrue(partial.is_file());self.assertLessEqual(partial.stat().st_size,64)
        old=partial.read_bytes()
        self.set_export(*setups[0],f"mix export 1 {failed}",ok=False)
        self.assertFalse(failed.exists());self.assertEqual(partial.read_bytes(),old)

    @staticmethod
    def factory_record(index):
        # Independently extract generated factory byte strings, not the
        # recipe tool's own SHA implementation or a re-saved approximation.
        records=re.findall(r'(?:\\x[0-9a-f]{2})+(?:"\n"(?:\\x[0-9a-f]{2})+)*',
                           (BIN/"factory_data.h").read_text())
        assert len(records)==104
        return bytes.fromhex("".join(re.findall(r"\\x([0-9a-f]{2})",records[index])))

    def test_set_recipe_cross_process_exact_sha_v1_v2_and_order(self):
        first,second=self.root/"first.lsm",self.root/"second-v2.lsm"
        legacy=self.root/"second-v1.lsm"
        self.set_export("tempo 137; kick1 808 house1","stop","save 1","drain",f"mix export 1 {first}",
                        "preset empty","tempo 124; kick1 808 house1","stop","save 2","drain",f"mix export 2 {second}")
        raw1,raw2=first.read_bytes(),second.read_bytes()
        v1=bytearray(raw2[:-4-(7+8*(20+8)+1)]);v1[3]=1
        legacy.write_bytes(self.mix_rehash(v1));rawv1=legacy.read_bytes()
        recipe,copy=self.root/"concert.lsset",self.root/"copy.lsset"
        before=[self.root/f"before.{ext}" for ext in ("wav","mid","json")]
        after=[self.root/f"after.{ext}" for ext in ("wav","mid","json")]
        setup=("stop","drain",f"mix import 1 {first}",f"mix import 2 {legacy}")
        outputs=lambda paths:(f"set export {paths[0]}",f"set export-midi {paths[1]}",f"set export-cues {paths[2]}")
        old=self.set_export(*setup,"set plan mix1:1 studyA7:1 mix2:2 mix1:1",f"set export-recipe {recipe}",
                            *outputs(before))
        self.assertIn("4 entries",old)
        factory=self.factory_record(66) # study A7
        entries=[("mix1",1,raw1),("studyA7",1,factory),("mix2",2,rawv1),("mix1",1,raw1)]
        expected="LSSET1\n"+"".join(f"{ref} {bars} {len(data)} {hashlib.sha256(data).hexdigest()}\n"
                                     for ref,bars,data in entries)
        self.assertEqual(recipe.read_bytes(),expected.encode("ascii"))
        current=self.set_export(*setup,"preset dusk","stop","drain",f"set import-recipe {recipe}",
                                f"set export-recipe {copy}",*outputs(after),"play","drain","render 4096")
        self.assertIn("set recipe: ready",current)
        self.assertEqual(recipe.read_bytes(),copy.read_bytes())
        for one,two in zip(before,after):self.assertEqual(one.read_bytes(),two.read_bytes())
        self.assertEqual(first.read_bytes(),raw1);self.assertEqual(legacy.read_bytes(),rawv1)
        baseline=self.set_export("preset dusk","stop","play","drain","render 4096")
        self.assertEqual(re.findall(r"render: \d+ frames pcm=(\w+)",current),
                         re.findall(r"render: \d+ frames pcm=(\w+)",baseline))
        # Same sounding v2 source is still NOT the exact admitted v1 bytes.
        stale=self.set_export("stop","drain",f"mix import 1 {first}",f"mix import 2 {second}",
                              f"set import-recipe {recipe}",ok=False)
        self.assertIn("source bytes do not match recipe",stale)
        self.assertIn(f"entry=3 ref=mix2 expected_bytes={len(rawv1)} expected_sha256={hashlib.sha256(rawv1).hexdigest()} "
                      f"actual_bytes={len(raw2)} actual_sha256={hashlib.sha256(raw2).hexdigest()}",stale)

    def test_set_recipe_stale_invalid_missing_and_atomic_plan(self):
        first=self.root/"source.lsm";recipe=self.root/"original.lsset"
        setup=("tempo 137; kick1 808 house1","stop","save 1","drain")
        self.set_export(*setup,f"mix export 1 {first}","set plan mix1:1 studyA7:1",f"set export-recipe {recipe}")
        raw=recipe.read_bytes();rows=raw.decode("ascii").splitlines()
        line=rows[1].split(" ");other=rows[2].split(" ")
        tampered=[]
        # Strict grammar: no missing/unsupported version, path references,
        # noncanonical whitespace/number/hash, trailing/extra lines or >8.
        tampered.extend([b"",b"LSSET2\n"+raw.split(b"\n",1)[1],raw[:-1],raw+b"\n",
                         raw.replace(b"\n",b"\r\n"),raw+b"x"*800,
                         ("LSSET1\n"+(rows[1]+"\n")*9).encode(),
                         raw.replace(b"mix1",b"../source.lsm"),raw.replace(b"mix1 ",b"mix1  "),
                         raw.replace(b"mix1 1 ",b"mix1 0 "),raw.replace(b"mix1 1 ",b"mix1 5 "),
                         raw.replace(b"mix1 1 ",b"mix1 01 "),
                         raw.replace(line[3].encode(),line[3].upper().encode()),
                         ("LSSET1\n"+rows[1]+" extra\n").encode()])
        paths=[]
        for i,data in enumerate(tampered):
            path=self.root/f"bad{i}.lsset";path.write_bytes(data);paths.append(path)
        stale=self.root/"stale.lsset"
        changed=other.copy();changed[3]="0"*64
        stale.write_text("LSSET1\n"+rows[1]+"\n"+" ".join(changed)+"\n")
        duplicate=self.root/"duplicate-stale.lsset"
        changed=line.copy();changed[3]="0"*64
        duplicate.write_text("LSSET1\n"+rows[1]+"\n"+" ".join(changed)+"\n")
        wrongsize=self.root/"wrong-size.lsset"
        changed=line.copy();changed[2]=str(int(changed[2])+1)
        wrongsize.write_text("LSSET1\n"+" ".join(changed)+"\n"+rows[2]+"\n")
        missing=self.root/"missing.lsset";missing.write_bytes(raw.replace(b"mix1",b"mix4"))
        # Even an identically named local .lsm is not loaded implicitly.
        (self.root/"mix4.lsm").write_bytes(first.read_bytes())
        symlink=self.root/"symlink.lsset"
        try:
            symlink.symlink_to(recipe);paths.append(symlink)
        except (OSError,NotImplementedError): pass
        import os
        fifo=self.root/"pipe.lsset"
        if hasattr(os,"mkfifo"):os.mkfifo(fifo);paths.append(fifo)
        # Existing plan fingerprint must survive every failed admission.
        commands=["stop","drain",f"mix import 1 {first}","set plan studyA8:1","set show",
                  *(f"set import-recipe {path}" for path in paths),f"set import-recipe {stale}",
                  f"set import-recipe {duplicate}",f"set import-recipe {wrongsize}",
                  f"set import-recipe {missing}","set show",
                  f"set import-recipe {recipe}","set show"]
        result=subprocess.run([TOOL,"--ram",*commands],cwd=self.root,capture_output=True,text=True,timeout=20)
        self.assertNotEqual(result.returncode,0,result.stdout+result.stderr)
        out=result.stdout;old=re.findall(r"set\[1\]: studyA8 .*source=\w+",out)
        self.assertEqual(len(old),2);self.assertEqual(old[0],old[1])
        self.assertEqual(out.count("source bytes do not match recipe"),3)
        fraw=self.factory_record(66)
        mixraw=first.read_bytes();mixsha=hashlib.sha256(mixraw).hexdigest()
        self.assertIn(f"entry=2 ref=studyA7 expected_bytes={len(fraw)} expected_sha256={'0'*64} "
                      f"actual_bytes={len(fraw)} actual_sha256={hashlib.sha256(fraw).hexdigest()}",out)
        self.assertIn(f"entry=2 ref=mix1 expected_bytes={len(mixraw)} expected_sha256={'0'*64} "
                      f"actual_bytes={len(mixraw)} actual_sha256={mixsha}",out)
        self.assertIn(f"entry=1 ref=mix1 expected_bytes={len(mixraw)+1} expected_sha256={mixsha} "
                      f"actual_bytes={len(mixraw)} actual_sha256={mixsha}",out)
        self.assertIn("source missing or not admitted",out)
        self.assertIn(f"entry=1 ref=mix4 reason=missing mix slot expected_bytes={len(mixraw)} expected_sha256={mixsha}",out)
        self.assertIn("entry=9 malformed or over-limit row",out)
        self.assertEqual(out.count("set recipe: ready"),1)
        self.assertIn("set[1]: mix1",out);self.assertIn("set[2]: studyA7",out)
        # Same length, different saved bytes after plan admission; export
        # must use the admitted snapshot, not the newly overwritten slot.
        snapshot=self.root/"snapshot.lsset";changedmix=self.root/"changed.lsm"
        out=self.set_export(*setup,"set plan mix1:1 studyA7:1","tempo 124; kick1 808 house1",
                            "stop","save 1","drain",f"mix export 1 {changedmix}",f"set export-recipe {snapshot}",
                            f"set import-recipe {snapshot}","set show",ok=False)
        self.assertEqual(snapshot.read_bytes(),raw)
        self.assertEqual(len(changedmix.read_bytes()),len(first.read_bytes()))
        self.assertNotEqual(changedmix.read_bytes(),first.read_bytes())
        self.assertIn("source bytes do not match recipe",out)
        self.assertIn(f"entry=1 ref=mix1 expected_bytes={len(first.read_bytes())} "
                      f"expected_sha256={hashlib.sha256(first.read_bytes()).hexdigest()} "
                      f"actual_bytes={len(changedmix.read_bytes())} actual_sha256={hashlib.sha256(changedmix.read_bytes()).hexdigest()}",out)
        self.assertIn("set[1]: mix1 bars=1 bpm=137",out)
        self.assertEqual(recipe.read_bytes(),raw)
        self.set_export("set plan studyA7:1",f"set export-recipe {recipe}",ok=False)
        if symlink.is_symlink():
            self.set_export("set plan studyA7:1",f"set export-recipe {symlink}",ok=False)
            self.assertTrue(symlink.is_symlink())
        self.assertEqual(recipe.read_bytes(),raw)
        self.assertIn("available only in --ram",self.shell(f"set import-recipe {recipe}",ok=False))
        # Explicitly repeated references with distinct bars remain valid.
        repeated=self.root/"repeated.lsset"
        self.set_export("set plan studyA7:1 studyA7:2",f"set export-recipe {repeated}")
        out=self.set_export(f"set import-recipe {repeated}","set show")
        self.assertIn("set[1]: studyA7 bars=1",out);self.assertIn("set[2]: studyA7 bars=2",out)

    def test_set_recipe_recovery_diagnostic_admission_reasons(self):
        sample,empty=self.root/"sample.lsm",self.root/"empty.lsm"
        self.set_export("preset acid","stop","patch 1 osc 6","save 1","drain",f"mix export 1 {sample}",
                        "preset empty","stop","save 2","drain",f"mix export 2 {empty}")
        def row(ref,record):
            return f"{ref} 1 {len(record)} {hashlib.sha256(record).hexdigest()}\n"
        factory=self.factory_record(66)
        first=row("studyA7",factory)
        badsample=self.root/"sample.lsset"
        badsample.write_text("LSSET1\n"+first+row("mix1",sample.read_bytes()))
        badclock=self.root/"clock.lsset"
        badclock.write_text("LSSET1\n"+first+row("mix2",empty.read_bytes()))
        unknown=self.root/"unknown.lsset"
        unknown.write_text("LSSET1\n"+first+row("studyZ9",factory))
        malformed=self.root/"malformed.lsset"
        malformed.write_text("LSSET1\n"+first+"../private-source.lsm 1 551 "+"0"*64+"\n")
        out=self.set_export("stop","drain",f"mix import 1 {sample}",f"mix import 2 {empty}",
                            "set plan studyA8:1","set show",f"set import-recipe {badsample}",
                            f"set import-recipe {badclock}",f"set import-recipe {unknown}",
                            f"set import-recipe {malformed}","set show",ok=False)
        for ref,path,reason in (("mix1",sample,"saved mix has sample reference; PCM not in session"),
                                ("mix2",empty,"source has no sequencer clock")):
            record=path.read_bytes()
            self.assertIn(f"entry=2 ref={ref} reason={reason} expected_bytes={len(record)} "
                          f"expected_sha256={hashlib.sha256(record).hexdigest()}",out)
        self.assertIn("entry=2 ref=studyZ9 reason=unknown or invalid source reference",out)
        self.assertIn("entry=2 malformed or over-limit row",out)
        self.assertNotIn("private-source.lsm",out)
        old=re.findall(r"set\[1\]: studyA8 .*source=\w+",out)
        self.assertEqual(len(old),2);self.assertEqual(old[0],old[1])
        self.assertEqual(out.count("source missing or not admitted"),3)

    def test_original_exercise_recipe_rebuild_preserves_prior_plan(self):
        # Both records are newly generated original repeated-pitch tests.
        # A recipe is not a snapshot; changing source bytes must refuse.
        old=self.root/"old.lsset";new=self.root/"new.lsset";mix=self.root/"new.lsm"
        before=self.root/"before.wav";after=self.root/"after.wav"
        out=self.set_export("lead(subculture)","stop","save 1","drain","set plan mix1:1",
                            f"set export-recipe {old}","set show",
                            "preset empty","lead(subculture_alt)","stop","save 1","drain",
                            f"set import-recipe {old}","set show","set plan mix1:1",
                            f"set export-recipe {new}",f"mix export 1 {mix}",f"set export {before}",ok=False)
        self.assertIn("set recipe: source bytes do not match recipe",out)
        self.assertIn("entry=1 ref=mix1",out)
        oldshows=re.findall(r"set\[1\]: mix1 .*source=\w+",out)
        self.assertGreaterEqual(len(oldshows),2);self.assertEqual(oldshows[0],oldshows[1])
        self.assertNotEqual(old.read_bytes(),new.read_bytes())
        reopened=self.set_export("stop","drain",f"mix import 1 {mix}",f"set import-recipe {new}",
                                 f"set export {after}")
        self.assertIn("set recipe: ready",reopened)
        self.assertEqual(before.read_bytes(),after.read_bytes())

    def test_set_recipe_no_replace_race_short_write_and_bounds(self):
        target=self.root/"race.lsset"
        plans=["set plan studyA7:1","set plan studyA8:1"]
        processes=[subprocess.Popen([TOOL,"--ram",plan,f"set export-recipe {target}"],
                                    cwd=self.root,stdout=subprocess.PIPE,stderr=subprocess.PIPE,text=True) for plan in plans]
        for p in processes:p.communicate(timeout=20)
        self.assertEqual(sorted(p.returncode for p in processes),[0,1])
        winner=next(i for i,p in enumerate(processes) if p.returncode==0)
        self.assertIn(plans[winner].split()[2].split(":")[0].encode(),target.read_bytes())
        self.assertFalse(Path(str(target)+".ls-recipe-pending").exists())
        maximum=self.root/"max.lsset"
        self.set_export("set plan "+" ".join(["studyA7:1"]*8),f"set export-recipe {maximum}")
        self.assertLessEqual(maximum.stat().st_size,719)
        self.assertIn("set[8]: studyA7",self.set_export(f"set import-recipe {maximum}","set show"))
        pending=self.root/"pending.lsset"
        stage=Path(str(pending)+".ls-recipe-pending");stage.mkdir()
        sentinel=stage/"keep";sentinel.write_bytes(b"untouched")
        self.set_export(plans[0],f"set export-recipe {pending}",ok=False)
        self.assertFalse(pending.exists());self.assertEqual(sentinel.read_bytes(),b"untouched")
        try:
            import resource,signal
            limit=resource.RLIMIT_FSIZE;sig=signal.SIGXFSZ
        except (ImportError,AttributeError):
            self.skipTest("file-size fault injection unavailable")
        def short_write():
            signal.signal(sig,signal.SIG_IGN);resource.setrlimit(limit,(32,32))
        failed=self.root/"short.lsset"
        result=subprocess.run([TOOL,"--ram",plans[0],f"set export-recipe {failed}"],
                              cwd=self.root,capture_output=True,text=True,preexec_fn=short_write)
        self.assertNotEqual(result.returncode,0);self.assertFalse(failed.exists())
        self.assertIn("No final was published",result.stderr)
        partial=Path(str(failed)+".ls-recipe-pending")/"set.lsset"
        self.assertTrue(partial.is_file());self.assertLessEqual(partial.stat().st_size,32)
        before=partial.read_bytes()
        self.set_export(plans[0],f"set export-recipe {failed}",ok=False)
        self.assertEqual(partial.read_bytes(),before);self.assertFalse(failed.exists())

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

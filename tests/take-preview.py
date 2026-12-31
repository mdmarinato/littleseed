#!/usr/bin/env python3
"""Real Player preview of synthetic PCM, original and destination safety."""
from pathlib import Path
import math
import re
import signal
import struct
import subprocess
import tempfile
import unittest
import wave

try:
    import resource
except ImportError:
    resource = None

BIN = Path(__file__).resolve().parents[1] / "build"
TOOL = BIN / "take-preview"
RATE = 22050
FRAMES = 2 * RATE


def pcm_hash(data):
    value = 2166136261
    for sample in struct.unpack(f"<{len(data)//2}H", data):
        value = ((value ^ sample) * 16777619) & 0xffffffff
    return f"{value:08x}"


class Preview(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.root = Path(self.tmp.name)
        self.src = self.root / "take1.wav"
        self.out = self.root / "preview.wav"
        self.stage = self.root / "preview.wav.ls-preview-pending"
        with wave.open(str(self.src), "wb") as file:
            file.setparams((1, 2, RATE, 8192, "NONE", "not compressed"))
            samples = [0]*512 + [12000 if (i//128)%2 else -15000 for i in range(7680)]
            file.writeframes(struct.pack("<8192h", *samples))
        self.original = self.src.read_bytes()

    def tearDown(self):
        self.tmp.cleanup()

    def preview(self, mode, *edits, target=None, ok=True, **kwargs):
        path = target or self.out
        result = subprocess.run([TOOL, self.src, path, mode, *edits], capture_output=True, text=True, **kwargs)
        self.assertEqual(result.returncode == 0, ok, result.stdout + result.stderr)
        self.assertEqual(self.src.read_bytes(), self.original)
        if not ok:
            return result
        self.assertFalse(Path(str(path)+".ls-preview-pending").exists())
        with wave.open(str(path), "rb") as file:
            self.assertEqual((file.getnchannels(),file.getsampwidth(),file.getframerate(),file.getnframes()),
                             (1,2,RATE,FRAMES))
            data = file.readframes(FRAMES)
            self.assertEqual(len(data), 2*FRAMES)
            self.assertGreater(max(map(abs, struct.unpack(f"<{FRAMES}h", data))), 100)
            return data

    def shell_hash(self, scene, *edits):
        cmd = [BIN/"take-shell", self.root, "sample load 1", "drain", *edits, scene, "drain", "render 44100"]
        result = subprocess.run(cmd, capture_output=True, text=True, check=True)
        return re.search(r"pcm=(\w+)", result.stdout).group(1)

    def test_actual_player_paths_and_determinism(self):
        modes = {}
        for mode, scene in (("grain", "study D2"), ("slice", "study D4")):
            a = self.preview(mode, target=self.root/f"{mode}-a.wav")
            b = self.preview(mode, target=self.root/f"{mode}-b.wav")
            self.assertEqual(a, b)
            self.assertEqual(pcm_hash(a), self.shell_hash(scene))
            modes[mode] = a
        self.assertNotEqual(modes["grain"], modes["slice"])
        # Regular two-second preview is not eligible for canonical slot import.
        rejected = subprocess.run([BIN/"capture-wav", "inspect", self.root/"grain-a.wav"], capture_output=True)
        self.assertNotEqual(rejected.returncode, 0)
        self.assertFalse(rejected.stdout)

    def test_edit_preview_matches_persisted_edit_and_owner(self):
        edits = ("sample crop 512 4096 32", "sample reverse", "sample normalize 80")
        expected = self.root / "edited.wav"
        subprocess.run([BIN/"capture-wav", "edit", self.src, expected, *edits], check=True, capture_output=True)
        for mode, scene in (("grain", "study D2"), ("slice", "study D4")):
            original = self.preview(mode, target=self.root/f"{mode}-original.wav")
            edited = self.preview(mode, *edits, target=self.root/f"{mode}-edited.wav")
            out = self.root/f"{mode}-persisted.wav"
            subprocess.run([TOOL, expected, out, mode], check=True, capture_output=True)
            with wave.open(str(out), "rb") as file:
                self.assertEqual(file.readframes(FRAMES), edited)
            self.assertEqual(pcm_hash(edited), self.shell_hash(scene, *edits))
            self.assertNotEqual(edited, original)

    def test_loop_preview_matches_canonical_edit(self):
        edit = "sample loop 512 4096 96"
        expected = self.root/"loop.wav"
        subprocess.run([BIN/"capture-wav", "edit", self.src, expected, edit], check=True, capture_output=True)
        for mode, scene in (("grain","study D2"),("slice","study D4")):
            original = self.preview(mode,target=self.root/f"{mode}-orig.wav")
            edited = self.preview(mode,edit,target=self.root/f"{mode}-loop.wav")
            out = self.root/f"{mode}-saved.wav"
            subprocess.run([TOOL, expected, out, mode], check=True, capture_output=True)
            with wave.open(str(out),"rb") as file:
                self.assertEqual(file.readframes(FRAMES),edited)
            self.assertEqual(pcm_hash(edited),self.shell_hash(scene,edit))
            self.assertNotEqual(original,edited)
        self.preview("grain","sample loop 0 8 1",ok=False)
        self.assertFalse(self.out.exists())
        self.assertFalse(self.stage.exists())

    def comparison(self, mode, *edits, target=None, ok=True, **kwargs):
        path = target or self.out
        result = subprocess.run([TOOL, self.src, path, mode, "--ab", *edits], capture_output=True, text=True, **kwargs)
        self.assertEqual(result.returncode == 0, ok, result.stdout + result.stderr)
        self.assertEqual(self.src.read_bytes(),self.original)
        if not ok:
            self.assertFalse(any(line.startswith("ab-") for line in result.stdout.splitlines()))
            return result
        self.assertFalse(Path(str(path)+".ls-preview-pending").exists())
        gap = RATE//4
        self.assertIn(f"original=[0,{FRAMES}) silence=[{FRAMES},{FRAMES+gap}) edited=[{FRAMES+gap},{2*FRAMES+gap})", result.stdout)
        with wave.open(str(path),"rb") as file:
            self.assertEqual((file.getnchannels(),file.getsampwidth(),file.getframerate(),file.getnframes()),
                             (1,2,RATE,2*FRAMES+gap))
            a = file.readframes(FRAMES)
            self.assertEqual(file.readframes(gap),bytes(gap*2))
            b = file.readframes(FRAMES)
            self.assertEqual(file.readframes(1),b"")
        # Independent PCM measurements: exclude the separator, use the
        # signed samples actually written to the two matched sections.
        levels = {}
        arrays = [struct.unpack(f"<{FRAMES}h", data) for data in (a,b)]
        parsed = {line.split(":")[0]: dict(v.split("=") for v in line.split(": ",1)[1].split())
                  for line in result.stdout.splitlines() if line.startswith("ab-")}
        self.assertEqual(set(parsed),{"ab-a","ab-b","ab-diff"})
        for name, values in zip(("ab-a","ab-b"),arrays):
            stats = parsed[name]
            peak = max(map(abs,values))
            energy = sum(v*v for v in values)
            levels[name] = energy
            rms = math.sqrt(energy/FRAMES)
            for key, expected in (("frames",FRAMES),("peak",peak),("sum_squares",energy),
                                  ("full_scale",sum(abs(v)>=32767 for v in values))):
                self.assertEqual(int(stats[key]),expected)
            self.assertAlmostEqual(float(stats["rms"]),rms,delta=0.00051)
            for key, value in (("peak_dbfs",peak),("rms_dbfs",rms)):
                if value:
                    self.assertAlmostEqual(float(stats[key]),20*math.log10(value/32768),delta=0.00051)
                else:
                    self.assertEqual(float(stats[key]),-math.inf)
        diff = [y-x for x,y in zip(*arrays)]
        energy = sum(v*v for v in diff)
        stats = parsed["ab-diff"]
        for key, expected in (("frames",FRAMES),("changed",sum(v!=0 for v in diff)),
                              ("peak",max(map(abs,diff))),("sum_squares",energy)):
            self.assertEqual(int(stats[key]),expected)
        self.assertAlmostEqual(float(stats["rms"]),math.sqrt(energy/FRAMES),delta=0.00051)
        self.assertAlmostEqual(float(stats["rms_delta_db"]),10*math.log10(levels["ab-b"]/levels["ab-a"]),delta=0.00051)
        return a,b

    def test_exact_extrema_and_silence_stats(self):
        result = subprocess.run([BIN/"preview-stats-test"],capture_output=True,text=True,check=True)
        lines = [dict(v.split("=") for v in line.split(": ",1)[1].split())
                 for line in result.stdout.splitlines() if line.startswith("ab-diff:")]
        self.assertEqual([line["rms_delta_db"] for line in lines],["0.000","undefined","inf","-inf"])
        self.assertEqual(int(lines[0]["peak"]),65535)
        self.assertEqual(int(lines[0]["sum_squares"]),2*65535**2+4)
        self.assertEqual(int(lines[1]["changed"]),0)
        self.assertEqual(float(lines[1]["rms"]),0)

    def test_ab_exact_independent_sections_and_noop(self):
        edits = ("sample loop 512 4096 64", "sample reverse")
        saved = self.root/"edited-take.wav"
        subprocess.run([BIN/"capture-wav","edit",self.src,saved,*edits],check=True,capture_output=True)
        for mode, scene in (("grain","study D2"),("slice","study D4")):
            a,b = self.comparison(mode,*edits,target=self.root/f"{mode}-ab.wav")
            self.assertEqual(a,self.preview(mode,target=self.root/f"{mode}-original.wav"))
            self.assertEqual(b,self.preview(mode,*edits,target=self.root/f"{mode}-edited.wav"))
            persisted = self.root/f"{mode}-persisted-ab-check.wav"
            subprocess.run([TOOL,saved,persisted,mode],check=True,capture_output=True)
            with wave.open(str(persisted),"rb") as file:
                self.assertEqual(file.readframes(FRAMES),b)
            self.assertEqual(pcm_hash(a),self.shell_hash(scene))
            self.assertEqual(pcm_hash(b),self.shell_hash(scene,*edits))
            self.assertNotEqual(a,b)
            repeat = self.comparison(mode,*edits,target=self.root/f"{mode}-repeat.wav")
            self.assertEqual(repeat,(a,b))
            noop = self.comparison(mode,"sample loop 0 8192",target=self.root/f"{mode}-noop.wav")
            self.assertEqual(noop[0],noop[1])
            self.assertEqual(noop[0],a)
            rejected = subprocess.run([BIN/"capture-wav","inspect",self.root/f"{mode}-ab.wav"],capture_output=True)
            self.assertNotEqual(rejected.returncode,0)
            self.assertFalse(rejected.stdout)

    def test_ab_failures_preserve_original_and_destination(self):
        for edits in ((), ("sample reverse","sample crop 9 3"), ("sample builtin",), ("sample loop 0 8 2;stop",), ("--ab",)):
            self.comparison("grain",*edits,ok=False)
            self.assertFalse(self.out.exists())
            self.assertFalse(self.stage.exists())
        self.comparison("grain","sample reverse",target=self.src,ok=False)
        self.out.write_bytes(b"keep")
        self.comparison("slice","sample reverse",ok=False)
        self.assertEqual(self.out.read_bytes(),b"keep")
        self.out.unlink()
        self.stage.mkdir()
        sentinel = self.stage/"notes"
        sentinel.write_bytes(b"keep")
        self.comparison("slice","sample reverse",ok=False)
        self.assertEqual(sentinel.read_bytes(),b"keep")
        self.assertFalse(self.out.exists())

    @unittest.skipIf(resource is None or not hasattr(resource,"RLIMIT_FSIZE"),"POSIX file limit unavailable")
    def test_ab_failed_second_half_never_published(self):
        def limit():
            signal.signal(signal.SIGXFSZ,signal.SIG_IGN)
            resource.setrlimit(resource.RLIMIT_FSIZE,(100000,100000))
        self.comparison("grain","sample reverse",ok=False,preexec_fn=limit)
        self.assertFalse(self.out.exists())
        pending = self.stage/"preview.wav"
        data = pending.read_bytes()
        self.assertGreater(len(data),44+2*(FRAMES+RATE//4))
        self.assertLess(len(data),44+2*(2*FRAMES+RATE//4))
        self.comparison("slice","sample reverse",ok=False)
        self.assertEqual(pending.read_bytes(),data)
        self.assertFalse(self.out.exists())

    def test_rejected_edits_and_paths_never_open_output(self):
        for args in (("bad-mode",), ("grain", "sample reverse", "sample crop 4 2"),
                     ("grain", "sample reverse", "preset acid"), ("slice", "sample builtin"),
                     ("slice", "sample fade 1 1;stop")):
            self.preview(*args, ok=False)
            self.assertFalse(self.out.exists())
            self.assertFalse(self.stage.exists())
        self.preview("grain", target=self.src, ok=False)
        self.out.write_bytes(b"keep")
        self.preview("grain", ok=False)
        self.assertEqual(self.out.read_bytes(), b"keep")
        self.out.unlink()
        self.stage.mkdir()
        sentinel = self.stage/"notes.txt"
        sentinel.write_text("keep")
        self.preview("slice", ok=False)
        self.assertEqual(sentinel.read_text(), "keep")
        self.assertFalse(self.out.exists())

    def test_concurrent_no_replace_publication(self):
        expected = self.preview("grain", target=self.root/"expected.wav")
        one = subprocess.Popen([TOOL, self.src, self.out, "grain"], stdout=subprocess.PIPE, stderr=subprocess.PIPE)
        two = subprocess.Popen([TOOL, self.src, self.out, "grain"], stdout=subprocess.PIPE, stderr=subprocess.PIPE)
        one.communicate(timeout=10); two.communicate(timeout=10)
        self.assertEqual(sorted((one.returncode, two.returncode)), [0, 1])
        with wave.open(str(self.out), "rb") as file:
            self.assertEqual(file.readframes(FRAMES), expected)
        self.assertEqual(self.src.read_bytes(), self.original)
        # The losing writer may have reserved a new stage after the winner
        # cleaned up. Its verified stage is intentionally retained if link
        # publication then fails; the final still must not be replaced.
        if self.stage.exists():
            self.assertEqual((self.stage/"preview.wav").read_bytes(), self.out.read_bytes())

    def test_malformed_source_and_symlink_conflict(self):
        malformed = self.root/"broken.wav"
        malformed.write_bytes(self.original[:-1])
        result = subprocess.run([TOOL, malformed, self.out, "grain"], capture_output=True)
        self.assertNotEqual(result.returncode, 0)
        self.assertFalse(self.out.exists())
        self.assertFalse(self.stage.exists())
        try:
            self.out.symlink_to(self.src)
        except (OSError, NotImplementedError):
            self.skipTest("Symlinks unavailable")
        self.preview("grain", ok=False)
        self.assertTrue(self.out.is_symlink())

    @unittest.skipIf(resource is None or not hasattr(resource, "RLIMIT_FSIZE"), "POSIX file limit unavailable")
    def test_short_write_leaves_no_final(self):
        def limit():
            signal.signal(signal.SIGXFSZ, signal.SIG_IGN)
            resource.setrlimit(resource.RLIMIT_FSIZE, (4096,4096))
        self.preview("grain", ok=False, preexec_fn=limit)
        self.assertFalse(self.out.exists())
        pending = self.stage/"preview.wav"
        self.assertTrue(pending.exists())
        self.assertLess(pending.stat().st_size, 44+2*FRAMES)
        data = pending.read_bytes()
        self.preview("slice", ok=False)
        self.assertEqual(pending.read_bytes(), data)
        self.assertFalse(self.out.exists())


if __name__ == "__main__":
    unittest.main()

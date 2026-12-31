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

    def comparison(self, mode, *edits, target=None, ok=True, flag="--ab", raw=None, **kwargs):
        path = target or self.out
        result = subprocess.run([TOOL, self.src, path, mode, flag, *edits], capture_output=True, text=True, **kwargs)
        self.assertEqual(result.returncode == 0, ok, result.stdout + result.stderr)
        self.assertEqual(self.src.read_bytes(),self.original)
        if not ok:
            self.assertFalse(any(line.startswith(("ab-","ram-plan:")) for line in result.stdout.splitlines()))
            return result
        if raw is not None:
            line = next(line for line in result.stdout.splitlines() if line.startswith("ram-plan:"))
            reported = dict(v.split("=") for v in line.split(": ",1)[1].split())
            a_codes = struct.unpack("<8192h",self.original[44:])
            b_codes = struct.unpack("<8192h",raw)
            delta = [abs(b-a) for a,b in zip(a_codes,b_codes)]
            exact = dict(frames=8192,changed=sum(d!=0 for d in delta),peak_delta=max(delta),
                         sum_abs_delta=sum(delta),mean_abs_delta=(sum(delta)+4096)//8192,
                         peak_a=max(map(abs,a_codes)),peak_b=max(map(abs,b_codes)),
                         nonzero_a=sum(v!=0 for v in a_codes),nonzero_b=sum(v!=0 for v in b_codes))
            self.assertEqual({k:int(v) for k,v in reported.items()},exact)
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

    def test_ram_ab_native_single_plan_matches_legacy(self):
        # Each test fixture is synthetic, original input read once by native
        # RAM staging; owner import to isolated A and B uses actual typed FIFO.
        plans = ("crop 512 4096 32","loop 512 4096 96","normalize 80","loop 0 8192 0")
        for index,plan in enumerate(plans):
            raw_path=self.root/f"plan-{index}.wav"
            subprocess.run([BIN/"capture-wav","edit",self.src,raw_path,f"sample {plan}"],check=True,capture_output=True)
            raw=raw_path.read_bytes()[44:]
            for mode,scene in (("grain","study D2"),("slice","study D4")):
                a,b=self.comparison(mode,f"sample ram {plan}",flag="--ram-ab",raw=raw,
                                    target=self.root/f"{mode}-{index}-ram.wav")
                legacy=self.comparison(mode,f"sample {plan}",target=self.root/f"{mode}-{index}-legacy.wav")
                self.assertEqual((a,b),legacy)
                self.assertEqual(pcm_hash(a),self.shell_hash(scene))
                self.assertEqual(pcm_hash(b),self.shell_hash(scene,f"sample {plan}"))
                if index==3:
                    self.assertEqual(a,b)
                else:
                    self.assertNotEqual(a,b)
                # Repeat the same source-bound plan, no source/destination overwrite.
                repeated=self.comparison(mode,f"sample ram {plan}",flag="--ram-ab",raw=raw,
                                         target=self.root/f"{mode}-{index}-repeat.wav")
                self.assertEqual(repeated,(a,b))
        self.assertEqual(self.src.read_bytes(),self.original)

    def test_route_ab_explicit_fixed_study_map(self):
        # D1/D3 have the same triggered sampler steps as D2/D4 but no
        # pre-existing position locks. Compare the typed guard against
        # independent real Player console edits after study launch.
        for mode,scene,osc in (("grain","study D1",6),("slice","study D3",7)):
            a,b=self.comparison(mode,"0","5","1","100","4","50",flag="--route-ab",
                                target=self.root/f"{mode}-route.wav")
            def console_hash(*commands):
                result=subprocess.run([BIN/"take-shell",self.root,"sample load 1","drain",scene,"drain",
                                       *(part for command in commands for part in (command,"drain")),
                                       "render 44100"],capture_output=True,text=True,check=True)
                return re.search(r"pcm=(\w+)",result.stdout).group(1)
            self.assertEqual(pcm_hash(a),console_hash())
            self.assertEqual(pcm_hash(b),console_hash("patch 5 width 5","lock 5 1 width 100","lock 5 4 width 50"))
            self.assertNotEqual(a,b)
            repeat=self.comparison(mode,"0","5","1","100","4","50",flag="--route-ab",
                                   target=self.root/f"{mode}-route-repeat.wav")
            self.assertEqual(repeat,(a,b))
            noop=self.comparison(mode,"0","16",flag="--route-ab",target=self.root/f"{mode}-route-noop.wav")
            self.assertEqual(noop,(a,a))
            only_step=self.comparison(mode,"1","100",flag="--route-ab",target=self.root/f"{mode}-step.wav")
            self.assertEqual(pcm_hash(only_step[1]),console_hash("lock 5 1 width 100"))
            self.assertNotEqual(only_step[0],only_step[1])
            pairs=((0,0),(1,100),(4,50),(6,25),(8,75),(10,90),(12,15),(14,45),(16,80))
            full=self.comparison(mode,*(str(n) for pair in pairs for n in pair),flag="--route-ab",
                                 target=self.root/f"{mode}-all-triggers.wav")
            expected=console_hash("patch 5 width 0",*(f"lock 5 {step} width {width}" for step,width in pairs[1:]))
            self.assertEqual((pcm_hash(full[0]),pcm_hash(full[1])),(console_hash(),expected))
            # Atomic native map, dispatched as one real shell FIFO command,
            # must produce the same PCM as the individually guarded host drafts.
            atomic=f"sample routemap 5 {osc} 0 9 16 16 "+" ".join(str(n) for pair in pairs for n in pair)
            self.assertEqual(console_hash(atomic),expected)
            manifest=self.root/f"{mode}-route-manifest.wav"
            result=subprocess.run([TOOL,self.src,manifest,mode,"--route-ab","0","0","1","100"],
                                  capture_output=True,text=True,check=True)
            self.assertIn("route-position: channel=5 step=0 width=0 anchor=0",result.stdout)
            self.assertIn(f"route-position: channel=5 step=1 width=100 anchor={8192-1024-(129 if osc==6 else 0)}",result.stdout)

    def test_route_ab_invalid_map_preserves_paths(self):
        # Step 2 has no trigger; D1/D3 explicitly refuse inaudible locks.
        for args in ((),("0",),("0","101"),("0","-1"),("0","10x"),("17","50"),
                     ("2","50"),("1","20","1","30"),("0","10","0","20"),
                     ("1","20","2","30"),("9999999999999999999","1"),("1","9999999999999999999")):
            result=self.comparison("grain",*args,flag="--route-ab",ok=False)
            self.assertNotIn("route-position:",result.stdout)
            self.assertFalse(self.out.exists())
            self.assertFalse(self.stage.exists())
        self.comparison("grain","1","5",flag="--route-ab",target=self.src,ok=False)
        self.out.write_bytes(b"keep")
        self.comparison("slice","0","80",flag="--route-ab",ok=False)
        self.assertEqual(self.out.read_bytes(),b"keep")
        self.out.unlink()
        self.stage.mkdir()
        sentinel=self.stage/"notes";sentinel.write_bytes(b"keep")
        self.comparison("slice","0","80",flag="--route-ab",ok=False)
        self.assertEqual(sentinel.read_bytes(),b"keep")
        self.assertFalse(self.out.exists())
        broken=self.root/"broken.wav"
        broken.write_bytes(self.original[:-2])
        rejected=subprocess.run([TOOL,broken,self.root/"never.wav","slice","--route-ab","1","80"],
                                capture_output=True,text=True)
        self.assertNotEqual(rejected.returncode,0)
        self.assertEqual(broken.read_bytes(),self.original[:-2])
        self.assertFalse((self.root/"never.wav").exists())
        self.assertFalse((self.root/"never.wav.ls-preview-pending").exists())

    def test_ram_ab_rejects_invalid_plan_and_preserves_paths(self):
        for plans in ((),("sample ram original",),("sample ram view",),("sample ram compare",),
                      ("sample crop 0 8 0",),("sample ram loop 0 8 1",),("sample ram crop 3 3 0",),
                      ("sample ram normalize 101",),("sample ram loop 0 8 0;stop",),
                      ("sample ram crop 0 8 0","sample ram normalize 80")):
            self.comparison("grain",*plans,flag="--ram-ab",ok=False)
            self.assertFalse(self.out.exists())
            self.assertFalse(self.stage.exists())
        self.comparison("grain","sample ram crop 0 8 0",flag="--ram-ab",target=self.src,ok=False)
        self.out.write_bytes(b"keep")
        self.comparison("slice","sample ram normalize 80",flag="--ram-ab",ok=False)
        self.assertEqual(self.out.read_bytes(),b"keep")
        self.out.unlink()
        self.stage.mkdir()
        sentinel=self.stage/"notes";sentinel.write_bytes(b"keep")
        self.comparison("slice","sample ram normalize 80",flag="--ram-ab",ok=False)
        self.assertEqual(sentinel.read_bytes(),b"keep")
        self.assertFalse(self.out.exists())

    def test_ram_ab_concurrent_no_replace_and_malformed_source(self):
        expected_path=self.root/"expected-ab.wav"
        self.comparison("grain","sample ram loop 512 4096 96",flag="--ram-ab",target=expected_path)
        command=[TOOL,self.src,self.out,"grain","--ram-ab","sample ram loop 512 4096 96"]
        one=subprocess.Popen(command,stdout=subprocess.PIPE,stderr=subprocess.PIPE)
        two=subprocess.Popen(command,stdout=subprocess.PIPE,stderr=subprocess.PIPE)
        one.communicate(timeout=15);two.communicate(timeout=15)
        self.assertEqual(sorted((one.returncode,two.returncode)),[0,1])
        self.assertEqual(self.out.read_bytes(),expected_path.read_bytes())
        self.assertEqual(self.src.read_bytes(),self.original)
        broken=self.root/"broken.wav"
        broken.write_bytes(self.original[:-1])
        target=self.root/"broken-preview.wav"
        result=subprocess.run([TOOL,broken,target,"slice","--ram-ab","sample ram crop 0 8 0"],capture_output=True)
        self.assertNotEqual(result.returncode,0)
        self.assertFalse(target.exists())
        self.assertFalse(Path(str(target)+".ls-preview-pending").exists())

    def test_ram_ab_rejects_silence_and_over_cap_before_output(self):
        for level in (0,1,1023):
            with wave.open(str(self.src),"wb") as file:
                file.setparams((1,2,RATE,8192,"NONE","not compressed"))
                file.writeframes(struct.pack("<8192h",*([level,-level]*4096)))
            self.original=self.src.read_bytes()
            self.comparison("grain","sample ram normalize 50",flag="--ram-ab",ok=False)
            self.assertFalse(self.out.exists())
            self.assertFalse(self.stage.exists())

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

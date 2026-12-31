#!/usr/bin/env python3
"""Read-only inspection and transactional edit CLI; synthetic PCM only."""
import math
from pathlib import Path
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

TOOL = Path(__file__).resolve().parents[1] / "build/capture-wav"
FRAMES = 8192
RATE = 22050


def write_take(path, samples):
    with wave.open(str(path), "wb") as f:
        f.setparams((1, 2, RATE, FRAMES, "NONE", "not compressed"))
        f.writeframes(struct.pack("<8192h", *samples))
    return path.read_bytes()


def gain(value, numerator, denominator):
    return ((abs(value) * numerator + denominator // 2) // denominator) * (-1 if value < 0 else 1)


def fade(samples, in_frames, out_frames):
    result = samples[:]
    for i in range(in_frames):
        result[i] = gain(samples[i], i, max(1, in_frames - 1))
    for i in range(out_frames):
        j = FRAMES - 1 - i
        result[j] = gain(samples[j], i, max(1, out_frames - 1))
    return result


class TakeEdit(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.root = Path(self.tmp.name)
        self.source = self.root / "source.wav"
        self.out = self.root / "edited.wav"
        self.pending = self.root / "edited.wav.ls-pending"

    def tearDown(self):
        self.tmp.cleanup()

    def tool(self, *args, ok=True, **kwargs):
        r = subprocess.run([TOOL, *args], capture_output=True, text=True, **kwargs)
        self.assertEqual(r.returncode == 0, ok, r.stdout + r.stderr)
        return r

    def inspect(self, path):
        line = self.tool("inspect", path).stdout.strip()
        self.assertTrue(line.startswith("inspect: "))
        return dict(part.split("=", 1) for part in line[9:].split())

    def test_exact_read_only_statistics(self):
        samples = [0] * FRAMES
        samples[2:5] = [-32768, 32767, 100]
        samples[-2] = -100
        original = write_take(self.source, samples)
        stats = self.inspect(self.source)
        exact = dict(frames=FRAMES, rate=RATE, peak=32768, sum=-1,
                     sum_squares=sum(v*v for v in samples), leading_zeros=2, trailing_zeros=1,
                     nonzero=4, full_scale=2, first=0, last=0)
        for field, value in exact.items():
            self.assertEqual(int(stats[field]), value)
        self.assertAlmostEqual(float(stats["rms"]), math.sqrt(exact["sum_squares"]/FRAMES), delta=0.0006)
        self.assertAlmostEqual(float(stats["dc"]), -1/FRAMES, delta=0.0006)
        self.assertEqual(float(stats["peak_dbfs"]), 0)
        self.assertEqual(self.source.read_bytes(), original)
        self.assertEqual(list(self.root.iterdir()), [self.source])

    def test_silent_and_malformed_inspect(self):
        original = write_take(self.source, [0]*FRAMES)
        stats = self.inspect(self.source)
        self.assertEqual(int(stats["leading_zeros"]), FRAMES)
        self.assertEqual(int(stats["trailing_zeros"]), FRAMES)
        self.assertEqual(float(stats["rms"]), 0)
        self.assertEqual(float(stats["peak_dbfs"]), -math.inf)
        self.assertEqual(float(stats["rms_dbfs"]), -math.inf)
        for broken in (original[:-1], original + b"x", b"NOPE" + original[4:]):
            self.source.write_bytes(broken)
            result = self.tool("inspect", self.source, ok=False)
            self.assertEqual(result.stdout, "")
            self.assertEqual(self.source.read_bytes(), broken)

    def test_edit_pipeline_exact_and_original_unchanged(self):
        leading = 17
        samples = [0]*leading + [3000 if i%2 else -5000 for i in range(FRAMES-leading)]
        original = write_take(self.source, samples)
        self.tool("edit", self.source, self.out, "sample trim", "sample normalize 80", "sample fade 5 4")
        rotated = samples[leading:] + samples[:leading]
        peak = max(map(abs, rotated))
        normalized = [gain(v, (32767*80+50)//100, peak) for v in rotated]
        expected = fade(normalized, 5, 4)
        self.assertEqual(self.out.read_bytes(), original[:44] + struct.pack("<8192h", *expected))
        self.assertEqual(self.source.read_bytes(), original)
        self.assertFalse(self.pending.exists())
        stats = self.inspect(self.out)
        self.assertEqual(int(stats["first"]), 0)
        self.assertEqual(int(stats["last"]), 0)
        self.assertEqual(int(stats["peak"]), max(map(abs, expected)))

    def test_waveform_exact_bins_zoom_and_source_unchanged(self):
        samples = [0] * FRAMES
        for i in range(100, 700):
            samples[i] = -32768 if i % 7 == 0 else (32767 if i % 9 == 0 else i)
        samples[-1] = 32767
        original = write_take(self.source, samples)
        for start, end in ((0, FRAMES), (91, 723), (0, 33), (100, 107), (8191, 8192)):
            args = () if (start, end) == (0, FRAMES) else (str(start), str(end))
            lines = self.tool("waveform", self.source, *args).stdout.splitlines()
            count = min(end-start, 32)
            self.assertEqual(lines[0], f"waveform: start={start} end={end} bins={count} rate={RATE}")
            self.assertEqual(len(lines), count+1)
            for i, line in enumerate(lines[1:]):
                a, b = start+(end-start)*i//count, start+(end-start)*(i+1)//count
                values = dict(v.split("=") for v in line[5:].split())
                low, high = min(samples[a:b]), max(samples[a:b])
                for key, expected in (("start", a), ("end", b), ("min", low), ("max", high)):
                    self.assertEqual(int(values[key]), expected)
                c0, c1 = (low+34816)//4096, (high+34816)//4096
                self.assertEqual(values["plot"], "".join("#" if c0<=x<=c1 else "|" if x==8 else "." for x in range(17)))
            self.assertEqual(self.source.read_bytes(), original)
        for args in (("1",), ("1", "1"), ("2", "1"), ("-1","4"), ("0", "8193"),
                     ("0", "99999999999999999"), ("1.0", "4"), ("0", "4x"), ("+0","4")):
            result = self.tool("waveform", self.source, *args, ok=False)
            self.assertFalse(result.stdout)
            self.assertEqual(self.source.read_bytes(), original)
        self.assertEqual(list(self.root.iterdir()), [self.source])
        self.source.write_bytes(original[:-1])
        self.assertFalse(self.tool("waveform", self.source, ok=False).stdout)
        self.assertEqual(self.source.read_bytes(), original[:-1])

    def test_cutpoints_exact_selection_and_workflow(self):
        samples = [1000]*FRAMES
        for i,v in ((99,-32768),(100,32767),(103,-12),(104,0),(105,100),
                    (199,-200),(200,300),(202,0),(203,-100),(509,-8),(510,8),(511,8),(512,-8),(513,8)):
            samples[i] = v
        original = write_take(self.source,samples)
        def expected(requested, radius, lo, hi, start):
            def describe(i):
                before = samples[i-1] if i else 0
                after = samples[i] if i<FRAMES else 0
                cross = after==0 if i==0 else before==0 if i==FRAMES else before==0 or after==0 or (before<0)!=(after<0)
                return (i,before,after,cross,after if start else before)
            opts = [describe(i) for i in range(max(lo,requested-radius),min(hi,requested+radius)+1)]
            good = [v for v in opts if v[3]]
            return min(good,key=lambda v:(abs(v[4]),abs(v[0]-requested),v[0])) if good else describe(requested)
        for start,end,radius in ((100,200,8),(100,200,0),(500,520,4),(510,515,512),(0,8192,0),
                                 (0,8192,512),(104,105,512),(501,520,20),(511,520,1)):
            lines = self.tool("cutpoints",self.source,str(start),str(end),str(radius)).stdout.splitlines()
            self.assertEqual(len(lines),3)
            mid = start+(end-start-1)//2
            a,b = expected(start,radius,0,mid,True),expected(end,radius,mid+1,FRAMES,False)
            self.assertEqual(lines[0],f"cutpoints: radius={radius} start={a[0]} end={b[0]}")
            self.assertLess(a[0],b[0])
            for name,line,req,v in (("start",lines[1],start,a),("end",lines[2],end,b)):
                self.assertTrue(line.startswith("cut-"+name+": "))
                fields = dict(x.split("=") for x in line.split(": ",1)[1].split())
                self.assertEqual({k:int(x) for k,x in fields.items()},dict(requested=req,frame=v[0],shift=v[0]-req,
                                crossing=int(v[3]),before=v[1],after=v[2],retained=v[4]))
            self.assertEqual(self.source.read_bytes(),original)
        report = self.tool("cutpoints",self.source,"100","200","8").stdout.splitlines()[0]
        fields = dict(x.split("=") for x in report.split(": ",1)[1].split())
        self.assertEqual((fields["start"],fields["end"]),("104","203"))
        self.tool("edit",self.source,self.out,f"sample crop {fields['start']} {fields['end']}")
        expected_pcm = samples[104:203]+[0]*(FRAMES-99)
        self.assertEqual(self.out.read_bytes(),original[:44]+struct.pack("<8192h",*expected_pcm))
        self.assertEqual(self.source.read_bytes(),original)
        self.out.unlink()
        for args in (("1",),("0","0"),("3","2"),("0","8193"),("0","20","513"),
                     ("0","20","-1"),("1.5","4"),("0","4","2x")):
            self.assertFalse(self.tool("cutpoints",self.source,*args,ok=False).stdout)
        self.assertEqual(list(self.root.iterdir()),[self.source])
        self.source.write_bytes(original[:-1])
        self.assertFalse(self.tool("cutpoints",self.source,"0","10",ok=False).stdout)

    def test_waveform_to_crop_workflow(self):
        # Deliberately distinct active material in a known 256-frame bin.
        samples = [0] * FRAMES
        samples[1024:1280] = [2000 if i%2 else -3000 for i in range(256)]
        original = write_take(self.source, samples)
        bins = [dict(v.split("=") for v in row[5:].split())
                for row in self.tool("waveform", self.source).stdout.splitlines()[1:]]
        active = [b for b in bins if int(b["min"]) or int(b["max"])]
        self.assertEqual(len(active), 1)
        start, end = int(active[0]["start"]), int(active[0]["end"])
        self.assertEqual((start, end), (1024, 1280))
        self.tool("edit", self.source, self.out, f"sample crop {start} {end}")
        expected = samples[start:end] + [0]*(FRAMES-end+start)
        self.assertEqual(self.out.read_bytes(), original[:44] + struct.pack("<8192h", *expected))
        self.assertEqual(self.source.read_bytes(), original)

    def test_loop_bake_exact_period_and_source_preserved(self):
        samples = [-32768 if i%3==0 else 32767 if i%3==1 else i for i in range(FRAMES)]
        original = write_take(self.source, samples)
        for start, end, fade in ((0,8192,0), (8191,8192,0), (512,4096,0),
                                 (17,543,32), (32,36,2), (3,12,4), (0,8192,4096)):
            self.tool("edit", self.source, self.out, f"sample loop {start} {end} {fade}")
            period = end-start-fade
            first = samples[start:start+period]
            for i in range(fade):
                total = first[i]*i + samples[start+period+i]*(fade-1-i)
                first[i] = gain(total,1,fade-1)
            expected = [first[i%period] for i in range(FRAMES)]
            self.assertEqual(self.out.read_bytes(), original[:44]+struct.pack("<8192h",*expected))
            self.assertEqual(self.source.read_bytes(), original)
            self.out.unlink()
        for bad in ("sample loop 1 1", "sample loop 0 8 1", "sample loop 0 8 5", "sample loop 0 8193",
                    "sample loop 5 2", "sample loop 0 8 2;stop"):
            self.tool("edit", self.source, self.out, "sample reverse", bad, ok=False)
            self.assertFalse(self.out.exists())
            self.assertFalse(self.pending.exists())
            self.assertEqual(self.source.read_bytes(), original)

    def test_loop_crossfade_replaces_large_wrap_jump(self):
        start, end, fade = 512, 1536, 64
        samples = [0]*FRAMES
        samples[start:end] = [-15000 + 29*i for i in range(end-start)]
        original = write_take(self.source, samples)
        plain = self.root/"plain.wav"
        self.tool("edit", self.source, plain, f"sample loop {start} {end}")
        self.tool("edit", self.source, self.out, f"sample loop {start} {end} {fade}")
        a = struct.unpack("<8192h", plain.read_bytes()[44:])
        b = struct.unpack("<8192h", self.out.read_bytes()[44:])
        l, p = end-start, end-start-fade
        self.assertEqual(abs(a[l]-a[l-1]), 29*(l-1))
        self.assertEqual(abs(b[p]-b[p-1]), 29)
        self.assertEqual(self.source.read_bytes(), original)

    def test_crop_retained_edges_and_original_unchanged(self):
        samples = [-32768 if i % 2 else 32767 for i in range(FRAMES)]
        original = write_take(self.source, samples)
        for start, end, ramp in ((0, FRAMES, 0), (8191, 8192, 0), (17, 543, 32), (9, 11, 1), (3, 12, 4)):
            self.tool("edit", self.source, self.out, f"sample crop {start} {end} {ramp}")
            kept = samples[start:end]
            for i in range(ramp):
                kept[i] = gain(kept[i], i, max(1, ramp-1))
                j = len(kept)-1-i
                kept[j] = gain(kept[j], i, max(1, ramp-1))
            expected = kept + [0]*(FRAMES-len(kept))
            self.assertEqual(self.out.read_bytes(), original[:44] + struct.pack("<8192h", *expected))
            self.assertEqual(self.source.read_bytes(), original)
            self.out.unlink()
        for bad in ("sample crop 10 10", "sample crop 10 9", "sample crop 0 8193", "sample crop 9 11 2"):
            self.tool("edit", self.source, self.out, "sample reverse", bad, ok=False)
            self.assertFalse(self.out.exists())
            self.assertFalse(self.pending.exists())
            self.assertEqual(self.source.read_bytes(), original)

    def test_failed_pipeline_never_opens_destination(self):
        original = write_take(self.source, [-12345]*FRAMES)
        for bad in ("sample fade 8192 1", "sample fade", "sample builtin", "sample capture",
                    "preset acid", "sample reverse;stop", "sample trim extra", "sample fade 1 1; stop"):
            with self.subTest(bad=bad):
                self.tool("edit", self.source, self.out, "sample reverse", bad, ok=False)
                self.assertFalse(self.out.exists())
                self.assertFalse(self.pending.exists())
                self.assertEqual(self.source.read_bytes(), original)
        self.tool("edit", self.source, self.source, "sample fade 1 1", ok=False)
        self.assertEqual(self.source.read_bytes(), original)
        self.out.write_bytes(b"keep output")
        self.tool("edit", self.source, self.out, "sample fade 1 1", ok=False)
        self.assertEqual(self.out.read_bytes(), b"keep output")
        self.assertEqual(self.source.read_bytes(), original)
        self.assertFalse(self.pending.exists())

    @unittest.skipIf(resource is None or not hasattr(resource, "RLIMIT_FSIZE"), "POSIX file limit unavailable")
    def test_edit_transaction_partial_write(self):
        original = write_take(self.source, [12345]*FRAMES)
        def file_limit():
            signal.signal(signal.SIGXFSZ, signal.SIG_IGN)
            resource.setrlimit(resource.RLIMIT_FSIZE, (4096, 4096))
        self.tool("edit", self.source, self.out, "sample fade 64 128", ok=False, preexec_fn=file_limit)
        self.assertFalse(self.out.exists())
        self.assertTrue((self.pending / "take.wav").exists())
        self.assertLess((self.pending / "take.wav").stat().st_size, len(original))
        self.assertFalse((self.pending / "verified.bin").exists())
        self.assertEqual(self.source.read_bytes(), original)
        self.tool("recover", self.out, ok=False)
        self.assertFalse(self.out.exists())


if __name__ == "__main__":
    unittest.main()

#!/usr/bin/env python3
"""Immutable source-bound chop markers and real native exports, synthetic PCM."""
from pathlib import Path
import re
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

BIN = Path(__file__).resolve().parents[1] / "build"
TOOL = BIN/"take-chops"
FRAMES = 8192
RATE = 22050


class Chops(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.root = Path(self.tmp.name)
        self.source = self.root/"take1.wav"
        self.map = self.root/"beats.chops"
        self.stage = self.root/"beats.chops.ls-chops-pending"
        self.out = self.root/"take2.wav"
        self.samples = [-32768 if i%7==0 else 32767 if i%7==1 else -i if i%2 else i for i in range(FRAMES)]
        with wave.open(str(self.source),"wb") as file:
            file.setparams((1,2,RATE,FRAMES,"NONE","not compressed"))
            file.writeframes(struct.pack("<8192h",*self.samples))
        self.original = self.source.read_bytes()

    def tearDown(self):
        self.tmp.cleanup()

    def tool(self,*args,ok=True,**kwargs):
        result = subprocess.run([TOOL,*args],capture_output=True,text=True,**kwargs)
        self.assertEqual(result.returncode==0,ok,result.stdout+result.stderr)
        self.assertEqual(self.source.read_bytes(),self.original)
        return result.stdout

    def create(self,*pairs):
        return self.tool("create",self.source,self.map,*map(str,pairs))

    def listed(self, path=None, source=None):
        return self.tool("list",source or self.source,path or self.map)

    def assertMap(self,regions):
        data = self.map.read_bytes()
        self.assertEqual(len(data),52)
        self.assertEqual(data[:8],b"LSCHOP01")
        self.assertEqual(struct.unpack_from("<I",data,8)[0],zlib.crc32(self.original))
        self.assertEqual(data[12],len(regions))
        self.assertEqual(data[13:16],bytes(3))
        all_regions = [struct.unpack_from("<HH",data,16+4*i) for i in range(8)]
        self.assertEqual(all_regions,list(regions)+[(0,0)]*(8-len(regions)))
        self.assertEqual(struct.unpack_from("<I",data,48)[0],zlib.crc32(data[:48]))
        lines = self.listed().splitlines()
        self.assertEqual(lines[0],f"chops: count={len(regions)} source_crc={zlib.crc32(self.original):08x} frames={FRAMES} rate={RATE}")
        self.assertEqual(lines[1:],[f"chop[{i}]: start={a} end={b} length={b-a}" for i,(a,b) in enumerate(regions,1)])
        self.assertFalse(self.stage.exists())
        return data

    def test_manual_map_export_native_and_render(self):
        regions = [(0,1),(256,1024),(3072,8192)]
        self.create(0,1,256,1024,3072,8192)
        record = self.assertMap(regions)
        for slot,(start,end) in enumerate(regions,1):
            fade = 0 if slot==1 else 32
            self.tool("export",self.source,self.map,str(slot),self.out,str(fade))
            expected = self.root/"expected.wav"
            subprocess.run([BIN/"capture-wav","edit",self.source,expected,f"sample crop {start} {end} {fade}"],
                           capture_output=True,check=True)
            self.assertEqual(self.out.read_bytes(),expected.read_bytes())
            if slot == 2:
                kept = self.samples[start:end]
                self.assertEqual(struct.unpack("<h",self.out.read_bytes()[44:46])[0],0)
                self.assertEqual(struct.unpack("<h",self.out.read_bytes()[44+2*(end-start-1):44+2*(end-start)])[0],0)
                self.assertEqual(self.out.read_bytes()[44+2*(end-start):],bytes(2*(FRAMES-len(kept))))
                for scene in ("study D2","study D4"):
                    def render(slot):
                        p = subprocess.run([BIN/"take-shell",self.root,f"sample load {slot}","drain",scene,"drain","render 22050"],
                                           capture_output=True,text=True,check=True)
                        return re.search(r"pcm=(\w+)",p.stdout).group(1)
                    self.assertNotEqual(render(1),render(2))
            self.assertEqual(self.map.read_bytes(),record)
            self.out.unlink()
            expected.unlink()

    def test_grid_partitions_and_invalid_markers(self):
        self.tool("grid",self.source,self.map,"17","1024","8")
        regions = [(17+1007*i//8,17+1007*(i+1)//8) for i in range(8)]
        self.assertMap(regions)
        self.map.unlink()
        for pairs in ((0,0),(4,3),(0,8193),(0,20,19,40),(20,40,0,20),(0,1,1,2,2,3,3,4,4,5,5,6,6,7,7,8,8,9)):
            self.tool("create",self.source,self.map,*map(str,pairs),ok=False)
            self.assertFalse(self.map.exists())
            self.assertFalse(self.stage.exists())
        for args in (("0","4","0"),("0","4","5"),("0","8192","9"),("5","4","2")):
            self.tool("grid",self.source,self.map,*args,ok=False)
            self.assertFalse(self.map.exists())
        self.tool("grid",self.source,self.map,"8191","8192","1")
        self.assertMap([(8191,8192)])

    def test_map_binding_malformed_and_structural_validation(self):
        self.create(1,2,3,4)
        record = self.assertMap([(1,2),(3,4)])
        copied = self.root/"copied.wav"
        copied.write_bytes(self.original)
        self.assertEqual(self.listed(source=copied),self.listed())
        changed = bytearray(self.original)
        changed[44] ^= 1
        copied.write_bytes(changed)
        self.tool("list",copied,self.map,ok=False)
        self.tool("export",copied,self.map,"1",self.out,ok=False)
        self.assertFalse(self.out.exists())
        broken = self.root/"broken.chops"
        for data in (record[:-1],record+b"x",b"BAD"+record[3:],record[:12]+bytes([0])+record[13:]):
            broken.write_bytes(data)
            self.tool("list",self.source,broken,ok=False)
        # Even recomputing the CRC cannot bypass structural constraints.
        for offset,value in ((12,0),(12,9),(13,1),(24,1),(20,0),(21,32)):
            invalid = bytearray(record)
            invalid[offset] = value
            struct.pack_into("<I",invalid,48,zlib.crc32(invalid[:48]))
            broken.write_bytes(invalid)
            self.tool("list",self.source,broken,ok=False)
            self.tool("export",self.source,broken,"1",self.out,ok=False)
            self.assertFalse(self.out.exists())
        self.assertEqual(self.map.read_bytes(),record)

    def test_malformed_source_and_read_only_markers(self):
        self.create(100,200)
        record = self.map.read_bytes()
        broken = self.root/"broken.wav"
        broken.write_bytes(self.original[:-1])
        intended = self.root/"new.chops"
        self.tool("create",broken,intended,"100","200",ok=False)
        self.tool("grid",broken,intended,"0","8192","4",ok=False)
        self.tool("list",broken,self.map,ok=False)
        self.tool("export",broken,self.map,"1",self.out,ok=False)
        self.assertFalse(intended.exists())
        self.assertFalse(self.out.exists())
        self.assertEqual(self.map.read_bytes(),record)
        self.assertEqual(broken.read_bytes(),self.original[:-1])

    def test_no_overwrite_and_invalid_export(self):
        self.create(100,200)
        record = self.map.read_bytes()
        self.tool("create",self.source,self.map,"0","5",ok=False)
        self.assertEqual(self.map.read_bytes(),record)
        self.tool("create",self.source,self.source,"0","5",ok=False)
        for args in (("0",self.out),("2",self.out),("1",self.out,"51"),("1",self.out,"-1")):
            self.tool("export",self.source,self.map,*args,ok=False)
            self.assertFalse(self.out.exists())
        self.tool("export",self.source,self.map,"1",self.source,ok=False)
        self.tool("export",self.source,self.map,"1",self.map,ok=False)
        self.out.write_bytes(b"keep")
        self.tool("export",self.source,self.map,"1",self.out,ok=False)
        self.assertEqual(self.out.read_bytes(),b"keep")
        self.assertEqual(self.map.read_bytes(),record)
        self.map.unlink()
        self.stage.mkdir()
        sentinel = self.stage/"notes"
        sentinel.write_bytes(b"keep")
        self.tool("create",self.source,self.map,"0","5",ok=False)
        self.assertEqual(sentinel.read_bytes(),b"keep")
        self.assertFalse(self.map.exists())

    @unittest.skipIf(resource is None or not hasattr(resource,"RLIMIT_FSIZE"),"POSIX limit unavailable")
    def test_short_writes_fail_closed(self):
        def limit(n):
            def set_limit():
                signal.signal(signal.SIGXFSZ,signal.SIG_IGN)
                resource.setrlimit(resource.RLIMIT_FSIZE,(n,n))
            return set_limit
        self.tool("create",self.source,self.map,"0","100",ok=False,preexec_fn=limit(16))
        self.assertFalse(self.map.exists())
        self.assertLess((self.stage/"map.bin").stat().st_size,52)
        fresh = self.root/"fresh.chops"
        self.tool("grid",self.source,fresh,"0","8192","4")
        data = fresh.read_bytes()
        self.tool("export",self.source,fresh,"1",self.out,ok=False,preexec_fn=limit(4096))
        self.assertFalse(self.out.exists())
        self.assertLess((self.root/"take2.wav.ls-pending"/"take.wav").stat().st_size,len(self.original))
        self.assertEqual(fresh.read_bytes(),data)

    def test_concurrent_map_no_replace_and_symlinks(self):
        cmd = [TOOL,"grid",self.source,self.map,"0","8192","4"]
        a = subprocess.Popen(cmd,stdout=subprocess.PIPE,stderr=subprocess.PIPE)
        b = subprocess.Popen(cmd,stdout=subprocess.PIPE,stderr=subprocess.PIPE)
        a.communicate(timeout=10); b.communicate(timeout=10)
        self.assertEqual(sorted((a.returncode,b.returncode)),[0,1])
        data = self.map.read_bytes()
        self.assertIn("count=4",self.listed())
        self.assertEqual(self.source.read_bytes(),self.original)
        if self.stage.exists():
            self.assertEqual((self.stage/"map.bin").read_bytes(),data)
        link = self.root/"link.chops"
        try:
            link.symlink_to(self.map)
        except (OSError,NotImplementedError):
            self.skipTest("Symlinks unavailable")
        self.tool("list",self.source,link,ok=False)
        self.tool("create",self.source,link,"0","100",ok=False)
        self.assertTrue(link.is_symlink())
        self.assertEqual(self.map.read_bytes(),data)


if __name__=="__main__":
    unittest.main()

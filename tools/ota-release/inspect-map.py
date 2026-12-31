from pathlib import Path
from collections import defaultdict
import sys,subprocess,re,hashlib,json,struct
def sha(p):return hashlib.sha256(p.read_bytes()).hexdigest()
def run(compiled):
 elf=compiled/'seed.ino.elf'
 units=defaultdict(set)
 maps=compiled/'seed.ino.map'
 body=maps.read_text().split('Linker script and memory map\n')[1].split('Cross Reference Table')[0]
 sections=[]
 for row in subprocess.check_output(['readelf','-W','-S',str(elf)],text=True).splitlines():
    match=re.match(r'^\s*\[\s*\d+\]\s+(\S+)\s+PROGBITS\s+(\w+)\s+\w+\s+(\w+)\s+\w+\s+(\w+)',row)
    if match and 'A' in match[4] and int(match[3],16):
        sections.append((int(match[2],16),int(match[2],16)+int(match[3],16),match[1]))
 assert sections
 for match in re.finditer(r'\b(0x[0-9a-f]+)[ \t]+(0x[0-9a-f]+)[ \t]+(\S+\.a)\(([^)]+)\)',body):
    start,n=int(match[1],16),int(match[2],16)
    if n and any(s<=start and start+n<=e for s,e,name in sections):
        path=Path(match[3]).resolve(strict=True)
        units[path].add(match[4])
 assert len(units)>20
 output={'application_sha256':sha(compiled/'seed.ino.bin'),'map_sha256':sha(maps),'elf_sha256':sha(elf),'archives':{}}
 for p in sorted(units):
    if str(p).startswith(str(compiled)):name='build/'+str(p.relative_to(compiled))
    else:name=str(p).split('/packages/esp32/tools/')[1]
    output['archives'][name]={'sha256':sha(p),'members':sorted(units[p])}
    print(name,len(units[p]),sha(p))
 print('Archives / members',len(units),sum(map(len,units.values())))
 return output
p=Path(sys.argv[1]).resolve()
Path(sys.argv[2]).write_text(json.dumps(run(p),indent=2)+'\n')

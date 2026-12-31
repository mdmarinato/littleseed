"""Offline static relink for the 0.9.0 stock application. No device access."""
import argparse,hashlib,json,subprocess
from pathlib import Path as P
root=P(__file__).resolve().parent
arg=argparse.ArgumentParser(description=__doc__)
arg.add_argument('tools',type=P,help='Installed esp32/tools directory, Linux amd64')
arg.add_argument('out',type=P,help='Choose a new output directory')
arg.add_argument('--core',type=P,help='Link a replacement Arduino core.a')
args=arg.parse_args()
def digest(file):return hashlib.sha256(file.read_bytes()).hexdigest()
def require(test,why):
 if not test:raise SystemExit(why)
tools=args.tools.resolve()
sdk=tools/'esp32s3-libs/3.3.10'
cc=tools/'esp-x32/2601/bin/xtensa-esp32s3-elf-g++'
esp=tools/'esptool_py/5.3.0/esptool'
out=args.out.resolve()
for item in (cc,esp,sdk):
 require(item.exists(),'Missing '+str(item))
for path,sha in json.loads((root/'tool-inputs.json').read_text()).items():
 f=tools/path
 require(f.is_file() and digest(f)==sha,'Check the compiler, SDK or linker inputs at '+path)
objs=[]
for path,sha in json.loads((root/'link-order.json').read_text()):
 f=root/'objects'/path
 require(f.is_file() and digest(f)==sha,'Wrong stock object '+path)
 objs.append(f)
require(len(objs)==len(set(objs))==100,'Check stock object order')
core=args.core.resolve() if args.core else root/'objects/core/core.a'
ref=json.loads((root/'stock-inputs.json').read_text())
if not args.core:require(digest(core)==ref['archives']['build/core/core.a']['sha256'],'Wrong core.a')
out.mkdir(parents=True,exist_ok=False)
argv=[cc,'-Wl,--Map='+str(out/'app.map'),'-L'+str(sdk/'lib'),'-L'+str(sdk/'ld'),'-L'+str(sdk/'dio_qspi'),'-Wl,--wrap=esp_panic_handler','-Wl,--wrap=esp_bt_mem_release','-Wl,--wrap=esp_bt_controller_mem_release','@'+str(sdk/'flags/ld_flags'),'@'+str(sdk/'flags/ld_scripts'),'-Wl,--start-group',*objs,core,'@'+str(sdk/'flags/ld_libs'),'-Wl,--end-group','-Wl,-EL','-o',out/'app.elf']
subprocess.run(argv,check=True)
subprocess.run([esp,'--chip','esp32s3','elf2image','--flash-mode','dio','--flash-freq','40m','--flash-size','4MB','--elf-sha256-offset','0xb0','-o',out/'app.bin',out/'app.elf'],check=True)
for ext,expected in [('elf',ref['elf_sha256']),('bin',ref['application_sha256'])]:
 result=digest(out/('app.'+ext))
 print('app.'+ext,result,'stock match',result==expected)
 if not args.core:require(result==expected,'Unmodified relink does not match')

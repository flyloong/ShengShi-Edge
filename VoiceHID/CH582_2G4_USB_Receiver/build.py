"""Reproducible Windows build with the installed WCH RISC-V toolchain."""
from pathlib import Path
import subprocess,os,json,hashlib,argparse
R=Path(__file__).resolve().parent
TOOLS=Path(os.environ.get('WCH_TOOLCHAIN',r'C:/MounRiver/MounRiver_Studio2/resources/app/resources/win32/components/WCH/Toolchain/RISC-V Embedded GCC/bin'))
gcc=TOOLS/'riscv-none-embed-gcc.exe'
if not gcc.exists():raise SystemExit('Set WCH_TOOLCHAIN to the WCH GCC bin directory')
parser=argparse.ArgumentParser();parser.add_argument('--baud',type=int,choices=[2500000,5000000],default=2500000)
parser.add_argument('--diagnostics',action='store_true')
parser.add_argument('--output',type=Path)
args=parser.parse_args()
out=args.output.resolve() if args.output else R/('build' if args.baud==5000000 else f'build-{args.baud}');out.mkdir(parents=True,exist_ok=True)
S=R.parent/'CH582_BLE_Keyboard'
includes=[S/'APP/include',S/'Profile/include',S/'HAL/include',S/'LIB',S/'RVMSIS',S/'StdPeriphDriver/inc',R.parent/'shared']
flags=['-march=rv32imac','-mabi=ilp32','-mcmodel=medany','-msmall-data-limit=8','-Os','-g3','-ffunction-sections','-fdata-sections','-fno-common',
       '-DFREQ_SYS=40000000','-DHAL_SLEEP=FALSE','-DHAL_KEY=FALSE','-DHAL_LED=FALSE','-DDCDC_ENABLE=TRUE','-DCLK_OSC32K=0']
flags+=['-I'+str(p) for p in includes]
flags+=['-DVW_BAUD='+str(args.baud)]
if args.diagnostics:flags+=['-DVOICE_RF_RX_DIAGNOSTICS=1']
sources=[]
sources+=sorted((R/'APP').glob('*.c'))
for folder in ['HAL','RVMSIS','StdPeriphDriver']:sources+=sorted((S/folder).glob('*.c'))
sources+=sorted((S/'Startup').glob('*.S'))
sources.append(R.parent/'shared/radio_link.c')
objects=[]
with (out/'build.log').open('w',encoding='utf-8') as log:
 def run(args):
    log.write(subprocess.list2cmdline(list(map(str,args)))+'\n');log.flush()
    result=subprocess.run(list(map(str,args)),cwd=R,stdout=log,stderr=subprocess.STDOUT)
    if result.returncode:raise SystemExit('Build failed; see '+str(out/'build.log'))
 for source in sources:
    obj=out/(source.parent.name+'_'+source.stem+'.o');objects.append(obj)
    run([gcc,*flags,'-c',source,'-o',obj]);print('CC',os.path.relpath(source,R),flush=True)
 elf=out/'ch582_2g4_receiver.elf'
 run([gcc,*flags,'-nostartfiles','--specs=nano.specs','--specs=nosys.specs',*objects,
      '-T'+str(S/'Ld/Link.ld'),'-L'+str(S/'LIB'),'-L'+str(S/'StdPeriphDriver'),
      '-Wl,--gc-sections,--print-memory-usage,-Map='+str(out/'ch582_2g4_receiver.map'),
      '-Wl,--start-group','-lCH58xBLE','-lISP583','-lc','-lm','-Wl,--end-group','-o',elf])
 for fmt,suffix in [('ihex','hex'),('binary','bin')]:run([TOOLS/'riscv-none-embed-objcopy.exe','-O',fmt,elf,out/('ch582_2g4_receiver.'+suffix)])
 run([TOOLS/'riscv-none-embed-size.exe',elf])
 manifest=dict(target='CH582F',baud=args.baud,sysclock=40000000,uart='UART1 remap PB12 RX / PB13 TX',elf_sha256=hashlib.sha256(elf.read_bytes()).hexdigest(),sources=[os.path.relpath(p,R) for p in sources])
 (out/'build-info.json').write_text(json.dumps(manifest,indent=2))
print('BUILD SUCCESS:',elf,flush=True)

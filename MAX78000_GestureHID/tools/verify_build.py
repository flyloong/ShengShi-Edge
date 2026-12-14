"""Validate both linked images and their shared-memory ABI; no hardware needed."""
from pathlib import Path
import re
import subprocess
import sys

root, cfs = map(Path, sys.argv[1:3])
build = root / 'm4/build'
def symbols(core, image):
    exe = cfs / f'Tools/gcc/{core}/bin/{core}-nm.exe'
    output = subprocess.check_output([str(exe), '-n', str(image)], text=True)
    return {m[3]: int(m[1], 16) for line in output.splitlines()
            if (m := re.match(r'^([0-9a-fA-F]+)\s+(\S)\s+(\S+)$', line))}

arm = symbols('arm-none-eabi', build / 'm4.elf')
rv = symbols('riscv-none-elf', build / 'buildrv/riscv.elf')
for name, table in [('M4', arm), ('RISC-V', rv)]:
    assert table['camera_shared'] == 0x2001C000, (name, 'camera shared address')
    assert table['gesture_ipc'] == 0x2001B000, (name, 'IPC address')
    assert table['mailbox'] == 0x2001BFF8, (name, 'SDK mailbox address')
    assert table['SystemCoreClock'] == 0x2001BFFC, (name, 'SDK clock address')
    assert 0x10000000 <= table['_text'] < 0x10080000, (name, 'code address')
    print(name, 'IPC/mailbox/clock addresses: PASS')
assert arm['kws_audio'] == 0x20017000, 'KWS buffer address'
assert arm['caches'] == 0x2001e000, 'Voice feature workspace address'
assert rv['__StackTop'] == 0x20017000, 'RV stack overlaps KWS audio'
assert arm['__HeapLimit'] - arm['_ebss'] >= 12288, 'Insufficient C heap for camera plus margin'
print('KWS audio region / RV boundary / camera heap reserve: PASS')
common = (build / 'buildrv/common_riscv.ld').read_text()
origin = int(re.search(r'__FlashStart\s*=\s*(0x[0-9a-fA-F]+)', common)[1],16)
assert origin == arm['_riscv_boot'], 'RISC-V load address differs from combined image'
rv_size = (build / 'buildrv/riscv.bin').stat().st_size
assert origin + rv_size <= 0x10080000, 'Flash overflow'
assert (build / 'm4.bin').stat().st_size <= 512*1024, 'Combined binary overflow'
print(f'RISC-V image at {origin:#x}, {rv_size} bytes: PASS')
print('Combined image and disjoint SRAM regions verified by linker assertions.')

# MAX78000's embedded RISC-V traps on FENCE despite toolchain acceptance.
objdump = cfs / 'Tools/gcc/riscv-none-elf/bin/riscv-none-elf-objdump.exe'
disassembly = subprocess.check_output([str(objdump), '-d', str(build / 'buildrv/riscv.elf')], text=True)
assert not re.search(r'\bfence(?:\.i)?\s', disassembly), 'Unsupported FENCE instruction in RISC-V image'
print('RISC-V unsupported FENCE instruction check: PASS')

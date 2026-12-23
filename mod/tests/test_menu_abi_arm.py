"""Verify native menu hook arguments, including the notebook's VFP/stack ABI."""
import struct
import subprocess
import sys
from fixture_paths import ROOT, GAME_CODE, read_ips
from unicorn import Uc, UC_ARCH_ARM, UC_MODE_ARM, UC_HOOK_CODE
from unicorn import arm_const as a

luma = '--luma' in sys.argv
build = ROOT / 'build' / ('luma' if luma else '')
folder = 'Luma3DS/luma/titles' if luma else 'Emulator'
dist = ROOT / 'dist/EU' / folder / '0004000000125600'
symbols = {p[-1]: int(p[0], 16) for line in subprocess.check_output(
    ['C:/devkitPro/devkitARM/bin/arm-none-eabi-nm.exe', '-n', str(build/'mod.elf')],
    text=True).splitlines() if len(p := line.split()) == 3}

def machine():
    u = Uc(UC_ARCH_ARM, UC_MODE_ARM)
    u.ctl_set_cpu_model(a.UC_CPU_ARM_1176)
    u.mem_map(0x100000, 0x1480000)
    u.mem_write(0x100000, (GAME_CODE/'exefs/code.bin').read_bytes())
    for off, data in read_ips((dist/'code.ips').read_bytes()):
        u.mem_write(0x100000+off, data)
    u.mem_map(0x08000000, 0x10000)
    u.reg_write(a.UC_ARM_REG_C1_C0_2, 0xf << 20)
    u.reg_write(a.UC_ARM_REG_FPEXC, 0x40000000)
    return u

STACK, STOP = 0x0800e000, 0x0800f000
for name, helper, original in (
    ('mm_notebook_update_hook', 'mm_notebook_update', 0x161bfc),
    ('mm_notebook_touch_hook', 'mm_notebook_touch', 0x5fd3e8),
):
    u = machine()
    registers = [0x08001000+i*16 for i in range(13)]
    floats = [0x3e800000+i for i in range(32)]
    stack_args = struct.pack('<4I', 0x3f400000, 0x3f600000, 0x12345678, 0x87654321)
    u.mem_write(STACK, stack_args)
    u.reg_write(a.UC_ARM_REG_CPSR, 0xa0000010)
    u.reg_write(a.UC_ARM_REG_SP, STACK)
    u.reg_write(a.UC_ARM_REG_LR, STOP)
    u.reg_write(a.UC_ARM_REG_FPSCR, 0x01000000)
    for i, v in enumerate(registers):u.reg_write(getattr(a, 'UC_ARM_REG_R'+str(i)), v)
    for i, v in enumerate(floats):u.reg_write(getattr(a, 'UC_ARM_REG_S'+str(i)), v)
    called = []

    def hook(vm, pc, size, data):
        if pc == symbols[helper]:
            if helper.endswith('touch'):
                assert vm.reg_read(a.UC_ARM_REG_R2) == floats[1]
                assert vm.reg_read(a.UC_ARM_REG_R3) == floats[2]
            lr = vm.reg_read(a.UC_ARM_REG_LR)
            # Stress the assembly save/restore, including values beyond the
            # C helper's parameters. Native code must see its original ABI.
            for i in range(13):vm.reg_write(getattr(a, 'UC_ARM_REG_R'+str(i)), 0xdead0000+i)
            for i in range(32):vm.reg_write(getattr(a, 'UC_ARM_REG_S'+str(i)), 0x3f000000+i)
            vm.reg_write(a.UC_ARM_REG_FPSCR, 0)
            vm.reg_write(a.UC_ARM_REG_CPSR, 0x50000010)
            vm.reg_write(a.UC_ARM_REG_PC, lr)
        elif pc == original:
            assert [vm.reg_read(getattr(a, 'UC_ARM_REG_R'+str(i))) for i in range(13)] == registers
            assert [vm.reg_read(getattr(a, 'UC_ARM_REG_S'+str(i))) for i in range(32)] == floats
            assert vm.reg_read(a.UC_ARM_REG_SP) == STACK
            assert bytes(vm.mem_read(STACK, len(stack_args))) == stack_args
            assert vm.reg_read(a.UC_ARM_REG_LR) == STOP
            assert vm.reg_read(a.UC_ARM_REG_FPSCR) == 0x01000000
            assert vm.reg_read(a.UC_ARM_REG_CPSR) & 0xf0000000 == 0xa0000000
            called.append(pc)
            vm.emu_stop()

    u.hook_add(UC_HOOK_CODE, hook)
    u.emu_start(symbols[name], STOP, count=10000)
    assert called == [original]

print('ARM_MM_NOTEBOOK_NATIVE_GPR_VFP_STACK_ABI_OK', 'luma' if luma else 'citra')

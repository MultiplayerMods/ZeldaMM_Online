"""Execute the patched player update and input reader in Unicorn: the player's
copy of the touch buttons I and II (0x1fa06c) adds ZL and ZR (held and
pressed); the touch still works; the open Hub keeps ZL and ZR; and the reader
no longer copies ZL and ZR onto L and R. With the comfort option off, ZL and
ZR are L and R again, as natively. No live process access.
"""
import struct
import subprocess
from fixture_paths import ROOT, GAME_CODE, read_ips
from unicorn import Uc, UC_ARCH_ARM, UC_MODE_ARM, UC_HOOK_CODE, UC_HOOK_INTR
from unicorn import arm_const as a

u = Uc(UC_ARCH_ARM, UC_MODE_ARM)
u.ctl_set_cpu_model(a.UC_CPU_ARM_1176)
u.mem_map(0x100000, 0x1410000)
u.mem_write(0x100000, (GAME_CODE/'exefs/code.bin').read_bytes())
u.mem_map(0x8000000, 0x100000)
for offset, data in read_ips((ROOT/'dist/EU/Emulator/0004000000125600/code.ips').read_bytes()):
    u.mem_write(0x100000 + offset, data)
nm = subprocess.check_output(['C:/devkitPro/devkitARM/bin/arm-none-eabi-nm.exe', '-n', str(ROOT/'build/mod.elf')],
                             text=True)
sym = {p[-1]: int(p[0], 16) for line in nm.splitlines() if len(p := line.split()) == 3}
u.reg_write(a.UC_ARM_REG_C1_C0_2, 0xf << 20)
u.reg_write(a.UC_ARM_REG_FPEXC, 0x40000000)
SOURCE, TOUCH, STATUS, PAD = 0x8010000, 0x8051000, 0x8052000, 0x7ac22c
ZL, ZR = 1 << 14, 1 << 15


def w(at, value):
    u.mem_write(at, struct.pack('<I', value))


def r(at):
    return struct.unpack('<I', u.mem_read(at, 4))[0]


hub = [0]


def hub_hook(vm, address, size, data):
    vm.reg_write(a.UC_ARM_REG_R0, hub[0])
    vm.reg_write(a.UC_ARM_REG_PC, vm.reg_read(a.UC_ARM_REG_LR))


u.hook_add(UC_HOOK_CODE, hub_hook, begin=sym['mr_game_hub_is_open'], end=sym['mr_game_hub_is_open'])


def update(held, pressed, touched=(0, 0)):
    """The player update's copy of the touch buttons: what the player reads."""
    w(PAD + 8, held)
    w(PAD + 12, pressed)
    u.mem_write(SOURCE + 0x10ed, bytes(touched))
    u.mem_write(TOUCH, bytes([0xee, 0xee]))
    u.reg_write(a.UC_ARM_REG_SP, 0x80fe000)
    u.reg_write(a.UC_ARM_REG_R0, SOURCE)
    u.reg_write(a.UC_ARM_REG_R1, TOUCH)
    u.emu_start(0x1fa06c, 0x1fa070, count=100000)
    return tuple(u.mem_read(TOUCH, 2))


assert update(0, 0) == (0, 0)
assert update(ZL, ZL) == (1, 1), 'ZL pressed: I held and pressed'
assert update(ZL, 0) == (1, 0), 'ZL held: I held'
assert update(ZL | ZR, ZR) == (3, 2), 'ZR pressed with ZL held'
# The touch's own state still comes through, ZL and ZR or not.
assert update(0, 0, (1, 1)) == (1, 1)
assert update(ZR, ZR, (1, 1)) == (3, 3)
# The open Hub turns its tabs with ZL and ZR.
hub[0] = 1
assert update(ZL | ZR, ZL | ZR, (2, 0)) == (2, 0)
hub[0] = 0



def shoulders(buttons):
    """The input reader's copy of ZL and ZR onto L and R: held, pressed, released."""
    for word in (8, 12, 16):
        w(STATUS + word, buttons)
    u.reg_write(a.UC_ARM_REG_SP, 0x80fe000)
    u.reg_write(a.UC_ARM_REG_R6, STATUS)
    u.emu_start(0x1166c0, 0x116718, count=100000)
    return [r(STATUS + word) for word in (8, 12, 16)]


assert shoulders(ZL | ZR) == [ZL | ZR] * 3, 'No L or R from ZL and ZR'

# The comfort option, on by default: off, I and II are the touch's alone and
# ZL and ZR are L and R again. The system services refuse; the configuration
# keeps its defaults.
CONFIG, L, R = 0xbe1000, 1 << 9, 1 << 8
u.reg_write(a.UC_ARM_REG_C13_C0_3, 0x80f0000)
u.hook_add(UC_HOOK_INTR, lambda vm, number, data: vm.reg_write(a.UC_ARM_REG_R0, 0xffffffff))
u.reg_write(a.UC_ARM_REG_SP, 0x80fe000)
u.reg_write(a.UC_ARM_REG_LR, 0x80ff000)
u.emu_start(sym['modrelay_config_init'], 0x80ff000, count=10_000_000)


def key(text):
    h = 2166136261
    for c in text.encode():
        h = ((h ^ c) * 16777619) & 0xFFFFFFFF
    return h


option = next(CONFIG + 32 + i*68 for i in range(r(CONFIG + 16)) if r(CONFIG + 32 + i*68) == key('comfort.item_buttons'))
assert r(option + 20) == 1, 'On by default'
# The game's Hub's language (modrelay/language.h), English until the player chooses.
language = [CONFIG + 32 + i*68 for i in range(r(CONFIG + 16)) if r(CONFIG + 32 + i*68) == key('profile.hub_language')]
assert len(language) == 1 and r(language[0] + 20) == 0, 'The Hub in English by default'
assert update(ZL, ZL) == (1, 1) and shoulders(ZL | ZR) == [ZL | ZR] * 3
w(option + 20, 0)
assert update(ZL | ZR, ZL | ZR, (2, 0)) == (2, 0)
assert shoulders(ZL) == [ZL | L] * 3 and shoulders(ZR) == [ZR | R] * 3 and shoulders(0) == [0] * 3
print('ARM_MM_ITEM_BUTTONS_ZL_ZR_OK')

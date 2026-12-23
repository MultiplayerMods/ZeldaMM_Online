"""The relay starts with the synchronizations the settings show: a setting
reaches it only when it changes, so its defaults must already be its own."""
import struct, subprocess
from fixture_paths import ROOT, GAME_CODE, read_ips
from unicorn import Uc, UC_ARCH_ARM, UC_MODE_ARM, UC_HOOK_INTR
from unicorn import arm_const as a

u = Uc(UC_ARCH_ARM, UC_MODE_ARM); u.ctl_set_cpu_model(a.UC_CPU_ARM_1176)
u.mem_map(0x100000, 0x1410000); u.mem_write(0x100000, (GAME_CODE / 'exefs/code.bin').read_bytes())
u.mem_map(0x8000000, 0x100000)
for offset, data in read_ips((ROOT / 'dist/EU/Emulator/0004000000125600/code.ips').read_bytes()):
    u.mem_write(0x100000 + offset, data)
nm = subprocess.check_output(['C:/devkitPro/devkitARM/bin/arm-none-eabi-nm.exe', '-n', str(ROOT / 'build/mod.elf')], text=True)
sym = {p[-1]: int(p[0], 16) for line in nm.splitlines() if len(p := line.split()) == 3}
u.mem_map(0x8300000, 0x1000); u.reg_write(a.UC_ARM_REG_C13_C0_3, 0x8300000)
u.hook_add(UC_HOOK_INTR, lambda cpu, *_: cpu.reg_write(a.UC_ARM_REG_R0, 0xffffffff))
u.reg_write(a.UC_ARM_REG_C1_C0_2, 0xf << 20); u.reg_write(a.UC_ARM_REG_FPEXC, 0x40000000)
STOP, SP, CONFIG, STATE = 0x80ff000, 0x80fe000, 0xbe1000, 0xb68000


def r(p): return struct.unpack('<I', u.mem_read(p, 4))[0]


def call(name):
    u.reg_write(a.UC_ARM_REG_SP, SP); u.reg_write(a.UC_ARM_REG_LR, STOP)
    u.emu_start(sym[name], STOP, count=2000000)
    assert u.reg_read(a.UC_ARM_REG_PC) == STOP, name + ' returns'


def applied(key):
    h = 2166136261
    for c in key.encode(): h = ((h ^ c) * 16777619) & 0xffffffff
    return next(r(CONFIG + 32 + i * 68 + 20) for i in range(r(CONFIG + 16)) if r(CONFIG + 32 + i * 68) == h)


call('modrelay_config_init')
call('mm_relay_gameplay_init')
# GameplayState: session, hub_session, mode, time_enabled, enemies_enabled, songs_enabled.
time_on, enemies_on, songs_on = struct.unpack('<3I', u.mem_read(STATE + 12, 12))
assert (applied('sync.time'), applied('sync.enemies'), applied('sync.songs')) == (1, 1, 1), 'All on by default'
assert (time_on, enemies_on, songs_on) == (1, 1, 1), 'The relay starts with the settings it shows'

# Each enemy and song choice: its own default, as the relay's selection masks.
import re
choices = (ROOT / 'src/game_data/relay_choices.h').read_text(encoding='utf-8')
masks = [[0, 0], [0]]
for table, mask in (('relay_enemy_choices', masks[0]), ('relay_song_choices', masks[1])):
    body = choices[choices.index(table):].split('};')[0]
    for key, bit in re.findall(r'\{"([^"]+)", (\d+), \d\}', body):
        if applied(key):
            mask[int(bit) // 32] |= 1 << (int(bit) % 32)
assert list(struct.unpack('<2I', u.mem_read(STATE + 24, 8))) == masks[0], 'Enemy choices as the relay starts'
assert struct.unpack('<I', u.mem_read(STATE + 32, 4))[0] == masks[1][0], 'Song choices as the relay starts'
print('ARM_MM_SYNC_DEFAULTS_OK')

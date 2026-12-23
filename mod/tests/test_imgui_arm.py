"""Execute the real ARM overlay with mocked OS/GPU submission.

Validate native transfer argument preservation, source-target geometry, and
the order that keeps MM's reused render target from replacing the bottom UI.
"""
import struct
import subprocess
from fixture_paths import ROOT, GAME_CODE, read_ips
from unicorn import Uc, UC_ARCH_ARM, UC_MODE_ARM, UC_HOOK_CODE, UC_HOOK_INTR
from unicorn import arm_const as a

nm = subprocess.check_output(['C:/devkitPro/devkitARM/bin/arm-none-eabi-nm.exe', '-n',
                              str(ROOT/'build/mod.elf')], text=True)
sym = {p[-1]: int(p[0], 16) for line in nm.splitlines() if len(p := line.split()) == 3}
STOP, STACK, LIST, REQUESTS = 0x800F000, 0x800E000, 0x8002000, 0x8003000
SOURCE, DEST = 0x1F200000, 0x14090000


def machine():
    u = Uc(UC_ARCH_ARM, UC_MODE_ARM)
    u.ctl_set_cpu_model(a.UC_CPU_ARM_1176)
    u.mem_map(0x100000, 0x1480000)
    u.mem_write(0x100000, (GAME_CODE/'exefs/code.bin').read_bytes())
    for offset, data in read_ips((ROOT/'dist/EU/Emulator/0004000000125600/code.ips').read_bytes()):
        u.mem_write(0x100000+offset, data)
    u.mem_map(0x8000000, 0x10000)
    u.mem_map(0x10000000, 0x10000)
    u.mem_map(0x14000000, 0x60000)
    u.reg_write(a.UC_ARM_REG_C13_C0_3, 0x10000000)
    u.reg_write(a.UC_ARM_REG_C1_C0_2, 0xF << 20)
    u.reg_write(a.UC_ARM_REG_FPEXC, 0x40000000)
    return u


def word(u, address):
    return struct.unpack('<I', u.mem_read(address, 4))[0]


def write(u, address, *words):
    u.mem_write(address, struct.pack('<'+'I'*len(words), *words))


def ret(u, value=0):
    u.reg_write(a.UC_ARM_REG_R0, value)
    u.reg_write(a.UC_ARM_REG_PC, u.reg_read(a.UC_ARM_REG_LR))


def call(u, address, args=()):
    u.reg_write(a.UC_ARM_REG_SP, STACK)
    u.reg_write(a.UC_ARM_REG_LR, STOP)
    for i, value in enumerate(args[:4]):
        u.reg_write(getattr(a, 'UC_ARM_REG_R'+str(i)), value)
    if len(args) > 4:
        write(u, STACK, *args[4:])
    u.emu_start(address, STOP, count=40_000_000)
    assert u.reg_read(a.UC_ARM_REG_PC) == STOP, 'ARM call must return normally'


# The native 12-argument transfer ABI is preserved; top copies never invoke UI.
for height in (320, 400):
    u = machine()
    args = [LIST, SOURCE, 512, 400, 0x8058, DEST, 240, height, 0x8051, 0x500, 0, 0x20]
    events = []

    def transfer_hook(vm, pc, size, data):
        if pc == 0x148BF8:
            actual = [vm.reg_read(getattr(a, 'UC_ARM_REG_R'+str(i))) for i in range(4)]
            sp = vm.reg_read(a.UC_ARM_REG_SP)
            actual += list(struct.unpack('<8I', vm.mem_read(sp, 32)))
            assert actual == args, 'Native transfer arguments must stay intact'
            events.append('native')
            ret(vm)
        elif pc == sym['mr_imgui_3ds_present_before_transfer']:
            assert events == ['native']
            events.append('overlay')
            ret(vm)

    u.hook_add(UC_HOOK_CODE, transfer_hook)
    call(u, sym['mm_imgui_transfer_hook'], args)
    assert events == (['native', 'overlay'] if height == 320 else ['native'])


def render_case(width, height):
    u = machine()
    # The SDK must use the same logical pixels as the native touch reader,
    # independently of the padded render target's dimensions.
    write(u, 0x10002000 + 46*4, 3)
    write(u, 0x10002000 + 56*4, 160 | 120 << 16, 1)
    write(u, 0x7B279C, LIST)
    write(u, LIST, 1, 0x14040000, 0x20000, 0x100, 0, 0x100, REQUESTS, 16, 2)
    native_bottom = struct.pack('<7I', 3, SOURCE, DEST, width | height << 16, 240 | 320 << 16, 8, 0)
    u.mem_write(REQUESTS, struct.pack('<7I', 1, 0x14040000, 0x100, 0, 0, 0, 0) + native_bottom)
    commands, events = [], []
    tick = [0]

    def native(vm, pc, size, data):
        if pc == sym['svcControlMemory']:
            sp = vm.reg_read(a.UC_ARM_REG_SP)
            assert word(vm, sp) == 0x10003
            write(vm, vm.reg_read(a.UC_ARM_REG_R0), 0x14000000)
            ret(vm)
        elif pc == sym['svcGetSystemTick']:
            tick[0] += 4_000_000
            vm.reg_write(a.UC_ARM_REG_R1, 0)
            ret(vm, tick[0])
        elif pc in (sym['mr_3ds_open_srv'], sym['mr_3ds_flush_data_cache']):
            ret(vm, 0xFFFFFFFF if pc == sym['mr_3ds_open_srv'] else 0)
        elif pc == 0x1366F4:
            count = vm.reg_read(a.UC_ARM_REG_R1)//4
            commands.extend(struct.unpack('<'+'I'*count, vm.mem_read(vm.reg_read(a.UC_ARM_REG_R0), count*4)))
            events.append('commands')
            ret(vm)
        elif pc == 0x14882C:
            if events and events[-1] == 'commands':
                count = word(vm, LIST+32)
                write(vm, REQUESTS+count*28, 1, 0x14041000, len(commands)*4, 0, 0, 0, 0)
                write(vm, LIST+32, count+1)
                events.append('split')
            ret(vm)
        elif pc == 0x129BA0:
            assert vm.reg_read(a.UC_ARM_REG_R0) == 0x3FFF
            events.append('invalidate')
            ret(vm)
        elif pc == 0x122678:
            ret(vm, 1)

    u.hook_add(UC_HOOK_CODE, native)
    # The system services refuse: the configuration keeps the default name.
    u.hook_add(UC_HOOK_INTR, lambda vm, number, data: vm.reg_write(a.UC_ARM_REG_R0, 0xFFFFFFFF))
    call(u, sym['modrelay_config_init'])
    call(u, sym['mm_imgui_init'])
    # The game's Hub read the embedded profile; open, it draws.
    call(u, sym['mr_game_hub_ready'])
    assert u.reg_read(a.UC_ARM_REG_R0) & 0xFF == 1, 'Hub not initialised'
    call(u, sym['mr_game_hub_open'])
    # ImGui's first frame measures its windows; subsequent frames draw them.
    for _ in range(3):
        call(u, sym['mr_imgui_3ds_present_before_transfer'])
        if commands:
            break
    assert events == ['commands', 'split', 'invalidate'], events
    assert word(u, LIST+32) == 3, 'Add one draw request and keep the original native transfer'
    assert word(u, REQUESTS+28) == 1, 'Draw ImGui before the original bottom copy'
    assert bytes(u.mem_read(REQUESTS+56, 28)) == native_bottom, 'Bottom source and destination stay native'
    registers, i = {}, 0
    while i+1 < len(commands):
        value, header = commands[i:i+2]
        extra = (header >> 20) & 0x7FF
        for n, v in enumerate([value] + commands[i+2:i+2+extra]):
            registers[(header & 0xFFFF) + (n if header & 0x80000000 else 0)] = v
        i += 2+extra+(extra & 1)
    assert registers[0x11D] == (SOURCE-0x07000000) >> 3, 'Render to native bottom source'
    assert registers[0x11E] == 0x01000000 | (319 << 12) | width, \
        'Keep native stride, but align flipped viewport/scissor to the 320 displayed rows'
    last = sym['_ZN8modrelay5imgui12_GLOBAL__N_16g_lastE']
    assert struct.unpack('<2f', u.mem_read(last+24, 8)) == (0.5, 0.5), \
        'Raw HID touch is normalized against 320x240, never padded dimensions'
    # Without new input the next frame sends the same drawing again; the one
    # after it builds ImGui's frame, where the newly measured window becomes
    # WasActive for native hit testing.
    drawing = list(commands)
    for rebuilt in (False, True):
        write(u, LIST+32, 2)
        u.mem_write(REQUESTS+28, native_bottom)
        start = len(commands)
        call(u, sym['mr_imgui_3ds_present_before_transfer'])
        assert (commands[start:] == drawing) != rebuilt, 'Every other unchanged frame repeats the last drawing'
    # The open Hub covers the whole screen: every touch is its own.
    status = 0x8001000
    for x, y, down, blocked in ((160, 120, 1, True), (160, 120, 0, False), (1, 1, 1, True)):
        u.mem_write(status, struct.pack('<HHBB', x, y, down, 0))
        call(u, sym['mm_imgui_touch_hook'], (0, status))
        assert u.reg_read(a.UC_ARM_REG_R0) == 1, 'Preserve native reader result'
        assert bytes(u.mem_read(status, 4)) == struct.pack('<HH', x, y)
        assert u.mem_read(status+4, 1)[0] == (0 if blocked else down), \
            f'Touches starting inside ImGui are hidden from the game: {(x,y,down,blocked)}'


render_case(512, 400)  # MM padded/shared target
render_case(240, 320)  # OoT-sized target
print('ARM_MM_IMGUI_NATIVE_TRANSFER_ABI_AND_INLINE_GPU_ORDER_OK')


def key(text):
    h = 2166136261
    for c in text.encode():
        h = ((h ^ c) * 16777619) & 0xFFFFFFFF
    return h


# The chat block sits after ImGui's image, and the bus tells the Hub DLL to
# look for it. A name chosen in the Hub replaces the system's; a blank one
# brings the system's back (here the default: the services refuse).
CONFIG, CHAT = 0xBE1000, 0x106B000
u = machine()
u.hook_add(UC_HOOK_INTR, lambda vm, number, data: vm.reg_write(a.UC_ARM_REG_R0, 0xFFFFFFFF))
call(u, sym['modrelay_config_init'])


def slot(name):
    return next(CONFIG+32+i*68 for i in range(word(u, CONFIG+16)) if word(u, CONFIG+32+i*68) == key(name))


slot('modrelay.chat')
assert struct.unpack('<3I', u.mem_read(CHAT, 12)) == (0x4C52444D, 0x54414843, 1), 'Chat block at its address'
REMOTE = 0x1070000
assert CHAT + word(u, CHAT+12) <= REMOTE, 'Chat block within its reserve'
# The remote Hub's block follows it in the reserve, before the connection.
slot('modrelay.remote')
assert struct.unpack('<3I', u.mem_read(REMOTE, 12)) == (0x4C52444D, 0x45544D52, 1), 'Remote Hub block at its address'
assert REMOTE + word(u, REMOTE+12) <= 0x1071000, 'Remote Hub block within the reserve'
assert word(u, CHAT+16) == word(u, CONFIG+20), 'Chat block names the mod'
custom = slot('profile.custom_nickname')
command = custom + word(u, custom+8)


def choose(name, sequence):
    u.mem_write(command+4, name.encode().ljust(48, b'\0'))
    write(u, command, sequence)
    call(u, sym['modrelay_config_tick'])
    return bytes(u.mem_read(slot('profile.system_nickname')+20, 48)).split(b'\0')[0].decode()


assert choose('Kafei', 2) == 'Kafei', 'The chosen name is announced'
assert choose('   ', 4) == 'Player', 'A blank name brings the system name back'
print('ARM_MM_CHAT_BLOCK_AND_CUSTOM_NICKNAME_OK')

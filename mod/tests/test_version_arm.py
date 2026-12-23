"""Validate the real ARM startup fingerprint against the complete patched ROM text."""

import json
import struct
import subprocess

from fixture_paths import GAME_CODE, ROOT
from relay_fixture import CONFIG
from unicorn import UC_ARCH_ARM, UC_HOOK_CODE, UC_HOOK_INTR, UC_MODE_ARM, Uc
from unicorn import arm_const as arm


def apply_patch(uc):
    uc.mem_write(0x100000, (GAME_CODE / "exefs/code.bin").read_bytes())
    patch = (ROOT / "dist/EU/Emulator/0004000000125600/code.ips").read_bytes()
    pos = 5
    while patch[pos:pos + 3] != b"EOF":
        offset = int.from_bytes(patch[pos:pos + 3], "big")
        length = int.from_bytes(patch[pos + 3:pos + 5], "big")
        uc.mem_write(0x100000 + offset, patch[pos + 5:pos + 5 + length])
        pos += 5 + length


source_header = (GAME_CODE / "exheader.bin").read_bytes()
citra_header = (ROOT / "dist/EU/Emulator/0004000000125600/exheader.bin").read_bytes()
application_memory_mib = {0: 64, 2: 96, 3: 80, 4: 72, 5: 32}
stock_memory = application_memory_mib[source_header[0x20e] >> 4] << 20
citra_memory = application_memory_mib[citra_header[0x20e] >> 4] << 20
stock_bss = struct.unpack_from("<I", source_header, 0x3c)[0]
citra_bss = struct.unpack_from("<I", citra_header, 0x3c)[0]
assert citra_memory - citra_bss >= stock_memory - stock_bss
assert (citra_header[0x20e] & 0x0f) == (source_header[0x20e] & 0x0f)

nm = subprocess.check_output(
    ["C:/devkitPro/devkitARM/bin/arm-none-eabi-nm.exe", "-n", str(ROOT / "build/mod.elf")], text=True
)
symbols = {name: int(address, 16) for line in nm.splitlines()
           if len(parts := line.split()) == 3 for address, _, name in [parts]}
uc = Uc(UC_ARCH_ARM, UC_MODE_ARM)
uc.ctl_set_cpu_model(arm.UC_CPU_ARM_1176)
uc.mem_map(0x100000, 0x1410000)
uc.mem_map(0x8000000, 0x10000)
apply_patch(uc)
stack = 0x800F000
end = 0x800FF00
uc.reg_write(arm.UC_ARM_REG_SP, stack)
uc.reg_write(arm.UC_ARM_REG_LR, end)
uc.emu_start(symbols["mm_check_rom"], end, count=12_000_000)
assert uc.reg_read(arm.UC_ARM_REG_PC) == end
assert uc.reg_read(arm.UC_ARM_REG_R0) == 1, "real patched EUR0 passes before original initialization"

native = []
uc.hook_add(UC_HOOK_CODE, lambda vm, pc, size, user: native.append(pc), begin=0x100024, end=0x100024)
uc.hook_add(UC_HOOK_INTR, lambda vm, interrupt, user: vm.emu_stop())
word = struct.unpack("<I", uc.mem_read(0x172A20, 4))[0]
uc.mem_write(0x172A20, struct.pack("<I", word ^ 1))
uc.reg_write(arm.UC_ARM_REG_SP, stack)
uc.emu_start(0x100000, end, count=12_000_000)
assert not native, "mismatched text never reaches native init or its hook addresses"
magic0, magic1, abi, size, count, game, _, _ = struct.unpack("<8I", uc.mem_read(CONFIG, 32))
assert (magic0, magic1, abi, size, count, game) == (0x4C52444D, 0x47464359, 2, 23072, 1, 0x1D7EB491)
key, kind = struct.unpack("<2I", uc.mem_read(CONFIG + 32, 8))
assert kind == 1 and key != 0 and uc.mem_read(CONFIG + 52, 4) == b"\0" * 4
manifest = json.loads((ROOT / "dist/EU/Emulator/manifest.json").read_text())
assert uc.mem_read(int(manifest["relay_pose_address"], 16), 4) == b"\0" * 4, "only the rejection diagnostic is exposed"
print("ARM_MM_ROM_COMPATIBILITY_ACCEPTANCE_AND_CONFIG_ONLY_REJECTION_OK")

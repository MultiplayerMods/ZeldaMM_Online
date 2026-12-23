import struct

CONFIG = 0xBE1000
NAME = 0xB60000
CLOCK = NAME + 32 + 4 * (16 + 48)
ENEMY = CLOCK + 32 + 4 * (16 + 24)
SONG = ENEMY + 32 + 4 * (16 + 4684)


def read32(uc, address):
    return struct.unpack("<I", uc.mem_read(address, 4))[0]


def config(uc, key, value):
    hash_key = 2166136261
    for byte in key.encode("ascii"):
        hash_key = ((hash_key ^ byte) * 16777619) & 0xFFFFFFFF
    for i in range(read32(uc, CONFIG + 16)):
        slot = CONFIG + 32 + i * 68
        if read32(uc, slot) == hash_key:
            command = slot + read32(uc, slot + 8)
            revision = read32(uc, command) + 2
            uc.mem_write(command + 4, value.ljust(48, b"\0"))
            uc.mem_write(command, struct.pack("<I", revision))
            return
    raise AssertionError("Missing configuration slot: " + key)


def mailbox(uc, lane, slot):
    capacity = read32(uc, lane + 24)
    assert capacity
    return lane + 32 + (16 + capacity) * slot


def push(uc, lane, payload, *, peer=3, slot=1):
    address = mailbox(uc, lane, slot)
    sequence = read32(uc, address) + 2
    uc.mem_write(address, struct.pack("<4I", sequence, len(payload), peer, 1) + payload)


def outgoing(uc, lane):
    address = mailbox(uc, lane, 0)
    sequence, size, peer, kind = struct.unpack("<4I", uc.mem_read(address, 16))
    assert sequence and not sequence & 1 and not peer and kind == 1
    return bytes(uc.mem_read(address + 16, size))

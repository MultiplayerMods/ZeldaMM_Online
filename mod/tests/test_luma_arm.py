"""Check the Luma3DS package: RX code ranges set at startup and the ExHeader it relies on."""
import struct,subprocess
from fixture_paths import ROOT,GAME_CODE,read_ips
from unicorn import Uc,UC_ARCH_ARM,UC_MODE_ARM,UC_HOOK_INTR
from unicorn import arm_const as a
PACKAGE=ROOT/'dist/EU/Luma3DS/luma/titles/0004000000125600'
def check(ok,why):
 if not ok:raise AssertionError(why)

# The bootstrap sets RX on the payload and the menu range, then closes its handle.
u=Uc(UC_ARCH_ARM,UC_MODE_ARM);u.ctl_set_cpu_model(a.UC_CPU_ARM_1176)
u.mem_map(0x100000,0x1410000);u.mem_write(0x100000,(GAME_CODE/'exefs/code.bin').read_bytes())
u.mem_map(0x8000000,0x100000)
patch=(PACKAGE/'code.ips').read_bytes()
for offset,data in read_ips(patch):u.mem_write(0x100000+offset,data)
nm=subprocess.check_output(['C:/devkitPro/devkitARM/bin/arm-none-eabi-nm.exe','-n',str(ROOT/'build/luma/mod.elf')],text=True)
sym={p[-1]:int(p[0],16)for line in nm.splitlines()if len(p:=line.split())==3}
calls=[]
def svc(uc,intno,data):
 number=struct.unpack('<I',uc.mem_read(uc.reg_read(a.UC_ARM_REG_PC)-4,4))[0]&0xffffff
 regs=[uc.reg_read(getattr(a,'UC_ARM_REG_R%d'%i))for i in range(6)]
 calls.append((number,regs))
 uc.reg_write(a.UC_ARM_REG_R0,0)
 if number==0x27:uc.reg_write(a.UC_ARM_REG_R1,0x55)
u.hook_add(UC_HOOK_INTR,svc)
u.reg_write(a.UC_ARM_REG_SP,0x80fe000);u.reg_write(a.UC_ARM_REG_LR,0x80ff000)
u.reg_write(a.UC_ARM_REG_R0,sym['mm_luma_code_ranges']);u.reg_write(a.UC_ARM_REG_R1,3)
u.emu_start(sym['mr_luma_enable_code'],0x80ff000,count=1000)
check(u.reg_read(a.UC_ARM_REG_R0)==0,'code ranges enabled')
check([c[0] for c in calls]==[0x27,0x70,0x70,0x70,0x23],'duplicate handle, three protections, close')
check(calls[0][1][1]==0xffff8001,'real handle of the current process')
check(calls[1][1]==[0x55,0x7cf000,0,0x11000,6,5] and calls[2][1]==[0x55,0x7e1000,0,0x1c000,6,5],
      'payload and menu range set RX, the state page between them stays writable')
check(calls[3][1]==[0x55,sym['mr_imgui_code_start'],0,sym['mr_imgui_code_size'],6,5],
      'only the ImGui code pages are executable; its data stays writable')
check(calls[4][1][0]==0x55,'handle closed')
check(all(0x61cd8c<=sym[name]<0x61cd8c+0x274 for name in('mr_luma_enable_code','mr_luma_abort','mm_luma_code_ranges')),
      'enable code runs from the cave, before the module is executable')

# ExHeader: data covers every IPS record, the BSS ends where the module's
# memory ends, ControlProcessMemory and APT:U are allowed, 80 MiB requested.
header=(PACKAGE/'exheader.bin').read_bytes()
data_address,pages,data_size,bss=struct.unpack_from('<4I',header,0x30)
end=max(0x100000+off+len(data) for off,data in read_ips(patch))
check(data_address+data_size>=end and data_size==pages<<12,'file-backed data covers the IPS records')
check(data_address+data_size+bss>=0x1570000,'BSS reaches the ImGui arena end')
descriptors=[struct.unpack_from('<I',header,s+4*i)[0]for s in(0x370,0x770)for i in range(28)]
check(descriptors.count(0xf4010000)==2,'svcControlProcessMemory allowed in both copies')
for s in(0x250,0x650):
 check(b'APT:U\0\0\0' in[header[s+8*i:s+8*i+8]for i in range(32)],'APT:U service allowed')
check(header[0x20e]>>4==3,'80 MiB application memory')
print('LUMA_OK')

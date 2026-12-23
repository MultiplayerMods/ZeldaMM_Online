"""Execute the notebook Multiplayer button hooks on a fake bottom-screen layout; no live process access."""
import json,random,re,struct,subprocess
from fixture_paths import ROOT,GAME_CODE,read_ips
from unicorn import Uc,UC_ARCH_ARM,UC_MODE_ARM,UC_HOOK_CODE,UC_HOOK_INTR
from unicorn import arm_const as a
u=Uc(UC_ARCH_ARM,UC_MODE_ARM);u.ctl_set_cpu_model(a.UC_CPU_ARM_1176)
u.mem_map(0x100000,0x1410000);u.mem_write(0x100000,(GAME_CODE/'exefs/code.bin').read_bytes())
u.mem_map(0x8000000,0x100000)
patch=(ROOT/'dist/EU/Emulator/0004000000125600/code.ips').read_bytes()
for offset,data in read_ips(patch):u.mem_write(0x100000+offset,data)
nm=subprocess.check_output(['C:/devkitPro/devkitARM/bin/arm-none-eabi-nm.exe','-n',str(ROOT/'build/mod.elf')],text=True)
sym={p[-1]:int(p[0],16)for line in nm.splitlines()if len(p:=line.split())==3}
u.reg_write(a.UC_ARM_REG_C1_C0_2,0xf<<20);u.reg_write(a.UC_ARM_REG_FPEXC,0x40000000)
LAYOUT=0x8000000;ALL=0x8001000;FACE=0x8002000;GEO=0x8003000;TEX=0x8004000;DESC=0x8005000;MAP=0x8006000
SRC=0x8040000;PIX=0x8060000;STOP=0x80ff000;SP=0x80fe000
CONN=int(json.loads((ROOT/'dist/EU/Emulator/manifest.json').read_text())['connection_address'],16)
CONFIG=0xbe1000;layout=json.loads((ROOT/'dist/EU/Emulator/layout.json').read_text())
# Thread creation succeeds; every other system call fails. IPC requests are
# recorded from the thread's command buffer.
TLS=0x80f0000;u.reg_write(a.UC_ARM_REG_C13_C0_3,TLS);requests=[]
def svc(uc,intno,data):
 number=struct.unpack('<I',uc.mem_read(uc.reg_read(a.UC_ARM_REG_PC)-4,4))[0]&0xffffff
 if number==0x32:requests.append(struct.unpack('<5I',uc.mem_read(TLS+0x80,20)))
 uc.reg_write(a.UC_ARM_REG_R0,0 if number==8 else 0xffffffff)
u.hook_add(UC_HOOK_INTR,svc)
def flushed():return[(q[1],q[2])for q in requests if q[0]==0x80082 and q[3:]==(0,0xffff8001)]

def w(p,v):u.mem_write(p,struct.pack('<I',v&0xffffffff))
def r(p):return struct.unpack('<I',u.mem_read(p,4))[0]
def f(p):return struct.unpack('<f',u.mem_read(p,4))[0]
def bits(x):return struct.unpack('<I',struct.pack('<f',x))[0]
def check(ok,why):
 if not ok:raise AssertionError(why)
def cstr(p):return bytes(u.mem_read(p,32)).split(b'\0')[0].decode()
def fnv(text):
 h=2166136261
 for c in text.encode():h=((h^c)*16777619)&0xffffffff
 return h
TRANSPORT=r(sym['mm_transport'])
panes={'place_name01_pane':FACE,'btn_map_g':MAP};sounds=[];native=[]
def hook(uc,pc,size,data):
 if pc==0x13be78:uc.reg_write(a.UC_ARM_REG_R0,panes.get(cstr(uc.reg_read(a.UC_ARM_REG_R1)),0))
 elif pc==0x2006e4:sounds.append(uc.reg_read(a.UC_ARM_REG_R0))
 elif pc in (0x161bfc,0x5fd3e8):native.append((pc,uc.reg_read(a.UC_ARM_REG_R0),uc.reg_read(a.UC_ARM_REG_R1)))
 else:return
 uc.reg_write(a.UC_ARM_REG_PC,uc.reg_read(a.UC_ARM_REG_LR))
for pc in (0x13be78,0x2006e4,0x161bfc,0x5fd3e8):u.hook_add(UC_HOOK_CODE,hook,begin=pc,end=pc)
def call(pc,*args,s=()):
 u.reg_write(a.UC_ARM_REG_SP,SP);u.reg_write(a.UC_ARM_REG_LR,STOP)
 for i,v in enumerate(args):u.reg_write(a.UC_ARM_REG_R0+i,v)
 for i,v in enumerate(s):u.reg_write(a.UC_ARM_REG_S0+i,bits(v))
 u.emu_start(sym.get(pc,pc),STOP,count=3_000_000)

# The game's vtable of the notebook bottom layout now enters the hooks.
check(r(0x63c494)==sym['mm_notebook_update_hook'] and r(0x63c498)==sym['mm_notebook_touch_hook'],'vtable entries patched')

# Fake layout: root pane whose only child is "all", eight native children.
w(LAYOUT+0x1c,0x8000400);w(0x8000400,ALL)
w(ALL+0x14,0x8001200);w(ALL+0x18,8)
for i in range(8):w(0x8001200+4*i,0x8010000+0x200*i)
w(FACE+0x08,0x8020000);w(FACE+0x0c,2);w(FACE+0x28,GEO)
w(GEO,0x63ce98);w(GEO+0x10,TEX)
for i in range(16):w(GEO+0x3c+4*i,bits(0.5))
w(TEX+4,0x62787463);w(TEX+0x4c,DESC)
w(DESC+8,0x675b);w(DESC+0x10,0x01000200);w(DESC+0x14,SRC);w(DESC+0x18,0x20000);w(DESC+0x20,PIX)
w(MAP+0x40,0);w(MAP+0x88,0x300)
rng=random.Random(5);atlas=bytes(rng.randrange(256)for _ in range(0x20000))
u.mem_write(SRC,atlas);u.mem_write(PIX,atlas)

# Reference composition, written independently of the C code.
H=(ROOT/'src/connection_labels.h').read_text(encoding='utf-8')
masks=[int(v,16)for v in re.findall(r'0x([0-9a-f]{2})',H.split('label_masks')[1])]
LH=int(re.search(r'LabelHeight = (\d+)',H).group(1))
def ink(l,x,y):
 if not(0<=x<66 and 0<=y<LH):return 0
 return masks[(l*LH+y)*33+x//2]>>(0 if x&1 else 4)&15
def shadow(l,x,y):return max(ink(l,x+dx,y+dy)for dx in(-1,0,1)for dy in(-1,0,1))
def blk(x,y):c,q=x//4,y//4;return(((q//2)*64+c//2)*4+(q&1)*2+(c&1))*16
MOD=[(2,8),(5,17),(9,29),(13,42),(18,60),(24,80),(33,106),(47,183)]
def average(block):
 q=struct.unpack('<Q',block[8:16])[0];hi=q>>32
 if hi&2:
  base=[(hi>>s)&31 for s in(27,19,11)];delta=[((hi>>(s-3))&7)-(8 if(hi>>(s-3))&4 else 0)for s in(27,19,11)]
  cols=[[v<<3|v>>2 for v in base],[(v+d)<<3|(v+d)>>2 for v,d in zip(base,delta)]]
 else:cols=[[((hi>>(s+1))&15)*17 for s in(27,19,11)],[((hi>>(s-3))&15)*17 for s in(27,19,11)]]
 sums=[0,0,0]
 for p in range(16):
  x,y=p//4,p%4;half=(y>=2)if hi&1 else(x>=2);t=(hi>>(2 if half else 5))&7
  m=MOD[t][(q>>p)&1];m=-m if(q>>(16+p))&1 else m
  for i in range(3):sums[i]+=min(255,max(0,cols[half][i]+m))
 return[s//16 for s in sums]
def text_base(block):
 base=2|7<<2|7<<5
 for i,v in enumerate(average(block)):
  level=min(255,v+47);base|=min(range(32),key=lambda t:abs((t<<3|t>>2)-level))<<(27-8*i)
 return base
def compose(label):
 out={}
 for row in range(0,36,4):
  base=text_base(atlas[blk(4,140+row):blk(4,140+row)+16])
  for col in range(0,80,4):
   edge=col<8 or col>=76;x,y=col-7,row-17
   if(12<=row<32 and not edge)or any(shadow(label,x+dx,y+dy)for dx in range(4)for dy in range(4)):
    sel=0
    for c in range(4):
     for q in range(4):
      k=ink(label,x+c,y+q)
      if k>=11:sel|=1<<(c*4+q)
      elif k<5:sel|=(0x10001 if shadow(label,x+c,y+q)>=6 else 0x10000)<<(c*4+q)
    out[(col,row)]=b'\xff'*8+struct.pack('<II',sel,base)
   else:
    s=blk(col if col<8 else 56 if col>=76 else 8,140+row);out[(col,row)]=atlas[s:s+16]
 return out
def face_matches(label):
 for(col,row),data in compose(label).items():
  d=blk(344+col,176+row)
  if bytes(u.mem_read(PIX+d,16))!=data:return False
 return True

call('mm_notebook_init')
call('mm_notebook_update_hook',LAYOUT,s=(1/60,))
check(native and native[-1][:2]==(0x161bfc,LAYOUT),'update continues natively with the layout')
check(r(ALL+0x18)==9 and r(r(ALL+0x14)+32)==FACE,'face pane hangs last under all')
check([r(r(ALL+0x14)+4*i)for i in range(8)]==[0x8010000+0x200*i for i in range(8)],'native children kept in order')
check(r(FACE+8)==ALL and r(FACE+0x0c)==8,'face pane parent and index')
check([f(GEO+o)for o in(0x14,0x18,0x20,0x24)]==[160,204,80,34],'face screen rectangle')
check(abs(f(GEO+0x28)-344/512)<1e-6 and abs(f(GEO+0x2c)-178/256)<1e-6 and abs(f(GEO+0x30)-80/512)<1e-6 and abs(f(GEO+0x34)-34/256)<1e-6,'face texture rectangle')
check(all(f(GEO+0x3c+4*i)==1.0 for i in range(16)),'face drawn at full brightness')
check(f(MAP+0x3c)==-50 and r(MAP+0x84)&0x300==0x300 and r(MAP+0x88)&0x100==0,'map button moved left')
check(face_matches(0),'Multiplayer face composed from the Rappel tab')
check(flushed()==[(PIX+22*4096,5*4096)],'painted tile rows written back for the GPU')
check(bytes(u.mem_read(SRC,0x20000))==atlas,'loader copy untouched')
before=bytes(u.mem_read(PIX,0x20000))
call('mm_notebook_update_hook',LAYOUT,s=(1/60,))
check(bytes(u.mem_read(PIX,0x20000))==before and r(ALL+0x18)==9,'steady frames change nothing')

# Tap on the button: darkens while held, starts the connection on release.
call('mm_notebook_touch_hook',LAYOUT,1,0,s=(1/60,200.0,220.0))
check(native[-1]==(0x5fd3e8,LAYOUT,1),'touch dispatch continues natively')
check(abs(f(GEO+0x3c)-0.7)<1e-6 and f(GEO+0x48)==1.0,'held button darkens, alpha kept')
call('mm_notebook_touch_hook',LAYOUT,0,0,s=(1/60,0.0,0.0))
check(r(CONN+8)==1 and sounds==[0x10007a7],'release on the button starts the connection')
check(f(GEO+0x3c)==1.0,'released button brightens')
call('mm_notebook_update_hook',LAYOUT,s=(1/60,))
check(face_matches(0),'label waits for the server')
w(TRANSPORT+layout['transport_mode_offset'],1)
before=bytes(u.mem_read(PIX,0x20000))
call('mm_notebook_update_hook',LAYOUT,s=(1/60,))
check(bytes(u.mem_read(PIX,0x20000))==before and face_matches(0),'Multiplayer face kept on the network')

# A touch that starts elsewhere does not switch, even if it ends on the button.
call('mm_notebook_touch_hook',LAYOUT,1,0,s=(1/60,40.0,100.0))
call('mm_notebook_touch_hook',LAYOUT,1,0,s=(1/60,200.0,220.0))
check(f(GEO+0x3c)==1.0,'button stays lit for a touch from elsewhere')
call('mm_notebook_touch_hook',LAYOUT,0,0,s=(1/60,0.0,0.0))
check(len(sounds)==1,'touch from elsewhere ignored')
# Sliding off the button before release cancels the tap.
call('mm_notebook_touch_hook',LAYOUT,1,0,s=(1/60,200.0,220.0))
call('mm_notebook_touch_hook',LAYOUT,1,0,s=(1/60,150.0,220.0))
call('mm_notebook_touch_hook',LAYOUT,0,0,s=(1/60,0.0,0.0))
check(len(sounds)==1,'tap cancelled off the button')

# A reloaded atlas loses the face; the next frame paints it again.
u.mem_write(PIX,atlas)
call('mm_notebook_update_hook',LAYOUT,s=(1/60,))
check(face_matches(0),'face repainted after an atlas reload')
# A rebuilt layout gets the button again.
w(ALL+0x14,0x8001200);w(ALL+0x18,8);w(FACE+8,0x8020000)
call('mm_notebook_update_hook',LAYOUT,s=(1/60,))
check(r(ALL+0x18)==9 and r(FACE+8)==ALL,'button installed again on a new layout')
# Other layouts are left alone.
call('mm_notebook_touch_hook',0x8090000,1,0,s=(1/60,200.0,220.0))
check(f(GEO+0x3c)==1.0,'touches of another layout ignored')

# A Hub session owns the link: the button stays, and still answers a tap.
w(CONFIG+16,1);w(CONFIG+32,fnv('profile.session'));w(CONFIG+52,7)
call('mm_notebook_update_hook',LAYOUT,s=(1/60,))
check(f(GEO+0x48)==1.0 and f(MAP+0x3c)==-50,'button kept during a Hub session')
call('mm_notebook_touch_hook',LAYOUT,1,0,s=(1/60,200.0,220.0))
call('mm_notebook_touch_hook',LAYOUT,0,0,s=(1/60,0.0,0.0))
check(len(sounds)==2,'button answers a tap during a Hub session')
w(CONFIG+16,0)
call('mm_notebook_update_hook',LAYOUT,s=(1/60,))
check(f(GEO+0x48)==1.0 and f(MAP+0x3c)==-50,'button kept after the Hub session')
print('NOTEBOOK_OK')

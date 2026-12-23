"""Build the version-checked MM visual network IPS and extended ExHeader, for Citra or Luma3DS."""
import argparse,hashlib,json,os,re,shutil,struct,subprocess,sys
from pathlib import Path
from check_enemy_catalog import check as check_enemy_catalog

ROOT=Path(__file__).resolve().parents[1]
PROJECT=ROOT.parent


def find_sdk():
    """ModRelay: MODRELAY_SDK, else a ModRelay folder beside this repository or one of its parents."""
    if os.environ.get('MODRELAY_SDK'):
        return Path(os.environ['MODRELAY_SDK'])
    for parent in PROJECT.parents:
        if (parent/'ModRelay/include/modrelay').is_dir():
            return parent/'ModRelay'
    raise SystemExit('ModRelay introuvable : clonez-le a cote de ce depot ou indiquez-le dans MODRELAY_SDK.')


SDK=find_sdk()
COMMON=PROJECT/'Common'  # engine code shared with Ocarina of Time 3D (git submodule)
if not (COMMON/'include').is_dir():
    raise SystemExit('Common est vide : lancez git submodule update --init.')
sys.path.insert(0,str(SDK/'backends/3ds'))
from patch import apply_ips, arm_branch, blob_records, encode_ips
from exheader import MEMORY_MODE_OFFSET, allow_service, configure_luma, fingerprint, set_application_memory_mode
from imgui_build import compile_imgui, linker_sections
sys.path.insert(0, str(SDK / 'tools'))
from embed_profile import profile_blob
from contract_keys import KEYS
from licenses import copy_licenses
sys.path.insert(0,str(SDK/'backends/recomp'))
from modrelay_recomp.ctr import make_patch as make_recomp_patch

PROFILE_ADDRESS = 0xbe8000
CONFIG_ADDRESS = 0xbe1000
PARTY_ADDRESS = 0xbf0000
POSE_ADDRESS = 0xcd8000
IMGUI_ADDRESS = 0xfcf000
# The chat follows ImGui (src/hub.h: MM_CHAT_ADDRESS), then the connection.
IMGUI_LIMIT = 0x9c000
CHAT_ADDRESS = IMGUI_ADDRESS + IMGUI_LIMIT
CONNECTION_ADDRESS = 0x1071000
IMGUI_ZONE = 0x1470000
IMGUI_ZONE_END = IMGUI_ZONE + 0x100000
BSS_EXTENSION = IMGUI_ZONE_END - (0x6b1000 + 0x11d938)
APPLICATION_MEMORY_MODE = 3  # 80 MiB application memory
CONNECTION_END = 0x146e938  # MM_CONNECTION_END in src/connection.h

GAME=json.loads((PROJECT/'game.json').read_text(encoding='utf-8'))
MOD_ID=json.loads((PROJECT/'mod.json').read_text(encoding='utf-8-sig'))['id']
SHA=GAME['sourceSha256']
TITLE=int(GAME['titleId'],16)
BASE=0x100000;CAVE=0x61cd8c;CAVE_SIZE=0x274;PAYLOAD=0x7cf000;STATE=0x7e0000
# Menu code has its own range between the visual state and the menu state.
MENUS=0x7e1000;MENUS_END=0x7fd000
FONT=0xae0000;FONT_END=0xb50000
HOOKS={0x2b5d84:('mm_horse_update_hook',bytes.fromhex('f04f2de9')),
       0x190ea4:('mm_distance_actor_hook',bytes.fromhex('200a30ee')),
       0x436c20:('mm_distance_grass_group_hook',bytes.fromhex('8561f6eb')),
       0x436ebc:('mm_distance_grass_blade_hook',bytes.fromhex('de60f6eb')),
       0x51828c:('mm_distance_rock_small_hook',bytes.fromhex('3e0a94ed')),
       0x534ea0:('mm_distance_rock_large_hook',bytes.fromhex('3e0a94ed')),
       0x487288:('mm_distance_bombrock_hook',bytes.fromhex('3e0a94ed')),
       0x4876ec:('mm_distance_hammerrock_hook',bytes.fromhex('3e0a90ed')),
       0x4a8014:('mm_distance_bombrock_pieces_hook',bytes.fromhex('3e0a94ed')),
       0x4dbdbc:('mm_distance_hugerock_hook',bytes.fromhex('f80094e5')),
       0x20d280:('mm_visibility_begin_hook',bytes.fromhex('58009fe5')),
       0x21ac14:('mm_visibility_show_hook',bytes.fromhex('a00090e5')),
       0x21ac24:('mm_visibility_hide_hook',bytes.fromhex('a00090e5')),
       0x191214:('mm_enemy_spawn_hook',bytes.fromhex('f0472de9')),
       0x191394:('mm_enemy_destroy_hook',bytes.fromhex('f0472de9')),
       0x1f9038:('mm_player_hook',bytes.fromhex('f04f2de9')),
       0x2240ec:('mm_model_hook',bytes.fromhex('10402de9')),
       0x224130:('mm_skeleton_hook',bytes.fromhex('980094e5')),
       0x1f71ec:('mm_destroy_hook',bytes.fromhex('f0472de9')),
       0x1ee6c4:('mm_free_hook',bytes.fromhex('000051e3')),
       0x17281c:('mm_time_begin_hook',bytes.fromhex('ff5f2de9')),
       0x172a18:('mm_time_advance_hook',bytes.fromhex('d4029fe5')),
       0x3168fc:('mm_time_npc_hook',bytes.fromhex('0140a0e1')),
       0x60415c:('mm_song_choice_hook',bytes.fromhex('f0472de9')),
       0x606a90:('mm_song_window_hook',bytes.fromhex('f0412de9')),
       0x22074c:('mm_song_spawn_hook',bytes.fromhex('70402de9')),
       0x2a79b8:('mm_song_gossip_hook',bytes.fromhex('f04f2de9')),
       0x2ac3e8:('mm_song_storm_tag_hook',bytes.fromhex('831c81e2')),
       0x2ac444:('mm_song_oath_tag_hook',bytes.fromhex('10402de9')),
       0x3a983c:('mm_song_effect_end_hook',bytes.fromhex('f0432de9')),
       0x3a9c50:('mm_song_warp_end_hook',bytes.fromhex('f0402de9')),
       0x5bb9b0:('mm_title_hook',bytes.fromhex('ebf3ffeb')),
       0x123e74:('mm_apt_parameter_hook',bytes.fromhex('041094e5')),
       0x104398:('mm_reserve_native_heap',bytes.fromhex('024840e2')),
       0x1244b0:('mm_close_application_hook',bytes.fromhex('f05f2de9')),
       # The pad reader's copy of ZL and ZR onto L and R (src/item_buttons.c).
       0x1166c8:('mm_shoulder_hook',bytes.fromhex('010910e3'))}
# Read-only vtable entries redirected to a hook that continues natively.
VTABLE_HOOKS={0x63c494:('mm_notebook_update_hook',0x161bfc),
              0x63c498:('mm_notebook_touch_hook',0x5fd3e8),
              # The class most pause screens share, Quest Status among them.
              0x63c804:('mm_quest_update_hook',0x161bfc),
              0x63c808:('mm_quest_touch_hook',0x5fd3e8)}
# The player update's copy of the touch buttons I and II: ZL and ZR as well.
ITEM_CALLS={0x1fa06c:('mm_item_buttons_copy',0xeb00472b)}
IMGUI_CALLS = {0x1368cc: ('mm_imgui_transfer_hook', 0xeb0048c9),
               0x1161c8: ('mm_imgui_touch_hook', 0xeb00312a),
               0x116698: ('mm_imgui_pad_hook', 0xeb002dda)}
IMGUI_NATIVE = {0x148bf8: 0xe92d5fff, 0x122678: 0xe92d4010, 0x121e08: 0xe92d4070,
                0x129ba0: 0xe59f1140, 0x1366f4: 0xe92d41f0, 0x14882c: 0xe92d41f0,
                0x1297e0: 0x7b2700}
# Menus and the native connection, with the ModRelay transport and 3DS driver.
MENU_SOURCES=(ROOT/'src/title_connection.c',ROOT/'src/notebook_connection.c',ROOT/'src/quest_connection.c',
              ROOT/'src/menu_layout.c',ROOT/'src/item_buttons.c',ROOT/'src/connection.c',
              SDK/'src/transport.c',SDK/'src/link.c',SDK/'backends/3ds/native.c',SDK/'backends/3ds/link_thread.c',
              SDK/'backends/3ds/storage.c',SDK/'src/settings.c',SDK/'backends/3ds/nickname.c')

def main():
    parser=argparse.ArgumentParser()
    parser.add_argument('--devkitarm',default='C:/devkitPro/devkitARM')
    parser.add_argument('--game-code',type=Path,default=PROJECT/GAME['gameCode'])
    parser.add_argument('--platform',choices=('citra','luma'),default='citra')
    # --dist holds Emulator/Luma3DS/Recomp, --build the intermediate files.
    game_version=json.loads((PROJECT/'mod.json').read_text(encoding='utf-8-sig'))['gameVersion']
    parser.add_argument('--dist',type=Path,default=ROOT/'dist'/game_version)
    parser.add_argument('--build',type=Path,default=ROOT/'build')
    args=parser.parse_args()
    luma=args.platform=='luma'
    code=(args.game_code/'exefs/code.bin').read_bytes()
    header=(args.game_code/'exheader.bin').read_bytes()
    if hashlib.sha256(code).hexdigest()!=SHA:raise SystemExit('MM EUR0 code hash mismatch; no patch written')
    check_enemy_catalog(ROOT,code)
    if struct.unpack_from('<Q',header,0x200)[0]!=TITLE:raise SystemExit('Wrong title ID')
    if code[:4]!=bytes.fromhex('070000eb') or any(code[CAVE-BASE:CAVE-BASE+CAVE_SIZE]):raise SystemExit('Wrong entry or non-empty cave')
    if struct.unpack_from('<II',code,0x40)!=(0x6b0b64,0x7ce49c):raise SystemExit('Unexpected native BSS clear loop')
    for address,(_,expected) in HOOKS.items():
        if code[address-BASE:address-BASE+len(expected)]!=expected:raise SystemExit('Hook bytes mismatch: %x'%address)
    for address,(_,expected) in VTABLE_HOOKS.items():
        if struct.unpack_from('<I',code,address-BASE)[0]!=expected:raise SystemExit('Vtable entry mismatch: %x'%address)
    for address,(_,expected) in ITEM_CALLS.items():
        if struct.unpack_from('<I',code,address-BASE)[0]!=expected:raise SystemExit('Item call mismatch: %x'%address)
    for address,expected in {**{a: w for a,(_,w) in IMGUI_CALLS.items()}, **IMGUI_NATIVE}.items():
        if struct.unpack_from('<I',code,address-BASE)[0]!=expected:raise SystemExit('ImGui ABI mismatch: %x'%address)
    build=args.build/('luma' if luma else '')
    metadata=args.dist/('Luma3DS' if luma else 'Emulator')
    dist=metadata/('luma/titles' if luma else '')/GAME['titleId'].upper()
    build.mkdir(parents=True,exist_ok=True);dist.mkdir(parents=True,exist_ok=True)
    text_start,text_pages,text_size=struct.unpack_from('<III',header,0x10)
    assert (text_start,text_pages,text_size)==(BASE,0x51d,CAVE-BASE)
    ranges=[];start=4
    for offset in sorted(address-BASE for address in (*HOOKS, *IMGUI_CALLS, *ITEM_CALLS)):
        assert start<=offset<text_size and offset%4==0
        if start<offset:ranges.append((start,offset))
        start=offset+4
    ranges.append((start,text_size))
    rom_hash=fingerprint(word for a,b in ranges for (word,) in struct.iter_unpack('<I',code[a:b]))
    (build/'rom_fingerprint.h').write_text(
        '#define ROM_FINGERPRINT 0x%08xu\n'%rom_hash+
        '#define CONFIG_ID 0x%08xu\n'%fingerprint(MOD_ID.encode())+
        '#define COMPATIBILITY_KEY 0x%08xu\n'%fingerprint(KEYS['MR_GAME_COMPATIBLE_KEY'].encode())+
        # The cave only holds the check itself. Its table lives in the payload.
        'static const uint32_t rom_ranges[][2]={\n'+
        ''.join('{0x%xu,0x%xu},\n'%(BASE+a,BASE+b) for a,b in ranges)+'};\n',encoding='utf-8')
    def tool(name):
        path=Path(args.devkitarm)/'bin'/('arm-none-eabi-'+name+'.exe')
        if not path.is_file():raise SystemExit('Missing tool: '+str(path))
        return str(path)
    flags=['-I'+str(SDK/'include'),'-I'+str(COMMON/'include'),'-I'+str(build),'-march=armv6k','-marm','-mfpu=vfpv2','-mfloat-abi=softfp','-ffreestanding','-fno-builtin',
           '-fno-stack-protector','-fno-unwind-tables','-fno-asynchronous-unwind-tables',
           '-ffunction-sections','-fdata-sections','-Os','-g','-Wall','-Wextra','-Werror']
    libctru=Path(args.devkitarm).parent/'libctru'
    flags.append('-I'+str(libctru/'include'))
    flags.append('-Wa,-I'+str(SDK/'assets'))
    if luma:flags.append('-DMM_LUMA')
    # The transport carries the chat (modrelay/chat.h), in every object.
    defines=['MODRELAY_CHAT=1']
    flags+=['-D'+define for define in defines]
    elf=build/'mod.elf'
    # The linker script places these objects by name in the menu range.
    menus_objects=[build/(source.stem+'.o') for source in MENU_SOURCES]
    for source,obj in zip(MENU_SOURCES,menus_objects):
        subprocess.run([tool('gcc'),*flags,'-c',str(source),'-o',str(obj)],check=True,cwd=ROOT)
    imgui_objects = compile_imgui(args.devkitarm, build,
                                  sources={'mm_hub_style': COMMON/'hub/hub_style.cpp', 'mm_hub_style_c': COMMON/'hub/hub_style_c.cpp'},
                                  includes=[ROOT/'src', COMMON/'include', COMMON/'hub'], defines=[*defines, 'ZELDA3DS_MAJORA'])
    script = (ROOT/'linker.ld').read_text(encoding='utf-8')
    script = script.replace('MEMORY {\n', 'MEMORY {\n    imgui (rwx) : ORIGIN = 0x%x, LENGTH = 0x%x\n'
                            % (IMGUI_ADDRESS, IMGUI_LIMIT), 1)
    script = script.replace('    .menus :', linker_sections('imgui') + '    .menus :', 1)
    (build/'linker.ld').write_text(script, encoding='utf-8')
    subprocess.run([tool('gcc'),*flags,'-nostdlib','-nostartfiles','-Wl,--build-id=none','-Wl,--gc-sections',
        '-Wl,--no-warn-rwx-segments','-Wl,-T,'+str(build/'linker.ld'),'-Wl,-Map,'+str(build/'mod.map'),
        str(ROOT/'src/hooks.S'),*([str(SDK/'backends/3ds/luma.S')] if luma else []),str(ROOT/'src/game_version.c'),str(SDK/'backends/3ds/startup.c'),str(ROOT/'src/visual.c'),str(ROOT/'src/network.c'),str(ROOT/'src/nameplates.c'),str(SDK/'assets/nameplate_font.S'),str(ROOT/'src/draw_distance.c'),str(ROOT/'src/time_sync.c'),str(ROOT/'src/song_sync.c'),str(ROOT/'src/enemies.c'),str(ROOT/'src/enemy_health.c'),str(ROOT/'src/enemy_death.c'),str(ROOT/'src/enemy_death_extra.c'),str(ROOT/'src/enemy_death_boss.c'),str(ROOT/'src/relay_config.c'),str(ROOT/'src/relay_gameplay.c'),str(ROOT/'src/imgui_overlay.c'),*imgui_objects,*map(str,menus_objects),str(SDK/'backends/3ds/memory.c'),str(SDK/'src/words.c'),str(SDK/'backends/3ds/profile.c'),str(libctru/'lib/libctru.a'),'-Wl,--start-group','-lgcc','-lc','-lm','-Wl,--end-group','-o',str(elf)],check=True,cwd=ROOT)
    # Compile layout facts with the ARM compiler so the tests do not
    # duplicate guessed offsets or silently drift from the guest ABI.
    layout_keys=['pose_size','bus_size','model_size','party_size','local_offset',
                 'models_offset','state_size','party_extra_offset','material_offset','clock_offset','time_target_offset','songs_offset','enemy_bus_size','presence_offset',
                 'transport_mode_offset','transport_self_offset','transport_lanes_offset','transport_lane_size',
                 'transport_driver_offset','transport_opened_offset',
                 'link_thread_offset','link_keyboard_offset','link_request_offset','link_exit_offset','link_exited_offset']
    layout_expr=['sizeof(PoseChannel)','sizeof(SharedMemoryBus)','sizeof(ModelPose)','sizeof(PartySyncBus)',
        'offsetof(SharedMemoryBus,local_skeleton)','offsetof(PoseChannel,attachments)','sizeof(MMVisualState)',
        'offsetof(PartySyncBus,extra)','offsetof(PoseChannel,materials)',
        'offsetof(SharedMemoryBus,clock)','offsetof(SharedMemoryBus,time_target)','offsetof(SharedMemoryBus,songs)','sizeof(EnemySyncBus)','offsetof(SharedMemoryBus,presence)',
        'offsetof(mr_transport,mode)','offsetof(mr_transport,self)','offsetof(mr_transport,lanes)','sizeof(mr_transport_lane)',
        'offsetof(mr_transport,driver)','offsetof(mr_transport,opened)',
        'offsetof(mr_link,thread)','offsetof(mr_link,keyboard_requested)','offsetof(mr_link,request)',
        'offsetof(mr_link,exit_request)','offsetof(mr_link,exited)']
    (build/'layout.c').write_text('#include "game_data/party.h"\n#include "game_data/enemy_sync.h"\n#include "visual.h"\n#include <modrelay/link.h>\nconst unsigned layout[] __attribute__((section(".layout")))={'+','.join(layout_expr)+'};\n')
    subprocess.run([tool('gcc'),'-march=armv6k','-c','-I'+str(ROOT/'src'),'-I'+str(SDK/'include'),'-I'+str(COMMON/'include'),str(build/'layout.c'),'-o',str(build/'layout.o')],check=True)
    subprocess.run([tool('objcopy'),'-O','binary','-j','.layout',str(build/'layout.o'),str(build/'layout.bin')],check=True)
    layout=dict(zip(layout_keys,struct.unpack('<'+'I'*len(layout_keys),(build/'layout.bin').read_bytes())))
    assert layout['bus_size']<=0x80000 and layout['party_size']<=0x100000 and layout['state_size']<=MENUS-STATE
    assert PARTY_ADDRESS+layout['party_size']<=POSE_ADDRESS
    assert 0xb50000+layout['enemy_bus_size']<=0xb58000 and 0xb58000+0x8000<=0xb90000
    (metadata/'layout.json').write_text(json.dumps(layout,indent=2)+'\n')
    for section,name in [('.bootstrap','bootstrap.bin'),('.text','payload.bin'),('.menus','menus.bin'),('.font','nameplate-font.bin')]:
        subprocess.run([tool('objcopy'),'-O','binary','-j',section,str(elf),str(build/name)],check=True)
    bootstrap=(build/'bootstrap.bin').read_bytes();payload=(build/'payload.bin').read_bytes()
    font=(build/'nameplate-font.bin').read_bytes();menus=(build/'menus.bin').read_bytes()
    subprocess.run([tool('objcopy'),'-O','binary','-j','.imgui','-j','.imgui_data',str(elf),str(build/'imgui.bin')],check=True)
    imgui=(build/'imgui.bin').read_bytes()
    if not 0 < len(imgui) <= IMGUI_LIMIT: raise SystemExit('ImGui exceeds its code reserve')
    if not 0<len(menus)<=MENUS_END-MENUS:raise SystemExit('Menu code exceeds reserved area')
    if not 0<len(bootstrap)<=CAVE_SIZE or not 0<len(payload)<=STATE-PAYLOAD or not 0<len(font)<=FONT_END-FONT:
        raise SystemExit('Module exceeds reserved area')
    nm=subprocess.check_output([tool('nm'),'-n',str(elf)],text=True)
    symbols={p[-1]:int(p[0],16)for line in nm.splitlines()if len(p:=line.split())==3}
    records=[(0,arm_branch(BASE,CAVE))]
    records.extend((a-BASE,arm_branch(a,symbols[name]))for a,(name,_)in HOOKS.items())
    records.extend((a-BASE,arm_branch(a,symbols[name],link=True))for a,(name,_)in {**IMGUI_CALLS,**ITEM_CALLS}.items())
    records.extend((a-BASE,struct.pack('<I',symbols[name]))for a,(name,_)in VTABLE_HOOKS.items())
    records.append((CAVE-BASE,bootstrap))
    profile = profile_blob(PROJECT / 'mod.json')
    for start,data in [(PAYLOAD,payload),(MENUS,menus),(FONT,font),(PROFILE_ADDRESS,profile),(IMGUI_ADDRESS,imgui)]:
        records.extend(blob_records(start,data))
    patch=encode_ips(records)
    patched,decoded=apply_ips(code,patch)
    assert decoded==records
    expected=bytearray(code);expected.extend(bytes(len(patched)-len(expected)))
    for off,data in records:expected[off:off+len(data)]=data
    assert patched==expected
    assert patched[0x40:0x48]==code[0x40:0x48]
    extended=bytearray(header)
    # Same text pages; include the verified RX padding used by the bootstrap.
    struct.pack_into('<I',extended,0x18,0x51d000)
    assert struct.unpack_from('<I',header,0x3c)[0]==0x11d938
    struct.pack_into('<I',extended,0x3c,0x11d938+BSS_EXTENSION)
    # The stock 64 MiB memory budget includes the larger .bss. Cover the
    # visual and ImGui reserves so the native allocator keeps its original capacity.
    set_application_memory_mode(extended, APPLICATION_MEMORY_MODE)
    reserve_end=0x6b1000+struct.unpack_from('<I',extended,0x3c)[0]
    assert reserve_end==IMGUI_ZONE_END and CONNECTION_END <= IMGUI_ZONE
    assert IMGUI_ADDRESS + len(imgui) <= CHAT_ADDRESS == 0x106b000 and CHAT_ADDRESS + 0x6000 == CONNECTION_ADDRESS
    assert POSE_ADDRESS+32+13*(16+layout['pose_size'])<=0xfcf000
    assert 0xaa0000+layout['pose_size']<=FONT and FONT+len(font)<=FONT_END<=reserve_end
    assert 0xbb0000+3*0x1000<=0xbc0000 and 0xbc0000+123144<=0xbe0000
    assert 0x7ce938<=PAYLOAD<=STATE-len(payload)
    assert CONFIG_ADDRESS+0x5a20 <= PROFILE_ADDRESS and PROFILE_ADDRESS+len(profile)<=PARTY_ADDRESS
    # The 3DS driver opens APT:U; the title only lists APT:A.
    allow_service(extended,'APT:U')
    if luma:
        data_address,data_end,address_limit=configure_luma(extended,max(offset+len(data) for offset,data in records))
        assert data_address<PAYLOAD and IMGUI_ADDRESS < data_end <= CONNECTION_ADDRESS < IMGUI_ZONE_END <= address_limit
    changed={i for i,(a,b)in enumerate(zip(header,extended))if a!=b}
    allowed=set(range(0x18,0x1c))|set(range(0x3c,0x40))|{MEMORY_MODE_OFFSET}|set(range(0x250,0x350))|set(range(0x650,0x750))
    if luma:allowed|=set(range(0x34,0x40))|set(range(0x370,0x3e0))|set(range(0x770,0x7e0))
    assert changed<=allowed and len(extended)==len(header)
    (dist/'code.ips').write_bytes(patch);(dist/'exheader.bin').write_bytes(extended)
    (build/'mod.disasm.txt').write_text(subprocess.check_output([tool('objdump'),'-d',str(elf)],text=True),encoding='utf-8')
    manifest={'platform':args.platform,'title_id':GAME['titleId'],'mod_version':GAME['version'],'source_sha256':SHA,'version':3,'local_clone':False,
        'draw_distance_bus_address':'0xbe0000',
        'nameplate_bus_address':'0xbc0000','nameplate_states_address':'0xbb0000',
        'nameplate_font_address':hex(FONT),'nameplate_font_size':len(font),
        'relay_pose_address':hex(POSE_ADDRESS),'relay_configuration_address':hex(CONFIG_ADDRESS),
        'relay_gameplay_address':'0xb60000',
        'relay_lanes':{'pose':0,'name':1,'clock':3,'enemies':4,'songs':5},
        'protocol_version':1,
        'enemy_bus_address':'0xb50000','enemy_state_address':'0xb58000',
        'enemy_catalog':[hex(int(t,16)) for t in re.findall(r'\{0x([0-9a-f]+),',(ROOT/'src/game_data/enemy_catalog.h').read_text(encoding='utf-8'))],
        'shared_address':'0xa00000','party_address':hex(PARTY_ADDRESS),'network_state_address':'0x800000',
        'payload_address':hex(PAYLOAD),'payload_size':len(payload),'bootstrap_address':hex(CAVE),
        'menus_address':hex(MENUS),'menus_size':len(menus),
        'imgui_address':hex(IMGUI_ADDRESS),'imgui_size':len(imgui),
        'imgui_zone':hex(IMGUI_ZONE),'imgui_zone_size':0x100000,
        'imgui_calls':{hex(a):name for a,(name,_)in IMGUI_CALLS.items()},
        'connection_address':hex(CONNECTION_ADDRESS),
        'runtime_text_fingerprint':hex(rom_hash),'application_memory_mib':80,
        'bootstrap_size':len(bootstrap),'state_address':hex(STATE),'time_state_address':'0x7ff000','song_state_address':'0x7fe000','reserved_end':hex(reserve_end),
        'hooks':{hex(a):name for a,(name,_)in HOOKS.items()},
        'vtable_hooks':{hex(a):name for a,(name,_)in VTABLE_HOOKS.items()},
        'patch_sha256':hashlib.sha256(patch).hexdigest(),'exheader_sha256':hashlib.sha256(extended).hexdigest(),
        'checks':['Exact source SHA256/title/entry','Runtime text fingerprint','Zero RX cave and hook bytes','Native BSS bounds unchanged',
                  'IPS round trip','Disjoint payload/state/native memory','ExHeader text size, BSS, application memory mode and APT:U']}
    (metadata/'manifest.json').write_text(json.dumps(manifest,indent=2)+'\n',encoding='utf-8')
    # libctru is linked in; the nameplate atlas is baked from Manrope.
    copy_licenses(metadata/'licenses',['libctru-zlib.txt','Manrope-OFL-1.1.txt','DearImGui-MIT.txt'])
    if not luma:
        # Recompiled games apply the emulator patch, described for the recompiler.
        profile=json.loads((PROJECT/'mod.json').read_text(encoding='utf-8-sig'))
        recomp=args.dist/'Recomp'
        make_recomp_patch(recomp/GAME['titleId'].upper(),code_ips=dist/'code.ips',exheader=dist/'exheader.bin',
                          code_sha256=SHA,mod=dict(name=profile['title'],id=MOD_ID,version=GAME['version']),
                          title_id=GAME['titleId'],game_version=profile.get('gameVersion'),elf=elf)
        copy_licenses(recomp/'licenses',['libctru-zlib.txt','Manrope-OFL-1.1.txt','DearImGui-MIT.txt'])
    if luma:shutil.copyfile(ROOT/'INSTALL-Luma3DS.md',metadata/'INSTALL.md')
    print('Built MM EUR0 for %s: payload=%d bytes, IPS=%d bytes'%(args.platform,len(payload),len(patch)))

if __name__=='__main__':main()

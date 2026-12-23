"""Audit the catalogue against the pinned MM3D executable and guest adapters."""
from pathlib import Path
import json,re,struct

def check(root,code):
    source=(root/'src/game_data/enemy_catalog.h').read_text(encoding='utf-8')
    rows=re.findall(r'\{0x([0-9a-f]+),(\d+),(\d+),(\d+),"([^"]+)","([^"]+)"',source)
    assert rows, 'empty enemy catalogue'
    profiles={};groups={};adapters={}
    for file in (root/'src').glob('enemy_death*.c'):
        text=file.read_text(encoding='utf-8');cases=list(re.finditer(r'case 0x([0-9a-f]+):',text))
        for i,match in enumerate(cases):
            body=text[match.end():cases[i+1].start() if i+1<len(cases) else len(text)]
            adapters[int(match[1],16)]=body
    for type_hex,choice,boss,default,key,name in rows:
        actor=int(type_hex,16);choice=int(choice);boss=int(boss);default=int(default)
        assert actor not in profiles and 0<=choice<64,(actor,'duplicate type or oversized mask')
        assert not boss or not default,(actor,'boss enabled by default')
        group=(boss,default,key,name)
        assert choice not in groups or groups[choice]==group,(actor,'inconsistent family preferences')
        groups[choice]=group
        profile=struct.unpack_from('<I',code,0x657768-0x100000+actor*32+0x14)[0]
        native_id,category=struct.unpack_from('<HB',code,profile-0x100000)
        size=struct.unpack_from('<I',code,profile-0x100000+12)[0]
        assert native_id==actor and category in (4,5,6,9),(actor,'wrong native profile')
        assert actor in adapters,(actor,'missing native fatal adapter')
        offsets=[int(x,16) for x in re.findall(r'\ba\+0x([0-9a-f]+)',adapters[actor])]
        assert max(offsets+[0])+4<=size,(actor,'adapter exceeds native allocation')
        profiles[actor]=size
    # These are NPCs, effects, projectiles, environmental props and targets,
    # despite some of them belonging to enemy/boss categories in the engine.
    excluded=(0,0x2f,0x47,0x5e,0x72,0x79,0x8f,0x98,0xb6,0xb7,0xc4,0xd0,0xdd,
              0xe1,0xeb,0xfa,0x107,0x109,0x16b,0x1f7,0x1f8)
    assert not set(excluded)&profiles.keys(),'non-combat actor listed'
    print(f'CATALOGUE_OK: {len(rows)} native actor IDs, {len(groups)} choices, bosses opt-in, instance bounds checked')
    return rows

if __name__=='__main__':
    root=Path(__file__).resolve().parents[1]
    game=json.loads((root.parent/'game.json').read_text(encoding='utf-8'))
    check(root,(root.parent/game['gameCode']/'exefs/code.bin').read_bytes())

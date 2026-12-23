/* MM3D EUR0 only. Enter the native fatal states; no collision or attacker
 * pointers are fabricated, and no hit is sent over the network. */
#include "enemy_death.h"
#include "enemy_native.h"
int mm_enemy_die(uint32_t type,uint32_t a,uint32_t ctx) {
    if(!a || !ctx || U8(a+0xbb))return 0;
    if(!U32(a+0x140))return 1;
    switch(type) {
    case 0xe6: /* ChuChu: 565198 -> 37b37c -> 278b18. */
        notice(a,ctx,0);
        /* Finish the native hurt state first: it also thaws an iced ChuChu
         * before entering fatal setup and emitting the ordinary particles. */
        U16(a+0x200)=1;CALL2(0x565198,a,ctx);
        return 1;
    case 0x0b: /* Dodongo: fatal branch in 3943dc. */
        CALL2(0x5153c8,a+0x1f8,10);U16(a+0x9da)=0;U16(a+0x9dc)=0;
        U32(a+0x70)=0;notice(a,ctx,0x100046c);filter(a);
        U8(a+0xa9d)&=~2u;U8(a+0xddd)&=~2u;U32(a+0x9d4)=0x554ce8;return 1;
    case 0x0c: /* Keese: ordinary, non-elemental fatal branch of 45771c. */
        U8(a+0xbd)=0;U8(a+0x7b9)&=~3u;U16(a+0x76c)=0x3c;
        U32(a+0x68)=0;CALL2(0x51689c,a+0x1f8,3);
        notice(a,ctx,0x10004aa);U32(a+4)|=0x10;filter(a);
        if(U32(a+4)&0x8000)U32(a+0x70)=0;
        U8(a+0x768)=0;U32(a+0x764)=0x279130;return 1;
    case 0x12: /* Tektite owns all breakup preparation in this helper. */
        notice(a,ctx,0);CALL2(0x2f9574,a,ctx);return 1;
    case 0x29: /* Deku Baba: native normal hurt state chooses death from HP. */
        U8(a+0x435)&=~3u;notice(a,ctx,0);
        CALL2(0x37b628,a,0);return 1;
    case 0x0a: /* Wallmaster: native hurt animation ends in fatal setup. */
        U8(a+0xbd)=0;U8(a+0x8ed)&=~3u;
        CALL2(0x5153c8,a+0x1f8,0);filter(a);notice(a,ctx,0x10004fe);
        U32(a+0x70)=0x40a00000;U32(a+0x68)=0x41200000;
        U32(a+0x288)=0x279888;return 1;
    case 0x33: /* Bubble: native breakup setup used when health is zero. */
        notice(a,ctx,0);CALL2(0x2fab2c,a,ctx);return 1;
    case 0x3c: { /* Redead/Gibdo: native fatal branch in 364dcc. */
        uint32_t link=U32(ctx+0x20dc);
        if(link && (U32(link+0x128)==a || U32(link+0x12c)==a))return 0;
        uint32_t p=U32(ctx+0x2100);
        for(unsigned n=0;p && n<256;n++,p=U32(p+0x134))
            if(p!=a && U16(p)==0x3c && (int16_t)U16(p+0x1c)>=0)U32(p+0x128)=a;
        U8(a+0x281)=0;U8(a+0xaa1)=0;U16(a+0xa98)=0;U8(a+0x29d)&=~3u;
        CALL2(0x5153c8,a+0x1f8,0xb);U32(a+0x70)=0;
        U8(a+0xaa8)=0xc;U16(a+0xa8e)=0x1c2;
        notice(a,ctx,0x100054f);U32(a+0xa08)=0x328978;
        ((void (*)(uint32_t,uint32_t,uint32_t,uint32_t))0x299fec)(ctx,0,a+0x24,0x90);
        return 1;
    }
    case 0x1a5: /* Leever: fatal state in 4a1ab4, normal non-elemental death. */
        U8(a+0x5d9)&=~3u;U16(a+0x67e)=10;
        U32(a+0x630)=0;U32(a+0x638)=0;U32(a+0x670)=0x45638000;
        filter(a);notice(a,ctx,0x10005f1);U32(a+4)|=0x8000000;
        U32(a+0x620)=0x3a03f8;CALL2(0x50f3f0,a+0x1f8,1);return 1;
    default:return mm_enemy_die_extra(type,a,ctx);
    }
}

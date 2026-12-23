/* Opt-in encounters: execute the game's fatal preparations, including its
 * own cutscene/progression side effects. These do not synchronize save flags. */
#include "enemy_death.h"
#include "enemy_native.h"
int mm_enemy_die_boss(uint32_t type,uint32_t a,uint32_t ctx) {
    switch(type) {
    case 0x36: /* Gomess: native defeat camera is initialized by 3e6360. */
        notice(a,ctx,0);CALL1(0x4124c0,ctx);
        CALL2(0x20edf8,(uint32_t)(int32_t)(int8_t)U8(a+0x38),1);
        U32(a+0x8cac)=0x3e6360;return 1;
    case 0x37: /* Gomess bat group: per-bat fall states prepared by HP write. */
        CALL2(0x226210,a,0x10004aa);return 1;
    case 0x1ce: /* Gyorg fish: hurt completion chooses its native fatal state. */
        U32(a+0x6b4)=0x279594;U32(a+0x70)=0x40400000;
        U16(a+0x5c6)=9;U8(a+0x5c4)=0;CALL2(0x512a44,a+0x1f8,0x31);
        filter(a);CALL2(0x226210,a,0x100071f);return 1;
    case 0x5d: /* Iron Knuckle: native fatal phase changes category itself. */
        CALL2(0x20edf8,(uint32_t)(int32_t)(int8_t)U8(a+0x38),1);
        U32(a+0x70)=0;U32(a+0xe78)=0x3e5f28;return 1;
    case 0x07: /* Gekko: native defeat cutscene and transition to the frog. */
        notice(a,ctx,0);CALL1(0x4124c0,ctx);
        U16(a+0xb14)=(uint16_t)(int16_t)(int8_t)U8(a+0x38);
        CALL2(0x20edf8,(uint32_t)(int32_t)(int16_t)U16(a+0xb14),1);
        U32(a+0x70)=U32(a+0x68)=0;U32(a+0xb0c)=0x3e753c;return 1;
    case 0x4b: /* Slime Gekko: its native phase/cutscene selector. */
        notice(a,ctx,0);CALL1(0x4124c0,ctx);U8(a+0xea1)&=~1u;
        CALL1(0x4ae5c8,a);return 1;
    case 0xb8: /* Garo: dying animation still leads to the native dialogue. */
        notice(a,ctx,0x100062e);CALL2(0x2f7640,a,9);
        U8(a+0x1650)=1;U16(a+0x158c)=0x2d;U16(a+0x1580)=0xd;
        U32(a+0x70)=0;U32(a+0x157c)=0x37c424;return 1;
    case 0xba: /* Igos and guards: native kneeling state, then light/defeat. */
        notice(a,ctx,U32(a+0x140c));animation(a+0x244,U8(a+0x10c4)?3:0x3a,0,a);
        U32(a+0x2d0)=0;U32(a+0x39c)=U32(a+0x3a0)=0;
        U16(a+0x1fc)=0x35;U16(a+0x1fe)=0xe1;U32(a+0xa4)=0x67c070;
        U32(a+0x10bc)=0x5533d4;return 1;
    case 0xcb: { /* Odolwa: actual MM3D body, not the arena controller. */
        if(U16(a+0x1c)!=0x23)return 0;
        uint32_t owner=U32(ctx+0xf004);if(!owner)return 0;
        animation(a+0x21c,0xe,0x348,a);U8(a+0x2a5)=0;U32(a+0x2318)=0;
        U32(a+0x13d8)=U32(a+0x13d4);U32(a+0x13d4)=0x2a4fac;
        U16(a+0x360)=0x5dc;U32(a+0x1b20)=0;U16(a+0x1b24)=0;
        if(!(U8(0x6b0a3c)&1) && ((int (*)(uint32_t))0x30353c)(0x6b0a3c))CALL1(0x1e11f8,0x7cb49c);
        CALL4(0x1dc2f0,0x7cb49c,0,1,1);U8(owner+0x1f8)=0xfa;
        CALL4(0x211734,ctx,ctx+0x20b0,owner,9);
        CALL2(0x226210,a,0x100074a);notice(a,ctx,0x1000998);return 1;
    }
    case 0xcc: /* Twinmold's real death helper owns both worms and phases. */
        if(!U32(a+0x5e28) || !U32(ctx+0xf0e4))return 0;
        if(U16(U32(a+0x5e28))!=0xcc || !U32(U32(a+0x5e28)+0x140))return 0;
        return ((int (*)(uint32_t,uint32_t,uint32_t))0x5495a8)(a,ctx,1);
    case 0xcd: /* Gyorg: native defeat action, after both combat phases. */
        if(!(U8(0x6b0a3c)&1) && ((int (*)(uint32_t))0x30353c)(0x6b0a3c))CALL1(0x1e11f8,0x7cb49c);
        CALL4(0x1dc2f0,0x7cb49c,0,1,1);CALL2(0x548a7c,a,0);
        U16(a+0xa10)=0;U8(a+0xa18)=U8(a+0xa19)=0;U16(a+0xeba)=0;
        CALL2(0x28a454,a,3);U8(a+0xa1d)=0x30;
        for(unsigned i=0;i<9;i++)U32(a+0x9dc+i*4)=0;
        notice(a,ctx,0);U32(a+0x1f8)=0x539428;return 1;
    case 0xf8: /* Wizzrobe: native hurt phase chooses disappearance/death. */
        notice(a,ctx,0x1000512);CALL3(0x2f64e0,a,5,0);filter(a);
        U16(a+0x1b36)=0;U32(a+0x1b58)=0;U32(a+0x1f70)=0;
        U16(a+0x1b4a)=0;U16(a+0x1b44)=0x4e20;U16(a+0x1b34)=4;
        U32(a+0x1b30)=0x27814c;return 1;
    case 0x11a: /* Garo Master: full native dying action, not Actor_Kill. */
        notice(a,ctx,0x100062e);CALL2(0x2f77c0,a,4);
        U16(a+0x65ce)=0;U32(a+4)=(U32(a+4)&~5u)|0x8000000;
        U32(a+0x70)=0;U8(a+0x6694)=1;U16(a+0x65bc)=0x2d;U32(a+0x6698)=2;
        U16(a+0xc4)=U16(a+0x34)=U16(a+0xc0)=U16(a+0x30)=0;
        CALL2(0x1febc0,a+0xb554,0x76f51c);U16(a+0x65b0)=0xd;
        U32(a+0x65ac)=0x37c534;return 1;
    case 0xd1: /* Only the three real forms; no afterimages or projectiles. */
        if(U16(a+0x1c)==0 || U16(a+0x1c)==10) {
            CALL4(0x46ca74,a,ctx,0,0);return 1;
        }
        if(U16(a+0x1c)!=20 && U16(a+0x1c)!=30)return 0;
        notice(a,ctx,U16(a+0x1c)==20?0x1000a08:0x1000a1b);
        U8(a+0x1fc)=1;
        if(U16(a+0x1c)==20)U16(a+0x210)=U16(a+0x20c)=0x96;
        return 1;
    case 0x21e: { /* Captain Keeta: defeat camera and normal encounter state. */
        uint32_t link=U32(ctx+0x20dc);if(!link)return 0;
        notice(a,ctx,0x100070f);U32(a+4)|=0x8000000;
        CALL4(0x211734,ctx,ctx+0x20b0,a,4);CALL1(0x4124c0,ctx);
        U32(a+0xb90)=U32(a+0xb94)=U32(a+0x70)=0;U16(a+0xb98)=0x4000;
        U16(link+0xc2)=U16(link+0x32)=U16(a+0x96)+0x8000;
        float sn=mm_enemy_sin(U16(a+0x96)),cs=mm_enemy_cos(U16(a+0x96));
        F32(a+0x1a9c)=F32(a+0x1a84)=F32(a+0xbcc)+sn*300.0f;
        F32(a+0x1aa0)=F32(a+0x1a88)=F32(a+0xbd0)-30.0f;
        F32(a+0x1aa4)=F32(a+0x1a8c)=F32(a+0xbd4)+cs*300.0f;
        F32(a+0x1aa8)=F32(a+0x1a90)=F32(a+0xbcc)+sn*10.0f;
        F32(a+0x1aac)=F32(a+0x1a94)=F32(a+0xbd0)-10.0f;
        F32(a+0x1ab0)=F32(a+0x1a98)=F32(a+0xbd4)+cs*10.0f;
        F32(a+0x1a80)=60.0f;CALL2(0x2f63b4,a,2);F32(a+0x68)=30.0f;
        U16(a+0xba0)=9;U32(a+0xb70)=0x54dd50;return 1;
    }
    case 0xce: /* Wart: fatal branch in 293948. */
        U32(a+0x5d8)=0x551910;U32(a+0x70)=0;U16(a+0x5cc)=0x5a;
        U16(a+0x5ce)=0x96;U32(a+0x6c4)=0x461c4000;U16(a+0x6bc)=300;
        notice(a,ctx,0x100067d);CALL1(0x4124c0,ctx);U8(a+0x5ca)=10;
        U16(a+0x5d2)=U16(a+0x5d4)=0x96;return 1;
    case 0x1cd: /* Wart's attached bubbles retain their parent and count. */
        notice(a,ctx,0);CALL4(0x23b020,ctx,a+0x24,0x1e,0x100067b);
        U32(a+0x488)=0x2793fc;return 1;
    case 0xcf: /* Bio Baba: native hurt action dispatches the death phase. */
        notice(a,ctx,0);animation(a+0x820,3,0x1064,a);filter(a);
        U16(a+0x21c)=0xf;U32(a+0x220)=0x2ca6e0;return 1;
    case 0x16e: /* Goht: verified native death-start selector. */
        notice(a,ctx,0x10009b5);CALL1(0x4ae624,a);U16(a+0x2a4)=10;return 1;
    default:return 0;
    }
}

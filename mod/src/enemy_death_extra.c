/* Native MM3D EUR0 fatal/hurt transitions. Each address is taken from this
 * revision's executable, never from the N64 actor layout. The game retains
 * ownership of effects, item drops, destruction and encounter progression. */
#include "enemy_death.h"
#include "enemy_native.h"
int mm_enemy_die_extra(uint32_t type,uint32_t a,uint32_t ctx) {
    switch(type) {
    case 0x08: /* Octorok: normal fatal branch in 3ff0c8. */
        if(U32(a+0x8a0)==0x5650a4) {
            notice(a,ctx,0);U16(a+0x8a6)=1;CALL2(0x5650a4,a,ctx);return 1;
        }
        notice(a,ctx,0x100052e);mm_enemy_resource(a+0x1f8,0x67f958,0);
        filter(a);U8(a+0x951)&=~1u;
        U32(a+0x58)=U32(a+0x5c)=U32(a+0x60)=0x3c23d70a;
        U32(a+0x8a0)=0x278a50;return 1;
    case 0x13: /* Peahat: ordinary hurt state dispatches the lethal branch. */
        animation(a+0x1f8,3,0,a);filter(a);notice(a,ctx,0x10005be);
        if(U16(a+0x1c)) {
            U32(a+0x70)=0xc1100000;U16(a+0x32)=U16(a+0x96);
            U32(a+0x698)=0x252e80;
        } else {
            U32(a+0x70)=0x41200000;U32(a+0x68)=0x40c00000;
            U16(a+0x6a2)=4000;U16(a+0x6a0)=0x1b;U32(a+0x6b4)=0;
            U8(a+0x81d)&=~1u;U32(a+0x698)=0x278f64;
        }return 1;
    case 0x18: /* Dinolfos: encounter count plus ordinary hurt completion. */
        notice(a,ctx,0x1000493);
        --U32(ctx+0xcdf0);
        if(!U32(ctx+0xcdf0) && U16(ctx+0xcdea)!=0xffff)U8(a+0x38)=(uint8_t)U16(ctx+0xcdea);
        if(U8(a+0x38)!=0xff)CALL1(0x4124c0,ctx);
        CALL2(0x50f3f0,a+0x1f8,0xb);U32(a+0x70)=0x41200000;
        U16(a+0xaae)=0;U8(a+0xb95)&=~1u;filter(a);U32(a+0xaa4)=0x277628;return 1;
    case 0x21: { /* Skulltula: normal (non-elemental) native fatal preparation. */
        notice(a,ctx,0);CALL4(0x23b020,ctx,a+0x24,0x28,0x10004ed);
        uint32_t params=U16(a+0x1c);
        if((params&63)!=63 || (params&0x7e00)) {
            uint32_t flag=(params&63)==63?((params&0x7fff)>>9)+63:(params&63);
            CALL2(0x494bd4,ctx,flag);
        }
        U8(a+0x706)=1;U16(a+0x8c0)=0;CALL3(0x26f5e8,a+0x1f8,0x683c10,8);
        U32(a+0x700)=0x51e568;
        U32(a+0x74)=0xbf800000;U32(a+0x874)=U32(a+0x87c)=0;
        U16(a+0x8bc)=0x1e;U16(a+0x8ba)=0;filter(a);return 1;
    }
    case 0x26: /* Death Armos: native timed destruction/fragment preparation. */
        notice(a,ctx,0);U16(a+0x4f4)=0;CALL2(0x2a42e8,a,ctx);return 1;
    case 0x28: { /* Armos: both model animation tracks must be initialized. */
        union {float f;uint32_t u;} end,start;
        end.f=(float)((int (*)(uint32_t,uint32_t))0x240dd4)(a+0x1f8,2);start.f=end.f-6;
        mm_enemy_anim_segment(a+0x1f8,2,2,start.u,end.u);
        end.f=(float)((int (*)(uint32_t,uint32_t))0x240dd4)(a+0x490,2);start.f=end.f-6;
        mm_enemy_anim_segment(a+0x490,2,2,start.u,end.u);
        notice(a,ctx,0x10004af);filter(a);U32(a+0x70)=0x40c00000;
        U8(a+0x728)=0xff;U8(a+0x7ed)&=~1u;U8(a+0x7ec)&=~2u;
        U32(a+0x724)=0x2778f8;return 1;
    }
    case 0x31: /* Red Bubble: shared native thaw/fatal setup owns fragments. */
        notice(a,ctx,0);U16(a+0x564)=1;CALL2(0x5652dc,a,ctx);return 1;
    case 0x38: { /* Beamos is a one-hit enemy, not an Actor-health consumer. */
        union {float f;uint32_t u;} end;
        end.f=(float)((int (*)(uint32_t,uint32_t))0x240dd4)(a+0x1f8,0);
        mm_enemy_anim_segment(a+0x1f8,0,2,0,end.u);
        notice(a,ctx,0);filter(a);U16(a+0x4fc)=0x32;U32(a+0x508)=U32(a+0x50c)=0;
        F32(a+0xc8)=(F32(a+0x28)-F32(a+0x40))*71.42857f;U32(a+0x28)=U32(a+0x40);
        U32(a+0x68)=0x40aaaaab;U32(a+0x70)=0x3fc00000;U8(a+0x4f8)=0;
        U32(a+4)|=0x10;U32(a+0x4f4)=0x54dad0;return 1;
    }
    case 0x3b: /* Floormaster: native thaw path handles its split siblings. */
        if(U16(a+0x1c)==0x40 && (!U32(a+0x128) || !U32(a+0x12c)))return 0;
        notice(a,ctx,0);U16(a+0x28a)=1;CALL2(0x565f84,a,ctx);return 1;
    case 0x40: /* Gold Skulltula: native corpse state will create the token. */
        notice(a,ctx,0);CALL4(0x23b020,ctx,a+0x24,0x28,0x10004ed);
        if(!(U16(a+0x1c)&3))CALL3(0x26f5e8,a+0x1f8,0x684304,3);
        U8(a+0x82e)=1;U16(a+0x878)=0;U16(a+0xc4)=0x8000;
        U16(a+0xc0)=U16(a+0xc2)=0;U32(a+0x74)=0xbfb33333;U32(a+0x68)=0;
        U16(a+0x872)=2;U16(a+0x874)=0x1e;U16(a+0x876)=0;
        filter(a);U32(a+0x284)=0x51faa0;return 1;
    case 0x9f: /* Wolfos, including white Wolfos, lives in actor category 6. */
        notice(a,ctx,0x10004b3);animation(a+0x1f8,6,0,a);filter(a);
        U16(a+0x32)=U16(a+0x96);U32(a+0x70)=0xc0c00000;
        U16(a+0xd0c)=0x26;U32(a+0x1004)=0xf;U32(a+0xcfc)=0x553c80;return 1;
    case 0x30: /* Mad Scrub: native hurt completion also handles thawing. */
        notice(a,ctx,0);U16(a+0x6a0)=1;CALL2(0x565ddc,a,ctx);return 1;
    case 0x4a: /* Shellblade: its existing action owns the breakup countdown. */
        notice(a,ctx,0);U8(a+0x4fe)=0;
        if(U32(a+0x144) && !U8(a+0x4ff)) {
            U8(a+0x4ff)=1;union {float f;uint32_t u;} frame;
            frame.f=(float)((int (*)(uint32_t,uint32_t))0x240dd4)(a+0x1fc,5);
            mm_enemy_anim_segment(a+0x1fc,5,2,0,frame.u);U16(a+0x504)=0x14;
        }
        U16(a+0x4f4)=1;CALL4(0x23b020,ctx,a+0x24,0x28,0x10004b2);return 1;
    case 0x4c: /* Withered Baba: native detached/falling corpse. */
        notice(a,ctx,0x10004ca);filter(a);U16(a+0x3d6)=0;
        U32(a+0x74)=0xbf4ccccd;U32(a+0x68)=0x40800000;
        U16(a+0x32)=U16(a+0xc2)+0x8000;U32(a+0x70)=0x40400000;
        U32(a+4)|=0x30;U32(a+0x3d0)=0x5554fc;return 1;
    case 0x51: { /* Like Like: refuse death while Link is still swallowed. */
        uint32_t link=U32(ctx+0x20dc);
        if(link && (U32(link+0x128)==a || U32(link+0x12c)==a))return 0;
        notice(a,ctx,0);U16(a+0x2ba)=0x74;CALL2(0x51de10,a,ctx);return 1;
    }
    case 0x64: /* Freezard: native fatal setup, including parent bookkeeping. */
        notice(a,ctx,0x100060e);CALL2(0x31a430,a,ctx);return 1;
    case 0xa0: /* Stalchild: the native breakup setup updates encounter flags. */
        U16(a+0xfd0)|=0x40;U8(a+0xfe4)=0;CALL2(0x367ce0,a,ctx);return 1;
    case 0xa3: /* Guay: gravity, hit effect and fall state are local. */
        notice(a,ctx,0x1000553);animation(a+0x1f8,3,0,a);
        U32(a+0x68)=U32(a+0x70)=0;U16(a+0x94)&=~1u;
        F32(a+0x28)+=F32(a+0x58)*2000.0f;U32(a+0xc8)=U32(a+0x54)=0;
        filter(a);U32(a+0x5c4)=0x54e5d8;return 1;
    case 0xb1: /* Dragonfly: 3fb520's ordinary fatal branch. */
        CALL2(0x2f67bc,a,6);U32(a+0x70)=U32(a+0xc70)=0;
        U32(a+4)|=0x8000000;U32(a+0x68)=0x40a00000;U32(a+0x74)=0xbfa66666;
        U16(a+0xbec)=0;U16(a+0xbea)=0;filter(a);notice(a,ctx,0x100050b);
        U16(a+0xc5c)=9;U32(a+0xbdc)=0x54f518;return 1;
    case 0xe7: /* Desbreko: native hurt animation resolves zero HP. */
        notice(a,ctx,0x10005df);filter(a);CALL2(0x2f75c4,a,4);
        U32(a+0x70)=0;U16(a+0x632)=6;U32(a+0x62c)=0x27a8ac;return 1;
    case 0xf0: /* Dragon Baba: initialize every native debris slot first. */
        notice(a,ctx,0x1000630);filter(a);U32(a+0x70)=U32(a+0xd0)=0;
        U16(a+0x332)=3;
        for(unsigned i=0;i<15;i++) {
            uint32_t part=a+0x3c8+i*0x38;
            for(unsigned j=0;j<0x38;j+=4)U32(part+j)=0;
            U8(part)=1;
            for(unsigned j=0;j<3;j++)U32(part+4+j*4)=U32(a+0x3c+j*4);
            F32(part+0x10)=(float)((int)(i%3)-1)*3.0f;
            F32(part+0x14)=4.0f+(float)(i%4);F32(part+0x18)=(float)((int)(i%5)-2)*2.0f;
            F32(part+0x20)=-1;F32(part+0x30)=0.01f;U8(part+0x34)=0x87;
        }
        U16(a+0x330)=0x2d;U32(a+4)|=0x8000000;
        if(U32(a+0x374)){U32(U32(a+0x374)+0x48)=0;U8(U32(a+0x374)+5)=8;}
        CALL4(0x299fec,ctx,0,a+0x24,0xb0);U32(a+0x328)=0x54eae8;return 1;
    case 0xf6: { /* Bad Bat: reverse death segment, same as 3907e8. */
        notice(a,ctx,0x10004aa);U32(a+0x68)=U32(a+0x70)=0;
        U16(a+0x94)&=~1u;filter(a);U32(a+4)|=0x10;
        F32(a+0x59c)=F32(a+0x28)-F32(a+0x88);
        int end=((int (*)(uint32_t,uint32_t))0x240dd4)(a+0x2a0,2);
        union {float f;uint32_t u;} frame;frame.f=(float)end;
        mm_enemy_anim_segment(a+0x2a0,2,0,frame.u,0);
        U16(a+0x200)=0x16;U8(a+0x20)|=8;U32(a+0x1f8)=0x54dbf8;return 1;
    }
    case 0xff: /* Boe: native squashing/fading action. */
        notice(a,ctx,0x10004de);U8(a+0x5b7)|=1;U8(a+0x5f9)&=~3u;
        U32(a+4)|=0x10;U8(a+0x5b6)=0xfe;filter(a);
        U32(a+0x70)=0x40e00000;U32(a+0x68)=0x40a00000;U32(a+0x74)=0xbfa66666;
        U16(a+0xc2)=U16(a+0x32);U16(a+0x94)&=~1u;U32(a+0x5b0)=0x54e278;return 1;
    case 0x108: /* Real Bombchu: native explosion helper and normal cleanup. */
        CALL2(0x3bbe00,a,ctx);return 1;
    case 0x118: /* Skullfish: native death setup. */
        notice(a,ctx,0x100065d);U32(a+0x70)=0;CALL1(0x2f98c4,a);return 1;
    case 0x119: /* Piranha: the normal floating corpse action. */
        notice(a,ctx,0x10005e0);U8(a+0x495)&=~2u;U16(a+0x448)=0;
        U32(a+4)|=0x8000000;U16(a+0x44e)=0x4b;U16(a+0x45c)=0x4000;
        U16(a+0x45e)=U16(a+0x32);U32(a+0x70)=0x3f000000;filter(a);
        CALL2(0x2f76f0,a,0);U16(a+0x44a)=7;U32(a+0x424)=0x551714;
        CALL2(0x2f76f0,a,2);return 1;
    case 0x11c: /* Eyegore: ordinary hurt state selects the fatal setup. */
        CALL2(0x2f7760,a,5);filter(a);CALL2(0x226210,a,0x10004af);
        U16(a+0xc26)=0xb;U32(a+0xc1c)=0x27adc0;return 1;
    case 0x13d: { /* Giant Octorok: start the native death cutscene. */
        uint32_t link=U32(ctx+0x20dc);
        if(link && U32(link+0x128)==a)return 0;
        notice(a,ctx,0);CALL1(0x4124c0,ctx);
        CALL2(0x20edf8,(uint32_t)(int32_t)(int16_t)U16(a+0xa4a),1);
        U16(a+0xa46)=0;U8(a+0xb8d)&=~3u;U32(a+0xa40)=0x335d30;return 1;
    }
    case 0x14e: /* Snapper: complete native death setup, including thawing. */
        CALL2(0x2f9480,a,ctx);return 1;
    case 0x162: { /* Dexihand: native severed arm, defer a grabbed Link. */
        uint32_t link=U32(ctx+0x20dc);
        if(link && U32(link+0x128)==a)return 0;
        notice(a,ctx,0);U8(a+0x5e8)&=~1u;U8(a+0x5e9)&=~3u;U8(a+0x5ea)&=~1u;
        CALL1(0x377fa0,a+0x590);U32(a+4)|=0x10;
        U16(a+0x562)=0;U16(a+0x560)=0xffff;
        CALL2(0x1feab0,a+0x14c,a+0x590);CALL2(0x21d460,a+0x14c,1);
        for(unsigned i=0;i<3;i++)F32(a+0x5cc+i*4)=F32(a+0x158+i*16)+F32(a+0x150+i*16)*900.0f;
        U32(a+0x68)=0x401ccccd;U32(a+0x64)=U32(a+0x6c)=0;
        U16(a+0x564)=8;filter(a);U32(a+0x55c)=0x54fa40;return 1;
    }
    case 0x176: /* Eeno: normal hurt completion, including the big split. */
        notice(a,ctx,U16(a+0x1c)==1?0x1000662:0x1000661);
        mm_enemy_resource(a+0x1f8,0x6250dc,0);filter(a);U8(a+0x881)&=~1u;
        U32(a+0x5c)=U32(a+0x58);U16(a+0x7d0)=0x1e;U32(a+0x70)=0;
        U32(a+0x144)=0x45e71c;U32(a+0x7c4)=0x279244;return 1;
    case 0x178: /* Poe Sisters: native hurt completion updates their quest. */
        notice(a,ctx,0x10004ee);animation(a+0x1f8,2,0,a);
        U8(a+0x28d)&=0xf4;filter(a);U32(a+0x284)=0x27a524;
        if(!U8(a+0x288))U8(0x778719)=5;
        return 1;
    case 0x179: /* Hiploop: shared death preparation. */
        CALL2(0x2f96c0,a,ctx);return 1;
    case 0x183: /* Poe: hurt animation finishes in native lantern/soul logic. */
        notice(a,ctx,0x10004de);animation(a+0x1f8,4,0,a);
        U8(a+0x281)=0;U32(a+0x70)=0x40a00000;U8(a+0x7c5)&=~1u;
        filter(a);U32(a+0x28c)=0x278068;return 1;
    case 0x197: /* Big Poe: its own hurt action dispatches death. */
        notice(a,ctx,0x10004de);if(U16(a+0x1c)==1)CALL1(0x4124c0,ctx);
        animation(a+0x1f8,1,0,a);filter(a);U8(a+0x8b5)&=~1u;
        U32(a+0x70)=0x40a00000;U32(a+0x7cc)=0x27881c;return 1;
    case 0x1a1: { /* Rail Stalchild: native breakup retains the body counter. */
        CALL4(0x23b020,ctx,a+0x24,0x28,0x100049b);U8(a+0xffa)|=0x40;
        uint32_t n=U32(a+0x400);if(!n)n=U32(a+0x408);U32(a+0x404)=n-1;
        U32(a+4)&=~1u;U32(a+0x348)=0x364a90;return 1;
    }
    case 0x1ac: /* Gerudo pirate: native defeat helper owns her dialogue. */
        CALL2(0x2f9090,a,ctx);return 1;
    case 0x1c4: /* Chasing Gibdo: zero HP enters its own death animation. */
        notice(a,ctx,0x100054f);U8(a+0x2d9)=0;
        CALL3(0x2f4af8,a+0x250,0x681f94,6);U16(a+0xaaa)=0;
        U8(a+0xac8)=0;U32(a+0x3a8)=0x3f800000;U16(a+0xaae)=0x10e;
        filter(a);U32(a+0x2dc)=0x3a4bcc;return 1;
    case 0x1cc: /* Individual moth burn timers were prepared by health_write. */
        return 1;
    case 0x190: /* Alien only: no ranch NPC can pass the params whitelist. */
        if(U32(a+0x140)!=0x4f4f18)return 0;
        U32(a+0x70)=U32(a+0x68)=U32(a+0x74)=0;
        CALL4(0x23b020,ctx,a+0x24,0x32,0x1000671);
        U8(a+0xeb4)&=~1u;U8(a+0xeb5)&=~1u;U8(a+0xeb6)|=1;
        CALL2(0x50f3f0,a+0x1fc,1);filter(a);U32(a+0x144)=0x4f4ac0;
        U8(a+0xfc1)=0xff;U8(a+0xfc3)=1;U8(a+0xfc4)=U8(a+0xfc5)=0;
        U16(a+0xf00)=0xc;U16(a+0xf02)=0;U32(a+4)|=0x80000000;
        U32(a+0xefc)=0x3bdc1c;return 1;
    case 0x1f5: { /* Rupee Guay: preserve the route and native drop cleanup. */
        notice(a,ctx,0x1000553);U32(a+0x68)=U32(a+0x70)=0;
        union {float f;uint32_t u;} end;
        end.f=(float)((int (*)(uint32_t,uint32_t))0x240dd4)(a+0x248,0);
        mm_enemy_anim_segment(a+0x248,0,1,0,end.u);
        U16(a+0x94)&=~1u;F32(a+0x28)+=F32(a+0x58)*2000.0f;
        U32(a+0xc8)=U32(a+0x54)=0;U32(a+0x6ac)=0x3f000000;
        filter(a);U8(a+0x635)&=~1u;U32(a+4)|=0x10;
        U32(a+0x614)=0x2eb8e8;return 1;
    }
    case 0x193: /* Bee: normal death action selected by native Update. */
        notice(a,ctx,0);U32(a+0x70)=0;CALL4(0x23b020,ctx,a+0x24,10,0x10005a3);
        U32(a+0x618)=0x2c22ac;return 1;
    case 0x195: /* Deep Python: native dying action owns quest progression. */
        notice(a,ctx,0x1000538);U32(a+4)|=0x8100000;U16(a+0x8aa)=5;
        U32(a+0x838)=0x443874;return 1;
    case 0x220: /* Takkuri: retains its own stolen-item and loot state. */
        notice(a,ctx,0x1000702);CALL2(0x472448,a,6);U32(a+0x70)=U32(a+0x68)=0;
        CALL2(0x512a44,a+0x1f8,0);U16(a+0x94)&=~1u;U16(a+0xc0)=0;
        U16(a+0x92a)=0x14;filter(a);U8(a+0x951)&=~1u;U32(a+4)|=0x10;
        U16(a+0x92e)=0x1c00;U32(a+0x924)=0x550bf8;return 1;
    default:return mm_enemy_die_boss(type,a,ctx);
    }
}

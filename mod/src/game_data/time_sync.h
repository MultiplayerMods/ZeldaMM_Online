#ifndef MP_TIME_SYNC_H
#define MP_TIME_SYNC_H
#include <stdint.h>
/* Start above 5 minutes, stop at 1: a deliberate dead band. */
#define MP_TIME_START 227u /* floor(65536 * 5 / 1440) */
#define MP_TIME_STOP 45u /* floor(65536 / 1440) */
#define MP_TIME_FAST_START 455u /* above 10 minutes: x8 normal time */
#define MP_TIME_FAST_STOP 227u /* back to x4 at 5 minutes */
#define MP_TIME_NEAR_STEP 8u
#define MP_TIME_MAX_STEP 16u
static inline uint32_t mp_time_elapsed(uint32_t day,uint32_t time) {
    return (day-1u)*65536u+((time-0x4000u)&65535u);
}
static inline uint32_t mp_time_step(uint32_t day,uint32_t time,uint32_t target_day,
    uint32_t target_time,uint32_t native_step,uint32_t eligible,uint32_t *active) {
    if(!eligible || day<1 || day>3 || target_day<1 || target_day>3 || time>65535 ||
       target_time>65535 || !native_step || native_step>2) {*active=0;return native_step;}
    int32_t gap=(int32_t)mp_time_elapsed(target_day,target_time)-(int32_t)mp_time_elapsed(day,time);
    if(gap<=(int32_t)MP_TIME_STOP) {*active=0;return native_step;}
    if(!*active && gap<=(int32_t)MP_TIME_START)return native_step;
    /* active: 0=native, 1=near (x4), 2=far (x8). Separate speed
     * thresholds retain the selected tier despite network timing jitter. */
    if((uint32_t)gap>MP_TIME_FAST_START)*active=2;
    else if(*active!=2 || (uint32_t)gap<=MP_TIME_FAST_STOP)*active=1;
    uint32_t step=*active==2?MP_TIME_MAX_STEP:MP_TIME_NEAR_STEP;
    if(step>(uint32_t)gap-MP_TIME_STOP)step=(uint32_t)gap-MP_TIME_STOP;
    /* Keep gaining on a moving peer until the stop band is reached.
     * Clamping to exactly gap-stop can stall at the peer's native step. */
    if(step<=native_step)step=native_step+1u;
    /* Visit each integral game-minute boundary, including exact dawn/dusk.
     * Never skip a minute boundary; dawn is visited exactly. */
    uint32_t minute=time*1440u/65536u+1u;
    uint32_t edge=minute*65536u/1440u;
    if(edge<=time)edge=(minute+1u)*65536u/1440u;
    if(step>edge-time)step=edge-time;
    return step;
}
#endif

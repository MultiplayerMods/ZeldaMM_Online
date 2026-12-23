#ifndef MM_POSE_PLAYBACK_H
#define MM_POSE_PLAYBACK_H
#include <modrelay/playout.h>

/* Each remote's received motion, played through the SDK's clock. */
typedef struct {
    PoseMotion samples[MR_PLAYOUT_QUEUE];
    mr_playout clock;
} PosePlayback;

static inline const PoseChannel *mp_play_pose(PosePlayback *s,const PoseChannel *target,PoseChannel *rendered,uint32_t tick) {
    const unsigned latest=mr_playout_latest(&s->clock);
    if(!s->clock.initialized || !mm_pose_continuous(&s->samples[latest],target)) {
        mr_playout_reset(&s->clock,tick);
        record_motion(&s->samples[0],target);
        return target;
    }
    const uint32_t advance=target->source_seq-s->samples[latest].source_seq;
    if(advance && advance<0x80000000u)
        record_motion(&s->samples[mr_playout_push(&s->clock,tick,advance)],target);
    unsigned from,to;
    const float t=mr_playout_render(&s->clock,tick,&from,&to);
    /* The primary model's materials stay in target, where callers read them. */
    mm_copy_motion_pose(rendered,target);
    apply_motion(rendered,&s->samples[from],to!=from?&s->samples[to]:0,t);
    return rendered;
}
#endif

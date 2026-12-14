#ifndef VOICE_DECISION_H
#define VOICE_DECISION_H
#include <stdint.h>
typedef struct {
 int active, locked;
 uint32_t last_window,last_support,pressed_at;
 int candidate;
 uint32_t stable_since,candidate_at,total;
 unsigned next,count;
 uint16_t confidence[8];
} voice_decision_t;
void voice_decision_init(voice_decision_t *s);
int voice_decision_update(voice_decision_t *s,uint32_t now,const int16_t p[6]);
int voice_decision_tick(voice_decision_t *s,uint32_t now);
#endif

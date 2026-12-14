#include "voice_decision.h"
#include "voice_config.h"
#include "voice_profile.h"
#include <string.h>
static void clear_candidate(voice_decision_t *s)
{s->candidate=-1;s->count=s->next=s->total=0;}
void voice_decision_init(voice_decision_t *s)
{
 memset(s,0,sizeof(*s));s->active=-1;clear_candidate(s);
}
int voice_decision_tick(voice_decision_t *s,uint32_t now)
{
 if(s->locked && now-s->last_window>=3200)s->locked=0;
 if(s->active>=0) {
  if(now-s->pressed_at>=80000){s->active=-1;s->locked=1;clear_candidate(s);}
  else if(now-s->last_support>=voice_profile_get()->release_samples)s->active=-1;
 }
 return s->active;
}
int voice_decision_update(voice_decision_t *s,uint32_t now,const int16_t p[6])
{
 voice_decision_tick(s,now);s->last_window=now;
 if(s->locked){clear_candidate(s);return s->active;}
 unsigned best=0,second=0;
 for(unsigned i=1;i<6;i++)if(p[i]>p[best])best=i;
 for(unsigned i=0;i<6;i++)if(i!=best && (unsigned)p[i]>second)second=p[i];
 if(s->active==(int)best && p[best]>=16384)s->last_support=now;
 int switching=s->active>=0 && s->active!=(int)best;
 const voice_profile_t *profile=voice_profile_get();
 unsigned minimum=switching?profile->switch_minimum:profile->minimum;
 unsigned margin=switching?profile->switch_margin:profile->margin;
 if(best>=4 || p[best]<(int)minimum || (unsigned)p[best]-second<margin || s->active==(int)best){
  clear_candidate(s);return s->active;
 }
 /* Missing/ambiguous frames and another winner break continuity. The evidence
  * duration stays fixed when the inference hop changes. */
 if(s->candidate!=(int)best || (uint32_t)(now-s->candidate_at)!=VOICE_HOP_SAMPLES){
  clear_candidate(s);s->candidate=best;s->stable_since=now;
 }
 s->candidate_at=now;
 if(s->count==8)s->total-=s->confidence[s->next];else ++s->count;
 s->confidence[s->next]=p[best];s->total+=p[best];s->next=(s->next+1)%8;
 unsigned duration=switching?profile->switch_samples:profile->stable_samples;
 unsigned mean=switching?profile->switch_mean:profile->mean;
 if((uint32_t)(now-s->stable_since)>=duration && s->total>=s->count*mean){
  s->active=best;s->pressed_at=s->last_support=now;clear_candidate(s);
 }
 return s->active;
}

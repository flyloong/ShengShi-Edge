#include "voice_verify.h"
#include "voice_profile.h"
#include "verify_weights_int.h"
#include <math.h>
#include <string.h>
__attribute__((optimize("O3")))
void voice_verify_logits(const int8_t *packed,float out[4]) {
 int16_t pool[512],hidden[16];
 for(unsigned t=0;t<16;t++)for(unsigned b=0;b<32;b++){int sum=0;for(unsigned j=0;j<8;j++)sum+=packed[1024*(b/4)+8*(t*8+j)+b%4];pool[t*32+b]=sum;}
 for(unsigned i=0;i<16;i++){int32_t acc=ib1[i];for(unsigned j=0;j<512;j+=2){
#if defined(__arm__) || defined(__thumb__)
 uint32_t av,bv;memcpy(&av,iw1+i*512+j,4);memcpy(&bv,pool+j,4);
 __asm__("smlad %0,%1,%2,%0":"+r"(acc):"r"(av),"r"(bv));
#else
 acc+=(int32_t)iw1[i*512+j]*pool[j]+(int32_t)iw1[i*512+j+1]*pool[j+1];
#endif
 }float v=acc>0?acc*hscale[i]:0;hidden[i]=v>=32767?32767:(int16_t)(v+.5f);}
 for(unsigned i=0;i<4;i++){int32_t acc=ib2[i];for(unsigned j=0;j<16;j++)acc+=(int32_t)iw2[i*16+j]*hidden[j];out[i]=acc*oscale[i];}
}
static const struct shang_support {
    uint16_t min_cnn;
    float min_shang, min_direction, max_gap, max_competitor;
} shang_support[VOICE_PROFILE_COUNT]={
    [VOICE_FAST]      ={27853, -2.75f,  0.0f, 4.0f, 1.3862943611f},
    [VOICE_BALANCED]  ={30147, -2.25f, -0.5f, 3.0f, 1.0f},
    [VOICE_SENSITIVE] ={27853, -2.50f, -0.7f, 2.5f, 1.0f},
    [VOICE_STRICT]    ={28836, -1.80f, -0.9f, 2.0f, 1.0f}
};

int voice_verify_allow(const float logits[4],unsigned word,uint16_t cnn_score)
{
    if (word>=4) return 0;
    if (logits[word]>=voice_profile_get()->verify_logit[word]) return 1;
    if (word!=0) return 0;

    /* Some genuine SHANG windows fail the absolute verifier threshold.
       Require a high CNN score and a directional response. An all-low
       verifier response or a strong competing direction still rejects it. */
    const struct shang_support *rule=&shang_support[voice_profile_id()];
    if (cnn_score<rule->min_cnn || logits[0]<rule->min_shang) return 0;
    float strongest=logits[0];
    for (unsigned i=1;i<4;++i) {
        if (logits[i]>=rule->max_competitor) return 0;
        if (logits[i]>strongest) strongest=logits[i];
    }
    return strongest>=rule->min_direction && strongest-logits[0]<=rule->max_gap;
}

uint16_t voice_verify_shang_recovery(const float logits[4], uint16_t *strong_score)
{
    /* An ambiguous CNN can briefly switch to XIA or ZUO while the verifier
       strongly supports SHANG. Use the lesser of its score and its lead. */
    float strongest=logits[1];
    for (unsigned i=2;i<4;++i) if (logits[i]>strongest) strongest=logits[i];
    float lead=logits[0]-strongest;
    int corroborated=logits[0]>=3.5f && lead>=5.0f;
    int strong=logits[0]>=4.1f && lead>=4.4f;
    *strong_score=0;
    if (!corroborated && !strong) return 0;
    float score=logits[0]<lead?logits[0]:lead;
    float q15=32768.0f/(1.0f+expf(-score));
    uint16_t probability=(uint16_t)(q15>=32767.0f?32767.0f:q15+.5f);
    if (strong) *strong_score=probability;
    return corroborated?probability:0;
}

int voice_verify_selftest(int8_t *scratch){
 const float expected[4]={-2.98565269f,1.28809273f,-1.01481283f,-4.68111467f};
 uint32_t state=12345u;float out[4];for(unsigned i=0;i<16384;i++){state=state*1664525u+1013904223u;scratch[i]=(int8_t)(state>>24);}
 voice_verify_logits(scratch,out);for(unsigned i=0;i<4;i++){float d=out[i]-expected[i];if(d>0.0001f||d<-.0001f)return 0;}return 1;
}

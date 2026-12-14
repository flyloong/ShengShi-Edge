/* FreeRTOS adapter for the v33 six-class Chinese model and direction verifier.
 * UART and HID remain owned by the existing gesture application. */
#include <string.h>
#include "mxc.h"
#include "board.h"
#include "i2s.h"
#include "FreeRTOS.h"
#include "task.h"
#include "gesture_ipc.h"
#include "max25405_port.h"
#include "cnn.h"
#include "voice_config.h"
#include "voice_decision.h"
#include "voice_features.h"
#include "voice_port.h"
#include "voice_profile.h"
#include "voice_verify.h"

#define PCM_SAMPLES 3200u
#define RX_SAMPLES 2048u
#define MIC_SETTLE_SAMPLES 10000u
#define VOICE_INPUT_BYTES 16384u
#define SHANG_VERIFY_STABLE_SAMPLES (480u+VOICE_HOP_SAMPLES) /* 30 ms from first strong window */

__attribute__((section(".kws_audio"),aligned(4))) int8_t kws_audio[VOICE_INPUT_BYTES];
static int16_t pcm[2*PCM_SAMPLES];
__attribute__((section(".voice_rx"))) static volatile int16_t rx[RX_SAMPLES];
static volatile uint32_t rx_write,rx_read;
static int32_t i2s_buffer[64];
static mxc_i2s_req_t i2s_request;
static voice_decision_t decision;
static unsigned head,filled,hop,energy,quiet,noise_q8,warmup;
static uint32_t end_sample,hop_energy;
static uint32_t shang_support_sample;
static int shang_has_recent_support;
static unsigned shang_verify_run;
static int previous_input,previous_output,published;
static int32_t logits[CNN_NUM_OUTPUTS];
static int16_t probabilities[CNN_NUM_OUTPUTS];
__attribute__((section(".voice_trace"))) static kws_trace_t traces[KWS_TRACE_ROWS];
volatile uint32_t cnn_time;
void load_input(void);
int check_output(void);

static void audio_isr(void)
{
    uint32_t flags=MXC_I2S->intfl;
    if (flags&MXC_F_I2S_INTFL_RX_OV_CH0) ++gesture_ipc.kws_fifo_overrun;
    MXC_I2S_ClearFlags(flags&(MXC_F_I2S_INTFL_RX_OV_CH0|MXC_F_I2S_INTFL_RX_THD_CH0));
    unsigned n=(MXC_I2S->dmach0&MXC_F_I2S_DMACH0_RX_LVL)>>MXC_F_I2S_DMACH0_RX_LVL_POS;
    while(n--) {
        int32_t value=(int32_t)MXC_I2S->fifoch0>>14;
        ++gesture_ipc.kws_samples;
        uint32_t wr=rx_write;
        if (wr-rx_read>=RX_SAMPLES) { ++gesture_ipc.kws_rx_drop; continue; }
        rx[wr&(RX_SAMPLES-1)]=(int16_t)(value>32767?32767:value<-32768?-32768:value);
        __DMB(); rx_write=wr+1;
    }
}

static void reset_audio(unsigned settle)
{
    rx_read=rx_write;
    head=filled=hop=energy=quiet=hop_energy=0;
    warmup=settle;
    noise_q8=30u*256u;
    previous_input=previous_output=0;
    published=-1;
    shang_has_recent_support=0;
    shang_verify_run=0;
    end_sample=gesture_ipc.kws_samples;
    voice_decision_init(&decision);
    voice_features_reset();
    memset(pcm,0,sizeof pcm);
    /* Prime the two interleaved STFT phases before starting the I2S producer. */
    uint32_t seed=end_sample+settle;
    voice_features_rolling(pcm,PCM_SAMPLES,kws_audio,1,seed-VOICE_HOP_SAMPLES);
    voice_features_rolling(pcm,PCM_SAMPLES,kws_audio,1,seed);
}

static unsigned magnitude(int value) { return value<0?(unsigned)-value:(unsigned)value; }

static int push_sample(int input)
{
    /* Match the original Q15 HPF's arithmetic shift on negative values. */
    int sample=input-previous_input+((32604*previous_output+(1<<14))>>15);
    previous_input=input;
    previous_output=sample=sample>32767?32767:sample<-32768?-32768:sample;
    ++end_sample;
    if (warmup) { --warmup; return 0; }
    if (filled==PCM_SAMPLES) energy-=magnitude(pcm[head]);
    else ++filled;
    energy+=magnitude(sample);
    pcm[head]=pcm[head+PCM_SAMPLES]=(int16_t)sample;
    if (++head==PCM_SAMPLES) head=0;
    hop_energy+=magnitude(sample);
    if (++hop!=VOICE_HOP_SAMPLES) return 0;
    unsigned level=hop_energy/VOICE_HOP_SAMPLES;
    unsigned floor=(noise_q8+128u)/256u;
    if (level<floor*2u+40u) {
        noise_q8=(uint32_t)((int32_t)noise_q8+((int32_t)(level*256u)-(int32_t)noise_q8)/64);
        if (quiet<VOICE_QUIET_RELEASE_SAMPLES) quiet+=VOICE_HOP_SAMPLES;
    } else quiet=0;
    hop=hop_energy=0;
    gesture_ipc.kws_level=energy/PCM_SAMPLES;
    if (level>gesture_ipc.kws_level_peak) gesture_ipc.kws_level_peak=level;
    return 1;
}

static void load_features(void)
{
    for (unsigned group=0;group<16;++group) {
        void *destination=(void *)(0x50400000u+(group/4)*0x400000u+(group%4)*0x8000u);
        memcpy(destination,kws_audio+group*1024,1024);
    }
}

static int wait_inference(int scheduled,uint32_t *elapsed)
{
    cnn_time=0;
    uint32_t start=sensor_ticks();
    if (cnn_start()!=CNN_OK) return -10;
    while (!cnn_time && sensor_ticks()-start<sensor_tick_hz()/10u) {
        if (scheduled) vTaskDelay(1);
    }
    *elapsed=(uint32_t)((uint64_t)(sensor_ticks()-start)*1000000/sensor_tick_hz());
    if (!cnn_time) { cnn_stop(); return -11; }
    return 0;
}

static void publish(unsigned id,unsigned raw,unsigned confidence,uint32_t elapsed,unsigned flags)
{
    uint32_t wr=gesture_ipc.kws_write;
    if (wr-gesture_ipc.kws_read>=KWS_EVENTS) { ++gesture_ipc.kws_event_drop; return; }
    kws_result_t event={gesture_ipc.kws_inferences,sensor_ticks(),id,confidence,raw,elapsed,flags};
    memcpy((void *)&gesture_ipc.kws_events[wr%KWS_EVENTS],&event,sizeof(event));
    ipc_barrier(); gesture_ipc.kws_write=wr+1;
}

static int model_test(int scheduled)
{
    load_input();
    uint32_t elapsed;
    int rc=wait_inference(scheduled,&elapsed);
    if (!rc && check_output()!=CNN_OK) rc=-12;
    cnn_stop();
    if (!rc && !voice_verify_selftest(kws_audio)) rc=-13;
    gesture_ipc.kws_selftest=rc?2:1;
    return rc;
}

void voice_init(void)
{
    gesture_ipc.kws_last_class=4;
    gesture_ipc.kws_profile_request=gesture_ipc.kws_profile_applied=voice_profile_id();
    gesture_ipc.kws_trace_address=(uint32_t)traces;
    cnn_enable(MXC_S_GCR_PCLKDIV_CNNCLKSEL_PCLK,MXC_S_GCR_PCLKDIV_CNNCLKDIV_DIV1);
    cnn_boost_enable(MXC_GPIO2,MXC_GPIO_PIN_5);
    cnn_init(); cnn_load_weights(); cnn_load_bias(); cnn_configure();
    NVIC_SetPriority(CNN_IRQn,6); NVIC_EnableIRQ(CNN_IRQn);
    int rc=model_test(0);
    if (!rc) rc=Microphone_Power(1);
    if (!rc) {
        i2s_request=(mxc_i2s_req_t){
            .wordSize=MXC_I2S_WSIZE_WORD,.sampleSize=MXC_I2S_SAMPLESIZE_THIRTYTWO,
            .bitsWord=32,.adjust=MXC_I2S_ADJUST_LEFT,.justify=MXC_I2S_MSB_JUSTIFY,
            .wsPolarity=MXC_I2S_POL_NORMAL,.channelMode=MXC_I2S_INTERNAL_SCK_WS_0,
            .stereoMode=MXC_I2S_MONO_LEFT_CH,.bitOrder=MXC_I2S_MSB_FIRST,
            .clkdiv=MXC_I2S_CalculateClockDiv(16000,MXC_I2S_WSIZE_WORD,12288000),
            .rxData=i2s_buffer,.length=64
        };
        rc=MXC_I2S_Init(&i2s_request);
    }
    if (!rc) {
        /* Use the VoiceHID FIFO threshold and let the audio ISR preempt UART RX.
         * This ISR only stores samples and never calls the RTOS. */
        MXC_I2S_SetRXThreshold(4); MXC_NVIC_SetVector(I2S_IRQn,audio_isr);
        NVIC_SetPriority(I2S_IRQn,2); NVIC_EnableIRQ(I2S_IRQn);
        MXC_I2S_EnableInt(MXC_F_I2S_INTEN_RX_THD_CH0|MXC_F_I2S_INTEN_RX_OV_CH0);
    }
    gesture_ipc.kws_error=rc;
    gesture_ipc.kws_state=rc?5:4;
}

static void trace_window(unsigned floor,unsigned flags,const float *verification)
{
    if (!gesture_ipc.kws_trace_enabled) return;
    uint32_t write=gesture_ipc.kws_trace_write;
    if (write-gesture_ipc.kws_trace_read>=KWS_TRACE_ROWS) return;
    kws_trace_t trace={
        .sample=end_sample, .level=(uint16_t)gesture_ipc.kws_level, .floor=(uint16_t)floor,
        .candidate=(int8_t)decision.candidate, .active=(int8_t)decision.active,
        .flags=(uint8_t)flags, .mode=(uint8_t)voice_profile_id()
    };
    if (!(flags&KWS_TRACE_ENERGY)) memcpy(trace.cnn,probabilities,sizeof(trace.cnn));
    if (verification) for (unsigned i=0;i<4;++i) {
        float scaled=verification[i]*256.0f;
        trace.verifier_q8[i]=(int16_t)(scaled>32767.0f?32767:scaled<-32768.0f?-32768:scaled);
    }
    traces[write%KWS_TRACE_ROWS]=trace;
    ipc_barrier(); gesture_ipc.kws_trace_write=write+1;
}

static int infer_window(uint32_t generation)
{
    /* Refresh the STFT cache even in quiet windows. Only voiced windows run CNN. */
    uint32_t began=sensor_ticks();
    voice_features_rolling(pcm+head,PCM_SAMPLES,kws_audio,1,end_sample);
    uint32_t feature_us=(uint32_t)((uint64_t)(sensor_ticks()-began)*1000000/sensor_tick_hz());
    if (feature_us>gesture_ipc.kws_peak) gesture_ipc.kws_peak=feature_us;
    unsigned action_floor=2u*((noise_q8+128u)/256u)+40u;
    if (action_floor<80u) action_floor=80u;
    if (shang_has_recent_support && end_sample-shang_support_sample>1600u)
        shang_has_recent_support=0;
    if (filled<PCM_SAMPLES || energy<=action_floor*PCM_SAMPLES || quiet>=VOICE_QUIET_RELEASE_SAMPLES) {
        shang_verify_run=0;
        voice_decision_tick(&decision,end_sample);
        if (quiet>=VOICE_QUIET_RELEASE_SAMPLES) decision.active=-1;
        if (decision.active<0) published=-1;
        trace_window(action_floor,KWS_TRACE_ENERGY,NULL);
        return 0;
    }
    load_features();
    uint32_t elapsed;
    int rc=wait_inference(1,&elapsed);
    if (rc) return rc;
    cnn_unload((uint32_t *)logits); cnn_stop();
    softmax_q17p14_q15(logits,CNN_NUM_OUTPUTS,probabilities);
    ++gesture_ipc.kws_inferences;
    unsigned best=0;
    for (unsigned i=1;i<CNN_NUM_OUTPUTS;++i) if (probabilities[i]>probabilities[best]) best=i;
    /* 40% classifier support within this 100 ms utterance interval. */
    if (probabilities[0]>=13107) {
        shang_support_sample=end_sample;
        shang_has_recent_support=1;
    }
    const int16_t silence[CNN_NUM_OUTPUTS]={0,0,0,0,0,32767};
    const int16_t *evidence=probabilities;
    int16_t recovered[CNN_NUM_OUTPUTS]={0};
    float verification[4];
    uint16_t corroborated=0,strong=0;
    if (best<4) {
        voice_verify_logits(kws_audio,verification);
        int accepted=voice_verify_allow(verification,best,(uint16_t)probabilities[best]);
        if (!accepted) evidence=silence;
        if (best==0 || !accepted) corroborated=voice_verify_shang_recovery(verification,&strong);
    }
    if (!strong) shang_verify_run=0;
    else if (shang_verify_run<SHANG_VERIFY_STABLE_SAMPLES) shang_verify_run+=VOICE_HOP_SAMPLES;
    /* A continuously strong verifier can recover SHANG when the CNN missed
       the onset entirely. Both paths still go through the time decoder. */
    uint16_t score=shang_has_recent_support?corroborated:0;
    if (shang_verify_run>=SHANG_VERIFY_STABLE_SAMPLES && strong>score) score=strong;
    if (score) {
        recovered[0]=(int16_t)(score>probabilities[0]?score:probabilities[0]);
        recovered[5]=(int16_t)(32767-recovered[0]);
        evidence=recovered;
    }
    int active=voice_decision_update(&decision,end_sample,evidence);
    unsigned trace_flags=evidence==silence?KWS_TRACE_REJECT:evidence==recovered?KWS_TRACE_SHANG_RECOVERY:0;
    trace_window(action_floor,trace_flags,best<4?verification:NULL);
    if (generation!=gesture_ipc.kws_generation || voice_profile_id()!=gesture_ipc.kws_profile_request) return 0;
    if (active>=0 && active!=published) {
        unsigned confidence=((uint32_t)evidence[active]*10000u+16384u)/32768u;
        gesture_ipc.kws_last_class=(unsigned)active; gesture_ipc.kws_confidence=confidence;
        publish((unsigned)active,best,confidence,elapsed,2);
    }
    published=active;
    return 0;
}

void voice_task(void *arg)
{
    (void)arg;
    unsigned running=0;
    uint32_t generation=0,losses=0,received=0;
    TickType_t last_rx=0;
    for (;;) {
        unsigned profile=gesture_ipc.kws_profile_request;
        if (profile!=voice_profile_id() && voice_profile_set(profile)) {
            voice_decision_init(&decision);
            published=-1;
            shang_has_recent_support=0;
            shang_verify_run=0;
            ipc_barrier(); gesture_ipc.kws_profile_applied=profile;
        }
        uint32_t request=gesture_ipc.kws_test_request;
        if (request!=gesture_ipc.kws_test_done && !gesture_ipc.kws_error) {
            if (running) MXC_I2S_RXDisable();
            running=0; gesture_ipc.kws_state=3;
            int rc=model_test(1);
            gesture_ipc.kws_error=rc;
            if (!rc) publish(4,4,0,0,1);
            gesture_ipc.kws_test_done=request;
        }
        unsigned enabled=gesture_ipc.kws_enable && !gesture_ipc.kws_error;
        if (enabled!=running || generation!=gesture_ipc.kws_generation) {
            MXC_I2S_RXDisable();
            generation=gesture_ipc.kws_generation;
            running=enabled;
            if (running) {
                MXC_I2S_Flush(); reset_audio(MIC_SETTLE_SAMPLES);
                MXC_I2S_ClearFlags(MXC_F_I2S_INTFL_RX_OV_CH0|MXC_F_I2S_INTFL_RX_THD_CH0);
                MXC_I2S_RXEnable();
                last_rx=xTaskGetTickCount(); received=gesture_ipc.kws_samples;
            }
        }
        if (running) {
            uint32_t dropped=gesture_ipc.kws_fifo_overrun+gesture_ipc.kws_rx_drop;
            if (dropped!=losses) {
                losses=dropped;
                MXC_I2S_RXDisable(); MXC_I2S_Flush(); reset_audio(0);
                MXC_I2S_ClearFlags(MXC_F_I2S_INTFL_RX_OV_CH0|MXC_F_I2S_INTFL_RX_THD_CH0);
                MXC_I2S_RXEnable();
            }
            unsigned budget=RX_SAMPLES;
            while (rx_read!=rx_write && budget-- && generation==gesture_ipc.kws_generation &&
                   profile==gesture_ipc.kws_profile_request) {
                __DMB(); int16_t sample=rx[rx_read&(RX_SAMPLES-1)]; __DMB(); ++rx_read;
                if (push_sample(sample)) {
                    gesture_ipc.kws_error=infer_window(generation);
                    if (gesture_ipc.kws_error) break;
                }
            }
            if (received!=gesture_ipc.kws_samples) {
                received=gesture_ipc.kws_samples; last_rx=xTaskGetTickCount();
            } else if (xTaskGetTickCount()-last_rx>pdMS_TO_TICKS(2000)) gesture_ipc.kws_error=-20;
        }
        gesture_ipc.kws_state=gesture_ipc.kws_error?5:!running?4:filled<PCM_SAMPLES?6:1;
        gesture_ipc.kws_stack_free=uxTaskGetStackHighWaterMark(NULL);
        vTaskDelay(1);
    }
}

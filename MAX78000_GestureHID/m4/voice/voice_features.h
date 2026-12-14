#ifndef VOICE_FEATURES_H
#define VOICE_FEATURES_H
#include <stdint.h>
/* N=3200 at 16 kHz. 32 Mel bands,256point FFT,160sample hop.
 * out has16384 bytes. packed selects the CNN SRAM loading order. */
void voice_features(const int16_t *pcm,unsigned n,int8_t *out,int packed);
/* Rolling calls use sample-clock end; seed with a zero window/end=0 before I2S. */
void voice_features_rolling(const int16_t *pcm,unsigned n,int8_t *out,int packed,uint32_t end);
void voice_features_reset(void);
#endif

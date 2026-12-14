#ifndef VOICE_VERIFY_H
#define VOICE_VERIFY_H
#include <stdint.h>
void voice_verify_logits(const int8_t *packed,float out[4]);
int voice_verify_allow(const float logits[4],unsigned word,uint16_t cnn_score);
uint16_t voice_verify_shang_recovery(const float logits[4], uint16_t *strong_score);
int voice_verify_selftest(int8_t *scratch);
#endif

#ifndef RANGE_SETTINGS_H
#define RANGE_SETTINGS_H

#include <stdint.h>

#define RANGE_DEFAULT_INTEGRATION_US 25u
#define RANGE_LONG_INTEGRATION_US 50u
#define RANGE_DEFAULT_START 400u
#define RANGE_DEFAULT_HOLD 300u
#define RANGE_MIN_HOLD 51u
#define RANGE_MAX_START 4095u
#define RANGE_DEFAULT_PERIOD_US 13167u

/* One word publishes the complete configuration to the other core. */
static inline uint32_t range_pack(unsigned integration, unsigned start, unsigned hold)
{
    return (integration << 24) | (start << 12) | hold;
}
static inline unsigned range_integration(uint32_t value) { return value >> 24; }
static inline unsigned range_start(uint32_t value) { return (value >> 12) & 0xfffu; }
static inline unsigned range_hold(uint32_t value) { return value & 0xfffu; }
static inline int range_valid(unsigned integration, unsigned start, unsigned hold)
{
    return (integration==RANGE_DEFAULT_INTEGRATION_US || integration==RANGE_LONG_INTEGRATION_US) &&
           start<=RANGE_MAX_START && hold>=RANGE_MIN_HOLD && hold<start;
}
static inline uint32_t range_gap_us(uint32_t period)
{
    return period==RANGE_DEFAULT_PERIOD_US ? 20000 : period+7000;
}

#endif

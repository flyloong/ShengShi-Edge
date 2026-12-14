#ifndef MAX25405_PORT_H
#define MAX25405_PORT_H
#include <stdint.h>
int sensor_bus_init(void);
int sensor_defaults(void);
int sensor_set_integration(unsigned integration_us);
int sensor_measure_period(uint32_t *period_us);
int sensor_read(uint8_t address, uint8_t *data, unsigned length);
int sensor_write(uint8_t address, uint8_t value);
uint32_t sensor_ticks(void);
uint32_t sensor_tick_hz(void);
int sensor_ready(void);
#endif

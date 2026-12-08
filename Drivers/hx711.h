#ifndef HX711_H
#define HX711_H

#include <stdint.h>
#include "stm32f1xx.h"

/* Provisional wiring: DOUT = PB0, PD_SCK = PB1. Verify against PCB. */
#define HX711_GPIO          GPIOB
#define HX711_GPIO_RCC      RCC_APB2ENR_IOPBEN
#define HX711_DOUT_PIN      0U
#define HX711_SCK_PIN       1U
#define HX711_TIMEOUT_MS    250U
#define HX711_STARTUP_MS    500U

#define HX711_OK            0
#define HX711_ERR_TIMEOUT   1
#define HX711_ERR_ARGUMENT  2
#define HX711_ERR_NOT_INIT  3

/* Call after clock_init_hsi8() and tim2_init_1mhz(), with IRQ enabled. */
void hx711_init(void);
/* Blocking read, channel A gain 128; output unchanged on error. */
int hx711_read(int32_t *raw);

#endif

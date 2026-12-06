#include "hx711.h"
#include "bsp_timer.h"
#include <stdbool.h>

#if HX711_DOUT_PIN > 15 || HX711_SCK_PIN > 15 || HX711_DOUT_PIN == HX711_SCK_PIN
#error Invalid HX711 pin configuration
#endif

#define DOUT_MASK (1UL << HX711_DOUT_PIN)
#define SCK_MASK  (1UL << HX711_SCK_PIN)
static bool initialized;

static void configure_pin(uint32_t pin, uint32_t mode)
{
    volatile uint32_t *cr = (pin < 8U) ? &HX711_GPIO->CRL : &HX711_GPIO->CRH;
    uint32_t shift = (pin % 8U) * 4U;
    *cr = (*cr & ~(0xFUL << shift)) | (mode << shift);
}

static bool clock_bit(void)
{
    /* Prevent ISR from stretching HIGH into the power-down interval. */
    uint32_t primask = __get_PRIMASK();
    __disable_irq();
    HX711_GPIO->BSRR = SCK_MASK;
    delay_us(2U);
    bool bit = (HX711_GPIO->IDR & DOUT_MASK) != 0U;
    HX711_GPIO->BSRR = SCK_MASK << 16U;
    __set_PRIMASK(primask);
    delay_us(2U);
    return bit;
}

void hx711_init(void)
{
    RCC->APB2ENR |= HX711_GPIO_RCC;
    (void)RCC->APB2ENR;
    /* SCK idle low; DOUT pull-up makes an unplugged sensor time out. */
    HX711_GPIO->BSRR = (SCK_MASK << 16U) | DOUT_MASK;
    configure_pin(HX711_SCK_PIN, 0x2U);  /* output push-pull, 2 MHz */
    configure_pin(HX711_DOUT_PIN, 0x8U); /* input pull-up */
    /* Intentional power-down/reset pulse; then allow startup settling. */
    HX711_GPIO->BSRR = SCK_MASK;
    delay_us(80U);
    HX711_GPIO->BSRR = SCK_MASK << 16U;
    delay_ms(HX711_STARTUP_MS);
    initialized = true;
}

int hx711_read(int32_t *raw)
{
    if (!raw) return HX711_ERR_ARGUMENT;
    if (!initialized) return HX711_ERR_NOT_INIT;

    uint32_t start = millis();
    while (HX711_GPIO->IDR & DOUT_MASK) {
        if ((uint32_t)(millis() - start) >= HX711_TIMEOUT_MS)
            return HX711_ERR_TIMEOUT;
    }
    delay_us(2U); /* DOUT falling edge to first SCK rising edge */
    uint32_t bits = 0U;
    for (uint32_t i = 0; i < 24U; ++i)
        bits = (bits << 1U) | (clock_bit() ? 1U : 0U);
    (void)clock_bit(); /* 25th pulse: next conversion channel A, gain 128 */
    /* Explicit two's complement conversion without unsigned-to-signed overflow. */
    *raw = (bits & 0x800000U) ? (int32_t)bits - 16777216 : (int32_t)bits;
    return HX711_OK;
}

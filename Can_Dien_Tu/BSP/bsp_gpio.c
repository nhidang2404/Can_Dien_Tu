#include "bsp_gpio.h"
#include "bsp_timer.h"

#define BUTTON_DEBOUNCE_MS 30
#define CAL_HOLD_MS 3000

void gpio_init(void) {
    RCC->APB2ENR |= RCC_APB2ENR_IOPAEN | RCC_APB2ENR_IOPCEN;

    GPIOC->BSRR = GPIO_BSRR_BS13;
    GPIOA->BSRR = GPIO_BSRR_BS3;
    GPIOA->BSRR = GPIO_BSRR_BR4;

    GPIOC->CRH &= ~(0xF << 20);
    GPIOC->CRH |= (0x2 << 20);

    GPIOA->CRL &= ~(0xFFFF << 8);
    GPIOA->CRL |= (0x8 << 8) | (0x2 << 12) | (0x2 << 16) | (0x8 << 20);

    GPIOA->BSRR = GPIO_BSRR_BS2 | GPIO_BSRR_BS5;
}

void alarm_set(bool on) {
    if (on) {
        GPIOA->BSRR = GPIO_BSRR_BS4 | GPIO_BSRR_BR3;
    } else {
        GPIOA->BSRR = GPIO_BSRR_BR4 | GPIO_BSRR_BS3;
    }
}

void led_pc13_task(void) {
    static uint32_t last_toggle = 0;
    if (millis() - last_toggle >= 500) {
        last_toggle = millis();
        GPIOC->ODR ^= GPIO_ODR_ODR13;
    }
}

bool button_tare_event(void) {
    static uint8_t last_raw = 1;
    static uint8_t stable = 1;
    static uint32_t last_time = 0;

    uint8_t raw = (GPIOA->IDR & GPIO_IDR_IDR2) ? 1 : 0;
    uint32_t now = millis();

    if (raw != last_raw) {
        last_raw = raw;
        last_time = now;
    }

    if (now - last_time >= BUTTON_DEBOUNCE_MS) {
        if (stable != raw) {
            stable = raw;
            if (stable == 0) {
                return true;
            }
        }
    }
    return false;
}

bool button_cal_event(void) {
    static uint8_t last_raw = 1;
    static uint8_t stable = 1;
    static uint32_t last_time = 0;
    static uint32_t press_time = 0;
    static bool hold_sent = false;

    uint8_t raw = (GPIOA->IDR & GPIO_IDR_IDR5) ? 1 : 0;
    uint32_t now = millis();

    if (raw != last_raw) {
        last_raw = raw;
        last_time = now;
    }

    if (now - last_time >= BUTTON_DEBOUNCE_MS) {
        if (stable != raw) {
            stable = raw;
            if (stable == 0) {
                press_time = now;
                hold_sent = false;
            }
        } else if (stable == 0 && !hold_sent) {
            if (now - press_time >= CAL_HOLD_MS) {
                hold_sent = true;
                return true;
            }
        }
    }
    return false;
}

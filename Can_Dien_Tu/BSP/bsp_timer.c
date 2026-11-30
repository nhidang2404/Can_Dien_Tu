#include "bsp_timer.h"

static volatile uint32_t ms_ticks = 0;

void tim2_init_1mhz(void) {
    RCC->APB1ENR |= RCC_APB1ENR_TIM2EN;

    TIM2->PSC = 7;
    TIM2->ARR = 999;
    TIM2->EGR = TIM_EGR_UG;
    TIM2->SR = 0;

    TIM2->DIER |= TIM_DIER_UIE;
    NVIC_EnableIRQ(TIM2_IRQn);

    TIM2->CR1 |= TIM_CR1_CEN;
}

void TIM2_IRQHandler(void) {
    if (TIM2->SR & TIM_SR_UIF) {
        TIM2->SR &= ~TIM_SR_UIF;
        ms_ticks++;
    }
}

uint32_t millis(void) {
    return ms_ticks;
}

void delay_us(uint32_t us) {
    uint16_t prev = TIM2->CNT;
    while (us > 0) {
        uint16_t curr = TIM2->CNT;
        uint16_t diff = (curr >= prev) ? (curr - prev) : (1000 - prev + curr);
        if (diff > 0) {
            if (diff >= us) break;
            us -= diff;
            prev = curr;
        }
    }
}

void delay_ms(uint32_t ms) {
    uint32_t start = millis();
    while ((millis() - start) < ms) {}
}

#include "flash_store.h"

static uint32_t calc_checksum(uint32_t magic, int32_t zero_raw, int32_t span_counts) {
    return magic ^ (uint32_t)zero_raw ^ (uint32_t)span_counts;
}

static bool flash_unlock(void) {
    if (FLASH->CR & FLASH_CR_LOCK) {
        FLASH->KEYR = 0x45670123;
        FLASH->KEYR = 0xCDEF89AB;
    }
    return !(FLASH->CR & FLASH_CR_LOCK);
}

static void flash_lock(void) {
    FLASH->CR |= FLASH_CR_LOCK;
}

static bool flash_erase_page(uint32_t page_addr) {
    while (FLASH->SR & FLASH_SR_BSY) {}

    FLASH->SR = FLASH_SR_EOP | FLASH_SR_PGERR | FLASH_SR_WRPRTERR;

    FLASH->CR |= FLASH_CR_PER;
    FLASH->AR = page_addr;
    FLASH->CR |= FLASH_CR_STRT;

    while (FLASH->SR & FLASH_SR_BSY) {}

    FLASH->CR &= ~FLASH_CR_PER;

    if (FLASH->SR & (FLASH_SR_PGERR | FLASH_SR_WRPRTERR)) {
        FLASH->SR = FLASH_SR_PGERR | FLASH_SR_WRPRTERR;
        return false;
    }

    if (FLASH->SR & FLASH_SR_EOP) {
        FLASH->SR = FLASH_SR_EOP;
    }

    return true;
}

static bool flash_write_halfword(uint32_t addr, uint16_t data) {
    while (FLASH->SR & FLASH_SR_BSY) {}

    FLASH->CR |= FLASH_CR_PG;
    *(volatile uint16_t *)addr = data;

    while (FLASH->SR & FLASH_SR_BSY) {}

    FLASH->CR &= ~FLASH_CR_PG;

    if (FLASH->SR & (FLASH_SR_PGERR | FLASH_SR_WRPRTERR)) {
        FLASH->SR = FLASH_SR_PGERR | FLASH_SR_WRPRTERR;
        return false;
    }

    if (FLASH->SR & FLASH_SR_EOP) {
        FLASH->SR = FLASH_SR_EOP;
    }

    return (*(volatile uint16_t *)addr == data);
}

static bool flash_write_word(uint32_t addr, uint32_t val) {
    if (!flash_write_halfword(addr, (uint16_t)(val & 0xFFFF))) {
        return false;
    }
    if (!flash_write_halfword(addr + 2, (uint16_t)(val >> 16))) {
        return false;
    }
    return true;
}

bool flash_save_calib(int32_t zero_raw, int32_t span_counts) {
    uint32_t chk = calc_checksum(FLASH_CALIB_MAGIC_KEY, zero_raw, span_counts);
    bool ok = true;

    __disable_irq();

    if (!flash_unlock()) {
        __enable_irq();
        return false;
    }

    if (!flash_erase_page(FLASH_CALIB_PAGE_ADDR)) {
        ok = false;
    }

    if (ok && !flash_write_word(FLASH_CALIB_PAGE_ADDR, FLASH_CALIB_MAGIC_KEY)) {
        ok = false;
    }
    if (ok && !flash_write_word(FLASH_CALIB_PAGE_ADDR + 4, (uint32_t)zero_raw)) {
        ok = false;
    }
    if (ok && !flash_write_word(FLASH_CALIB_PAGE_ADDR + 8, (uint32_t)span_counts)) {
        ok = false;
    }
    if (ok && !flash_write_word(FLASH_CALIB_PAGE_ADDR + 12, chk)) {
        ok = false;
    }

    flash_lock();
    __enable_irq();

    return ok;
}

bool flash_load_calib(int32_t *zero_raw, int32_t *span_counts) {
    if (!zero_raw || !span_counts) {
        return false;
    }

    uint32_t magic = *(volatile uint32_t *)(FLASH_CALIB_PAGE_ADDR);
    int32_t zero = *(volatile int32_t *)(FLASH_CALIB_PAGE_ADDR + 4);
    int32_t span = *(volatile int32_t *)(FLASH_CALIB_PAGE_ADDR + 8);
    uint32_t chk = *(volatile uint32_t *)(FLASH_CALIB_PAGE_ADDR + 12);

    if (magic != FLASH_CALIB_MAGIC_KEY) {
        return false;
    }

    if (chk != calc_checksum(magic, zero, span)) {
        return false;
    }

    *zero_raw = zero;
    *span_counts = span;
    return true;
}

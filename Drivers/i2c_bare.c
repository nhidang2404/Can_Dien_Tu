#include "i2c_bare.h" // copy paste toàn bộ nd của file .h vào dòng này

//Khởi tạo I2C1 trên chân PB6 (SCL) và PB7 (SDA)
void i2c1_init(void) {
    //Bật xung nhịp cho Cổng B (Bit 3 - IOPBEN) và Chức năng phụ (Bit 0 - AFIOEN)
    RCC->APB2ENR |= (1U << 3) | (1U << 0);
    // 2. Bật xung nhịp cho bộ I2C1 (Bit 21 - I2C1EN)
    RCC->APB1ENR |= (1U << 21);

    // 2. Cấu hình PB6 (SCL) và PB7 (SDA): Alternate Function Open-Drain, tốc độ 50MHz
    // Mỗi chân chiếm 4 bit trong CRL: MODE = 10 (2MHz), CNF = 11 (AF Open-Drain) -> 0xF
    GPIOB->CRL &= ~((0xF << (6 * 4)) | (0xF << (7 * 4))); //~(1111 1111 (0...0 24 lần) tạo 0x00ffffff nhân với crl lúc reset là 0x44444444 = 0x00444444
    GPIOB->CRL |=  ((0xE << (6 * 4)) | (0xE << (7 * 4))); // ra 0xEE444444

    // 3. Reset ngoại vi I2C1 để xóa các trạng thái treo cũ
    I2C1->CR1 |= (1 << 15);  // Set bit SWRST
    I2C1->CR1 &= ~(1 << 15); // Clear bit SWRST

    // 4. Cấu hình tần số clock APB1 (PCLK1)
    uint32_t pclk1_mhz = 8; //Cài xung hệ thống
    I2C1->CR2 = (pclk1_mhz & I2C_CR2_FREQ);//Điền tần số bus APB1 (8 MHz) vào Bits 5:0 (FREQ[5:0]) của I2C_CR2 với I2C_CR2_FREQ = 0x3F = 0b0011 1111

    // 5. Cấu hình tốc độ 100kHz (Standard Mode): CCR = PCLK1 / (2 * 100kHz)
    I2C1->CCR = (pclk1_mhz * 1000000U) / (2U * 100000U); // Nếu PCLK1 = 8MHz -> CCR = 40

    // 6. Cấu hình thời gian sườn lên tối đa (TRISE = PCLK1_MHz + 1)
    I2C1->TRISE = pclk1_mhz + 1;

    // 7. Bật I2C1
    I2C1->CR1 |= I2C_CR1_PE;
}

/* Hàm gửi mảng dữ liệu qua I2C1 tới địa chỉ slave (addr là địa chỉ 7-bit, ví dụ 0x27) */
bool i2c_write(uint8_t addr, const uint8_t *data, uint16_t len) {
    uint32_t timeout;

    // Chờ bus rảnh (cờ BUSY = 0)
    timeout = 10000;
    while (I2C1->SR2 & I2C_SR2_BUSY) {
        if (--timeout == 0) return false;
    }

    // 1. Tạo điều kiện START
    I2C1->CR1 |= I2C_CR1_START;
    timeout = 10000;
    while (!(I2C1->SR1 & I2C_SR1_SB)) {
        if (--timeout == 0) return false;
    }

    // 2. Gửi địa chỉ Slave (7-bit dịch trái 1 bit + bit 0 là Write)
    I2C1->DR = (addr << 1) | 0x00;
    timeout = 10000;
    while (!(I2C1->SR1 & I2C_SR1_ADDR)) {
        // Kiểm tra lỗi không nhận được ACK (AF - Acknowledge Failure)
        if (I2C1->SR1 & I2C_SR1_AF) {
            I2C1->SR1 = ~I2C_SR1_AF;
            I2C1->CR1 |= I2C_CR1_STOP;
            return false;
        }
        if (--timeout == 0) return false;
    }
    // Đọc SR1 và SR2 để xóa cờ ADDR theo đúng quy trình của STM32
    (void)I2C1->SR1;
    (void)I2C1->SR2;

    // 3. Truyền lần lượt từng byte dữ liệu
    for (uint16_t i = 0; i < len; i++) {
        timeout = 10000;
        while (!(I2C1->SR1 & I2C_SR1_TXE)) {
            if (--timeout == 0) return false;
        }
        I2C1->DR = data[i];
    }
    // Chờ byte cuối cùng truyền hoàn tất (BTF = 1)
    timeout = 10000;
    while (!(I2C1->SR1 & I2C_SR1_BTF)) {
        if (--timeout == 0) return false;
    }

    // 4. Tạo điều kiện STOP
    I2C1->CR1 |= I2C_CR1_STOP;

    return true;
}
uint8_t i2c_scan_first(void) {
    for (uint8_t addr = 0x08; addr < 0x78; addr++) {
        uint8_t dummy = 0x08; // Bật đèn nền
        if (i2c_write(addr, &dummy, 1)) {
            return addr;
        }
    }
    return 0; // Không tìm thấy thiết bị I2C nào phản hồi
}

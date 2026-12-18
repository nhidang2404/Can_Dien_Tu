#include "lcd_i2c.h"
#include "i2c_bare.h"
#include "bsp_timer.h" // Dùng hàm delay của project (ví dụ delay_ms / delay_us)

/* Địa chỉ I2C 7-bit của PCF8574 (thường là 0x27 hoặc 0x3F) */
/* Địa chỉ I2C 7-bit của PCF8574 (tự dò, mặc định 0x27) */
static uint8_t lcd_addr = 0x27;

/* Bit điều khiển trên chip PCF8574 nối với chân LCD */
#define LCD_RS          (1U << 0) // P0: 0 = Lệnh (Command), 1 = Dữ liệu (Data)
#define LCD_RW          (1U << 1) // P1: 0 = Ghi (Write), 1 = Đọc (Read)
#define LCD_EN          (1U << 2) // P2: Xung chốt dữ liệu (Enable)
#define LCD_BACKLIGHT   (1U << 3) // P3: Đèn nền (1 = Bật)

/* Hàm nội bộ: Gửi 4-bit cao (nibble) kèm xung chốt EN qua I2C */
static void lcd_write_nibble(uint8_t nibble, uint8_t rs_flag) {
    uint8_t data = (nibble & 0xF0) | rs_flag | LCD_BACKLIGHT;
    uint8_t seq[2];

    seq[0] = data | LCD_EN;   // Kéo chân EN lên mức 1
    seq[1] = data & ~LCD_EN;  // Kéo chân EN xuống mức 0 để LCD chốt dữ liệu

    i2c_write(lcd_addr, seq, 2);
    delay_us(50);             // Chờ LCD kịp chốt dữ liệu, chống lệch nhịp 4-bit
}

/* Hàm nội bộ: Gửi trọn vẹn 1 byte (tách thành 4-bit cao trước, 4-bit thấp sau) */
static void lcd_send_byte(uint8_t val, uint8_t rs_flag) {
    lcd_write_nibble(val & 0xF0, rs_flag);          // Gửi 4 bit cao
    lcd_write_nibble((val << 4) & 0xF0, rs_flag);   // Gửi 4 bit thấp
}

/* Hàm nội bộ: Gửi mã lệnh điều khiển LCD */
static void lcd_send_cmd(uint8_t cmd) {
    lcd_send_byte(cmd, 0);
}

/* Hàm nội bộ: Gửi 1 ký tự hiển thị ra LCD */
static void lcd_send_data(uint8_t data) {
    lcd_send_byte(data, LCD_RS);
}

/* 1. Khởi tạo LCD1602 chuẩn giao tiếp 4-bit theo datasheet HD44780 */
void lcd_init(void) {
    i2c1_init();       // Đảm bảo I2C1 đã được khởi tạo
    delay_ms(50);      // Chờ nguồn LCD ổn định sau khi cấp điện (>40ms)

    /* Tự động dò địa chỉ I2C của module LCD (0x27, 0x3F, ...) */
    uint8_t found = i2c_scan_first();
    if (found != 0) {
        lcd_addr = found;
    }

    // Chuỗi lệnh "đánh thức" và ép LCD về chế độ 4-bit
    lcd_write_nibble(0x30, 0);
    delay_ms(5);
    lcd_write_nibble(0x30, 0);
    delay_ms(1);
    lcd_write_nibble(0x30, 0);
    delay_ms(1);
    lcd_write_nibble(0x20, 0); // Chuyển chính thức sang giao diện 4-bit
    delay_ms(1);

    // Cấu hình các thông số hoạt động
    lcd_send_cmd(0x28); // Giao tiếp 4-bit, hiển thị 2 dòng, font 5x8
    lcd_send_cmd(0x08); // Tạm tắt hiển thị
    lcd_send_cmd(0x01); // Xóa toàn bộ màn hình
    delay_ms(2);        // Lệnh Clear cần ít nhất 1.52ms để hoàn tất
    lcd_send_cmd(0x06); // Tự động dịch con trỏ sang phải sau mỗi ký tự
    lcd_send_cmd(0x0C); // Bật hiển thị, tắt con trỏ nhấp nháy
}

/* 2. Xóa toàn bộ màn hình */
void lcd_clear(void) {
    lcd_send_cmd(0x01);
    delay_ms(2);
}

/* 3. In chuỗi ký tự lên dòng chỉ định (row = 0 là dòng 1, row = 1 là dòng 2) */
void lcd_print_line(uint8_t row, const char *str) {
    uint8_t addr = (row == 0) ? 0x80 : 0xC0; // Địa chỉ DDRAM đầu dòng 1 (0x80) hoặc dòng 2 (0xC0)
    lcd_send_cmd(addr);

    uint8_t count = 0;
    // In tối đa 16 ký tự cho LCD1602 và tự động điền khoảng trắng xóa ký tự thừa cũ
    while (count < 16) {
        if (*str != '\0') {
            lcd_send_data((uint8_t)(*str));
            str++;
        } else {
            lcd_send_data(' '); // Ghi đè khoảng trắng để không bị dính chữ cũ khi số thay đổi
        }
        count++;
    }
}

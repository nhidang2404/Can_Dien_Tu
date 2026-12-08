#include <stdio.h>
#include <stdbool.h>
#include <stdint.h>

#include "stm32f1xx.h"
#include "bsp_clock.h"
#include "bsp_timer.h"
#include "bsp_gpio.h"
#include "hx711.h"
#include "lcd_i2c.h"
#include "scale_math.h"
#include "flash_store.h"

/* Định nghĩa các trạng thái của Máy trạng thái hữu hạn (FSM) */
typedef enum {
    STATE_RUN = 0,      // Cân ổn định, hiển thị khối lượng
    STATE_MOVING,       // Đang dao động / chưa ổn định
    STATE_CAL_ZERO,     // Hiệu chuẩn bước 1: Lấy điểm 0 (Zero)
    STATE_CAL_SPAN,     // Hiệu chuẩn bước 2: Đặt quả cân chuẩn 500g
    STATE_ERR           // Lỗi cảm biến (HX711 Timeout / mất kết nối)
} scale_state_t;

int main(void) {
    /* 1. Khởi tạo tầng phần cứng nền (BSP) */
    clock_init_hsi8();      // Xung hệ thống HSI 8MHz
    tim2_init_1mhz();       // Timer 2 đếm 1us và cung cấp millis()
    gpio_init();            // Nút nhấn PA2 (Tare), PA5 (Cal), LED PC13, Còi PA3/PA4

    /* 2. Khởi tạo ngoại vi (Drivers) */
    lcd_init();             // LCD1602 qua I2C1 (PB6, PB7)
    lcd_print_line(0, "CAN DIEN TU STM32");
    lcd_print_line(1, "Khoi dong HX711..");

    hx711_init();           // Khởi tạo HX711 (PB0=DOUT, PB1=SCK), chờ 500ms ổn định

    /* 3. Nạp dữ liệu hiệu chuẩn từ Flash (nếu đã từng hiệu chuẩn trước đó) */
    int32_t saved_zero = 0;
    int32_t saved_span = 0;
    if (flash_load_calib(&saved_zero, &saved_span)) {
        scale_set_calib(saved_zero, saved_span);
    }

    scale_state_t state = scale_is_calibrated() ? STATE_MOVING : STATE_CAL_ZERO;
    uint32_t last_lcd_ms = 0;
    uint32_t err_start_ms = 0;
    char line0[17];
    char line1[17];

    /* 4. Vòng lặp chính */
    while (1) {
        uint32_t now = millis();

        /* Chớp LED PC13 mỗi 500ms báo hiệu hệ thống đang sống */
        led_pc13_task();

        /* Đọc dữ liệu từ HX711 (tự động trả về HX711_ERR_TIMEOUT nếu quá 250ms) */
        int32_t raw = 0;
        int hx_status = hx711_read(&raw);

        if (hx_status != HX711_OK) {
            /* Phát hiện lỗi mất kết nối hoặc timeout 250ms từ HX711 */
            if (state != STATE_ERR) {
                state = STATE_ERR;
                err_start_ms = now;
                scale_reset_filter();   // Xóa bộ đệm lọc cũ nhưng giữ nguyên hệ số Calib
                alarm_set(true);        // Bật còi cảnh báo lỗi
            }
        } else {
            /* Đọc thành công -> Nạp mẫu vào bộ lọc trượt */
            scale_add_sample(raw);

            /* Nếu vừa phục hồi từ trạng thái lỗi */
            if (state == STATE_ERR) {
                alarm_set(false);
                state = scale_is_calibrated() ? STATE_MOVING : STATE_CAL_ZERO;
            }
        }

        /* Đọc sự kiện nút nhấn (đã chống dội 30ms trong bsp_gpio.c) */
        bool tare_pressed = button_tare_event();    // Nhấn nhả nút PA2
        bool cal_held     = button_cal_event();     // Nhấn giữ nút PA5 đủ 3 giây

        /* Nhấn giữ nút CAL 3s ở bất kỳ trạng thái hoạt động nào để vào chế độ hiệu chuẩn */
        if (cal_held && state != STATE_ERR) {
            alarm_set(false);
            state = STATE_CAL_ZERO;
        }

        /* Xử lý chuyển trạng thái FSM */
        switch (state) {
            case STATE_ERR:
                /* Chờ tự động phục hồi ở lần đọc HX711 tiếp theo */
                break;

            case STATE_CAL_ZERO:
                /* Chờ người dùng lấy hết vật khỏi đĩa cân và bấm nút TARE (PA2) để xác nhận điểm 0 */
                if (tare_pressed) {
                    if (scale_calib_set_zero()) {
                        state = STATE_CAL_SPAN;
                    }
                }
                break;

            case STATE_CAL_SPAN:
                /* Chờ người dùng đặt quả cân chuẩn (500g) lên đĩa và bấm nút TARE (PA2) để chốt Span */
                if (tare_pressed) {
                    if (scale_calib_set_span(SCALE_CAL_WEIGHT_G)) {
                        int32_t z = 0, s = 0;
                        scale_get_calib(&z, &s);
                        flash_save_calib(z, s);     // Lưu vĩnh viễn vào trang cuối Flash
                        state = STATE_MOVING;
                    }
                }
                break;

            case STATE_MOVING:
            case STATE_RUN:
                /* Xử lý trừ bì (Tare) khi bấm nút PA2 */
                if (tare_pressed) {
                    scale_tare();
                }

                /* Cập nhật trạng thái ổn định hay đang dao động */
                if (scale_is_stable()) {
                    state = STATE_RUN;
                } else {
                    state = STATE_MOVING;
                }

                /* Bật/tắt còi cảnh báo khi quá tải (> 1000g) */
                if (scale_is_overload()) {
                    alarm_set(true);
                } else {
                    alarm_set(false);
                }
                break;
        }

        /* Cập nhật màn hình LCD mỗi 200ms để số hiển thị mượt, không bị nháy */
        if (now - last_lcd_ms >= 200U) {
            last_lcd_ms = now;

            switch (state) {
                case STATE_ERR:
                    snprintf(line0, sizeof(line0), "LOI CAM BIEN!   ");
                    snprintf(line1, sizeof(line1), "Timeout %lus", (unsigned long)((now - err_start_ms) / 1000U));
                    break;

                case STATE_CAL_ZERO:
                    snprintf(line0, sizeof(line0), "CAL 1: DE TRONG ");
                    snprintf(line1, sizeof(line1), "Bam TARE lay 0  ");
                    break;

                case STATE_CAL_SPAN:
                    snprintf(line0, sizeof(line0), "CAL 2: DAT %dg ", SCALE_CAL_WEIGHT_G);
                    snprintf(line1, sizeof(line1), "Bam TARE luu    ");
                    break;

                case STATE_MOVING:
                case STATE_RUN:
                    if (scale_is_overload()) {
                        snprintf(line0, sizeof(line0), "CANH BAO QUA TAI");
                        snprintf(line1, sizeof(line1), "Max: %d g", SCALE_MAX_G);
                    } else {
                        int32_t net_g = scale_get_net_g();
                        const char *status_tag = (state == STATE_RUN) ? "[OK]" : "[~~]";
                        snprintf(line0, sizeof(line0), "KL: %ld g %s", (long)net_g, status_tag);
                        snprintf(line1, sizeof(line1), "Tare:PA2 Cal:PA5");
                    }
                    break;
            }

            lcd_print_line(0, line0);
            lcd_print_line(1, line1);
        }
    }
}

#ifndef SCALE_MATH_H
#define SCALE_MATH_H

#include <stdint.h>
#include <stdbool.h>

#define SCALE_CAL_WEIGHT_G   500
#define SCALE_TARE_MAX_G     400
#ifndef SCALE_MAX_G
#define SCALE_MAX_G          1000 /* provisional; verify load cell capacity */
#endif
#define SCALE_WINDOW         5
#define SCALE_STABLE_G       2
#define SCALE_CAL_STABLE_COUNTS 1000 /* provisional raw calibration tolerance */
#define SCALE_MIN_SPAN_COUNTS   1000

/* All mass getters return signed, rounded integer grams. */
void scale_add_sample(int32_t raw);
int32_t scale_get_gross_g(void);
int32_t scale_get_net_g(void);
bool scale_is_stable(void);
bool scale_is_overload(void);
bool scale_tare(void);

bool scale_calib_set_zero(void);
bool scale_calib_set_span(int32_t known_weight_g);
/* Stored span = signed ADC counts corresponding to SCALE_CAL_WEIGHT_G. */
void scale_get_calib(int32_t *zero_raw, int32_t *span_counts);
void scale_set_calib(int32_t zero_raw, int32_t span_counts);

/* Extra API for FSM; check validity before displaying/using weight. */
bool scale_is_calibrated(void);
bool scale_has_sample(void);
void scale_reset_filter(void); /* call on HX711 error; retains tare/calibration */

#endif

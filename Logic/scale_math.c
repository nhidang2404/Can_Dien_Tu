#include "scale_math.h"
#include <limits.h>

#define ADC_MIN (-8388608L)
#define ADC_MAX 8388607L
#define ADC_RANGE 16777215L

static int32_t samples[SCALE_WINDOW];
static unsigned count, index_next;
static int32_t zero_counts, span_counts, tare_g, pending_zero;
static bool pending, saturated;

static int64_t abs64(int64_t x) { return x < 0 ? -x : x; }
static bool raw_valid(int32_t x) { return x > ADC_MIN && x < ADC_MAX; }
static bool valid_span(int64_t x)
{
    return abs64(x) >= SCALE_MIN_SPAN_COUNTS && abs64(x) <= ADC_RANGE;
}

/* Nearest integer, ties away from zero; denominator may be negative. */
static int32_t rounded_div(int64_t n, int64_t d)
{
    if (d < 0) { d = -d; n = -n; }
    int64_t q = (n >= 0) ? (n + d/2) / d : (n - d/2) / d;
    if (q > INT32_MAX) return INT32_MAX;
    if (q < INT32_MIN) return INT32_MIN;
    return (int32_t)q;
}

static int32_t median(void)
{
    int32_t a[SCALE_WINDOW];
    for (unsigned i = 0; i < count; ++i) {
        unsigned j = i;
        while (j && a[j-1] > samples[i]) { a[j] = a[j-1]; --j; }
        a[j] = samples[i];
    }
    if (!count) return 0;
    if (count % 2U) return a[count/2U];
    return (int32_t)(((int64_t)a[count/2U-1U] + a[count/2U]) / 2);
}

static int64_t spread(void)
{
    if (!count) return 0;
    int32_t lo = samples[0], hi = samples[0];
    for (unsigned i = 1; i < count; ++i) {
        if (samples[i] < lo) lo = samples[i];
        if (samples[i] > hi) hi = samples[i];
    }
    return (int64_t)hi - lo;
}

static int32_t to_grams(int32_t raw)
{
    return rounded_div(((int64_t)raw - zero_counts) * SCALE_CAL_WEIGHT_G, span_counts);
}

void scale_reset_filter(void)
{
    count = index_next = 0;
    saturated = false;
    pending = false; /* a timeout invalidates an in-progress calibration */
}

bool scale_has_sample(void) { return count != 0 && !saturated; }
bool scale_is_calibrated(void) { return valid_span(span_counts); }

void scale_add_sample(int32_t raw)
{
    if (!raw_valid(raw)) {
        scale_reset_filter();
        saturated = true;
        return;
    }
    saturated = false;
    samples[index_next] = raw;
    index_next = (index_next + 1U) % SCALE_WINDOW;
    if (count < SCALE_WINDOW) ++count;
}

int32_t scale_get_gross_g(void)
{
    return scale_has_sample() && scale_is_calibrated() ? to_grams(median()) : 0;
}

int32_t scale_get_net_g(void)
{
    return scale_has_sample() && scale_is_calibrated() ? scale_get_gross_g() - tare_g : 0;
}

bool scale_is_stable(void)
{
    if (count != SCALE_WINDOW || !scale_is_calibrated() || saturated) return false;
    return spread() * SCALE_CAL_WEIGHT_G <= abs64(span_counts) * SCALE_STABLE_G;
}

bool scale_is_overload(void)
{
    if (saturated) return true;
    if (!scale_has_sample() || !scale_is_calibrated()) return false;
    /* Use unrounded GROSS and most recent reading for prompt response.
       Also check median to avoid releasing alarm on one low outlier. */
    unsigned latest = (index_next + SCALE_WINDOW - 1U) % SCALE_WINDOW;
    int64_t a = ((int64_t)samples[latest] - zero_counts) * SCALE_CAL_WEIGHT_G;
    int64_t b = ((int64_t)median() - zero_counts) * SCALE_CAL_WEIGHT_G;
    if (span_counts < 0) { a = -a; b = -b; }
    int64_t limit = abs64(span_counts) * SCALE_MAX_G;
    return a > limit || b > limit;
}

bool scale_tare(void)
{
    if (!scale_is_stable() || scale_is_overload()) return false;
    int32_t gross = scale_get_gross_g();
    int64_t n = ((int64_t)median() - zero_counts) * SCALE_CAL_WEIGHT_G;
    if (span_counts < 0) n = -n;
    if (n < 0 || n > abs64(span_counts) * SCALE_TARE_MAX_G) return false;
    tare_g = gross;
    return true;
}

static bool calibration_window_ok(void)
{
    return count == SCALE_WINDOW && !saturated && spread() <= SCALE_CAL_STABLE_COUNTS;
}

bool scale_calib_set_zero(void)
{
    if (!calibration_window_ok()) return false;
    pending_zero = median();
    pending = true;
    /* Require an entirely fresh window after placing reference weight. */
    count = index_next = 0;
    return true;
}

bool scale_calib_set_span(int32_t known_weight_g)
{
    if (!pending || !calibration_window_ok() || known_weight_g <= 0 || known_weight_g > SCALE_MAX_G)
        return false;
    int64_t delta = (int64_t)median() - pending_zero;
    if (!valid_span(delta)) return false;
    int32_t normalized = rounded_div(delta * SCALE_CAL_WEIGHT_G, known_weight_g);
    if (!valid_span(normalized)) return false;
    zero_counts = pending_zero;
    span_counts = normalized;
    tare_g = 0;
    pending = false;
    return true;
}

void scale_get_calib(int32_t *zero_raw, int32_t *span_out)
{
    if (zero_raw) *zero_raw = zero_counts;
    if (span_out) *span_out = span_counts;
}

void scale_set_calib(int32_t zero_raw, int32_t span_in)
{
    if (raw_valid(zero_raw) && valid_span(span_in)) {
        zero_counts = zero_raw;
        span_counts = span_in;
    } else {
        zero_counts = span_counts = 0;
    }
    tare_g = 0;
    scale_reset_filter();
}

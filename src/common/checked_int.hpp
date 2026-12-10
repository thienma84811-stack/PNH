#pragma once

#include <cstdint>
#include <limits>

namespace pnh {

inline bool checked_add_int64(int64_t a, int64_t b, int64_t& out) {
    if ((b > 0 && a > std::numeric_limits<int64_t>::max() - b) ||
        (b < 0 && a < std::numeric_limits<int64_t>::min() - b)) return false;
    out = a + b;
    return true;
}

inline bool checked_sub_int64(int64_t a, int64_t b, int64_t& out) {
    if ((b < 0 && a > std::numeric_limits<int64_t>::max() + b) ||
        (b > 0 && a < std::numeric_limits<int64_t>::min() + b)) return false;
    out = a - b;
    return true;
}

inline bool checked_mul_int64(int64_t a, int64_t b, int64_t& out) {
    if (a == 0 || b == 0) { out = 0; return true; }
    const int64_t min = std::numeric_limits<int64_t>::min();
    const int64_t max = std::numeric_limits<int64_t>::max();
    if ((a == -1 && b == min) || (b == -1 && a == min)) return false;
    if (a > 0) {
        if ((b > 0 && a > max / b) || (b < 0 && b < min / a)) return false;
    } else {
        if ((b > 0 && a < min / b) || (b < 0 && a < max / b)) return false;
    }
    out = a * b;
    return true;
}

inline bool checked_div_int64(int64_t a, int64_t b, int64_t& out) {
    if (b == 0 || (a == std::numeric_limits<int64_t>::min() && b == -1)) return false;
    out = a / b;
    return true;
}

inline bool checked_mod_int64(int64_t a, int64_t b, int64_t& out) {
    if (b == 0 || (a == std::numeric_limits<int64_t>::min() && b == -1)) return false;
    out = a % b;
    return true;
}

inline bool checked_neg_int64(int64_t value, int64_t& out) {
    if (value == std::numeric_limits<int64_t>::min()) return false;
    out = -value;
    return true;
}

inline bool checked_abs_int64(int64_t value, int64_t& out) {
    return value < 0 ? checked_neg_int64(value, out) : (out = value, true);
}

inline bool checked_double_to_int64(double value, int64_t& out) {
    // The upper bound is exclusive because INT64_MAX rounds to 2^63 as a double.
    constexpr double upper_exclusive = 9223372036854775808.0;
    constexpr double lower_inclusive = -9223372036854775808.0;
    if (!(value >= lower_inclusive && value < upper_exclusive)) return false;
    out = static_cast<int64_t>(value);
    return true;
}

} // namespace pnh

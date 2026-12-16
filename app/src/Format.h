#pragma once
// Short numbers: 950 -> "950", 25190 -> "25.1k", 1250000 -> "1.2M". Always rounded down, so that
// the gold never looks like enough for a price when it is not.
#include <td/String.h>
#include <cmath>

// trim: "125k" instead of "125.0k" (for prices and other fixed numbers)
inline td::String compact(double v, bool trim = false)
{
    td::String s;
    const char* sign = v < 0 ? "-" : "";
    v = std::floor(std::abs(v));
    if (v < 1000) { s.format("%s%.0f", sign, v); return s; }
    const bool m = v >= 1e6;
    const double x = std::floor(v / (m ? 1e5 : 1e2)) / 10;
    if (trim && x == std::floor(x)) s.format("%s%.0f%s", sign, x, m ? "M" : "k");
    else s.format("%s%.1f%s", sign, x, m ? "M" : "k");
    return s;
}

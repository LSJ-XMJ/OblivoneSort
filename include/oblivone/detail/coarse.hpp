#ifndef OBLIVONE_DETAIL_COARSE_HPP
#define OBLIVONE_DETAIL_COARSE_HPP

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cmath>

namespace oblivone {
namespace detail {

inline std::size_t automatic_coarse_buckets(std::size_t n) {
    return (std::max)(std::size_t(512),
                      (std::min)(std::size_t(1024), n / 8000));
}

inline std::size_t automatic_local_buckets(std::size_t n) {
    if (n <= 3000000) return 1024;
    if (n <= 15000000) return 2048;
    return 4096;
}

struct value_bucket_map {
    bool enabled = false;
    double minimum = 0.0;
    double maximum = 0.0;
    double scale = 1.0;
    std::size_t buckets = 1;

    std::size_t index(double value) const {
        const double x = (value - minimum) * scale;
        // Clamp both tails before conversion. Unordered (NaN) goes last.
        if (!(x < static_cast<double>(buckets))) return buckets - 1;
        // All distributed ranges fit uint32_t. Avoid a 64-bit unsigned
        // floating conversion on the hot path.
        return x > 0.0 ? static_cast<std::uint32_t>(x) : 0;
    }
};

inline value_bucket_map make_value_bucket_map(double minimum, double maximum,
                                              std::size_t buckets) {
    value_bucket_map map;
    if (!(maximum > minimum) || buckets < 2) return map;
    const double span = maximum - minimum;
    if (!std::isfinite(span)) return map;
    const double scale = static_cast<double>(buckets) / span;
    if (!(scale > 0.0) || !std::isfinite(scale)) return map;
    map.enabled = true;
    map.minimum = minimum;
    map.maximum = maximum;
    map.buckets = buckets;
    map.scale = scale;
    return map;
}

}  // namespace detail
}  // namespace oblivone

#endif  // OBLIVONE_DETAIL_COARSE_HPP

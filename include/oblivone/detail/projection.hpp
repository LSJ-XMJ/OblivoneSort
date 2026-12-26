#ifndef OBLIVONE_DETAIL_PROJECTION_HPP
#define OBLIVONE_DETAIL_PROJECTION_HPP

#include "coarse.hpp"
#include "key.hpp"
#include "../options.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <type_traits>

namespace oblivone {
namespace detail {

// Positions must be monotone. Only complete key bounds certify exactness.
struct projection {
    std::size_t slots = 1;
    value_bucket_map values;
    value_bucket_map upper;
    double split = 0;
    std::uint64_t minimum = 0;
    std::uint64_t span = 0;
    double scale = 0;
    bool exact = false;
    bool constant = false;

    std::size_t from_key(std::uint64_t k) const {
        const std::uint64_t delta = k - minimum;
        if (exact) return static_cast<std::size_t>(delta);
        const auto x = static_cast<std::uint32_t>(static_cast<double>(delta) * scale);
        return x < slots ? x : slots - 1;
    }
};

inline std::size_t candidate_slots(std::size_t n, const options& opt) {
    const auto limit = (std::max)(std::size_t(1), opt.bucket_limit);
    const auto load = opt.slot_load ? opt.slot_load : std::size_t(4);
    auto target = 1 + (n - 1) / load;
    if (!opt.slot_load) target = (std::min)(target, std::size_t(1024));
    return (std::min)(target, limit);
}

inline constexpr std::size_t local_slot_limit = 4096;

// Limit the number of simultaneous write streams for 32-bit integers.
// Local passes can afford a denser table while their slices are small.
template<class T, class Key>
std::size_t range_slots(std::size_t n, int depth, const options& opt) {
    if constexpr (std::is_same<Key, native_key>::value) {
        if (!opt.slot_load) {
            if (depth) return (std::min)({n, opt.bucket_limit, local_slot_limit});
            if constexpr (std::is_integral<T>::value && sizeof(T) == 4)
                return (std::min)(candidate_slots(n, opt), std::size_t(512));
        }
    }
    return candidate_slots(n, opt);
}

// One point per stratum. Vary its offset to avoid locking onto one
// residue of a periodic input (for example alternating clusters).
template<class T, class Fn>
void sample_strata(const T* data, std::size_t n, std::size_t step, Fn fn) {
    std::uint32_t frac = 0x80000000u;
    for (std::size_t base = 0; base <= n - step; base += step) {
        const auto offset = (std::uint64_t(frac) * step) >> 32;
        if (!fn(static_cast<double>(data[base + static_cast<std::size_t>(offset)]))) break;
        frac += 0x9e3779b9u;
    }
}

// Clamp both tails, including unseen extremes, to the end groups.
template<class T>
value_bucket_map float_projection(const T* data, std::size_t n,
                                  std::size_t slots, std::size_t samples) {
    const auto step = samples ? (std::max)(std::size_t(1), n / samples) : 1;
    double lo = (std::numeric_limits<double>::infinity)(), hi = -lo;
    if (step > 1 && samples >= 64) {
        double second_lo = lo, second_hi = hi;
        sample_strata(data, n, step, [&](double x) {
            if (x < lo) { second_lo = lo; lo = x; }
            else if (x < second_lo) second_lo = x;
            if (x > hi) { second_hi = hi; hi = x; }
            else if (x > second_hi) second_hi = x;
            return true;
        });
        if (second_lo < second_hi) { lo = second_lo; hi = second_hi; }
    } else {
        for (std::uint64_t i = step / 2; i < n; i += step) {
            const double x = data[static_cast<std::size_t>(i)];
            if (x < lo) lo = x;
            if (x > hi) hi = x;
        }
    }
    return make_value_bucket_map(lo, hi, slots);
}

// If a wide middle region is empty, two linear pieces can
// avoid allocating almost all positions to the empty gap. Every value,
// including one inside an unseen gap, still has a unique monotone route.
template<class T>
void split_gap(projection& p, const T* data, std::size_t n, std::size_t samples) {
    if (n < 65536 || samples < 64 || n / samples < 2 || p.slots < 8) return;
    const auto lo = p.values.minimum;
    const auto hi = p.values.maximum;
    const auto width = hi - lo;
    const auto mid = lo + width * .5;
    double last = lo, first = hi;
    std::size_t left = 0, right = 0;
    sample_strata(data, n, n / samples, [&](double x) {
        if (x < mid) {
            ++left;
            if (x > last) last = x;
        } else if (x >= mid) {
            ++right;
            if (x < first) first = x;
        }
        return first - last > width * .75;
    });
    if (first - last <= width * .75 || left < 8 || right < 8) return;
    const auto count = static_cast<std::size_t>(std::uint64_t(p.slots) * left / (left + right));
    const auto a = make_value_bucket_map(lo, last, count);
    const auto b = make_value_bucket_map(first, hi, p.slots - count);
    if (a.enabled && b.enabled) {
        p.values = a;
        p.upper = b;
        p.split = mid;
    }
}

template<class T, class Key>
projection value_projection(const T* data, std::size_t n, std::size_t slots,
                            std::size_t samples) {
    projection out;
    out.slots = slots;
    if constexpr (std::is_same<Key, native_key>::value &&
                  std::is_floating_point<T>::value) {
        out.values = float_projection(data, n, slots, samples);
        if (out.values.enabled) split_gap(out, data, n, samples);
    }
    return out;
}

struct key_bounds {
    std::uint64_t lo, hi;
};

template<class T, class Key>
key_bounds measure_keys(const T* data, std::size_t n, const Key& key) {
    auto lo = key(data[0]);
    auto hi = lo;
    for (std::size_t i = 1; i < n; ++i) {
        const auto k = key(data[i]);
        lo = (std::min)(lo, k);
        hi = (std::max)(hi, k);
    }
    return {lo, hi};
}

inline projection key_projection(key_bounds range, std::size_t n,
                                 std::size_t slots, std::size_t exact_limit) {
    const auto lo = range.lo, hi = range.hi;
    projection out;
    out.slots = slots;
    out.minimum = lo;
    if (lo == hi) {
        out.constant = true;
        return out;
    }
    const std::uint64_t span = hi - lo;
    out.span = span;
    if (span < (std::min)(exact_limit, n)) {
        out.slots = static_cast<std::size_t>(span) + 1;
        out.exact = true;
    } else {
        out.scale = static_cast<double>(slots) / static_cast<double>(span);
    }
    return out;
}

template<class T, class Key>
projection make_projection(const T* data, std::size_t n, const Key& key,
                           std::size_t slots, std::size_t exact_limit,
                           std::size_t samples) {
    auto p = value_projection<T, Key>(data, n, slots, samples);
    if (p.values.enabled) return p;
    return key_projection(measure_keys(data, n, key), n, slots, exact_limit);
}

// Choose once per pass, including when the supplied key projects arithmetic T.
template<class T, class Key, class Fn>
void with_index(const projection& p, const Key& key, Fn fn) {
    if constexpr (std::is_same<Key, native_key>::value &&
                  std::is_floating_point<T>::value) {
        if (p.upper.enabled) {
            fn([&](const T& x) {
                return x < p.split ? p.values.index(x) : p.values.buckets + p.upper.index(x);
            });
            return;
        }
        if (p.values.enabled) {
            fn([&](const T& x) { return p.values.index(x); });
            return;
        }
    }
    if constexpr (std::is_same<Key, native_key>::value &&
                  std::is_integral<T>::value && sizeof(T) <= 4) {
        if (!p.exact) {
            // For 0 <= d <= span, d * mul < slots * 2^32. Since a
            // distributed range has at most UINT32_MAX elements, the
            // product fits in uint64_t and its high half is a valid slot.
            const auto mul = (std::uint64_t(p.slots) << 32) / (p.span + 1);
            fn([&](const T& x) {
                return static_cast<std::uint32_t>(((key(x) - p.minimum) * mul) >> 32);
            });
            return;
        }
    }
    fn([&](const T& x) { return p.from_key(key(x)); });
}

// Invert the default integer key only for occupied positions. No signed
// overflow, including INT64_MIN. Never reconstruct floats or user records.
template<class T>
T integer_at(std::uint64_t k) {
    static_assert(std::is_integral<T>::value, "integer projection only");
    if constexpr (std::is_signed<T>::value) {
        constexpr auto sign = std::uint64_t(1) << 63;
        if (k < sign)
            return static_cast<T>((std::numeric_limits<std::int64_t>::min)() +
                                  static_cast<std::int64_t>(k));
        return static_cast<T>(k - sign);
    } else {
        return static_cast<T>(k);
    }
}

// Counts become next free positions. After scatter, the same cells hold
// exclusive ends, including zero-width groups for empty positions.
inline void correct_positions(std::uint32_t* row, std::size_t slots) {
    std::uint32_t next = 0;
    for (std::size_t b = 0; b < slots; ++b) {
        const auto count = row[b];
        row[b] = next;
        next += count;
    }
}

}  // namespace detail
}  // namespace oblivone
#endif

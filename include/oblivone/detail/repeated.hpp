#ifndef OBLIVONE_DETAIL_REPEATED_HPP
#define OBLIVONE_DETAIL_REPEATED_HPP

#include "projection.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>

namespace oblivone {
namespace detail {

// For a small floating-point alphabet, count exact representations.
// A bounded number of unsampled finite values are kept individually.
// Commit only after every input has been accounted for.
template<class T>
struct repeated_values {
    static constexpr std::size_t capacity = 256;
    struct row {
        std::uint32_t counts[capacity]{};
        std::array<T, 16> extra{};
        std::size_t used = 0;
    };
    value_bucket_map map;
    T values[capacity];

    bool build(const T* a, std::size_t n, std::size_t limit, std::size_t samples) {
        if (n < 512 || samples < 128 || limit < 2) return false;
        T sample[16];
        std::size_t used = 0;
        sample_strata(a, n, n / 128, [&](double x) {
            if (!std::isfinite(x)) { used = 16; return false; }
            for (std::size_t j = 0; j < used; ++j)
                if (sample[j] == x) return true;
            sample[used++] = static_cast<T>(x);
            return used < 16;
        });
        if (used < 2 || used == 16) return false;
        const auto bounds = std::minmax_element(sample, sample + used);
        map = make_value_bucket_map(*bounds.first, *bounds.second, (std::min)(limit, capacity));
        if (!map.enabled) return false;
        // Unused slots contain the minimum, which maps to a different slot.
        std::fill_n(values, map.buckets, *bounds.first);
        for (std::size_t j = 0; j < used; ++j) values[map.index(sample[j])] = sample[j];
        for (std::size_t j = 0; j < used; ++j)
            if (values[map.index(sample[j])] != sample[j]) return false;
        return true;
    }

    bool count(const T* a, std::size_t n, row& r) const {
        for (std::size_t i = 0; i < n; ++i) {
            const auto b = map.index(a[i]);
            if (std::memcmp(values + b, a + i, sizeof(T)) == 0) {
                ++r.counts[b];
            } else {
                // Includes the other sign of zero. Preserve its own bits.
                if (r.used == r.extra.size() || !std::isfinite(a[i])) return false;
                r.extra[r.used++] = a[i];
            }
        }
        return true;
    }

    struct group { T value; std::uint32_t count; };
    std::array<group, 32> groups;
    std::size_t size = 0;

    bool reduce(const row* rows, std::size_t threads) {
        size = 0;
        // A successful build admits at most 15 distinct sampled values.
        for (std::size_t b = 0; b < map.buckets; ++b) {
            std::uint32_t total = 0;
            for (std::size_t t = 0; t < threads; ++t) total += rows[t].counts[b];
            if (total) groups[size++] = {values[b], total};
        }
        const auto known = size;
        for (std::size_t t = 0; t < threads; ++t) {
            if (size + rows[t].used > groups.size()) return false;
            for (std::size_t i = 0; i < rows[t].used; ++i)
                groups[size++] = {rows[t].extra[i], 1};
        }
        if (size != known)
            std::sort(groups.begin(), groups.begin() + size,
                      [](const group& x, const group& y) { return x.value < y.value; });
        return true;
    }

    // Each worker owns one disjoint output interval, including when nearly
    // the entire array has the same value.
    void write(T* a, std::size_t lo, std::size_t hi) const {
        std::size_t end = 0;
        for (std::size_t i = 0; i < size && lo < hi; ++i) {
            end += groups[i].count;
            if (end <= lo) continue;
            const auto stop = (std::min)(hi, end);
            std::fill(a + lo, a + stop, groups[i].value);
            lo = stop;
        }
    }
};

// Validate the whole slice before emitting any values. The output may
// coincide with the input or occupy its matching scratch slice.
template<class T>
bool emit_repeated(const T* input, T* output, std::size_t n, const options& opt) {
    repeated_values<T> dict;
    if (!dict.build(input, n, opt.bucket_limit, opt.sample_size)) return false;
    typename repeated_values<T>::row counts{};
    if (!dict.count(input, n, counts) || !dict.reduce(&counts, 1)) return false;
    dict.write(output, 0, n);
    return true;
}

}  // namespace detail
}  // namespace oblivone

#endif  // OBLIVONE_DETAIL_REPEATED_HPP

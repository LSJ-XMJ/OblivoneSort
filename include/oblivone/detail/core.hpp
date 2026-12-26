#ifndef OBLIVONE_DETAIL_CORE_HPP
#define OBLIVONE_DETAIL_CORE_HPP

#include "projection.hpp"
#include "repeated.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <utility>
#include <vector>

namespace oblivone {
namespace detail {

template <class T, class Less>
void sort2_less(T* a, const Less& less) {
    if (less(a[1], a[0])) std::swap(a[0], a[1]);
}

template <class T, class Less>
void sort3_less(T* a, const Less& less) {
    if (less(a[1], a[0])) std::swap(a[0], a[1]);
    if (less(a[2], a[1])) std::swap(a[1], a[2]);
    if (less(a[1], a[0])) std::swap(a[0], a[1]);
}

// 带预算的插入排序。
// true 表示预算内完成；false 表示预算耗尽，但元素已经全部放回数组。
template <class T, class Less>
bool budgeted_insertion(T* first, std::size_t n, const Less& less,
                        std::size_t budget) {
    std::size_t moves = 0;
    for (std::size_t i = 1; i < n; ++i) {
        T value = std::move(first[i]);
        std::size_t j = i;
        while (j > 0 && less(value, first[j - 1])) {
            if (moves >= budget) {
                first[j] = std::move(value);
                return false;
            }
            first[j] = std::move(first[j - 1]);
            ++moves;
            --j;
        }
        first[j] = std::move(value);
    }
    return true;
}

template<class T, class Less>
void finish_small(T* data, std::size_t n, const Less& less) {
    if (n == 2) sort2_less(data, less);
    else if (n == 3) sort3_less(data, less);
    else {
        for (std::size_t i = 1; i < n; ++i) {
            T x = std::move(data[i]);
            std::size_t j = i;
            while (j && less(x, data[j - 1])) {
                data[j] = std::move(data[j - 1]);
                --j;
            }
            data[j] = std::move(x);
        }
    }
}

// Return the maximal monotone prefix without changing the input. Delay
// deciding the direction over equal elements (including NaNs and +/-0).
template<class T, class Less>
std::size_t run_length(const T* a, std::size_t n, const Less& less, bool& desc) {
    desc = false;
    std::size_t i = 1;
    for (; i < n; ++i) {
        if (less(a[i], a[i - 1])) {
            desc = true;
            for (++i; i < n && !less(a[i - 1], a[i]); ++i) {}
            break;
        }
        if (less(a[i - 1], a[i])) {
            for (++i; i < n && !less(a[i], a[i - 1]); ++i) {}
            break;
        }
    }
    return i;
}

template<class T, class Less>
bool already_ordered(T* a, std::size_t m, const Less& less) {
    bool desc;
    if (run_length(a, m, less, desc) != m) return false;
    if (desc) std::reverse(a, a + m);
    return true;
}

// A local 32-bit integer range with a span below 2^24 needs at most
// three digits. Count all digits in one pass, then scatter from the least
// significant digit upwards. Each scatter preserves the previous order.
template<class T>
void sort_local_bytes(T* a, T* other, std::size_t n, std::uint64_t minimum) {
    const auto delta = [minimum](T x) {
        return static_cast<std::uint32_t>(native_key{}(x) - minimum);
    };
    std::uint32_t low[256]{}, mid[256]{}, high[256]{};
    for (std::size_t i = 0; i < n; ++i) {
        const auto d = delta(a[i]);
        ++low[d & 255u];
        ++mid[(d >> 8) & 255u];
        ++high[d >> 16];
    }
    correct_positions(low, 256);
    correct_positions(mid, 256);
    correct_positions(high, 256);
    for (std::size_t i = 0; i < n; ++i) other[low[delta(a[i]) & 255u]++] = a[i];
    for (std::size_t i = 0; i < n; ++i) a[mid[(delta(other[i]) >> 8) & 255u]++] = other[i];
    for (std::size_t i = 0; i < n; ++i) other[high[delta(a[i]) >> 16]++] = a[i];
}

// At entry a holds the input. At exit the sorted range is in other if
// to_other, otherwise in a. Every child owns the same slice of BOTH arrays.
// A second scatter therefore writes straight into the required output.
template <class T, class Key, class Less, class Fallback>
void rank_range(T* a, T* other, bool to_other, std::size_t m, int depth,
                const Key& key, const Less& less, Fallback& fallback,
                const options& opt, std::uint16_t* cache) {
    const auto finish = [&] {
        if (to_other) std::copy_n(a, m, other);
    };
    if (m < 2) return finish();
    if (depth && opt.scan_threshold && m > opt.scan_threshold) {
        if (already_ordered(a, m, less) ||
            budgeted_insertion(a, m, less, (std::min)(m / 8, std::size_t(64))))
            return finish();
    }
    const auto slots = range_slots<T, Key>(m, depth, opt);
    if (m < opt.small_sort || depth >= opt.max_depth || slots < 2) {
        fallback(a, a + m, less);
        return finish();
    }
    if constexpr (std::is_same<Key, native_key>::value && std::is_floating_point<T>::value) {
        // Local grouping can expose a small alphabet even when the input
        // as a whole has many distinct values.
        if (depth && m >= 512 && (a[0] == a[1] || a[0] == a[2] || a[1] == a[2]) &&
            emit_repeated(a, to_other ? other : a, m, opt)) return;
    }
    const auto p = make_projection(a, m, key, slots, opt.bucket_limit, opt.sample_size);
    if (p.constant) return finish();

    if constexpr (std::is_same<Key, native_key>::value &&
                  std::is_integral<T>::value && sizeof(T) == 4) {
        if (depth && !opt.slot_load && opt.bucket_limit >= 256 && m >= 512 &&
            !p.exact && p.span >= 65536 && p.span < (1u << 24)) {
            sort_local_bytes(a, other, m, p.minimum);
            if (!to_other) std::copy_n(other, m, a);
            return;
        }
    }

    std::uint32_t local[256];
    std::unique_ptr<std::uint32_t[]> heap;
    if (p.slots > 256) heap.reset(new std::uint32_t[p.slots]);
    auto* row = heap ? heap.get() : local;
    std::fill_n(row, p.slots, 0u);
    if (p.slots > 65536) cache = nullptr;
    if constexpr (std::is_same<Key, native_key>::value && std::is_integral<T>::value) {
        if (p.exact) {
            for (std::size_t i = 0; i < m; ++i)
                ++row[static_cast<std::size_t>(key(a[i]) - p.minimum)];
            auto* out = to_other ? other : a;
            for (std::size_t b = 0; b < p.slots; ++b) {
                if (row[b]) out = std::fill_n(out, row[b], integer_at<T>(p.minimum + b));
            }
            return;
        }
    }
    bool bijective = false;
    with_index<T>(p, key, [&](auto index) {
        if (cache) {
            for (std::size_t i = 0; i < m; ++i) {
                const auto b = index(a[i]);
                cache[i] = static_cast<std::uint16_t>(b);
                ++row[b];
            }
        } else {
            for (std::size_t i = 0; i < m; ++i) ++row[index(a[i])];
        }
        // A bijection certifies final ranks without any correction pass.
        if (p.slots == m &&
            std::all_of(row, row + m, [](std::uint32_t c) { return c == 1; })) {
            bijective = true;
            for (std::size_t i = 0; i < m; ++i)
                other[cache ? cache[i] : index(a[i])] = a[i];
            return;
        }
        correct_positions(row, p.slots);
        if (cache) {
            for (std::size_t i = 0; i < m; ++i) other[row[cache[i]]++] = a[i];
        } else {
            for (std::size_t i = 0; i < m; ++i) other[row[index(a[i])]++] = a[i];
        }
    });

    // Equal keys occupy contiguous positions. Preserve every original payload.
    if (p.exact || bijective) {
        if (!to_other) std::copy_n(other, m, a);
        return;
    }
    // Adjacent small groups are already ordered relative to one another.
    // A single insertion pass cannot move an element across their boundaries.
    const auto cutoff = (std::max)(opt.leaf_sort, std::size_t(2));
    std::size_t start = 0;
    const auto flush = [&](std::size_t end) {
        if (end <= start) return;
        if constexpr (std::is_same<Key, native_key>::value) {
            finish_small(other + start, end - start, less);
        }
        if (!to_other) std::copy(other + start, other + end, a + start);
    };
    std::size_t first = 0;
    for (std::size_t b = 0; b < p.slots; ++b) {
        const std::size_t end = row[b];
        const auto len = end - first;
        if (len >= cutoff) {
            flush(first);
            if (len == m) {
                fallback(other, other + m, less);
                if (!to_other) std::copy_n(other, m, a);
                return;
            }
            rank_range(other + first, a + first, !to_other, len, depth + 1,
                       key, less, fallback, opt, cache ? cache + first : nullptr);
            start = end;
        } else if constexpr (!std::is_same<Key, native_key>::value) {
            // Do not add cross-group calls to a user-supplied key function.
            if (len > 1) finish_small(other + first, len, less);
        }
        first = end;
    }
    flush(m);
}

// Source-only advanced scheduler owns a vector scratch per active group.
template<class T, class Key, class Less, class Fallback>
void sort_range(T* a, std::size_t m, int depth, const Key& key, const Less& less,
                Fallback& fallback, const options& opt, std::vector<T>& buf) {
    rank_range(a, buf.data(), false, m, depth, key, less, fallback, opt, nullptr);
}

}  // namespace detail
}  // namespace oblivone
#endif  // OBLIVONE_DETAIL_CORE_HPP

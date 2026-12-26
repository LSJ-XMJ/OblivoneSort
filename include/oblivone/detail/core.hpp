#ifndef OBLIVONE_DETAIL_CORE_HPP
#define OBLIVONE_DETAIL_CORE_HPP

#include "projection.hpp"
#include <memory>

#include <algorithm>
#include <cstddef>
#include <cstdint>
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

template<class T, class Less>
bool already_ordered(T* a, std::size_t m, const Less& less) {
    std::size_t i = 1;
    while (i < m) {
        if (less(a[i], a[i - 1])) {
            for (++i; i < m; ++i) if (less(a[i - 1], a[i])) return false;
            std::reverse(a, a + m);
            return true;
        }
        if (less(a[i - 1], a[i])) {
            for (++i; i < m; ++i) if (less(a[i], a[i - 1])) return false;
            return true;
        }
        ++i;
    }
    return true;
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
    const auto slots = candidate_slots(m, opt);
    if (m < opt.small_sort || depth >= opt.max_depth || slots < 2) {
        fallback(a, a + m, less);
        return finish();
    }
    const auto p = make_projection(a, m, key, slots, opt.bucket_limit, opt.sample_size);
    if (p.constant) return finish();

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
    std::size_t first = 0, copy_from = 0;
    for (std::size_t b = 0; b < p.slots; ++b) {
        const std::size_t end = row[b];
        const auto len = end - first;
        if (len > 1) {
            if (len < opt.leaf_sort) {
                finish_small(other + first, len, less);
            } else {
                if (!to_other && copy_from < first)
                    std::copy(other + copy_from, other + first, a + copy_from);
                if (len == m) {
                    // Even a badly aliased sample must make progress.
                    fallback(other, other + m, less);
                    if (!to_other) std::copy_n(other, m, a);
                    return;
                }
                rank_range(other + first, a + first, !to_other, len, depth + 1,
                           key, less, fallback, opt, cache ? cache + first : nullptr);
                copy_from = end;
            }
        }
        first = end;
    }
    if (!to_other && copy_from < m) std::copy(other + copy_from, other + m, a + copy_from);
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

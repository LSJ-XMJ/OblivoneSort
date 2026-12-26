#ifndef OBLIVONE_DETAIL_DISPATCH_HPP
#define OBLIVONE_DETAIL_DISPATCH_HPP

#include "core.hpp"
#include "repeated.hpp"
#include "../options.hpp"
#include "../workspace.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <utility>

namespace oblivone {
namespace detail {

// Buffer the shorter run. The gap between the output cursor and the
// unbuffered input is exactly the number of buffered elements remaining.
template<class T, class Less>
void merge_runs(T* first, T* mid, T* last, const Less& less, workspace<T>& work) {
    const auto left = static_cast<std::size_t>(mid - first);
    const auto right = static_cast<std::size_t>(last - mid);
    auto* tmp = workspace_access::elements(work, (std::min)(left, right));
    if (left <= right) {
        auto* end = std::move(first, mid, tmp);
        while (tmp != end && mid != last) {
            if (less(*mid, *tmp)) *first++ = std::move(*mid++);
            else *first++ = std::move(*tmp++);
        }
        std::move(tmp, end, first);
    } else {
        auto* end = std::move(mid, last, tmp);
        while (tmp != end && first != mid) {
            if (less(end[-1], mid[-1])) *--last = std::move(*--mid);
            else *--last = std::move(*--end);
        }
        std::move_backward(tmp, end, last);
    }
}

// A sequence with a single turn or a rotation needs no histogram.
// Validate both runs before reversing either. On failure leave a intact.
template<class T, class Less>
bool finish_runs(T* a, std::size_t n, const Less& less, workspace<T>* scratch = nullptr) {
    bool left_desc, right_desc;
    auto split = run_length(a, n, less, left_desc);
    if (split == n) {
        if (left_desc) std::reverse(a, a + n);
        return true;
    }
    // A displaced front item may have consumed the first item of the run.
    if (split == 2 && run_length(a + 1, n - 1, less, right_desc) == n - 1) {
        split = 1;
    } else if (run_length(a + split, n - split, less, right_desc) != n - split) {
        return false;
    }
    auto* mid = a + split;
    if (left_desc) std::reverse(a, mid);
    if (right_desc) std::reverse(mid, a + n);
    if (!less(*mid, mid[-1])) return true;
    if (!less(a[0], a[n - 1])) {
        std::rotate(a, mid, a + n);
    } else if (split == 1) {
        auto* pos = std::lower_bound(mid, a + n, a[0], less);
        std::rotate(a, mid, pos);
    } else if (split == n - 1) {
        auto* pos = std::upper_bound(a, mid, *mid, less);
        std::rotate(pos, mid, a + n);
    } else if (scratch) {
        merge_runs(a, mid, a + n, less, *scratch);
    } else {
        std::inplace_merge(a, mid, a + n, less);
    }
    return true;
}

// 返回 true 表示还需要进入核心分桶；false 表示已经有序或已交给 fallback。
template <class T, class KeyFn, class LessFn, class Fallback>
bool prepare(T* data, std::size_t n, const KeyFn& key, const LessFn& less,
             const options& opt, Fallback& fallback, workspace<T>* scratch = nullptr) {
    (void)key;
    if (n < 2) return false;

    if (n > 0xFFFFFFFFull) {
        fallback(data, data + n, less);
        return false;
    }

    if (n <= opt.small_top) {
        fallback(data, data + n, less);
        return false;
    }

    if (n >= 512 ? finish_runs(data, n, less, scratch) : already_ordered(data, n, less))
        return false;
    return !budgeted_insertion(data, n, less, (std::min)(n / 8, std::size_t(64)));
}

template <class T, class KeyFn, class LessFn, class Fallback>
void sort_impl(T* data, std::size_t n, const KeyFn& key, const LessFn& less,
               const options& opt, Fallback fallback, workspace<T>* scratch = nullptr) {
    if (!prepare(data, n, key, less, opt, fallback, scratch)) return;

    if (opt.bucket_limit < 2 || opt.max_depth <= 0 || n < opt.small_sort) {
        fallback(data, data + n, less);
        return;
    }
    if constexpr (std::is_same<KeyFn, native_key>::value && std::is_floating_point<T>::value) {
        if (n >= 4096 && emit_repeated(data, data, n, opt)) return;
    }
    workspace<T> temporary;
    auto& work = scratch ? *scratch : temporary;
    auto* buf = workspace_access::elements(work, n);
    std::uint16_t* cache = nullptr;
    if (opt.cache_bucket_index && (std::min)(n, opt.bucket_limit) <= 65536)
        cache = workspace_access::indices(work, n);
    rank_range(data, buf, false, n, 0, key, less, fallback, opt, cache);
}

}  // namespace detail
}  // namespace oblivone

#endif  // OBLIVONE_DETAIL_DISPATCH_HPP

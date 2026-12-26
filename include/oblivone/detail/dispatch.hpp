#ifndef OBLIVONE_DETAIL_DISPATCH_HPP
#define OBLIVONE_DETAIL_DISPATCH_HPP

#include "core.hpp"
#include "../options.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace oblivone {
namespace detail {

// 返回 true 表示还需要进入核心分桶；false 表示已经有序或已交给 fallback。
template <class T, class KeyFn, class LessFn, class Fallback>
bool prepare(T* data, std::size_t n, const KeyFn& key, const LessFn& less,
             const options& opt, Fallback& fallback) {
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

    if (already_ordered(data, n, less)) return false;
    return !budgeted_insertion(data, n, less, (std::min)(n / 8, std::size_t(64)));
}

template <class T, class KeyFn, class LessFn, class Fallback>
void sort_impl(T* data, std::size_t n, const KeyFn& key, const LessFn& less,
               const options& opt, Fallback fallback) {
    if (!prepare(data, n, key, less, opt, fallback)) return;

    if (opt.bucket_limit < 2 || opt.max_depth <= 0 || n < opt.small_sort) {
        fallback(data, data + n, less);
        return;
    }
    std::unique_ptr<T[]> buf(new T[n]);
    std::unique_ptr<std::uint16_t[]> cache;
    if (opt.cache_bucket_index && (std::min)(n, opt.bucket_limit) <= 65536)
        cache.reset(new std::uint16_t[n]);
    rank_range(data, buf.get(), false, n, 0, key, less, fallback, opt, cache.get());
}

}  // namespace detail
}  // namespace oblivone

#endif  // OBLIVONE_DETAIL_DISPATCH_HPP

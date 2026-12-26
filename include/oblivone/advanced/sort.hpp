#ifndef OBLIVONE_ADVANCED_SORT_HPP
#define OBLIVONE_ADVANCED_SORT_HPP

#include <oblivone/sort.hpp>

#include <oblivone/detail/coarse.hpp>

#include "engine.hpp"
#include "options.hpp"
#include "partition.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <thread>
#include <type_traits>
#include <vector>

namespace oblivone {
namespace advanced {
namespace detail {

inline unsigned choose_threads(std::size_t n) {
    const unsigned hw = std::thread::hardware_concurrency();
    if (hw == 0) return 4;
    if (n < 10000000) return (hw > 4) ? 4 : hw;
    return (hw > 12) ? 12 : hw;
}

template <class T, class KeyFn, class LessFn, class Fallback>
void run(T* data, std::size_t n, const KeyFn& key, const LessFn& less,
         const oblivone::options& sort_opt, const options& par_opt,
         Fallback fallback, engine* external = nullptr) {
    if (n < 2) return;

    unsigned threads =
        par_opt.threads ? par_opt.threads : choose_threads(n);
    const unsigned hw = std::thread::hardware_concurrency();
    if (hw != 0 && threads > hw) threads = hw;
    if (external) threads = external->size();
    if (threads > n) threads = static_cast<unsigned>(n);

    if (threads <= 1 || n < par_opt.min_n) {
        oblivone::detail::sort_impl(data, n, key, less, sort_opt, fallback);
        return;
    }
    if (!oblivone::detail::prepare(data, n, key, less, sort_opt, fallback)) {
        return;
    }

    std::unique_ptr<engine> local;
    engine* eng = external;
    if (!eng) {
        local = std::make_unique<engine>(threads);
        eng = local.get();
        eng->start();
    }
    eng->reserve(par_opt.reserved);
    eng->set_node_limit(par_opt.max_nodes
                            ? par_opt.max_nodes
                            : (std::max)(std::size_t(2),
                                         static_cast<std::size_t>(threads) * 2));
    eng->set_memory_limit(par_opt.memory_budget);

    std::size_t buckets = par_opt.coarse_buckets ? par_opt.coarse_buckets
        : oblivone::detail::automatic_coarse_buckets(n);
    buckets = (std::min)(buckets, n);
    if (par_opt.max_buckets) buckets = (std::min)(buckets, par_opt.max_buckets);
    if (buckets < 2 || sort_opt.max_depth <= 0) {
        fallback(data, data + n, less);
        return;
    }
    const auto range = oblivone::detail::measure_keys(data, n, key);
    const auto minimum = range.lo, maximum = range.hi;
    if (minimum == maximum) return;
    oblivone::detail::value_bucket_map value_map;
    if constexpr (std::is_same<KeyFn, oblivone::detail::native_key>::value &&
                  std::is_floating_point<T>::value) {
        if (!par_opt.sample_buckets)
            value_map = oblivone::detail::float_projection(data, n, buckets, sort_opt.sample_size);
    }
    oblivone::options effective = sort_opt;
    if (par_opt.local_bucket_limit) effective.bucket_limit = par_opt.local_bucket_limit;
    auto node = std::make_shared<
        root_node<T, KeyFn, LessFn, Fallback>>(
        *eng, data, n, threads, buckets, 0,
        (std::max)(std::size_t(1024),
                   static_cast<std::size_t>(n / threads)),
        minimum, maximum, key, less, fallback, effective, par_opt,
        value_map);
    if (!node->admitted()) {
        oblivone::detail::sort_impl(data, n, key, less, effective, fallback);
        return;
    }
    node->start();
    eng->wait();
}

}  // namespace detail

// Reusable advanced engine. One caller thread at a time; after an exception
// escapes, recreate it.
class executor {
public:
    explicit executor(unsigned threads = 0)
        : eng_(threads ? threads : default_threads()) {
        eng_.start();
    }

    ~executor() { eng_.stop(); }

    executor(const executor&) = delete;
    executor& operator=(const executor&) = delete;

    unsigned size() const { return eng_.size(); }
    engine& get() { return eng_; }

private:
    static unsigned default_threads() {
        const unsigned hw = std::thread::hardware_concurrency();
        return hw ? hw : 4;
    }

    engine eng_;
};

template <class T, class Fallback = default_fallback>
void parallel_sort(T* data, std::size_t n,
                   const oblivone::options& sort_opt = {},
                   const options& par_opt = {},
                   Fallback fallback = Fallback{}) {
    oblivone::detail::native_key key;
    if constexpr (std::is_same<T, double>::value) {
        auto less = [](const T& a, const T& b) {
            return oblivone::detail::less_double(a, b);
        };
        detail::run(data, n, key, less, sort_opt, par_opt, fallback);
    } else if constexpr (std::is_same<T, float>::value) {
        auto less = [](const T& a, const T& b) {
            return oblivone::detail::less_float(a, b);
        };
        detail::run(data, n, key, less, sort_opt, par_opt, fallback);
    } else {
        auto less = [&key](const T& a, const T& b) {
            return key(a) < key(b);
        };
        detail::run(data, n, key, less, sort_opt, par_opt, fallback);
    }
}

template <class T, class Fallback = default_fallback>
void parallel_sort(executor& ex, T* data, std::size_t n,
                   const oblivone::options& sort_opt = {},
                   const options& par_opt = {},
                   Fallback fallback = Fallback{}) {
    oblivone::detail::native_key key;
    if constexpr (std::is_same<T, double>::value) {
        auto less = [](const T& a, const T& b) {
            return oblivone::detail::less_double(a, b);
        };
        detail::run(data, n, key, less, sort_opt, par_opt, fallback, &ex.get());
    } else if constexpr (std::is_same<T, float>::value) {
        auto less = [](const T& a, const T& b) {
            return oblivone::detail::less_float(a, b);
        };
        detail::run(data, n, key, less, sort_opt, par_opt, fallback, &ex.get());
    } else {
        auto less = [&key](const T& a, const T& b) {
            return key(a) < key(b);
        };
        detail::run(data, n, key, less, sort_opt, par_opt, fallback, &ex.get());
    }
}

template <class T, class Fallback = default_fallback>
void parallel_sort(std::vector<T>& values, const oblivone::options& sort_opt = {},
                   const options& par_opt = {},
                   Fallback fallback = Fallback{}) {
    parallel_sort(values.data(), values.size(), sort_opt, par_opt, fallback);
}

template <class T, class Fallback = default_fallback>
void parallel_sort(executor& ex, std::vector<T>& values,
                   const oblivone::options& sort_opt = {},
                   const options& par_opt = {},
                   Fallback fallback = Fallback{}) {
    parallel_sort(ex, values.data(), values.size(), sort_opt, par_opt, fallback);
}

template <class T, class KeyFn, class Fallback = default_fallback>
void parallel_sort_by(T* data, std::size_t n, KeyFn user_key,
                      const oblivone::options& sort_opt = {},
                      const options& par_opt = {},
                      Fallback fallback = Fallback{}) {
    auto key = [&user_key](const T& value) -> std::uint64_t {
        return static_cast<std::uint64_t>(user_key(value));
    };
    auto less = [&key](const T& a, const T& b) { return key(a) < key(b); };
    detail::run(data, n, key, less, sort_opt, par_opt, fallback);
}

template <class T, class KeyFn, class Fallback = default_fallback>
void parallel_sort_by(executor& ex, T* data, std::size_t n, KeyFn user_key,
                      const oblivone::options& sort_opt = {},
                      const options& par_opt = {},
                      Fallback fallback = Fallback{}) {
    auto key = [&user_key](const T& value) -> std::uint64_t {
        return static_cast<std::uint64_t>(user_key(value));
    };
    auto less = [&key](const T& a, const T& b) { return key(a) < key(b); };
    detail::run(data, n, key, less, sort_opt, par_opt, fallback, &ex.get());
}

template <class T, class KeyFn, class Fallback = default_fallback>
void parallel_sort_by(std::vector<T>& values, KeyFn key,
                      const oblivone::options& sort_opt = {},
                      const options& par_opt = {},
                      Fallback fallback = Fallback{}) {
    parallel_sort_by(values.data(), values.size(), key, sort_opt, par_opt,
                     fallback);
}

template <class T, class KeyFn, class Fallback = default_fallback>
void parallel_sort_by(executor& ex, std::vector<T>& values, KeyFn key,
                      const oblivone::options& sort_opt = {},
                      const options& par_opt = {},
                      Fallback fallback = Fallback{}) {
    parallel_sort_by(ex, values.data(), values.size(), key, sort_opt, par_opt,
                     fallback);
}

}  // namespace advanced
}  // namespace oblivone

#endif  // OBLIVONE_ADVANCED_SORT_HPP

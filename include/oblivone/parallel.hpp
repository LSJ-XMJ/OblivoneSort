#ifndef OBLIVONE_PARALLEL_HPP
#define OBLIVONE_PARALLEL_HPP

#include "sort.hpp"

#include "detail/coarse.hpp"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <functional>
#include <memory>
#include <mutex>
#include <thread>
#include <type_traits>
#include <utility>
#include <vector>

namespace oblivone {

// Reusable worker pool for parallel_sort.
//
// run() publishes one phase of indexed tasks. A task must not call run() on the
// same pool; phases are synchronous.
class thread_pool {
public:
    explicit thread_pool(unsigned threads = 0) {
        n_ = threads ? threads : std::thread::hardware_concurrency();
        if (n_ == 0) n_ = 1;
        workers_.reserve(n_);
        try {
            for (unsigned i = 0; i < n_; ++i)
                workers_.emplace_back([this] { worker_loop(); });
        } catch (...) {
            shutdown();
            throw;
        }
    }

    ~thread_pool() { shutdown(); }

    thread_pool(const thread_pool&) = delete;
    thread_pool& operator=(const thread_pool&) = delete;

    unsigned size() const { return n_; }

    template <class Fn>
    void run(unsigned tasks, Fn fn) {
        if (tasks == 0) return;
        std::unique_lock<std::mutex> phase_lock(phase_mutex_);

        auto state = std::make_shared<phase>();
        state->fn = std::function<void(unsigned)>(std::move(fn));
        state->total = tasks;
        state->remaining.store(tasks);

        {
            std::lock_guard<std::mutex> lock(mutex_);
            phase_ = state;
            ++generation_;
            error_ = nullptr;
        }
        work_cv_.notify_all();

        {
            std::unique_lock<std::mutex> lock(mutex_);
            done_cv_.wait(lock, [&] { return state->remaining.load() == 0; });
        }

        std::exception_ptr error;
        {
            std::lock_guard<std::mutex> lock(mutex_);
            error = error_;
            error_ = nullptr;
            phase_.reset();
        }
        if (error) std::rethrow_exception(error);
    }

private:
    void shutdown() {
        {
            std::lock_guard<std::mutex> lock(mutex_);
            stop_ = true;
        }
        work_cv_.notify_all();
        for (auto& worker : workers_) worker.join();
    }

    struct phase {
        std::function<void(unsigned)> fn;
        unsigned total = 0;
        std::atomic<unsigned> next{0};
        std::atomic<unsigned> remaining{0};
    };

    void worker_loop() {
        unsigned seen = 0;
        for (;;) {
            std::shared_ptr<phase> state;
            {
                std::unique_lock<std::mutex> lock(mutex_);
                work_cv_.wait(lock, [&] {
                    return stop_ || generation_ != seen;
                });
                if (stop_) return;
                seen = generation_;
                state = phase_;
            }
            if (!state) continue;

            for (;;) {
                const unsigned index =
                    state->next.fetch_add(1, std::memory_order_relaxed);
                if (index >= state->total) break;
                try {
                    state->fn(index);
                } catch (...) {
                    std::lock_guard<std::mutex> lock(mutex_);
                    if (!error_) error_ = std::current_exception();
                }
                if (state->remaining.fetch_sub(1, std::memory_order_acq_rel) ==
                    1) {
                    // Publish completion under the wait mutex; otherwise the
                    // notifier can run between predicate evaluation and sleep.
                    std::lock_guard<std::mutex> lock(mutex_);
                    done_cv_.notify_all();
                }
            }
        }
    }

    unsigned n_ = 1;
    std::vector<std::thread> workers_;
    std::mutex phase_mutex_;
    std::mutex mutex_;
    std::condition_variable work_cv_;
    std::condition_variable done_cv_;
    std::shared_ptr<phase> phase_;
    unsigned generation_ = 0;
    bool stop_ = false;
    std::exception_ptr error_;
};

struct parallel_options {
    // 0 = automatic: 4 below 1e7, 12 at/above 1e7, capped by hardware.
    unsigned threads = 0;
    std::size_t min_n = 2000000;
    std::size_t max_buckets = 65536;
    // 0 = automatic. Numeric inputs use a value-linear root partition, then
    // sort each coarse block with local_bucket_limit.
    std::size_t coarse_buckets = 0;
    std::size_t local_bucket_limit = 0;
    // Optional bound on parallel group work. All groups reuse buffer slices.
    std::size_t scratch_budget = 0;
    // Optional persistent pool; empty means a temporary pool per call.
    thread_pool* pool = nullptr;
};

namespace parallel_detail {

inline unsigned choose_threads(std::size_t n) {
    const unsigned hw = std::thread::hardware_concurrency();
    if (hw == 0) return 4;
    if (n < 10000000) return (hw > 4) ? 4 : hw;
    return (hw > 12) ? 12 : hw;
}

template <class T, class KeyFn, class LessFn, class Fallback>
void run(T* data, std::size_t n, const KeyFn& key, const LessFn& less,
         const options& opt, const parallel_options& popt, Fallback fallback) {
    if (n < 2) return;

    unsigned threads = popt.threads ? popt.threads : choose_threads(n);
    const unsigned hw = std::thread::hardware_concurrency();
    if (hw != 0 && threads > hw) threads = hw;
    if (popt.pool && threads > popt.pool->size()) threads = popt.pool->size();
    if (threads > n) threads = static_cast<unsigned>(n);

    if (threads <= 1 || n < popt.min_n) {
        detail::sort_impl(data, n, key, less, opt, fallback);
        return;
    }
    if (!detail::prepare(data, n, key, less, opt, fallback)) return;

    std::size_t slots = popt.coarse_buckets
        ? popt.coarse_buckets : detail::automatic_coarse_buckets(n);
    if (popt.max_buckets) slots = (std::min)(slots, popt.max_buckets);
    slots = (std::min)(n, slots);
    if (opt.max_depth <= 0 || slots < 2) {
        fallback(data, data + n, less);
        return;
    }
    std::unique_ptr<thread_pool> local_pool;
    thread_pool* pool = popt.pool;
    if (!pool) {
        local_pool = std::make_unique<thread_pool>(threads);
        pool = local_pool.get();
    }

    const auto boundary = [=](unsigned t) {
        return static_cast<std::size_t>(static_cast<std::uint64_t>(n) * t / threads);
    };
    auto p = detail::value_projection<T, KeyFn>(data, n, slots, opt.sample_size);
    if (!p.values.enabled) {
        std::vector<detail::key_bounds> bounds(threads);
        pool->run(threads, [&](unsigned t) {
            const auto lo = boundary(t);
            bounds[t] = detail::measure_keys(data + lo, boundary(t + 1) - lo, key);
        });
        auto range = bounds[0];
        for (const auto& block : bounds) {
            range.lo = (std::min)(range.lo, block.lo);
            range.hi = (std::max)(range.hi, block.hi);
        }
        p = detail::key_projection(range, n, slots, slots);
        if (p.constant) return;
        slots = p.slots;
    }

    std::unique_ptr<T[]> buffer;
    std::unique_ptr<std::uint16_t[]> cache;
    if (opt.cache_bucket_index && slots <= 65536 &&
        !(p.exact && std::is_integral<T>::value && std::is_same<KeyFn, detail::native_key>::value))
        cache.reset(new std::uint16_t[n]);
    std::vector<std::vector<std::uint32_t>> rows(
        threads, std::vector<std::uint32_t>(slots, 0));
    pool->run(threads, [&](unsigned t) {
        const auto lo = boundary(t), hi = boundary(t + 1);
        auto* row = rows[t].data();
        detail::with_index<T>(p, key, [&](auto index) {
            if (cache) {
                for (auto i = lo; i < hi; ++i) {
                    const auto b = index(data[i]);
                    cache[i] = static_cast<std::uint16_t>(b);
                    ++row[b];
                }
            } else {
                for (auto i = lo; i < hi; ++i) ++row[index(data[i])];
            }
        });
    });

    if constexpr (std::is_same<KeyFn, detail::native_key>::value && std::is_integral<T>::value) {
        if (p.exact) {
            auto& ends = rows.front();
            std::uint32_t total = 0;
            for (std::size_t b = 0; b < slots; ++b) {
                for (const auto& row : rows) total += row[b];
                ends[b] = total;
            }
            pool->run(threads, [&](unsigned t) {
                auto i = boundary(t);
                const auto hi = boundary(t + 1);
                auto it = std::upper_bound(ends.begin(), ends.end(), i);
                while (i < hi) {
                    const std::size_t end = (std::min)(hi, static_cast<std::size_t>(*it));
                    if (i < end) {
                        const auto pos = static_cast<std::size_t>(it - ends.begin());
                        std::fill(data + i, data + end, detail::integer_at<T>(p.minimum + pos));
                    }
                    i = end;
                    ++it;
                }
            });
            return;
        }
    }

    // Lexicographic prefix over (position, input block). Each block owns
    // disjoint destinations and reuses its count row as scatter cursors.
    std::uint32_t sum = 0;
    std::size_t largest = 0;
    for (std::size_t b = 0; b < slots; ++b) {
        const auto start = sum;
        for (auto& row : rows) {
            const auto count = row[b];
            row[b] = sum;
            sum += count;
        }
        largest = (std::max)(largest, static_cast<std::size_t>(sum - start));
    }
    if (largest == n) {
        fallback(data, data + n, less);
        return;
    }
    buffer.reset(new T[n]);
    pool->run(threads, [&](unsigned t) {
        const auto lo = boundary(t), hi = boundary(t + 1);
        auto* row = rows[t].data();
        if (cache) {
            for (auto i = lo; i < hi; ++i) buffer[row[cache[i]]++] = data[i];
        } else {
            detail::with_index<T>(p, key, [&](auto index) {
                for (auto i = lo; i < hi; ++i) buffer[row[index(data[i])]++] = data[i];
            });
        }
    });
    if (p.exact || largest == 1) {
        pool->run(threads, [&](unsigned t) {
            const auto lo = boundary(t);
            std::copy(buffer.get() + lo, buffer.get() + boundary(t + 1), data + lo);
        });
        return;
    }
    // The last row holds all exclusive group ends, even for empty groups.
    const auto& ends = rows.back();
    auto group_opt = opt;
    group_opt.bucket_limit = popt.local_bucket_limit
        ? popt.local_bucket_limit : (std::min)(opt.bucket_limit, detail::automatic_local_buckets(n));
    auto group = [&](std::size_t b) {
        const std::size_t lo = b ? ends[b - 1] : 0;
        const std::size_t len = ends[b] - lo;
        if (!len) return;
        T* src = buffer.get() + lo;
        if (len < opt.leaf_sort) {
            detail::finish_small(src, len, less);
            std::copy_n(src, len, data + lo);
        } else {
            detail::rank_range(src, data + lo, true, len, 1, key, less, fallback,
                               group_opt, cache ? cache.get() + lo : nullptr);
        }
    };

    unsigned workers = threads;
    if (popt.scratch_budget) {
        const auto fit = popt.scratch_budget / sizeof(T) / largest;
        if (fit < workers) workers = fit ? static_cast<unsigned>(fit) : 1;
    }
    if (workers == 1) {
        for (std::size_t b = 0; b < slots; ++b) group(b);
    } else {
        std::atomic<std::size_t> next{0};
        pool->run(workers, [&](unsigned) {
            for (;;) {
                const auto b = next.fetch_add(1, std::memory_order_relaxed);
                if (b >= slots) break;
                group(b);
            }
        });
    }
}

}  // namespace parallel_detail

template <class T, class Fallback = default_fallback>
void parallel_sort(T* data, std::size_t n,
                   const options& opt = {},
                   const parallel_options& popt = {},
                   Fallback fallback = Fallback{}) {
    oblivone::detail::native_key key;
    if constexpr (std::is_same<T, double>::value) {
        auto less = [](const T& a, const T& b) {
            return detail::less_double(a, b);
        };
        parallel_detail::run(data, n, key, less, opt, popt, fallback);
    } else if constexpr (std::is_same<T, float>::value) {
        auto less = [](const T& a, const T& b) {
            return detail::less_float(a, b);
        };
        parallel_detail::run(data, n, key, less, opt, popt, fallback);
    } else {
        auto less = [&key](const T& a, const T& b) {
            return key(a) < key(b);
        };
        parallel_detail::run(data, n, key, less, opt, popt, fallback);
    }
}

template <class T, class Fallback = default_fallback>
void parallel_sort(std::vector<T>& values, const options& opt = {},
                   const parallel_options& popt = {},
                   Fallback fallback = Fallback{}) {
    parallel_sort(values.data(), values.size(), opt, popt, fallback);
}

template <class T, class KeyFn, class Fallback = default_fallback>
void parallel_sort_by(T* data, std::size_t n, KeyFn user_key,
                      const options& opt = {},
                      const parallel_options& popt = {},
                      Fallback fallback = Fallback{}) {
    auto key = [&user_key](const T& value) -> std::uint64_t {
        return static_cast<std::uint64_t>(user_key(value));
    };
    auto less = [&key](const T& a, const T& b) { return key(a) < key(b); };
    parallel_detail::run(data, n, key, less, opt, popt, fallback);
}

template <class T, class KeyFn, class Fallback = default_fallback>
void parallel_sort_by(std::vector<T>& values, KeyFn key,
                      const options& opt = {},
                      const parallel_options& popt = {},
                      Fallback fallback = Fallback{}) {
    parallel_sort_by(values.data(), values.size(), key, opt, popt, fallback);
}

}  // namespace oblivone

#endif  // OBLIVONE_PARALLEL_HPP

#include <oblivone/parallel.hpp>
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <limits>
#include <numeric>
#include <random>
#include <stdexcept>
#include <thread>
#include <type_traits>
#include <utility>
#include <vector>

namespace {
int failures = 0;
void check(bool ok, const char* message) {
    if (!ok) {
        ++failures;
        std::printf("FAIL %s\n", message);
    }
}

void lifetime() {
    using workspace = oblivone::workspace<int>;
    static_assert(!std::is_copy_constructible<workspace>::value, "storage must be unique");
    static_assert(std::is_nothrow_move_constructible<workspace>::value, "movable");
    workspace work;
    std::vector<int> a(10000);
    std::iota(a.begin(), a.end(), 0);
    oblivone::sort(a, work);
    check(!work.capacity(), "ordered path needs no scratch");
    work.reserve(4096);
    auto* first = oblivone::detail::workspace_access::elements(work, 4096);
    work.reserve(10);
    check(work.capacity() == 4096 &&
          first == oblivone::detail::workspace_access::elements(work, 700), "retains allocation");
    std::mt19937 gen(42);
    std::shuffle(a.begin(), a.end(), gen);
    oblivone::sort(a.data(), a.size(), work);
    check(work.capacity() >= a.size() && std::is_sorted(a.begin(), a.end()), "grow");
    auto other = std::move(work);
    check(!work.capacity() && other.capacity() >= a.size(), "moved-from capacity");
    work.reserve(16);
    work.release();
    check(!work.capacity(), "released");
    std::shuffle(a.begin(), a.end(), gen);
    oblivone::sort(a, work);
    check(std::is_sorted(a.begin(), a.end()), "reuse after release");
}

void blocks(oblivone::thread_pool& pool) {
    using namespace oblivone::parallel_detail;
    check(input_blocks(400000, 512, 2) == 8, "split a large range");
    check(input_blocks(1000, 256, 2) == 2, "small input");
    check(input_blocks(400000, 65536, 2) == 2, "limit matrix growth");
    std::atomic<int> live{0}, done{0};
    std::atomic<bool> over{false};
    run_blocks(pool, 2, 128, [&](unsigned) {
        if (++live > 2) over = true;
        std::this_thread::yield();
        --live;
        ++done;
    });
    check(!over && done == 128 && !live, "shared pool respects requested worker limit");
}

template<class T>
void integers(oblivone::thread_pool& pool) {
    std::mt19937_64 gen(312);
    std::uniform_int_distribution<T> dist((std::numeric_limits<T>::min)(),
                                          (std::numeric_limits<T>::max)());
    oblivone::workspace<T> work;
    oblivone::parallel_options par;
    par.pool = &pool;
    par.min_n = 0;
    par.threads = 2;
    for (int round = 0; round < 6; ++round) {
        std::vector<T> v(401023 + round * 7);
        for (auto& x : v) x = round == 2 ? T(gen() % 23) : dist(gen);
        auto ref = v;
        std::sort(ref.begin(), ref.end());
        oblivone::options opt;
        opt.cache_bucket_index = (round % 2) == 0;
        par.scratch_budget = round == 3 ? sizeof(T) : 0;
        par.coarse_buckets = round == 4 ? 257 : 0;
        par.min_n = round == 5 ? 500000 : 0;
        oblivone::parallel_sort(v, work, opt, par);
        check(v == ref, "integer block prefixes, cached and uncached");
    }
    work.release();
    check(!work.capacity(), "release both arrays");
}

std::vector<std::uint64_t> words(const std::vector<double>& a) {
    std::vector<std::uint64_t> raw(a.size());
    std::memcpy(raw.data(), a.data(), a.size() * sizeof(double));
    std::sort(raw.begin(), raw.end());
    return raw;
}

struct tracked {
    inline static std::atomic<int> live{0}, peak{0};
    int key = 0, id = 0;
    tracked() {
        const int now = ++live;
        int old = peak.load();
        while (now > old && !peak.compare_exchange_weak(old, now)) {}
    }
    tracked(const tracked& x) : tracked() { *this = x; }
    tracked(tracked&& x) noexcept : tracked() { *this = std::move(x); }
    tracked& operator=(const tracked&) = default;
    tracked& operator=(tracked&& x) noexcept {
        key = x.key;
        id = std::exchange(x.id, -1);
        return *this;
    }
    ~tracked() { --live; }
};

void overlapping_runs(oblivone::thread_pool& pool) {
    constexpr int n = 8192;
    oblivone::parallel_options par;
    par.threads = 2;
    par.min_n = 0;
    par.pool = &pool;
    auto key = [](const tracked& x) { return x.key; };
    for (bool parallel : {false, true}) {
        for (int split : {1023, n / 2, n - 1025}) {
            std::vector<tracked> a(n);
            oblivone::workspace<tracked> work;
            const int shorter = (std::min)(split, n - split);
            for (int pass = 0; pass < 3; ++pass) {
                if (pass == 1) work.reserve(n);
                auto value = [=](int i) {
                    const int lo = i < split ? 0 : split;
                    const int hi = i < split ? split : n;
                    return (pass == 2 ? hi - 1 - i : i - lo) / 2;
                };
                for (int i = 0; i < n; ++i) {
                    a[i].id = i;
                    a[i].key = value(i);
                }
                tracked::peak = tracked::live.load();
                if (parallel) oblivone::parallel_sort_by(a, key, work, {}, par);
                else oblivone::sort_by(a, key, work);
                const int expected = pass == 0 ? shorter : n;
                check(work.capacity() == static_cast<std::size_t>(expected), "shorter run only");
                check(tracked::peak <= n + expected + 4, "no second merge buffer");
                std::vector<bool> seen(n);
                int previous = -1;
                for (const auto& x : a) {
                    if (x.id < 0 || x.id >= n || seen[x.id] ||
                        x.key != value(x.id) || x.key < previous) {
                        check(false, "two-run record order and identity");
                        break;
                    }
                    seen[x.id] = true;
                    previous = x.key;
                }
            }
        }
        check(tracked::live == 0, "all merge records destroyed");
        for (int split : {1023, n - 1025}) {
            std::vector<double> a(n);
            std::iota(a.begin(), a.begin() + split, -1.0);
            std::iota(a.begin() + split, a.end(), -1.0);
            a[1] = -0.0;
            a[split - 1] = std::numeric_limits<double>::quiet_NaN();
            a.back() = -std::numeric_limits<double>::quiet_NaN();
            const auto original = words(a);
            oblivone::workspace<double> work;
            if (parallel) oblivone::parallel_sort(a, work, {}, par);
            else oblivone::sort(a, work);
            check(std::is_sorted(a.begin(), a.end(), [](double x, double y) {
                return !std::isnan(x) && (std::isnan(y) || x < y);
            }) && words(a) == original, "two-run NaNs and signed zero payloads");
        }
    }
}

void floating(oblivone::thread_pool& pool) {
    std::vector<double> a(410003);
    oblivone::parallel_options par;
    par.threads = 2;
    par.pool = &pool;
    par.min_n = 0;
    oblivone::workspace<double> work;
    std::mt19937_64 rng(132);
    for (int mode = 0; mode < 3; ++mode) {
        for (auto& x : a) x = mode ? double(rng() % 8) : double(rng());
        a[13] = -0.0;
        a[17] = 0.0;
        if (mode != 1) {
            a.back() = -std::numeric_limits<double>::quiet_NaN();
            a[1] = std::numeric_limits<double>::infinity();
            a[3] = std::numeric_limits<double>::quiet_NaN();
        }
        const auto bits = words(a);
        oblivone::parallel_sort(a.data(), a.size(), work, {}, par);
        check(std::is_sorted(a.begin(), a.end(), [](double x, double y) {
            return !std::isnan(x) && (std::isnan(y) || x < y);
        }) && words(a) == bits, "floating order and payloads");
    }
}

struct item { std::uint32_t key, id; };

void records(oblivone::thread_pool& pool) {
    std::mt19937 gen(313);
    std::vector<item> input(400111);
    for (std::size_t i = 0; i < input.size(); ++i)
        input[i] = {static_cast<std::uint32_t>(gen() % 2201), static_cast<std::uint32_t>(i)};
    auto key = [](const item& x) { return x.key; };
    oblivone::parallel_options par;
    par.pool = &pool;
    par.min_n = 0;
    par.threads = 2;
    oblivone::options opt;
    opt.cache_bucket_index = true;
    oblivone::workspace<item> work;
    auto a = input;
    bool caught = false;
    const auto owner = std::this_thread::get_id();
    try {
        oblivone::parallel_sort_by(a, [&](const item& x) {
            if (x.id == 300001 && std::this_thread::get_id() != owner)
                throw std::runtime_error("worker");
            return x.key;
        }, work, opt, par);
    } catch (const std::runtime_error&) { caught = true; }
    check(caught || std::thread::hardware_concurrency() == 1, "worker exception propagated");
    for (int round = 0; round < 2; ++round) {
        a = input;
        if (round) oblivone::parallel_sort_by(a, key, work, opt, par);
        else oblivone::sort_by(a, key, work, opt);
        std::vector<bool> seen(a.size());
        std::uint32_t previous = 0;
        for (auto x : a) {
            if (x.key < previous || x.id >= input.size() || seen[x.id] || input[x.id].key != x.key) {
                check(false, "record ordering and identity after exception");
                break;
            }
            seen[x.id] = true;
            previous = x.key;
        }
    }
}
}

int main() {
    lifetime();
    oblivone::thread_pool pool(6);
    blocks(pool);
    overlapping_runs(pool);
    integers<std::int32_t>(pool);
    integers<std::uint32_t>(pool);
    floating(pool);
    records(pool);
    return failures ? 1 : 0;
}

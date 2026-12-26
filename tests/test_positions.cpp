#include <oblivone/parallel.hpp>
#include <oblivone/version.hpp>
#include <algorithm>
#include <atomic>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <limits>
#include <numeric>
#include <random>
#include <thread>
#include <vector>

namespace {
int failed = 0;
void expect(bool ok, const char* what) {
    if (!ok) { std::printf("FAIL %s\n", what); ++failed; }
}

void positions() {
    using namespace oblivone::detail;
    std::uint32_t row[] = {3,0,1,0,0,2};
    correct_positions(row, 6);
    std::uint32_t starts[] = {0,3,3,4,4,4};
    expect(std::equal(row, row+6, starts), "prefix correction");
    double input[] = {100.,12.,0.,40.,11.,90.};
    double output[6] = {};
    const auto p = make_projection(input, 6, native_key{}, 6, 6, 0);
    expect(p.values.enabled, "value projection");
    for (auto x : input) output[row[p.values.index(x)]++] = x;
    double scattered[] = {12.,0.,11.,40.,100.,90.};
    std::uint32_t ends[] = {3,3,4,4,4,6};
    expect(std::equal(row, row+6, ends), "cursor ends");
    expect(std::equal(output, output+6, scattered), "collision and empty positions");
    oblivone::options opt;
    opt.small_top = opt.small_sort = 0;
    opt.slot_load = 1;
    oblivone::sort(input, 6, opt);
    expect(std::is_sorted(input, input+6), "local resolution");
    expect(candidate_slots(4096, opt) == 4096, "one position per item");
    opt.slot_load = 8;
    expect(candidate_slots(4096, opt) == 512, "slot_load");
    opt.bucket_limit = 17;
    expect(candidate_slots(4096, opt) == 17, "explicit limit");
    expect(!make_value_bucket_map(0.,1e-310,512).enabled, "infinite scale");
    const auto big = (std::numeric_limits<double>::max)();
    expect(!make_value_bucket_map(-big,big,512).enabled, "infinite span");
    expect(!make_value_bucket_map(0.,std::numeric_limits<double>::infinity(),512).enabled,
           "infinite endpoint");
    std::uint32_t edge[] = {UINT32_MAX-2,1,0,1};
    correct_positions(edge, 4);
    expect(edge[3] == UINT32_MAX-1, "32-bit boundary");
}

template<class T>
void dense(T start) {
    std::vector<T> v(16001);
    for (std::size_t i = 0; i < v.size(); ++i)
        v[i] = static_cast<T>(start + static_cast<int>((i * 71) % 103));
    auto ref = v, a = v;
    std::sort(ref.begin(), ref.end());
    oblivone::sort(a);
    expect(a == ref, "serial dense integer reconstruction");
    oblivone::parallel_options p;
    p.threads = 4;
    p.min_n = 0;
    oblivone::parallel_sort(v, {}, p);
    expect(v == ref, "parallel dense integer reconstruction");
}

struct record { int id = 0; std::uint64_t code = 0; };

void payloads() {
    std::mt19937_64 rng(7919);
    oblivone::thread_pool pool(3);
    oblivone::parallel_options popt;
    popt.pool = &pool;
    popt.min_n = 0;
    popt.threads = 3;
    std::atomic<bool> observed{false};
    const auto caller = std::this_thread::get_id();
    auto key = [&](const record& x) {
        if (!observed.load(std::memory_order_relaxed) && std::this_thread::get_id() != caller)
            observed.store(true, std::memory_order_relaxed);
        return x.code;
    };
    for (auto n : {97, 65535, 65536, 65537}) {
        for (int mode : {0,1,2}) {
            std::vector<record> input(n);
            for (int i=0; i<n; ++i) {
                const auto code = mode == 0 ? std::uint64_t(i) :
                                  mode == 1 ? UINT64_MAX - rng()%13 : rng();
                input[i] = {i,code};
            }
            auto a = input;
            std::shuffle(a.begin(), a.end(), rng);
            auto b = a;
            oblivone::options opt;
            opt.slot_load = 1;
            opt.bucket_limit = 65537;
            opt.cache_bucket_index = true;
            popt.coarse_buckets = 65537;
            popt.max_buckets = 65537;
            oblivone::sort_by(a, key, opt);
            oblivone::parallel_sort_by(b, key, opt, popt);
            auto valid = [&](const std::vector<record>& v) {
                std::vector<int> count(n);
                std::uint64_t previous = 0;
                for (const auto& x : v) {
                    if (x.id < 0 || x.id >= n || ++count[x.id] != 1 ||
                        input[x.id].code != x.code || previous > x.code) return false;
                    previous = x.code;
                }
                return true;
            };
            expect(valid(a) && valid(b), "record identity, cache boundary and key order");
        }
    }
    if (std::thread::hardware_concurrency() != 1)
        expect(observed.load(), "projection ran on a worker");
}

void split_projection() {
    std::mt19937_64 rng(27);
    std::uniform_real_distribution<double> d(-1.,1.);
    std::vector<double> a(131072);
    for (std::size_t i=0; i<a.size(); ++i) a[i] = (i%2 ? 1e7 : -1e7) + d(rng);
    // These values lie between the two fitted ranges or outside both.
    a[0] = -1.;
    a[1] = 1.;
    a[2] = 0.;
    a[3] = -0.;
    a[4] = 1.e30;
    a[5] = -1.e30;
    auto p = oblivone::detail::make_projection(a.data(), a.size(),
        oblivone::detail::native_key{}, 512, 512, 256);
    expect(p.upper.enabled, "two linear pieces selected");
    auto ref = a;
    std::sort(ref.begin(),ref.end());
    oblivone::detail::with_index<double>(p, oblivone::detail::native_key{}, [&](auto index) {
        std::size_t last = 0;
        for (double x : ref) {
            const auto b = index(x);
            if (b < last || b >= p.slots) { expect(false, "monotone position"); break; }
            last = b;
        }
        expect(index(std::numeric_limits<double>::quiet_NaN()) == p.slots-1,
               "piecewise NaN position");
    });
    for (bool cache : {true,false}) {
        oblivone::options opt;
        opt.cache_bucket_index = cache;
        auto s = a, v = a;
        oblivone::sort(s,opt);
        oblivone::parallel_options par;
        par.min_n = 0;
        par.threads = 4;
        par.max_buckets = 16;
        oblivone::parallel_sort(v,opt,par);
        expect(s == ref && v == ref, "mixed-gap projection");
    }
}

void anchors() {
    std::mt19937_64 rng(424242);
    std::uniform_real_distribution<double> d(-1.,1.);
    std::vector<double> values(65536);
    for (auto& x : values) x = d(rng);
    // Hit an anchor deliberately, then add a second extreme outside the sample.
    values[128] = 1e100;
    values[1] = -1e100;
    const auto p = oblivone::detail::float_projection(values.data(), values.size(), 512, 256);
    std::vector<int> count(512);
    for (double x : values) ++count[p.index(x)];
    expect(p.enabled && *std::max_element(count.begin(),count.end()) < 4096,
           "isolated outliers do not collapse the projection");
    auto ref = values;
    std::sort(ref.begin(), ref.end());
    for (auto load : {0,1,4,64}) {
        oblivone::options opt;
        opt.slot_load = load;
        opt.cache_bucket_index = true;
        for (auto samples : {0,1,2,65,256}) {
            opt.sample_size = samples;
            auto a = values;
            oblivone::xsort(a, opt);
            expect(a == ref, "sample sizes and slot loads");
        }
    }
}
}
int main() {
    expect(std::strcmp(oblivone::version, "3.1.0") == 0, "version");
    positions();
    dense<std::int64_t>(INT64_MIN);
    dense<std::int64_t>(INT64_MAX-102);
    dense<std::int32_t>(-52);
    dense<std::uint64_t>(UINT64_MAX-102);
    dense<std::uint8_t>(0);
    payloads();
    anchors();
    split_projection();
    return failed ? 1 : 0;
}

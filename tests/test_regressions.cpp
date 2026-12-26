#include <oblivone/parallel.hpp>
#include <oblivone/advanced/sort.hpp>
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <limits>
#include <random>
#include <stdexcept>
#include <vector>

namespace {
int failed = 0;
void check(bool ok, const char* name) {
    if (!ok) { std::printf("FAIL %s\n", name); ++failed; }
}
std::vector<std::uint64_t> bits(const std::vector<double>& a) {
    std::vector<std::uint64_t> raw(a.size());
    std::memcpy(raw.data(), a.data(), a.size() * sizeof(double));
    std::sort(raw.begin(), raw.end());
    return raw;
}
bool ascending(double x, double y) {
    return !std::isnan(x) && (std::isnan(y) || x < y);
}
template<class Run>
void check_fp(const char* name, std::vector<double> a, Run run) {
    const auto before = bits(a);
    run(a);
    check(std::is_sorted(a.begin(), a.end(), ascending), name);
    check(bits(a) == before, "permutation including NaN payload and sign of zero");
}

void regressions(bool probe) {
    oblivone::parallel_options p;
    p.threads = 2;
    p.min_n = 0;
    oblivone::advanced::options q;
    q.threads = 2;
    q.min_n = 0;
    const double nan = std::numeric_limits<double>::quiet_NaN();
    std::vector<double> almost_nan(64, nan);
    almost_nan[62] = 1.;
    check_fp("parallel first finite", almost_nan, [&](auto& a) {
        oblivone::parallel_sort(a, {}, p);
    });
    check_fp("advanced first finite", almost_nan, [&](auto& a) {
        oblivone::advanced::parallel_sort(a, {}, q);
    });
    auto by_abs = [](int v) { return std::uint64_t(std::abs(v)); };
    std::vector<int> a;
    for (int i = 0; i < 16; ++i) a.insert(a.end(), {-3, 1, 0, 2});
    auto ref = a, c = a;
    std::sort(ref.begin(), ref.end(), [](int x, int y) {return std::abs(x) < std::abs(y);});
    oblivone::parallel_sort_by(a, by_abs, {}, p);
    oblivone::advanced::parallel_sort_by(c, by_abs, {}, q);
    check(a == ref, "parallel arithmetic projection");
    check(c == ref, "advanced arithmetic projection");
    if (probe) return;

    const double big = (std::numeric_limits<double>::max)();
    const double inf = std::numeric_limits<double>::infinity();
    const double tiny = std::numeric_limits<double>::denorm_min();
    std::mt19937_64 rng(2718);
    for (const auto& pattern : std::vector<std::vector<double>>{
             {-big, big, 0., -1., 1.}, {0., inf, -inf, 3., -1.}, {0., tiny, 2*tiny, 1e-310},
             {nan, -0., +0., -inf, inf, std::nan("91"), -nan, 1., 1., -2.},
             {1., std::nextafter(1., 2.), std::nextafter(1., 0.)}}) {
        std::vector<double> values(8193);
        for (auto& x : values) x = pattern[rng() % pattern.size()];
        for (bool cache : {false, true}) {
            oblivone::options opt;
            opt.cache_bucket_index = cache;
            check_fp("serial extremes", values, [&](auto& v) {oblivone::sort(v, opt);});
            check_fp("parallel extremes", values, [&](auto& v) {oblivone::parallel_sort(v, opt, p);});
            check_fp("advanced extremes", values, [&](auto& v) {oblivone::advanced::parallel_sort(v, opt, q);});
        }
    }
    std::vector<double> raw(65537);
    for (auto& x : raw) {
        const auto word = rng();
        std::memcpy(&x, &word, sizeof(x));
    }
    check_fp("random bit patterns", raw, [&](auto& v) {oblivone::parallel_sort(v, {}, p);});
    check_fp("projected bit patterns", raw, [&](auto& v) {
        oblivone::parallel_sort_by(v, [](double x){return oblivone::key_of(x);}, {}, p);
    });
    std::vector<double> huge(2000000, nan);
    huge[huge.size()-2] = 1.;
    check_fp("default parallel NaNs", huge, [](auto& v) {oblivone::parallel_sort(v);});
    std::vector<int> ints(2000000);
    for (auto& x : ints) x = int(rng() % 9999) - 4999;
    auto before = ints;
    oblivone::parallel_sort_by(ints, by_abs);
    check(std::is_sorted(ints.begin(), ints.end(), [&](int x,int y){return by_abs(x)<by_abs(y);}),
          "default parallel abs");
    std::sort(before.begin(), before.end());
    std::sort(ints.begin(), ints.end());
    check(ints == before, "default abs multiset");
}

void pool_reuse() {
    oblivone::thread_pool pool(4);
    std::atomic<int> calls{0};
    try {
        pool.run(31, [](unsigned i) {if (i == 9) throw std::runtime_error("expected");});
        check(false, "pool must propagate exception");
    } catch (const std::runtime_error&) {}
    for (int i = 0; i < 50; ++i) pool.run(19, [&](unsigned){ ++calls; });
    check(calls.load() == 950, "reuse pool after exception");
}
}
int main(int argc, char**) {
    regressions(argc > 1);
    pool_reuse();
    return failed ? 1 : 0;
}

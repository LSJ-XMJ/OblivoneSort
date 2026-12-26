// Audit the first projection independently of timing, ordered shortcuts and
// thread scheduling. Counts describe the input supplied to make_projection.
#include <oblivone/sort.hpp>
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <numeric>
#include <random>
#include <vector>

namespace {
template<class T>
void inspect(const char* pattern, const std::vector<T>& v,
             std::size_t load, std::size_t samples, std::size_t limit) {
    oblivone::options opt;
    opt.slot_load = load;
    opt.sample_size = samples;
    opt.bucket_limit = limit;
    const auto n = v.size();
    const auto slots = oblivone::detail::range_slots<T, oblivone::detail::native_key>(n, 0, opt);
    const oblivone::detail::native_key key{};
    auto p = oblivone::detail::make_projection(v.data(), n, key, slots, limit, samples);
    std::vector<std::uint32_t> counts(p.slots);
    oblivone::detail::with_index<T>(p,key,[&](auto index){
        for (auto x : v) ++counts[index(x)];
    });
    std::size_t holes = 0, single = 0, extra = 0, largest = 0, small = 0, large = 0;
    for (std::size_t c : counts) {
        if (!c) ++holes;
        if (c == 1) ++single;
        if (c > 1) {
            extra += c - 1;
            if (!p.exact && !p.constant) {
                if (c < opt.leaf_sort) small += c;
                else large += c;
            }
        }
        largest = (std::max)(largest,c);
    }
    if (n != p.slots - holes + extra) std::abort();
    std::printf("%s,%zu,%zu,%zu,%zu,%zu,%zu,%zu,%zu,%zu,%zu,%zu,%d\n",
                pattern,n,load,samples,limit,p.slots,holes,single,extra,
                largest,small,large,int(p.exact || p.constant));
}
}
int main(int argc, char** argv) {
    const auto n = argc > 1 ? std::strtoull(argv[1],nullptr,10) : 1000000ull;
    const auto load = argc > 2 ? std::strtoull(argv[2],nullptr,10) : 0ull;
    const auto samples = argc > 3 ? std::strtoull(argv[3],nullptr,10) : 256ull;
    const auto limit = argc > 4 ? std::strtoull(argv[4],nullptr,10) : 65536ull;
    if (n < 2 || n > UINT32_MAX || !limit) return 2;
    std::puts("pattern,n,slot_load,sample_size,limit,slots,empty,singletons,collisions,largest,small_items,large_items,exact_key");
    std::mt19937_64 rng(424242);
    std::uniform_real_distribution<double> d(-1.,1.);
    std::normal_distribution<double> normal;
    std::vector<double> a(n);
    for (auto& x : a) x = d(rng);
    inspect("random",a,load,samples,limit);
    a.back() = 1e6;
    inspect("outlier",a,load,samples,limit);
    rng.seed(424242);
    for (auto& x : a) x = normal(rng);
    inspect("normal",a,load,samples,limit);
    rng.seed(424242);
    for (std::size_t i = 0; i < n; ++i) a[i] = d(rng) + (i%2 ? 1e6 : -1e6);
    inspect("two_clusters",a,load,samples,limit);
    std::vector<std::uint32_t> v(n);
    std::iota(v.begin(),v.end(),0u);
    inspect("u32_permutation",v,load,samples,limit);
    for (auto& x : v) x = static_cast<std::uint32_t>(rng()%100);
    inspect("u32_dense",v,load,samples,limit);
}

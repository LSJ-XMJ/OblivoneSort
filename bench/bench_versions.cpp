#include <oblivone/parallel.hpp>
#include <oblivone/version.hpp>
#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <random>
#include <string>
#include <vector>

const char* previous_version();
template<class T> void previous(T*, std::size_t, unsigned);

namespace {
using clock_type = std::chrono::steady_clock;
template<class T>
void measure(const std::string& pattern, const std::vector<T>& input,
             unsigned threads, int repeat, bool sweep) {
    auto ref = input;
    std::sort(ref.begin(), ref.end());
    const auto n = input.size();
    const int versions = sweep ? 8 : 2;
    for (int round = -1; round < repeat; ++round) {
        for (int k = 0; k < versions; ++k) {
            const int version = (k + round + versions) % versions;
            auto data = input;
            oblivone::parallel_options p;
            p.threads = threads;
            p.min_n = 0;
            oblivone::options opt;
            const char* name = version ? oblivone::version : previous_version();
            if (version >= 2 && version <= 5) {
                opt.slot_load = std::size_t(1) << (version-2);
                name = version == 2 ? "load1" : version == 3 ? "load2" :
                       version == 4 ? "load4" : "load8";
            }
            if (version == 6) { opt.sample_size = 0; name = "full"; }
            if (version == 7) { opt.cache_bucket_index = true; name = "cached"; }
            auto begin = clock_type::now();
            if (!version) previous(data.data(), n, threads);
            else if (threads == 1) oblivone::sort(data, opt);
            else oblivone::parallel_sort(data, opt, p);
            const auto end = clock_type::now();
            if (data != ref) {
                std::fprintf(stderr, "FAIL %s %s n=%zu threads=%u\n", name,
                             pattern.c_str(), n, threads);
                std::exit(1);
            }
            if (round >= 0) {
                std::printf("%s,%s,%zu,%u,%d,%.6f\n", name, pattern.c_str(), n,
                    threads, round+1, std::chrono::duration<double,std::milli>(end-begin).count());
                std::fflush(stdout);
            }
        }
    }
}
}

int main(int argc, char** argv) {
    const auto n = argc > 1 ? std::strtoull(argv[1], nullptr, 10) : 1000000ull;
    const auto threads = argc > 2 ? static_cast<unsigned>(std::atoi(argv[2])) : 1u;
    const auto repeat = argc > 3 ? std::atoi(argv[3]) : 5;
    const std::string filter = argc > 4 ? argv[4] : "all";
    const bool sweep = argc > 5 && std::string(argv[5]) == "sweep";
    const auto seed = argc > 6 ? std::strtoull(argv[6], nullptr, 10) : 424242ull;
    if (n < 2 || n > UINT32_MAX || !threads || repeat < 1) return 2;
    std::puts("version,pattern,n,threads,round,ms");
    const std::vector<std::string> names = {
        "random","outlier","normal","few","sorted","reverse","organ","runs",
        "sawtooth","near_0.1","near_1","near_5","push_front","push_back","equal",
        "u32_permutation","u32_dense","u32_full","two_clusters",
        "few_fraction","few_rare","few64","valley","fraction1024","discrete4096",
        "f32_random","i32_full","u64_full","u32_range24","u32_range16","u32_clusters","u32_near"
    };
    bool matched = false;
    for (const auto& pattern : names) {
        if (filter != "all" && ("," + filter + ",").find("," + pattern + ",") == std::string::npos)
            continue;
        matched = true;
        std::mt19937_64 rng(seed);
        if (pattern == "f32_random") {
            std::uniform_real_distribution<float> uniform(-1.f, 1.f);
            std::vector<float> v(n);
            for (auto& x : v) x = uniform(rng);
            measure(pattern, v, threads, repeat, sweep);
            continue;
        }
        if (pattern == "i32_full") {
            std::uniform_int_distribution<std::int32_t> full(INT32_MIN, INT32_MAX);
            std::vector<std::int32_t> v(n);
            for (auto& x : v) x = full(rng);
            measure(pattern, v, threads, repeat, sweep);
            continue;
        }
        if (pattern == "u64_full") {
            std::vector<std::uint64_t> v(n);
            for (auto& x : v) x = rng();
            measure(pattern, v, threads, repeat, sweep);
            continue;
        }
        if (pattern.find("u32_") == 0) {
            std::vector<std::uint32_t> v(n);
            for (std::size_t i = 0; i < n; ++i) {
                if (pattern == "u32_permutation") v[i] = static_cast<std::uint32_t>(i);
                else if (pattern == "u32_dense") v[i] = static_cast<std::uint32_t>(rng() % 100);
                else if (pattern == "u32_range24") v[i] = static_cast<std::uint32_t>(rng() & 0xffffff);
                else if (pattern == "u32_range16") v[i] = static_cast<std::uint32_t>(rng() & 0xffff);
                else if (pattern == "u32_clusters")
                    v[i] = static_cast<std::uint32_t>((rng() & 0xffffff) + (i % 2 ? 0xff000000u : 0));
                else v[i] = static_cast<std::uint32_t>(rng());
            }
            if (pattern == "u32_near") {
                std::sort(v.begin(), v.end());
                for (std::size_t j = 0; j < n / 100; ++j) {
                    const auto x = rng() % n;
                    const auto y = rng() % n;
                    std::swap(v[x], v[y]);
                }
            }
            if (pattern == "u32_permutation") std::shuffle(v.begin(), v.end(), rng);
            measure(pattern, v, threads, repeat, sweep);
            continue;
        }
        std::uniform_real_distribution<double> uniform(-1., 1.);
        std::normal_distribution<double> normal;
        std::vector<double> v(n);
        for (std::size_t i = 0; i < n; ++i) {
            if (pattern == "few") v[i] = double(rng() % 10);
            else if (pattern == "few_fraction") v[i] = (double(rng() % 7) - 3.) / 10.;
            else if (pattern == "few_rare") v[i] = double(rng() % 10);
            else if (pattern == "few64") v[i] = double(rng() % 64);
            else if (pattern == "valley") v[i] = -double((std::min)(i, v.size()-i));
            else if (pattern == "fraction1024") v[i] = double(rng() % 1024) / 10.;
            else if (pattern == "discrete4096") v[i] = double(rng() % 4096);
            else if (pattern == "equal") v[i] = 1.;
            else if (pattern == "organ") v[i] = double((std::min)(i, v.size()-i));
            else if (pattern == "sawtooth") v[i] = double(i % 1000);
            else if (pattern == "normal") v[i] = normal(rng);
            else if (pattern == "two_clusters") v[i] = uniform(rng) + (i % 2 ? 1.e6 : -1.e6);
            else v[i] = uniform(rng);
        }
        if (pattern == "few_rare") v.back() = 0.0001;
        if (pattern == "outlier") v.back() = 1.e6;
        if (pattern == "runs") {
            for (std::size_t i = 0; i < v.size(); i += 1024)
                std::sort(v.begin()+i, v.begin()+(std::min)(i+1024,v.size()));
        }
        if (pattern == "sorted" || pattern == "reverse" ||
            pattern.find("near_") == 0 || pattern.find("push_") == 0) {
            std::sort(v.begin(), v.end());
            if (pattern == "reverse") std::reverse(v.begin(), v.end());
            if (pattern == "push_front") std::rotate(v.begin(), v.end()-1, v.end());
            if (pattern == "push_back") std::rotate(v.begin(), v.begin()+1, v.end());
            if (pattern.find("near_") == 0) {
                const auto div = pattern == "near_5" ? 20 : pattern == "near_1" ? 100 : 1000;
                for (std::size_t j = 0; j < n/div; ++j) {
                    const auto x = rng() % n;
                    const auto y = rng() % n;
                    std::swap(v[x], v[y]);
                }
            }
        }
        measure(pattern, v, threads, repeat, sweep);
    }
    return matched ? 0 : 2;
}

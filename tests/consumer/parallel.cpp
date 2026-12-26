#include <oblivone/parallel.hpp>
#include <algorithm>
#include <vector>
int main() {
    oblivone::thread_pool pool(2);
    oblivone::parallel_options p;
    p.pool = &pool;
    p.min_n = 0;
    std::vector<double> a(8192);
    for (int i=0; i<8192; ++i) a[i] = double((193*i) % 8192);
    oblivone::workspace<double> work;
    oblivone::parallel_sort(a, work, {}, p);
    if (!std::is_sorted(a.begin(), a.end())) return 1;
    std::swap(a[0], a[8000]);
    oblivone::parallel_sort_by(a, [](double x) {return oblivone::key_of(-x);}, work, {}, p);
    for (int i=0; i<8192; ++i) if (a[i] != 8191-i) return 1;
    return 0;
}

// Compile this translation unit only against the unmodified 3.0.0 headers.
// Isolate all template instantiations from the current version.
#define oblivone oblivone_previous
#include <oblivone/parallel.hpp>
#include <oblivone/version.hpp>
#undef oblivone
#include <cstdint>

const char* previous_version() { return oblivone_previous::version; }

template<class T>
void previous(T* a, std::size_t n, unsigned threads) {
    if (threads == 1) oblivone_previous::sort(a, n);
    else {
        oblivone_previous::parallel_options p;
        p.threads = threads;
        p.min_n = 0;
        oblivone_previous::parallel_sort(a, n, {}, p);
    }
}
template void previous(double*, std::size_t, unsigned);
template void previous(std::uint32_t*, std::size_t, unsigned);
template void previous(float*, std::size_t, unsigned);
template void previous(std::int32_t*, std::size_t, unsigned);
template void previous(std::uint64_t*, std::size_t, unsigned);

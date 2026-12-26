#include <oblivone/sort.hpp>
#include <oblivone/version.hpp>
#include <algorithm>
#include <cstring>
#include <vector>
#if __has_include(<oblivone/advanced/sort.hpp>)
#error "experimental headers must not be installed"
#endif
int main() {
    std::vector<int> a(8192);
    for (int i=0; i<8192; ++i) a[i] = (193*i) % 8192;
    oblivone::workspace<int> work;
    oblivone::sort(a, work);
    for (int i=0; i<8192; ++i) if (a[i] != i) return 1;
    return std::strcmp(oblivone::version, "3.1.0") != 0;
}

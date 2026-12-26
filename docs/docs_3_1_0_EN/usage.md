# Using 3.1.0

> Translation may contain errors. The Chinese documentation is authoritative. 翻译可能有误，以中文为准。

Use `<oblivone/sort.hpp>` for `sort` and `sort_by`. Use `<oblivone/parallel.hpp>` for `parallel_sort`, `parallel_sort_by` and `thread_pool`. Pass a vector or a pointer and count. Elements must be default constructible, copy assignable, movable and swappable. Custom projections must encode the desired order after conversion to uint64_t. Parallel projections and fallbacks must be reentrant and thread-safe.

```cpp
#include <oblivone/parallel.hpp>
#include <vector>

void order(std::vector<int>& a, oblivone::workspace<int>& work) {
    oblivone::options opt;
    opt.slot_load = 1;
    oblivone::parallel_options par;
    par.threads = 4;
    oblivone::parallel_sort_by(a, [](int x) {
        return oblivone::key_of(-static_cast<long long>(x));
    }, work, opt, par);
}
```

A caller-owned `workspace<T>` can retain the element buffer and optional 16-bit index cache across successive calls. Place it after the input for `sort` and `parallel_sort` or after the projection for `sort_by` and `parallel_sort_by`. The existing overloads still use temporary storage. `reserve(n)` prepares n elements, `capacity()` reports the element capacity, and `release()` frees both arrays. A smaller batch can retain capacity and resources from an earlier batch. Workspaces are movable and non-copyable. Each concurrent or nested call needs its own workspace.

The default top-level cutoff is 96. Set `slot_load` to zero for automatic sizing or a positive target occupancy. The default floating-point `sample_size` is 256. Zero scans all values. The default parallel threshold is two million. The sort is unstable and normally needs an additional n-element buffer. Rebuild all translation units together. CMake exports `oblivone::oblivone` and `oblivone::parallel`. Experimental headers are excluded from installation.

[Full configuration](../docs_3_1_0/usage.md)

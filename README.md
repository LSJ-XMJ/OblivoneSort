# OblivoneSort 3.1.0

C++17 头文件排序库，Apache-2.0。适合可映射为数值键的数据。排序不稳定，无第三方运行时依赖。

[项目 DOI](https://doi.org/10.5281/zenodo.23675733) · [English](#english)

**先算位置，再修正冲突和空位。** 例如把 `[100,12,0,40,11,90]` 映射到六个候选位置，得到 `[5,0,0,2,0,5]`。位置 0 有三个元素，位置 1 为空。计数的前缀和把位置 2 的实际起点修正为 3。此时 40 已在最终位置，只需处理它左右两组的内部顺序。

## 快速使用

```cpp
#include <oblivone/sort.hpp>
#include <vector>

int main() {
    std::vector<double> values{100, 12, 0, 40, 11, 90};
    oblivone::sort(values);
    return values[3] == 40 ? 0 : 1;
}
```

`sort` 和 `sort_by` 支持指针加长度或 `std::vector`。默认浮点顺序将 NaN 放在最后，正负零等价。小数组走回退路径。一般分布路径需要额外 n 个元素的缓冲区及下标表。

```cpp
#include <oblivone/parallel.hpp>
#include <vector>

struct Entry { int score; int id; };

void rank_entries(std::vector<Entry>& entries) {
    oblivone::parallel_options par;
    par.threads = 4;
    oblivone::parallel_sort_by(entries, [](const Entry& e) {
        return oblivone::key_of(e.score);
    }, {}, par);
}
```

自定义键须确定、保序且可转换为 `uint64_t`。并行调用的键函数和回退函数须线程安全。默认少于 2,000,000 个元素时使用串行实现。`advanced/` 是实验后端，安装时排除。

## 连续排序时复用缓冲区

`workspace<T>` 由调用者持有，串行和并行接口可以先后共用。已有调用仍然在每次排序结束时释放临时存储。

```cpp
#include <oblivone/parallel.hpp>
#include <vector>

void sort_batches(std::vector<std::vector<double>>& batches) {
    oblivone::workspace<double> work;
    oblivone::thread_pool pool(4);
    oblivone::parallel_options par;
    par.pool = &pool;
    par.threads = 4;
    for (auto& batch : batches)
        oblivone::parallel_sort(batch, work, {}, par);
}
```

- `sort(values, work, opt)` 和 `parallel_sort(values, work, opt, par)` 在输入后接缓冲区。指针形式先传指针和长度。自定义键形式在键函数后传缓冲区，例如 `sort_by(entries, key, work, opt)`。
- 无需预先分配。`work.reserve(n)` 可提前分配 n 个元素，`capacity()` 返回当前元素容量。只有需要更大容量时才重新分配。开启 `cache_bucket_index` 后，下标缓存也会按需保留。
- 缓冲区可以移动，不能复制。同一实例不能同时用于多个排序调用或嵌套调用。对象及其持有的资源可能保留到下一次覆盖、扩容、`work.release()` 或析构。`release()` 释放元素和下标存储。
- 线程池只控制并行执行。默认规模阈值以下会走串行路径，仍可复用 `work`。

## 构建和使用

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=ON
cmake --build build --config Release -j 8
ctest --test-dir build -C Release --output-on-failure
cmake --install build --config Release --prefix ./pkg
```

在使用方工程配置 `CMAKE_PREFIX_PATH` 指向安装目录，然后选择相应目标。

```cmake
find_package(oblivone 3.1 CONFIG REQUIRED)
target_link_libraries(app PRIVATE oblivone::parallel)
# 仅串行使用 oblivone::oblivone
```

## 3.1.0 的改动

- 输入能分成两段单调序列时，按边界关系选择旋转或归并。任一段验证失败时走常规排序。
- 对重复较多的原生浮点值，先抽样建立小表。与样本逐位匹配的值按次数写回，少量漏采的有限值逐个保留。超出容量时回到常规排序。并行模式让各线程独立验证和计数。
- 原生数值的局部分组在自动模式下通常取至多 4,096 个候选位置，紧凑整数可按键域扩展。相邻的小组按顺序一起整理，大组仍单独递归。显式设置 `slot_load` 时按指定负载分组。
- 32 位及更窄的原生整数支持定点下标计算。当 32 位整数子区间的键跨度需要三个字节表示时，可在一次遍历中统计三个字节的频数，复用现有缓冲区依次写回。
- 两段归并可直接使用 `workspace<T>` 暂存短段。大输入可以按每个工作线程四块分配计数和写入任务，线程数仍受本次调用限制。

## 从 2.x 升级

- 一张表承担计数、起点、写指针和终点的工作。紧凑整数键可直接按次数输出，记录按完整载荷搬运。
- 默认浮点顺序支持抽样边界和分段映射。自定义键始终按投影后的键排序。
- 新增 `slot_load` 和 `sample_size`，可调节候选位置密度和边界估计。`bench_positions` 可以直接查看冲突、空位和最大组。
- 正式并行路径复用同一块元素缓冲区。修复分块以 NaN 开头及算术类型自定义键的错序。
- 头文件与参数布局有变化，升级时请用同一版本重编译全部翻译单元。

查看[下标原理](docs/docs_3_1_0/design.md)、[参数与迁移](docs/docs_3_1_0/usage.md)、[并行实现](docs/docs_3_1_0/parallel-design.md)和[测试与原始数据](docs/docs_3_1_0/test-record.md)。性能取决于分布、记录大小及机器。需要稳定排序时请选择稳定算法。

## English

Translation may contain errors. The Chinese documentation is authoritative.

Repeated calls can share an optional `oblivone::workspace<T>`. Pass it after the input, or after the key for projected records. Use separate instances for concurrent calls. Call `release()` to free retained storage.

Version 3.1.0 adds two-run detection, verified counts for repeated floating-point values, denser local tables and byte-wise sorting for eligible 32-bit integer groups. Two-run merges can buffer the shorter run in the workspace.

OblivoneSort is a C++17 header-only, unstable distribution sort. It estimates positions, corrects collisions and holes with prefix counts, and resolves local order. See [design](docs/docs_3_1_0_EN/design.md), [usage](docs/docs_3_1_0_EN/usage.md) and [measurements](docs/docs_3_1_0_EN/test-record.md).

Include `<oblivone/sort.hpp>` and call `oblivone::sort(values)` for serial use. Include `<oblivone/parallel.hpp>` and call `oblivone::parallel_sort(values)` for parallel use. The default numeric order places NaNs last and treats signed zeros as equal. Distribution normally requires space for n extra elements. Rebuild all translation units when upgrading to 3.1.0.

[Apache-2.0](LICENSE) · [Authors](AUTHORS) · [Change log](CHANGELOG.md)

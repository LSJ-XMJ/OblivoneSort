# 3.1.0 使用与迁移

## 入口

```cpp
#include <oblivone/sort.hpp>
#include <oblivone/parallel.hpp>
#include <vector>

void example(std::vector<double>& x, std::vector<int>& y) {
    oblivone::options opt;
    opt.slot_load = 1;
    opt.sample_size = 0;
    oblivone::sort(x, opt);

    oblivone::thread_pool pool(4);
    oblivone::parallel_options par;
    par.pool = &pool;
    par.min_n = 1000;
    oblivone::parallel_sort_by(y, [](int v) {
        return oblivone::key_of(-static_cast<long long>(v));
    }, {}, par);
}
```

只用串行 API 时只需 `<oblivone/sort.hpp>`。`sort`、`sort_by`、`xsort`、`xsort_by`、`parallel_sort` 和 `parallel_sort_by` 支持指针加长度、`std::vector<T>` 两种形式。需要连续可写存储，元素须能默认构造、复制赋值、移动和交换。`std::vector<bool>` 没有适用的连续指针接口。

默认键支持标准至多 64 位整数、IEEE 754 float 和 double。NaN 放在所有非 NaN 后，所有 NaN 等价，正负零等价。不要启用假定不存在 NaN 或无穷大的编译选项。自定义键的返回值转换为 `uint64_t` 后决定顺序。对有符号数、浮点字段使用 `oblivone::key_of`。自定义键在排序期间须保持确定，不能根据调用次数或元素地址返回不同顺序。

可在最后一个参数传入 `fallback(first, last, less)`。须使用传入比较器排序半开区间。并行调用中的键和回退函数都应可重入且线程安全。同一线程池请由一个调用方使用，不得从任务内部在该池再次执行 `run`。

## 复用缓冲区

```cpp
#include <oblivone/parallel.hpp>
#include <vector>

struct Entry { int score, id; };

void process(std::vector<Entry>& a, std::vector<Entry>& b) {
    oblivone::workspace<Entry> work;
    work.reserve(a.size());
    auto score = [](const Entry& x) { return oblivone::key_of(x.score); };
    oblivone::sort_by(a, score, work);
    oblivone::parallel_sort_by(b, score, work);
    work.release();
}
```

| 默认数值 | 自定义键 |
|---|---|
| `sort(a, work, opt)` | `sort_by(a, key, work, opt)` |
| `parallel_sort(a, work, opt, par)` | `parallel_sort_by(a, key, work, opt, par)` |

指针形式将 a 换为指针与长度。`work` 在键函数之后、选项之前。省略工作区时仍按次管理临时存储。别名 `xsort` 与 `xsort_by` 保留原参数。

工作区可移动、不可复制。默认空，`reserve(n)` 可提前构造 n 个元素，`capacity()` 表示元素容量。常规分布按需扩展到 n，重叠两段归并只要求容纳短段。工作区按历史需求保留容量，启用位置缓存时还可能保留 2n 字节。`release()` 释放两块存储。元素所持的资源可能保留至覆盖、扩容、释放或析构。较小批次不会自动缩容。工作区不保存线程、位置表或计数行。

一次调用结束后可继续用于串行或并行排序。并发或嵌套调用必须分别提供工作区。线程抛出的异常在当前阶段结束后传回。异常后可再次使用工作区，输入可能已被部分改写。

## 排序选项

| `options` 参数 | 默认值 | 用途 |
|---|---:|---|
| small_top | 96 | 顶层小于等于此值交给回退 |
| small_sort | 16 | 进入递归计算时小于此值回退 |
| leaf_sort | 22 | 分布后小于此值的组直接收尾 |
| scan_threshold | 256 | 嵌套段超过此大小检查单调性，0 关闭 |
| max_depth | 16 | 深度上限 |
| bucket_limit | 65536 | 串行位置表上限，0 与 1 均回退 |
| cache_bucket_index | false | 有效时保留 16 位位置，避免第二遍计算；约 2n 字节 |
| slot_load | 0 | 0 自动，正数指定每个候选位置的目标平均元素数 |
| sample_size | 256 | 原生浮点的边界估计样本目标数，0 使用整段 |

`slot_load=1` 可以在上限内尝试一元素一位置。实际冲突数由输入决定。默认配置限制活跃位置数，减少随机写和空位扫描。串行缓存要求 `min(n,bucket_limit) <= 65536`。并行根按实际位置数判断。超出 16 位容量的层不写缓存。

## 并行选项

| `parallel_options` 参数 | 默认值 | 用途 |
|---|---:|---|
| threads | 0 | 自动，少于 1,000 万请求 4 个线程，否则 12 个，受硬件限制 |
| min_n | 2000000 | 小于此值走串行 |
| max_buckets | 65536 | 根层位置上限，0 不额外限制 |
| coarse_buckets | 0 | 通常取 `clamp(n/8000,512,1024)`，整数和浮点的例外见[并行设计](parallel-design.md) |
| local_bucket_limit | 0 | 原生自动模式取 4096，其他情况按 n 取 1024、2048、4096，分界为 300 万和 1500 万。自动值受串行上限限制，显式值覆盖局部上限 |
| scratch_budget | 0 | 可选的并发组工作量限制，见[并行设计](parallel-design.md) |
| pool | nullptr | 空指针时按次创建线程池 |

## 从 3.0.0 迁移

已有调用可保持原样。需要复用时使用上述四个接口，并在 CMake 中请求 `find_package(oblivone 3.1 CONFIG REQUIRED)`。等价记录的相对顺序和回退调用次数可能改变。升级时请用同一版本重编译所有翻译单元。[安装与链接示例](../../README.md)。

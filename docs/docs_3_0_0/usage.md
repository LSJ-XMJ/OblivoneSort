# 3.0.0 使用与迁移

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
| coarse_buckets | 0 | 自动取 `clamp(n/8000,512,1024)`，并受 n 限制 |
| local_bucket_limit | 0 | 自动取 1024、2048、4096，分界为 300 万和 1500 万，同时受串行上限限制 |
| scratch_budget | 0 | 可选的并发组工作量限制，见[并行设计](parallel-design.md) |
| pool | nullptr | 空指针时按次创建线程池 |

## 从 2.0.1 迁移

原入口和参数顺序保留，两项新参数追加在 `options` 末尾。`small_top` 从 48 调为 96。显式 `slot_load` 可以覆盖自动位置数，`bucket_limit` 本身仅表示上限。临时空间和回退调用次数可能改变，等价记录的相对顺序没有保证。所有翻译单元须一起重编译。3.0 的 CMake 配置使用同主版本兼容规则。安装与外部项目示例见[项目说明](../../README.md)。

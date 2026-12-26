# 3.1.0 测试记录

2026-12-26，Windows 11 x64，Intel Core i5-13500H。机器没有固定频率或绑核。下表单位均为毫秒，线程数为请求值。耗时包含排序调用内部的分配、线程池创建及释放。未复用 `workspace` 或外部线程池，未计入生成和复制输入的时间。不同编译选项下的成绩分开列出。

## 与 3.0.0 配对比较

使用 [3.0.0 正式源码包](https://github.com/LSJ-XMJ/OblivoneSort/releases/tag/v3.0.0) 中的头文件和本版 [bench_versions](../../bench/bench_versions.cpp)。MinGW GCC 15.2.0，`-O3 -DNDEBUG -std=gnu++17`。同一进程内使用独立命名空间。每对使用相同的输入，轮换执行顺序，每次均与 `std::sort` 的完整结果比较。串行调用 `sort`。并行调用 `parallel_sort`，设置 `min_n=0`。其他参数取默认值。单调检查、旋转或两段归并可能只使用调用线程。

- 单线程 n=1,000,000，32 种输入。请求 12 线程 n=10,000,000，12 种输入。种子 124013、471182、549923，每种子、每模式、每版本预热 1 轮后计时 6 轮，每版本每组 18 轮。全部 1,584 次计时的输出均匹配参考结果。
- [44 组汇总](test-data/summary.csv)中有 41 组的 3.1.0 中位耗时较低，36 组至少胜出 14 轮。倍率为 3.0.0 的中位耗时除以 3.1.0 的中位耗时。汇总中的 `median_paired_speedup` 先逐对相除再取中位数，两种计算可能得出不同的方向。[逐轮数据](test-data/paired.csv)保留种子和轮次。
- `random` 是均匀随机 double，`few` 取十个不同整数值的 double，`organ` 先升后降。`sawtooth` 按下标对 1000 取余。`push_front` 把有序数组最后一项移到开头。`u32_full` 和 `u32_range16` 分别取无符号 32 位全域和低 16 位。

| 线程 | 模式 | 3.0.0 | 3.1.0 | 倍率 | 新版胜出 |
|---:|---|---:|---:|---:|---:|
| 1 | random | 24.996 | 19.993 | 1.250× | 17/18 |
| 1 | normal | 23.145 | 18.426 | 1.256× | 18/18 |
| 1 | few | 12.334 | 4.517 | 2.731× | 18/18 |
| 1 | organ | 17.483 | 4.991 | 3.503× | 18/18 |
| 1 | sawtooth | 11.852 | 12.308 | 0.963× | 13/18 |
| 1 | u32_full | 18.712 | 10.317 | 1.814× | 18/18 |
| 1 | u32_range16 | 2.991 | 3.335 | 0.897× | 4/18 |
| 12 | random | 51.337 | 39.796 | 1.290× | 18/18 |
| 12 | normal | 51.013 | 43.434 | 1.175× | 18/18 |
| 12 | few | 33.306 | 8.750 | 3.806× | 18/18 |
| 12 | organ | 57.245 | 49.556 | 1.155× | 15/18 |
| 12 | push_front | 22.452 | 25.689 | 0.874× | 6/18 |
| 12 | u32_full | 34.917 | 24.851 | 1.405× | 18/18 |

## 三项中位耗时上升的复测

使用新种子 9103、129001、876341，各预热 1 轮后计时 8 轮，其他条件保持不变。每组每版本 24 轮。[独立数据](test-data/recheck.csv)与首轮分开统计。

| 线程 | 模式 | 3.0.0 | 3.1.0 | 倍率 | 新版胜出 |
|---:|---|---:|---:|---:|---:|
| 1 | sawtooth | 12.108 | 12.198 | 0.993× | 16/24 |
| 1 | u32_range16 | 4.251 | 3.396 | 1.252× | 13/24 |
| 12 | push_front | 25.923 | 28.813 | 0.900× | 9/24 |

请求 12 线程的首项错位输入在两轮中都较慢，复测耗时增加约 11%。此模式在准备阶段就完成了旋转，请求线程数并不代表实际用到了 12 个工作线程。单线程锯齿输入的两组中位数相差不到 1%，逐对比较时新版胜出 16 轮。16 位范围整数的复测方向反转，不能据此认定持续退步或稳定提速。

## 外部算法比较

同一台机器，MinGW GCC 15.2.0，`-std=c++20 -O2 -pthread`，Boost 1.89.0 和 gfx TimSort。每种输入用 `mt19937_64` 生成，种子为 424242 加模式序号。13 种 double 输入，n=1,000,000 时单线程或请求 4 线程，n=10,000,000 时单线程或请求 12 线程。并行 `min_n=1000`。每个组合轮换算法顺序，计时 3 次取中位数。该测试仅验证有序性，未单独比对元素多集。

[完整的 286 项中位数](test-data/external.csv)中，`oblivone` 是串行接口，`simple` 是正式并行接口。`advanced` 是源码中的实验后端，未计入下表。外部单线程选取 std::sort、std::stable_sort、pdqsort、spreadsort 和 TimSort 中耗时最低者。外部并行从 Boost 的 block_indirect_sort、sample_sort 和 parallel_stable_sort 中选取。以下均为 n=10,000,000。

| 模式 | 本版单线程 | 最快外部单线程 | 本版 12 线程 | 最快外部 12 线程 |
|---|---:|---|---:|---|
| random | 233.426 | spreadsort 576.038 | 43.366 | boost_block 152.675 |
| sorted | 13.880 | timsort 12.357 | 17.398 | boost_stable 17.971 |
| reverse | 21.524 | timsort 21.140 | 23.898 | boost_sample 25.901 |
| organ | 47.337 | timsort 54.160 | 53.110 | boost_block 36.361 |
| sawtooth | 124.446 | spreadsort 247.815 | 33.618 | boost_block 64.057 |
| few | 25.511 | pdqsort 98.851 | 7.705 | boost_block 36.401 |
| runs | 200.570 | spreadsort 615.614 | 42.697 | boost_block 116.931 |
| push_front | 26.973 | timsort 25.328 | 31.907 | boost_sample 29.645 |
| push_back | 25.271 | timsort 26.774 | 25.370 | boost_sample 46.074 |

本机随机输入和部分重复输入的耗时低于本表的外部算法。单线程有序、逆序和首项错位输入中 TimSort 更快。请求 12 线程时，先升后降和首项错位分别落后于 Boost 的 block_indirect_sort 和 sample_sort。不同分布的差距不能外推到其他机器或记录类型。

## 正确性与额外空间

Windows x64 C++17 Release，MinGW GCC 15.2.0 与 MSVC 19.39.33522 各通过 CTest 13/13。GCC 安装后独立串行和并行工程通过 2/2，安装目录排除了 `advanced`。另用 GCC 运行 `fuzz_sort 200000 310`、`fuzz_cache 100000 310`，并对 float 和 double 各做 1,200 次位模式多集与有序性检查，种子 301123。并发回归测试覆盖线程数限制、工作线程异常传递与异常后的复用。

串行 `sort_by` 输入由等长的递增偶数段和递增奇数段组成。记录构造时增加存活计数，销毁时减少。n 为 8,192、131,072 和 1,048,576。每个规模先测普通调用，再预留 n 个元素后连续归并两次，最后测试旋转。两个编译器在两次预留归并中的输入以外峰值均为 n 个活记录。旋转对照为 n+1。此处统计活对象数，未计量进程总内存。见 [GCC](test-data/memory-gcc.csv)、[MSVC](test-data/memory-msvc.csv) 及[回归测试](../../tests/test_workspace.cpp)。

## 复现版本对比

将 3.0.0 源码解压到相邻目录 `OblivoneSort-3.0.0`。以下命令在当前源码根目录执行。

```powershell
$old = (Resolve-Path ../OblivoneSort-3.0.0/include).Path
cmake -S . -B build-perf -G "MinGW Makefiles" -DCMAKE_BUILD_TYPE=Release -DCMAKE_CXX_STANDARD=17 -DOBLIVONE_BUILD_BENCHMARKS=ON "-DOBLIVONE_PREVIOUS_INCLUDE=$old"
cmake --build build-perf --target bench_versions -j 2
$exe = "./build-perf/bench_versions.exe"
$modes = "random,normal,f32_random,u32_full,u32_permutation,u32_dense,i32_full,u64_full,few,organ,sawtooth,push_front"
foreach ($seed in 124013,471182,549923) {
    & $exe 1000000 1 6 all paired $seed
    & $exe 10000000 12 6 $modes paired $seed
}
foreach ($seed in 9103,129001,876341) {
    & $exe 1000000 1 8 "sawtooth,u32_range16" paired $seed
    & $exe 10000000 12 8 push_front paired $seed
}
```

# 3.0.0 测试记录

## 环境和方法

2026-12-26，Windows 11 x64，Intel Core i5-13500H，MinGW GCC 15.2.0，CMake Release，`-O3 -DNDEBUG -std=gnu++17`。基线为本地 2.0.1 头文件（849849c），以独立翻译单元编译，两个版本在同一进程轮换顺序。所有表的耗时单位为毫秒。每组每个版本预热一次，计时 5 次取中位数，另有注明的复测。倍率为 2.0.1 耗时除以 3.0.0 耗时，按表内数值计算。

单线程使用 `sort`。4 和 12 表示 `parallel_sort` 请求的线程数，两个版本均设 `min_n=0`，包含临时线程池成本。有序与逆序等可能在启动线程前完成。默认并行门槛仍为 200 万。输入复制、参考排序和检查不计时，每轮结果与 `std::sort` 参考输出逐元素核对。这里只衡量两个版本，未对外部排序库作性能排名。

固定种子 424242。除 u32 外均为 double。random 为 [-1,1) 均匀分布，outlier 在同一输入末尾替换一个 1,000,000，normal 为标准正态，two_clusters 为在正负 1,000,000 两侧交替加入均匀噪声。few 随机取十个值。runs 每 1024 个值升序。organ 先升后降，sawtooth 按 1000 取模。near 数字表示对升序数组做随机交换的次数占 n 的百分比。push_front 和 push_back 分别将末元素移到最前、首元素移到最后。u32_permutation 为打乱的 0 到 n−1，u32_dense 为取模 100，u32_full 为完整 32 位随机数。

## n = 10,000,000，7 种输入

| 模式 | 2.0.1 单线程 | 3.0 单线程 | 倍率 | 2.0.1 请求 12 线程 | 3.0 请求 12 线程 | 倍率 |
|---|---:|---:|---:|---:|---:|---:|
| random | 219.893 | 193.792 | 1.13 | 68.178 | 45.333 | 1.50 |
| outlier | 216.149 | 198.823 | 1.09 | 422.767 | 44.901 | 9.42 |
| normal | 247.270 | 213.423 | 1.16 | 63.937 | 45.143 | 1.42 |
| u32_permutation | 132.053 | 70.731 | 1.87 | 39.369 | 30.953 | 1.27 |
| u32_dense | 54.859 | 16.720 | 3.28 | 25.327 | 4.568 | 5.54 |
| u32_full | 168.783 | 161.771 | 1.04 | 33.348 | 27.647 | 1.21 |
| two_clusters | 316.186 | 200.415 | 1.58 | 152.796 | 40.561 | 3.77 |

原始记录见[单线程](test-data/paired-10000000-1.csv)和[12 线程](test-data/paired-10000000-12.csv)。

## n = 1,000,000，19 种输入

| 模式 | 2.0.1 单线程 | 3.0 单线程 | 倍率 | 2.0.1 请求 4 线程 | 3.0 请求 4 线程 | 倍率 |
|---|---:|---:|---:|---:|---:|---:|
| random | 21.732 | 17.150 | 1.27 | 11.242 | 8.989 | 1.25 |
| outlier | 21.027 | 17.703 | 1.19 | 52.174 | 9.967 | 5.23 |
| normal | 22.967 | 17.882 | 1.28 | 11.977 | 9.277 | 1.29 |
| few | 13.348 | 8.495 | 1.57 | 8.480 | 6.125 | 1.38 |
| sorted | 1.938 | 1.127 | 1.72 | 2.059 | 1.541 | 1.34 |
| reverse | 1.964 | 1.581 | 1.24 | 2.162 | 2.587 | 0.84 |
| organ | 19.077 | 11.012 | 1.73 | 11.730 | 7.461 | 1.57 |
| runs | 21.334 | 18.061 | 1.18 | 11.088 | 9.301 | 1.19 |
| sawtooth | 16.706 | 8.098 | 2.06 | 8.824 | 6.438 | 1.37 |
| near_0.1 | 21.624 | 13.495 | 1.60 | 9.137 | 5.493 | 1.66 |
| near_1 | 24.331 | 12.441 | 1.96 | 9.865 | 6.616 | 1.49 |
| near_5 | 22.585 | 13.337 | 1.69 | 10.110 | 6.299 | 1.61 |
| push_front | 11.567 | 5.507 | 2.10 | 6.346 | 4.010 | 1.58 |
| push_back | 13.561 | 8.311 | 1.63 | 10.345 | 7.718 | 1.34 |
| equal | 1.488 | 1.161 | 1.28 | 1.766 | 1.609 | 1.10 |
| u32_permutation | 15.330 | 6.774 | 2.26 | 6.823 | 6.061 | 1.13 |
| u32_dense | 5.645 | 1.322 | 4.27 | 5.098 | 1.934 | 2.64 |
| u32_full | 17.035 | 13.706 | 1.24 | 8.484 | 6.131 | 1.38 |
| two_clusters | 36.310 | 24.544 | 1.48 | 21.623 | 8.668 | 2.49 |

原始记录见[单线程](test-data/paired-1000000-1.csv)和[4 线程](test-data/paired-1000000-4.csv)。

以上 52 个组合中 51 个组合的 3.0 中位耗时较低。请求 4 线程的 reverse 在 5 轮中从 2.162 升至 2.587。相同环境、规模、线程设置和模式下[独立复测 31 轮](test-data/reverse-recheck.csv)为 1.937 和 1.775。两次方向不同，这个组合无确定领先结论。数据仅代表本机、上述种子和构建设置。

## 参数实验，单线程

仍使用上面的机器、编译器和输入生成方式。n = 1,000,000 重复 5 次，n = 65,536 重复 11 次。每个参数组合各预热一次。L 表示显式 slot_load，full 表示 sample_size=0，cached 开启下标缓存。此表单独计时，默认列也来自本次实验。

| n | 输入 | 默认 | L=1 | L=2 | L=4 | L=8 | full | cached |
|---:|---|---:|---:|---:|---:|---:|---:|---:|
| 1000000 | random | 17.688 | 20.545 | 21.797 | 19.311 | 23.297 | 18.923 | 19.214 |
| 1000000 | outlier | 17.722 | 20.572 | 18.837 | 21.877 | 22.196 | 20.872 | 16.952 |
| 1000000 | normal | 17.285 | 22.175 | 21.484 | 21.734 | 21.456 | 18.704 | 18.078 |
| 1000000 | u32_permutation | 6.721 | 16.658 | 16.516 | 17.420 | 15.743 | 6.394 | 7.110 |
| 65536 | random | 1.109 | 0.961 | 0.940 | 0.904 | 0.961 | 1.092 | 1.071 |
| 65536 | u32_permutation | 0.224 | 0.222 | 0.219 | 0.225 | 0.227 | 0.224 | 0.248 |

在本表 100 万项的 random 中，强制一元素一位置、关闭抽样和开启缓存都增加了中位耗时。65,536 项的 random 各档表现不同。显式 L=4 仍允许超过自动模式的 1024 个候选位置。详见[100 万项](test-data/controls.csv)和[65,536 项](test-data/controls-65536.csv)。

## 候选位置分布

`bench_positions` 为单线程确定性统计。相同机器、GCC 15.2.0 和种子，每种配置运行一次，只分析首层映射，不计时。下表为 n = 10,000,000、B = 1024 时的最大组。

| 模式 | 全量边界 | 抽样及分段 |
|---|---:|---:|
| random | 10100 | 65095 |
| outlier | 9999999 | 65095 |
| normal | 43147 | 47726 |
| two_clusters | 5000000 | 101247 |

抽样能避免这里的单点离群值挤压主体数据，但普通均匀输入的两端组会变大。对 n = 65,536 的 random，L=1 时空位与额外冲突数均为 24,575。连续整数全排列在相同上限下无冲突。详见[全量](test-data/positions-10000000-0-0.csv)、[抽样](test-data/positions-10000000-0-256.csv)、[等长位置表](test-data/positions-65536-1-256.csv)和[自动位置表](test-data/positions-65536-0-256.csv)。

## 正确性

- GCC 15.2 和 MSVC 19.39.33522，Windows x64 Release，CTest 各 10/10。安装后 GCC 外部 CMake 串行、并行调用各通过，实验目录未安装。
- GCC 另用种子 7373 运行 fuzz_sort 200,000 次、fuzz_cache 100,000 次、fuzz_parallel 与 fuzz_advanced 各 5,000 次。随机测试包含回退路径，轮数不等于实际启动线程的次数。
- 专项测试覆盖分块首个有限值、算术类型自定义键、NaN 载荷与有符号零、次正规数、极端跨度、重复记录标识、缓存边界、分段间隙及线程池异常后的复用。
- MSVC 19.39 AddressSanitizer 默认启动在 Windows 拦截初始化阶段失败。RelWithDebInfo 采用 `ASAN_WIN_CONTINUE_ON_INTERCEPTION_FAILURE=1` 后通过 10/10，可能缺失部分拦截。未在本机运行 Linux TSan、UBSan 或跨平台 CI。

## 复现

```sh
cmake -S . -B build -G "MinGW Makefiles" -DCMAKE_BUILD_TYPE=Release -DCMAKE_CXX_STANDARD=17 -DBUILD_TESTING=ON -DOBLIVONE_BUILD_BENCHMARKS=ON -DOBLIVONE_PREVIOUS_INCLUDE=/path/to/2.0.1/include
cmake --build build -j 8
ctest --test-dir build --output-on-failure
./build/bench_versions 1000000 1 5 all
./build/bench_versions 1000000 4 5 all
./build/bench_versions 10000000 1 5 random,outlier,normal,two_clusters,u32_permutation,u32_dense,u32_full
./build/bench_versions 10000000 12 5 random,outlier,normal,two_clusters,u32_permutation,u32_dense,u32_full
./build/bench_versions 1000000 4 31 reverse
./build/bench_versions 1000000 1 5 random,outlier,normal,u32_permutation sweep
./build/bench_versions 65536 1 11 random,u32_permutation sweep
./build/bench_positions 10000000 0 256
./build/bench_positions 10000000 0 0
./build/bench_positions 65536 1 256
./build/bench_positions 65536 0 256
```

将旧版头文件路径替换为本机路径。只有 `bench_versions` 需要旧版本。`bench_positions` 参数依次为 n、slot_load、sample_size、bucket_limit。collisions 统计每个非空位置除首元素外的命中数。small_items 和 large_items 是按默认叶长分类的待处理元素数，尚未扣除后续有序检测。

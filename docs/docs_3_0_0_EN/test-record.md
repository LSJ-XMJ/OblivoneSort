# Test record for 3.0.0

> Translation may contain errors. The Chinese documentation is authoritative. 翻译可能有误，以中文为准。

[Complete tables, limitations, raw CSV links and commands](../docs_3_0_0/test-record.md)

Paired benchmarks ran on Windows 11 x64, Intel Core i5-13500H, GCC 15.2.0, C++17, -O3. Each version had one warm-up followed by five timed runs with rotating order and full output checks. Results are median milliseconds for 10 million doubles, seed 424242, with 12 requested threads.

| Input | 2.0.1 | 3.0.0 |
|---|---:|---:|
| Uniform random | 68.178 | 45.333 |
| One outlier | 422.767 | 44.901 |
| Two separated clusters | 152.796 | 40.561 |

On the same system with one million reverse-ordered doubles and four requested threads the five-run median increased from 2.162 to 2.587 ms. An independent 31-run check gave 1.937 and 1.775 ms respectively. This case was inconclusive.

Release tests passed on GCC and MSVC. The local Windows ASan runtime failed to initialize with default interception settings. The compatibility run passed with potentially reduced interception coverage. Linux sanitizers were not run locally.

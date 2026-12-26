# Measurements for 3.1.0

> Translation may contain errors. The Chinese documentation is authoritative. 翻译可能有误，以中文为准。

The [full test record](../docs_3_1_0/test-record.md) includes commands and machine details. Windows 11 x64, Intel Core i5-13500H, MinGW GCC 15.2.0, C++17 Release with `-O3 -DNDEBUG`. The comparison with 3.0.0 used one thread at 1,000,000 items for 32 patterns and requested 12 threads at 10,000,000 items for 12 patterns. The parallel threshold was zero. Calls used temporary storage and no persistent thread pool. Each seed used one warm-up and six timed rounds per version. Three seeds gave 18 pairs per case. Every output matched the full `std::sort` reference.

The new version had a lower median in 41 of 44 cases. Uniform random double input took 19.993 ms versus 24.996 ms on one thread and 39.796 ms versus 51.337 ms with 12 requested threads. The three higher medians were rechecked with three new seeds and eight rounds each. The 12-thread request for a rotation by one element remained slower at 28.813 versus 25.923 ms. The one-thread sawtooth medians were within 1% on recheck, and the one-thread 16-bit range result reversed direction.

The [paired timings](../docs_3_1_0/test-data/paired.csv), [summary](../docs_3_1_0/test-data/summary.csv) and [rechecks](../docs_3_1_0/test-data/recheck.csv) are separate. The [external comparisons](../docs_3_1_0/test-data/external.csv) used GCC 15.2.0 with C++20 and `-O2` on the same machine. There were 13 double patterns, three timed runs per median, 1 or 4 threads for one million elements and 1 or 12 threads for ten million. Only sortedness was checked in this second suite.

GCC 15.2.0 and MSVC 19.39.33522 passed 13 CTest cases each. The installed package passed both consumer tests with GCC. With n elements reserved, merging two interleaved monotone runs required n live records beyond the input in the serial lifecycle probe at 8,192, 131,072 and 1,048,576 items. This measures live objects, excluding other memory use.

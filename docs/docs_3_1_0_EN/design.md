# Position mapping in 3.1.0

> Translation may contain errors. The Chinese documentation is authoritative. 翻译可能有误，以中文为准。

A monotone projection assigns each value to a candidate position. Counts replace estimates with exact output intervals. The start of interval b is the sum of counts at earlier positions. With one position per item, each empty position subtracts one from later starts and each extra hit adds one. The output rank is this corrected start plus the local rank.

One cursor array holds counts, starts and finally exclusive ends. Equal endpoints represent holes. Compact integer keys can be emitted from counts. Custom records retain their payloads. A bijection needs no local comparisons. Other groups use small comparisons, insertion sort or another projection in their own range. The two arrays swap roles between levels.

Default floating-point order uses bounded sample anchors. Widely separated clusters may receive two disjoint ranges. Out-of-range values clamp to the end groups. Unsafe numeric spans and custom orders use full key bounds. NaNs sort last and signed zeros compare equal under the default order.

At 512 items and above, the top-level check can recognize two monotone runs. After reversing descending runs, it rotates separated ranges or merges overlapping ones. With a workspace the merge buffers only the shorter run and writes toward the unconsumed elements.

For low-cardinality floating-point inputs the sorter can validate a small sample dictionary against every bit pattern and retain a bounded set of individual exceptions. Only a fully verified count can replace distribution. Native integer positions up to 32 bits use fixed-point multiplication when the projection is inexact. Eligible 32-bit subranges spanning three bytes use three low-to-high byte passes. Adjacent small native groups share an insertion pass.

The installed parallel backend computes a prefix over candidate position and input block. Each block writes disjoint slices, then tasks sort groups in their respective input and output slices. An unusually large group can still limit parallelism.

For constant-cost keys and element operations, the default depth limit and fallback give an O(n log n) worst-case bound. A bounded number of distribution levels with bounded leaves takes linear time. Auxiliary storage includes n elements, position tables and the optional index cache.

[Chinese design](../docs_3_1_0/design.md) · [Parallel implementation](parallel-design.md)

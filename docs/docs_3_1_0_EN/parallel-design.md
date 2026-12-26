# Parallel execution in 3.1.0

> Translation may contain errors. The Chinese documentation is authoritative. 翻译可能有误，以中文为准。

The effective worker count P respects the requested limit, reported hardware concurrency when available, pool size and input length. With B initial positions, the root uses 4P input blocks if `floor(n/P) >= 131072` and `B <= floor(n/P/256)`. Otherwise it uses P blocks. A larger pool still runs at most P tasks concurrently for this sort.

Each block counts into a private row. Prefixes in position and block order give disjoint write intervals. A completed row contains exclusive ends, and the last row defines group boundaries. Tasks use corresponding slices of the input and scratch arrays. Metadata includes one 32-bit count per block and position, local tables and an optional 16-bit index per item.

`scratch_budget` limits concurrent group work based on the largest group. The pool waits for a phase to finish before propagating worker exceptions. Never call `run` recursively on the same pool. The experimental scheduler is excluded from the installed package.

[Chinese parallel design](../docs_3_1_0/parallel-design.md)

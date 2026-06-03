# Arena uses linked virtual memory blocks

The runtime arena has both growing and static variants, with `arena_new` creating a growing arena by default and `arena_static_new` creating a single-block arena. Growing arenas link embedded virtual-memory blocks and allocate a new block when the current block is exhausted, while static arenas return `NULL` when their single block is exhausted; this keeps ordinary arena usage unbounded by one reserved range while preserving an explicit fixed-capacity mode.

Zero-size pushes allocate one byte and negative sizes assert, so every successful arena allocation names arena-owned memory and `NULL` remains reserved for allocation failure.

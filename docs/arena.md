# Arena

An arena gives related allocations a shared lifetime. Allocate objects as needed,
then reset or release the arena when the whole group is finished. There is no
individual free operation.

Include `utils/arena.h`. The implementation is in `src/utils/arena.c`, and the
unit tests are in `tests/unit/arena.c`.

## A complete example

This example creates an array, grows it without losing the original pointer on
failure, and starts a fresh allocation lifetime after reset.

```c
#include <stdio.h>
#include "utils/arena.h"

int main(void) {
    arena_t arena;
    if (arena_create(&arena, 0) != STATUS_OK)
        return 1;

    int *values = ARENA_NEW_N(&arena, int, 4);
    if (values == NULL) {
        arena_release(&arena);
        return 1;
    }
    for (int i = 0; i < 4; ++i)
        values[i] = i + 1;

    int *grown = arena_realloc(&arena, values, 8 * sizeof(*values),
                              ARENA_ALIGNOF(int));
    if (grown == NULL) {
        /* values is still valid here. */
        arena_release(&arena);
        return 1;
    }
    values = grown;
    for (int i = 4; i < 8; ++i)
        values[i] = i + 1; /* Growth does not initialize new bytes. */
    printf("last value: %d\n", values[7]);

    arena_reset(&arena);
    values = NULL; /* All pre-reset allocations are now invalid. */

    char *message = arena_strdup(&arena, "new lifetime");
    if (message == NULL) {
        arena_release(&arena);
        return 1;
    }
    puts(message);
    arena_release(&arena);
    return 0;
}
```

Save the example as `/tmp/arena-example.c`. From the repository root:

```sh
cc -std=c99 -Iinclude /tmp/arena-example.c src/utils/arena.c -o /tmp/arena-example
/tmp/arena-example
```

Expected output:

```text
last value: 8
new lifetime
```

## Ownership and lifetime

- Call `arena_create()` before use. Passing zero as the region size selects
  `ARENA_DEFAULT_REGION_SIZE`, normally 64 KiB. Regions are allocated lazily.
- Keep the arena object alive while using its allocations. Do not shallow-copy an
  arena that owns regions or reinitialize it before releasing those regions.
- Never call the C library `free()` or `realloc()` on an arena allocation.
- A successful reallocation can move one allocation. Use the returned pointer;
  old pointers and interior aliases become invalid when it moves. Other live
  allocations keep their addresses.
- `arena_reset()` invalidates all allocations and retains regions for reuse. It
  does not clear their contents. An old address becoming accessible again does
  not make an old allocation valid for reallocation.
- `arena_release()` frees the regions and clears the arena fields. Repeated
  release is safe. Call `arena_create()` before starting another lifetime.
- A shared arena needs external synchronization. Its allocation, reset, and
  release operations do not provide locking.

## Allocation and alignment

| Operation | Behavior |
| --- | --- |
| `arena_malloc(arena, size, align)` | Uninitialized payload bytes |
| `arena_calloc(arena, count, size, align)` | All payload bytes initially zero |
| `ARENA_NEW(arena, type)` | One object with all bytes initially zero |
| `ARENA_NEW_N(arena, type, n)` | An array with all bytes initially zero |

Raw allocation alignment must be a power of two between `sizeof(void *)` and
`ARENA_MAX_ALIGNMENT` (128). Other `int` values fall back to `sizeof(void *)`.
For `arena_calloc()`, pass an alignment representable as `int`; its `size_t`
parameter is forwarded to the raw allocator's `int` parameter.

Typed macros use `ARENA_ALIGNOF(type)`. They return `NULL` for types requiring
more than 128-byte alignment, rather than silently reducing alignment. A smaller
type alignment is safely raised to pointer alignment by the allocator.

Zeroing bytes is not a portable guarantee that pointer or floating-point fields
have their language-level zero values. Initialize those fields explicitly when
the distinction matters.

## Reallocation and failures

`arena_realloc(arena, NULL, size, align)` allocates a new buffer. Otherwise, pass
the exact start pointer of a live allocation from the same arena. Interior,
foreign, reset-invalidated, and released pointers are invalid inputs; the
implementation reads allocation metadata and does not validate ownership.

The normalized alignment must match the original allocation's alignment. Shrink
operations retain the same pointer. Growth can happen in place or move to another
region; either way, the first `min(old_size, new_size)` bytes are preserved.

Always store a reallocation result in a temporary variable before replacing the
old pointer. `NULL` indicates failure and leaves the original allocation intact.
A zero-size reallocation also returns `NULL` and leaves the original allocation
intact; it does not free it.

Allocation functions return `NULL` for zero payload size, allocation failure,
unsupported metadata size, or size overflow. A zero count or element size makes
`arena_calloc()` return `NULL`. Pointer-returning allocation functions also reject
a `NULL` arena. `arena_create(NULL, ...)` returns `STATUS_INVARG`; reset and release
accept `NULL` as a no-op.

Creating an arena successfully only initializes its configuration. It does not
guarantee that the configured region size can be allocated later. Allocations
larger than the preferred region capacity get a sufficiently large region if
the size is representable and allocation succeeds.

## Copying strings and byte sequences

`arena_strdup()` copies a nonempty NUL-terminated string. A `NULL` source or an
empty string returns `NULL`.

`arena_strndup()` copies **exactly `n` bytes**, then appends a NUL byte. It does
not stop copying at an embedded NUL, unlike POSIX `strndup()`. The source must
have at least `n` readable bytes, even if its visible string is shorter. A zero
length or `NULL` source returns `NULL`.

These copies belong to the arena and follow the same reset/release rules as
other allocations.

## Internals

### Regions and allocation search

An arena owns a singly linked list of regions. Each region is one heap allocation
containing its header followed by a flexible byte array. `capacity` counts only
the byte array; `used` counts reserved bytes within it.

`head` is the first region and `tail` is the last linked region. New allocations
search from `head` for enough unused capacity. Consequently, `tail` does not
necessarily identify the region used by the latest allocation. A new region is
appended only when no existing region fits.

New regions use the larger of the preferred region size and the allocation's
required slot size. Reset sets every region's `used` count to zero while retaining
the list. Release walks the list, frees every region, and clears the arena fields.

### Slots and metadata

For normalized alignment `A` and payload size `S`, the allocator reserves:

```text
M = sizeof(void *) + sizeof(size_t) + sizeof(uint64_t)
slot_size = S + A + M
```

`used` accounts for this entire slot, including the alignment allowance. It is
not just a sum of user payload sizes. The implementation reserves `A` bytes of
alignment allowance even though rounding requires at most `A - 1` bytes.

The payload address is rounded up after leaving room for metadata. Metadata
is stored immediately before the returned pointer:

```text
slot start                                           returned pointer
    |                                                        |
    v                                                        v
    [alignment padding][region pointer][slot offset][packed word][payload]
                       <------------- M bytes --------------->
    <------------------------- reserved slot -------------------------->
```

There can also be unused alignment allowance after the payload. The stored slot
offset is relative to the region's `data` array; it is not the payload offset.
The packed word contains a 56-bit payload size in its high bits and the normalized
alignment in its lowest byte.

On the tested x86 ABIs:

| Field | 64-bit | 32-bit |
| --- | --- | --- |
| Region pointer | 8 bytes | 4 bytes |
| Slot offset (`size_t`) | 8 bytes | 4 bytes |
| Packed size/alignment | 8 bytes | 8 bytes |
| Total metadata | 24 bytes | 16 bytes |

Metadata uses typed pointer loads and stores. Their alignment requirements must
be satisfied on the target ABI. On the tested x86-64 and 32-bit x86 ABIs, the
normalization and layout satisfy them; the 32-bit x86 ABI used here permits
4-byte alignment for `uint64_t`. Other ABIs need a separate alignment audit.

### Address alignment

With `start = (uintptr_t)slot_start + M`, the implementation computes:

```c
aligned = (start + align - 1) & ~(align - 1);
```

Because `align` is a power of two, the mask clears the low address bits. Adding
`align - 1` first rounds upward, while an already aligned address stays unchanged.
For example, `start = 101` with alignment 8 produces address 104.

The supported alignment range is pointer alignment through 128 bytes. Raw
allocation normalizes unsupported alignment to pointer alignment; typed macros
reject types requiring alignment above the maximum.

### Resizing and reclaiming slots

Reallocation reads the region, slot offset, original size, and alignment from
metadata. The requested alignment is normalized before comparison with the
original alignment.

- An unchanged size returns the same pointer.
- Shrinking retains the pointer. If its slot ends at the region's `used` boundary,
  the region's `used` count also shrinks. Otherwise the old reserved space remains.
- Growth extends in place when the slot ends at `used` and sufficient capacity
  remains from its offset.
- Otherwise, growth searches other regions and then allocates a new region if
  necessary. It preserves the old payload with `memmove()`.

After a destination has been obtained, an old slot at the `used` boundary can be
reclaimed. Failure to obtain a destination leaves the original allocation intact.
A moved allocation in a new region starts at slot offset zero. Other live
allocations remain valid; a moved buffer's old pointer and its aliases do not.

This is not a general free-list allocator. Interior holes left by shrinking or
moving allocations are not automatically reused. Reset recovers the reserved
space across all retained regions.

### Overflow protection

Every size calculation must be checked before an overflowing addition or
multiplication can occur. A wrapped result cannot be detected by comparing it
against `SIZE_MAX` afterward: every `size_t` already fits that limit.

The implementation protects these boundaries:

| Calculation | Check before calculating |
| --- | --- |
| `count * size` | For nonzero count, `size <= SIZE_MAX / count` |
| `size + overhead` | `size <= SIZE_MAX - overhead` |
| Region header plus capacity | `capacity <= SIZE_MAX - sizeof(arena_region_t)` |
| Existing region use plus slot | `slot_size <= capacity - used` |
| Growing a slot at an offset | `slot_size <= capacity - slot_offset` |

The remaining-capacity checks rely on valid allocator bookkeeping: `used` and
live slot offsets must stay within capacity. They are not validation of arbitrary
caller pointers or externally modified arena fields.

The metadata payload limit is 56 bits on 64-bit builds. On 32-bit builds,
`size_t` is narrower, so arithmetic guards remain essential even for requests that
fit the packed size field.

For example, on 32-bit x86 a slot with size `SIZE_MAX` is representable after
adding payload overhead, but adding an existing `used` count of 88 wraps to 87.
Checking the sum against region capacity would falsely accept it. Comparing the
slot size to remaining capacity rejects it before the addition. The regression
tests exercise allocation, in-place growth, moves to other regions, and the
`calloc()` path at these boundaries.

## Running the tests

The existing CMake test setup requires CMocka and gperf in addition to a C99
compiler, CMake, and Git. From the repository root:

```sh
cmake -S . -B build -DUNIT_TESTING=ON -DCMAKE_BUILD_TYPE=Debug
cmake --build build --target arena
ctest --test-dir build -R '^unit/arena$' --output-on-failure
```

On Linux x86, a 32-bit compiler toolchain and 32-bit CMocka library allow a second
build. For example, use GCC 13 when its multilib dependencies are installed:

```sh
cmake -S . -B build32 -DUNIT_TESTING=ON -DCMAKE_BUILD_TYPE=Debug \
    -DCMAKE_C_COMPILER=gcc-13 -DCMAKE_C_FLAGS=-m32
cmake --build build32 --target arena
ctest --test-dir build32 -R '^unit/arena$' --output-on-failure
```

The suite covers allocation and reallocation, preservation of live data, alignment,
overflow boundaries, reset/release, region reuse, and string copying. A deterministic
stress test checks live payload contents, bounds, alignment, and non-overlap after
each operation. The tests run with the sanitizers configured by CMake; sanitizer
success on x86 does not establish portability to every architecture.

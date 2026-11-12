#ifndef MCC_ARENA_H
#define MCC_ARENA_H

/**
 * @file
 * @brief Region-based allocation with bulk reset and release.
 * @defgroup arena Arena allocator
 * @brief Allocate related objects with a shared lifetime.
 *
 * Initialize with arena_create() before use. Allocations belong to the arena:
 * never pass them to free() or the C library realloc(). Reset invalidates all
 * allocations while retaining regions; release frees the regions. Reallocation
 * may move an individual allocation. A single arena requires external
 * synchronization when shared between threads. Do not copy an owning arena.
 * @warning The current implementation has unchecked allocation-size additions
 *          and overlapping metadata fields on 32-bit x86. See the Arena guide
 *          for limitations before relying on boundary sizes or 32-bit operation.
 * @{
 */

#include <stddef.h>
#include <stdint.h>
#include "status.h"

#ifndef ARENA_DEFAULT_REGION_SIZE
/** @brief Default region data capacity in bytes (64 KiB).
 * May be overridden at compile time; use the same definition in all units.
 */
#define ARENA_DEFAULT_REGION_SIZE    (64 * 1024)
#endif  /* ARENA_DEFAULT_REGION_SIZE */

/** @brief Obtain the alignment of a complete object type using C99 offsetof.
 * @param type Complete object type whose alignment is needed.
 */
#define ARENA_ALIGNOF(type)            offsetof(struct { char c; type x; }, x)
/** @brief Allocate one object with all bytes initially zero.
 * @param arena Initialized arena that owns the result.
 * @param type Complete object type with alignment no greater than 128 bytes.
 * @return Typed pointer, or NULL on allocation failure.
 * @warning Unsupported type alignment falls back to pointer alignment; this
 *          macro does not reject types that require more than 128-byte alignment.
 * @note Zero bytes are not a portable guarantee of null pointer or floating-point
 *       zero representations; initialize such fields explicitly when needed.
 */
#define ARENA_NEW(arena, type)         (type *) arena_calloc((arena), 1,       \
    sizeof(type), ARENA_ALIGNOF(type))

/** @brief Allocate an array with all bytes initially zero.
 * @param arena Initialized arena that owns the result.
 * @param type Complete element type with alignment no greater than 128 bytes.
 * @param n Number of elements.
 * @return Typed pointer, or NULL for zero elements, multiplication overflow,
 *         or allocation failure.
 * @warning The caller must ensure the element type has supported alignment.
 */
#define ARENA_NEW_N(arena, type, n)    (type *) arena_calloc((arena), (n),     \
    sizeof(type), ARENA_ALIGNOF(type))


/** @brief One region of arena storage; fields are managed by the allocator. */
typedef struct arena_region {
    /** Next region, or NULL at the end of the list. */
    struct arena_region *next;
    /** Available bytes in data[], excluding the region header. */
    size_t capacity;
    /** Reserved bytes, including allocation metadata and alignment allowance. */
    size_t used;

    /** Flexible array stored in the same allocation as the region header. */
    uint8_t data[];
} arena_region_t;

/** @brief Owner of a linked list of regions; initialize with arena_create(). */
typedef struct arena {
    /** First region, or NULL before the first allocation. */
    arena_region_t *head;
    /** Last region in the list, not necessarily the most recently used region. */
    arena_region_t *tail;
    /** Preferred data capacity for new regions; larger requests get larger regions. */
    size_t region_size;
} arena_t;



/** @brief Initialize an arena without allocating any regions.
 * @param[out] arena Arena storage to initialize; must not own unreleased regions.
 * @param region_size Preferred region data capacity; zero selects the default.
 * @return STATUS_OK on initialization, or STATUS_INVARG if arena is NULL.
 * @note Success does not guarantee that the requested region size is allocatable.
 */
status_t arena_create(arena_t *restrict arena, size_t region_size);

/** @brief Resize an allocation, preserving the smaller of the old and new sizes.
 * @param arena Initialized arena that owns buff, or NULL to fail.
 * @param buff Live allocation returned by this arena, or NULL to allocate anew.
 * @param size New payload size in bytes; zero returns NULL without freeing buff.
 * @param align Requested alignment; its normalized value must match the original.
 * @return Allocation pointer, or NULL on failure. Failure leaves buff unchanged.
 * @pre A non-NULL buff must be the exact returned pointer, not an interior,
 *      foreign, released, or reset-invalidated pointer. Ownership is not checked.
 * @note Invalid alignment falls back to sizeof(void *), as in arena_malloc().
 *       Growth can move storage and invalidate the old pointer and its aliases.
 *       Newly added payload bytes are uninitialized.
 */
void *arena_realloc(
    arena_t *restrict arena,
    void *buff,
    size_t size, int align
);

/** @brief Allocate uninitialized payload bytes.
 * @param arena Initialized arena that owns the result, or NULL to fail.
 * @param size Payload size in bytes.
 * @param align Power-of-two alignment from sizeof(void *) to
 *              128 bytes. Other int values fall back to sizeof(void *).
 * @return Aligned pointer, or NULL for zero size, allocation failure,
 *         an unrepresentable metadata size, or a NULL arena.
 * @warning Size additions are not overflow-checked; do not rely on oversized
 *          requests returning NULL.
 */
void *arena_malloc(arena_t *restrict arena, size_t size, int align);

/** @brief Allocate count elements with all payload bytes initially zero.
 * @param arena Initialized arena that owns the result, or NULL to fail.
 * @param count Number of elements.
 * @param size Size of one element in bytes.
 * @param align Requested alignment, representable as int; see arena_malloc().
 * @return Pointer, or NULL if either dimension is zero, multiplication overflows,
 *         or arena_malloc() fails.
 */
void *arena_calloc(
    arena_t *restrict arena,
    size_t count, size_t size, size_t align
);

/** @brief Invalidate all allocations and retain regions for reuse.
 * @param arena Initialized arena to reset; NULL is a no-op.
 * @note Payload bytes are not cleared. No pointer from before the reset remains
 *       valid for access or reallocation, even if its address is reused later.
 */
void arena_reset(arena_t *restrict arena);

/** @brief Copy exactly n bytes and append a terminating NUL byte.
 * @param arena Initialized arena that owns the result, or NULL to fail.
 * @param s Source with at least n readable bytes, or NULL to fail.
 * @param n Number of bytes to copy, including bytes after any embedded NUL.
 * @return Copy, or NULL for zero n, a NULL input, or allocation failure.
 * @note Unlike POSIX strndup(), copying does not stop at an embedded NUL. The
 *       source must contain n readable bytes even if it holds a shorter string.
 */
char *arena_strndup(arena_t *restrict arena, const char *s, size_t n);

/** @brief Duplicate a nonempty NUL-terminated string into the arena.
 * @param arena Initialized arena that owns the result, or NULL to fail.
 * @param s Readable NUL-terminated string, or NULL to fail.
 * @return Copy, or NULL for an empty string, a NULL input, or allocation failure.
 */
char *arena_strdup(arena_t *restrict arena, const char *s);

/** @brief Free all regions and invalidate every allocation.
 * @param arena Initialized arena to release; NULL is a no-op.
 * @note Clears head, tail, and region_size. Repeated release is safe. Call
 *       arena_create() before reusing the released arena.
 */
void arena_release(arena_t *restrict arena);

/** @} */

#endif  /* MCC_ARENA_H */

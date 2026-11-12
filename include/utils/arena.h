#ifndef MCC_ARENA_H
#define MCC_ARENA_H

#include <stddef.h>
#include <stdint.h>
#include "status.h"

/* Default region size. */
#ifndef ARENA_DEFAULT_REGION_SIZE
/* 64KB. */
#define ARENA_DEFAULT_REGION_SIZE    (64 * 1024)
#endif  /* ARENA_DEFAULT_REGION_SIZE */

/* Helper macros. */
#define ARENA_MAX_ALIGNMENT            128
#define ARENA_ALIGNOF(type)            offsetof(struct { char c; type x; }, x)
/* Typed allocations must fail rather than silently reduce type alignment. */
#define ARENA_NEW(arena, type)         ((type *) (                           \
    ARENA_ALIGNOF(type) > ARENA_MAX_ALIGNMENT ? NULL :                       \
    arena_calloc((arena), 1, sizeof(type), ARENA_ALIGNOF(type))))

#define ARENA_NEW_N(arena, type, n)    ((type *) (                           \
    ARENA_ALIGNOF(type) > ARENA_MAX_ALIGNMENT ? NULL :                       \
    arena_calloc((arena), (n), sizeof(type), ARENA_ALIGNOF(type))))


/* realloc-ing may move memory to a different location, making allocs from
   arena dangling pointers. Hence, use a linked list of regions. */
typedef struct arena_region {
    struct arena_region *next;
    size_t capacity;
    size_t used;

    /* C99 style flexible array member. Helps us to keep both `arena_region_t`
       allocation and the data itself in contiguous memory region. */
    uint8_t data[];
} arena_region_t;

typedef struct arena {
    arena_region_t *head;
    arena_region_t *tail;
    size_t region_size;
} arena_t;



/* Create the arena. */
status_t arena_create(arena_t *restrict arena, size_t region_size);

/* Reallocate memory in the arena. */
/* The way pointers work in
 *      |----|--|--|--|-----------------|
 *      ^    ^  ^  ^  ^
 *      1    2  3  4  5
 * 1    : original pointer
 * 1 - 5: total offset after alignment
 * 2 - 3: space to store the region pointer where memory was allocated
 * 3 - 4: space to store the memory offset in the region
 * 4 - 5: space to store the size of the allocation and alignment
 * 5    : aligned memory address
 */
void *arena_realloc(
    arena_t *restrict arena,
    void *buff,
    size_t size, int align
);

/* Allocate memory with address aligned to given size in the arena. */
void *arena_malloc(arena_t *restrict arena, size_t size, int align);

/* Allocate zeroed out aligned memory in arena. */
void *arena_calloc(
    arena_t *restrict arena,
    size_t count, size_t size, size_t align
);

/* Reset memory regions in arena. */
void arena_reset(arena_t *restrict arena);

/* Allocate an arena buffer and copy n character of the given string. */
char *arena_strndup(arena_t *restrict arena, const char *s, size_t n);

/* Allocate an arena buffer and copy full string. */
char *arena_strdup(arena_t *restrict arena, const char *s);

/* Release/destroy/free an arena. */
void arena_release(arena_t *restrict arena);

#endif  /* MCC_ARENA_H */

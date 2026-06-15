#ifndef MCC_ARENA_H
#define MCC_ARENA_H

#include <stddef.h>
#include <stdint.h>

/* Default block size. */
#ifndef ARENA_DEFAULT_BLOCK_SIZE
/* 64KB. */
#define ARENA_DEFAULT_BLOCK_SIZE    (64 * 1024)
#endif  // ARENA_DEFAULT_BLOCK_SIZE


/* realloc-ing may move memory to a different location, making allocs from
   arena dangling pointers. Hence, use a reversed linked list of blocks. */
typedef struct arena_block {
    struct arena_block *next;
    size_t capacity;
    size_t used;

    /* C99 style flexible array member. Helps us to keep both `arena_block_t`
       allocation and the data itself in contiguous memory region. */
    uint8_t data[];
} arena_block_t;

/* Arena. */
typedef struct arena {
    /* We will be using a reversed linked list. Old allocated blocks will be
       at the end. */
    arena_block_t *tail;
    size_t block_size;
} arena_t;


/* Create an arena. */
int arena_create(arena_t *restrict arena, size_t block_size);

/* Allocate memory with address aligned to given size in the arena. */
void *arena_malloc(arena_t *restrict arena, size_t size, size_t align);

/* Allocate zeroed out aligned memory in arena. */
void *arena_calloc(
    arena_t *restrict arena,
    size_t count, size_t size, size_t align
);

/* Reset memory blocks in arena. */
void arena_reset(arena_t *restrict arena);

/* Allocate an arena buffer and copy n character of the given string. */
char *arena_strndup(arena_t *restrict arena, const char *s, size_t n);

/* Allocate an arena buffer and copy full string to the arena buffer. */
char *arena_strdup(arena_t *restrict arena, const char *s);

/* Release/destroy/free an arena. */
void arena_release(arena_t *restrict arena);

#endif  // MCC_ARENA_H

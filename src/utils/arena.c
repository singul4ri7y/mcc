#include <stdlib.h>
#include <string.h>
#include "utils/arena.h"
#include "status.h"

static size_t _align_offset(size_t n, size_t align) {
    size_t offset = sizeof(void *);
    if(align == 0) goto out;

    /* I think I will forget again why this formulae works for memory alignment.
       If we don't add (align - 1), we get an aligned offset but smaller/lower.
       Say, if n = 73, we get 72 as a result. The reason there is a subtract 1
       when we are adding align is because if n already perfectly aligned, we
       still get the next aligned value, e.g. if n = 64, we get 72 as a result
       if alignment is 8, even though 64 is already aligned. Subtracting 1 while
       adding fixes that. */
    /* align will be always a power of 2. So, align - 1 -> All the bits set
       after the power of 2 bit, bitwise not will flip all the bits. Basically
       bitwise and-ing ~(align - 1) will chop off all the LSBs before the power
       of 2 bit, leaving only the power of 2 bit (if there is any) and the
       MSBs. */
    offset = (n + align - 1) & ~(align - 1);

out:
    return offset;
}

static arena_block_t *_create_new_block(size_t capacity) {
    arena_block_t *block = (arena_block_t *) malloc(sizeof(*block) + capacity);
    if(block == NULL) goto out;

    block->next = NULL;
    block->used = 0;
    block->capacity = capacity;

out:
    return block;
}


/* Create an arena. */
int arena_create(arena_t *restrict arena, size_t block_size) {
    int res = MCC_OK;
    arena->tail = NULL;
    arena->block_size = block_size ? block_size : ARENA_DEFAULT_BLOCK_SIZE;

    return res;
}

/* Reallocate memory with address aligned to given size in the arena. */
void *arena_malloc(arena_t *restrict arena, size_t size, size_t align
) {
    void *res = NULL;
    if(arena == NULL && size == 0) goto out;

    /* Minimum alignment should always be followed of respective
       architecture. Also, alignment should be always a power of 2. */
    if(align < sizeof(void *) || (align & (align - 1)) != 0)
        align = sizeof(void *);

    arena_block_t *block = arena->tail;
    if(block) {
        size_t offset = _align_offset(block->used, align);
        /* If the allocation is feasible in current block. */
        if(offset + size <= block->capacity) {
            res = block->data + offset;
            block->used = offset + size;
            goto out;
        }
    }

    /* Either the block doesn't exist or it's full. */
    size_t capacity = arena->block_size;
    if(size + align > capacity)
        capacity = size + align;

    block = _create_new_block(capacity);
    if(block == NULL)
        goto out;

    block->next = arena->tail;
    arena->tail = block;

    size_t offset = _align_offset(block->used, align);
    block->used = offset + size;
    res = block->data + offset;

out:
    return res;
}

/* Allocate zeroed out aligned memory in arena. */
void *arena_calloc(
    arena_t *restrict arena,
    size_t count, size_t size, size_t align
) {
    void *res = NULL;

    /* (size_t) -1 is size_t when all bits are set. */
    /* count * size should not overflow. */
    if(count != 0 && size > (size_t) -1 / count)
        goto out;

    size_t total = count * size;
    res = arena_malloc(arena, total, align);
    if(res == NULL)
        goto out;
    memset(res, 0, total);

out:
    return res;
}

/* Reset memory blocks in arena. */
void arena_reset(arena_t *restrict arena) {
    arena_block_t *block = arena->tail;
    while(block != NULL) {
        block->used = 0;
        block = block->next;
    }
}

/* Allocate an arena buffer and copy n character of the given string. */
char *arena_strndup(arena_t *restrict arena, const char *s, size_t n) {
    char *res = NULL;
    if(n == 0) goto out;

    res = (char *) arena_malloc(arena, n + 1, 1);
    if(res == NULL) goto out;
    memcpy(res, s, n);
    /* Add terminating char. */
    res[n] = '\0';

out:
    return res;
}

/* Allocate an arena buffer and copy full string to the arena buffer. */
char *arena_strdup(arena_t *restrict arena, const char *s) {
    size_t n = strlen(s);
    return arena_strndup(arena, s, n);
}

/* Release/destroy/free an arena. */
void arena_release(arena_t *restrict arena) {
    arena_block_t *block = arena->tail;
    while(block != NULL) {
        arena_block_t *next = block->next;
        free(block);
        block = next;
    }

    arena->block_size = 0;
}

#include <stdlib.h>
#include <string.h>
#include "utils/arena.h"
#include "status.h"


/* Every address in arena comes with a metadata attached -> The block address
   it was allocated in, block offset and the size of the allocation. */
#define _ARENA_METADATA    (sizeof(arena_block_t *) + sizeof(size_t) +     \
    sizeof(size_t))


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
    arena->head = NULL;
    arena->tail = NULL;
    arena->block_size = block_size ? block_size : ARENA_DEFAULT_BLOCK_SIZE;

    return res;
}

/* Reallocate memory in the arena. */
void *arena_realloc(
    arena_t *restrict arena,
    void *buff,
    size_t size, size_t align
) {
    void *res = NULL;

    if(arena == NULL) goto end;
    /* Invalid use of realloc. */
    if(buff == NULL && size == 0) goto end;
    /* ralloc use as free. But we don't free in arenas. */
    if(size == 0) goto end;

    /* Minimum alignment should always be followed of respective
       architecture. Also, alignment should be always a power of 2. */
    if(align < sizeof(void *) || (align & (align - 1)) != 0)
        align = sizeof(void *);

    void *ptr = NULL;  /* Stores original pointer. */
    size_t offset = 0;  /* Block offset where the allocation starts. */
    arena_block_t *block = arena->head;
    /* Allocating new blocks. */
    if(buff == NULL) {
        while(block != NULL) {
            /* If the allocation is feasible in current block. */
            if(block->used + size + align + _ARENA_METADATA <= block->capacity) {
                offset = block->used;
                ptr = block->data + offset;
                block->used = offset + size + align + _ARENA_METADATA;
                goto calc_addr;
            }

            block = block->next;
        }
    }
    /* Extending/shrinking blocks, realloc. */
    else {
        /* Block where the address was allocated, block offset and
           allocated size. */
        block = ((arena_block_t **) buff)[-3];
        offset = ((size_t *) buff)[-2];
        size_t orig_size = ((size_t *) buff)[-1];  /* size + align */
        size_t block_offset = block->used - orig_size - _ARENA_METADATA;

        /* If we are shrinking the size. */
        if(size + align <= orig_size) {
            /* There are no other blocks which Pointer does not change if we shrink. */
            res = buff;

            /* No need to udpate used field if there were other allocations. */
            if(offset == block_offset)
                block->used -= orig_size - (size + align);

            /* Offset stays the same. */
            goto inject_metadata;
        }

        /* When size is extended. */
        /* If no further allocation happened and current buffer can be extended. */
        if(
            (offset == block_offset) &&
            (block_offset + size + align + _ARENA_METADATA <= block->capacity)
        ) {
            /* Metadata stays the same except change in size. */
            block->used = block_offset + size + align + _ARENA_METADATA;
            res = buff;
            goto inject_metadata;
        }

        /* We need to move to a new block. */
        arena_block_t *it;
        while(it != NULL) {
            /* Exclude current block. */
            if(it == block) continue;
            if(it->used + size + align + _ARENA_METADATA <= it->capacity) {
                /* We've found a block. Update current block if need be. */
                if(offset == block_offset)
                    block->used -= orig_size + _ARENA_METADATA;

                block = it;
                offset = block->used;
                ptr = block->data + offset;
                block->used = offset + size + align + _ARENA_METADATA;
                goto calc_addr;
            }

            it = it->next;
        }
    }

    /* We couldn't find a block to (re)allocate. */
    size_t capacity = arena->block_size;
    if(size + align > capacity)
        capacity = size + align;

    block = _create_new_block(capacity);
    if(block == NULL)
        goto end;

    /* Linked list init. */
    if(arena->head == NULL) {
        arena->head = block;
        arena->tail = block;
    } else {
        arena->tail->next = block;
        arena->tail = block;
    }

    /* (re)allocate at the start of the block. */
    block->used = offset + size + align + _ARENA_METADATA;
    ptr = block->data;

calc_addr:
    /* Align the address while keeping enough space to store metadata. */
    res = (void *) (((uintptr_t) ptr + _ARENA_METADATA + align - 1) & ~(align - 1));

inject_metadata:
    ((arena_block_t **) res)[-3] = block;  /* Allocated block */
    ((size_t *) res)[-2] = offset;  /* Offset in the block */
    ((size_t *) res)[-1] = size + align;

    if(buff != NULL && res != buff)
        memcpy(res, buff, size);

end:
    return res;
}

/* Reallocate memory with address aligned to given size in the arena. */
void *arena_malloc(arena_t *restrict arena, size_t size, size_t align) {
    void *res = NULL;
    if(size == 0)
        goto out;

    res = arena_realloc(arena, NULL, size, align);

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

/* Allocate an arena buffer and copy full string. */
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

#include <stdlib.h>
#include <string.h>
#include "utils/arena.h"


#define ALIGNMENT_MASK    0xFFULL
#define SIZE_SHIFT        0x08ULL
#define SIZE_MASK         0xFFFFFFFFFFFFFFULL
/* Every address in arena comes with a metadata attached: the address of the
   region where the memory was allocated, region offset and the size of the
   allocation (7 bytes) and alignment (1 bytes). */
#define ARENA_METADATA    (sizeof(void *) + sizeof(size_t) + sizeof(uint64_t))
/* We store 7-byte size in the metadata. */
#define ARENA_SIZE_MAX    (size_t) 0x00FFFFFFFFFFFFFF


/* malloc() based region creation. */
static arena_region_t *create_new_region(size_t capacity) {
    /* With 32-bit size_t, SIZE_MAX = 2^32 - 1; capacity + header must fit
       within that limit, so capacity <= SIZE_MAX - sizeof(arena_region_t). */
    if(capacity > SIZE_MAX - sizeof(arena_region_t)) return NULL;
    arena_region_t *r = (arena_region_t *) malloc(sizeof(*r) + capacity);
    if(r == NULL) goto out;

    r->next = NULL;
    r->used = 0;
    r->capacity = capacity;

out:
    return r;
}


/* Create the arena. */
status_t arena_create(arena_t *restrict arena, size_t region_size) {
    status_t res = STATUS_OK;
    if(arena == NULL) {
        res = STATUS_INVARG;
        goto end;
    }

    arena->head = NULL;
    arena->tail = NULL;
    arena->region_size = region_size ? region_size : ARENA_DEFAULT_REGION_SIZE;

end:
    return res;
}

/* Reallocate memory in the arena. */
void *arena_realloc(
    arena_t *restrict arena,
    void *buff,
    size_t size, int align
) {
    void *res = NULL;

    if(arena == NULL) goto end;
    /* Invalid use of realloc. */
    if(buff == NULL && size == 0) goto end;
    /* ralloc use as free. But we don't free in arenas. */
    if(size == 0 || size > ARENA_SIZE_MAX) goto end;

    /* Minimum alignment should always be followed of respective
       architecture. Also, alignment should be always a power of 2. */
    if(
        align < (int) sizeof(void *) ||
        align > 128 ||
        (align & (align - 1)) != 0
    ) { align = sizeof(void *); }

    void *ptr = NULL;  /* Stores original result pointer. */
    size_t offset = 0;  /* Region offset where the result allocation starts. */
    arena_region_t *region = (arena_region_t *) arena->head;

    /* This step is crucial for 32-bit overflow check. */
    size_t overhead = (size_t)align + ARENA_METADATA;
    if (size > SIZE_MAX - overhead) goto end;
    size_t total_size = size + overhead;

    /* Previous size and align if realloc(). */
    uint64_t size_and_align = 0;
    size_t orig_size = 0;
    int orig_align = 0;
    /* Used to check whether we share the same offset in the region. */
    size_t region_offset = 0;

    /* New allocation, basically arena_malloc(). */
    if(buff == NULL) {
        /* See if we can allocate in current regions. */
        while(region != NULL) {
            /* If the allocation is feasible in current region. */
            if(total_size <= region->capacity - region->used) {
                offset = region->used;
                ptr = region->data + offset;
                region->used += total_size;
                goto calc_addr;
            }

            region = region->next;
        }
    }
    /* Extending/shrinking memory, basically realloc(). */
    else {
        /* Region where the address was allocated, region offset in region
           data where the memory was allocated, size and alignment. */
        unsigned char *meta = (unsigned char *) buff - ARENA_METADATA;
        region = *(arena_region_t **) meta;
        meta += sizeof(region);
        offset = *(size_t *) meta;
        meta += sizeof(offset);
        size_and_align = *(uint64_t *) meta;

        orig_align = (int) (size_and_align & ALIGNMENT_MASK);
        orig_size = (size_t) ((size_and_align >> SIZE_SHIFT) &
            SIZE_MASK);
        /* Used to check whether we share the same offset in the region. */
        region_offset = region->used - orig_size - orig_align -
            ARENA_METADATA;

        /* Memory alignemnt should be same as orignal allocation. */
        if(align != orig_align) goto end;
        if(size == orig_size) { res = buff; goto end; }

        /* If we are shrinking the size. */
        if(size < orig_size) {
            /* Memory location does not change. */
            res = buff;

            /* No need to udpate used field if there were other allocations. */
            if(offset == region_offset)
                region->used -= orig_size - size;

            /* Offset stays the same. */
            goto inject_metadata;
        }

        /* When size is extended. */
        /* If no further allocation happened and current buffer can be
           extended. */
        if(
            (offset == region_offset) &&
            (total_size <= region->capacity - region_offset)
        ) {
            /* Memory location stays the same. */
            res = buff;
            /* Metadata stays the same except change in size. */
            region->used = region_offset + total_size;
            goto inject_metadata;
        }

        /* We need to move to a new region. */
        for(arena_region_t *it = arena->head; it != NULL; it = it->next) {
            /* Exclude current region. */
            if(it == region) continue;
            if(total_size <= it->capacity - it->used) {
                /* We've found a region we can allocate in. If there were no
                   further allocation in the current region, update. */
                if(offset == region_offset)
                    region->used -= orig_size + orig_align + ARENA_METADATA;

                region = it;
                offset = region->used;
                ptr = region->data + offset;
                region->used = offset + total_size;
                goto calc_addr;
            }
        }
    }

    /* We couldn't find a region to (re)allocate. */
    size_t capacity = arena->region_size;
    if(total_size > capacity)
        capacity = total_size;

    arena_region_t *new_region = create_new_region(capacity);
    if(new_region == NULL)
        goto end;

    /* Successful allocation, now it's safe to reclaim the old tail slot if we
       are reallocating. */
    if(buff != NULL && offset == region_offset)
        region->used -= orig_size + orig_align + ARENA_METADATA;
    region = new_region;

    /* Linked list init. */
    if(arena->head == NULL) {
        arena->head = region;
        arena->tail = region;
    } else {
        arena->tail->next = region;
        arena->tail = region;
    }

    /* (re)allocate at the start of the region. */
    offset = 0;
    region->used = offset + total_size;
    ptr = region->data;

calc_addr:
    /* Align the address while keeping enough space to store metadata. */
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
    res = (void *) (((uintptr_t) ptr + ARENA_METADATA + align - 1) &
        ~(align - 1));

inject_metadata:
    unsigned char *meta = (unsigned char *) res - ARENA_METADATA;
    *(arena_region_t **) meta = region;
    meta += sizeof(region);
    *(size_t *) meta = offset;
    meta += sizeof(offset);
    size_and_align = (uint64_t) size << SIZE_SHIFT;
    size_and_align |= (uint64_t) align & ALIGNMENT_MASK;
    *(uint64_t *) meta = size_and_align;

    if(buff != NULL && res != buff)
        (void) memmove(res, buff, size < orig_size ? size : orig_size);

end:
    return res;
}

/* Reallocate memory with address aligned to given size in the arena. */
void *arena_malloc(arena_t *restrict arena, size_t size, int align) {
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

/* Reset memory regions in arena. */
void arena_reset(arena_t *restrict arena) {
    if(arena == NULL) goto out;

    arena_region_t *region = arena->head;
    while(region != NULL) {
        region->used = 0;
        region = region->next;
    }

out:
    return;
}

/* Allocate an arena buffer and copy n character of the given string. */
char *arena_strndup(arena_t *restrict arena, const char *s, size_t n) {
    char *res = NULL;
    if(arena == NULL || s == NULL) goto out;
    if(n == 0) goto out;

    res = (char *) arena_malloc(arena, n + 1, 8);
    if(res == NULL) goto out;
    (void) memcpy(res, s, n);
    /* Add terminating char. */
    res[n] = '\0';

out:
    return res;
}

/* Allocate an arena buffer and copy full string. */
char *arena_strdup(arena_t *restrict arena, const char *s) {
    char *res = NULL;
    if (s == NULL) goto out;
    size_t n = strlen(s);
    res = arena_strndup(arena, s, n);

out:
    return res;
}

/* Release/destroy/free an arena. */
void arena_release(arena_t *restrict arena) {
    if(arena == NULL) goto end;

    arena_region_t *region = arena->head;
    while(region != NULL) {
        arena_region_t *next = region->next;
        free(region);
        region = next;
    }

    arena->head = NULL;
    arena->tail = NULL;
    arena->region_size = 0;

end:
    return;
}

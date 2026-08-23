#include <stdlib.h>
#include <string.h>
#include "utils/buffer.h"
#include "status.h"
#include "utils/arena.h"


/* Responsible for exponential growth of capacity (by twice). */
#define GROW_CAPACITY(x)    ((x) < BUFFER_INIT_CAPACITY ?    \
    BUFFER_INIT_CAPACITY : (x) << 1)

/* Report if no buffer structure is provided. */
#define NOARG(arg, res, label)    \
    if(arg == NULL) { res = STATUS_NOARG; goto label; }

/* Guard for 'buff->n'. */
#define GUARDn(n, res, label)    \
    if(n <= 0) { res = STATUS_INVARG; goto label; }


/* Default buffer reallocator. Uses C realloc() or arena_realloc() based on
   where the memory is at. */
static inline void *buffer_realloc(buffer_t *restrict buff, size_t total) {
    return (buff->arena != NULL) ?
        arena_realloc(buff->arena, buff->data, total, 0) :
        realloc(buff->data, total);
}

/* Grow buffer's capacity. */
static inline status_t buffer_grow(buffer_t *restrict buff) {
    status_t res = STATUS_OK;
    size_t capacity = GROW_CAPACITY(buff->capacity);
    size_t total = capacity * buff->n;
    void *data = buffer_realloc(buff, total);

    if(data == NULL) {
        res = STATUS_NOMEM;
        goto end;
    }

    /* Update. */
    buff->capacity = capacity;
    buff->data = data;

end:
    return res;
}


/* Initializes buffer structure. */
status_t buffer_create(buffer_t *restrict buff, int n) {
    status_t res = STATUS_OK;
    NOARG(buff, res, out);
    GUARDn(n, res, out);

    memset(buff, 0, sizeof(*buff));
    /* Initial allocation. */
    size_t capacity = GROW_CAPACITY(0);
    buff->data = buffer_realloc(buff, capacity * n);
    if(buff->data == NULL) {
        res = STATUS_NOMEM;
        goto out;
    }

    buff->capacity = capacity;
    buff->n = n;

out:
    return res;
}

/* Pushes a single element to the buffer. */
status_t buffer_add(buffer_t *restrict buff, void *restrict data) {
    status_t res = STATUS_OK;
    NOARG(buff, res, out);
    GUARDn(buff->n, res,  out);

    /* Increase buffer capacity if need be. */
    if(buff->count + 1 > buff->capacity) {
        res = buffer_grow(buff);
        if(!STATUS_ISOK(res)) goto out;
    }

    memcpy((char *) buff->data + (buff->count * buff->n), data, buff->n);
    buff->count++;

out:
    return res;
}

/* Concatenates a NULL terminated buffer. NULL termination not added. */
status_t buffer_concat(buffer_t *restrict buff, void *data) {
    status_t res = STATUS_OK;
    NOARG(buff, res, out);
    GUARDn(buff->n, res,  out);

    /* Think of the buffer as a pure string buffer not taking termination
       element/character into account. */
    size_t count = strlen((const char *) data) / buff->n;
    /* Keep increasing buffer until it's OK. */
    while(buff->count + count > buff->capacity) {
        res = buffer_grow(buff);
        if(!STATUS_ISOK(res)) goto out;
    }

    /* Copy as pure string buffer. */
    memcpy((char *) buff->data + (buff->count * buff->n), data,
        count * buff->n);
    buff->count += count;

out:
    return res;
}

/* Pushes list of elements to the buffer. */
status_t buffer_append(buffer_t *restrict buff, void *data, size_t count) {
    status_t res = STATUS_OK;
    NOARG(buff, res, out);
    GUARDn(buff->n, res,  out);

    /* Keep increasing buffer until it's OK. */
    while(buff->count + count > buff->capacity) {
        res = buffer_grow(buff);
        if(!STATUS_ISOK(res)) goto out;
    }

    memcpy((char *) buff->data + (buff->count * buff->n), data,
        count * buff->n);
    buff->count += count;

out:
    return res;
}

/* Get element data denoted by index. */
void *buffer_get(buffer_t *restrict buff, int index) {
    void *res = NULL;
    if(buff == NULL || buff->n <= 0) goto out;

    if(index < 0)
        index += (int) buff->count;
    /* Invalid index. */
    if(index < 0 || (size_t) index >= buff->count)
        goto out;

    res = (char *) buff->data + (index * buff->n);

out:
    return res;
}

/* Get the final element of the buffer. */
void *buffer_back(buffer_t *restrict buff) {
    return buffer_get(buff, buff->count - 1);
}

/* Pop from buffer. */
void *buffer_pop(buffer_t *restrict buff) {
    void *res = NULL;
    if(buff == NULL || buff->count == 0) goto out;

    res = buffer_back(buff);
    buff->count--;

out:
    return res;
}

/* Retrieve buffer pointer and count from structure. */
void *buffer_retrieve(buffer_t *restrict buff, size_t *restrict count) {
    void *res = NULL;
    if(buff == NULL) goto out;

    res = buff->data;
    if(count != NULL)
        *count = buff->count;

out:
    return res;
}

/* Shrink buffer capacity to fit element count. */
void buffer_shrink_to_fit(buffer_t *restrict buff) {
    if(buff == NULL || buff->n <= 0) goto out;

    /* Special edge case, free memory if we have no elements. */
    if(buff->count == 0) {
        if(buff->arena == NULL)
            free(buff->data);

        buff->data = NULL;
        buff->capacity = 0;
        goto out;  /* done */
    }

    void *data = buffer_realloc(buff, buff->count * buff->n);
    if(data == NULL) goto out;

    /* Update. */
    buff->data = data;
    buff->capacity = buff->count;

out:
    return;
}

/* Resets the buffer. */
void buffer_reset(buffer_t *restrict buff) {
    if(buff != NULL) buff->count = 0;
}

/* Migrate buffer to an arena and use arena allocations afterwards. */
status_t buffer_arena_migrate(
    buffer_t *restrict buff,
    arena_t *restrict arena
) {
    status_t res = STATUS_OK;
    NOARG(buff, res, out);
    NOARG(arena, res, out);
    GUARDn(buff->n, res,  out);

    void *migrated_ptr = arena_strndup(arena, buff->data,
        buff->count * buff->n);
    /* arena_strndup() might return NULL if size is 0. */
    if(buff->count != 0 && migrated_ptr == NULL) {
        res = STATUS_NOMEM;
        goto out;
    }

    /* Free buffer data as we no longer need it (if we are not arena
       allocated). */
    if(buff->arena == NULL)
        free(buff->data);
    buff->arena = arena;
    buff->data = migrated_ptr;
    /* Arena migrate can be considered a buffer_shrink_to_fit() operation. */
    buff->capacity = buff->count;

out:
    return res;
}

/* Destroy a buffer. */
void buffer_release(buffer_t *restrict buff) {
    if(buff == NULL || buff->data == NULL) goto out;

    if(buff->arena == NULL)
        free(buff->data);

out:
    buff->data = buff->arena = NULL;
    buff->capacity = buff->count = 0U;
}

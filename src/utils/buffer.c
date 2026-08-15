#include <stdlib.h>
#include <string.h>
#include "utils/buffer.h"


/* Responsible for exponential growth of capacity (by twice). */
#define GROW_CAPACITY(x)    ((x) < BUFFER_INIT_CAPACITY ?    \
    BUFFER_INIT_CAPACITY : (x) << 1)

/* Report memory buffer allocation problem. */
#define NOMEM(buff, res)                                     \
    if(buff == NULL) {                                       \
        res = STATUS_NOMEM;                                  \
        goto out;                                            \
    }

/* Report if no buffer structure is provided. */
#define NOARG(buff_t, res)                                   \
    if(buff_t == NULL) {                                     \
        res = STATUS_NOARG;                                  \
        goto out;                                            \
    }


static void *buffer_realloc(buffer_t *restrict buff, void *ptr, size_t size) {
    return buff->arena != NULL ?
        arena_realloc(buff->arena, ptr, size, 0) :
        realloc(ptr, size);
}


/* Initializes buffer structure. */
status_t buffer_create(buffer_t *restrict buff, int n) {
    status_t res = STATUS_OK;
    NOARG(buff, res);

    buff->arena = NULL;
    buff->count = 0;
    buff->n = n;

    /* Initial allocation. */
    buff->capacity = GROW_CAPACITY(0);
    buff->data = buffer_realloc(buff, NULL, buff->capacity * buff->n);
    NOMEM(buff->data, res);

out:
    return res;
}

/* Pushes a single element to the buffer. */
status_t buffer_add(buffer_t *restrict buff, void *restrict data) {
    status_t res = STATUS_OK;
    NOARG(buff, res);

    /* Increase buffer capacity if need be. */
    if(buff->count + 1 > buff->capacity) {
        buff->capacity = GROW_CAPACITY(buff->capacity);
        buff->data = buffer_realloc(buff, buff->data, buff->capacity * buff->n);
        NOMEM(buff->data, res);
    }

    memcpy((char *) buff->data + (buff->count * buff->n), data, buff->n);
    buff->count++;

out:
    return res;
}

/* Concatenates a NULL terminated buffer. NULL termination not added. */
status_t buffer_concat(buffer_t *restrict buff, void *data) {
    status_t res = STATUS_OK;
    NOARG(buff, res);

    /* Think of the buffer as a pure string buffer not taking termination
       element/character into account. */
    size_t count = strlen((const char *) data) / buff->n;
    /* Keep increasing buffer until it's OK. */
    while(buff->count + count > buff->capacity) {
        buff->capacity = GROW_CAPACITY(buff->capacity);
        buff->data = buffer_realloc(buff, buff->data, buff->capacity * buff->n);
        NOMEM(buff->data, res);
    }

    /* Copy as pure string buffer. */
    memcpy((char *) buff->data + (buff->count * buff->n), data, count * buff->n);
    buff->count += count;

out:
    return res;
}

/* Pushes list of elements to the buffer. */
status_t buffer_append(buffer_t *restrict buff, void *data, size_t count) {
    status_t res = STATUS_OK;
    NOARG(buff, res);

    /* Keep increasing buffer until it's OK. */
    while(buff->count + count > buff->capacity) {
        buff->capacity = GROW_CAPACITY(buff->capacity);
        buff->data = buffer_realloc(buff, buff->data, buff->capacity * buff->n);
        NOMEM(buff->data, res);
    }

    memcpy((char *) buff->data + (buff->count * buff->n), data,
        count * buff->n);
    buff->count += count;

out:
    return res;
}

/* Pop from buffer. */
void *buffer_pop(buffer_t *restrict buff) {
    void *res = NULL;
    if(buff->count == 0) goto end;

    buff->count--;
    res = buffer_get(buff, buff->count);

end:
    return res;
}

/* Get element data denoted by index. */
void *buffer_get(buffer_t *restrict buff, int index) {
    void *res = NULL;
    if(buff == NULL) goto out;

    if(index < 0)
        index += buff->count;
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
    if(buff == NULL) goto out;

    buff->data = buffer_realloc(buff, buff->data, buff->count * buff->n);
    buff->capacity = buff->count;

out:
    return;
}

/* Resets the buffer. */
void buffer_reset(buffer_t *restrict buff) {
    if(buff == NULL) goto out;
    buff->count = 0;

out:
    return;
}

/* Migrate buffer to an arena and use arena allocations afterwards. */
status_t buffer_arena_migrate(
    buffer_t *restrict buff,
    arena_t *restrict arena
) {
    status_t res = STATUS_OK;
    if(buff->data == NULL) {
        res = STATUS_NODATA;
        goto out;
    }

    buff->arena = arena;
    /* There are no elements to migrate, so migration is successful. */
    if(buff->count == 0) goto out;

    void *migrated_ptr = arena_strndup(arena, buff->data,
        buff->count * buff->n);
    if(migrated_ptr == NULL) {
        res = STATUS_NOMEM;
        goto out;
    }

    /* Free buffer data as we no longer need it. */
    free(buff->data);
    buff->data = migrated_ptr;

out:
    return res;
}

/* Destroy a buffer. */
void buffer_release(buffer_t *restrict buff) {
    if(buff != NULL && buff->data != NULL && buff->arena == NULL)
        free(buff->data);
}

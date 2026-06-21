#include <stdlib.h>
#include <string.h>
#include "utils/buffer.h"
#include "status.h"


/* Responsible for exponential growth of capacity (by twice). */
#define _GROW_CAPACITY(x)    ((x) < BUFFER_INIT_CAPACITY ?    \
    BUFFER_INIT_CAPACITY : (x) * 2)

/* Report memory buffer allocation problem. */
#define _REPORT(buff, res)                                    \
    if(buff == NULL) {                                        \
        res = -MCC_NOMEM;                                     \
        goto out;                                             \
    }

/* Report if no buffer structure is provided. */
#define _NOARG(buff_t, res)                                   \
    if(buff_t == NULL) {                                      \
        res = -MCC_NOARG;                                     \
        goto out;                                             \
    }


static void *_buffer_realloc(buffer_t *restrict buff, void *ptr, size_t size) {
    return buff->arena != NULL ?
        arena_realloc(buff->arena, ptr, size, 0) :
        realloc(ptr, size);
}


/* Initializes buffer structure. */
int buffer_create(buffer_t *restrict buff, int n) {
    int res = MCC_OK;
    _NOARG(buff, res);

    buff->arena = NULL;
    buff->count = 0;
    buff->n = n;

    /* Initial allocation. */
    buff->capacity = _GROW_CAPACITY(0);
    buff->data = _buffer_realloc(buff, NULL, buff->capacity * buff->n);
    _REPORT(buff->data, res);

out:
    return res;
}

/* Pushes a single element to the buffer. */
int buffer_add(buffer_t *restrict buff, void *restrict data) {
    int res = MCC_OK;
    _NOARG(buff, res);

    /* Increase buffer capacity if need be. */
    if(buff->count + 1 > buff->capacity) {
        buff->capacity = _GROW_CAPACITY(buff->capacity);
        buff->data = _buffer_realloc(buff, buff->data, buff->capacity * buff->n);
        _REPORT(buff->data, res);
    }

    memcpy((char *) buff->data + (buff->count * buff->n), data, buff->n);
    buff->count++;

out:
    return res;
}

/* Concatenates a NULL terminated buffer. */
int buffer_concat(buffer_t *restrict buff, void *data) {
    int res = MCC_OK;
    _NOARG(buff, res);

    /* Think of the buffer as a pure string buffer not taking termination
       element/character into account. */
    size_t count = strlen((const char *) data) / buff->n;
    /* Keep increasing buffer until it's OK. */
    while(buff->count + count > buff->capacity) {
        buff->capacity = _GROW_CAPACITY(buff->capacity);
        buff->data = _buffer_realloc(buff, buff->data, buff->capacity * buff->n);
        _REPORT(buff->data, res);
    }

    /* Copy as pure string buffer. */
    memcpy((char *) buff->data + (buff->count * buff->n), data, count * buff->n);
    buff->count += count;

out:
    return res;
}

/* Pushes list of elements to the buffer. */
int buffer_append(buffer_t *restrict buff, void *data, size_t count) {
    int res = MCC_OK;
    _NOARG(buff, res);

    /* Keep increasing buffer until it's OK. */
    while(buff->count + count > buff->capacity) {
        buff->capacity = _GROW_CAPACITY(buff->capacity);
        buff->data = _buffer_realloc(buff, buff->data, buff->capacity * buff->n);
        _REPORT(buff->data, res);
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
    if(buff == NULL) goto out;

    if(index < 0)
        index += buff->count;

    if(index < 0 || (size_t) index >= buff->count)
        goto out;

    res = (char *) buff->data + (index * buff->n);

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
    if(buff == NULL) goto out;

    buff->data = _buffer_realloc(buff, buff->data, buff->count * buff->n);
    buff->capacity = buff->count;

out:
    return;
}


/* Migrate buffer to an arena and use arena allocations afterwards. */
int buffer_arena_migrate(buffer_t *restrict buff, arena_t *restrict arena) {
    int res = MCC_OK;
    if(buff->data == NULL) {
        res = -MCC_NODATA;
        goto out;
    }

    buff->arena = arena;
    void *migrated_ptr = arena_strndup(arena, buff->data, buff->count * buff->n);
    if(migrated_ptr == NULL) {
        res = -MCC_NOMEM;
        goto out;
    }

    /* Free buffer data as we no longer need it.*/
    free(buff->data);
    buff->data = migrated_ptr;

out:
    return res;
}

/* Destroy a buffer. */
void buffer_release(buffer_t *restrict buff) {
    if(buff != NULL && buff->data != NULL)
        free(buff->data);
}

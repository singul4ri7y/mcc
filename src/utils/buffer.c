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


/* Initializes buffer structure. */
int buffer_create(buffer_t *restrict buff, int n) {
    int res = MCC_OK;
    _NOARG(buff, res);

    buff->count = 0;
    buff->n = n;

    /* Initial allocation. */
    buff->capacity = _GROW_CAPACITY(0);
    buff->data = realloc(NULL, buff->capacity * buff->n);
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
        buff->data     = realloc(buff->data, buff->capacity * buff->n);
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
        buff->data     = realloc(buff->data, buff->capacity * buff->n);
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
        buff->data     = realloc(buff->data, buff->capacity * buff->n);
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

    buff->data = realloc(buff->data, buff->count * buff->n);
    buff->capacity = buff->count;

out:
    return;
}

/* Destroy a buffer. */
void buffer_release(buffer_t *restrict buff) {
    if(buff != NULL && buff->data)
        free(buff->data);
}

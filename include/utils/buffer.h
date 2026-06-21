/* A buffer system which can be used as a vector and/or string builder. */

#ifndef MCC_BUFFER_H
#define MCC_BUFFER_H

#include <stddef.h>
#include "utils/arena.h"


/* Initial capacity. */
#define BUFFER_INIT_CAPACITY             64

/* Helper macro to create buffer of specific type. */
#define BUFFER_CREATE(buff, type)        buffer_create(buff, sizeof(type))    \

/* Get an element from buffer. */
#define BUFFER_GET(buff, type, index)    (type *) buffer_get(buff, index)     \

/* Foreach loop to iterate over the buffer. */
#define BUFFER_FOREACHi(buff, type, value, __i)                               \
    for(type *value = ((type *) (buff)->data) + __i;                          \
        value < ((type *) (buff)->data) + (buff)->count;                      \
        value++)

#define BUFFER_FOREACH0(buff, type, value)                                    \
    BUFFER_FOREACHi(buff, type, value, 0)

#ifndef _BUFFER_FOREACH_EXPAND
#define _BUFFER_FOREACH_EXPAND(_1, _2, _3, _4, FN, ...)  FN
#endif  // _BUFFER_FOREACH_EXPAND

#define BUFFER_FOREACH(...) _BUFFER_FOREACH_EXPAND(__VA_ARGS__,               \
    BUFFER_FOREACHi, BUFFER_FOREACH0)(__VA_ARGS__)


/* Represent any type of buffer of any type. */
typedef struct buffer {
    void *data;                  /* The buffer */
    arena_t *arena;              /* When using arena allocation. */
    size_t capacity;             /* How many elements were allocated? */
    size_t count;                /* Element count in the buffer */
    int n;                       /* Size of a single element */
} buffer_t;


/* Initializes buffer structure. */
int buffer_create(buffer_t *restrict buff, int n);

/* Pushes a single element to the buffer. */
int buffer_add(buffer_t *restrict buff, void *restrict data);

/* Concatenates a NULL terminated buffer. */
int buffer_concat(buffer_t *restrict buff, void *data);

/* Pushes list of elements to the buffer. */
int buffer_append(buffer_t *restrict buff, void *data, size_t count);

/* Get element data denoted by index. */
void *buffer_get(buffer_t *restrict buff, int index);

/* Retrieve buffer pointer and count from structure. */
/* NOTE: It is always recommended to add a terminator character using
 *   `mcc_buffer_add` while retrieving string type data.
 */
void *buffer_retrieve(buffer_t *restrict buff, size_t *restrict count);

/* Shrink buffer capacity to fit element count. */
/* May mess up memory size alignment. Hence, recommended to use when buffer is
 * being returned or data is getting retrieved. */
void buffer_shrink_to_fit(buffer_t *restrict buff);

/* Migrate buffer to an arena and use arena allocations afterwards. */
int buffer_arena_migrate(buffer_t *restrict buff, arena_t *restrict arena);

/* Destroy a buffer. */
void buffer_release(buffer_t *restrict buff);

#endif  // MCC_BUFFER_H

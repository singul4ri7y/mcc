/* A buffer system which can be used as a vector and/or string builder. */

#ifndef MCC_BUFFER_H
#define MCC_BUFFER_H

#include <stddef.h>

/* ================ HELPER MACRO ================ */

/* Initial capacity. */
#define MCC_BUFFER_INIT_CAPACITY             64

/* Helper macro to create buffer of specific type. */
#define MCC_BUFFER_CREATE(buff, type)        mcc_buffer_create(buff,         \
    sizeof(type))

/* Get an element from buffer. */
#define MCC_BUFFER_GET(buff, type, index)    (type *) mcc_buffer_get(buff,   \
    index)

/* Foreach loop to iterate over the buffer. */
#define MCC_BUFFER_FOREACHi(buff, type, value, __i)                           \
    for(type *value = ((type *) (buff)->data) + __i;                          \
        value < ((type *) (buff)->data) + (buff)->count;                     \
        value++)

#define MCC_BUFFER_FOREACH0(buff, type, value)                                \
    MCC_BUFFER_FOREACHi(buff, type, value, 0)

#ifndef __MACRO
#define __MACRO(_1, _2, _3, _4, FN, ...)  FN
#endif  // __MACRO

#define MCC_BUFFER_FOREACH(...) __MACRO(__VA_ARGS__, MCC_BUFFER_FOREACHi,     \
    MCC_BUFFER_FOREACH0)(__VA_ARGS__)

/* ================ HELPER MACRO END ================ */


/* ================ DATA STRUCTURES ================ */

/* Represent any type of buffer of any type. */
typedef struct mcc_buffer {
    void *data;                  // The buffer
    size_t capacity;             // How many elements were allocated?
    size_t count;                // Element count in the buffer
    int n;                       // Size of a single element
} mcc_buffer_t;

/* ================ DATA STRUCTURES END ================ */


/* ================ DECLARATIONS ================ */

/* Initializes buffer structure. */
int mcc_buffer_create(mcc_buffer_t *restrict buff, int n);

/* Pushes a single element to the buffer. */
int mcc_buffer_add(mcc_buffer_t *restrict buff,
    void *restrict data);

/* Concatenates a NULL terminated buffer. */
int mcc_buffer_concat(mcc_buffer_t *restrict buff,
    void *data);

/* Pushes list of elements to the buffer. */
int mcc_buffer_append(mcc_buffer_t *restrict buff,
    void *data, size_t count);

/* Get element data denoted by index. */
void *mcc_buffer_get(mcc_buffer_t *restrict buff,
    ptrdiff_t index);

/* Retrieve buffer pointer and count from structure. */
/* NOTE: It is always recommended to add a terminator character using
 *   `mcc_buffer_add` while retrieving string type data.
 */
void *mcc_buffer_retrieve(mcc_buffer_t *restrict buff,
    size_t *restrict count);

/* Shrink buffer capacity to fit element count. */
/* May mess up memory size alignment. Hence, recommended to use when buffer is
 * being returned or data is getting retrieved. */
void mcc_buffer_shrink_to_fit(mcc_buffer_t *restrict buff);

/* Destroy a buffer. */
void mcc_buffer_release(mcc_buffer_t *restrict buff);

/* ================ DECLARATIONS END ================ */

#endif  // MCC_BUFFER_H

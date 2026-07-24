#include <stdio.h>
#include "utils/buffer.h"
#include "lex.h"
#include "utils/arena.h"

// int compile_file(const char *in_name, const char *out_name, int flags) {
//     return 0;
// }

int main() {
    struct arena a;
    arena_create(&a, 256);

    /* Allocate first object */
    void *p = arena_malloc(&a, 64, 8);

    /* Allocate a second object that fills remaining space so p can't grow */
    void *fill = arena_malloc(&a, 128, 8);

    /* Try to grow p - should require moving to a new region */
    void *q = arena_realloc(&a, p, 128, 8);
    /* If the allocator's move path works, q should be a different pointer */
    /* This also exercises the uninitialized `it` variable (line 129 in arena.c) */

    arena_release(&a);

    printf("Material C\n");
    return 0;
}

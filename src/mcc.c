#include <stdio.h>
#include "utils/buffer.h"

int compile_file(const char *in_name, const char *out_name, int flags) {
    return 0;
}

int main() {
    mcc_buffer_t buff;
    MCC_BUFFER_CREATE(&buff, int);

    int x = 10;
    mcc_buffer_add(&buff, &x);
    x = 100;
    mcc_buffer_add(&buff, &x);

    MCC_BUFFER_FOREACH(&buff, int, i) {
        printf("%d\n", *i);
    }

    mcc_buffer_release(&buff);

    printf("Material C");
    return 0;
}

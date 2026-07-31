#include <stddef.h>
#include <stdlib.h>
#include <time.h>

/* Many more to come. */
static const char *const quotes[] = {
    "An idiot admires complexity, a genius admires simplicity.",
    "The master has segfaulted more times than the novice has even tried.",
    "Good programmers write code for humans.",
    "The compilers, Chico. They never lie.",
    "Compilation failed successfully.",
    "Confusion is part of programming.",
    "Do one thing and do it well.",
    "Every character become tokens. Eventually."
};

/* Literally does what it says. */
const char *fetch_wisdom(void)
{
    static int seeded = 0;
    if(!seeded) {
        srand((unsigned) time(NULL));
        seeded = 1;
    }

    return quotes[rand() % (sizeof quotes / sizeof *quotes)];
}

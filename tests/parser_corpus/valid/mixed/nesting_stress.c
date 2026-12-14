/* Nesting and scale stress (valid C99, original work for MCC).
 *
 * Features: deep parenthesization, chained unary operators,
 * multi-dimensional arrays with nested initializers, deeply nested
 * blocks, a many-case switch, expression bit-field width, enumerator
 * referencing a prior enumerator, function-type typedef, qualified
 * parameters, escapes and non-decimal literals.
 * Standard: strict ISO C99 (no else, no (void), fresh tags only).
 * Provenance: original, authored for the MCC parser corpus.
 */
int deep = (((((((((((((((a)))))))))))))));
int neg = ~~~~~~v;
int cube[2][3][2] = {{{1, 2}, {3, 4}, {5, 6}}, {{7, 8}, {9, 10}, {11, 12}}};
int hex_oct = 0x1F;
int perm = 0755;
const char *esc = "a\nb\tc";

struct NSW { int a : 1 + 2; };
enum NSE { NSA, NSB = NSA + 10 };

typedef int NSF(int a);
NSF nsg;

void nsp(int * restrict p, int arr[static const 8]);

int nsw(int n) {
    int t;
    t = 0;
    switch (n) {
    case 0: t = t + 1;
    case 1: t = t + 2;
    case 2: t = t + 3;
    case 3: t = t + 4;
    case 4: t = t + 5;
    case 5: t = t + 6;
    case 6: t = t + 7;
    default: t = t + 8;
    }
    {
        {
            {
                {
                    t = t + n;
                }
            }
        }
    }
    return t;
}

/* Everything about language standard and feature conformance. */

#ifndef MCC_ST_H
#define MCC_ST_H

#include <stdint.h>
#include <stdbool.h>
#include "status.h"
#include "diag.h"


/* Standard identifiers: basically `__STDC_VERSION__` values where one exists.
   Material C standard inherits all ISO features that are not explicitly removed
   by prior standards. */
typedef enum std {
    STD_NONE = 0,
    STD_C89  = 198901,
    STD_C99  = 199901,
    STD_C11  = 201112,
    STD_C17  = 201710,
    STD_C23  = 202311,
    STD_MC27 = 202700  // TODO: Use fixed month no.
} std_t;


// TODO: Revise this, AI generated. Looks good for now.
/* Feature list information supported by the compiler. */
#define STD_FEATURE_LIST(Z)                                                    \
    /* Standard C99: declarations and scoping (parser, except scopes) */       \
    Z(MIXED_DECLS, "mixed declarations and statements",                        \
      "declarations can appear anywhere in a block, not only at its start.",   \
      STD_C99, STD_NONE, true)                                                 \
    Z(FOR_DECL, "declarations in for loops",                                   \
      "the first clause of a for loop can declare variables.",                 \
      STD_C99, STD_NONE, true)                                                 \
    Z(CONTROL_BLOCKS, "scopes for control statements",                         \
      "selection and iteration statements and their bodies have scopes.",      \
      STD_C99, STD_NONE, false)                                                \
\
    /* Standard C99: types (parser syntax, plus semantic and codegen needs) */ \
    Z(BOOL, "_Bool type",                                                      \
      "_Bool is the built-in boolean type.",                                   \
      STD_C99, STD_NONE, true)                                                 \
    Z(LONG_LONG, "long long integers",                                         \
      "adds the long long and unsigned long long integer types.",              \
      STD_C99, STD_NONE, true)                                                 \
    Z(COMPLEX, "complex types",                                                \
      "adds complex floating-point types through the _Complex keyword.",       \
      STD_C99, STD_NONE, true)                                                 \
    Z(IMAGINARY, "imaginary types",                                            \
      "adds optional imaginary floating-point types through _Imaginary.",      \
      STD_C99, STD_NONE, true)                                                 \
    Z(VLA, "variable length arrays",                                           \
      "array bounds can be runtime expressions.",                              \
      STD_C99, STD_NONE, true)                                                 \
    Z(VARIABLY_MODIFIED, "variably modified types",                            \
      "covers VLAs and pointers to types that contain a VLA.",                 \
      STD_C99, STD_NONE, true)                                                 \
    Z(FLEX_ARRAY, "flexible array members",                                    \
      "the last member of a structure can be an array of unspecified size.",   \
      STD_C99, STD_NONE, true)                                                 \
\
    /* Standard C99: specifiers, qualifiers, declarators (parser) */           \
    Z(INLINE, "inline functions",                                              \
      "adds the inline function specifier.",                                   \
      STD_C99, STD_NONE, true)                                                 \
    Z(RESTRICT, "restrict pointers",                                           \
      "adds the restrict qualifier, a promise that pointers do not alias.",    \
      STD_C99, STD_NONE, true)                                                 \
    Z(ARRAY_PARAM_STATIC, "static in array parameters",                        \
      "an array parameter can use static to give a minimum element count.",    \
      STD_C99, STD_NONE, true)                                                 \
    Z(ARRAY_PARAM_QUALS, "qualifiers in array parameters",                     \
      "qualifiers inside an array parameter apply to the resulting pointer.",  \
      STD_C99, STD_NONE, true)                                                 \
    Z(IDEMPOTENT_QUALS, "repeated qualifiers",                                 \
      "repeating a qualifier has the same effect as writing it once.",         \
      STD_C99, STD_NONE, false)                                                \
    Z(ENUM_TRAILING_COMMA, "trailing comma in enums",                          \
      "an enumerator list can end with a comma.",                              \
      STD_C99, STD_NONE, true)                                                 \
\
    /* Standard C99: initializers (parser syntax) */                           \
    Z(DESIGNATED_INIT, "designated initializers",                              \
      "initializers can name the array element or struct member they set.",    \
      STD_C99, STD_NONE, true)                                                 \
    Z(COMPOUND_LITERAL, "compound literals",                                   \
      "creates an unnamed object from a type name and an initializer list.",   \
      STD_C99, STD_NONE, true)                                                 \
\
    /* Standard C99: semantic rules (not parser syntax) */                     \
    Z(INTEGER_PROMOTIONS, "integer promotions",                                \
      "defines integer promotions and the usual arithmetic conversions.",      \
      STD_C99, STD_NONE, false)                                                \
    Z(INTEGER_CONST_RULES, "integer constant types",                           \
      "extends type selection for integer constants to long long.",            \
      STD_C99, STD_NONE, false)                                                \
    Z(SIGNED_DIV, "signed division rounding",                                  \
      "signed integer division always truncates toward zero.",                 \
      STD_C99, STD_NONE, false)                                                \
    Z(EFFECTIVE_TYPE, "effective types",                                       \
      "memory accesses must follow the effective-type aliasing rules.",        \
      STD_C99, STD_NONE, false)                                                \
    Z(STRUCT_COMPAT, "tagged type compatibility",                              \
      "defines when tagged types in different translation units match.",       \
      STD_C99, STD_NONE, false)                                                \
    Z(PREDEFINED_FUNC, "__func__",                                             \
      "__func__ gives the name of the enclosing function inside its body.",    \
      STD_C99, STD_NONE, false)                                                \
\
    /* C99 lexer and preprocessor features (parser handles HEX_FLOAT only) */  \
    Z(LINE_COMMENTS, "line comments",                                          \
      "two slashes start a comment that runs to the end of the line.",         \
      STD_C99, STD_NONE, false)                                                \
    Z(HEX_FLOAT, "hexadecimal floating constants",                             \
      "hexadecimal floating constants use p or P for a binary exponent.",      \
      STD_C99, STD_NONE, true)                                                 \
    Z(MIXED_STRING_LITS, "mixed string concatenation",                         \
      "adjacent narrow and wide string literals can be concatenated.",         \
      STD_C99, STD_NONE, false)                                                \
    Z(UNIVERSAL_CHARS, "universal character names",                            \
      "identifiers can contain \\u and \\U universal character names.",        \
      STD_C99, STD_NONE, false)                                                \
    Z(EXTENDED_IDENTIFIERS, "extended identifier characters",                  \
      "identifiers can contain extended source characters that are allowed.",  \
      STD_C99, STD_NONE, false)                                                \
    Z(VARIADIC_MACROS, "variadic macros",                                      \
      "function-like macros can take a variable number of arguments.",         \
      STD_C99, STD_NONE, false)                                                \
    Z(EMPTY_MACRO_ARGS, "empty macro arguments",                               \
      "a macro argument can consist of no tokens at all.",                     \
      STD_C99, STD_NONE, false)                                                \
    Z(PRAGMA_OPERATOR, "_Pragma operator",                                     \
      "_Pragma(\"...\") expands to the equivalent #pragma directive.",         \
      STD_C99, STD_NONE, false)                                                \
    Z(PP_INTMAX, "preprocessor integer width",                                 \
      "#if expressions use the standard greatest-width integer types.",        \
      STD_C99, STD_NONE, false)                                                \
\
    /* C99 implementation limits (requirements on the implementation) */       \
    Z(TRANSLATION_LIMITS, "translation limits",                                \
      "raises the minimum limits that every implementation must support.",     \
      STD_C99, STD_NONE, false)                                                \
    Z(FLOAT_LIMITS, "floating-point characteristics",                          \
      "defines the floating-point model and the macros that describe it.",     \
      STD_C99, STD_NONE, false)                                                \
\
    /* C99 predefined macros (set by the compiler or preprocessor) */          \
    Z(STDC_VERSION, "__STDC_VERSION__",                                        \
      "__STDC_VERSION__ is defined as 199901L in C99 mode.",                   \
      STD_C99, STD_NONE, false)                                                \
    Z(STDC_HOSTED, "__STDC_HOSTED__",                                          \
      "tells whether the implementation is hosted or freestanding.",           \
      STD_C99, STD_NONE, false)                                                \
    Z(STDC_IEC559, "__STDC_IEC_559__",                                         \
      "optionally signals support for IEC 60559 floating-point arithmetic.",   \
      STD_C99, STD_NONE, false)                                                \
    Z(STDC_IEC559_CX, "__STDC_IEC_559_COMPLEX__",                              \
      "optionally signals IEC 60559-compatible complex arithmetic.",           \
      STD_C99, STD_NONE, false)                                                \
    Z(STDC_ISO10646, "__STDC_ISO_10646__",                                     \
      "optionally reports which ISO 10646 edition wchar_t values follow.",     \
      STD_C99, STD_NONE, false)                                                \
    Z(STDC_MB_NEQ_WC, "__STDC_MB_MIGHT_NEQ_WC__",                              \
      "signals that a character's multibyte and wide values might differ.",    \
      STD_C99, STD_NONE, false)                                                \
\
    /* C99 optional annexes (only apply to implementations that opt in) */     \
    Z(IEC_60559_FP, "IEC 60559 floating point (annex F)",                      \
      "optional annex that specifies IEC 60559 floating-point behavior.",      \
      STD_C99, STD_NONE, false)                                                \
    Z(IEC_60559_CX, "IEC 60559 complex arithmetic (annex G)",                  \
      "optional annex that specifies IEC 60559-compatible complex math.",      \
      STD_C99, STD_NONE, false)                                                \
\
    /* C99 STDC pragmas (affect code generation, not parsing) */               \
    Z(FENV_ACCESS, "FENV_ACCESS pragma",                                       \
      "tells the compiler that code reads or changes floating-point state.",   \
      STD_C99, STD_NONE, false)                                                \
    Z(FP_CONTRACT, "FP_CONTRACT pragma",                                       \
      "controls whether the compiler may fuse floating-point operations.",     \
      STD_C99, STD_NONE, false)                                                \
    Z(CX_LIMITED_RANGE, "CX_LIMITED_RANGE pragma",                             \
      "lets the compiler use faster complex arithmetic with limited range.",   \
      STD_C99, STD_NONE, false)                                                \
\
    /* C99 library: new headers */                                             \
    Z(STDBOOL_H, "<stdbool.h>",                                                \
      "defines the bool, true and false macros on top of _Bool.",              \
      STD_C99, STD_NONE, false)                                                \
    Z(STDINT_H, "<stdint.h>",                                                  \
      "provides fixed-width and other portable integer types.",                \
      STD_C99, STD_NONE, false)                                                \
    Z(INTTYPES_H, "<inttypes.h>",                                              \
      "provides integer format macros and greatest-width conversions.",        \
      STD_C99, STD_NONE, false)                                                \
    Z(COMPLEX_H, "<complex.h>",                                                \
      "declares the complex types, macros and math functions.",                \
      STD_C99, STD_NONE, false)                                                \
    Z(TGMATH_H, "<tgmath.h>",                                                  \
      "provides math macros that pick a function from the argument type.",     \
      STD_C99, STD_NONE, false)                                                \
    Z(FENV_H, "<fenv.h>",                                                      \
      "declares the floating-point environment and exception functions.",      \
      STD_C99, STD_NONE, false)                                                \
\
    /* C99 library: <stdlib.h>, <stdarg.h> and <inttypes.h> additions */       \
    Z(ATOLL, "atoll()",                                                        \
      "converts a string to a long long.",                                     \
      STD_C99, STD_NONE, false)                                                \
    Z(STRTO_LONG_LONG, "strtoll() and strtoull()",                             \
      "converts strings to long long and unsigned long long.",                 \
      STD_C99, STD_NONE, false)                                                \
    Z(STRTO_FLOAT, "strtof() and strtold()",                                   \
      "converts strings to float and long double.",                            \
      STD_C99, STD_NONE, false)                                                \
    Z(LLABS, "llabs()",                                                        \
      "returns the absolute value of a long long.",                            \
      STD_C99, STD_NONE, false)                                                \
    Z(LLDIV, "lldiv()",                                                        \
      "divides two long long values, giving quotient and remainder.",          \
      STD_C99, STD_NONE, false)                                                \
    Z(EXIT, "_Exit()",                                                         \
      "ends the program immediately, without normal cleanup.",                 \
      STD_C99, STD_NONE, false)                                                \
    Z(VA_COPY, "va_copy()",                                                    \
      "copies the current state of a va_list.",                                \
      STD_C99, STD_NONE, false)                                                \
    Z(IMAX_ARITH, "imaxabs() and imaxdiv()",                                   \
      "absolute value and division for the greatest-width integer type.",      \
      STD_C99, STD_NONE, false)                                                \
    Z(IMAX_CONVERSION, "imax string conversions",                              \
      "converts strings to the greatest-width integer types.",                 \
      STD_C99, STD_NONE, false)                                                \
\
    /* C99 library: formatted I/O */                                           \
    Z(SNPRINTF, "snprintf() and vsnprintf()",                                  \
      "formatted output that never writes past a given buffer size.",          \
      STD_C99, STD_NONE, false)                                                \
    Z(VSCANF, "vscanf() family",                                               \
      "adds va_list versions of the formatted input functions.",               \
      STD_C99, STD_NONE, false)                                                \
    Z(IO_LENGTH_MODS, "new I/O length modifiers",                              \
      "adds the hh, ll, j, z and t modifiers to formatted I/O.",               \
      STD_C99, STD_NONE, false)                                                \
    Z(HEX_IO, "hexadecimal float I/O",                                         \
      "adds the %a and %A conversions for hexadecimal floating point.",        \
      STD_C99, STD_NONE, false)                                                \
    Z(PRINTF_LF, "printf %lf",                                                 \
      "printf accepts an l before a floating conversion and ignores it.",      \
      STD_C99, STD_NONE, false)                                                \
\
    /* C99 library: characters, wide characters and time */                    \
    Z(ISBLANK, "isblank()",                                                    \
      "tests whether a character is a space or a horizontal tab.",             \
      STD_C99, STD_NONE, false)                                                \
    Z(ISWBLANK, "iswblank()",                                                  \
      "tests whether a wide character is a blank character.",                  \
      STD_C99, STD_NONE, false)                                                \
    Z(WIDE_STRTO_FLOAT, "wcstof() and wcstold()",                              \
      "converts wide strings to float and long double.",                       \
      STD_C99, STD_NONE, false)                                                \
    Z(WIDE_SCAN, "wide vscanf() family",                                       \
      "adds va_list versions of the wide-character input functions.",          \
      STD_C99, STD_NONE, false)                                                \
    Z(STRFTIME, "strftime() E and O modifiers",                                \
      "standardizes the E and O modifiers in time format strings.",            \
      STD_C99, STD_NONE, false)                                                \
\
    /* C99 library: <math.h> additions */                                      \
    Z(MATH_CLASSIFY, "floating-point classification",                          \
      "adds macros that classify floating-point values, like isnan().",        \
      STD_C99, STD_NONE, false)                                                \
    Z(MATH_COMPARE, "floating-point comparison",                               \
      "adds comparison macros that do not raise exceptions on NaN.",           \
      STD_C99, STD_NONE, false)                                                \
    Z(MATH_FUNCTIONS, "additional math functions",                             \
      "adds rounding, remainder, error and other new math functions.",         \
      STD_C99, STD_NONE, false)                                                \
    Z(MATH_FMA, "fused multiply-add",                                          \
      "adds the fma() functions, which multiply and add with one rounding.",   \
      STD_C99, STD_NONE, false)                                                \
    Z(MATH_FLOAT_VARIANTS, "float and long double math",                       \
      "adds float and long double versions of the math functions.",            \
      STD_C99, STD_NONE, false)                                                \
    Z(MATH_ERRHANDLING, "math error handling",                                 \
      "defines math_errhandling and how math functions report errors.",        \
      STD_C99, STD_NONE, false)                                                \
\
    /* Removed features (C99 removed the implicit ones, C23 the K&R ones) */   \
    Z(IMPLICIT_INT, "implicit int",                                            \
      "a declaration can leave out the type and default to int.",              \
      STD_C89, STD_C99, true)                                                  \
    Z(IMPLICIT_FUNC, "implicit function declarations",                         \
      "calling an undeclared function declares it implicitly.",                \
      STD_C89, STD_C99, false)                                                 \
    Z(KR_DEFINITION, "K&R function definitions",                               \
      "old-style definitions list parameter types after the declarator.",      \
      STD_C89, STD_C23, true)                                                  \
    Z(UNPROTOTYPED, "unprototyped functions",                                  \
      "an empty parameter list means the parameter types are unspecified.",    \
      STD_C89, STD_C23, true)                                                  \
\
    /* MC27 extensions (parser syntax, DIGIT_SEP also touches the lexer) */    \
    Z(BINARY_LITERAL, "binary literals",                                       \
      "integer constants can use the 0b or 0B prefix for binary digits.",      \
      STD_MC27, STD_NONE, true)                                                \
    Z(DIGIT_SEP, "digit separators",                                           \
      "numeric constants can use separators to group digits.",                 \
      STD_MC27, STD_NONE, true)                                                \
    Z(EMPTY_INIT, "empty initializers",                                        \
      "an initializer list can be empty: {}.",                                 \
      STD_MC27, STD_NONE, true)                                                \
    Z(PARAM_DEFAULT, "default parameter values",                               \
      "function parameters can have default initializers.",                    \
      STD_MC27, STD_NONE, true)                                                \
    Z(SHARED_PARAM_TYPE, "shared parameter types",                             \
      "a parameter can reuse the type specifier of the one before it.",        \
      STD_MC27, STD_NONE, true)


typedef enum std_feature {
#define FEATURE_X_(id, name, desc, since, until, impl)    STD_FEATURE_##id,
    STD_FEATURE_LIST(FEATURE_X_)
#undef FEATURE_X_

    STD_FEATURE_COUNT_
} std_feature_t;

typedef enum std_feature_status {
    STD_STATUS_AVAILABLE,    /* feature available */
    STD_STATUS_LATER,        /* implemented in later standards */
    STD_STATUS_REMOVED,      /* feature removed in current standard or prior */
    STD_STATUS_UNIMPL,       /* feature not implemented yet */
    STD_STATUS_INVALID = -1
} std_feature_status_t;

/* Structure holding feature information. */
typedef struct std_feature_info {
    const char *const name;
    const char *const desc;

    /* Standard information. */
    uint64_t since : 30;
    uint64_t until : 30;
    uint64_t implemented : 1;
} std_feature_info_t;


/* Default language standard, MC27. */
static inline std_t std_default(void) { return STD_MC27; }

/* Parse language string and set the language standard. */
status_t std_parse(std_t *restrict std, const char *const name);

/* Human readable standard name, e.g. MC27 (Material C). */
const char *std_name(std_t std);

/* Query feature information. */
const std_feature_info_t *std_get_feature_info(std_feature_t feature);

/* Query about feature status. */
std_feature_status_t std_get_feature_status(std_t std, std_feature_t feature);

/* Require feature error helper function. Returns true if the feature is
   available. */
bool std_require_feature(
    std_t std, std_feature_t feature, span_id_t span,
    buffer_t *restrict report, arena_t *restrict arena
);

#endif  /* MCC_STD_H */

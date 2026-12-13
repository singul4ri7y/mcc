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
    Z(MIXED_DECLS, "Mixed declarations and statements",                        \
      "Declarations can appear anywhere in a block, not only at its start.",   \
      STD_C99, STD_NONE, true)                                                 \
    Z(FOR_DECL, "Declarations in for loops",                                   \
      "The first clause of a for loop can declare variables.",                 \
      STD_C99, STD_NONE, true)                                                 \
    Z(CONTROL_BLOCKS, "Scopes for control statements",                         \
      "Selection and iteration statements and their bodies have scopes.",      \
      STD_C99, STD_NONE, false)                                                \
\
    /* Standard C99: types (parser syntax, plus semantic and codegen needs) */ \
    Z(BOOL, "_Bool type",                                                      \
      "_Bool is the built-in Boolean type.",                                   \
      STD_C99, STD_NONE, true)                                                 \
    Z(LONG_LONG, "long long integers",                                         \
      "Adds the long long and unsigned long long integer types.",              \
      STD_C99, STD_NONE, true)                                                 \
    Z(COMPLEX, "Complex types",                                                \
      "Adds complex floating-point types through the _Complex keyword.",       \
      STD_C99, STD_NONE, true)                                                 \
    Z(IMAGINARY, "Imaginary types",                                            \
      "Adds optional imaginary floating-point types through _Imaginary.",      \
      STD_C99, STD_NONE, true)                                                 \
    Z(VLA, "Variable length arrays",                                           \
      "Array bounds can be runtime expressions.",                              \
      STD_C99, STD_NONE, true)                                                 \
    Z(VARIABLY_MODIFIED, "Variably modified types",                            \
      "Covers VLAs and pointers to types that contain a VLA.",                 \
      STD_C99, STD_NONE, true)                                                 \
    Z(FLEX_ARRAY, "Flexible array members",                                    \
      "The last member of a structure can be an array of unspecified size.",   \
      STD_C99, STD_NONE, true)                                                 \
\
    /* Standard C99: specifiers, qualifiers, declarators (parser) */           \
    Z(INLINE, "inline functions",                                              \
      "Adds the inline function specifier.",                                   \
      STD_C99, STD_NONE, true)                                                 \
    Z(RESTRICT, "restrict pointers",                                           \
      "Adds the restrict qualifier, a promise that pointers do not alias.",    \
      STD_C99, STD_NONE, true)                                                 \
    Z(ARRAY_PARAM_STATIC, "static in array parameters",                        \
      "An array parameter can use static to give a minimum element count.",    \
      STD_C99, STD_NONE, true)                                                 \
    Z(ARRAY_PARAM_QUALS, "Qualifiers in array parameters",                     \
      "Qualifiers inside an array parameter apply to the resulting pointer.",  \
      STD_C99, STD_NONE, true)                                                 \
    Z(IDEMPOTENT_QUALS, "Repeated qualifiers",                                 \
      "Repeating a qualifier has the same effect as writing it once.",         \
      STD_C99, STD_NONE, false)                                                \
    Z(ENUM_TRAILING_COMMA, "Trailing comma in enums",                          \
      "An enumerator list can end with a comma.",                              \
      STD_C99, STD_NONE, true)                                                 \
\
    /* Standard C99: initializers (parser syntax) */                           \
    Z(DESIGNATED_INIT, "Designated initializers",                              \
      "Initializers can name the array element or struct member they set.",    \
      STD_C99, STD_NONE, true)                                                 \
    Z(COMPOUND_LITERAL, "Compound literals",                                   \
      "Creates an unnamed object from a type name and an initializer list.",   \
      STD_C99, STD_NONE, true)                                                 \
\
    /* Standard C99: semantic rules (not parser syntax) */                     \
    Z(INTEGER_PROMOTIONS, "Integer promotions",                                \
      "Defines integer promotions and the usual arithmetic conversions.",      \
      STD_C99, STD_NONE, false)                                                \
    Z(INTEGER_CONST_RULES, "Integer constant types",                           \
      "Extends type selection for integer constants to long long.",            \
      STD_C99, STD_NONE, false)                                                \
    Z(SIGNED_DIV, "Signed division rounding",                                  \
      "Signed integer division always truncates toward zero.",                 \
      STD_C99, STD_NONE, false)                                                \
    Z(EFFECTIVE_TYPE, "Effective types",                                       \
      "Memory accesses must follow the effective-type aliasing rules.",        \
      STD_C99, STD_NONE, false)                                                \
    Z(STRUCT_COMPAT, "Tagged type compatibility",                              \
      "Defines when tagged types in different translation units match.",       \
      STD_C99, STD_NONE, false)                                                \
    Z(PREDEFINED_FUNC, "__func__",                                             \
      "__func__ gives the name of the enclosing function inside its body.",    \
      STD_C99, STD_NONE, false)                                                \
\
    /* C99 lexer and preprocessor features (parser handles HEX_FLOAT only) */  \
    Z(LINE_COMMENTS, "Line comments",                                          \
      "Two slashes start a comment that runs to the end of the line.",         \
      STD_C99, STD_NONE, false)                                                \
    Z(HEX_FLOAT, "Hexadecimal floating constants",                             \
      "Hexadecimal floating constants use p or P for a binary exponent.",      \
      STD_C99, STD_NONE, true)                                                 \
    Z(MIXED_STRING_LITS, "Mixed string concatenation",                         \
      "Adjacent narrow and wide string literals can be concatenated.",         \
      STD_C99, STD_NONE, false)                                                \
    Z(UNIVERSAL_CHARS, "Universal character names",                            \
      "Identifiers can contain \\u and \\U universal character names.",        \
      STD_C99, STD_NONE, false)                                                \
    Z(EXTENDED_IDENTIFIERS, "Extended identifier characters",                  \
      "Identifiers can contain extended source characters that are allowed.",  \
      STD_C99, STD_NONE, false)                                                \
    Z(VARIADIC_MACROS, "Variadic macros",                                      \
      "Function-like macros can take a variable number of arguments.",         \
      STD_C99, STD_NONE, false)                                                \
    Z(EMPTY_MACRO_ARGS, "Empty macro arguments",                               \
      "A macro argument can consist of no tokens at all.",                     \
      STD_C99, STD_NONE, false)                                                \
    Z(PRAGMA_OPERATOR, "_Pragma operator",                                     \
      "_Pragma(\"...\") expands to the equivalent #pragma directive.",         \
      STD_C99, STD_NONE, false)                                                \
    Z(PP_INTMAX, "Preprocessor integer width",                                 \
      "#if expressions use the standard greatest-width integer types.",        \
      STD_C99, STD_NONE, false)                                                \
\
    /* C99 implementation limits (requirements on the implementation) */       \
    Z(TRANSLATION_LIMITS, "Translation limits",                                \
      "Raises the minimum limits that every implementation must support.",     \
      STD_C99, STD_NONE, false)                                                \
    Z(FLOAT_LIMITS, "Floating-point characteristics",                          \
      "Defines the floating-point model and the macros that describe it.",     \
      STD_C99, STD_NONE, false)                                                \
\
    /* C99 predefined macros (set by the compiler or preprocessor) */          \
    Z(STDC_VERSION, "__STDC_VERSION__",                                        \
      "__STDC_VERSION__ is defined as 199901L in C99 mode.",                   \
      STD_C99, STD_NONE, false)                                                \
    Z(STDC_HOSTED, "__STDC_HOSTED__",                                          \
      "Tells whether the implementation is hosted or freestanding.",           \
      STD_C99, STD_NONE, false)                                                \
    Z(STDC_IEC559, "__STDC_IEC_559__",                                         \
      "Optionally signals support for IEC 60559 floating-point arithmetic.",   \
      STD_C99, STD_NONE, false)                                                \
    Z(STDC_IEC559_CX, "__STDC_IEC_559_COMPLEX__",                              \
      "Optionally signals IEC 60559-compatible complex arithmetic.",           \
      STD_C99, STD_NONE, false)                                                \
    Z(STDC_ISO10646, "__STDC_ISO_10646__",                                     \
      "Optionally reports which ISO 10646 edition wchar_t values follow.",     \
      STD_C99, STD_NONE, false)                                                \
    Z(STDC_MB_NEQ_WC, "__STDC_MB_MIGHT_NEQ_WC__",                              \
      "Signals that a character's multibyte and wide values might differ.",    \
      STD_C99, STD_NONE, false)                                                \
\
    /* C99 optional annexes (only apply to implementations that opt in) */     \
    Z(IEC_60559_FP, "IEC 60559 floating point (Annex F)",                      \
      "Optional annex that specifies IEC 60559 floating-point behavior.",      \
      STD_C99, STD_NONE, false)                                                \
    Z(IEC_60559_CX, "IEC 60559 complex arithmetic (Annex G)",                  \
      "Optional annex that specifies IEC 60559-compatible complex math.",      \
      STD_C99, STD_NONE, false)                                                \
\
    /* C99 STDC pragmas (affect code generation, not parsing) */               \
    Z(FENV_ACCESS, "FENV_ACCESS pragma",                                       \
      "Tells the compiler that code reads or changes floating-point state.",   \
      STD_C99, STD_NONE, false)                                                \
    Z(FP_CONTRACT, "FP_CONTRACT pragma",                                       \
      "Controls whether the compiler may fuse floating-point operations.",     \
      STD_C99, STD_NONE, false)                                                \
    Z(CX_LIMITED_RANGE, "CX_LIMITED_RANGE pragma",                             \
      "Lets the compiler use faster complex arithmetic with limited range.",   \
      STD_C99, STD_NONE, false)                                                \
\
    /* C99 library: new headers */                                             \
    Z(STDBOOL_H, "<stdbool.h>",                                                \
      "Defines the bool, true and false macros on top of _Bool.",              \
      STD_C99, STD_NONE, false)                                                \
    Z(STDINT_H, "<stdint.h>",                                                  \
      "Provides fixed-width and other portable integer types.",                \
      STD_C99, STD_NONE, false)                                                \
    Z(INTTYPES_H, "<inttypes.h>",                                              \
      "Provides integer format macros and greatest-width conversions.",        \
      STD_C99, STD_NONE, false)                                                \
    Z(COMPLEX_H, "<complex.h>",                                                \
      "Declares the complex types, macros and math functions.",                \
      STD_C99, STD_NONE, false)                                                \
    Z(TGMATH_H, "<tgmath.h>",                                                  \
      "Provides math macros that pick a function from the argument type.",     \
      STD_C99, STD_NONE, false)                                                \
    Z(FENV_H, "<fenv.h>",                                                      \
      "Declares the floating-point environment and exception functions.",      \
      STD_C99, STD_NONE, false)                                                \
\
    /* C99 library: <stdlib.h>, <stdarg.h> and <inttypes.h> additions */       \
    Z(ATOLL, "atoll",                                                          \
      "Converts a string to a long long.",                                     \
      STD_C99, STD_NONE, false)                                                \
    Z(STRTO_LONG_LONG, "strtoll and strtoull",                                 \
      "Converts strings to long long and unsigned long long.",                 \
      STD_C99, STD_NONE, false)                                                \
    Z(STRTO_FLOAT, "strtof and strtold",                                       \
      "Converts strings to float and long double.",                            \
      STD_C99, STD_NONE, false)                                                \
    Z(LLABS, "llabs",                                                          \
      "Returns the absolute value of a long long.",                            \
      STD_C99, STD_NONE, false)                                                \
    Z(LLDIV, "lldiv",                                                          \
      "Divides two long long values, giving quotient and remainder.",          \
      STD_C99, STD_NONE, false)                                                \
    Z(EXIT, "_Exit",                                                           \
      "Ends the program immediately, without normal cleanup.",                 \
      STD_C99, STD_NONE, false)                                                \
    Z(VA_COPY, "va_copy",                                                      \
      "Copies the current state of a va_list.",                                \
      STD_C99, STD_NONE, false)                                                \
    Z(IMAX_ARITH, "imaxabs and imaxdiv",                                       \
      "Absolute value and division for the greatest-width integer type.",      \
      STD_C99, STD_NONE, false)                                                \
    Z(IMAX_CONVERSION, "imax string conversions",                              \
      "Converts strings to the greatest-width integer types.",                 \
      STD_C99, STD_NONE, false)                                                \
\
    /* C99 library: formatted I/O */                                           \
    Z(SNPRINTF, "snprintf and vsnprintf",                                      \
      "Formatted output that never writes past a given buffer size.",          \
      STD_C99, STD_NONE, false)                                                \
    Z(VSCANF, "vscanf family",                                                 \
      "Adds va_list versions of the formatted input functions.",               \
      STD_C99, STD_NONE, false)                                                \
    Z(IO_LENGTH_MODS, "New I/O length modifiers",                              \
      "Adds the hh, ll, j, z and t modifiers to formatted I/O.",               \
      STD_C99, STD_NONE, false)                                                \
    Z(HEX_IO, "Hexadecimal float I/O",                                         \
      "Adds the %a and %A conversions for hexadecimal floating point.",        \
      STD_C99, STD_NONE, false)                                                \
    Z(PRINTF_LF, "printf %lf",                                                 \
      "printf accepts an l before a floating conversion and ignores it.",      \
      STD_C99, STD_NONE, false)                                                \
\
    /* C99 library: characters, wide characters and time */                    \
    Z(ISBLANK, "isblank",                                                      \
      "Tests whether a character is a space or a horizontal tab.",             \
      STD_C99, STD_NONE, false)                                                \
    Z(ISWBLANK, "iswblank",                                                    \
      "Tests whether a wide character is a blank character.",                  \
      STD_C99, STD_NONE, false)                                                \
    Z(WIDE_STRTO_FLOAT, "wcstof and wcstold",                                  \
      "Converts wide strings to float and long double.",                       \
      STD_C99, STD_NONE, false)                                                \
    Z(WIDE_SCAN, "Wide vscanf family",                                         \
      "Adds va_list versions of the wide-character input functions.",          \
      STD_C99, STD_NONE, false)                                                \
    Z(STRFTIME, "strftime E and O modifiers",                                  \
      "Standardizes the E and O modifiers in time format strings.",            \
      STD_C99, STD_NONE, false)                                                \
\
    /* C99 library: <math.h> additions */                                      \
    Z(MATH_CLASSIFY, "Floating-point classification",                          \
      "Adds macros that classify floating-point values, like isnan.",          \
      STD_C99, STD_NONE, false)                                                \
    Z(MATH_COMPARE, "Floating-point comparison",                               \
      "Adds comparison macros that do not raise exceptions on NaN.",           \
      STD_C99, STD_NONE, false)                                                \
    Z(MATH_FUNCTIONS, "Additional math functions",                             \
      "Adds rounding, remainder, error and other new math functions.",         \
      STD_C99, STD_NONE, false)                                                \
    Z(MATH_FMA, "Fused multiply-add",                                          \
      "Adds the fma functions, which multiply and add with one rounding.",     \
      STD_C99, STD_NONE, false)                                                \
    Z(MATH_FLOAT_VARIANTS, "float and long double math",                       \
      "Adds float and long double versions of the math functions.",            \
      STD_C99, STD_NONE, false)                                                \
    Z(MATH_ERRHANDLING, "Math error handling",                                 \
      "Defines math_errhandling and how math functions report errors.",        \
      STD_C99, STD_NONE, false)                                                \
\
    /* Removed features (C99 removed the implicit ones, C23 the K&R ones) */   \
    Z(IMPLICIT_INT, "Implicit int",                                            \
      "A declaration can leave out the type and default to int.",              \
      STD_C89, STD_C99, true)                                                  \
    Z(IMPLICIT_FUNC, "Implicit function declarations",                         \
      "Calling an undeclared function declares it implicitly.",                \
      STD_C89, STD_C99, false)                                                 \
    Z(KR_DEFINITION, "K&R function definitions",                               \
      "Old-style definitions list parameter types after the declarator.",      \
      STD_C89, STD_C23, true)                                                  \
    Z(UNPROTOTYPED, "Unprototyped functions",                                  \
      "An empty parameter list means the parameter types are unspecified.",    \
      STD_C89, STD_C23, true)                                                  \
\
    /* MC27 extensions (parser syntax, DIGIT_SEP also touches the lexer) */    \
    Z(BINARY_LITERAL, "Binary literals",                                       \
      "Integer constants can use the 0b or 0B prefix for binary digits.",      \
      STD_MC27, STD_NONE, true)                                                \
    Z(DIGIT_SEP, "Digit separators",                                           \
      "Numeric constants can use separators to group digits.",                 \
      STD_MC27, STD_NONE, true)                                                \
    Z(EMPTY_INIT, "Empty initializers",                                        \
      "An initializer list can be empty: {}.",                                 \
      STD_MC27, STD_NONE, true)                                                \
    Z(PARAM_DEFAULT, "Default parameter values",                               \
      "Function parameters can have default initializers.",                    \
      STD_MC27, STD_NONE, true)                                                \
    Z(SHARED_PARAM_TYPE, "Shared parameter types",                             \
      "A parameter can reuse the type specifier of the one before it.",        \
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
    STD_STATUS_DEPR,         /* feature deprecated, will be removed next std */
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

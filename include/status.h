#ifndef MCC_STATUS_H
#define MCC_STATUS_H

/* Only status of 0 refers OK. Negative integer is returned in case of
   errors. */
#define STATUS_ISOK(expr)    ((expr) == 0)

typedef enum status {
    /* All OK. */
    STATUS_OK = 0,

    /* Not enough memory. */
    STATUS_NOMEM = -1,

    /* No argument provided. */
    STATUS_NOARG = -2,

    /* Invalid argument. */
    STATUS_INVARG = -3,

    /* No data. */
    STATUS_NODATA = -4,

    /* Had parsing error. */
    STATUS_PARSERR = -5,

    /* No scope exists. */
    STATUS_NOSCOPE = -6,

    /* Invalid language standard string in std_parse(). */
    STATUS_INVSTD = -7
} status_t;

#endif  /* MCC_STATUS_H */

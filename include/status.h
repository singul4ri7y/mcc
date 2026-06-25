#ifndef MCC_STATUS_H
#define MCC_STATUS_H

/* Only status of 0 refers OK. Generally, negative integer is returned in case
   of errors. */
#define MCC_ISOK(expr)    ((expr) >= 0)

/* Positive status. */
#define MCC_OK             0

/* Not enough memory. */
#define MCC_NOMEM          1

/* No argument provided. */
#define MCC_NOARG          2

/* No data. */
#define MCC_NODATA         3

#endif  // MCC_STATUS_H

#include <stddef.h>
#include <string.h>
#include "std.h"
#include "status.h"


/* Feature information (and/or conformation) table. */
static const std_feature_info_t features[STD_FEATURE_COUNT_] = {
#define FEATURE_INFO_(id, name, desc, since, until, impl)    \
    [STD_FEATURE_##id] = { name, desc, since, until, impl },

    STD_FEATURE_LIST(FEATURE_INFO_)
#undef FEATURE_INFO_
};


/* Parse language string and set the language standard. */
status_t std_parse(std_t *restrict std, const char *const name) {
    static const struct { const char *const name; std_t std; } tab[] = {
        { "c99",  STD_C99 },
        { "mc27", STD_MC27 }
    };

    status_t res = STATUS_OK;

    size_t length = sizeof(tab) / sizeof(tab[0]);
    for(size_t i = 0; i < length; i++) {
        if(strcmp(name, tab[i].name) == 0) {
            *std = tab[i].std;
            goto end;
        }
    }

    res = STATUS_INVSTD;

end:
    return res;
}

/* Human readable standard name, e.g. MC27 (Material C). */
const char *std_name(std_t std) {
    const char *res = "unknown/invalid";

    switch(std) {
    case STD_C89:  res = "ANSI C (C89)"; goto end;
    case STD_C99:  res = "ISO C99"; goto end;
    case STD_C11:  res = "ISO C11"; goto end;
    case STD_C17:  res = "ISO C17"; goto end;
    case STD_C23:  res = "ISO C23"; goto end;
    case STD_MC27: res = "Material C (MC27)"; goto end;
    default: break;
    }

end:
    return res;
}

/* Query feature information. */
const std_feature_info_t *std_get_feature_info(std_feature_t feature) {
    const std_feature_info_t *res = NULL;
    if(feature < 0 || feature >= STD_FEATURE_COUNT_)
        goto end;

    res = &features[feature];

end:
    return res;
}

/* Query about feature status. */
std_feature_status_t std_get_feature_status(std_t std, std_feature_t feature) {
    std_feature_status_t res = STD_STATUS_INVALID;
    if(
        std <= 0 || std > STD_MC27 || feature < 0 ||
        feature > STD_FEATURE_COUNT_
    ) goto end;

    const std_feature_info_t *const info = std_get_feature_info(feature);
    if(std < info->since) {
        res = STD_STATUS_LATER;
        goto end;
    }

    if(info->until != STD_NONE) {
        if(info->until == std) {
            res = STD_STATUS_DEPR;
            goto end;
        }
        else if(info->until < std) {
            res = STD_STATUS_REMOVED;
            goto end;
        }
    }

    if(!info->implemented) {
        res = STD_STATUS_UNIMPL;
        goto end;
    }

    res = STD_STATUS_AVAILABLE;

end:
    return res;
}

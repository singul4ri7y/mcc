#include <stddef.h>
#include <string.h>
#include "std.h"
#include "mcc.h"


/* Feature information (and/or conformation) table. */
static const std_feature_info_t features[STD_FEATURE_COUNT_] = {
#define FEATURE_INFO_(id, name, desc, since, until, impl)    \
    [STD_FEATURE_##id] = { name, desc, since, until, impl },

    STD_FEATURE_LIST(FEATURE_INFO_)
#undef FEATURE_INFO_
};


/* Diagnostics helper (wrapper) function. */
static inline void std_diag_add(
    buffer_t *restrict report,
    arena_t *restrict arena,
    diag_kind_t kind, span_id_t span,
    const char *s_fmt, const char *l_fmt, ...
) {
    va_list va;
    va_start(va, l_fmt);

    (void) diag_add(report, arena, kind, span, DIAG_CODE_STD_FEATURE, s_fmt,
        l_fmt, va);
    va_end(va);
}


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

/* Require feature error helper function. Returns true if the feature is
   available. */
bool std_require_feature(
    std_t std, std_feature_t feature, span_id_t span,
    buffer_t *restrict report, arena_t *restrict arena
) {
    bool res = false;
    if(std <= 0 || std > STD_MC27 || feature >= STD_FEATURE_COUNT_)
        fatal_error("invalid arguments");

    const char *const std_name_str = std_name(std);
    const std_feature_info_t *const info = std_get_feature_info(feature);
    switch(std_get_feature_status(std, feature)) {
    case STD_STATUS_AVAILABLE:
        res = true;
        goto end;

    case STD_STATUS_LATER:
        std_diag_add(report, arena, DIAG_ERR, span,
            "%s is not part of %s (introduced in %s)",
            "try switching to %s standard",
            info->name, std_name_str, std_name(info->since));
        break;

    case STD_STATUS_REMOVED:
        std_diag_add(report, arena, DIAG_ERR, span,
            "feature %s is not allowed in %s (removed in %s)",
            "generally because the feature is no longer needed or there is a "
            "better alternative in current standard",
            info->name, std_name_str, std_name(info->until));
        break;

    case STD_STATUS_UNIMPL:
        std_diag_add(report, arena, DIAG_ERR, span,
            "%s is valid but not implemented in mcc",
            "coming soon will come soon", info->name);
        break;

    case STD_STATUS_DEPR:
        std_diag_add(report, arena, DIAG_WARN, span,
            "%s is deprecated from current standard and is removed in "
            "the future",
            "generally because better alternative(s) exists", info->name);
        break;

    default:
        fatal_error("invalid std feature type");
    }

end:
    return res;
}

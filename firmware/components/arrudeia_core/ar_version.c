#include "ar_version.h"

#include <stddef.h>

#define PARTS 3
#define PART_MAX 99999

static bool parse(const char *text, int parts[PARTS])
{
    if (text == NULL) return false;
    for (int i = 0; i < PARTS; i++) {
        if (*text < '0' || *text > '9') return false;
        parts[i] = 0;
        while (*text >= '0' && *text <= '9') {
            parts[i] = parts[i] * 10 + (*text++ - '0');
            if (parts[i] > PART_MAX) return false;
        }
        if (*text != (i < PARTS - 1 ? '.' : '\0')) return false;
        if (i < PARTS - 1) text++;
    }
    return true;
}

bool ar_version_newer(const char *candidate, const char *current)
{
    int ours[PARTS];
    int theirs[PARTS];

    if (!parse(candidate, theirs) || !parse(current, ours)) return false;
    for (int i = 0; i < PARTS; i++) {
        if (theirs[i] != ours[i]) return theirs[i] > ours[i];
    }
    return false;
}

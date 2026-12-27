// A failed CHECK prints where and what, and the test exits 1 at the end.
#pragma once
#include <stdio.h>
inline int checksFailed = 0, checksRun = 0;
#define CHECK(cond)                                                    \
    do                                                                 \
    {                                                                  \
        checksRun++;                                                   \
        if (!(cond))                                                   \
        {                                                              \
            checksFailed++;                                            \
            printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);     \
        }                                                              \
    } while (0)
inline int checkReport(const char *name)
{
    printf("%s: %d checks, %d failed\n", name, checksRun, checksFailed);
    return checksFailed ? 1 : 0;
}

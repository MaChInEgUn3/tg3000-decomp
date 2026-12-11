// SPDX-License-Identifier: GPL-3.0-or-later
#ifndef BENCH_ROUTINES_H
#define BENCH_ROUTINES_H

#include "difftest.h"

extern const Routine routines[];
extern const int routineCount;
extern const Routine negativeRoutines[];
extern const int negativeRoutineCount;
// glue-1: composed routines (a screen whole, its parts' rows inside it), run apart from the
// main table (bench --difftest-composed): each encloses waiting rows
extern const Routine composedRoutines[];
extern const int composedRoutineCount;

// jp-3: rows of code only one release has (its own addresses), added when it is loaded
extern const Routine releaseRoutines[];
extern const int releaseRoutineCount;

typedef struct { const char* name; uint8_t release; uint32_t entry, end, m8At[2], endAt, endAt2; } ReleaseExtent;  // (m8At, endAt,
// endAt2: the release's own, if given)
extern const ReleaseExtent releaseExtents[];
extern const int releaseExtentCount;

#endif

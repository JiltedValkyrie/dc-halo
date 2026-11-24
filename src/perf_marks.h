#ifndef DCE_PERF_MARKS_H
#define DCE_PERF_MARKS_H
/* PERF_MARKS (Makefile, tracker F-PERF-MARKS): 1, the default, runs the statistic timing marks of level.c as always; 0 (make PERF_MARKS=0) makes them plain statements for an
 * A/B run of the same route on the console. level.c takes the value; a SERIAL_VERBOSE image keeps the marks either way. */
#ifndef PERF_MARKS
#define PERF_MARKS 1
#endif
#endif

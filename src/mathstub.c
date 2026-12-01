/* Only Musashi's 68040 FPU emulation calls these. umac runs a 68000
 * without an FPU, and fpdoom's libc has no libm. */
#include <stdio.h>

static double no_fpu(const char *name) {
	fprintf(stderr, "!!! %s() called, no FPU on a Mac Plus\n", name);
	return 0;
}

double sin(double x) { (void)x; return no_fpu("sin"); }
double cos(double x) { (void)x; return no_fpu("cos"); }
double log10(double x) { (void)x; return no_fpu("log10"); }
double log2(double x) { (void)x; return no_fpu("log2"); }

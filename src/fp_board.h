/* Build configuration for the umac and Musashi sources (force-included). */
#ifndef FP_BOARD_H
#define FP_BOARD_H

#include <stddef.h>
#include <stdint.h>

#ifndef LITTLE_ENDIAN
#define LITTLE_ENDIAN 1234
#define BIG_ENDIAN 4321
#endif
#ifndef BYTE_ORDER
#define BYTE_ORDER LITTLE_ENDIAN
#endif

/* for Musashi's 68040 FPU code, see mathstub.c */
double sin(double x);
double cos(double x);
double log10(double x);
double log2(double x);

#endif /* FP_BOARD_H */

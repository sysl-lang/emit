/* The fixed-width types of the Bitty8 C ABI (docs/abi.md), as stdint.h and stddef.h would give them,
   with a 16-bit int or a 32-bit one (-mint32). */
#ifndef B8TYPES_H
#define B8TYPES_H

typedef signed char int8_t;
typedef unsigned char uint8_t;
#if __SIZEOF_INT__ == 2
typedef int int16_t;
typedef unsigned int uint16_t;
typedef unsigned int size_t;
typedef int ptrdiff_t;
#else
typedef short int16_t;
typedef unsigned short uint16_t;
typedef unsigned short size_t;
typedef short ptrdiff_t;
#endif
typedef long int32_t;
typedef unsigned long uint32_t;
typedef _Bool bool;

#define NULL ((void *)0)
#define true 1
#define false 0
#define INT16_MAX 32767
#define INT16_MIN (-INT16_MAX - 1)
#define UINT16_MAX 0xFFFFu

#endif

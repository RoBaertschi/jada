#ifndef JADA_LIB
#define JADA_LIB

#include <stdint.h>

typedef uint8_t  Jada_U8;
typedef uint16_t Jada_U16;
typedef uint32_t Jada_U32;
typedef uint64_t Jada_U64;

typedef int8_t  Jada_I8;
typedef int16_t Jada_I16;
typedef int32_t Jada_I32;
typedef int64_t Jada_I64;

typedef uintptr_t Jada_Uintptr;
typedef intptr_t  Jada_Intptr;

typedef Jada_Uintptr Jada_Uint;
typedef Jada_Intptr  Jada_Iint;

typedef float  Jada_F32;
typedef double Jada_F64;

void jada_hello(void);

#endif

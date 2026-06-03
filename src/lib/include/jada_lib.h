#ifndef JADA_LIB
#define JADA_LIB

#include <stdint.h>

typedef uint8_t  Jada_U8;
typedef uint16_t Jada_U16;
typedef uint32_t Jada_U32;
typedef uint64_t Jada_U64;

typedef Jada_U8  Jada_B8;
typedef Jada_U16 Jada_B16;
typedef Jada_U32 Jada_B32;
typedef Jada_U64 Jada_B64;

typedef int8_t  Jada_I8;
typedef int16_t Jada_I16;
typedef int32_t Jada_I32;
typedef int64_t Jada_I64;

typedef uintptr_t Jada_Uintptr;
typedef intptr_t  Jada_Intptr;

typedef Jada_Uintptr Jada_Uint;
typedef Jada_Intptr  Jada_Int;

typedef float  Jada_F32;
typedef double Jada_F64;

typedef struct Jada_String {
    Jada_U8 const *data;
    Jada_Int      size;
} Jada_String;

void jada_hello(void);

#endif

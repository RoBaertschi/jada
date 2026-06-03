#include "jada_lib.h"

#include <assert.h>
#include <stdbool.h>
#include <stddef.h>
#include <string.h>

typedef Jada_U8  U8;
typedef Jada_U16 U16;
typedef Jada_U32 U32;
typedef Jada_U64 U64;

typedef Jada_I8  I8;
typedef Jada_I16 I16;
typedef Jada_I32 I32;
typedef Jada_I64 I64;

typedef Jada_Uintptr Uintptr;
typedef Jada_Intptr  Intptr;

typedef Uintptr Uint;
typedef Intptr  Int;

typedef Jada_F32 F32;
typedef Jada_F64 F64;

typedef Jada_String String;

typedef Jada_B8  B8;
typedef Jada_B16 B16;
typedef Jada_B32 B32;
typedef Jada_B64 B64;

#define cast(T) (T)

#define internal        static
#define global          static
#define function_static static

#if defined(__linux) || defined(linux) || defined(__linux__)
#   ifndef JADA_LINUX
#       define JADA_LINUX 1
#   endif
#else
#   error "Unsupported operating system."
#endif

#if defined(__clang__)
#   define JADA_COMPILER_CLANG 1
#elif defined(__GNUC__)
#   define JADA_COMPILER_GCC 1
#else
#   error "Unsupported compiler."
#endif

#if defined(JADA_COMPILER_CLANG) || defined(JADA_COMPILER_GCC)
#   define JADA_ALIGNOF(a) __alignof__(a)
#else
#   error "Unsupported alignof for current compiler."
#endif

#if defined(JADA_COMPILER_CLANG) || defined(JADA_COMPILER_GCC)
#   ifndef JADA_THREAD_LOCAL
#       define JADA_THREAD_LOCAL __thread
#   endif
#else
#   error "Unsupported thread local for current compiler."
#endif

#if defined(JADA_COMPILER_CLANG) || defined(JADA_COMPILER_GCC)
#   ifndef JADA_CLZ
#       define JADA_CLZ(value) (Int)__builtin_clzll(value)
#   endif
#else
#   error "Unsupported count leading zeros for current compiler."
#endif

#if defined(JADA_COMPILER_CLANG) || defined(JADA_COMPILER_GCC)
#   if defined(__i386__)
#       define JADA_32BIT 1
#   elif defined(__x86_64__)
#       define JADA_64BIT 1
#   else
#       error "Unsupported architecture."
#   endif
#else
#   error "Unsupported architecture detection for current compiler."
#endif

#ifdef JADA_LINUX
#   ifndef JADA_POSIX
#       define JADA_POSIX 1
#   endif
#endif

#define align_up_pow2(n, p) (((Int)(n) + ((Int)(p) - 1)) & (~((Int)(p) - 1)))
#define unused(a) (void)(a)
#define min(a, b) ((a) > (b) ? (b) : (a))
#define max(a, b) ((a) <= (b) ? (b) : (a))
#define array_size(array) (Int)(sizeof(array) / sizeof(*(array)))
#define kib(n) ((Int)(n) << 10)
#define mib(n) ((Int)(n) << 20)
#define gib(n) ((Int)(n) << 30)
#define tib(n) ((Int)(n) << 40)
#define defer_loop(start, end) for (bool _defer_loop_ = ((start), true); _defer_loop_; (_defer_loop_ = false), (end))

#ifdef JADA_POSIX
#   include <pthread.h>

typedef struct Mutex {
    pthread_mutex_t     mutex;
    pthread_mutexattr_t attr;
} Mutex;
#else
#   error "Unsupported platform for mutex support."
#endif

void mutex_init(Mutex *mutex);
void mutex_destroy(Mutex *mutex);
void mutex_lock(Mutex *mutex);
bool mutex_try_lock(Mutex *mutex);
void mutex_unlock(Mutex *mutex);

#define mutex_guard(mutex) defer_loop(mutex_lock(mutex), mutex_unlock(mutex))

#ifdef __has_feature
#   if __has_feature(address_sanitizer) || defined(__SANITIZE_ADDRESS__)
#       define JADA_HAVE_ASAN 1
#   else
#       define JADA_HAVE_ASAN 0
#   endif
#elif defined(__SANITIZE_ADDRESS__)
#   define JADA_HAVE_ASAN 1
#else
#   define JADA_HAVE_ASAN 0
#endif

#if JADA_HAVE_ASAN
void __asan_poison_memory_region(void const volatile *addr, size_t size);
void __asan_unpoison_memory_region(void const volatile *addr, size_t size);
#   define JADA_ASAN_POISON(addr, size) __asan_poison_memory_region((addr), (size_t)(size))
#   define JADA_ASAN_UNPOISON(addr, size) __asan_unpoison_memory_region((addr), (size_t)(size))
#else
#   define JADA_ASAN_POISON(addr, size) unused(addr), unused(size)
#   define JADA_ASAN_UNPOISON(addr, size) unused(addr), unused(size)
#endif

Int vm_page_size(void);
void *vm_reserve(Int size);
bool vm_commit(void *ptr, Int size);
void vm_release(void *ptr, Int size);

typedef enum Arena_Kind {
    ARENA_KIND_GROWING,
    ARENA_KIND_STATIC,
} Arena_Kind;

typedef struct Memory_Block {
    struct Memory_Block *prev;
    void                *data;
    Int                  committed;
    Int                  reserved;
    Int                  pos;
    Int                  start_pos;
} Memory_Block;

typedef struct Arena {
    Arena_Kind   kind;
    Memory_Block *first;
    Memory_Block *current;
    Int           default_committed;
    Int           default_reserved;
    /* Mutex mutex; */
} Arena;

typedef struct Arena_Temp {
    Arena        *arena;
    Memory_Block *block;
    Int           saved_pos;
} Arena_Temp;

Arena *arena_new(Int committed, Int reserved);
Arena *arena_static_new(Int committed, Int reserved);
void arena_free(Arena *arena);
void *arena_push(Arena *arena, Int size, Int alignment);
void arena_static_pos_set(Arena *arena, Int pos);
void arena_clear(Arena *arena);
Arena_Temp arena_temp_begin(Arena *arena);
void arena_temp_end(Arena_Temp temp);

#define arena_push_struct(arena, type) arena_push((arena), sizeof(type), JADA_ALIGNOF(type))
#define arena_push_array(arena, type, count) arena_push((arena), sizeof(type) * (count), JADA_ALIGNOF(type))

extern JADA_THREAD_LOCAL Arena *scratch_arenas[2];
Arena_Temp arena_scratch_get(Arena **conflicts, Int conflicts_count);
void arena_scratch_end(Arena_Temp temp);

typedef struct Bytes {
    U8  *data;
    Int  size;
} Bytes;

#define JADA_DEFINE_SLICE_TYPE(name, type) \
typedef struct name {                      \
    type *data;                            \
    Int   size;                            \
} name;

#define JADA_DEFINE_SLICE_FUNCTIONS_PROTOTYPES(name, type, function_prefix)             \
name function_prefix##_new(Arena *arena, Int count);                                    \
name function_prefix##_clone(Arena *arena, name slice);                                 \
name function_prefix##_concat(Arena *arena, name *slices, Int slice_count);             \
type function_prefix##_get(name slice, Int idx);                                        \
void function_prefix##_set(name slice, Int idx, type item);                             \
name function_prefix##_slice(name slice, Int from, Int to);

#define JADA_DEFINE_SLICE_FUNCTIONS(name, type, function_prefix)                                 \
name function_prefix##_new(Arena *arena, Int count) {                                           \
    type *data = arena_push_array(arena, type, count);                                           \
    return (name) {                                                                              \
        .data = data,                                                                            \
        .size = data == NULL ? 0 : count,                                                        \
    };                                                                                           \
}                                                                                                \
name function_prefix##_clone(Arena *arena, name slice) {                                        \
    name new_slice = function_prefix##_new(arena, slice.size);                                   \
    memcpy(new_slice.data, slice.data, sizeof(type) * (size_t)slice.size);                       \
    return new_slice;                                                                            \
}                                                                                                \
name function_prefix##_concat(Arena *arena, name *slices, Int slice_count) {                     \
    name new_slice = { 0 };                                                                      \
    for (Int i = 0; i < slice_count; i++) {                                                      \
         type *data = arena_push_array(arena, type, slices[i].size);                             \
         if (new_slice.data == NULL) {                                                          \
            new_slice.data = data;                                                               \
            new_slice.size = slices[i].size;                                                     \
            memcpy(new_slice.data, slices[i].data, (size_t)slices[i].size * sizeof(type));       \
         } else {                                                                                \
            memcpy(new_slice.data + new_slice.size, slices[i].data, (size_t)slices[i].size * sizeof(type));\
            new_slice.size += slices[i].size;                                                    \
         }                                                                                       \
    }                                                                                            \
    return new_slice;                                                                            \
}                                                                                                \
type function_prefix##_get(name slice, Int idx) {                                               \
    assert(0 <= idx && idx < slice.size);                                                        \
    return slice.data[idx];                                                                      \
}                                                                                                \
void function_prefix##_set(name slice, Int idx, type item) {                                     \
    assert(0 <= idx && idx < slice.size);                                                        \
    slice.data[idx] = item;                                                                      \
}                                                                                                \
name function_prefix##_slice(name slice, Int from, Int to) {                                     \
    assert(0 <= from && from <= to && to <= slice.size);                                         \
    name out = { 0 };                                                                            \
    out.size = to - from;                                                                        \
    if (out.size > 0) {                                                                          \
        out.data = slice.data + from;                                                            \
    }                                                                                            \
    return out;                                                                                  \
}

JADA_DEFINE_SLICE_FUNCTIONS_PROTOTYPES(Bytes, U8, bytes)

#define str(s) (String) { .data = (U8 const *)(s), .size = sizeof(s) - 1 }

bool string_eq(String a, String b);
char *string_to_cstring(Arena *arena, String string);
String string_from_cstring(char const *cstring);

#ifdef JADA_32BIT
#   define JADA_XAR_PLATFORM_BITS_LOG2 5
#elif defined(JADA_64BIT)
#   define JADA_XAR_PLATFORM_BITS_LOG2 6
#endif

typedef struct Xar_Meta_Result {
    Int chunk_idx;
    Int elem_idx;
    Int chunk_cap;
} Xar_Meta_Result;

Xar_Meta_Result xar_meta_get(Int shift, Int index);

#define JADA_DEFINE_XAR_TYPE(name, type, XAR_SHIFT, XAR_SHIFT_LOG2)          \
typedef struct name {                                                        \
    Int   size;                                                              \
    type *chunks[(1 << (JADA_XAR_PLATFORM_BITS_LOG2 - XAR_SHIFT_LOG2)) + 1]; \
} name;                                                                      \
typedef struct name##_Iterator {                                             \
    name *xar;                                                               \
    Int   idx;                                                               \
} name##_Iterator;                                                           \
typedef struct name##_Iterator_Result {                                      \
    bool ok;                                                                 \
    type value;                                                              \
} name##_Iterator_Result;

#define JADA_DEFINE_XAR_FUNCTIONS_PROTOTYPES(name, type, function_prefix)             \
type function_prefix##_get(name *xar, Int idx);                                       \
type *function_prefix##_get_ptr(name *xar, Int idx);                                  \
void function_prefix##_set(name *xar, Int idx, type value);                           \
type function_prefix##_pop(name *xar);                                                \
void function_prefix##_push(Arena *arena, name *xar, type value);                     \
name##_Iterator_Result function_prefix##_iterator_next(name##_Iterator *iter);        \
type *function_prefix##_iterator_next_ptr(name##_Iterator *iter);

#define JADA_DEFINE_XAR_FUNCTIONS(name, type, function_prefix, XAR_SHIFT)             \
type function_prefix##_get(name *xar, Int idx) {                                      \
    assert(0 <= idx && idx < xar->size);                                              \
    Xar_Meta_Result result = xar_meta_get(XAR_SHIFT, idx);                            \
    return xar->chunks[result.chunk_idx][result.elem_idx];                            \
}                                                                                     \
type *function_prefix##_get_ptr(name *xar, Int idx) {                                 \
    assert(0 <= idx && idx < xar->size);                                              \
    Xar_Meta_Result result = xar_meta_get(XAR_SHIFT, idx);                            \
    return &xar->chunks[result.chunk_idx][result.elem_idx];                           \
}                                                                                     \
void function_prefix##_set(name *xar, Int idx, type value) {                          \
    assert(0 <= idx && idx < xar->size);                                              \
    Xar_Meta_Result result = xar_meta_get(XAR_SHIFT, idx);                            \
    xar->chunks[result.chunk_idx][result.elem_idx] = value;                           \
}                                                                                     \
type function_prefix##_pop(name *xar) {                                               \
    assert(xar->size > 0);                                                            \
    Int index = xar->size - 1;                                                        \
    Xar_Meta_Result result = xar_meta_get(XAR_SHIFT, index);                          \
    xar->size -= 1;                                                                   \
    return xar->chunks[result.chunk_idx][result.elem_idx];                            \
}                                                                                     \
void function_prefix##_push(Arena *arena, name *xar, type value) {                    \
    Xar_Meta_Result result = xar_meta_get(XAR_SHIFT, xar->size);                      \
    if (xar->chunks[result.chunk_idx] == NULL) {                                      \
        xar->chunks[result.chunk_idx] = arena_push_array(arena, type, result.chunk_cap);\
    }                                                                                 \
    xar->chunks[result.chunk_idx][result.elem_idx] = value;                           \
    xar->size += 1;                                                                   \
}                                                                                     \
name##_Iterator_Result function_prefix##_iterator_next(name##_Iterator *iter) {       \
    if (iter->idx >= iter->xar->size) {                                               \
        return (name##_Iterator_Result) { .ok = false };                              \
    }                                                                                 \
    name##_Iterator_Result result = {                                                 \
        .ok = true,                                                                   \
        .value = function_prefix##_get(iter->xar, iter->idx),                         \
    };                                                                                \
    iter->idx += 1;                                                                   \
    return result;                                                                    \
}                                                                                     \
type *function_prefix##_iterator_next_ptr(name##_Iterator *iter) {                    \
    if (iter->idx >= iter->xar->size) {                                               \
        return NULL;                                                                  \
    }                                                                                 \
    type *value = function_prefix##_get_ptr(iter->xar, iter->idx);                    \
    iter->idx += 1;                                                                   \
    return value;                                                                     \
}

typedef struct File_Data {
    Bytes data;
    bool  ok;
} File_Data;

File_Data fs_read_entire_file(Arena *arena, String path);

#include "jada_internal.h"

#include <stdio.h>

#ifdef JADA_POSIX
#   include <fcntl.h>
#   include <limits.h>
#   include <sys/mman.h>
#   include <unistd.h>
#endif

void mutex_init(Mutex *mutex) {
#ifdef JADA_POSIX
    unused(pthread_mutexattr_init(&mutex->attr));
    unused(pthread_mutexattr_settype(&mutex->attr, PTHREAD_MUTEX_NORMAL));
    unused(pthread_mutex_init(&mutex->mutex, &mutex->attr));
#else
    assert(false && "Unsupported platform");
#endif
}

void mutex_destroy(Mutex *mutex) {
#ifdef JADA_POSIX
    unused(pthread_mutex_destroy(&mutex->mutex));
    unused(pthread_mutexattr_destroy(&mutex->attr));
#else
    assert(false && "Unsupported platform");
#endif
}

void mutex_lock(Mutex *mutex) {
#ifdef JADA_POSIX
    unused(pthread_mutex_lock(&mutex->mutex));
#else
    assert(false && "Unsupported platform");
#endif
}

bool mutex_try_lock(Mutex *mutex) {
#ifdef JADA_POSIX
    int result = pthread_mutex_trylock(&mutex->mutex);
    return result == 0;
#else
    assert(false && "Unsupported platform");
    return false;
#endif
}

void mutex_unlock(Mutex *mutex) {
#ifdef JADA_POSIX
    unused(pthread_mutex_unlock(&mutex->mutex));
#else
    assert(false && "Unsupported platform");
#endif
}

Int vm_page_size(void) {
#ifdef JADA_POSIX
    function_static Int cached_page_size = -1;
    if (cached_page_size < 0) {
        cached_page_size = (Int)sysconf(_SC_PAGESIZE);
        assert(cached_page_size > 0);
    }
    return cached_page_size;
#else
    assert(false && "Unsupported platform");
    return 0;
#endif
}

void *vm_reserve(Int size) {
#ifdef JADA_POSIX
#ifdef MAP_ANONYMOUS
#   define JADA_ANONYMOUS MAP_ANONYMOUS
#elif defined(MAP_ANON)
#   define JADA_ANONYMOUS MAP_ANON
#else
#   error "Platform does not support anonymous mapping."
#endif

    assert(size > 0);
    void *address = mmap(NULL, (size_t)size, PROT_NONE, MAP_PRIVATE | JADA_ANONYMOUS, -1, 0);
    if (address == MAP_FAILED) {
        address = NULL;
    }
    return address;
#else
    assert(false && "Unsupported platform");
    unused(size);
    return NULL;
#endif
}

bool vm_commit(void *ptr, Int size) {
#ifdef JADA_POSIX
    assert(size > 0);
    int result = mprotect(ptr, (size_t)size, PROT_READ | PROT_WRITE);
    return result == 0;
#else
    assert(false && "Unsupported platform");
    unused(ptr);
    unused(size);
    return false;
#endif
}

void vm_release(void *ptr, Int size) {
#ifdef JADA_POSIX
    if (ptr != NULL && size > 0) {
        unused(munmap(ptr, (size_t)size));
    }
#else
    assert(false && "Unsupported platform");
    unused(ptr);
    unused(size);
#endif
}

internal Int memory_block_needed_size(Int start_pos, Int size, Int alignment) {
    Int aligned_pos = align_up_pow2(start_pos, alignment);
    return aligned_pos + size;
}

internal Memory_Block *memory_block_new(Int committed, Int reserved, Int needed, Int start_pos) {
    Int page_size = vm_page_size();
    committed = align_up_pow2(max(committed + start_pos, needed), page_size);
    reserved = align_up_pow2(max(reserved, committed), page_size);

    void *data = vm_reserve(reserved);
    if (data == NULL) {
        return NULL;
    }

    if (!vm_commit(data, committed)) {
        vm_release(data, reserved);
        return NULL;
    }

    JADA_ASAN_POISON(data, reserved);
    JADA_ASAN_UNPOISON(data, start_pos);

    Memory_Block *block = data;
    block->prev = NULL;
    block->data = data;
    block->committed = committed;
    block->reserved = reserved;
    block->pos = start_pos;
    block->start_pos = start_pos;

    return block;
}

internal void memory_block_free(Memory_Block *block) {
    if (block == NULL) {
        return;
    }

    void *data = block->data;
    Int reserved = block->reserved;
    JADA_ASAN_POISON(data, reserved);
    vm_release(data, reserved);
}

internal Arena *arena_new_kind(Int committed, Int reserved, Arena_Kind kind) {
    Int start_pos = (Int)sizeof(Memory_Block) + (Int)sizeof(Arena);
    Int needed = memory_block_needed_size(start_pos, 1, 1);
    Memory_Block *first = memory_block_new(committed, reserved, needed, start_pos);
    if (first == NULL) {
        return NULL;
    }

    Arena *arena = (Arena *)((Uintptr)first->data + (Uintptr)sizeof(Memory_Block));
    arena->kind = kind;
    arena->first = first;
    arena->current = first;
    arena->default_committed = committed;
    arena->default_reserved = reserved;
    /* mutex_init(&arena->mutex); */
    return arena;
}

Arena *arena_new(Int committed, Int reserved) {
    return arena_new_kind(committed, reserved, ARENA_KIND_GROWING);
}

Arena *arena_static_new(Int committed, Int reserved) {
    return arena_new_kind(committed, reserved, ARENA_KIND_STATIC);
}

void arena_free(Arena *arena) {
    if (arena == NULL) {
        return;
    }

    /* mutex_destroy(&arena->mutex); */
    for (Memory_Block *block = arena->current; block != NULL;) {
        Memory_Block *prev = block->prev;
        memory_block_free(block);
        block = prev;
    }
}

internal bool arena_block_commit_to(Memory_Block *block, Int pos) {
    if (pos <= block->committed) {
        return true;
    }

    Int page_size = vm_page_size();
    Int new_committed = align_up_pow2(pos, page_size);
    if (!vm_commit(block->data, new_committed)) {
        return false;
    }

    block->committed = new_committed;
    return true;
}

void *arena_push(Arena *arena, Int size, Int alignment) {
    assert(arena != NULL);
    assert(size >= 0);

    /* mutex_guard(&arena->mutex) { */
    if (size == 0) {
        size = 1;
    }

    if (alignment <= 0) {
        alignment = 16;
    }

    Memory_Block *block = arena->current;
    Int current_pos = align_up_pow2(block->pos, alignment);
    Int needed = current_pos + size;

    if (needed > block->reserved) {
        if (arena->kind == ARENA_KIND_STATIC) {
            return NULL;
        }

        Int start_pos = (Int)sizeof(Memory_Block);
        needed = memory_block_needed_size(start_pos, size, alignment);
        block = memory_block_new(arena->default_committed, arena->default_reserved, needed, start_pos);
        if (block == NULL) {
            return NULL;
        }

        block->prev = arena->current;
        arena->current = block;
        current_pos = align_up_pow2(block->pos, alignment);
        needed = current_pos + size;
    }

    if (!arena_block_commit_to(block, needed)) {
        return NULL;
    }

    block->pos = needed;
    JADA_ASAN_UNPOISON(block->data, block->pos);

    void *address = (void *)(current_pos + (Uintptr)block->data);
    memset(address, 0, (size_t)size);
    return address;
    /* } */
}

void arena_static_pos_set(Arena *arena, Int pos) {
    assert(arena != NULL);
    assert(arena->kind == ARENA_KIND_STATIC);

    /* mutex_guard(&arena->mutex) { */
    Memory_Block *block = arena->first;
    block->pos = max(pos, block->start_pos);
    void *data = block->data;
    Int reserved = block->reserved;
    Int block_pos = block->pos;
    JADA_ASAN_POISON(data, reserved);
    JADA_ASAN_UNPOISON(data, block_pos);
    /* } */
}

void arena_clear(Arena *arena) {
    assert(arena != NULL);

    /* mutex_guard(&arena->mutex) { */
    while (arena->current != arena->first) {
        Memory_Block *block = arena->current;
        arena->current = block->prev;
        memory_block_free(block);
    }

    Memory_Block *first = arena->first;
    first->pos = first->start_pos;
    void *data = first->data;
    Int reserved = first->reserved;
    Int pos = first->pos;
    JADA_ASAN_POISON(data, reserved);
    JADA_ASAN_UNPOISON(data, pos);
    /* } */
}

Arena_Temp arena_temp_begin(Arena *arena) {
    assert(arena != NULL);

    /* mutex_guard(&arena->mutex) { */
    return (Arena_Temp) {
        .arena = arena,
        .block = arena->current,
        .saved_pos = arena->current->pos,
    };
    /* } */
}

void arena_temp_end(Arena_Temp temp) {
    Arena *arena = temp.arena;
    if (arena != NULL) {
        /* mutex_guard(&arena->mutex) { */
        while (arena->current != temp.block) {
            Memory_Block *block = arena->current;
            assert(block != NULL);
            arena->current = block->prev;
            memory_block_free(block);
        }

        Memory_Block *block = temp.block;
        block->pos = max(temp.saved_pos, block->start_pos);
        void *data = block->data;
        Int reserved = block->reserved;
        Int pos = block->pos;
        JADA_ASAN_POISON(data, reserved);
        JADA_ASAN_UNPOISON(data, pos);
        /* } */
    }
}

JADA_THREAD_LOCAL Arena *scratch_arenas[2] = { 0 };

Arena_Temp arena_scratch_get(Arena **conflicts, Int conflicts_count) {
    Int scratch_index = -1;

    for (Int i = 0; i < array_size(scratch_arenas); i++) {
        bool conflict_found = false;

        for (Int j = 0; j < conflicts_count; j++) {
            if (scratch_arenas[i] == conflicts[j]) {
                conflict_found = true;
                break;
            }
        }

        if (!conflict_found) {
            scratch_index = i;
            break;
        }
    }

    if (scratch_index == -1) {
        return (Arena_Temp) { 0 };
    }

    Arena **selected = &scratch_arenas[scratch_index];
    if (*selected == NULL) {
        *selected = arena_new(mib(1), mib(64));
    }

    if (*selected == NULL) {
        return (Arena_Temp) { 0 };
    }

    return arena_temp_begin(*selected);
}

void arena_scratch_end(Arena_Temp temp) {
    arena_temp_end(temp);
}

JADA_DEFINE_SLICE_FUNCTIONS(Bytes, U8, bytes)

bool string_eq(String a, String b) {
    if (a.size != b.size) {
        return false;
    }

    if (a.size == 0 && b.size == 0) {
        return true;
    }

    return memcmp(a.data, b.data, (size_t)a.size) == 0;
}

char *string_to_cstring(Arena *arena, String string) {
    char *cstring = arena_push_array(arena, char, string.size + 1);
    if (cstring == NULL) {
        return NULL;
    }

    cstring[string.size] = 0;
    memcpy(cstring, string.data, (size_t)string.size);
    return cstring;
}

String string_from_cstring(char const *cstring) {
    if (cstring == NULL) {
        return (String) { 0 };
    }

    return (String) {
        .data = (U8 const *)cstring,
        .size = (Int)strlen(cstring),
    };
}

Xar_Meta_Result xar_meta_get(Int shift, Int index) {
    Xar_Meta_Result result = { 0 };
    result.elem_idx = index;
    result.chunk_cap = ((Int)1) << shift;
    result.chunk_idx = 0;

    Int index_shift = index >> shift;
    if (index_shift > 0) {
        Int n = 8 * (Int)sizeof(U64) - 1;
        result.chunk_idx = n - JADA_CLZ((U64)index_shift);
        result.chunk_cap = (Int)1 << (result.chunk_idx + shift);
        result.elem_idx -= result.chunk_cap;
        result.chunk_idx += 1;
    }

    return result;
}

File_Data fs_read_entire_file(Arena *arena, String path) {
    Arena_Temp temp = arena_scratch_get(&arena, 1);
    if (temp.arena == NULL) {
        return (File_Data) { 0 };
    }

    char const *cpath = string_to_cstring(temp.arena, path);
    if (cpath == NULL) {
        arena_scratch_end(temp);
        return (File_Data) { 0 };
    }

    FILE *file = fopen(cpath, "rb");
    arena_scratch_end(temp);
    if (file == NULL) {
        return (File_Data) { 0 };
    }

    if (fseek(file, 0, SEEK_END) != 0) {
        fclose(file);
        return (File_Data) { 0 };
    }

    long file_size = ftell(file);
    if (file_size < 0) {
        fclose(file);
        return (File_Data) { 0 };
    }

    if (fseek(file, 0, SEEK_SET) != 0) {
        fclose(file);
        return (File_Data) { 0 };
    }

    Bytes data = bytes_new(arena, (Int)file_size);
    if (file_size > 0 && data.data == NULL) {
        fclose(file);
        return (File_Data) { 0 };
    }

    size_t read_size = fread(data.data, sizeof(U8), (size_t)file_size, file);
    bool ok = read_size == (size_t)file_size && ferror(file) == 0;
    fclose(file);

    return (File_Data) {
        .data = ok ? data : (Bytes) { 0 },
        .ok = ok,
    };
}

#include "vex.h"
#include "nio/semicolon_memory.h"

;;DEFINITION
/**
 * ============================================================================
 * DEFINITION: SemicolonMemory (semicolon/nio/semicolon_memory.c)
 * ============================================================================
 * Per-library MemoryArena owner for Semicolon, backed by Relational Engine's
 * MemoryPool. Starts at zero OS pages and grows on demand until OS OOM.
 * ============================================================================
 */

;;OVERVIEW
/**
 * ============================================================================
 * MODULE: SemicolonMemory (nio/semicolon_memory)
 * ============================================================================
 * Lazily creates and shuts down Semicolon's dedicated MemoryArena.
 * ============================================================================
 */

static MemoryArena *s_semicolonArena = nullptr;

/** Lazily create and return Semicolon's page-pooled MemoryArena. */
MemoryArena *Semicolon_arena() {
    if (s_semicolonArena == nullptr)
        s_semicolonArena = MemoryArena_createPages(0);
    return s_semicolonArena;
}

/** Destroy Semicolon's MemoryArena and return all pages to MemoryPool. */
fn Semicolon_arenaShutdown() {
    if (s_semicolonArena != nullptr) {
        MemoryArena_destroy(s_semicolonArena);
        s_semicolonArena = nullptr;
    }
}

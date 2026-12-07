#pragma once
#include <stddef.h>
#include <stdint.h>
#include <string.h>

// TotK 1.4.3 actor layout shared by every reader. The ABI profiles verify the code that uses
// these offsets, so they live in one place instead of being repeated as literals.
enum {
    ACTOR_NAME = 0x218,        // char*: the actor's name
    ACTOR_MODULE = 0x228,      // component/module table of the actor
    ACTOR_PAUSE_FLAGS = 0x5ac,  // u32 flags: ACTOR_PAUSED while a pause request holds the actor
    ACTOR_PAUSED = 0x40,
};

typedef int (*ActorRead)(uint64_t address, void *out, size_t size);

static inline uint64_t actor_pointer(uint64_t actor, uint64_t offset, ActorRead read) {
    uint64_t value = 0;
    return actor && read(actor + offset, &value, 8) ? value : 0;
}

static inline int actor_pause_flags(uint64_t actor, ActorRead read, uint32_t *flags) {
    return actor && read(actor + ACTOR_PAUSE_FLAGS, flags, 4);
}

static inline int actor_paused(uint64_t actor, ActorRead read) {
    uint32_t flags = 0;
    return actor_pause_flags(actor, read, &flags) && (flags & ACTOR_PAUSED);
}

static inline int actor_name(uint64_t actor, ActorRead read, char name[64]) {
    uint64_t p = actor_pointer(actor, ACTOR_NAME, read);
    return p && read(p, name, 64) && memchr(name, 0, 64);
}

// Matches exactly the expected NUL-terminated name, reading only as many bytes as it needs.
static inline int actor_is(uint64_t actor, ActorRead read, const char *expected) {
    uint64_t p = actor_pointer(actor, ACTOR_NAME, read);
    char text[64];
    size_t n = strlen(expected) + 1;
    return p && n <= sizeof text && read(p, text, n) && !memcmp(text, expected, n);
}

// SLink resolution: the link holds an entry pointer, a generation and the entry's current
// generation. A stale or recycled link resolves to 0, never to a reused actor.
static inline uint64_t actor_link(uint64_t link, ActorRead read) {
    uint64_t entry = 0, actor = 0;
    uint32_t generation = 0, current = 0;
    if (!read(link + 8, &entry, 8) || !entry || !read(link + 0x10, &generation, 4) || generation == UINT32_MAX ||
        !read(entry + 0x48, &current, 4) || current != generation || !read(entry + 0x40, &actor, 8)) return 0;
    return actor;
}

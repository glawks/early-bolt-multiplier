/* Minimal mock for isolated hook tests, NOT a real SDK header. */
#pragma once
#include <stdint.h>
typedef struct openrac_mod { int dummy; } openrac_mod;
typedef struct {
    const char *game, *version;
    uint8_t *memory;
    void (*log)(openrac_mod *, int, const char *);
    void (*fail)(openrac_mod *, const char *);
    int (*setting_bool)(openrac_mod *, const char *);
    uint32_t (*relocate_data)(uint32_t);
    int (*hook)(openrac_mod *, const char *, const char *, void *, void **);
    void *(*function)(const char *);
    int (*on_frame)(openrac_mod *, void (*)(void *), void *);
    int (*loaded_level)(void);
} openrac_api;
#define OPENRAC_MOD_DEFINE(id, version)
#define OPENRAC_MOD_EXPORT
#define OPENRAC_HOOK_OK 0
#define OPENRAC_LOG_INFO 1
#define OPENRAC_LOG_WARN 2

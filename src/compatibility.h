#pragma once
#include <stddef.h>
#include <stdint.h>
#include <wchar.h>

typedef struct {
    uint32_t offset,end,kind,symbol;
    int32_t addend;
    uint32_t size;
    unsigned char hash[32];
} DsReference;
typedef struct {
    uint32_t symbol,size,kind,first,count;
    unsigned char hash[32];
} DsProfile;

enum { DS_RUNTIME_LAYOUT_030 = 0, DS_RUNTIME_LAYOUT_050 = 1, DS_RUNTIME_LAYOUT_060 = 2 };
extern uint32_t ds_active_runtime_layout;

// image=0 validates the file only (diagnostic tests); nonzero also verifies the loaded code before hooking.
int ds_compat_resolve(const wchar_t *path,uintptr_t image,char *reason,size_t capacity);

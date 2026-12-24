#pragma once

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef void *dobby_dummy_func_t;

int DobbyHook(void *address, void *replace_call, void **origin_call);

#ifdef __cplusplus
}
#endif

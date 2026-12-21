#pragma once

#ifdef __cplusplus
extern "C" {
#endif

typedef void *dobby_enable_t;

int DobbyHook(void *address, void *replace_call, void **origin_call);
int DobbyDestroy(void *address);

#ifdef __cplusplus
}
#endif

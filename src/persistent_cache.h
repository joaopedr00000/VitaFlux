#pragma once
#include <jansson.h>
#include "cache_policy.h"
int vf_cache_init(const char *uid);
json_t *vf_cache_read(int kind,const char *scope);
void vf_cache_write(int kind,const char *scope,json_t *data);
void vf_cache_forget(int kind,const char *scope);

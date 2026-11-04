#pragma once
#include <stdint.h>
#include <stddef.h>
typedef int (*HealthRead)(uint64_t address,void *out,size_t size);
int game_health_read(uint64_t main_base,HealthRead read,int32_t *life,int32_t *maximum);

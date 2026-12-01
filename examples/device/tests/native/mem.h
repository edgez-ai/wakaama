#pragma once
#include <stddef.h>
#define MEM_LARGE 0
void *hal_mem_alloc(size_t, int);
void hal_mem_free(void *);

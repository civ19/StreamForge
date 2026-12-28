#pragma once

#include <stddef.h>

#define MAGIC_BYTE 0x5A


#define t_n 1
extern int t_stop;
void *dma_alloc(size_t size);

void* dma_slave_alloc(size_t size);
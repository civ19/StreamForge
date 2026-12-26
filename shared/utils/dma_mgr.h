#pragma once

#include <stddef.h>

#define MAGIC_BYTE 0x5A
#define PKT_SIZE 16 
#define DATA_SIZE 14
#define POOL_SIZE 8 //C term for PID
#define PKT_PACE_IDX 2 //pkt to store the idx pace so sklave can see it

#define t_n 1
extern int t_stop;
void *dma_alloc(size_t size);

void* dma_slave_alloc(size_t size);
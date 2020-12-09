#ifndef SWAP_H
#define SWAP_H

#include <stdbool.h>

void init_swap (void);
int store_swap (void *);
void load_swap (int, void *);
void free_swap (int);

#endif

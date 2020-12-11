#ifndef SWAP_H
#define SWAP_H

#include <stdbool.h>

void init_swap (void);
int  put_swap (void *);
void load_swap_table (int, void *);
void free_swap (int);

#endif

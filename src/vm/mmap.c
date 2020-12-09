#include "vm/mmap.h"


mapid_t mmap (int fd, void *addr);
//contiguous from addr

void munmap (mapid_t mapping);
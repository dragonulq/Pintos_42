#include "vm/mmap.h"

static struct hash mmfile_hash;
static struct lock mmfile_lock;

static unsigned mmfile_hash_func(const struct hash_elem *e, void *aux){
    
    struct mmfile *mmfile = hash_entry (e, struct mmfile, hash_elem);
    
    return hash_int ((unsigned)mmfile->mapid);
}

static bool mmfile_hash_less(const struct hash_elem *a,
                             const struct hash_elem *b,
                             void *aux){
    struct mmfile *mmfile1 = hash_entry (a, struct mmfile, hash_elem);
    struct mmfile *mmfile2 = hash_entry (b, struct mmfile, hash_elem);

    return (mmfile1->mapid) < (mmfile2->mapid);

                             }

void init_mmfile(void) {
   hash_init(&mmfile_hash, mmfile_hash_func, mmfile_hash_less, NULL);
   lock_init (&mmfile_lock);
}




//mapid_t mmap (int fd, void *addr);
//void munmap (mapid_t mapping);

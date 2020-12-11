#include "vm/mmap.h"
#include "threads/synch.h"

static struct hash mmfile_hash;
static struct lock mmfile_lock;

static unsigned mmfile_hash_func (const struct hash_elem *e, void *aux) {
    
    struct mmfile *mmfile = hash_entry (e, struct mmfile, hash_elem);    
    return hash_int ((unsigned)mmfile->mapid);
}

// a hash comparison function, mmfile are compared by their ids 
static bool mmfile_hash_less (const struct hash_elem *a,
                              const struct hash_elem *b,
                              void *aux) {
    struct mmfile *mmfile1 = hash_entry (a, struct mmfile, hash_elem);
    struct mmfile *mmfile2 = hash_entry (b, struct mmfile, hash_elem);

    return (mmfile1->mapid) < (mmfile2->mapid);
}

// Initialises the hash map and memory mapped file lock
void init_mmfile (void) {
   hash_init(&mmfile_hash, mmfile_hash_func, mmfile_hash_less, NULL);
   lock_init (&mmfile_lock);
}

// Finds a memory mapped file from the hash map given a mapid
struct mmfile *find_mmfile (mapid_t mapid){

    struct mmfile mapped_file;
    struct hash_elem *element;
    mapped_file.mapid = mapid;
    
    element = hash_find(&mmfile_hash, &mapped_file.hash_elem);
    if (element != NULL)
        return hash_entry (element, struct mmfile, hash_elem);

    return NULL;
}

// Adds a new memory mapped file with specified values to the hash map 
void insert_mmfile (mapid_t mapid, int fd, void *start_addr, void* end_addr){
     struct mmfile *mapped_file = 
         (struct mmfile *) malloc (sizeof (struct mmfile));

     if (mapped_file == NULL)
         return;

     mapped_file->mapid = mapid;
     mapped_file->fd = fd;
     mapped_file->start_addr = start_addr;
     mapped_file->end_addr = end_addr;

     lock_acquire(&mmfile_lock);
     hash_insert(&mmfile_hash, &mapped_file->hash_elem);
     lock_release(&mmfile_lock);
}

// removes the memory mapped file with mapid from the hash map 
bool delete_mmfile (mapid_t mapid){
    struct mmfile *mapped_file = find_mmfile(mapid);
    if (mapped_file == NULL)
        return false;
    
    lock_acquire (&mmfile_lock);
    hash_delete (&mmfile_hash, &mapped_file->hash_elem);
    free (mapped_file);
    lock_release (&mmfile_lock);

    return true;
}

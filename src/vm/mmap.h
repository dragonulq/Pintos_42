#include <hash.h>

typedef int mapid_t;

struct mmfile {
    mapid_t mapid;              // identifier for a map
    int fd;                     // file descriptor of mapped file.
    struct hash_elem hash_elem; // hash element for memory mapped files

};

void init_mmfile (void);
struct mmfile *find_mfile (mapid_t);
void insert_mmfile (mapid_t, int, void *, void *);
bool delete_mmfile (mapid_t);
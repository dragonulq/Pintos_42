#include <hash.h>

typedef int mapid_t;

struct mmfile {
    mapid_t mapid; // identifier for a map
    int fd;        // File descriptor of mapped file.
};


void init_mmfile (void);
struct mmfile *find_mfile (mapid_t);
void insert_mfile (mapid_t, int, void *, void *);
bool delete_mfile (mapid_t);
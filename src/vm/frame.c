#include <stdio.h>
#include "vm/frame.h"
#include "vm/page.h"
#include "threads/synch.h"
//#include "threads/init.h"
#include "threads/malloc.h"
#include "threads/palloc.h"

#include "threads/vaddr.h"

static struct frame *frame_array;
static size_t frame_cnt;

// Global lock to ensure synchronisation over frame operations.
static struct lock frames_lock;

// Global hash for executing the change of frames
static struct hash frames;

int frame_hash (struct hash_elem *);
bool frame_less (struct hash_elem *, struct hash_elem *);
static bool add_page_to_frame (void *);
static bool delete_page_from_frame (void *);
static struct frame *find_page_frame (void *);



void init_frame (void){
    
    void* base;

    lock_init (&frames_lock);
    hash_init(&frames, frame_hash, frame_less, NULL);
    
    // allocate size for as many frames as there are pages
    frame_array = malloc (sizeof (*frame_array) * init_ram_pages);
    if (frame_array == NULL){
        PANIC ("Out of memory to allocate frames");
    }
    for (frame_cnt; base = palloc_get_page(PAL_USER) != NULL; frame_cnt++) {
        
        //initialise every frame in the array.
        struct frame *f = &frame_array[frame_cnt];
        lock_init (&f->lock);
        f->kaddr_base = base;
        f->page = NULL;
    }   
}


// Attributes frame to the given page
static bool add_page_to_frame (void *page) {
    struct frame *fr;
    fr = (struct frame*) malloc (sizeof (struct frame));

    if (fr == NULL)
        return false;
    fr->page = page;
    hash_insert (&frames, &vf->hash_elem);

    return true;
}

// Returns the pointer of the given page in the hash
struct frame *find_page_frame (void *page) {
    struct frame fr;
    struct hash_elem *e;
    
    fr.page = page;
    e = hash_find (&frames, &fr.hash_elem);

    if (e != NULL)
        return hash_entry (e, struct frame, hash_elem);
    return NULL;
}

// Remove the given page from its frame, returns false if not found
static bool delete_page_from_frame (void *page) {
    struct frame *fr = find_page_frame (page);

    if (vf == NULL)
        return false;

    hash_delete (&frames, &fr->hash_elem);
    free(fr);

    return true;
}

void *get_frame (enum palloc_flags flag) {
    void *page = palloc_get_page (flag);

    if (page != NULL) {
        add_page_frame (page);
        find_page_frame (page);
    } else {
        PANIC ("Did not do eviction yet");
    }
    // swap?

    return page;
}

struct frame *find_free_frame(size_t i, struct page *page){
    // tries to find a free frame
    lock_acquire (&frames_lock);
    for (i = 0; i < frame_cnt; i++) {
        struct frame *f = &frame_array[i];
        if (!lock_try_acquire (&f->lock)){
            // if this frame has been locked,
            // try the next frame
            continue;
            }
        if (f->page == NULL) {
            // if the frame is free, allocate it
            f->page = page;
            lock_release (&frames_lock);
            return f;
        }
        lock_release (&f->lock);
    }
    lock_release (&frames_lock);
}

// Attempts to allocate and lock a frame for a page
// Returns the frame if successful.
static struct frame *try_frame_allocate (struct page *page) {
    size_t i;
    

    struct frame *f = find_free_frame(i, page);
   
   if(f == NULL){
       PANIC("no free frames left");
   }

    // No free frame, Find a frame to evict
    // eviction strategy?
    //find_frame_evict();

    
    // Evict this frame
    //evict_frame();

    //lock_release (&frames_lock);
    return NULL;
    }


void free_frame (struct frame *frame){
    ASSERT (lock_held_by_current_thread (&frame->lock));

    frame->page == NULL;

    lock_release (&frame->lock);
}


// If the given page has a frame we lock it into memory.
// Upon return, we ensure to unlock the frame if it
// no longer holds the page. 
// p->frame will not change until P is unlocked 
void lock_frame(struct page *page){

  struct frame *frame_allocated = page->frame;
  if (frame_allocated != NULL) {
      lock_acquire (&frame_allocated->lock);
      if (frame_allocated != page->frame) {
          // if the page's frame has been changed
          // we should unlock frame_allocated
          lock_release (&frame_allocated->lock);
          ASSERT (page->frame == NULL); 
        } 
    }
}

// Unlocks frame allowing it to be evicted.
// Frame must be locked by the current process. 
void unlock_frame (struct frame *frame){
    ASSERT (lock_held_by_current_thread (&frame->lock));
    lock_release (&frame->lock);
}

// Hashes the frame fr
int frame_hash (struct hash_elem *fr) {
    struct frame *fr_cpy = hash_entry (fr, struct frame, hash_elem);
    
    return hash_int (fr_cpy->page);
}

bool frame_less (struct hash_elem *fr1, struct hash_elem *fr2) 
{
    struct frame *fr1_cpy = hash_entry (fr1, struct frame, hash_elem);
    struct frame *fr2_cpy = hash_entry (fr2, struct frame, hash_elem);

    return fr1_cpy->page < fr2_cpy->page;
}

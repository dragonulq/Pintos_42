#include <stdio.h>
#include "vm/frame.h"
#include "vm/page.h"
#include "threads/synch.h"
#include "threads/malloc.h"
#include "threads/palloc.h"
#include "userprog/pagedir.h"
#include "threads/vaddr.h"

// Global lock to ensure synchronisation over frame operations.
static struct lock frames_lock;

// Global lock to ensure synchronisation while evicting
static struct lock eviction_lock;

// Global hash for executing the change of frames.
static struct hash frames;

// List of frames for the clock replacemtn algorithm
static struct list eviction_list;

// Next expected frame to be evicted
static struct list_elem *next_victim;

int frame_hash (const struct hash_elem *, void *);
bool frame_less (const struct hash_elem *, const struct hash_elem *, void *);
static bool add_page_to_frame (void *);
static bool delete_page_from_frame (void *);
static struct frame *find_page_frame (void *);
static void *evict (void);
static bool victim_is_accessed (struct frame *);
static void update_next_victim (void);

// Initialises the frame table.
void init_frame (void) {
    lock_init (&frames_lock);
    lock_init (&eviction_lock);
    hash_init (&frames, frame_hash, frame_less, NULL);
    list_init (&eviction_list);
}

// Attributes frame to the given page.
static bool add_page_to_frame (void *addr) {
    struct frame *fr;
    fr = (struct frame*) malloc (sizeof (struct frame));

    if (fr == NULL)
        return false;
    fr->phys_addr = addr;
    lock_acquire (&frames_lock);
    hash_insert (&frames, &fr->hash_elem);
    list_push_back (&eviction_list, &fr->list_elem); 
    lock_release (&frames_lock);

    return true;
}

// Remove the given page from its frame, returns false if not found
static bool delete_page_from_frame (void *addr) {
    struct frame *fr = find_page_frame (addr);

    if (fr == NULL)
        return false;
    lock_acquire (&frames_lock);
    if (next_victim != NULL) {
        if (fr == list_entry (next_victim, struct frame, list_elem))
            update_next_victim ();
    }
    hash_delete (&frames, &fr->hash_elem);
    list_remove (&fr->list_elem);
    free (fr);
    lock_acquire (&frames_lock);
    return true;
}

// Adds a page to the frame's list.
bool list_add_page (struct page *pg, void *frame_addr) {
    struct frame *fr = find_page_frame (frame_addr);

    if (fr == NULL) {
        return false;
    }
    lock_acquire (&fr->map_lock);
    list_push_back (&fr->pages, &pg->frame_elem);
    lock_release (&fr->map_lock);
    
    return true;
}

// Returns the pointer of the given page in the hash
struct frame *find_page_frame (void *addr) {
    struct frame fr;
    struct hash_elem *e;
    
    fr.phys_addr = addr;
    e = hash_find (&frames, &fr.hash_elem);

    if (e != NULL)
        return hash_entry (e, struct frame, hash_elem);
    return NULL;
}


struct frame* get_frame (enum palloc_flags flag) {
    void *addr = palloc_get_page (flag);
    struct frame *fr;
    fr = (struct frame *) malloc (sizeof (struct frame));
    if (fr == NULL)
        return false;
    if (addr != NULL) {
        add_page_to_frame (addr);
        fr = find_page_frame (addr);

        // Pinning the frame until the caller loads data to it
        fr->pinned = false;
        fr->phys_addr = addr;
        list_init (&fr->pages);
        lock_init (&fr->map_lock);
        lock_acquire (&frames_lock);
        list_push_back (&eviction_list, &fr->list_elem);
        hash_insert (&frames, &fr->hash_elem);
        lock_release (&frames_lock);
    } else {
        fr = evict ();
    }

    return fr;
}


// Frees a given frame and also deletes the page in it
void free_frame (struct frame *frame) {
    delete_page_from_frame (&frame->phys_addr);
    palloc_free_page (&frame->phys_addr);
}

// If the given page has a frame we lock it into memory.
// Upon return, we ensure to unlock the frame if it
// no longer holds the page. 
// p->frame will not change until P is unlocked 
void lock_frame (struct page *pg) {

  struct frame *frame_allocated = pg->frame;
  if (frame_allocated != NULL) {
      lock_acquire (&frame_allocated->lock);
      if (frame_allocated != pg->frame) {

          // if the page's frame has been changed
          // we should unlock frame_allocated
          lock_release (&frame_allocated->lock);
          ASSERT (pg->frame == NULL);
        } 
    }
}

// Unlocks frame allowing it to be evicted.
// Frame must be locked by the current process. 
void unlock_frame (struct frame *frame) {
    ASSERT (lock_held_by_current_thread (&frame->lock));
    lock_release (&frame->lock);
}

// Auxiliary functions for hash_init
int frame_hash (const struct hash_elem *fr, void *aux UNUSED) {
    struct frame *fr_cpy = hash_entry (fr, struct frame, hash_elem);
    
    return hash_int ((int)fr_cpy->phys_addr);
}

bool frame_less (const struct hash_elem *fr1, const struct hash_elem *fr2,
                 void *aux UNUSED) 
{
    struct frame *fr1_cpy = hash_entry (fr1, struct frame, hash_elem);
    struct frame *fr2_cpy = hash_entry (fr2, struct frame, hash_elem);

    return fr1_cpy->phys_addr < fr2_cpy->phys_addr;
}

// Pins a frame given its address
void pin_frame (void *addr) {
    struct frame *fr = find_page_frame (addr);
    if (fr != NULL)
        fr->pinned = true;
}

// Unpins a frame given its address 
void unpin_frame (void *addr) {
    struct frame *fr = find_page_frame (addr);
    if (fr != NULL)
        fr->pinned = false;
}

// Obtains the next victim according to the clock algorithm
struct frame *get_next_victim () {
    if (next_victim == NULL || next_victim == list_end (&eviction_list))
        next_victim = list_begin (&eviction_list);

    if (next_victim != NULL) {

      // Get the frame struct corresponding to the list elem
      struct frame *f = list_entry (next_victim, struct frame, list_elem);
      return f;
    }
    return NULL;
}

static void update_next_victim () {
    if (next_victim == NULL || next_victim == list_end (&eviction_list)) {
        next_victim = list_begin (&eviction_list);
    } else {
        next_victim = list_next (next_victim);
    }
}

// Checks whether the frame has been accessed
// in order to update the next victim frame.
static bool victim_is_accessed (struct frame *potential_victim){
    struct list_elem *e = list_begin (&potential_victim->pages);
   
    for (; e != list_end (&potential_victim->pages); e = list_next (e))
    {
        struct page *potential_page = list_entry (e, struct page, frame_elem);
        if (pagedir_is_accessed (potential_page->pagedir,
                                 potential_page->addr))
        {
            // This page has been recently
            // accessed, so we set the accessed
            // bit to 0 and return true.
            pagedir_set_accessed (potential_page->pagedir, 
                                  potential_page->addr, false);
            return true;
        }
    }
    return false;
}

// Eviction done according to the clock replacement algorithm
// Given a list of frame, we just obtain the next frame in the list ot evict.
// If the current frame is the last one, then the eviction process passes
//      to the first frame in the list.
static void *evict () {
    struct frame *victim = NULL;
    lock_acquire (&eviction_lock);
    lock_acquire (&frames_lock);
  
    while (victim == NULL) {

        // A victim has not been found yet.
        struct frame *victim_frame = get_next_victim ();
        ASSERT (victim_frame != NULL);
        
        if (victim_frame->pinned || victim_is_accessed (victim_frame)) {
                // If the victim frame has been 
                // recently accessed, update next
                // victim and continue.
                update_next_victim ();
                continue;
        }
        victim = victim_frame;
        // If the victim frame has
        // not been recently accessed
        // a victim has been found.
    }
    lock_release (&eviction_lock);
    lock_release (&frames_lock);

    // Free this victim frame.
    free_frame (victim);
    return victim;
}


     // No free frame.  Find a frame to evict
    find_frame_evict();

    // for (i = 0; i < frame_cnt * 2; i++) {
    //     /* Get a frame f
    //  
    //     if (!lock_try_acquire (&f->lock))
    //         continue;

    //     if (f->page == NULL) {
    //         f->page = page;
    //         lock_release (&scan_lock);
    //         return f;
    //         } 

    //     if (page_accessed_recently (f->page)) 
    //         {
    //         lock_release (&f->lock);
    //         continue;
    //         }
            
    //    lock_release (&frames_lock);

    //FIFO    
    //LRU
    //CLOCK


        // Evict this frame
    evict_frame();
    
        // if (!page_out (f->page))
        //     {
        //     lock_release (&f->lock);
        //     return NULL;
        //     }

        // f->page = page;
        // return f;
        // }
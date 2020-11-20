#ifndef FILE_DESCRIPTOR_H
#define FILE_DESCRIPTOR_H

typedef struct file_descriptor {
    int id;
    file *file;
    struct list_elem elem;      
}file_descriptor;

#endif

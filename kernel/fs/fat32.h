#ifndef ILTD_FAT32_H
#define ILTD_FAT32_H
#include <stddef.h>
#include <stdint.h>
typedef void (*fat32_list_callback_t)(const char *name,uint32_t size,int directory,void *context);
int fat32_mount(void);
int fat32_mounted(void);
uint32_t fat32_total_sectors(void);
uint32_t fat32_free_clusters(void);
int fat32_list_root(fat32_list_callback_t callback,void *context);
int fat32_read_root_file(const char *name,void *buffer,size_t capacity,size_t *bytes_read);
int fat32_write_root_file(const char *name,const void *data,size_t size);
#endif

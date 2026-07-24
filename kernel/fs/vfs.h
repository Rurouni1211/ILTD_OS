#ifndef ILTD_VFS_H
#define ILTD_VFS_H

#include <stddef.h>
#include <stdint.h>

#define VFS_NAME_MAX 31
#define VFS_FILE_CAPACITY 2048
#define VFS_MAX_NODES 64
#define VFS_PATH_MAX 256

typedef enum vfs_node_type {
    VFS_NODE_UNUSED = 0,
    VFS_NODE_FILE = 1,
    VFS_NODE_DIRECTORY = 2
} vfs_node_type_t;

typedef struct vfs_info {
    char name[VFS_NAME_MAX + 1];
    vfs_node_type_t type;
    size_t size;
} vfs_info_t;

typedef void (*vfs_list_callback_t)(const vfs_info_t *info, void *context);

void vfs_init(void);
int vfs_mkdir(const char *path);
int vfs_create(const char *path);
int vfs_write(const char *path, const void *data, size_t size);
int vfs_read(const char *path, void *buffer, size_t capacity, size_t *bytes_read);
int vfs_exists(const char *path);
int vfs_type(const char *path, vfs_node_type_t *type_out);
int vfs_list(const char *path, vfs_list_callback_t callback, void *context);

/* Step 14.1-14.3 RAM filesystem operations. */
int vfs_delete(const char *path);
int vfs_rename(const char *path, const char *new_name);
int vfs_copy(const char *source_path, const char *destination_directory);
int vfs_move(const char *source_path, const char *destination_directory);

#endif

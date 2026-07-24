#include "fs/vfs.h"

#include <stddef.h>
#include <stdint.h>

#define VFS_NO_PARENT 0xFFFFU

typedef struct vfs_node {
    int used;
    uint16_t parent;
    vfs_node_type_t type;
    char name[VFS_NAME_MAX + 1];
    size_t size;
    uint8_t data[VFS_FILE_CAPACITY];
} vfs_node_t;

static vfs_node_t nodes[VFS_MAX_NODES];

static size_t str_len(const char *text) {
    size_t length = 0;
    if (text == NULL) return 0;
    while (text[length] != '\0') length++;
    return length;
}

static int str_equal(const char *left, const char *right) {
    if (left == NULL || right == NULL) return 0;
    while (*left != '\0' && *right != '\0') {
        if (*left != *right) return 0;
        left++;
        right++;
    }
    return *left == *right;
}

static void str_copy(char *destination, const char *source, size_t capacity) {
    size_t index = 0;
    if (destination == NULL || capacity == 0) return;
    while (source != NULL && source[index] != '\0' && index + 1 < capacity) {
        destination[index] = source[index];
        index++;
    }
    destination[index] = '\0';
}

static int valid_name(const char *name) {
    size_t length = str_len(name);
    if (length == 0 || length > VFS_NAME_MAX) return 0;
    if (str_equal(name, ".") || str_equal(name, "..")) return 0;
    for (size_t i = 0; i < length; i++) {
        if (name[i] == '/' || name[i] == '\\') return 0;
    }
    return 1;
}

static int find_child(uint16_t parent, const char *name) {
    for (uint16_t i = 0; i < VFS_MAX_NODES; i++) {
        if (nodes[i].used && nodes[i].parent == parent &&
            str_equal(nodes[i].name, name)) return (int)i;
    }
    return -1;
}

static int parse_component(const char **cursor, char *component) {
    const char *position = *cursor;
    while (*position == '/') position++;
    if (*position == '\0') {
        *cursor = position;
        component[0] = '\0';
        return 0;
    }

    size_t length = 0;
    while (*position != '\0' && *position != '/') {
        if (length >= VFS_NAME_MAX) return -1;
        component[length++] = *position++;
    }
    component[length] = '\0';
    *cursor = position;
    return 1;
}

static int resolve(const char *path) {
    if (path == NULL || path[0] != '/') return -1;
    if (str_equal(path, "/")) return 0;

    uint16_t current = 0;
    const char *cursor = path;
    char component[VFS_NAME_MAX + 1];

    for (;;) {
        int result = parse_component(&cursor, component);
        if (result <= 0) return result == 0 ? (int)current : -1;
        int child = find_child(current, component);
        if (child < 0) return -1;
        current = (uint16_t)child;
    }
}

static int split_parent(const char *path, int *parent_out, char *name_out) {
    if (path == NULL || parent_out == NULL || name_out == NULL ||
        path[0] != '/' || str_equal(path, "/")) return 0;

    size_t length = str_len(path);
    while (length > 1 && path[length - 1] == '/') length--;

    size_t slash = length;
    while (slash > 0 && path[slash - 1] != '/') slash--;

    size_t name_length = length - slash;
    if (name_length == 0 || name_length > VFS_NAME_MAX) return 0;
    for (size_t i = 0; i < name_length; i++) name_out[i] = path[slash + i];
    name_out[name_length] = '\0';
    if (!valid_name(name_out)) return 0;

    if (slash <= 1) {
        *parent_out = 0;
        return 1;
    }

    char parent_path[VFS_PATH_MAX];
    if (slash >= sizeof(parent_path)) return 0;
    for (size_t i = 0; i < slash - 1; i++) parent_path[i] = path[i];
    parent_path[slash - 1] = '\0';
    *parent_out = resolve(parent_path);
    return *parent_out >= 0;
}

static int allocate_node(void) {
    for (int i = 1; i < VFS_MAX_NODES; i++) {
        if (!nodes[i].used) return i;
    }
    return -1;
}

static int create_child(uint16_t parent, const char *name, vfs_node_type_t type) {
    if (!valid_name(name) || parent >= VFS_MAX_NODES || !nodes[parent].used ||
        nodes[parent].type != VFS_NODE_DIRECTORY || find_child(parent, name) >= 0) return -1;

    int index = allocate_node();
    if (index < 0) return -1;

    nodes[index].used = 1;
    nodes[index].parent = parent;
    nodes[index].type = type;
    nodes[index].size = 0;
    str_copy(nodes[index].name, name, sizeof(nodes[index].name));
    return index;
}

static int create_path(const char *path, vfs_node_type_t type) {
    if (resolve(path) >= 0) return 0;
    int parent;
    char name[VFS_NAME_MAX + 1];
    if (!split_parent(path, &parent, name)) return 0;
    return create_child((uint16_t)parent, name, type) >= 0;
}

static void erase_recursive(uint16_t index) {
    for (uint16_t child = 1; child < VFS_MAX_NODES; child++) {
        if (nodes[child].used && nodes[child].parent == index) erase_recursive(child);
    }
    nodes[index].used = 0;
    nodes[index].parent = VFS_NO_PARENT;
    nodes[index].type = VFS_NODE_UNUSED;
    nodes[index].size = 0;
    nodes[index].name[0] = '\0';
}

static int is_descendant(uint16_t candidate, uint16_t ancestor) {
    uint16_t current = candidate;
    while (current != VFS_NO_PARENT && current < VFS_MAX_NODES && nodes[current].used) {
        if (current == ancestor) return 1;
        current = nodes[current].parent;
    }
    return 0;
}

static int copy_recursive(uint16_t source, uint16_t destination_parent) {
    int destination = create_child(destination_parent, nodes[source].name, nodes[source].type);
    if (destination < 0) return 0;

    if (nodes[source].type == VFS_NODE_FILE) {
        nodes[destination].size = nodes[source].size;
        for (size_t i = 0; i < nodes[source].size; i++) {
            nodes[destination].data[i] = nodes[source].data[i];
        }
        return 1;
    }

    for (uint16_t child = 1; child < VFS_MAX_NODES; child++) {
        if (nodes[child].used && nodes[child].parent == source) {
            if (!copy_recursive(child, (uint16_t)destination)) {
                erase_recursive((uint16_t)destination);
                return 0;
            }
        }
    }
    return 1;
}

void vfs_init(void) {
    for (int i = 0; i < VFS_MAX_NODES; i++) {
        nodes[i].used = 0;
        nodes[i].parent = VFS_NO_PARENT;
        nodes[i].type = VFS_NODE_UNUSED;
        nodes[i].size = 0;
        nodes[i].name[0] = '\0';
    }
    nodes[0].used = 1;
    nodes[0].parent = VFS_NO_PARENT;
    nodes[0].type = VFS_NODE_DIRECTORY;
    str_copy(nodes[0].name, "/", sizeof(nodes[0].name));
}

int vfs_mkdir(const char *path) { return create_path(path, VFS_NODE_DIRECTORY); }
int vfs_create(const char *path) { return create_path(path, VFS_NODE_FILE); }
int vfs_exists(const char *path) { return resolve(path) >= 0; }

int vfs_type(const char *path, vfs_node_type_t *type_out) {
    int index = resolve(path);
    if (index < 0 || type_out == NULL) return 0;
    *type_out = nodes[index].type;
    return 1;
}

int vfs_write(const char *path, const void *data, size_t size) {
    int index = resolve(path);
    if (index < 0 || nodes[index].type != VFS_NODE_FILE ||
        (data == NULL && size != 0) || size > VFS_FILE_CAPACITY) return 0;
    const uint8_t *source = data;
    for (size_t i = 0; i < size; i++) nodes[index].data[i] = source[i];
    nodes[index].size = size;
    return 1;
}

int vfs_read(const char *path, void *buffer, size_t capacity, size_t *bytes_read) {
    int index = resolve(path);
    if (index < 0 || nodes[index].type != VFS_NODE_FILE ||
        (buffer == NULL && capacity != 0)) return 0;
    size_t amount = nodes[index].size < capacity ? nodes[index].size : capacity;
    uint8_t *destination = buffer;
    for (size_t i = 0; i < amount; i++) destination[i] = nodes[index].data[i];
    if (bytes_read != NULL) *bytes_read = amount;
    return 1;
}

int vfs_list(const char *path, vfs_list_callback_t callback, void *context) {
    int parent = resolve(path);
    if (parent < 0 || nodes[parent].type != VFS_NODE_DIRECTORY || callback == NULL) return 0;
    for (int i = 1; i < VFS_MAX_NODES; i++) {
        if (nodes[i].used && nodes[i].parent == (uint16_t)parent) {
            vfs_info_t info;
            str_copy(info.name, nodes[i].name, sizeof(info.name));
            info.type = nodes[i].type;
            info.size = nodes[i].size;
            callback(&info, context);
        }
    }
    return 1;
}

int vfs_delete(const char *path) {
    int index = resolve(path);
    if (index <= 0) return 0;
    erase_recursive((uint16_t)index);
    return 1;
}

int vfs_rename(const char *path, const char *new_name) {
    int index = resolve(path);
    if (index <= 0 || !valid_name(new_name)) return 0;
    uint16_t parent = nodes[index].parent;
    int existing = find_child(parent, new_name);
    if (existing >= 0 && existing != index) return 0;
    str_copy(nodes[index].name, new_name, sizeof(nodes[index].name));
    return 1;
}

int vfs_copy(const char *source_path, const char *destination_directory) {
    int source = resolve(source_path);
    int destination = resolve(destination_directory);
    if (source <= 0 || destination < 0 || nodes[destination].type != VFS_NODE_DIRECTORY) return 0;
    if (nodes[source].type == VFS_NODE_DIRECTORY &&
        is_descendant((uint16_t)destination, (uint16_t)source)) return 0;
    if (find_child((uint16_t)destination, nodes[source].name) >= 0) return 0;
    return copy_recursive((uint16_t)source, (uint16_t)destination);
}

int vfs_move(const char *source_path, const char *destination_directory) {
    int source = resolve(source_path);
    int destination = resolve(destination_directory);
    if (source <= 0 || destination < 0 || nodes[destination].type != VFS_NODE_DIRECTORY) return 0;
    if (nodes[source].parent == (uint16_t)destination) return 1;
    if (nodes[source].type == VFS_NODE_DIRECTORY &&
        is_descendant((uint16_t)destination, (uint16_t)source)) return 0;
    if (find_child((uint16_t)destination, nodes[source].name) >= 0) return 0;
    nodes[source].parent = (uint16_t)destination;
    return 1;
}

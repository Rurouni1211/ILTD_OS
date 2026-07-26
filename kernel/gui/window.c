#include "gui/window.h"

#include <stddef.h>
#include <stdint.h>

#include "drivers/mouse.h"
#include "fs/vfs.h"
#include "graphics/graphics.h"
#include "shell/shell.h"
#include "task/scheduler.h"
#include "net/network.h"

#define WM_MAX_WINDOWS 12
#define WM_TITLE_HEIGHT 28
#define LOGIN_CAPACITY 32
#define FILE_ENTRY_MAX 20
#define PATH_CAPACITY 256
#define FILE_PREVIEW_CAPACITY 2048
#define INPUT_CAPACITY 64

typedef enum window_kind {
    WINDOW_TERMINAL,
    WINDOW_FILES,
    WINDOW_ABOUT,
    WINDOW_TASKS,
    WINDOW_IMAGE_VIEWER,
    WINDOW_MEDIA_PLAYER,
    WINDOW_BROWSER,
    WINDOW_APP_CENTER
} window_kind_t;

typedef enum input_mode {
    INPUT_NONE,
    INPUT_NEW_FILE,
    INPUT_NEW_FOLDER,
    INPUT_RENAME,
    INPUT_EDIT
} input_mode_t;

typedef struct window {
    int used;
    int visible;
    int32_t x, y, width, height;
    const char *title;
    window_kind_t kind;
} window_t;

typedef struct file_entry_cache {
    char name[VFS_NAME_MAX + 1];
    vfs_node_type_t type;
    size_t size;
    int32_t x, y, width, height;
} file_entry_cache_t;

static window_t windows[WM_MAX_WINDOWS];
static int dragging = -1;
static int32_t drag_offset_x;
static int32_t drag_offset_y;
static uint8_t previous_buttons;

static int locked;
static char login_text[LOGIN_CAPACITY];
static size_t login_length;
static int login_error;
static int start_menu_open;
static int selected_desktop_icon;
static int media_playing;
static int media_position;
static int browser_page;
static int image_zoom = 100;

static char current_path[PATH_CAPACITY];
static file_entry_cache_t file_entries[FILE_ENTRY_MAX];
static int file_entry_count;
static int selected_entry;
static char preview_name[VFS_NAME_MAX + 1];
static char preview_text[FILE_PREVIEW_CAPACITY];
static size_t preview_length;
static char selected_path[PATH_CAPACITY];
static char clipboard_path[PATH_CAPACITY];
static int clipboard_cut;
static char status_text[96];

static input_mode_t input_mode;
static char input_text[INPUT_CAPACITY];
static size_t input_length;
static char edit_path[PATH_CAPACITY];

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

static int point_inside(int32_t px, int32_t py, int32_t x, int32_t y,
                        int32_t width, int32_t height) {
    return px >= x && py >= y && px < x + width && py < y + height;
}

static void set_status(const char *text) {
    str_copy(status_text, text, sizeof(status_text));
}

static void append_path(char *destination, size_t capacity,
                        const char *base, const char *name) {
    size_t out = 0;
    if (capacity == 0) return;
    while (base != NULL && base[out] != '\0' && out + 1 < capacity) {
        destination[out] = base[out];
        out++;
    }
    if (out > 1 && destination[out - 1] == '/') out--;
    if (out == 0 || destination[out - 1] != '/') {
        if (out + 1 < capacity) destination[out++] = '/';
    }
    size_t source = 0;
    while (name != NULL && name[source] != '\0' && out + 1 < capacity) {
        destination[out++] = name[source++];
    }
    destination[out] = '\0';
}

static void path_parent(char *path) {
    size_t length = str_len(path);
    if (length <= 1) {
        str_copy(path, "/", PATH_CAPACITY);
        return;
    }
    while (length > 1 && path[length - 1] == '/') length--;
    while (length > 1 && path[length - 1] != '/') length--;
    if (length <= 1) str_copy(path, "/", PATH_CAPACITY);
    else path[length - 1] = '\0';
}

static void clear_selection(void) {
    selected_entry = -1;
    selected_path[0] = '\0';
    preview_name[0] = '\0';
    preview_text[0] = '\0';
    preview_length = 0;
}

static void bring_to_front(int index) {
    if (index < 0 || index >= WM_MAX_WINDOWS || !windows[index].used) return;
    window_t selected = windows[index];
    for (int i = index; i < WM_MAX_WINDOWS - 1; i++) windows[i] = windows[i + 1];
    windows[WM_MAX_WINDOWS - 1] = selected;
    if (dragging == index) dragging = WM_MAX_WINDOWS - 1;
}

static int add_window(const char *title, window_kind_t kind,
                      int32_t x, int32_t y, int32_t width, int32_t height) {
    for (int i = 0; i < WM_MAX_WINDOWS; i++) {
        if (!windows[i].used) {
            windows[i].used = 1;
            windows[i].visible = 1;
            windows[i].x = x;
            windows[i].y = y;
            windows[i].width = width;
            windows[i].height = height;
            windows[i].title = title;
            windows[i].kind = kind;
            return i;
        }
    }
    return -1;
}

static int find_window(window_kind_t kind) {
    for (int i = 0; i < WM_MAX_WINDOWS; i++) {
        if (windows[i].used && windows[i].kind == kind) return i;
    }
    return -1;
}

static void open_window(window_kind_t kind) {
    int index = find_window(kind);
    if (index >= 0) {
        windows[index].visible = 1;
        bring_to_front(index);
    }
}

void wm_open_application(const char *name) {
    if (str_equal(name, "browser")) open_window(WINDOW_BROWSER);
    else if (str_equal(name, "mediaplayer") || str_equal(name, "vlc")) open_window(WINDOW_MEDIA_PLAYER);
    else if (str_equal(name, "imageviewer") || str_equal(name, "images")) open_window(WINDOW_IMAGE_VIEWER);
    else if (str_equal(name, "appcenter") || str_equal(name, "apps")) open_window(WINDOW_APP_CENTER);
    else if (str_equal(name, "files")) open_window(WINDOW_FILES);
    else if (str_equal(name, "terminal")) open_window(WINDOW_TERMINAL);
}

void wm_init(void) {
    for (int i = 0; i < WM_MAX_WINDOWS; i++) windows[i].used = 0;
    dragging = -1;
    previous_buttons = 0;
    shell_init();
    locked = 1;
    login_length = 0;
    login_text[0] = '\0';
    login_error = 0;
    start_menu_open = 0;
    selected_desktop_icon = -1;
    str_copy(current_path, "/", sizeof(current_path));
    file_entry_count = 0;
    selected_entry = -1;
    selected_path[0] = '\0';
    preview_name[0] = '\0';
    preview_text[0] = '\0';
    preview_length = 0;
    clipboard_path[0] = '\0';
    clipboard_cut = 0;
    str_copy(status_text, "READY - RAM FILESYSTEM", sizeof(status_text));
    input_mode = INPUT_NONE;
    input_text[0] = '\0';
    input_length = 0;
    edit_path[0] = '\0';
}

void wm_create_demo_windows(void) {
    add_window("TERMINAL", WINDOW_TERMINAL, 120, 120, 600, 360);
    add_window("FILE MANAGER", WINDOW_FILES, 620, 75, 620, 570);
    add_window("ABOUT ILTD OS", WINDOW_ABOUT, 310, 430, 500, 230);
    add_window("TASK MANAGER", WINDOW_TASKS, 260, 105, 610, 410);
    add_window("ILTD IMAGE VIEWER", WINDOW_IMAGE_VIEWER, 180, 90, 660, 470);
    add_window("ILTD MEDIA PLAYER", WINDOW_MEDIA_PLAYER, 210, 105, 700, 470);
    add_window("ILTD BROWSER", WINDOW_BROWSER, 155, 70, 820, 540);
    add_window("ILTD APP CENTER", WINDOW_APP_CENTER, 260, 100, 680, 460);
}

int wm_is_locked(void) { return locked; }

static void attempt_login(void) {
    if (str_equal(login_text, "iltd")) {
        locked = 0;
        login_error = 0;
        login_length = 0;
        login_text[0] = '\0';
    } else {
        login_error = 1;
        login_length = 0;
        login_text[0] = '\0';
    }
}

static void file_cache_callback(const vfs_info_t *info, void *context) {
    (void)context;
    if (file_entry_count >= FILE_ENTRY_MAX) return;
    file_entry_cache_t *entry = &file_entries[file_entry_count++];
    str_copy(entry->name, info->name, sizeof(entry->name));
    entry->type = info->type;
    entry->size = info->size;
    entry->x = entry->y = entry->width = entry->height = 0;
}

static void refresh_file_cache(void) {
    file_entry_count = 0;
    (void)vfs_list(current_path, file_cache_callback, NULL);
    if (selected_entry >= file_entry_count) clear_selection();
}

static void select_file_entry(int index) {
    if (index < 0 || index >= file_entry_count) return;
    selected_entry = index;
    append_path(selected_path, sizeof(selected_path), current_path, file_entries[index].name);
    str_copy(preview_name, file_entries[index].name, sizeof(preview_name));
    preview_length = 0;
    preview_text[0] = '\0';
    if (file_entries[index].type == VFS_NODE_FILE) {
        if (!vfs_read(selected_path, preview_text, sizeof(preview_text) - 1, &preview_length)) {
            str_copy(preview_text, "UNABLE TO READ FILE", sizeof(preview_text));
            preview_length = str_len(preview_text);
        }
        preview_text[preview_length] = '\0';
    } else {
        str_copy(preview_text, "DIRECTORY\nCLICK OPEN TO ENTER", sizeof(preview_text));
        preview_length = str_len(preview_text);
    }
}

static void open_selected(void) {
    if (selected_entry < 0 || selected_entry >= file_entry_count) {
        set_status("SELECT A FILE OR FOLDER FIRST");
        return;
    }
    if (file_entries[selected_entry].type == VFS_NODE_DIRECTORY) {
        str_copy(current_path, selected_path, sizeof(current_path));
        clear_selection();
        refresh_file_cache();
        set_status("FOLDER OPENED");
    } else {
        select_file_entry(selected_entry);
        set_status("FILE OPENED IN PREVIEW");
    }
}

static void begin_input(input_mode_t mode) {
    input_mode = mode;
    input_length = 0;
    input_text[0] = '\0';
    if (mode == INPUT_RENAME && selected_entry >= 0) {
        str_copy(input_text, file_entries[selected_entry].name, sizeof(input_text));
        input_length = str_len(input_text);
    }
}

static void begin_edit(void) {
    if (selected_entry < 0 || file_entries[selected_entry].type != VFS_NODE_FILE) {
        set_status("SELECT A TEXT FILE FIRST");
        return;
    }
    input_mode = INPUT_EDIT;
    str_copy(edit_path, selected_path, sizeof(edit_path));
    input_length = preview_length;
    if (input_length >= sizeof(input_text)) input_length = sizeof(input_text) - 1;
    for (size_t i = 0; i < input_length; i++) input_text[i] = preview_text[i];
    input_text[input_length] = '\0';
    set_status("EDIT MODE - TYPE, THEN CLICK SAVE");
}

static void finish_name_input(void) {
    char path[PATH_CAPACITY];
    int ok = 0;
    if (input_length == 0) {
        set_status("NAME CANNOT BE EMPTY");
        return;
    }

    if (input_mode == INPUT_NEW_FILE) {
        append_path(path, sizeof(path), current_path, input_text);
        ok = vfs_create(path);
        set_status(ok ? "FILE CREATED" : "CREATE FILE FAILED");
    } else if (input_mode == INPUT_NEW_FOLDER) {
        append_path(path, sizeof(path), current_path, input_text);
        ok = vfs_mkdir(path);
        set_status(ok ? "FOLDER CREATED" : "CREATE FOLDER FAILED");
    } else if (input_mode == INPUT_RENAME) {
        if (selected_entry < 0) {
            set_status("SELECT AN ITEM FIRST");
        } else {
            ok = vfs_rename(selected_path, input_text);
            set_status(ok ? "ITEM RENAMED" : "RENAME FAILED");
        }
    }

    input_mode = INPUT_NONE;
    input_length = 0;
    input_text[0] = '\0';
    clear_selection();
    refresh_file_cache();
}

static void save_edit(void) {
    if (input_mode != INPUT_EDIT) return;
    if (vfs_write(edit_path, input_text, input_length)) {
        set_status("FILE SAVED IN RAM");
    } else {
        set_status("SAVE FAILED");
    }
    input_mode = INPUT_NONE;
    input_length = 0;
    input_text[0] = '\0';
    clear_selection();
    refresh_file_cache();
}

void wm_handle_key(char character) {
    if (locked) {
        if (character == '\n' || character == '\r') attempt_login();
        else if (character == '\b') {
            if (login_length > 0) login_length--;
            login_text[login_length] = '\0';
        } else if (character >= 32 && character <= 126 && login_length + 1 < LOGIN_CAPACITY) {
            login_text[login_length++] = character;
            login_text[login_length] = '\0';
            login_error = 0;
        }
        return;
    }

    if (input_mode != INPUT_NONE) {
        if ((character == '\n' || character == '\r') && input_mode != INPUT_EDIT) {
            finish_name_input();
        } else if (character == '\b') {
            if (input_length > 0) input_length--;
            input_text[input_length] = '\0';
        } else if ((character == '\n' || character == '\r') && input_mode == INPUT_EDIT) {
            if (input_length + 1 < sizeof(input_text)) {
                input_text[input_length++] = '\n';
                input_text[input_length] = '\0';
            }
        } else if (character >= 32 && character <= 126 && input_length + 1 < sizeof(input_text)) {
            input_text[input_length++] = character;
            input_text[input_length] = '\0';
        }
        return;
    }

    shell_handle_key(character);
}

static void delete_selected(void) {
    if (selected_entry < 0) {
        set_status("SELECT AN ITEM FIRST");
        return;
    }
    if (vfs_delete(selected_path)) set_status("ITEM DELETED");
    else set_status("DELETE FAILED");
    clear_selection();
    refresh_file_cache();
}

static void copy_selected(int cut) {
    if (selected_entry < 0) {
        set_status("SELECT AN ITEM FIRST");
        return;
    }
    str_copy(clipboard_path, selected_path, sizeof(clipboard_path));
    clipboard_cut = cut;
    set_status(cut ? "CUT: CHOOSE FOLDER AND PASTE" : "COPIED: CHOOSE FOLDER AND PASTE");
}

static void paste_clipboard(void) {
    if (clipboard_path[0] == '\0') {
        set_status("CLIPBOARD IS EMPTY");
        return;
    }
    int ok = clipboard_cut ? vfs_move(clipboard_path, current_path)
                           : vfs_copy(clipboard_path, current_path);
    if (ok) {
        set_status(clipboard_cut ? "ITEM MOVED" : "ITEM COPIED");
        if (clipboard_cut) clipboard_path[0] = '\0';
    } else {
        set_status("PASTE FAILED OR NAME EXISTS");
    }
    clipboard_cut = 0;
    clear_selection();
    refresh_file_cache();
}

static void handle_file_toolbar(window_t *window, int32_t mx, int32_t my) {
    int32_t x = window->x + 12;
    int32_t y = window->y + 73;
    const int32_t button_width = 54;
    const int32_t gap = 4;
    int action = -1;

    for (int i = 0; i < 9; i++) {
        if (point_inside(mx, my, x + i * (button_width + gap), y, button_width, 23)) {
            action = i;
            break;
        }
    }

    switch (action) {
        case 0: open_selected(); break;
        case 1: begin_input(INPUT_NEW_FILE); break;
        case 2: begin_input(INPUT_NEW_FOLDER); break;
        case 3:
            if (selected_entry >= 0) begin_input(INPUT_RENAME);
            else set_status("SELECT AN ITEM FIRST");
            break;
        case 4: delete_selected(); break;
        case 5: copy_selected(0); break;
        case 6: copy_selected(1); break;
        case 7: paste_clipboard(); break;
        case 8:
            if (input_mode == INPUT_EDIT) save_edit();
            else begin_edit();
            break;
        default: break;
    }
}

static void handle_desktop_click(int32_t mx, int32_t my) {
    if (point_inside(mx, my, 30, 110, 88, 82)) {
        selected_desktop_icon = 0;
        open_window(WINDOW_FILES);
    } else if (point_inside(mx, my, 30, 205, 88, 82)) {
        selected_desktop_icon = 1;
        open_window(WINDOW_TERMINAL);
    } else if (point_inside(mx, my, 30, 300, 88, 82)) {
        selected_desktop_icon = 2;
        open_window(WINDOW_ABOUT);
    } else if (point_inside(mx, my, 30, 395, 88, 82)) {
        selected_desktop_icon = 3;
        open_window(WINDOW_TASKS);
    } else if (point_inside(mx, my, 130, 110, 88, 82)) {
        selected_desktop_icon = 4;
        open_window(WINDOW_BROWSER);
    } else if (point_inside(mx, my, 130, 205, 88, 82)) {
        selected_desktop_icon = 5;
        open_window(WINDOW_MEDIA_PLAYER);
    } else if (point_inside(mx, my, 130, 300, 88, 82)) {
        selected_desktop_icon = 6;
        open_window(WINDOW_IMAGE_VIEWER);
    } else if (point_inside(mx, my, 130, 395, 88, 82)) {
        selected_desktop_icon = 7;
        open_window(WINDOW_APP_CENTER);
    } else selected_desktop_icon = -1;
}

void wm_update(void) {
    int32_t mx = mouse_x();
    int32_t my = mouse_y();
    uint8_t buttons = mouse_buttons();
    int left_pressed = (buttons & 1U) && !(previous_buttons & 1U);
    int left_released = !(buttons & 1U) && (previous_buttons & 1U);

    if (locked) {
        if (left_pressed) {
            int32_t box_x = (int32_t)gfx_width() / 2 - 180;
            int32_t box_y = (int32_t)gfx_height() / 2 - 80;
            if (point_inside(mx, my, box_x + 40, box_y + 126, 280, 38)) attempt_login();
        }
        previous_buttons = buttons;
        return;
    }

    if (left_pressed) {
        int32_t height = (int32_t)gfx_height();
        if (point_inside(mx, my, 10, height - 38, 96, 30)) {
            start_menu_open = !start_menu_open;
            previous_buttons = buttons;
            return;
        }

        if (start_menu_open) {
            int32_t menu_y = height - 44 - 190;
            if (point_inside(mx, my, 18, menu_y + 45, 220, 38)) {
                open_window(WINDOW_FILES);
                start_menu_open = 0;
            } else if (point_inside(mx, my, 18, menu_y + 88, 220, 38)) {
                open_window(WINDOW_TERMINAL);
                start_menu_open = 0;
            } else if (point_inside(mx, my, 18, menu_y + 131, 220, 38)) {
                locked = 1;
                login_text[0] = '\0';
                login_length = 0;
                start_menu_open = 0;
            } else if (!point_inside(mx, my, 10, menu_y, 240, 190)) start_menu_open = 0;
            previous_buttons = buttons;
            return;
        }

        int hit_window = 0;
        for (int i = WM_MAX_WINDOWS - 1; i >= 0; i--) {
            window_t *window = &windows[i];
            if (!window->used || !window->visible ||
                !point_inside(mx, my, window->x, window->y, window->width, window->height)) continue;
            hit_window = 1;

            if (point_inside(mx, my, window->x + window->width - 25, window->y + 5, 18, 18)) {
                window->visible = 0;
                break;
            }

            if (window->kind == WINDOW_FILES) {
                if (point_inside(mx, my, window->x + 14, window->y + 38, 54, 24)) {
                    path_parent(current_path);
                    clear_selection();
                    refresh_file_cache();
                    set_status("MOVED TO PARENT FOLDER");
                    break;
                }
                if (point_inside(mx, my, window->x + 12, window->y + 73,
                                 window->width - 24, 23)) {
                    handle_file_toolbar(window, mx, my);
                    break;
                }
                for (int entry_index = 0; entry_index < file_entry_count; entry_index++) {
                    file_entry_cache_t *entry = &file_entries[entry_index];
                    if (point_inside(mx, my, entry->x, entry->y, entry->width, entry->height)) {
                        select_file_entry(entry_index);
                        set_status("ITEM SELECTED - USE TOOLBAR");
                        break;
                    }
                }
            }

            if (window->kind == WINDOW_MEDIA_PLAYER) {
                int32_t by = window->y + window->height - 58;
                if (point_inside(mx, my, window->x + 300, by, 70, 30)) media_playing = !media_playing;
                else if (point_inside(mx, my, window->x + 380, by, 70, 30)) { media_playing = 0; media_position = 0; }
                else if (point_inside(mx, my, window->x + 30, by, 240, 24)) {
                    media_position = (mx - (window->x + 30)) * 100 / 240;
                    if (media_position < 0) media_position = 0;
                    if (media_position > 100) media_position = 100;
                }
            } else if (window->kind == WINDOW_IMAGE_VIEWER) {
                int32_t by = window->y + 40;
                if (point_inside(mx, my, window->x + 20, by, 70, 26) && image_zoom > 25) image_zoom -= 25;
                else if (point_inside(mx, my, window->x + 100, by, 70, 26) && image_zoom < 300) image_zoom += 25;
                else if (point_inside(mx, my, window->x + 180, by, 90, 26)) image_zoom = 100;
            } else if (window->kind == WINDOW_BROWSER) {
                int32_t by = window->y + 40;
                if (point_inside(mx, my, window->x + 18, by, 45, 26) && browser_page > 0) browser_page--;
                else if (point_inside(mx, my, window->x + 68, by, 45, 26) && browser_page < 2) browser_page++;
                else if (point_inside(mx, my, window->x + 118, by, 60, 26)) browser_page = 0;
                else if (point_inside(mx, my, window->x + 190, by, window->width - 210, 26)) browser_page = (browser_page + 1) % 3;
            } else if (window->kind == WINDOW_APP_CENTER) {
                int32_t row = (my - (window->y + 92)) / 70;
                if (row == 0) open_window(WINDOW_BROWSER);
                else if (row == 1) open_window(WINDOW_MEDIA_PLAYER);
                else if (row == 2) open_window(WINDOW_IMAGE_VIEWER);
            }

            if (point_inside(mx, my, window->x, window->y, window->width, WM_TITLE_HEIGHT)) {
                bring_to_front(i);
                dragging = WM_MAX_WINDOWS - 1;
                drag_offset_x = mx - windows[dragging].x;
                drag_offset_y = my - windows[dragging].y;
            } else bring_to_front(i);
            break;
        }
        if (!hit_window) handle_desktop_click(mx, my);
    }

    if (dragging >= 0 && (buttons & 1U)) {
        window_t *window = &windows[dragging];
        window->x = mx - drag_offset_x;
        window->y = my - drag_offset_y;
        if (window->x < 0) window->x = 0;
        if (window->y < 0) window->y = 0;
        if (window->x + window->width > (int32_t)gfx_width())
            window->x = (int32_t)gfx_width() - window->width;
        if (window->y + window->height > (int32_t)gfx_height() - 44)
            window->y = (int32_t)gfx_height() - 44 - window->height;
    }

    if (left_released) dragging = -1;
    previous_buttons = buttons;
}

static void render_lock_screen(void) {
    uint32_t width = gfx_width();
    uint32_t height = gfx_height();
    for (uint32_t y = 0; y < height; y += 16) {
        uint8_t blue = (uint8_t)(35U + (y * 90U / (height == 0 ? 1U : height)));
        gfx_fill_rect(0, (int32_t)y, (int32_t)width, 16, gfx_rgb(4, 18, blue));
    }
    int32_t center_x = (int32_t)width / 2;
    int32_t box_x = center_x - 180;
    int32_t box_y = (int32_t)height / 2 - 80;
    gfx_draw_text(center_x - 90, 105, "ILTD OS", gfx_rgb(105,230,255), 4);
    gfx_draw_text(center_x - 80, 150, "LOCK SCREEN", gfx_rgb(220,235,250), 2);
    gfx_fill_rect(box_x, box_y, 360, 180, gfx_rgb(12,28,48));
    gfx_draw_rect(box_x, box_y, 360, 180, gfx_rgb(70,200,245));
    gfx_draw_text(box_x + 120, box_y + 20, "DEVELOPER", gfx_rgb(235,245,255), 2);
    gfx_draw_text(box_x + 38, box_y + 58, "PASSWORD", gfx_rgb(175,205,225), 1);
    gfx_fill_rect(box_x + 38, box_y + 76, 284, 34, gfx_rgb(5,13,24));
    gfx_draw_rect(box_x + 38, box_y + 76, 284, 34,
                  login_error ? gfx_rgb(245,75,85) : gfx_rgb(80,180,230));
    int32_t dot_x = box_x + 50;
    for (size_t i = 0; i < login_length && i < 25; i++) {
        gfx_fill_rect(dot_x, box_y + 90, 6, 6, gfx_rgb(235,245,255));
        dot_x += 10;
    }
    gfx_fill_rect(box_x + 40, box_y + 126, 280, 38, gfx_rgb(20,115,170));
    gfx_draw_text(box_x + 148, box_y + 139, "LOGIN", gfx_rgb(255,255,255), 1);
    gfx_draw_text(box_x + 75, box_y + 168,
                  login_error ? "WRONG PASSWORD - TRY ILTD" : "PASSWORD FOR PREVIEW: ILTD",
                  login_error ? gfx_rgb(255,100,110) : gfx_rgb(145,185,210), 1);
    gfx_draw_cursor(mouse_x(), mouse_y(), gfx_rgb(255,255,255), gfx_rgb(0,0,0));
}

static void render_terminal(window_t *window) {
    uint32_t foreground = gfx_rgb(130,255,170);
    gfx_draw_text(window->x + 14, window->y + 42, "ILTD OS TERMINAL", foreground, 2);
    gfx_draw_text(window->x + 14, window->y + 68, "> TYPE HERE:", foreground, 1);
    int32_t x = window->x + 14;
    int32_t y = window->y + 88;
    const char *terminal_text = shell_buffer();
    size_t terminal_length = shell_length();
    size_t start = 0;
    size_t lines = 0;
    for (size_t i = terminal_length; i > 0; i--) {
        if (terminal_text[i - 1] == '\n' && ++lines >= 19) { start = i; break; }
    }
    for (size_t i = start; i < terminal_length; i++) {
        char character = terminal_text[i];
        if (character == '\n' || x + 12 > window->x + window->width - 14) {
            x = window->x + 14;
            y += 12;
            if (character == '\n') continue;
        }
        if (y > window->y + window->height - 18) break;
        gfx_draw_char(x, y, character, foreground, 1);
        x += 7;
    }
    gfx_fill_rect(x, y + 8, 6, 2, foreground);
}

static void render_file_preview(window_t *window, int32_t panel_x, int32_t panel_y,
                                int32_t panel_width, int32_t panel_height) {
    (void)window;
    gfx_fill_rect(panel_x, panel_y, panel_width, panel_height, gfx_rgb(7,16,27));
    gfx_draw_rect(panel_x, panel_y, panel_width, panel_height, gfx_rgb(45,80,105));
    if (preview_name[0] == '\0') {
        gfx_draw_text(panel_x + 12, panel_y + 14, "SELECT AN ITEM",
                      gfx_rgb(130,160,180), 1);
        return;
    }
    gfx_draw_text(panel_x + 12, panel_y + 12, preview_name, gfx_rgb(90,220,255), 1);
    gfx_draw_line(panel_x + 10, panel_y + 29, panel_x + panel_width - 10,
                  panel_y + 29, gfx_rgb(45,80,105));
    const char *text = input_mode == INPUT_EDIT ? input_text : preview_text;
    size_t length = input_mode == INPUT_EDIT ? input_length : preview_length;
    int32_t x = panel_x + 12;
    int32_t y = panel_y + 42;
    for (size_t i = 0; i < length; i++) {
        char character = text[i];
        if (character == '\n' || x + 8 > panel_x + panel_width - 10) {
            x = panel_x + 12;
            y += 11;
            if (character == '\n') continue;
        }
        if (y + 8 > panel_y + panel_height - 8) break;
        gfx_draw_char(x, y, character, gfx_rgb(220,232,240), 1);
        x += 7;
    }
    if (input_mode == INPUT_EDIT) gfx_fill_rect(x, y + 8, 6, 2, gfx_rgb(130,255,170));
}

static void draw_toolbar_button(int32_t x, int32_t y, const char *label) {
    gfx_fill_rect(x, y, 54, 23, gfx_rgb(22,75,110));
    gfx_draw_rect(x, y, 54, 23, gfx_rgb(70,155,200));
    gfx_draw_text(x + 5, y + 8, label, gfx_rgb(245,248,255), 1);
}

static void render_files(window_t *window) {
    refresh_file_cache();
    gfx_fill_rect(window->x + 10, window->y + 36,
                  window->width - 20, 32, gfx_rgb(8,20,34));
    gfx_fill_rect(window->x + 14, window->y + 40, 54, 24, gfx_rgb(22,75,110));
    gfx_draw_text(window->x + 27, window->y + 48, "BACK", gfx_rgb(245,248,255), 1);
    gfx_draw_text(window->x + 82, window->y + 48, current_path, gfx_rgb(115,215,255), 1);

    const char *labels[9] = {"OPEN", "NEW", "FOLDER", "RENAME", "DELETE", "COPY", "CUT", "PASTE", "EDIT"};
    int32_t toolbar_x = window->x + 12;
    int32_t toolbar_y = window->y + 73;
    for (int i = 0; i < 9; i++) draw_toolbar_button(toolbar_x + i * 58, toolbar_y, labels[i]);

    int32_t list_x = window->x + 12;
    int32_t list_y = window->y + 104;
    int32_t list_width = 245;
    int32_t list_height = window->height - 144;
    gfx_fill_rect(list_x, list_y, list_width, list_height, gfx_rgb(9,20,33));
    gfx_draw_rect(list_x, list_y, list_width, list_height, gfx_rgb(45,80,105));

    int32_t row_y = list_y + 8;
    for (int i = 0; i < file_entry_count; i++) {
        file_entry_cache_t *entry = &file_entries[i];
        entry->x = list_x + 5;
        entry->y = row_y - 3;
        entry->width = list_width - 10;
        entry->height = 24;
        if (i == selected_entry) gfx_fill_rect(entry->x, entry->y, entry->width, entry->height, gfx_rgb(24,75,110));
        if (entry->type == VFS_NODE_DIRECTORY) {
            gfx_fill_rect(list_x + 10, row_y + 2, 15, 11, gfx_rgb(255,205,70));
            gfx_fill_rect(list_x + 12, row_y, 8, 4, gfx_rgb(255,225,100));
        } else {
            gfx_fill_rect(list_x + 11, row_y, 13, 16, gfx_rgb(225,235,245));
            gfx_fill_rect(list_x + 20, row_y, 4, 4, gfx_rgb(150,180,205));
        }
        gfx_draw_text(list_x + 34, row_y + 3, entry->name, gfx_rgb(230,238,245), 1);
        row_y += 25;
        if (row_y + 24 > list_y + list_height) break;
    }

    render_file_preview(window, window->x + 268, list_y,
                        window->width - 280, list_height);
    gfx_draw_text(window->x + 14, window->y + window->height - 25,
                  status_text, gfx_rgb(130,255,170), 1);

    if (input_mode != INPUT_NONE && input_mode != INPUT_EDIT) {
        int32_t dialog_x = window->x + 130;
        int32_t dialog_y = window->y + 180;
        gfx_fill_rect(dialog_x, dialog_y, 360, 110, gfx_rgb(12,27,43));
        gfx_draw_rect(dialog_x, dialog_y, 360, 110, gfx_rgb(80,210,255));
        const char *title = input_mode == INPUT_NEW_FILE ? "NEW FILE NAME" :
                            input_mode == INPUT_NEW_FOLDER ? "NEW FOLDER NAME" : "RENAME ITEM";
        gfx_draw_text(dialog_x + 16, dialog_y + 14, title, gfx_rgb(100,225,255), 1);
        gfx_fill_rect(dialog_x + 16, dialog_y + 42, 328, 30, gfx_rgb(5,13,24));
        gfx_draw_rect(dialog_x + 16, dialog_y + 42, 328, 30, gfx_rgb(70,155,200));
        gfx_draw_text(dialog_x + 24, dialog_y + 53, input_text, gfx_rgb(245,248,255), 1);
        gfx_draw_text(dialog_x + 16, dialog_y + 84, "PRESS ENTER TO CONFIRM", gfx_rgb(170,200,220), 1);
    }
}

static void render_about(window_t *window) {
    uint32_t white = gfx_rgb(235,240,250);
    uint32_t accent = gfx_rgb(80,210,255);
    gfx_draw_text(window->x + 20, window->y + 48, "ILTD OS", accent, 3);
    gfx_draw_text(window->x + 20, window->y + 82, "CUSTOM X86 64 OPERATING SYSTEM", white, 1);
    gfx_draw_text(window->x + 20, window->y + 104, "STEPS 18-22: TASKS USER AUDIO NET GUI", white, 1);
    gfx_draw_text(window->x + 20, window->y + 132, "JARVIS BOOT SEQUENCE RESTORED", accent, 1);
    gfx_draw_text(window->x + 20, window->y + 156, "FAT32 PERSISTENCE + RTL8139 DISCOVERY", white, 1);
}


static void render_tasks(window_t *window) {
    task_info_t tasks[SCHED_MAX_TASKS];
    size_t count = scheduler_snapshot(tasks, SCHED_MAX_TASKS);
    uint32_t white = gfx_rgb(230,240,248);
    uint32_t accent = gfx_rgb(90,220,255);
    gfx_draw_text(window->x + 18, window->y + 45, "PID  STATE  RING  TICKS     NAME", accent, 1);
    gfx_draw_line(window->x + 15, window->y + 62, window->x + window->width - 15,
                  window->y + 62, gfx_rgb(55,95,125));
    int32_t y = window->y + 78;
    for (size_t i = 0; i < count; i++) {
        char pid[12]; char ticks[24]; size_t pn=0,tn=0; uint32_t pv=tasks[i].pid; uint64_t tv=tasks[i].runtime_ticks;
        if (!pv) pid[pn++]='0'; while(pv&&pn<11){pid[pn++]=(char)('0'+pv%10);pv/=10;} for(size_t a=0;a<pn/2;a++){char c=pid[a];pid[a]=pid[pn-1-a];pid[pn-1-a]=c;} pid[pn]=0;
        if (!tv) ticks[tn++]='0'; while(tv&&tn<23){ticks[tn++]=(char)('0'+tv%10);tv/=10;} for(size_t a=0;a<tn/2;a++){char c=ticks[a];ticks[a]=ticks[tn-1-a];ticks[tn-1-a]=c;} ticks[tn]=0;
        gfx_draw_text(window->x + 18, y, pid, white, 1);
        gfx_draw_text(window->x + 70, y, scheduler_state_name(tasks[i].state), tasks[i].state==TASK_RUNNING?gfx_rgb(130,255,170):white, 1);
        gfx_draw_text(window->x + 145, y, tasks[i].privilege==3?"3":"0", white, 1);
        gfx_draw_text(window->x + 205, y, ticks, white, 1);
        gfx_draw_text(window->x + 330, y, tasks[i].name, white, 1);
        y += 22;
    }
    gfx_draw_text(window->x + 18, window->y + window->height - 50, "HEAP USED:", accent, 1);
    (void)network_present();
    gfx_draw_text(window->x + 125, window->y + window->height - 50, "LIVE SCHEDULER VIEW", white, 1);
    gfx_draw_text(window->x + 18, window->y + window->height - 27, "Use terminal: ps | kill PID | netinfo", gfx_rgb(160,195,215), 1);
}


static void button(int32_t x, int32_t y, int32_t w, int32_t h, const char *label) {
    gfx_fill_rect(x, y, w, h, gfx_rgb(22,75,110));
    gfx_draw_rect(x, y, w, h, gfx_rgb(70,155,200));
    gfx_draw_text(x + 8, y + h/2 - 4, label, gfx_rgb(245,248,255), 1);
}

static void render_image_viewer(window_t *window) {
    button(window->x + 20, window->y + 40, 70, 26, "ZOOM-");
    button(window->x + 100, window->y + 40, 70, 26, "ZOOM+");
    button(window->x + 180, window->y + 40, 90, 26, "FIT");
    gfx_draw_text(window->x + 290, window->y + 49, "BOOT.BMP", gfx_rgb(120,220,255), 1);
    int32_t px = window->x + 25, py = window->y + 82;
    int32_t pw = window->width - 50, ph = window->height - 125;
    gfx_fill_rect(px, py, pw, ph, gfx_rgb(4,8,13));
    gfx_draw_rect(px, py, pw, ph, gfx_rgb(55,95,125));
    int32_t cx = px + pw/2, cy = py + ph/2;
    int32_t size = (ph < pw ? ph : pw) * image_zoom / 180;
    if (size > ph - 30) size = ph - 30;
    if (size > pw - 30) size = pw - 30;
    gfx_fill_rect(cx-size/2, cy-size/2, size, size, gfx_rgb(3,28,44));
    gfx_draw_rect(cx-size/2, cy-size/2, size, size, gfx_rgb(65,225,255));
    for (int r = size/8; r < size/2; r += size/8) {
        gfx_draw_rect(cx-r, cy-r, r*2, r*2, gfx_rgb(0,110+(r%100),180));
    }
    gfx_draw_text(cx-58, cy-10, "ILTD IMAGE", gfx_rgb(210,250,255), 2);
    gfx_draw_text(window->x + 24, window->y + window->height - 28, "BMP VIEWER  |  ZOOM CONTROL ACTIVE", gfx_rgb(130,255,170), 1);
}

static void render_media_player(window_t *window) {
    int32_t vx = window->x + 24, vy = window->y + 45;
    int32_t vw = window->width - 48, vh = window->height - 135;
    gfx_fill_rect(vx, vy, vw, vh, gfx_rgb(2,5,8));
    gfx_draw_rect(vx, vy, vw, vh, gfx_rgb(55,95,125));
    int32_t cx=vx+vw/2, cy=vy+vh/2;
    gfx_draw_text(cx-112, cy-38, "ILTD MEDIA PLAYER", gfx_rgb(90,225,255), 2);
    gfx_draw_text(cx-92, cy, media_playing ? "PLAYING DEMO STREAM" : "READY - OPEN MEDIA", gfx_rgb(230,240,248), 1);
    if (media_playing) {
        for (int i=0;i<24;i++) {
            int h=(i*17 + media_position*3)%70 + 8;
            gfx_fill_rect(vx+45+i*22, vy+vh-h-18, 10, h, gfx_rgb(0,150+(i%5)*18,210));
        }
    }
    int32_t by=window->y+window->height-58;
    gfx_fill_rect(window->x+30,by,240,24,gfx_rgb(8,20,34));
    gfx_fill_rect(window->x+32,by+2,236*media_position/100,20,gfx_rgb(0,185,220));
    gfx_draw_rect(window->x+30,by,240,24,gfx_rgb(70,155,200));
    button(window->x+300,by,70,30,media_playing?"PAUSE":"PLAY");
    button(window->x+380,by,70,30,"STOP");
    gfx_draw_text(window->x+480,by+10,"VOL 75%",gfx_rgb(230,240,248),1);
}

static void render_browser(window_t *window) {
    int32_t by=window->y+40;
    button(window->x+18,by,45,26,"<");
    button(window->x+68,by,45,26,">");
    button(window->x+118,by,60,26,"HOME");
    gfx_fill_rect(window->x+190,by,window->width-210,26,gfx_rgb(245,248,252));
    gfx_draw_rect(window->x+190,by,window->width-210,26,gfx_rgb(70,155,200));
    const char *urls[3]={"iltd://home","iltd://about","http://example.local"};
    gfx_draw_text(window->x+200,by+9,urls[browser_page],gfx_rgb(15,35,50),1);
    int32_t px=window->x+18, py=window->y+78, pw=window->width-36, ph=window->height-96;
    gfx_fill_rect(px,py,pw,ph,gfx_rgb(238,244,248));
    if(browser_page==0){
        gfx_draw_text(px+34,py+38,"ILTD BROWSER",gfx_rgb(15,95,145),3);
        gfx_draw_text(px+34,py+88,"A browser built for ILTD OS",gfx_rgb(25,45,60),1);
        gfx_fill_rect(px+34,py+125,pw-68,44,gfx_rgb(255,255,255));
        gfx_draw_rect(px+34,py+125,pw-68,44,gfx_rgb(90,150,185));
        gfx_draw_text(px+52,py+142,"Search the ILTD local network...",gfx_rgb(95,110,120),1);
        gfx_draw_text(px+34,py+205,"QUICK LINKS",gfx_rgb(15,95,145),2);
        gfx_draw_text(px+34,py+242,"[1] SYSTEM STATUS   [2] DOCUMENTS   [3] APPS",gfx_rgb(30,55,70),1);
    }else if(browser_page==1){
        gfx_draw_text(px+34,py+38,"ABOUT ILTD WEB",gfx_rgb(15,95,145),3);
        gfx_draw_text(px+34,py+92,"This first browser renders native local pages.",gfx_rgb(30,55,70),1);
        gfx_draw_text(px+34,py+118,"Next milestones: TCP, DNS, HTTP, HTML and TLS.",gfx_rgb(30,55,70),1);
    }else{
        gfx_draw_text(px+34,py+38,"EXAMPLE.LOCAL",gfx_rgb(15,95,145),3);
        gfx_draw_text(px+34,py+92,"HTTP DEMO PAGE",gfx_rgb(30,55,70),2);
        gfx_draw_text(px+34,py+130,"Network card detected. Full TCP/IP stack pending.",gfx_rgb(30,55,70),1);
    }
}

static void render_app_center(window_t *window) {
    gfx_draw_text(window->x+22,window->y+48,"INSTALLED APPLICATIONS",gfx_rgb(90,225,255),2);
    const char *names[3]={"ILTD BROWSER","ILTD MEDIA PLAYER","ILTD IMAGE VIEWER"};
    const char *desc[3]={"LOCAL WEB EXPERIENCE","VLC-STYLE MEDIA INTERFACE","BMP IMAGE VIEWER"};
    for(int i=0;i<3;i++){
        int32_t y=window->y+88+i*70;
        gfx_fill_rect(window->x+22,y,window->width-44,56,gfx_rgb(8,20,34));
        gfx_draw_rect(window->x+22,y,window->width-44,56,gfx_rgb(45,100,135));
        gfx_fill_rect(window->x+34,y+10,36,36,gfx_rgb(20,105,150));
        gfx_draw_text(window->x+48,y+23,"A",gfx_rgb(255,255,255),1);
        gfx_draw_text(window->x+86,y+12,names[i],gfx_rgb(235,245,250),1);
        gfx_draw_text(window->x+86,y+33,desc[i],gfx_rgb(145,185,210),1);
        button(window->x+window->width-112,y+14,72,28,"OPEN");
    }
    gfx_draw_text(window->x+22,window->y+window->height-38,"ILTD PACKAGE SYSTEM: NATIVE APPS REGISTERED",gfx_rgb(130,255,170),1);
}

static void render_window(window_t *window, int focused) {
    if (!window->visible) return;
    uint32_t border = focused ? gfx_rgb(80,210,255) : gfx_rgb(80,100,125);
    uint32_t title = focused ? gfx_rgb(22,74,110) : gfx_rgb(30,42,58);
    gfx_fill_rect(window->x + 6, window->y + 7, window->width, window->height, gfx_rgb(3,8,16));
    gfx_fill_rect(window->x, window->y, window->width, window->height, gfx_rgb(13,23,37));
    gfx_fill_rect(window->x, window->y, window->width, WM_TITLE_HEIGHT, title);
    gfx_draw_rect(window->x, window->y, window->width, window->height, border);
    gfx_draw_text(window->x + 10, window->y + 8, window->title, gfx_rgb(245,248,255), 1);
    gfx_fill_rect(window->x + window->width - 25, window->y + 5, 18, 18, gfx_rgb(190,55,65));
    gfx_draw_line(window->x + window->width - 21, window->y + 9,
                  window->x + window->width - 11, window->y + 19, gfx_rgb(255,255,255));
    gfx_draw_line(window->x + window->width - 11, window->y + 9,
                  window->x + window->width - 21, window->y + 19, gfx_rgb(255,255,255));
    if (window->kind == WINDOW_TERMINAL) render_terminal(window);
    else if (window->kind == WINDOW_FILES) render_files(window);
    else if (window->kind == WINDOW_TASKS) render_tasks(window);
    else if (window->kind == WINDOW_IMAGE_VIEWER) render_image_viewer(window);
    else if (window->kind == WINDOW_MEDIA_PLAYER) render_media_player(window);
    else if (window->kind == WINDOW_BROWSER) render_browser(window);
    else if (window->kind == WINDOW_APP_CENTER) render_app_center(window);
    else render_about(window);
}

static void render_desktop_icon(int32_t x, int32_t y, const char *label,
                                int icon_kind, int selected) {
    if (selected) gfx_fill_rect(x - 6, y - 5, 88, 78, gfx_rgb(20,75,110));
    if (icon_kind == 0) {
        gfx_fill_rect(x + 10, y + 8, 45, 30, gfx_rgb(250,195,55));
        gfx_fill_rect(x + 13, y + 3, 22, 9, gfx_rgb(255,220,95));
    } else if (icon_kind == 1) {
        gfx_fill_rect(x + 8, y + 2, 50, 38, gfx_rgb(7,15,23));
        gfx_draw_rect(x + 8, y + 2, 50, 38, gfx_rgb(90,220,255));
        gfx_draw_text(x + 15, y + 16, ">_", gfx_rgb(120,255,170), 1);
    } else if (icon_kind == 2) {
        gfx_fill_rect(x + 18, y + 1, 30, 40, gfx_rgb(30,120,175));
        gfx_draw_text(x + 30, y + 14, "I", gfx_rgb(255,255,255), 2);
    } else {
        gfx_fill_rect(x + 7, y + 5, 52, 34, gfx_rgb(18,55,80));
        gfx_draw_line(x + 12,y+31,x+20,y+20,gfx_rgb(90,230,170));
        gfx_draw_line(x + 20,y+20,x+31,y+27,gfx_rgb(90,230,170));
        gfx_draw_line(x + 31,y+27,x+48,y+12,gfx_rgb(90,230,170));
    }
    gfx_draw_text(x, y + 50, label, gfx_rgb(245,248,255), 1);
}

static void render_start_menu(void) {
    int32_t height = (int32_t)gfx_height();
    int32_t menu_y = height - 44 - 190;
    gfx_fill_rect(14, menu_y + 6, 240, 190, gfx_rgb(2,7,14));
    gfx_fill_rect(10, menu_y, 240, 190, gfx_rgb(12,27,43));
    gfx_draw_rect(10, menu_y, 240, 190, gfx_rgb(70,175,225));
    gfx_draw_text(24, menu_y + 18, "ILTD OS", gfx_rgb(100,225,255), 2);
    gfx_fill_rect(18, menu_y + 45, 220, 38, gfx_rgb(20,65,95));
    gfx_draw_text(34, menu_y + 59, "FILE MANAGER", gfx_rgb(245,248,255), 1);
    gfx_fill_rect(18, menu_y + 88, 220, 38, gfx_rgb(20,65,95));
    gfx_draw_text(34, menu_y + 102, "TERMINAL", gfx_rgb(245,248,255), 1);
    gfx_fill_rect(18, menu_y + 131, 220, 38, gfx_rgb(105,45,55));
    gfx_draw_text(34, menu_y + 145, "LOCK SESSION", gfx_rgb(245,248,255), 1);
}

void wm_render(void) {
    if (locked) {
        render_lock_screen();
        return;
    }
    uint32_t width = gfx_width();
    uint32_t height = gfx_height();
    gfx_clear(gfx_rgb(5,17,31));
    for (uint32_t y = 0; y < height - 44; y += 20) {
        uint32_t shade = 18U + (y * 34U / (height == 0 ? 1U : height));
        gfx_fill_rect(0, (int32_t)y, (int32_t)width, 20,
                      gfx_rgb(4, (uint8_t)shade, (uint8_t)(shade + 26U)));
    }
    gfx_draw_text(28, 26, "ILTD OS", gfx_rgb(100,220,255), 3);
    gfx_draw_text(30, 58, "DEVELOPER DESKTOP", gfx_rgb(195,215,230), 1);
    render_desktop_icon(36, 115, "FILES", 0, selected_desktop_icon == 0);
    render_desktop_icon(36, 210, "TERMINAL", 1, selected_desktop_icon == 1);
    render_desktop_icon(36, 305, "ABOUT", 2, selected_desktop_icon == 2);
    render_desktop_icon(36, 400, "TASKS", 3, selected_desktop_icon == 3);
    render_desktop_icon(136, 115, "BROWSER", 2, selected_desktop_icon == 4);
    render_desktop_icon(136, 210, "MEDIA", 3, selected_desktop_icon == 5);
    render_desktop_icon(136, 305, "IMAGES", 0, selected_desktop_icon == 6);
    render_desktop_icon(136, 400, "APP CTR", 1, selected_desktop_icon == 7);
    for (int i = 0; i < WM_MAX_WINDOWS; i++) {
        if (windows[i].used) render_window(&windows[i], i == WM_MAX_WINDOWS - 1);
    }
    gfx_fill_rect(0, (int32_t)height - 44, (int32_t)width, 44, gfx_rgb(8,15,25));
    gfx_fill_rect(10, (int32_t)height - 38, 96, 30, gfx_rgb(20,105,150));
    gfx_draw_text(28, (int32_t)height - 27, "START", gfx_rgb(255,255,255), 1);
    gfx_draw_text((int32_t)width - 230, (int32_t)height - 27,
                  "RAM FILE OPS ONLINE", gfx_rgb(130,255,170), 1);
    if (start_menu_open) render_start_menu();
    gfx_draw_cursor(mouse_x(), mouse_y(), gfx_rgb(255,255,255), gfx_rgb(0,0,0));
}

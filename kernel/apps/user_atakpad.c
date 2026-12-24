#include <stdint.h>
#include "string.h"
#include "usermode.h"
#include "user_abi.h"

#define USER_CODE __attribute__((section(".user_code")))

#include "user_string.h"

#define strlen user_strlen
#define strncpy user_strncpy
#define memset user_memset

static USER_CODE int atakpad_dequeue_event(user_atakpad_state_t* state, int* out_type, int* out_value) {
    int head;

    if (!state || !out_type || !out_value) return 0;
    if (state->event_head == state->event_tail) return 0;
    head = state->event_head;
    *out_type = state->event_type[head];
    *out_value = state->event_arg[head];
    state->event_head = (head + 1) % USER_GUI_EVENT_QUEUE_CAP;
    return 1;
}

static USER_CODE void atakpad_copy_title_from_path(user_atakpad_state_t* state, const char* path) {
    const char* name = path;

    if (!state || !path || path[0] == '\0') return;
    while (*path) {
        if (*path == '/' && path[1] != '\0') name = path + 1;
        path++;
    }
    strncpy(state->title, name, sizeof(state->title) - 1U);
    state->title[sizeof(state->title) - 1U] = '\0';
}

static USER_CODE void atakpad_open_new(user_atakpad_state_t* state) {
    if (!state) return;
    state->save_state = 0;
    state->path[0] = '\0';
    state->request_path[0] = '\0';
    state->content[0] = '\0';
    strncpy(state->title, "adsiz.txt", sizeof(state->title) - 1U);
    state->title[sizeof(state->title) - 1U] = '\0';
    state->dirty = 1;
}

static USER_CODE void atakpad_open_path(user_atakpad_state_t* state) {
    if (!state || state->request_path[0] == '\0') return;
    strncpy(state->path, state->request_path, sizeof(state->path) - 1U);
    state->path[sizeof(state->path) - 1U] = '\0';
    disk_fs_node_t node;
    state->save_state = 0;
    if (user_fs_get_node_info(user_fs_find_node(state->path), &node)!=0 ||
        node.size>=sizeof(state->content) ||
        user_fs_read(state->path, state->content, sizeof(state->content)) != 0) {
        state->save_state = -2;
        state->content[0] = '\0';
    }
    atakpad_copy_title_from_path(state, state->path);
    state->request_path[0] = '\0';
    state->dirty = 1;
}

static USER_CODE void atakpad_save(user_atakpad_state_t* state) {
    const char* target;

    if (!state) return;
    target = state->path[0] != '\0' ? state->path : state->title;
    if (!target || target[0] == '\0') return;
    if (state->save_state == -2) return;
    if (!state->path[0] && user_fs_find_node(target)>=0) {
        /* A fresh note must not overwrite a previous unnamed document. */
        for (int i=1; i<=99; i++) {
            strncpy(state->title,"Not00.txt",sizeof(state->title)-1);
            state->title[3]='0'+i/10;
            state->title[4]='0'+i%10;
            if (user_fs_find_node(target)<0) break;
        }
        if (user_fs_find_node(target)>=0) {
            state->save_state=-1;
            state->dirty=1;
            return;
        }
    }
    state->save_state = user_fs_write(target, state->content)==0 ? 1 : -1;
    if (state->save_state == 1 && state->path[0] == '\0') {
        strncpy(state->path, target, sizeof(state->path) - 1U);
        state->path[sizeof(state->path) - 1U] = '\0';
    }
    state->dirty = 1;
}

static USER_CODE void atakpad_backspace(user_atakpad_state_t* state) {
    uint32_t len;

    if (!state) return;
    len = (uint32_t)strlen(state->content);
    if (len == 0U || state->save_state == -2) return;
    while (--len && (state->content[len]&0xc0)==0x80) {}
    state->content[len] = '\0';
    state->save_state = 0;
    state->dirty = 1;
}

static USER_CODE void atakpad_append_char(user_atakpad_state_t* state, char c) {
    uint32_t len;

    if (!state || c == '\0' || state->save_state == -2) return;
    len = (uint32_t)strlen(state->content);
    if (len + ((unsigned char)c>=192 ? 2U : 1U) >= sizeof(state->content)) return;
    state->save_state = 0;
    state->content[len] = c;
    state->content[len + 1U] = '\0';
    state->dirty = 1;
}

static USER_CODE void atakpad_append_newline(user_atakpad_state_t* state) {
    atakpad_append_char(state, '\n');
}

void USER_CODE user_atakpad_entry_c(user_atakpad_state_t* state) {
    if (!state) return;
    if (state->title[0] == '\0') atakpad_open_new(state);

    for (;;) {
        int event_type;
        int event_value;

        while (atakpad_dequeue_event(state, &event_type, &event_value)) {
            switch (event_type) {
                case USER_ATAKPAD_EVT_CHAR:
                    atakpad_append_char(state, (char)event_value);
                    break;
                case USER_ATAKPAD_EVT_BACKSPACE:
                    atakpad_backspace(state);
                    break;
                case USER_ATAKPAD_EVT_NEWLINE:
                    atakpad_append_newline(state);
                    break;
                case USER_ATAKPAD_EVT_SAVE:
                    atakpad_save(state);
                    break;
                case USER_ATAKPAD_EVT_OPEN_NEW:
                    atakpad_open_new(state);
                    break;
                case USER_ATAKPAD_EVT_OPEN_PATH:
                    atakpad_open_path(state);
                    break;
                default:
                    break;
            }
        }
        user_yield();
    }
}

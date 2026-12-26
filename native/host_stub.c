#include "bloodedit_bridge.h"

#include <string.h>

uint64_t bloodedit_host_create(const uint8_t *title_ptr, size_t title_len, int32_t width, int32_t height) {
    (void)title_ptr;
    (void)title_len;
    (void)width;
    (void)height;
    return 0;
}

void bloodedit_host_destroy(uint64_t handle) {
    (void)handle;
}

uint32_t bloodedit_host_caps(uint64_t handle) {
    (void)handle;
    return 0;
}

int32_t bloodedit_host_wait_event(uint64_t handle, BloodEditHostEvent *out_ev) {
    (void)handle;
    if (out_ev != NULL) {
        memset(out_ev, 0, sizeof(*out_ev));
        out_ev->kind = BE_EV_QUIT;
    }
    return 0;
}

void bloodedit_host_set_title(uint64_t handle, const uint8_t *ptr, size_t len) {
    (void)handle;
    (void)ptr;
    (void)len;
}

void bloodedit_host_set_status(
    uint64_t handle,
    const uint8_t *p0, size_t l0,
    const uint8_t *p1, size_t l1,
    const uint8_t *p2, size_t l2,
    const uint8_t *p3, size_t l3
) {
    (void)handle;
    (void)p0; (void)l0;
    (void)p1; (void)l1;
    (void)p2; (void)l2;
    (void)p3; (void)l3;
}

int32_t bloodedit_host_set_editor_text(
    uint64_t handle,
    const uint8_t *ptr, size_t len,
    uint64_t sel_start, uint64_t sel_end
) {
    (void)handle;
    (void)ptr;
    (void)len;
    (void)sel_start;
    (void)sel_end;
    return 0;
}

void bloodedit_host_set_selection(uint64_t handle, uint64_t sel_start, uint64_t sel_end) {
    (void)handle;
    (void)sel_start;
    (void)sel_end;
}

uint64_t bloodedit_host_get_editor_text_len(uint64_t handle) {
    (void)handle;
    return 0;
}

uint64_t bloodedit_host_get_editor_text(uint64_t handle, uint8_t *buf, size_t cap) {
    (void)handle;
    (void)buf;
    (void)cap;
    return 0;
}

uint64_t bloodedit_host_get_payload_len(uint64_t handle, uint32_t slot) {
    (void)handle;
    (void)slot;
    return 0;
}

uint64_t bloodedit_host_get_payload(uint64_t handle, uint32_t slot, uint8_t *buf, size_t cap) {
    (void)handle;
    (void)slot;
    (void)buf;
    (void)cap;
    return 0;
}

void bloodedit_host_update_menu_state(
    uint64_t handle,
    int32_t can_undo,
    int32_t can_redo,
    int32_t eol_mode,
    int32_t has_bom,
    int32_t word_wrap,
    int32_t dirty
) {
    (void)handle;
    (void)can_undo;
    (void)can_redo;
    (void)eol_mode;
    (void)has_bom;
    (void)word_wrap;
    (void)dirty;
}

void bloodedit_host_set_word_wrap(uint64_t handle, int32_t enabled) {
    (void)handle;
    (void)enabled;
}

void bloodedit_host_open_find_dialog(uint64_t handle, int32_t replace_mode, const uint8_t *query, size_t qlen) {
    (void)handle;
    (void)replace_mode;
    (void)query;
    (void)qlen;
}

int32_t bloodedit_host_dialog_open_file(uint64_t handle, uint8_t *buf, size_t cap, uint64_t *out_len) {
    (void)handle;
    (void)buf;
    (void)cap;
    if (out_len != NULL) *out_len = 0;
    return 0;
}

int32_t bloodedit_host_dialog_save_file(
    uint64_t handle,
    const uint8_t *def_name, size_t def_len,
    uint8_t *buf, size_t cap,
    uint64_t *out_len
) {
    (void)handle;
    (void)def_name;
    (void)def_len;
    (void)buf;
    (void)cap;
    if (out_len != NULL) *out_len = 0;
    return 0;
}

int32_t bloodedit_host_confirm_discard(
    uint64_t handle,
    const uint8_t *title, size_t tlen,
    const uint8_t *msg, size_t mlen
) {
    (void)handle;
    (void)title;
    (void)tlen;
    (void)msg;
    (void)mlen;
    return BE_CONFIRM_CANCEL;
}

void bloodedit_host_show_message(
    uint64_t handle,
    int32_t is_error,
    const uint8_t *title, size_t tlen,
    const uint8_t *msg, size_t mlen
) {
    (void)handle;
    (void)is_error;
    (void)title;
    (void)tlen;
    (void)msg;
    (void)mlen;
}

void bloodedit_host_mode(uint64_t handle, const uint8_t *path, size_t len, int32_t new_document) {
    (void)new_document;
    (void)handle; (void)path; (void)len;
}

void bloodedit_host_render(uint64_t handle, const uint8_t *text, size_t len, const uint8_t *styles, size_t count) {
    (void)handle; (void)text; (void)len; (void)styles; (void)count;
}

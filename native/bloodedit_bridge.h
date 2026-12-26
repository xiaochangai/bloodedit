#ifndef BLOODEDIT_BRIDGE_H
#define BLOODEDIT_BRIDGE_H

#include <stdint.h>
#include <stddef.h>

// Event kind constants shared between Blood and the native host bridge.
enum {
    BE_EV_NONE         = 0,
    BE_EV_QUIT         = 1,
    BE_EV_CLOSE_REQ    = 2,
    BE_EV_TEXT_CHANGED = 3,
    BE_EV_SEL_CHANGED  = 4,
    BE_EV_CMD_NEW      = 10,
    BE_EV_CMD_OPEN     = 11,
    BE_EV_CMD_SAVE     = 12,
    BE_EV_CMD_SAVE_AS  = 13,
    BE_EV_CMD_UNDO     = 14,
    BE_EV_CMD_REDO     = 15,
    BE_EV_CMD_FIND     = 16,
    BE_EV_CMD_REPLACE  = 17,
    BE_EV_CMD_FIND_NEXT = 18,
    BE_EV_CMD_FIND_PREV = 19,
    BE_EV_CMD_EOL_CRLF = 20,
    BE_EV_CMD_EOL_LF   = 21,
    BE_EV_CMD_TOGGLE_BOM  = 22,
    BE_EV_CMD_TOGGLE_WRAP = 23,
    BE_EV_CMD_ABOUT    = 24,
    BE_EV_CMD_EOL_CR   = 25,
    BE_EV_FIND_SUBMIT  = 30,
    BE_EV_REPLACE_ONE  = 31,
    BE_EV_REPLACE_ALL  = 32,
    BE_EV_LANGUAGE = 41,
    BE_EV_RENDER = 42,
    BE_EV_DROP_FILE    = 40
};

// Flags for find/replace events.
enum {
    BE_FIND_MATCH_CASE = 1u << 0,
    BE_FIND_BACKWARD   = 1u << 1
};

// Confirm dialog results.
enum {
    BE_CONFIRM_CANCEL = 0,
    BE_CONFIRM_YES    = 1,
    BE_CONFIRM_NO     = 2
};

// Platform capabilities / control flags.
enum {
    BE_CAP_NATIVE_UI    = 1u << 0,
    BE_CAP_CRLF_INDICES = 1u << 1,
    BE_CAP_CHINESE      = 1u << 2
};

enum {
    BE_LANGUAGE_CHINESE = 1u << 0,
    BE_LANGUAGE_SAVE_FAILED = 1u << 1
};

// Line ending codes passed across the host ABI.
enum {
    BE_EOL_LF   = 0,
    BE_EOL_CRLF = 1,
    BE_EOL_CR   = 2
};

typedef struct BloodEditHostEvent {
    uint32_t kind;
    uint32_t flags;
    uint64_t sel_start;
    uint64_t sel_end;
} BloodEditHostEvent;

_Static_assert(sizeof(size_t) == 8, "BloodEdit requires a 64-bit ABI");
_Static_assert(sizeof(BloodEditHostEvent) == 24 && offsetof(BloodEditHostEvent, sel_start) == 8 &&
               offsetof(BloodEditHostEvent, sel_end) == 16, "RawHostEvent layout mismatch");

// Blood slices lower to (pointer, 64-bit length). Mutable C-layout records pass by address.
// Text setters return success. A failed snapshot length is UINT64_MAX, never zero.
uint64_t bloodedit_host_create(const uint8_t *title_ptr, size_t title_len, int32_t width, int32_t height);
void bloodedit_host_destroy(uint64_t handle);
uint32_t bloodedit_host_caps(uint64_t handle);
int32_t bloodedit_host_wait_event(uint64_t handle, BloodEditHostEvent *out_ev);
void bloodedit_host_set_title(uint64_t handle, const uint8_t *ptr, size_t len);
void bloodedit_host_set_status(
    uint64_t handle,
    const uint8_t *p0, size_t l0,
    const uint8_t *p1, size_t l1,
    const uint8_t *p2, size_t l2,
    const uint8_t *p3, size_t l3
);
int32_t bloodedit_host_set_editor_text(
    uint64_t handle,
    const uint8_t *ptr, size_t len,
    uint64_t sel_start, uint64_t sel_end
);
void bloodedit_host_set_selection(uint64_t handle, uint64_t sel_start, uint64_t sel_end);
uint64_t bloodedit_host_get_editor_text_len(uint64_t handle);
uint64_t bloodedit_host_get_editor_text(uint64_t handle, uint8_t *buf, size_t cap);
uint64_t bloodedit_host_get_payload_len(uint64_t handle, uint32_t slot);
uint64_t bloodedit_host_get_payload(uint64_t handle, uint32_t slot, uint8_t *buf, size_t cap);
void bloodedit_host_update_menu_state(
    uint64_t handle,
    int32_t can_undo,
    int32_t can_redo,
    int32_t eol_mode,
    int32_t has_bom,
    int32_t word_wrap,
    int32_t dirty
);
void bloodedit_host_mode(uint64_t handle, const uint8_t *path, size_t len, int32_t new_document);
void bloodedit_host_render(uint64_t handle, const uint8_t *text, size_t len, const uint8_t *styles, size_t count);
void bloodedit_host_set_word_wrap(uint64_t handle, int32_t enabled);
void bloodedit_host_open_find_dialog(uint64_t handle, int32_t replace_mode, const uint8_t *query, size_t qlen);
int32_t bloodedit_host_dialog_open_file(uint64_t handle, uint8_t *buf, size_t cap, uint64_t *out_len);
int32_t bloodedit_host_dialog_save_file(
    uint64_t handle,
    const uint8_t *def_name, size_t def_len,
    uint8_t *buf, size_t cap,
    uint64_t *out_len
);
int32_t bloodedit_host_confirm_discard(
    uint64_t handle,
    const uint8_t *title, size_t tlen,
    const uint8_t *msg, size_t mlen
);
void bloodedit_host_show_message(
    uint64_t handle,
    int32_t is_error,
    const uint8_t *title, size_t tlen,
    const uint8_t *msg, size_t mlen
);

#endif

#ifdef _WIN32

#ifndef UNICODE
#define UNICODE
#endif
#ifndef _UNICODE
#define _UNICODE
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0A00
#endif
#ifndef _CRT_SECURE_NO_WARNINGS
#define _CRT_SECURE_NO_WARNINGS
#endif

#include "bloodedit_bridge.h"
#include "editor_events.h"

#define COBJMACROS
#include <windows.h>
#include <winreg.h>
#include <dlgs.h>
#include <tom.h>
#include <commctrl.h>
#include <commdlg.h>
#include <objbase.h>
#include <richedit.h>
#include <shellapi.h>
#include <shobjidl.h>

#ifndef WM_DPICHANGED
#define WM_DPICHANGED 0x02E0
#endif
#ifndef MSFTEDIT_CLASS
#define MSFTEDIT_CLASS L"RICHEDIT50W"
#endif

#include <limits.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>

/* Menu & accelerator command IDs */
enum {
    IDM_FILE_NEW        = 1001,
    IDM_FILE_OPEN       = 1002,
    IDM_FILE_SAVE       = 1003,
    IDM_FILE_SAVE_AS    = 1004,
    IDM_FILE_EXIT       = 1005,

    IDM_EDIT_UNDO       = 1101,
    IDM_EDIT_REDO       = 1102,
    IDM_EDIT_CUT        = 1103,
    IDM_EDIT_COPY       = 1104,
    IDM_EDIT_PASTE      = 1105,
    IDM_EDIT_SELECT_ALL = 1106,
    IDM_EDIT_FIND       = 1107,
    IDM_EDIT_FIND_NEXT  = 1108,
    IDM_EDIT_FIND_PREV  = 1109,
    IDM_EDIT_REPLACE    = 1110,

    IDM_FMT_WRAP        = 1201,
    IDM_FMT_EOL_CRLF    = 1202,
    IDM_FMT_EOL_LF      = 1203,
    IDM_FMT_BOM         = 1204,
    IDM_FMT_EOL_CR      = 1205,

    IDM_LANGUAGE_EN = 1401, IDM_LANGUAGE_ZH, IDM_PREVIEW,
    IDM_HELP_ABOUT      = 1301,

    IDC_EDITOR_CTRL     = 2001,
    IDC_STATUS_BAR      = 2002
};

#define BE_FIND_BUF_CHARS  512
#define BE_CLASS_NAME      L"BloodEditMainWindowClass"

typedef struct Win32Bridge {
    HWND hwnd;
    HWND hEdit;
    HWND hStatus;
    HWND preview;
    int zh, markdown, split, colored, preview_rich;
    HWND hFindDlg;
    HMENU hMenu;
    HACCEL hAccel;
    HFONT hEditorFont;
    HFONT hUiFont;
    HMODULE hRichEditLib;
    UINT msgFindReplace;

    int use_richedit;
    int com_initialized;
    int suppress_change;
    int in_ime;
    int high_surrogate;
    int pending_text;
    int pending_selection;
    int pending_render;
    int word_wrap;
    int dirty;
    int destroyed;
    int pump_failed;
    int find_dlg_is_replace;
    DWORD find_flags;
    UINT dpi;
    wchar_t editor_font_face[64];

    uint64_t last_sel_start;
    uint64_t last_sel_end;

    /* One dispatched message may synchronously notify several changes and a command. */
    BloodEditHostEvent command;

    /* Cached UTF-8 editor text for the most recent get_editor_text_len / get_editor_text pair */
    uint8_t *cached_text;
    size_t cached_text_len;

    /* Cached UTF-8 event payloads (slot 0: find query or drop path; slot 1: replacement) */
    uint8_t *payload[2];
    size_t payload_len[2];

    /* Persistent buffers owned by the modeless Find/Replace common dialog */
    FINDREPLACEW fr;
    wchar_t find_buf[BE_FIND_BUF_CHARS];
    wchar_t replace_buf[BE_FIND_BUF_CHARS];
} Win32Bridge;

/* ---------- UTF-8 / UTF-16 helpers ---------- */

static void copy_wide_bounded(wchar_t *dst, size_t dst_cap, const wchar_t *src) {
    if (dst == NULL || dst_cap == 0) {
        return;
    }
    if (src == NULL) {
        dst[0] = L'\0';
        return;
    }
    size_t i = 0;
    while (i + 1 < dst_cap && src[i] != L'\0') {
        dst[i] = src[i];
        i += 1;
    }
    dst[i] = L'\0';
}

static wchar_t *utf8_to_wide_alloc(const uint8_t *ptr, size_t len) {
    if (len == 0) {
        wchar_t *empty = (wchar_t *)calloc(1, sizeof(wchar_t));
        return empty;
    }
    if (!ptr || len > INT_MAX || memchr(ptr, 0, len)) return NULL;
    int src_len = (int)len;
    int needed = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, (const char *)ptr, src_len, NULL, 0);
    if (needed <= 0) return NULL;
    wchar_t *out = (wchar_t *)malloc(((size_t)needed + 1) * sizeof(wchar_t));
    if (out == NULL) {
        return NULL;
    }
    if (MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, (const char *)ptr, src_len, out, needed) != needed) {
        free(out);
        return NULL;
    }
    out[needed] = L'\0';
    return out;
}

/* Match the code-unit representation used by the selection messages. */
static wchar_t *control_text(const uint8_t *ptr, size_t len, int rich) {
    wchar_t *wide = utf8_to_wide_alloc(ptr, len);
    if (!wide) return NULL;
    size_t n = wcslen(wide), extra = 0;
    for (size_t i = 0; i < n; ++i) {
        if (wide[i] == L'\n') {
            if (rich) wide[i] = L'\r';
            else ++extra;
        }
    }
    if (!extra) return wide;
    wchar_t *out = n + extra < INT_MAX ? malloc((n + extra + 1) * sizeof(*out)) : NULL;
    if (out) {
        size_t w = 0;
        for (size_t i = 0; i < n; ++i) {
            if (wide[i] == L'\n') out[w++] = L'\r';
            out[w++] = wide[i];
        }
        out[w] = 0;
    }
    free(wide);
    return out;
}

static uint8_t *wide_to_utf8_alloc(const wchar_t *wstr, int wlen, size_t *out_len) {
    if (out_len != NULL) {
        *out_len = 0;
    }
    if (wstr == NULL || wlen == 0) {
        return NULL;
    }
    int needed = WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, wstr, wlen, NULL, 0, NULL, NULL);
    if (needed <= 0) {
        return NULL;
    }
    uint8_t *out = (uint8_t *)malloc((size_t)needed + 1);
    if (out == NULL) {
        return NULL;
    }
    if (WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, wstr, wlen, (char *)out, needed, NULL, NULL) != needed) {
        free(out);
        return NULL;
    }
    out[needed] = '\0';
    if (out_len != NULL) {
        *out_len = (size_t)needed;
    }
    return out;
}

static int set_payload_wide(Win32Bridge *st, uint32_t slot, const wchar_t *wstr) {
    if (slot >= 2) return 0;
    free(st->payload[slot]);
    st->payload[slot] = NULL;
    st->payload_len[slot] = 0;
    if (!wstr || !*wstr) return 1;
    int wlen = (int)wcslen(wstr);
    st->payload[slot] = wide_to_utf8_alloc(wstr, wlen, &st->payload_len[slot]);
    return st->payload[slot] != NULL;
}

/* Drain the current text and selection before any command, including close/save.
   Do not queue a destructive command against uncommitted IME composition. */
static void push_event(Win32Bridge *st, BloodEditHostEvent ev) {
    if (st->in_ime || st->command.kind) {
        MessageBeep(MB_ICONWARNING);
        return;
    }
    st->command = ev;
    st->pending_text = 1;
    // Wake GetMessage when WM_CLOSE arrived through a synchronous SendMessage.
    PostMessageW(st->hwnd, WM_NULL, 0, 0);
}

static void read_control_selection(Win32Bridge *st, uint64_t *out_start, uint64_t *out_end) {
    uint64_t s = 0;
    uint64_t e = 0;
    if (st->use_richedit) {
        CHARRANGE cr;
        cr.cpMin = 0;
        cr.cpMax = 0;
        SendMessageW(st->hEdit, EM_EXGETSEL, 0, (LPARAM)&cr);
        s = (cr.cpMin > 0) ? (uint64_t)cr.cpMin : 0;
        e = (cr.cpMax > 0) ? (uint64_t)cr.cpMax : 0;
    } else {
        DWORD ds = 0;
        DWORD de = 0;
        SendMessageW(st->hEdit, EM_GETSEL, (WPARAM)&ds, (LPARAM)&de);
        s = (uint64_t)ds;
        e = (uint64_t)de;
    }
    *out_start = s;
    *out_end = e;
}

static int pop_event(Win32Bridge *st, BloodEditHostEvent *out) {
    if (st->in_ime || st->destroyed) return 0;
    if (st->high_surrogate && !st->command.kind) return 0;
    if (st->pending_text || st->pending_selection) {
        uint64_t s, e;
        read_control_selection(st, &s, &e);
        st->pending_selection = 0;
        if (st->pending_text || s != st->last_sel_start || e != st->last_sel_end) {
            st->last_sel_start = s;
            st->last_sel_end = e;
            *out = (BloodEditHostEvent){st->pending_text ? BE_EV_TEXT_CHANGED : BE_EV_SEL_CHANGED, 0, s, e};
            st->pending_text = 0;
            return 1;
        }
    }
    return next_action(&st->command, &st->pending_render, out);
}

/* ---------- DPI & Layout helpers ---------- */

/* The supported Windows 11 baseline includes both APIs; the manifest sets
   PerMonitorV2 for the final executable. The direct API call also covers the
   smoke harness and any unmanifested development build. */
static void enable_per_monitor_dpi(void) {
#ifdef DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2
    (void)SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
#else
    (void)SetProcessDPIAware();
#endif
}

static UINT query_window_dpi(HWND hwnd) {
    UINT dpi = hwnd != NULL ? GetDpiForWindow(hwnd) : 0;
    return dpi >= 72 ? dpi : 96;
}

static int scale_px(UINT dpi, int px_at_96) {
    return MulDiv(px_at_96, (int)dpi, 96);
}

static int CALLBACK enum_font_probe_cb(
    const LOGFONTW *lf,
    const TEXTMETRICW *tm,
    DWORD font_type,
    LPARAM lParam
) {
    (void)lf;
    (void)tm;
    (void)font_type;
    int *found = (int *)lParam;
    if (found != NULL) {
        *found = 1;
    }
    return 0;
}

static int font_face_installed(const wchar_t *face) {
    HDC hdc = GetDC(NULL);
    if (hdc == NULL) {
        return 0;
    }
    LOGFONTW lf;
    memset(&lf, 0, sizeof(lf));
    lf.lfCharSet = DEFAULT_CHARSET;
    copy_wide_bounded(lf.lfFaceName, LF_FACESIZE, face);
    int found = 0;
    EnumFontFamiliesExW(hdc, &lf, enum_font_probe_cb, (LPARAM)&found, 0);
    ReleaseDC(NULL, hdc);
    return found;
}

static HFONT create_font_pt(const wchar_t *face, int pt, UINT dpi) {
    int height = -MulDiv(pt, (int)dpi, 72);
    return CreateFontW(
        height, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
        DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
        CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_DONTCARE, face
    );
}

static void layout_children(Win32Bridge *st) {
    if (st->hwnd == NULL || st->hEdit == NULL || st->hStatus == NULL) {
        return;
    }
    SendMessageW(st->hStatus, WM_SIZE, 0, 0);

    RECT rc_client;
    GetClientRect(st->hwnd, &rc_client);

    RECT rc_status;
    GetWindowRect(st->hStatus, &rc_status);
    int status_h = rc_status.bottom - rc_status.top;

    int client_w = rc_client.right - rc_client.left;
    int client_h = rc_client.bottom - rc_client.top;
    int edit_h = (client_h > status_h) ? (client_h - status_h) : 0;

    int width = st->split ? client_w / 2 : client_w;
    MoveWindow(st->hEdit, 0, 0, width, edit_h, TRUE);
    if (st->split) MoveWindow(st->preview, width, 0, client_w-width, edit_h, TRUE);

    /* Status bar 4 parts: [Message | Ln/Col | EOL | Encoding] */
    int w_enc = scale_px(st->dpi, 96);
    int w_eol = scale_px(st->dpi, 68);
    int w_pos = scale_px(st->dpi, 185);
    int parts[4];
    parts[3] = client_w;
    parts[2] = (client_w > w_enc) ? (client_w - w_enc) : client_w / 4;
    parts[1] = (parts[2] > w_eol) ? (parts[2] - w_eol) : parts[2] / 2;
    parts[0] = (parts[1] > w_pos) ? (parts[1] - w_pos) : parts[1] / 2;
    SendMessageW(st->hStatus, SB_SETPARTS, 4, (LPARAM)parts);
}

/* Explicit plain Unicode streaming: unlike auto-detecting RichEdit text-set
   messages, SF_TEXT never requests the RTF reader. No clipboard or file I/O. */
typedef struct PlainTextStream {
    const uint8_t *next;
    size_t remaining;
} PlainTextStream;

static DWORD CALLBACK read_plain_stream(DWORD_PTR cookie, LPBYTE buffer, LONG capacity, LONG *copied) {
    PlainTextStream *stream = (PlainTextStream *)(uintptr_t)cookie;
    *copied = 0;
    if (!stream->remaining) return 0;
    if (capacity < (LONG)sizeof(wchar_t)) return ERROR_INSUFFICIENT_BUFFER;
    size_t n = (size_t)capacity - (size_t)capacity % sizeof(wchar_t);
    if (n > stream->remaining) n = stream->remaining;
    memcpy(buffer, stream->next, n);
    stream->next += n;
    stream->remaining -= n;
    *copied = (LONG)n;
    return 0;
}

static int set_literal_text(HWND edit, int rich, const wchar_t *text) {
    if (!rich) return SetWindowTextW(edit, text) != 0;
    PlainTextStream input = { (const uint8_t *)text, wcslen(text) * sizeof(wchar_t) };
    EDITSTREAM stream = { (DWORD_PTR)(uintptr_t)&input, 0, read_plain_stream };
    SendMessageW(edit, EM_STREAMIN, SF_TEXT | SF_UNICODE, (LPARAM)&stream);
    return stream.dwError == 0 && input.remaining == 0;
}

static wchar_t *read_wide(HWND edit, int rich);

#include "markdown_view.h"
#include "language.h"

/* ---------- Editor subclass for Chinese IME & fallback EDIT selection tracking ---------- */

enum { KEY_DEFAULT, KEY_PASTE_TEXT, KEY_BLOCK_FORMAT };

static int source_key(WPARAM key, int ctrl, int shift, int alt) {
    if (alt) return KEY_DEFAULT;  // including AltGr
    if ((ctrl && key == 'V') || (shift && key == VK_INSERT)) return KEY_PASTE_TEXT;
    if (!ctrl) return KEY_DEFAULT;
    switch (key) {
        case 'B': case 'I': case 'U': case 'E': case 'J': case 'L': case 'R':
        case '1': case '2': case '5': case VK_OEM_PLUS: case VK_ADD:
        case VK_OEM_4: case VK_OEM_6:
            return KEY_BLOCK_FORMAT;
        case 'C': case 'F': case 'P': case 'K': case 'A': case 'W':
        case VK_OEM_COMMA: case VK_OEM_PERIOD:
            return shift ? KEY_BLOCK_FORMAT : KEY_DEFAULT;
        default: return KEY_DEFAULT;
    }
}

static int source_shortcut(WPARAM key) {
    return source_key(key, GetKeyState(VK_CONTROL) < 0, GetKeyState(VK_SHIFT) < 0,
                      GetKeyState(VK_MENU) < 0);
}

static LRESULT CALLBACK editor_subclass_proc(
    HWND hwnd,
    UINT msg,
    WPARAM wParam,
    LPARAM lParam,
    UINT_PTR uIdSubclass,
    DWORD_PTR dwRefData
) {
    (void)uIdSubclass;
    Win32Bridge *st = (Win32Bridge *)dwRefData;
    if (st != NULL) {
        switch (msg) {
            case WM_CHAR:
                // A nested message loop may already have translated Ctrl+V.
                if (st->use_richedit && wParam == 0x16) return 0;
                // A supplementary character can arrive as two consecutive WM_CHARs.
                // Do not attempt a strict UTF-8 snapshot between the halves.
                st->high_surrogate = wParam >= 0xd800 && wParam <= 0xdbff;
                break;
            case WM_KEYDOWN:
                st->high_surrogate = 0;
                if (st->use_richedit) {
                    int action = source_shortcut(wParam);
                    if (action == KEY_PASTE_TEXT) return SendMessageW(hwnd, WM_PASTE, 0, 0);
                    if (action == KEY_BLOCK_FORMAT) return 0;
                }
                break;
            case WM_IME_STARTCOMPOSITION:
                st->in_ime = 1;
                break;
            case WM_IME_ENDCOMPOSITION:
            case WM_KILLFOCUS: {
                LRESULT res = DefSubclassProc(hwnd, msg, wParam, lParam);
                if (st->in_ime && !st->suppress_change) {
                    st->pending_text = 1;
                    schedule_render(st);
                }
                st->high_surrogate = 0;
                st->in_ime = 0;
                return res;
            }
            case WM_PASTE:
                if (st->use_richedit) return SendMessageW(hwnd, EM_PASTESPECIAL, CF_UNICODETEXT, 0);
                break;
            case WM_UNDO: {
                BloodEditHostEvent ev;
                memset(&ev, 0, sizeof(ev));
                ev.kind = BE_EV_CMD_UNDO;
                push_event(st, ev);
                return 0;
            }
            case WM_KEYUP:
            case WM_LBUTTONUP:
            case WM_RBUTTONUP: {
                LRESULT res = DefSubclassProc(hwnd, msg, wParam, lParam);
                if (!st->use_richedit && !st->suppress_change && !st->in_ime) {
                    st->pending_selection = 1;
                }
                return res;
            }
            default:
                break;
        }
    }
    return DefSubclassProc(hwnd, msg, wParam, lParam);
}

/* ---------- Menu & Accelerators ---------- */

static HMENU build_main_menu(int zh, int split) {
    HMENU hBar = CreateMenu();
    HMENU hFile = CreatePopupMenu();
    HMENU hEdit = CreatePopupMenu();
    HMENU hFmt = CreatePopupMenu();
    HMENU hHelp = CreatePopupMenu();

    AppendMenuW(hFile, MF_STRING, IDM_FILE_NEW, zh ? L"新建\tCtrl+N" : L"&New\tCtrl+N");
    AppendMenuW(hFile, MF_STRING, IDM_FILE_OPEN, zh ? L"打开…\tCtrl+O" : L"&Open...\tCtrl+O");
    AppendMenuW(hFile, MF_STRING, IDM_FILE_SAVE, zh ? L"保存\tCtrl+S" : L"&Save\tCtrl+S");
    AppendMenuW(hFile, MF_STRING, IDM_FILE_SAVE_AS, zh ? L"另存为…\tCtrl+Shift+S" : L"Save &As...\tCtrl+Shift+S");
    AppendMenuW(hFile, MF_SEPARATOR, 0, NULL);
    AppendMenuW(hFile, MF_STRING, IDM_FILE_EXIT, zh ? L"退出\tAlt+F4" : L"E&xit\tAlt+F4");

    AppendMenuW(hEdit, MF_STRING, IDM_EDIT_UNDO, zh ? L"撤销\tCtrl+Z" : L"&Undo\tCtrl+Z");
    AppendMenuW(hEdit, MF_STRING, IDM_EDIT_REDO, zh ? L"重做\tCtrl+Y" : L"&Redo\tCtrl+Y");
    AppendMenuW(hEdit, MF_SEPARATOR, 0, NULL);
    AppendMenuW(hEdit, MF_STRING, IDM_EDIT_CUT, zh ? L"剪切\tCtrl+X" : L"Cu&t\tCtrl+X");
    AppendMenuW(hEdit, MF_STRING, IDM_EDIT_COPY, zh ? L"复制\tCtrl+C" : L"&Copy\tCtrl+C");
    AppendMenuW(hEdit, MF_STRING, IDM_EDIT_PASTE, zh ? L"粘贴\tCtrl+V" : L"&Paste\tCtrl+V");
    AppendMenuW(hEdit, MF_STRING, IDM_EDIT_SELECT_ALL, zh ? L"全选\tCtrl+A" : L"Select &All\tCtrl+A");
    AppendMenuW(hEdit, MF_SEPARATOR, 0, NULL);
    AppendMenuW(hEdit, MF_STRING, IDM_EDIT_FIND, zh ? L"查找…\tCtrl+F" : L"&Find...\tCtrl+F");
    AppendMenuW(hEdit, MF_STRING, IDM_EDIT_FIND_NEXT, zh ? L"查找下一个\tF3" : L"Find &Next\tF3");
    AppendMenuW(hEdit, MF_STRING, IDM_EDIT_FIND_PREV, zh ? L"查找上一个\tShift+F3" : L"Find &Previous\tShift+F3");
    AppendMenuW(hEdit, MF_STRING, IDM_EDIT_REPLACE, zh ? L"替换…\tCtrl+H" : L"&Replace...\tCtrl+H");

    AppendMenuW(hFmt, MF_STRING, IDM_FMT_WRAP, zh ? L"自动换行" : L"&Word Wrap");
    AppendMenuW(hFmt, MF_SEPARATOR, 0, NULL);
    AppendMenuW(hFmt, MF_STRING, IDM_FMT_EOL_CRLF, zh ? L"换行符：Windows（CRLF）" : L"Line Endings: &Windows (CRLF)");
    AppendMenuW(hFmt, MF_STRING, IDM_FMT_EOL_LF, zh ? L"换行符：Unix（LF）" : L"Line Endings: &Unix (LF)");
    AppendMenuW(hFmt, MF_STRING, IDM_FMT_EOL_CR, zh ? L"换行符：经典Mac（CR）" : L"Line Endings: Classic &Mac (CR)");
    AppendMenuW(hFmt, MF_SEPARATOR, 0, NULL);
    AppendMenuW(hFmt, MF_STRING, IDM_FMT_BOM, zh ? L"UTF-8签名（BOM）" : L"UTF-8 &BOM");

    AppendMenuW(hHelp, MF_STRING, IDM_HELP_ABOUT, zh ? L"关于 BloodEdit" : L"&About BloodEdit");

    AppendMenuW(hBar, MF_POPUP, (UINT_PTR)hFile, zh ? L"文件" : L"&File");
    AppendMenuW(hBar, MF_POPUP, (UINT_PTR)hEdit, zh ? L"编辑" : L"&Edit");
    AppendMenuW(hBar, MF_POPUP, (UINT_PTR)hFmt, zh ? L"格式" : L"F&ormat");
    HMENU language = CreatePopupMenu();
    AppendMenuW(language, MF_STRING | (zh ? 0 : MF_CHECKED), IDM_LANGUAGE_EN, L"English");
    AppendMenuW(language, MF_STRING | (zh ? MF_CHECKED : 0), IDM_LANGUAGE_ZH, L"简体中文");
    AppendMenuW(hFmt, MF_SEPARATOR, 0, NULL);
    AppendMenuW(hFmt, MF_STRING | (split ? MF_CHECKED : 0), IDM_PREVIEW,
                zh ? L"Markdown 分栏预览" : L"Markdown Split &Preview");
    AppendMenuW(hBar, MF_POPUP, (UINT_PTR)language, zh ? L"语言(&L)" : L"&Language");
    AppendMenuW(hBar, MF_POPUP, (UINT_PTR)hHelp, zh ? L"帮助" : L"&Help");
    return hBar;
}

static HACCEL build_accelerators(void) {
    ACCEL accels[] = {
        { FCONTROL | FVIRTKEY,          'N',   IDM_FILE_NEW },
        { FCONTROL | FVIRTKEY,          'O',   IDM_FILE_OPEN },
        { FCONTROL | FVIRTKEY,          'S',   IDM_FILE_SAVE },
        { FCONTROL | FSHIFT | FVIRTKEY, 'S',   IDM_FILE_SAVE_AS },
        { FCONTROL | FVIRTKEY,          'Z',   IDM_EDIT_UNDO },
        { FCONTROL | FVIRTKEY,          'Y',   IDM_EDIT_REDO },
        { FCONTROL | FSHIFT | FVIRTKEY, 'Z',   IDM_EDIT_REDO },
        { FCONTROL | FVIRTKEY,          'A',   IDM_EDIT_SELECT_ALL },
        { FCONTROL | FVIRTKEY,          'F',   IDM_EDIT_FIND },
        { FCONTROL | FVIRTKEY,          'H',   IDM_EDIT_REPLACE },
        { FVIRTKEY,                     VK_F3, IDM_EDIT_FIND_NEXT },
        { FSHIFT | FVIRTKEY,            VK_F3, IDM_EDIT_FIND_PREV },
    };
    return CreateAcceleratorTableW(accels, (int)(sizeof(accels) / sizeof(accels[0])));
}

/* ---------- Main Window Procedure ---------- */

static void push_simple_cmd(Win32Bridge *st, uint32_t kind) {
    BloodEditHostEvent ev;
    memset(&ev, 0, sizeof(ev));
    ev.kind = kind;
    push_event(st, ev);
}

static LRESULT CALLBACK main_wnd_proc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    Win32Bridge *st = (Win32Bridge *)GetWindowLongPtrW(hwnd, GWLP_USERDATA);

    if (msg == WM_NCCREATE) {
        CREATESTRUCTW *cs = (CREATESTRUCTW *)lParam;
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, (LONG_PTR)cs->lpCreateParams);
        return DefWindowProcW(hwnd, msg, wParam, lParam);
    }

    if (st == NULL) {
        return DefWindowProcW(hwnd, msg, wParam, lParam);
    }

    if (st->msgFindReplace != 0 && msg == st->msgFindReplace) {
        FINDREPLACEW *pfr = (FINDREPLACEW *)lParam;
        if (pfr != &st->fr) return 0;
        if ((pfr->Flags & FR_DIALOGTERM) != 0) {
            st->hFindDlg = NULL;
            st->find_dlg_is_replace = 0;
            SetFocus(st->hEdit);
            return 0;
        }
        st->find_flags = (pfr->Flags & FR_MATCHCASE) |
                         (st->find_dlg_is_replace ? (st->find_flags & FR_DOWN) : (pfr->Flags & FR_DOWN));
        uint32_t flags = 0;
        if ((pfr->Flags & FR_MATCHCASE) != 0) {
            flags |= BE_FIND_MATCH_CASE;
        }
        if (!st->find_dlg_is_replace && (pfr->Flags & FR_DOWN) == 0) {
            flags |= BE_FIND_BACKWARD;
        }
        if (st->command.kind || !set_payload_wide(st, 0, pfr->lpstrFindWhat) ||
            !set_payload_wide(st, 1, pfr->lpstrReplaceWith)) {
            MessageBeep(MB_ICONWARNING);
            return 0;
        }

        BloodEditHostEvent ev;
        memset(&ev, 0, sizeof(ev));
        ev.flags = flags;
        if ((pfr->Flags & FR_FINDNEXT) != 0) {
            ev.kind = BE_EV_FIND_SUBMIT;
            push_event(st, ev);
        } else if ((pfr->Flags & FR_REPLACE) != 0) {
            ev.kind = BE_EV_REPLACE_ONE;
            push_event(st, ev);
        } else if ((pfr->Flags & FR_REPLACEALL) != 0) {
            ev.kind = BE_EV_REPLACE_ALL;
            push_event(st, ev);
        }
        return 0;
    }

    switch (msg) {
        case WM_SIZE:
            layout_children(st);
            return 0;

        case WM_TIMER:
            if (wParam == MD_TIMER) request_render(st);
            return 0;

        case WM_DPICHANGED: {
            UINT new_dpi = HIWORD(wParam);
            if (new_dpi >= 72) {
                st->dpi = new_dpi;
                HFONT next_ed = create_font_pt(st->editor_font_face, 11, st->dpi);
                if (next_ed != NULL) {
                    SendMessageW(st->hEdit, WM_SETFONT, (WPARAM)next_ed, TRUE);
                    if (st->preview) SendMessageW(st->preview, WM_SETFONT, (WPARAM)next_ed, TRUE);
                    schedule_render(st);
                    if (st->hEditorFont != NULL) DeleteObject(st->hEditorFont);
                    st->hEditorFont = next_ed;
                }
                HFONT next_ui = create_font_pt(L"Segoe UI", 9, st->dpi);
                if (next_ui != NULL) {
                    SendMessageW(st->hStatus, WM_SETFONT, (WPARAM)next_ui, TRUE);
                    if (st->hUiFont != NULL) DeleteObject(st->hUiFont);
                    st->hUiFont = next_ui;
                }
            }
            RECT *suggested = (RECT *)lParam;
            if (suggested != NULL) {
                SetWindowPos(
                    hwnd, NULL,
                    suggested->left, suggested->top,
                    suggested->right - suggested->left,
                    suggested->bottom - suggested->top,
                    SWP_NOZORDER | SWP_NOACTIVATE
                );
            }
            layout_children(st);
            return 0;
        }

        case WM_SETFOCUS:
            if (st->hEdit != NULL) {
                SetFocus(st->hEdit);
            }
            return 0;

        case WM_DROPFILES: {
            HDROP hDrop = (HDROP)wParam;
            UINT needed = DragQueryFileW(hDrop, 0, NULL, 0);
            if (needed > 0) {
                wchar_t *wpath = (wchar_t *)malloc(((size_t)needed + 1) * sizeof(wchar_t));
                if (wpath != NULL) {
                    if (!st->command.kind && DragQueryFileW(hDrop, 0, wpath, needed + 1) == needed &&
                        set_payload_wide(st, 0, wpath)) {
                        push_simple_cmd(st, BE_EV_DROP_FILE);
                    }
                    free(wpath);
                }
            }
            DragFinish(hDrop);
            return 0;
        }

        case WM_NOTIFY: {
            NMHDR *nm = (NMHDR *)lParam;
            if (nm != NULL && nm->hwndFrom == st->hEdit && nm->code == EN_SELCHANGE) {
                if (!st->suppress_change && !st->in_ime) {
                    st->pending_selection = 1;
                }
            }
            return 0;
        }

        case WM_COMMAND: {
            WORD id = LOWORD(wParam);
            WORD code = HIWORD(wParam);
            if ((HWND)lParam == st->hEdit && code == EN_CHANGE) {
                if (!st->suppress_change) {
                    st->pending_text = 1;
                    schedule_render(st);
                }
                return 0;
            }
            if (st->preview && GetFocus() == st->preview) {
                if (id == IDM_EDIT_COPY) { SendMessageW(st->preview, WM_COPY, 0, 0); return 0; }
                if (id == IDM_EDIT_SELECT_ALL) { SendMessageW(st->preview, EM_SETSEL, 0, -1); return 0; }
                if (id == IDM_EDIT_CUT || id == IDM_EDIT_PASTE || id == IDM_EDIT_UNDO || id == IDM_EDIT_REDO) return 0;
            }
            switch (id) {
                case IDM_LANGUAGE_EN:
                case IDM_LANGUAGE_ZH: {
                    if (st->command.kind || st->in_ime) return 0;
                    int zh = id == IDM_LANGUAGE_ZH;
                    HMENU next = build_main_menu(zh, st->split);
                    if (!next || !SetMenu(hwnd, next)) {
                        if (next) DestroyMenu(next);
                        return 0;
                    }
                    DestroyMenu(st->hMenu);
                    st->hMenu = next;
                    st->zh = zh;
                    if (!st->use_richedit) EnableMenuItem(next, IDM_FMT_WRAP, MF_GRAYED);
                    if (!st->preview) EnableMenuItem(next, IDM_PREVIEW, MF_GRAYED);
                    DrawMenuBar(hwnd);
                    localize_find(st);
                    uint32_t flags = zh ? BE_LANGUAGE_CHINESE : 0;
                    if (!save_language(zh)) flags |= BE_LANGUAGE_SAVE_FAILED;
                    st->command = (BloodEditHostEvent){BE_EV_LANGUAGE, flags, 0, 0};
                    if (st->split) request_render(st);
                    PostMessageW(hwnd, WM_NULL, 0, 0);
                    return 0;
                }
                case IDM_PREVIEW:
                    if (!st->preview || st->in_ime) return 0;
                    st->split = !st->split;
                    CheckMenuItem(st->hMenu, IDM_PREVIEW, st->split ? MF_CHECKED : MF_UNCHECKED);
                    if (!st->split && GetFocus() == st->preview) SetFocus(st->hEdit);
                    ShowWindow(st->preview, st->split ? SW_SHOWNA : SW_HIDE);
                    if (!st->split) SetWindowTextW(st->preview, L"");
                    layout_children(st);
                    request_render(st);
                    return 0;
                case IDM_FILE_NEW:        push_simple_cmd(st, BE_EV_CMD_NEW); return 0;
                case IDM_FILE_OPEN:       push_simple_cmd(st, BE_EV_CMD_OPEN); return 0;
                case IDM_FILE_SAVE:       push_simple_cmd(st, BE_EV_CMD_SAVE); return 0;
                case IDM_FILE_SAVE_AS:    push_simple_cmd(st, BE_EV_CMD_SAVE_AS); return 0;
                case IDM_FILE_EXIT:       push_simple_cmd(st, BE_EV_CLOSE_REQ); return 0;
                case IDM_EDIT_UNDO:       push_simple_cmd(st, BE_EV_CMD_UNDO); return 0;
                case IDM_EDIT_REDO:       push_simple_cmd(st, BE_EV_CMD_REDO); return 0;
                case IDM_EDIT_CUT:        SendMessageW(st->hEdit, WM_CUT, 0, 0); return 0;
                case IDM_EDIT_COPY:       SendMessageW(st->hEdit, WM_COPY, 0, 0); return 0;
                case IDM_EDIT_PASTE:
                    SendMessageW(st->hEdit, WM_PASTE, 0, 0);
                    return 0;
                case IDM_EDIT_SELECT_ALL:
                    if (st->use_richedit) {
                        CHARRANGE all = { 0, -1 };
                        SendMessageW(st->hEdit, EM_EXSETSEL, 0, (LPARAM)&all);
                    } else {
                        SendMessageW(st->hEdit, EM_SETSEL, 0, -1);
                        st->pending_selection = 1;
                    }
                    return 0;
                case IDM_EDIT_FIND:       push_simple_cmd(st, BE_EV_CMD_FIND); return 0;
                case IDM_EDIT_FIND_NEXT:  push_simple_cmd(st, BE_EV_CMD_FIND_NEXT); return 0;
                case IDM_EDIT_FIND_PREV:  push_simple_cmd(st, BE_EV_CMD_FIND_PREV); return 0;
                case IDM_EDIT_REPLACE:    push_simple_cmd(st, BE_EV_CMD_REPLACE); return 0;
                case IDM_FMT_WRAP:        push_simple_cmd(st, BE_EV_CMD_TOGGLE_WRAP); return 0;
                case IDM_FMT_EOL_CRLF:    push_simple_cmd(st, BE_EV_CMD_EOL_CRLF); return 0;
                case IDM_FMT_EOL_LF:      push_simple_cmd(st, BE_EV_CMD_EOL_LF); return 0;
                case IDM_FMT_EOL_CR:      push_simple_cmd(st, BE_EV_CMD_EOL_CR); return 0;
                case IDM_FMT_BOM:         push_simple_cmd(st, BE_EV_CMD_TOGGLE_BOM); return 0;
                case IDM_HELP_ABOUT:      push_simple_cmd(st, BE_EV_CMD_ABOUT); return 0;
                default:
                    break;
            }
            break;
        }

        case WM_QUERYENDSESSION:
            return !(st->dirty || st->in_ime || st->pending_text);
        case WM_CLOSE:
            /* Let Blood confirm unsaved changes before destroying the window. */
            push_simple_cmd(st, BE_EV_CLOSE_REQ);
            return 0;

        case WM_DESTROY:
            if (st->hEdit != NULL && IsWindow(st->hEdit)) {
                RemoveWindowSubclass(st->hEdit, editor_subclass_proc, 1);
            }
            SetWindowLongPtrW(hwnd, GWLP_USERDATA, 0);
            st->hwnd = NULL;
            st->hEdit = NULL;
            st->hStatus = NULL;
            st->preview = NULL;
            st->hFindDlg = NULL;
            st->destroyed = 1;
            PostQuitMessage(0);
            return 0;

        default:
            break;
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

static HWND create_editor(Win32Bridge *st) {
    DWORD style = WS_CHILD | WS_VSCROLL | WS_HSCROLL | ES_MULTILINE | ES_AUTOVSCROLL |
                  ES_AUTOHSCROLL | ES_NOHIDESEL | ES_WANTRETURN;
    HWND edit = CreateWindowExW(0, st->use_richedit ? MSFTEDIT_CLASS : L"EDIT",
        L"", style, 0, 0, 100, 100, st->hwnd, (HMENU)(INT_PTR)IDC_EDITOR_CTRL,
        GetModuleHandleW(NULL), NULL);
    if (!edit) return NULL;
    if (st->use_richedit) {
        if (SendMessageW(edit, EM_SETTEXTMODE, TM_RICHTEXT | TM_MULTICODEPAGE, 0)) {
            DestroyWindow(edit);
            return NULL;
        }
        RevokeDragDrop(edit);
        SendMessageW(edit, EM_AUTOURLDETECT, 0, 0);
        SendMessageW(edit, EM_EXLIMITTEXT, 0, INT_MAX);
        SendMessageW(edit, EM_SETUNDOLIMIT, 0, 0);
        SendMessageW(edit, EM_SETEVENTMASK, 0, ENM_CHANGE | ENM_SELCHANGE);
        SendMessageW(edit, EM_SETTARGETDEVICE, 0, st->word_wrap ? 0 : 1);
    } else {
        SendMessageW(edit, EM_SETLIMITTEXT, 0, 0);
    }
    if (st->hEditorFont) SendMessageW(edit, WM_SETFONT, (WPARAM)st->hEditorFont, FALSE);
    UINT tab = 16;
    SendMessageW(edit, EM_SETTABSTOPS, 1, (LPARAM)&tab);
    int margin = scale_px(st->dpi, 8);
    SendMessageW(edit, EM_SETMARGINS, EC_LEFTMARGIN | EC_RIGHTMARGIN, MAKELPARAM(margin, margin));
    if (!SetWindowSubclass(edit, editor_subclass_proc, 1, (DWORD_PTR)st)) {
        DestroyWindow(edit);
        return NULL;
    }
    return edit;
}

/* Read raw RichEdit paragraph marks (one CR), or classic EDIT's two-unit CRLF.
   Allocate an extra unit so an underestimated length cannot pass the count check. */
static wchar_t *read_wide(HWND edit, int rich) {
    if (!IsWindow(edit)) return NULL;
    GETTEXTLENGTHEX length = {GTL_PRECISE | GTL_NUMCHARS, 1200};
    SetLastError(0);
    LRESULT n = rich ? SendMessageW(edit, EM_GETTEXTLENGTHEX, (WPARAM)&length, 0)
                     : GetWindowTextLengthW(edit);
    if (n < 0 || n > INT_MAX - 2 || (!rich && !n && GetLastError())) return NULL;
    size_t count = (size_t)n + 2;
    wchar_t *buf = calloc(count, sizeof(*buf));
    if (!buf) return NULL;
    GETTEXTEX get = {(DWORD)(count * sizeof(*buf)), GT_RAWTEXT, 1200, NULL, NULL};
    SetLastError(0);
    LRESULT copied = rich ? SendMessageW(edit, EM_GETTEXTEX, (WPARAM)&get, (LPARAM)buf)
                          : GetWindowTextW(edit, buf, (int)count);
    if (copied != n || (!rich && !copied && GetLastError()) || wmemchr(buf, 0, (size_t)n)) {
        free(buf);
        return NULL;
    }
    return buf;
}

/* ---------- Exported C ABI functions called from Blood ---------- */

uint64_t bloodedit_host_create(const uint8_t *title_ptr, size_t title_len, int32_t width, int32_t height) {
    enable_per_monitor_dpi();

    INITCOMMONCONTROLSEX icc;
    icc.dwSize = sizeof(icc);
    icc.dwICC = ICC_BAR_CLASSES | ICC_STANDARD_CLASSES;
    InitCommonControlsEx(&icc);

    HINSTANCE hInst = GetModuleHandleW(NULL);

    WNDCLASSEXW wc;
    memset(&wc, 0, sizeof(wc));
    wc.cbSize = sizeof(wc);
    wc.style = CS_HREDRAW | CS_VREDRAW;
    wc.lpfnWndProc = main_wnd_proc;
    wc.hInstance = hInst;
    wc.hCursor = LoadCursorW(NULL, IDC_ARROW);
    wc.hbrBackground = (HBRUSH)(COLOR_WINDOW + 1);
    wc.lpszClassName = BE_CLASS_NAME;
    RegisterClassExW(&wc);

    Win32Bridge *st = (Win32Bridge *)calloc(1, sizeof(Win32Bridge));
    if (st == NULL) {
        return 0;
    }

    HRESULT com_hr = CoInitializeEx(NULL, COINIT_APARTMENTTHREADED);
    st->com_initialized = SUCCEEDED(com_hr) ? 1 : 0;
    st->find_flags = FR_DOWN;
    copy_wide_bounded(
        st->editor_font_face,
        sizeof(st->editor_font_face) / sizeof(st->editor_font_face[0]),
        font_face_installed(L"Cascadia Mono") ? L"Cascadia Mono" : L"Consolas"
    );

    st->hRichEditLib = LoadLibraryExW(L"Msftedit.dll", NULL, LOAD_LIBRARY_SEARCH_SYSTEM32);
    st->use_richedit = (st->hRichEditLib != NULL) ? 1 : 0;
    st->msgFindReplace = RegisterWindowMessageW(FINDMSGSTRINGW);
    st->zh = load_language();
    st->hMenu = build_main_menu(st->zh, 0);
    st->hAccel = build_accelerators();

    wchar_t *wtitle = utf8_to_wide_alloc(title_ptr, title_len);
    const wchar_t *safe_title = st->zh ? L"未命名 - BloodEdit" : (wtitle != NULL) ? wtitle : L"BloodEdit";

    st->hwnd = CreateWindowExW(
        WS_EX_ACCEPTFILES,
        BE_CLASS_NAME,
        safe_title,
        WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN,
        CW_USEDEFAULT, CW_USEDEFAULT,
        (width > 200) ? width : 1040,
        (height > 160) ? height : 720,
        NULL,
        st->hMenu,
        hInst,
        st
    );
    free(wtitle);

    if (st->hwnd == NULL) {
        if (st->hMenu != NULL) DestroyMenu(st->hMenu);
        if (st->hAccel != NULL) DestroyAcceleratorTable(st->hAccel);
        if (st->hRichEditLib != NULL) FreeLibrary(st->hRichEditLib);
        if (st->com_initialized) CoUninitialize();
        free(st);
        return 0;
    }

    st->dpi = query_window_dpi(st->hwnd);
    st->hEditorFont = create_font_pt(st->editor_font_face, 11, st->dpi);
    st->hUiFont = create_font_pt(L"Segoe UI", 9, st->dpi);

    st->hEdit = create_editor(st);
    if (!st->hEdit && st->use_richedit) {
        st->use_richedit = 0;
        st->hEdit = create_editor(st);
    }
    if (!st->hEdit || !st->hMenu || !st->hAccel) {
        bloodedit_host_destroy((uint64_t)(uintptr_t)st);
        return 0;
    }
    if (!st->use_richedit) EnableMenuItem(st->hMenu, IDM_FMT_WRAP, MF_BYCOMMAND | MF_GRAYED);
    ShowWindow(st->hEdit, SW_SHOW);
    st->preview_rich = st->use_richedit;
    st->preview = CreateWindowExW(WS_EX_CLIENTEDGE, st->preview_rich ? MSFTEDIT_CLASS : L"EDIT", L"",
        WS_CHILD | WS_VSCROLL | ES_MULTILINE | ES_AUTOVSCROLL | ES_READONLY,
        0, 0, 0, 0, st->hwnd, NULL, hInst, NULL);
    if (st->preview) {
        RevokeDragDrop(st->preview);
        SendMessageW(st->preview, WM_SETFONT, (WPARAM)st->hEditorFont, FALSE);
        SendMessageW(st->preview, EM_SETLIMITTEXT, 524288, 0);
        if (st->preview_rich) {
            SendMessageW(st->preview, EM_SETUNDOLIMIT, 0, 0);
            SendMessageW(st->preview, EM_AUTOURLDETECT, 0, 0);
        }
    } else EnableMenuItem(st->hMenu, IDM_PREVIEW, MF_GRAYED);

    st->hStatus = CreateWindowExW(
        0,
        STATUSCLASSNAMEW,
        NULL,
        WS_CHILD | WS_VISIBLE | SBARS_SIZEGRIP,
        0, 0, 0, 0,
        st->hwnd,
        (HMENU)(INT_PTR)IDC_STATUS_BAR,
        hInst,
        NULL
    );
    if (!st->hStatus) {
        bloodedit_host_destroy((uint64_t)(uintptr_t)st);
        return 0;
    }
    if (st->hUiFont) {
        SendMessageW(st->hStatus, WM_SETFONT, (WPARAM)st->hUiFont, FALSE);
    }

    layout_children(st);
    ShowWindow(st->hwnd, SW_SHOWDEFAULT);
    UpdateWindow(st->hwnd);
    SetFocus(st->hEdit);

    return (uint64_t)(uintptr_t)st;
}

void bloodedit_host_destroy(uint64_t handle) {
    Win32Bridge *st = (Win32Bridge *)(uintptr_t)handle;
    if (st == NULL) {
        return;
    }
    if (st->hFindDlg != NULL && IsWindow(st->hFindDlg)) {
        DestroyWindow(st->hFindDlg);
        st->hFindDlg = NULL;
    }
    if (st->hEdit != NULL && IsWindow(st->hEdit)) {
        RemoveWindowSubclass(st->hEdit, editor_subclass_proc, 1);
    }
    if (st->hwnd != NULL && IsWindow(st->hwnd)) {
        DestroyWindow(st->hwnd);
        st->hwnd = NULL;
    }
    if (st->hAccel != NULL) DestroyAcceleratorTable(st->hAccel);
    if (st->hEditorFont != NULL) DeleteObject(st->hEditorFont);
    if (st->hUiFont != NULL) DeleteObject(st->hUiFont);
    if (st->hRichEditLib != NULL) FreeLibrary(st->hRichEditLib);
    if (st->com_initialized) CoUninitialize();
    free(st->cached_text);
    free(st->payload[0]);
    free(st->payload[1]);
    free(st);
}

uint32_t bloodedit_host_caps(uint64_t handle) {
    Win32Bridge *st = (Win32Bridge *)(uintptr_t)handle;
    if (st == NULL) {
        return 0;
    }
    uint32_t bits = BE_CAP_NATIVE_UI | (st->zh ? BE_CAP_CHINESE : 0u);
    if (!st->use_richedit) {
        bits |= BE_CAP_CRLF_INDICES;
    }
    return bits;
}

int32_t bloodedit_host_wait_event(uint64_t handle, BloodEditHostEvent *out_ev) {
    Win32Bridge *st = (Win32Bridge *)(uintptr_t)handle;
    if (st == NULL || out_ev == NULL) {
        if (out_ev != NULL) {
            memset(out_ev, 0, sizeof(*out_ev));
            out_ev->kind = BE_EV_QUIT;
        }
        return 0;
    }
    if (pop_event(st, out_ev)) {
        return 1;
    }

    MSG msg;
    for (;;) {
        if (!st->pump_failed) {
            BOOL status = GetMessageW(&msg, NULL, 0, 0);
            if (!status) break;
            if (status == -1) {
                if (st->destroyed) break;
                // Never turn a retrieval failure into Close. Warn once, then use
                // the same dispatch and snapshot ordering with a different pump.
                st->pump_failed = 1;
                MessageBoxW(st->hwnd, st->zh ? L"消息读取异常。请保存工作并重启 BloodEdit。" :
                            L"Message retrieval failed. Save your work and restart BloodEdit.",
                            L"BloodEdit", MB_ICONWARNING);
                if (pop_event(st, out_ev)) return 1;
                continue;
            }
        } else {
            if (!PeekMessageW(&msg, NULL, 0, 0, PM_REMOVE)) {
                if (pop_event(st, out_ev)) return 1;
                if (st->destroyed) break;
                if (!WaitMessage()) Sleep(50);
                continue;
            }
            if (msg.message == WM_QUIT) break;
        }
        if (st->hFindDlg != NULL && IsDialogMessageW(st->hFindDlg, &msg)) {
            if (pop_event(st, out_ev)) {
                return 1;
            }
            continue;
        }
        if (st->hAccel != NULL &&
            (st->hFindDlg == NULL || GetActiveWindow() != st->hFindDlg) &&
            TranslateAcceleratorW(st->hwnd, st->hAccel, &msg)) {
            if (pop_event(st, out_ev)) {
                return 1;
            }
            continue;
        }
        // Dispatch the key to our subclass without generating a second WM_CHAR
        // (notably Ctrl+I would otherwise insert a tab). Leave dialogs alone.
        if (!(st->use_richedit && msg.hwnd == st->hEdit && msg.message == WM_KEYDOWN &&
              source_shortcut(msg.wParam) != KEY_DEFAULT)) TranslateMessage(&msg);
        DispatchMessageW(&msg);
        if (pop_event(st, out_ev)) {
            return 1;
        }
    }

    memset(out_ev, 0, sizeof(*out_ev));
    if (!st->destroyed) {
        push_simple_cmd(st, BE_EV_CLOSE_REQ);
        if (pop_event(st, out_ev)) return 1;
        out_ev->kind = BE_EV_NONE;
        return 1;
    }
    out_ev->kind = BE_EV_QUIT;
    return 0;
}

void bloodedit_host_set_title(uint64_t handle, const uint8_t *ptr, size_t len) {
    Win32Bridge *st = (Win32Bridge *)(uintptr_t)handle;
    if (st == NULL || st->hwnd == NULL) {
        return;
    }
    wchar_t *wtitle = utf8_to_wide_alloc(ptr, len);
    if (wtitle != NULL) {
        SetWindowTextW(st->hwnd, wtitle);
        free(wtitle);
    }
}

void bloodedit_host_set_status(
    uint64_t handle,
    const uint8_t *p0, size_t l0,
    const uint8_t *p1, size_t l1,
    const uint8_t *p2, size_t l2,
    const uint8_t *p3, size_t l3
) {
    Win32Bridge *st = (Win32Bridge *)(uintptr_t)handle;
    if (st == NULL || st->hStatus == NULL) {
        return;
    }
    const uint8_t *ptrs[4] = { p0, p1, p2, p3 };
    size_t lens[4] = { l0, l1, l2, l3 };
    for (int i = 0; i < 4; ++i) {
        wchar_t *wpart = utf8_to_wide_alloc(ptrs[i], lens[i]);
        if (wpart != NULL) {
            SendMessageW(st->hStatus, SB_SETTEXTW, (WPARAM)i, (LPARAM)wpart);
            free(wpart);
        }
    }
}

/* Stage full-document updates off screen. Never commit a truncated or transformed
   buffer, and keep the old HWND (including its selection) on any failure. */
int32_t bloodedit_host_set_editor_text(
    uint64_t handle, const uint8_t *ptr, size_t len, uint64_t sel_start, uint64_t sel_end
) {
    Win32Bridge *st = (Win32Bridge *)(uintptr_t)handle;
    if (!st || !st->hEdit || st->in_ime || st->pending_text) return 0;
    wchar_t *wide = control_text(ptr, len, st->use_richedit);
    if (!wide) return 0;
    st->suppress_change++;
    HWND next = create_editor(st);
    int loaded = next && set_literal_text(next, st->use_richedit, wide);
    if (loaded && st->use_richedit) SendMessageW(next, EM_SETMODIFY, FALSE, 0);
    wchar_t *check = loaded ? read_wide(next, st->use_richedit) : NULL;
    int ok = check && wcscmp(wide, check) == 0;
    free(check);
    free(wide);
    if (ok) {
        HWND old = st->hEdit;
        int focus = GetFocus() == old;
        RemoveWindowSubclass(old, editor_subclass_proc, 1);
        st->hEdit = next;
        st->colored = 0;
        // Undo, redo and replace keep the old preview and its first visible
        // line until the replacement is ready. New/Open signal a reset via mode.
        if (st->split) request_render(st);
        else schedule_render(st);
        DestroyWindow(old);
        layout_children(st);
        ShowWindow(next, SW_SHOWNA);
        if (focus) SetFocus(next);
        bloodedit_host_set_selection(handle, sel_start, sel_end);
        st->pending_selection = 0;
    } else if (next) {
        DestroyWindow(next);
    }
    st->suppress_change--;
    return ok;
}

void bloodedit_host_set_selection(uint64_t handle, uint64_t sel_start, uint64_t sel_end) {
    Win32Bridge *st = (Win32Bridge *)(uintptr_t)handle;
    if (st == NULL || st->hEdit == NULL) {
        return;
    }
    st->suppress_change += 1;
    if (st->use_richedit) {
        CHARRANGE cr;
        cr.cpMin = (LONG)sel_start;
        cr.cpMax = (LONG)sel_end;
        SendMessageW(st->hEdit, EM_EXSETSEL, 0, (LPARAM)&cr);
        SendMessageW(st->hEdit, EM_SCROLLCARET, 0, 0);
    } else {
        SendMessageW(st->hEdit, EM_SETSEL, (WPARAM)sel_start, (LPARAM)sel_end);
        SendMessageW(st->hEdit, EM_SCROLLCARET, 0, 0);
    }
    st->last_sel_start = sel_start;
    st->last_sel_end = sel_end;
    st->suppress_change -= 1;
}

uint64_t bloodedit_host_get_editor_text_len(uint64_t handle) {
    Win32Bridge *st = (Win32Bridge *)(uintptr_t)handle;
    if (!st || !st->hEdit) return UINT64_MAX;
    free(st->cached_text);
    st->cached_text = NULL;
    st->cached_text_len = 0;
    wchar_t *wide = read_wide(st->hEdit, st->use_richedit);
    if (!wide) return UINT64_MAX;
    int count = (int)wcslen(wide);
    if (count) st->cached_text = wide_to_utf8_alloc(wide, count, &st->cached_text_len);
    free(wide);
    if (count && !st->cached_text) return UINT64_MAX;
    return st->cached_text_len;
}

uint64_t bloodedit_host_get_editor_text(uint64_t handle, uint8_t *buf, size_t cap) {
    Win32Bridge *st = (Win32Bridge *)(uintptr_t)handle;
    if (st == NULL || buf == NULL || cap == 0 || st->cached_text == NULL || st->cached_text_len == 0) {
        return 0;
    }
    size_t n = (st->cached_text_len < cap) ? st->cached_text_len : cap;
    memcpy(buf, st->cached_text, n);
    return (uint64_t)n;
}

uint64_t bloodedit_host_get_payload_len(uint64_t handle, uint32_t slot) {
    Win32Bridge *st = (Win32Bridge *)(uintptr_t)handle;
    if (st == NULL || slot >= 2) {
        return 0;
    }
    return (uint64_t)st->payload_len[slot];
}

uint64_t bloodedit_host_get_payload(uint64_t handle, uint32_t slot, uint8_t *buf, size_t cap) {
    Win32Bridge *st = (Win32Bridge *)(uintptr_t)handle;
    if (st == NULL || slot >= 2 || buf == NULL || cap == 0 || st->payload[slot] == NULL) {
        return 0;
    }
    size_t n = (st->payload_len[slot] < cap) ? st->payload_len[slot] : cap;
    memcpy(buf, st->payload[slot], n);
    return (uint64_t)n;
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
    Win32Bridge *st = (Win32Bridge *)(uintptr_t)handle;
    if (st == NULL || st->hMenu == NULL) {
        return;
    }
    st->dirty = dirty;
    EnableMenuItem(st->hMenu, IDM_EDIT_UNDO, MF_BYCOMMAND | (can_undo ? MF_ENABLED : MF_GRAYED));
    EnableMenuItem(st->hMenu, IDM_EDIT_REDO, MF_BYCOMMAND | (can_redo ? MF_ENABLED : MF_GRAYED));
    CheckMenuItem(st->hMenu, IDM_FMT_EOL_CRLF, MF_BYCOMMAND | (eol_mode == BE_EOL_CRLF ? MF_CHECKED : MF_UNCHECKED));
    CheckMenuItem(st->hMenu, IDM_FMT_EOL_LF, MF_BYCOMMAND | (eol_mode == BE_EOL_LF ? MF_CHECKED : MF_UNCHECKED));
    CheckMenuItem(st->hMenu, IDM_FMT_EOL_CR, MF_BYCOMMAND | (eol_mode == BE_EOL_CR ? MF_CHECKED : MF_UNCHECKED));
    CheckMenuItem(st->hMenu, IDM_FMT_BOM, MF_BYCOMMAND | (has_bom ? MF_CHECKED : MF_UNCHECKED));
    CheckMenuItem(st->hMenu, IDM_FMT_WRAP, MF_BYCOMMAND | (word_wrap ? MF_CHECKED : MF_UNCHECKED));
}

void bloodedit_host_set_word_wrap(uint64_t handle, int32_t enabled) {
    Win32Bridge *st = (Win32Bridge *)(uintptr_t)handle;
    if (st == NULL || st->hEdit == NULL) {
        return;
    }
    if (st->use_richedit) {
        st->word_wrap = enabled;
        SendMessageW(st->hEdit, EM_SETTARGETDEVICE, 0, enabled ? 0 : 1);
    }
}

void bloodedit_host_open_find_dialog(uint64_t handle, int32_t replace_mode, const uint8_t *query, size_t qlen) {
    Win32Bridge *st = (Win32Bridge *)(uintptr_t)handle;
    if (st == NULL || st->hwnd == NULL) {
        return;
    }
    if (st->hFindDlg != NULL && IsWindow(st->hFindDlg)) {
        DestroyWindow(st->hFindDlg);
        st->hFindDlg = NULL;
    }
    if (query != NULL && qlen > 0) {
        wchar_t *wq = utf8_to_wide_alloc(query, qlen);
        if (wq != NULL) {
            copy_wide_bounded(st->find_buf, BE_FIND_BUF_CHARS, wq);
            free(wq);
        }
    }

    memset(&st->fr, 0, sizeof(st->fr));
    st->fr.lStructSize = sizeof(st->fr);
    st->fr.hwndOwner = st->hwnd;
    st->find_dlg_is_replace = replace_mode ? 1 : 0;
    st->fr.Flags = FR_HIDEWHOLEWORD | (st->find_flags & FR_MATCHCASE) |
                   (replace_mode ? FR_DOWN : (st->find_flags & FR_DOWN));
    st->fr.lpstrFindWhat = st->find_buf;
    st->fr.wFindWhatLen = BE_FIND_BUF_CHARS;
    st->fr.lpstrReplaceWith = st->replace_buf;
    st->fr.wReplaceWithLen = BE_FIND_BUF_CHARS;

    if (replace_mode) {
        st->hFindDlg = ReplaceTextW(&st->fr);
    } else {
        st->hFindDlg = FindTextW(&st->fr);
    }
    localize_find(st);
    if (!st->hFindDlg) MessageBoxW(st->hwnd, st->zh ? L"无法打开查找窗口。" : L"Cannot open Find dialog.", L"BloodEdit", MB_ICONERROR);
}

#define OPEN_PATTERNS L"*.txt;*.md;*.markdown;*.blood;*.c;*.h;*.json;*.toml;*.xml;*.csv;*.log\0"
#define MD_FILTERS L"Markdown (*.md)\0*.md\0Markdown (*.markdown)\0*.markdown\0"
#define ALL_EN L"All Files (*.*)\0*.*\0"
#define ALL_ZH L"所有文件 (*.*)\0*.*\0"
static const wchar_t OPEN_EN[] = L"Text & Source (*.txt;*.md;*.markdown;…)\0" OPEN_PATTERNS MD_FILTERS ALL_EN;
static const wchar_t OPEN_ZH[] = L"文本和源文件 (*.txt;*.md;*.markdown;…)\0" OPEN_PATTERNS MD_FILTERS ALL_ZH;
#include "save_name.h"

static void suggest_save_folder(IFileSaveDialog *dialog, wchar_t *path, wchar_t *leaf) {
    if (!save_drive_path(path)) return;
    wchar_t first = *leaf;
    *leaf = 0;
    for (wchar_t *p = path; p < leaf; ++p)
        if (*p == L'/') *p = L'\\';
    IShellItem *folder = NULL;
    HRESULT hr = SHCreateItemFromParsingName(path, NULL, &IID_IShellItem, (void **)&folder);
    *leaf = first;
    if (SUCCEEDED(hr)) {
        // A moved or unavailable directory must not prevent saving elsewhere.
        IFileSaveDialog_SetFolder(dialog, folder);
        IShellItem_Release(folder);
    }
}

static HRESULT choose_save_path(Win32Bridge *st, wchar_t *hint, PWSTR *path) {
    const COMDLG_FILTERSPEC types[] = {
        {st->zh ? L"文本 (*.txt)" : L"Text (*.txt)", L"*.txt"},
        {L"Markdown (*.md)", L"*.md"},
        {L"Markdown (*.markdown)", L"*.markdown"},
        {st->zh ? L"所有文件 (*.*)" : L"All Files (*.*)", L"*.*"}
    };
    _Static_assert(ARRAYSIZE(types) == SAVE_ALL, "Save filter count");
    wchar_t *leaf = save_leaf(hint);
    if (!*leaf || !st->com_initialized) return E_FAIL;
    UINT index = save_type(leaf);
    IFileSaveDialog *dialog = NULL;
    HRESULT hr = CoCreateInstance(&CLSID_FileSaveDialog, NULL, CLSCTX_INPROC_SERVER,
                                  &IID_IFileSaveDialog, (void **)&dialog);
    if (FAILED(hr)) return hr;

    FILEOPENDIALOGOPTIONS options;
    hr = IFileSaveDialog_GetOptions(dialog, &options);
    if (SUCCEEDED(hr)) hr = IFileSaveDialog_SetOptions(dialog, options | FOS_FORCEFILESYSTEM |
        FOS_OVERWRITEPROMPT | FOS_PATHMUSTEXIST | FOS_NOCHANGEDIR);
    if (SUCCEEDED(hr)) hr = IFileSaveDialog_SetTitle(dialog, st->zh ? L"另存为" : L"Save As");
    if (SUCCEEDED(hr)) hr = IFileSaveDialog_SetFileTypes(dialog, ARRAYSIZE(types), types);
    if (SUCCEEDED(hr)) hr = IFileSaveDialog_SetFileTypeIndex(dialog, index);
    // The Shell updates the default on type changes before prompting for overwrite.
    if (SUCCEEDED(hr)) hr = IFileSaveDialog_SetDefaultExtension(dialog, save_extension(index));
    if (SUCCEEDED(hr)) {
        suggest_save_folder(dialog, hint, leaf);
        hr = IFileSaveDialog_SetFileName(dialog, leaf);
    }
    if (SUCCEEDED(hr)) hr = IFileSaveDialog_Show(dialog, st->hwnd);
    if (hr == S_OK) {
        IShellItem *result = NULL;
        hr = IFileSaveDialog_GetResult(dialog, &result);
        if (SUCCEEDED(hr)) {
            hr = IShellItem_GetDisplayName(result, SIGDN_FILESYSPATH, path);
            IShellItem_Release(result);
        }
    }
    IFileSaveDialog_Release(dialog);
    return hr;
}

int32_t bloodedit_host_dialog_open_file(uint64_t handle, uint8_t *buf, size_t cap, uint64_t *out_len) {
    Win32Bridge *st = (Win32Bridge *)(uintptr_t)handle;
    if (out_len != NULL) {
        *out_len = 0;
    }
    if (st == NULL || st->hwnd == NULL || buf == NULL || cap == 0) {
        return 0;
    }

    wchar_t path_buf[4096];
    path_buf[0] = L'\0';

    OPENFILENAMEW ofn;
    memset(&ofn, 0, sizeof(ofn));
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner = st->hwnd;
    ofn.lpstrFilter = st->zh ? OPEN_ZH : OPEN_EN;
    ofn.lpstrTitle = st->zh ? L"打开" : L"Open";
    ofn.nFilterIndex = 1;
    ofn.lpstrFile = path_buf;
    ofn.nMaxFile = (DWORD)(sizeof(path_buf) / sizeof(path_buf[0]));
    ofn.Flags = OFN_PATHMUSTEXIST | OFN_FILEMUSTEXIST | OFN_HIDEREADONLY | OFN_NOCHANGEDIR;

    if (!GetOpenFileNameW(&ofn)) {
        if (CommDlgExtendedError()) MessageBoxW(st->hwnd, st->zh ? L"文件对话框出错。" : L"File dialog failed.", L"BloodEdit", MB_ICONERROR);
        return 0;
    }

    size_t u8_len = 0;
    uint8_t *u8 = wide_to_utf8_alloc(path_buf, (int)wcslen(path_buf), &u8_len);
    if (u8 == NULL || u8_len == 0 || u8_len > cap) {
        MessageBoxW(st->hwnd, st->zh ? L"无法用 UTF-8 表示此路径。" : L"Cannot represent this path in UTF-8.", L"BloodEdit", MB_ICONERROR);
        free(u8);
        return 0;
    }
    memcpy(buf, u8, u8_len);
    free(u8);
    if (out_len != NULL) {
        *out_len = u8_len;
    }
    return 1;
}

int32_t bloodedit_host_dialog_save_file(
    uint64_t handle,
    const uint8_t *def_name, size_t def_len,
    uint8_t *buf, size_t cap,
    uint64_t *out_len
) {
    Win32Bridge *st = (Win32Bridge *)(uintptr_t)handle;
    if (out_len != NULL) {
        *out_len = 0;
    }
    if (st == NULL || st->hwnd == NULL || buf == NULL || cap == 0) {
        return 0;
    }

    wchar_t *hint = utf8_to_wide_alloc(def_name, def_len);
    PWSTR path = NULL;
    HRESULT hr = hint ? choose_save_path(st, hint, &path) : E_INVALIDARG;
    free(hint);
    if (hr != S_OK || !path) {
        CoTaskMemFree(path);
        if (hr != HRESULT_FROM_WIN32(ERROR_CANCELLED))
            MessageBoxW(st->hwnd, st->zh ? L"无法选择保存路径。" : L"Cannot select a save path.", L"BloodEdit", MB_ICONERROR);
        return 0;
    }

    // Use exactly the filesystem path that the Shell confirmed, or fail.
    size_t u8_len = 0;
    size_t n = wcslen(path);
    uint8_t *u8 = n <= INT_MAX ? wide_to_utf8_alloc(path, (int)n, &u8_len) : NULL;
    CoTaskMemFree(path);
    if (u8 == NULL || u8_len == 0 || u8_len > cap) {
        MessageBoxW(st->hwnd, st->zh ? L"无法用 UTF-8 表示此路径。" : L"Cannot represent this path in UTF-8.", L"BloodEdit", MB_ICONERROR);
        free(u8);
        return 0;
    }
    memcpy(buf, u8, u8_len);
    free(u8);
    if (out_len != NULL) {
        *out_len = u8_len;
    }
    return 1;
}

int32_t bloodedit_host_confirm_discard(
    uint64_t handle,
    const uint8_t *title, size_t tlen,
    const uint8_t *msg, size_t mlen
) {
    Win32Bridge *st = (Win32Bridge *)(uintptr_t)handle;
    HWND owner = (st != NULL) ? st->hwnd : NULL;
    wchar_t *wt = utf8_to_wide_alloc(title, tlen);
    wchar_t *wm = utf8_to_wide_alloc(msg, mlen);
    int res = MessageBoxW(
        owner,
        (wm != NULL) ? wm : (st && st->zh ? L"保存更改？" : L"Save changes?"),
        (wt != NULL) ? wt : L"BloodEdit",
        MB_YESNOCANCEL | MB_ICONWARNING | MB_DEFBUTTON1
    );
    free(wt);
    free(wm);
    if (res == IDYES) {
        return BE_CONFIRM_YES;
    }
    if (res == IDNO) {
        return BE_CONFIRM_NO;
    }
    return BE_CONFIRM_CANCEL;
}

void bloodedit_host_show_message(
    uint64_t handle,
    int32_t is_error,
    const uint8_t *title, size_t tlen,
    const uint8_t *msg, size_t mlen
) {
    Win32Bridge *st = (Win32Bridge *)(uintptr_t)handle;
    HWND owner = (st != NULL) ? st->hwnd : NULL;
    wchar_t *wt = utf8_to_wide_alloc(title, tlen);
    wchar_t *wm = utf8_to_wide_alloc(msg, mlen);
    MessageBoxW(
        owner,
        (!st && load_language()) ? L"无法创建 Windows 编辑器控件。" : (wm != NULL) ? wm : L"",
        (wt != NULL) ? wt : L"BloodEdit",
        MB_OK | (is_error ? MB_ICONERROR : MB_ICONINFORMATION)
    );
    free(wt);
    free(wm);
}

#endif /* _WIN32 */

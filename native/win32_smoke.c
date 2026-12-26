#ifdef NDEBUG
#undef NDEBUG
#endif
/* Standalone Windows test. Include the bridge to inspect the real child handles
   and drive both control implementations without adding test-only ABI symbols. */
#include <assert.h>
#define UNICODE
#define _UNICODE
#define COBJMACROS
#define WIN32_LEAN_AND_MEAN
#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0A00
#endif
#include <windows.h>
#include <winreg.h>
#include <wchar.h>
#include <shobjidl.h>

/* Configure the real Shell dialog, but stop before any modal UI or write. */
static unsigned save_shows;
static HRESULT cancel_save(IFileSaveDialog *dialog, HWND owner) {
    FILEOPENDIALOGOPTIONS options = 0;
    DWORD required = FOS_FORCEFILESYSTEM | FOS_OVERWRITEPROMPT | FOS_PATHMUSTEXIST | FOS_NOCHANGEDIR;
    assert(owner && SUCCEEDED(IFileSaveDialog_GetOptions(dialog, &options)));
    assert((options & required) == required);
    ++save_shows;
    return HRESULT_FROM_WIN32(ERROR_CANCELLED);
}
#undef IFileSaveDialog_Show
#define IFileSaveDialog_Show cancel_save

/* A failing GetMessage must switch to a working queue without requesting
   Close or warning repeatedly. Deliver a real command to the window. */
static unsigned warnings, deliveries;
static HWND destination;
static WPARAM command;
static BOOL mock_peek(MSG *msg) {
    assert(destination && deliveries < 2);
    ++deliveries;
    *msg = (MSG){.hwnd = destination, .message = WM_COMMAND, .wParam = command};
    return TRUE;
}
static int mock_warning(HWND owner, LPCWSTR text, LPCWSTR title, UINT flags) {
    assert(owner && text && title && flags == MB_ICONWARNING);
    ++warnings;
    return IDOK;
}
#define MessageBoxW mock_warning
#define GetMessageW(msg, hwnd, min, max) (-1)
#define PeekMessageW(msg, hwnd, min, max, flags) mock_peek(msg)

/* Keep tests out of the real user profile while exercising the production
   registry arguments and loading a second time after a live menu change. */
static DWORD preference = MAXDWORD, legacy = MAXDWORD;
static int deny_write, ctrl_down, shift_down;
static SHORT mock_key(int key) {
    return ((key == VK_CONTROL && ctrl_down) || (key == VK_SHIFT && shift_down)) ? -1 : 0;
}
static LSTATUS mock_read(HKEY key, LPCWSTR path, LPCWSTR name, DWORD flags,
                         LPDWORD type, PVOID data, LPDWORD bytes) {
    int old = !wcscmp(path, L"Software\\BloodPad");
    assert(key == HKEY_CURRENT_USER && (old || !wcscmp(path, L"Software\\BloodEdit")));
    assert(!wcscmp(name, L"Language") && flags == RRF_RT_REG_DWORD && !type);
    assert(*bytes == sizeof(DWORD));
    DWORD value = old ? legacy : preference;
    if (value == MAXDWORD) return ERROR_FILE_NOT_FOUND;
    *(DWORD *)data = value;
    return ERROR_SUCCESS;
}

static LSTATUS mock_write(HKEY key, LPCWSTR path, LPCWSTR name, DWORD type,
                          const void *data, DWORD bytes) {
    assert(key == HKEY_CURRENT_USER && !wcscmp(path, L"Software\\BloodEdit"));
    assert(!wcscmp(name, L"Language") && type == REG_DWORD && bytes == sizeof(DWORD));
    if (deny_write) return ERROR_ACCESS_DENIED;
    preference = *(const DWORD *)data;
    return ERROR_SUCCESS;
}

#define GetKeyState mock_key
#define RegGetValueW mock_read
#define RegSetKeyValueW mock_write
#include "win32_bridge.c"
#include <stdio.h>

// Inspect the requested clipboard format without reading or replacing the
// desktop clipboard. Test the real subclass and command routes.
static int paste_count;
static LRESULT CALLBACK paste_probe(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp,
                                    UINT_PTR id, DWORD_PTR ref) {
    (void)id;
    (void)ref;
    if (msg == EM_PASTESPECIAL) {
        assert(wp == CF_UNICODETEXT && lp == 0);
        ++paste_count;
        return 0;
    }
    return DefSubclassProc(hwnd, msg, wp, lp);
}

static void check_keys(Win32Bridge *st) {
    const unsigned keys[] = {'B','I','U','L','E','J','R','1','2','5',VK_OEM_PLUS,
                             VK_OEM_COMMA,VK_OEM_PERIOD};
    for (size_t i = 0; i < sizeof(keys)/sizeof(keys[0]); ++i)
        assert(source_key(keys[i], 1, 1, 0) == KEY_BLOCK_FORMAT);
    assert(source_key('I', 1, 0, 0) == KEY_BLOCK_FORMAT);
    assert(source_key('V', 1, 0, 1) == KEY_DEFAULT);
    assert(source_key('C', 1, 0, 0) == KEY_DEFAULT);
    assert(source_key('S', 1, 0, 0) == KEY_DEFAULT);
    assert(SetWindowSubclass(st->hEdit, paste_probe, 2, 0));
    ctrl_down = 1;
    SendMessageW(st->hEdit, WM_KEYDOWN, 'V', 0);
    SendMessageW(st->hEdit, WM_CHAR, 0x16, 0);
    ctrl_down = 0;
    shift_down = 1;
    SendMessageW(st->hEdit, WM_KEYDOWN, VK_INSERT, 0);
    shift_down = 0;
    SendMessageW(st->hEdit, WM_PASTE, 0, 0);
    SendMessageW(st->hwnd, WM_COMMAND, IDM_EDIT_PASTE, 0);
    assert(paste_count == 4);
    SetFocus(st->preview);
    if (GetFocus() == st->preview) {
        SendMessageW(st->hwnd, WM_COMMAND, IDM_EDIT_PASTE, 0);
        assert(paste_count == 4);
    } else {
        puts("Skipped preview paste routing: preview did not receive focus");
    }
    SetFocus(st->hEdit);
    RemoveWindowSubclass(st->hEdit, paste_probe, 2);
}

static void check_font(HWND edit, int heading) {
    ITextDocument *doc = text_document(edit);
    ITextRange *range = NULL;
    ITextFont *font = NULL;
    LONG bold, italic, underline;
    float size;
    assert(doc && SUCCEEDED(ITextDocument_Range(doc, 0, 1, &range)));
    assert(SUCCEEDED(ITextRange_GetFont(range, &font)));
    assert(SUCCEEDED(ITextFont_GetBold(font, &bold)) && bold == (heading ? tomTrue : tomFalse));
    assert(SUCCEEDED(ITextFont_GetItalic(font, &italic)) && italic == tomFalse);
    assert(SUCCEEDED(ITextFont_GetUnderline(font, &underline)) && underline == tomNone);
    assert(SUCCEEDED(ITextFont_GetSize(font, &size)) && size == (heading ? 16.0f : 11.0f));
    ITextFont_Release(font);
    ITextRange_Release(range);
    ITextDocument_Release(doc);
}

static void check_scroll(uint64_t h, Win32Bridge *st) {
    uint8_t lines[400], styles[400] = {0};
    for (size_t i = 0; i < sizeof(lines); ++i) lines[i] = i % 2 ? '\n' : 'x';
    assert(bloodedit_host_set_editor_text(h, lines, sizeof(lines), 0, 0));
    BloodEditHostEvent ev;
    assert(pop_event(st, &ev) && ev.kind == BE_EV_RENDER);
    bloodedit_host_render(h, lines, sizeof(lines), styles, sizeof(styles));
    SendMessageW(st->preview, EM_LINESCROLL, 0, 40);
    LRESULT first = SendMessageW(st->preview, EM_GETFIRSTVISIBLELINE, 0, 0);
    assert(first > 0);
    lines[0] = 'y';
    assert(bloodedit_host_set_editor_text(h, lines, sizeof(lines), 0, 0));
    assert(GetWindowTextLengthW(st->preview) > 0);
    assert(pop_event(st, &ev) && ev.kind == BE_EV_RENDER);
    bloodedit_host_render(h, lines, sizeof(lines), styles, sizeof(styles));
    assert(SendMessageW(st->preview, EM_GETFIRSTVISIBLELINE, 0, 0) == first);
    SendMessageW(st->hwnd, WM_COMMAND, IDM_PREVIEW, 0);
    assert(!st->split && !GetWindowTextLengthW(st->preview));
    assert(bloodedit_host_set_editor_text(h, (const uint8_t *)"new", 3, 0, 0));
    bloodedit_host_mode(h, (const uint8_t *)"b.md", 4, 1);
    SendMessageW(st->hwnd, WM_COMMAND, IDM_PREVIEW, 0);
    assert(st->split && !GetWindowTextLengthW(st->preview));
    assert(pop_event(st, &ev) && ev.kind == BE_EV_RENDER);
    bloodedit_host_render(h, (const uint8_t *)"new", 3, styles, 3);
    assert(GetWindowTextLengthW(st->preview) == 3);
    bloodedit_host_mode(h, NULL, 0, 1);
    assert(!GetWindowTextLengthW(st->preview));
    SendMessageW(st->hwnd, WM_COMMAND, IDM_PREVIEW, 0);
}

static void check_priority(Win32Bridge *st) {
    BloodEditHostEvent ev;
    SendMessageW(st->hwnd, WM_TIMER, MD_TIMER, 0);
    assert(st->pending_render && !st->command.kind);
    SendMessageW(st->hwnd, WM_CLOSE, 0, 0);
    SendMessageW(st->hwnd, WM_TIMER, MD_TIMER, 0);
    assert(pop_event(st, &ev) && ev.kind == BE_EV_TEXT_CHANGED);
    assert(pop_event(st, &ev) && ev.kind == BE_EV_CLOSE_REQ);
    assert(pop_event(st, &ev) && ev.kind == BE_EV_RENDER);
    assert(!pop_event(st, &ev));
    deny_write = 1;
    int zh = st->zh;
    SendMessageW(st->hwnd, WM_TIMER, MD_TIMER, 0);
    SendMessageW(st->hwnd, WM_COMMAND, zh ? IDM_LANGUAGE_EN : IDM_LANGUAGE_ZH, 0);
    assert(pop_event(st, &ev) && ev.kind == BE_EV_LANGUAGE && !st->command.kind);
    assert(ev.flags == (BE_LANGUAGE_SAVE_FAILED | (zh ? 0u : BE_LANGUAGE_CHINESE)));
    assert(load_language() == zh && st->zh != zh);
    deny_write = 0;
    // A synchronous command during the later warning can use the vacant slot.
    SendMessageW(st->hwnd, WM_COMMAND, IDM_FILE_SAVE, 0);
    assert(pop_event(st, &ev) && ev.kind == BE_EV_TEXT_CHANGED);
    assert(pop_event(st, &ev) && ev.kind == BE_EV_CMD_SAVE);
    assert(pop_event(st, &ev) && ev.kind == BE_EV_RENDER);
    st->in_ime = 1;
    SendMessageW(st->hEdit, WM_IME_ENDCOMPOSITION, 0, 0);
    assert(!st->in_ime && pop_event(st, &ev) && ev.kind == BE_EV_TEXT_CHANGED);
    assert(KillTimer(st->hwnd, MD_TIMER) || st->pending_render);
}

/* Only synthetic test strings are printed; preserve the strict assertion. */
static void assert_literal(const char *case_name, int rich, const wchar_t *actual, const wchar_t *expected) {
    if (!actual || wcscmp(actual, expected)) {
        fprintf(stderr, "%s (rich=%d) text mismatch\n", case_name, rich);
        if (actual) {
            fprintf(stderr, "actual UTF-16:");
            for (size_t n = 0; actual[n] && n < 80; ++n)
                fprintf(stderr, " %04x", (unsigned)actual[n]);
            fprintf(stderr, "\n");
        } else fprintf(stderr, "actual: null\n");
        fprintf(stderr, "expected UTF-16:");
        for (size_t n = 0; expected[n] && n < 80; ++n)
            fprintf(stderr, " %04x", (unsigned)expected[n]);
        fprintf(stderr, "\n");
        fflush(stderr);
    }
    assert(actual && !wcscmp(actual, expected));
}

static void exercise(uint64_t h, int rich) {
    Win32Bridge *st = (Win32Bridge *)(uintptr_t)h;
    st->use_richedit = rich;
    const uint8_t literal_source[] = u8"{\\rtf1 <script>中😀}";
    assert(bloodedit_host_set_editor_text(h, literal_source, sizeof(literal_source) - 1, 0, 0));
    wchar_t *literal_readback = read_wide(st->hEdit, rich);
    assert_literal("source RTF signature", rich, literal_readback, L"{\\rtf1 <script>中😀}");
    free(literal_readback);
    const uint8_t text[] = u8"中\n😀\n\n尾\n";
    uint64_t start = rich ? 2 : 3;
    assert(bloodedit_host_set_editor_text(h, text, sizeof(text) - 1, start, start + 2));
    uint64_t s, e;
    read_control_selection(st, &s, &e);
    assert(s == start && e == start + 2);
    wchar_t selected[8] = {0};
    if (rich) {
        assert(SendMessageW(st->hEdit, EM_GETSELTEXT, 0, (LPARAM)selected) == 2);
        assert(wcscmp(selected, L"\U0001f600") == 0);
    }
    bloodedit_host_mode(h, (const uint8_t *)"a.MARKDOWN", 10, 1);
    assert(st->markdown && st->preview);
    SendMessageW(st->hwnd, WM_COMMAND, IDM_PREVIEW, 0);
    assert(st->split && (GetWindowLongW(st->preview, GWL_STYLE) & ES_READONLY));
    SendMessageW(st->hwnd, WM_COMMAND, rich ? IDM_LANGUAGE_ZH : IDM_LANGUAGE_EN, 0);
    BloodEditHostEvent lang;
    assert(pop_event(st, &lang) && lang.kind == BE_EV_LANGUAGE && lang.flags == (unsigned)rich);
    assert(load_language() == rich && st->split && st->zh == rich);
    assert((GetMenuState(st->hMenu, IDM_PREVIEW, MF_BYCOMMAND) & MF_CHECKED) != 0);
    assert(pop_event(st, &lang) && lang.kind == BE_EV_RENDER);
    if (rich) {
        check_keys(st);
        // Drain a redundant selection notification from the focus round trip.
        assert(!pop_event(st, &lang));
        st->suppress_change++;
        ITextDocument *doc = text_document(st->hEdit);
        assert(doc);
        style_range(doc, 0, 1, MD_HEAD | MD_ITALIC, 1);
        ITextDocument_Release(doc);
        st->suppress_change--;
    }
    uint8_t styles[sizeof(text)-1] = {1,1,1};
    st->in_ime = 1;
    bloodedit_host_render(h, text, sizeof(styles), styles, sizeof(styles));
    assert(!st->colored);
    st->in_ime = 0;
    bloodedit_host_render(h, NULL, sizeof(styles), styles, sizeof(styles));
    assert(!st->colored);
    bloodedit_host_render(h, text, sizeof(styles), NULL, sizeof(styles));
    assert(!st->colored);
    bloodedit_host_render(h, NULL, 0, NULL, 0);
    assert(!GetWindowTextLengthW(st->preview));
    bloodedit_host_render(h, text, sizeof(styles), styles, sizeof(styles));
    assert(!st->pending_text && !st->pending_selection);
    read_control_selection(st, &s, &e);
    assert(s == start && e == start + 2);
    wchar_t *rendered = read_wide(st->preview, st->preview_rich);
    assert_literal("preview emoji and line breaks", rich, rendered, rich ? L"中\r😀\r\r尾\r" : L"中\r\n😀\r\n\r\n尾\r\n");
    free(rendered);
    if (rich) {
        ITextDocument *doc = text_document(st->hEdit);
        assert(doc);
        ITextRange *range = NULL;
        ITextFont *font = NULL;
        LONG color = 0;
        assert(SUCCEEDED(ITextDocument_Range(doc, 0, 1, &range)));
        assert(SUCCEEDED(ITextRange_GetFont(range, &font)));
        assert(SUCCEEDED(ITextFont_GetForeColor(font, &color)) && color == RGB(96,48,161));
        ITextFont_Release(font);
        ITextRange_Release(range);
        ITextDocument_Release(doc);
        check_font(st->hEdit, 0);
        check_font(st->preview, 1);
        bloodedit_host_render(h, NULL, 0, styles, 1);
        check_font(st->preview, 0);
        preview_text(st, L"", NULL, 0);
        preview_text(st, L"plain", NULL, 0);
        check_font(st->preview, 0);
    }
    const wchar_t literal[] = L"{\\rtf1 <script>![x](../../file)[x](https://example.invalid)}";
    preview_text(st, literal, NULL, 0);
    rendered = read_wide(st->preview, st->preview_rich);
    assert_literal("preview RTF signature", rich, rendered, literal);
    free(rendered);
    bloodedit_host_render(h, NULL, 0, styles, 1);
    assert(!st->colored && !st->pending_text);
    rendered = read_wide(st->preview, st->preview_rich);
    assert(rendered && wcsstr(rendered, rich ? L"暂停" : L"paused"));
    free(rendered);
    SendMessageW(st->hwnd, WM_COMMAND, IDM_PREVIEW, 0);
    assert(!st->split);
    bloodedit_host_mode(h, (const uint8_t *)"a.txt", 5, 0);
    assert(!st->markdown);
    assert(!bloodedit_host_set_editor_text(h, (const uint8_t *)"A\0B", 3, 0, 0));
    uint8_t buf[128];
    uint64_t len = bloodedit_host_get_editor_text_len(h);
    assert(len > 0 && len < sizeof(buf));
    assert(bloodedit_host_get_editor_text(h, buf, sizeof(buf)) == len);
    buf[len] = 0;
    assert(strcmp((char *)buf, rich ? u8"中\r😀\r\r尾\r" : u8"中\r\n😀\r\n\r\n尾\r\n") == 0);

    SendMessageW(st->hEdit, EM_REPLACESEL, TRUE, (LPARAM)L"X");
    assert(st->pending_text);
    SendMessageW(st->hwnd, WM_COMMAND, IDM_FILE_SAVE, 0);
    BloodEditHostEvent event;
    assert(pop_event(st, &event) && event.kind == BE_EV_TEXT_CHANGED);
    assert(event.sel_start == start + 1 && event.sel_end == start + 1);
    assert(pop_event(st, &event) && event.kind == BE_EV_CMD_SAVE);
    assert(!pop_event(st, &event));
    SendMessageW(st->hwnd, WM_CLOSE, 0, 0);
    assert(pop_event(st, &event) && event.kind == BE_EV_TEXT_CHANGED);
    assert(pop_event(st, &event) && event.kind == BE_EV_CLOSE_REQ);
    assert(IsWindow(st->hwnd));
    // EM_GETSEL's packed return value loses positions beyond 16 bits.
    size_t count = 70000;
    uint8_t *large = malloc(count);
    assert(large);
    memset(large, 'a', count);
    for (size_t i = 79; i < count; i += 80) large[i] = '\n';
    assert(bloodedit_host_set_editor_text(h, large, count, 67000, 67010));
    free(large);
    read_control_selection(st, &s, &e);
    assert(s == 67000 && e == 67010);
    assert(bloodedit_host_set_editor_text(h, NULL, 0, 0, 0));
    assert(bloodedit_host_get_editor_text_len(h) == 0);
    SendMessageW(st->hwnd, WM_COMMAND, IDM_PREVIEW, 0);
    check_scroll(h, st);
    bloodedit_host_mode(h, (const uint8_t *)"b.md", 4, 1);
    check_priority(st);
}

int main(void) {
    legacy = 1;
    assert(load_language() == 1 && preference == MAXDWORD);
    preference = 7;
    assert(load_language() == 1 && preference == 7);
    assert(save_language(0) && load_language() == 0 && legacy == 1);
    legacy = preference = MAXDWORD;
    uint64_t h = bloodedit_host_create((const uint8_t *)"Smoke", 5, 640, 480);
    assert(h && !(bloodedit_host_caps(h) & BE_CAP_CRLF_INDICES));
    const char *hints[] = {"Untitled.txt", "a.md", "a.markdown", "notes.json", "README"};
    for (unsigned i = 0; i < ARRAYSIZE(hints); ++i) {
        uint8_t out[32] = {42};
        uint64_t n = 99;
        assert(!bloodedit_host_dialog_save_file(h, (const uint8_t *)hints[i],
                                                strlen(hints[i]), out, sizeof(out), &n));
        assert(!n && out[0] == 42 && save_shows == i + 1);
    }
    assert(save_type(L"中文.MD") == 2 && save_type(L"中文.markdown") == 3);
    assert(!wcscmp(save_extension(3), L"markdown") && !wcscmp(save_extension(2), L"md"));
    assert(save_type(L"README") == SAVE_ALL && !*save_extension(SAVE_ALL));
    assert(save_type(L"notes.json") == SAVE_ALL);
    assert(choose_chinese(1, 0) && !choose_chinese(0, 1));
    assert(choose_chinese(MAXDWORD, 1) && !choose_chinese(2, 0));
    HMENU chinese = build_main_menu(1, 1);
    assert(GetMenuState(chinese, IDM_LANGUAGE_ZH, MF_BYCOMMAND) & MF_CHECKED);
    DestroyMenu(chinese);
    exercise(h, 1);
    Win32Bridge *st = (Win32Bridge *)(uintptr_t)h;
    bloodedit_host_open_find_dialog(h, 1, (const uint8_t *)"query", 5);
    assert(st->hFindDlg);
    HWND label = find_label(st->hFindDlg, edt1);
    HWND replacement = find_label(st->hFindDlg, edt2);
    assert(label && replacement && label != replacement);
    wchar_t value[64];
    st->zh = 1;
    localize_find(st);
    assert(GetWindowTextW(label, value, 64) && !wcscmp(value, L"查找内容(&N)"));
    assert(GetWindowTextW(replacement, value, 64) && !wcscmp(value, L"替换为(&P)"));
    assert(GetDlgItemTextW(st->hFindDlg, edt1, value, 64) && !wcscmp(value, L"query"));
    BloodEditHostEvent find;
    st->fr.Flags = FR_REPLACEALL | FR_MATCHCASE;
    SendMessageW(st->hwnd, WM_TIMER, MD_TIMER, 0);
    SendMessageW(st->hwnd, st->msgFindReplace, 0, (LPARAM)&st->fr);
    assert(pop_event(st, &find) && find.kind == BE_EV_TEXT_CHANGED);
    assert(pop_event(st, &find) && find.kind == BE_EV_REPLACE_ALL && find.flags == BE_FIND_MATCH_CASE);
    assert(st->payload_len[0] == 5 && !memcmp(st->payload[0], "query", 5));
    assert(pop_event(st, &find) && find.kind == BE_EV_RENDER);
    DestroyWindow(st->hFindDlg);
    st->hFindDlg = NULL;
    DestroyWindow(st->preview);
    st->preview_rich = 0;
    st->preview = CreateWindowExW(0, L"EDIT", L"", WS_CHILD | WS_VSCROLL | ES_MULTILINE | ES_AUTOVSCROLL | ES_READONLY,
                                  0, 0, 0, 0, st->hwnd, NULL, GetModuleHandleW(NULL), NULL);
    exercise(h, 0);
    while (pop_event(st, &find)) {}
    destination = st->hwnd;
    command = IDM_FILE_SAVE;
    for (unsigned i = 0; i < 2; ++i) {
        assert(bloodedit_host_wait_event(h, &find) && find.kind == BE_EV_TEXT_CHANGED);
        assert(bloodedit_host_wait_event(h, &find) && find.kind == BE_EV_CMD_SAVE);
    }
    assert(st->pump_failed && warnings == 1 && !st->destroyed);
    DestroyWindow(st->hwnd);
    assert(st->destroyed && !st->preview && !st->hEdit);
    bloodedit_host_destroy(h);
    puts("RichEdit and EDIT smoke passed");
    return 0;
}

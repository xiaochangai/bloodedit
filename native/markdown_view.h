/* Private Win32 view. Blood supplies a style byte per canonical UTF-8 byte.
   Never feed document bytes to a rich text parser or select source text. */
#include "markdown_projection.h"
#define MD_TIMER 73

static int markdown_path(const wchar_t *path) {
    const wchar_t *ext = wcsrchr(path, L'.');
    return ext && (!_wcsicmp(ext, L".md") || !_wcsicmp(ext, L".markdown"));
}

static void request_render(Win32Bridge *st) {
    KillTimer(st->hwnd, MD_TIMER);
    st->pending_render = st->markdown || st->split || st->colored;
}

static void schedule_render(Win32Bridge *st) {
    if (!st->pending_render && (st->markdown || st->split || st->colored) &&
        !SetTimer(st->hwnd, MD_TIMER, 240, NULL)) st->pending_render = 1;
}

void bloodedit_host_mode(uint64_t handle, const uint8_t *path, size_t len, int32_t new_document) {
    Win32Bridge *st = (Win32Bridge *)(uintptr_t)handle;
    if (!st) return;
    size_t n = len < 9 ? len : 9;
    wchar_t suffix[10] = {0};
    for (size_t i = 0; i < n; ++i) suffix[i] = path[len-n+i];
    int md = markdown_path(suffix);
    if (new_document && st->split) SetWindowTextW(st->preview, L"");
    if (new_document || md != st->markdown) {
        st->markdown = md;
        request_render(st);
    }
}

static ITextDocument *text_document(HWND edit) {
    static const IID iid = {0x8cc497c0,0xa1df,0x11ce,{0x80,0x98,0,0xaa,0,0x47,0xbe,0x5d}};
    IUnknown *ole = NULL;
    ITextDocument *doc = NULL;
    SendMessageW(edit, EM_GETOLEINTERFACE, 0, (LPARAM)&ole);
    if (ole) {
        IUnknown_QueryInterface(ole, &iid, (void **)&doc);
        IUnknown_Release(ole);
    }
    return doc;
}

static void style_range(ITextDocument *doc, LONG a, LONG b, unsigned style, int preview) {
    if (!doc || a >= b) return;
    ITextRange *range = NULL;
    ITextFont *font = NULL;
    if (FAILED(ITextDocument_Range(doc, a, b, &range)) || !range) return;
    if (SUCCEEDED(ITextRange_GetFont(range, &font)) && font) {
        unsigned block = style & 7;
        LONG color = tomAutoColor;
        if (style & MD_LINK) color = RGB(0,87,175);
        else if (block == MD_HEAD) color = RGB(96,48,161);
        else if (block == MD_CODE) color = RGB(151,62,18);
        else if (block == MD_QUOTE) color = RGB(24,114,74);
        else if (style) color = RGB(0,105,128);
        ITextFont_SetForeColor(font, color);
        // Reset the whole story once. Syntax runs in the source only add color.
        if (preview || !style) {
            ITextFont_SetBold(font, preview && (block == MD_HEAD || (style & MD_BOLD)) ? tomTrue : tomFalse);
            ITextFont_SetItalic(font, preview && (block == MD_QUOTE || (style & MD_ITALIC)) ? tomTrue : tomFalse);
            ITextFont_SetSize(font, preview && block == MD_HEAD ? 16.0f : 11.0f);
            ITextFont_SetUnderline(font, tomNone);
            ITextFont_SetStrikeThrough(font, tomFalse);
        }
        ITextFont_Release(font);
    }
    ITextRange_Release(range);
}

static void format_runs(HWND edit, const uint8_t *styles, LONG n, int preview) {
    ITextDocument *doc = text_document(edit);
    if (!doc) return;
    LRESULT modified = SendMessageW(edit, EM_GETMODIFY, 0, 0);
    LONG frozen = 0;
    HRESULT hr = ITextDocument_Freeze(doc, &frozen);
    // Include the final paragraph even for an empty buffer or an unstyled banner.
    style_range(doc, 0, LONG_MAX, 0, preview);
    for (LONG a = 0; styles && a < n;) {
        LONG b = a + 1;
        while (b < n && styles[b] == styles[a]) ++b;
        if (styles[a]) style_range(doc, a, b, styles[a], preview);
        a = b;
    }
    if (SUCCEEDED(hr)) ITextDocument_Unfreeze(doc, &frozen);
    SendMessageW(edit, EM_SETMODIFY, modified, 0);
    ITextDocument_Release(doc);
}

/* Insert literal UTF-16 using explicit plain streaming and verify exact text. */
static void preview_text(Win32Bridge *st, const wchar_t *text, const uint8_t *styles, LONG n) {
    HWND view = st->preview;
    LONG first = (LONG)SendMessageW(view, EM_GETFIRSTVISIBLELINE, 0, 0);
    SendMessageW(view, WM_SETREDRAW, FALSE, 0);
    SendMessageW(view, EM_SETREADONLY, FALSE, 0);
    int loaded = set_literal_text(view, st->preview_rich, text);
    wchar_t *actual = loaded ? read_wide(view, st->preview_rich) : NULL;
    int exact = actual && wcscmp(actual, text) == 0;
    free(actual);
    if (!exact) {
        // Never display a truncated or transformed document as if it were valid.
        const wchar_t *warning = st->zh ? L"无法读取完整预览，预览已暂停。" :
            L"Preview paused (could not preserve literal text).";
        (void)set_literal_text(view, st->preview_rich, warning);
        styles = NULL;
        n = 0;
    }
    if (st->preview_rich) format_runs(view, styles, n, 1);
    SendMessageW(view, EM_SETSEL, 0, 0);
    SendMessageW(view, EM_SETREADONLY, TRUE, 0);
    SendMessageW(view, EM_EMPTYUNDOBUFFER, 0, 0);
    SendMessageW(view, EM_LINESCROLL, 0, first - SendMessageW(view, EM_GETFIRSTVISIBLELINE, 0, 0));
    SendMessageW(view, WM_SETREDRAW, TRUE, 0);
    InvalidateRect(view, NULL, TRUE);
}

void bloodedit_host_render(uint64_t handle, const uint8_t *text, size_t len,
                          const uint8_t *styles, size_t count) {
    Win32Bridge *st = (Win32Bridge *)(uintptr_t)handle;
    if (!st || st->in_ime || st->pending_text || st->high_surrogate) return;
    int limited = len > 131072 || count != len || (len && (!text || !styles));
    unsigned runs = 0;
    for (size_t i = 1; !limited && i < len; ++i)
        if (styles[i] != styles[i-1] && ++runs > 4096) limited = 1;
    st->suppress_change++;
    if (limited || (!st->markdown && !st->split)) {
        if (st->colored && st->use_richedit) format_runs(st->hEdit, NULL, LONG_MAX, 0);
        st->colored = 0;
        if (st->split) preview_text(st, st->zh ? L"文档过大或格式过多，预览已暂停。" :
                                   L"Preview paused (size or style limit).", NULL, 0);
    } else {
        wchar_t *wide = control_text(text, len, 1);
        uint8_t *units = malloc(len + 1);
        if (wide && units) {
            LONG n = (LONG)map_styles(text, len, styles, units);
            if (st->use_richedit) {
                format_runs(st->hEdit, units, n, 0);
                st->colored = 1;
            }
            if (st->split) {
                LONG w = (LONG)project_markdown(wide, units, (size_t)n);
                if (!st->preview_rich) {
                    size_t extra = 0;
                    for (LONG i = 0; i < w; ++i) if (wide[i] == L'\r') ++extra;
                    wchar_t *plain = calloc(w + extra + 1, sizeof(*plain));
                    if (plain) {
                        size_t j = 0;
                        for (LONG i = 0; i < w; ++i) {
                            plain[j++] = wide[i];
                            if (wide[i] == L'\r') plain[j++] = L'\n';
                        }
                        preview_text(st, plain, NULL, 0);
                        free(plain);
                    }
                } else preview_text(st, wide, units, w);
            }
        }
        free(units);
        free(wide);
    }
    st->suppress_change--;
}

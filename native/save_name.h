/* Save As hints only. Never apply these rules to the confirmed result. */
#include <wchar.h>

static wchar_t *save_leaf(wchar_t *path) {
    wchar_t *leaf = path;
    if (path[0] && path[1] == L':') leaf += 2;
    for (wchar_t *p = leaf; *p; ++p)
        if (*p == L'/' || *p == L'\\') leaf = p + 1;
    return leaf;
}

/* Only seed the Shell folder for an ordinary drive-absolute path. Keep
   the separator so a root like C:\ never becomes drive-relative C:. */
static int save_drive_path(const wchar_t *path) {
    return ((path[0] >= L'A' && path[0] <= L'Z') || (path[0] >= L'a' && path[0] <= L'z')) &&
           path[1] == L':' && (path[2] == L'\\' || path[2] == L'/');
}

/* One-based COMDLG_FILTERSPEC indices. All Files starts without a suffix. */
enum { SAVE_TEXT = 1, SAVE_MD, SAVE_MARKDOWN, SAVE_ALL };

static const wchar_t *save_extension(unsigned index) {
    return index == SAVE_TEXT ? L"txt" : index == SAVE_MD ? L"md" :
           index == SAVE_MARKDOWN ? L"markdown" : L"";
}

static unsigned save_type(const wchar_t *leaf) {
    const wchar_t *dot = wcsrchr(leaf, L'.');
    if (!dot || dot == leaf) return SAVE_ALL;
    for (unsigned i = SAVE_TEXT; i < SAVE_ALL; ++i) {
        const wchar_t *s = dot + 1, *ext = save_extension(i);
        while (*s && *ext) {
            wchar_t c = *s;
            if (c >= L'A' && c <= L'Z') c += L'a' - L'A';
            if (c != *ext) break;
            ++s;
            ++ext;
        }
        if (!*s && !*ext) return i;
    }
    return SAVE_ALL;
}

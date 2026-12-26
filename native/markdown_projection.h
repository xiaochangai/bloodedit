/* Pure projection over a private UTF-16 copy. Input is validated UTF-8
   converted by control_text, with one CR per canonical LF. */
enum { MD_HEAD=1, MD_CODE=2, MD_QUOTE=3, MD_BULLET=4, MD_BOLD=8,
       MD_ITALIC=16, MD_LINK=32, MD_HIDE=64 };

static size_t map_styles(const uint8_t *text, size_t len, const uint8_t *styles, uint8_t *units) {
    size_t n = 0;
    for (size_t i = 0; i < len; ++i) {
        if ((text[i] & 0xc0) == 0x80) continue;
        units[n++] = styles[i];
        if (text[i] >= 0xf0) units[n++] = styles[i];
    }
    return n;
}

static size_t project_markdown(wchar_t *wide, uint8_t *units, size_t n) {
    size_t w = 0;
    for (size_t i = 0; i < n; ++i) {
        unsigned s = units[i];
        wchar_t c = wide[i];
        if (s == (MD_HIDE | MD_QUOTE) && c == L'>') c = L'│';
        else if (s & MD_HIDE) continue;
        else if (s == MD_BULLET) c = L'•';
        wide[w] = c;
        units[w++] = (uint8_t)s;
    }
    wide[w] = 0;
    return w;
}

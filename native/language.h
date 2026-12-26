/* UI preferences are independent of document storage. */
#define BE_PREF_KEY L"Software\\BloodEdit"
#include "preference.h"

static DWORD read_language(LPCWSTR path) {
    DWORD value = 0, bytes = sizeof(value);
    if (RegGetValueW(HKEY_CURRENT_USER, path, L"Language", RRF_RT_REG_DWORD,
                     NULL, &value, &bytes) != ERROR_SUCCESS || bytes != sizeof(value))
        return MAXDWORD;
    return value;
}

static int load_language(void) {
    DWORD value = read_language(BE_PREF_KEY);
    // Read-only compatibility. Never migrate or write preferences at startup.
    if (value > 1) value = read_language(L"Software\\BloodPad");
    return choose_chinese(value, PRIMARYLANGID(GetUserDefaultUILanguage()) == LANG_CHINESE);
}

static int save_language(int zh) {
    DWORD value = (DWORD)zh;
    return RegSetKeyValueW(HKEY_CURRENT_USER, BE_PREF_KEY, L"Language", REG_DWORD,
                           &value, sizeof(value)) == ERROR_SUCCESS;
}

/* Static labels can share IDC_STATIC. Match a single text label beside the
   edit on the same row. Leave unfamiliar or ambiguous templates untouched. */
static HWND find_label(HWND dlg, int id) {
    HWND edit = GetDlgItem(dlg, id);
    RECT row;
    wchar_t cls[32];
    if (!edit || !GetClassNameW(edit, cls, 32) || _wcsicmp(cls, L"Edit") ||
        !GetWindowRect(edit, &row)) return NULL;
    HWND match = NULL;
    for (HWND w = GetWindow(dlg, GW_CHILD); w; w = GetWindow(w, GW_HWNDNEXT)) {
        if (!GetClassNameW(w, cls, 32) || _wcsicmp(cls, L"Static")) continue;
        LONG style = GetWindowLongW(w, GWL_STYLE);
        LONG type = style & SS_TYPEMASK;
        if (!(style & WS_VISIBLE) || (type > SS_RIGHT && type != SS_SIMPLE && type != SS_LEFTNOWORDWRAP))
            continue;
        RECT r;
        if (!GetWindowRect(w, &r) || (r.right > row.left && r.left < row.right)) continue;
        LONG mid = r.top + (r.bottom - r.top) / 2;
        if (mid < row.top || mid >= row.bottom || !GetWindowTextLengthW(w)) continue;
        if (match) return NULL;
        match = w;
    }
    return match;
}

static void localize_find(Win32Bridge *st) {
    HWND dlg = st->hFindDlg;
    if (!dlg) return;
    int zh = st->zh;
    SetWindowTextW(dlg, st->find_dlg_is_replace ? (zh ? L"替换" : L"Replace") : (zh ? L"查找" : L"Find"));
    HWND what = find_label(dlg, edt1);
    HWND with = st->find_dlg_is_replace ? find_label(dlg, edt2) : NULL;
    if (what) SetWindowTextW(what, zh ? L"查找内容(&N)" : L"Fi&nd what");
    if (with) SetWindowTextW(with, zh ? L"替换为(&P)" : L"Re&place with");
    SetDlgItemTextW(dlg, IDOK, zh ? L"查找下一个(&F)" : L"&Find Next");
    SetDlgItemTextW(dlg, psh1, zh ? L"替换(&R)" : L"&Replace");
    SetDlgItemTextW(dlg, psh2, zh ? L"全部替换(&A)" : L"Replace &All");
    SetDlgItemTextW(dlg, chx2, zh ? L"区分大小写(&C)" : L"Match &case");
    SetDlgItemTextW(dlg, grp1, zh ? L"方向" : L"Direction");
    SetDlgItemTextW(dlg, rad1, zh ? L"向上(&U)" : L"&Up");
    SetDlgItemTextW(dlg, rad2, zh ? L"向下(&D)" : L"&Down");
    SetDlgItemTextW(dlg, IDCANCEL, zh ? L"取消" : L"Cancel");
}

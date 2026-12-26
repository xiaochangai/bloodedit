#ifdef NDEBUG
#undef NDEBUG
#endif
#include <assert.h>
#include <stddef.h>
#include <stdint.h>
#include <wchar.h>
#include "markdown_projection.h"
#include "preference.h"
#include "editor_events.h"
#include "save_name.h"

static void check_save_names(void) {
    wchar_t root[] = L"C:\\中文.MARKDOWN", nested[] = L"d:/dir.with.dot/README";
    wchar_t relative[] = L"D:notes.json", unc[] = L"\\\\server\\share\\file.Md";
    assert(save_drive_path(root) && save_leaf(root) == root + 3);
    assert(!wcscmp(save_leaf(root), L"中文.MARKDOWN"));
    assert(save_type(save_leaf(root)) == SAVE_MARKDOWN);
    assert(!wcscmp(save_extension(SAVE_MARKDOWN), L"markdown"));
    assert(save_drive_path(nested) && !wcscmp(save_leaf(nested), L"README"));
    assert(save_type(save_leaf(nested)) == SAVE_ALL && !*save_extension(SAVE_ALL));
    assert(!save_drive_path(relative) && !wcscmp(save_leaf(relative), L"notes.json"));
    assert(save_type(save_leaf(relative)) == SAVE_ALL);
    assert(!save_drive_path(unc) && save_type(save_leaf(unc)) == SAVE_MD);
    assert(!save_drive_path(L"") && !save_drive_path(L"C:"));
    assert(save_type(L"Untitled.TxT") == SAVE_TEXT && save_type(L"file.mar") == SAVE_ALL);
    assert(save_type(L".md") == SAVE_ALL && save_type(L"x.md.bak") == SAVE_ALL);
}

int main(void) {
    check_save_names();
    BloodEditHostEvent command = {BE_EV_FIND_SUBMIT, BE_FIND_BACKWARD, 0, 0}, out;
    int render = 1;
    assert(next_action(&command, &render, &out) && out.kind == BE_EV_FIND_SUBMIT);
    assert(out.flags == BE_FIND_BACKWARD && !command.kind && render);
    command.kind = BE_EV_CLOSE_REQ;
    assert(next_action(&command, &render, &out) && out.kind == BE_EV_CLOSE_REQ);
    assert(next_action(&command, &render, &out) && out.kind == BE_EV_RENDER && !out.flags);
    assert(!next_action(&command, &render, &out));
    assert(choose_chinese(1, 0) && !choose_chinese(0, 1));
    assert(choose_chinese(UINT32_MAX, 1) && !choose_chinese(UINT32_MAX, 0));
    assert(!choose_chinese(17, 0) && choose_chinese(17, 1));
    const uint8_t text[] = u8"# 中😀\n- **B**\n> x";
    uint8_t styles[] = {65,65,1,1,1,1,1,1,1,0,4,0,64,64,8,64,64,0,67,3,3};
    uint8_t units[sizeof(text)];
    wchar_t wide[] = L"# 中\xd83d\xde00\r- **B**\r> x";
    assert(sizeof(styles) == sizeof(text)-1);
    size_t n = map_styles(text, sizeof(styles), styles, units);
    assert(n == wcslen(wide));
    size_t w = project_markdown(wide, units, n);
    assert(w == wcslen(wide) && !wcscmp(wide, L"中\xd83d\xde00\r• B\r│ x"));
    assert(units[1] == MD_HEAD && units[2] == MD_HEAD && units[6] == MD_BOLD);
    wchar_t quote[] = L"> **B** *i* __U__ _u_";
    uint8_t q[] = {67,3,67,67,11,67,67,3,67,19,67,3,67,67,11,67,67,3,67,19,67};
    assert(sizeof(q) == wcslen(quote));
    assert(project_markdown(quote, q, sizeof(q)) == 9 && !wcscmp(quote, L"│ B i U u"));
    assert(q[2] == (MD_QUOTE | MD_BOLD) && q[8] == (MD_QUOTE | MD_ITALIC));
    wchar_t unsafe[] = L"{\\rtf1}<script>![x](../../a)[x](https://example.invalid)";
    uint8_t inert[sizeof(unsafe)] = {0};
    inert[3] = MD_LINK;
    assert(project_markdown(unsafe, inert, wcslen(unsafe)) == wcslen(unsafe));
    assert(!wcscmp(unsafe, L"{\\rtf1}<script>![x](../../a)[x](https://example.invalid)"));
}

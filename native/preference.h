/* REG_DWORD 0/1 overrides the Windows primary UI language. */
static int choose_chinese(uint32_t saved, int system_chinese) {
    return saved <= 1 ? (int)saved : system_chinese;
}

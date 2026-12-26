# BloodEdit roadmap · 路线图

BloodEdit stays focused on one UTF-8 text or Markdown document at a time. These are priorities, with no promised dates.

BloodEdit 专注于单文档 UTF-8 文本与 Markdown 编辑。以下为优先事项，暂未设定发布日期。

1. **Windows 11 validation · Windows 11 实机验证**  
   Run the [desktop checklist](VERIFICATION.md) on x64 hardware. Prioritize Chinese IME composition, clipboard shortcuts, file dialogs and language persistence.  
   在 x64 设备上验证中文输入法、剪贴板快捷键、文件对话框及语言设置。
2. **File safety · 文件安全**  
   Expand byte comparisons for mixed line endings, BOM changes, external modifications and denied saves. Confirm cancelled actions leave edits available.  
   扩展混合换行、BOM 切换、外部修改与写入失败测试，逐字节核对文件并检查取消操作后的编辑状态。
3. **Split preview · 分栏预览**  
   Check caret and scroll behavior during typing, undo and replace. Measure refresh costs near the current limits before considering adjustments. Keep rendering offline.  
   检查输入、撤销和替换时的光标及滚动位置，测量接近现有限制时的刷新开销，坚持离线渲染。

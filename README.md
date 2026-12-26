# BloodEdit 0.2.2

A lightweight native TXT and Markdown editor for Windows 11 x64. Write in one pane and follow a live, read-only preview in the other. The compiled [Blood 0.0.23](https://github.com/anomalyco/blood/releases/tag/v0.0.23) core handles documents, search and file I/O. A small C bridge connects it to Win32 controls. No Electron, telemetry or network preview.

BloodEdit 是一款面向 Windows 11 x64 的轻量原生 TXT 与 Markdown 编辑器。左侧写作，右侧实时预览。文档、搜索与文件读写由 Blood 编译核心负责，通过小型 C 桥接层调用 Win32 控件。无 Electron、无遥测，预览全程离线。

[Verification · 验证](VERIFICATION.md) · [Changelog · 更新](CHANGELOG.md) · [Roadmap · 路线图](ROADMAP.md) · [Contributing · 贡献](CONTRIBUTING.md) · [Security · 安全](SECURITY.md)

> **Experimental Windows preview.** Unsigned and cross-built on macOS. Windows execution, including real IME input and saving, is unverified. Use disposable files only.  
> **Windows 实验版**在 macOS 上交叉构建，未经签名。尚未在 Windows 实机验证输入法、保存等行为，请仅使用测试文件。

## Try it · 试用

Download the native single-file EXE from [GitHub Releases](https://github.com/xiaochangai/bloodedit/releases) when available and compare its SHA-256 with the release checksum. For the earlier cross-built preview `bloodedit-0.2.2-windows-x64-preview.exe`, use a Windows 11 x64 machine with an x86-64-v3 CPU. Compare the SHA-256 with the [recorded hash](VERIFICATION.md) before launching. No installer is required. If the file is unavailable, build from source below.

可在 [GitHub Releases](https://github.com/xiaochangai/bloodedit/releases) 下载正式构建流程生成的单文件 EXE（发布后可见），并与发布页 SHA256SUMS.txt 核对哈希。如已取得此前交叉编译的实验版单文件程序，请在支持 x86-64-v3 的 Windows 11 x64 设备上核对 SHA-256，确认一致后双击运行，无需安装。也可按下方步骤自行构建。

```powershell
Get-FileHash .\bloodedit-0.2.2-windows-x64-preview.exe -Algorithm SHA256
```

- Open a UTF-8 `.txt`, `.md` or `.markdown` file with **Ctrl+O**. Use **Format → Markdown Split Preview** even before the first save. Headings, bullets, quotes, emphasis, fences and inline links are supported. Links and images stay inert.  
  **Ctrl+O** 打开 UTF-8 文件。选择 **格式 → Markdown 分栏预览**，未保存时也可使用。支持标题、无序列表、引用、强调、围栏代码块和行内链接。不会打开链接或加载图片。
- **Ctrl+F / Ctrl+H** find and replace. **Ctrl+Z / Ctrl+Y** undo and redo. **Ctrl+S / Ctrl+Shift+S** save and save as. Check the complete filename before confirming an overwrite.  
  依次为查找与替换、撤销与重做、保存与另存为。确认覆盖前请核对完整文件名。
- **Language → 简体中文** or **语言 → English** switches the interface. A valid BloodPad language preference is used if BloodEdit has none. Documents need no conversion.  
  可即时切换界面语言。未设置有效语言时沿用 BloodPad 的有效偏好，无需转换文档。

**Save As · 另存为** — For ordinary absolute drive paths, the editor asks Windows to start in the document’s folder. Verify the folder and full name. Windows handles the default extension when you switch types. Opened names without an extension or with another suffix such as `.json` start in **All Files** with an empty default. Switching back to **All Files** can restore the original default. BloodEdit uses the path returned by Windows unchanged. The disk-change check compares exact path strings. Different case, relative paths and other aliases may refer to the same file with only the Windows overwrite prompt.

常规盘符绝对路径会优先使用原文件夹。请核对目录和完整文件名。切换类型时由 Windows 处理默认扩展名。无扩展名或带有 `.json` 等其他扩展名的文件，初始选中**所有文件**，默认扩展名为空。切回**所有文件**时，系统可能恢复最初的默认扩展名。程序原样使用系统返回的路径。仅当路径字符串完全相同时才会检查磁盘内容变化。大小写、相对路径或别名不同但指向同一文件时，可能只有系统覆盖提示。

**Limits · 限制** — One document at a time. Preview and coloring pause above 128 KiB of normalized UTF-8 or 4,096 style changes. Editing continues. Invalid UTF-8 and embedded NULs are rejected. After editing a file with mixed line endings, choose CRLF, LF or CR in **Format** before saving. If the file changed on disk, save to a different path.

单文档编辑。规范化后超过 128 KiB 或样式切换超过 4,096 次会暂停预览和高亮，仍可编辑。拒绝无效 UTF-8 和内含 NUL 的文件。编辑混合换行文件后，须在**格式**菜单中指定统一换行符。磁盘文件如有变化，请另存为其他文件。

## Build on Windows · 在 Windows 上构建

Use a short NTFS checkout path. From the VS 2022 **x64 Native Tools Command Prompt**, start PowerShell 7 x64 (`pwsh`). You need Desktop development with C++, the Windows SDK (`mt.exe`) and LLVM 16+ (`clang.exe`, `lld-link.exe`) on PATH. Run from the repository root.

建议使用较短的 NTFS 路径。准备 VS 2022 C++ 桌面开发工具、Windows SDK 与 LLVM 16 以上版本，确保上述命令可用。从 x64 原生工具命令提示符启动 64 位 PowerShell 7，在仓库根目录运行以下命令。

```powershell
.\scripts\setup-windows.ps1
.\scripts\test-windows.ps1 -Release
.\scripts\build-windows.ps1
.\dist\bloodedit.exe
```

Setup downloads and verifies Blood 0.0.23 once into `.tools\windows`. For offline setup use `-ArchivePath .\blood-0.0.23-windows-x86_64.zip`. Tests briefly open native windows. The [manual verification workflow](.github/workflows/ci.yml) has no publish step. The separate [release workflow](.github/workflows/release.yml) can be run manually for verification; pushing a matching version tag builds and tests the Windows x64 EXE before publishing an experimental prerelease with the EXE and SHA-256 checksum (no custom ZIP).

首次运行 setup 会下载、校验并在项目内解压 Blood 0.0.23。离线时可指定上述压缩包。测试会短暂打开原生窗口。原验证 CI 仅手动触发，不发版。独立的[发布流程](.github/workflows/release.yml)支持手动验证；推送与项目版本一致的标签后，必须通过 Windows x64 编译和测试，才会发布单文件 EXE 实验预览版及 SHA-256 校验值（不额外打 ZIP）。

## Thanks · 致谢

Thank you to the [LinuxDO community](https://linux.do/) for sharing open-source ideas and experiences that inspired this project.

真诚感谢 [LinuxDO 社区](https://linux.do/) 的开放交流。大家分享的开源实践与思考，给了这个项目许多启发。

## License · 许可协议

BloodEdit 0.2.2 is distributed under [MIT + No Capture License (MITNC-1.1)](LICENSE), a source-available license, not an OSI-approved open-source license. SPDX identifier: `LicenseRef-MITNC-1.1`. See the [upstream license](https://github.com/the-shop/mitnc/tree/v1.1) and the complete LICENSE for its conditions and exclusions. The earlier BloodPad releases and previously distributed MIT-licensed files retain the rights granted under their original [MIT notice](LICENSE-MIT-legacy); this change does not retroactively restrict those rights. Third-party components retain their own licenses.

BloodEdit 0.2.2 采用 [MITNC-1.1](LICENSE)，属于源码可用许可（Source-Available），不是 OSI 认可的开源许可。SPDX 标识为 `LicenseRef-MITNC-1.1`。具体限制和条件以完整许可原文为准。早期 BloodPad 版本及先前按 MIT 分发的文件仍保留原 [MIT 许可](LICENSE-MIT-legacy) 权利，不受此次变更追溯限制。第三方组件保留各自的许可。

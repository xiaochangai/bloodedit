# BloodEdit 0.2.2 verification

**Experimental Windows build.** Cross-compiled on macOS arm64 on 2026-12-26. Interactive Windows 11 desktop execution remains unverified. Native Windows CI validation is in progress; see the release pipeline notes below. Independent Linux x64 and macOS verification passed.

**Windows 实验版**于 2026-12-26 在 macOS arm64 上交叉构建。Linux x64 与 macOS 独立复测已通过；Windows 11 桌面实测尚未进行；原生 Windows CI 验证进行中。请仅使用测试文件。

## Release pipeline validation · 发布流程验证

GitHub Windows Server 2022 runner: [first run](https://github.com/xiaochangai/bloodedit/actions/runs/51913315576) stopped because two Clang installations were returned by PowerShell. [Second run](https://github.com/xiaochangai/bloodedit/actions/runs/51913409254) passed Blood check, lint and all 36 native tests, then failed compiling the Win32 smoke test because MSVC-target Clang rejected two incompatible DPI function-pointer casts. The bridge now calls the documented Windows 11 DPI APIs directly. No strict checks were disabled. Two new isolated macOS-to-Windows cross-builds produced byte-identical 459,264-byte binaries with SHA-256 `c1ce3f6fd88975988525ce07612714e827c737911179c7eb676bd91c37ac1021`; independent static verification confirmed AMD64 GUI PE32+, ASLR/NX, stack, both DPI imports and exact manifest. This was the DPI-only revision (commit 1450717), with its own historical preview digest. This remains static cross-build verification, not an actual Windows 11 desktop test. Native release EXE is a separate build with embedded license notices, subject to all Windows CI gates.

[Third run](https://github.com/xiaochangai/bloodedit/actions/runs/51914008070) passed Blood check, lint and 36 native tests and compiled the Win32 smoke test. Running the smoke test exposed a literal RTF-signature text mismatch in the preview. Both source insertion and preview now use explicit [plain Unicode streaming](https://learn.microsoft.com/en-us/windows/win32/controls/em-streamin) for RichEdit, with exact readback and safe preview failure; the existing strict assertion remains and a source regression case was added. The official [Blood v0.0.23 Windows guide](https://github.com/anomalyco/blood/blob/v0.0.23/docs/windows-bootstrap.md) identifies Windows support as experimental, and [issue #6083](https://github.com/anomalyco/blood/issues/6083) reports successful ABI and pkg/ui tests from a contributor. These upstream results do not prove the separate BloodEdit Win32 bridge. This latest revision passed macOS Blood check/lint/36 release tests and portable C sanitizers; the native smoke test cross-linked (not executed locally). Two clean cross-build candidates matched byte-for-byte, 459,776 bytes, SHA-256 `89cd83aaf7ee99fbff599e271a3b5a00eee97e9c6d2b5e206ed30fbb8d64f0f0`, now pinned in the script. PE/manifest checked independently. Actual Windows CI retest pending.

## Independent verification · 独立复测 (initial commit c4c4372)

- Codex (GPT-6.3 Astra, high reasoning) prepared the 0.2.2 draft. A separate Antigravity read-only review of that draft found a possible legacy Save As extension truncation and other edge cases. Codex then replaced the legacy dialog with the Windows Shell dialog and added regression coverage. The reviewed draft and final patch are distinct; the final patch was independently inspected, not given another full Antigravity review.
- Final macOS arm64 independent check: Blood 0.0.23 check/lint, 36/36 native release tests, release build/version and portable C ASan/UBSan passed. Rebuilt Windows preview matched the pinned SHA-256; independent PE parse verified AMD64 GUI, ASLR/NX, 8 MiB stack and the exact embedded manifest.
- Final Linux x64 independent check in an isolated InstaBox Debian 13 container (Blood 0.0.23 archive verified, Clang 19.1.7): check, lint (zero findings), 36/36 native release tests, portable C ASan/UBSan, release build/version and UTF-8 BOM/CRLF Chinese-and-emoji sample inspection passed. The sample SHA-256 remained unchanged. The tested source archive SHA-256 was `2eca45e94235f23aea70974ab88cbd8a28a863204981ebd27bc0502a8136273d`; only this verification report was edited afterward, with implementation, build/test scripts and license verified byte-for-byte against the tested archive. Linux exercises the host stub, not Windows controls.

## Windows preview (initial commit c4c4372)

The table below records the earlier privately delivered preview. The later DPI-compatibility build has a new checksum noted above.

| Property | Verified value |
| --- | --- |
| File | `dist/bloodedit-0.2.2-windows-x64-preview.exe` |
| Size | 459,264 bytes |
| SHA-256 | `50f256954e07887fd5c2df01a9888202144e669fac4f2be64e3ce44561e4a5b6` |
| Format | Unsigned AMD64 PE32+ GUI, x86-64-v3, 8 MiB stack, ASLR and NX flags |
| Manifest | Resource type 24, ID 1, identical to [bloodedit.manifest](native/bloodedit.manifest), BloodEdit.Editor 0.2.2.0 |
| Version resource | Product BloodEdit 0.2.2, file 0.2.2.0, prerelease flag |

Two clean offline builds produced identical bytes. A third build passed the pinned SHA-256 check in the [staging script](scripts/build-windows-preview.sh) and matched both candidates. An independent PE parse checked the staged executable, entry point, resources and imports. It found 182 named imports in 19 DLLs and API sets, with no ordinal, bound or delay imports. The new imports are `CoCreateInstance`, `CoTaskMemFree`, `SHCreateItemFromParsingName`, `PeekMessageW` and `WaitMessage`. The legacy `GetSaveFileNameW` import is absent. The only Winsock import is `closesocket`. The preview uses native text controls and does not fetch documents, images or URLs.

To reproduce on macOS arm64 with Xcode Command Line Tools (tested with Apple Clang 21.0.0), place the original [Blood 0.0.23 archive](https://github.com/anomalyco/blood/releases/download/v0.0.23/blood-0.0.23-macos-arm64.tar.gz) and [Zig 0.17.1 archive](https://ziglang.org/download/0.17.1/zig-aarch64-macos-0.17.1.tar.xz) in `.tools/preview/`. For the current revision use the current pinned digest in the script (not the historical table). Run `bash scripts/build-windows-preview.sh`. It verifies both archives, extracts fresh tools, isolates caches, retargets Windows IR for MinGW, embeds the resources and checks the output digest before staging. Source or compiler changes can invalidate the pin. The [Windows build](scripts/build-windows.ps1) uses the MSVC target and Windows SDK, so its output is a separate build.

## Local checks

- The project-local Blood executable matched the verified archive byte for byte. Blood 0.0.23 passed check and lint with zero findings. Native release, development, guard and ASan each executed and passed 36 tests with no failures, skips or refusals. New fake-host tests exercise Save As hints and exact returned names, cancellation and recovery of the modified status after an unchanged snapshot. The host stub runs on macOS. Windows-only test branches remain unexecuted.
- The macOS arm64 release printed `BloodEdit 0.2.2 (Blood 0.0.23)`. Help ran successfully. Inspecting a Chinese and emoji Markdown fixture reported UTF-8 BOM, CRLF, three lines, 10 Unicode scalars and 23 canonical bytes. The file hash was unchanged.
- The portable [C test](native/projection_test.c) passed with AddressSanitizer and UndefinedBehaviorSanitizer. It covers Save As leaf names, folder eligibility and filter defaults, command priority, language selection, UTF-16 style positions, Markdown projection and inert text. The manual macOS CI job now includes this check and the Blood ASan suite. CI itself has not run.
- A temporary ASan/UBSan harness ran 54 cases against the extracted Save As functions with mock Shell calls and ASCII conversions. It checked initial types and names, folder hints and fallback, cancellation, setup and result errors, short output buffers, reference cleanup and exact transfer of a deliberately different returned suffix. This did not exercise Windows or its extension rules.
- In the earlier draft, a temporary sanitized harness exercised the language preference functions with mock registry and OS calls. It passed 50 combinations of settings and OS defaults plus successful and denied writes. Real registry behavior needs a Windows check.
- Clang compiled all 38 Windows release IR shards to AMD64 MSVC-target COFF objects. The return and parameter types of all 21 `bloodedit_host_*` declarations matched the Win32 bridge and host stub LLVM definitions. The [smoke test](native/win32_smoke.c) cross-linked with assertions enabled as an AMD64 console PE. It has not run. The Windows link inputs now include `uuid` for the Shell COM identifiers. Only Zig/MinGW compiled and linked the Windows C code here. Compiling Blood IR to MSVC-target objects does not validate SDK headers, libraries or the PowerShell build.
- The two pages now declare matching English, Simplified Chinese and x-default links. Before this metadata update both pages were checked in Chromium at eight viewport widths from 320 to 1,440 CSS pixels. Neither page overflowed horizontally or loaded external resources.

### Core commands

Use a matching [Blood 0.0.23](https://github.com/anomalyco/blood/releases/tag/v0.0.23) host archive in `.tools/` with its standard library and Clang 16+. Run from the project root with a fresh Blood cache outside the checkout. This run used an isolated source copy under `build/` with its own empty `.git` marker and a sibling cache, as in the preview script. The final command emits Windows IR only.

```sh
export BLOOD_NO_VERDICT_CACHE=1
mkdir -p build
.tools/blood --version
.tools/blood check
.tools/blood lint
.tools/blood test --engine native --release
.tools/blood test --engine native --dev
.tools/blood test --engine native --guard
.tools/blood test --engine native --asan
.tools/blood build bloodedit.main --release -o build/bloodedit-0.2.2
./build/bloodedit-0.2.2 --version
./build/bloodedit-0.2.2 --inspect README.md
clang -std=c11 -Wall -Wextra -Werror -fsanitize=address,undefined -fno-sanitize-recover=all native/projection_test.c -o build/projection-test
./build/projection-test
.tools/blood build bloodedit.main --release --target x86_64-pc-windows-msvc --emit ir -o build/windows-ir
```

## Compatibility and limits

- The language DWORD is read first from `HKCU\Software\BloodEdit\Language`, then from `HKCU\Software\BloodPad\Language` if the first value is absent, invalid or unreadable. Values 0 and 1 select English and Simplified Chinese. Otherwise the Windows UI language determines the default. Choosing a language writes only the BloodEdit value. A failed write keeps the session choice. Some system dialogs and error details follow the OS language.
- RichEdit uses one UTF-16 unit per paragraph mark. The classic EDIT fallback uses two for CRLF and offers plain source with an unstyled preview. Columns count Unicode scalars. Combining marks count separately. Search supports simple Unicode case folding.
- Markdown rendering is scheduled about 240 ms after typing. It pauses above 128 KiB of canonical UTF-8 or 4,096 style changes. This is a subset with single-level quotes, unordered lists, same-line emphasis and fenced code. Tables, nesting, ordered lists, inline code and embedded media are unsupported.
- Unedited mixed line endings are preserved. Choosing a line ending converts all separators. Format changes are separate from text undo. With unsaved edits, New, Open, drop and Close prompt for a decision. A failed or cancelled save stops the action.
- Nonempty text or style slices with a null pointer pause rendering. A complete read after a snapshot failure restores Modified or Ready from the document state even when the text stayed the same.
- A [GetMessageW error](https://learn.microsoft.com/en-us/windows/win32/api/winuser/nf-winuser-getmessagew) triggers one warning and a fallback to `PeekMessageW` and `WaitMessage` with a delay if waiting fails. A retrieval error does not request Close. Recovery still depends on Windows delivering messages.

### Save As

The [legacy default-extension field](https://learn.microsoft.com/en-us/windows/win32/api/commdlg/ns-commdlg-openfilenamew#members) can truncate `markdown` to `mar`. Save As now uses `IFileSaveDialog` with [native overwrite confirmation and filesystem results](https://learn.microsoft.com/en-us/windows/win32/api/shobjidl_core/ne-shobjidl_core-_fileopendialogoptions). The editor passes the original leaf name and sets the [default extension](https://learn.microsoft.com/en-us/windows/win32/api/shobjidl_core/nf-shobjidl_core-ifiledialog-setdefaultextension) to `txt`, `md` or `markdown` for the matching type. Other extensions, bare names and single-dot names such as `.md` start in All Files with an empty default. Windows controls type changes. [Selecting All Files later can restore the initial default](https://learn.microsoft.com/en-us/windows/win32/shell/common-file-dialog#specifying-file-types-for-a-dialog). Verify the complete proposed name, especially after changing filters.

For a drive-absolute path, the dialog requests the containing directory with [SetFolder](https://learn.microsoft.com/en-us/windows/win32/api/shobjidl_core/nf-shobjidl_core-ifiledialog-setfolder). Folder selection is best effort. Windows may redirect known folders. Untitled, relative, UNC and device paths use the Shell’s folder choice. The hint does not change the document path. Cancellation, COM setup failure or an unrepresentable result stops the save. There is no legacy Save As fallback. The confirmed filesystem path is converted to UTF-8 without suffix edits or truncation, with a 32,768-byte FFI limit. Ordinary Save and the host ABI are unchanged.

## Pending on Windows 11 x64

Use disposable fixtures in an interactive desktop session. Follow the [README](README.md) first. No Windows binaries or Windows build/test scripts were executed on a Windows host during this run.

1. Run setup, test, test with `-Release`, and build from a clean checkout. Confirm MSVC SDK headers and imports, the GUI link, `mt.exe` manifest embedding and the redirected version probe. Also try a checkout path containing spaces.
2. Observe the Blood native round trip and `native/win32_smoke.c`. The latter exercises RichEdit and forced EDIT, reads the selected emoji, checks CR versus CRLF, trailing empty lines, positions above 65,535, refusal of embedded NUL, and edit-before-save/close ordering. It sends a synthetic composition-end message. The smoke program also configures real Save As dialogs but substitutes cancellation for Show, injects a failed GetMessage followed by two Save commands and checks null render inputs. The preview paste assertion runs only if GetFocus confirms the transfer. Real IME input and dialog interaction remain desktop checks.
3. Open a Unicode filename by argument, dialog and drop. Type and cancel Chinese IME composition, commit candidates, then immediately save or close. Test emoji input, multiline paste, reversed selections, Ctrl+A, scrolling, shortcuts, modeless Find/Replace, undo/redo and status after emptying the file.
4. Exercise Yes, No and Cancel on New, Open, drop and Alt+F4. Cancel Save As, deny writes, lock the destination, and modify or delete it externally. Check original bytes, current path, title and buffer after each failure. Verify BOM, CRLF, LF, CR, mixed lines, blank final lines, and Save As overwrite confirmation with a byte comparison.
5. Check word wrap in RichEdit, disabled wrap in EDIT, focus after undo and dialogs, high-DPI monitor transitions, common controls v6 and shutdown with unsaved edits. A hosted Windows Server runner cannot establish these desktop results.
6. With a dirty document, selection and redo branch, switch languages twice, including with Replace open. Verify labels, query, title, status, prompts, errors and undo checks. Test a legacy-only preference, an invalid new value and conflicting valid values. Verify that the old key never changes. Restart for each preference and test unavailable preference storage in a disposable profile. The smoke program substitutes in-memory registry calls including denied writes. Check the warning appears after the title, status and menu have switched. Check that both edit fields retain their contents and that labels fit.
7. Open a file outside the last-used folder and check the initial folder and name. Repeat for a drive root, a dotted directory, a Unicode path, an unavailable folder, a bare name and `.json`. Switch among Text, both Markdown types and All Files. Enter a bare stem under `.markdown` with separate `.mar` and `.markdown` fixtures present. Check that the prompt names the full target. Cancel, decline and accept separately, comparing both files each time. Repeat for untitled names, explicit other suffixes, case variants and extensionless originals. Verify mode changes only after success.
8. Check heading colors, fences, emphasis, quotes, bullets and links in both panes. Confirm the preview is read-only, keeps the source caret and scroll position, and never activates HTML, URLs, images, RTF-like input or local paths. Repeat during IME composition, after undo and with oversized input. Verify classic EDIT fallback and high DPI. The smoke test includes TOM formatting, simulated composition end, first visible line and hidden preview checks. Manually switch between a heading, a paused preview and an empty document. Scroll, undo, redo and replace, then hide the split, open a different file and reopen the split.
9. Paste formatted clipboard data using Ctrl+V, Shift+Insert and the menu. Confirm only Unicode text appears once, with no formatting changes from Ctrl+B/I/U, alignment, bullet, font size or spacing shortcuts. Check normal Tab, AltGr, Chinese input and dialog shortcuts. The smoke probe intercepts the format request with simulated modifiers and never reads or changes the desktop clipboard.
10. Let the 240 ms timer expire while tracking Close or a Find/Replace button. Confirm the edit is read first and the command reaches Blood. Repeat during menu tracking and check that the preview refreshes after the command. The smoke program sends synchronous timer, close, Replace All, language and save messages.

## Memory and save limits

The editor takes whole-buffer snapshots and keeps a saved baseline. Large files and expanding Replace All operations can consume substantial memory. History holds up to 256 text deltas or 16 MiB of inserted and removed bytes. An oversized edit clears prior undo history. Native selection ranges are ordered, so the reported column for a backwards selection can refer to its higher endpoint.

The saved-byte comparison runs only when the target path string exactly equals the stored path. A case variation, relative versus absolute spelling, different separators, short name or link alias can refer to the same file and receive only the native overwrite prompt during Save As. No case folding or realpath resolution is used to infer file identity. A concurrent write can still occur between comparison and atomic rename. Blood's `Fs.write_atomic` uses sibling-file replacement without a power-loss durability guarantee. It can replace a symlink and may change file metadata. Forced termination has no recovery journal.

[Fourth run](https://github.com/xiaochangai/bloodedit/actions/runs/51914519509) passed all 36 Blood native tests, executed and passed RichEdit and classic EDIT smoke tests, and built the native Windows x64 GUI EXE with a successful version probe. The final license-stamping step failed on a PowerShell dynamic binder error for a Win32 BOOL return. Resource operations are now encapsulated in a managed C# method that verifies all embedded notices and the original native manifest byte-for-byte before the final executable version check. The corrected packaging workflow is pending CI verification.

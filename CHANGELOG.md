# Changelog · 更新记录

## 0.2.2 · BloodEdit

- Renamed BloodPad to BloodEdit across the interface, Blood package, C ABI, Windows manifest, scripts and CI. Added version information to the experimental preview.  
  应用界面、Blood 包、C 接口、Windows 清单、脚本及 CI 统一更名为 BloodEdit。实验版增加文件版本信息。
- Read the prior language preference if the new one is unavailable or invalid. Only explicit language choices write the new setting. No document migration.  
  新设置缺失或无效时读取旧版语言偏好，仅在手动选择语言时写入新设置。无需迁移文档。
- Switched Save As to the Windows Shell dialog for full Markdown extensions and native overwrite confirmation. Suggest the document folder for absolute drive paths and keep the returned path intact. Windows 11 GUI testing is pending.
  另存为改用 Windows 系统对话框，支持完整 Markdown 扩展名及系统覆盖确认。常规盘符绝对路径优先使用原目录，原样使用返回路径。尚未实测 Windows 11 图形界面。
- Restore the correct modified status after a text read recovers. Guard missing preview buffers and handle message retrieval errors separately from close requests. Added macOS sanitizer checks and expanded regression tests.
  读取恢复后正确显示修改状态，防护预览空指针，区分消息读取失败与关闭请求。新增 macOS 内存检测和回归测试。
- Added bilingual documentation and a standalone static homepage with reciprocal language links.
  新增双语项目文档及带双向语言链接的独立静态主页。

- Adopted MITNC-1.1 for the BloodEdit source-available release; earlier MIT grants are preserved.  
  新版 BloodEdit 采用 MITNC-1.1 源码可用许可；既有 MIT 授权不变。

## 0.2.1 · BloodPad

Refined Markdown emphasis and quote handling, preview refresh ordering, Unicode paste routing and Save As filter behavior.

改进 Markdown 强调与引用处理、预览刷新顺序、Unicode 粘贴及另存为筛选器行为。

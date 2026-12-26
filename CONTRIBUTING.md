# Contributing to BloodEdit · 参与贡献

Small, focused fixes for TXT and Markdown editing, tests, translations and documentation are welcome. Please discuss larger changes in an issue first. For vulnerabilities follow [SECURITY.md](SECURITY.md).

欢迎提交聚焦于 TXT 与 Markdown 编辑、测试、翻译和文档的改进。较大改动请先在议题中讨论。安全问题请参阅[报告指南](SECURITY.md)。

1. Reproduce the issue with a small, invented file. Include the version, OS, steps, expected result and actual result. Remove personal text, paths, credentials and identifying details.  
   使用自编的最小示例，说明版本、系统、步骤、预期与实际结果。移除个人内容、路径、凭据和身份信息。
2. Keep document logic in Blood and platform controls in the Win32 bridge. For an ABI change update the Blood declaration, C header, both hosts and smoke checks together. Keep preview content inert.  
   文档逻辑使用 Blood，系统控件由 Win32 桥接层负责。变更 ABI 时同步更新声明、头文件、两端实现和冒烟测试。预览内容不得触发外部操作。
3. Follow the [build guide](README.md) and [verification steps](VERIFICATION.md). Add a regression test when possible. In the pull request, describe what changed, the tests you ran and any Windows checks still needed. Exclude binaries, caches and logs.  
   按构建与验证指南运行测试，尽量补充回归用例。在拉取请求中说明修改内容、已执行的测试和待验证的 Windows 行为。请勿提交二进制文件、缓存或日志。

## License · 许可

Contributions to BloodEdit are subject to [MITNC-1.1](LICENSE) (source-available; `LicenseRef-MITNC-1.1`), with the original [BloodPad MIT notice](LICENSE-MIT-legacy) preserved. Submit only material you have the right to contribute under the applicable license; retain third-party notices.

BloodEdit 贡献遵循 [MITNC-1.1](LICENSE) 源码可用许可，请仅提交有权按适用许可贡献的内容，并保留原有及第三方的许可声明。

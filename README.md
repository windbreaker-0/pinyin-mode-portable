# PinyinModePortable

Windows 11 新版微软拼音的跨窗口中英文模式同步工具。使用 **Ctrl + 空格**主动选择模式后，将该模式带到后续窗口；支持托盘暂停、只读诊断、登录启动和进程退出恢复。

这是基于 [ImeModePersistence](https://github.com/mangokingTW/ImeModePersistence) 的实验性适配。它通过常驻程序同步输入模式，并不修改 Windows 的输入法模式存储机制。

## 已验证范围

在一台 Windows 11 25H2（build 26200）笔记本连接外接显示屏的环境中，用户已验证：

- Codex 选择英文后，IDEA 可以输入 `abc`。
- IDEA 选择中文后，Codex 可以输入中文。
- Edge / ChatGPT 网页 / 记事本的本轮切换测试正常。
- 程序退出后守护能够恢复；主动停止会同时关闭守护与同步进程。

这是一台机器上的交互验证；未承诺适用于所有应用、管理员窗口或所有输入法。

## 构建

需要 Windows、Visual Studio C++ 工具、Windows SDK 和 CMake 3.21+。建议将项目放在 D 盘等数据盘，构建缓存、日志和临时文件均放在项目目录内。

```powershell
pwsh -NoProfile -File .\scripts\build.ps1
```

构建脚本会寻找 PATH 或 Visual Studio 安装中的 CMake，编译 x64 Release 并运行 28 项策略/回归检查。输出为 `bin/PinyinModePortable.exe`。没有 PowerShell 7 时也可以用 Windows PowerShell 运行该脚本。

也可以手动构建：

```powershell
cmake -S . -B build -A x64
cmake --build build --config Release
ctest --test-dir build -C Release --output-on-failure
```

## 使用

1. 运行 `start.cmd`，隐藏启动守护与同步程序。
2. 在输入框按 **Ctrl + 空格**选择一次模式。启动时目标为空，避免把初始模式误当成用户意图。
3. 切换窗口后检查实际输入。托盘右键可以暂停同步、主动选择模式或退出程序。

| 操作 | 结果 |
| --- | --- |
| `start.cmd` | 启动或恢复守护与同步程序 |
| `stop.cmd` | 停止守护和程序，本次会话不再自动重开 |
| `diagnose.cmd` | 先停止同步，再启动只读诊断 |
| 托盘“退出” | 使用守护时，约 2 秒后自动重开 |
| 自动保护暂缓 | 仅暂缓异常窗口；切回正常输入上下文自动恢复 |

单独运行 `bin/PinyinModePortable.exe` 默认只读；添加 `--sync` 开启同步；`--stop` 退出。不要同时运行多个安装位置的副本。

## 可选：登录自动启动

```powershell
pwsh -NoProfile -File .\scripts\install-autostart.ps1
```

该脚本仅在当前用户 Startup 文件夹创建一个小型快捷方式，不需要管理员权限，不写注册表。通常 Startup 文件夹位于 C 盘，脚本在创建前会显示完整目标与预计大小。可用 `-WhatIf` 预览。已有同名文件时拒绝覆盖。

下次登录自动启动；每次程序重新启动后，仍需先按 Ctrl + 空格选定目标模式。要永久取消自动启动，可在 Windows“启动应用”中禁用 `PinyinModePortable`，再运行 `stop.cmd`。

## 网络与系统代理

输入法同步和本地守护都在本机运行，不需要互联网连接，不依赖 Windows 系统代理，也不会开启或修改“使用代理服务器”开关。系统代理保持关闭时，输入法同步仍可正常工作。

访问 GitHub、下载源码或上传改动属于开发操作，与输入法同步进程分开。网络需要代理时，可以仅为开发命令或独立浏览器配置代理，无需开启 Windows 全局代理。

## 实现与限制

- 被动键盘钩子在独立线程观察 Ctrl / Shift / Alt / Win / 空格，不吞键，不保存输入文字。
- 中英文转换状态通过目标焦点窗口的 IMM/TSF 兼容接口读取。
- 新版拼音英文状态使用与手动切换一致的精确 `0`。早期保留 `0x400` 的写法在测试环境中不能持续保持英文。
- 焦点稳定约 1.2 秒后若出现未识别手势的模式变化，仅暂缓当前上下文；切换窗口或主动 Ctrl+空格后重新启用，不改变全局开关。每个上下文最多自动写入五次。Snipaste 的 QWindowToolSaveBits 截图覆盖层会被跳过。
- 不切换旧版微软拼音，不删除输入法或用户数据，不自动提权、不注入 DLL。
- 日志在 `logs/`，配置状态在内存中，临时文件在 `temp/`。项目的本机日志、构建产物和启动快捷方式不纳入 Git。
- 约 50 ms 的轮询以及跨进程调用会产生生效延迟，不能保证切换焦点后的第一键绝对正确。
- 仅将 `0804` IME 作为测试目标；此语言 ID 也可能用于其他输入法，因此目前应搭配微软拼音使用。
- 原生任务栏中/英图标点击切换未被识别，请使用 Ctrl + 空格或工具菜单。
- 接口回读成功不等于实际打字成功；日志里的 `typing-UNVERIFIED` 需要结合人工输入验收。

可选诊断探针：设置 `-DPINYIN_BUILD_PROBE=ON` 构建 `mode_probe`。手动运行它会短暂改变当前 Codex/Edge 窗口的输入模式并尝试还原，不属于正常启动流程。

## 许可证和来源

MIT，详见 [LICENSE](LICENSE) 与 [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md)。上游源码已按固定提交包含在仓库中，构建不需要下载依赖。


## 0.2.2 修正

本机后续日志发现 Snipaste 截图覆盖层拒绝 IME 写入，旧版因此全局暂停。0.2.2 将保护范围限制在当前输入上下文，并跳过已识别的截图覆盖层；保留用户目标，返回正常输入窗口时自动继续。手动暂停仍由用户控制。28 项策略与回归检查通过，真实截图前后回归仍待验证。

# 阶段二十六：官方更新同步与兼容核验

2026-11-30。在 D 盘独立工作树合并两端官方默认分支，原有未跟踪日志未被覆盖。自动合并无冲突，合并树与预演一致，`git diff --check` 通过；两个合并提交均包含个人分支和对应 KDE 官方分支的父提交，控制面板模块源码未被此次合并覆盖。

| 端 | 官方快照 | 本地合并提交 | 状态 |
| --- | --- | --- | --- |
| Windows | `7b9b1f8a5150e89d1931a5c107f78562a6104b12`（16 个提交） | `a95673047f51ed350022164a3bd134329aa712a0` | 干净构建和 CTest 通过 |
| Android | `1c093f49c97b4c40811231c240817fbc41cda7ce`（22 个提交） | `5a056ca22029c1ce519f4a5a886658db6c5c64f7` | 保留本地候选；API 23–25 兼容检查未通过 |

## 核验结果

- Windows Release 配置干净构建 **688/688**；抽查网络实现、PanelEditor 的 Ninja 头文件依赖有效。串行 CTest **28/28** 通过（52.83 秒），包含 LAN、文件传输和插件加载。
- Android 单次构建含 `testDebugUnitTest assembleDebug` 成功，**54 套件、369 项、0 失败/错误/跳过**。首次测试进程的 512 MB 堆饱和，连续采样发现大部分时间花在完整 GC，仅停止这一隔离进程；用本机临时 init script 将测试 JVM 堆改为 2 GB 后完整重跑，未修改项目设置。
- Android 34 只读模拟器安装该候选 Debug APK；用 ADB 定向链路与 Windows 新构建进行生产 TLS 配对。选择桌面发起通知的「接受」后，只记录一次接受分发，且仅有一个 Android 主界面实例。控制面板正常载入，桌面合成 PNG 与 Android 缓存的 SHA-256 一致；桌面停止时显示离线缓存，恢复后沿用原配对重连。
- 此次断开是测试进程退出，不代表已验证丢包或休眠时的约 60 秒探活时间。未测试普通 Wi-Fi、实体手机、Android 23–25 实机或干净 Windows。独立桌面、D-Bus、模拟器和 ADB 已关闭，未更改公开 Release。

## Android Lint 阻止候选推送

`lintDebug --offline` 输出 **542 Error、20 Fatal、207 Warning、1 Hint**。按问题编号、严重级、相对路径及消息对比前一版，翻译报告中的 34 条替换未增加同类总数；实际新增 4 条 `NewApi`，均为共享 LAN 模块的 `Os.setsockoptInt`。本机 Android SDK API 表确认该方法自 API 26 提供，项目最低 API 是 23。API 34 联调的结果不能核销旧系统缺失方法的风险。

候选未改动共享网络实现来绕过此问题。拟议修复需确认：API 23–25 只启用系统默认 TCP keepalive，API 26 及以上继续使用 KDE 新增的 TCP 参数；确认后补旧版本边界回归、再跑 Lint 与构建。

原始证据位于本机 `D:/KDEBuild/official-sync-20261130-1247`。设备标识、测试配置和原始 UI/配对日志不上传。旧 Windows 第三方对应源码索引没有列出本次使用的 Qt WebSockets；公开 EXE 前需另行准备并核对匹配的发行材料。

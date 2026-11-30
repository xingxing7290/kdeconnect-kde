# 阶段二十五：智能家居模拟双端联调

2026-11-30。用 Windows 控制面板连接仅监听本机的 Home Assistant WebSocket 测试服务，Android 34 只读模拟器通过上一阶段的 ADB 定向链路使用同一 Debug APK。实体、凭据和拒绝结果均为合成，不操作家庭设备或实体手机。

## 修复与回归

- 延迟回包时，旧桌面实现已把命令标成成功；定向测试先失败，再修复为只接受对应请求 ID 的服务结果。
- 服务未回包时，旧实现不会给出明确结果；修复后约 8 秒报告请求失败，不重发命令，也不使正常读数进入离线状态。
- 握手测试实测旧客户端发送两次 `auth`，现在只在服务的 `auth_required` 挑战后发送一次。接口依据 [Home Assistant WebSocket API](https://contributors.home-assistant.io/core/internals/websocket-api/#authentication)。
- 旧 Windows 构建目录的 Ninja 对象记录包含 `#deps 0`，随后测试夹具在混用改变类布局的新头文件和旧对象时崩溃。新目录在同一 MSVC 子终端切到 UTF-8 后首次配置；抽查 `PanelEditor` 和控制面板插件的对象均列出 `panelhass.h`。不将旧增量产物用于双端结果或公开包。

## 双端实测结果

- Windows 新目录全量构建成功（688 步），随后串行 CTest **28/28** 通过（52.19 秒）。本轮 Android 未改运行代码；模拟器内核对同一 Debug APK 的 SHA-256 为 `E822BA5741DA8F04D1529BD47277D8A5B30CF873B41DDC262072CC76A738CBD1`，未重跑此前单元测试或 Lint。
- 重新执行生产 TLS 配对后，Android 智能家居页显示一个可操作的合成灯与一个只读温度读数 `23.5 C`。点开关约 2.45 秒后抓取到的实际界面仍显示 `Off`，无成功提示；服务延迟 6 秒确认并广播状态后，界面才显示 `On` 和 `Controlled E2E Lamp`。
- 第二次点击收到拒绝，界面显示 `Failed to control E2E Lamp: Unsupported action`，开关保持开启。回环服务只收到一次 `turn_on` 和一次 `turn_off`，未见重复认证。停止桌面进程后，模拟器上的开关变为禁用。
- Android 端缓存的配置修订号为 4，未包含此次模拟服务地址或模拟令牌。独立 D-Bus、桌面进程、回环服务、模拟器与专用 ADB 服务均已关闭。

原始日志位于本机 `E:/KDEConnectTestData/current-hass-e2e-20261130-121447`，本次干净构建的服务日志、CTest XML 和 UI 树位于其 `verified-run/evidence`。此次未验证真实 Home Assistant、实体设备、普通 Wi-Fi 或全功能产品验收，未生成或上传新的公开安装包。

## 复现入口

- 用新的专用桌面配置运行 `panelemulatorintegration --prepare <测试 profile>`。`--hass-e2e <测试 profile> <回环模拟服务端口>` 仅接受该工具生成的单页探针配置，并固定使用 Windows 回环及模拟凭据，不读写真实 Home Assistant 配置。
- `py -3 tests/integration/fake-hass-e2e.py --delay 6`（本机使用 `websockets` 11.0.3）在动态端口启动服务，首行 JSON 给出端口；重复认证会被拒绝。模拟开关初始关闭，`turn_on` 成功并广播实体变化，`turn_off` 被拒绝。传感器仅返回读数。
- 沿用[阶段二十四](MILESTONE-24-CURRENT-E2E.zh-CN.md)的模拟器校验和独立 D-Bus。此项使用定向发现，不代表普通 Wi-Fi 发现通过；本机测试配置、证书、原始 UI 树与命令日志均不上传。

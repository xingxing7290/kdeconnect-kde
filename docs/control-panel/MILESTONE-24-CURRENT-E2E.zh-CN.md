# 阶段二十四：新版 Windows 与 Android 联调

2026-11-30。使用 Windows `bb47cee6c` 构建和 Android `747ad9960` 对应的 Debug APK；只增加桌面的独立测试夹具和两端文档，不改变 APK 或桌面应用运行逻辑，不更新公开附件。

| 验证项目 | 本次观察 |
| --- | --- |
| 配对 | Android 34 只读模拟器发起配对，独立 Windows CLI 接受。两端使用生产 TLS；Windows 显示已配对、可达，控制连接来自 `127.0.0.1`。 |
| 18 槽位与执行 | Windows 用生产 `PanelEditor` 创建单页配置。Android 显示第一个按钮和 17 个空槽；一次真实触摸在桌面恰好生成一条测试执行记录，中文参数和工作目录完全匹配。 |
| 图标和多页 | 两页配置同步后，Android 缓存中的自定义 PNG SHA-256 与桌面文件一致；从网格向上滑动显示第二页，页码按钮也可切页。 |
| 离线与重连 | 停止测试托盘进程后，Android 保留第二页并显示离线；在按钮位置点击不执行。Windows 重启后沿用原配对重新可达，Android 回到首页，且不补发点击。再次选第二页触摸恰好生成第二条、属于第二页的执行记录。 |
| 电脑状态和唤醒 | Windows 采样并推送后，Android 空闲表盘显示 CPU、内存、系统盘、网络、运行时间和进程数。系统盘占用率与 Windows 原生采样一致；在原按钮位置首次触摸只唤醒，不增加执行记录。 |

## 测试边界

Windows 使用生产 `kdeconnect-indicator`、插件和独立 D-Bus、证书及配置；Android 使用专用 `emulator-5582` 与独立 ADB 5041，没有连接实体手机。定向发现通过已有 `DiscoverDesktop` 夹具，ADB reverse 将模拟器 `1717` 转到 Windows `1716`，并单独转发附件端口 `1739`。首次绑定 `1717` 被同一测试模拟器中旧 Release 的后台服务占用，停止该旧包后重启 Debug 解决。没有改防火墙或共享网络代码。Windows 默认 mDNS 可能产生局域网发现流量，不把定向链路当作普通 Wi-Fi 发现通过或完全网络隔离。

这轮没有操作真实 Home Assistant、声卡、其他桌面应用或实体设备，也不覆盖普通 LAN、多控制端长时运行、完整无障碍和干净系统安装。系统盘采样对比和模拟器启动不能代替这些验收。已公开 Android alpha.5 / Windows alpha.6 均早于新增表盘，本阶段不修改 Release。

联调后串行 CTest 为 28/28，45.65 秒。Android APK 未改变，本轮不重复计入此前 367 项单元测试，也不将历史 Lint 问题视为已解决。

## 复现与原始证据

- 沿用[阶段十](MILESTONE-10-EMULATOR.zh-CN.md)的独立设备、私有桌面配置及 ADB 校验。Windows 新版在托盘进程内运行后台服务。保持测试进程路径和模拟器序列号固定，不在日常 profile 上执行。
- `panelemulatorintegration --prepare <测试 profile>` 建立安全的执行目标；`--extend-pages <测试 profile>` 创建第二页和测试图标；`--sysinfo-dial <测试 profile> on|off` 仅接受已由此工具建立的两页探针配置，经生产编辑器开关采集和空闲表盘。无效参数实测被拒，配置散列不变。
- 本机证据位于 `E:/KDEConnectTestData/current-e2e-20261130-120202`：`evidence/ui` 保存配对、同步、第二页、离线、重连、电脑状态和唤醒的 UI 树与截图；测试 profile 的 `e2e-probe` 有两条实际执行记录；原始 CTest 记录在 `evidence/ctest-post-e2e.xml`。独立桌面进程、D-Bus、模拟器和 ADB 服务均已停止。测试私钥、设备标识记录和原始采样均只保留本地。
- APK SHA-256：`E822BA5741DA8F04D1529BD47277D8A5B30CF873B41DDC262072CC76A738CBD1`。
- Windows 托盘程序 SHA-256：`AF8E40EBA510AB7196E0298C65E43519BA189C2A03775B41858F18E7B85279F2`；控制面板插件 SHA-256：`72DA6E2B93AC0E8782C6FF06C041C96E84F0909CD92B9B8912780CAA59F9CD6D`。

# 阶段二十七：Windows 安装包与 Qt WebSockets 发行材料

2026-11-30。只改 Windows 打包、打包回归和说明；不改 KDE Connect 运行代码、共享 Craft 或 Android LAN。应用使用[阶段二十六](MILESTONE-26-UPSTREAM-SYNC.zh-CN.md)已经过 CTest 的 Windows 构建 `a95673047f51ed350022164a3bd134329aa712a0`。

## 打包验证

- 新增 Qt WebSockets 检查：Qt Core 与 WebSockets 的产品版本须一致；源码索引应明确指定组件版本、实际 DLL SHA-256、对应源码归档与许可文本。直接从指定分卷读取归档成员并比对哈希。旧发行材料确因缺少该模块在创建包目录前被拒绝；合成材料检查 18/18 通过。
- Qt 部署从指定前缀的 `qtpaths.exe` 获取路径。第一套独立前缀缺少 Qt 的部署元数据，工具未放入原生平台插件；该 EXE 表面上能安装，托盘程序实际未能注册到 D-Bus。本地首次验证保留失败记录，未将该包当成可交付版本。
- 补齐独立前缀的 `modules` 和 `mkspecs`，打包同时检查 `qwindows.dll` 和 `qoffscreen.dll`。重打包实际解析 153 个非系统运行库，检查通过的可公开分发 FFmpeg 未启用 `nonfree`。补入当前 Qt WebSockets 6.12.0 的准确本地构建源码快照，连同旧材料的 83 个索引归档逐项 SHA-256 核对通过。
- Inno Setup 7 生成未签名的本地测试安装器 `kdeconnect-controlpanel-local-qt6120-20261130-x64-setup.exe`（SHA-256 `EC53AB6C650E05C5137CFC522AB8C2F4D5D7DDFB5A4B53AAA9949675FC7FF059`）。E 盘隔离安装后，5,377 个载荷文件逐一比对 SHA-256；验证已安装的控制面板插件从本包加载 Qt WebSockets。原生窗口、同配置重复启动拦截、关闭清理、重启保留身份与退出后无残留进程五项通过。卸载移除程序和当前用户登记，测试配置私钥散列保持不变。

## 发布边界

- 6.12.0 的 DLL 与此前编译输出一致，归档采用 CMake 记录的实际源码树。用原始版本和官方补丁另行重建时，有一处文件仍与该源码树不同，因此不把它当成可复现的官方发布依赖；此次仅使用该构建完成本地验证。
- [Qt 6.12.1 官方发布](https://www.qt.io/blog/qt-6.12.1-released)的 WebSockets 源码归档已从 Qt 开放下载目录取得，且匹配[官方 SHA-256](https://download.qt.io/official_releases/qt/6.12/6.12.1/submodules/qtwebsockets-everywhere-src-6.12.1.tar.xz.mirrorlist)。尚未以完整、版本匹配的 Qt 6.12.1 运行时重新构建和验证 Windows 包；不能用该归档替换当前 6.12.0 DLL 的对应源码。
- 无真机、无干净 Windows VM、无新公开 Release。测试配置和原始日志留在本机 `D:/KDEBuild/windows-materials-20261130-1314` 与关联 E 盘隔离目录，不上传个人配置或私钥。

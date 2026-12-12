# 第三方组件

LetsPlayMC 自身代码由 shenshui6 以 MIT 许可证发布，完整许可见 LICENSE。

第三方依赖不改变各自许可证。分发二进制时需随附对应许可证，并遵守动态链接库的许可义务。

| 组件 | 用途 | 主要许可证 | 源码 |
| --- | --- | --- | --- |
| Qt 6 Base（Core、Gui、Widgets、Network、Concurrent） | 原生界面、网络、进程 | LGPL-3.0 / GPL / 商业许可，按所选发行包适用 | https://code.qt.io/qt/qtbase.git/ |
| libarchive | 只读解析 JAR、创建停服备份 | BSD 及各文件所附许可 | https://github.com/libarchive/libarchive |
| yaml-cpp | 插件 YAML 描述解析 | MIT | https://github.com/jbeder/yaml-cpp |
| Noto Sans / Noto Sans SC | 内置界面字体 | SIL Open Font License 1.1，许可随包附带 | https://github.com/notofonts/latin-greek-cyrillic / https://github.com/notofonts/noto-cjk |
| toml++ | Forge / NeoForge / Quilt 元数据解析 | MIT | https://github.com/marzer/tomlplusplus |

Windows 构建动态链接 Qt，不静态封装第三方依赖。用户可以用兼容库替换发布目录中的 DLL。`scripts/package-windows.ps1` 会复制当前工具链 `share/licenses` 中的实际许可；维护者发布前应核对本次构建的全部传递依赖（例如 TLS、压缩、字体库、MinGW 运行库）的许可与源码提供要求。Qt 对应源码及构建说明可从上述上游和发行包仓库获取。

Minecraft 服务端、Fabric、Forge、NeoForge、Paper、Purpur、Leaf 与用户导入的 Mod/插件由各自项目许可，不包含在本项目 MIT 授权范围内。它们只在用户操作后从相应上游下载。Minecraft 使用受 [Minecraft EULA](https://aka.ms/MinecraftEULA) 约束。

界面布局参考 [PassNAT 控制面板](https://dashboard.passnat.com/dashboard)，由本项目使用 Qt Widgets 实现。SakuraFRP 接口参考 [官方 OpenAPI 定义](https://github.com/natfrp/api)。

Noto Sans、Noto Sans SC 和思源黑体的 OFL 许可位于 `assets/fonts/`，打包时随应用分发。Java 发现参考 PCL2 公开设计思路，检测代码独立实现。


## FRP / FRPC

Portable builds bundle the `frpc` client from [fatedier/frp](https://github.com/fatedier/frp), pinned to v0.61.1 and SHA-256 verified by `scripts/fetch-frpc.py`. FRP is licensed under Apache License 2.0; see `third-party-licenses/FRP-LICENSE.txt` in each portable package. The client is invoked only when the user starts a configured tunnel.

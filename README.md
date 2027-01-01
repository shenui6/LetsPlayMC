<div align="center">
  <img src="assets/logo.svg" width="100" height="100" alt="LetsPlayMC 蓝色 LPMC 标识">
  <h1>LetsPlayMC</h1>
  <p><strong>让开服，简单一点。</strong></p>
  <p>Minecraft Java 版开服助手：在一个桌面工作台管理服务器、Java、控制台和扩展资源。</p>
  <p>
    <a href="https://github.com/shenui6/LetsPlayMC/actions/workflows/build.yml"><img src="https://github.com/shenui6/LetsPlayMC/actions/workflows/build.yml/badge.svg" alt="构建和测试"></a>
    <a href="https://github.com/shenui6/LetsPlayMC/actions/workflows/release.yml"><img src="https://github.com/shenui6/LetsPlayMC/actions/workflows/release.yml/badge.svg" alt="发布流程"></a>
    <a href="LICENSE"><img src="https://img.shields.io/badge/License-MIT-3b82f6?style=flat-square" alt="MIT License"></a>
    <img src="https://img.shields.io/badge/Tauri-2-24c8db?style=flat-square&amp;logo=tauri&amp;logoColor=white" alt="Tauri 2">
    <img src="https://img.shields.io/badge/React-HeroUI%20v3-66b2ff?style=flat-square&amp;logo=react&amp;logoColor=white" alt="React 与 HeroUI v3">
  </p>
  <p>
    <a href="https://github.com/shenui6/LetsPlayMC/releases">Releases</a> ·
    <a href="#开始使用">开始使用</a> ·
    <a href="#本地构建">本地构建</a> ·
    <a href="https://github.com/shenui6/LetsPlayMC/issues/new/choose">反馈与建议</a>
  </p>
  <sub>由 shenshui6 创作 · MIT 开源</sub>
</div>

## 界面一览

<table>
  <tr>
    <td align="center" width="50%"><img src="docs/images/home-light.png" alt="浅色首页：CPU、内存、磁盘和网络历史图表" width="100%"><br><strong>本机监控 · 浅色</strong></td>
    <td align="center" width="50%"><img src="docs/images/home-dark.png" alt="深色首页：CPU、内存、磁盘和网络历史图表" width="100%"><br><strong>本机监控 · 深色</strong></td>
  </tr>
  <tr>
    <td align="center"><img src="docs/images/servers.png" alt="服务器列表：核心、版本、人数、状态和操作" width="100%"><br><strong>服务器列表</strong></td>
    <td align="center"><img src="docs/images/create.png" alt="新建服务器：核心、Minecraft 版本、端口和内存配置" width="100%"><br><strong>新建服务器</strong></td>
  </tr>
</table>

![资源下载页，包含来源、类型、Minecraft 版本和服务器筛选](docs/images/downloads.png)

截图取自 Tauri 版，性能曲线、服务器和资源条目使用示例数据；应用运行时会采集本机性能。截图中的 `vREADME` 是文档标记。

## 当前功能

- **服务器管理**：创建、编辑、删除、启动和停止实例。选择已有且可直接运行的核心 JAR，检查本机端口占用，配置内存并处理 EULA。
- **本机监控与 Java**：显示 CPU、内存、磁盘、网络采样；扫描本机 Java，并按 Minecraft 版本及已知要求推荐运行环境。自动配置可以给出内存、人数和视距建议。
- **控制台与状态查询**：读取服务端实际输出、向当前进程发送指令。Tab 补全使用当前日志中解析到的指令提示；状态查询从服务器读取 MOTD 和人数。
- **扩展扫描与下载**：扫描 Mod 和插件 JAR 的元数据，区分客户端、服务端、通用或待确认项目。下载页支持 Modrinth 搜索和下载；选中服务器后使用该服务器的 Minecraft 版本。
- **外观**：原版 LPMC 标识、深浅主题、自定义强调色和字体。macOS 标题栏左侧显示三个圆形窗口按钮。非官方构建启动时提示，可手动关闭。

Tauri 版仍在迁移。隧道账户与远程隧道管理、完整的 CurseForge 下载、核心自动安装和 FRPC 集成尚未完整接入。旧 C++ / Qt 源码仍保留在仓库中。

## 开始使用

在 [Releases](https://github.com/shenui6/LetsPlayMC/releases) 中选择名称含 `-tauri` 的对应系统包；没有该类发布时，可从 [Build and test](https://github.com/shenui6/LetsPlayMC/actions/workflows/build.yml) 的成功运行下载 Artifacts（登录 GitHub 后可下载）。此前发布的 Qt 安装包对应旧版界面。

| 系统 | 文件 | 如何启动 |
| --- | --- | --- |
| Windows · amd64 / arm64 | `*-tauri.msi` 或 `*-tauri-portable.zip` | 安装 MSI，或完整解压 ZIP 后运行 `LetsPlayMC.exe`；需 WebView2 Runtime |
| macOS · Intel / Apple Silicon | `*-tauri.dmg` 或 `*-tauri-portable.zip` | 拖入「应用程序」，或解压并打开 `.app`；未进行 Apple 公证 |
| Linux · amd64 / arm64 | `*-tauri.deb`、`*-tauri.rpm` 或 `*-tauri-portable.tar.gz` | 使用系统包管理器安装，或解压后运行 `./LetsPlayMC.sh`；便携版需有 GTK 3 和 WebKitGTK 4.1 |
| Arch Linux · x86_64 | `letsplaymc-…-x86_64.pkg.tar.zst` | `sudo pacman -U <文件>`；请选用新版发布附带的 Arch 包 |

1. 准备适合游戏版本的 Java 和服务端核心。核心 JAR 和 Java 不随应用分发。
2. 在「服务器列表」点击「新建服务器」，选择核心类型、Minecraft 版本和端口。
3. 在实例的「设置」中填写服务端目录和可直接运行的 JAR 文件名，确认 Java 并接受 EULA，然后启动。
4. 在「控制台」查看服务端输出；属性页可查询正在运行的服务器状态。

## 构建与发布

CI 和 Releases 使用 **Rust + Tauri 2 + React + HeroUI v3**。在 Actions 手动运行 [Publish portable release](https://github.com/shenui6/LetsPlayMC/actions/workflows/release.yml) 时，输入 `MAJOR.MINOR.PATCH` 并选择 `dev` 或 `releases`。`dev` 会生成带运行编号的预发布版本；正式版使用输入的版本号。流程会检查整套产物并写出 `SHA256SUMS.txt`，不会覆盖已有发布。

更新检查只选择当前系统和架构的 Tauri 便携包。Windows、macOS 匹配 `.zip`，Linux 匹配 `.tar.gz`。默认不检查 dev；有可用的新版本时，可从提示框打开官方下载链接。

### 本地构建

准备 Node.js 24、npm 和 stable Rust，以及 [Tauri 所需的系统依赖](https://v2.tauri.app/start/prerequisites/)。Windows 需要 Microsoft C++ Build Tools 和 WebView2；macOS 需要 Xcode 命令行工具；Linux 开发环境需要 GTK / WebKitGTK 4.1 等开发库。

```sh
npm ci
npm run tauri:dev
npm run tauri build -- --no-bundle
```

`npm run dev` 仅启动浏览器界面，真实的服务器操作依赖 Tauri 后端。`--no-bundle` 输出应用二进制；CI 另有各平台打包步骤。

```sh
npm run build
cargo fmt --manifest-path src-tauri/Cargo.toml -- --check
cargo test --locked --manifest-path src-tauri/Cargo.toml
python -m unittest discover -s tests -p '*_test.py'
```

| 目录 | 内容 |
| --- | --- |
| `frontend/src/` | React 界面和样式 |
| `src-tauri/` | 系统采样、Java、Minecraft 进程、状态查询和更新检测 |
| `.github/workflows/` | 构建、打包与发布 |
| `assets/`、`docs/images/` | 项目标识、资源与文档截图 |
| `src/` | 旧 C++ / Qt 源码 |

提交信息采用 `类型(范围): 描述`，例如 `fix(ui): correct build notice layout`。

## 许可证

[LetsPlayMC 以 MIT 协议开源](LICENSE)。第三方组件的授权说明见 [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md)。

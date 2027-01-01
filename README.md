<div align="center">
  <img src="assets/logo.svg" width="112" height="112" alt="LetsPlayMC 蓝色 LPMC 线条标识">
  <h1>LetsPlayMC</h1>
  <p><strong>让开服，简单一点。</strong></p>
  <p>原生 Minecraft Java 版开服助手<br>从选择核心，到与朋友进入同一个世界。</p>
  <p>
    <a href="https://github.com/shenui6/LetsPlayMC/actions/workflows/build.yml"><img src="https://github.com/shenui6/LetsPlayMC/actions/workflows/build.yml/badge.svg" alt="Build and test"></a>
    <a href="https://github.com/shenui6/LetsPlayMC/actions/workflows/release.yml"><img src="https://github.com/shenui6/LetsPlayMC/actions/workflows/release.yml/badge.svg" alt="Publish portable release"></a>
    <a href="LICENSE"><img src="https://img.shields.io/badge/License-MIT-3b82f6?style=flat-square" alt="MIT License"></a>
  </p>
  <p>
    <img src="https://img.shields.io/badge/C%2B%2B-20-00599c?style=flat-square&amp;logo=cplusplus&amp;logoColor=white" alt="C++20">
    <img src="https://img.shields.io/badge/Qt-6-41cd52?style=flat-square&amp;logo=qt&amp;logoColor=white" alt="Qt 6">
    <img src="https://img.shields.io/badge/Windows_%C2%B7_macOS_%C2%B7_Linux-334155?style=flat-square" alt="Windows、macOS、Linux">
    <a href="https://github.com/shenui6"><img src="https://img.shields.io/badge/Creator-shenshui6-3987ef?style=flat-square" alt="Creator shenshui6"></a>
  </p>
  <p>
    <a href="https://github.com/shenui6/LetsPlayMC/releases"><strong>下载便携版</strong></a> ·
    <a href="#开始使用">快速开始</a> ·
    <a href="https://github.com/shenui6/LetsPlayMC/issues/new/choose">反馈与建议</a> ·
    <a href="#本地构建">参与开发</a>
  </p>
  <sub>由 shenshui6 创作 · C++20 + Qt 6 Widgets · MIT 开源</sub>
</div>

---

工作台采用可折叠侧栏和圆角无边框窗口，服务器列表、下载和设置集中在同一个 Qt 6 桌面应用中。支持跟随系统或固定深浅主题，并可更换强调色与字体。

> **Tauri Windows 审核版**：到 [Build Tauri preview (Windows)](https://github.com/shenui6/LetsPlayMC/actions/workflows/tauri-preview.yml) 选择成功的运行，在 **Artifacts** 下载 `LetsPlayMC-Tauri-Windows-amd64-…`（需要登录 GitHub）。解压后运行 `LetsPlayMC.exe`；`BUILD_COMMIT.txt` 记录构建对应的提交。从本地构建同一版本可运行 `npm ci` 和 `npm run tauri build -- --no-bundle`。
>
> **GitHub Releases** 和下方截图目前对应 C++ / Qt 版。Tauri 审核版从上面的 Actions 入口下载。

## 界面一览

<table>
  <tr>
    <td align="center" width="50%"><img src="docs/images/home-light.png" alt="浅色首页的电脑资源监控" width="100%"><br><strong>资源监控 · 浅色主题</strong></td>
    <td align="center" width="50%"><img src="docs/images/home-dark.png" alt="深色首页的电脑资源监控" width="100%"><br><strong>资源监控 · 深色主题</strong></td>
  </tr>
  <tr>
    <td align="center"><img src="docs/images/create.png" alt="创建服务端与 Minecraft 版本下拉选择" width="100%"><br><strong>选择版本，配置你的世界</strong></td>
    <td align="center"><img src="docs/images/mods.png" alt="Mod 与插件分类检测页面" width="100%"><br><strong>扩展兼容性，一目了然</strong></td>
  </tr>
</table>

首页性能卡片使用示例采样数据展示图表样式；应用运行时会采集并显示本机实时数据。截图页脚中的 `vREADME` 仅用于区分文档图片，不代表软件版本。

![下载页的 Minecraft 版本和服务器并排筛选](docs/images/downloads.png)

<details>
<summary><strong>点击查看 LPMC 水滴启动动画</strong></summary>

<p align="center"><img src="docs/images/startup-preview.gif" width="720" alt="LPMC 线条 Logo 收拢为水滴、落地并展开主窗口的启动动画"></p>

动画可点击跳过，也可在设置中关闭。上图为程序实际渲染的动画预览。

</details>

## 功能亮点

| 选择与创建 | 检测与配置 | 管理与运行 |
| --- | --- | --- |
| Minecraft 版本下拉选择 | Java 版本与架构检测 | 多服务端列表与实际状态 |
| 七种核心介绍与本地 JAR 导入 | TCP / UDP 端口与占用进程 | 实时日志、指令与安全停止 |
| 正版验证与 64×64 图标 | 结合硬件资源自动推荐配置 | 实际 MOTD、图标与玩家查询 |
| 原版、模组与插件生态 | Mod / 插件分类及兼容性提示 | 停服备份与独立实例目录 |

<details>
<summary><strong>展开完整功能清单</strong></summary>

- 服务器列表支持添加、编辑、删除列表项、启动 / 安全停止、实际进程状态；删除列表项会保留世界与文件。
- Minecraft 版本使用不可输入的下拉列表，按核心读取上游版本并缓存；切换核心切换对应列表，离线可使用缓存。
- 配置游戏版本、核心、Java、内存、端口、人数、MOTD、正版验证、视距与模拟距离；上传 Logo 自动居中裁剪为 64×64 PNG。
- 自动检测 TCP / UDP 端口，空闲显示绿字，占用显示红字及可读取的进程名 / PID，启动前重新检查。
- 自动配置读取实际物理内存、可用内存与 CPU 线程，结合核心、版本和 Mod 数量推荐内存、人数及视距，查看说明后应用。
- Java 自动发现、实际执行验证版本 / 架构 / 发行商，推荐匹配的 64 位运行时，并支持手动选择。
- 异步查询上游版本、下载核心，校验上游提供的摘要；安装前按 Mojang 元数据检查 Java 最低版本。
- 支持 Vanilla、Fabric、Forge、NeoForge、Paper、Purpur、Leaf，每种核心都有说明和兼容性提示。
- Fabric 自动解析稳定加载器与启动器；Forge / NeoForge 使用官方安装器安装，识别现代参数文件和旧版启动 JAR。
- 拖放 JAR、选择多个文件、扫描文件夹，本地分类 Mod、显示判断依据与加载器、搜索筛选，按目标核心导入。
- 服务端实时日志、控制台命令、安全停止与停服 `.tar.gz` 备份；TCP 状态查询实际 MOTD / 图标 / 人数，UDP Query 或 list 指令读取完整玩家名单。
- 导入本地可直接运行的核心 JAR；创建独立目录，不覆盖原目录。
- Qt 6 界面支持折叠侧栏、深浅主题和强调色，可选思源黑体、苹方、Material 或系统字体。默认可最小化到托盘，登录时自动启动可在设置中开启。
- 设置页可配置服务端核心下载源策略与 HTTPS 镜像模板，下载源测速排序，失败或摘要不符时回退官方源。
- OpenFRP、SakuraFRP 和 ChmlFrp 支持连接账户、读取远程隧道和创建 TCP 隧道。OpenFRP 按账号权限和远程端口范围调整；SakuraFRP 筛选支持公开游戏的节点，可由服务商分配公网端口。LoCyanFrp、ME Frp、PassNAT 可通过官方面板管理。支持导入服务商导出的单隧道 FRPC 配置（INI、TOML、YAML、JSON），需与内置 FRPC 兼容。
- 隧道与本机 TCP 端口不匹配时，可以改选或强制使用。应用保留配置路径，不复制文件中的凭据；修改已导入的文件后需重新校验。

</details>

## Logo 与启动动画

原创 LPMC 蓝色线条标识位于 `assets/logo.svg`，采用上排 L / P、下排 M / C 的圆头线条结构，统一用于侧栏、应用图标和启动动画，随项目以 MIT 发布。

原生 Qt 启动动画约 2.2 秒：标识描线浮现 → 线条连续收拢为水滴 → 加速落地、压扁与涟漪 → 主窗口从落点展开并轻微回弹。点击或按 Esc / 空格可以跳过；设置页可关闭动画，也可使用 `--no-animation`。透明窗口、淡入及遮罩的效果取决于桌面合成器；Wayland 可能限制窗口定位或遮罩，仍需实际系统验证。

## 核心怎么选

| 核心 | 适合的用途 | 可加载的扩展 |
| --- | --- | --- |
| Vanilla | 原版生存、原版机制 | 不支持 Mod / Bukkit 插件 |
| Fabric | 轻量模组、性能优化 | 对应版本的 Fabric Mod |
| Forge | 经典整合包、科技与魔法 | 对应版本的 Forge Mod |
| NeoForge | 现代模组与整合包 | 明确支持 NeoForge 的 Mod |
| Paper | 社区插件服 | Bukkit / Spigot / Paper 插件 |
| Purpur | 丰富的生存玩法配置 | 大部分 Paper 生态插件 |
| Leaf | 注重性能的插件服 | 相应 Paper 生态插件 |

Forge 与 NeoForge 不能默认混用；插件服不能直接加载 Fabric / Forge Mod。客户端通常需要同步内容模组。优化核心可能改变原版行为。

## 开始使用

从 [Releases](https://github.com/shenui6/LetsPlayMC/releases) 选择对应系统的便携包；首次发布前，也可从 [成功的 CI 运行](https://github.com/shenui6/LetsPlayMC/actions/workflows/build.yml) 下载 Artifacts（需要登录 GitHub），或按下文自行构建。

| 系统 | 便携包 | 启动方式 |
| --- | --- | --- |
| Windows x64 | `.zip` | 解压完整目录，运行 `LetsPlayMC.exe` |
| macOS | `.zip`（内含 `.app`，文件名标记架构） | 解压后打开 `.app`，当前使用临时签名、未公证 |
| Debian / Arch 等 Linux x86_64 | `.tar.gz` | 解压后运行 `./LetsPlayMC.sh`，要求 glibc ≥ 2.36 |

便携包包含应用运行依赖，请保留完整目录；Java 与 Minecraft 服务端核心另行准备。编译后的 Windows 本地打包目录为 `dist/LetsPlayMC-Windows`。

1. 安装适合游戏版本的 Java，点击「自动检测 Java」查看已验证运行时，或手动指定 `java` 可执行文件。
2. 打开「创建服务端」，选择核心与游戏版本，或选择「自定义核心」上传可运行 JAR。点击「检测性能并自动配置」应用推荐值，也可手动调整。应用会在保存位置建立独立实例子目录。
3. 阅读并勾选 Minecraft EULA 与核心安装器运行授权，再创建服务端。部分下载与安装器可能耗时数分钟。
4. 在「模组与插件」中添加 JAR。选择目标服务端后导入；不兼容或无法确认的文件会显示「强制使用 / 跳过」，默认跳过，所有源文件保留。
5. 在首页启动服务端，在「控制台」查看日志、输入指令；使用「安全停止」保存世界后退出。

**联机连接：** 同一台机器使用 `localhost:25565`，局域网使用宿主机的局域网地址与配置端口。公网访问需要用户自行设置路由器和防火墙。本程序不自动修改防火墙或提供内网穿透。

## Mod 分类的边界

这是基于作者声明的静态分析，不能保证一个 Mod 一定能在某个整合包中正常运行。

| 情况 | 行为 |
| --- | --- |
| Fabric `environment=client` | 标记仅客户端，默认不勾选；手动勾选后必须确认强制使用 |
| Fabric `environment=server` | 标记仅服务端，默认勾选 |
| Fabric `environment=*` 或规范允许省略该字段 | 标记双端，默认勾选 |
| Quilt 明确的运行端声明 | 识别运行端；加载器不匹配时提示，默认跳过 |
| Forge / NeoForge / 旧版 `mcmod.info` | 通常标记待确认；加载器匹配且用户确认后可手动导入 |
| Bukkit / Paper 描述文件与类引用 | 标记插件，检查 Bukkit / Spigot / Paper API、api-version、声明的前置插件与 NMS 引用 |
| 嵌套 JAR、多加载器、缺少描述文件 | 保守标记待确认，无法确认兼容性时提示强制使用 / 跳过 |
| 损坏、截断、超限或无效元数据 | 标记无效，禁止导入 |

不根据文件名猜测运行端，不把 Forge `displayTest` 或依赖条目的 `side` 当作整个 Mod 的运行端，不自动删除任何文件。导入前再次扫描，加载器混用、游戏版本限制或缺少前置插件时提示，保留同名已有文件。插件依赖会在用户跳过文件后再次检查。复杂 Minecraft 版本范围需要用户核对；插件类引用扫描有上限，扫描不完整时明确提示。强制使用仅复制文件，不能让不兼容的扩展正常加载；无效文件不能强制导入。不实现完整 Mod 依赖求解或运行行为验证。

扫描有归档条目数、归档大小和解压元数据大小限制，不解压 JAR 到磁盘、不执行 Mod。导入时单个文件上限为 512 MiB，一次扫描最多 1000 个 JAR。后台线程执行扫描和备份，避免阻塞界面。

## 自动配置与 Java 检测

自动配置是初始资源估算：预留至少 1.5 GiB 或总内存的四分之一，推荐堆内存通常不超过总物理内存的 60%，再受当前可用内存约束；Mod 较多时提高需求，CPU 线程和内存较少时降低人数与视距。资源不足会明确提示。它不会根据线程数推测真实单核跑分，也不会承诺某个 TPS；不同地图、整合包和玩家行为仍需运行后调整。

Java 检测参考 PCL2 的公开设计思路，使用独立 C++ 实现：缓存路径重新验证，扫描环境变量、PATH、注册表、常见发行商目录及 Minecraft / Prism / Modrinth 等运行时目录，并有限并行执行 `-XshowSettings:properties -version`，验证版本与架构。没有复制 PCL2 源码。参考：[Java.cs](https://github.com/Hex-Dragon/PCL2/blob/main/PCLCS/Java.cs)、[ModJava.vb](https://github.com/Hex-Dragon/PCL2/blob/main/Plain%20Craft%20Launcher%202/Modules/Minecraft/ModJava.vb)。

上传核心采用本地静态特征检测，支持 Paper / Spigot / Bukkit 及 Fabric / Forge / NeoForge 常见启动入口。特殊包装、嵌套分发或混合核心可能无法完整识别；此时扩展导入会请求用户判断。Forge / NeoForge 安装器不能作为独立启动 JAR 上传。

## GitHub Actions 发布

仓库的 **Actions → Publish portable release → Run workflow** 支持两个输入：

- `version`：填写 `0.2.0` 这样的三段版本号，不要加 `v` 或 `dev`。
- `channel`：选择 `dev` 或 `releases`。`dev` 生成类似 `v0.2.0-dev.12` 的预发布版，末尾为该发布工作流的运行编号；`releases` 生成正式版 `v0.2.0`。

发布版本会通过 CMake 的 `LETSPLAYMC_VERSION` 注入，软件侧栏、“关于”、`--version` 和 HTTP User-Agent 使用同一版本；macOS 数字版本字段使用其 `MAJOR.MINOR.PATCH`，长版本保留 dev 后缀。它只改变本次构建，工作流不会提交或修改源码中的默认版本。

三个平台各自编译、执行测试、收集运行依赖、验证便携包启动后，统一生成 SHA-256 校验和，再公开 GitHub Release。已有标签或 Release 不会被覆盖；失败时不公开残缺版本。上传中断可能留下草稿，需要维护者检查后删除草稿及对应标签，或使用新的版本重新运行。正式版标记为 Latest；dev 不改变 Latest。

发布工作流为 `amd64` 和 `arm64` 构建 Windows ZIP / MSI、macOS `.app` ZIP / DMG 及 Linux TAR.GZ / DEB / RPM，并另附 Arch Linux x86_64 包。Linux 便携版解压后运行 `LetsPlayMC.sh`；macOS 产物使用临时签名，未公证。Java 和服务端核心需另行安装或下载。

工作流仅在发布任务使用 GitHub 自动提供的 `GITHUB_TOKEN` 写入 Releases，无需在源码内放置个人 Token。仓库组织策略需要允许工作流写入仓库内容。Issue 页面提供结构化“错误报告”和“功能建议”表单。

普通 push / PR 会运行 **Build and test**，构建三平台便携包并检查 Arch Linux 兼容性；构建产物可从对应运行的 Artifacts 下载，保留 7 天。

## 资源下载

主导航栏的「资源下载」支持按 MOD / 插件、来源、分类、Minecraft 版本和目标服务器筛选 Modrinth 与 CurseForge 项目。选择服务器后会锁定其 Minecraft 版本与加载器；下载完成后可直接保存到该服务器的 `mods` 或 `plugins` 目录，未选择服务器时保存到系统下载目录。资源名称会尝试从 MC百科获取中文名称，查询失败时保留源名称。

Modrinth 无需账号密钥。CurseForge API 需要用户自行获取 API Key；只在当前运行会话内使用，不写入设置或配置文件。搜索和下载遵守各资源平台的许可与服务条款。

## 本地构建

依赖：CMake ≥ 3.21、C++20 编译器、Qt ≥ 6.4（Core / Gui / Widgets / Network / Concurrent；测试需要 Test）、libarchive、toml++、yaml-cpp。

优先使用系统中的 toml++；未安装时，CMake 自动下载并验证固定提交的 toml++ 3.4.0，首次配置需要联网。可通过 `-DFETCHCONTENT_SOURCE_DIR_TOMLPLUSPLUS=/path/to/tomlplusplus` 指定预先准备的源码供离线构建。

<details>
<summary><strong>Windows / MSYS2 UCRT64</strong></summary>

在 **MSYS2 UCRT64** 终端中执行：

```sh
pacman -S --needed mingw-w64-ucrt-x86_64-gcc mingw-w64-ucrt-x86_64-cmake mingw-w64-ucrt-x86_64-ninja mingw-w64-ucrt-x86_64-qt6-base mingw-w64-ucrt-x86_64-libarchive mingw-w64-ucrt-x86_64-yaml-cpp
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=ON
cmake --build build --parallel 4
ctest --test-dir build --output-on-failure
./build/LetsPlayMC.exe
```

打包时在项目根目录的 PowerShell 中执行（路径按自己的安装位置调整）：

```powershell
./scripts/package-windows.ps1 -QtBin C:/msys64/ucrt64/bin
```

</details>

<details>
<summary><strong>macOS / Homebrew</strong></summary>

```sh
brew install cmake ninja qtbase libarchive tomlplusplus yaml-cpp
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=ON \
  -DCMAKE_PREFIX_PATH="$(brew --prefix qtbase);$(brew --prefix libarchive);$(brew --prefix tomlplusplus);$(brew --prefix yaml-cpp)"
cmake --build build --parallel 4
ctest --test-dir build --output-on-failure
open build/LetsPlayMC.app
python3 scripts/package-macos.py --deploy-tool "$(brew --prefix qtbase)/bin/macdeployqt"
ditto -c -k --sequesterRsrc --keepParent dist/LetsPlayMC.app dist/LetsPlayMC-macOS-portable.zip
```

发布给其他 macOS 用户时，可另行配置开发者签名与公证。项目不内置签名身份。

</details>

<details>
<summary><strong>Debian 12+ / Ubuntu 24.04+</strong></summary>

```sh
sudo apt update
sudo apt install build-essential cmake ninja-build qt6-base-dev libarchive-dev libtomlplusplus-dev libyaml-cpp-dev
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=ON
cmake --build build --parallel 4
ctest --test-dir build --output-on-failure
./build/LetsPlayMC
sudo cmake --install build --prefix /usr/local
# 可选：生成带运行依赖的 Debian 包
cd build
cpack -G DEB
```

Wayland 需要安装发行版的 Qt Wayland 插件，例如 Debian 的 `qt6-wayland`。窗口拖动/缩放委托系统，实际效果取决于窗口管理器。

</details>

<details>
<summary><strong>Arch Linux</strong></summary>

```sh
sudo pacman -S --needed base-devel cmake ninja qt6-base libarchive tomlplusplus yaml-cpp
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=ON
cmake --build build --parallel 4
ctest --test-dir build --output-on-failure
./build/LetsPlayMC
sudo cmake --install build --prefix /usr/local
```

Wayland 可安装 `qt6-wayland`；中文字体可安装 `noto-fonts-cjk`。

</details>

CI 配置包含 Windows、macOS、Debian 12 的构建、测试与便携包启动检查，以及 Arch Linux 的编译和测试。当前结果请查看顶部构建徽章；图形桌面、窗口管理器与真实服务端的完整使用体验仍需在对应系统上验证。

## 验证与诊断

```sh
ctest --test-dir build --output-on-failure
# 无需联网，渲染指定页面后退出
./build/LetsPlayMC --screenshot screenshots/home.png
./build/LetsPlayMC --screenshot screenshots/dark.png --dark
./build/LetsPlayMC --screenshot screenshots/create.png --page create
# 单独检查实时上游版本，网络测试不加入 CTest
./build/versions_probe fabric
```

动画诊断支持 `--export-logo screenshots/logo.png`、`--record-startup screenshots/startup-frames`，以及 `--screenshot screenshots/drop.png --splash-frame 1380`。

页面参数支持 `home`、`create`、`mods`、`console`、`settings`、`about`。截图模式使用独立的测试数据目录。`--offline` 禁止启动时自动获取版本，但不禁止用户主动发起安装。

测试覆盖：真实 TCP / UDP 端口占用及进程识别、Java 子进程验证、资源推荐边界、64×64 图标、编辑持久化与删除保留文件、SLP 分片响应和 Query 完整名单、界面自动配置应用与强制 / 跳过导入，以及分类规则、加载器兼容、损坏归档、超限条目、EULA 前置检查、配置持久化、属性转义、备份内容、隐藏进程的输入输出与安全停止，以及界面导航、主题、核心选择、拖放扫描与默认勾选。进程测试使用本地模拟服务端，不代表所有 Minecraft 核心均已进行真实安装/开服实测。

## 网络与数据

- 元数据与下载：Mojang `piston-meta.mojang.com`、Fabric `meta.fabricmc.net`、Forge `files.minecraftforge.net` / `maven.minecraftforge.net`、NeoForge `maven.neoforged.net`、Paper `fill.papermc.io`、Purpur `api.purpurmc.org`、Leaf 官方 `Winds-Studio/Leaf` GitHub Releases。安装器还会自行下载相应游戏库。
- 仅接受 HTTPS 元数据与下载地址，保留 Qt TLS 校验；下载流式写入临时文件，成功后原子提交，有摘要则验证摘要。部分上游不提供摘要，此时无法做内容摘要比对。
- 没有内置密码、Token、账号、遥测或上传 Mod 的服务。不需要微软登录。
- 用户数据位于 Qt 的 `AppDataLocation`；可在「设置」查看并打开。服务端可放在用户选择的任意可写绝对路径。配置文件中保存本地路径属于正常用户设置。
- 备份保存路径会显示在控制台与底部状态提示；只允许停服备份，不追踪符号链接，避免打包目录外的数据。
- 默认开启 `online-mode=true`，可以在创建 / 编辑页切换；启用 `enable-query=true`，Query 使用与游戏相同端口的 UDP，供助手获取完整名单。SLP 仅返回样本时会明确标注，不能把样本当作完整在线名单。RCON 默认关闭。修改其他高级属性可在停止后编辑实例里的 `server.properties`，助手保留无关配置项。

上游的 API、可用版本及发布渠道随时可能变化。接口不可达或没有稳定构建会明确报错，不伪造版本或悄悄切换其他来源。Paper 仅自动安装稳定构建；Forge 优先推荐构建；NeoForge 仅显示已识别的稳定构建；Leaf 使用官方 Releases。非常旧的 Forge 发布命名差异、整合包自定义脚本和非标准核心可能需要手动安装。

当前没有一键 Java 下载、整合包依赖求解、运行中备份、远程面板、崩溃自动重启、自动端口转发或整合包导出。失败实例会保留便于检查，修正后可新建实例；不会自动删除失败目录。

## 源码结构

```text
src/mainwindow.*       界面、主题、用户流程、模组导入
src/widgets.*          原生绘图图标、方块场景、圆角容器、样式
src/brandlogo.*        LPMC 线条 Logo 与水滴变形
src/startupanimation.* 启动动画、主窗口展开与跳过
src/servermanager.*    核心元数据、安装、进程、配置、备份
src/corecatalog.*      核心介绍
src/modscanner.*       本地 Mod / 插件分类
src/jarinspection.*    自定义核心及插件 API / 依赖分析
src/extensioncheck.*   目标核心兼容性检查
src/javadiscovery.*    Java 路径发现与执行验证
src/portinspector.*    TCP / UDP 端口及进程识别
src/autoconfig.*       物理资源检测与配置推荐
src/serverquery.*      实际 SLP / UDP Query 查询
tests/                 QtTest 与可选的网络版本探测
scripts/               三平台便携打包与发布版本校验
packaging/             Windows 版本资源与 Linux 桌面入口
.github/               Issue 表单、跨平台 CI 与手动发布工作流
docs/images/           README 界面截图与动画预览
```

## 提交格式

提交标题使用 `类型(范围): 摘要`，例如 `fix(frp): 修复连接账户时闪退`、`fix(ci): 修复 Debian 12 构建`。类型可用 `feat`、`fix`、`docs`、`test`、`refactor`、`ci`；范围写实际修改的模块或流程。

## 许可证

Copyright © 2026 **shenshui6**。本项目使用 [MIT License](LICENSE)。第三方组件、Minecraft、各核心、Mod 与插件的许可证独立适用，见 [第三方说明](THIRD_PARTY_NOTICES.md)。本项目与 Mojang、Microsoft、PCL 及各核心项目无隶属关系。

---

<p align="center">
  <img src="assets/logo.svg" width="32" height="32" alt="LPMC"><br>
  <strong>LetsPlayMC</strong><br>
  <sub>准备好世界，和朋友一起开始。</sub>
</p>

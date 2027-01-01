# 第三方组件

LetsPlayMC 自身代码由 shenshui6 以 MIT 许可证发布，完整许可见 [LICENSE](LICENSE)。第三方组件保留各自的许可证。下表列出主要的直接依赖；完整依赖版本见 [package-lock.json](package-lock.json) 和 [Cargo.lock](src-tauri/Cargo.lock)。

| 组件 | 用途 | 许可证 |
| --- | --- | --- |
| [Tauri](https://github.com/tauri-apps/tauri) | 桌面应用、系统窗口与 Rust 接口 | MIT 或 Apache-2.0 |
| [React](https://github.com/facebook/react) | 界面渲染 | MIT |
| [HeroUI](https://github.com/heroui-inc/heroui) 和 [React Aria](https://github.com/adobe/react-spectrum) | 界面组件及无障碍交互 | MIT；React Aria 为 Apache-2.0 |
| [Tailwind CSS](https://github.com/tailwindlabs/tailwindcss) 和 [Motion](https://github.com/motiondivision/motion) | 样式与界面动画 | MIT |
| [Lucide](https://github.com/lucide-icons/lucide) | 界面图标 | ISC；另含上游声明的 MIT 图标 |
| [sysinfo](https://github.com/GuillaumeGomez/sysinfo)、[reqwest](https://github.com/seanmonstar/reqwest) 和 [zip](https://github.com/zip-rs/zip2) | 系统采样、网络请求和 JAR 元数据读取 | MIT；reqwest 可选 Apache-2.0 |

仓库收录的 Noto Sans、Noto Sans SC 和思源黑体按 SIL Open Font License 1.1 授权，许可位于 [`assets/fonts/`](assets/fonts/)。保留的 FRPC 下载工具对应 [fatedier/frp](https://github.com/fatedier/frp)，许可证见 [FRP-LICENSE](assets/FRP-LICENSE)；当前 Tauri 发布包未内置 FRPC。

Minecraft 服务端、第三方核心与用户导入的 Mod 或插件采用各自的许可，不属于本项目的 MIT 授权范围。使用 Minecraft 服务端须遵守 [Minecraft EULA](https://aka.ms/MinecraftEULA)。

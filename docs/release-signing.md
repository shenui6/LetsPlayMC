# 发布签名与校验

Windows 发布可以使用 Azure Artifact Signing 为 MSI 与便携包内的 EXE / DLL 签名。发布工作流会保留有效的第三方签名、签署尚未签名的文件、重新包装并签署 MSI，最后验证签名并生成 `SHA256SUMS.txt`。微软仍会根据签名与文件信誉决定是否显示 SmartScreen 提示。ZIP 和文档通过发布文件的 SHA-256 校验。

1. 在 Azure Artifact Signing 创建签名账户及通过身份验证的 **Public Trust** 证书配置文件。
2. 为构建身份授予证书配置文件上的 **Artifact Signing Certificate Profile Signer** 角色。为该身份创建 GitHub OIDC 联合凭据：发行者 `https://token.actions.githubusercontent.com`，受众 `api://AzureADTokenExchange`，主题 `repo:shenui6/LetsPlayMC:environment:windows-signing`。
3. 在官方仓库创建 `windows-signing` 环境，限制只允许 `main` 分支，并配置以下环境变量：
   - `AZURE_CLIENT_ID`、`AZURE_TENANT_ID`、`AZURE_SUBSCRIPTION_ID`
   - `AZURE_SIGNING_ENDPOINT`（签名账户所在区域的端点）、`AZURE_SIGNING_ACCOUNT`、`AZURE_SIGNING_PROFILE`
4. 在仓库的 Actions Variables 中将 `WINDOWS_SIGNING_ENABLED` 设为 `true`，再从 `main` 运行发布工作流。无需在 GitHub 或源码中保存证书私钥、访问令牌或 Azure 客户端密钥。签名开启时，任一 Windows 架构签名或验证失败会停止发布；未开启时发布说明会标明签名状态。

Windows MSI 支持安装目录、桌面图标、完成后启动，以及可自定义后缀的 Win+R 注册表启动名。DMG 采用拖拽安装，用户选择拷贝位置；Debian、RPM 和 Arch 软件包使用各自的系统包管理器和标准路径。macOS 当前采用 ad hoc 签名，未进行 Apple Developer ID 签名或公证；Linux 包当前由项目发布 SHA-256 校验值。已有发布文件不会被工作流覆盖。

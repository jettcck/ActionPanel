# v1.0.0 在资源管理器中定位文件及发行包验证

- 新增 StepType::SelectFileInExplorer，支持文件或文件夹路径、选中文件和打开目录，调用 explorer.exe 并输出 isSuccess。DataModuleTests::selectFileInExplorerValidatesPathsAndLaunchesExplorer 已通过。
- 当前版本元数据为 1.0.0，完整打包和哈希将在本轮构建后记录。

# v0.98.0 全局动作页主机兜底及发行包验证

- 全局场景至少保留一个未绑定主机的默认页。管理器禁用该页的主机编辑、移动和删除入口，手动删除与移动也拒绝移除最后兜底页。配置载入遇到无兜底页时清除全局首个页的绑定，空页列表则补建空白页。手动场景选择和场景锁定菜单过滤没有本机可用页的场景。证据见 `CoreTests::globalSceneAlwaysKeepsAnUnboundFallbackPage`、`UiTests::profileManagerProtectsTheLastUnboundGlobalPage` 和 `artifacts/v0.98.0-global-ui.txt`。
- `scripts/build.ps1 -Package` 的 Windows x64 Release 编译成功，完整 CTest **7/7 通过**，总计 **61.08 秒**。包内版本查询、清环境独立启动和临时配置创建均通过，证据见 `artifacts/v0.98.0-ctest.txt`、`artifacts/v0.98.0-version-out.txt` 和 `artifacts/v0.98.0-package-smoke-app.log`。
- 发行 ZIP 共 **37** 个文件，大小 **14,739,454** 字节，SHA-256 为 `6d6ed947531dc37801290898483fdaad0f7d4248c3ebcd13c38e83055b80b443`。部署目录 EXE SHA-256 为 `7e7f84cb5e38a99bef3a2e4d0208e56164014fa5822a91c59ab3fa7e78635278`，清单见 `dist/SHA256SUMS.txt`。PE 文件和产品版本均为 `0.98.0`。
- 本轮发布附件为 `ActionPanel-0.98.0-win-x64.zip` 和 `SHA256SUMS.txt`。远端 Release 附件下载后再次核对 ZIP 摘要和清单内容，证据见 `artifacts/v0.98.0-release-download.zip` 与 `artifacts/v0.98.0-release-download-SHA256SUMS.txt`。
- `windeployqt` 仍在中文 SDK 路径输出翻译目录路径警告，部署包版本查询和独立启动均通过。
# v0.97.0 动作页主机绑定及发行包验证

- 动作页新增可选主机名，匹配时不区分大小写；空字段适用于所有主机。配置序列化保留新字段，旧版未带字段的 JSON 仍可载入；错误类型或超过 255 字符的字段拒绝载入。场景匹配仅考虑当前主机可用页，面板分页过滤不适用页面，临时页加载受主机校验，切换到其他主机时关闭不再适用的临时页。管理器支持手动输入主机名和一键填入本机名。
- `scripts/build.ps1 -Package` 的 Windows x64 Release 编译成功，完整 CTest **7/7 通过**，总计 **61.79 秒**。主机绑定专项核心 **3/3** 和 UI **4/4** 通过，含初始化与清理。
- 发行 ZIP 共 **37** 个文件，大小 **14,737,407** 字节，SHA-256 为 `3b55b00c93ff58a2a614cc5280d449de48e18713002c3364309e1937ea0046c1`；EXE SHA-256 为 `8a17dc53cccb9998327a28ea8192624abe4beba296c388c1d8ef02fc5f16860e`。PE 文件和产品版本均为 `0.97.0`。
- ZIP 独立解压后 `--version` 输出 `ActionPanel 0.97.0`，包内 EXE 哈希与部署目录一致。清空 Qt 插件变量、仅保留 Windows 系统 PATH 后独立启动 3 秒，进程存活并创建临时配置。证据见 `artifacts/v0.97.0-version-out.txt`、`artifacts/v0.97.0-package-smoke-app.log`、`artifacts/v0.97.0-host-binding-core.txt`、`artifacts/v0.97.0-host-binding-ui.txt` 和 `dist/SHA256SUMS.txt`。
- `windeployqt` 输出翻译目录路径警告；部署包版本查询和独立启动均通过。GitHub Release 含 ZIP 与 `SHA256SUMS.txt` 两项附件；下载后的 ZIP 为 **14,737,407** 字节，SHA-256 与本地一致。远端清单中的 ZIP 和 EXE 摘要均与本地核对相符，下载证据见 `artifacts/v0.97.0-release-download.zip` 与 `artifacts/v0.97.0-release-download-SHA256SUMS.txt`。

# v0.96.0 附加通用动作页及发行包验证

- 场景管理新增“附加通用页”按钮，只列出通用场景中尚未附加的动作页。附加引用写入场景现有 `pageIds`，排在专属页之后；专属页和附加页各自在所属区段内排序，不能越过分界。`UiTests::managerAttachesOnlyUnattachedGenericPagesAfterOwnedPages` 覆盖入口状态、选择对话框、重复附加与非法来源拒绝、页序边界和 JSON 往返。
- Windows x64 Release 构建成功，完整 CTest **7/7 通过**，总计 **58.86 秒**。场景 UI 套件单独运行也通过。发行 ZIP 共 **40** 个文件，大小 **14,734,110** 字节，SHA-256 为 `532ff68dd48817372f4f8888491a1da6b751389f1f6b0e3c0b0fe3f919480e91`；EXE SHA-256 为 `2c650511f5ec454f9d324fe5bdd2736bd4f8eb594a6afb9f50e33616f2558272`。PE 文件与产品版本均为 `0.96.0`。
- ZIP 解压后的 EXE 输出 `ActionPanel 0.96.0`，并与部署目录 EXE 哈希一致。清空 Qt 插件环境变量、仅保留 Windows 系统 PATH 后以隐藏模式独立启动 3 秒，进程存活且创建临时配置成功。`windeployqt` 仍打印翻译目录路径警告；该警告未阻止部署版启动或版本查询。
- 证据为 `artifacts/v0.96.0-clean-version.txt`、`artifacts/v0.96.0-package-smoke-app.log` 和 `dist/SHA256SUMS.txt`。本机桌面上的 Quicker 管理窗口与动作页渲染逐项对照未执行。

# v0.95.0 场景进程拾取及发行包验证

- 场景管理器的自定义场景增加“拾取窗口进程”按钮，复用 UIA 拾取器。读取被选中控件所属进程，规范化 EXE 名称、保留已有输入、忽略大小写及 `.exe` 重复项；内置场景禁用该入口。`UiTests::profileProcessPickerAddsNormalizedProcessesAndPreservesManualEntries` 覆盖归一化、合并、去重、保存/重载和内置场景限制，连同初始化与清理共 4/4 通过。该回归通过公开添加方法验证写入路径，实际物理鼠标拾取尚未执行。
- `scripts/build.ps1 -Package` 全量 CTest **7/7** 通过，总测试时间 **59.96 秒**。发行 ZIP 含 **37** 个文件，大小 **14,732,346** 字节，SHA-256 为 `7467eb2e18770c8885915f3f9cd787f43a069857b0ad8e3b4875074366243c7e`。`ActionPanel.exe` 大小 **4,217,344** 字节，SHA-256 为 `da1e9414cba3dd548bec1823941d2536d2d76ec8acd8060b4145e37d0e5bdadf`。PE 文件及产品版本均为 `0.95.0`。
- ZIP 独立解压至 `artifacts/v0.95.0-clean-package-verify`，版本查询输出 `ActionPanel 0.95.0`，退出码为 0；独立启动冒烟运行并创建临时配置。EXE 版本、发行摘要及包内 README、ALIGNMENT、THIRD_PARTY 与部署目录核对一致。证据见 `artifacts/v0.95.0-final-build.log`、`artifacts/v0.95.0-process-picker-ui.txt`、`artifacts/v0.95.0-clean-version.txt`、`artifacts/v0.95.0-package-smoke-app.log` 和 `dist/SHA256SUMS.txt`。

# v0.94.0 外部启动 URI 兼容及发行包验证

- 外部启动命令新增 `actionpanel://`、`quicker://` 和路径式 `runaction/`、`debugaction/` 解析，支持 URI 百分号编码动作标识和参数，以及 `exesettings:`、`settings:` 设置页定位和 `showmessage:` 提示消息命令。原有前缀命令、IPC 回执和 `-c/-cN` 行为继续保留。`exesettings:` 打开场景与动作管理器。设置页跳转清理搜索词、切换分类并滚动到目标，保存失败则停留原页。
- `CoreTests::externalDebugCommandsRoundTripAndKeepLegacyRequests` 与 `UiTests::externalManagerSettingsPageAndMessageCommands`、`UiTests::settingsNavigationAppliesAppearanceAndPreservesFailures` 覆盖 URI 编码、旧式参数原样保留、exesettings 管理器、设置页定位与保存失败、含冒号纯文本消息和四类提示。核心专项 3/3 通过，UI 两项连同初始化和清理为 4/4 通过。

- `scripts/build.ps1 -Package` 完成 Windows x64 Release 构建与完整 CTest，**7/7** 通过，总测试时间 **58.03 秒**。发行 ZIP 含 **39** 个文件，大小 **14,731,583** 字节，SHA-256 为 `ac9e3606800a6ea522e2b13d9f7c1933f7d0caedac24fc39d884e4b7e3ff456c`。`ActionPanel.exe` 大小 **4,215,296** 字节，SHA-256 为 `7b9b256075ac37ef862662a1dde28e4f664a3e2b411ffb6c95c3369908740da7`。PE 文件和产品版本均为 `0.94.0`。
- ZIP 解压至 `artifacts/v0.94.0-clean-package-verify`。清除 Qt 环境后版本查询退出码为 0，输出 `ActionPanel 0.94.0`。独立启动冒烟存活通过并创建临时配置文件；包内 EXE 和 README、ALIGNMENT、THIRD_PARTY 均与部署源文件一致。
- 官方手册没有确认 `actionpanel://`、`quicker://`、路径式运行命令，以及本地页面标识映射；这些按本项目扩展/页面别名记录。Quicker 设置页 ID 映射、`installskin:`、`previewaction:`、完整原版界面对照仍待实测。`windeployqt` 输出既有翻译目录路径警告。
- 证据文件为 `artifacts/v0.94.0-final-build.log`、`artifacts/v0.94.0-core-uri.txt`、`artifacts/v0.94.0-ui-external-settings.txt`、`artifacts/v0.94.0-clean-version.txt`、`artifacts/v0.94.0-package-smoke-app.log` 和 `dist/SHA256SUMS.txt`。

# v0.93.0 左键辅助自定义规则及发行包验证（2026-12-23）

- 左键辅助设置页支持规则新增、删除、恢复默认、双击动作编辑、启用开关、保留原始按键、按下动作、长按动作、长按时间、进程覆盖和全局黑名单。规则运行时接入 `QuickActionRunner`，右键支持复制或粘贴，X1/X2 支持粘贴。
- 修正黑名单命中后进入旧默认命令回退、同一按键重复 `WM_KEYDOWN` 重复排队、`Escape` 规范化和左键拖选结束后长按状态残留。`CircleTests` 覆盖默认映射、规则进程覆盖与黑名单、单次路由、重复按键、长按实际触发、暂停清理和 `Escape` 规范化。设置页回归 `UiTests::leftButtonAssistSettingsPreserveParametersAndRejectInvalidRules` 覆盖双击编辑入口、取消编辑、动作参数回填和保存、非法键位和动作、JSON 往返、旧配置缺省以及删除引用动作后的规则清理。
- `scripts/build.ps1 -Package` 的 Release 构建、Windows x64 部署和完整 CTest 通过，**7/7** 测试通过，总测试时间 **57.32 秒**。发行 ZIP 共 **37** 个文件，大小 **14,727,131** 字节，SHA-256 为 `ae5db1c6034362bf7ae7321eb08d328fa91e9f372157985e44cb683b4c2dbfab`。`ActionPanel.exe` 大小 **4,205,568** 字节，SHA-256 为 `3b8dea1b1bfb65de65a2d9ad572079b055d930101559e5450ef7442330180cb5`。解压到独立目录后，EXE、README 和 ALIGNMENT 与部署源文件的哈希一致，PE 文件版本和产品版本均为 `0.93.0`。清除 Qt/QML 环境变量并仅保留 Windows 系统 PATH 后，解压版 `ActionPanel.exe --version` 退出码为 0，输出 `ActionPanel 0.93.0`。
- 真实物理输入、多 DPI 和本地 Quicker 同版本布局仍待逐项实测。构建工具继续报告既有 Qt 翻译路径警告。证据文件为 `artifacts/v0.93.0-final-build.log`、`artifacts/left-assist-0.93.0.txt`、`artifacts/left-assist-ui-0.93.0.txt` 和 `dist/SHA256SUMS.txt`。

# v0.92.0 左键辅助快捷操作及发行包验证（2026-12-23）

- 纯 HTML 选区由 `QTextDocumentFragment` 提取搜索和翻译文本，并正常显示菜单。纯文本复制不带 HTML MIME，保留格式复制同时写入 HTML 与纯文本。文件 URL 操作采用 URL 解码后的本地路径。剪贴板探测使用专用 MIME 标记，保存和恢复均校验序列号并屏蔽剪贴板自动触发与历史记录。
- 左键按住时支持 C/X/V/A/S/D/R/B/Z/I/U、CapsLock 及 X1/X2。按键命令在按下后排队执行，X1/X2 对应粘贴，左键松开后不会再打开划词菜单。设置页复用划词菜单总开关，并说明可用键位。搜索和运行读取当前选区，常用编辑操作向原目标窗口发送快捷键。
- `CoreTests::selectionAssistClassifiesContentAndActions`、`CircleTests::leftButtonAssistMapsCommandsAndIgnoresPausedInput`、`CircleTests::leftButtonAssistRoutesOnceBeforeReleaseAndCancelsStaleCommands` 和 `UiTests::selectionAssistSettingDescribesMenuAndLeftButtonShortcuts` 覆盖选区内容、默认按键映射、侧键映射、单次路由、暂停/禁用清理和设置说明。完整 CTest **7/7 通过**，总测试时间 **56.20 秒**。单独运行左键辅助两项回归测试，结果 4 passed、0 failed、0 skipped，含初始化与清理。
- `scripts/build.ps1 -Package` 完成 Release 构建、全量测试、Windows x64 部署和 ZIP 生成。发行 ZIP 共 **37** 个文件，大小 **14,706,927** 字节，SHA-256 为 `3fc723caf5061a8c6a0428825419fbd8e135c50d6439008bec2ab9e9005fbac4`。EXE SHA-256 为 `32a7a017c525ae002bd1573b304b7455780c207cc67733b486d2bc494030dca9`。解压到新目录后，EXE、README 和 ALIGNMENT 与源文件哈希一致。清除 Qt 开发环境后运行 `ActionPanel.exe --version` 输出 `ActionPanel 0.92.0`，PE 数值版本为 `0.92.0`。
- `windeployqt` 继续报告翻译文件路径警告。左键辅助自定义规则、长按、多进程覆盖、真实物理输入及 Quicker 原版布局对照仍待推进。

# v0.91.0 左键选区 MIME 内容捕获及发行包验证（2026-12-23）

- `platform::SelectionCaptureResult` 保留选区的纯文本、HTML、图片和文件 URL 列表。`SelectionAssistPopup` 新增富文本、图片和多文件分类，支持保留格式复制、打开 Bing Visual Search 入口并将图片写入剪贴板、批量打开文件和批量定位文件，并继续按剪贴板序列号保护用户后续复制内容。
- `CoreTests::selectionAssistClassifiesContentAndActions` 覆盖富文本、文件列表和图片分类。`UiTests::selectionAssistPopupShowsContextActions` 覆盖富文本复制的 HTML MIME、文件列表按钮和图片按钮。完整 CTest **7/7 通过**，其中 UI 测试单独复核通过。
- `cmake --build build --config Release --parallel 1` 通过。清除 Qt 开发环境变量后，`dist/ActionPanel/ActionPanel.exe --version` 输出 `ActionPanel 0.91.0`。发行 ZIP 共 **37** 个文件，大小 **14,701,585** 字节，SHA-256 为 `1e106157951f8bf9208f733764ab0ebb93c6b2e03dcf24e186db83e7ff57f360`。`ActionPanel.exe` SHA-256 为 `24606eb66de3ece4e347178c3cd7b28b6e5e501bb753164dce717f1cdf94db2e`。
- 真实浏览器专用上下文、图片上传流程、真实桌面选区、输入法、多 DPI 和 Quicker 同版本菜单布局仍待实测，完整 1:1 对齐目标继续进行。

# v0.90.0 左键选区内容识别及发行包验证（2026-12-23）

- `SelectionContentKind` 将选区识别为 URL、邮箱、文件路径或普通文本。浮动菜单按类型显示复制、打开、定位、邮件、搜索、翻译和面板入口，文件路径的定位通过 `explorer.exe /select`，邮箱通过 `mailto:` 打开。
- `CoreTests::selectionAssistClassifiesContentAndActions` 覆盖四类输入和动作集合。`UiTests::selectionAssistPopupShowsContextActions` 覆盖四类窗口状态。串行执行 `scripts/build.ps1 -Package` 后完整 CTest **7/7 通过**，总测试时间 **60.40 秒**。
- 部署版 `ActionPanel.exe --version` 输出 `ActionPanel 0.90.0`。发行 ZIP 共 **37** 个文件，大小 **14,695,668** 字节，SHA-256 为 `2a70f2ef0accfbfb0fb2894e4bb91afd7c627bb7940008bbf811ba5b07a2096a`。`ActionPanel.exe` SHA-256 为 `dca560e4fe3fcffdbd04d83b6aa3cebdac56ce2461b94e2c8a3ab4da6a111fbd`。
- `windeployqt` 报告既有翻译路径警告，部署版启动及版本查询正常。真实桌面选区、文件定位、邮件客户端、输入法及原版同 DPI 菜单仍待实测，GitHub Release 发布状态待核对。

# v0.88.0 Windows 系统事件自动触发及发行包验证（2026-12-23）

- 自动化触发新增 `sessionSwitch`、`sessionLock`、`sessionUnlock`、`sessionLogon`、`sessionLogoff`、`sessionRemoteConnect`、`sessionRemoteDisconnect`、`sessionConsoleConnect`、`sessionConsoleDisconnect`、`powerResume`、`powerSuspend`、`sessionEnding`、`displaySettingsChanged` 和 `userPreferenceChanged`。Qt 原生事件过滤器处理 Windows 消息，WTS 会话通知绑定到主面板窗口，事件名称和详细信息支持大小写不敏感的匹配目标筛选。
- 设置页类型列、稳定 JSON 键、保存读取、Controller 窗口句柄绑定和内置指南均已接入。`CoreTests::automationTriggerEngineHandlesWindowsSystemEvents` 覆盖会话通配匹配、锁定、电源恢复、显示设置变化、详细信息筛选和序列化，`UiTests::settingsRoundTripsWindowsSystemAutomationTriggers` 覆盖设置页往返。
- `cmake --build build --config Release --parallel` 通过，`ctest --test-dir build -C Release --output-on-failure` 完整 **7/7 通过**，总测试时间 **64.27 秒**。`scripts/build.ps1 -Package` 重新完成 Windows x64 Release 构建、Qt 部署和压缩包生成，部署版 `ActionPanel.exe --version` 输出 `ActionPanel 0.88.0`。
- 分发包 `dist/ActionPanel-0.88.0-win-x64.zip` 共 **37** 个文件，大小 **14,188,678 字节**，SHA-256 为 `a0f2ad02b3944cf0ce7d9f300ca270be9c131dbf452b90dc0e0ebdf9560ee9ec`。`ActionPanel.exe` SHA-256 为 `f0c9b3c0a7c93303494b03dec5324eb497bcd635957d141ccf5da3174202b33`。
- 当前验证覆盖确定性消息分发和设置页往返，真实锁屏、解锁、睡眠恢复、显示器变化、用户偏好变化以及远程会话仍待在实际桌面操作中逐项核对。windeployqt 继续输出既有翻译路径警告 `Translations will not be available`，不影响本次部署版版本查询、CTest 和 SHA-256 清单。

证据文件：`dist/SHA256SUMS.txt`。

# v0.87.0 网络连接与断开自动触发及发行包验证（2026-12-23）

- 自动化触发新增 `networkConnected` 和 `networkDisconnected`。调度器每秒检查非回环、已启用且有 IP 地址的网络接口，首次采样只建立在线状态基线，状态变化才触发动作。支持 `online`/`connected`/`up` 与 `offline`/`disconnected`/`down` 匹配目标。
- 设置页类型列、JSON 键、保存读取、Controller 调度器启停和内置指南均已接入。`CoreTests::automationTriggerEngineDetectsNetworkConnectAndDisconnect` 与 `UiTests::settingsRoundTripsNetworkAutomationTriggers` 覆盖序列化、首次基线、连接变化、断开变化和匹配目标。
- `scripts/build.ps1 -Package` 完成 Windows x64 Release 构建、Qt 部署和压缩包生成。完整 CTest **7/7 通过**，总测试时间 **63.38 秒**。部署版在清除 Qt 环境变量后运行 `ActionPanel.exe --version` 输出 `ActionPanel 0.87.0`。
- 分发包 `dist/ActionPanel-0.87.0-win-x64.zip` 共 **37** 个文件，大小 **14,185,940 字节**，SHA-256 为 `6f2a2911bcb444e9e07cafa4b23e19801143ae08e19a7d2acf7b36dcc04b8b33`。`ActionPanel.exe` SHA-256 为 `843e4db3c7c0056707f29024932217c07087620856440870a2ccc9f144975d9e`。
- ZIP 包含可执行文件、Qt6 运行库、平台插件、TLS 插件、MSVC 运行库、示例、README、ALIGNMENT 和许可证文件。windeployqt 仍输出既有翻译路径警告 `Translations will not be available`，部署版版本查询、CTest、清单和 SHA-256 清单均正常。

证据文件：`artifacts/v0.87.0-build.log`、`artifacts/v0.87.0-compile.log`、`dist/SHA256SUMS.txt`。

# v0.86.0 进程启动与退出自动触发及发行包验证（2026-12-23）

- 自动化触发新增 `processStarted` 和 `processExited`。调度器通过 Windows `CreateToolhelp32Snapshot` 每秒采样运行进程集合，进程名会忽略大小写和 `.exe` 后缀。首次采样只建立基线，后续新增或消失的匹配进程才触发动作。
- 设置页类型列、JSON 键、保存读取、Controller 调度器启停和内置指南均已接入。核心测试 `CoreTests::automationTriggerEngineDetectsProcessStartAndExit` 与设置页测试 `UiTests::settingsRoundTripsProcessAutomationTriggers` 通过，两个专项命令退出码均为 0。
- `scripts/build.ps1 -Package` 完成 Windows x64 Release 构建和 Qt 部署。完整 CTest **7/7 通过**，总测试时间 **63.69 秒**。部署版 `ActionPanel.exe --version` 输出 `ActionPanel 0.86.0`。
- 分发包 `dist/ActionPanel-0.86.0-win-x64.zip` 大小 **14,680,341 字节**，SHA-256 为 `9e746c0f9e1600d99b56a8b326a83eb0963e9d8cdc8b2d89cc4afebb0851085a`。`ActionPanel.exe` SHA-256 为 `965c89e11ec183f8842448fa1ce985679862133c0b5c6d74a227745ea1198e04`。
- ZIP 包含可执行文件、Qt6 运行库、平台插件、TLS 插件、MSVC 运行库、示例、README、ALIGNMENT 和许可证文件。windeployqt 仍输出既有翻译路径警告 `Translations will not be available`，部署版版本查询、CTest 和文件清单均正常。

证据文件：`artifacts/v0.86.0-build.log`、`artifacts/v0.86.0-compile.log`、`dist/SHA256SUMS.txt`。

# v0.85.0 文本指令直链分享与发行包验证（2026-12-23）

- 文本指令设置页支持分享选中的可见规则。上传使用标题生成 `.aptext.json` 直链，首次创建发送 `If-None-Match: *`，更新发送 `If-Match: *`，上传成功后可复制链接。
- 支持从 HTTPS 直链下载配置包，下载内容经过 2 MiB 限制和现有规则包格式校验，在预览中逐条查看 JSON、跳过冲突并选择导入。取消下载或预览不会修改当前草稿。
- `UiTests::settingsTextCommandShareAndDownload` 通过本机回环 HTTP 服务验证首次上传、同名拒绝、覆盖更新、非法链接、坏格式、超大响应、取消和选择导入。专项结果为 **3 passed / 0 failed**。完整 UI 重跑为 **14 passed / 0 failed**，核心测试为 **10 passed / 0 failed**。
- `scripts/build.ps1 -Package` 完成 Windows x64 Release 构建、CTest **7/7 通过**、Qt 部署和压缩包生成。部署目录启动冒烟已完成。
- 分发包 `dist/ActionPanel-0.85.0-win-x64.zip` 大小 14,677,388 字节，SHA-256 为 `f846a75c5b6b69ad5c9e9f17b56ae9dba3849f2f18bf34c5d95dbf31d1e55813`。`ActionPanel.exe` SHA-256 为 `dbb31ed90151bc3304c931be5a01660c7ac179df4dcfc62682d4a2dd7e7f8f45`，文件版本和产品版本均为 `0.85.0`。
- 本轮在线传输只覆盖自有 HTTPS 直链和本机回环服务，不包含托管账户、网页详情页、重定向或公网服务实测。输入法、跨屏鼠标和原版同 DPI 对照仍待验证。

证据文件：`artifacts/v0.85.0-build.log`、`artifacts/v0.85.0-ActionPanelTests-windows.txt`、`artifacts/v0.85.0-ActionPanelUiTests-windows-retry.txt`、`artifacts/v0.85.0-share-only.txt`、`artifacts/v0.85.0-app.log`。

# v0.84.0 文本指令、轮盘和手势的键鼠控制与发行包验证（2026-12-23）

- 在文本指令、轮盘或手势中选择“键鼠控制”，粘贴分号格式的录制数据或本地录制 JSON。支持按键、点击、移动、滚轮及延迟，空坐标或 `-99999` 保持鼠标位置。
- Windows x64 Release 完整 CTest **7/7 通过**。8 项核心、11 项设置页、2 项快速操作专项通过，覆盖示例键名、按键配对、鼠标与滚轮、规则包往返及编辑切换。
- 独立 Win32 输入框首次未获得前台焦点，激活测试窗口后 `TextCommandWindowsTest` 通过。未配对的按键不会清除原文，录制中的 Home、End、字面文本和退格已实测。多步骤输入在切换焦点后取消。
- 跨屏鼠标、完整键名、真实输入法和同 DPI 对照仍待验证。窗口变化记录仅保留延迟。
- 解压包共 37 个文件。清除 Qt 环境变量并仅保留系统 PATH，解压后的 `ActionPanel.exe --version` 输出 `ActionPanel 0.84.0`，文件版本、ZIP 与 EXE 的 SHA-256 均吻合。部署时仍有 Qt 翻译路径警告。

| 文件 | SHA-256 |
| --- | --- |
| `ActionPanel-0.84.0-win-x64.zip` | `a3db52285caf106ec01d275288dc620b622fdc24d04427414827baf3510b5dec` |
| `ActionPanel.exe` | `a75831efaeb6cd5a106bf0de7ab45edcfe47f4cc6bdf881adc2c4b939c433ed6` |

# v0.83.0 文本指令快捷键录入、动作搜索和按键文件与发行包验证（2026-12-23）

- 编辑文本指令可直接录入最多四组按键，按名称查找动作，同名项显示 ID，仍可填写动作 ID。模拟按键 B 支持 `FILE:路径`。
- Windows x64 Release 完整 CTest **7/7 通过**，另在 Windows 平台通过 8 项文本指令核心测试、11 项设置页测试，覆盖按键录入、同名动作、搜索、规则包与旧配置。
- `TextCommandWindowsTest` 在独立 Win32 输入框中实测中文路径，按键文件为空或语法错误时保留原文，修正后读取新内容并成功替换。复测了快捷键、退格、动态文本、延时取消及焦点切换。
- 物理键盘、真实输入法候选及原版同 DPI 对照仍待验证。
- 解压包共 37 个文件。清除 Qt 环境变量并仅保留系统 PATH，解压后的 `ActionPanel.exe --version` 输出 `ActionPanel 0.83.0`，文件版本、ZIP 与 EXE 的 SHA-256 均吻合。部署时仍有 Qt 翻译路径警告。

| 文件 | SHA-256 |
| --- | --- |
| `ActionPanel-0.83.0-win-x64.zip` | `c23eba1dc07f0b3f248c5850031f57427b035ea6f49fd386751f4ae82b17a04f` |
| `ActionPanel.exe` | `1cbc087ccd1bdd70adb17d80359db95bffe7b45ba0fa28d6a3420557d238f16b` |

# v0.82.0 文本指令操作类型选择与发行包验证（2026-12-23）

- 双击文本指令，在“操作类型”中选择键入纯文本、粘贴纯文本、粘贴 HTML、多步骤输入、常用功能或打开或运行。旧的替换文本、快捷键、按键 B、动作和组合规则仍可编辑。
- Windows x64 Release 完整 CTest **7/7 通过**。3 个核心、3 个设置页 Windows 专项通过，覆盖六种操作、旧配置、导入导出、编辑切换、取消与搜索。
- `TextCommandWindowsTest` 实测独立 Win32 输入框，文件缺失时保留缩写，日期占位符展开，延时步骤中切换焦点后剩余输入停止。原有的按键 B、快捷键和退格替换也已复测。
- 跨应用 HTML 粘贴、选区捕获、真实输入法、物理键盘和原版同 DPI 对照仍待验证。操作项以本地快速操作引擎支持的范围为准。
- 解压包共 37 项。清除 Qt 环境变量并仅保留系统 PATH，解压后的 `ActionPanel.exe --version` 输出 `ActionPanel 0.82.0`，文件版本、ZIP 与 EXE 的 SHA-256 均吻合。部署时仍有 Qt 翻译路径警告。

| 文件 | SHA-256 |
| --- | --- |
| `ActionPanel-0.82.0-win-x64.zip` | `65c944f94da567edb264b907d7f5c749bf9de01e7ee4963c90b84fd4025777c4` |
| `ActionPanel.exe` | `99380dcc6c9d35dece890c2bc4665243919c484f3d3c6eedc18af0a56c4ef3be` |

# v0.81.0 文本指令键入内容（模拟按键 B）与发行包验证（2026-12-23）

- 在文本指令的“键入内容（按键 B）”中可填写 `^b{ENTER}` 或 `{HOME}+{END}`。支持搜索、编辑、校验和本地规则包往返，不能与其他操作混填。
- Windows x64 Release 构建及完整 CTest **7/7 通过**。另有 3 个 Windows 核心专项与 3 个设置页专项通过。版本查询不会再把 actionpanel 协议改到测试目录。
- 交互测试通过。运行 `cmake --build build --config Release --target TextCommandWindowsTest` 后启动 `build\Release\TextCommandWindowsTest.exe`，若窗口未自动获得焦点，激活测试窗口。实测独立进程的 Win32 EDIT 接收按键 B、Unicode、光标移动、快捷键与退格替换，切换输入框后拒绝过期请求。
- 测试由匹配引擎提供缩写和触发键。物理键盘、真实输入法候选及原版同 DPI 对照仍待验证。
- 解压包共 37 项。清除 Qt 环境变量并仅保留系统 PATH，解压后的 `ActionPanel.exe --version` 输出 `ActionPanel 0.81.0`，文件版本、ZIP 与 EXE 的 SHA-256 均吻合。部署时仍有 Qt 翻译路径警告。

| 文件 | SHA-256 |
| --- | --- |
| `ActionPanel-0.81.0-win-x64.zip` | `e5cf86166fe73a5e6663832d2227f3a57328fb644ac63f952244c60bdd50f646` |
| `ActionPanel.exe` | `ab37e3333eafd8369b55037843d6d717d86cebd72a225752d544bf8b3ce1fcdf` |

# v0.80.0 文本指令快捷键与发行包验证（2026-12-23）

- 文本指令规则可配置向当前焦点发送快捷键，支持 `Ctrl+B`、`F5` 和最多连续四组按键。命中后清除缩写，再发送按键序列。快捷键与替换文本、动作 ID 互斥，失败时尝试释放已按下的按键。
- Release 构建及完整 CTest **7/7 通过**，核心专项 `textCommandShortcutValidatesAndMatchesWithoutAnAction` 与 Windows UI 专项 `settingsTextCommandShortcutValidatesAndPreservesDraft` 通过。
- 解压包包含 37 项。清除 Qt 开发环境变量、仅保留系统 PATH 后，从解压目录运行 `ActionPanel.exe --version` 得到 `ActionPanel 0.80.0`。Qt 翻译路径警告仍有输出。
- 真实外部编辑器、输入法候选框和原版同 DPI 界面对照仍待执行。发送快捷键使用 Windows `SendInput`，已通过自动化规则和 UI 配置测试。

| 文件 | SHA-256 |
| --- | --- |
| `ActionPanel-0.80.0-win-x64.zip` | `30638604f7ffd41a03d6e8dadc38bc39bbbd9e9f1a914d7645216dcafb9d8709` |
| `ActionPanel.exe` | `be988be8594beaa6b7c6d9b170e1a24ad26d8f4c807f847455189a982617f263` |

# v0.79.0 文本指令编辑窗与发行包验证（2026-12-23）

- 文本指令可双击、点击编辑按钮或从右键菜单打开编辑窗。可查看和修改完整参数，支持多行替换文本、无效输入校验和取消。确认修改保留规则 ID 与排序，只更新设置草稿。
- 右键菜单提供编辑、移组、导出和删除。Windows Qt 平台的编辑、分组和规则包三个专项通过。Release 构建和 CTest 7/7 通过，共 54.61 秒。
- ZIP 共 37 项，压缩包和 EXE 哈希与清单一致。在无 Qt 开发环境变量的情况下从解压目录运行 `ActionPanel.exe --version` 得到 `ActionPanel 0.79.0`。Qt 翻译路径警告仍有输出。
- 本轮根据公开文档对齐编辑入口和交互。原版同 DPI 布局、原版分组标签样式和真实输入法候选框仍待实测。

| 文件 | SHA-256 |
| --- | --- |
| `ActionPanel-0.79.0-win-x64.zip` | `6dd39d6355740cd0f70ade486bda69badcb1f39e3206efbf5dd045b3c9647c2d` |
| `ActionPanel.exe` | `36474630d938fc5fbba72b5b26f9316fb2e91d0da208c0b78dbf484b349dded6` |

# v0.78.0 文本指令输入法清除设置与发行包验证（2026-12-23）

- 单条规则可选择输入法开启时退格删除已上屏的缩写，或用 Esc 取消仍处于候选状态的缩写。已有规则和本地规则包缺省字段时继续使用退格。选择 Esc 的规则在输入法关闭时使用退格，在状态不明时取消替换。
- Release 构建及 CTest 7/7 通过，共 55.24 秒。Windows Qt 平台的清除策略、规则包往返和设置保存测试均通过。
- 解压包包含 37 项。ZIP 和 EXE 均通过 SHA-256 校验，从解压目录在 Windows 系统 PATH、无 Qt 开发环境变量的情况下运行 `ActionPanel.exe --version` 得到 `ActionPanel 0.78.0`。Qt 翻译路径警告仍有输出。
- 真实中文输入法候选框与外部应用替换测试未执行。规则策略依赖 Windows 为目标焦点窗口提供输入法状态。

| 文件 | SHA-256 |
| --- | --- |
| `ActionPanel-0.78.0-win-x64.zip` | `5d70107f8392f55c2c13934f6437bfb7394564be03e3ae0f610871a8f18bceb3` |
| `ActionPanel.exe` | `268a10c59c2a6da6f751d39e380d89b9fcf0a1faa769f713b9f2f6e4bb1db51b` |

# v0.77.0 文本指令触发键录入与发行包验证（2026-12-23）

- 全局默认键和单条规则均可从键盘录入无修饰单键。功能键、字母、数字和标点键使用 Windows 虚拟键识别。退格将全局键恢复为 Tab、将单条规则恢复为继承全局键。已有即时触发与显式 Tab、Enter、Space 保持原行为。
- Release 构建及 CTest 7/7 通过，共 54.71 秒。Windows Qt 平台的键匹配、钩子回调和设置录入三个专项均通过，覆盖按下与抬起、自动重复、Alt 组合、注入事件、清除、取消和持久化。
- 解压后的 37 项文件通过清单校验。仅保留 Windows PATH 并清除 Qt 开发环境变量，从解压目录运行 `ActionPanel.exe --version` 得到 `ActionPanel 0.77.0`。Qt 翻译路径警告仍有输出。
- 实际外部编辑器与输入法联动、原版界面布局对照未执行。按键以 Windows 虚拟键为准，标点显示使用其键名。

| 文件 | SHA-256 |
| --- | --- |
| `ActionPanel-0.77.0-win-x64.zip` | `bc6dd760cc31e03e7f6d0a7dff89e4550c54d692ccf1e5b008b0e6c926efd1b4` |
| `ActionPanel.exe` | `4b62a1b866f10e5b628c983e978ea93792defff77121bb2d5e868604313d32af` |

# v0.76.0 文本指令包与发行包验证（2026-12-23）

- 支持导出选中的文本指令为本地配置包，以及预览后逐条选择导入。与已有规则冲突的条目跳过，缺少关联动作的条目以停用状态导入。导入结果保存在设置草稿中，点击保存后生效。
- 已运行 Release 构建和完整 CTest，7/7 通过，共 54.70 秒。核心和界面测试覆盖配置包往返、无效文件拒绝、导入选择、冲突与取消。
- 重新解压 ZIP 核对 37 个条目及 Qt 插件、MSVC 运行库、示例和许可文件。ZIP 中的 README 和 ALIGNMENT 与仓库一致。仅保留 Windows PATH、清除 Qt 开发环境变量后，从解压目录运行 `ActionPanel.exe --version`，返回 `ActionPanel 0.76.0`。打包工具仍提示翻译路径错误。
- 真实编辑器输入、输入法切换及原版界面布局对照未执行。在线分享待实现。

| 文件 | SHA-256 |
| --- | --- |
| `ActionPanel-0.76.0-win-x64.zip` | `f3aee8bb606685655d95e4c3910971a28b5d6ab7001a56aca3bb46b9ac4bb317` |
| `ActionPanel.exe` | `472e30cd5ee6152eaf50de7e710449e8f60b3be01ac77e638549f359e553545a` |

# v0.75.0 文本指令全局设置与发行包验证（2026-12-23）

- 自动化设置页加入文本指令总开关、默认触发键和进程排除列表。扩展热键配置保持独立。新建规则继承默认键，既有即时或显式按键规则保留原行为。
- `CoreTests::textCommandDefaultsExclusionsAndGlobalToggle` 和 `UiTests::settingsTextCommandDefaultsAndExclusionsRoundTrip` 在 Qt Windows 平台通过。覆盖配置往返、关闭、启用、排除进程、未知进程、继承、显式覆盖和即时触发。
- `scripts/build.ps1 -Package` 构建成功，CTest **7/7 通过**，总测试时间 58.03 秒。
- 系统 PATH 环境下部署版报告 `ActionPanel 0.75.0`。ZIP 共 37 项，大小 14,625,114 字节，压缩包内外的 EXE 哈希一致。打包工具仍有翻译路径警告。
- 实际外部编辑器和输入法链路、与原版同 DPI 布局对照均未执行。

| 文件 | SHA-256 |
| --- | --- |
| `ActionPanel-0.75.0-win-x64.zip` | `499c863ed26b8af6988df9a66be59bfc7e106c05f126de6297fe48275748021a` |
| `ActionPanel.exe` | `47c7bb125c94c9f2636c7a1640338b59dd7150e1ce794b9f3e6d89539192a358` |

# v0.74.0 文本指令管理与发行包验证（2026-12-23）

- 文本指令增加说明、分组、搜索、结果计数、批量移组及删除。旧规则缺少说明或分组时按空值读取。
- `CoreTests::textCommandsMatchDelimitersCaptureParametersAndPreserveLegacyRules` 验证新增字段往返和历史配置缺省值。
- `UiTests::settingsTextCommandFiltersAndMovesSelectedGroups` 验证说明搜索、分组与搜索叠加、筛选后保存全部规则、批量移组和只删除选中的可见规则。Qt Windows 平台专项通过。
- `scripts/build.ps1 -Package` 构建成功，CTest **7/7 通过**，总测试时间 56.63 秒。
- 部署目录在系统 PATH 和无 Qt 平台/插件环境变量下返回 `ActionPanel 0.74.0`。ZIP 共 37 项，大小 14,621,704 字节，平台插件和运行库齐全。ZIP 内 EXE 与部署目录文件一致。打包工具仍有翻译路径警告。
- 实际外部编辑器的按键和输入法验证、同 DPI 原版布局对照尚未执行。

| 文件 | SHA-256 |
| --- | --- |
| `ActionPanel-0.74.0-win-x64.zip` | `f0d543197ce40d56ba9cda130e204f73dc7e73ada6bf95c0d21d2993d150ef2a` |
| `ActionPanel.exe` | `720d4deb3a7efe46ad6eec98b0133c06b20217832553d280683cb13196ac682f` |

# v0.73.0 文本指令与发行包验证（2026-12-23）

- 文本指令支持即时、Tab、Enter 和 Space 触发，支持正则捕获、URL 编码参数、进程过滤、区分大小写及替换文本。新建规则默认 Tab，现有配置保留即时触发。
- 设置页增加相关字段及无效正则校验。自动化规则保存成功后才更新运行时配置。钩子丢弃自身注入的事件，文本替换前复核前台窗口和输入焦点。
- `scripts/build.ps1 -Package` 的 Release 构建成功，CTest **7/7 通过**，总测试时间 57.63 秒。
- Qt Windows 平台专项通过 `CoreTests::textCommandsMatchDelimitersCaptureParametersAndPreserveLegacyRules`、`CircleTests::textCommandHookConsumesMatchedKeyAndIgnoresInjectedEvents` 和 `UiTests::settingsTextCommandFieldsAndInvalidPattern`。钩子测试直接调用回调。独立外部编辑器的真实按键链路和输入法未执行。
- 从发布目录在仅保留 Windows 系统 PATH、清除 Qt 平台与插件路径变量的环境运行 `ActionPanel.exe --version`，返回 `ActionPanel 0.73.0`。打包工具仍有翻译文件路径警告，Windows 平台插件和程序版本检查通过。
- `dist/ActionPanel-0.73.0-win-x64.zip` 共 37 项，大小 14,614,791 字节。ZIP 内可执行文件与部署目录文件一致，压缩包和 EXE 均与 `dist/SHA256SUMS.txt` 相符。

| 文件 | SHA-256 |
| --- | --- |
| `ActionPanel-0.73.0-win-x64.zip` | `2121b0a02d35d3ca6aab5cd777d1058416018de7b1db815c3e6de8da54b0dc1b` |
| `ActionPanel.exe` | `16b8aff2ad53d18dad0063c872bf4e753136f2ac69fd22bc1f936fb59fd07e03` |

# v0.72.0 文件变化监听增强与发行包验证（2026-12-23）

本轮完成自动化文件变化触发的健壮性补齐，并更新到 v0.72.0：
- `src/automationtriggers.cpp/.h` 支持缺失的多层父目录后续创建，目标文件首次创建、修改、删除、重建，目录目标及目录子项变化。
- 文件规则只对目标路径做指纹比较，忽略同目录无关文件，并在重命名、删除和重建后恢复监听。
- `tests/core_tests.cpp` 新增真实临时文件系统测试 `automationTriggerEngineWatchesCreatedReplacedAndModifiedFiles` 与 `automationTriggerEngineWatchesDirectoryTargets`。
- `tests/datamodule_tests.cpp` 的置顶测试改为比较 `GetWindowLongPtrW` 实际状态，避免离屏环境的窗口限制造成误报。
- `scripts/build.ps1` 现在生成 `dist\SHA256SUMS.txt`，包含压缩包和可执行文件 SHA-256。

验证结果：
1. `scripts\build.ps1 -Package` 完成 Release 构建，CTest **7/7 全部通过**，总测试时间 58.04 秒。
2. `dist\ActionPanel\ActionPanel.exe --version` 输出 `ActionPanel 0.72.0`。
3. 发行包 `dist\ActionPanel-0.72.0-win-x64.zip` 大小为 14,606,510 字节，SHA-256 为 `b5e8aeb60f1ab64aa708af0e2f39c954beeeba4fe530176ea7df4282ca42a9ad`。
4. `dist\ActionPanel\ActionPanel.exe` SHA-256 为 `e191de8ca544c70289867206ecac4b26a65a1af1a9549fb7c2904f83e6bac94e`，与 `dist\SHA256SUMS.txt` 一致。
5. 压缩包包含可执行文件、Qt6 运行库、平台插件、TLS 插件、示例和许可证文件。
# 0.50.0+ 边界优化、设置管理页、实时运行接入与零警告重打包（2026-12-21）

针对上轮标注的可收敛本地边界完成专项补齐、集成接线与全量复验：
- **工作流模块边界升级**：
  - `TempPath`（`src/utilitymodules.h/.cpp`）：新增 `autoClean` 退出自动清理开关与线程安全追踪表（`registerAutoCleanTempPath` / `cleanupAutoTempPaths`），并在 `Controller::shutdown()` 自动清理退出前创建的临时文件与目录。
  - `FileOperation`（`src/systemmodules.cpp`、`src/workflowwindow.cpp`）：新增 `"watch"` 目录变更监视操作与 `watchTimeoutMs` 参数，采用 Win32 `FindFirstChangeNotificationW` + 50ms 可取消轮询。
  - `ScreenFind`（`src/visionmodules.cpp`、`src/workflowwindow.cpp`）：新增多尺度模板找图（`scaleMin`/`scaleMax`/`scaleStep`，支持 `0.5–2.0` 缩放范围），输出命中 `scale`、`width`、`height`、`score` 并做非极大值抑制。
  - `WebSocketClient`（`src/networkmodules.cpp`）：新增 `maxRetries`（`0–5`）与 `retryDelayMs`（`10–30000`）连接失败自动重试与取消检查。
- **SettingsWindow 交互式管理页**（`src/settingswindow.h/.cpp`）：在保持原有 0–7 页索引完全兼容的基础上，新增 3 个可视化配置页：
  - 页 8（常规 · `自动化触发`）：文本指令、扩展热键、自动触发规则表格与增删/保存（持久化至 `automation-triggers.json`）。
  - 页 9（常规 · `悬浮窗管理`）：动作按钮/文本便签/触发浮标表格、进程绑定、坐标/尺寸/透明度/置顶配置与保存（持久化至 `floating-widgets.json`）。
  - 页 10（维护 · `备份与维护`）：开机自启动开关、动作包导入/导出、备份列表（创建/恢复）、动作回收站列表（恢复/清空）。
- **Controller 实时运行接线**（`src/controller.h/.cpp`）：
  - 接入 `AutomationTriggerEngine` 实况触发（启动触发、前台进程切换 `WindowActivated`、剪贴板变更 `ClipboardChanged`、1s 定时/周期调度）。
  - 接入实时 `FloatingWindow` 窗口池（按当前进程自动显隐、拖动位置自动回写、点击执行动作、退出自动销毁）。
  - 接入 `Controller::updateDocument()` 动作删除自动归档回收站并即时刷新设置页列表，同时支持测试隔离的 `startupRegSubKey_`。

验证与最新发行包结果：
1. `.\scripts\build.ps1 -Package` 全工程 MSVC `/W4 /permissive-` Release **零编译告警**，CTest **7/7 全绿**（耗时 56.20s）。
2. Windows 11 原生平台运行新增边界专项：`ActionPanelDataModuleTests` 6 passed / 0 failed（`artifacts/boundary-modules-windows-final.txt`，覆盖 `TempPath::autoClean`、`FileOperation::watch`、`ScreenFind` 多尺度匹配、`WebSocketClient` 断连重试恢复）；`ActionPanelUiTests` 3 passed / 0 failed（`artifacts/boundary-ui-windows-final.txt`，端到端覆盖 Settings 页 8/9/10、实时悬浮窗创建、隔离注册表开机启动、备份创建、删除自动入回收站与恢复、动作包导入导出）。
3. **清环境发行包实机冒烟验证**（移除 Qt 开发环境变量，`PATH` 仅保留 Windows 系统目录，证据 `artifacts/package-final.json`）：
   - `dist\ActionPanel\ActionPanel.exe --version` 输出 `ActionPanel 0.50.0`（退出码 0）。
   - `dist\ActionPanel\ActionPanel.exe --config <temp> --run-action smoke-cn -c` 返回 `{"accepted":true,"actionId":"smoke-cn","completed":true,"error":"","result":"壹佰贰拾叁元肆角伍分","success":true,"timedOut":false}`（退出码 0）。
   - `build\Release\ActionPanel.exe`、`dist\ActionPanel\ActionPanel.exe` 与 `dist\ActionPanel-0.50.0-win-x64.zip` 内 EXE 逐字节一致（SHA256 `F9DD0ABBAE364F15AB702166CB96A636DE61390343F4ACFE8D24D4C17A6E38CE`）。
   - 最终发行压缩包 `dist\ActionPanel-0.50.0-win-x64.zip` 共 `13,904,849` 字节 / 37 个文件（SHA256 `11015C55EC7647C793185BFF1F832E2E486B293B4866704E0E96B1C8D2EF658E`），EXE 与 `ALIGNMENT.md` 均与源码/部署目录逐字节一致。

剩余未覆盖项（纯外部或云端边界）：本地 Quicker 1.45.5.0 同 DPI 逐像素交互对照、公网 HTTPS/STARTTLS 真实邮局与代理实测、云端同步/在线动作库服务端、全局低级键盘钩子实时文本指令接管。

# 0.50.0+ 拼音搜索、悬浮窗、自动化触发、维护管理与零警告发行打包（2026-12-21）

完成 `PLAN.md` 第 9.6–9.7 节核心能力并完成最终优化与可部署发行包验收：
- **拼音首字母与相关性排序搜索**（`src/pinyinsearch.h/.cpp` 接入 `src/palettewindow.cpp`）：支持 GB2312/CP936 中文拼音首字母提取（含常用二级字）、按精确标题 > 前缀 > 标题包含 > 拼音首字母 > 说明 > 步骤目标（URL/路径）排序。
- **悬浮窗组件**（`src/floatingwindow.h/.cpp`）：支持动作按钮（`ActionButton`）、文本便签（`TextNote`）、触发浮标（`TriggerOrb`）无边框半透明置顶窗、拖动定位、点击触发动作、进程绑定过滤、右键置顶/关闭菜单及 JSON 往返。
- **自动化触发引擎**（`src/automationtriggers.h/.cpp`）：支持文本指令（缩写缓冲、退格/回车重置、进程过滤）、扩展热键（双击键、长按键、顺序组合键）、自动触发（启动/周期/每日定时/窗口激活/剪贴板变化/文件修改）及 1 秒调度器与 JSON 往返。
- **备份、回收站、动作包与开机启动**（`src/maintenance.h/.cpp`）：实现校验备份/滚动保留/原子恢复（含 `.pre-restore.bak` 安全副本）、动作回收站（`trash_*.json` + ID 冲突重分配恢复 + 清空）、`.apkg.json` 防篡改 SHA256 导入导出（`Rename`/`Overwrite`/`Skip` 策略）及 Win32 `HKCU\...\Run` 开机启动管理。
- **编译优化**：清除 `src/gesturemodel.cpp`（C4457）与 `src/settingswindow.cpp`（C4456）存量告警，全工程 MSVC `/W4 /permissive-` Release 零警告编译。

验证与发行包结果：
1. `.\scripts\build.ps1 -Package` 全量编译零警告，CTest **7/7 全绿**（`core`、`circle`、`gesture`、`actionClipboard`、`dataModules`、`workflow`、`ui`，耗时 51.85s）。
2. Windows 11 原生平台运行新增平台与 UI 专项：`ActionPanelTests` 5 passed / 0 failed（`artifacts/platform-features-windows-final.txt`），`ActionPanelUiTests` 4 passed / 0 failed（`artifacts/platform-features-ui-windows-final.txt`）。
3. **清环境发行包实机冒烟验证**（移除 Qt 开发环境变量，`PATH` 仅保留 Windows 系统目录，证据 `artifacts/package-final.json`）：
   - `dist\ActionPanel\ActionPanel.exe --version` 输出 `ActionPanel 0.50.0`（退出码 0）。
   - 外部执行 `dist\ActionPanel\ActionPanel.exe --config <temp> --run-action smoke-action-1 --wait 8`（串联运行 `numberConvert` 中文大写金额转换并返回），返回 `{"accepted":true,"completed":true,"success":true,"result":"壹佰贰拾叁元肆角伍分"}`（退出码 0），测试后台进程 PID `67884` 已核对清理。
   - `build\Release\ActionPanel.exe`、`dist\ActionPanel\ActionPanel.exe` 与 `dist\ActionPanel-0.50.0-win-x64.zip` 内 EXE 逐字节一致（SHA256 `b2c63a4cdd32e9420a985ac2a79715710544c3138eb57ea7df244750379947cd`）。
   - 最终发行压缩包 `dist\ActionPanel-0.50.0-win-x64.zip` 共 `13,821,967` 字节（SHA256 `611c38fedfe826ef8daae10f827f89aecf2809a15f12e18ec5ce71017faa6f1f`），完整包含 Qt6 DLL、TLS 插件（`tls/qschannelbackend.dll`）、MSVC CRT 运行库、文档及许可证，所有附带文档与源码逐字节一致。

未覆盖项（已如实标注于 `ALIGNMENT.md` 与 `PLAN.md`）：本地 Quicker 1.45.5.0 同 DPI 逐像素交互对照、公网 HTTPS/STARTTLS 真实邮局与代理实测、云端同步/在线动作库服务端、部分辅助触发与维护功能的图形化设置向导页。

# 0.50.0+ 多语言脚本/C#、浏览器 CDP 与 Office/COM 宿主模块批次（2026-12-20）

完成 `PLAN.md` 第 9.5 节 3 类宿主集成工作流模块：`ScriptExecute`（支持 PowerShell、Python、Node.js、WSH JScript/VBScript、CMD 及基于 `csc.exe` SHA256 编译缓存的 C# 脚本，支持工作流变量 JSON 双向注入/回写、程序集引用、工作目录、编码、超时强杀与取消）、`BrowserControl`（基于 Chrome/Edge DevTools Protocol HTTP + RFC 6455 WebSocket 实现标签页列表/新建/激活/关闭、页面跳转、JS 执行与取值、Cookie 读取及 PNG 截图）及 `OfficeAutomation`（支持 RFC 4180 CSV/TSV 读写与 `A1` 单元格定位，以及通用 Win32 COM `IDispatch` 宿主属性/方法调用）。总步骤类型增至 72 类。

首轮测试暴露 `ScriptExecute` 将单变量名 `inputVars`/`outputVars` 误走变量求值以及 PowerShell 5.1 默认写入 UTF-8 BOM 导致回写 JSON 解析跳过；改为读取原始变量名列表并去 BOM 后修复。最终 `scripts/build.ps1` 编译零新增警告，CTest **7/7 全绿**。Windows 11 原生平台运行宿主专项 5 passed / 0 failed（`artifacts/host-modules-windows-final.txt`，真实执行 PowerShell、Python、Node.js、C# 首次编译+缓存命中、本地 CDP 模拟与真实 Win32 COM `Scripting.FileSystemObject`）及参数窗专项 3 passed / 0 failed（`artifacts/host-modules-ui-windows-final.txt`）。未覆盖项：NuGet 自动依赖下载与特定宿主（Excel/AutoCAD/Rhino）专用高级向导。

# 0.50.0+ 视觉与识别模块批次（二维码/WinRT OCR/找色找图找字）（2026-12-20）

完成 `PLAN.md` 第 9.4 节视觉识别部分 3 类工作流模块：`QrCode`（无第三方依赖独立实现 ISO/IEC 18004 V1–V10 二维码编码与定位解码，含 GF(256) Berlekamp-Massey + Forney Reed-Solomon 纠错、自定义前景/背景/静区/保存/剪贴板）、`OcrRecognize`（调用 Windows 原生 WinRT `Windows.Media.Ocr.OcrEngine`，支持自动/指定语言、图片变量/文件/剪贴板/全屏/区域、输出全文及带坐标的行/词列表）及 `ScreenFind`（支持单色容差查找、多点偏移特征找色、粗到细模板匹配+非极大值抑制找图、基于 WinRT OCR 的屏幕找字，并支持虚拟多显示器坐标偏移与取消）。总步骤类型增至 69 类。

首轮测试验证 QR 编解码及 16×16 遮挡损毁纠错一次通过，同时暴露 `QT_QPA_PLATFORM=offscreen` 下 `QPainter::drawText` 因离屏字体目录缺失未绘制字形；将 OCR 测试样本绘制改为 Win32 GDI `DrawTextW` 并修复 `visionmodules.cpp` 一处 C4457 变量遮蔽告警后，最终 `scripts/build.ps1` 编译零新增警告，CTest **7/7 全绿**。Windows 11 原生平台运行视觉专项 5 passed / 0 failed（`artifacts/vision-modules-windows-final.txt`）及参数窗专项 3 passed / 0 failed（`artifacts/vision-modules-ui-windows-final.txt`）。未覆盖项：V11–V40 大容量二维码、强透视畸变二维码与多尺度缩放模板找图。

# 0.50.0+ 网络与服务模块批次（HTTP/文件传输/WebSocket/SMTP）（2026-12-20）

完成 `PLAN.md` 第 9.4 节网络部分全部 4 类工作流模块：`HttpRequest`（多 HTTP 方法、查询参数、请求头、Cookie、JSON/表单/文本正文、自动编码回退、代理、SSL 忽略选项、自动重定向、超时、5xx 自动重试、取消与状态码/JSON/响应头/Cookie 输出）、`FileTransfer`（下载、`.part` 临时文件与 `Range` 206 断点续传、`overwrite/skip/fail/resume` 策略、SHA256 校验与不匹配清理、原始流与 Multipart 表单上传）、`WebSocketClient`（基于 `QSslSocket` 的 RFC 6455 握手、`Sec-WebSocket-Accept` 校验、客户端掩码帧、自动 Pong、分片重组、优雅关闭与自定义握手头）及 `SendEmail`（基于 `QSslSocket` 的 SMTP、`STARTTLS`/`SSL`/明文、`AUTH PLAIN/LOGIN`、RFC 2047 UTF-8 主题与 MIME Base64 多附件）。均已接入 `StepType`（总计 66 类步骤）、`网络与服务` 模块分类、`WorkflowWindow` 动态条件参数弹窗及本地 `QTcpServer` 零外网依赖回环测试。

首轮测试暴露 `HttpRequest` JSON 字面量正文（如 `{"k":"v"}`）被 `ExecutionContext::resolve` 按 `{var}` 变量语法解析报错；在 `networkmodules.cpp` 的 `NetOp::value` 中对合法 JSON 对象字面量做直通保留后修复。最终 `scripts/build.ps1` 编译零新增警告，CTest **7/7 全绿**。Windows 11 原生平台运行新增网络专项 6 passed / 0 failed（`artifacts/network-modules-windows-final.txt`）及参数窗专项 3 passed / 0 failed（`artifacts/network-modules-ui-windows-final.txt`）。未覆盖项：真实公网 HTTPS/STARTTLS 证书与代理实测、WebSocket 长连接事件/自动重连及文件传输实时进度反馈。

# 0.50.0+ 文件目录、窗口操作、系统信息与剪贴板等待模块批次（2026-12-20）

完成 `PLAN.md` 第 9.3 节 4 类系统与文件工作流模块：`FileOperation`（创建/复制/移动/重命名/删除/回收站/枚举筛选排序/文件属性/Windows `.lnk` 快捷方式解析）、`WindowOperation`（句柄/前台/条件查找、激活/最小化/最大化/还原/显示隐藏/关闭/移动缩放/置顶切换/透明度/标题/`SendMessageTimeoutW`/`PostMessageW`/子窗口枚举）、`SystemInfo`（OS/CPU/内存概览、显示器与分辨率、电源电池、网络接口 IP、环境变量、注册表读写删、Core Audio 主音量读写与静音）、`ClipboardWait`（剪贴板内容类型检测、HTML/自定义格式读取、基于 `GetClipboardSequenceNumber` 的等待变化与取消）。同时在 `CheckPathExists` 中接入了真实 `.lnk` 目标与参数解析。

`scripts/build.ps1` 一次性编译零新增警告，CTest **7/7 全绿**。Windows 11 原生平台运行新增核心专项 6 passed / 0 failed（`artifacts/system-modules-windows-final.txt`，包含真实 Win32 窗口消息与几何操作、真实 COM `.lnk` 创建与解析、真实 `HKCU` 注册表读写删及 Win32 剪贴板序列号变化触发）及参数窗专项 3 passed / 0 failed（`artifacts/system-modules-ui-windows-final.txt`）。未覆盖项：目录变更监视、高级控件自动化与剪贴板内容类型菜单。

# 0.50.0+ 基础工具与路径/数值/颜色模块批次（2026-12-20）

完成 `PLAN.md` 第 0 节功能对照矩阵（`reference/feature-matrix.md`）与第 9.2 节全部 9 个工作流工具模块：`TempPath`（临时文件路径/目录）、`PathInfo`（路径信息提取）、`BuildPath`（路径生成与组合）、`SystemPath`（获取系统路径）、`GenerateGuid`（生成 GUID）、`RandomValue`（随机数/随机值）、`NumberCompare`（数字比较与范围判断）、`NumberConvert`（数字转换与格式化，含进制转换与人民币中文大写）、`ColorOperation`（颜色解析、格式转换、混合、明暗、反色、灰度与透明度）。均已接入 `StepType`、序列化、变量改名、`ActionRunner` 及 `WorkflowWindow` 动态条件参数弹窗。

首轮完整编译零警告，CTest 6/7 通过，仅 `DataModuleTests::colorOperationModuleParsesConvertsMixesAdjustsAndValidates` 暴露 `hsl(120, 100%, 50%)` 因整数 0–255 量化（`qRound(127.5)=128`）产生 `#01FF01` 而非 `#00FF00`；改为 `QColor::fromHslF`/`fromHsvF` 与 `getHslF` 浮点计算后修复。最终 `scripts/build.ps1` 构建与 CTest **7/7 全绿**（`core`、`circle`、`gesture`、`actionClipboard`、`dataModules`、`workflow`、`ui`）；Windows 11 原生平台运行新增核心专项 9 passed / 0 failed（`artifacts/utility-modules-windows-final.txt`）及参数窗专项 3 passed / 0 failed（`artifacts/utility-modules-ui-windows-final.txt`）。未覆盖项：临时路径自动清理与原版参数窗像素级核验。

# 快速操作参数与显示器亮度（进行中）

本轮先接通 `QuickAction` 从执行器到控制器的完整信号传递，增加指定场景/进程别名的面板呼出和首动作页选择、预置搜索词，以及按鼠标位置窗口上下文与场景参数呼出点击式轮盘。参数编辑器随操作类型显示“场景标识”或“预置搜索词”及本地参考提示。显示器亮度实现读取 `root\\WMI` 的 `WmiMonitorBrightness` 与 `WmiMonitorBrightnessMethods`，按本地 IL 的 ±0.05 调节并优先选择相邻 `Level` 档位，设备不提供档位时按百分点调整；缺少受控显示器的当前运行表现尚未实测。

新增回归覆盖完整参数信号、场景/轮盘/搜索路由、点击选择和亮度档位边界。Release 构建通过。该节完整测试记录仍待全量 CTest 复验。

# 0.50.0 轮盘菜单（2026-12-19）

最终 Release 构建、部署及打包通过，CTest 6/6，完整 UI 92 passed / 0 failed。Windows 原生轮盘核心21/0，设置保存/外部合并/双向场景入口/Controller专项6/0，计数均包含初始化和清理。证据为 `artifacts/build-0.50.0-package.txt`、`circle-core-windows-final.txt`、`circle-ui-windows-final.txt` 和 `build/ui-test-results.txt`。轮盘运行及管理截图为 `circle-runtime-windows.png`、`circle-manager-windows.png`，测试实际保存配置为 `circle-persisted-windows.json`。

覆盖场景覆盖/回退、内圈8及外圈8/16与全局扩展8、直接动作引用和参数、键盘/鼠标/滚轮规则、Any实际键名、精确规则优先、重复执行、菜单/连续调试、取消/超时/屏幕边缘、位置交换及Ctrl复制引用、面板/管理拖入、设置保存失败回滚与草稿合并。hook回调测试覆盖实际按钮身份、抬起消费配对、暂停/配置变化失效排队事件、快速连续手势，以及窗口已显示且抬起已入队时的取消。修正用手势序号归属排队事件，旧回调只结束所属手势。最终修复记录为 `build-circle-queued-final.txt`。

清除 Qt 开发变量，PATH 仅 Windows，以原生测试保存的配置从发行 EXE 的外部动作入口执行轮盘位置0引用。首次和重启后分别返回 `wheel parameter` 与 `second call / 中文参数`，四次均 accepted/completed/success，配置 SHA256 始终为 `a6652f4d6f0ce680cc2a8a1595bc8e84cf084f49975d31ebb220f013c277fad0`。见 `artifacts/verify-circle.py`、`circle-release-first.txt`、`circle-release-restarted.txt` 和 `circle-execution-release/results.json`。首轮 PID68764 与重启 PID51816 均按 EXE 路径和配置命令行核对后停止。该执行记录验证已保存的引用、参数和发行依赖，真实物理输入触发尚未执行。

另以独立配置启动发行设置窗口 PID68716，通过真实界面打开轮盘管理，切换全局，点击内圈位置0，确认直接动作为“日报模板”、参数为 `wheel parameter`。Esc取消后，从轮盘管理打开场景与动作管理，显示全局场景及返回轮盘管理入口。观察记录为 `artifacts/circle-desktop-manager-ui.txt`、`circle-desktop-position-ui.txt`、`circle-desktop-profiles-ui.txt`。添加规则按钮的索引调用返回 `element 30 is not available in cached app state for ActionPanel.exe`，未完成真实桌面规则编辑。首次移动窗口终点越界，重新观察后在界内拖动成功。原版Quicker钉住面板仍可在截图中看到，窗口枚举未返回其可选对象。完成后核对 EXE 路径及配置停止 PID68716，记录 `circle-desktop-stopped.json`。桌面配置与测试保存配置的 SHA256 相同。

EXE版本资源和清环境 `--version` 均为0.50.0。ZIP为13,647,822字节，SHA256 `35057e840d891a9a0866242b11a2579e8cd14b2cfac1801ba1a49d92ccd2aecf`，见 `artifacts/package-0.50.0.json`。ZIP EXE与构建/部署EXE逐字节一致，README/ALIGNMENT/THIRD_PARTY及两份Font Awesome许可与源码一致。windeployqt中文路径翻译警告保留，清环境运行通过。

本项目当前阈值、尺寸、键名和容量选择见 `reference/circle-implementation.md`。真实物理鼠标/键盘端到端、多DPI、原版轮盘像素/几何/阈值、完整快速操作及高级触发仍未完成。完整功能与界面1∶1目标继续进行。

# 0.49.0 动作系统剪贴板（2026-12-18）

首轮Release构建及完整CTest5/5通过，完整UI88 passed / 0 failed。Windows原生剪贴板核心9/0，四个新增UI用例加初始化和清理6/0。证据为 `artifacts/build-0.49.0-tests-second.txt`、`ctest-0.49.0-first.txt`、`action-clipboard-core-windows-first.txt`、`action-clipboard-ui-windows-first.txt`。构建初期Qt的slots宏与局部变量冲突，改名positions后通过；热键测试夹具按实际HotkeyBinding字段顺序修正。

覆盖完整动作快照、主/附加热键、MIME及文本往返、同会话剪切保留ID及成功后转复制、跨配置/会话独立副本、过期来源/同位置/无效目标、剪贴板覆盖、畸形格式/容量失败事务和未完成草稿。UI覆盖面板/管理菜单与Ctrl+C/X/V双向互通、搜索复制、文本框快捷键、忙碌保护、菜单打开后的剪贴板变化，以及Controller同步、ActionStore保存/重载和状态隔离。生成配置为 `artifacts/action-clipboard-persisted-windows.json` 和 `action-clipboard-persisted-offscreen.json`。

最终 `scripts/build.ps1 -Package` 构建/部署/打包及CTest5/5通过，完整UI88/0，见 `artifacts/build-0.49.0-package.txt`。清除Qt开发环境变量、PATH仅Windows，以Windows剪贴板UI用例实际生成并保存的配置运行发行程序。源动作1、副本1、副本2、源动作2，2.3秒后各自状态保存2；重启后两者分别恢复并累加到3，配置SHA256始终为 `5b8296cb1fd10996970e64483e6aa63c884cffd238d03d6de083fea24c44bc3d`。首轮PID56536和重启PID47512均核对EXE路径及配置命令行后停止。首次核对因Qt将命令行路径标准化为斜杠而未通过，统一分隔符后继续。见 `artifacts/verify-action-clipboard.py`、`action-clipboard-release-first.txt`、`action-clipboard-release-restarted.txt`、`action-clipboard-execution-release/results.json` 及两份execution-process记录。

发行EXE文件版本和清环境--version均为0.49.0；ZIP为13,583,008字节，SHA256 `1cf0fd17c3ab6473ec945f67ce98d6d9f129679397bf5fbd0d84224552b25c01`，见 `artifacts/package-0.49.0.json`。ZIP EXE与构建/部署逐字节一致，README/ALIGNMENT/THIRD_PARTY和两份Font Awesome许可与源文件一致。windeployqt的中文路径翻译警告保留，清环境运行通过。

行为与当前实现选择见 `reference/action-clipboard.md`。原版复制名称、热键/状态、占用目标、跨会话边界及真实桌面跨进程剪贴板互通尚未执行。本轮重新枚举当前窗口仍未返回Quicker。整体功能和界面1∶1仍未完成。

# 0.48.0：Ctrl动作复制和跨窗口拖动（2026-12-18）

Release构建、部署和打包通过，最终CTest4/4、完整UI84 passed / 0 failed（`artifacts/build-0.48.0-final-package.txt`、`build/ui-test-results.txt`）。Windows原生拖动/控制器/管理/悬停专项10/0，导出真实投放后配置专项3/0，见 `slot-drag-ui-windows-final.txt`、`slot-drag-artifact-windows-final.txt`。新增5个UI用例并保留原交换回归，验证Ctrl独立副本、热键清除、源/目标定义保留、状态隔离、空目标、Ctrl中途切换、忙碌/畸形/过期/原地/动作上限拒绝、跨区域/双窗口双向投放、链接页与配置保存。UI超时上限由30增至60秒，保留原有完整回归。来源与未核验边界见 `reference/action-slot-drag.md`。

首次Windows拖动专项5/2，因重建控件尚未显示和未钉住面板失焦隐藏；等待控件显示并钉住后7/0，记录 `slot-drag-ui-windows-first.txt`、`slot-drag-ui-windows-second.txt`。首次完整offscreen83/1，Controller测试定位管理下拉框时发现其缺少pageId，已补属性；另修正Controller打开管理窗口无条件隐藏已钉住面板的行为，并断言两窗口共存。修正后完整84/0，见 `slot-drag-ui-offscreen-first.txt`、`build-0.48.0-package.txt`、`build-0.48.0-package-fixed.txt`。Windows完整回归83/1，唯一失败为旧悬停用例tile->underMouse()；其余含全部新增拖动通过，专项重跑悬停和拖动10/0。保留 `slot-drag-ui-windows-full-first.txt`，不宣称Windows完整回归全绿。

用Windows真实Ctrl投放用例生成并经ActionStore保存/重载的配置启动发行EXE，清除Qt开发变量、PATH仅Windows。源动作1、副本1、副本2、源动作2，各自计数隔离，2.3秒后两份状态均保存2；PID65700按路径/配置核对后停止。重启PID51880，两者分别恢复并累加到3，配置SHA256始终 `cf897713e729c612b838872490c4211d60614a195fa6a02fc7fa91a4e32c1090`。首轮执行通过但包校验发现构建EXE较部署目录新（最后重建造成），重新运行完整构建/测试/部署/压缩后重启验证及包一致性通过。证据 `artifacts/verify-slot-drag.py`、`slot-drag-release-first.txt`、`slot-drag-release-restarted.txt`、`slot-drag-execution-release/results.json`、`slot-drag-execution-process-first.json`、`slot-drag-execution-process-restarted.json`。两实例完成后均按路径和命令行核对停止。

EXE版本及清环境--version为0.48.0，ZIP13,574,547字节，SHA256 `015d259c4e17fa2413fd8a036ae4cd2a999f018c2c07bda7801d2a2dd349c0b7`。ZIP EXE与构建/部署目录逐字节相同，README/ALIGNMENT/THIRD_PARTY及两份Font Awesome许可与源码相同，见 `artifacts/package-0.48.0.json`。windeployqt中文路径翻译警告保留，独立运行通过。

computer-use重新枚举未见Quicker，显式启动后返回“登录Quicker”窗口，未操作认证。发行面板启动PID65504也未被工具枚举；显式launch_app再次报 `launched app did not expose a targetable window: process:C:\Users\王锦楠\Documents\ActionPanel\dist\ActionPanel\ActionPanel.exe`。因此真实桌面拖动及原版复制边界未执行，使用投放事件/原生测试及真实发行执行补证。辅助PID65504和显式启动产生的默认配置PID60792已核对路径/命令行后停止，见 `slot-drag-desktop-process.json`、`slot-drag-default-process.json`。原版界面尺寸/设置/管理布局、复制占用目标策略和跨进程/拖动翻页仍未齐，全量1:1继续进行。

# 0.47.0：两秒状态缓存（2026-12-18）

Release 构建、部署和打包通过，CTest 4/4，完整 UI 79 passed / 0 failed。Windows 原生完整核心52/0、工作流63/0、UI退出/动作数据专项4/0（含初始化/清理）。新增3个缓存核心、2个运行器和1个退出UI用例；原输出状态测试在断言磁盘前显式刷新，缓存可见性与真实两秒延迟由新增用例验证。证据 `artifacts/build-0.47.0-first.txt`、`build-0.47.0-tests.txt`、`ctest-0.47.0-first.txt`、`build-0.47.0-package.txt`、`state-cache-core-windows-final.txt`、`state-cache-workflow-windows-final.txt`、`state-cache-ui-windows-final.txt`、`build/ui-test-results.txt`。首轮Windows全核心48/4，因同时启动的发行验证实例注册Ctrl+Alt+Shift+F23而失败；缓存新用例均通过。核对发行实例PID52436路径与配置并停止后串行重跑通过，未改变热键语义，首轮记录 `state-cache-core-windows-first.txt`。首次构建C4189未使用变量已移除，最终构建无该警告。

依据官方状态页 `artifacts/statestorage.txt:226`、`:269`–`:271`，运行器持有共享缓存，读写和变量输出立即更新内存，所有状态最后一次写入满两秒才刷新。刷新锁内读取最新磁盘，仅合并修改键和删除标记，原子替换；损坏/锁定失败保留待写值并每两秒重试。正常退出先取消动作并刷新，失败不退出；Shift打开先刷新该动作；清除事务反馈实际移除状态后失效缓存，避免复活。单文件8MiB、缓存128文件/64MiB序列化数据，逐出干净旧项，待写满时拒绝新增。完整语义和原版未核验边界见 `reference/state-cache.md`。

清除Qt开发变量、PATH仅Windows的发行包验证：冷启动写10、热读10和B读全局值时文件尚不存在；新写20后1.1秒仍无文件，2.3秒后状态/手动键20及B独立0保存。连续3次每秒写入后，3.3秒磁盘仍20；停止更新两秒后、动作仍忙时已保存23。标错前输出41先留缓存，2.3秒后落盘。重启读取A=41/B=0和共享global。首次PID52436按路径与配置核对停止；重启PID5424由回执和配置锁记录，最终进程清单已无该实例，未另发停止命令。配置SHA256始终 `f75470d9a381e4ef5cb64c02a3b74e24356c971d5c07a96efed95f86dca60d26`。证据 `artifacts/verify-state-cache.py`、`state-cache-release-first.txt`、`state-cache-release-restarted.txt`、`state-cache-release/results.json`、`state-cache-release-process-first.json`。

EXE FileVersion/ProductVersion和清环境--version为0.47.0。修正README下载路径后重新压缩并复核，ZIP13,569,623字节，SHA256 `282c15455039432b54fadb3ab4eb3d1cce27cd7a61c2272f5b3a790ca4ee2d00`；包内EXE与构建/部署目录相同，README/ALIGNMENT/THIRD_PARTY及Font Awesome两份许可与源码相同，见 `artifacts/package-0.47.0.json`。windeployqt中文路径翻译警告仍存在，独立运行验证通过。本轮缓存计时原版实际行为、表单/子程序独立状态、附加菜单和完整1:1仍未完成，总目标保持进行。

# 0.46.0：模块输出时更新状态变量（2026-12-18）

Release 构建、部署和打包成功，CTest 4/4、完整 UI 78 passed / 0 failed。Windows 原生环境完整工作流 61/0、变量状态编辑及动作数据管理 UI 专项 4/0（含初始化/清理）。新增四个工作流用例，专项首次8/0。证据 `artifacts/build-0.46.0-first.txt`、`build-0.46.0-second.txt`、`ctest-0.46.0-first.txt`、`build-0.46.0-final.txt`、`variable-output-workflow-windows-first.txt`、`variable-outputs-workflow-windows-final.txt`、`variable-outputs-ui-windows-final.txt`、`build/ui-test-results.txt`。

采用官方状态页的具体行为：`artifacts/statestorage.txt:286`–`:289` 描述模块输出/表单更新和结束保存；变量页仅描述正常结束。ExecutionContext 记录成功赋值名，初始化/状态恢复/参数完成后清空；完整动作主程序的模块输出只保存本次实际赋值且勾选 state 的变量，同值赋值也保存。覆盖数据模块、列表/词典修改、日期、循环当前项/计数和子程序返回映射；副本转换/存储全部成功才提交上下文。失败或取消保留此前成功输出，局部运行仍不自动保存。子程序局部值、未输出参数覆盖、转换失败的部分映射均不写入主状态。运行中损坏文件的保存失败保持变量和破损文件。旧回归中“成功赋值后再失败仍保持上次运行值”的预期已按来源改为保留本次成功输出；未改变失败赋值本身不提交的语义。

清除 Qt 开发变量、PATH 仅 Windows，发行目录首次9场景通过：赋值/状态模块/子程序返回/循环输出后故意标错，磁盘分别保存10/21/25/27；列表修改的后续输出类型失败时文件仍只有 n=27；3.5秒等待配1秒外部超时，completed=false 时 n=30 已落盘，运行中重复调用拒绝；完成后恢复30，B独立为0。核对路径和配置后关闭 PID55104，重启 PID57228，再4场景读取30、子程序新输出41后故意错误仍保存41、再读41、B仍0。配置 SHA256 始终 `dafc39c4b59f5fa9a66ae2890a1217610ab3af21538e4bdcd744531f2160a2cb`。首轮脚本漏写子程序变量必填 description，配置以退出码2拒绝，未启动后台实例；补全字段并归档失败目录后重跑成功。证据 `artifacts/verify-variable-outputs.py`、`variable-outputs-release-first.txt`、`variable-outputs-release-first-fixed.txt`、`variable-outputs-release-restarted.txt`、`variable-outputs-release/results.json`；失败配置保留于 `variable-outputs-release-initial-failed`。完成后核对路径/配置关闭 PID57228。

EXE FileVersion/ProductVersion 和清环境 --version 均为0.46.0。ZIP 13,559,612字节，SHA256 `cebb5f4088975961c4933ba22cae150f2f0dd845339d3d1996e236563fe2a23e`。ZIP中的 EXE 与构建/部署目录逐字节一致，README/ALIGNMENT/THIRD_PARTY及 Font Awesome 两份许可另与源码比较，见 `artifacts/package-0.46.0.json`。windeployqt 中文路径翻译警告仍存在，独立运行通过。本轮未执行真实桌面交互和原版同版本输出边界核验。两秒缓存、表单模块、子程序独立状态、附加菜单和完整1:1继续未完成；同步落盘和外部副作用不回滚的界限见 `reference/variable-state-outputs.md`。总目标保持进行中。

# 0.45.0：动作数据管理（2026-12-18）

Release 构建、部署及打包通过，CTest 4/4，完整 UI 78 passed / 0 failed。Windows 原生平台再运行核心专项 4/0、完整 UI 78/0（含初始化/清理）。覆盖动作/全局隔离、整个动作状态及徽标清除、未知修饰字段保留、缺失无操作、同文件锁、Windows 无删除共享句柄、损坏修饰不覆盖和损坏状态可清除；全局区/上下文区/搜索共用菜单、点击时 Shift、默认“否”、取消、确认、确认期间外部启动动作后拒绝清除、即时徽标刷新、下次运行默认值及配置不变。证据：`artifacts/build-0.45.0-final-verified.txt`、`action-data-core-windows-final.txt`、`action-data-ui-windows-final.txt`、`build/ui-test-results.txt`。

保留首轮失败：测试最初统计到待删除按钮；菜单触发时 QWidget 键盘事件及 SetKeyboardState 未更新 Qt 全局修饰状态，曾进入删除确认，修正为 QWindow QtTest 输入并读取实际触发时 Shift，测试加入 2 秒弹窗守卫。新增忙碌竞态测试把 Wait 误写为 Delay（C2065），修正后暴露面板重建后按钮尚未显示导致测试空指针 QWidget::rect；改为等待可见按钮后通过。未为测试改变生产 Shift 语义。原记录 `artifacts/action-data-ui-windows-first.txt`、`action-data-ui-menu.txt`、`build-0.45.0-final.txt`、`build-0.45.0-final-fixed.txt`、`action-data-ui-race-first.txt`、`action-data-ui-race-second.txt`；专项修正通过记录 `action-data-ui-menu-fourth.txt`、`action-data-ui-controller-fourth.txt`。

发行目录清除 Qt 开发变量且 PATH 仅 Windows 后，独立配置首次三场景通过：A 写手动状态/全局键并返回 1，热读返回 2，B 无 A 手动键且读取同全局值返回 1。核对进程路径/命令行后关闭 PID47292，重启 PID61484，A/B 分别恢复为3/2，对应状态和徽标均吻合。配置 SHA256 始终 `74b30ae12499d1d89f8ccae5dead5a98de54b9900e85f5079ce6f6bdb50ee36c`。验证脚本初次把全局键名与空变量 shared 混用，继而返回文本漏写插值前缀 $$，两次只修正脚本、停掉已核对实例并归档失败配置，再重新运行成功。证据：`artifacts/verify-action-data.py`、`action-data-release-first.txt`、`action-data-release-first-fixed.txt`、`action-data-release-first-final.txt`、`action-data-release-restarted.txt`、`action-data-release/results.json`，失败目录 `action-data-release-initial-failed`、`action-data-release-interpolation-failed`。发行调用只验证状态和徽标集成，删除交互由 Windows UI 测试覆盖。

computer-use 技能检查窗口清单，未列出 Quicker 或 ActionPanel。向已有配置发送显示面板请求返回码0，清单仍没有目标；显式 launch_app 仍返回 `launched app did not expose a targetable window: process:C:\Users\王锦楠\Documents\ActionPanel\dist\ActionPanel\ActionPanel.exe`。真实发行菜单点击和原版菜单对照未执行；未通过其他应用窗口操作。实际启动的辅助默认实例 PID57888 与测试实例 PID61484，完成后按路径和命令行核对关闭。

EXE FileVersion/ProductVersion 及独立 --version 均为0.45.0。ZIP 13,557,187 字节，SHA256 `ec359eee068d058b1d9df15ee2304aaeef6c135591c1b079d1e5f4e392dbfb91`。包内 EXE 与部署和构建目录逐字节一致，README/ALIGNMENT/THIRD_PARTY 和 Font Awesome 两份许可另与源码目录比较，见 `artifacts/package-0.45.0.json`。windeployqt 中文路径翻译警告保留，独立运行已通过。跨状态/徽标两个文件不具备崩溃原子性，暂存恢复路径与限制见 `reference/action-data.md`。当前仍31类步骤；附加菜单、两秒缓存、子程序独立状态与全量1:1尚未完成，总目标继续。

# 0.44.0：动作文字和图标徽标（2026-12-18）

Release 构建、部署与打包成功，CTest 4/4，完整 UI 76 passed / 0 failed。Windows 数据专项 4/0、工作流专项 3/0、界面专项 6/0（均含初始化/清理）。覆盖文字/图标合并与独立清除、其他动作和未知字段保留、默认颜色、无效颜色/名称和损坏文件不覆盖、success 输出预校验、成功持久化后通知、子程序使用主动作 ID、后续失败不回滚、变量改名；面板/上下文/搜索、隐藏名称时像素颜色、原按钮身份保持、控制器实时刷新与重建恢复、参数窗条件字段和历史。证据 `artifacts/badges-data-windows-first.txt`、`badges-workflow-windows-first.txt`、`badges-ui-windows-first.txt`、`build-0.44.0-final.txt` 和 `build/ui-test-results.txt`。

初次构建因 QJsonObject 使用 cbegin/cend 报错，改为 constBegin/constEnd 后通过，原日志 `artifacts/build-0.44.0-first.txt`、修正构建 `build-0.44.0-second.txt`。Font Awesome 官方 v4.7.0 字体及 CSS 实际下载，786 个名称/别名生成映射并编译进资源；字体 name 表证实 Copyright Dave Gandy 2016，项目 README 与许可页确认字体 OFL1.1、CSS MIT。OFL 正文直链返回 HTTP403 后改从 google/fonts 仓库公开 OFL 正文取得；最终字体/映射许可随发行包附带。证据 `artifacts/font-awesome-4.7.0.css`、`font-awesome-4.7.0-README.md`、`font-awesome-license.html`，源字体 `assets/fontawesome-webfont.ttf`。

清除 Qt 开发变量并仅保留 Windows PATH，发行目录 11 个场景通过：写文字12、加勾选图标、其他动作B、更新文字99保留图标、无效颜色/名称 success=false 且文件字节不变、写ON后故意错误仍保留、分别清除文字/图标、恢复42与图标。核对路径/配置命令行后关闭 PID58128，重启 PID59456 两场景成功：改为星形图标仍保留42，另一个动作改为B2。配置 SHA256 全程 `3be923e06eb27514d278207e2536dcd412c9522ad62615231ae4167f190c63e6`。证据 `artifacts/verify-badges.py`、`badges-release-first.txt`、`badges-release-restarted.txt`、独立目录 `artifacts/badges-release/results.json` 及 `states/_action_adorn.json`。

computer-use 技能检查真实发行编辑器并尝试呼出面板；窗口列表只保留编辑器，截图中原版 Quicker 面板置顶覆盖中部。一次 UIA 点击返回 `point (1108, 554) is over Quicker.exe "Quicker面板窗口", not target window ActionPanel.exe "ActionPanel · 动作编辑器"; activate the target or take a fresh screenshot before retrying`；激活/刷新后改用可见按钮坐标点击仍未捕获 ActionPanel 面板。因此真实发行面板徽标视觉未核验，原版未被操作；Windows 像素专项和 Controller 恢复专项是本轮视觉证据。配置哈希保持。

EXE FileVersion/ProductVersion 和独立 --version 均为0.44.0。ZIP 13,553,448字节，SHA256 `33fd00be93555d0ee3efeec1a4c499af2ad21626937b7989ba493e196127f821`；包内 EXE/README/ALIGNMENT/THIRD_PARTY 与 Font Awesome 两份许可逐字节核验，见 `artifacts/package-0.44.0.json`。windeployqt 中文路径翻译警告仍存在，独立运行通过。当前31类步骤，徽标属于状态存取新操作；附加菜单、动作数据管理、两秒缓存、完整图标库和本地逐像素对齐仍待补，见 `reference/action-badges.md`，总目标继续。

# 0.43.0：状态存取模块（2026-12-18）

Release 构建、部署和打包通过，CTest 4/4，完整 UI 73 passed / 0 failed。Windows 数据专项 5/0、工作流专项 7/0（含变量状态回归）、界面专项 3/0。覆盖动作隔离、全局共享、默认值与存在空串区别、删除、变量键共存、输入一次保存、输入拒绝/运行器取消、原子输出转换、损坏文件不覆盖及成功标记、子程序共用动作状态、后续步骤失败保留显式写入、引用改名、配置往返、字段切换及撤销重做。证据：`artifacts/build-0.43.0-final.txt`、`state-module-data-windows-first.txt`、`state-module-workflow-windows-final.txt`、`state-module-ui-windows-final.txt`。首轮测试错误保留：工作流往返替换动作 ID 未更新页面引用，界面查错 workflowSteps 导致空指针崩溃；修正测试身份和控件名 workflowTree 后通过，生产实现未为这两处错误改动。首轮记录在 `state-module-workflow-windows-first.txt`、`state-module-ui-windows-first.txt`。

清除 Qt 开发变量、只保留 Windows PATH，发行目录执行 12 个场景，并重启执行 2 个场景。缺失键返回 fallback；动作 A 写入 stored 后 A 可读，B 仍 fallback；A 写入全局 shared 后 B 可读；删除动作键后回退默认，写入空串后保留键并 empty=true；写入 survives-error 后故意标记错误，显式键保留、自动变量 n 保持 8，后续成功运行读出并更新为 9。重启后 A 继续为 10、B 全局读取 shared 并继续为 3。首轮 PID 58192，重启 PID 45856；停止前实际核对 EXE 路径和命令行，最初校验因 Qt 命令行使用正斜杠而未匹配，统一分隔符后通过。配置 SHA256 始终 `c3d2d26f0786741884f24ae7b1696fb5ce9abcaf74255829491c9e3b188475c6`。见 `artifacts/verify-state-module.py`、`state-module-release-first.txt`、`state-module-release-restarted.txt` 和独立目录 `artifacts/state-module-release/results.json`。

使用 computer-use 技能通过实际发行窗口打开组合动作、双击嵌套的状态存取步骤，确认读取动作状态、键 {key}、默认 fallback、成功 ok / 值 text / 为空 empty；Esc 取消后配置哈希保持。真实修改保存未执行，自动 UI 专项覆盖。原版置顶面板仍遮挡中部且未列为独立可操作窗口；未通过其他窗口操作原版。证据 `artifacts/release-0.43.0-state-module-dialog-ui.txt`。

EXE FileVersion/ProductVersion 和独立 --version 为 0.43.0。ZIP 13,429,518 字节，SHA256 `bc5d674537277aff6da745a6424e1ee8ceec1059efe2bd4082ad8069c7f9e41d`；包内 EXE/README/ALIGNMENT 与发行目录逐字节一致，文档另与源码比较，见 `artifacts/package-0.43.0.json`。windeployqt 中文路径翻译警告仍存在，独立运行通过。31 类步骤，当前状态写入即时落盘；两秒缓存、变量模块输出即时状态更新、徽标和附加菜单、动作数据管理、子程序独立变量状态与全量 1:1 仍未完成，见 `reference/state-storage.md`。

# 0.42.0：变量作为状态使用（2026-12-18）

Release 构建、部署、打包及 CTest 4/4 通过，完整 UI 72 passed / 0 failed。Windows 工作流专项 5/0、界面专项 3/0（含初始化/清理），覆盖文本/整数/布尔/含时区毫秒日期/列表/词典往返、动作隔离、运行器重建、参数覆盖、改名新键、损坏 JSON/非文本值/类型错误读取事务、已有键保留、路径字符隔离、失败/取消/局部运行不保存、保存失败与嵌套停止恢复主程序值、状态清理保留、配置往返和开关撤销重做。证据：`artifacts/build-0.42.0-final.txt`、`variable-state-workflow-windows-final.txt`、`variable-state-ui-windows-first.txt`。首轮测试错误地要求保存拒绝格式正确但旧变量类型不匹配的 JSON；保存允许更新旧值，将损坏文件保存保护改为实际破损 JSON 后通过，未修改生产实现。失败保留在 `variable-state-workflow-windows-first.txt`。

清除 Qt 开发变量、仅 Windows PATH，真实发行目录计数器冷/热调用返回 1/2，参数覆盖后为 11，故意以 n=99 进入标记错误返回码 4 后磁盘值仍为 11，下一次返回 12。首轮 PID 60236，核对 EXE 路径与配置后关闭并重启；新 PID 59940 返回 13/14，证实跨进程恢复。冷启动 0.781/0.500 秒，热调用 0.172–0.203 秒；原始配置 SHA256 `0438c8a40a4d4acb9168061a433371c46230cdabb3b1206011fc93a2ff57949c` 保持。见 `artifacts/verify-variable-state.py`、`variable-state-release-first.txt`、`variable-state-release-restarted.txt`、`variable-state-release-results.json`、`release-0.42.0.json` 及独立 `artifacts/states/state_e9254d5d67ca61f78fb0348cb10a7a1ad0f83783016d3d6b27831e70cb88a868.json`。

真实发行窗口双击变量 n，看到勾选的“作为状态使用”；点击原版置顶面板左侧未遮挡的复选框后取消勾选，Enter 保存，配置 state=false，撤销启用。两次外部调用均返回 1，状态文件仍为 14、字节哈希不变。点击撤销恢复 state=true，两次调用返回 15/16 并落盘；PID 59940 保持。界面序列化后配置 SHA256 为 `a83a5a6e053e017712476e49d6bcf595d2ff30d091f7a08aacf701d4adaadccf`，撤销后为 `8e5c514eab875976ac565134aa6e18c8a72e72794ee6c62218d96d0ae10d7750`；相较手写配置增加缺省字段，动作语义由字段及调用核对。观察和回执：`artifacts/release-0.42.0-variable-state-ui.txt`、`release-0.42.0-state-disabled-ui.txt`、`release-0.42.0-state-undo-ui.txt`、`variable-state-ui-release-results.json`。真实重做未执行，Windows 界面专项覆盖。

EXE FileVersion/ProductVersion 和清环境 --version 均为 0.42.0；ZIP 13,421,056 字节，SHA256 `26919652ad5525d5208dda55ca363e3b4123f6ab7b524f7e43f209ad13cdac67`，包内 EXE/README/ALIGNMENT 与发行目录逐字节一致，文档另与源码目录比较，见 `artifacts/package-0.42.0.json`。windeployqt 中文路径翻译警告仍存在，独立发行目录已运行。本轮按官方变量页实现正常结束保存，原版状态页描述的模块输出即时更新/两秒缓存、独立状态模块、全局/子程序状态和完整界面对照尚未完成，见 `reference/variable-state.md`；总目标继续。

# 0.41.0：日期时间变量、表达式与获取日期时间（2026-12-18）

Release 构建、部署、打包及 CTest 4/4 通过，完整 UI 71 passed / 0 failed。Windows 日期工作流专项 5/0、数据模块专项 4/0、界面专项 3/0（均含初始化/清理），覆盖闰年月末、UTC/时区、日期默认值与参数事务、日期/间隔表达式和短路、子程序类型保持、变量引用更新及配置往返；模块五种来源、多输出事务、文化格式、负时间戳、本地钟面时间戳夏令时季节、条件输入和撤销重做。证据：`artifacts/build-0.41.0-final.txt`、`datetime-workflow-windows-first.txt`、`datetime-module-windows-first.txt`、`datetime-ui-windows-first.txt`、`build/ui-test-results.txt`。

清除 Qt 开发变量、仅 Windows PATH，从发行目录运行八个外部场景；冷启动 0.484 秒、热调用 0.157–0.187 秒，PID 46712 保持。默认 2024-01-31 加一月得到 2024-02-29，子程序加一天得到 2024-03-01；时间戳 1709208000、周四 4、年第 60 天、总跨度 30 天。外部日期参数切为 2025 后得到 2025-02-28/03-01，随后普通运行恢复默认；Unix 毫秒 -1234 得到 1969-12-31 23:59:58.766，零值回到 UTC epoch。无效 2023-02-29 在受理前返回码 2，随后运行正常。配置 SHA256 始终为 `2bdd4b63f3b46ed42c425643c047ee81b5ef32223383e30871373cb45155fefe`。首轮生成配置遗漏必需步骤字段及用了不合法子程序名，修正验证脚本；另将无效外部参数的预期返回码从 4 改为既有受理拒绝的 2，未修改生产行为。证据：`artifacts/verify-datetime.py`、`datetime-release-results.json`、`datetime-release-verification-first.txt`、`datetime-release-verification.txt`、`release-0.41.0.json`。

真实发行编辑器通过双击步骤打开“获取日期时间”，可见时间变量 seed、UTC、月数 1、各增量/格式/输出选择。桌面点击后焦点仍报告后续延迟，set_value 返回 `element 141 is not available in cached app state for ActionPanel.exe`；未输入替换文本，Esc 取消，配置哈希保持。真实桌面修改保存未执行成功，Windows 界面专项覆盖。观察文本：`artifacts/release-0.41.0-date-module-dialog-ui.txt`、`release-0.41.0-date-module-cancelled-ui.txt`。原版日期模块窗口、精确文化/错误/时区边界尚未本地实测。

EXE FileVersion/ProductVersion、清环境 --version 均为 0.41.0；ZIP 13,415,455 字节，SHA256 `44adad4b02ce9d8569a98bd973cbe79b9e48d1d9a77a7ea694a71ce085adb2f4`，包内 EXE/README/ALIGNMENT 已与发行目录逐字节比较，文档另与源码目录比较，见 `artifacts/package-0.41.0.json`。windeployqt 中文路径翻译警告保留，独立运行通过。完整 .NET 日期/TimeSpan、图片/持久状态与完整 1:1 功能及界面对照仍在推进；当前兼容范围见 `reference/datetime.md`。

# 0.40.0：顺序初始化默认值表达式（2026-12-18）

Release 构建、部署及打包通过，CTest 4/4，完整 UI 70 passed / 0 failed；Windows 工作流专项 6/0、界面专项 5/0（含初始化/清理）。覆盖 `$=`/`$$`、顺序依赖、数字/布尔/列表/词典/对象、普通字面量和多行列表、错误类型/语法/除零/自引用/向后引用、重复名和失败上下文不变；重复运行及子程序隔离、默认值改名与配置往返；编辑器完整范围校验、失败不提交后修正、依赖改名/新增及撤销重做，回归清理和复制。证据：`artifacts/build-0.40.0-final.txt`、`variable-defaults-workflow-windows-final.txt`、`variable-defaults-ui-windows.txt`。

首轮专项发现表达式列表被数值转换当作空字符串后写成 0，修正列表/词典转数字/整数/布尔的路径，最终专项及全套通过；失败记录保留于 `artifacts/variable-defaults-workflow-windows.txt`。原动态步骤输入测试使用 `$=invalid` 默认文本，现在会在初始化提前失败；将测试值改成普通 not-a-number，继续验证步骤解析后的输入校验，默认表达式错误另有新增用例。

清除 Qt 开发变量、仅 Windows PATH，真实发行目录冷/热调用 0.781/0.172 秒返回 `n=7; label=seed=3; items=2`，PID 49316。真实编辑窗口显示 `$= 2+1`；set_value 返回“element 128 is not available in cached app state for ActionPanel.exe”，坐标点击/Tab/Ctrl+A 后焦点报告仍为 variableName，未输入替换文本，Esc 关闭，保存配置保持原表达式。桌面修改保存未完成，Windows 界面专项覆盖该交互；观察见 `artifacts/release-0.40.0-default-edit-observation-ui.txt`。

核对路径和配置后关闭 PID 49316，直接修改独立测试配置为 `$= 3+1` 后重启；冷/热调用 0.500/0.172 秒均返回 `n=9; label=seed=4; items=2`，PID 51516。配置 SHA256 从 `66dbec8b3c932f4817eedc460b7afa6a153fccb6eb1c03847e4ede7b96423c11` 变为 `5ccdcbf6a843a972c6ac310a0d63918bc3c01c24c7d368cf78aecd0cfcdc77f5`。证据：`artifacts/verify-variable-defaults.py`、`variable-defaults-release-results.json`、`release-0.40.0.json`。

EXE FileVersion/ProductVersion 与清环境 --version 均 0.40.0；ZIP 13,390,774 字节，SHA256 `2df188a9ff2ebe39f54be12c455f03e96118060cb1c33af3c9a0aa1727441229`；包内 EXE/README/ALIGNMENT 已逐字节比对，见 `artifacts/package-0.40.0.json`。windeployqt 中文路径翻译警告仍存在，发行目录运行通过。原版默认值完整语法、日期/图片/状态、精确布局及其余 1:1 功能继续推进，见 `reference/variable-defaults.md`。

# 0.39.0：清理变量与拖到加号创建类似变量（2026-12-18）

Release 构建、部署与打包通过，CTest 4/4，完整 UI 69 passed / 0 failed；Windows 界面专项 6/0、工作流专项 3/0（含初始化/清理）。覆盖清理当前范围的全部变量、嵌套/otherwise/停用引用、参数标记、调用键、默认依赖传递及孤立循环、范围隔离、取消/无候选、运行值保留、保存/撤销重做；拖到加号覆盖定义预填、碰撞名称、运行值不复制、取消/保存、失效/跨动作/范围/格式/大小/忙碌拒绝，并回归拖入步骤和排序。证据：`artifacts/build-0.39.0-final.txt`、`variable-tools-ui-windows-first.txt`、`variable-cleanup-workflow-windows-final.txt`。首轮工作流测试遗漏 mapped 的子程序输入标记，补正后通过，未修改生产校验；失败保留于 `variable-cleanup-workflow-windows.txt`。

真实发行窗口将 z0 拖到“＋”，sky.drag 返回后追加点击落点，打开创建窗口预填 z0_副本、value0 和备注 0；Enter 保存后定义字段一致、变量数为十二。清理窗口显示十个候选，详情索引点击返回“element 353 is not available in cached app state for ActionPanel.exe”，未展开详情；刷新后用 y 确认测试配置清理，剩 n/text，撤销启用且自动保存。步骤及子程序逐项对比不变。证据：`artifacts/release-0.39.0-variable-copy-dialog-ui.txt`、`release-0.39.0-variable-copied-ui.txt`、`release-0.39.0-variable-cleanup-confirm-ui.txt`、`release-0.39.0-variable-cleaned-ui.txt`。

清除 Qt 开发变量、仅 Windows PATH，复制前冷/热调用 0.734/0.187 秒、复制后 0.204/0.218 秒、清理后两次 0.203 秒，六次均返回 7，PID 41684 保持。配置 SHA256 依次为 `aac8809e7fc9d21db6f094fd42e640e3e2fc06045ac5353a407dc6a08d8420c7`、`1a363a3f36852cc050a68b41589eeb215ddc1f77243e22b8d447e3adb7573d05`、`e852e233881a9b1dc06e4c8b88c490928d198e8917874d342e33c2a00cd9697a`。证据：`artifacts/verify-variable-tools.py`、`variable-tools-release-results.json`、`release-0.39.0.json`。读取不存在的 build/workflow-test-results.txt 报路径不存在；工作流结果以 CTest 和专项文件为准。

EXE FileVersion/ProductVersion、清环境 --version 均 0.39.0；ZIP 13,390,300 字节，SHA256 `421f2a3d59b9e660bf0957920aafad3e93df99f6b71cb781a860798bdee2dfdf`，包内 EXE/README/ALIGNMENT 已逐字节比对，见 `artifacts/package-0.39.0.json`。windeployqt 中文路径翻译警告仍出现，发行目录运行通过。真实桌面取消/撤销操作未执行，Windows 测试覆盖。原版精确清理判定、复制字段及完整布局尚未核验，完整变量类型、默认表达式和持久状态继续补齐，见 `reference/variable-tools.md`。

# 0.38.0：变量列表筛选与排序（2026-12-18）

Release 构建、部署及打包通过，CTest 4/4，完整 UI 67 passed / 0 failed；Windows 专项 6/0（含初始化/清理），并回归拖入步骤。覆盖超过十项显示筛选、名称/说明匹配、筛选后编辑删除的身份保持、运行值刷新、范围切换、名称排序、表内前后投放、配置往返、撤销重做以及忙碌和失效引用拒绝。证据：`artifacts/build-0.38.0-final.txt`、`variable-list-windows-first.txt`。

真实发行窗口十一变量时显示筛选框，输入 Z3 仅保留 z3，筛选未启用撤销；清空后按名称排序，顺序为 items、markup、n、text、z0…z6；表内将 z0 拖到首行后自动保存并保持选择。sky.drag 返回后追加点击当前落点才完成投放。证据：`artifacts/release-0.38.0-variable-filter-ui.txt`、`release-0.38.0-variable-sorted-ui.txt`、`release-0.38.0-variable-moved-ui.txt`。清除 Qt 开发变量后，排序前、排序后和拖动后共六次冷/热外部调用全部返回 7，PID 45452 保持。配置 SHA256 依次为 `e37adf650cf6f87566d8bb23862d019f9c4bd0bbbd3b257906a2d881d3272e52`、`4ecef9f18745179bffdcf44c2d3c24be9ea35a574eae7d68733be0042135a9fe`、`bad122f5c7f2659cc626cc8fe8ca369d8e1966ea70f8b4f7104040bc61580dc0`，见 `artifacts/variable-list-release-results.json`、`verify-variable-list.py`。

EXE FileVersion/ProductVersion 和清环境 --version 均为 0.38.0。ZIP 13,384,001 字节，SHA256 `7f0ac7447783f7ee93d989a0cc755354b11e1efa3d35c42c2e4c71fb334edb9b`；包内 EXE/README/ALIGNMENT 已逐字节比对，见 `artifacts/package-0.38.0.json`。windeployqt 中文路径翻译警告仍存在，发行目录运行通过。原版筛选字段、排序规则和精确布局尚未本地核验；清理未使用变量、拖到加号及完整变量类型/状态仍待补。

# 0.37.0：变量拖入步骤（2026-12-18）

Release 构建、部署和打包通过，CTest 4/4，完整 UI 65 passed / 0 failed；Windows 原生专项 4/0（含初始化/清理）。覆盖变量表 MIME、赋值/列表 Ctrl 循环、Ctrl 非列表回退、前后/嵌套分支插入、一次提交、撤销重做、配置往返、主程序/子程序隔离、跨动作/改名/格式/长度错误拒绝及忙碌禁用；生成循环填入计数体后实际遍历两项。证据：`artifacts/build-0.37.0-final.txt`、`variable-drag-windows-first.txt`。来源、空输入和循环输出默认选择见 `reference/variable-drag.md`，原版具体初始参数未实测。

清除 Qt 开发变量、仅 Windows PATH，发行目录冷/热调用 0.718/0.157 秒返回 7。真实窗口从 text 变量拖入步骤组前，出现“赋值 → text”、撤销启用并自动保存。第一次拖动跨越原版置顶面板未提交，Esc 清理后沿右侧未遮挡区域拖动；sky.drag 返回后仍处于拖动状态，追加点击当前落点才完成投放。真实 Ctrl 列表拖入未执行，Windows 投放事件覆盖。证据：`artifacts/release-0.37.0-variable-drag-ui.txt`。配置新增一条空输入赋值，输出 text；随后两次调用 0.219/0.187 秒返回 7，PID 56948 保持。配置 SHA256 从 `8b99d0f370a984ccbae3e340648e1b21775bd9fca4779e036c351cb62d152f56` 变为 `2f1ff5495122991e7ea1f75854c3608ff9a27617cdc980a06ea3dc257ae738d6`。证据：`artifacts/verify-variable-drag.py`、`variable-drag-release-results.json`、`release-0.37.0.json`。

EXE FileVersion/ProductVersion 与清环境 --version 均为 0.37.0。ZIP 13,374,642 字节，SHA256 `E189F68492F031AA114D682F8B095B5586909C3C36D516B863AAA7CA6F1C922C`；包内 EXE/README/ALIGNMENT 已逐字节比对，见 `artifacts/package-0.37.0.json`。windeployqt 中文路径翻译警告继续保留，发行目录运行通过。变量筛选/排序/清理、拖到加号及完整原版界面对照仍待补。

# 0.36.0：面板左右 Shift 入口（2026-12-18）

Release 构建、部署和打包通过，CTest 4/4、完整 UI 63 passed / 0 failed；Windows 原生专项 4/0（含初始化/清理）。覆盖全局区、上下文区和搜索结果普通运行/左 Shift 编辑/右 Shift 连续调试/双 Shift 优先调试、释放后恢复、忙碌禁用和配置不变；控制器生成一次完整日志，随后普通运行不新增日志。证据：`artifacts/build-0.36.0-final.txt`、`shift-debug-windows-second.txt`。首轮测试默认通用页为空、随后搜索布局尚未处理事件，分别补充测试槽位与事件处理后通过；生产代码未为测试放宽行为。失败记录保留于 `shift-debug-first.txt`、`shift-debug-windows.txt`。

真实发行目录清除 Qt 开发变量，仅 Windows PATH，冷启动普通运行 0.828 秒、热调试 0.281 秒、随后普通运行 0.203 秒，均返回 7，只有调试新增 HTML。PID 50268 保持，配置 SHA256 始终为 `f8e9b51c2acf80b988c44adc6aecf37662ac2db0d135fd085767dc058174fd06`。证据：`artifacts/shift-debug-release-results.json`、`release-0.36.0.json`。Windows 测试通过线程键盘状态构造左右 Shift，真实桌面右 Shift 加鼠标点击未执行；sky 当前未单独列出工具式面板，不把其它窗口下的原版面板当成可操作目标。

EXE FileVersion/ProductVersion 与清环境 --version 均 0.36.0；ZIP 13,371,380 字节，SHA256 `A7E8DC23FCC48E90BE8712F7644ABAD048EEC5CEC3AFCB6F15661E6A74FB693E`，包内 EXE/README/ALIGNMENT 已逐字节比对。证据：`artifacts/package-0.36.0.json`。已知 windeployqt 中文路径翻译警告仍出现，独立部署运行通过。原版具体左右键细节、悬浮动作、自定义右键菜单和完整对齐尚未完成，见 `reference/auto-debug.md`。

# 0.35.0：步骤组内部调试输出开关（2026-12-18）

Release 构建、部署、打包和 CTest 4/4 通过，完整 UI 61 passed / 0 failed。Windows 工作流专项 4/0、步骤组参数窗专项 3/0（含初始化/清理）。覆盖嵌套组/循环/子程序输出抑制、组自身前后变量与外层记录保留、忽略错误和取消恢复、随后运行清理、明确单步仍暂停、配置往返与非法参数、界面缺省/取消/保存/撤销重做。证据：`artifacts/build-0.35.0-final.txt`、`group-debug-workflow-windows.txt`、`group-debug-ui-windows.txt`。首次往返测试替换动作时未保留原 ID，造成槽位无效引用；修正测试 ID 后通过，未改变配置校验规则。失败证据保留于 `build-0.35.0-first.txt`、`group-debug-workflow-first.txt`。

清除 Qt 开发变量、仅 Windows PATH，真实发行目录冷启动调试 0.875 秒/热调用 0.250 秒均返回 7；跳过组内日志时每次只有步骤组和停止两条记录。真实参数窗可见“调试运行时不输出调试内容”并勾选；索引点击返回缓存元素不可用，刷新后通过未遮挡截图坐标取消勾选，Enter 提交。自动保存后 skipDebugOutput=false、撤销启用；再两次调试 0.266/0.375 秒仍返回 7，恢复六条，含 outer→inner 与赋值。前后 PID 60128 保持。配置 SHA256 从 `75f51eb1e56abbad74a99f4f4982b27cf252a7eca7f6f5bdfc207612e830154c` 变为 `f8e9b51c2acf80b988c44adc6aecf37662ac2db0d135fd085767dc058174fd06`，仅验证配置被编辑。证据：`artifacts/verify-group-debug.py`、`group-debug-release-results.json`、`release-0.35.0-group-debug-ui.txt`、`release-0.35.0.json`。

EXE FileVersion/ProductVersion 为 0.35.0；清环境 --version、ZIP 大小和 SHA256 见 `artifacts/package-0.35.0.json`。windeployqt 中文路径翻译警告仍出现，发行目录运行通过。本实现按官方“忽略内部步骤调试输出”保留组记录和变量快照，原版精确日志边界尚未本地实测；组多线程/WaitAny、完整日志结构和完整界面对照仍在推进。参见 `reference/group.md`。

# 0.34.0：外部连续调试（2026-12-18）

Release 构建、部署、打包和 CTest 4/4 通过，完整 UI 61 passed / 0 failed。Windows 命令解析/通信专项 4/0、控制器界面专项 3/0（含初始化/清理）。覆盖 debugaction 与 actionpanel: 前缀、中文带空格名称、原始参数、旧 JSON 缺省 debug=false、非法类型/命令事务拒绝、IPC 往返与完成回执、连续执行不暂停、错误和普通运行恢复、配置不变。首次新增测试把运行错误等同于原始返回值，实际既有错误会加“主程序/1: ”位置；修正预期并另断言原始 result 后通过，未修改执行错误语义。失败证据：`artifacts/external-debug-ui-first.txt`、`build-0.34.0-first.txt`；最终：`build-0.34.0-final.txt`、`external-debug-codec-windows.txt`、`external-debug-ui-windows.txt`。

清除 Qt 开发变量、仅 Windows PATH，从真实发行目录冷启动 --debug-action，传 n=5 后嵌套结果 11（0.875 秒）；热调用按中文名称 debugaction 返回 5，actionpanel:debugaction: 返回 9，各生成一份日志。标记错误动作返回退出码 4、原始中文空格参数和带步骤位置错误，生成错误日志。随后的普通运行返回 7 且无新日志。混用两个选择器、混用选项与位置命令均返回退出码 2 且无日志。七次验证 PID 57296 保持，配置 SHA256 始终为 `382f279e176662a13cb787b12a4dade0693a0532a2ca2f446b1f0cc25f713cde`。证据：`artifacts/verify-external-debug.py`、`external-debug-release-results.json`、`release-0.34.0.json`，activity.log 的 07:45:38–07:45:39。

EXE FileVersion/ProductVersion 为 0.34.0；清环境 --version 与 ZIP 校验见 `artifacts/package-0.34.0.json`。windeployqt 中文路径翻译警告继续出现，实际发行目录运行通过。命令文本支持 actionpanel: 前缀，系统 URI 注册未执行；右 Shift 调试、完整日志页面和其余 1:1 功能继续推进。

# 0.33.0：会话自动调试与面板调试入口（2026-12-18）

Release 构建、部署、打包与 CTest 4/4 通过，完整 UI 60 passed / 0 failed；Windows 界面专项 5/0、连续日志执行工作流专项 3/0（含初始化/清理）。覆盖面板一次调试、单动作选择/替换/关闭、菜单勾选同步、热键参数、外部完成回执、基础编辑器/面板/所选步骤运行、显式单步仍暂停、配置字节与撤销历史不变、删除并恢复动作时清除选择、新控制器重启失效。证据：`artifacts/build-0.33.0-second.txt`、`auto-debug-windows-final.txt`、`auto-debug-workflow-windows.txt`、`core-0.33.0-results.txt`。首次完整测试 core 失败，验证实例占用 Ctrl+Alt+Shift+F23；关闭已核实路径的 0.32 验证实例后核心 46/0 与后续两次完整套件通过。首次失败保留于 `build-0.33.0-first.txt`。读取正在写入的 UI 日志曾遇到文件共享错误，测试结束后可正常读取。

发行目录清除 Qt 开发环境、仅 Windows PATH，初版冷启动 0.765 秒/热调用 0.172 秒返回 7；补充组合编辑器菜单后，当前 PID 55800 的普通基线两次返回 7 且不生成日志。实际运行菜单勾选自动调试后，两次外部调用 0.297/0.360 秒返回 7，各生成五步嵌套日志；变量 n=7、撤销禁用，菜单再次打开可见勾选。点击关闭后两次 0.188/0.203 秒返回 7 且不生成新日志。此过程 PID 55800 稳定，配置 SHA256 始终为 `0cfb41508c7ba87f5bfd218156bef391418fbc03116f7895231edc75521564a6`。证据：`artifacts/verify-auto-debug.py`、`auto-debug-release-results.json`、`release-0.33.0-auto-debug-completed-ui.txt`、activity.log 的 07:37:58–07:39:14。面板为工具式窗口，未单独出现在 sky 窗口列表，实际面板菜单鼠标核验未完成；由 Windows QtTest 覆盖。未用其它窗口句柄操作原版 Quicker。真实进程在开启状态下重启的核验未执行，新控制器测试已覆盖状态不持久化。

重新运行 before 脚本遇到旧锁文件断言，随后打开编辑器的新实例自行恢复；后来“停止验证进程并删除锁”的组合命令被自动审批以 blocked by policy 拒绝，未执行该组合命令，改用当前实例继续基线与功能核验。EXE FileVersion/ProductVersion 为 0.33.0，清环境命令版本与最终发行包校验见 `artifacts/package-0.33.0.json`。windeployqt 的中文路径翻译警告仍出现，发行版独立运行通过。右 Shift 点击、外部 debugaction、跳过日志输出、完整原版页面和界面对照仍待补齐，完整对齐目标继续；范围见 `reference/auto-debug.md`。

# 0.32.0：HTML 调试过程日志（2026-12-18）

Release 构建、部署、打包和 CTest 4/4 通过，完整 UI 58 passed / 0 failed。工作流 offscreen 专项 5/0、Windows 专项 5/0，嵌套取消 Windows 专项 3/0，日志界面 offscreen/Windows 专项各 3/0（均含初始化/清理）。覆盖嵌套调用输出归属、忽略错误、HTML 转义、等待耗时、取消、异步脚本失败、下一次运行清理、2000 步容量上限、中文路径原子保存与保存失败、自动打开和重新打开、不修改配置或撤销历史。证据：`artifacts/build-0.32.0-final.txt`、`debug-log-workflow-python.txt`、`debug-log-workflow-windows.txt`、`debug-log-nested-windows.txt`、`debug-log-ui-second.txt`、`debug-log-ui-windows.txt`。首次直接运行测试未指定插件目录，两进程无日志且未退出；核实路径后关闭并设置明确的 QT_PLUGIN_PATH，后续通过，具体原因未定位。等待模块改为定时器结束才完成该步，以记录实际等待耗时，完整回归通过。

发行目录清除 Qt 开发变量、仅 Windows PATH，冷启动 0.860 秒、热调用 0.187 秒均返回 7。真实 F6 暂停后继续，变量 n=7，撤销/重做禁用；生成五步 HTML，记录 outer→inner、n=3→6→7，特殊字符转义，无未结束步骤。默认 Edge 自动打开，点击日志按钮新增第二个同文件页签；全部折叠隐藏变量表、筛选“子程序/inner/1”只保留一条、清空与全部展开恢复五条，均已实测。按索引/坐标点击筛选框后焦点报告仍为地址栏，未输入文本，改用该页面返回的可编辑元素 set_value 成功触发筛选。操作后两次外部调用 0.219/0.234 秒均返回 7，PID 53704 不变；配置 SHA256 始终为 `6d00357cd67da3b6aac03491289f9f565262b5f6b6824f0f2309fb3cb6a6fbca`。证据：`artifacts/debug-log-release-results.json`、`debug-log-0.32.0-file-evidence.json`、`release-0.32.0-debug-completed-ui.txt`、`release-0.32.0-log-filter-ui.txt`、`release-0.32.0-log-expanded-ui.txt`。日志文件 4716 字节，SHA256 `08a451c83b0d5c09acc8f5891d30ba10ef36e22e852b8819478d5154a11b3487`。

EXE FileVersion/ProductVersion 与清环境 --version 均为 0.32.0。发行包校验见 `artifacts/package-0.32.0.json`。windeployqt 中文路径翻译警告仍出现，独立发行目录运行通过。原版完整日志结构、自动调试、跳过输出和完整本地界面对照仍待补齐；本轮只是完整对齐目标中的一项，具体范围见 `reference/debug-log.md`。

# 0.31.0：延迟快捷键与所选步骤准备（2026-12-18）

Release 构建、部署、打包和 CTest 4/4 通过，完整 UI 57 passed / 0 failed；offscreen 专项 4/0、Windows 原生专项 5/0（含初始化/清理）。覆盖 Ctrl+F5、步骤/运行按钮两种菜单 Ctrl/Shift、子程序范围、非全部步骤及当前变量快照、停止/关闭取消、不修改文档和历史。证据：`artifacts/build-0.31.0-second.txt`、`run-preparation-shortcuts-focused.txt`、`run-preparation-shortcuts-windows.txt`。首版新增测试聚合初始化括号错误导致 C1075，改为显式局部对象；首次测试的计时边界和菜单修饰键残留、全套取消测试的启动修饰键问题，分别以单调时钟复核、显式释放修饰键与 NoModifier 点击修正。失败记录保留在 `build-run-preparation-shortcuts.txt`、`run-preparation-shortcuts-first-results.txt`、`build-0.31.0.txt`、`run-preparation-shortcuts-full-first.txt`。这不等同于定位了 0.30 的旧间歇失败。

发行目录清除 Qt 开发变量、仅 Windows PATH，冷启动 0.859 秒及热调用 0.188 秒返回 7。真实 UI 按 Ctrl+F5 后窗口最小化，文件写入比输入记录晚 2127ms，还原后变量 n=7、撤销禁用。操作后两次调用均约 0.219 秒返回 7，PID 49392 不变，配置 SHA256 始终为 `4a5a36fd859fe2f9bcdeb6f773c22b53247d38c8bf89e861f186af559b081d60`。证据：`artifacts/run-preparation-0.31.0-release-results.json`、`run-preparation-0.31.0-ui-evidence.json`、`release-0.31.0-ctrl-f5-ui.txt`。真实 UI 的 Ctrl/Shift 菜单鼠标操作和目标窗口按键/粘贴未执行；菜单行为由 Windows 原生 QtTest 覆盖。

EXE FileVersion/ProductVersion 与 --version 均为 0.31.0。ZIP 13,352,044 字节，SHA256 `81BB5F88E77C8D985CC0172A1AA4F06DCBDC2CB169777F8C15524A4A7B8A6497`。windeployqt 中文路径翻译警告仍存在，实际发行目录可运行。完整调试日志、自动调试和本地原版入口/像素对照仍待补齐；完整对齐目标继续。

# 0.30.0：运行准备与调试暂停还原（2026-12-18）

Release 构建、部署、打包及 CTest 4/4 通过，完整 UI 为 56 passed / 0 failed；Windows 原生专项为 6 passed / 0 failed（含初始化/清理）。覆盖普通运行等待 3 秒、F5 等待 2 秒、Ctrl/Shift 修饰键、运行按钮菜单、所选步骤、停止/换动作/文档变化/外部忙碌/关闭取消、调试暂停自动还原，不产生文档修改或撤销记录。证据：`artifacts/build-0.30.0-release.txt`、`run-preparation-windows-final-results.txt`、`build/ui-test-results.txt`。早期核心测试热键被本项目旧验证实例占用，核实路径与配置后关闭该实例；取消测试缺少窗口还原前置，已修正。两次中间整套 UI 间歇失败没有断言输出，单独完整运行及后续整套通过，但原因仍未定位；CMake 现保留 UI 文本日志，旧失败记录保留在 `build-0.30.0.txt`、`build-0.30.0-final.txt`。

发行目录清除 Qt 开发变量、仅 Windows PATH，冷启动 0.656 秒、热调用 0.188 秒返回 7。真实 UI 点击运行后窗口最小化，文件写入时间比点击记录晚 3141ms，变量最终为 7；F5 后窗口再次最小化，暂停在主程序/1 时自动还原，写入文件时间未变化，继续后写入并返回 7。操作后外部调用 0.328/0.203 秒仍返回 7，PID 58412 保持不变，配置 SHA256 始终为 `eb3e86bc5a3b304e11173f91fe3457b4ef5ecddf1d903f12c760795c7af03df5`。证据：`artifacts/verify-run-preparation.py`、`run-preparation-release-results.json`、`run-preparation-ui-evidence.json`、`release-0.30.0-run-ui.txt`、`release-0.30.0-f5-paused-ui.txt`、`release-0.30.0-continued-ui.txt`，及 activity.log 的 06:38:35、06:38:58–06:39:19 记录。首次脚本生成的文件步骤缺少通用必填字段，启动时被拒绝；补齐 value/arguments/workingDirectory 后通过。真实 UI 未验证目标窗口按键/粘贴和等待取消，此部分不因文件写入而计为已测。

EXE FileVersion/ProductVersion 与 --version 均为 0.30.0。ZIP 13,349,876 字节，SHA256 `C467C1FA2D19A47E269AD5A78EB5F8FF2D39E4B01D9990C17F6F2A29687E6854`。windeployqt 中文路径翻译警告继续出现，实际独立部署运行通过。本地原版运行入口细节、像素对照尚未实测；菜单 Ctrl 延迟所选步骤、完整调试日志及自动调试仍待补齐，见 `reference/editor-run-preparation.md`。完整对齐目标继续。

# 0.29.0：子程序列表、导航与调用投放（2026-12-18）

Release 构建、部署、打包及 CTest 4/4 通过；Windows 原生与 offscreen 新增专项各 5 passed / 0 failed（含初始化/清理）。覆盖名称筛选/计数、双击和两种 Enter 导航、当前范围标记、直接调用高亮、修改及撤销/重做刷新；同动作调用投放覆盖嵌套分支、前后位置、撤销/重做，拒绝跨动作、失效名称和运行期间投放。证据：`artifacts/build-0.29.0.txt`、`subprogram-list-windows-results.txt`、`subprogram-list-focused-results.txt`、`subprogram-list-windows.png`。首轮用例错误给 Group 创建 otherwise，修正为 If；随后修正离屏菜单关闭后窗口失活与双击前缺少单击状态的问题，失败记录保留。

发行目录清空 Qt 开发变量、仅 Windows PATH，冷启动 1.031 秒、热调用 0.266 秒均返回 7。真实界面将筛选设为 OUT，显示 2 / 4；右键高亮主程序 outer 调用，状态显示 1 个调用步骤；双击进入 outer，显示 inner 调用并清除高亮；Ctrl+F 切回模块页并聚焦搜索。撤销保持禁用。操作后两次调用各 0.203 秒返回 7，PID 51316 保持不变，配置 SHA256 前后均为 `72ee3c255e0f1f6375e3a3e482e04c7d9293837ff4d4ecb133ee1731e9508c13`。证据：`artifacts/verify-subprogram-list.py`、`subprogram-list-release-results.json`、`release-0.29.0-highlight-ui.txt`、`release-0.29.0-navigation-ui.txt`、`release-0.29.0-search-ui.txt`。真实鼠标拖放未执行，该范围由 Windows 原生投放事件测试覆盖。

EXE FileVersion/ProductVersion 为 0.29.0。ZIP 13,344,547 字节，SHA256 `EBD2CBFF2C5571C52CE7AE2E1BF2588FA33CA1072933283D716B324DA5CEB614`。windeployqt 中文路径翻译警告仍存在，实际独立部署运行通过。本地原版列表布局/过滤细节未实测，公共/网络子程序、列表/词典引用语义仍待补齐；完整对齐目标继续。

# 0.28.0：子程序文件与未使用清理（2026-12-18）

Release 构建、部署、打包及 CTest 4/4 通过；Windows 原生界面专项 3 项通过（含初始化/清理）。覆盖中文文件往返、原子保存、无效包保留原文件、缺失目录/文件、损坏 JSON、错误根/结构和 8 MiB 上限；清理保留主程序可达依赖及停用/嵌套引用，移除不可达递归环。界面覆盖导入/导出取消、确认否/是、无候选不提交、范围恢复、撤销/重做与错误文件事务。证据：`artifacts/build-0.28.0.txt`、`build-subprogram-files-first.txt`、`subprogram-files-windows-results.txt`。

发行目录清除 Qt 开发变量、仅 Windows PATH，冷启动 0.922 秒与热调用 0.203 秒均返回 7。真实 UI 导出 outer，生成 2,842 字节 UTF-8 包并包含 inner；再从该文件导入，同名自动创建 outer_副本、inner_副本 并自动保存，新的 outer 调用新的 inner。独立配置中改主程序调用副本，将原 inner 改为 99，冷启动 0.609 秒及热调用 0.188 秒仍返回 7，证明文件导入依赖独立。证据：`artifacts/verify-subprogram-files.py`、`subprogram-files-release-results.json`、`subprogram-0.28.0.apsub.json`、`release-0.28.0.json`、`release-0.28.0-imported.json`、`release-0.28.0-files-ui.txt`。

默认系统保存框已实际打开，但 sky 元素缓存不可用，按键焦点回到置顶面板；未声称原生保存提交通过。仅验证实例改用 Qt 官方 `windows:dialogs=none` 平台参数后，文件导出/导入真实操作通过，产品默认设置保留。一次 Start-Process Hidden 启动的窗口未列出，核实测试配置后关闭并使用正常 Python 子进程启动；未改动 Quicker。清理的确认提交和撤销由 Windows 原生 QtTest 覆盖，桌面手动流未执行。

EXE FileVersion/ProductVersion 与 --version 均 0.28.0。ZIP 13,337,951 字节，SHA256 `B4883B8DEF565B7799450D8ADA99DB6F3EE2BEEA5E33A7747A5FAFE30E3E47F4`。已知 windeployqt 中文路径翻译警告保留，部署中文及实际运行结果通过。文件格式和清理可达语义为本项目选择，不兼容原版私有子程序文件；公共/网络及完整列表界面仍待补。完整对齐目标继续。

# 0.27.0：跨动作子程序复制粘贴（2026-12-18）

Release 构建、部署、打包和 CTest 4/4 通过；Windows 原生专项 3 项通过（含初始化/清理）。工作流测试覆盖传递依赖、自递归/互相递归、停用/嵌套/otherwise 调用、名称冲突与本批名称预留、保留目标既有调用、重复导入、副本独立执行与配置往返；格式/版本/入口/依赖/变量/重名/数量错误均事务失败。界面测试在两个动作之间复制粘贴、纯 JSON 文本传输、范围切换、一次提交和撤销/重做，错误粘贴及运行时阻止修改已测。首轮 UI 测试把默认配置第二项误当作新建目标，改为保存 append 前索引后通过；失败记录保留。证据：`artifacts/build-0.27.0.txt`、`build-subprogram-transfer-first.txt`、`ui-transfer-first-results.txt`、`subprogram-transfer-windows-results.txt`。

发行目录仅 Windows PATH、清空 Qt 开发变量，原调用冷启动 1.000 秒、热启动 0.203 秒返回 7。真实 UI 复制 outer，状态显示携带 1 个依赖；粘贴得到 outer_副本、inner_副本 并自动保存，原调用关系保留。读取保存配置，确认新 outer 调用新 inner；在独立配置中将主程序改为调用副本，把原 inner 改为 99，冷启动 0.610 秒及热调用 0.187 秒仍返回 7。证据：`artifacts/verify-subprogram-transfer.py`、`subprogram-transfer-release-results.json`、`release-0.27.0.json`、`release-0.27.0-imported.json`、`release-0.27.0-transfer-ui.txt`。真实界面做同动作碰撞粘贴，跨动作部分由 Windows 原生测试覆盖；原版具体剪贴板结构未核验。

EXE FileVersion 与 --version 均 0.27.0。ZIP 13,333,215 字节，SHA256 `21B5D1A31484A79B7BEBF1910AD305C0D03B2C81194DE9D1A6F6A38CA0731DDD`。windeployqt 中文路径翻译警告仍存在，部署启动及中文运行结果通过。包内路径/页面 ID 等外部资源不迁移，不兼容原版私有剪贴板；公共/网络、文件导入导出、清理和完整列表 UI 待补，见 `reference/subprogram-management.md`。完整对齐目标继续。

# 0.26.0：动作内子程序管理（2026-12-18）

Release 构建、部署、打包和 CTest 4/4 通过，Windows 原生专项 4 项通过（含初始化/清理）。新增测试覆盖改名同步主程序/跨子程序/自递归/嵌套/otherwise/停用调用，保留普通文本及参数映射；无效/重复/不存在失败事务，副本深复制与自调用重定向，100 个上限，删除外部引用保护与自身递归可删除，实际运行和配置往返；界面覆盖主程序禁用、取消、重名提示、选择范围更新、复制名称、副本和删除确认、撤销/重做。证据：`artifacts/build-0.26.0.txt`、`core-subprogram-results.txt`、`subprogram-windows-results.txt`。首次完整测试核心组失败，旧验证实例占用测试热键；核实路径和配置关闭 PID 52968 后，核心 46 项与完整套件通过，首轮记录保留于 `build-0.26.0-first.txt`。

发行目录清除 Qt 开发变量、仅 Windows PATH 后冷启动及已有实例调用通过，首次 0.969 秒、后续 0.203 秒。实际菜单把 child 改为 childRenamed，再创建 childRenamed_副本，配置中的调用目标随改名更新；之后两次调用 0.203/0.234 秒均返回 `count=4 / 中文`，PID 50372 保持不变。副本未改变原调用方。证据：`artifacts/verify-subprogram-management.py`、`subprogram-release-results.json`、`release-0.26.0.json`、`release-0.26.0-subprogram-ui.txt`。UI 索引点击有缓存/遮挡偏移，程序范围与菜单改用刷新截图坐标；第一次双击调用行打开参数，Esc 取消后从范围栏切换，未假定双击完成范围跳转。

EXE FileVersion/ProductVersion 和 --version 均为 0.26.0。ZIP 13,326,231 字节，SHA256 `10BEB863982C227B67A5AEBC8BE72032AF5CFB7BF569170E6FAE674DE1C04B5C`。windeployqt 的中文路径翻译警告仍存在，实际中文显示和独立部署运行通过。本地原版精确改名/副本/删除语义未实测，公共/网络子程序、跨动作复制粘贴/导入、清理及完整列表 UI 待补，规则见 `reference/subprogram-management.md`。完整对齐目标继续。

# 0.25.0：步骤后续延迟（2026-12-18）

Release 构建、部署、打包和 CTest 4/4 通过；Windows 原生编辑器专项 4 项通过（含初始化/清理）。新增配置往返/旧字段缺省/非法类型与范围事务、叶步骤和等待累加、If/Group/Repeat/Each/Call 完成边界、空分支/零次循环/空调用、错误恢复、脚本异步完成、单步调试、取消后重跑、Break/Continue/Return、停用步骤、悬停行/细滚轮/范围钳制、参数窗取消与撤销/重做。证据：`artifacts/build-0.25.0.txt`、`workflow-delay-results.txt`、`ui-delay-first.txt`、`delay-windows-results.txt`、`editor-delay-windows.png`、`editor-delay-offscreen.png`。首轮测试有两处数据问题：变量解析失败在 progress 前发生，修正计时记录索引；列表默认值需 json: 前缀，修正后全套通过，失败记录保留。

实际发行目录清空 Qt 开发变量且仅 Windows PATH，冷启动 1.266 秒、已有实例 0.640 秒，均返回 `count=4 / 中文`。配置包含 450 ms 总等待；停用步骤的 60000 ms 延迟被跳过。在实际参数窗口用 Up 将子程序后延迟由 150 改为 200 ms，Enter 提交自动保存；配置及摘要同步变更，之后两次调用 0.703/0.688 秒返回相同结果，PID 52968 保持不变。证据：`artifacts/verify-editor-delay.py`、`delay-release-results.json`、`release-0.25.0.json`、`release-0.25.0-delay-ui.txt`。元素操作曾落在原版置顶面板下，刷新后从未遮挡的模块名打开参数；set_value 缓存不可用，改用已聚焦 spinbox 的 Up/Enter 验证成功。原版面板仍覆盖部分区域且未出现在 sky 窗口列表，原版具体增量和像素对照未执行。

命令行 --version 原先仍为 0.22.0，本轮同步为 0.25.0；EXE FileVersion/ProductVersion 同为 0.25.0。包 `dist/ActionPanel-0.25.0-win-x64.zip`，13,320,676 字节，SHA256 `90F8D9B9F89C2D500F34AE25EBCFDE7048C98DBAE6AC36D852552575B4377824`。部署继续出现已知 windeployqt 中文路径翻译警告，发行目录实际运行通过。行为界限见 `reference/editor-delay.md`，完整对齐继续。

# 0.24.0：步骤和变量引用高亮（2026-12-18）

Release 构建、部署、打包及 CTest 4/4 通过；Windows 平台高亮专项 3 项通过（含初始化/清理）。覆盖相同模块、变量输入/输出、表达式/常量边界、嵌套/停用步骤、H 键开关、两类右键入口、作用域/动作切换、运行时刷新、删除变量与撤销恢复，不产生配置修改或撤销记录。像素检查要求实际渲染出现黄色高亮，避免只验证数据角色。证据：`artifacts/build-0.24.0.txt`、`highlight-windows-results.txt`、`editor-highlight-windows.png`、`editor-highlight-offscreen.png`、`workflow-highlight-results.txt`。

实际发行目录清空 Qt 开发变量且仅 Windows PATH，冷启动和 UI 操作后均返回 `count=4 / 中文`，PID 49540 不变。中文输入法状态下，点击 ntotal 行后按 h 显示“变量 ntotal：3 个步骤”，三个步骤呈黄色，停用步骤计入；再次 h 清除。撤销按钮保持禁用，前后配置 SHA256 均为 `95259b1f2cedb78810ea294eee803fe1da957fde5b3c7da4a7e9314da80271b7`。证据：`artifacts/verify-editor-highlight.py`、`highlight-release-results.json`、`release-0.24.0-variable-ui.txt`、`release-0.24.0-clear-ui.txt`。

验证过程中修正三项问题：离屏右键菜单关闭后测试窗口失活，加入激活检查；步骤项边框样式遮住背景角色，移除该边框并加入像素断言；变量单元格仍带可编辑标记导致中文输入法截获 h，清除单元格可编辑标记，真实按键复测通过。仅设置 WA_InputMethodEnabled=false 未解决，未保留该做法。初始模块快捷键显示两项匹配、变量右键显示三项匹配；初始包已由修正后同版本包替换。

EXE FileVersion/ProductVersion 为 0.24.0。最终包 `dist/ActionPanel-0.24.0-win-x64.zip`，13,317,843 字节，SHA256 `B612024A9080993A49E96511CE34E8678C4C9F74B6D76D6A7194DBB7F2F19823`。原版面板仍置顶覆盖部分窗口，原版颜色/开关细节和完整界面对照未执行；未计入完成。实现范围见 `reference/editor-highlight.md`。完整对齐目标继续。

# 0.23.0：变量改名与作用域引用更新（2026-12-18）

Release 构建、部署、打包和 CTest 4/4 通过。新增工作流专项 4 项、界面专项 3 项、Windows 平台界面专项 3 项通过（含初始化/清理）。覆盖主程序与子程序作用域隔离、调用映射键/值、递归、嵌套/停用步骤、数据模块字段、中文名、表达式标识符/成员/字符串/指数、冲突拒绝与配置往返，取消、重复名拦截和一次撤销/重做。证据：`artifacts/workflow-rename-first.txt`、`ui-rename-first.txt`、`rename-windows-results.txt`、`build/Testing/Temporary/LastTest.log`。后两项保留字限制加入后通过全套 CTest 和 Windows 专项。

发行目录清空 Qt 开发环境且仅 Windows PATH，冷启动动作返回 `count=4 / 中文`（1.250 秒）；实际界面编辑已有变量，将主程序 n 改为 ntotal，步骤文本和子程序调用映射同步更新，子程序同名局部 n 保留；之后外部调用 0.187 秒返回相同结果，PID 45952 保持不变。配置、回执与界面证据：`artifacts/verify-variable-rename.py`、`rename-release-results.json`、`release-0.23.0.json`、`release-0.23.0-ui.txt`。首次脚本误用页面字段 actionIds 导致 KeyError，在执行启动前改为实际 slots 字段；UI 的索引 set_value 缓存不可用，刷新后以键盘输入，Ctrl+A 未生效使实际名称成为 ntotal，已按保存值核验。

原版仍置顶覆盖部分窗口，本地原版改名语义和像素对齐未执行，未计入完成。动态拼接、二次插值和外部参数键未自动改写；说明见 `reference/variable-rename.md`。EXE FileVersion/ProductVersion 均为 0.23.0。包 `dist/ActionPanel-0.23.0-win-x64.zip`，13,314,784 字节，SHA256 `8D0910786E787BFA5135C0482E9DE437F3D368E42EEA16714D78F226F7B329B6`。完整对齐目标继续。

# 0.22.0：步骤组忽略错误（2026-12-18）

Release 构建、部署、打包与 CTest 4/4 通过。核心 46 项、工作流 23 项、界面 42 项、Windows 参数窗专项 5 项通过（含初始化/清理）。覆盖组内错误跳过剩余步骤、保留已完成变量写入、缺省关闭、嵌套最近组、循环设置失败、子程序输出/上下文恢复、继续调用优先级、默认返回不穿过调用边界、显式全动作停止、用户取消、脚本异步失败后运行下一脚本、调试暂停、配置往返及界面取消/撤销/重做。首次核心回归有两项热键注册失败，确认是本轮 0.21 验证进程占用 F24；核实进程路径和配置后关闭，重跑全套通过。证据：`artifacts/core-group-first-results.txt`、`core-group-results.txt`、`workflow-group-results.txt`、`ui-group-results.txt`、`group-windows-results.txt`。

清除 Qt 开发变量、仅 Windows PATH，发行目录真实进程冷启动及后续 8 次调用通过。首次 0.937 秒成功，已有实例调用 0.172–0.360 秒；运行/标记错误/默认停止/嵌套/脚本/子程序失败均正确恢复，关闭忽略和显式停止返回退出码 4。重复首项结果一致，后台 PID 56828 不变。EXE 文件和产品版本均为 0.22.0。证据：`artifacts/verify-group-errors.py`、`group-errors-0.22.0-results.json`、`release-0.22.0.json` 和 activity.log 的 04:06:59–04:07:01 记录。

发行版实际步骤组参数窗中“忽略错误”可见且勾选，可访问性 ID 为 `groupIgnoreErrors`；Esc 取消后撤销/重做仍禁用。证据：`artifacts/release-0.22.0-ui.txt`。原版置顶面板仍覆盖部分窗口；未认定像素对齐。界面选择期间索引点击未选中预期行，并触发测试配置的排序；滚动后改用截图坐标准确选择，影响仅限 release 测试配置。

官方来源及实现边界见 `reference/group.md`；组的多线程、WaitAny、调试输出开关，以及跨调用边界的本地原版细节仍待补齐/核验。包：`dist/ActionPanel-0.22.0-win-x64.zip`，13,308,231 字节，SHA256 `51FF9A830EE52566A7B97E60DFCCADD544C466D00050C48A50ABD9A0ACA40F6F`。完整对齐目标继续。

# 0.21.0：子程序失败策略与冷启动回执修复（2026-12-18）

Release 构建、部署、打包和 CTest 4/4 通过。工作流 20 项、界面 41 项、Windows 专项 4 项通过（含初始化/清理）。覆盖缺省终止、失败继续、输入解析/输出转换、循环和脚本异步失败、最近可恢复的嵌套调用、失败输出隔离、取消/显式停止整个动作、调试上下文恢复、配置往返及参数窗取消/撤销/重做。证据：`artifacts/workflow-call-failure-results.txt`、`ui-call-failure-results.txt`、`call-failure-windows-results.txt`。新增 UI 测试曾因撤销/重做后的选中项变化留下延迟回调，导致下一项旧测试崩溃；定时器绑定设计器生命周期并恢复当前项后，全套通过。

发行版冷启动验证首次失败，返回退出码 3“等待实例回执超时”，已有实例调用成功。独立配置按 ID 调用同样复现：冷启动 6.157 秒失败、热调用 0.172 秒成功。新增回归测试确认不存在的本地服务等待了 5998ms；原因是 Windows 的同步连接错误在事件循环启动前触发，quit 后仍调用 exec。加入已结束状态判断后，启动失败即时返回并允许原有连接重试；已提交的动作仍不自动重试。IPC 专项 5 项通过，含分片、等待、超时及断连；证据：`cold-diagnostic-before.json`、`ipc-startup-before.txt`、`ipc-startup-after.txt`。

修复后清除 Qt 开发变量、仅 Windows PATH，发行目录真实进程冷启动和后续 8 次调用全部通过。标记出错/运行错误/脚本错误/嵌套错误/输出转换错误均按开关继续；缺省失败与显式全动作停止返回退出码 4；成功输出正确复制。重复首项无状态残留，后台 PID 57324 保持不变。证据：`artifacts/verify-call-failure.py`、`call-failure-0.21.0-results.json`、`release-0.21.0.json`，以及 activity.log 的 03:58:59–03:59:01 记录。EXE 文件和产品版本均为 0.21.0。

通过实际发行版界面打开“子程序 标记出错继续”的调用步骤，可访问性树读到 `callStopOnError`“失败后停止”和 value→result 输出映射。Esc 取消后撤销/重做仍禁用，未提交修改。证据：`artifacts/release-0.21.0-ui.txt`。

包：`dist/ActionPanel-0.21.0-win-x64.zip`，13,306,780 字节，SHA256 `07350B918BF88AC99993EECFC236C80391C460124CF5F5D69C72D5FB5814FE9D`。原版失败输出细节、忽略错误步骤组和完整界面仍待对照/补齐，完整目标继续。

# 0.20.0：停止整个调用链与标记出错（2026-12-18）

Release 构建、部署、打包和 CTest 4/4 通过。核心 45 项、数据模块 38 项通过；工作流 17 项、界面 40 项、Windows 专项 4 项通过（含初始化/清理）。证据：`artifacts/workflow-stop-options-results.txt`、`ui-stop-options-results.txt`、`stop-options-windows-results.txt`。覆盖嵌套停止整个动作、默认子程序返回、主程序上下文恢复、错误消息/空消息、非法参数、配置往返、取消与撤销/重做。

发行目录真实进程调用通过：嵌套子程序停止调用链并返回中文文本，显式标记出错返回结果和退出码 4；冷启动/已有实例传参、运行错误、一秒等待超时后继续、忙碌拒绝、晚到回调隔离、非法等待参数和旧受理回执均通过。后台 PID 45576 保持稳定，Responding=True，版本 0.20.0。证据：`artifacts/verify-stop-options.py`、`stop-options-0.20.0-results.json`、`release-0.20.0.json`，以及 activity.log 的 03:43:30–35 记录。

实际组合动作窗口打开“标记出错验证”的停止步骤，可访问性树读到 `returnOperation` 操作类型、`returnMarkError` 标记为出错、返回值输入。保存文本 `artifacts/release-0.20.0-ui.txt`。按索引取消曾返回缓存元素不可用，刷新后按 Esc 关闭成功，撤销按钮保持禁用；未提交修改。原版面板遮挡仍存在，未据此认定像素对齐。

包：`dist/ActionPanel-0.20.0-win-x64.zip`，13,304,315 字节，SHA256 `D10DEB52C8F1251AD54FC3A0A3F8488511AC743B8991A6D85A67A53ED05F0481`。忽略错误步骤组、调用方失败后停止开关与完整界面仍待补，完整对齐继续。

# 0.19.0：外部动作完成状态与返回值（2026-12-18）

Release 构建、部署、打包和 CTest 4/4 通过。核心 45 项、工作流 16 项、界面 39 项、Windows 专项 5 项通过（含初始化/清理）。证据：`artifacts/core-external-return-results.txt`、`workflow-external-return-results.txt`、`ui-external-return-results.txt`、`external-return-windows-results.txt`。覆盖异步完成、Unicode 返回、超时后晚到回调、调用方断连、超限回执、忙碌不覆盖回调、运行失败与取消只回调一次、子程序返回隔离与新运行清空结果。

清除 Qt 开发变量、仅 Windows PATH，通过发行目录实际执行冷启动和已有实例调用。原始中文/加号/百分号/空格/换行返回一致；QueryString 类型参数正确。执行失败返回退出码 4；等待一秒超时返回 5，动作仍忙碌直到正常结束；后续动作结果不受晚到回调影响。非法等待参数返回 2，未指定等待仍只返回受理状态。后台 PID 45936 始终不变、Responding=True、版本 0.19.0。首次验证脚本使用空面板热键被配置校验拒绝，已将脚本修正为有效组合后重跑通过；未改动配置约束。

证据：`artifacts/verify-external-results.py`、`external-results-0.19.0-results.json`、`release-0.19.0.json`，以及 activity.log 的 03:38:39–43 记录。

包：`dist/ActionPanel-0.19.0-win-x64.zip`，13,302,058 字节，SHA256 `A185F0A9172894DA8A993B6C6F465EE390A4D3F3886C36F851C4D52C77F32734`。URI、原版 -c/-cN 别名、外部调试与完整界面仍待补，完整对齐继续。

# 0.18.0：外部动作启动与实例转发（2026-12-18）

Release 构建、部署、打包与 CTest 4/4 通过。核心 44 项、界面 38 项、Windows 专项 5 项通过（含初始化/清理）。证据：`artifacts/core-external-results.txt`、`ui-external-results.txt`、`external-windows-results.txt`。覆盖 ID 优先/唯一名称/歧义、编解码事务、分片传输、无效/超长请求、通信超时、重复监听、参数预校验、忙碌/保存失败拒绝和旧快捷键分发回归。

清除 Qt 开发变量、只保留 Windows PATH，在独立发行目录执行真实进程调用：冷启动中文含空格名称、已有实例 ID 与 QueryString、长中文 JSON、原始空格/换行保留均成功；忙碌、重名、未知动作、错误整数参数返回退出码 2。调用进程正常退出，后台 PID 54684 保持不变，Responding=True，版本 0.18.0；输出文件 23,079 字节内容与预期一致。实际验证发现并修复后台继承输出句柄导致调用方不退出的问题；Windows 创建后台进程时关闭句柄继承。冷启动读取失败改为返回错误。设置唤起通过，新窗口控件记录已保存。

证据：`artifacts/verify-external-launch.py`、`external-launch-0.18.0-results.json`、`release-0.18.0.json`、`external-output-0.18.0.txt`、`release-0.18.0-ui.txt`，以及 activity.log 的 03:28:38–41 START/RUN/EXTERNAL_ACCEPT/EXTERNAL_REJECT/OK。

包：`dist/ActionPanel-0.18.0-win-x64.zip`，13,297,596 字节，SHA256 `6312E673D2570238378F9E9E44AFA994B61194B8E8B60D7F3B0045E3BDCDBD9B`。回执只表示受理；URI、等待动作返回值、外部调试和完整界面仍待补。原版置顶面板仍遮挡本程序截图，不能据此声明像素对齐；完整目标继续。

# 0.17.0：同一动作多组快捷键（2026-12-18）

Release 构建、打包及 CTest 4/4 通过。核心 42 项、界面 37 项、Windows 专项 5 项通过（含初始化/清理）。证据：`artifacts/core-multiple-hotkeys-results.txt`、`ui-multiple-hotkeys-results.txt`、`multiple-hotkeys-windows-results.txt`。

覆盖旧配置缺省、多组往返、稳定标识与字段类型/长度/数量拒绝；新增/删除/逐字段草稿在外部更新后保留，重复组合、系统冲突、独占文件锁保存失败恢复原注册；单组范围外释放、触发再次检查、等待选项与不同参数分发；删除释放组合，动作副本清除所有组合。

发行版清除 Qt 环境、仅 Windows PATH 启动，PID 58188、Responding=True、文件版本 0.17.0。实际界面添加第二组 Ctrl+Alt+F10、独立参数 SECOND 并应用，JSON 保留主组 F8/FIRST。专用记事本依次触发，保存输出 `ActionPanel 0.17.0: [FIRST][SECOND]`；03:09:39 和 03:10:10 日志均含 HOTKEY_WAIT/ACTION_HOTKEY/RUN/OK。证据：`artifacts/release-0.17.0-ui.txt`、`release-0.17.0.json`、`hotkey-target-0.17.0.txt/.jpg`。

包：`dist/ActionPanel-0.17.0-win-x64.zip`，13,286,194 字节，SHA256 `BC61E11FA95AAD7AC69D764A218D3D9F0DF8407454558535A4073499830FD7F3`。完整原版快捷键对话框、按 ID/唯一名目标配置、进程拾取、外部入口参数仍待补；完整对齐目标继续。

# 0.16.0：动作快捷键参数（2026-12-18）

Release 构建、打包和 CTest 4/4 通过。核心 41 项、界面 35 项、工作流 15 项，Windows 专项 4 项通过（含初始化/清理）。证据：`artifacts/core-parameters-results.txt`、`ui-parameters-results.txt`、`workflow-parameters-results.txt`、`parameters-windows-results.txt`。

覆盖原始文本和空格保留、中文/加号/百分号解码、QueryString 开关、原始及 URL 编码 JSON、列表类型、未知字段忽略、类型错误不执行且不覆盖现有运行值、重复运行清空参数、局部调试保留当前值。设置覆盖真实文件锁保存失败回退、外部编辑刷新保留参数草稿、搜索和长度拒绝；即时和等待抬键触发均将参数传入，普通运行传空文本。

发行版清除 Qt 变量、仅 Windows PATH 启动，PID 57412、Responding=True，文件版本 0.16.0。实际设置界面输入 `write_to_vars=true&message=Hello+%E4%B8%96%E7%95%8C%2B` 并应用，读取 JSON 一致；专用记事本 Ctrl+Alt+F8 后插入原始参数及“变量=Hello 世界+”，保存成功。日志 02:53:54–55 记录 HOTKEY_WAIT/ACTION_HOTKEY/RUN/OK。证据：`artifacts/release-0.16.0-ui.txt`、`release-0.16.0.json`、`hotkey-target-0.16.0.txt`、`hotkey-target-0.16.0.jpg`。

包：`dist/ActionPanel-0.16.0-win-x64.zip`，13,268,111 字节，SHA256 `F2F617E6F603330355C48BC4B720716FAD0512DA9367732D3C078A01E4C42997`。多组合、外部/其他触发入口参数、子程序自动参数变量与完整原版界面待补；目标继续。

# 0.15.0：等待抬键与面板快捷键入口（2026-12-18）

Release 构建、部署与 CTest 4/4 通过；核心 40 项、界面 34 项，Windows 专项 4 项通过（含初始化/清理）。证据：`artifacts/core-hotkey-release-results.txt`、`ui-hotkey-release-results.txt`、`hotkey-release-windows-results.txt`。注入抬键状态验证异步等待、替换待执行项、取消和只执行一次；验证旧配置缺省、非法布尔字段拒绝、勾选持久化，以及面板右键菜单定位指定动作。

独立发行版清除 Qt 变量、仅 Windows PATH 启动，PID 53324、Responding=True。实际界面勾选“日报模板”的等待抬键并应用，JSON 中 hotkeyWaitForRelease=true；专用记事本文档按 Ctrl+Alt+F8 后模板插入并保存。活动日志 02:38:57 记录 HOTKEY_WAIT → ACTION_HOTKEY → RUN → OK。证据：`artifacts/release-0.15.0-ui.txt`、`release-0.15.0.json`、`hotkey-target-0.15.0.txt`、`hotkey-target-0.15.0.jpg`。持续物理按住修饰键、实际按住期间切换窗口未执行；相应等待/取消行为由注入状态测试覆盖。

包：`dist/ActionPanel-0.15.0-win-x64.zip`，13,260,427 字节，SHA256 `F83677BFA06817B3D47AA2828215C5E30476043EB5C6FEFD82E50F13DCA25BD6`。多组合、动作参数与原版完整界面待补，1:1 目标继续。

# 0.14.0：统一动作快捷键管理与进程范围（2026-12-18）

Release 构建、部署与 CTest 4/4 通过；核心 39 项、界面 33 项，Windows 专项 5 项通过（含初始化/清理）。证据：`artifacts/core-scope-results.txt`、`ui-scope-results.txt`、`unified-hotkeys-windows-results.txt`。

统一管理页可按动作/ID/组合/进程搜索，编辑组合和黑白名单、清除绑定，显示已保存配置的注册状态。白名单优先；进程名称忽略大小写和 .exe 后缀。前台进程每 50ms 刷新，范围外注销，触发时再次校验；冲突显示错误并重试。覆盖旧字段缺省、无效配置事务拒绝、系统组合释放/恢复、独占文件锁导致保存失败回退、重复组合、外部编辑刷新保留未提交外观及进程草稿、删除动作刷新。

独立发行版清除 Qt 变量且仅 Windows PATH 启动，PID 48556、Responding=True。通过真实 UI 为“日报模板”同时设置白名单 notepad.exe 和黑名单 notepad，保存后 JSON 一致，设置窗口前台状态为“进程范围外”。在该窗口按 Ctrl+Alt+F8，活动日志无运行记录；专用记事本文档聚焦后按相同组合，模板插入并成功保存，日志 02:28:22 记录 ACTION_HOTKEY/RUN/OK，验证白名单优先及前台目标捕获。证据：`artifacts/release-0.14.0-ui.txt`、`release-0.14.0.json`、`hotkey-target-0.14.0.txt`、`hotkey-target-0.14.0.jpg`、`activity.log`。

包：`dist/ActionPanel-0.14.0-win-x64.zip`，13,256,750 字节，SHA256 `1510F08F876F6C5857D898D386177EB664EF87C9F73A77B6824BF148497FE015`。轮询切换有短暂延迟；每动作多组合、动作参数、等待抬键和原版完整界面仍待实现。目标继续，尚未达到 1:1。

# ActionPanel 验证记录

## 0.13.0：动作独立全局快捷键（2026-12-18）

Release 构建、部署与 CTest 4/4 通过；核心 38 项、界面 32 项、Windows 专项 5 项通过（含初始化/清理）。证据：`artifacts/core-hotkeys-results.txt`、`ui-hotkeys-results.txt`、`hotkeys-windows-results.txt`。

两种编辑器可应用/清除动作快捷键，v4 可选字段 hotkey 缺省为空；无效类型/语法事务拒绝。注册采用独立 ID，按组合复用以支持交换绑定；新增组合全部成功后才注销旧组合。覆盖重复/系统冲突、部分注册回退、清除/删除注销、编辑器忙碌禁用与组合动作撤销重做。真实独占文件锁验证保存失败后文档和原热键仍有效，新组合已释放。

发行版清除 Qt 环境、仅 Windows PATH 启动，PID 54984、Responding=True。实际 UI 把“记事本”快捷键由 Ctrl+Alt+F8 改为 F9，读取 JSON 确认保存；通过真实键盘输入 Ctrl+Alt+F9 运行后记事本出现，日志记录 ACTION_HOTKEY / RUN / OK。再为“日报模板”设置 Ctrl+Alt+F8，在专用记事本测试文档中触发，文本成功插入并保存，读取文件与模板一致，验证本次外部前台窗口捕获。证据：`artifacts/release-0.13.0-ui.txt`、`release-0.13.0.json`、`hotkey-target-0.13.0.txt`、`hotkey-target-0.13.0.jpg` 及 activity.log 对应记录。

发布包：`dist/ActionPanel-0.13.0-win-x64.zip`，13,240,314 字节，SHA256 `0827D0EE7C19BD524FA038BB0C81684F28080B4163DC5507C1F9E19267170F49`。当前每动作一个组合；进程黑白名单、统一管理、参数、额外等待抬键选项和原版完整界面尚未对齐。尚未达到 1:1。

## 0.12.0：悬停放大与系统玻璃背景（2026-12-18）

Release 构建、部署与 CTest 4/4 通过；核心 35 项、界面 30 项、Windows 专项 6 项通过（含初始化/清理）。证据：`artifacts/core-effects-results.txt`、`ui-effects-results.txt`、`effects-windows-results.txt`、`hover-zoom-windows.png`。

悬停预览放大 12%，保持原按钮布局和命中区域，预览本身不接收鼠标、不抢焦点。覆盖点击/空格执行、移开、禁用与恢复、搜索、重建/关闭清理；原有拖动交换及悬停颜色回归通过。一次 Windows 测试发现禁用后恢复的预览未及时刷新，修正为启用/尺寸变化后重新检查；原有悬停测试改为钉住，避免桌面焦点变化导致假失败，最终专项全部通过。

玻璃背景使用 Windows 11 22H2+ 的 DWM transient backdrop。实际桌面检查发现直接在 Qt 分层窗口设置 DWM 属性虽返回成功，仍透出清晰文字；改为独立、非激活的 Win32 背景层置于面板正下方。测试确认原生背景不是 WS_EX_LAYERED、含 WS_EX_NOACTIVATE，DWM 属性开启为 3、关闭为 1，位置和面板一致，钉住切换后保持正确层次，关闭设置或隐藏面板销毁原生窗口。系统不支持时保留普通透明背景。

独立发行版在清除 Qt 环境变量、仅 Windows PATH 后运行，最终 PID 11448、Responding=True。实际设置窗口关闭玻璃并应用后，读取 JSON 确认 false；再次开启并保存确认 true，hoverZoom=true。修正后的桌面截图中，面板下方的设置文字不再清晰透出。证据：`artifacts/release-0.12.0-ui.txt`、`release-0.12.0.json`、`glass-release-0.12.0.png`。截图只能证明当前环境的合成显示，不代表原版材质/倍率/动画已经对齐；多屏 DPI、不同系统主题仍待验收。

发布包：`dist/ActionPanel-0.12.0-win-x64.zip`，13,230,434 字节，SHA256 `E738B1B9DF2B9091A77AA862534AAD799FCD2ACC73383AEBFAAEF7ADAA16AE2C`。尚未完成 1:1；完整差异见 `ALIGNMENT.md`。

## 0.11.0：图片与程序图标（2026-12-18）

Release 构建及 CTest 4/4 通过。核心 35 项、界面 28 项、最终 Windows 图标/编辑器专项 6 项全部通过（包括初始化/清理）；证据：`artifacts/core-icons-results.txt`、`ui-icons-results.txt`、`icons-windows-results.txt`、`icons-windows.png`。

本地透明 PNG、SVG、EXE/DLL 首个资源图标已实际读取。覆盖中文路径、透明像素、等比缩放、失效/损坏/超限文件、面板绘制、有图片时隐藏名称、符号回退、程序图标按钮、组合动作撤销/重做和运行中禁用编辑。`iconFile` 为可选 v4 字段，验证旧配置缺省、往返以及错误类型拒绝后原文档不变。图标缓存按路径/大小/修改时间区分，总量 16 MB。

截图发现新增图标区挤压原有参数控件，已改为可滚动编辑区；1040×760 下参数控件保持最小高度并可滚动到达，Windows 专项通过。图标仍按路径引用，文件迁移、图标库、绘制/裁剪、多资源选择尚未实现。

独立发行版在清除 Qt 环境变量、仅 Windows PATH 后启动，PID 53484，Responding=True；部署目录含 Qt6Svg.dll。实际界面将 `artifacts/icon-demo.svg` 设为“日报模板”图标，读取独立配置确认保存；选择“记事本”并点击“使用程序图标”，预览显示图片，配置写入 `C:/Windows/System32/notepad.exe`。再打开面板，截图中可观察到 SVG 与记事本图片。界面文本证据：`artifacts/release-0.11.0-ui.txt`，配置：`artifacts/release-0.11.0.json`。

发布包：`dist/ActionPanel-0.11.0-win-x64.zip`，13,225,619 字节，SHA256 `B179CF7ACB6CA4CE63862AAFB903AC66F7185FF2A30ED5DE56A569DF4D1A053E`。主面板、设置、编辑器与完整功能仍未达到 1:1；差异继续按 `ALIGNMENT.md` 追踪。

## 0.10.0：本地背景图片与双字体（2026-12-18）

Release 编译及 CTest 4/4 通过。核心 34 项、界面 27 项、Windows 专项 9 项全部通过（包括初始化/清理）；证据为 `artifacts/core-background-results.txt`、`ui-background-results.txt`、`background-windows-results.txt`。

新增本地背景图选择/清除、图片透明度、双字体回退和图标阴影。实际 PNG 渲染验证图片→背景色→按钮的合成颜色和 alpha；缺失/损坏图片回退、无效新图片阻止应用、3000 像素图片缩至 2048、清除与恢复均有覆盖。两个字体都留空可保存，显示使用应用默认字体。

独立发行版清除 Qt 环境变量、仅 Windows PATH 后直接启动，PID 49768，Responding=True。设置界面填写本地 PNG，透明度 45%，点击应用显示“设置已保存并应用”，读取 `artifacts/release-0.10.0.json` 确认落盘；随后清空图片并还原 100%，关闭后读取确认保存。界面证据：`artifacts/release-0.10.0-ui.txt`。隐藏启动命令曾被自动审批策略拦截，已改为直接启动完成核验。

发布包：`dist/ActionPanel-0.10.0-win-x64.zip`，12,930,574 字节，SHA256 `FCA0A296E9F8F0B50E269DFEEAFCB7DE76CDA772332AC95ADBD8A36CAC5A36DC`。尚未完成毛玻璃、悬停放大、完整图标编辑和其余功能对齐；当前不是 1:1 完成版。

## 0.9.0：间距、圆角、字体与悬停色（2026-12-18）

Release 编译及 CTest 4/4 通过。核心 34 项、界面 26 项、Windows 专项 9 项全部通过（包括初始化/清理）；证据为 `artifacts/core-appearance-results.txt`、`ui-appearance-results.txt`、`appearance-windows-results.txt`。

新增按钮间距、面板边框宽度、按钮圆角、名称字体/字重、独立图标/工具栏文字色，以及动作/空槽悬停色。参数作为 v4 可选字段持久化，旧配置沿用默认值。测试验证间距 5、边框 6 时面板 331×653，28 格与底栏完整；圆角外透出底色，悬停像素按指定颜色绘制；带间距搜索保留第四列。

无界面字体列表不包含 Arial 的情况已复现并修正：保存填写的字体名称，渲染按系统回退，避免保存时替换配置。Windows 悬停检查把测试窗口放到左侧，避开原版置顶面板，并等待实际鼠标进入事件；不把被遮挡造成的未进入判为渲染失败。

独立发行版清除 Qt 环境变量、仅 Windows PATH 后启动，PID 53516，Responding=True。通过设置界面输入间距 3、圆角 10，应用后读取 `artifacts/release-0.9.0.json` 确认保存；随后还原 0/0 并关闭，读取确认关闭保存生效。界面记录：`artifacts/release-0.9.0-ui.txt`。

发布包：`dist/ActionPanel-0.9.0-win-x64.zip`，12,925,728 字节，SHA256 `C30311F67140B19D85210B2461390CB2225F5677BC73DE42AAC8824D77036833`。背景图片、双字体、模糊等外观项与其余完整功能继续推进，尚未完成 1:1。

## 0.8.0：28 槽与分层外观（2026-12-18）

Release 编译和 CTest 4/4 通过。导出结果：核心 34 项、界面 25 项、Windows 面板/设置专项 8 项，均 0 failed（包括初始化/清理）。证据：`artifacts/core-layout-results.txt`、`ui-layout-results.txt`、`layout-windows-results.txt`。

- 本地 Quicker 的 `PopupWindow` IL 确认全局 3×4、上下文 4×4；已将下方区域修正为 16 槽，总计 28 槽。对照来源、方法 RVA 和复现命令见 `reference/local-ui-evidence.md`。
- 默认面板 308×620，腰栏容纳两区分页点，底栏提供场景入口；动作、空槽和工具栏支持带透明度的独立颜色。合成像素、底栏位置和第 16 个上下文槽的运行信号已验证。
- 格式升级为 v4，旧版 12 槽补齐至 16 槽；v1/v2/v3 首次保存前保留原始字节。全局自动放置只使用前 12 槽。
- 搜索结果按滚动视口宽度排列，结果较多时第四列保持可见。

发行目录在清除 Qt 环境变量、仅 Windows PATH 下实际启动，PID 46816。设置界面输入 `#80ffffff` 并点击“应用设置”，显示“设置已保存并应用”；读取独立配置确认 v3→v4，两页均为 16 槽。`.v3.bak` 与 `examples/workflow-demo.json` 的 SHA256 同为 `D0DBF29BDC733CEB771AFE99B7A17B886D15E2D4C30190AEBA7EFEE157A334A6`。随后输入 `#ffffff`，切换“关于”触发保存，配置已恢复；关于页实际显示 `ActionPanel 0.8.0`。界面记录：`artifacts/release-0.8.0-ui.txt`。

发布物：`dist/ActionPanel/ActionPanel.exe`；`dist/ActionPanel-0.8.0-win-x64.zip`，12,920,317 字节，SHA256 `AD6B8708AC5BE3F8D3C9266C2C348C68E0F02F7BB03EC862094FBBFB9EAB9149`。

原版主面板持续显示在截图中，但未出现在工具窗口枚举内，设置/编辑器尚未采集。当前按钮间距、字体选择、圆角、图片、模糊和完整功能仍有差异，未完成 1:1。`windeployqt` 中文 SDK 路径翻译警告仍存在；独立目录启动已核验。

## 0.7.0：分类设置与面板外观（2026-12-18）

Release 编译与 CTest 四组通过。导出结果：核心 32 项、界面 23 项、Windows 设置/面板专项 6 项，均 0 failed（包括初始化/清理）。

- 设置窗口提供分类、页搜索、滚轮切分类、切页/关闭保存、帮助和应用；支持中键/Ctrl/热键、键盘跟随鼠标及实际数据目录入口。
- 外观项包含按钮宽高、字号、背景/文字色、不透明度、长名称缩小、有图标隐藏名称和仅恢复默认外观。旧 v3 未包含这些可选字段时按默认值读取。
- 90×84 按钮得到 376×592 面板，24 槽位不越界，运行状态下取消按钮可见；无效颜色阻止切页和关闭。
- 使用 Win32 独占文件锁制造真实保存失败，验证配置内容和面板不变，旧热键仍占用、新热键已释放；解除锁后应用成功。并非只使用模拟回调。
- 增加 `--settings` 直达设置，也通过单实例通道支持唤起已有设置窗口。

证据：`artifacts/core-settings-results.txt`、`ui-settings-results.txt`、`settings-windows-results.txt`、`settings-windows.png`。

发布目录清除 Qt 环境变量、仅 Windows PATH 后启动 PID 47560。实际设置宽 90、高 84，点击维护分类后提示“设置已保存并应用”，读取 `artifacts/release-0.7.0.json` 确认落盘；随后还原 76×70 并关闭窗口，读取确认还原值已保存。界面文字证据 `artifacts/release-0.7.0-ui.txt`。此前实例 PID 53420 的全局快捷键事件已记入日志，但工具未捕获其面板窗口，不将事件等同于面板完整交互验收。

本地 Quicker 主面板作为置顶遮挡窗口出现在 ActionPanel 截图中，已保存 `artifacts/quicker-pinned-reference.png` 与裁剪图 `quicker-panel-reference.png`。画面可确认灰色标题栏、白色四列三行动作区、腰栏分页点、空场景与底部状态栏；原版仍未在工具窗口枚举中返回，设置/编辑器没有完成本地采集。截图中面板约 308×623 像素，仅为该次捕获估计，不能当作跨 DPI 固定尺寸。

发布物：`dist/ActionPanel/ActionPanel.exe`；`dist/ActionPanel-0.7.0-win-x64.zip`，12,917,008 字节，SHA256 `52383FA60CEC4B8ED66F7FB3566F846661547E75F1AF6DF7D6DE90C61A6F6681`。

`windeployqt` 中文路径翻译警告仍存在；程序不依赖开发环境启动已验证。分层颜色、图片、字体选择、模糊、全部设置页和全量功能/像素对照仍未完成。

## 0.6.0：所选步骤运行与调试（2026-12-17）

Release 编译、CTest 四组通过。工作流 14 项、界面 21 项通过，Windows 局部运行专项 3 项通过（均包括初始化/清理）。

- 局部运行沿用当前变量，首次使用默认值；忽略未选中的草稿步骤和未调用子程序，实际调用的子程序保留并验证。
- 子程序内局部调试时保持局部变量范围，嵌套调用进入/返回后范围与值正确；错误值、无效范围、离开循环的 break 拒绝运行。
- 设计器 R/Shift+R 实际连接执行器；父子同时选中不重复运行，动作定义保持不变，结束后恢复树焦点，支持连续快捷操作。

证据：`artifacts/workflow-selection-results.txt`、`ui-selection-results.txt`、`selection-windows-results.txt`。

部署包在清除 Qt 环境变量、仅 Windows PATH 下直接启动，PID 47164。实际选择循环模块按 R 两次，sum 从 0→15→30，未执行后续复制步骤；Shift+R 在主程序/1 暂停，继续后 sum=45。日志三次 `RUN_SELECTION demo-loop (1 steps)` 均记录完成；界面证据 `artifacts/release-0.6.0-ui.txt`。测试使用独立配置 `artifacts/release-0.6.0.json`。

发布物：`dist/ActionPanel/ActionPanel.exe`；`dist/ActionPanel-0.6.0-win-x64.zip`，12,901,442 字节，SHA256 `ACB266F7B5F3DE81CB3111EAF2E8132C165EBC9394B252EA9A59A2813C373533`。

局部步骤的位置使用截取后的序号；断点、调用栈、从指定位置连续运行到末尾仍未实现。完整原版界面和其他功能对齐继续进行。

## 0.5.0：组合动作编辑交互（2026-12-17）

Release 编译和 CTest 四组通过。界面 20 项通过，新增四个界面用例覆盖主要编辑交互；Windows 专项 6 项通过（均包括初始化/清理）。

- 多选父步骤及其后代时只复制父步骤一次，保持嵌套结构和文档顺序；系统剪贴板在两个设计器之间复制。
- 多选剪切只发出一次变更，前方粘贴、完整结构撤销/重做、修改后重做清空、外部修改和切换动作清空旧历史。
- 批量上下移、连续步骤分组/解组、停用组解散后子步骤保持停用，非连续分组保持文档不变。
- 变量默认值和动作名称可撤销；运行期间阻止粘贴、删除和撤销。
- 多选步骤之间插入等待且不重复，Alt+点击停用，F2 展开/折叠或进入子程序，F6 调试和 Ctrl+F6 运行信号。

证据：`artifacts/ui-editor-results.txt`、`editor-windows-results.txt`、`editor-windows.png`。真实鼠标多选拖动另行核验；窗口间拖动按复制处理，不删除源步骤。

部署包清除 Qt 环境变量、仅 Windows PATH 后直接启动，PID 47436、Responding=True。实际打开组合动作窗口，Ctrl+G 将循环装入步骤组、Ctrl+Z 恢复、Ctrl+Y 重做，再撤销回原流程；工具栏状态与步骤树同步。Ctrl+F6 实际运行循环示例，i=5、sum=15，日志记录完成。界面记录：`artifacts/release-0.5.0-ui.txt`。首次以隐藏启动选项启动时窗口不可见，改为直接启动已验证；不将隐藏启动作为界面验收。

发布物：`dist/ActionPanel/ActionPanel.exe`；`dist/ActionPanel-0.5.0-win-x64.zip`，12,898,002 字节，SHA256 `338936A258D947AFA3D70ECF77C2DE2052B7FD9B318058748546DF11CBC93C29`。

本轮没有完成原版像素对照、所有模块、完整调试和辅助触发。步骤复制不自动补入变量/子程序；撤销历史仅在当前会话中保存最近 100 次，详见 README 和 ALIGNMENT。

## 0.4.0：数据模块（2026-12-17）

Release 编译及 CTest 四组全部通过。导出 QtTest 结果包括初始化和清理：核心 31 项、工作流 12 项、数据模块 **38 项**、界面 **16 项**，均 0 failed。Windows 专项 4 项通过。

- 按官方说明实现八类模块的参数窗；选择操作时仅显示相关参数，所有参数持久化在步骤中。
- 文本拆分/合并、普通/批量/正则替换、24 组文本处理输入输出，负序号和错误边界。
- 列表修改原变量，排序/筛选/去重等生成结果；负序号、自然排序、原输入不变均有验证。
- 词典类型保持、忽略大小写、缺失键成功标记、翻转、查询字符串编解码。
- 真实临时文件 UTF-8、UTF-8 BOM、UTF-16 LE/BE、GB18030 中文及 emoji 往返，BOM 自动读取；输入失败保留文件和变量值。
- 完整嵌套流程执行“拆分→去重→合并→写文件→读回→剪贴板”；JSON 往返保留模块参数。
- 发布示例增加列表整理动作，验证去重/自然排序/合并得到 `file2\r\nfile11`。

证据：`artifacts/data-module-results.txt`、`ui-data-results.txt`、`data-windows-results.txt`；`artifacts/data-modules-windows.png`。

发布包清除 Qt 开发环境变量、仅 Windows PATH 后实际启动 PID 55136，Responding=True。通过真实编辑器打开“列表整理”组合动作，点击“调试”在主程序/1 暂停，“单步”后 items 为 `["file11","file2","file2"]`，再点“继续”结束，items 为 `["file2","file11"]`。拆分参数窗实际打开核验。`artifacts/activity.log` 记录 `START 0.4.0`、`RUN demo-data` 和 `OK “列表整理”已完成`；最终 UI 文本保存至 `artifacts/release-0.4.0-ui.txt`。

发布物：`dist/ActionPanel/ActionPanel.exe`；`dist/ActionPanel-0.4.0-win-x64.zip`，12,881,767 字节，SHA256 `3D6E642179DAC42FE3535653B2C9AF4954FE989D24819825FE9DA82920C8CBE3`。

剩余：图片文件、金额中文转换、任意编码转换、拼音筛选、复杂对象共享引用、完整 .NET 正则语义均未完成。文本文件步骤当前同步执行，读取上限 64 MB。全部功能与界面仍未达到 1:1，详见 `ALIGNMENT.md`。

## 0.3.0：组合动作核心（2026-12-17）

实际执行 `scripts/build.ps1`，Release 编译、CTest 三组全部通过。导出结果包括初始化和清理：核心 **31 passed**、工作流 **12 passed**、界面 **15 passed**；Windows 平台专项 **5 passed**，均 0 failed。

- 七种变量、类型校验、插值/二次插值、表达式短路、动态参数解析后校验。
- 嵌套 if/else、repeat/each、中止条件、break/continue/return、禁用步骤、无限空循环响应取消。
- 子程序每次初始化、同名变量隔离、嵌套调用、输入输出映射、错误时恢复主程序上下文。
- 设计器模块投放、嵌套步骤复制保留修改、变量范围、参数对话框、调试暂停/单步/继续与变量显示。
- v1/v2 首次保存前按原始字节备份；v3 嵌套结构/变量/调用映射往返。
- `examples/workflow-demo.json` 两个动作均实际执行，剪贴板结果分别为 `1+2+3+4+5=15` 和 `返回值=14；主程序n=99`。

证据：`artifacts/core-workflow-results.txt`、`workflow-results.txt`、`ui-workflow-results.txt`、`workflow-windows-results.txt`；Windows 渲染截图 `artifacts/workflow-windows.png`。

表达式为已列语法子集，复杂对象按值传递；公共/网络子程序、断点、完整模块库未实现。offscreen 平台有字体/窗口提示，文字显示由 Windows 平台截图核验。整体仍未达到 1:1。

## 0.2.0：面板/场景与基础动作（2026-12-17）

构建环境：Windows 11 x64，MSVC 19.44，Windows SDK 10.0.26100，Qt 6.8.3，CMake 4.4.4。

实际执行：

```powershell
.\scripts\build.ps1 -Package
```

Release 构建与 CTest 2/2 通过。独立导出的 QtTest 结果：核心 **30 passed / 0 failed**，界面 **12 passed / 0 failed**，均包括初始化和清理；数据驱动的脚本用例按解释器分别计数。Windows 平台面板渲染用例 **3 passed / 0 failed**。

| 检查 | 本轮结果与证据 |
| --- | --- |
| 旧版动作迁移、v2 往返、原文件备份 | 已测，`migrateVersionOnePreservesActionsAndPlacement`、`migrationKeepsOriginalFileBackup` |
| 错误配置、无效引用、原子保存与旧文件保留 | 已测，核心结果中对应用例 |
| 进程别名、通用回退、桌面/任务栏场景匹配 | 已测模型逻辑；真实鼠标触发待测 |
| 两区域独立翻页、上下文锁定与解锁 | 已测 UI 事件；`contextLockAndIndependentPaging` |
| 槽位交换、链接页共享编辑、页复制/排序/移除 | 已测 UI 事件；实际鼠标拖动未执行 |
| 四列双区域共 24 槽位不越界 | 已测 offscreen 及 Windows 平台；`compactPanelRendersAllSlots` |
| 搜索正确动作、忙碌状态、搜索与取消控件不越界 | 已测；`searchAndRunCorrectAction`、`searchAndBusyStateFitPanel` |
| 脚本工作目录、异步等待、失败中止、取消后再次运行 | 已用真实 CMD 解释器执行，输出临时文件验证 |
| PowerShell/CMD/Python/JavaScript/VBScript | 五种解释器均实际执行通过；PowerShell 中文 UTF-8 文件内容已核验 |
| 按键序列解析 | 已测组合键、多组、F5、无效输入；SendInput 发往真实目标未执行 |
| 加载动作页 | 已测执行器回调成功/失败、界面临时页、无效页；完整面板操作待测 |
| 新增脚本类型与页下拉参数 | 已测编辑器文档持久化值；`basicActionScriptAndPageParameters` |
| Windows 界面实际显示 | 已观察编辑器与紧凑工具窗，中文和图标可显示；原版像素对比未执行 |
| 独立发布目录启动 | 清除 Qt 环境变量、仅 Windows PATH 后启动 PID 38612；进程 Responding=True，标题“ActionPanel · 动作编辑器”，日志 START 0.2.0 |

可查文件：

- `artifacts/core-alignment-results.txt`
- `artifacts/ui-alignment-results.txt`
- `artifacts/panel-windows-results.txt`
- `artifacts/panel-windows.png`：Windows 平台渲染，含系统缩放。
- `artifacts/panel-offscreen.png`：offscreen 无字体，不能作为字体/文字显示验收。

本轮测试在 `artifacts/alignment-desktop.json`、`artifacts/release-0.2.0.json` 和临时目录中进行，未修改 Quicker 安装目录或其用户配置。发布版测试实例使用独立配置。

发布物：`dist/ActionPanel/ActionPanel.exe`；`dist/ActionPanel-0.2.0-win-x64.zip`。运行需要保留同目录 DLL 和插件。

ZIP 大小 **12,714,338 字节**，SHA256：

```text
141D2C93DDA6F36FA249274300A39BBA62805EF9D555354E2732D3BDDF62007A
```

尚未执行：中键/轻按 Ctrl 真实输入、侧键等其余触发方式、全部菜单逐项操作、真实跨应用场景切换、真实按键发送、任意文件关联打开、管理员窗口、多屏 DPI、另一台无开发环境机器。Quicker 本地完整界面尚未采集，不能据此声称 1:1；完整差异见 `ALIGNMENT.md`。

`windeployqt` 仍在中文 SDK 路径输出翻译路径警告；Qt DLL、平台插件和程序中文已部署并实际启动。

## 0.1.0 历史验证

首版曾通过核心 18 项和界面 6 项。实际桌面验证过全局热键呼出、启动记事本、将日报模板粘贴到专用空白测试文档、再次启动唤起已有实例。此记录只证明首版行为，不替代 0.2.0 对相同交互的端到端复测。
# v0.99.0 Zip 压缩打包及发行包验证

- 新增 `StepType::ZipArchive`，支持创建/解压 Zip、目录展开、密码、备注、压缩级别、覆盖策略、失败继续、结果输出和取消。参数编辑器按创建/解压模式动态显示字段，行为证据为 `DataModuleTests::zipArchiveCreatesExtractsAndReportsFailures`。
- `scripts/build.ps1 -Package` 完成 Windows x64 Release 构建、部署和打包，完整 CTest **7/7 通过**，总测试时间 **58.40 秒**。部署版 `ActionPanel.exe --version` 输出 `ActionPanel 0.99.0`，证据见 `artifacts/v0.99.0-version-out.txt`。
- `dist/ActionPanel-0.99.0-win-x64.zip` SHA-256 为 `1de22bf0a4a2c43f08c6a7d8a0d7f8ad312dc08e60da550a805fef27f5e4ffec`，部署版 EXE SHA-256 为 `36fca849df2efe3eb1f73b8172982663f0d47436f75cc1b06a6253ea9f7ae395`，清单见 `dist/SHA256SUMS.txt`。
- `windeployqt` 仍输出中文 SDK 路径翻译警告，Qt 部署、版本查询和测试均通过。完整 1:1 对齐目标仍在推进。



## v1.0.0 remote release verification

- Release URL: https://github.com/jettcck/ActionPanel/releases/tag/v1.0.0
- Downloaded ZIP SHA-256: fedd9dd3b07d0614aee6e82daa02e1b2ea2692e184135b8c3da08a9b4e134057
- Expected ZIP SHA-256: fedd9dd3b07d0614aee6e82daa02e1b2ea2692e184135b8c3da08a9b4e134057
- Assets verified: ActionPanel-1.0.0-win-x64.zip and SHA256SUMS.txt

## v1.1.0 local verification

- Release build passed with cmake --build build --config Release -j 4.
- CTest: 7/7 passed.
- Package: dist/ActionPanel-1.1.0-win-x64.zip.
- ZIP SHA-256: 3c168ebe7704ff33b86b4951a94842efd1e7e0898ca7c52d60a0c1843e195f50.
- EXE SHA-256: 464ba0281c75b8bf718833f38ca41b74576288eaffa72520cb76d66e4b8f2e94.

## v1.1.0 remote release verification

- Release URL: https://github.com/jettcck/ActionPanel/releases/tag/v1.1.0
- Downloaded ZIP SHA-256: 3c168ebe7704ff33b86b4951a94842efd1e7e0898ca7c52d60a0c1843e195f50
- Expected ZIP SHA-256: 3c168ebe7704ff33b86b4951a94842efd1e7e0898ca7c52d60a0c1843e195f50
- Assets verified: ActionPanel-1.1.0-win-x64.zip and SHA256SUMS.txt


## v1.2.0 local verification

- Added SelectFile and SelectFolder modules with native QFileDialog output.


## v1.2.0 local verification

- Release build completed with cmake --build build --config Release -j 4.
- CTest completed with 7/7 passed.
- Package: dist/ActionPanel-1.2.0-win-x64.zip.
- ZIP SHA-256: e8765c759c069e1b707389d9751b3081ac6ec1e4c1cb17b61130bb82f0f8401f.
- EXE SHA-256: edb1a293387f3edf5b3405dfccb523584c5f7b8fc978d37c880785d372e6e41f.

## v1.2.0 remote release verification

- Release URL: https://github.com/jettcck/ActionPanel/releases/tag/v1.2.0
- Downloaded ZIP SHA-256: e8765c759c069e1b707389d9751b3081ac6ec1e4c1cb17b61130bb82f0f8401f
- Expected ZIP SHA-256: e8765c759c069e1b707389d9751b3081ac6ec1e4c1cb17b61130bb82f0f8401f
- Assets verified: ActionPanel-1.2.0-win-x64.zip and SHA256SUMS.txt

## v1.3.0 local verification

- SelectFile now accepts a native file type filter parameter.

## v1.3.0 local verification

- Release build completed with cmake --build build --config Release -j 4.
- CTest completed with 7/7 passed.
- SelectFile now accepts a native QFileDialog file filter parameter.
- Package: dist/ActionPanel-1.3.0-win-x64.zip.
- ZIP SHA-256: d3dc05e13c43c3c608fbb067df071a73920d9f8cf57bcc8a0e35845fe7b580a6.
- EXE SHA-256: d325619c0221a12259d42e05457922e94cd2e61a401344aa76684d9b876f85b9.

## v1.3.0 remote release verification

- Release URL: https://github.com/jettcck/ActionPanel/releases/tag/v1.3.0
- Downloaded ZIP SHA-256: d3dc05e13c43c3c608fbb067df071a73920d9f8cf57bcc8a0e35845fe7b580a6
- Expected ZIP SHA-256: d3dc05e13c43c3c608fbb067df071a73920d9f8cf57bcc8a0e35845fe7b580a6
- Assets verified: ActionPanel-1.3.0-win-x64.zip and SHA256SUMS.txt

## v1.4.0 local verification

- 文件多选输出为 QVariantList，可赋给列表变量。单选和文件夹输出为文本。
- Release 构建完成，原有局部变量遮蔽警告已消除，日志为 artifacts/v1.4.0-build.log。
- 文件选择专项 13 passed / 0 failed，参数编辑器专项 3 passed / 0 failed，均包括初始化与清理。日志为 artifacts/v1.4.0-pickers.txt 与 artifacts/v1.4.0-picker-ui.txt。
- 专项执行真实 QFileDialog 的 Qt 控件路径，覆盖单选、多选、目录、取消、类型筛选、未定义输出、输出类型错误、成功输出错误回滚、动作取消、配置往返。Windows 原生外壳对话框人工操作未执行。
- offscreen 平台有字体目录及 propagateSizeHints 警告，不作为外观验收。完整 1:1 尚未达到，公开手册差异记录在 reference/file-pickers.md。

- 完整 CTest 7/7 通过，总计 59.49 秒，日志为 artifacts/v1.4.0-package.log。
- Windows 平台专项同样通过，数据模块 13 项、参数窗口 3 项。
- 从干净部署目录打包并独立解压，在仅 Windows PATH、无 QT_PLUGIN_PATH 环境启动，Responding 为 true，独立配置文件已生成，进程已结束。版本查询和 Windows 文件版本均为 1.4.0，见 artifacts/v1.4.0-package-smoke.json。
- ZIP SHA-256 为 b0a2abb26f1f76612d47d57c489145a0aa362a81ec811f3b61bf05a72a8611ba。
- EXE SHA-256 为 5a118ec3d13ff553dbb86f15438f2b67b021e36e62af8818864f278817d508ca。
- windeployqt 仍输出中文 SDK 路径的翻译警告，Qt 运行库部署与独立启动通过。

## v1.4.0 remote release verification

- Release URL https://github.com/jettcck/ActionPanel/releases/tag/v1.4.0
- 远端 ZIP 下载 SHA-256 为 b0a2abb26f1f76612d47d57c489145a0aa362a81ec811f3b61bf05a72a8611ba，与本地一致。
- SHA256SUMS.txt 远端下载逐字节哈希与本地一致，内容为两行标准校验清单。
- 首次 Python 上传发生 SSL EOF，改用 curl 上传完成，未重复生成发行包。

## v1.5.0 local verification

- 新增打开单个、打开多个、保存文件三种操作，默认扩展名、初始文件名、竖线筛选器和多选双输出，旧 multiple 配置在编辑时迁移。
- 文件选择取消时按成功输出是否配置决定继续或停止，文件夹提供 cancelStops；保持输出失败事务与动作取消响应。
- Windows 平台专项 25 passed / 0 failed，含初始化清理，证据 artifacts/v1.5.0-pickers-windows.txt。覆盖保存后缀补全、不写入所选路径、多选双输出、旧配置、取消与后续步骤隔离。
- Windows 原生对话框人工操作与像素对照未执行，专项使用 Qt QFileDialog 控件。

- 完整 CTest 7/7 通过，总计 61.11 秒，日志为 artifacts/v1.5.0-package.log。参数编辑器 Windows 专项 3 passed / 0 failed。
- 从干净部署目录打包后独立解压，在仅 Windows PATH、无 QT_PLUGIN_PATH 环境下启动，Responding 为 true，独立配置已生成，进程已结束。版本查询及 Windows 文件版本均为 1.5.0，见 artifacts/v1.5.0-package-smoke.json。启动前备份的 actionpanel URI 注册项已恢复。
- ZIP SHA-256 为 0f8b8a2e0158dddb67654ef4c50b89399b701cb49396b13b401ae2bff242f2e8。
- EXE SHA-256 为 4884c40ebfbcd1b7249ea09ad8d313553e49e18a8bc774889cde33b510cd09e1。
- windeployqt 仍输出中文 SDK 路径的翻译警告，独立运行验证已通过。完整 1:1 尚未达到。

## v1.5.0 remote release verification

- Release URL https://github.com/jettcck/ActionPanel/releases/tag/v1.5.0
- 远端 ZIP 下载 SHA-256 为 0f8b8a2e0158dddb67654ef4c50b89399b701cb49396b13b401ae2bff242f2e8，与本地一致。
- 远端 SHA256SUMS.txt 下载后与本地逐字节一致，两个附件均已验证。

## v1.6.0 local verification

- 选择文件夹增加 showOpenFolders 参数，复用 Windows Shell 枚举并提供列表选择、双击、浏览其他目录、失效目录提示、取消及输出事务。
- Windows 文件选择专项 37 passed / 0 failed，参数编辑器专项 3 passed / 0 failed，均含初始化与清理。日志为 artifacts/v1.6.0-pickers-windows.txt 和 artifacts/v1.6.0-picker-ui-windows.txt。
- 实际 Windows Shell 枚举和路径选择专项 3 passed / 0 failed，含初始化与清理，日志为 artifacts/v1.6.0-open-folders-live.txt，列表截图为 artifacts/v1.6.0-open-folders-windows.png。
- 本轮测试发现布尔成功值可以转换为整数，状态输出失败测试改用列表变量，保持不兼容输出回滚的验收目的。
- showOpenFolders 默认 false 以保持旧配置行为。原版默认值、列表像素布局、资源管理器多标签、网络共享和多 DPI 尚未完成对照。

- 完整 CTest 7/7 通过，总计 62.94 秒，构建、部署和打包日志为 artifacts/v1.6.0-package.log。
- ZIP 独立解压后在仅 Windows PATH、无 QT_PLUGIN_PATH 环境启动通过，响应正常且独立配置已生成。程序及 Windows 文件版本均为 1.6.0，测试进程已结束，URI 注册项已恢复。证据为 artifacts/v1.6.0-package-smoke.json。
- ZIP SHA-256 为 4e143431ec2c77a23135add05514c355feddffa0f10332277d6b936a7e770c20。
- EXE SHA-256 为 00b37370fdbdca003a8f9ace5edbb3b83506ce2832ae866b567798d2260d2109。
- Qt 部署仍有中文 SDK 路径翻译警告，未影响独立启动。取消按钮已显式改为中文，真实 Shell 专项在最终构建再次通过。

## v1.6.0 remote release verification

- Release URL https://github.com/jettcck/ActionPanel/releases/tag/v1.6.0
- 远端 ZIP 下载 SHA-256 为 4e143431ec2c77a23135add05514c355feddffa0f10332277d6b936a7e770c20，与本地一致。
- 远端 SHA256SUMS.txt 下载后与本地逐字节一致，两个附件均已验证。
- 本地 Quicker 当前可捕获窗口为“已经在运行，不能启动多个实例”提示。点击确认和 Enter 后窗口枚举未变化，未重新采集主面板或设置窗口。

## v1.7.0 local verification

- GetSelectedFiles 改为优先读取目标 Shell 选区，接口不可用时使用可配置等待时间的复制捕获，接入取消、排序、首个路径、名称列表、首个名称和数量输出。
- Windows 专项 19 passed / 0 failed，含初始化与清理，见 artifacts/v1.7.0-selected-files-windows.txt。覆盖空选区不复制、旧剪贴板隔离、回退内容、自然排序、动态等待参数、失败停止、多输出回滚、取消及序列化。
- 参数编辑器专项 3 passed / 0 failed，含初始化与清理，见 artifacts/v1.7.0-selected-files-ui.txt。
- 真实资源管理器读取 3 passed / 0 failed，含初始化与清理，与 Shell.Application.SelectedItems 核对当前 1 个选中项目，并断言复制回退次数为 0，见 artifacts/v1.7.0-selected-files-live.txt。
- 首次 Windows 专项遇到系统剪贴板占用，未修改功能代码，重跑全部通过。
- 第三方管理器真实复制、桌面和多标签边界、设置选区操作及原版参数窗仍待补齐，见 reference/selected-files.md。

- 完整 CTest 7/7 通过，总计 61.18 秒，构建、部署和打包日志为 artifacts/v1.7.0-package.log。
- ZIP 独立解压后在仅 Windows PATH、无 QT_PLUGIN_PATH 和 QT_QPA_PLATFORM 环境启动通过，响应正常且独立配置已生成。程序及 Windows 文件版本均为 1.7.0，测试进程已结束，URI 注册项已恢复。证据为 artifacts/v1.7.0-package-smoke.json。
- ZIP SHA-256 为 b76b24b6d74bc1b567a96ff1a96b10512842ca655eba67624845c5f6c86f1b33。
- EXE SHA-256 为 591bb8ec3164eb985c21ffafa3937fe77f0107c08a324143b6d84bc3a55913bb。
- Qt 部署仍有中文 SDK 路径翻译警告，独立启动验证已通过。完整功能和界面 1:1 尚未达到。

## v1.7.0 remote release verification

- Release URL https://github.com/jettcck/ActionPanel/releases/tag/v1.7.0
- 远端 ZIP 下载 SHA-256 为 b76b24b6d74bc1b567a96ff1a96b10512842ca655eba67624845c5f6c86f1b33，与本地一致。
- 远端 SHA256SUMS.txt 下载后与本地逐字节一致，两个附件均已验证，记录为 artifacts/v1.7.0-remote-verification.json。

## v1.8.0 local verification

- GetSelectedFiles 增加 get/set 操作选择，保留旧配置默认获取。设置操作支持当前或指定十进制/十六进制句柄、动态规则、完整路径、文件名、regex、系统 ICU 全拼与首字母、文件夹、多选、无匹配和清空，以及最终数量输出。
- 参数窗口按操作切换字段，修改前检查输出类型和取消。Shell 应用失败时尝试恢复原选区，故障恢复分支尚未进行实机故障注入。
- 最终 Windows 专项 48 passed / 0 failed，参数编辑器专项 4 passed / 0 failed，均含初始化与清理。证据为 artifacts/v1.8.0-selection-windows.txt 和 artifacts/v1.8.0-selection-ui.txt。
- 独立真实资源管理器窗口中 11 组规则逐一设置并读取核对通过，涵盖文件夹、全拼、首字母、多选、无匹配和清空，复制回退次数为 0。实机专项 3 passed / 0 failed，含初始化与清理，证据为 artifacts/v1.8.0-selection-live.txt 和 artifacts/v1.8.0-selection-live.json。专用窗口已关闭，未修改用户其他窗口的选区。
- 实机首次发现批量 SVSI_DESELECTOTHERS 只留下最后一项，已改为先清空再批量选择。空选区返回 ERROR_NOT_FOUND 的情况已兼容为无选区，避免误触发复制回退。
- Windows 旧剪贴板隔离测试曾因系统剪贴板临时占用失败。测试准备阶段增加有限重试，完整保留执行前后的断言，最终专项全部通过。
- 完整 CTest 7/7 通过，总计 62.17 秒，完整构建无编译警告。日志为 artifacts/v1.8.0-package.log。
- ZIP 从干净部署目录生成，独立解压后在仅 Windows PATH、无 QT_PLUGIN_PATH 和 QT_QPA_PLATFORM 环境启动通过，响应正常且独立配置已生成。程序及 Windows 文件版本为 1.8.0，测试进程已结束，URI 注册项已恢复，见 artifacts/v1.8.0-package-smoke.json。
- ZIP SHA-256 为 b62c922cf06c21dc027bb2e376f453a58f0aeac6fde3bda93243342491ea704e。
- EXE SHA-256 为 467968ec18a06410015c8f9e4f716f51d6063d0c8acc3410d6f373ddc808d1d1。
- Qt 部署仍有中文 SDK 路径翻译警告。第三方管理器真实复制、桌面/多标签、多音字、原版窗口像素及多 DPI 仍未完成验收。完整 1:1 目标保持进行。

## v1.8.0 remote release verification

- Release URL https://github.com/jettcck/ActionPanel/releases/tag/v1.8.0
- 远端 ZIP 下载 SHA-256 为 b62c922cf06c21dc027bb2e376f453a58f0aeac6fde3bda93243342491ea704e，与本地一致。
- 远端 SHA256SUMS.txt 下载后与本地逐字节一致，两个附件均已验证，见 artifacts/v1.8.0-remote-verification.json。
- 本地 Quicker 当前仍为重复实例提示。Computer Use 报告目标窗口完整性级别高于 helper，限制可访问性；截图确认未获得主面板。本轮未将其计入界面对齐验收。

## v1.9.0 local verification

- 获取选择的文件增加现有路径文本、引号、本地文件 URL 和 7-Zip 稳定目录下的文件名解析。21 组解析测试覆盖无目录、跳转、缺失文件、混合无效文本、URL 优先和尾部/内部空字符。
- Ctrl+C 间歇无结果已复现。通用 sendKeys 的实验改动已撤回，复制专用输入保留目标布局扫描码及 10 毫秒事件间隔。原等待时限内最多三次复制，焦点或剪贴板所有者变化时停止，读取延迟格式时要求序号稳定。
- 重复回归另发现已声明格式短暂不可读，以及探针写入因剪贴板占用失败。捕获增加有限重读，保存原内容使用稳定快照，探针写入和恢复使用至多 300 毫秒的有限重试及每次写入前序号检查。新增原生占用测试，早期失败日志保留。
- Windows 数据专项 70 passed / 0 failed，参数窗 4 passed / 0 failed，含初始化清理，见 artifacts/v1.9.0-selection-windows-final.txt 和 artifacts/v1.9.0-selection-ui-final.txt。
- 独立资源管理器窗口的 11 组选择/读取规则通过，实机专项 3 passed / 0 failed，含初始化清理，见 artifacts/v1.9.0-selection-live.txt 与对应 JSON。测试窗口已关闭。
- 7-Zip 独立目录最终 10 轮共 40 次读取通过，每轮第四次使用默认复制路径，原文本和含零字节的二进制自定义格式均恢复。见 artifacts/v1.9.0-thirdparty-final-repeat-1.txt 至 -10.txt。早期失败日志保留。
- SelectionCaptureWindowsTest 独立子进程窗口验证首次复制被忽略后的重试、重复读取、三次上限、短时限、取消、控件失焦、外部所有者、延迟格式和延后恢复保护，见 artifacts/v1.9.0-capture-native.txt。该目标需交互桌面，普通 CTest 不运行它。最终重建后的复核另列。
- 其他管理器、压缩包内项目、桌面特殊项目、多标签、原版像素和多 DPI 尚未完成验收。完整 1:1 继续进行。

### v1.9.0 最终重建复核

- 最终 Windows 专项 70 passed / 0 failed，参数窗 4 passed / 0 failed，分别见 artifacts/v1.9.0-selection-windows-release.txt 和 artifacts/v1.9.0-selection-ui-release.txt。Explorer 独立窗口 11 组规则再次通过，日志沿用 artifacts/v1.9.0-selection-live.txt。
- 最终 7-Zip 实机连续 10 轮共 40 次读取全部通过，含每轮一次默认运行时复制路径及每次文本和二进制格式恢复，见 artifacts/v1.9.0-thirdparty-release-1.txt 至 -10.txt。
- 最终原生单轮回归退出 0，含 10 次首次复制被忽略后的捕获、接受的发送批次上限、短超时、取消、失焦、外部所有者、延迟格式、读取占用、探针前占用、延后恢复占用和新内容保护，见 artifacts/v1.9.0-capture-release-final.txt。交互桌面目标不加入 CTest。
- 压力测试仍观察到 SendInput 接受三次批次、目标仅收到一次，最终会耗尽重试而返回空选区，见 artifacts/v1.9.0-capture-publish-5.txt。其具体来源未确认，最终单轮通过不证明已消除。另有测试准备阶段占用及未激活失败的历史日志，均保留。
- 完整 build.ps1 -Package 构建及 CTest 7/7 通过，共 66.06 秒。干净部署目录为 dist/ActionPanel-1.9.0-release-64850e168d23492a85bff316c6079a28，日志为 artifacts/v1.9.0-package-release.log。中文 SDK 翻译路径警告仍存在。
- 独立 ZIP 解压并清空 Qt 环境后，版本查询为 ActionPanel 1.9.0，Windows 文件和产品版本均为 1.9.0，启动响应及独立配置创建通过，URI 注册项已恢复，见 artifacts/v1.9.0-package-smoke.json。包内 README 与 ALIGNMENT 和当前工作树哈希一致。
- ZIP SHA-256 为 cc4819e7792a8287f60d804b4a047d1480e236f24433b22c8044adfbe5ede938。
- EXE SHA-256 为 5c36aecbe3f05b47e237103c6a6be88615e62fad6a69547ae8837ccc439fd30e。

## v1.9.0 remote release verification

- 发布提交 cb1c61f，标签 v1.9.0 已推送，Release 为 https://github.com/jettcck/ActionPanel/releases/tag/v1.9.0。
- 远端 ZIP 大小 14,795,565 字节，下载 SHA-256 为 cc4819e7792a8287f60d804b4a047d1480e236f24433b22c8044adfbe5ede938，与本地一致。
- SHA256SUMS.txt 大小 180 字节，下载 SHA-256 为 8b64d28b922e54b4cda0d2af9081650446e9c9a63a0591688010172db31c03a1，与本地一致。两个附件均已下载核对，见 artifacts/v1.9.0-remote-verification.json。
- Release 正文披露输入偶发未投递及其他尚未完成的对照范围，完整目标保持 active。

## v1.10.0 local verification

- 动作页复制支持来源页、全部或部分槽位、新页名称和主机绑定。选中动作生成新 ID，保留位置，清空快捷键，不复制运行时状态文件。重复槽位引用同一来源动作时共享一个新副本。链接页行为保持。
- 核心专项 15 passed / 0 failed，覆盖独立修改、状态隔离、重复引用、配置往返、上限和失败原子性，见 artifacts/v1.10.0-page-copy-core.txt。
- 界面最终专项 10 passed / 0 failed，覆盖全部、部分、空白、取消、校验、来源变化、全局位置及旧链接页回归，见 artifacts/v1.10.0-page-copy-ui-final.txt。
- 首次完整测试 UI 超时。诊断日志定位到 managerPreservesLinkedPagesAndEditsSlots，旧测试点击复制后未确认新弹窗。已增加确认操作和两秒保护，未放宽全量测试 60 秒上限。初次日志保留为 artifacts/v1.10.0-package.log 和 artifacts/v1.10.0-ui-diagnostic.txt。
- 最终 build.ps1 -Package 全量 CTest 7/7 通过，64.44 秒，UI 33.95 秒。日志为 artifacts/v1.10.0-package-final.log。干净部署目录为 dist/ActionPanel-1.10.0-release-f26bb77ec49747a9b9a38d85b272f15c。Qt 中文 SDK 翻译路径警告仍存在。
- ZIP 独立解压后在仅 Windows PATH、清空 Qt 环境下版本查询与隐藏启动通过，配置文件已生成，进程响应正常。程序、文件及产品版本均为 1.10.0，测试进程已结束，URI 注册项已恢复，见 artifacts/v1.10.0-package-smoke.json。包内 README 和 ALIGNMENT 与工作区逐字节一致。
- ZIP SHA-256 为 95624a98bc22def0f2ae63cf4c0e466d450e19345b4e82171dfe32e0067b6de9。
- EXE SHA-256 为 5a1fb823b936a777cddacb64b4e3e7e130ce89d70444ece0a2b81c0fb0624611。
- Computer Use 重新枚举仍无 Quicker 窗口，显式路径启动报 Windows failed to launch app (ShellExecuteW returned 2)，再次枚举仍为空。文件存在且有运行进程。未完成原版复制窗口像素、默认主机、快捷键/状态/重复引用及依赖复制语义验收，详见 reference/action-page-copy.md。完整 1:1 继续进行。

## v1.10.0 remote release verification

- 发布提交 2054ff3，标签 v1.10.0 已推送，Release 为 https://github.com/jettcck/ActionPanel/releases/tag/v1.10.0。
- 远端 ZIP 大小 14,802,950 字节，下载 SHA-256 为 95624a98bc22def0f2ae63cf4c0e466d450e19345b4e82171dfe32e0067b6de9，与本地一致。
- SHA256SUMS.txt 大小 181 字节，下载 SHA-256 为 26c1d442d4b9cc68b9fc68da71e10b1d047e7df4fdbd1e6f84b8878e48ec0bb8，与本地一致。两个附件均已下载核验，见 artifacts/v1.10.0-remote-verification.json。
- 发行说明披露复制策略的原版未验证项及此前选区复制的偶发输入问题，完整目标 active。

## v1.11.0 local verification

- 修正 `src/main.cpp` 内置应用版本为 1.11.0，与 CMake 项目版本一致。
- `scripts/build.ps1 -Package` 完整构建通过，CTest 7/7 通过，总测试时间 66.94 秒。
- 独立解压 ZIP 后，`ActionPanel.exe --version` 输出 `ActionPanel 1.11.0`。使用唯一配置路径启动，进程保持运行且配置文件已创建。冒烟证据见 `artifacts/v1.11.0-package-smoke.json`。
- ZIP SHA-256 为 `396da7ceb305671eada45ef94b557505dcc061d62b909486d2ef30935529b018`。
- EXE SHA-256 为 `f228b3c74c57cafc1a9993615e289d19258ad340d74c08a7d888e410a88ce345`。
- 首次默认配置启动因已有 ActionPanel 实例退出。复测改用隔离配置文件，确认是单实例冲突，隔离启动通过。
- Qt SDK 中文路径导致 windeployqt 翻译目录警告，已打包程序版本查询及隔离启动均通过。

## v1.11.0 remote release verification

发布完成后将提交、标签、Release URL 和两个远端附件下载哈希记录于此。
## v1.11.0 remote release verification

- 提交 `6e519f7`，标签 `v1.11.0` 已推送。GitHub Release 为 https://github.com/jettcck/ActionPanel/releases/tag/v1.11.0。
- 远端 ZIP 大小 14,805,419 字节，SHA-256 为 `396da7ceb305671eada45ef94b557505dcc061d62b909486d2ef30935529b018`，与本地一致。
- 远端 `SHA256SUMS.txt` 大小 181 字节，SHA-256 为 `c75ad63de7e6375f4ea943a7e00eeca7edfa502ef62ee2f6e270968b88a9b21c`，与本地一致。两个附件下载核验记录见 `artifacts/v1.11.0-remote-verification.json`。
- 原版移动窗口交互与像素仍未采集，完整 Quicker 对标目标继续 active。

## v1.12.0 local verification

- 页列表右键菜单支持重命名、复制或移动动作、上下移、跨场景移动和移除。菜单保护全局兜底页，并保持自有页在附加通用页之前。
- UI 回归专项 14 passed / 0 failed，覆盖右键菜单与通用场景移入、移出排序。
- 完整构建与 CTest 7/7 通过，总测试时间 64.38 秒。
- 独立包输出 ActionPanel 1.12.0，Windows FileVersion 和 ProductVersion 均为 1.12.0，包内文档与工作区一致。
- ZIP SHA-256 6661fbf08b479a3e42e9e1fb0cdc014f543f6631c8b1dc56daaf169b141b6889。EXE SHA-256 673e570be707bc52ba8c91e9627566fc4a1c8f7c9b6243e97ecf2be5204bc592。

## v1.12.0 remote release verification

- 发布提交 `c0f939d`，标签 `v1.12.0`。GitHub Release 为 https://github.com/jettcck/ActionPanel/releases/tag/v1.12.0。
- 远端 `ActionPanel-1.12.0-win-x64.zip` 大小 14,808,178 字节，下载 SHA-256 为 `6661fbf08b479a3e42e9e1fb0cdc014f543f6631c8b1dc56daaf169b141b6889`，与本地一致。
- 远端 `SHA256SUMS.txt` 大小 181 字节，下载 SHA-256 为 `665536248200b21c4f283f5e2259f9ccf85ac778145a22dd1d1d169128b6320f`，与本地一致。
- 两个附件的下载核验记录见 `artifacts/v1.12.0-remote-verification.json`。原版动作页菜单项目、层级和像素仍待实测。

## v1.13.0 local verification

- 动作页信息、纯文本 ID、生成加载页动作均按右键点击的行定位。测试覆盖同名页、生成时配置不变、粘贴后运行并加载正确的目标页。
- 完整 CTest 7/7，68.31 秒，UI 35.13 秒。菜单与场景迁移专项 17 passed / 0 failed。
- 独立解压包使用 Windows PATH 启动通过，程序和 Windows 文件/产品版本均为 1.13.0。README 和 ALIGNMENT 与工作区逐字节一致。Qt SDK 路径仍出现翻译目录警告。
- ZIP SHA-256 为 `850fd1f3ecc323b97fc2fa6e4ff3e0ff1e5a88db7c96d63d897509c5d301f2fe`。EXE SHA-256 为 `6aaccd2f63cbb92e961fc9a162c34352a01246929a4a1e93748e0b1f34db410f`。
- 本地日志见 `artifacts/v1.13.0-package.log`、`artifacts/v1.13.0-page-ui.txt` 和 `artifacts/v1.13.0-package-smoke.json`。

## v1.13.0 remote release verification

- 提交 `edaad07` 和标签 `v1.13.0` 已推送。GitHub Release 为 https://github.com/jettcck/ActionPanel/releases/tag/v1.13.0。
- 远端 `ActionPanel-1.13.0-win-x64.zip` 下载大小为 14,812,284 字节，SHA-256 为 `850fd1f3ecc323b97fc2fa6e4ff3e0ff1e5a88db7c96d63d897509c5d301f2fe`，与本地一致。
- 远端 `SHA256SUMS.txt` 下载大小为 181 字节，SHA-256 为 `bfca55fd49411fd82b8fd733d4036eee0d9447f6d9a0e151daa1f8848f8583b1`，与本地一致。
- 两个附件的下载核验记录见 `artifacts/v1.13.0-remote-verification.json`。

## v1.14.0 local verification

- 动作页拖放按场景和页面 ID 定位，跨场景与按钮、菜单使用相同迁移校验。列表内重排继续生效。回归覆盖 13 种场景，包括同名场景、已有链接、通用场景进出、空白、同一场景、兜底保护、拖放期间选择变化、陈旧配置、外来格式、错误操作和取消。
- 完整 CTest 7/7，总计 66.45 秒，UI 36.26 秒。拖放、信息菜单及场景迁移专项 30 passed / 0 failed。
- 独立 ZIP 使用 Windows PATH 启动通过。程序、文件和产品版本均为 1.14.0。包内 README 和 ALIGNMENT 与工作区逐字节一致。
- Qt SDK 中文路径仍造成翻译目录警告，独立启动验证已通过。
- ZIP SHA-256 为 3fd5ab6eb02b3baf64a1416d7768006f06fb178b87fc8a4a4622fff01c720e82。EXE SHA-256 为 74db35749824b685eb041fdf796d5039ff5d2405f10242150899c0dbd78a1674。
- 日志见 artifacts/v1.14.0-package.log、artifacts/v1.14.0-page-ui.txt 和 artifacts/v1.14.0-package-smoke.json。

## v1.14.0 remote release verification

- 提交 9e9c768 和标签 v1.14.0 已推送，GitHub Release 为 https://github.com/jettcck/ActionPanel/releases/tag/v1.14.0。
- 远端 ActionPanel-1.14.0-win-x64.zip 下载大小 14,816,675 字节，SHA-256 为 3fd5ab6eb02b3baf64a1416d7768006f06fb178b87fc8a4a4622fff01c720e82，与本地一致。
- 远端 SHA256SUMS.txt 下载大小 181 字节，SHA-256 为 06b5ad7e196be7a773aa40402c13d067d416ba67e77212d622ce2da2692663fe，与本地一致。
- 附件下载核验记录见 artifacts/v1.14.0-remote-verification.json。

## v1.15.0 local verification

- 动作页右键菜单保留「从当前场景移除」，新增「删除动作页…」。确认前可查看关联场景和直接加载此页的动作，包括分支、停用步骤和子程序。
- 确认后移除页面定义和所有场景链接，动作库保留。加载已删除页面的步骤会报告目标不存在。取消、退出、确认期间配置变化和全局兜底保护均有测试。

- 完整 CTest 7/7，用时 65.39 秒。界面专项 37 项通过，含初始化与清理。日志见 artifacts/v1.15.0-package.log 和 artifacts/v1.15.0-page-ui.txt。
- 独立解压启动通过，程序、文件及产品版本为 1.15.0。包内 README 与 ALIGNMENT 均与工作区一致。记录见 artifacts/v1.15.0-package-smoke.json。
- ZIP SHA-256 为 053b3834499c3ccc67895e1d34db65016e3580ae6760dc1aabba6eeda9ad2bb7。EXE SHA-256 为 0593080584fe2c73b39b1ff2b7a3c3ce6e40470109ba5317cae9cf5daa41306f。
- 运行时计算的引用未计入明细。共享页删除联动及确认窗口外观仍待原版对照。
- windeployqt 仍报告翻译目录警告。

## v1.15.0 remote release verification

- 发布提交 fd52749，GitHub Release 为 https://github.com/jettcck/ActionPanel/releases/tag/v1.15.0。
- ActionPanel-1.15.0-win-x64.zip 公开下载大小为 14,821,248 字节，SHA-256 为 053b3834499c3ccc67895e1d34db65016e3580ae6760dc1aabba6eeda9ad2bb7，与本地逐字节一致。
- SHA256SUMS.txt 公开下载大小为 181 字节，SHA-256 为 99928e53dc3041091e826c97ca525791eb6ef45f60502052ac6667b669cddd16，与本地逐字节一致。
- 记录见 artifacts/v1.15.0-remote-verification.json。

## v1.16.0 local verification

- 全局区与各场景按页面 ID 分别记忆。临时加载页可以从腰栏箭头或标题菜单返回，支持上下文区滚轮与左右方向键退出，保留「自动返回第一页」选项。
- 当前页显示白点。长列表显示当前页附近的圆点，右键可选择主机可用页或返回第一页。
- 解锁场景和刷新配置时保留网址匹配。

- 全量 CTest 7/7，69.00 秒。界面专项 27 项通过，含初始化和清理。日志见 artifacts/v1.16.0-package.log 和 artifacts/v1.16.0-page-ui.txt。
- 独立包启动响应正常，程序、文件及产品版本均为 1.16.0。包内 README 与 ALIGNMENT 和工作区逐字节一致。证据见 artifacts/v1.16.0-package-smoke.json。
- ZIP SHA-256 为 e08c109b0fa7712b7fb4f85ebf3057ba3f4702382b8fde506be84bfb7b277110。EXE SHA-256 为 9c84d6d4b85ac06036a1c9e8be8d1eb0e774b1cb4012e29b257adeaa34ba2e51。
- 临时页返回入口和长页折叠样式尚未与原版逐像素对照。手写笔及多 DPI 实机操作待测。
- windeployqt 仍有翻译目录警告。
- 首轮换序测试未能找到可见的返回按钮，改为在腰栏保留单一按钮后重测通过。Windows 平台专项 7 项通过，含初始化和清理。初次日志见 artifacts/v1.16.0-page-ui-before-fix.txt，Windows 日志见 artifacts/v1.16.0-page-windows.txt。

## v1.16.0 remote release verification

- 发布提交 47c16f1，GitHub Release 为 https://github.com/jettcck/ActionPanel/releases/tag/v1.16.0。
- ActionPanel-1.16.0-win-x64.zip 公开下载大小为 14,827,397 字节，SHA-256 为 e08c109b0fa7712b7fb4f85ebf3057ba3f4702382b8fde506be84bfb7b277110，与本地逐字节一致。
- SHA256SUMS.txt 公开下载大小为 181 字节，SHA-256 为 4b85db6944af5f4271e0ccbf33fdbf57d8b9ab308044071b4625702dc11590b4，与本地逐字节一致。
- 记录见 artifacts/v1.16.0-remote-verification.json。

## v1.17.0 local verification

主面板工具栏图标按文字色绘制并显示图钉和场景锁状态。面板空白区域与空槽支持中键收起，关闭快捷捕获后不再接管中键。

- 完整 CTest 7/7 通过，用时 70.41 秒，见 artifacts/v1.17.0-package.log。全量 UI 199 项通过，见 artifacts/v1.17.0-ui-full-recheck.txt。Windows UI 19 项和中键路由 4 项通过，离屏 UI 19 项和中键路由 4 项通过。
- 首轮完整打包中 QtTest 在 `rightShiftPanelDebugRunsContinuouslyOnceAndPreservesConfiguration` 报告访问冲突，原始证据见 artifacts/v1.17.0-package-first-failure.log。单用例、前序组合与 15 次重复复跑未复现。动态按钮轮询补充空指针保护后，全量离屏 UI 和完整打包均通过。
- 独立包启动响应正常，程序、文件及产品版本均为 1.17.0。ZIP 内 README 和 ALIGNMENT 与工作区逐字节一致。见 artifacts/v1.17.0-package-smoke.json。
- ZIP SHA-256 为 8a4ee18ea0fbd4f618926fca9eeed791294c613dc5ef66e4bb9bc7e39a949979。EXE SHA-256 为 7ad4506409570f7dcad36303917156821bc18565ec24ec4a20450a289601cf30。
- 独立图标的原版轮廓、物理鼠标与多屏 DPI 尚未逐项核验。
- windeployqt 在中文用户路径下仍报告翻译目录无法访问。打包和独立启动验证通过。

## v1.17.0 remote release verification

- 发布提交 f0c05d6，GitHub Release 为 https://github.com/jettcck/ActionPanel/releases/tag/v1.17.0。
- ActionPanel-1.17.0-win-x64.zip 公开下载大小为 14,831,244 字节，SHA-256 为 8a4ee18ea0fbd4f618926fca9eeed791294c613dc5ef66e4bb9bc7e39a949979，与本地逐字节一致。
- SHA256SUMS.txt 公开下载大小为 181 字节，SHA-256 为 a3a6d8e07b58141f95449421e156ef952cc298eaa9d6bf90990cf3989e1d4886，与本地逐字节一致。
- 记录见 artifacts/v1.17.0-remote-verification.json。

## v1.18.0 local verification

- 点击腰栏工具图标打开工具箱、已安装的软件或动作库网页。页名与底栏仍可进入场景管理。
- 拖入基础动作或组合动作后打开编辑器。已有动作默认复用，按 Ctrl 松开可创建独立副本。替换槽位时保留原动作定义。
- 软件列表读取当前用户和公共开始菜单，支持筛选、刷新和浏览本地启动项。拖入快捷方式时保留文件路径及图标，投放本身不会启动程序。

- 完整 CTest 7/7 通过，耗时 73.41 秒。Windows 和离屏专项分别通过 24 项，含初始化及清理。日志见 artifacts/v1.18.0-package.log、artifacts/v1.18.0-recheck-windows.txt 和 artifacts/v1.18.0-recheck-offscreen.txt。
- 通过 Qt 事件验证菜单、拖入空槽和已占槽、普通复用与 Ctrl 独立复制、拖动期间更改筛选或忙碌状态、关闭来源窗口和文件丢失。当前 Windows 列表加载 217 项。使用临时 .lnk 和测试 EXE 校验配置持久化，图标加载成功。网页及快捷方式用 QDesktopServices 测试处理器捕获地址，未启动第三方软件或实际浏览器。
- 独立解压启动后进程响应正常，程序、文件及产品版本均为 1.18.0，配置创建成功，README 和 ALIGNMENT 逐字节一致。见 artifacts/v1.18.0-package-smoke.json。windeployqt 报告翻译目录无法访问，清除 Qt 环境变量后仍可独立启动。
- ZIP SHA-256 为 ad61f816bc45344f45a13e9bd4900f9ce6c193f2ed0542869682ec08393f9548。EXE SHA-256 为 33914102fbe3e787f7bae5cb49d878650e9a578a54953a9711a0a03584aed555。
- 工具箱模板和已占用槽的处理沿用本项目的实现选择。商店应用专用入口、原版同 DPI 外观和物理鼠标拖放尚未核对。

## v1.18.0 remote release verification

- 发布提交 a98bb42，GitHub Release 为 https://github.com/jettcck/ActionPanel/releases/tag/v1.18.0。
- ActionPanel-1.18.0-win-x64.zip 公开下载大小为 14,862,903 字节，SHA-256 为 ad61f816bc45344f45a13e9bd4900f9ce6c193f2ed0542869682ec08393f9548，与本地逐字节一致。
- SHA256SUMS.txt 公开下载大小为 181 字节，SHA-256 为 e58c5f106ac314c244187a9b0b04c87ba9f8e2678a3e56ff48ef39677df512a5，与本地逐字节一致。
- 记录见 artifacts/v1.18.0-remote-verification.json。

## v1.19.0 local verification

- 在基础动作编辑器中，点击“启动程序”或“打开文件”路径旁的“选择…”并选择“已安装的软件…”。支持搜索、刷新、浏览本地启动项和预览路径。
- 点击保存或双击目标即可应用选择。单步骤动作同步回填名称、图标和路径，多步骤动作只改选中步骤。快捷方式保留原路径并通过文件关联打开。
- 取消、筛选隐藏当前选择、目标丢失、动作被修改或执行中时，不写入原动作。

- 完整 CTest 7/7 通过，耗时 76.45 秒。Windows 和离屏专项各 27 项通过，含初始化和清理。见 artifacts/v1.19.0-package.log、artifacts/v1.19.0-recheck-windows.txt 和 artifacts/v1.19.0-recheck-offscreen.txt。
- 三个新增用例通过菜单进入软件选择窗口，对测试 EXE 和临时 .lnk 验证保存、双击、路径预览、图标、参数及工作目录保留、多步骤行号、过滤、取消、文件不存在、外部修改、运行中拒绝写入、配置落盘与往返。Windows 选择窗口截图见 artifacts/v1.19.0-picker-windows.png。未实际启动所选第三方软件。
- 独立 ZIP 解压后启动正常，程序、文件及产品版本为 1.19.0，配置创建成功，README 和 ALIGNMENT 与本地逐字节相同。见 artifacts/v1.19.0-package-smoke.json。windeployqt 提示翻译目录不可用，独立包启动正常。
- ZIP SHA-256 为 623b5b00edbb2a220e59c59b6c9c017acc34872d05aa95d757e41e7037f01301。EXE SHA-256 为 44bfed895783bfea127f1ddf38dbfcde4bcc5d195b53c17b2684ce36ca99e1fa。
- 保留多步骤动作的原名称和图标是本项目的处理方式。系统文件浏览器的手动操作、无开始菜单入口的商店应用和原版同 DPI 外观尚未核对。

## v1.19.0 remote release verification

- 发布提交 964fbc4，GitHub Release 为 https://github.com/jettcck/ActionPanel/releases/tag/v1.19.0。
- ActionPanel-1.19.0-win-x64.zip 公开下载大小为 14,866,419 字节，SHA-256 为 623b5b00edbb2a220e59c59b6c9c017acc34872d05aa95d757e41e7037f01301，与本地逐字节一致。
- SHA256SUMS.txt 公开下载大小为 181 字节，SHA-256 为 ee54b2e222d1d5167f3a90821630d6cabd77ac2d8aecfc513fcae3bca25d172a，与本地逐字节一致。
- 记录见 artifacts/v1.19.0-remote-verification.json。

## v1.20.0 启动动作的备用路径与工作目录

- 完整 CTest 7/7 通过，耗时 81.11 秒。Windows 和离屏专项各 15 项通过，含初始化与清理。UI 套件耗时 51.35 秒。见 artifacts/v1.20.0-package.log、artifacts/v1.20.0-recheck-windows.txt 和 artifacts/v1.20.0-recheck-offscreen.txt。
- 子进程回报实际工作目录，验证变量备用路径、PATH 无后缀程序名、指定目录和程序目录。分别向两个独立资源管理器窗口传入其句柄，子进程工作目录均与对应的含中文和空格的目标目录一致，见 artifacts/v1.20.0-explorer-a.txt、artifacts/v1.20.0-explorer-z.txt。验证主路径优先、错误类型、备用变量无效、打开失败不重试、编辑取消、撤销重做与配置往返。
- 独立 ZIP 解压后程序、文件和产品版本为 1.20.0，进程响应且配置生成，README 和 ALIGNMENT 与工作树逐字节一致。见 artifacts/v1.20.0-package-smoke.json。windeployqt 提示翻译目录不可用，独立包启动正常。
- ZIP SHA-256 为 e380b989d14f078c41ca4b54a4365f8631d45c5334f292776ca209cb05d0b2c8。EXE SHA-256 为 b9010fa7eb06d578e4dc56605a25c064efcc14569289a0cc022a44b128741eba。
- 工作目录 0 在目标窗口没有有效目录时会停止动作，这是本项目的处理方式。Windows 11 同一窗口多标签切换和原版同 DPI 界面仍待核对。

## v1.20.0 remote release verification

- 发布提交 ceb77bb，GitHub Release 为 https://github.com/jettcck/ActionPanel/releases/tag/v1.20.0。
- ActionPanel-1.20.0-win-x64.zip 公开下载大小为 14,872,387 字节，SHA-256 为 e380b989d14f078c41ca4b54a4365f8631d45c5334f292776ca209cb05d0b2c8，与本地逐字节一致。
- SHA256SUMS.txt 公开下载大小为 181 字节，SHA-256 为 87edfd45057439c5301976e50bd735811067bbb737043df28fc36ee62b5f3cdd，与本地逐字节一致。
- 记录见 artifacts/v1.20.0-remote-verification.json。

## v1.21.0 已运行程序激活

- `scripts/build.ps1 -Package -PackageDirectory dist\ActionPanel-1.21.0-release-final` 完成，完整 CTest 7/7 通过，耗时 88.14 秒。构建日志见 `artifacts/v1.21.0-package.log`。
- Windows UI 专项 218 项通过、3 项跳过，耗时 118.12 秒。离屏 UI 专项同为 218 项通过、3 项跳过，耗时 53.59 秒。跳过项沿用 UI 套件现有条件跳过，完整日志见 `artifacts/v1.21.0-recheck-windows.txt` 和 `artifacts/v1.21.0-recheck-offscreen.txt`。
- 实际桌面专项 3/3 通过，耗时 0.916 秒。确认按 EXE 完整路径和 `.lnk` 目标匹配运行实例、恢复最小化窗口、将全局快捷键送达注册接收程序，以及等待快捷键时取消动作。见 `artifacts/v1.21.0-activation-live.txt`。
- 独立 ZIP 解压冒烟通过。命令行、文件版本和产品版本均为 1.21.0，启动进程响应且配置生成，包内 README 和 ALIGNMENT 与工作区一致。结果见 `artifacts/v1.21.0-package-smoke.json`。windeployqt 仍报告本机中文 SDK 路径下翻译目录不可用，独立包启动已验证。
- ZIP SHA-256 为 `31249021369b7e409a756629aa9d4a1422032e463c5f35bfa81243cb5b056938`。EXE SHA-256 为 `2ab404597ef3d491d50852c3a56732168ef37cac44383d641df77f4521f0fb3d`。
- 多实例存在时选择哪个窗口、商店应用到进程路径的映射、无可见窗口且未配置快捷键时的原版行为，尚未核对。本轮以枚举到的首个可用顶层窗口作为实现策略。

## v1.21.0 remote release verification

- 发布提交 `1735ccc`，GitHub Release 为 https://github.com/jettcck/ActionPanel/releases/tag/v1.21.0。
- `ActionPanel-1.21.0-win-x64.zip` 公开下载大小为 14,881,435 字节，SHA-256 为 `31249021369b7e409a756629aa9d4a1422032e463c5f35bfa81243cb5b056938`，与本地逐字节一致。
- `SHA256SUMS.txt` 公开下载大小为 181 字节，SHA-256 为 `0851749ea39621ba56481b3a0efd4f39113f50ab303b2da5c86a1d4f1a8ac31b`，与本地逐字节一致。
- 记录见 `artifacts/v1.21.0-remote-verification.json`。
## v1.22.0 管理员身份启动

- `scripts/build.ps1 -Package -PackageDirectory dist\ActionPanel-1.22.0-release-final` 完成，Release 构建成功，完整 CTest 7/7 通过，用时 83.49 秒。构建与测试日志见 `artifacts/v1.22.0-package.log`。
- Windows 与离屏专项各 3 项通过，覆盖管理员启动请求与错误映射、基础编辑器选项及组合动作编辑器。测试日志见 `artifacts/v1.22.0-windows-targeted.txt` 和 `artifacts/v1.22.0-offscreen-targeted.txt`。
- 独立部署目录的 `ActionPanel.exe --version` 输出 `ActionPanel 1.22.0`，进程启动后保持响应。包内 README 和 ALIGNMENT 与工作区逐字节一致。结果见 `artifacts/v1.22.0-package-smoke.json`。
- ZIP SHA-256 为 `ee933d092a5ea655909d24187dffce01962f78a01337cbc75380afff13589148`。EXE SHA-256 为 `5f75a205f10dc66e0be721dbf8180e48fc1c30536371ed7293fe10496bf6fbdf`。
- `windeployqt` 在本机中文用户路径下报告翻译目录不可用，部署包启动验证通过。真实 UAC 接受/取消流程没有完成桌面交互验证，本轮自动测试验证了请求构造、取消结果和启动错误映射。管理员启动后的实际桌面效果与原版界面尚待核对。

## v1.22.0 remote release verification

- 发布提交 `bfc5655`，GitHub Release 为 https://github.com/jettcck/ActionPanel/releases/tag/v1.22.0。
- `ActionPanel-1.22.0-win-x64.zip` 公开下载大小为 14,885,705 字节，SHA-256 为 `ee933d092a5ea655909d24187dffce01962f78a01337cbc75380afff13589148`，与本地逐字节一致。
- `SHA256SUMS.txt` 公开下载大小为 181 字节，SHA-256 为 `aa4d13dbb54ade0356ff8927a6308f984b364b36557a86665ef36f0d00a0ec8e`，与本地逐字节一致。
- 记录见 `artifacts/v1.22.0-remote-verification.json`。

## v1.23.0 Windows Shell 启动目标

- `scripts/build.ps1 -Package` 完成 Release 构建、完整 CTest 7/7 与 Windows 部署。日志见 `artifacts/v1.23.0-package.log`。windeployqt 报告本机中文 Qt SDK 路径下翻译目录不可用。
- UI 测试新增 `ActionRunner` Shell 启动注入路由，校验 URI、`.msc`、`.url` 参数传递及管理员分支。目标分类和 Shell 错误映射有测试覆盖，完整 UI 测试包含在 CTest 7/7 中。
- 独立解压 ZIP 后 `ActionPanel.exe --version` 输出 `ActionPanel 1.23.0`，进程保持响应。包内 README 和 ALIGNMENT 与工作区逐字节一致。记录见 `artifacts/v1.23.0-package-smoke.json`。
- `ActionPanel-1.23.0-win-x64.zip` 大小为 14,887,632 字节，SHA-256 为 `632a1336e2d9c9238cd117ef29f349408f0885e4e0aaba2785005330c7909d2d`。EXE SHA-256 为 `de8a62142176e8d67c270bdf069dac4bf27c17dbc3f5286025302058996e76fe`。
- 提交 `55b5bb5`、tag `v1.23.0` 和 GitHub Release 已发布。公开 ZIP 与 `SHA256SUMS.txt` 回下载后逐字节一致，清单 SHA-256 为 `44320e8360ae3403aac38b6f228553a8a7bb8a631e2081b122991b727a773bb9`。结果见 `artifacts/v1.23.0-remote-verification.json`。
- 真实 URI、MSC/CPL 窗口启动行为、UAC 桌面交互及 Quicker 原版分类范围仍未核验。

## v1.24.0 HTTP 与文件传输进度

- 对照 https://getquicker.net/KC/Help/Doc/http 中的“显示进度条”。默认关闭、并行分行和关闭进度窗取消整个动作是本项目的处理方式。
- Release 最终构建与完整 CTest 7/7 通过，耗时 85.70 秒。见 artifacts/v1.24.0-package.log。网络专项各 5 项、界面专项各 4 项通过，包含初始化及清理。见 artifacts/v1.24.0-data-{windows,offscreen}.txt 与 artifacts/v1.24.0-ui-{windows,offscreen}.txt。
- 回环测试覆盖 HTTP 请求与响应、503 重试、分段接收、未知长度、206 续传及起点错误、回退 200、提前断开、原始与表单上传、取消上传、下载和末次回调取消时保留原文件。见 tests/datamodule_tests.cpp:2012、2149、2326。
- tests/ui_tests.cpp:4610 起覆盖选项往返、隐藏面板、默认关闭、并行显示、按钮取消和窗口收起。首次截图发现进度文字裁切，调整标签宽度、分支顺序和填充色后重跑专项与完整构建。Windows 截图 artifacts/v1.24.0-progress-windows.png 显示两行均为 8 字节 / 12 字节、66%。离屏平台缺中文字体，仅用于交互和布局测试。
- 独立 ZIP 清环境解压后版本、文件和产品版本为 1.24.0，进程响应，配置生成，README、ALIGNMENT 与工作区逐字节一致，URI 注册恢复。ZIP 内部 CRC 与清单核验通过。见 artifacts/v1.24.0-package-smoke.json。部署工具仍报告 Qt 翻译目录警告。
- 最终 ZIP 为 14,897,856 字节，SHA-256 为 25ef7a132cb3bc0d578d01ec8013c424959083ee0fadcde2d9d528e18a462f45。EXE SHA-256 为 89d8dbb50dc0d45ccb610804d7590ec43139140ed551a1183d9912213a35ff30。界面复核前的旧包未发布。
- 原版默认值、取消行为、窗口像素与多 DPI、真实公网代理尚未核验。v1.23.0 原冒烟记录中的哈希与最终包不同，当前本地 v1.23.0 ZIP、打包日志、GitHub 附件摘要和回下载记录一致，旧冒烟记录不能证明最终包的启动测试。

## v1.24.0 GitHub 发布核验

- 发布提交 9e589d6，远端 main 与 v1.24.0 解引用后的提交一致。Release 为 https://github.com/jettcck/ActionPanel/releases/tag/v1.24.0。
- 两个附件已从公开地址重新下载，文件大小和 SHA-256 与 GitHub API 一致，内容与本地逐字节一致。远端 ZIP 中的 ActionPanel.exe 与独立冒烟所用程序的 SHA-256 一致。见 artifacts/v1.24.0-remote-verification.json。
- ActionPanel-1.24.0-win-x64.zip 共 14,897,856 字节，SHA-256 为 25ef7a132cb3bc0d578d01ec8013c424959083ee0fadcde2d9d528e18a462f45。
- SHA256SUMS.txt 共 181 字节，SHA-256 为 ef1fe1cbd46d23d6607eb9247872e3ea20a88f231802960d76f969b4c8726c25。

## v1.25.0 HTTP 图片与临时文件结果

- 对照 https://getquicker.net/KC/Help/Doc/http 中的“结果类型”“文本结果”和“图片结果”。文本模式仍支持 JSON，图片写入对象变量，文件使用随机 .tmp 文件并在正常退出时清理。命名与清理时机为本项目的选择。
- Release 构建及完整 CTest 7/7 通过，用时 87.47 秒。见 artifacts/v1.25.0-package.log。Windows 和离屏网络专项各 6 项、界面专项各 5 项通过，均含初始化与清理。日志为 artifacts/v1.25.0-data-{windows,offscreen}.txt 及 artifacts/v1.25.0-ui-{windows,offscreen}.txt。
- tests/datamodule_tests.cpp:2012 的回环测试验证 PNG 透明像素和下游图片尺寸读取、错误图片、1,048,589 字节二进制内容、空文件、503 重试、404、提前断开、取消、未选择输出、变量冲突及临时文件清理。tests/ui_tests.cpp:4728 验证切换三种模式、标签可见性、对象变量筛选和保存后重新加载。
- 首次截图发现文件模式的输出标签未完整显示，调整宽度和布局后重新验证。Windows 截图见 artifacts/v1.25.0-http-result-{text,image,file}-windows.png。原版参数窗口、临时文件生命周期、多 DPI 与公网代理仍待对照。
- 独立 ZIP 清环境解压启动、配置生成、程序响应和版本检查通过，包内文档、CRC 和清单核验通过，恢复 URI 注册。见 artifacts/v1.25.0-package-smoke.json。windeployqt 仍报告 Qt 翻译目录不可用。
- ZIP 共 14,902,680 字节，SHA-256 为 28d09ba76ee1db4c9832337d77d88fad565c14f749399ede3b002a95afc0ac6b。EXE SHA-256 为 30452f48471ce36e2dfd6759d8d005f35da92e86cf5822f7d16aabcac9f99475。

## v1.25.0 GitHub 发布核验

- 发布提交 f8c0f54，远端 main 与 v1.25.0 解引用后的提交一致。Release 为 https://github.com/jettcck/ActionPanel/releases/tag/v1.25.0。
- 两个附件从公开地址重新下载后与本地逐字节一致。远端 ZIP 内的 ActionPanel.exe 与独立冒烟所用程序的 SHA-256 一致。见 artifacts/v1.25.0-remote-verification.json。
- ActionPanel-1.25.0-win-x64.zip 共 14,902,680 字节，SHA-256 为 28d09ba76ee1db4c9832337d77d88fad565c14f749399ede3b002a95afc0ac6b。
- SHA256SUMS.txt 共 181 字节，SHA-256 为 e3bbdbba3783fa9fdfb04b4365040c5b09204d6e16cc35516ee959d9b188e3af。

## v1.26.0 HTTP SSE 流式响应

- 对照 https://getquicker.net/KC/Help/Doc/http 的子程序 data 输入和逐行调用。当前使用文本输出、UTF-8 解码、总超时、16 层嵌套限制，交付一行后不再重试。
- Release 构建和 CTest 7/7 通过，用时 93.37 秒。日志见 artifacts/v1.26.0-package.log。Windows 和离屏环境下网络专项各 8 项、工作流各 5 项、界面各 6 项，含初始化与清理，均通过。见 artifacts/v1.26.0-{data,workflow,ui}-{windows,offscreen}.txt。
- tests/datamodule_tests.cpp:2012 验证首行在连接关闭前交付、分包 BOM、中文与换行、空行、注释、末行、正文、503 重试、断线不重放、处理错误和取消。tests/datamodule_tests.cpp:2107 覆盖选段运行、原样传参、局部作用域、子程序返回、并行、超时与取消。修复前 350 毫秒的分支完成后仍被子程序拖到 2570 毫秒，修复后两种平台均通过 1800 毫秒上限断言。
- tests/workflow_tests.cpp:475 验证子程序依赖检查、改名、清理、删除保护和导入重名映射。tests/ui_tests.cpp:4728 验证子程序筛选、输入校验、切换模式、保存、取消和序列化。首轮截图发现错误提示在选择后未清除，修复后核对 Windows 截图 artifacts/v1.26.0-http-sse-windows.png。原版布局、多 DPI 和公网长时间推流未验证。
- 独立解压启动、隔离配置、响应和版本检查通过。包内文档、CRC、EXE 和清单核验通过，URI 注册已恢复。见 artifacts/v1.26.0-package-smoke.json。windeployqt 仍报告 Qt 翻译目录不可用。
- ZIP 共 14,916,933 字节，SHA-256 为 7e7de9d5d1164002489f6cb098376d968fad20f2e57cd9ae65090b1ba89f9f8e。EXE SHA-256 为 963d2cf7503da138d8fe1671564cd7eacd94bf60fcbe5d47866a7a564d7c9b29。

## v1.26.0 GitHub 发布核验

- 发布提交 251b7b0，远端 main 与 v1.26.0 解引用后的提交一致。Release 为 https://github.com/jettcck/ActionPanel/releases/tag/v1.26.0。
- 两个附件从公开地址重新下载后与本地逐字节一致。远端 ZIP 内的 ActionPanel.exe 与独立冒烟所用程序的 SHA-256 一致。见 artifacts/v1.26.0-remote-verification.json。
- ActionPanel-1.26.0-win-x64.zip 共 14,916,933 字节，SHA-256 为 7e7de9d5d1164002489f6cb098376d968fad20f2e57cd9ae65090b1ba89f9f8e。
- SHA256SUMS.txt 共 181 字节，SHA-256 为 472868449f7a0cc192aa16352f33487d63cc5336050c68a58a61814f79d38cc7。

## v1.27.0 WebSocket 长连接和消息子程序

- 对照 https://getquicker.net/KC/Help/Doc/websocket 的长连接、按 ID 发消息、状态与关闭操作。Data 接收文本，Response 可选。连接按运行器存储，子程序使用连接建立时的动作快照。
- Release 构建和 CTest 7/7 通过，用时 90.95 秒。见 artifacts/v1.27.0-package.log。Windows 及离屏网络专项各 12 项、工作流各 6 项、界面各 7 项通过，含初始化和清理。见 artifacts/v1.27.0-{data,workflow,ui}-{windows,offscreen}.txt。
- tests/datamodule_tests.cpp:2715 使用本地 WebSocket 服务器验证初始消息、握手字段、跨动作复用、重复 ID、分离文本与二进制、按序回复、空回复、主动和远端关闭、重用 ID 与子程序错误。tests/datamodule_tests.cpp:2814 验证超时、取消和缺少参数。首轮构建中的旧网络目标文件不识别新增模式，强制重新编译后复测通过。
- tests/workflow_tests.cpp:475 验证 Data 输入、改名、使用计数与删除保护。tests/ui_tests.cpp:4728 验证四种模式、条件参数、可选子程序、ID 与配置往返。截图见 artifacts/v1.27.0-ws-{connect,send,status,close}-windows.png。
- 独立解压、配置生成、版本与进程响应检查通过，URI 注册已恢复。已验证包内文档、Qt6WebSockets.dll、CRC、EXE 和清单。见 artifacts/v1.27.0-package-smoke.json。windeployqt 仍报告 Qt 翻译目录不可用。
- ZIP 共 15,028,354 字节，SHA-256 为 dcc8308cee512494955028ac74618c70906ecc4dff72f074e8baad12508a1438。EXE SHA-256 为 b8381a0d6536b15f2f0db1ebc8864a18114b8975283a56f9487d69c753f4f62e。
- 公网 WSS、专用认证栏、并行分支长连接、断线自动重连、服务端广播与原版窗口多 DPI 对照尚未完成。

## v1.27.0 GitHub 发布核验

- 发布提交 e2205d5，远端 main 与 v1.27.0 解引用后的提交一致。Release 为 https://github.com/jettcck/ActionPanel/releases/tag/v1.27.0。
- 两个附件从公开地址重新下载后与本地逐字节一致。远端 ZIP 内的 ActionPanel.exe 与独立冒烟所用程序的 SHA-256 一致。见 artifacts/v1.27.0-remote-verification.json。
- ActionPanel-1.27.0-win-x64.zip 共 15,028,354 字节，SHA-256 为 dcc8308cee512494955028ac74618c70906ecc4dff72f074e8baad12508a1438。
- SHA256SUMS.txt 共 181 字节，SHA-256 为 b641a5d053ff9b48b67dc685038ed5bc6edfad5d9d3f5d7d0b9ee39fccb2fd5f。

## v1.28.0 WebSocket 客户端与断开通知

- 对照 https://getquicker.net/KC/Help/Doc/websocket 连接和发送参数窗截图。截图明确列出同 ID 替换和 websocketclosed 回调。通知默认关闭、忙时排队和附加设置折叠为本项目的实现选择。
- Release 构建及完整 CTest 7/7 通过，用时 86.72 秒。Windows 与离屏专项各通过网络 14 项、工作流 6 项、界面 8 项，计数含初始化和清理。见 artifacts/v1.28.0-package.log 和 artifacts/v1.28.0-{data,workflow,ui}-{windows,offscreen}.txt。
- tests/datamodule_tests.cpp:2715 验证替换旧连接、主动关闭与服务端关闭的区别。tests/datamodule_tests.cpp:2824 验证两个并行连接、发消息、状态、取消握手及 waitAny。tests/datamodule_tests.cpp:2897 使用本地测试数据验证 Basic 请求、Digest 挑战与响应头字段、调试输入隐藏及冲突校验。未独立校验 Digest 摘要计算。
- tests/ui_tests.cpp:4731 验证另一动作完成后原动作实际写入 websocketclosed，外部调用只收到自己的结果。tests/ui_tests.cpp:4788 验证参数切换、选择变量、折叠、账号格式、通知、步骤注释、停用和延迟往返。根据 Windows 截图修正下拉箭头和发送模式截字，重建发布包。离屏 QT_SCALE_FACTOR 取 1、1.25、1.5、2，四档均运行编辑器用例并保存四种模式截图。离屏中文出现方框，仅用于控件与尺寸断言。另用 Windows 插件在相同四档模拟缩放运行，确认中文正常、操作名称完整。见 artifacts/v1.28.0-win-scale-*.txt、artifacts/v1.28.0-scale-windows.png 和 artifacts/v1.28.0-ws-*.png。
- 独立解压启动、进程响应、版本、生成配置与恢复 URI 注册已核验。已检查 ZIP CRC、文档、Qt6WebSockets.dll、EXE 和校验清单。见 artifacts/v1.28.0-package-smoke.json。windeployqt 仍报告 Qt 翻译目录不可用。
- ZIP 共 15,046,972 字节，SHA-256 为 9e15c69a6e0257173aa80117df7429fd6fb6eff2a43e15243e4d7c886d3ecc20。EXE SHA-256 为 1f4a8332173a1aece1b5e1e630bf85de0cf9efe7c0f3c747b09d9c569d8ee6d3。
- 仍需核对公网 WSS、服务端广播和原版实机多 DPI 窗口。手册未明确客户端自动重连行为，当前通过断开通知交由动作决定。

## v1.28.0 GitHub 发布核验

- 发布提交 c4617d6，远端 main 与 v1.28.0 解引用后的提交一致。Release 为 https://github.com/jettcck/ActionPanel/releases/tag/v1.28.0。
- 两个附件从公开地址重新下载后与本地逐字节一致。远端 ZIP 内的 ActionPanel.exe 与独立冒烟所用程序的 SHA-256 一致。见 artifacts/v1.28.0-remote-verification.json。
- SHA256SUMS.txt 共 181 字节，SHA-256 为 b76c5a4a2f8670d36ef9b0e49397466ca2bcc5b9f21ea0ba1fd1e888b309e7ce。
- ActionPanel-1.28.0-win-x64.zip 共 15,046,972 字节，SHA-256 为 9e15c69a6e0257173aa80117df7429fd6fb6eff2a43e15243e4d7c886d3ecc20。

## v1.29.0 WebSocket 服务与广播

- 对照 https://getquicker.net/KC/Manual/Doc/websocketservice 的设置页、认证协议和下行消息，以及 https://getquicker.net/KC/Help/Doc/websocket 的参数窗。默认关闭，局域网和带 Origin 的网页客户端需要验证码。
- 首次全量 UI 在 60 秒超时，日志见 artifacts/v1.29.0-initial-timeout.log。单独运行整组退出码为 0。保留原超时，重新编译设置页并执行 Release 完整 CTest，7/7 通过，用时 95.52 秒。Windows 与离屏专项各通过网络 16 项、工作流 6 项、界面 11 项，计数含初始化和清理。见 artifacts/v1.29.0-package.log 和 artifacts/v1.29.0-{data,workflow,ui}-{windows,offscreen}.txt。
- tests/datamodule_tests.cpp:2716 验证路径、错误验证码、未验证客户端隔离、双客户端、相同配置保留连接、验证码变更和端口占用。tests/datamodule_tests.cpp:2776 验证无验证码时对网页连接的限制、replyTo 为 0、中文名、二进制帧顺序、Base64、空文件、并行动作和失败处理。
- tests/ui_tests.cpp:4788 验证控制器从配置启动、运行动作广播、停用、端口冲突及停用后清除错误。tests/ui_tests.cpp:4844 和 tests/ui_tests.cpp:4896 验证开关点击、配置往返、旧配置默认值、广播编辑器隐藏且清理不适用的连接字段。
- 根据 Windows 截图修正实心勾选框和导航截字。Windows、离屏分别在 1、1.25、1.5、2 四档模拟缩放下测试。截图见 artifacts/v1.29.0-ws-*-windows-*.png。离屏仅用于控件与尺寸检查。原版实机多 DPI、跨设备、服务端 WSS 和上行操作未验证。
- 独立解压、应用响应、版本、生成配置与恢复 URI 注册通过。已核验 ZIP CRC、校验清单、文档、EXE 和 Qt6WebSockets.dll。见 artifacts/v1.29.0-package-smoke.json。windeployqt 仍报告 Qt 翻译目录不可用。
- ZIP 共 15,063,941 字节，SHA-256 为 c5d4558387dd4c35ead5f677cf6d639f584c5570de933392c2061604644c2c8b。EXE SHA-256 为 7d58ee6a1001a6d2cce25dd325c0af6bd4db0cce093eca18a26b79f9c18c22e8。

## v1.29.0 GitHub 发布核验

- 发布提交 bea64f7，已核对远端 main 和 v1.29.0 解引用后的提交。Release 为 https://github.com/jettcck/ActionPanel/releases/tag/v1.29.0。
- 两个附件从公开地址下载后均与本地逐字节一致，ZIP CRC 及其中 ActionPanel.exe 的 SHA-256 与独立启动测试一致。见 artifacts/v1.29.0-remote-verification.json。
- ActionPanel-1.29.0-win-x64.zip 共 15,063,941 字节，SHA-256 为 c5d4558387dd4c35ead5f677cf6d639f584c5570de933392c2061604644c2c8b。
- SHA256SUMS.txt 共 181 字节，SHA-256 为 2625a354defa1f7b228d8f12a4cc9f16e46f776b07d95f9ffdda4a3c6ba0f71c。

## v1.30.0 WebSocket 安全连接

- 对照 https://getquicker.net/KC/Manual/Doc/websocketservice 补齐安全连接开关与 /ws 地址。本项目使用 Windows CNG 生成本机证书，DPAPI 保护本地身份文件。与手册中的 lan.quicker.cc 公共信任链有差异，客户端需要独立信任证书。
- 首次 CTest 的 UI 组达到 60 秒上限。保留用例时限和断言单跑，229 项通过、3 项因子进程、交互桌面与隔离 Explorer 环境条件跳过、0 项失败，耗时 59.636 秒。整组超时上限改为 90 秒。诊断见 artifacts/v1.30.0-ui-direct.txt 和同名 XML。
- 完整 Release CTest 7/7 通过，耗时 96.33 秒。Windows 和离屏网络专项各 12 项、界面各 11 项，计数含初始化和清理。见 artifacts/v1.30.0-package.log 和 artifacts/v1.30.0-{data,ui}-{windows,offscreen}.txt。
- tests/datamodule_tests.cpp:2718 验证 Qt Schannel 传输本机证书、验证码响应、中文广播、切回 ws、重启后复用和未受信任拒绝。Schannel 对自签名证书报告未信任，测试客户端仅接受与本次证书完全匹配的自签名错误。tests/datamodule_tests.cpp:2783 检查损坏身份文件和保存失败时停止监听、明文客户端连接失败。
- tests/ui_tests.cpp:4788 检查控制器切换服务、显示证书指纹、导出按钮可见性和停用后清理。tests/ui_tests.cpp:4865 覆盖安全开关、地址预览、配置往返和旧配置默认值。两种平台模拟缩放 1、1.25、1.5、2 均通过。见 artifacts/v1.30.0-ws-settings-windows-*.png。未手工操作系统另存为窗口。
- 独立 ZIP 清环境启动、版本、配置、文档、CRC、Schannel 插件与校验清单通过。另以 OpenSSL 3.0.15 3 Sep 2024 连接独立包的本地临时端口。先获取本次临时服务公开证书，再作为客户端独立信任源，校验 IP 地址、TLSv1.3 握手、WebSocket 升级、验证码响应与重启指纹。未修改系统信任列表。见 artifacts/v1.30.0-wss-smoke.json。windeployqt 仍报告 Qt 翻译目录不可用。
- ZIP 共 15,074,669 字节，SHA-256 为 e0ba72f3c28ba3bb0050a9fbbbbf52faf853b3acc73f8afafaed471d402baaa6。EXE SHA-256 为 b29e03a801d2e7604237ef8b6be4152d539562d0add1cda241f20437e8a2e4c0。

## v1.30.0 GitHub 发布核验

- 发布提交 5160e1e，已核对远端 main 和 v1.30.0 解引用后的提交。Release 为 https://github.com/jettcck/ActionPanel/releases/tag/v1.30.0。
- 两个附件从公开地址下载后均与本地逐字节一致，ZIP CRC 及其中 ActionPanel.exe 的 SHA-256 与独立启动测试一致。见 artifacts/v1.30.0-remote-verification.json。
- ActionPanel-1.30.0-win-x64.zip 共 15,074,669 字节，SHA-256 为 e0ba72f3c28ba3bb0050a9fbbbbf52faf853b3acc73f8afafaed471d402baaa6。
- SHA256SUMS.txt 共 181 字节，SHA-256 为 bf731c2bca1bc0b61858b7a3b1ef3a3d3024c297e5b74d58e2a42c9b95f5b283。

## v1.31.0 WebSocket 接收文件

- 对照 https://getquicker.net/KC/Manual/Doc/websocketservice 的 sendfile 消息、响应字段和示例文件名，使用文本文件名加二进制消息。默认关闭接收、目录选择、两路并发和 60 秒超时为本项目选择。
- Release 完整 CTest 7/7 通过，用时 107.21 秒。Windows 与离屏分别通过网络 15 项和界面 11 项，计数含初始化与清理。日志见 artifacts/v1.31.0-package.log、artifacts/v1.31.0-{data,ui}-{windows,offscreen}.txt。
- tests/datamodule_tests.cpp:2718 以两个客户端交错上传同名中文文件，验证编号、内容、空文件和成功响应。tests/datamodule_tests.cpp:2776 验证非法文件名、连续文本、断线、关闭接收、目标为文件时保存失败。tests/datamodule_tests.cpp:2850 验证认证前拒收和目录切换断开。tests/ui_tests.cpp:4865 验证接收选项、路径校验、保存往返和旧配置默认值。
- Windows 与离屏分别在 1、1.25、1.5、2 四档模拟缩放下通过设置和广播编辑器测试。Windows 画面见 artifacts/v1.31.0-ws-settings-windows-*.png。未手工操作系统目录选择窗口。
- 独立 ZIP 解压、清环境启动、版本、配置、文档、CRC、运行库和校验清单通过。以 OpenSSL 3.0.15 3 Sep 2024 在本机使用 TLSv1.3 校验证书、IP、重启指纹和验证码，两次各上传 150,000 字节同名文件，逐字节核对保存内容并确认两份文件均保留。非法目录名被拒绝。见 artifacts/v1.31.0-wss-smoke.json。windeployqt 仍报告 Qt 翻译目录不可用。
- ZIP 共 15,082,604 字节，SHA-256 为 de8ebae8f3fc291fb7b04d6a9ddb5b0dc763303c3e644ee48d0d5a354b586131。EXE SHA-256 为 5ef33e94180c739284bb9253ffd6a874861044de65a84fbbc56a9558758fb439。跨设备、原版实机多 DPI 与其他上行操作尚待核对。

## v1.31.0 GitHub 发布核验

- 发布提交 9812d0a，已核对远端 main 和 v1.31.0 解引用后的提交。Release 为 https://github.com/jettcck/ActionPanel/releases/tag/v1.31.0。
- 两个附件从公开地址下载后均与本地逐字节一致，ZIP CRC 及其中 ActionPanel.exe 的 SHA-256 与独立启动测试一致。见 artifacts/v1.31.0-remote-verification.json。
- ActionPanel-1.31.0-win-x64.zip 共 15,082,604 字节，SHA-256 为 de8ebae8f3fc291fb7b04d6a9ddb5b0dc763303c3e644ee48d0d5a354b586131。
- SHA256SUMS.txt 共 181 字节，SHA-256 为 f8e9d3f5a8b9e34e69c9a47b8540309f8fd12347a2587c5f6796bcb9a6de17ba。

## v1.32.0 WebSocket 剪贴板与粘贴

- 参照 [WebSocket 服务](https://getquicker.net/KC/Manual/Doc/websocketservice) 和 [推送服务](https://getquicker.net/KC/Manual/Doc/connection)。图片编码、请求大小限制、剪贴板与粘贴分级开关为本项目选择。
- Release 完整 CTest 7/7 通过，用时 100.58 秒。Windows 与离屏各通过网络 18 项和界面 11 项，计数含初始化与清理。日志见 artifacts/v1.32.0-package.log 和 artifacts/v1.32.0-{data,ui}-{windows,offscreen}.txt。
- tests/datamodule_tests.cpp:2718 验证验证码、权限变更重连、默认 copy、请求编号和粘贴失败回执。tests/datamodule_tests.cpp:2796 使用测试回调核对文本、PNG、JPEG、无效输入、大小限制与并行文件接收。tests/datamodule_tests.cpp:2894 验证离屏复制结果和 Windows 拒绝未授权粘贴后剪贴板序号不变。tests/ui_tests.cpp:4865 验证开关、验证码、旧配置与保存往返。
- Windows 与离屏分别在 1、1.25、1.5、2 四档模拟缩放下通过设置和广播编辑器测试。见 artifacts/v1.32.0-ws-settings-windows-*.png。
- 独立 ZIP 解压、清环境启动、版本、文档、CRC、运行库和清单通过。OpenSSL 3.0.15 3 Sep 2024 本机 TLSv1.3 验证重启证书一致、验证码、两次同名文件各 150,000 字节、拒绝粘贴和无效复制。额外加载测试用 offscreen 平台插件验证复制成功。见 artifacts/v1.32.0-wss-smoke.json。windeployqt 仍报告 Qt 翻译目录不可用。
- ZIP 共 15,088,531 字节，SHA-256 为 f189fdedd40d82706810dfee0dd47238db905aabc3b351d4547a9f7957d76534。EXE SHA-256 为 35074f76fb716a2b241f6598f6543b3de4eb2fed85139a90e2b12f5643806859。未对真实外部窗口发送 Ctrl+V，未验证跨设备、原版图片传输格式和实机多 DPI。

## v1.32.0 GitHub 发布核验

- 发布提交 a836f2c，已核对远端 main 和 v1.32.0 解引用后的提交。Release 为 https://github.com/jettcck/ActionPanel/releases/tag/v1.32.0。
- 两个附件从公开地址下载后均与本地逐字节一致，ZIP CRC 及其中 ActionPanel.exe 的 SHA-256 与独立启动测试一致。见 artifacts/v1.32.0-remote-verification.json。
- ActionPanel-1.32.0-win-x64.zip 共 15,088,531 字节，SHA-256 为 f189fdedd40d82706810dfee0dd47238db905aabc3b351d4547a9f7957d76534。
- SHA256SUMS.txt 共 181 字节，SHA-256 为 5084521a39d1a68d2b49179f15c44ef19c1d21b8b9543d98c362cd6e0d8f6db2。

## v1.33.0 手机浏览器遥控

- 参照 [手机 APP 手册](https://getquicker.net/KC/Manual/Doc/mobile-app) 核对连接入口，沿用本项目的手机浏览器仪表盘。托盘与超级搜索只临时开关服务，启动偏好由设置页管理。
- Release 完整 CTest 7/7 通过，用时 100.90 秒。Windows 与离屏各通过界面 12 项，计数含初始化与清理。见 artifacts/v1.33.0-package.log 和 artifacts/v1.33.0-ui-{windows,offscreen}.txt。
- tests/ui_tests.cpp:4789 验证端口占用、托盘及搜索切换、令牌更换、旧连接关闭、设置页跳转和启动偏好。只在离屏环境检查链接复制内容。tests/ui_tests.cpp:4968 验证既有设置和保存。Windows 和离屏在 1、1.25、1.5、2 四档模拟缩放下通过。见 artifacts/v1.33.0-ws-settings-windows-*.png。
- 独立 ZIP 解压、清环境启动、版本、文档、CRC、运行库与清单通过。本机 HTTP 回环无令牌请求返回 401，使用测试令牌访问首页和动作列表均返回 200。OpenSSL 3.0.15 3 Sep 2024 本机 TLSv1.3 测试验证重启指纹、验证码、文件接收与粘贴权限。额外用 offscreen 插件检查剪贴板。见 artifacts/v1.33.0-wss-smoke.json。windeployqt 仍报告 Qt 翻译目录不可用。
- ZIP 共 15,092,258 字节，SHA-256 为 be37cfb7c001da29dfc29e3936c9863cbca1c46c26cd683d605a516a09607004。EXE SHA-256 为 a5c537e7298f0ef719b43ada7a96852981fb9c5002338fb36e33872ec8317cf7。原版 APP、扫码、多网卡选择、跨设备和实机多 DPI 未验证。

## v1.33.0 GitHub 发布核验

- 发布提交 a8a3d59，已核对远端 main 和 v1.33.0 解引用后的提交。Release 为 https://github.com/jettcck/ActionPanel/releases/tag/v1.33.0。
- 两个附件从公开地址下载后均与本地逐字节一致，ZIP CRC 及其中 ActionPanel.exe 的 SHA-256 与独立启动测试一致。见 artifacts/v1.33.0-remote-verification.json。
- ActionPanel-1.33.0-win-x64.zip 共 15,092,258 字节，SHA-256 为 be37cfb7c001da29dfc29e3936c9863cbca1c46c26cd683d605a516a09607004。
- SHA256SUMS.txt 共 181 字节，SHA-256 为 1b2c8440b109bb959b27bd5f852c674e24c0b8e55b1aa337f2d085da736fa4a6。

## v1.34.0 手机扫码与地址切换

- 对照 [手机 APP 手册](https://getquicker.net/KC/Manual/Doc/mobile-app) 的入口、IP 列表和扫码页。本项目二维码编码浏览器链接，参数页遮挡令牌，采用主面板菜单、托盘和设置页入口。
- Release 完整 CTest 7/7 通过，用时 96.70 秒。Windows 与离屏各通过界面 14 项，计数含初始化和清理。见 artifacts/v1.34.0-package.log 和 artifacts/v1.34.0-ui-{windows,offscreen}.txt。
- tests/ui_tests.cpp:4791 覆盖无地址、单地址、多地址、单击、方向键、数字键、重新选择、超长链接和清除二维码。tests/ui_tests.cpp:4865 验证两份格式信息与回环地址过滤。tests/ui_tests.cpp:4902 核对托盘、设置、复制和更改令牌后的旧窗口关闭。
- Windows 和离屏在 1、1.25、1.5、2 模拟缩放下均通过。ZXing-C++ 3.2.2 独立解码 10 份 33 至 271 字节的测试链接和 8 张扫码页截图，逐字节匹配。见 artifacts/v1.34.0-qr-verification.json。Windows 快速切换仍报告窗口尺寸调整警告，重选后列表高度及说明无重叠断言通过。离屏环境缺少中文字形，文字检查以 Windows 截图为准。
- 独立 ZIP 解压、清环境启动、版本、文档、CRC、运行库与清单通过。本机 HTTP 回环检查令牌和动作列表，OpenSSL 3.0.15 3 Sep 2024 本机 TLSv1.3 验证重启证书、验证码、文件接收与粘贴权限。见 artifacts/v1.34.0-wss-smoke.json。windeployqt 仍报告 Qt 翻译目录不可用。
- ZIP 共 15,102,941 字节，SHA-256 为 5e047dc4409cf6fb3468d9e84b2e19418daf1fbd15b6d01986113a725a30040a。EXE SHA-256 为 cb3b5768d62f9e900807336137ab8f96113a4377ee936d09cfce8ac0bbe5ba14。原版独立 APP、手机跨设备和真实多 DPI 未验证。

## v1.34.0 GitHub 发布核验

- 发布提交 df71c64，已核对远端 main 和 v1.34.0 解引用后的提交。Release 为 https://github.com/jettcck/ActionPanel/releases/tag/v1.34.0。
- 两个附件从公开地址下载后均与本地逐字节一致，ZIP CRC 及其中 ActionPanel.exe 的 SHA-256 与独立启动测试一致。见 artifacts/v1.34.0-remote-verification.json。
- ActionPanel-1.34.0-win-x64.zip 共 15,102,941 字节，SHA-256 为 5e047dc4409cf6fb3468d9e84b2e19418daf1fbd15b6d01986113a725a30040a。
- SHA256SUMS.txt 共 181 字节，SHA-256 为 ee62097e16c4bd6426b7da6981638daa2d3f95b5588962e1aa522473072f6b0a。

## v1.35.0 头像菜单与文字推送

- 对照 [主面板](https://getquicker.net/KC/Manual/Doc/panel-window) 和 [推送服务](https://getquicker.net/KC/Manual/Doc/connection) 增加头像、用户中心、手机入口、推送子菜单、连接状态和独立中继。仅支持复制文字，原版云服务、活动设备切换及其他操作待补。
- 完整 CTest 7/7 通过，用时 99.19 秒。Windows 与离屏各 19 项通过，1、1.25、1.5、2 模拟缩放各 6 项通过，含初始化和清理。见 artifacts/v1.35.0-package.log 和 artifacts/v1.35.0-ui-{windows,offscreen}.txt。ZXing 解码 18 份样本通过。Windows 手机连接页快速切换仍有尺寸调整警告，离屏模式中文字形受限。
- tests/ui_tests.cpp:3069 核对头像与菜单，3136 核对 DPAPI 和地址，3168 核对重连、验证、重名拒绝及离屏剪贴板内容，3242 核对配置窗口和启动连接。Windows 截图见 artifacts/v1.35.0-ws-user-*-windows-1.png 和 artifacts/ws-user-center-windows.png。
- python -B tests/push_relay_tests.py 通过 3 组，覆盖认证、设备分发、同名、超时、断线和回执匹配。独立包的 Python 中继、Chromium 375 像素视口、Qt 离屏 EXE 回环验证错误验证码、无设备、未授权拒绝、允许后写入和过长提示。离屏平台插件取自构建目录。见 artifacts/v1.35.0-relay-smoke.json。未做跨设备和真实多 DPI 实测。
- 独立 ZIP 启动、版本、文档、推送示例、清单、CRC 通过。HTTP 与 TLSv1.3 测试覆盖遥控令牌、证书复用、文件接收与粘贴权限，见 artifacts/v1.35.0-wss-smoke.json。windeployqt 仍报告 Qt 翻译目录不可用。
- ZIP 共 15,123,920 字节，SHA-256 为 d59970602fa451d2520d6292b0f26e4031c1c6bf074dcddc18827e787eefd17b。EXE SHA-256 为 dc149a20ea52bd1afbebee6d038c789951d40c994822bfd216db113c942c6c7f。

## v1.35.0 GitHub 发布核验

- 发布提交 cc51916，已核对远端 main 和 v1.35.0 解引用后的提交。Release 为 https://github.com/jettcck/ActionPanel/releases/tag/v1.35.0。
- 两个附件从公开地址下载后均与本地逐字节一致，ZIP CRC 及其中 ActionPanel.exe 的 SHA-256 与独立启动测试一致。见 artifacts/v1.35.0-remote-verification.json。
- ActionPanel-1.35.0-win-x64.zip 共 15,123,920 字节，SHA-256 为 d59970602fa451d2520d6292b0f26e4031c1c6bf074dcddc18827e787eefd17b。
- SHA256SUMS.txt 共 181 字节，SHA-256 为 efb238b989015e49a46e1f9f494860eb862d90001ffa539c1f19110268610322。

## v1.36.0 活动电脑与在线设备

- 对照 [推送服务](https://getquicker.net/KC/Manual/Doc/connection) 的多台电脑和已连接设备列表。独立中继支持会话激活、默认投递和回退。查询使用 POST 请求体。旧中继不提供活动状态，连接旧中继时仍沿用旧版显示。
- 完整 CTest 7/7 通过，用时 98.25 秒。Windows 与离屏各 20 项通过，1、1.25、1.5、2 模拟缩放各 6 项通过，含初始化和清理。见 artifacts/v1.36.0-package.log 和 artifacts/v1.36.0-ui-{windows,offscreen}.txt。ZXing 解码 18 份样本通过。Windows 手机连接窗口尺寸警告和离屏字形限制仍存在。
- tests/ui_tests.cpp:3069 核对菜单可见性及头像变化，3257 核对确认后激活、切换和断线清理，3303 覆盖旧版中继兼容。见 artifacts/v1.36.0-ws-user-inactive-windows-1.png 和 artifacts/v1.36.0-ws-user-gray-windows-1.png。
- python -B tests/push_relay_tests.py 通过 4 组，覆盖认证、活动顺序、手动切换、旧客户端兼容和断线回退。独立包在本机以两份测试配置运行两个离屏实例，通过 375 像素 Chromium 视口核对设备查询、指定、取消指定、广播和离线回退。见 artifacts/v1.36.0-relay-smoke.json 和 artifacts/v1.36.0-push-devices.png。离屏插件来自构建目录。未测真实手机、跨电脑和多 DPI 实机。
- 独立 ZIP 启动、版本、文档、推送示例、清单、CRC 通过。HTTP 与 TLSv1.3 测试覆盖遥控令牌、证书复用、文件接收与粘贴权限，见 artifacts/v1.36.0-wss-smoke.json。windeployqt 仍报告 Qt 翻译目录不可用。
- ZIP 共 15,126,456 字节，SHA-256 为 85ab866f4d979a1a3b286a152e7f5f106ca7369d0a77357c7c51dc7052476878。EXE SHA-256 为 19ef1f6700969918d3b4881d589d7c0cd179a2cb8a07ab5691a56bddfa2c4830。

## v1.36.0 GitHub 发布核验

- 发布提交 c1c5a67，已核对远端 main 和 v1.36.0 解引用后的提交。Release 为 https://github.com/jettcck/ActionPanel/releases/tag/v1.36.0。
- 两个附件从公开地址下载后均与本地逐字节一致，ZIP CRC 及其中 ActionPanel.exe 的 SHA-256 与独立启动测试一致。见 artifacts/v1.36.0-remote-verification.json。
- ActionPanel-1.36.0-win-x64.zip 共 15,126,456 字节，SHA-256 为 85ab866f4d979a1a3b286a152e7f5f106ca7369d0a77357c7c51dc7052476878。
- SHA256SUMS.txt 共 181 字节，SHA-256 为 cef5b810de261d1eb885e525653f8341a188c765264b220e819ae106ababbd8e。

## v1.37.0 推送回执与设备明细

- 对照 [推送服务](https://getquicker.net/KC/Manual/Doc/connection) 的推送响应格式和时间限制。独立中继保留设备成功标记，增加耗时、错误原因、各设备状态和纯文本响应。回执仅确认复制文字。
- 完整 CTest 7/7 通过，用时 98.73 秒。Windows 与离屏各 20 项通过，1、1.25、1.5、2 模拟缩放各 6 项通过，含初始化和清理。ZXing 独立解码 18 份样本通过。见 artifacts/v1.37.0-package.log 和 artifacts/v1.37.0-ui-{windows,offscreen}.txt。Windows 快速切换手机连接窗口的尺寸警告和离屏字形限制仍存在。
- tests/ui_tests.cpp:3220 验证未授权回执。python -B tests/push_relay_tests.py 通过 5 组，tests/push_relay_tests.py:132 核对部分成功、纯文本和未知错误，162 核对超时、断线与迟到的回执。
- 独立包在本机运行两份配置，一份允许写入，一份拒绝。Chromium 375 像素视口验证两条不同明细、处理耗时、纯文本成功和拒绝、修改用户后清除记录。见 artifacts/v1.37.0-relay-smoke.json 与 artifacts/v1.37.0-push-receipts.png。离屏插件取自构建目录，真实手机、跨电脑和实机多 DPI 未验证。
- 独立 ZIP 启动、版本、文档、推送示例、清单、CRC 通过。HTTP 与 TLSv1.3 测试覆盖遥控令牌、证书复用、文件接收与粘贴权限，见 artifacts/v1.37.0-wss-smoke.json。windeployqt 仍报告 Qt 翻译目录不可用。
- ZIP 共 15,128,397 字节，SHA-256 为 c7f453f4532ec0f48e3f16dc0b3efb1c3d1df5774a58aeb4546d07a9f3a0a88b。EXE SHA-256 为 b0f198d1040db07e270531b7089e9c34d962846d33ab37eb7ff0bd123f2e5875。

## v1.37.0 GitHub 发布核验

- 发布提交 a3d5103，已核对远端 main 和 v1.37.0 解引用后的提交。Release 为 https://github.com/jettcck/ActionPanel/releases/tag/v1.37.0。
- 两个附件从公开地址下载后均与本地逐字节一致，ZIP CRC 及其中 ActionPanel.exe 的 SHA-256 与独立启动测试一致。见 artifacts/v1.37.0-remote-verification.json。
- ActionPanel-1.37.0-win-x64.zip 共 15,128,397 字节，SHA-256 为 c7f453f4532ec0f48e3f16dc0b3efb1c3d1df5774a58aeb4546d07a9f3a0a88b。
- SHA256SUMS.txt 共 181 字节，SHA-256 为 2c0aa0e63e5238a40b4e78e9fcf9eefa8936feeecd983b090f627bf2c3d7046a。

## v1.38.0 手机连接窗口与键盘焦点

- src/phoneconnection.cpp:145 根据可见页面调整窗口，避免隐藏扫码页限制高度。切到二维码后聚焦复制，返回列表后聚焦当前 IP。tests/ui_tests.cpp:5101 增加连续五次往返、焦点、当前行、原生窗口高度和尺寸警告回归检查。
- 完整 CTest 7/7 通过，用时 99.43 秒。Windows 与离屏各 20 项通过，1、1.25、1.5、2 模拟缩放各 6 项通过，含初始化和清理。见 artifacts/v1.38.0-package.log 和 artifacts/v1.38.0-ui-{windows,offscreen}.txt。
- 上一版可复现的 phoneConnectionDialogWindow 尺寸警告在本版 Windows 专项和四档缩放中未复现。两个平台的 8 组初始和返回列表截图尺寸均一致，扫码页高度均更大。见 artifacts/v1.38.0-ws-phone-return-windows-1.png。ZXing 独立解码 18 份样本通过。离屏插件仍报告尺寸提示支持限制，中文显示以 Windows 为准。
- 中继 5 组测试、两个本机离屏实例及 Chromium 手机视口回归通过。离屏插件取自构建目录。未做真实跨设备、多 DPI 对照，独立手机 APP 协议待补。
- 独立 ZIP 启动、版本、文档、推送示例、清单、CRC 通过。HTTP 与 TLSv1.3 测试覆盖遥控令牌、证书复用、文件接收与粘贴权限，见 artifacts/v1.38.0-wss-smoke.json。windeployqt 仍报告 Qt 翻译目录不可用。
- ZIP 共 15,128,947 字节，SHA-256 为 c370d01d09e77326b787770ca7610cc9f6b585a77e153e00b389676e5525e64e。EXE SHA-256 为 2b3f609cd3a05774ef64b6f882334369234020f8228da513269cd91d2897582d。

## v1.38.0 GitHub 发布核验

- 发布提交 fc25ad1，已核对远端 main 和 v1.38.0 解引用后的提交。Release 为 https://github.com/jettcck/ActionPanel/releases/tag/v1.38.0。
- 两个附件从公开地址下载后均与本地逐字节一致，ZIP CRC 及其中 ActionPanel.exe 的 SHA-256 与独立启动测试一致。见 artifacts/v1.38.0-remote-verification.json。
- ActionPanel-1.38.0-win-x64.zip 共 15,128,947 字节，SHA-256 为 c370d01d09e77326b787770ca7610cc9f6b585a77e153e00b389676e5525e64e。
- SHA256SUMS.txt 共 181 字节，SHA-256 为 a5be6295556243222c3200ea1ecce3e345398030392665c41f384fe29218c459。

## v1.39.0 手机扫码打开推送工具

- 根据 [推送服务手册](https://getquicker.net/KC/Manual/Doc/connection) 补齐手机扫码打开推送工具的入口。src/controller.cpp:2120 新增只含 HTTPS 站点首页的预览，支持复制地址、关闭后清除和回环地址提示。
- 完整 CTest 7/7 通过，用时 98.94 秒。Windows 和离屏各 21 项，1、1.25、1.5、2 模拟缩放各 7 项通过，含初始化和清理。见 artifacts/v1.39.0-package.log 和 artifacts/v1.39.0-ui-{windows,offscreen}.txt。
- tests/ui_tests.cpp:3307 覆盖回环地址、查询参数、端口、表单不保存、离屏复制和预览关闭。ZXing 逐字节核对 26 份样本，其中 8 张推送扫码截图解码为 https://relay.example.org:8443/ 。见 artifacts/v1.39.0-qr-verification.json。手机遥控地址列表的 8 组往返截图尺寸一致。
- 5 组中继测试、本机双离屏实例、Chromium 375 像素视口推送回执验证通过。离屏插件取自构建目录，中文字形显示以 Windows 为准。未执行真实手机扫码、跨设备或多 DPI 实机测试。
- 独立 ZIP 启动、版本、文档、推送示例、清单、CRC 通过。HTTP 与 TLSv1.3 测试覆盖遥控令牌、证书复用、文件接收与粘贴权限，见 artifacts/v1.39.0-wss-smoke.json。windeployqt 仍报告 Qt 翻译目录不可用。
- ZIP 共 15,131,387 字节，SHA-256 为 91d6ef3f8c013d028c32c89ae0f069c358b9d0b600787b67788657043f296454。EXE SHA-256 为 f6284c0cbfc11f0f272eed8a06955ae0ff168c013aa27e7bc0b6a8d753989fcf。

## v1.39.0 GitHub 发布核验

- 发布提交 89060ba，已核对远端 main 和 v1.39.0 解引用后的提交。Release 为 https://github.com/jettcck/ActionPanel/releases/tag/v1.39.0。
- 两个附件从公开地址下载后均与本地逐字节一致，ZIP CRC 及其中 ActionPanel.exe 的 SHA-256 与独立启动测试一致。见 artifacts/v1.39.0-remote-verification.json。
- ActionPanel-1.39.0-win-x64.zip 共 15,131,387 字节，SHA-256 为 91d6ef3f8c013d028c32c89ae0f069c358b9d0b600787b67788657043f296454。
- SHA256SUMS.txt 共 181 字节，SHA-256 为 f08268ce7a77c59127dceb7f7c8330f8e12c10f275a84a66ecad86e2794b1bab。

## v1.40.0 清除本机推送配置

- src/controller.cpp:2093 在用户中心增加清除本机推送配置。确认前默认取消，文件移除后停止连接，清空表单并重置权限。tests/ui_tests.cpp:3307 在临时目录验证取消保留配置和在线状态、确认断开、文件移除、重启和重新配置，见 artifacts/v1.40.0-ws-push-clear-windows-1.png。
- 完整 CTest 7/7 通过，用时 102.19 秒。Windows 与离屏各 22 项，1、1.25、1.5、2 模拟缩放各 8 项通过，含初始化和清理。见 artifacts/v1.40.0-package.log 和 artifacts/v1.40.0-ui-{windows,offscreen}.txt。
- ZXing 逐字节核对 26 个样本，含 8 张推送二维码和 8 张手机遥控二维码。8 组地址列表往返截图尺寸一致。中继 5 组测试和本机双实例回环通过。离屏插件取自构建目录，中文字形以 Windows 为准。未执行真实跨设备和多 DPI 实机测试。
- 独立 ZIP 启动、版本、文档、推送示例、清单、CRC 通过。HTTP 与 TLSv1.3 测试覆盖遥控令牌、证书复用、文件接收与粘贴权限，见 artifacts/v1.40.0-wss-smoke.json。windeployqt 仍报告 Qt 翻译目录不可用。
- ZIP 共 15,133,557 字节，SHA-256 为 0a7d0d6de2af44390d6080b7c2858e7139dbdf691a187b77d09a6ea19485e299。EXE SHA-256 为 63adefcdaffa4140a0e001a8862bcb01ee9b92d6500e112d8888bdbe8f29614c。

## v1.40.0 GitHub 发布核验

- 发布提交 d220ce2，已核对远端 main 和 v1.40.0 解引用后的提交。Release 为 https://github.com/jettcck/ActionPanel/releases/tag/v1.40.0。
- 两个附件从公开地址下载后均与本地逐字节一致，ZIP CRC 及其中 ActionPanel.exe 的 SHA-256 与独立启动测试一致。见 artifacts/v1.40.0-remote-verification.json。
- ActionPanel-1.40.0-win-x64.zip 共 15,133,557 字节，SHA-256 为 0a7d0d6de2af44390d6080b7c2858e7139dbdf691a187b77d09a6ea19485e299。
- SHA256SUMS.txt 共 181 字节，SHA-256 为 8f012c479418950ca36cc9e27fb8efc83b57d2e6e6b53e5a8021292bf7a49589。

## v1.41.0 标题栏扫码与推送状态

- 参照 [面板窗口](https://getquicker.net/KC/Manual/Doc/panel-window) 和 [推送服务](https://getquicker.net/KC/Manual/Doc/connection)。src/palettewindow.cpp:433 添加标题栏扫码入口，src/controller.cpp:2017 依据实际监听状态更新。src/pushclient.cpp:155 区分未报告和已确认的活动状态。
- tests/ui_tests.cpp:3153 核对 64 像素按钮宽度下标题栏各控件顺序与边界、空心圆和菜单状态。3355 覆盖缺失或错误类型、迟到通知、拒绝未知状态切换、断线及重新认证。5484 验证端口占用、临时开关、窗口复用及更新令牌。见 artifacts/v1.41.0-ws-phone-toolbar-windows-1.png。
- 完整 CTest 7/7 通过，用时 100.34 秒。Windows 与离屏各 24 项，1、1.25、1.5、2 模拟缩放各 9 项通过，含初始化和清理。见 artifacts/v1.41.0-package.log 和 artifacts/v1.41.0-ui-{windows,offscreen}.txt。
- ZXing 逐字节核对 26 个样本，含 8 张推送二维码和 8 张手机遥控二维码。8 组地址列表往返截图尺寸一致。中继 5 组测试和本机双实例回环通过。离屏插件取自构建目录，中文字形以 Windows 为准。未执行真实跨设备和多 DPI 实机测试。
- 独立 ZIP 启动、版本、文档、推送示例、清单、CRC 通过。HTTP 与 TLSv1.3 测试覆盖遥控令牌、证书复用、文件接收与粘贴权限，见 artifacts/v1.41.0-wss-smoke.json。windeployqt 仍报告 Qt 翻译目录不可用。
- ZIP 共 15,134,671 字节，SHA-256 为 544ab0aa190d2f83a1390f4ef4080887acd400a2fd5ed904119df84494d16648。EXE SHA-256 为 5de2a4bef62d2a3b11604835c029a18be64c05cc8b279120b20f87c24cc16644。

## v1.41.0 GitHub 发布核验

- 发布提交 66e3e9e，已核对远端 main 和 v1.41.0 解引用后的提交。Release 为 https://github.com/jettcck/ActionPanel/releases/tag/v1.41.0。
- 两个附件从公开地址下载后均与本地逐字节一致，ZIP CRC 及其中 ActionPanel.exe 的 SHA-256 与独立启动测试一致。见 artifacts/v1.41.0-remote-verification.json。
- ActionPanel-1.41.0-win-x64.zip 共 15,134,671 字节，SHA-256 为 544ab0aa190d2f83a1390f4ef4080887acd400a2fd5ed904119df84494d16648。
- SHA256SUMS.txt 共 181 字节，SHA-256 为 bb59752896c68ed8d651a2ef6732de36fcfe9c780c7c73c229873775b4ea5ffa。

## v1.42.0 主菜单与动作清单导出

- 按 [主面板公开手册](https://getquicker.net/KC/Manual/Doc/panel-window) 的分组及子菜单调整标题栏主菜单，见 src/palettewindow.cpp:536 和 src/settingswindow.cpp:2134。tests/ui_tests.cpp:3071 通过键盘展开两层菜单并检查图标、命令顺序及信号，反馈链接使用测试处理器接收。见 artifacts/v1.42.0-ws-main-menu-windows-1.png、main-tools 和 main-sync 同名截图。
- tests/ui_tests.cpp:3131 覆盖设置页可见性与焦点、空同步目录、临时文件夹同步、回收站、关于、教程、数据目录、取消和保存 CSV。3210 验证 src/maintenance.cpp:67 的 CSV 字符转义、未放置动作、多位置、快捷键及写入失败。两平台样本通过 Python csv.reader 严格解析。见 artifacts/v1.42.0-csv.json。
- 完整 CTest 7/7 通过，用时 105.63 秒。Windows 与离屏各 27 项，1、1.25、1.5、2 模拟缩放各 10 项通过，含初始化和清理。见 artifacts/v1.42.0-package.log 和 artifacts/v1.42.0-ui-{windows,offscreen}.txt。
- ZXing 逐字节核对 26 个样本，含 8 张推送二维码和 8 张手机遥控二维码。8 组地址列表往返截图尺寸一致。中继 5 组测试和本机双实例回环通过。离屏插件取自构建目录，中文字形以 Windows 为准。未执行真实跨设备和多 DPI 实机测试。
- 独立 ZIP 启动、版本、文档、推送示例、清单、CRC 通过。HTTP 与 TLSv1.3 测试覆盖遥控令牌、证书复用、文件接收与粘贴权限，见 artifacts/v1.42.0-wss-smoke.json。windeployqt 仍报告 Qt 翻译目录不可用。
- ZIP 共 15,147,651 字节，SHA-256 为 9983a1027e3e66bae2b2ba0bf9c3f89227b82950d2cd7b0f35360fc1a3cf0169。EXE SHA-256 为 ccf918bc254b61f0232d28e78278025aaddde2a2df3dc96843f2798e4188d531。

## v1.42.0 GitHub 发布核验

- 发布提交 bc44227，已核对远端 main 和 v1.42.0 解引用后的提交。Release 为 https://github.com/jettcck/ActionPanel/releases/tag/v1.42.0。
- 两个附件从公开地址下载后均与本地逐字节一致，ZIP CRC 及其中 ActionPanel.exe 的 SHA-256 与独立启动测试一致。见 artifacts/v1.42.0-remote-verification.json。
- ActionPanel-1.42.0-win-x64.zip 共 15,147,651 字节，SHA-256 为 9983a1027e3e66bae2b2ba0bf9c3f89227b82950d2cd7b0f35360fc1a3cf0169。
- SHA256SUMS.txt 共 181 字节，SHA-256 为 b83d480dffbceb6496ec99c16f134d21abfe6bfc34542ca82b892ad2864c8b05。

## v1.43.0 数据同步历史与拉取保护

- 参照 [数据同步手册](https://getquicker.net/KC/Manual/Doc/data-sync) 补齐主菜单入口、维护页和标题栏状态，见 src/settingswindow.cpp:897、src/palettewindow.cpp:1134、src/controller.cpp:2452。tests/ui_tests.cpp:3071 检查状态图标布局、旋转、可访问名称、禁用和页面焦点。截图 artifacts/v1.43.0-ws-sync-history-windows-1.png 为展示样本，实际结果由临时配置测试生成。
- src/ecosystem.cpp:171、247 和 src/actionstore.cpp:44 检查大小、反序列化、并发编辑、备份和时间戳。tests/core_tests.cpp:1730、1796 覆盖坏文件、超限、备份失败不覆盖、目录保留和 100 条历史隔离。核心专项含初始化清理共 5 项通过。见 artifacts/v1.43.0-core.txt。
- tests/ui_tests.cpp:3142、3182 在临时目录验证首次选择目录拉取较新配置、菜单、超级搜索、设置、失败和重启后的状态、备份与恢复。CSV 由 Python csv.reader 核对。浏览器回环使用本机 Edge 的无头模式。
- 完整 CTest 7/7 通过，用时 102.61 秒。Windows 与离屏各 30 项，1、1.25、1.5、2 模拟缩放各 11 项通过，含初始化和清理。见 artifacts/v1.43.0-package.log 和 artifacts/v1.43.0-ui-{windows,offscreen}.txt。
- ZXing 逐字节核对 26 个样本，含 8 张推送二维码和 8 张手机遥控二维码。8 组地址列表往返截图尺寸一致。中继 5 组测试和本机双实例回环通过。离屏插件取自构建目录，中文字形以 Windows 为准。未执行真实跨设备和多 DPI 实机测试。
- 独立 ZIP 启动、版本、文档、推送示例、清单、CRC 通过。HTTP 与 TLSv1.3 测试覆盖遥控令牌、证书复用、文件接收与粘贴权限，见 artifacts/v1.43.0-wss-smoke.json。windeployqt 仍报告 Qt 翻译目录不可用。
- ZIP 共 15,164,204 字节，SHA-256 为 7a4348837efd0428ffd61b7e320b94afdd35efcacbf21db8495a3113fab6e1d3。EXE SHA-256 为 405969e636413e3faeb3a32b08aa0d3c2237f653f121ceaa519882b1ac82e7a8。

## v1.43.0 GitHub 发布核验

- 发布提交 e981134，已核对远端 main 和 v1.43.0 解引用后的提交。Release 为 https://github.com/jettcck/ActionPanel/releases/tag/v1.43.0。
- 两个附件从公开地址下载后均与本地逐字节一致，ZIP CRC 及其中 ActionPanel.exe 的 SHA-256 与独立启动测试一致。见 artifacts/v1.43.0-remote-verification.json。
- ActionPanel-1.43.0-win-x64.zip 共 15,164,204 字节，SHA-256 为 7a4348837efd0428ffd61b7e320b94afdd35efcacbf21db8495a3113fab6e1d3。
- SHA256SUMS.txt 共 181 字节，SHA-256 为 b771bc4bbd8b2bcebf6444330689f0ffc1264fd4cff20b50f49a8984196d3cb8。

## v1.44.0 重置文本悬浮窗位置

- 参照 [面板窗口](https://getquicker.net/KC/Manual/Doc/panel-window) 的工具子菜单增加位置重置。src/palettewindow.cpp:608、src/controller.cpp:1891、src/floatingwindow.cpp:153 和 src/settingswindow.cpp:2108 负责菜单、保存后移动、工作区坐标和设置列表更新。见 artifacts/v1.44.0-ws-main-tools-windows-1.png。
- tests/ui_tests.cpp:6766、6780 在模拟负坐标工作区和临时配置中检查超大便签、重置、幂等、无便签、进程过滤、未提交的标题、保留按钮和宫格、重启以及写入失败回退。离屏专项含初始化和清理共 7 项通过，见 artifacts/v1.44.0-target.txt。CSV 由 Python csv.reader 核对，浏览器回环使用本机 Edge 的无头模式。
- 完整 CTest 7/7 通过，用时 102.06 秒。Windows 与离屏各 33 项，1、1.25、1.5、2 模拟缩放各 11 项通过，含初始化和清理。见 artifacts/v1.44.0-package.log 和 artifacts/v1.44.0-ui-{windows,offscreen}.txt。
- ZXing 逐字节核对 26 个样本，含 8 张推送二维码和 8 张手机遥控二维码。8 组地址列表往返截图尺寸一致。中继 5 组测试和本机双实例回环通过。离屏插件取自构建目录，中文字形以 Windows 为准。未执行真实跨设备和多 DPI 实机测试。
- 独立 ZIP 启动、版本、文档、推送示例、清单、CRC 通过。HTTP 与 TLSv1.3 测试覆盖遥控令牌、证书复用、文件接收与粘贴权限，见 artifacts/v1.44.0-wss-smoke.json。windeployqt 仍报告 Qt 翻译目录不可用。
- ZIP 共 15,167,053 字节，SHA-256 为 d75d445a6d1d3c7fcebd4f61247641de0b84ec1082f72568f7201f0f5df67595。EXE SHA-256 为 78b74efa4a6e17dabda5a939d5244fdeeb2b0df669e53cf154ce0c95e7b86e87。

## v1.44.0 GitHub 发布核验

- 发布提交 486d2e2，已核对远端 main 和 v1.44.0 解引用后的提交。Release 为 https://github.com/jettcck/ActionPanel/releases/tag/v1.44.0。
- 两个附件从公开地址下载后均与本地逐字节一致，ZIP CRC 及其中 ActionPanel.exe 的 SHA-256 与独立启动测试一致。见 artifacts/v1.44.0-remote-verification.json。
- ActionPanel-1.44.0-win-x64.zip 共 15,167,053 字节，SHA-256 为 d75d445a6d1d3c7fcebd4f61247641de0b84ec1082f72568f7201f0f5df67595。
- SHA256SUMS.txt 共 181 字节，SHA-256 为 f1d9634dba7b8f1ef59c90fcbba96f50226b2b68715ab56d3eefbe8851d25ac1。

## v1.45.0 键盘状态检测与热键复位

- 对照 reference/panel-window.md:78 和 reference/powerkeys.md:187-193。src/keyboardstatus.cpp:11 手动检测和复测，src/platform.cpp:395 发送前复核按键，src/controller.cpp:1893 和 src/paneltrigger.cpp:329 清理待处理的快捷键、组合键、长按与文本输入状态。
- tests/ui_tests.cpp:3274 使用模拟按键测试释放范围、失败提示和隐藏后清空，3343 从主菜单打开单实例窗口，核对双击与组合键复位。未执行真实硬件卡键或系统抬键测试。首次布局重叠已修正，四档模拟缩放检查文字、按钮和列表位置，见 artifacts/v1.45.0-ws-keyboard-windows-1.png、keyboard-empty 和 main-tools 同名截图。CSV 经 Python csv.reader 核验，浏览器回环使用本机 Edge 无头模式。
- 完整 CTest 7/7 通过，用时 101.01 秒。Windows 与离屏各 35 项，1、1.25、1.5、2 模拟缩放各 12 项通过，含初始化和清理。见 artifacts/v1.45.0-package.log 和 artifacts/v1.45.0-ui-{windows,offscreen}.txt。
- ZXing 逐字节核对 26 个样本，含 8 张推送二维码和 8 张手机遥控二维码。8 组地址列表往返截图尺寸一致。中继 5 组测试和本机双实例回环通过。离屏插件取自构建目录，中文字形以 Windows 为准。未执行真实跨设备和多 DPI 实机测试。
- 独立 ZIP 启动、版本、文档、推送示例、清单、CRC 通过。HTTP 与 TLSv1.3 测试覆盖遥控令牌、证书复用、文件接收与粘贴权限，见 artifacts/v1.45.0-wss-smoke.json。windeployqt 仍报告 Qt 翻译目录不可用。
- ZIP 共 15,173,804 字节，SHA-256 为 e4da8122aa6a2701b5cd2642b77aa5a449b3f3d404ac5c3015c3326a4e981634。EXE SHA-256 为 2822f577109860c442dbce3e980441ac256492f8f37978c0ed265f4b89a8485d。

## v1.45.0 GitHub 发布核验

- 发布提交 5e57cc6，已核对远端 main 和 v1.45.0 解引用后的提交。Release 为 https://github.com/jettcck/ActionPanel/releases/tag/v1.45.0。
- 两个附件从公开地址下载后均与本地逐字节一致，ZIP CRC 及其中 ActionPanel.exe 的 SHA-256 与独立启动测试一致。见 artifacts/v1.45.0-remote-verification.json。
- ActionPanel-1.45.0-win-x64.zip 共 15,173,804 字节，SHA-256 为 e4da8122aa6a2701b5cd2642b77aa5a449b3f3d404ac5c3015c3326a4e981634。
- SHA256SUMS.txt 共 181 字节，SHA-256 为 5f144dde5011963ac2e9e2143d9001bcd7bb75d1744dbdaa848a8a793753c728。

## v1.46.0 标题栏图钉开关

- 参照 reference/panel-window.md:132-145。src/settingswindow.cpp:248 增加外观选项，src/model.cpp:703、908 读写 showPinButton，src/palettewindow.cpp:671、791 在关闭图钉时解除置顶，保留现有翻页、Ctrl 和拖动逻辑。
- tests/ui_tests.cpp:4143 覆盖旧配置、非布尔值、临时文件保存与恢复、隐藏禁用、解除置顶、恢复默认以及已钉住时重载配置。截图见 artifacts/v1.46.0-ws-pin-settings-windows-1.png、pin-on 和 pin-off。CSV 经 Python csv.reader 核验，浏览器回环使用本机 Edge 无头模式。
- 完整 CTest 7/7 通过，用时 101.74 秒。Windows 与离屏各 36 项，1、1.25、1.5、2 模拟缩放各 13 项通过，含初始化和清理。见 artifacts/v1.46.0-package.log 和 artifacts/v1.46.0-ui-{windows,offscreen}.txt。
- ZXing 逐字节核对 26 个样本，含 8 张推送二维码和 8 张手机遥控二维码。8 组地址列表往返截图尺寸一致。中继 5 组测试和本机双实例回环通过。离屏插件取自构建目录，中文字形以 Windows 为准。未执行真实跨设备和多 DPI 实机测试。
- 独立 ZIP 启动、版本、文档、推送示例、清单、CRC 通过。HTTP 与 TLSv1.3 测试覆盖遥控令牌、证书复用、文件接收与粘贴权限，见 artifacts/v1.46.0-wss-smoke.json。windeployqt 仍报告 Qt 翻译目录不可用。
- ZIP 共 15,174,587 字节，SHA-256 为 7c64a8adce6b1a76ff032e902045138ffc419f36c5679e769d1e46757efbb0ed。EXE SHA-256 为 300f3ece7c1ed20c8e3a83081b159de3eaf728eeb9fc51e46bbbb2e7ddd4e86c。

## v1.46.0 GitHub 发布核验

- 发布提交 6b6ade2，已核对远端 main 和 v1.46.0 解引用后的提交。Release 为 https://github.com/jettcck/ActionPanel/releases/tag/v1.46.0。
- 两个附件从公开地址下载后均与本地逐字节一致，ZIP CRC 及其中 ActionPanel.exe 的 SHA-256 与独立启动测试一致。见 artifacts/v1.46.0-remote-verification.json。
- ActionPanel-1.46.0-win-x64.zip 共 15,174,587 字节，SHA-256 为 7c64a8adce6b1a76ff032e902045138ffc419f36c5679e769d1e46757efbb0ed。
- SHA256SUMS.txt 共 181 字节，SHA-256 为 dbb39768072f3d121f8a04778be95bf5adfdca27b4198d5160acb572bc5c82a0。

## v1.47.0 搜索图钉与中键保留结果

- 参照 reference/searching.md:204、227-229。src/supersearch.cpp:552、644 实现图钉与保留结果，src/paneltrigger.cpp:375 根据窗口区分中键事件。tests/circle_tests.cpp:69 用 Windows 窗口和合成事件验证截图及主面板不抢中键。双平台各 3 项含初始化与清理，见 artifacts/v1.47.0-circle-windows.txt。未执行物理鼠标测试。
- tests/ui_tests.cpp:4143 验证跨行松开、保留选择、普通执行、钉住、命令、打开目标的信号和 Esc。修复了初次布局时结果列表未创建就被访问的问题。截图见 artifacts/v1.47.0-ws-search-pin-windows-1.png。CSV 由 Python csv.reader 核验，浏览器回环使用本机 Edge 无头模式。
- 完整 CTest 7/7 通过，用时 101.16 秒。Windows 与离屏各 37 项，1、1.25、1.5、2 模拟缩放各 14 项通过，含初始化和清理。见 artifacts/v1.47.0-package.log 和 artifacts/v1.47.0-ui-{windows,offscreen}.txt。
- ZXing 逐字节核对 26 个样本，含 8 张推送二维码和 8 张手机遥控二维码。8 组地址列表往返截图尺寸一致。中继 5 组测试和本机双实例回环通过。离屏插件取自构建目录，中文字形以 Windows 为准。未执行真实跨设备和多 DPI 实机测试。
- 独立 ZIP 启动、版本、文档、推送示例、清单、CRC 通过。HTTP 与 TLSv1.3 测试覆盖遥控令牌、证书复用、文件接收与粘贴权限，见 artifacts/v1.47.0-wss-smoke.json。windeployqt 仍报告 Qt 翻译目录不可用。
- ZIP 共 15,176,236 字节，SHA-256 为 4eb6ca4f82c70839a30a9d623b209a264f699b051b74d6723579c432ef63493b。EXE SHA-256 为 b2aae65ff699bacf12c1ec1e56e7d413142504f461a40acb2e1051b4c119a7b6。

## v1.47.0 GitHub 发布核验

- 发布提交 e46957a，已核对远端 main 和 v1.47.0 解引用后的提交。Release 为 https://github.com/jettcck/ActionPanel/releases/tag/v1.47.0。
- 两个附件从公开地址下载后均与本地逐字节一致，ZIP CRC 及其中 ActionPanel.exe 的 SHA-256 与独立启动测试一致。见 artifacts/v1.47.0-remote-verification.json。
- ActionPanel-1.47.0-win-x64.zip 共 15,176,236 字节，SHA-256 为 4eb6ca4f82c70839a30a9d623b209a264f699b051b74d6723579c432ef63493b。
- SHA256SUMS.txt 共 181 字节，SHA-256 为 392f6f8d873b180c5b62b3bc00840ace512d3c989bbde28bf9eeef46283096f6。

## v1.48.0 搜索结果菜单与分组导航

- 参照 reference/searching.md:198-209、216-231。src/supersearch.cpp:681 按类型首次出现顺序跳转，699 构建与当前结果相符的菜单。输入框光标未到末尾时保留右移编辑行为。
- tests/ui_tests.cpp:4143 在临时窗口验证首尾、Alt 序号、越界、正反分组切换、按键开关菜单、右击选择、回车执行、保留窗口及变更查询关闭旧菜单。见 artifacts/v1.48.0-ws-search-menu-windows-1.png。CSV 由 Python csv.reader 核验，浏览器回环使用本机 Edge 无头模式。
- 首轮打包 6/7，离屏剪贴板用例等待 Windows 序列变化超时，同会话 OpenClipboard 返回错误 5。src/systemmodules.cpp:1503 按平台使用 Qt dataChanged 或原生序列号。tests/datamodule_tests.cpp:1996 通过当前平台写入和校验文本，保留 Windows 序列号断言。离屏用例独立复跑三次通过，见 artifacts/v1.48.0-clip-isolated-1.txt 等。Windows 原生剪贴板写入验证未执行。
- 完整 CTest 7/7 通过，用时 102.79 秒。Windows 与离屏各 38 项，1、1.25、1.5、2 模拟缩放各 15 项通过，含初始化和清理。见 artifacts/v1.48.0-package.log 和 artifacts/v1.48.0-ui-{windows,offscreen}.txt。
- ZXing 逐字节核对 26 个样本，含 8 张推送二维码和 8 张手机遥控二维码。8 组地址列表往返截图尺寸一致。中继 5 组测试和本机双实例回环通过。离屏插件取自构建目录，中文字形以 Windows 为准。未执行真实跨设备和多 DPI 实机测试。
- 独立 ZIP 启动、版本、文档、推送示例、清单、CRC 通过。HTTP 与 TLSv1.3 测试覆盖遥控令牌、证书复用、文件接收与粘贴权限，见 artifacts/v1.48.0-wss-smoke.json。windeployqt 仍报告 Qt 翻译目录不可用。
- ZIP 共 15,179,382 字节，SHA-256 为 65e2495a1ea6b163e6436d3894d44e8f9c3c50d868d4b79f8ccc499ad243f68b。EXE SHA-256 为 66d80ee1ffcae8477d431b6e73fc107ceef770b74a8e35c1117839f96cef3969。

## v1.48.0 GitHub 发布核验

- 发布提交 664d95e，已核对远端 main 和 v1.48.0 解引用后的提交。Release 为 https://github.com/jettcck/ActionPanel/releases/tag/v1.48.0。
- 两个附件从公开地址下载后均与本地逐字节一致，ZIP CRC 及其中 ActionPanel.exe 的 SHA-256 与独立启动测试一致。见 artifacts/v1.48.0-remote-verification.json。
- ActionPanel-1.48.0-win-x64.zip 共 15,179,382 字节，SHA-256 为 65e2495a1ea6b163e6436d3894d44e8f9c3c50d868d4b79f8ccc499ad243f68b。
- SHA256SUMS.txt 共 181 字节，SHA-256 为 8d6ebad5507eba5fc46b425fb60c9528a9cfd428b4e0b1fb31abca4d960dabff。

## v1.49.0 搜索拖放与复制为动作

- 对照 reference/searching.md:232-239。src/supersearch.cpp:510 按结果类型生成复制数据，791 提供复制为动作的菜单项，860 请求生成悬浮按钮。src/controller.cpp:1044 校验动作和屏幕并保存，src/settingswindow.cpp:2097 单独追加设置行。
- tests/ui_tests.cpp:4143 覆盖网址、计算、命令、本地目标、失效路径、仅复制和离屏粘贴回读，4218 覆盖拖动预览、取消、落点、设置草稿、过期动作 ID 和重启。见 artifacts/v1.49.0-ws-search-drag-windows-1.png。未执行真实第三方拖放或 Windows 剪贴板写入。
- 完整 CTest 7/7 通过，用时 109.06 秒。Windows 与离屏各 40 项，1、1.25、1.5、2 模拟缩放各 17 项通过，含初始化和清理。见 artifacts/v1.49.0-package.log 和 artifacts/v1.49.0-ui-{windows,offscreen}.txt。
- ZXing 逐字节核对 26 个样本，含 8 张推送二维码和 8 张手机遥控二维码。8 组地址列表往返截图尺寸一致。中继 5 组测试和本机双实例回环通过。离屏插件取自构建目录，中文字形以 Windows 为准。未执行真实跨设备和多 DPI 实机测试。
- 独立 ZIP 启动、版本、文档、推送示例、清单、CRC 通过。HTTP 与 TLSv1.3 测试覆盖遥控令牌、证书复用、文件接收与粘贴权限，见 artifacts/v1.49.0-wss-smoke.json。windeployqt 仍报告 Qt 翻译目录不可用。
- ZIP 共 15,185,363 字节，SHA-256 为 985267339123fcc47e4ad5afcea5b9a2c4607d6cf22efa781d1a4e741d4bf377。EXE SHA-256 为 b42bb51ba1c2cc7eca26a68f120c60f1bec861d8258ca7f12ea800b7fe4f5c39。

## v1.49.0 GitHub 发布核验

- 发布提交 191b187，已核对远端 main 和 v1.49.0 解引用后的提交。Release 为 https://github.com/jettcck/ActionPanel/releases/tag/v1.49.0。
- 两个附件从公开地址下载后均与本地逐字节一致，ZIP CRC 及其中 ActionPanel.exe 的 SHA-256 与独立启动测试一致。见 artifacts/v1.49.0-remote-verification.json。
- ActionPanel-1.49.0-win-x64.zip 共 15,185,363 字节，SHA-256 为 985267339123fcc47e4ad5afcea5b9a2c4607d6cf22efa781d1a4e741d4bf377。
- SHA256SUMS.txt 共 181 字节，SHA-256 为 753ddc9c5b0241b8425f45eb9decfa24867e7d05b1c9be45129bee1636a5e50b。

## v1.50.0 搜索框传递动作参数

- 对照 reference/searching.md:253-261 和 https://getquicker.net/KC/Help/Doc/search-adv 的简单传递。src/supersearch.cpp:705 进入传参，726 返回原查询，965 提交。src/controller.cpp:1044 复用已有执行器。
- tests/ui_tests.cpp:4143 以临时配置运行动作，等待完成日志后检查文件全文，覆盖中文、前后空格、加号、百分号、参数为空、动作失效、钉住、取消和恢复选择。首轮测试过早关窗导致动作取消，已调整为等到成功完成。见 artifacts/v1.50.0-ws-search-params-windows-1.png。
- 完整 CTest 7/7 通过，用时 106.24 秒。Windows 与离屏各 41 项，1、1.25、1.5、2 模拟缩放各 18 项通过，含初始化和清理。见 artifacts/v1.50.0-package.log 和 artifacts/v1.50.0-ui-{windows,offscreen}.txt。
- ZXing 逐字节核对 26 个样本，含 8 张推送二维码和 8 张手机遥控二维码。8 组地址列表往返截图尺寸一致。中继 5 组测试和本机双实例回环通过。离屏插件取自构建目录，中文字形以 Windows 为准。未执行真实跨设备和多 DPI 实机测试。
- 独立 ZIP 启动、版本、文档、推送示例、清单、CRC 通过。HTTP 与 TLSv1.3 测试覆盖遥控令牌、证书复用、文件接收与粘贴权限，见 artifacts/v1.50.0-wss-smoke.json。windeployqt 仍报告 Qt 翻译目录不可用。
- ZIP 共 15,188,291 字节，SHA-256 为 ec5bd6f95159c56647835802300061f9e0df7333f819d96250a8e2b9938180d2。EXE SHA-256 为 2e15cb5ac3d4d702f2507e5244e9b7f0108b2b34f45080f9b67a198069d50be2。

## v1.50.0 GitHub 发布核验

- 发布提交 196a5fe，已核对远端 main 和 v1.50.0 解引用后的提交。Release 为 https://github.com/jettcck/ActionPanel/releases/tag/v1.50.0。
- 两个附件从公开地址下载后均与本地逐字节一致，ZIP CRC 及其中 ActionPanel.exe 的 SHA-256 与独立启动测试一致。见 artifacts/v1.50.0-remote-verification.json。
- ActionPanel-1.50.0-win-x64.zip 共 15,188,291 字节，SHA-256 为 ec5bd6f95159c56647835802300061f9e0df7333f819d96250a8e2b9938180d2。
- SHA256SUMS.txt 共 181 字节，SHA-256 为 981b26072117d77e72f7c50d6e7cff3cb136a8ca31ae417ba030930af26f215e。

## v1.51.0 搜索历史与复制快捷键

- 参照 reference/searching.md:286-303。src/supersearch.cpp:676 进入新会话时清理历史索引，src/supersearch.cpp:782 记录执行查询，src/supersearch.cpp:812 浏览历史，src/supersearch.cpp:837 处理复制与 F1 提示。动作参数提交路径不调用历史记录。
- tests/ui_tests.cpp:4143 覆盖 Alt 正反浏览、草稿恢复、重复查询去重、参数排除、Ctrl+C 选区和结果复制、Ctrl+Shift+C 文件 URL、失效文件保护及 F1 提示。见 artifacts/v1.51.0-ws-search-help-windows-1.png。未执行真实 Windows 文件对话框 Ctrl+G 联动。
- 完整 CTest 7/7 通过，用时 104.81 秒。Windows 与离屏各 42 项，1、1.25、1.5、2 模拟缩放各 19 项通过，含初始化和清理。见 artifacts/v1.51.0-package.log 和 artifacts/v1.51.0-ui-{windows,offscreen}.txt。
- ZXing 逐字节核对 26 个样本，8 组地址列表往返截图尺寸一致。中继 5 组测试和本机双实例回环通过。离屏插件取自构建目录，中文字形以 Windows 为准。未执行真实跨设备和多 DPI 实机测试。
- 独立 ZIP 启动、版本、文档、推送示例、清单、CRC 通过。HTTP 与 TLSv1.3 测试覆盖遥控令牌、证书复用、文件接收与粘贴权限，见 artifacts/v1.51.0-wss-smoke.json。windeployqt 仍报告 Qt 翻译目录不可用。
- ZIP 共 15,189,754 字节，SHA-256 为 fe6c5631996970713cb6eeb0dee987e49f38f8d73451b387edc7e9b054e12048。EXE SHA-256 为 c953433a25e19a1f47c95fe88459d9df87ce72eda3d3badb144527fb32c542bf。

## v1.51.0 GitHub 发布核验

- 发布功能提交 4a1dce1，文档核验提交 6403820。已核对远端 main 和 v1.51.0 标签解引用后的提交。Release 为 https://github.com/jettcck/ActionPanel/releases/tag/v1.51.0。
- 两个附件从公开地址下载后均与本地逐字节一致，ZIP CRC 及其中 ActionPanel.exe 的 SHA-256 与独立启动测试一致。见 artifacts/v1.51.0-remote-verification.json。
- ActionPanel-1.51.0-win-x64.zip 共 15,189,754 字节，SHA-256 为 fe6c5631996970713cb6eeb0dee987e49f38f8d73451b387edc7e9b054e12048。
- SHA256SUMS.txt 共 181 字节，SHA-256 为 036f65ce71d945c90ad87f6ef6bb162f192ec4eb95f2cb96733aa88112c0b77e。

## v1.52.0 动作实时搜索

- 完整 CTest 7/7 通过，耗时 117.06 秒。Windows 和离屏搜索专项各 12 项通过，含初始化与清理。日志见 artifacts/v1.52.0-package.log、artifacts/v1.52.0-search-windows.txt 和 artifacts/v1.52.0-search-offscreen.txt。
- 独立 ZIP 在清除 Qt 环境后启动，版本、PE 版本、配置创建、README、ALIGNMENT、CRC 与清单核对通过。记录见 artifacts/v1.52.0-package-smoke.json。未执行物理多屏和第三方应用焦点测试。
- ActionPanel-1.52.0-win-x64.zip 共 15,219,688 字节，SHA-256 为 8a5f3e69b69961b43e7a7d656e7e1a2148eebf26ca8e1251b2b72aeb62cb0906。EXE SHA-256 为 a0c48f411382729027370f9f286285d87e658a9b16132dfb58fc15dd2ff31c60。

### v1.52.0 公开发布核验

- 远端 main 和标签解引用到提交 7a4bd37，发布页为 https://github.com/jettcck/ActionPanel/releases/tag/v1.52.0。
- ZIP 和 SHA256SUMS.txt 通过公开链接下载并逐字节比对，均与本地一致。包内 EXE 摘要及 CRC 通过。核验记录见 artifacts/v1.52.0-remote-verification.json。

## v1.53.0 搜索框位置与宽度

- 完整 CTest 7/7 通过，耗时 119.76 秒。Windows 和离屏搜索专项各 14 项通过，含初始化与清理。日志见 artifacts/v1.53.0-package.log、artifacts/v1.53.0-search-windows.txt 和 artifacts/v1.53.0-search-offscreen.txt。
- 独立 ZIP 在清除 Qt 环境后启动，版本、PE 版本、配置创建、README、ALIGNMENT、CRC 与清单核对通过。记录见 artifacts/v1.53.0-package-smoke.json。未执行物理多屏和第三方应用焦点测试。
- ActionPanel-1.53.0-win-x64.zip 共 15,224,506 字节，SHA-256 为 9896930ab96ec5310f8573595e8e5998a4f03a9ad09385d2a30aad223da28ef6。EXE SHA-256 为 3c0c8535969a5e5ca00e95b8043d8bd52c889f7e2780348e5844a9b74d2d574a。

### v1.53.0 公开发布核验

- 远端 main 和标签解引用到提交 fe6a969，发布页为 https://github.com/jettcck/ActionPanel/releases/tag/v1.53.0。
- ZIP 和 SHA256SUMS.txt 通过公开链接下载并逐字节比对，均与本地一致。包内 EXE 摘要及 CRC 通过。核验记录见 artifacts/v1.53.0-remote-verification.json。

## v1.54.0 搜索范围与设置页直达

- 完整 CTest 7/7 通过，耗时 125.86 秒。Windows 和离屏搜索专项各 16 项通过，含初始化与清理。日志见 artifacts/v1.54.0-package.log、artifacts/v1.54.0-search-windows.txt 和 artifacts/v1.54.0-search-offscreen.txt。
- 独立 ZIP 在清除 Qt 环境后启动，版本、PE 版本、配置创建、README、ALIGNMENT、CRC 与清单核对通过。记录见 artifacts/v1.54.0-package-smoke.json。未执行物理多屏和第三方应用焦点测试。
- ActionPanel-1.54.0-win-x64.zip 共 15,233,470 字节，SHA-256 为 36ef5ce253b87434036ac35ddb5f99cea950473c29e6a4629581639a4e87845a。EXE SHA-256 为 ffd3e14b8a77d568a2aa1ede59c0fd85c847859222dce1d7640d450544104e0d。

### v1.54.0 公开发布核验

- 远端 main 和标签解引用到提交 e02e085，发布页为 https://github.com/jettcck/ActionPanel/releases/tag/v1.54.0。
- ZIP 和 SHA256SUMS.txt 通过公开链接下载并逐字节比对，均与本地一致。包内 EXE 摘要及 CRC 通过。核验记录见 artifacts/v1.54.0-remote-verification.json。

## v1.55.0 最近编辑和安装的动作

- 完整 CTest 7/7 通过，耗时 118.76 秒。Windows 和离屏搜索专项各 17 项通过，含初始化与清理。日志见 artifacts/v1.55.0-package.log、artifacts/v1.55.0-search-windows.txt 和 artifacts/v1.55.0-search-offscreen.txt。
- 独立 ZIP 在清除 Qt 环境后启动，版本、PE 版本、配置创建、README、ALIGNMENT、CRC 与清单核对通过。记录见 artifacts/v1.55.0-package-smoke.json。未执行物理多屏和第三方应用焦点测试。
- ActionPanel-1.55.0-win-x64.zip 共 15,235,202 字节，SHA-256 为 66670d91b7c23f19aef0a0f06218112409ba7d043c87c831abd5adcb29f230ba。EXE SHA-256 为 3e8b6fea0fc04ae8ea697aa1f4bc851a3e2fe7da9d1162d2477b0bb6b7881748。

### v1.55.0 公开发布核验

- 远端 main 和标签解引用到提交 33f6026，发布页为 https://github.com/jettcck/ActionPanel/releases/tag/v1.55.0。
- ZIP 和 SHA256SUMS.txt 通过公开链接下载并逐字节比对，均与本地一致。包内 EXE 摘要及 CRC 通过。核验记录见 artifacts/v1.55.0-remote-verification.json。

## v1.56.0 搜索结果填写文件对话框

- 完整 CTest 7/7 通过，耗时 80.08 秒。Windows 和离屏搜索专项各 18 项通过，含初始化与清理。日志见 artifacts/v1.56.0-package.log、artifacts/v1.56.0-search-windows.txt 和 artifacts/v1.56.0-search-offscreen.txt。
- 独立 ZIP 在清除 Qt 环境后启动，版本、PE 版本、配置创建、README、ALIGNMENT、CRC 与清单核对通过。记录见 artifacts/v1.56.0-package-smoke.json。跨进程 Windows 打开对话框的路径写入、焦点返回和手动确认通过。另存为已识别控件，测试进程未取得前台，完整写入待复核。物理多屏未执行。
- ActionPanel-1.56.0-win-x64.zip 共 15,237,384 字节，SHA-256 为 233e389d51de5214038e7b5faf686cf4bccaf2c68f5c927e1e297f0019a8e2ea。EXE SHA-256 为 93f13a573729e1f0347fe8af5e863c375d00fba703b11bc73619ee9fc174ea58。

### v1.56.0 公开发布核验

- 远端 main 和标签解引用到提交 4329008，发布页为 https://github.com/jettcck/ActionPanel/releases/tag/v1.56.0。
- ZIP 和 SHA256SUMS.txt 通过公开链接下载并逐字节比对，均与本地一致。包内 EXE 摘要及 CRC 通过。核验记录见 artifacts/v1.56.0-remote-verification.json。

## v1.57.0 快速操作预置搜索词

- 完整 CTest 7/7 通过，耗时 76.23 秒。Windows 和离屏搜索专项各 19 项通过，含初始化与清理。日志见 artifacts/v1.57.0-package.log、artifacts/v1.57.0-search-windows.txt 和 artifacts/v1.57.0-search-offscreen.txt。
- 独立 ZIP 在清除 Qt 环境后启动，版本、PE 版本、配置创建、README、ALIGNMENT、CRC 与清单核对通过。记录见 artifacts/v1.57.0-package-smoke.json。未执行物理多屏和第三方应用焦点测试。
- ActionPanel-1.57.0-win-x64.zip 共 15,237,819 字节，SHA-256 为 e6510f86f01b5dbba84acc1bdf849780dbeb1cbb1f223dde0c151f3e1716358d。EXE SHA-256 为 ceac4d2e74a36c96e2d28c52f228dd0c7c709578a9be864fb9af81ec84fb6ab3。

### v1.57.0 公开发布核验

- 远端 main 和标签解引用到提交 f589c56，发布页为 https://github.com/jettcck/ActionPanel/releases/tag/v1.57.0。
- ZIP 和 SHA256SUMS.txt 通过公开链接下载并逐字节比对，均与本地一致。包内 EXE 摘要及 CRC 通过。核验记录见 artifacts/v1.57.0-remote-verification.json。

## v1.58.0 独立搜索框设置页与按住提示

- 完整 CTest 7/7 通过，耗时 81.06 秒。Windows 和离屏搜索专项各 20 项通过，含初始化与清理。日志见 artifacts/v1.58.0-package.log、artifacts/v1.58.0-search-windows.txt 和 artifacts/v1.58.0-search-offscreen.txt。
- 独立 ZIP 在清除 Qt 环境后启动，版本、PE 版本、配置创建、README、ALIGNMENT、CRC 与清单核对通过。记录见 artifacts/v1.58.0-package-smoke.json。未执行物理多屏和第三方应用焦点测试。
- ActionPanel-1.58.0-win-x64.zip 共 15,240,122 字节，SHA-256 为 c51f36b626d263ed7ba32639433538598eeb919df1c263870e8395568896b60e。EXE SHA-256 为 bfa01ec228182ce74b7d9bfb4aa46931532db9c1156e13b98d7b5a78d4e30ad0。

### v1.58.0 公开发布核验

- 远端 main 和标签解引用到提交 635d144，发布页为 https://github.com/jettcck/ActionPanel/releases/tag/v1.58.0。
- ZIP 和 SHA256SUMS.txt 通过公开链接下载并逐字节比对，均与本地一致。包内 EXE 摘要及 CRC 通过。核验记录见 artifacts/v1.58.0-remote-verification.json。

## v1.59.0 搜索 Windows 系统设置

- 完整 CTest 7/7 通过，耗时 79.09 秒。Windows 和离屏搜索专项各 21 项通过，含初始化与清理。日志见 artifacts/v1.59.0-package.log、artifacts/v1.59.0-search-windows.txt 和 artifacts/v1.59.0-search-offscreen.txt。
- 独立 ZIP 在清除 Qt 环境后启动，版本、PE 版本、配置创建、README、ALIGNMENT、CRC 与清单核对通过。记录见 artifacts/v1.59.0-package-smoke.json。未执行物理多屏和第三方应用焦点测试。
- ActionPanel-1.59.0-win-x64.zip 共 15,250,189 字节，SHA-256 为 72c1b23ed4c3f8839cd40df4bb6617a64b2d72d020bc2335f7640258aed18c2f。EXE SHA-256 为 2207e6c8509bbd4e710c0e18e073d42ebaf5b62dc3b168ed7586119530324eb0。

### v1.59.0 公开发布核验

- 远端 main 和标签解引用到提交 1e957f5，发布页为 https://github.com/jettcck/ActionPanel/releases/tag/v1.59.0。
- ZIP 和 SHA256SUMS.txt 通过公开链接下载并逐字节比对，均与本地一致。包内 EXE 摘要及 CRC 通过。核验记录见 artifacts/v1.59.0-remote-verification.json。

## v1.60.0 搜索和切换已打开的窗口

- 完整 CTest 7/7 通过，耗时 79.28 秒。Windows 和离屏搜索专项各 22 项通过，含初始化与清理。日志见 artifacts/v1.60.0-package.log、artifacts/v1.60.0-search-windows.txt 和 artifacts/v1.60.0-search-offscreen.txt。
- 独立 ZIP 在清除 Qt 环境后启动，版本、PE 版本、配置创建、README、ALIGNMENT、CRC 与清单核对通过。记录见 artifacts/v1.60.0-package-smoke.json。Windows 独立进程的最小化窗口检索、还原与失效后刷新通过。未执行第三方应用前台切换和物理多屏测试。
- ActionPanel-1.60.0-win-x64.zip 共 15,252,282 字节，SHA-256 为 03558a19a42f5d2f02a9b78a533ceca199f6a13f27d0a7ecd4c04782ee13ecee。EXE SHA-256 为 4e7d2c79e9f057bfe8153847f426c6e9e9279e9d6c2caf4532096d385bd301e9。

### v1.60.0 公开发布核验

- 远端 main 和标签解引用到提交 9b5568e，发布页为 https://github.com/jettcck/ActionPanel/releases/tag/v1.60.0。
- ZIP 和 SHA256SUMS.txt 通过公开链接下载并逐字节比对，均与本地一致。包内 EXE 摘要及 CRC 通过。核验记录见 artifacts/v1.60.0-remote-verification.json。

## v1.61.0 动作直达词

- 完整 CTest 7/7 通过，耗时 77.72 秒。Windows 和离屏搜索专项各 23 项通过，含初始化与清理。日志见 artifacts/v1.61.0-package.log、artifacts/v1.61.0-search-windows.txt 和 artifacts/v1.61.0-search-offscreen.txt。
- 独立 ZIP 在清除 Qt 环境后启动，版本、PE 版本、配置创建、README、ALIGNMENT、CRC 与清单核对通过。记录见 artifacts/v1.61.0-package-smoke.json。未执行物理多屏和第三方应用焦点测试。
- ActionPanel-1.61.0-win-x64.zip 共 15,257,682 字节，SHA-256 为 d47ed097d268cc75336e976eeb879ac96b33d99000d1fa14e9f817c8dd580b3c。EXE SHA-256 为 bcc883fa2403d98ec42095eaebf59472643825a8b4c56262e8d9f73bb0a77ca1。

### v1.61.0 公开发布核验

- 远端 main 和标签解引用到提交 8c39611，发布页为 https://github.com/jettcck/ActionPanel/releases/tag/v1.61.0。
- ZIP 和 SHA256SUMS.txt 通过公开链接下载并逐字节比对，均与本地一致。包内 EXE 摘要及 CRC 通过。核验记录见 artifacts/v1.61.0-remote-verification.json。

## v1.62.0 搜索默认处理

- 完整 CTest 7/7 通过，耗时 79.49 秒。Windows 和离屏搜索专项各 25 项通过，含初始化与清理。日志见 artifacts/v1.62.0-package.log、artifacts/v1.62.0-search-windows.txt 和 artifacts/v1.62.0-search-offscreen.txt。
- 独立 ZIP 在清除 Qt 环境后启动，版本、PE 版本、配置创建、README、ALIGNMENT、CRC 与清单核对通过。记录见 artifacts/v1.62.0-package-smoke.json。未执行物理多屏和第三方应用焦点测试。
- ActionPanel-1.62.0-win-x64.zip 共 15,265,667 字节，SHA-256 为 c5e31d4d5e1fe9345266af81621fa2aaa38c257bded3c7141046e979ef39a288。EXE SHA-256 为 b08859f421b2b27fd65ef814418abcd6010220e6cb0f937728689015bfb5bc11。

### v1.62.0 公开发布核验

- 远端 main 和标签解引用到提交 22aa337，发布页为 https://github.com/jettcck/ActionPanel/releases/tag/v1.62.0。
- ZIP 和 SHA256SUMS.txt 通过公开链接下载并逐字节比对，均与本地一致。包内 EXE 摘要及 CRC 通过。核验记录见 artifacts/v1.62.0-remote-verification.json。

## v1.63.0 搜索扩展设置

- 完整 CTest 7/7 通过，耗时 79.85 秒。Windows 和离屏搜索专项各 27 项通过，含初始化与清理。日志见 artifacts/v1.63.0-package.log、artifacts/v1.63.0-search-windows.txt 和 artifacts/v1.63.0-search-offscreen.txt。
- 独立 ZIP 在清除 Qt 环境后启动，版本、PE 版本、配置创建、README、ALIGNMENT、CRC 与清单核对通过。记录见 artifacts/v1.63.0-package-smoke.json。未执行物理多屏和第三方应用焦点测试。
- ActionPanel-1.63.0-win-x64.zip 共 15,295,606 字节，SHA-256 为 fc736b2367b727a2f75e2b396cf34459253f77b3168908658df98c7e410ea076。EXE SHA-256 为 55f620515d80af6a19d3c4c6c0896c5103ea303bd162b0a832827d9f728a98ea。

### v1.63.0 公开发布核验

- 远端 main 和标签解引用到提交 1acc1c2，发布页为 https://github.com/jettcck/ActionPanel/releases/tag/v1.63.0。
- ZIP 和 SHA256SUMS.txt 通过公开链接下载并逐字节比对，均与本地一致。包内 EXE 摘要及 CRC 通过。核验记录见 artifacts/v1.63.0-remote-verification.json。

## v1.64.0 Windows 应用程序索引

- 完整 CTest 7/7 通过，耗时 82.40 秒。Windows 和离屏搜索专项各 29 项通过，含初始化与清理。日志见 artifacts/v1.64.0-package.log、artifacts/v1.64.0-search-windows.txt 和 artifacts/v1.64.0-search-offscreen.txt。
- 独立 ZIP 在清除 Qt 环境后启动，版本、PE 版本、配置创建、README、ALIGNMENT、CRC 与清单核对通过。记录见 artifacts/v1.64.0-package-smoke.json。未执行物理多屏和第三方应用焦点测试。
- ActionPanel-1.64.0-win-x64.zip 共 15,307,205 字节，SHA-256 为 580e820348d4b44a1f817676e112bf2b55c8c8ef9a5a12bf9985ef11bf004068。EXE SHA-256 为 811c5a580efc5b8dc9e91d6061975a3648e8f9953a9aecee37359fda033cb59b。

### v1.64.0 公开发布核验

- 远端 main 和标签解引用到提交 a55fe6e，发布页为 https://github.com/jettcck/ActionPanel/releases/tag/v1.64.0。
- ZIP 和 SHA256SUMS.txt 通过公开链接下载并逐字节比对，均与本地一致。包内 EXE 摘要及 CRC 通过。核验记录见 artifacts/v1.64.0-remote-verification.json。

## v1.65.0 搜索框输入法状态

- 完整 CTest 7/7 通过，耗时 82.30 秒。Windows 和离屏搜索专项各 31 项通过，含初始化与清理。日志见 artifacts/v1.65.0-package.log、artifacts/v1.65.0-search-windows.txt 和 artifacts/v1.65.0-search-offscreen.txt。
- 独立 ZIP 在清除 Qt 环境后启动，版本、PE 版本、配置创建、README、ALIGNMENT、CRC 与清单核对通过。记录见 artifacts/v1.65.0-package-smoke.json。未执行物理多屏和第三方应用焦点测试。
- ActionPanel-1.65.0-win-x64.zip 共 15,309,450 字节，SHA-256 为 bfdd0989b2736deff61ca21c6e136ee0d7329d22a4c4f8fdaf54367b3314d94d。EXE SHA-256 为 6c5302a5413e0dd710fea6b1482634547a368bdb505b9d56235a681458187d12。

### v1.65.0 公开发布核验

- 远端 main 和标签解引用到提交 18359c1，发布页为 https://github.com/jettcck/ActionPanel/releases/tag/v1.65.0。
- ZIP 和 SHA256SUMS.txt 通过公开链接下载并逐字节比对，均与本地一致。包内 EXE 摘要及 CRC 通过。核验记录见 artifacts/v1.65.0-remote-verification.json。

## v1.66.0 指定文件索引目录和类型

- 完整 CTest 7/7 通过，耗时 83.25 秒。Windows 和离屏搜索专项各 33 项通过，含初始化与清理。日志见 artifacts/v1.66.0-package.log、artifacts/v1.66.0-search-windows.txt 和 artifacts/v1.66.0-search-offscreen.txt。
- 独立 ZIP 在清除 Qt 环境后启动，版本、PE 版本、配置创建、README、ALIGNMENT、CRC 与清单核对通过。记录见 artifacts/v1.66.0-package-smoke.json。未执行物理多屏和第三方应用焦点测试。
- ActionPanel-1.66.0-win-x64.zip 共 15,322,438 字节，SHA-256 为 ff6395d073f58a67806f89838563f5747f4ddd05d0065762e70a807be89eb6d2。EXE SHA-256 为 6826fbe9b72ff0aa26b13aba0efabaadb50bf07c7b9bdbad4c5f8265a5829483。

### v1.66.0 公开发布核验

- 远端 main 和标签解引用到提交 a916b2f，发布页为 https://github.com/jettcck/ActionPanel/releases/tag/v1.66.0。
- ZIP 和 SHA256SUMS.txt 通过公开链接下载并逐字节比对，均与本地一致。包内 EXE 摘要及 CRC 通过。核验记录见 artifacts/v1.66.0-remote-verification.json。

## v1.67.0 文件搜索结果双行显示

- 完整 CTest 7/7 通过，耗时 84.75 秒。Windows 和离屏搜索专项各 34 项通过，含初始化与清理。日志见 artifacts/v1.67.0-package.log、artifacts/v1.67.0-search-windows.txt 和 artifacts/v1.67.0-search-offscreen.txt。
- 独立 ZIP 在清除 Qt 环境后启动，版本、PE 版本、配置创建、README、ALIGNMENT、CRC 与清单核对通过。记录见 artifacts/v1.67.0-package-smoke.json。未执行物理多屏和第三方应用焦点测试。
- ActionPanel-1.67.0-win-x64.zip 共 15,330,903 字节，SHA-256 为 4213b4db48b7d7af496167667bf492a8e4e431cfe0997db30caba6e0c5c56122。EXE SHA-256 为 32dd2160de385b994ee6b22df87d824d2925de7abda80ee4d51da2330d8b36c7。

### v1.67.0 公开发布核验

- 远端 main 和标签解引用到提交 1b63926，发布页为 https://github.com/jettcck/ActionPanel/releases/tag/v1.67.0。
- ZIP 和 SHA256SUMS.txt 通过公开链接下载并逐字节比对，均与本地一致。包内 EXE 摘要及 CRC 通过。核验记录见 artifacts/v1.67.0-remote-verification.json。

## v1.68.0 同分搜索结果按最近使用排序

- 完整 CTest 7/7 通过，耗时 83.78 秒。Windows 和离屏搜索专项各 35 项通过，含初始化与清理。日志见 artifacts/v1.68.0-package.log、artifacts/v1.68.0-search-windows.txt 和 artifacts/v1.68.0-search-offscreen.txt。
- 独立 ZIP 在清除 Qt 环境后启动，版本、PE 版本、配置创建、README、ALIGNMENT、CRC 与清单核对通过。记录见 artifacts/v1.68.0-package-smoke.json。未执行物理多屏和第三方应用焦点测试。
- ActionPanel-1.68.0-win-x64.zip 共 15,336,893 字节，SHA-256 为 2e7071c4b2ed8f4492fa031e5c7b8f7d7f6a0bff96a9f2f6a5e5d3bef0b22041。EXE SHA-256 为 73410097ccf2920f296afacc23b187c3f873750e952f113b42abe533be6d5cf8。

### v1.68.0 公开发布核验

- 远端 main 和标签解引用到提交 e40fcd4，发布页为 https://github.com/jettcck/ActionPanel/releases/tag/v1.68.0。
- ZIP 和 SHA256SUMS.txt 通过公开链接下载并逐字节比对，均与本地一致。包内 EXE 摘要及 CRC 通过。核验记录见 artifacts/v1.68.0-remote-verification.json。

## v1.69.0 文本片段搜索扩展

- 完整 CTest 7/7 通过，耗时 87.08 秒。Windows 和离屏搜索专项各 37 项通过，含初始化与清理。日志见 artifacts/v1.69.0-package.log、artifacts/v1.69.0-search-windows.txt 和 artifacts/v1.69.0-search-offscreen.txt。
- 独立 ZIP 在清除 Qt 环境后启动，版本、PE 版本、配置创建、README、ALIGNMENT、CRC 与清单核对通过。记录见 artifacts/v1.69.0-package-smoke.json。未执行物理多屏和第三方应用焦点测试。
- ActionPanel-1.69.0-win-x64.zip 共 15,345,990 字节，SHA-256 为 b23b8062984671943f49d74839cf68383e0ccba66912198c3a43e81bf5977849。EXE SHA-256 为 5fa380aabb583e993ce80ca7759d994d59ab0ae6f6a44e8a0c6d2bb560bf6806。

### v1.69.0 公开发布核验

- 远端 main 和标签解引用到提交 afd13df，发布页为 https://github.com/jettcck/ActionPanel/releases/tag/v1.69.0。
- ZIP 和 SHA256SUMS.txt 通过公开链接下载并逐字节比对，均与本地一致。包内 EXE 摘要及 CRC 通过。核验记录见 artifacts/v1.69.0-remote-verification.json。

## v1.70.0 搜索并执行本地文本指令

- 完整 CTest 7/7 通过，耗时 86.81 秒。Windows 和离屏搜索专项各 40 项通过，含初始化与清理。日志见 artifacts/v1.70.0-package.log、artifacts/v1.70.0-search-windows.txt 和 artifacts/v1.70.0-search-offscreen.txt。
- 独立 ZIP 在清除 Qt 环境后启动，版本、PE 版本、配置创建、README、ALIGNMENT、CRC 与清单核对通过。记录见 artifacts/v1.70.0-package-smoke.json。Windows 专项设置 AP_TEST_SEARCH_INPUT=1，在独立测试进程的编辑框中验证光标前原文保留和中文插入。离屏模式未执行跨进程输入。未执行物理多屏和第三方应用焦点测试。
- ActionPanel-1.70.0-win-x64.zip 共 15,353,207 字节，SHA-256 为 616ce765deea96b2d5af33f124ba18820504052f6b49a5faf9223c79958abb75。EXE SHA-256 为 d17a6a05304690a1035282b4885a43ac377c4c77fc10fcd6dbc62adf6cacbd7a。

### v1.70.0 公开发布核验

- 远端 main 和标签解引用到提交 7cf4019，发布页为 https://github.com/jettcck/ActionPanel/releases/tag/v1.70.0。
- ZIP 和 SHA256SUMS.txt 通过公开链接下载并逐字节比对，均与本地一致。包内 EXE 摘要及 CRC 通过。核验记录见 artifacts/v1.70.0-remote-verification.json。

## v1.71.0 搜索默认操作与附加命令

- 完整 CTest 7/7 通过，耗时 87.17 秒。Windows 和离屏搜索专项各 43 项通过，含初始化与清理。日志见 artifacts/v1.71.0-package.log、artifacts/v1.71.0-search-windows.txt 和 artifacts/v1.71.0-search-offscreen.txt。
- 独立 ZIP 在清除 Qt 环境后启动，版本、PE 版本、配置创建、README、ALIGNMENT、CRC 与清单核对通过。记录见 artifacts/v1.71.0-package-smoke.json。Windows 原生截图已复核，离屏截图字体显示为方框。windeployqt 提示翻译文件不可用。未执行物理多屏和第三方应用焦点测试。
- ActionPanel-1.71.0-win-x64.zip 共 15,362,947 字节，SHA-256 为 62e0b4d67580dafc5eda920349bccbd1f287cd6bdff41f536c388d538c2b312c。EXE SHA-256 为 37c3828f36164aefe992d8a3e51b80f9bdc307bd9763c7806569ba6036104f78。

### v1.71.0 公开发布核验

- 远端 main 和标签解引用到提交 f2b2103，发布页为 https://github.com/jettcck/ActionPanel/releases/tag/v1.71.0。
- ZIP 和 SHA256SUMS.txt 通过公开链接下载并逐字节比对，均与本地一致。包内 EXE 摘要及 CRC 通过。核验记录见 artifacts/v1.71.0-remote-verification.json。

## v1.72.0 常用文本四栏格式和多行正文

- 完整 CTest 7/7 通过，耗时 90.42 秒。Windows 和离屏搜索专项各 44 项通过，含初始化与清理。日志见 artifacts/v1.72.0-package.log、artifacts/v1.72.0-search-windows.txt 和 artifacts/v1.72.0-search-offscreen.txt。
- 独立 ZIP 在清除 Qt 环境后启动，版本、PE 版本、配置创建、README、ALIGNMENT、CRC 与清单核对通过。记录见 artifacts/v1.72.0-package-smoke.json。首次 ui 在 90.05 秒超时，新旧文本片段专项单独通过。将 ui 超时从 90 秒调至 150 秒后原样重跑，ui 用时 90.41 秒。Windows 原生截图已复核，离屏截图字体显示为方框。windeployqt 提示翻译文件不可用。未执行物理多屏和第三方应用焦点测试。
- ActionPanel-1.72.0-win-x64.zip 共 15,367,938 字节，SHA-256 为 bb8cf007f26c28d7f391dc4726bf70ad4d87d0f5b95fe48935b316d558056d71。EXE SHA-256 为 e3aaa5dd61137603062a7bf841f3de44e8b9eefea84876b0792693ad78841760。

### v1.72.0 公开发布核验

- 远端 main 和标签解引用到提交 298ca18，发布页为 https://github.com/jettcck/ActionPanel/releases/tag/v1.72.0。
- ZIP 和 SHA256SUMS.txt 通过公开链接下载并逐字节比对，均与本地一致。包内 EXE 摘要及 CRC 通过。核验记录见 artifacts/v1.72.0-remote-verification.json。

## v1.73.0 常用文本多文件和匹配条件

- 完整 CTest 7/7 通过，耗时 89.94 秒。Windows 和离屏搜索专项各 46 项通过，含初始化与清理。日志见 artifacts/v1.73.0-package.log、artifacts/v1.73.0-search-windows.txt 和 artifacts/v1.73.0-search-offscreen.txt。
- 独立 ZIP 在清除 Qt 环境后启动，版本、PE 版本、配置创建、README、ALIGNMENT、CRC 与清单核对通过。记录见 artifacts/v1.73.0-package-smoke.json。Windows 原生截图已复核，当前高度下添加文件路径按钮需滚动可见。离屏截图字体显示为方框，windeployqt 提示翻译文件不可用。未执行物理多屏和第三方应用焦点测试。
- ActionPanel-1.73.0-win-x64.zip 共 15,372,579 字节，SHA-256 为 ef7005913637dfd75d33dd21a942abbb265b272d80aa143a4605d56a20d8ae43。EXE SHA-256 为 3c1827a9ce659e77a2c897b96c531ce6f3d976be53112cd93494424265a94cf8。

### v1.73.0 公开发布核验

- 远端 main 和标签解引用到提交 f194c8a，发布页为 https://github.com/jettcck/ActionPanel/releases/tag/v1.73.0。
- ZIP 和 SHA256SUMS.txt 通过公开链接下载并逐字节比对，均与本地一致。包内 EXE 摘要及 CRC 通过。核验记录见 artifacts/v1.73.0-remote-verification.json。

## v1.74.0 常用文本表格编辑器

- 完整 CTest 7/7 通过，耗时 90.96 秒。Windows 和离屏搜索专项各 49 项通过，含初始化与清理。日志见 artifacts/v1.74.0-package.log、artifacts/v1.74.0-search-windows.txt 和 artifacts/v1.74.0-search-offscreen.txt。
- 独立 ZIP 在清除 Qt 环境后启动，版本、PE 版本、配置创建、README、ALIGNMENT、CRC 与清单核对通过。记录见 artifacts/v1.74.0-package-smoke.json。Windows 原生编辑器和设置页截图已复核。离屏截图文字为方框。windeployqt 提示翻译文件不可用。新建、打开已有文件、双击编辑、Ctrl+S 保存、热刷新、取消修改和外部写入冲突均通过测试。文件选择器使用 Qt 对话框验证。未执行物理多屏和第三方应用焦点测试。
- ActionPanel-1.74.0-win-x64.zip 共 15,396,191 字节，SHA-256 为 5ae50cfc9415c40f1c1f455a59b727a83619841ffc1f9dec7329a09a12c5f147。EXE SHA-256 为 6d702db96f410f9d1129b4bdbdde1f92232cff5352ebe4db5da5059d4b450d62。

### v1.74.0 公开发布核验

- 远端 main 和标签解引用到提交 6bb9d7a，发布页为 https://github.com/jettcck/ActionPanel/releases/tag/v1.74.0。
- ZIP 和 SHA256SUMS.txt 通过公开链接下载并逐字节比对，均与本地一致。包内 EXE 摘要及 CRC 通过。核验记录见 artifacts/v1.74.0-remote-verification.json。

## v1.75.0 网络搜索引擎和自定义网址

- 完整 CTest 7/7 通过，耗时 94.28 秒。Windows 和离屏搜索专项各 52 项通过，含初始化与清理。日志见 artifacts/v1.75.0-package.log、artifacts/v1.75.0-search-windows.txt 和 artifacts/v1.75.0-search-offscreen.txt。
- 独立 ZIP 在清除 Qt 环境后启动，版本、PE 版本、配置创建、README、ALIGNMENT、CRC 与清单核对通过。记录见 artifacts/v1.75.0-package-smoke.json。Windows 原生截图已核对网络搜索设置及 15 条结果，离屏截图不作为中文显示依据。windeployqt 提示翻译文件不可用。测试捕获打开网址的信号，未逐站访问。未执行物理多屏和第三方应用焦点测试。
- ActionPanel-1.75.0-win-x64.zip 共 15,415,894 字节，SHA-256 为 a9f1b3b387131a46ce10fcf8708e25315b9aaec52b1ab6a33a960c49765114af。EXE SHA-256 为 19526a5cf0cb3361b054056c33904731863d24b19cd9b1b7aa4efa3a629e9df7。

### v1.75.0 公开发布核验

- 远端 main 和标签解引用到提交 897320e，发布页为 https://github.com/jettcck/ActionPanel/releases/tag/v1.75.0。
- ZIP 和 SHA256SUMS.txt 通过公开链接下载并逐字节比对，均与本地一致。包内 EXE 摘要及 CRC 通过。核验记录见 artifacts/v1.75.0-remote-verification.json。

## v1.76.0 网络搜索自动补全

- 完整 CTest 7/7 通过，耗时 103.99 秒。Windows 和离屏搜索专项各 54 项通过，含初始化与清理。日志见 artifacts/v1.76.0-package.log、artifacts/v1.76.0-search-windows.txt 和 artifacts/v1.76.0-search-offscreen.txt。
- 独立 ZIP 在清除 Qt 环境后启动，版本、PE 版本、配置创建、README、ALIGNMENT、CRC 与清单核对通过。记录见 artifacts/v1.76.0-package-smoke.json。Windows 原生截图已核对引擎编辑器和补全列表，离屏截图不作为中文显示依据。windeployqt 提示翻译文件不可用。通过本机 HTTP 服务验证请求取消、JSON/JSONP、去重、错误响应、键盘和鼠标操作，未访问第三方补全服务。未执行物理多屏和第三方应用焦点测试。
- ActionPanel-1.76.0-win-x64.zip 共 15,430,017 字节，SHA-256 为 93995709a075d29a0014a5a139125e8fd7799b15ba69b4f15694bdbf90f954ea。EXE SHA-256 为 07eed8ac2594cf077c7e0580738503bf45d4c315e28f63a73682525e7a7647f9。

### v1.76.0 公开发布核验

- 远端 main 和标签解引用到提交 47f957a，发布页为 https://github.com/jettcck/ActionPanel/releases/tag/v1.76.0。
- ZIP 和 SHA256SUMS.txt 通过公开链接下载并逐字节比对，均与本地一致。包内 EXE 摘要及 CRC 通过。核验记录见 artifacts/v1.76.0-remote-verification.json。

## v1.77.0 常用文本粘贴到原输入框

- 完整 CTest 7/7 通过，耗时 95.41 秒。Windows 和离屏搜索专项各 55 项通过，含初始化与清理。日志见 artifacts/v1.77.0-package.log、artifacts/v1.77.0-search-windows.txt 和 artifacts/v1.77.0-search-offscreen.txt。
- 独立 ZIP 在清除 Qt 环境后启动，版本、PE 版本、配置创建、README、ALIGNMENT、CRC 与清单核对通过。记录见 artifacts/v1.77.0-package-smoke.json。Windows 专项 AP_TEST_SEARCH_INPUT=1 使用独立测试进程验证原文保留、中文片段与模板原文粘贴、剪贴板变化时取消。首次运行遇到 OleSetClipboard 0x800401d0，修复后加入占用剪贴板时停止粘贴的测试。Windows 原生截图已核对，windeployqt 提示翻译文件不可用。未执行物理多屏和第三方应用焦点测试。
- ActionPanel-1.77.0-win-x64.zip 共 15,432,049 字节，SHA-256 为 624a525a02aebe13b7e536b764f9d12cb5a07aa92692a90c30a9e354e724259e。EXE SHA-256 为 2142611422f392f95563a281562c8f64ed4add3a6469dbbc62115b22034990df。

### v1.77.0 公开发布核验

- 远端 main 和标签解引用到提交 43ca7a3，发布页为 https://github.com/jettcck/ActionPanel/releases/tag/v1.77.0。
- ZIP 和 SHA256SUMS.txt 通过公开链接下载并逐字节比对，均与本地一致。包内 EXE 摘要及 CRC 通过。核验记录见 artifacts/v1.77.0-remote-verification.json。

## v1.78.0 浏览器书签搜索范围

- 完整 CTest 7/7 通过，耗时 96.96 秒。Windows 和离屏搜索专项各 57 项通过，含初始化与清理。日志见 artifacts/v1.78.0-package.log、artifacts/v1.78.0-search-windows.txt 和 artifacts/v1.78.0-search-offscreen.txt。
- 独立 ZIP 在清除 Qt 环境后启动，版本、PE 版本、配置创建、README、ALIGNMENT、CRC 与清单核对通过。记录见 artifacts/v1.78.0-package-smoke.json。Windows 原生截图已核对书签设置，windeployqt 提示翻译文件不可用。以临时 Chromium 格式文件验证范围、路径解析、重载和关闭读取，未连接真实浏览器扩展。未执行物理多屏和第三方应用焦点测试。
- ActionPanel-1.78.0-win-x64.zip 共 15,441,808 字节，SHA-256 为 e0c1902b91450ff30a2013aa64e8525002a7d6d40e2ae0a47921f7fc856ad5c3。EXE SHA-256 为 1c8c8b4e9567a7a447494e9e9325b156b62391d31ee2df7e42496c07c745dcaf。

### v1.78.0 公开发布核验

- 远端 main 和标签解引用到提交 8befd17，发布页为 https://github.com/jettcck/ActionPanel/releases/tag/v1.78.0。
- ZIP 和 SHA256SUMS.txt 通过公开链接下载并逐字节比对，均与本地一致。包内 EXE 摘要及 CRC 通过。核验记录见 artifacts/v1.78.0-remote-verification.json。

## v1.79.0 书签分组、文件夹层级和快捷操作

- 完整 CTest 7/7 通过，耗时 100.08 秒。Windows 和离屏搜索专项各 58 项通过，含初始化与清理。日志见 artifacts/v1.79.0-package.log、artifacts/v1.79.0-search-windows.txt 和 artifacts/v1.79.0-search-offscreen.txt。
- 独立 ZIP 在清除 Qt 环境后启动，版本、PE 版本、配置创建、README、ALIGNMENT、CRC 与清单核对通过。记录见 artifacts/v1.79.0-package-smoke.json。使用临时书签文件验证同网址不同目录、无目录、按目录匹配、复制路径、拖放和单独刷新。Windows 原生截图见 artifacts/ws-search-bookmarks-windows.png 与 artifacts/ws-search-bookmark-rows-windows.png。windeployqt 提示翻译文件不可用。未连接浏览器扩展，未执行物理多屏和第三方应用焦点测试。
- ActionPanel-1.79.0-win-x64.zip 共 15,449,442 字节，SHA-256 为 1f37bdfcb734fee0d21f854be40e0c47ac12ba4705ddfe2f0316e71226ddded8。EXE SHA-256 为 198b5eb80c691ea0732b70c23abe87e6e5b43d63c94815ee2f907fe8bb4b7fad。

### v1.79.0 公开发布核验

- 远端 main 和标签解引用到提交 64fcaea，发布页为 https://github.com/jettcck/ActionPanel/releases/tag/v1.79.0。
- ZIP 和 SHA256SUMS.txt 通过公开链接下载并逐字节比对，均与本地一致。包内 EXE 摘要及 CRC 通过。核验记录见 artifacts/v1.79.0-remote-verification.json。

## v1.80.0 Everything 文件搜索

- 完整 CTest 7/7 通过，耗时 101.56 秒。Windows 和离屏搜索专项各 61 项通过，含初始化与清理。日志见 artifacts/v1.80.0-package.log、artifacts/v1.80.0-search-windows.txt 和 artifacts/v1.80.0-search-offscreen.txt。
- 独立 ZIP 在清除 Qt 环境后启动，版本、PE 版本、配置创建、README、ALIGNMENT、CRC 与清单核对通过。记录见 artifacts/v1.80.0-package-smoke.json。官方 Everything 1.4.1.1032 x64 便携版使用 AP180Check 独立实例，仅索引临时样本目录。已核验文件与目录、Word、CSV、PDF、排除路径、大小与修改时间、两种排序、含空格目录表达式、切换关键词和前后置触发。截图见 artifacts/ws-search-everything-top-windows.png 与 artifacts/ws-search-everything-results-windows.png。windeployqt 提示翻译文件不可用。未执行真实资源管理器多标签目录切换、物理多屏和第三方应用焦点测试。
- ActionPanel-1.80.0-win-x64.zip 共 15,465,748 字节，SHA-256 为 e388ab9e460a7da9488b5f060e7eb5d97f53b355f625f67d8823f595c7ef6eec。EXE SHA-256 为 88b09401fafad504535d85349aa41a04d9740954f94cce16bb44cb26969cad4b。

### v1.80.0 公开发布核验

- 远端 main 和标签解引用到提交 cb0476d，发布页为 https://github.com/jettcck/ActionPanel/releases/tag/v1.80.0。
- ZIP 和 SHA256SUMS.txt 通过公开链接下载并逐字节比对，均与本地一致。包内 EXE 摘要及 CRC 通过。核验记录见 artifacts/v1.80.0-remote-verification.json。

## v1.81.0 浏览器标签页、历史和书签实时搜索

- 完整 CTest 7/7 通过，耗时 101.77 秒。Windows 和离屏搜索专项各 63 项通过，含初始化与清理。日志见 artifacts/v1.81.0-package.log、artifacts/v1.81.0-search-windows.txt 和 artifacts/v1.81.0-search-offscreen.txt。
- 独立 ZIP 在清除 Qt 环境后启动，版本、PE 版本、配置创建、README、ALIGNMENT、CRC 与清单核对通过。记录见 artifacts/v1.81.0-package-smoke.json。Windows 与离屏通过两个测试连接验证来源权限、过期回复丢弃、共享触发、标签切换消息和书签回退。Node 使用模拟浏览器 API 核验查询与权限。独立包内 ActionPanelBrowserHost.exe 与桌面端完成两个本机消息连接、拆包握手和来源校验，扩展文件与仓库逐一核对。见 artifacts/v1.81.0-browser-host.txt、artifacts/v1.81.0-browser-node.txt 和 artifacts/ws-search-browser-combined-windows.png。未在用户 Chrome 或 Edge 安装扩展，真实前台切换和物理多屏未测。windeployqt 提示翻译文件不可用。
- ActionPanel-1.81.0-win-x64.zip 共 15,507,277 字节，SHA-256 为 b549560eac6ed09e2b2a4624d4f2e7010c3f1c5e5943f3fc40b4db7ec2e88438。EXE SHA-256 为 2941dc2cc0fc00ec3b9f98c29dbe95f33c86e5f79ecbea57a7514f95bd3438de。

### v1.81.0 公开发布核验

- 远端 main 和标签解引用到提交 748a1bc，发布页为 https://github.com/jettcck/ActionPanel/releases/tag/v1.81.0。
- ZIP 和 SHA256SUMS.txt 通过公开链接下载并逐字节比对，均与本地一致。包内 EXE 摘要及 CRC 通过。核验记录见 artifacts/v1.81.0-remote-verification.json。

## v1.82.0 浏览器连接诊断、权限与标签切换反馈

- 完整 CTest 7/7 通过，耗时 105.53 秒。Windows 和离屏搜索专项各 64 项通过，含初始化与清理。日志见 artifacts/v1.82.0-package.log、artifacts/v1.82.0-search-windows.txt 和 artifacts/v1.82.0-search-offscreen.txt。
- 独立 ZIP 在清除 Qt 环境后启动，版本、PE 版本、配置创建、README、ALIGNMENT、CRC 与清单核对通过。记录见 artifacts/v1.82.0-package-smoke.json。Windows 与离屏验证权限撤销、双连接、过期及重复回执、断线、超时、图标和本地书签回退。Node 模拟浏览器权限、批量请求与撤销、拒绝授权、标签关闭和网址变化。独立包的本机消息程序通过离线版本、两个客户端握手、拆包和来源检查。Chrome for Testing 和 Edge 使用隔离配置在无头模式加载包内扩展，桌面搜索框输入 <tangerine 并回车后，两张本地页面分别上报可见性切换。见 artifacts/v1.82.0-live-chrome.json、artifacts/v1.82.0-live-edge.json、artifacts/v1.82.0-browser-host.txt、artifacts/v1.82.0-browser-node.txt 和 artifacts/ws-search-browser-combined-windows.png。真实桌面焦点、授权弹窗和物理多屏未测。windeployqt 提示翻译文件不可用。
- ActionPanel-1.82.0-win-x64.zip 共 15,512,604 字节，SHA-256 为 25a8c552baa0b2368ac1924d623c3cff0a2389284640bf14d70cc5e5ab5c67c9。EXE SHA-256 为 be84531f85b489c8e7b743d0ff23395e530626d9a1ab91501f0e794af759d907。

### v1.82.0 公开发布核验

- 远端 main 和标签解引用到提交 a6be0fe，发布页为 https://github.com/jettcck/ActionPanel/releases/tag/v1.82.0。
- ZIP 和 SHA256SUMS.txt 通过公开链接下载并逐字节比对，均与本地一致。包内 EXE 摘要及 CRC 通过。核验记录见 artifacts/v1.82.0-remote-verification.json。

## v1.83.0 搜索插件列表与还原默认设置

- 完整 CTest 7/7 通过，耗时 106.88 秒。Windows 和离屏搜索专项各 65 项通过，含初始化与清理。日志见 artifacts/v1.83.0-package.log、artifacts/v1.83.0-search-windows.txt 和 artifacts/v1.83.0-search-offscreen.txt。
- 独立 ZIP 在清除 Qt 环境后启动，版本、PE 版本、配置创建、README、ALIGNMENT、CRC 与清单核对通过。记录见 artifacts/v1.83.0-package-smoke.json。Windows 与离屏核验插件列表图标、权重、触发词、窄窗口、还原与取消、单项编辑。截图见 artifacts/ws-search-plugins-narrow-windows.png、artifacts/ws-search-plugins-default-windows.png 及 artifacts/ws-search-extensions-windows.png。Node 模拟浏览器权限、批量请求与撤销、拒绝授权、标签关闭和网址变化。独立包的本机消息程序通过离线版本、两个客户端握手、拆包和来源检查。Chrome for Testing 和 Edge 使用隔离配置在无头模式加载包内扩展，桌面搜索框输入 <tangerine 并回车后，两张本地页面分别上报可见性切换。见 artifacts/v1.83.0-live-chrome.json、artifacts/v1.83.0-live-edge.json、artifacts/v1.83.0-browser-host.txt、artifacts/v1.83.0-browser-node.txt 和 artifacts/ws-search-browser-combined-windows.png。真实桌面焦点、授权弹窗和物理多屏未测。windeployqt 提示翻译文件不可用。
- ActionPanel-1.83.0-win-x64.zip 共 15,517,904 字节，SHA-256 为 117d2fc7d98f55a5e877c368aab350310a6d1191e080f577aa91cf47b3cf8e13。EXE SHA-256 为 616c2e8ef2740bdfbdee78947ac248861498f3667da0d01cb4eaedc331b5df04。

### v1.83.0 公开发布核验

- 远端 main 和标签解引用到提交 d7e67cb，发布页为 https://github.com/jettcck/ActionPanel/releases/tag/v1.83.0。
- ZIP 和 SHA256SUMS.txt 通过公开链接下载并逐字节比对，均与本地一致。包内 EXE 摘要及 CRC 通过。核验记录见 artifacts/v1.83.0-remote-verification.json。

## v1.84.0 网络搜索引擎仓库与排序

- 完整 CTest 7/7 通过，耗时 104.56 秒。Windows 和离屏搜索专项各 66 项通过，含初始化与清理。日志见 artifacts/v1.84.0-package.log、artifacts/v1.84.0-search-windows.txt 和 artifacts/v1.84.0-search-offscreen.txt。
- 独立 ZIP 在清除 Qt 环境后启动，版本、PE 版本、配置创建、README、ALIGNMENT、CRC 与清单核对通过。记录见 artifacts/v1.84.0-package-smoke.json。Windows 与离屏核验引擎分类、关键词筛选、无匹配、重复触发词不覆盖、取消、保存、排序和重新读取配置。截图见 artifacts/ws-search-web-catalog-windows.png 和 artifacts/ws-search-web-engines-windows.png。Node 模拟浏览器权限、批量请求与撤销、拒绝授权、标签关闭和网址变化。独立包的本机消息程序通过离线版本、两个客户端握手、拆包和来源检查。Chrome for Testing 和 Edge 使用隔离配置在无头模式加载包内扩展，桌面搜索框输入 <tangerine 并回车后，两张本地页面分别上报可见性切换。见 artifacts/v1.84.0-live-chrome.json、artifacts/v1.84.0-live-edge.json、artifacts/v1.84.0-browser-host.txt、artifacts/v1.84.0-browser-node.txt 和 artifacts/ws-search-browser-combined-windows.png。真实桌面焦点、授权弹窗和物理多屏未测。windeployqt 提示翻译文件不可用。
- ActionPanel-1.84.0-win-x64.zip 共 15,530,034 字节，SHA-256 为 9234716ee64a948b17f4a11379957692fc7b254c34f23a5b8831d656fe635596。EXE SHA-256 为 f0d3e78c82ceee2faa9c73c440d070165f34d66fcecb9f4948ba656e5e46f065。

### v1.84.0 公开发布核验

- 远端 main 和标签解引用到提交 56655ff，发布页为 https://github.com/jettcck/ActionPanel/releases/tag/v1.84.0。
- ZIP 和 SHA256SUMS.txt 通过公开链接下载并逐字节比对，均与本地一致。包内 EXE 摘要及 CRC 通过。核验记录见 artifacts/v1.84.0-remote-verification.json。

## v1.85.0 文档搜索与离线英汉词典

- 完整 CTest 7/7 通过，耗时 106.54 秒。Windows 和离屏搜索专项各 69 项通过，含初始化与清理。日志见 artifacts/v1.85.0-package.log、artifacts/v1.85.0-search-windows.txt 和 artifacts/v1.85.0-search-offscreen.txt。
- 独立 ZIP 在清除 Qt 环境后启动，版本、PE 版本、配置创建、README、ALIGNMENT、CRC 与清单核对通过。记录见 artifacts/v1.85.0-package-smoke.json。Windows 与离屏验证文档触发、中文标题、拼音、词条和短语、跨块匹配、复制和设置读写、升级保留旧的插件触发词、网络引擎词和动作直达词。逐块解压检查 3,009 块共 770,237 条记录的顺序、长度和结构，核对 110 个目录项与三个公开页面。未逐条核对释义与网页内容。解压包中的词库、目录和许可与仓库一致。见 artifacts/v1.85.0-lookup.json、artifacts/ws-search-dictionary-windows.png 和 artifacts/ws-search-documents-windows.png。Node 模拟浏览器权限、批量请求与撤销、拒绝授权、标签关闭和网址变化。独立包的本机消息程序通过离线版本、两个客户端握手、拆包和来源检查。Chrome for Testing 和 Edge 使用隔离配置在无头模式加载包内扩展，桌面搜索框输入 <tangerine 并回车后，两张本地页面分别上报可见性切换。见 artifacts/v1.85.0-live-chrome.json、artifacts/v1.85.0-live-edge.json、artifacts/v1.85.0-browser-host.txt、artifacts/v1.85.0-browser-node.txt 和 artifacts/ws-search-browser-combined-windows.png。真实桌面焦点、授权弹窗和物理多屏未测。windeployqt 提示翻译文件不可用。
- ActionPanel-1.85.0-win-x64.zip 共 32,265,697 字节，SHA-256 为 252a6dbeaa6ae39dea0fa4aed148b2bd343c58cec45cff10ad4f4acc6bbae1ef。EXE SHA-256 为 9139ede5b76e47e78cf830b173cf60289c4aedce003545a13a6dbdf98f8b316c。

### v1.85.0 公开发布核验

- 远端 main 和标签解引用到提交 fe2a504，发布页为 https://github.com/jettcck/ActionPanel/releases/tag/v1.85.0。
- ZIP 和 SHA256SUMS.txt 通过公开链接下载并逐字节比对，均与本地一致。包内 EXE 摘要及 CRC 通过。核验记录见 artifacts/v1.85.0-remote-verification.json。

## v1.86.0 搜索设置分栏与动作直达词编辑

- 完整 CTest 7/7 通过，耗时 108.84 秒。Windows 和离屏搜索专项各 71 项通过，含初始化与清理。日志见 artifacts/v1.86.0-package.log、artifacts/v1.86.0-search-windows.txt 和 artifacts/v1.86.0-search-offscreen.txt。
- 独立 ZIP 在清除 Qt 环境后启动，版本、PE 版本、配置创建、README、ALIGNMENT、CRC 与清单核对通过。记录见 artifacts/v1.86.0-package-smoke.json。Windows 与离屏验证窗口反复缩放、水平滚动条、设置保留、重置位置、直达词改名和换绑、冲突与取消、编辑中删除前一行、双击、F2 和 Delete。离屏缩放因子 1、1.25、1.5 下两项新增测试均通过。见 artifacts/v1.86.0-scale-*.txt、artifacts/ws-search-layout-wide-windows.png、artifacts/ws-search-layout-narrow-windows.png 和 artifacts/ws-search-binding-windows.png。词库与目录重新校验，见 artifacts/v1.86.0-lookup.json。Node 模拟浏览器权限、批量请求与撤销、拒绝授权、标签关闭和网址变化。独立包的本机消息程序通过离线版本、两个客户端握手、拆包和来源检查。Chrome for Testing 和 Edge 使用隔离配置在无头模式加载包内扩展，桌面搜索框输入 <tangerine 并回车后，两张本地页面分别上报可见性切换。见 artifacts/v1.86.0-live-chrome.json、artifacts/v1.86.0-live-edge.json、artifacts/v1.86.0-browser-host.txt、artifacts/v1.86.0-browser-node.txt 和 artifacts/ws-search-browser-combined-windows.png。真实桌面焦点、授权弹窗和物理多屏未测。windeployqt 提示翻译文件不可用。
- ActionPanel-1.86.0-win-x64.zip 共 32,274,121 字节，SHA-256 为 2cb3ae7c5253d7d6349d031f79474e8752cfe9cd15b467ea01db09b34b0bc564。EXE SHA-256 为 eb3b628dc7e77df0387ccce599bd0495c87918e02c5b061085aa7d685d75a7c3。

### v1.86.0 公开发布核验

- 远端 main 和标签解引用到提交 3773033，发布页为 https://github.com/jettcck/ActionPanel/releases/tag/v1.86.0。
- ZIP 和 SHA256SUMS.txt 通过公开链接下载并逐字节比对，均与本地一致。包内 EXE 摘要及 CRC 通过。核验记录见 artifacts/v1.86.0-remote-verification.json。

## v1.87.0 符号直达词与动作选择

- 完整 CTest 7/7 通过，耗时 109.28 秒。Windows 和离屏搜索专项各 72 项通过，含初始化与清理。日志见 artifacts/v1.87.0-package.log、artifacts/v1.87.0-search-windows.txt 和 artifacts/v1.87.0-search-offscreen.txt。
- 独立 ZIP 在清除 Qt 环境后启动，版本、PE 版本、配置创建、README、ALIGNMENT、CRC 与清单核对通过。记录见 artifacts/v1.87.0-package-smoke.json。Windows 和离屏验证大于号绑定、Esc 返回、参数传递、触发词冲突、图标、动作改名、名称片段筛选、同名拒绝和按 ID 选择，见 artifacts/ws-search-symbol-windows.png。回归验证窗口反复缩放、水平滚动条、设置保留、重置位置、直达词改名和换绑、冲突与取消、编辑中删除前一行、双击、F2 和 Delete。离屏缩放因子 1、1.25、1.5 下布局和编辑回归测试均通过。见 artifacts/v1.87.0-scale-*.txt、artifacts/ws-search-layout-wide-windows.png、artifacts/ws-search-layout-narrow-windows.png 和 artifacts/ws-search-binding-windows.png。词库与目录重新校验，见 artifacts/v1.87.0-lookup.json。Node 模拟浏览器权限、批量请求与撤销、拒绝授权、标签关闭和网址变化。独立包的本机消息程序通过离线版本、两个客户端握手、拆包和来源检查。Chrome for Testing 和 Edge 使用隔离配置在无头模式加载包内扩展，桌面搜索框输入 <tangerine 并回车后，两张本地页面分别上报可见性切换。见 artifacts/v1.87.0-live-chrome.json、artifacts/v1.87.0-live-edge.json、artifacts/v1.87.0-browser-host.txt、artifacts/v1.87.0-browser-node.txt 和 artifacts/ws-search-browser-combined-windows.png。真实桌面焦点、授权弹窗和物理多屏未测。windeployqt 提示翻译文件不可用。
- ActionPanel-1.87.0-win-x64.zip 共 32,274,630 字节，SHA-256 为 6e3f04578669f5fd7034d88b3aeb054442692a2709dc55ebd11f934b46c39402。EXE SHA-256 为 8139b51eb26e2f422c81426d1bc29ffa2dffb6595c34e8f82a6ebfee21b19f01。

### v1.87.0 公开发布核验

- 远端 main 和标签解引用到提交 2ba8b93，发布页为 https://github.com/jettcck/ActionPanel/releases/tag/v1.87.0。
- ZIP 和 SHA256SUMS.txt 通过公开链接下载并逐字节比对，均与本地一致。包内 EXE 摘要及 CRC 通过。核验记录见 artifacts/v1.87.0-remote-verification.json。

## v1.88.0 搜索默认处理统一输入框

- 完整 CTest 7/7 通过，耗时 110.74 秒。Windows 和离屏搜索专项各 73 项通过，含初始化与清理。日志见 artifacts/v1.88.0-package.log、artifacts/v1.88.0-search-windows.txt 和 artifacts/v1.88.0-search-offscreen.txt。
- 独立 ZIP 在清除 Qt 环境后启动，版本、PE 版本、配置创建、README、ALIGNMENT、CRC 与清单核对通过。记录见 artifacts/v1.88.0-package-smoke.json。Windows 和离屏验证单一输入框、名称及 ID、重名候选、改名保留绑定、失效拒绝、停用、空白回退、保存旧模板和原文及网址编码预览。离屏缩放因子 1、1.25、1.5 的编辑和布局测试通过，见 artifacts/v1.88.0-scale-*.txt、artifacts/ws-search-default-action-windows.png 和 artifacts/ws-search-default-windows.png。词库与目录重新校验，见 artifacts/v1.88.0-lookup.json。Node 模拟浏览器权限、批量请求与撤销、拒绝授权、标签关闭和网址变化。独立包的本机消息程序通过离线版本、两个客户端握手、拆包和来源检查。Chrome for Testing 和 Edge 使用隔离配置在无头模式加载包内扩展，桌面搜索框输入 <tangerine 并回车后，两张本地页面分别上报可见性切换。见 artifacts/v1.88.0-live-chrome.json、artifacts/v1.88.0-live-edge.json、artifacts/v1.88.0-browser-host.txt、artifacts/v1.88.0-browser-node.txt 和 artifacts/ws-search-browser-combined-windows.png。真实桌面焦点、授权弹窗和物理多屏未测。windeployqt 提示翻译文件不可用。
- ActionPanel-1.88.0-win-x64.zip 共 32,278,539 字节，SHA-256 为 30574a444c69adc504ed4d8d6f44d70a1341c1c1d87ebd589f2718c0da4db7fe。EXE SHA-256 为 8159d4990cf342837496f4cb113f48ce8a726f8c65fcd8aa37aef9581cec091d。

### v1.88.0 公开发布核验

- 远端 main 和标签解引用到提交 d5e98cf，发布页为 https://github.com/jettcck/ActionPanel/releases/tag/v1.88.0。
- ZIP 和 SHA256SUMS.txt 通过公开链接下载并逐字节比对，均与本地一致。包内 EXE 摘要及 CRC 通过。核验记录见 artifacts/v1.88.0-remote-verification.json。

## v1.89.0 搜索优先级精度与最近使用排序

- 完整 CTest 7/7 通过，耗时 115.02 秒。Windows 和离屏搜索专项各 74 项通过，含初始化与清理。日志见 artifacts/v1.89.0-package.log、artifacts/v1.89.0-search-windows.txt 和 artifacts/v1.89.0-search-offscreen.txt。
- 独立 ZIP 在清除 Qt 环境后启动，版本、PE 版本、配置创建、README、ALIGNMENT、CRC 与清单核对通过。记录见 artifacts/v1.89.0-package-smoke.json。Windows 和离屏验证精确权重、最近使用时间、七天衰减、未记录时间的旧文件、无效时间、重复标识、上限、最高优先级、截断前排序、相同优先级下的精确匹配、清除与重新加载，见 artifacts/v1.89.0-focus-windows.txt 和 artifacts/v1.89.0-focus-offscreen.txt。离屏缩放因子 1、1.25、1.5 的编辑和布局测试通过，见 artifacts/v1.89.0-scale-*.txt、artifacts/ws-search-default-action-windows.png 和 artifacts/ws-search-default-windows.png。词库与目录重新校验，见 artifacts/v1.89.0-lookup.json。Node 模拟浏览器权限、批量请求与撤销、拒绝授权、标签关闭和网址变化。独立包的本机消息程序通过离线版本、两个客户端握手、拆包和来源检查。Chrome for Testing 和 Edge 使用隔离配置在无头模式加载包内扩展，桌面搜索框输入 <tangerine 并回车后，两张本地页面分别上报可见性切换。见 artifacts/v1.89.0-live-chrome.json、artifacts/v1.89.0-live-edge.json、artifacts/v1.89.0-browser-host.txt、artifacts/v1.89.0-browser-node.txt 和 artifacts/ws-search-browser-combined-windows.png。真实桌面焦点、授权弹窗和物理多屏未测。windeployqt 提示翻译文件不可用。
- ActionPanel-1.89.0-win-x64.zip 共 32,281,346 字节，SHA-256 为 b65764b8733f2a927789a9c2068b344b03b44f7e7af28c5b5602c2458aa4776a。EXE SHA-256 为 47eafe86f71d490ff59bb37f60c5e34a658651d6f25411f426b51725b625b6f6。

### v1.89.0 公开发布核验

- 远端 main 和标签解引用到提交 a973acf，发布页为 https://github.com/jettcck/ActionPanel/releases/tag/v1.89.0。
- ZIP 和 SHA256SUMS.txt 通过公开链接下载并逐字节比对，均与本地一致。包内 EXE 摘要及 CRC 通过。核验记录见 artifacts/v1.89.0-remote-verification.json。

## v1.90.0 文件结果位置与复制子菜单

- 完整 CTest 7/7 通过，耗时 110.92 秒。Windows 和离屏搜索专项各 75 项通过，含初始化与清理。日志见 artifacts/v1.90.0-package.log、artifacts/v1.90.0-search-windows.txt 和 artifacts/v1.90.0-search-offscreen.txt。
- 独立 ZIP 在清除 Qt 环境后启动，版本、PE 版本、配置创建、README、ALIGNMENT、CRC 与清单核对通过。记录见 artifacts/v1.90.0-package-smoke.json。Windows 与离屏验证右键和键盘菜单、子菜单返回、七种复制入口、文件与文件夹、名称和路径、失效目标与定位请求。文件与路径使用 CF_HDROP 和 CF_UNICODETEXT。Windows 菜单测试额外连续六轮通过，见 artifacts/v1.90.0-native-repeated-*.txt。复制为动作的面板粘贴在离屏模式验证。原生资源管理器前台选中未测。离屏缩放因子 1、1.25、1.5 的菜单、编辑和布局测试通过，见 artifacts/v1.90.0-scale-*.txt、artifacts/ws-search-file-main-windows.png 和 artifacts/ws-search-file-copy-windows.png。词库与目录重新校验，见 artifacts/v1.90.0-lookup.json。Node 模拟浏览器权限、批量请求与撤销、拒绝授权、标签关闭和网址变化。独立包的本机消息程序通过离线版本、两个客户端握手、拆包和来源检查。Chrome for Testing 和 Edge 使用隔离配置在无头模式加载包内扩展，桌面搜索框输入 <tangerine 并回车后，两张本地页面分别上报可见性切换。见 artifacts/v1.90.0-live-chrome.json、artifacts/v1.90.0-live-edge.json、artifacts/v1.90.0-browser-host.txt、artifacts/v1.90.0-browser-node.txt 和 artifacts/ws-search-browser-combined-windows.png。真实桌面焦点、授权弹窗和物理多屏未测。windeployqt 提示翻译文件不可用。
- ActionPanel-1.90.0-win-x64.zip 共 32,283,964 字节，SHA-256 为 2a11230f72594c874cabcab60a93edfb754a5520f8401d038c26b00769f90557。EXE SHA-256 为 7144ad75a9bca8ec45d20c45403db20080654425d71c03b6084f47ecce441db8。

### v1.90.0 公开发布核验

- 远端 main 和标签解引用到提交 89a52eb，发布页为 https://github.com/jettcck/ActionPanel/releases/tag/v1.90.0。
- ZIP 和 SHA256SUMS.txt 通过公开链接下载并逐字节比对，均与本地一致。包内 EXE 摘要及 CRC 通过。核验记录见 artifacts/v1.90.0-remote-verification.json。

## v1.91.0 文件搜索结果接入资源管理器菜单

- 完整 CTest 7/7 通过，耗时 107.92 秒。Windows 和离屏搜索专项各 76 项通过，含初始化与清理。日志见 artifacts/v1.91.0-package.log、artifacts/v1.91.0-search-windows.txt 和 artifacts/v1.91.0-search-offscreen.txt。
- 独立 ZIP 在清除 Qt 环境后启动，版本、PE 版本、配置创建、README、ALIGNMENT、CRC 与清单核对通过。记录见 artifacts/v1.91.0-package-smoke.json。Windows 与离屏验证系统菜单插入顺序、延迟读取、键盘展开与返回、切换结果和目标失效。Windows 使用真实 Shell 菜单查询普通文件和文件夹，核验复制命令。额外连续三轮实测系统复制临时目录、路径回读并切换到文件复制菜单，见 artifacts/v1.91.0-shell-repeated-*.txt 和 artifacts/ws-search-explorer-windows.png。未触发剪切、删除、创建快捷方式和属性。离屏缩放因子 1、1.25、1.5 的菜单、编辑和布局测试通过，见 artifacts/v1.91.0-scale-*.txt 和 artifacts/ws-search-file-main-windows.png。词库与目录重新校验，见 artifacts/v1.91.0-lookup.json。Node 模拟浏览器权限、批量请求与撤销、拒绝授权、标签关闭和网址变化。独立包的本机消息程序通过离线版本、两个客户端握手、拆包和来源检查。Chrome for Testing 和 Edge 使用隔离配置在无头模式加载包内扩展，桌面搜索框输入 <tangerine 并回车后，两张本地页面分别上报可见性切换。见 artifacts/v1.91.0-live-chrome.json、artifacts/v1.91.0-live-edge.json、artifacts/v1.91.0-browser-host.txt、artifacts/v1.91.0-browser-node.txt 和 artifacts/ws-search-browser-combined-windows.png。真实桌面焦点、授权弹窗和物理多屏未测。windeployqt 提示翻译文件不可用。
- ActionPanel-1.91.0-win-x64.zip 共 32,290,957 字节，SHA-256 为 4ca83134daade9a49fc860ee7869d5b1b21007155da1c5714e9efc54e6d7f85d。EXE SHA-256 为 93b71f88bfcda193128e382c32fdec2180bbf860fc8c7bcaea8f27ca15cb74fc。

### v1.91.0 公开发布核验

- 远端 main 和标签解引用到提交 c28e8f2，发布页为 https://github.com/jettcck/ActionPanel/releases/tag/v1.91.0。
- ZIP 和 SHA256SUMS.txt 通过公开链接下载并逐字节比对，均与本地一致。包内 EXE 摘要及 CRC 通过。核验记录见 artifacts/v1.91.0-remote-verification.json。

## v1.92.0 文件搜索结果移动到文件夹

- 完整 CTest 7/7 通过，耗时 110.75 秒。Windows 和离屏搜索专项各 77 项通过，含初始化与清理。日志见 artifacts/v1.92.0-package.log、artifacts/v1.92.0-search-windows.txt 和 artifacts/v1.92.0-search-offscreen.txt。
- 独立 ZIP 在清除 Qt 环境后启动，版本、PE 版本、配置创建、README、ALIGNMENT、CRC 与清单核对通过。记录见 artifacts/v1.92.0-package-smoke.json。Windows 与离屏验证搜索结果移动菜单的键盘展开、取消、同名冲突、同目录、目录移入自身与子目录、失效目标、普通文件和非空目录移动，使用临时样本和 Qt 目录选择器，系统原生目录对话框未测。离屏缩放因子 1、1.25、1.5 的菜单、编辑和布局测试通过，见 artifacts/v1.92.0-scale-*.txt 和 artifacts/ws-search-file-main-windows.png。词库与目录重新校验，见 artifacts/v1.92.0-lookup.json。Node 模拟浏览器权限、批量请求与撤销、拒绝授权、标签关闭和网址变化。独立包的本机消息程序通过离线版本、两个客户端握手、拆包和来源检查。Chrome for Testing 和 Edge 使用隔离配置在无头模式加载包内扩展，桌面搜索框输入 <tangerine 并回车后，两张本地页面分别上报可见性切换。见 artifacts/v1.92.0-live-chrome.json、artifacts/v1.92.0-live-edge.json、artifacts/v1.92.0-browser-host.txt、artifacts/v1.92.0-browser-node.txt 和 artifacts/ws-search-browser-combined-windows.png。真实桌面焦点、授权弹窗和物理多屏未测。windeployqt 提示翻译文件不可用。
- ActionPanel-1.92.0-win-x64.zip 共 32,293,261 字节，SHA-256 为 21e457b13cf16f343890ab96cc7d2cb1a6a9811fbf0174333873475af1551dbe。EXE SHA-256 为 39a4a26259ba2accf1a499a33543f4fe1c1234d509a20525b862e000eab071ea。

### v1.92.0 公开发布核验

- 远端 main 和标签解引用到提交 acb8c9e，发布页为 https://github.com/jettcck/ActionPanel/releases/tag/v1.92.0。
- ZIP 和 SHA256SUMS.txt 通过公开链接下载并逐字节比对，均与本地一致。包内 EXE 摘要及 CRC 通过。核验记录见 artifacts/v1.92.0-remote-verification.json。

## v1.93.0 文件搜索工具、设置和菜单样式

- 完整 CTest 7/7 通过，耗时 111.96 秒。Windows 和离屏搜索专项各 78 项通过，含初始化与清理。日志见 artifacts/v1.93.0-package.log、artifacts/v1.93.0-search-windows.txt 和 artifacts/v1.93.0-search-offscreen.txt。
- 独立 ZIP 在清除 Qt 环境后启动，版本、PE 版本、配置创建、README、ALIGNMENT、CRC 与清单核对通过。记录见 artifacts/v1.93.0-package-smoke.json。Windows 与离屏验证文件菜单顺序、工具入口、设置请求、目录禁用、失效文件、空文件和多块读取的三种摘要与取消。Windows 另跑八轮键盘菜单、复制和目录回读，见 artifacts/v1.93.0-menu-guarded-*.txt。完整测试未覆盖第三方插件和实际大文件耗时。离屏缩放因子 1、1.25、1.5 的菜单、编辑和布局测试通过，见 artifacts/v1.93.0-scale-*.txt 和 artifacts/ws-search-file-main-windows.png。词库与目录重新校验，见 artifacts/v1.93.0-lookup.json。Node 模拟浏览器权限、批量请求与撤销、拒绝授权、标签关闭和网址变化。独立包的本机消息程序通过离线版本、两个客户端握手、拆包和来源检查。Chrome for Testing 和 Edge 使用隔离配置在无头模式加载包内扩展，桌面搜索框输入 <tangerine 并回车后，两张本地页面分别上报可见性切换。见 artifacts/v1.93.0-live-chrome.json、artifacts/v1.93.0-live-edge.json、artifacts/v1.93.0-browser-host.txt、artifacts/v1.93.0-browser-node.txt 和 artifacts/ws-search-browser-combined-windows.png。真实桌面焦点、授权弹窗和物理多屏未测。windeployqt 提示翻译文件不可用。
- ActionPanel-1.93.0-win-x64.zip 共 32,300,291 字节，SHA-256 为 a4b8cf8101d0310b5c09d0f57669e732fe5ac0a8a694bd9775020d454f85e1a2。EXE SHA-256 为 6b93e9e150d1d3bc01da0b298e56106344175c0905d3f912c375cb5d78279860。

### v1.93.0 公开发布核验

- 远端 main 和标签解引用到提交 4c5aaeb，发布页为 https://github.com/jettcck/ActionPanel/releases/tag/v1.93.0。
- ZIP 和 SHA256SUMS.txt 通过公开链接下载并逐字节比对，均与本地一致。包内 EXE 摘要及 CRC 通过。核验记录见 artifacts/v1.93.0-remote-verification.json。

## v1.94.0 搜索输入框右键编辑与快捷搜索

- 完整 CTest 7/7 通过，耗时 152.88 秒。Windows 和离屏搜索专项各 79 项通过，含初始化与清理。日志见 artifacts/v1.94.0-package.log、artifacts/v1.94.0-search-windows.txt 和 artifacts/v1.94.0-search-offscreen.txt。
- 独立 ZIP 在清除 Qt 环境后启动，版本、PE 版本、配置创建、README、ALIGNMENT、CRC 与清单核对通过。记录见 artifacts/v1.94.0-package-smoke.json。主菜单持有索引与清除排序命令，修正范围重建后命令失效的问题。初次 CTest 在 QAction::activate 崩溃，修复后两次达到 150 秒上限。本机使用 -DACTIONPANEL_UI_TEST_TIMEOUT=360 复核，默认 150 秒不变。Windows 与离屏验证输入框菜单的编辑状态、选区、剪切后粘贴、四项直达、触发词自定义、末尾限定词、停用与回退、最近动作、帮助与设置。截图见 artifacts/ws-search-input-menu-windows.png。离屏缩放因子 1、1.25、1.5 的菜单、编辑和布局测试通过，见 artifacts/v1.94.0-scale-*.txt 和 artifacts/ws-search-file-main-windows.png。词库与目录重新校验，见 artifacts/v1.94.0-lookup.json。Node 模拟浏览器权限、批量请求与撤销、拒绝授权、标签关闭和网址变化。独立包的本机消息程序通过离线版本、两个客户端握手、拆包和来源检查。Chrome for Testing 和 Edge 使用隔离配置在无头模式加载包内扩展，桌面搜索框输入 <tangerine 并回车后，两张本地页面分别上报可见性切换。见 artifacts/v1.94.0-live-chrome.json、artifacts/v1.94.0-live-edge.json、artifacts/v1.94.0-browser-host.txt、artifacts/v1.94.0-browser-node.txt 和 artifacts/ws-search-browser-combined-windows.png。真实桌面焦点、授权弹窗和物理多屏未测。windeployqt 提示 Cannot open C:/Users/，未包含 Qt 翻译包。
- ActionPanel-1.94.0-win-x64.zip 共 32,303,497 字节，SHA-256 为 57032bccffba6a27b8d0538659d259e8a78529fef46dc185671fa9e0a9b9742a。EXE SHA-256 为 93d78eb2928de12affaf302c8880451fb19525f65015510be2e025d6440208d4。

### v1.94.0 公开发布核验

- 远端 main 和标签解引用到提交 4b43101，发布页为 https://github.com/jettcck/ActionPanel/releases/tag/v1.94.0。
- ZIP 和 SHA256SUMS.txt 通过公开链接下载并逐字节比对，均与本地一致。包内 EXE 摘要及 CRC 通过。核验记录见 artifacts/v1.94.0-remote-verification.json。

## v1.95.0 搜索结果分组筛选与数量标签

- 完整 CTest 7/7 通过，耗时 140.26 秒。Windows 和离屏搜索专项各 80 项通过，含初始化与清理。日志见 artifacts/v1.95.0-package.log、artifacts/v1.95.0-search-windows.txt 和 artifacts/v1.95.0-search-offscreen.txt。
- 独立 ZIP 在清除 Qt 环境后启动，版本、PE 版本、配置创建、README、ALIGNMENT、CRC 与清单核对通过。记录见 artifacts/v1.95.0-package-smoke.json。本机 CTest 的 UI 超时设置为 360 秒。离屏专项首次在文件行、第二次在文件工具中异常退出。Windows 日志两次均显示 thumbcache.dll_unloaded 和 0xc0000005。原独立文件联测在两平台各五轮未复现。现由测试主线程在整套测试期间维持 OLE 初始化，保留文件菜单和文件图标调用，未确认系统模块异常的唯一原因。Windows 与离屏验证正反切组、点击切组、混合列表还原、组内重新编号、设置和动作执行、分组消失、窄窗布局及高度变化。截图见 artifacts/ws-search-groups-single-windows.png 和 artifacts/ws-search-groups-actions-windows.png。离屏缩放因子 1、1.25、1.5 的菜单、编辑和布局测试通过，见 artifacts/v1.95.0-scale-*.txt 和 artifacts/ws-search-file-main-windows.png。词库与目录重新校验，见 artifacts/v1.95.0-lookup.json。Node 模拟浏览器权限、批量请求与撤销、拒绝授权、标签关闭和网址变化。独立包的本机消息程序通过离线版本、两个客户端握手、拆包和来源检查。Chrome for Testing 和 Edge 使用隔离配置在无头模式加载包内扩展，桌面搜索框输入 <tangerine 并回车后，两张本地页面分别上报可见性切换。见 artifacts/v1.95.0-live-chrome.json、artifacts/v1.95.0-live-edge.json、artifacts/v1.95.0-browser-host.txt、artifacts/v1.95.0-browser-node.txt 和 artifacts/ws-search-browser-combined-windows.png。真实桌面焦点、授权弹窗和物理多屏未测。windeployqt 提示 Cannot open C:/Users/，未包含 Qt 翻译包。
- ActionPanel-1.95.0-win-x64.zip 共 32,306,712 字节，SHA-256 为 c3edee9ac347cce873ebb0f59f66d6911e1495b1708eac15d1c3289363ccd7ad。EXE SHA-256 为 622302e23701522e4b5b5748c639b62faa352e6516f3711a8bbedcd345003dbb。

### v1.95.0 公开发布核验

- 远端 main 和标签解引用到提交 5247858，发布页为 https://github.com/jettcck/ActionPanel/releases/tag/v1.95.0。
- ZIP 和 SHA256SUMS.txt 通过公开链接下载并逐字节比对，均与本地一致。包内 EXE 摘要及 CRC 通过。核验记录见 artifacts/v1.95.0-remote-verification.json。

## v1.96.0 动作与设置搜索双行结果

- 完整 CTest 7/7 通过，耗时 148.53 秒。Windows 和离屏搜索专项各 81 项通过，含初始化与清理。日志见 artifacts/v1.96.0-package.log、artifacts/v1.96.0-search-windows.txt 和 artifacts/v1.96.0-search-offscreen.txt。
- 独立 ZIP 在清除 Qt 环境后启动，版本、PE 版本、配置创建、README、ALIGNMENT、CRC 与清单核对通过。记录见 artifacts/v1.96.0-package-smoke.json。本机 CTest 的 UI 超时设置为 360 秒。验证动作和设置的双行显示、图标文件和符号回退、面板位置去重、悬停文本转义、分组切换和窄窗。窗口恢复测试曾将计算结果与空查询的高度直接比较，改为检查位置、宽度、空查询高度，并在相同查询下核对完整窗口尺寸。Windows 截图见 artifacts/ws-search-rows-mixed-windows.png、artifacts/ws-search-rows-actions-windows.png 和 artifacts/ws-search-rows-settings-windows.png。离屏缩放因子 1、1.25、1.5 的菜单、编辑和布局测试通过，见 artifacts/v1.96.0-scale-*.txt 和 artifacts/ws-search-file-main-windows.png。词库与目录重新校验，见 artifacts/v1.96.0-lookup.json。Node 模拟浏览器权限、批量请求与撤销、拒绝授权、标签关闭和网址变化。独立包的本机消息程序通过离线版本、两个客户端握手、拆包和来源检查。Chrome for Testing 和 Edge 使用隔离配置在无头模式加载包内扩展，桌面搜索框输入 <tangerine 并回车后，两张本地页面分别上报可见性切换。见 artifacts/v1.96.0-live-chrome.json、artifacts/v1.96.0-live-edge.json、artifacts/v1.96.0-browser-host.txt、artifacts/v1.96.0-browser-node.txt 和 artifacts/ws-search-browser-combined-windows.png。真实桌面焦点、授权弹窗和物理多屏未测。windeployqt 提示 Cannot open C:/Users/，未包含 Qt 翻译包。
- ActionPanel-1.96.0-win-x64.zip 共 32,312,874 字节，SHA-256 为 d6afc54086a5926b411e91d50ccf252ac271964aa5725b18e970d80d27db685f。EXE SHA-256 为 10fd51be041d350e9c9d635dc6896cdb4209c5e80f6ea3618405e32651e23940。

### v1.96.0 公开发布核验

- 远端 main 和标签解引用到提交 015f0c7，发布页为 https://github.com/jettcck/ActionPanel/releases/tag/v1.96.0。
- ZIP 和 SHA256SUMS.txt 通过公开链接下载并逐字节比对，均与本地一致。包内 EXE 摘要及 CRC 通过。核验记录见 artifacts/v1.96.0-remote-verification.json。

## v1.97.0 长列表搜索与跨组操作

- 完整 CTest 7/7 通过，耗时 146.26 秒。Windows 和离屏搜索专项各 82 项通过，含初始化与清理。日志见 artifacts/v1.97.0-package.log、artifacts/v1.97.0-search-windows.txt 和 artifacts/v1.97.0-search-offscreen.txt。
- 独立 ZIP 在清除 Qt 环境后启动，版本、PE 版本、配置创建、README、ALIGNMENT、CRC 与清单核对通过。记录见 artifacts/v1.97.0-package-smoke.json。本机 CTest 的 UI 超时设置为 360 秒。首轮键盘测试仍预期动作和搜索两个组，现加入默认操作组的选择、顺序和标题断言。验证 63 个动作、1 项设置和 4 个默认操作同时出现，检查分组、滚动到底、执行、切换查询、文档 110 条和词典长列表，显式指定 16、1 和 0 条仍生效。Windows 截图见 artifacts/ws-search-large-mixed-windows.png、artifacts/ws-search-large-end-windows.png 和 artifacts/ws-search-large-operations-windows.png。离屏缩放因子 1、1.25、1.5 的菜单、编辑和布局测试通过，见 artifacts/v1.97.0-scale-*.txt 和 artifacts/ws-search-file-main-windows.png。词库与目录重新校验，见 artifacts/v1.97.0-lookup.json。Node 模拟浏览器权限、批量请求与撤销、拒绝授权、标签关闭和网址变化。独立包的本机消息程序通过离线版本、两个客户端握手、拆包和来源检查。Chrome for Testing 和 Edge 使用隔离配置在无头模式加载包内扩展，桌面搜索框输入 <tangerine 并回车后，两张本地页面分别上报可见性切换。见 artifacts/v1.97.0-live-chrome.json、artifacts/v1.97.0-live-edge.json、artifacts/v1.97.0-browser-host.txt、artifacts/v1.97.0-browser-node.txt 和 artifacts/ws-search-browser-combined-windows.png。真实桌面焦点、授权弹窗和物理多屏未测。windeployqt 提示 Cannot open C:/Users/，未包含 Qt 翻译包。
- ActionPanel-1.97.0-win-x64.zip 共 32,316,821 字节，SHA-256 为 ac9ff5300eaefdcfd4b09ca4d92cfeacf71bc2711de4816e4c6e5a7fcd15a3ac。EXE SHA-256 为 48e8bcd4a88cce7d0ebe2d738be5a7e2a78c68449b6d5e34eb536d2cbf7b18ef。

### v1.97.0 公开发布核验

- 远端 main 和标签解引用到提交 db3d355，发布页为 https://github.com/jettcck/ActionPanel/releases/tag/v1.97.0。
- ZIP 和 SHA256SUMS.txt 通过公开链接下载并逐字节比对，均与本地一致。包内 EXE 摘要及 CRC 通过。核验记录见 artifacts/v1.97.0-remote-verification.json。

## v1.98.0 搜索浮窗布局与自适应高度

- 完整 CTest 7/7 通过，耗时 129.41 秒。Windows 和离屏搜索专项各 83 项通过，含初始化与清理。日志见 artifacts/v1.98.0-package.log、artifacts/v1.98.0-search-windows.txt 和 artifacts/v1.98.0-search-offscreen.txt。
- 独立 ZIP 在清除 Qt 环境后启动，版本、PE 版本、配置创建、README、ALIGNMENT、CRC 与清单核对通过。记录见 artifacts/v1.98.0-package-smoke.json。本机 CTest 的 UI 超时设置为 360 秒。验证混合及单组高度、空结果提示、触发键、窄窗、贴底展开、回到单行及保存位置恢复。Windows 截图见 artifacts/ws-search-compact-single-windows.png、artifacts/ws-search-compact-empty-windows.png 和 artifacts/ws-search-large-mixed-windows.png。离屏缩放因子 1、1.25、1.5 的菜单、编辑和布局测试通过，见 artifacts/v1.98.0-scale-*.txt 和 artifacts/ws-search-file-main-windows.png。词库与目录重新校验，见 artifacts/v1.98.0-lookup.json。Node 模拟浏览器权限、批量请求与撤销、拒绝授权、标签关闭和网址变化。独立包的本机消息程序通过离线版本、两个客户端握手、拆包和来源检查。Chrome for Testing 和 Edge 使用隔离配置在无头模式加载包内扩展，桌面搜索框输入 <tangerine 并回车后，两张本地页面分别上报可见性切换。见 artifacts/v1.98.0-live-chrome.json、artifacts/v1.98.0-live-edge.json、artifacts/v1.98.0-browser-host.txt、artifacts/v1.98.0-browser-node.txt 和 artifacts/ws-search-browser-combined-windows.png。真实桌面焦点、授权弹窗和物理多屏未测。windeployqt 提示 Cannot open C:/Users/，未包含 Qt 翻译包。
- ActionPanel-1.98.0-win-x64.zip 共 32,317,961 字节，SHA-256 为 0766628f8401ca0940bc2f1da5e348e0aba54720fd13ba318baaedb372940252。EXE SHA-256 为 71127ad1d7fc3a45eec1b2cbe7c5fb6265716110cbfe974f90954045c75e37c4。

### v1.98.0 公开发布核验

- 远端 main 和标签解引用到提交 031b0a6，发布页为 https://github.com/jettcck/ActionPanel/releases/tag/v1.98.0。
- ZIP 和 SHA256SUMS.txt 通过公开链接下载并逐字节比对，均与本地一致。包内 EXE 摘要及 CRC 通过。核验记录见 artifacts/v1.98.0-remote-verification.json。

## v1.99.0 窗口搜索图标、进程名称与焦点切换

- 完整 CTest 7/7 通过，耗时 116.93 秒。Windows 和离屏搜索专项各 84 项通过，含初始化与清理。日志见 artifacts/v1.99.0-package.log、artifacts/v1.99.0-search-windows.txt 和 artifacts/v1.99.0-search-offscreen.txt。
- 独立 ZIP 在清除 Qt 环境后启动，版本、PE 版本、配置创建、README、ALIGNMENT、CRC 与清单核对通过。记录见 artifacts/v1.99.0-package-smoke.json。本机 CTest 的 UI 超时设置为 360 秒。首次离屏测试对无尖括号的第二个标题也要求出现转义字符，现逐行比较完整悬停文本，并单独检验带尖括号的标题。验证窗口行、标记图标、进程名、HTML 转义、窄窗和最小化状态。Windows 实测独立测试窗口图标、进程文件名搜索、拼音、菜单复制、最小化后恢复至前台及失效刷新。截图见 artifacts/ws-search-window-live-windows.png 和 artifacts/ws-search-window-rows-windows.png。离屏缩放因子 1、1.25、1.5 的菜单、编辑和布局测试通过，见 artifacts/v1.99.0-scale-*.txt 和 artifacts/ws-search-file-main-windows.png。词库与目录重新校验，见 artifacts/v1.99.0-lookup.json。Node 模拟浏览器权限、批量请求与撤销、拒绝授权、标签关闭和网址变化。独立包的本机消息程序通过离线版本、两个客户端握手、拆包和来源检查。Chrome for Testing 和 Edge 使用隔离配置在无头模式加载包内扩展，桌面搜索框输入 <tangerine 并回车后，两张本地页面分别上报可见性切换。见 artifacts/v1.99.0-live-chrome.json、artifacts/v1.99.0-live-edge.json、artifacts/v1.99.0-browser-host.txt、artifacts/v1.99.0-browser-node.txt 和 artifacts/ws-search-browser-combined-windows.png。浏览器真实桌面焦点、授权弹窗和物理多屏未测。windeployqt 提示 Cannot open C:/Users/，未包含 Qt 翻译包。
- ActionPanel-1.99.0-win-x64.zip 共 32,320,156 字节，SHA-256 为 7fab538b6c7f86525f70b926f15f99ca1b8a094dca9e5f348b2bb19b5a5fc782。EXE SHA-256 为 ded92a585d278d57733a8067ea2eea580cd967fba9f72ea8608e101e9a969c57。

### v1.99.0 公开发布核验

- 远端 main 和标签解引用到提交 0ce8c32，发布页为 https://github.com/jettcck/ActionPanel/releases/tag/v1.99.0。
- ZIP 和 SHA256SUMS.txt 通过公开链接下载并逐字节比对，均与本地一致。包内 EXE 摘要及 CRC 通过。核验记录见 artifacts/v1.99.0-remote-verification.json。

## v1.100.0 浏览器历史搜索范围与域名黑名单

- 完整 CTest 7/7 通过，耗时 113.18 秒。Windows 和离屏搜索专项各 85 项通过，含初始化与清理。日志见 artifacts/v1.100.0-package.log、artifacts/v1.100.0-search-windows.txt 和 artifacts/v1.100.0-search-offscreen.txt。
- 独立 ZIP 在清除 Qt 环境后启动，版本、PE 版本、配置创建、README、ALIGNMENT、CRC 与清单核对通过。记录见 artifacts/v1.100.0-package-smoke.json。本机 CTest 的 UI 超时设置为 360 秒。Windows 与离屏验证历史条件及域名的保存、还原、无效输入、旧配置、前后置触发词、相同关键词切换条件、无历史权限的连接和迟到响应。Node 测试验证 4 天与 1000 条候选、按序字符匹配、指定天数、先过滤再限制条数以及查询中撤销权限。截图见 artifacts/ws-search-browserHistory-windows.png。离屏缩放因子 1、1.25、1.5 的菜单、编辑和布局测试通过，见 artifacts/v1.100.0-scale-*.txt 和 artifacts/ws-search-file-main-windows.png。词库与目录重新校验，见 artifacts/v1.100.0-lookup.json。Node 模拟浏览器权限、批量请求与撤销、拒绝授权、标签关闭和网址变化。独立包的本机消息程序通过离线版本、两个客户端握手、拆包和来源检查。Chrome for Testing 和 Edge 使用隔离配置在无头模式加载包内扩展，桌面搜索框输入 <tangerine 并回车后，两张本地页面分别上报可见性切换。见 artifacts/v1.100.0-live-chrome.json、artifacts/v1.100.0-live-edge.json、artifacts/v1.100.0-browser-host.txt、artifacts/v1.100.0-browser-node.txt 和 artifacts/ws-search-browser-combined-windows.png。真实桌面焦点、授权弹窗和物理多屏未测。windeployqt 提示 Cannot open C:/Users/，未包含 Qt 翻译包。
- ActionPanel-1.100.0-win-x64.zip 共 32,325,071 字节，SHA-256 为 4040043137e2aadc71bb25f301ce21374e7c5d287e523b2a6e54bdd9237eb68a。EXE SHA-256 为 1617506cbf67c64829ed250391aac944548dafe9490b8a7fd3b7cf7b4c7f01c0。

### v1.100.0 公开发布核验

- 远端 main 和标签解引用到提交 864cc94，发布页为 https://github.com/jettcck/ActionPanel/releases/tag/v1.100.0。
- ZIP 和 SHA256SUMS.txt 通过公开链接下载并逐字节比对，均与本地一致。包内 EXE 摘要及 CRC 通过。核验记录见 artifacts/v1.100.0-remote-verification.json。
- 补充核验记录。v1.100.0 的 Edge 标签切换通过后，测试脚本首次等待子进程退出超时。重新检查时无残留测试进程或临时消息主机，URI 注册项与该版冒烟测试前的备份一致。后续发布同时检查联测退出码及清理结果。

## v1.101.0 混合搜索的浏览器图标、来源与选中提示

- 完整 CTest 7/7 通过，耗时 134.67 秒。Windows 和离屏搜索专项各 86 项通过，含初始化与清理。日志见 artifacts/v1.101.0-package.log、artifacts/v1.101.0-search-windows.txt 和 artifacts/v1.101.0-search-offscreen.txt。
- 独立 ZIP 在清除 Qt 环境后启动，版本、PE 版本、配置创建、README、ALIGNMENT、CRC 与清单核对通过。记录见 artifacts/v1.101.0-package-smoke.json。本机 CTest 的 UI 超时设置为 360 秒。首次离屏测试发现窄窗分组提示截断了历史操作。现优先显示回车操作，悬停保留完整快捷键。Windows 和离屏验证标签、书签、历史分类、读屏文本、转义、不同目录同网址、异步补充结果和同标题同网址同编号的两路标签。验证 Ctrl+0 恢复组内选中项、上下移动的操作提示及回车激活的连接和编号。截图见 artifacts/ws-search-browser-narrow-windows.png。离屏缩放因子 1、1.25、1.5 的菜单、编辑和布局测试通过，见 artifacts/v1.101.0-scale-*.txt 和 artifacts/ws-search-file-main-windows.png。词库与目录重新校验，见 artifacts/v1.101.0-lookup.json。Node 模拟浏览器权限、批量请求与撤销、拒绝授权、标签关闭和网址变化。独立包的本机消息程序通过离线版本、两个客户端握手、拆包和来源检查。Chrome for Testing 和 Edge 使用隔离配置在无头模式加载包内扩展，桌面搜索框输入 <tangerine 并回车后，两张本地页面分别上报可见性切换。见 artifacts/v1.101.0-live-chrome.json、artifacts/v1.101.0-live-edge.json、artifacts/v1.101.0-browser-host.txt、artifacts/v1.101.0-browser-node.txt 和 artifacts/ws-search-browser-combined-windows.png。浏览器真实桌面焦点、授权弹窗和物理多屏未测。windeployqt 提示 Cannot open C:/Users/，未包含 Qt 翻译包。
- ActionPanel-1.101.0-win-x64.zip 共 32,329,252 字节，SHA-256 为 182ede1c12b5e64eff90a7ebd0d9b585dcf48ed53283538af3a4d7299892f038。EXE SHA-256 为 e2182ea2290c152ded1e04ecf88ddf0e3e4609e57c8cae262384edfae64414af。

### v1.101.0 公开发布核验

- 远端 main 和标签解引用到提交 17718e5，发布页为 https://github.com/jettcck/ActionPanel/releases/tag/v1.101.0。
- ZIP 和 SHA256SUMS.txt 通过公开链接下载并逐字节比对，均与本地一致。包内 EXE 摘要及 CRC 通过。核验记录见 artifacts/v1.101.0-remote-verification.json。

## v1.102.0 按浏览器切换实时书签与本地结果

- 完整 CTest 7/7 通过，耗时 109.82 秒。Windows 和离屏搜索专项各 87 项通过，含初始化与清理。日志见 artifacts/v1.102.0-package.log、artifacts/v1.102.0-search-windows.txt 和 artifacts/v1.102.0-search-offscreen.txt。
- 独立 ZIP 在清除 Qt 环境后启动，版本、PE 版本、配置创建、README、ALIGNMENT、CRC 与清单核对通过。记录见 artifacts/v1.102.0-package-smoke.json。本机 CTest 的 UI 超时设置为 360 秒。首次后台联测缺少模拟权限接口 contains，补齐后重新运行。Windows 与离屏验证书签等待时隐藏同一浏览器的旧记录、独立显示其他浏览器的索引、扩展空结果、失败、超时、迟到回复、断开、读文件开关、右键查看来源及刷新后保留查询。Node 验证书签权限变更和迟到结果失效。截图见 artifacts/ws-search-bookmark-live-menu-windows.png。离屏缩放因子 1、1.25、1.5 的菜单、编辑和布局测试通过，见 artifacts/v1.102.0-scale-*.txt 和 artifacts/ws-search-file-main-windows.png。词库与目录重新校验，见 artifacts/v1.102.0-lookup.json。Node 模拟浏览器权限、批量请求与撤销、拒绝授权、标签关闭和网址变化。独立包的本机消息程序通过离线版本、两个客户端握手、拆包和来源检查。Chrome for Testing 和 Edge 使用隔离配置在无头模式加载包内扩展，桌面搜索框输入 <tangerine 并回车后，两张本地页面分别上报可见性切换。见 artifacts/v1.102.0-live-chrome.json、artifacts/v1.102.0-live-edge.json、artifacts/v1.102.0-browser-host.txt、artifacts/v1.102.0-browser-node.txt 和 artifacts/ws-search-browser-combined-windows.png。浏览器真实桌面焦点、授权弹窗和物理多屏未测。windeployqt 提示 Cannot open C:/Users/，未包含 Qt 翻译包。
- ActionPanel-1.102.0-win-x64.zip 共 32,331,004 字节，SHA-256 为 411d0f731a101b1af2eb683929d01bdd2747ddbc541f830990ce0f453d537d6d。EXE SHA-256 为 51f90e62143ad8c6c6f2666288d59a0047e4b0ee20cca653d1d539ae0d6caad2。

### v1.102.0 公开发布核验

- 远端 main 和标签解引用到提交 727f496，发布页为 https://github.com/jettcck/ActionPanel/releases/tag/v1.102.0。
- ZIP 和 SHA256SUMS.txt 通过公开链接下载并逐字节比对，均与本地一致。包内 EXE 摘要及 CRC 通过。核验记录见 artifacts/v1.102.0-remote-verification.json。

## v1.103.0 浏览器网址拖放、复制与失效标签移除

- 完整 CTest 7/7 通过，耗时 109.77 秒。Windows 和离屏搜索专项各 88 项通过，含初始化与清理。日志见 artifacts/v1.103.0-package.log、artifacts/v1.103.0-search-windows.txt 和 artifacts/v1.103.0-search-offscreen.txt。
- 独立 ZIP 在清除 Qt 环境后启动，版本、PE 版本、配置创建、README、ALIGNMENT、CRC 与清单核对通过。记录见 artifacts/v1.103.0-package-smoke.json。本机 CTest 的 UI 超时设置为 360 秒。Windows 和离屏测试覆盖浏览器三类结果的链接格式、原文、Qt 输入框接收拖放、选区优先、菜单复制、失效结果移除和重新输入同一搜索词时丢弃旧回执。Node 模拟标签关闭、替换、跳转、无关变化、过期请求。截图见 artifacts/ws-search-browser-transfer-windows.png。离屏缩放因子 1、1.25、1.5 的菜单、编辑和布局测试通过，见 artifacts/v1.103.0-scale-*.txt 和 artifacts/ws-search-file-main-windows.png。词库与目录重新校验，见 artifacts/v1.103.0-lookup.json。Node 模拟浏览器权限、批量请求与撤销、拒绝授权、标签关闭和网址变化。独立包的本机消息程序通过离线版本、两个客户端握手、拆包和来源检查。Chrome for Testing 和 Edge 使用隔离配置在无头模式加载包内扩展，桌面搜索框输入 <tangerine 并回车后，两张本地页面分别上报可见性切换。见 artifacts/v1.103.0-live-chrome.json、artifacts/v1.103.0-live-edge.json、artifacts/v1.103.0-browser-host.txt、artifacts/v1.103.0-browser-node.txt 和 artifacts/ws-search-browser-combined-windows.png。浏览器真实桌面焦点、授权弹窗和物理多屏未测。windeployqt 提示 Cannot open C:/Users/，未包含 Qt 翻译包。
- ActionPanel-1.103.0-win-x64.zip 共 32,333,768 字节，SHA-256 为 0aa5dccb1725aad2f985af1734709d4b1a23b964b40084b92cfe1451361b2af5。EXE SHA-256 为 0935ebbf5441e9dafa4aba2d5f1bb3868e830d79299dbd7523916113c2827058。

### v1.103.0 公开发布核验

- 远端 main 和标签解引用到提交 4485a0f，发布页为 https://github.com/jettcck/ActionPanel/releases/tag/v1.103.0。
- ZIP 和 SHA256SUMS.txt 通过公开链接下载并逐字节比对，均与本地一致。包内 EXE 摘要及 CRC 通过。核验记录见 artifacts/v1.103.0-remote-verification.json。

## v1.104.0 浏览器历史访问时间、分组与百条结果

- 完整 CTest 7/7 通过，耗时 112.92 秒。Windows 和离屏搜索专项各 89 项通过，含初始化与清理。日志见 artifacts/v1.104.0-package.log、artifacts/v1.104.0-search-windows.txt 和 artifacts/v1.104.0-search-offscreen.txt。
- 独立 ZIP 在清除 Qt 环境后启动，版本、PE 版本、配置创建、README、ALIGNMENT、CRC 与清单核对通过。记录见 artifacts/v1.104.0-package-smoke.json。本机 CTest 的 UI 超时设置为 360 秒。Windows 与离屏测试验证 2 条标签、100 条历史和 13 条书签，检查计数、切组、末行选择、网址复制、访问时间、缺失时间及窄窗。Node 覆盖新旧版上限、域名过滤和超长网址下的混合消息。截图见 artifacts/ws-search-history-mixed-windows.png 和 artifacts/ws-search-history-compact-windows.png。离屏缩放因子 1、1.25、1.5 的菜单、编辑和布局测试通过，见 artifacts/v1.104.0-scale-*.txt 和 artifacts/ws-search-file-main-windows.png。词库与目录重新校验，见 artifacts/v1.104.0-lookup.json。Node 模拟浏览器权限、批量请求与撤销、拒绝授权、标签关闭和网址变化。独立包的本机消息程序通过离线版本、两个客户端握手、拆包和来源检查。Chrome for Testing 和 Edge 使用隔离配置在无头模式加载包内扩展，桌面搜索框输入 <tangerine 并回车后，两张本地页面分别上报可见性切换。见 artifacts/v1.104.0-live-chrome.json、artifacts/v1.104.0-live-edge.json、artifacts/v1.104.0-browser-host.txt、artifacts/v1.104.0-browser-node.txt 和 artifacts/ws-search-browser-combined-windows.png。浏览器真实桌面焦点、授权弹窗和物理多屏未测。windeployqt 提示 Cannot open C:/Users/，未包含 Qt 翻译包。
- ActionPanel-1.104.0-win-x64.zip 共 32,335,662 字节，SHA-256 为 93c6c22d07051c5ca1a847a370dce1775f01e7eeed05d49cb2561dff424312e0。EXE SHA-256 为 32d982862c9171b83107e6c4cf453aa069452c384d66f37f39cdbd2cca5db7b9。

### v1.104.0 公开发布核验

- 远端 main 和标签解引用到提交 49d384b，发布页为 https://github.com/jettcck/ActionPanel/releases/tag/v1.104.0。
- ZIP 和 SHA256SUMS.txt 通过公开链接下载并逐字节比对，均与本地一致。包内 EXE 摘要及 CRC 通过。核验记录见 artifacts/v1.104.0-remote-verification.json。

## v1.105.0 浏览器标签、历史和书签支持拼音首字母

- 完整 CTest 7/7 通过，耗时 113.73 秒。Windows 和离屏搜索专项各 90 项通过，含初始化与清理。日志见 artifacts/v1.105.0-package.log、artifacts/v1.105.0-search-windows.txt 和 artifacts/v1.105.0-search-offscreen.txt。
- 独立 ZIP 在清除 Qt 环境后启动，版本、PE 版本、配置创建、README、ALIGNMENT、CRC 与清单核对通过。记录见 artifacts/v1.105.0-package-smoke.json。本机 CTest 的 UI 超时设置为 360 秒。Windows 和离屏覆盖跨浏览器、标题首字母、网址、书签目录、多词搜索、排序及本地回退。Node 验证先排序再截断、历史黑名单和原生检索。截图见 artifacts/ws-search-initials-main-windows.png 和 artifacts/ws-search-initials-mixed-windows.png。离屏缩放因子 1、1.25、1.5 的菜单、编辑和布局测试通过，见 artifacts/v1.105.0-scale-*.txt 和 artifacts/ws-search-file-main-windows.png。词库与目录重新校验，见 artifacts/v1.105.0-lookup.json。Node 模拟浏览器权限、批量请求与撤销、拒绝授权、标签关闭和网址变化。独立包的本机消息程序通过离线版本、两个客户端握手、拆包和来源检查。Chrome for Testing 和 Edge 使用隔离配置在无头模式加载包内扩展，桌面搜索框输入 @ssgn 并回车后，两张本地页面分别上报可见性切换。见 artifacts/v1.105.0-live-chrome.json、artifacts/v1.105.0-live-edge.json、artifacts/v1.105.0-browser-host.txt、artifacts/v1.105.0-browser-node.txt 和 artifacts/ws-search-browser-combined-windows.png。浏览器真实桌面焦点、授权弹窗和物理多屏未测。windeployqt 提示 Cannot open C:/Users/，未包含 Qt 翻译包。
- ActionPanel-1.105.0-win-x64.zip 共 32,339,761 字节，SHA-256 为 9e7aaa4573f1a593991047ea814fbafa8e4ada10d99264871e404a0a15f4bbb7。EXE SHA-256 为 1271f0f370addfe6699c9094ab4be21de3fde3e8755840d90bf19cef86c71848。

### v1.105.0 公开发布核验

- 远端 main 和标签解引用到提交 b90bb24，发布页为 https://github.com/jettcck/ActionPanel/releases/tag/v1.105.0。
- ZIP 和 SHA256SUMS.txt 通过公开链接下载并逐字节比对，均与本地一致。包内 EXE 摘要及 CRC 通过。核验记录见 artifacts/v1.105.0-remote-verification.json。

## v1.106.0 跨浏览器默认选中与查询中的标签变化

- 完整 CTest 7/7 通过，耗时 114.83 秒。Windows 和离屏搜索专项各 91 项通过，含初始化与清理。日志见 artifacts/v1.106.0-package.log、artifacts/v1.106.0-search-windows.txt 和 artifacts/v1.106.0-search-offscreen.txt。
- 独立 ZIP 在清除 Qt 环境后启动，版本、PE 版本、配置创建、README、ALIGNMENT、CRC 与清单核对通过。记录见 artifacts/v1.106.0-package-smoke.json。本机 CTest 的 UI 超时设置为 360 秒。Windows 与离屏模拟两个浏览器同编号、同网址的乱序回包，验证默认首项、手动定位、修改关键词后重置及按回车时实际接收切换指令的浏览器。Node 延迟书签答复，验证标签关闭、替换、跳转、同网址、待跳转和旧请求丢弃。截图见 artifacts/ws-search-initials-main-windows.png。离屏缩放因子 1、1.25、1.5 的菜单、编辑和布局测试通过，见 artifacts/v1.106.0-scale-*.txt 和 artifacts/ws-search-file-main-windows.png。词库与目录重新校验，见 artifacts/v1.106.0-lookup.json。Node 模拟浏览器权限、批量请求与撤销、拒绝授权、标签关闭和网址变化。独立包的本机消息程序通过离线版本、两个客户端握手、拆包和来源检查。Chrome for Testing 和 Edge 使用隔离配置在无头模式加载包内扩展，桌面搜索框输入 @ssgn 并回车后，两张本地页面分别上报可见性切换。见 artifacts/v1.106.0-live-chrome.json、artifacts/v1.106.0-live-edge.json、artifacts/v1.106.0-browser-host.txt、artifacts/v1.106.0-browser-node.txt 和 artifacts/ws-search-browser-combined-windows.png。浏览器真实桌面焦点、授权弹窗和物理多屏未测。windeployqt 提示 Cannot open C:/Users/，未包含 Qt 翻译包。
- ActionPanel-1.106.0-win-x64.zip 共 32,340,512 字节，SHA-256 为 0fc9942cbc0211d9744d3eba22906c25e9f1133ae04037fb12e1fd3db1b6ce77。EXE SHA-256 为 56c252f4ea0811d979145f1fbd477ecec67a080b3df478ba1347271fb3d07b9f。

### v1.106.0 公开发布核验

- 远端 main 和标签解引用到提交 92168b4，发布页为 https://github.com/jettcck/ActionPanel/releases/tag/v1.106.0。
- ZIP 和 SHA256SUMS.txt 通过公开链接下载并逐字节比对，均与本地一致。包内 EXE 摘要及 CRC 通过。核验记录见 artifacts/v1.106.0-remote-verification.json。

## v1.107.0 浏览器搜索显示网站图标

- 完整 CTest 7/7 通过，耗时 115.14 秒。Windows 和离屏搜索专项各 92 项通过，含初始化与清理。日志见 artifacts/v1.107.0-package.log、artifacts/v1.107.0-search-windows.txt 和 artifacts/v1.107.0-search-offscreen.txt。
- 独立 ZIP 在清除 Qt 环境后启动，版本、PE 版本、配置创建、README、ALIGNMENT、CRC 与清单核对通过。记录见 artifacts/v1.107.0-package-smoke.json。本机 CTest 的 UI 超时设置为 360 秒。Windows 与离屏检查两个不同固定颜色的网页图标、透明图、非法地址、错误编码、缺失像素与下一查询回退。Node 模拟浏览器图标接口，覆盖网址去重、权限范围、480 KiB 总预算、超时和旧版。截图见 artifacts/ws-search-sites-windows.png。离屏缩放因子 1、1.25、1.5 的菜单、编辑和布局测试通过，见 artifacts/v1.107.0-scale-*.txt 和 artifacts/ws-search-file-main-windows.png。词库与目录重新校验，见 artifacts/v1.107.0-lookup.json。Node 模拟浏览器权限、批量请求与撤销、拒绝授权、标签关闭和网址变化。独立包的本机消息程序通过离线版本、两个客户端握手、拆包和来源检查。Chrome for Testing 和 Edge 使用隔离配置在无头模式加载包内扩展，桌面搜索框输入 @ssgn 并回车后，两张本地页面分别上报可见性切换。测试页使用指定绿色网站图标，两个浏览器的桌面搜索窗口均检出目标像素，截图见 artifacts/v1.107.0-icons-chrome.png 和 artifacts/v1.107.0-icons-edge.png。见 artifacts/v1.107.0-live-chrome.json、artifacts/v1.107.0-live-edge.json、artifacts/v1.107.0-browser-host.txt、artifacts/v1.107.0-browser-node.txt 和 artifacts/ws-search-browser-combined-windows.png。浏览器真实桌面焦点、授权弹窗和物理多屏未测。windeployqt 提示 Cannot open C:/Users/，未包含 Qt 翻译包。
- ActionPanel-1.107.0-win-x64.zip 共 32,344,895 字节，SHA-256 为 dcde0f45cb0197be3468fd86d12c872b95f22d54d231c874b2f5422c6bc818ce。EXE SHA-256 为 3095dc5aeba33fd4296f50dbdb35c8f6453d093d563ab3b6ed93312ace9fb829。

### v1.107.0 公开发布核验

- 远端 main 和标签解引用到提交 f713336，发布页为 https://github.com/jettcck/ActionPanel/releases/tag/v1.107.0。
- ZIP 和 SHA256SUMS.txt 通过公开链接下载并逐字节比对，均与本地一致。包内 EXE 摘要及 CRC 通过。核验记录见 artifacts/v1.107.0-remote-verification.json。

## v1.108.0 浏览器分类角标与窄窗网址显示

- 完整 CTest 7/7 通过，耗时 116.22 秒。Windows 和离屏搜索专项各 93 项通过，含初始化与清理。日志见 artifacts/v1.108.0-package.log、artifacts/v1.108.0-search-windows.txt 和 artifacts/v1.108.0-search-offscreen.txt。
- 独立 ZIP 在清除 Qt 环境后启动，版本、PE 版本、配置创建、README、ALIGNMENT、CRC 与清单核对通过。记录见 artifacts/v1.108.0-package-smoke.json。本机 CTest 的 UI 超时设置为 360 秒。Chrome 模拟连接返回三类共同网址及相同像素，核对角标差异、长目录和网址的辅助说明、悬停文本、复制原值。截图见 artifacts/ws-search-badges-640-windows.png 和 artifacts/ws-search-badges-360-windows.png。Node 复测图标预算、过期响应和拼音搜索。离屏缩放因子 1、1.25、1.5 的菜单、编辑和布局测试通过，见 artifacts/v1.108.0-scale-*.txt 和 artifacts/ws-search-file-main-windows.png。词库与目录重新校验，见 artifacts/v1.108.0-lookup.json。Node 模拟浏览器权限、批量请求与撤销、拒绝授权、标签关闭和网址变化。独立包的本机消息程序通过离线版本、两个客户端握手、拆包和来源检查。Chrome for Testing 和 Edge 使用隔离配置在无头模式加载包内扩展，桌面搜索框输入 @ssgn 并回车后，两张本地页面分别上报可见性切换。测试页使用指定绿色网站图标，两个浏览器的桌面搜索窗口均检出目标像素，截图见 artifacts/v1.108.0-icons-chrome.png 和 artifacts/v1.108.0-icons-edge.png。见 artifacts/v1.108.0-live-chrome.json、artifacts/v1.108.0-live-edge.json、artifacts/v1.108.0-browser-host.txt、artifacts/v1.108.0-browser-node.txt 和 artifacts/ws-search-browser-combined-windows.png。浏览器真实桌面焦点、授权弹窗和物理多屏未测。windeployqt 提示 Cannot open C:/Users/，未包含 Qt 翻译包。
- ActionPanel-1.108.0-win-x64.zip 共 32,345,824 字节，SHA-256 为 e873acdcd727acf4d0598e284a705faa029b751b236d5049a5acce3093c7fe93。EXE SHA-256 为 81d7ffddaedf0fa081b4fd9a988244984b538bac02c959731d109c46018751e4。

### v1.108.0 公开发布核验

- 远端 main 和标签解引用到提交 ec82665，发布页为 https://github.com/jettcck/ActionPanel/releases/tag/v1.108.0。
- ZIP 和 SHA256SUMS.txt 通过公开链接下载并逐字节比对，均与本地一致。包内 EXE 摘要及 CRC 通过。核验记录见 artifacts/v1.108.0-remote-verification.json。

## v1.109.0 浏览器和动作搜索支持全拼与首字母混输

- 完整 CTest 7/7 通过，耗时 113.69 秒。Windows 和离屏搜索专项各 94 项通过，含初始化与清理。日志见 artifacts/v1.109.0-package.log、artifacts/v1.109.0-search-windows.txt 和 artifacts/v1.109.0-search-offscreen.txt。
- 独立 ZIP 在清除 Qt 环境后启动，版本、PE 版本、配置创建、README、ALIGNMENT、CRC 与清单核对通过。记录见 artifacts/v1.109.0-package-smoke.json。本机 CTest 的 UI 超时设置为 360 秒。桌面与离屏验证全拼、首字母混输、跨字段、原字高亮窗口截图及旧版首字母检索。Windows 截图见 artifacts/ws-search-initials-sousgn-windows.png、artifacts/ws-search-initials-SSuogongN-windows.png。初测动作排序混入书签样例，分离用例后通过。Node 检查 30 条弱匹配后的标题排序、历史权限和排除项。离屏缩放因子 1、1.25、1.5 的菜单、编辑和布局测试通过，见 artifacts/v1.109.0-scale-*.txt 和 artifacts/ws-search-file-main-windows.png。词库与目录重新校验，见 artifacts/v1.109.0-lookup.json。Node 模拟浏览器权限、批量请求与撤销、拒绝授权、标签关闭和网址变化。独立包的本机消息程序通过离线版本、两个客户端握手、拆包和来源检查。Chrome for Testing 和 Edge 使用隔离配置在无头模式加载包内扩展，桌面搜索框输入 @sousgn 并回车后，两张本地页面分别上报可见性切换。测试页使用指定绿色网站图标，两个浏览器的桌面搜索窗口均检出目标像素，截图见 artifacts/v1.109.0-icons-chrome.png 和 artifacts/v1.109.0-icons-edge.png。见 artifacts/v1.109.0-live-chrome.json、artifacts/v1.109.0-live-edge.json、artifacts/v1.109.0-browser-host.txt、artifacts/v1.109.0-browser-node.txt 和 artifacts/ws-search-browser-combined-windows.png。浏览器真实桌面焦点、授权弹窗和物理多屏未测。windeployqt 提示 Cannot open C:/Users/，未包含 Qt 翻译包。
- ActionPanel-1.109.0-win-x64.zip 共 32,473,237 字节，SHA-256 为 fc240297d1d078043194992bef3b5ec880c427ec77917b3c107513539310a276。EXE SHA-256 为 ffe27d4ed6d6e13e7c776e56e15b17f7241902ad58dfdb7f67e4c5e41e198f98。

### v1.109.0 公开发布核验

- 远端 main 和标签解引用到提交 9c5de07，发布页为 https://github.com/jettcck/ActionPanel/releases/tag/v1.109.0。
- ZIP 和 SHA256SUMS.txt 通过公开链接下载并逐字节比对，均与本地一致。包内 EXE 摘要及 CRC 通过。核验记录见 artifacts/v1.109.0-remote-verification.json。

## v1.110.0 文件、程序、窗口和设置支持拼音混输

- 完整 CTest 7/7 通过，耗时 116.33 秒。Windows 和离屏搜索专项各 95 项通过，含初始化与清理。日志见 artifacts/v1.110.0-package.log、artifacts/v1.110.0-search-windows.txt 和 artifacts/v1.110.0-search-offscreen.txt。
- 独立 ZIP 在清除 Qt 环境后启动，版本、PE 版本、配置创建、README、ALIGNMENT、CRC 与清单核对通过。记录见 artifacts/v1.110.0-package-smoke.json。本机 CTest 的 UI 超时设置为 360 秒。工具箱初测因测试未传入父窗口而崩溃，修正为从父窗口打开后通过。文件扩展名、查询顺序、工具箱、程序、手册、窗口、设置、文本指令及片段原文模式验证通过。复核浏览器和动作搜索混输。离屏缩放因子 1、1.25、1.5 的菜单、编辑和布局测试通过，见 artifacts/v1.110.0-scale-*.txt 和 artifacts/ws-search-file-main-windows.png。词库与目录重新校验，见 artifacts/v1.110.0-lookup.json。Node 模拟浏览器权限、批量请求与撤销、拒绝授权、标签关闭和网址变化。独立包的本机消息程序通过离线版本、两个客户端握手、拆包和来源检查。Chrome for Testing 和 Edge 使用隔离配置在无头模式加载包内扩展，桌面搜索框输入 @sousgn 并回车后，两张本地页面分别上报可见性切换。测试页使用指定绿色网站图标，两个浏览器的桌面搜索窗口均检出目标像素，截图见 artifacts/v1.110.0-icons-chrome.png 和 artifacts/v1.110.0-icons-edge.png。见 artifacts/v1.110.0-live-chrome.json、artifacts/v1.110.0-live-edge.json、artifacts/v1.110.0-browser-host.txt、artifacts/v1.110.0-browser-node.txt 和 artifacts/ws-search-browser-combined-windows.png。浏览器真实桌面焦点、授权弹窗和物理多屏未测。windeployqt 提示 Cannot open C:/Users/，未包含 Qt 翻译包。
- ActionPanel-1.110.0-win-x64.zip 共 32,474,225 字节，SHA-256 为 4370ce15319ad2386ddaa80ce1401d91fbbd5a8eea8feb7d2473d144e4f6b881。EXE SHA-256 为 e854658a21c1e7a3f4613eaebcaee321e3d165b081407933d3f1d26356be482a。

### v1.110.0 公开发布核验

- 远端 main 和标签解引用到提交 b23f50f，发布页为 https://github.com/jettcck/ActionPanel/releases/tag/v1.110.0。
- ZIP 和 SHA256SUMS.txt 通过公开链接下载并逐字节比对，均与本地一致。包内 EXE 摘要及 CRC 通过。核验记录见 artifacts/v1.110.0-remote-verification.json。

## v1.111.0 常用多音词支持全拼、首字母和混输

- 完整 CTest 7/7 通过，耗时 130.88 秒。Windows 和离屏搜索专项各 96 项通过，含初始化与清理。日志见 artifacts/v1.111.0-package.log、artifacts/v1.111.0-search-windows.txt 和 artifacts/v1.111.0-search-offscreen.txt。
- 独立 ZIP 在清除 Qt 环境后启动，版本、PE 版本、配置创建、README、ALIGNMENT、CRC 与清单核对通过。记录见 artifacts/v1.111.0-package-smoke.json。本机 CTest 的 UI 超时设置为 360 秒。重新生成并核对两端字表与 132 条相邻字规则。核心测试见 artifacts/v1.111.0-pinyin-unit.txt。多音词、分词边界、反例、旧读音、文件、动作和目录检索通过。Chrome 临时目录中的程序缺失，改用 Google 官方下载的 Chrome for Testing 159.0.8154.112，程序无 Authenticode 签名，已比对 Google 存储摘要和 305 个解压文件。新建的测试浏览器程序目录授予 Windows 应用容器读取与执行权限，保留沙箱。Chrome 和 Edge 测试页面标题含音乐。离屏缩放因子 1、1.25、1.5 的菜单、编辑和布局测试通过，见 artifacts/v1.111.0-scale-*.txt 和 artifacts/ws-search-file-main-windows.png。词库与目录重新校验，见 artifacts/v1.111.0-lookup.json。Node 模拟浏览器权限、批量请求与撤销、拒绝授权、标签关闭和网址变化。独立包的本机消息程序通过离线版本、两个客户端握手、拆包和来源检查。Chrome for Testing 和 Edge 使用隔离配置在无头模式加载包内扩展，桌面搜索框输入 @yinyue 并回车后，两张本地页面分别上报可见性切换。测试页使用指定绿色网站图标，两个浏览器的桌面搜索窗口均检出目标像素，截图见 artifacts/v1.111.0-icons-chrome.png 和 artifacts/v1.111.0-icons-edge.png。见 artifacts/v1.111.0-live-chrome.json、artifacts/v1.111.0-live-edge.json、artifacts/v1.111.0-browser-host.txt、artifacts/v1.111.0-browser-node.txt 和 artifacts/ws-search-browser-combined-windows.png。浏览器真实桌面焦点、授权弹窗和物理多屏未测。windeployqt 提示 Cannot open C:/Users/，未包含 Qt 翻译包。
- ActionPanel-1.111.0-win-x64.zip 共 32,480,297 字节，SHA-256 为 5a046bfc8c10829a02c5e9e8c43ee499f210a037b37706a8205a285bae1a0dbf。EXE SHA-256 为 1b955cb314929b7de189f73423153131548379466fc062b244a937fc3ccd15d6。

### v1.111.0 公开发布核验

- 远端 main 和标签解引用到提交 ceec696，发布页为 https://github.com/jettcck/ActionPanel/releases/tag/v1.111.0。
- ZIP 和 SHA256SUMS.txt 通过公开链接下载并逐字节比对，均与本地一致。包内 EXE 摘要及 CRC 通过。核验记录见 artifacts/v1.111.0-remote-verification.json。

## v1.112.0 汉字、全拼和首字母混合搜索

- 完整 CTest 7/7 通过，耗时 127.37 秒。Windows 和离屏搜索专项各 97 项通过，含初始化与清理。日志见 artifacts/v1.112.0-package.log、artifacts/v1.112.0-search-windows.txt 和 artifacts/v1.112.0-search-offscreen.txt。
- 独立 ZIP 在清除 Qt 环境后启动，版本、PE 版本、配置创建、README、ALIGNMENT、CRC 与清单核对通过。记录见 artifacts/v1.112.0-package-smoke.json。本机 CTest 的 UI 超时设置为 360 秒。前两次 Windows 搜索专项的输入法状态回变，第二次网页引擎 Alt+↓ 也未触发，见 artifacts/v1.112.0-first-windows.txt 和 artifacts/v1.112.0-second-windows.txt。相同构建输入法单测连续三次、网页引擎单测、含输入法的原顺序前 14 项及完整 Windows 专项复测通过，见 artifacts/v1.112.0-ime-check-*.txt、artifacts/v1.112.0-focus-probe-*.txt 和 artifacts/v1.112.0-search-windows.txt。未改动输入法和引擎快捷键，间歇失败原因未确定。逐字核对汉字、全拼、首字母和空格通配，测试同字重复、倒序、描述与标题分开匹配、文件限制与浏览器目录。核心测试见 artifacts/v1.112.0-pinyin-unit.txt。离屏缩放因子 1、1.25、1.5 的菜单、编辑和布局测试通过，见 artifacts/v1.112.0-scale-*.txt 和 artifacts/ws-search-file-main-windows.png。词库与目录重新校验，见 artifacts/v1.112.0-lookup.json。Node 模拟浏览器权限、批量请求与撤销、拒绝授权、标签关闭和网址变化。独立包的本机消息程序通过离线版本、两个客户端握手、拆包和来源检查。Chrome for Testing 和 Edge 使用隔离配置在无头模式加载包内扩展，桌面搜索框输入 @音yue 并回车后，两张本地页面分别上报可见性切换。测试页使用指定绿色网站图标，两个浏览器的桌面搜索窗口均检出目标像素，截图见 artifacts/v1.112.0-icons-chrome.png 和 artifacts/v1.112.0-icons-edge.png。见 artifacts/v1.112.0-live-chrome.json、artifacts/v1.112.0-live-edge.json、artifacts/v1.112.0-browser-host.txt、artifacts/v1.112.0-browser-node.txt 和 artifacts/ws-search-browser-combined-windows.png。浏览器真实桌面焦点、授权弹窗和物理多屏未测。windeployqt 提示 Cannot open C:/Users/，未包含 Qt 翻译包。
- ActionPanel-1.112.0-win-x64.zip 共 32,481,892 字节，SHA-256 为 9f7aaf289fc0a1ad38e77f94cc7883f3dca0207bbd5a788fb9711b2ba5cdcd87。EXE SHA-256 为 3d9d2ffc3e253099d6b04df409ce04f3ebf7bb9fe65b7dd39fa9dce497ab71e3。

### v1.112.0 公开发布核验

- 远端 main 和标签解引用到提交 c2f256f，发布页为 https://github.com/jettcck/ActionPanel/releases/tag/v1.112.0。
- ZIP 和 SHA256SUMS.txt 通过公开链接下载并逐字节比对，均与本地一致。包内 EXE 摘要及 CRC 通过。核验记录见 artifacts/v1.112.0-remote-verification.json。

## v1.113.0 浏览器结果更新时保留正在操作的菜单

- 完整 CTest 7/7 通过，耗时 137.60 秒。Windows 和离屏搜索专项各 98 项通过，含初始化与清理。日志见 artifacts/v1.113.0-package.log、artifacts/v1.113.0-search-windows.txt 和 artifacts/v1.113.0-search-offscreen.txt。
- 独立 ZIP 在清除 Qt 环境后启动，版本、PE 版本、配置创建、README、ALIGNMENT、CRC 与清单核对通过。记录见 artifacts/v1.113.0-package-smoke.json。本机 CTest 的 UI 超时设置为 360 秒。两个模拟连接使用相同标签编号和网址，先从 Edge 打开菜单，再由 Chrome 返回排名更高的结果。验证键盘打开、右键打开、保持菜单项、Esc、执行并保留、标签关闭和换词。首轮离屏重点测试中 superSearchBrowserTransfer 发现另一浏览器撤销标签时列表仍有 4 行，应为 3 行。现对整份已列出结果检查有效性，标签撤销立即刷新。原始日志见 artifacts/v1.113.0-first-focus-offscreen.txt。离屏缩放因子 1、1.25、1.5 的菜单、编辑和布局测试通过，见 artifacts/v1.113.0-scale-*.txt 和 artifacts/ws-search-file-main-windows.png。词库与目录重新校验，见 artifacts/v1.113.0-lookup.json。Node 模拟浏览器权限、批量请求与撤销、拒绝授权、标签关闭和网址变化。独立包的本机消息程序通过离线版本、两个客户端握手、拆包和来源检查。Chrome for Testing 和 Edge 使用隔离配置在无头模式加载包内扩展，桌面搜索框输入 @音yue 并回车后，两张本地页面分别上报可见性切换。测试页使用指定绿色网站图标，两个浏览器的桌面搜索窗口均检出目标像素，截图见 artifacts/v1.113.0-icons-chrome.png 和 artifacts/v1.113.0-icons-edge.png。见 artifacts/v1.113.0-live-chrome.json、artifacts/v1.113.0-live-edge.json、artifacts/v1.113.0-browser-host.txt、artifacts/v1.113.0-browser-node.txt 和 artifacts/ws-search-browser-combined-windows.png。浏览器真实桌面焦点、授权弹窗和物理多屏未测。windeployqt 提示 Cannot open C:/Users/，未包含 Qt 翻译包。
- ActionPanel-1.113.0-win-x64.zip 共 32,483,149 字节，SHA-256 为 b649073e4e9af24fb61fc0b3e62b24abe77421549aa0f3734f47335e770eafce。EXE SHA-256 为 c728226ead27351129480d018e5924fe90be9d7e373b9051ad6a6d996b8b49e6。

### v1.113.0 公开发布核验

- 远端 main 和标签解引用到提交 27eed9f，发布页为 https://github.com/jettcck/ActionPanel/releases/tag/v1.113.0。
- ZIP 和 SHA256SUMS.txt 通过公开链接下载并逐字节比对，均与本地一致。包内 EXE 摘要及 CRC 通过。核验记录见 artifacts/v1.113.0-remote-verification.json。

## v1.114.0 按住鼠标时保持搜索结果位置

- 完整 CTest 7/7 通过，耗时 151.72 秒。Windows 和离屏搜索专项各 99 项通过，含初始化与清理。日志见 artifacts/v1.114.0-package.log、artifacts/v1.114.0-search-windows.txt 和 artifacts/v1.114.0-search-offscreen.txt。
- 独立 ZIP 在清除 Qt 环境后启动，版本、PE 版本、配置创建、README、ALIGNMENT、CRC 与清单核对通过。记录见 artifacts/v1.114.0-package-smoke.json。本机 CTest 的 UI 超时设置为 360 秒。模拟 Edge 与 Chrome 使用相同标签编号及网址。鼠标按住期间后到的结果排名更高，左键执行、中键保留、右键转入菜单后回车均命中原浏览器。另测标签关闭、改词、失去捕获、窗口停用、Esc、移出条目以及未钉住时左键执行后隐藏。见 artifacts/v1.114.0-focus-windows.txt 和 artifacts/v1.114.0-focus-offscreen.txt。Windows 停用及失去捕获由 Qt 事件模拟，实体跨应用拖放未测。离屏缩放因子 1、1.25、1.5 的菜单、编辑和布局测试通过，见 artifacts/v1.114.0-scale-*.txt 和 artifacts/ws-search-file-main-windows.png。词库与目录重新校验，见 artifacts/v1.114.0-lookup.json。Node 模拟浏览器权限、批量请求与撤销、拒绝授权、标签关闭和网址变化。独立包的本机消息程序通过离线版本、两个客户端握手、拆包和来源检查。Chrome for Testing 和 Edge 使用隔离配置在无头模式加载包内扩展，桌面搜索框输入 @音yue 并回车后，两张本地页面分别上报可见性切换。测试页使用指定绿色网站图标，两个浏览器的桌面搜索窗口均检出目标像素，截图见 artifacts/v1.114.0-icons-chrome.png 和 artifacts/v1.114.0-icons-edge.png。见 artifacts/v1.114.0-live-chrome.json、artifacts/v1.114.0-live-edge.json、artifacts/v1.114.0-browser-host.txt、artifacts/v1.114.0-browser-node.txt 和 artifacts/ws-search-browser-combined-windows.png。浏览器真实桌面焦点、授权弹窗和物理多屏未测。windeployqt 提示 Cannot open C:/Users/，未包含 Qt 翻译包。
- ActionPanel-1.114.0-win-x64.zip 共 32,483,520 字节，SHA-256 为 712376d5770277e57938b545c56b2b1662312a9a9d422eef1ace85ebace1bddd。EXE SHA-256 为 1a484ef3c120c22634cb6ec352fd371cdfe52058caf61dca66d7b49b09446f20。

### v1.114.0 公开发布核验

- 远端 main 和标签解引用到提交 ed419d6，发布页为 https://github.com/jettcck/ActionPanel/releases/tag/v1.114.0。
- ZIP 和 SHA256SUMS.txt 通过公开链接下载并逐字节比对，均与本地一致。包内 EXE 摘要及 CRC 通过。核验记录见 artifacts/v1.114.0-remote-verification.json。

## v1.115.0 关闭菜单后显示已返回的网络搜索联想词

- 完整 CTest 7/7 通过，耗时 154.98 秒。Windows 和离屏搜索专项各 100 项通过，含初始化与清理。日志见 artifacts/v1.115.0-package.log、artifacts/v1.115.0-search-windows.txt 和 artifacts/v1.115.0-search-offscreen.txt。
- 独立 ZIP 在清除 Qt 环境后启动，版本、PE 版本、配置创建、README、ALIGNMENT、CRC 与清单核对通过。记录见 artifacts/v1.115.0-package-smoke.json。上轮完整 CTest 耗时 151.72 秒，UI 用例已超过原 150 秒默认超时。本轮将新建构建目录的默认值与本机现用的 360 秒对齐。由本地 HTTP 服务返回联想词，等待 WebSuggestions::ready 后检查菜单保持原项，Esc、执行并保留、中键、右键、换词、跨组切换及隐藏窗口共七组。见 artifacts/v1.115.0-focus-windows.txt 和 artifacts/v1.115.0-focus-offscreen.txt。未使用公网联想词服务。
- Windows 首次完整搜索专项有三项失败，superSearchBrowserMenuRefresh 的菜单选中项为空，superSearchBrowserMouseRefresh 的列表从 1 行变成 2 行，superSearchRealtimeMenusAndTimeout 未见超时提示。四项组合复测第 2 次又出现 WebCompletionRefresh 和 BrowserMenuRefresh 的菜单选中项为空。保留原断言，使用同一构建，三次带信号日志的菜单及鼠标组合和后续连续两次含超时的四项组合均通过。原因尚未确定，原始记录见 artifacts/v1.115.0-first-windows.txt、artifacts/v1.115.0-interaction-check-*.txt、artifacts/v1.115.0-timing-*.txt。
- 离屏缩放因子 1、1.25、1.5 的菜单、编辑和布局测试通过，见 artifacts/v1.115.0-scale-*.txt 和 artifacts/ws-search-file-main-windows.png。词库与目录重新校验，见 artifacts/v1.115.0-lookup.json。Node 模拟浏览器权限、批量请求与撤销、拒绝授权、标签关闭和网址变化。独立包的本机消息程序通过离线版本、两个客户端握手、拆包和来源检查。Chrome for Testing 和 Edge 使用隔离配置在无头模式加载包内扩展，桌面搜索框输入 @音yue 并回车后，两张本地页面分别上报可见性切换。测试页使用指定绿色网站图标，两个浏览器的桌面搜索窗口均检出目标像素，截图见 artifacts/v1.115.0-icons-chrome.png 和 artifacts/v1.115.0-icons-edge.png。见 artifacts/v1.115.0-live-chrome.json、artifacts/v1.115.0-live-edge.json、artifacts/v1.115.0-browser-host.txt、artifacts/v1.115.0-browser-node.txt 和 artifacts/ws-search-browser-combined-windows.png。浏览器真实桌面焦点、授权弹窗和物理多屏未测。windeployqt 提示 Cannot open C:/Users/，未包含 Qt 翻译包。
- ActionPanel-1.115.0-win-x64.zip 共 32,483,777 字节，SHA-256 为 b54f3a479d8f335c3f7ca21a2c45f02f88d472af0288a8460b4964625c9ed5aa。EXE SHA-256 为 0775b960d106ad80a2e2d4fc19b4279c812cf3d30049516f5c8214dc05fdf650。

### v1.115.0 公开发布核验

- 远端 main 和标签解引用到提交 1f8e427，发布页为 https://github.com/jettcck/ActionPanel/releases/tag/v1.115.0。
- ZIP 和 SHA256SUMS.txt 通过公开链接下载并逐字节比对，均与本地一致。包内 EXE 摘要及 CRC 通过。核验记录见 artifacts/v1.115.0-remote-verification.json。

## v1.116.0 切换搜索分组时保留选中项

- 完整 CTest 7/7 通过，耗时 139.53 秒。Windows 和离屏搜索专项各 101 项通过，含初始化与清理。日志见 artifacts/v1.116.0-package.log、artifacts/v1.116.0-search-windows.txt 和 artifacts/v1.116.0-search-offscreen.txt。
- 独立 ZIP 在清除 Qt 环境后启动，版本、PE 版本、配置创建、README、ALIGNMENT、CRC 与清单核对通过。记录见 artifacts/v1.116.0-package-smoke.json。本机 CTest 的 UI 超时设置为 360 秒。混合列表包含一个动作、18 条正文相同的片段和一个设置页。可见行数为 3，核验 Ctrl+Tab、End、Ctrl+0、点击当前组、末项滚动定位、回车命中原设置及换词重置。另查 360 像素宽窗口中分组提示的可见性和还原后的隐藏状态。
- Windows 首次重点测试出现菜单选中项变空，见 artifacts/v1.116.0-first-focus-windows.txt。重复记录菜单与列表的 Qt 事件，第六次在键盘选择后收到了无按键 MouseMove，随后选中项变空，模拟按住的结果列表也收到无按键移动并取消等待。见 artifacts/v1.116.0-trace-6.txt。仅在 Windows 自动化等待异步回复时隔离目标控件收到的无按键鼠标移动，保留原断言，另发同类事件确认失去按键后确实撤销点击。正式程序的鼠标处理未改。见 artifacts/v1.116.0-focus-windows.txt、artifacts/v1.116.0-focus-offscreen.txt 和 artifacts/ws-search-groups-single-windows.png。离屏缩放因子 1、1.25、1.5 的菜单、编辑和布局测试通过，见 artifacts/v1.116.0-scale-*.txt 和 artifacts/ws-search-file-main-windows.png。词库与目录重新校验，见 artifacts/v1.116.0-lookup.json。Node 模拟浏览器权限、批量请求与撤销、拒绝授权、标签关闭和网址变化。独立包的本机消息程序通过离线版本、两个客户端握手、拆包和来源检查。首次 Chrome 联测截图仍是空查询，图标命中为 0，回车后页面未切换。保留 artifacts/v1.116.0-first-icons-chrome.png。联测助手改为呼出后等待 0.9 秒并在回车前检查页面图标，使用同一包复测通过。Chrome for Testing 和 Edge 使用隔离配置在无头模式加载包内扩展，桌面搜索框输入 @音yue 并回车后，两张本地页面分别上报可见性切换。测试页使用指定绿色网站图标，两个浏览器的桌面搜索窗口均检出目标像素，截图见 artifacts/v1.116.0-icons-chrome.png 和 artifacts/v1.116.0-icons-edge.png。见 artifacts/v1.116.0-live-chrome.json、artifacts/v1.116.0-live-edge.json、artifacts/v1.116.0-browser-host.txt、artifacts/v1.116.0-browser-node.txt 和 artifacts/ws-search-browser-combined-windows.png。浏览器真实桌面焦点、授权弹窗和物理多屏未测。windeployqt 提示 Cannot open C:/Users/，未包含 Qt 翻译包。
- ActionPanel-1.116.0-win-x64.zip 共 32,484,400 字节，SHA-256 为 367c56fe1964a8efa50043dbe0de413816f97d6381989213a9ad647b5457d3e4。EXE SHA-256 为 96ab773211497aa41ddf9ce61dc6a095bbbf5a95955f39c0d609b331c5c9aafc。

### v1.116.0 公开发布核验

- 远端 main 和标签解引用到提交 91fd235，发布页为 https://github.com/jettcck/ActionPanel/releases/tag/v1.116.0。
- ZIP 和 SHA256SUMS.txt 通过公开链接下载并逐字节比对，均与本地一致。包内 EXE 摘要及 CRC 通过。核验记录见 artifacts/v1.116.0-remote-verification.json。

## v1.117.0 搜索结果中的普通文件可跨盘移动

- 完整 CTest 7/7 通过，耗时 177.75 秒。Windows 和离屏搜索专项各 101 项通过，含初始化与清理。日志见 artifacts/v1.117.0-package.log、artifacts/v1.117.0-search-windows.txt 和 artifacts/v1.117.0-search-offscreen.txt。
- 首轮 CTest 为 6/7。独立 UI 复测的拖放用例未找到通用场景的面板槽位，单独运行三次通过，见 artifacts/v1.117.0-first-ctest.log、artifacts/v1.117.0-full-ui-diagnostic.txt 和 artifacts/v1.117.0-tile-*.txt。原测试只指定了管理窗口的场景，现将测试面板也固定到通用场景并检查场景与原槽位。跨卷数据样本补入实际 NUL 字节。CTest 增加 UI 独立日志，复测 351 项通过、3 项跳过，见 artifacts/v1.117.0-full-ui.txt。
- 独立 ZIP 在清除 Qt 环境后启动，版本、PE 版本、配置创建、README、ALIGNMENT、CRC 与清单核对通过。记录见 artifacts/v1.117.0-package-smoke.json。本机 CTest 的 UI 超时设置为 360 秒。启用 ACTIONPANEL_TEST_OTHER_VOLUME，用 C、E 两个 NTFS 卷内新建的临时目录核验普通文件往返、中文路径、二进制内容、空文件、目标重名、进度窗显示时取消、路径更新及跨卷目录保留。见 artifacts/v1.117.0-focus-windows.txt 和 artifacts/v1.117.0-focus-offscreen.txt。未验证大文件传输中途取消、源文件删除失败及断电恢复。离屏缩放因子 1、1.25、1.5 的菜单、编辑和布局测试通过，见 artifacts/v1.117.0-scale-*.txt 和 artifacts/ws-search-file-main-windows.png。词库与目录重新校验，见 artifacts/v1.117.0-lookup.json。Node 模拟浏览器权限、批量请求与撤销、拒绝授权、标签关闭和网址变化。独立包的本机消息程序通过离线版本、两个客户端握手、拆包和来源检查。Chrome for Testing 和 Edge 使用隔离配置在无头模式加载包内扩展，桌面搜索框输入 @音yue 并回车后，两张本地页面分别上报可见性切换。测试页使用指定绿色网站图标，两个浏览器的桌面搜索窗口均检出目标像素，截图见 artifacts/v1.117.0-icons-chrome.png 和 artifacts/v1.117.0-icons-edge.png。见 artifacts/v1.117.0-live-chrome.json、artifacts/v1.117.0-live-edge.json、artifacts/v1.117.0-browser-host.txt、artifacts/v1.117.0-browser-node.txt 和 artifacts/ws-search-browser-combined-windows.png。浏览器真实桌面焦点、授权弹窗和物理多屏未测。windeployqt 提示 Cannot open C:/Users/，未包含 Qt 翻译包。
- ActionPanel-1.117.0-win-x64.zip 共 32,488,653 字节，SHA-256 为 624adff974bb6f246baf66f736fd01217f2c7840504e4fecf91652b3a2224c56。EXE SHA-256 为 b4bf51e16a51a44b2c9ce2262310898a326201ca0654bf0ec2dbfee67b9fbf31。

### v1.117.0 公开发布核验

- 远端 main 和标签解引用到提交 f6a5923，发布页为 https://github.com/jettcck/ActionPanel/releases/tag/v1.117.0。
- ZIP 和 SHA256SUMS.txt 通过公开链接下载并逐字节比对，均与本地一致。包内 EXE 摘要及 CRC 通过。核验记录见 artifacts/v1.117.0-remote-verification.json。

## v1.118.0 搜索框粘贴多行文字时自动合并

- 完整 CTest 7/7 通过，耗时 121.20 秒。Windows 和离屏搜索专项各 102 项通过，含初始化与清理。日志见 artifacts/v1.118.0-package.log、artifacts/v1.118.0-search-windows.txt 和 artifacts/v1.118.0-search-offscreen.txt。
- 完整 UI 测试 352 项通过、3 项跳过，见 artifacts/v1.118.0-full-ui.txt。核对 Ctrl+V、Shift+Insert、菜单粘贴，包含 CR、LF、CRLF、空行、Unicode 行段分隔符、只读状态、选区替换与撤销。普通动作按回车提交合并后的参数，实时动作收到一次合并后的搜索词。剪贴板原文保持不变。原版具体分隔方式未实测。见 artifacts/v1.118.0-focus-windows.txt、artifacts/v1.118.0-focus-offscreen.txt 和 artifacts/v1.118.0-scale-*.txt。
- 独立 ZIP 在清除 Qt 环境后启动，版本、PE 版本、配置创建、README、ALIGNMENT、CRC 与清单核对通过。记录见 artifacts/v1.118.0-package-smoke.json。本机 CTest 的 UI 超时设置为 360 秒。C、E 两个 NTFS 卷的普通文件移动回归通过。离屏缩放因子 1、1.25、1.5 的菜单、编辑和布局测试通过，见 artifacts/v1.118.0-scale-*.txt 和 artifacts/ws-search-file-main-windows.png。词库与目录重新校验，见 artifacts/v1.118.0-lookup.json。Node 模拟浏览器权限、批量请求与撤销、拒绝授权、标签关闭和网址变化。独立包的本机消息程序通过离线版本、两个客户端握手、拆包和来源检查。Chrome for Testing 和 Edge 使用隔离配置在无头模式加载包内扩展，桌面搜索框输入 @音yue 并回车后，两张本地页面分别上报可见性切换。测试页使用指定绿色网站图标，两个浏览器的桌面搜索窗口均检出目标像素，截图见 artifacts/v1.118.0-icons-chrome.png 和 artifacts/v1.118.0-icons-edge.png。见 artifacts/v1.118.0-live-chrome.json、artifacts/v1.118.0-live-edge.json、artifacts/v1.118.0-browser-host.txt、artifacts/v1.118.0-browser-node.txt 和 artifacts/ws-search-browser-combined-windows.png。浏览器真实桌面焦点、授权弹窗和物理多屏未测。windeployqt 提示 Cannot open C:/Users/，未包含 Qt 翻译包。
- ActionPanel-1.118.0-win-x64.zip 共 32,489,547 字节，SHA-256 为 a716960e09831f6c81a5025462db42a9cde00c10227ecb658064685f494702aa。EXE SHA-256 为 5a44e43c81b95388810e0f279c5be6b44a00431093675c6da6163915551da7ed。

### v1.118.0 公开发布核验

- 远端 main 和标签解引用到提交 c34307f，发布页为 https://github.com/jettcck/ActionPanel/releases/tag/v1.118.0。
- ZIP 和 SHA256SUMS.txt 通过公开链接下载并逐字节比对，均与本地一致。包内 EXE 摘要及 CRC 通过。核验记录见 artifacts/v1.118.0-remote-verification.json。

## v1.119.0 进入动作后精简搜索框右键菜单

- 完整 CTest 7/7 通过，耗时 120.94 秒。Windows 和离屏搜索专项各 103 项通过，含初始化与清理。日志见 artifacts/v1.119.0-package.log、artifacts/v1.119.0-search-windows.txt 和 artifacts/v1.119.0-search-offscreen.txt。
- 完整 UI 测试 353 项通过、3 项跳过，见 artifacts/v1.119.0-full-ui.txt。核对普通和实时动作的右键菜单、文本编辑、Esc 返回、动作关键词、切换设置与移除动作。禁用的插件不会因恢复菜单而启用，实时搜索结果的自定义菜单仍独立生效。Windows 截图见 artifacts/ws-search-action-input-windows.png，简化菜单显示 6 项。离屏截图中文字为方框，仅用于结构和交互检查。原版保留菜单项和尺寸未实测。见 artifacts/v1.119.0-focus-windows.txt、artifacts/v1.119.0-focus-offscreen.txt 和 artifacts/v1.119.0-scale-*.txt。
- 独立 ZIP 在清除 Qt 环境后启动，版本、PE 版本、配置创建、README、ALIGNMENT、CRC 与清单核对通过。记录见 artifacts/v1.119.0-package-smoke.json。本机 CTest 的 UI 超时设置为 360 秒。C、E 两个 NTFS 卷的普通文件移动回归通过。离屏缩放因子 1、1.25、1.5 的菜单、编辑和布局测试通过，见 artifacts/v1.119.0-scale-*.txt 和 artifacts/ws-search-file-main-windows.png。词库与目录重新校验，见 artifacts/v1.119.0-lookup.json。Node 模拟浏览器权限、批量请求与撤销、拒绝授权、标签关闭和网址变化。独立包的本机消息程序通过离线版本、两个客户端握手、拆包和来源检查。Chrome for Testing 和 Edge 使用隔离配置在无头模式加载包内扩展，桌面搜索框输入 @音yue 并回车后，两张本地页面分别上报可见性切换。测试页使用指定绿色网站图标，两个浏览器的桌面搜索窗口均检出目标像素，截图见 artifacts/v1.119.0-icons-chrome.png 和 artifacts/v1.119.0-icons-edge.png。见 artifacts/v1.119.0-live-chrome.json、artifacts/v1.119.0-live-edge.json、artifacts/v1.119.0-browser-host.txt、artifacts/v1.119.0-browser-node.txt 和 artifacts/ws-search-browser-combined-windows.png。浏览器真实桌面焦点、授权弹窗和物理多屏未测。windeployqt 提示 Cannot open C:/Users/，未包含 Qt 翻译包。
- ActionPanel-1.119.0-win-x64.zip 共 32,489,587 字节，SHA-256 为 4a7f39e7f5be1b3aa788bad4fc19431aff0e38d018ed7f1eaeca38bff60d0742。EXE SHA-256 为 360063d33122bb202fad4e83564ec7b3b13ab0658e50ae0602c4776e8b58d82a。

### v1.119.0 公开发布核验

- 远端 main 和标签解引用到提交 36c830d，发布页为 https://github.com/jettcck/ActionPanel/releases/tag/v1.119.0。
- ZIP 和 SHA256SUMS.txt 通过公开链接下载并逐字节比对，均与本地一致。包内 EXE 摘要及 CRC 通过。核验记录见 artifacts/v1.119.0-remote-verification.json。

## v1.120.0 普通文本指令优先于同时匹配的正则规则

- 完整 CTest 7/7 通过，耗时 119.59 秒。Windows 和离屏搜索专项各 104 项通过，含初始化与清理。日志见 artifacts/v1.120.0-package.log、artifacts/v1.120.0-search-windows.txt 和 artifacts/v1.120.0-search-offscreen.txt。
- 完整 UI 测试 354 项通过、3 项跳过，见 artifacts/v1.120.0-full-ui.txt。普通缩写与正则同时命中、同类顺序、大小写、禁用、进程、不同触发键、即时和分隔键、擦除长度、正则捕获及重载清空通过核心专项，见 artifacts/v1.120.0-command-priority.txt。搜索回归覆盖结果顺序、按原索引解析、显式选择正则以及配置刷新使旧结果失效。原版精确搜索评分与物理键盘输入未测。见 artifacts/v1.120.0-focus-windows.txt、artifacts/v1.120.0-focus-offscreen.txt 和 artifacts/v1.120.0-scale-*.txt。
- 独立 ZIP 在清除 Qt 环境后启动，版本、PE 版本、配置创建、README、ALIGNMENT、CRC 与清单核对通过。记录见 artifacts/v1.120.0-package-smoke.json。本机 CTest 的 UI 超时设置为 360 秒。C、E 两个 NTFS 卷的普通文件移动回归通过。离屏缩放因子 1、1.25、1.5 的菜单、编辑和布局测试通过，见 artifacts/v1.120.0-scale-*.txt 和 artifacts/ws-search-file-main-windows.png。词库与目录重新校验，见 artifacts/v1.120.0-lookup.json。Node 模拟浏览器权限、批量请求与撤销、拒绝授权、标签关闭和网址变化。独立包的本机消息程序通过离线版本、两个客户端握手、拆包和来源检查。Chrome for Testing 和 Edge 使用隔离配置在无头模式加载包内扩展，桌面搜索框输入 @音yue 并回车后，两张本地页面分别上报可见性切换。测试页使用指定绿色网站图标，两个浏览器的桌面搜索窗口均检出目标像素，截图见 artifacts/v1.120.0-icons-chrome.png 和 artifacts/v1.120.0-icons-edge.png。见 artifacts/v1.120.0-live-chrome.json、artifacts/v1.120.0-live-edge.json、artifacts/v1.120.0-browser-host.txt、artifacts/v1.120.0-browser-node.txt 和 artifacts/ws-search-browser-combined-windows.png。浏览器真实桌面焦点、授权弹窗和物理多屏未测。windeployqt 提示 Cannot open C:/Users/，未包含 Qt 翻译包。
- ActionPanel-1.120.0-win-x64.zip 共 32,490,987 字节，SHA-256 为 5dc77e35fa7430e2a93d1c95d74c7fc9f458de708648ae59f79a3863bdf639e0。EXE SHA-256 为 fa3f84e82f69d17058f4ff094865b984e89b0650437f148f1d54461979b1dd5f。

### v1.120.0 公开发布核验

- 远端 main 和标签解引用到提交 aa2bc0a，发布页为 https://github.com/jettcck/ActionPanel/releases/tag/v1.120.0。
- ZIP 和 SHA256SUMS.txt 通过公开链接下载并逐字节比对，均与本地一致。包内 EXE 摘要及 CRC 通过。核验记录见 artifacts/v1.120.0-remote-verification.json。

## v1.121.0 钉住实时搜索时保留改名后的关键词和结果

- 完整 CTest 7/7 通过，耗时 137.14 秒。Windows 和离屏搜索专项各 105 项通过，含初始化与清理。日志见 artifacts/v1.121.0-package.log、artifacts/v1.121.0-search-windows.txt 和 artifacts/v1.121.0-search-offscreen.txt。
- 完整 UI 测试 355 项通过、3 项跳过，见 artifacts/v1.121.0-full-ui.txt。首次离屏用例要求完整显示长标题，Windows 单测通过。补充记录确认离屏字体在 155 像素处省略标题，现按控件字体核对长标题，另用短标题核对 & 转义，见 artifacts/v1.121.0-first-offscreen.txt 和 artifacts/v1.121.0-first-windows.txt。钉住时核对异步返回前改名、更新说明和快捷键、再次呼出、回调后保持当前行，以及执行定义变化、取消实时支持和未钉住改名时旧响应失效。原版编辑动作的刷新边界未实测。见 artifacts/v1.121.0-focus-windows.txt、artifacts/v1.121.0-focus-offscreen.txt 和 artifacts/v1.121.0-scale-*.txt。
- 独立 ZIP 在清除 Qt 环境后启动，版本、PE 版本、配置创建、README、ALIGNMENT、CRC 与清单核对通过。记录见 artifacts/v1.121.0-package-smoke.json。本机 CTest 的 UI 超时设置为 360 秒。C、E 两个 NTFS 卷的普通文件移动回归通过。离屏缩放因子 1、1.25、1.5 的菜单、编辑和布局测试通过，见 artifacts/v1.121.0-scale-*.txt 和 artifacts/ws-search-file-main-windows.png。词库与目录重新校验，见 artifacts/v1.121.0-lookup.json。Node 模拟浏览器权限、批量请求与撤销、拒绝授权、标签关闭和网址变化。独立包的本机消息程序通过离线版本、两个客户端握手、拆包和来源检查。Chrome for Testing 和 Edge 使用隔离配置在无头模式加载包内扩展，桌面搜索框输入 @音yue 并回车后，两张本地页面分别上报可见性切换。测试页使用指定绿色网站图标，两个浏览器的桌面搜索窗口均检出目标像素，截图见 artifacts/v1.121.0-icons-chrome.png 和 artifacts/v1.121.0-icons-edge.png。见 artifacts/v1.121.0-live-chrome.json、artifacts/v1.121.0-live-edge.json、artifacts/v1.121.0-browser-host.txt、artifacts/v1.121.0-browser-node.txt 和 artifacts/ws-search-browser-combined-windows.png。浏览器真实桌面焦点、授权弹窗和物理多屏未测。windeployqt 提示 Cannot open C:/Users/，未包含 Qt 翻译包。
- ActionPanel-1.121.0-win-x64.zip 共 32,491,400 字节，SHA-256 为 dccfc11f1942961fa2ef7fd43f77953944f7e64e6b394509f1f38a4b1367ad69。EXE SHA-256 为 ea59be857cd632712ddc17faebc34e9b95e4560c15b9058095228818b91af29d。

### v1.121.0 公开发布核验

- 远端 main 和标签解引用到提交 5caae90，发布页为 https://github.com/jettcck/ActionPanel/releases/tag/v1.121.0。
- ZIP 和 SHA256SUMS.txt 通过公开链接下载并逐字节比对，均与本地一致。包内 EXE 摘要及 CRC 通过。核验记录见 artifacts/v1.121.0-remote-verification.json。

## v1.122.0 实时搜索的文件结果支持资源管理器、复制、移动和工具菜单

- 完整 CTest 7/7 通过，耗时 119.52 秒。Windows 和离屏搜索专项各 106 项通过，含初始化与清理。日志见 artifacts/v1.122.0-package.log、artifacts/v1.122.0-search-windows.txt 和 artifacts/v1.122.0-search-offscreen.txt。
- 完整 UI 测试 356 项通过、3 项跳过，见 artifacts/v1.122.0-full-ui.txt。临时文件覆盖原生路径和中文、文件夹摘要禁用、菜单顺序、自定义回调、复制完整路径、移动后更新路径、旧菜单失效、丢失后降级。新增的路径菜单测试用信号核对打开和定位。旧版数据模块定位文件测试仍会启动资源管理器，下一轮隔离。第三方 Shell 项与云端工具未测。见 artifacts/v1.122.0-focus-windows.txt、artifacts/v1.122.0-focus-offscreen.txt 和 artifacts/v1.122.0-scale-*.txt。
- 独立 ZIP 在清除 Qt 环境后启动，版本、PE 版本、配置创建、README、ALIGNMENT、CRC 与清单核对通过。记录见 artifacts/v1.122.0-package-smoke.json。本机 CTest 的 UI 超时设置为 360 秒。C、E 两个 NTFS 卷的普通文件移动回归通过。离屏缩放因子 1、1.25、1.5 的菜单、编辑和布局测试通过，见 artifacts/v1.122.0-scale-*.txt 和 artifacts/ws-search-file-main-windows.png。词库与目录重新校验，见 artifacts/v1.122.0-lookup.json。Node 模拟浏览器权限、批量请求与撤销、拒绝授权、标签关闭和网址变化。独立包的本机消息程序通过离线版本、两个客户端握手、拆包和来源检查。为避免切换用户桌面，本轮未执行会呼出真实搜索窗口的 Chrome 和 Edge 联测。见 artifacts/v1.122.0-browser-host.txt 和 artifacts/v1.122.0-browser-node.txt。windeployqt 提示 Cannot open C:/Users/，未包含 Qt 翻译包。
- ActionPanel-1.122.0-win-x64.zip 共 32,493,028 字节，SHA-256 为 54ca67342543086b50830592d3ba9e1301eb9d260cb3b3091061e92ff37d3d1d。EXE SHA-256 为 154af84963045cbc4391d179312cf55f3ea7ecadcb8e8b1e0a993ce88d5a47f0。

### v1.122.0 公开发布核验

- 远端 main 和标签解引用到提交 ea0a26a，发布页为 https://github.com/jettcck/ActionPanel/releases/tag/v1.122.0。
- ZIP 和 SHA256SUMS.txt 通过公开链接下载并逐字节比对，均与本地一致。包内 EXE 摘要及 CRC 通过。核验记录见 artifacts/v1.122.0-remote-verification.json。

## v1.123.0 后台测试不再打开资源管理器，支持独立打包目录

- 完整 CTest 7/7 通过，耗时 118.95 秒。离屏搜索专项 106 项通过，含初始化与清理。日志见 artifacts/v1.123.0-package.log 和 artifacts/v1.123.0-search-offscreen.txt。
- 完整 UI 测试 356 项通过、3 项跳过，见 artifacts/v1.123.0-full-ui.txt。数据模块测试捕获 Explorer 参数并验证启动成功、失败以及运行时目标消失，不启动真实资源管理器。见 artifacts/v1.123.0-explorer-quiet.txt。未执行真实 Windows 搜索窗口、输入法切换和浏览器前台联测。
- 独立 ZIP 在清除 Qt 环境后启动，版本、PE 版本、配置创建、README、ALIGNMENT、CRC 与清单核对通过。记录见 artifacts/v1.123.0-package-smoke.json。本机 CTest 的 UI 超时设置为 360 秒。C、E 两个 NTFS 卷的普通文件移动回归通过。离屏缩放因子 1、1.25、1.5 的菜单、编辑和布局测试通过，见 artifacts/v1.123.0-scale-*.txt。词库与目录重新校验，见 artifacts/v1.123.0-lookup.json。Node 模拟浏览器权限、批量请求与撤销、拒绝授权、标签关闭和网址变化。独立包的本机消息程序通过离线版本、两个客户端握手、拆包和来源检查。为避免切换用户桌面，本轮未执行会呼出真实搜索窗口的 Chrome 和 Edge 联测。见 artifacts/v1.123.0-browser-host.txt 和 artifacts/v1.123.0-browser-node.txt。windeployqt 提示 Cannot open C:/Users/，未包含 Qt 翻译包。
- ActionPanel-1.123.0-win-x64.zip 共 32,493,064 字节，SHA-256 为 59cff1c31a5d0b87ef6ebc2d3116f74e6103c39ff033f69f976587256bceba04。EXE SHA-256 为 26fc4b35edb2075155dc8c4a687e0f49a40ceaea66634d2084713351627e5c69。

### v1.123.0 公开发布核验

- 远端 main 和标签解引用到提交 9f454a9，发布页为 https://github.com/jettcck/ActionPanel/releases/tag/v1.123.0。
- ZIP 和 SHA256SUMS.txt 通过公开链接下载并逐字节比对，均与本地一致。包内 EXE 摘要及 CRC 通过。核验记录见 artifacts/v1.123.0-remote-verification.json。

## v1.124.0 实时搜索结果分行显示标题和说明

- 完整 CTest 7/7 通过，耗时 120.07 秒。离屏搜索专项 107 项通过，含初始化与清理。日志见 artifacts/v1.124.0-package.log 和 artifacts/v1.124.0-search-offscreen.txt。
- 完整 UI 测试 357 项通过、3 项跳过，见 artifacts/v1.124.0-full-ui.txt。新增 superSearchRealtimeRows，分别以 100%、125%、150% 的缩放比例离屏验证。数据模块测试捕获 Explorer 参数并验证启动成功、失败以及运行时目标消失，不启动真实资源管理器。见 artifacts/v1.124.0-explorer-quiet.txt。未执行真实 Windows 搜索窗口、输入法切换和浏览器前台联测。
- 独立 ZIP 在清除 Qt 环境后启动，版本、PE 版本、配置创建、README、ALIGNMENT、CRC 与清单核对通过。记录见 artifacts/v1.124.0-package-smoke.json。本机 CTest 的 UI 超时设置为 360 秒。C、E 两个 NTFS 卷的普通文件移动回归通过。离屏缩放因子 1、1.25、1.5 的菜单、编辑和布局测试通过，见 artifacts/v1.124.0-scale-*.txt。词库与目录重新校验，见 artifacts/v1.124.0-lookup.json。Node 模拟浏览器权限、批量请求与撤销、拒绝授权、标签关闭和网址变化。独立包的本机消息程序通过离线版本、两个客户端握手、拆包和来源检查。为避免切换用户桌面，本轮未执行会呼出真实搜索窗口的 Chrome 和 Edge 联测。见 artifacts/v1.124.0-browser-host.txt 和 artifacts/v1.124.0-browser-node.txt。windeployqt 提示 Cannot open C:/Users/，未包含 Qt 翻译包。
- ActionPanel-1.124.0-win-x64.zip 共 32,494,625 字节，SHA-256 为 b077103f76cfd4d69a4ca74c486f7002ea6657f9b36c68f9f1a89e3f6858a1eb。EXE SHA-256 为 02558aa4f0e7e61f209fc4e2fe10353ea8645be8eeb622daf10bc1535f9148b5。

### v1.124.0 公开发布核验

- 远端 main 和标签解引用到提交 d79039d，发布页为 https://github.com/jettcck/ActionPanel/releases/tag/v1.124.0。
- ZIP 和 SHA256SUMS.txt 通过公开链接下载并逐字节比对，均与本地一致。包内 EXE 摘要及 CRC 通过。核验记录见 artifacts/v1.124.0-remote-verification.json。

## v1.125.0 实时搜索支持彩色矢量图标、文字和动作图标

- 完整 CTest 7/7 通过，耗时 121.39 秒。离屏搜索专项 108 项通过，含初始化与清理。日志见 artifacts/v1.125.0-package.log 和 artifacts/v1.125.0-search-offscreen.txt。
- 完整 UI 测试 358 项通过、3 项跳过，见 artifacts/v1.125.0-full-ui.txt。新增 superSearchRealtimeIcons，分别以 100%、125%、150% 的缩放比例离屏验证。数据模块测试捕获 Explorer 参数并验证启动成功、失败以及运行时目标消失，不启动真实资源管理器。见 artifacts/v1.125.0-explorer-quiet.txt。未执行真实 Windows 搜索窗口、输入法切换和浏览器前台联测。
- 独立 ZIP 在清除 Qt 环境后启动，版本、PE 版本、配置创建、README、ALIGNMENT、CRC 与清单核对通过。记录见 artifacts/v1.125.0-package-smoke.json。本机 CTest 的 UI 超时设置为 360 秒。C、E 两个 NTFS 卷的普通文件移动回归通过。离屏缩放因子 1、1.25、1.5 的菜单、编辑和布局测试通过，见 artifacts/v1.125.0-scale-*.txt。词库与目录重新校验，见 artifacts/v1.125.0-lookup.json。Node 模拟浏览器权限、批量请求与撤销、拒绝授权、标签关闭和网址变化。独立包的本机消息程序通过离线版本、两个客户端握手、拆包和来源检查。为避免切换用户桌面，本轮未执行会呼出真实搜索窗口的 Chrome 和 Edge 联测。见 artifacts/v1.125.0-browser-host.txt 和 artifacts/v1.125.0-browser-node.txt。windeployqt 提示 Cannot open C:/Users/，未包含 Qt 翻译包。
- ActionPanel-1.125.0-win-x64.zip 共 32,498,903 字节，SHA-256 为 ffdc2b9ee62745df0bccc3ee0f417331ed3c3b1437ef7392fccf1113981e73e3。EXE SHA-256 为 6af1ff25a2ed5c6a26e6304eab0baa70643f06819a327af655631dea0aca9e2f。

### v1.125.0 公开发布核验

- 远端 main 和标签解引用到提交 264814f，发布页为 https://github.com/jettcck/ActionPanel/releases/tag/v1.125.0。
- ZIP 和 SHA256SUMS.txt 通过公开链接下载并逐字节比对，均与本地一致。包内 EXE 摘要及 CRC 通过。核验记录见 artifacts/v1.125.0-remote-verification.json。

## v1.126.0 工作流可直接打开、切换和关闭实时搜索

- 完整 CTest 7/7 通过，耗时 123.16 秒。离屏搜索专项 109 项通过，含初始化与清理。日志见 artifacts/v1.126.0-package.log 和 artifacts/v1.126.0-search-offscreen.txt。
- 完整 UI 测试 359 项通过、3 项跳过，见 artifacts/v1.126.0-full-ui.txt。新增 superSearchWorkflowControl，分别以 100%、125%、150% 的缩放比例离屏验证。数据模块测试捕获 Explorer 参数并验证启动成功、失败以及运行时目标消失，不启动真实资源管理器。见 artifacts/v1.126.0-explorer-quiet.txt。未执行真实 Windows 搜索窗口、输入法切换和浏览器前台联测。
- 独立 ZIP 在清除 Qt 环境后启动，版本、PE 版本、配置创建、README、ALIGNMENT、CRC 与清单核对通过。记录见 artifacts/v1.126.0-package-smoke.json。本机 CTest 的 UI 超时设置为 360 秒。C、E 两个 NTFS 卷的普通文件移动回归通过。离屏缩放因子 1、1.25、1.5 的菜单、编辑和布局测试通过，见 artifacts/v1.126.0-scale-*.txt。词库与目录重新校验，见 artifacts/v1.126.0-lookup.json。Node 模拟浏览器权限、批量请求与撤销、拒绝授权、标签关闭和网址变化。独立包的本机消息程序通过离线版本、两个客户端握手、拆包和来源检查。为避免切换用户桌面，本轮未执行会呼出真实搜索窗口的 Chrome 和 Edge 联测。见 artifacts/v1.126.0-browser-host.txt 和 artifacts/v1.126.0-browser-node.txt。windeployqt 提示 Cannot open C:/Users/，未包含 Qt 翻译包。
- ActionPanel-1.126.0-win-x64.zip 共 32,501,457 字节，SHA-256 为 8ef2baf521f6ca50a906ca7efbd03f51b3dea5e3cc912280917e4d41031434d2。EXE SHA-256 为 68a550ae76bb5e106ff4ac17e733a5433258b72f722019967438f1ae0fde3c4e。

### v1.126.0 公开发布核验

- 远端 main 和标签解引用到提交 2d87fa4，发布页为 https://github.com/jettcck/ActionPanel/releases/tag/v1.126.0。
- ZIP 和 SHA256SUMS.txt 通过公开链接下载并逐字节比对，均与本地一致。包内 EXE 摘要及 CRC 通过。核验记录见 artifacts/v1.126.0-remote-verification.json。

## v1.127.0 搜索结果和菜单支持 Windows 文件图标与本地图片预览

- 完整 CTest 7/7 通过，耗时 120.99 秒。离屏搜索专项 110 项通过，含初始化与清理。日志见 artifacts/v1.127.0-package.log 和 artifacts/v1.127.0-search-offscreen.txt。
- 完整 UI 测试 360 项通过、3 项跳过，见 artifacts/v1.127.0-full-ui.txt。新增 superSearchRealtimeLocalIcons，分别以 100%、125%、150% 的缩放比例离屏验证。数据模块测试捕获 Explorer 参数并验证启动成功、失败以及运行时目标消失，不启动真实资源管理器。见 artifacts/v1.127.0-explorer-quiet.txt。未执行真实 Windows 搜索窗口、输入法切换和浏览器前台联测。
- 独立 ZIP 在清除 Qt 环境后启动，版本、PE 版本、配置创建、README、ALIGNMENT、CRC 与清单核对通过。记录见 artifacts/v1.127.0-package-smoke.json。本机 CTest 的 UI 超时设置为 360 秒。C、E 两个 NTFS 卷的普通文件移动回归通过。离屏缩放因子 1、1.25、1.5 的菜单、编辑和布局测试通过，见 artifacts/v1.127.0-scale-*.txt。词库与目录重新校验，见 artifacts/v1.127.0-lookup.json。Node 模拟浏览器权限、批量请求与撤销、拒绝授权、标签关闭和网址变化。独立包的本机消息程序通过离线版本、两个客户端握手、拆包和来源检查。为避免切换用户桌面，本轮未执行会呼出真实搜索窗口的 Chrome 和 Edge 联测。见 artifacts/v1.127.0-browser-host.txt 和 artifacts/v1.127.0-browser-node.txt。windeployqt 提示 Cannot open C:/Users/，未包含 Qt 翻译包。
- ActionPanel-1.127.0-win-x64.zip 共 32,504,661 字节，SHA-256 为 ffd479922eab03c88c3aed2302405890174f92595ff2cd820d3d0632dca0f6b8。EXE SHA-256 为 a9e227632a48a4b5b22f88040441cf397ddaa59767e5ef4a3220400d336b6d67。

### v1.127.0 公开发布核验

- 远端 main 和标签解引用到提交 5ed0c2e，发布页为 https://github.com/jettcck/ActionPanel/releases/tag/v1.127.0。
- ZIP 和 SHA256SUMS.txt 通过公开链接下载并逐字节比对，均与本地一致。包内 EXE 摘要及 CRC 通过。核验记录见 artifacts/v1.127.0-remote-verification.json。

## v1.128.0 搜索提示按全局来源、功能和触发词分栏显示

- 完整 CTest 7/7 通过，耗时 132.44 秒。离屏搜索专项 111 项通过，含初始化与清理。日志见 artifacts/v1.128.0-package.log 和 artifacts/v1.128.0-search-offscreen.txt。
- 完整 UI 测试 361 项通过、3 项跳过，见 artifacts/v1.128.0-full-ui.txt。新增 superSearchHintOverlay，分别以 100%、125%、150% 的缩放比例离屏验证。数据模块测试捕获 Explorer 参数并验证启动成功、失败以及运行时目标消失，不启动真实资源管理器。见 artifacts/v1.128.0-explorer-quiet.txt。未执行真实 Windows 搜索窗口、输入法切换和浏览器前台联测。
- 独立 ZIP 在清除 Qt 环境后启动，版本、PE 版本、配置创建、README、ALIGNMENT、CRC 与清单核对通过。记录见 artifacts/v1.128.0-package-smoke.json。本机 CTest 的 UI 超时设置为 360 秒。C、E 两个 NTFS 卷的普通文件移动回归通过。离屏缩放因子 1、1.25、1.5 的菜单、编辑和布局测试通过，见 artifacts/v1.128.0-scale-*.txt。词库与目录重新校验，见 artifacts/v1.128.0-lookup.json。Node 模拟浏览器权限、批量请求与撤销、拒绝授权、标签关闭和网址变化。独立包的本机消息程序通过离线版本、两个客户端握手、拆包和来源检查。为避免切换用户桌面，本轮未执行会呼出真实搜索窗口的 Chrome 和 Edge 联测。见 artifacts/v1.128.0-browser-host.txt 和 artifacts/v1.128.0-browser-node.txt。windeployqt 提示 Cannot open C:/Users/，未包含 Qt 翻译包。
- ActionPanel-1.128.0-win-x64.zip 共 32,511,387 字节，SHA-256 为 02fe428d89ebb9b7346a46b95cfd9585d1ccd27a75a7992edd359cba5a00c0b2。EXE SHA-256 为 d59ef9a5d4d9637e3280c8c5b82c7d0f9b139ce435d50b5d7168124d7fa816d0。

### v1.128.0 公开发布核验

- 远端 main 和标签解引用到提交 f8376ea，发布页为 https://github.com/jettcck/ActionPanel/releases/tag/v1.128.0。
- ZIP 和 SHA256SUMS.txt 通过公开链接下载并逐字节比对，均与本地一致。包内 EXE 摘要及 CRC 通过。核验记录见 artifacts/v1.128.0-remote-verification.json。

## v1.129.0 搜索框右键菜单按编辑、搜索和设置分组

- 完整 CTest 7/7 通过，耗时 141.02 秒。离屏搜索专项 112 项通过，含初始化与清理。日志见 artifacts/v1.129.0-package.log 和 artifacts/v1.129.0-search-offscreen.txt。
- 完整 UI 测试 362 项通过、3 项跳过，见 artifacts/v1.129.0-full-ui.txt。新增 superSearchWindowMenuLayout，分别以 100%、125%、150% 的缩放比例离屏验证。数据模块测试捕获 Explorer 参数并验证启动成功、失败以及运行时目标消失，不启动真实资源管理器。见 artifacts/v1.129.0-explorer-quiet.txt。未执行真实 Windows 搜索窗口、输入法切换和浏览器前台联测。
- 独立 ZIP 在清除 Qt 环境后启动，版本、PE 版本、配置创建、README、ALIGNMENT、CRC 与清单核对通过。记录见 artifacts/v1.129.0-package-smoke.json。本机 CTest 的 UI 超时设置为 360 秒。C、E 两个 NTFS 卷的普通文件移动回归通过。离屏缩放因子 1、1.25、1.5 的菜单、编辑和布局测试通过，见 artifacts/v1.129.0-scale-*.txt。词库与目录重新校验，见 artifacts/v1.129.0-lookup.json。Node 模拟浏览器权限、批量请求与撤销、拒绝授权、标签关闭和网址变化。独立包的本机消息程序通过离线版本、两个客户端握手、拆包和来源检查。为避免切换用户桌面，本轮未执行会呼出真实搜索窗口的 Chrome 和 Edge 联测。见 artifacts/v1.129.0-browser-host.txt 和 artifacts/v1.129.0-browser-node.txt。windeployqt 提示 Cannot open C:/Users/，未包含 Qt 翻译包。
- ActionPanel-1.129.0-win-x64.zip 共 32,512,251 字节，SHA-256 为 9cb108235510e9a16f555644dad7c228d5a098fba583ad0e3d1f7427dda1a522。EXE SHA-256 为 c0acc8681b4fac3dcfc61894c68af86a81bd81aa2dd2b0f79161d12ec595713e。

### v1.129.0 公开发布核验

- 远端 main 和标签解引用到提交 536bbe5，发布页为 https://github.com/jettcck/ActionPanel/releases/tag/v1.129.0。
- ZIP 和 SHA256SUMS.txt 通过公开链接下载并逐字节比对，均与本地一致。包内 EXE 摘要及 CRC 通过。核验记录见 artifacts/v1.129.0-remote-verification.json。

## v1.130.0 组合动作可打开面板、轮盘和管理窗口并切换场景

- 完整 CTest 7/7 通过，耗时 122.08 秒。离屏搜索专项 113 项通过，含初始化与清理。日志见 artifacts/v1.130.0-package.log 和 artifacts/v1.130.0-search-offscreen.txt。
- 完整 UI 测试 363 项通过、3 项跳过，见 artifacts/v1.130.0-full-ui.txt。新增 superSearchWorkflowWindows，分别以 100%、125%、150% 的缩放比例离屏验证。数据模块测试捕获 Explorer 参数并验证启动成功、失败以及运行时目标消失，不启动真实资源管理器。见 artifacts/v1.130.0-explorer-quiet.txt。未执行真实 Windows 搜索窗口、输入法切换和浏览器前台联测。
- 独立 ZIP 在清除 Qt 环境后启动，版本、PE 版本、配置创建、README、ALIGNMENT、CRC 与清单核对通过。记录见 artifacts/v1.130.0-package-smoke.json。本机 CTest 的 UI 超时设置为 360 秒。C、E 两个 NTFS 卷的普通文件移动回归通过。离屏缩放因子 1、1.25、1.5 的菜单、编辑和布局测试通过，见 artifacts/v1.130.0-scale-*.txt。词库与目录重新校验，见 artifacts/v1.130.0-lookup.json。Node 模拟浏览器权限、批量请求与撤销、拒绝授权、标签关闭和网址变化。独立包的本机消息程序通过离线版本、两个客户端握手、拆包和来源检查。为避免切换用户桌面，本轮未执行会呼出真实搜索窗口的 Chrome 和 Edge 联测。见 artifacts/v1.130.0-browser-host.txt 和 artifacts/v1.130.0-browser-node.txt。windeployqt 提示 Cannot open C:/Users/，未包含 Qt 翻译包。
- ActionPanel-1.130.0-win-x64.zip 共 32,518,318 字节，SHA-256 为 3c4fd28906f629415b410d847f45bd2a06972f60da4c04db4026c9f8993cd125。EXE SHA-256 为 f7228f3d1d533981288a8d66a297936fc5af63dc579a9af33f83cd5039ddff4b。

### v1.130.0 公开发布核验

- 远端 main 和标签解引用到提交 86efd47，发布页为 https://github.com/jettcck/ActionPanel/releases/tag/v1.130.0。
- ZIP 和 SHA256SUMS.txt 通过公开链接下载并逐字节比对，均与本地一致。包内 EXE 摘要及 CRC 通过。核验记录见 artifacts/v1.130.0-remote-verification.json。

## v1.131.0 应用操作编辑器支持折叠分组和失败结果输出

- 完整 CTest 7/7 通过，耗时 122.35 秒。离屏搜索专项 114 项通过，含初始化与清理。日志见 artifacts/v1.131.0-package.log 和 artifacts/v1.131.0-search-offscreen.txt。
- 完整 UI 测试 364 项通过、3 项跳过，见 artifacts/v1.131.0-full-ui.txt。新增 superSearchWorkflowOutputs，分别以 100%、125%、150% 的缩放比例离屏验证。数据模块测试捕获 Explorer 参数并验证启动成功、失败以及运行时目标消失，不启动真实资源管理器。见 artifacts/v1.131.0-explorer-quiet.txt。未执行真实 Windows 搜索窗口、输入法切换和浏览器前台联测。
- 独立 ZIP 在清除 Qt 环境后启动，版本、PE 版本、配置创建、README、ALIGNMENT、CRC 与清单核对通过。记录见 artifacts/v1.131.0-package-smoke.json。本机 CTest 的 UI 超时设置为 360 秒。C、E 两个 NTFS 卷的普通文件移动回归通过。离屏缩放因子 1、1.25、1.5 的菜单、编辑和布局测试通过，见 artifacts/v1.131.0-scale-*.txt。词库与目录重新校验，见 artifacts/v1.131.0-lookup.json。Node 模拟浏览器权限、批量请求与撤销、拒绝授权、标签关闭和网址变化。独立包的本机消息程序通过离线版本、两个客户端握手、拆包和来源检查。为避免切换用户桌面，本轮未执行会呼出真实搜索窗口的 Chrome 和 Edge 联测。见 artifacts/v1.131.0-browser-host.txt 和 artifacts/v1.131.0-browser-node.txt。windeployqt 提示 Cannot open C:/Users/，未包含 Qt 翻译包。
- ActionPanel-1.131.0-win-x64.zip 共 32,526,772 字节，SHA-256 为 f959085e57397e5a3d7ad1708b7ee533d28fc0cc6fb9e4cc84e5814715c73a46。EXE SHA-256 为 9701370a2a7c5da6e457c301e3834abf020125ac7fc1568bfa5696e3d28e9b04。

### v1.131.0 公开发布核验

- 远端 main 和标签解引用到提交 cb538fa，发布页为 https://github.com/jettcck/ActionPanel/releases/tag/v1.131.0。
- ZIP 和 SHA256SUMS.txt 通过公开链接下载并逐字节比对，均与本地一致。包内 EXE 摘要及 CRC 通过。核验记录见 artifacts/v1.131.0-remote-verification.json。

## v1.132.0 组合动作可编辑指定动作和按 ID 读取标题与图标

- 完整 CTest 7/7 通过，耗时 123.24 秒。离屏搜索专项 115 项通过，含初始化与清理。日志见 artifacts/v1.132.0-package.log 和 artifacts/v1.132.0-search-offscreen.txt。
- 完整 UI 测试 365 项通过、3 项跳过，见 artifacts/v1.132.0-full-ui.txt。新增 superSearchWorkflowActions，分别以 100%、125%、150% 的缩放比例离屏验证。数据模块测试捕获 Explorer 参数并验证启动成功、失败以及运行时目标消失，不启动真实资源管理器。见 artifacts/v1.132.0-explorer-quiet.txt。未执行真实 Windows 搜索窗口、输入法切换和浏览器前台联测。
- 独立 ZIP 在清除 Qt 环境后启动，版本、PE 版本、配置创建、README、ALIGNMENT、CRC 与清单核对通过。记录见 artifacts/v1.132.0-package-smoke.json。本机 CTest 的 UI 超时设置为 360 秒。C、E 两个 NTFS 卷的普通文件移动回归通过。离屏缩放因子 1、1.25、1.5 的菜单、编辑和布局测试通过，见 artifacts/v1.132.0-scale-*.txt。词库与目录重新校验，见 artifacts/v1.132.0-lookup.json。Node 模拟浏览器权限、批量请求与撤销、拒绝授权、标签关闭和网址变化。独立包的本机消息程序通过离线版本、两个客户端握手、拆包和来源检查。为避免切换用户桌面，本轮未执行会呼出真实搜索窗口的 Chrome 和 Edge 联测。见 artifacts/v1.132.0-browser-host.txt 和 artifacts/v1.132.0-browser-node.txt。windeployqt 提示 Cannot open C:/Users/，未包含 Qt 翻译包。
- ActionPanel-1.132.0-win-x64.zip 共 32,529,948 字节，SHA-256 为 4f50c39686f5d05fe739b9139a22b90f89536a7adfa87ac77968382484cd36de。EXE SHA-256 为 a4df436b0eaba45cdc726b4937cc758d3d59a8ebb76621fe01f829b6dca6e793。

### v1.132.0 公开发布核验

- 远端 main 和标签解引用到提交 d10fbab，发布页为 https://github.com/jettcck/ActionPanel/releases/tag/v1.132.0。
- ZIP 和 SHA256SUMS.txt 通过公开链接下载并逐字节比对，均与本地一致。包内 EXE 摘要及 CRC 通过。核验记录见 artifacts/v1.132.0-remote-verification.json。

## v1.133.0 应用操作类型可按中文名称或英文代码检索

- 完整 CTest 7/7 通过，耗时 123.76 秒。离屏搜索专项 116 项通过，含初始化与清理。日志见 artifacts/v1.133.0-package.log 和 artifacts/v1.133.0-search-offscreen.txt。
- 完整 UI 测试 366 项通过、3 项跳过，见 artifacts/v1.133.0-full-ui.txt。新增 superSearchOperationPicker，分别以 100%、125%、150% 的缩放比例离屏验证。数据模块测试捕获 Explorer 参数并验证启动成功、失败以及运行时目标消失，不启动真实资源管理器。见 artifacts/v1.133.0-explorer-quiet.txt。未执行真实 Windows 搜索窗口、输入法切换和浏览器前台联测。
- 独立 ZIP 在清除 Qt 环境后启动，版本、PE 版本、配置创建、README、ALIGNMENT、CRC 与清单核对通过。记录见 artifacts/v1.133.0-package-smoke.json。本机 CTest 的 UI 超时设置为 360 秒。C、E 两个 NTFS 卷的普通文件移动回归通过。离屏缩放因子 1、1.25、1.5 的菜单、编辑和布局测试通过，见 artifacts/v1.133.0-scale-*.txt。词库与目录重新校验，见 artifacts/v1.133.0-lookup.json。Node 模拟浏览器权限、批量请求与撤销、拒绝授权、标签关闭和网址变化。独立包的本机消息程序通过离线版本、两个客户端握手、拆包和来源检查。为避免切换用户桌面，本轮未执行会呼出真实搜索窗口的 Chrome 和 Edge 联测。见 artifacts/v1.133.0-browser-host.txt 和 artifacts/v1.133.0-browser-node.txt。windeployqt 提示 Cannot open C:/Users/，未包含 Qt 翻译包。
- ActionPanel-1.133.0-win-x64.zip 共 32,534,864 字节，SHA-256 为 06592ca685a0e7aa9945975a8e10d5a42df23d16a68f7f7690c73331e4673a53。EXE SHA-256 为 d3d228becbb74890bf3d9b01bd91eedab65264f51ce7fe732e2fef627fe451a1。

### v1.133.0 公开发布核验

- 远端 main 和标签解引用到提交 ea463f3，发布页为 https://github.com/jettcck/ActionPanel/releases/tag/v1.133.0。
- ZIP 和 SHA256SUMS.txt 通过公开链接下载并逐字节比对，均与本地一致。包内 EXE 摘要及 CRC 通过。核验记录见 artifacts/v1.133.0-remote-verification.json。

## v1.134.0 组合动作可切换所有悬浮按钮的显示状态

- 完整 CTest 7/7 通过，耗时 123.20 秒。离屏搜索专项 117 项通过，含初始化与清理。日志见 artifacts/v1.134.0-package.log 和 artifacts/v1.134.0-search-offscreen.txt。
- 完整 UI 测试 367 项通过、3 项跳过，见 artifacts/v1.134.0-full-ui.txt。新增 superSearchFloatVisibility，分别以 100%、125%、150% 的缩放比例离屏验证。数据模块测试捕获 Explorer 参数并验证启动成功、失败以及运行时目标消失，不启动真实资源管理器。见 artifacts/v1.134.0-explorer-quiet.txt。未执行真实 Windows 搜索窗口、输入法切换和浏览器前台联测。
- 独立 ZIP 在清除 Qt 环境后启动，版本、PE 版本、配置创建、README、ALIGNMENT、CRC 与清单核对通过。记录见 artifacts/v1.134.0-package-smoke.json。本机 CTest 的 UI 超时设置为 360 秒。C、E 两个 NTFS 卷的普通文件移动回归通过。离屏缩放因子 1、1.25、1.5 的菜单、编辑和布局测试通过，见 artifacts/v1.134.0-scale-*.txt。词库与目录重新校验，见 artifacts/v1.134.0-lookup.json。Node 模拟浏览器权限、批量请求与撤销、拒绝授权、标签关闭和网址变化。独立包的本机消息程序通过离线版本、两个客户端握手、拆包和来源检查。为避免切换用户桌面，本轮未执行会呼出真实搜索窗口的 Chrome 和 Edge 联测。见 artifacts/v1.134.0-browser-host.txt 和 artifacts/v1.134.0-browser-node.txt。windeployqt 提示 Cannot open C:/Users/，未包含 Qt 翻译包。
- ActionPanel-1.134.0-win-x64.zip 共 32,536,873 字节，SHA-256 为 b16c9b688b392e8a1a852df8452942502913899bd73665bb9fc2092f5fc32c41。EXE SHA-256 为 07d1ebbc450e3bc7e18bcca68a424d3ee2306e19fca623ee2bb5f7b7aaa360e2。

### v1.134.0 公开发布核验

- 远端 main 和标签解引用到提交 853720d，发布页为 https://github.com/jettcck/ActionPanel/releases/tag/v1.134.0。
- ZIP 和 SHA256SUMS.txt 通过公开链接下载并逐字节比对，均与本地一致。包内 EXE 摘要及 CRC 通过。核验记录见 artifacts/v1.134.0-remote-verification.json。

## v1.135.0 组合动作可在指定坐标创建悬浮动作

- 完整 CTest 7/7 通过，耗时 126.84 秒。离屏搜索专项 118 项通过，含初始化与清理。日志见 artifacts/v1.135.0-package.log 和 artifacts/v1.135.0-search-offscreen.txt。
- 完整 UI 测试 368 项通过、3 项跳过，见 artifacts/v1.135.0-full-ui.txt。新增 superSearchFloatAction，分别以 100%、125%、150% 的缩放比例离屏验证。数据模块测试捕获 Explorer 参数并验证启动成功、失败以及运行时目标消失，不启动真实资源管理器。见 artifacts/v1.135.0-explorer-quiet.txt。未执行真实 Windows 搜索窗口、输入法切换和浏览器前台联测。
- 独立 ZIP 在清除 Qt 环境后启动，版本、PE 版本、配置创建、README、ALIGNMENT、CRC 与清单核对通过。记录见 artifacts/v1.135.0-package-smoke.json。本机 CTest 的 UI 超时设置为 360 秒。C、E 两个 NTFS 卷的普通文件移动回归通过。离屏缩放因子 1、1.25、1.5 的菜单、编辑和布局测试通过，见 artifacts/v1.135.0-scale-*.txt。词库与目录重新校验，见 artifacts/v1.135.0-lookup.json。Node 模拟浏览器权限、批量请求与撤销、拒绝授权、标签关闭和网址变化。独立包的本机消息程序通过离线版本、两个客户端握手、拆包和来源检查。为避免切换用户桌面，本轮未执行会呼出真实搜索窗口的 Chrome 和 Edge 联测。见 artifacts/v1.135.0-browser-host.txt 和 artifacts/v1.135.0-browser-node.txt。windeployqt 提示 Cannot open C:/Users/，未包含 Qt 翻译包。
- ActionPanel-1.135.0-win-x64.zip 共 32,538,569 字节，SHA-256 为 4f0c0b393e0dc4ba3222d83a707137079d433a0dc8402da4a707bf066610e35b。EXE SHA-256 为 62a198e7dfe4d5d3d90878b963226cdfbc12b4b87107425587cbb1501e120457。

### v1.135.0 公开发布核验

- 远端 main 和标签解引用到提交 1ea8c5e，发布页为 https://github.com/jettcck/ActionPanel/releases/tag/v1.135.0。
- ZIP 和 SHA256SUMS.txt 通过公开链接下载并逐字节比对，均与本地一致。包内 EXE 摘要及 CRC 通过。核验记录见 artifacts/v1.135.0-remote-verification.json。

## v1.136.0 托盘与组合动作可关闭所有悬浮按钮

- 完整 CTest 7/7 通过，耗时 132.17 秒。离屏搜索专项 119 项通过，含初始化与清理。日志见 artifacts/v1.136.0-package.log 和 artifacts/v1.136.0-search-offscreen.txt。
- 完整 UI 测试 369 项通过、3 项跳过，见 artifacts/v1.136.0-full-ui.txt。新增 superSearchCloseFloatButtons，分别以 100%、125%、150% 的缩放比例离屏验证。数据模块测试捕获 Explorer 参数并验证启动成功、失败以及运行时目标消失，不启动真实资源管理器。见 artifacts/v1.136.0-explorer-quiet.txt。未执行真实 Windows 搜索窗口、输入法切换和浏览器前台联测。
- 独立 ZIP 在清除 Qt 环境后启动，版本、PE 版本、配置创建、README、ALIGNMENT、CRC 与清单核对通过。记录见 artifacts/v1.136.0-package-smoke.json。本机 CTest 的 UI 超时设置为 360 秒。C、E 两个 NTFS 卷的普通文件移动回归通过。离屏缩放因子 1、1.25、1.5 的菜单、编辑和布局测试通过，见 artifacts/v1.136.0-scale-*.txt。词库与目录重新校验，见 artifacts/v1.136.0-lookup.json。Node 模拟浏览器权限、批量请求与撤销、拒绝授权、标签关闭和网址变化。独立包的本机消息程序通过离线版本、两个客户端握手、拆包和来源检查。为避免切换用户桌面，本轮未执行会呼出真实搜索窗口的 Chrome 和 Edge 联测。见 artifacts/v1.136.0-browser-host.txt 和 artifacts/v1.136.0-browser-node.txt。windeployqt 提示 Cannot open C:/Users/，未包含 Qt 翻译包。
- ActionPanel-1.136.0-win-x64.zip 共 32,540,924 字节，SHA-256 为 650e7183798f8ad83be340d1317fae3d3aa20376c7ea3a0d6291ac1bc7b51f85。EXE SHA-256 为 728557a356b513e7c190aa68d18c4b2ad7e245b9969e4c8651fd8b28166da833。

### v1.136.0 公开发布核验

- 远端 main 和标签解引用到提交 0edb9ba，发布页为 https://github.com/jettcck/ActionPanel/releases/tag/v1.136.0。
- ZIP 和 SHA256SUMS.txt 通过公开链接下载并逐字节比对，均与本地一致。包内 EXE 摘要及 CRC 通过。核验记录见 artifacts/v1.136.0-remote-verification.json。

## v1.137.0 组合动作接入暂停恢复与停止运行

- 完整 CTest 7/7 通过，耗时 131.06 秒。离屏搜索专项 120 项通过，含初始化与清理。日志见 artifacts/v1.137.0-package.log 和 artifacts/v1.137.0-search-offscreen.txt。
- 完整 UI 测试 370 项通过、3 项跳过，见 artifacts/v1.137.0-full-ui.txt。新增 superSearchOperationPauseStop，分别以 100%、125%、150% 的缩放比例离屏验证。数据模块测试捕获 Explorer 参数并验证启动成功、失败以及运行时目标消失，不启动真实资源管理器。见 artifacts/v1.137.0-explorer-quiet.txt。未执行真实 Windows 搜索窗口、输入法切换和浏览器前台联测。
- 独立 ZIP 在清除 Qt 环境后启动，版本、PE 版本、配置创建、README、ALIGNMENT、CRC 与清单核对通过。记录见 artifacts/v1.137.0-package-smoke.json。本机 CTest 的 UI 超时设置为 360 秒。C、E 两个 NTFS 卷的普通文件移动回归通过。离屏缩放因子 1、1.25、1.5 的菜单、编辑和布局测试通过，见 artifacts/v1.137.0-scale-*.txt。词库与目录重新校验，见 artifacts/v1.137.0-lookup.json。Node 模拟浏览器权限、批量请求与撤销、拒绝授权、标签关闭和网址变化。独立包的本机消息程序通过离线版本、两个客户端握手、拆包和来源检查。为避免切换用户桌面，本轮未执行会呼出真实搜索窗口的 Chrome 和 Edge 联测。见 artifacts/v1.137.0-browser-host.txt 和 artifacts/v1.137.0-browser-node.txt。windeployqt 提示 Cannot open C:/Users/，未包含 Qt 翻译包。
- ActionPanel-1.137.0-win-x64.zip 共 32,542,099 字节，SHA-256 为 27000efb3ac7bce263e715a673e4aadfa42e444b4619b52cdbde0e5f81684caf。EXE SHA-256 为 19e9e74dc6e7a9b6be3acdcbd936d075957d97150436175d89d22b5b00e6d00a。

### v1.137.0 公开发布核验

- 远端 main 和标签解引用到提交 89c2c59，发布页为 https://github.com/jettcck/ActionPanel/releases/tag/v1.137.0。
- ZIP 和 SHA256SUMS.txt 通过公开链接下载并逐字节比对，均与本地一致。包内 EXE 摘要及 CRC 通过。核验记录见 artifacts/v1.137.0-remote-verification.json。

## v1.138.0 组合动作可显示剪贴板上下文菜单

- 完整 CTest 7/7 通过，耗时 132.68 秒。离屏搜索专项 121 项通过，含初始化与清理。日志见 artifacts/v1.138.0-package.log 和 artifacts/v1.138.0-search-offscreen.txt。
- 完整 UI 测试 371 项通过、3 项跳过，见 artifacts/v1.138.0-full-ui.txt。新增 superSearchOperationClipboard，分别以 100%、125%、150% 的缩放比例离屏验证。数据模块测试捕获 Explorer 参数并验证启动成功、失败以及运行时目标消失，不启动真实资源管理器。见 artifacts/v1.138.0-explorer-quiet.txt。未执行真实 Windows 搜索窗口、输入法切换和浏览器前台联测。
- 独立 ZIP 在清除 Qt 环境后启动，版本、PE 版本、配置创建、README、ALIGNMENT、CRC 与清单核对通过。记录见 artifacts/v1.138.0-package-smoke.json。本机 CTest 的 UI 超时设置为 360 秒。C、E 两个 NTFS 卷的普通文件移动回归通过。离屏缩放因子 1、1.25、1.5 的菜单、编辑和布局测试通过，见 artifacts/v1.138.0-scale-*.txt。词库与目录重新校验，见 artifacts/v1.138.0-lookup.json。Node 模拟浏览器权限、批量请求与撤销、拒绝授权、标签关闭和网址变化。独立包的本机消息程序通过离线版本、两个客户端握手、拆包和来源检查。为避免切换用户桌面，本轮未执行会呼出真实搜索窗口的 Chrome 和 Edge 联测。见 artifacts/v1.138.0-browser-host.txt 和 artifacts/v1.138.0-browser-node.txt。windeployqt 提示 Cannot open C:/Users/，未包含 Qt 翻译包。
- ActionPanel-1.138.0-win-x64.zip 共 32,542,151 字节，SHA-256 为 27c7f7b70df5ac0015f81944d8fd6ad9863e6bf7c2236d4c9e05904e58ec32f7。EXE SHA-256 为 27ae96c5361ce1a6ac1e36dd79f73adc527a237deac4cd56c7f58d9992b73d3a。

### v1.138.0 公开发布核验

- 远端 main 和标签解引用到提交 786d9c7，发布页为 https://github.com/jettcck/ActionPanel/releases/tag/v1.138.0。
- ZIP 和 SHA256SUMS.txt 通过公开链接下载并逐字节比对，均与本地一致。包内 EXE 摘要及 CRC 通过。核验记录见 artifacts/v1.138.0-remote-verification.json。

## v1.139.0 托盘和组合动作可重置键盘状态

- 完整 CTest 7/7 通过，耗时 129.39 秒。离屏搜索专项 122 项通过，含初始化与清理。日志见 artifacts/v1.139.0-package.log 和 artifacts/v1.139.0-search-offscreen.txt。
- 完整 UI 测试 372 项通过、3 项跳过，见 artifacts/v1.139.0-full-ui.txt。新增 superSearchOperationKeyboard，分别以 100%、125%、150% 的缩放比例离屏验证。数据模块测试捕获 Explorer 参数并验证启动成功、失败以及运行时目标消失，不启动真实资源管理器。见 artifacts/v1.139.0-explorer-quiet.txt。未执行真实 Windows 搜索窗口、输入法切换和浏览器前台联测。
- 独立 ZIP 在清除 Qt 环境后启动，版本、PE 版本、配置创建、README、ALIGNMENT、CRC 与清单核对通过。记录见 artifacts/v1.139.0-package-smoke.json。本机 CTest 的 UI 超时设置为 360 秒。C、E 两个 NTFS 卷的普通文件移动回归通过。离屏缩放因子 1、1.25、1.5 的菜单、编辑和布局测试通过，见 artifacts/v1.139.0-scale-*.txt。词库与目录重新校验，见 artifacts/v1.139.0-lookup.json。Node 模拟浏览器权限、批量请求与撤销、拒绝授权、标签关闭和网址变化。独立包的本机消息程序通过离线版本、两个客户端握手、拆包和来源检查。为避免切换用户桌面，本轮未执行会呼出真实搜索窗口的 Chrome 和 Edge 联测。见 artifacts/v1.139.0-browser-host.txt 和 artifacts/v1.139.0-browser-node.txt。windeployqt 提示 Cannot open C:/Users/，未包含 Qt 翻译包。
- ActionPanel-1.139.0-win-x64.zip 共 32,543,900 字节，SHA-256 为 3038ee4e5bdd75f33f7d05efe9d1b256881d1ebd8726fc992add4f596be5e87e。EXE SHA-256 为 5b40c487ff9178666886e436b5631e38545f536b6947c1cde8f1c78b1b8e8a6a。

### v1.139.0 公开发布核验

- 远端 main 和标签解引用到提交 4fde991，发布页为 https://github.com/jettcck/ActionPanel/releases/tag/v1.139.0。
- ZIP 和 SHA256SUMS.txt 通过公开链接下载并逐字节比对，均与本地一致。包内 EXE 摘要及 CRC 通过。核验记录见 artifacts/v1.139.0-remote-verification.json。

## v1.140.0 操作类型列表调整顺序并支持键盘翻页

- 完整 CTest 7/7 通过，耗时 131.74 秒。离屏搜索专项 123 项通过，含初始化与清理。日志见 artifacts/v1.140.0-package.log 和 artifacts/v1.140.0-search-offscreen.txt。
- 完整 UI 测试 373 项通过、3 项跳过，见 artifacts/v1.140.0-full-ui.txt。新增 superSearchOperationNavigation，分别以 100%、125%、150% 的缩放比例离屏验证。数据模块测试捕获 Explorer 参数并验证启动成功、失败以及运行时目标消失，不启动真实资源管理器。见 artifacts/v1.140.0-explorer-quiet.txt。未执行真实 Windows 搜索窗口、输入法切换和浏览器前台联测。
- 独立 ZIP 在清除 Qt 环境后启动，版本、PE 版本、配置创建、README、ALIGNMENT、CRC 与清单核对通过。记录见 artifacts/v1.140.0-package-smoke.json。本机 CTest 的 UI 超时设置为 360 秒。C、E 两个 NTFS 卷的普通文件移动回归通过。离屏缩放因子 1、1.25、1.5 的菜单、编辑和布局测试通过，见 artifacts/v1.140.0-scale-*.txt。词库与目录重新校验，见 artifacts/v1.140.0-lookup.json。Node 模拟浏览器权限、批量请求与撤销、拒绝授权、标签关闭和网址变化。独立包的本机消息程序通过离线版本、两个客户端握手、拆包和来源检查。为避免切换用户桌面，本轮未执行会呼出真实搜索窗口的 Chrome 和 Edge 联测。见 artifacts/v1.140.0-browser-host.txt 和 artifacts/v1.140.0-browser-node.txt。windeployqt 提示 Cannot open C:/Users/，未包含 Qt 翻译包。
- ActionPanel-1.140.0-win-x64.zip 共 32,545,603 字节，SHA-256 为 949d45abc503986a9fc2828c86f40055df10f2d3e1ec77ab887d9683b0a42260。EXE SHA-256 为 b0fd4c13b999d9dad1e08e747074ec9206dd693245cdbddfba9007da744af750。

### v1.140.0 公开发布核验

- 远端 main 和标签解引用到提交 afb2ffa，发布页为 https://github.com/jettcck/ActionPanel/releases/tag/v1.140.0。
- ZIP 和 SHA256SUMS.txt 通过公开链接下载并逐字节比对，均与本地一致。包内 EXE 摘要及 CRC 通过。核验记录见 artifacts/v1.140.0-remote-verification.json。

## v1.141.0 操作类型支持变量、表达式和就地创建变量

- 完整 CTest 7/7 通过，耗时 141.14 秒。离屏搜索专项 124 项通过，含初始化与清理。日志见 artifacts/v1.141.0-package.log 和 artifacts/v1.141.0-search-offscreen.txt。
- 完整 UI 测试 374 项通过、3 项跳过，见 artifacts/v1.141.0-full-ui.txt。新增 superSearchOperationVariables，分别以 100%、125%、150% 的缩放比例离屏验证。数据模块测试捕获 Explorer 参数并验证启动成功、失败以及运行时目标消失，不启动真实资源管理器。见 artifacts/v1.141.0-explorer-quiet.txt。未执行真实 Windows 搜索窗口、输入法切换和浏览器前台联测。
- 独立 ZIP 在清除 Qt 环境后启动，版本、PE 版本、配置创建、README、ALIGNMENT、CRC 与清单核对通过。记录见 artifacts/v1.141.0-package-smoke.json。本机 CTest 的 UI 超时设置为 360 秒。C、E 两个 NTFS 卷的普通文件移动回归通过。离屏缩放因子 1、1.25、1.5 的菜单、编辑和布局测试通过，见 artifacts/v1.141.0-scale-*.txt。词库与目录重新校验，见 artifacts/v1.141.0-lookup.json。Node 模拟浏览器权限、批量请求与撤销、拒绝授权、标签关闭和网址变化。独立包的本机消息程序通过离线版本、两个客户端握手、拆包和来源检查。为避免切换用户桌面，本轮未执行会呼出真实搜索窗口的 Chrome 和 Edge 联测。见 artifacts/v1.141.0-browser-host.txt 和 artifacts/v1.141.0-browser-node.txt。windeployqt 提示 Cannot open C:/Users/，未包含 Qt 翻译包。
- ActionPanel-1.141.0-win-x64.zip 共 32,551,401 字节，SHA-256 为 3ab66348c3fffacb61e4eaaf0f5de97f5fbe9509c4d88d91a53f22283d5d1a3c。EXE SHA-256 为 1ec63161e7fd4d292a25af64a26b358b9794412fa23edca1ba185de8d884ad34。

### v1.141.0 公开发布核验

- 远端 main 和标签解引用到提交 d8cd586，发布页为 https://github.com/jettcck/ActionPanel/releases/tag/v1.141.0。
- ZIP 和 SHA256SUMS.txt 通过公开链接下载并逐字节比对，均与本地一致。包内 EXE 摘要及 CRC 通过。核验记录见 artifacts/v1.141.0-remote-verification.json。

## v1.142.0 悬浮动作支持拖动准星选取屏幕坐标

- 完整 CTest 7/7 通过，耗时 149.11 秒。离屏搜索专项 125 项通过，含初始化与清理。日志见 artifacts/v1.142.0-package.log 和 artifacts/v1.142.0-search-offscreen.txt。
- 完整 UI 测试 375 项通过、3 项跳过，见 artifacts/v1.142.0-full-ui.txt。新增 superSearchOperationPoint，分别以 100%、125%、150% 的缩放比例离屏验证。数据模块测试捕获 Explorer 参数并验证启动成功、失败以及运行时目标消失，不启动真实资源管理器。见 artifacts/v1.142.0-explorer-quiet.txt。未执行真实 Windows 搜索窗口、输入法切换和浏览器前台联测。
- 独立 ZIP 在清除 Qt 环境后启动，版本、PE 版本、配置创建、README、ALIGNMENT、CRC 与清单核对通过。记录见 artifacts/v1.142.0-package-smoke.json。本机 CTest 的 UI 超时设置为 360 秒。C、E 两个 NTFS 卷的普通文件移动回归通过。离屏缩放因子 1、1.25、1.5 的菜单、编辑和布局测试通过，见 artifacts/v1.142.0-scale-*.txt。词库与目录重新校验，见 artifacts/v1.142.0-lookup.json。Node 模拟浏览器权限、批量请求与撤销、拒绝授权、标签关闭和网址变化。独立包的本机消息程序通过离线版本、两个客户端握手、拆包和来源检查。为避免切换用户桌面，本轮未执行会呼出真实搜索窗口的 Chrome 和 Edge 联测。见 artifacts/v1.142.0-browser-host.txt 和 artifacts/v1.142.0-browser-node.txt。windeployqt 提示 Cannot open C:/Users/，未包含 Qt 翻译包。
- ActionPanel-1.142.0-win-x64.zip 共 32,554,489 字节，SHA-256 为 fe5f0687e43ebd30baa67a77dbeb738496458ab193ba655e3006dbd41fc1db85。EXE SHA-256 为 b3677a37ca4ef0cf8e70c121278f3ec46c8f51efa17f1c9dec87b75dd19af133。

### v1.142.0 公开发布核验

- 远端 main 和标签解引用到提交 9aa32cf，发布页为 https://github.com/jettcck/ActionPanel/releases/tag/v1.142.0。
- ZIP 和 SHA256SUMS.txt 通过公开链接下载并逐字节比对，均与本地一致。包内 EXE 摘要及 CRC 通过。核验记录见 artifacts/v1.142.0-remote-verification.json。

## v1.143.0 应用操作支持筛选动作、场景和动作页并回填 ID

- 完整 CTest 7/7 通过，耗时 124.23 秒。离屏搜索专项 126 项通过，含初始化与清理。日志见 artifacts/v1.143.0-package.log 和 artifacts/v1.143.0-search-offscreen.txt。
- 完整 UI 测试 376 项通过、3 项跳过，见 artifacts/v1.143.0-full-ui.txt。新增 superSearchOperationTargets，分别以 100%、125%、150% 的缩放比例离屏验证。数据模块测试捕获 Explorer 参数并验证启动成功、失败以及运行时目标消失，不启动真实资源管理器。见 artifacts/v1.143.0-explorer-quiet.txt。未执行真实 Windows 搜索窗口、输入法切换和浏览器前台联测。
- 独立 ZIP 在清除 Qt 环境后启动，版本、PE 版本、配置创建、README、ALIGNMENT、CRC 与清单核对通过。记录见 artifacts/v1.143.0-package-smoke.json。本机 CTest 的 UI 超时设置为 360 秒。C、E 两个 NTFS 卷的普通文件移动回归通过。离屏缩放因子 1、1.25、1.5 的菜单、编辑和布局测试通过，见 artifacts/v1.143.0-scale-*.txt。词库与目录重新校验，见 artifacts/v1.143.0-lookup.json。Node 模拟浏览器权限、批量请求与撤销、拒绝授权、标签关闭和网址变化。独立包的本机消息程序通过离线版本、两个客户端握手、拆包和来源检查。为避免切换用户桌面，本轮未执行会呼出真实搜索窗口的 Chrome 和 Edge 联测。见 artifacts/v1.143.0-browser-host.txt 和 artifacts/v1.143.0-browser-node.txt。windeployqt 提示 Cannot open C:/Users/，未包含 Qt 翻译包。
- ActionPanel-1.143.0-win-x64.zip 共 32,560,996 字节，SHA-256 为 3de10ab1c76a9c184480050a25d5f7a7985f1e35dbf778778672dcd7e8ac6ef4。EXE SHA-256 为 bd15e287f00c265a68ec23e51de0042539cb7b9fd9082ba38aa40506a53ac0b8。

### v1.143.0 公开发布核验

- 远端 main 和标签解引用到提交 5c8e93a，发布页为 https://github.com/jettcck/ActionPanel/releases/tag/v1.143.0。
- ZIP 和 SHA256SUMS.txt 通过公开链接下载并逐字节比对，均与本地一致。包内 EXE 摘要及 CRC 通过。核验记录见 artifacts/v1.143.0-remote-verification.json。

## v1.144.0 应用操作的输出变量支持筛选和就地创建

- 完整 CTest 7/7 通过，耗时 126.45 秒。离屏搜索专项 127 项通过，含初始化与清理。日志见 artifacts/v1.144.0-package.log 和 artifacts/v1.144.0-search-offscreen.txt。
- 完整 UI 测试 377 项通过、3 项跳过，见 artifacts/v1.144.0-full-ui.txt。新增 superSearchOperationBindings，分别以 100%、125%、150% 的缩放比例离屏验证。数据模块测试捕获 Explorer 参数并验证启动成功、失败以及运行时目标消失，不启动真实资源管理器。见 artifacts/v1.144.0-explorer-quiet.txt。未执行真实 Windows 搜索窗口、输入法切换和浏览器前台联测。
- 独立 ZIP 在清除 Qt 环境后启动，版本、PE 版本、配置创建、README、ALIGNMENT、CRC 与清单核对通过。记录见 artifacts/v1.144.0-package-smoke.json。本机 CTest 的 UI 超时设置为 360 秒。C、E 两个 NTFS 卷的普通文件移动回归通过。离屏缩放因子 1、1.25、1.5 的菜单、编辑和布局测试通过，见 artifacts/v1.144.0-scale-*.txt。词库与目录重新校验，见 artifacts/v1.144.0-lookup.json。Node 模拟浏览器权限、批量请求与撤销、拒绝授权、标签关闭和网址变化。独立包的本机消息程序通过离线版本、两个客户端握手、拆包和来源检查。为避免切换用户桌面，本轮未执行会呼出真实搜索窗口的 Chrome 和 Edge 联测。见 artifacts/v1.144.0-browser-host.txt 和 artifacts/v1.144.0-browser-node.txt。windeployqt 提示 Cannot open C:/Users/，未包含 Qt 翻译包。
- ActionPanel-1.144.0-win-x64.zip 共 32,563,571 字节，SHA-256 为 029da772df10ea6456698255caf1b23656fb5111c11fceaca69cd41b15d3cbd2。EXE SHA-256 为 316d2dcaf58d47581a1e771fb863b12dd9a89ec2207558c006ade15550612351。

### v1.144.0 公开发布核验

- 远端 main 和标签解引用到提交 a23ad4d，发布页为 https://github.com/jettcck/ActionPanel/releases/tag/v1.144.0。
- ZIP 和 SHA256SUMS.txt 通过公开链接下载并逐字节比对，均与本地一致。包内 EXE 摘要及 CRC 通过。核验记录见 artifacts/v1.144.0-remote-verification.json。

## v1.145.0 桌面仪表盘同时展开全局与场景动作页

- 完整 CTest 7/7 通过，耗时 125.17 秒。离屏搜索专项 128 项通过，含初始化与清理。日志见 artifacts/v1.145.0-package.log 和 artifacts/v1.145.0-search-offscreen.txt。
- 完整 UI 测试 378 项通过、3 项跳过，见 artifacts/v1.145.0-full-ui.txt。新增 superSearchOperationDashboard，分别以 100%、125%、150% 的缩放比例离屏验证。数据模块测试捕获 Explorer 参数并验证启动成功、失败以及运行时目标消失，不启动真实资源管理器。见 artifacts/v1.145.0-explorer-quiet.txt。未执行真实 Windows 搜索窗口、输入法切换和浏览器前台联测。
- 独立 ZIP 在清除 Qt 环境后启动，版本、PE 版本、配置创建、README、ALIGNMENT、CRC 与清单核对通过。记录见 artifacts/v1.145.0-package-smoke.json。本机 CTest 的 UI 超时设置为 360 秒。C、E 两个 NTFS 卷的普通文件移动回归通过。离屏缩放因子 1、1.25、1.5 的菜单、编辑和布局测试通过，见 artifacts/v1.145.0-scale-*.txt。词库与目录重新校验，见 artifacts/v1.145.0-lookup.json。Node 模拟浏览器权限、批量请求与撤销、拒绝授权、标签关闭和网址变化。独立包的本机消息程序通过离线版本、两个客户端握手、拆包和来源检查。为避免切换用户桌面，本轮未执行会呼出真实搜索窗口的 Chrome 和 Edge 联测。见 artifacts/v1.145.0-browser-host.txt 和 artifacts/v1.145.0-browser-node.txt。windeployqt 提示 Cannot open C:/Users/，未包含 Qt 翻译包。
- ActionPanel-1.145.0-win-x64.zip 共 32,572,719 字节，SHA-256 为 5f85ecdd0187c72e8349d21d8905db973930a3014af7fb058f1e2ad9148a1cb5。EXE SHA-256 为 00da7455e7043d3c7b673a88cd6a23730b017df6d9d45cca80265d27adfe9ff7。

### v1.145.0 公开发布核验

- 远端 main 和标签解引用到提交 0b0036e，发布页为 https://github.com/jettcck/ActionPanel/releases/tag/v1.145.0。
- ZIP 和 SHA256SUMS.txt 通过公开链接下载并逐字节比对，均与本地一致。包内 EXE 摘要及 CRC 通过。核验记录见 artifacts/v1.145.0-remote-verification.json。

## v1.146.0 选字浮标与文本悬浮窗动作页

- 完整 CTest 7/7 通过，耗时 175.46 秒。离屏搜索专项 129 项通过，含初始化与清理。日志见 artifacts/v1.146.0-package.log 和 artifacts/v1.146.0-search-offscreen.txt。
- 完整 UI 测试 379 项通过、3 项跳过，见 artifacts/v1.146.0-full-ui.txt。新增 superSearchOperationTextFloat，分别以 100%、125%、150% 的缩放比例离屏验证。数据模块测试捕获 Explorer 参数并验证启动成功、失败以及运行时目标消失，不启动真实资源管理器。见 artifacts/v1.146.0-explorer-quiet.txt。未执行真实 Windows 搜索窗口、输入法切换和浏览器前台联测。
- 独立 ZIP 在清除 Qt 环境后启动，版本、PE 版本、配置创建、README、ALIGNMENT、CRC 与清单核对通过。记录见 artifacts/v1.146.0-package-smoke.json。本机 CTest 的 UI 超时设置为 360 秒。C、E 两个 NTFS 卷的普通文件移动回归通过。离屏缩放因子 1、1.25、1.5 的菜单、编辑和布局测试通过，见 artifacts/v1.146.0-scale-*.txt。词库与目录重新校验，见 artifacts/v1.146.0-lookup.json。Node 模拟浏览器权限、批量请求与撤销、拒绝授权、标签关闭和网址变化。独立包的本机消息程序通过离线版本、两个客户端握手、拆包和来源检查。为避免切换用户桌面，本轮未执行会呼出真实搜索窗口的 Chrome 和 Edge 联测。见 artifacts/v1.146.0-browser-host.txt 和 artifacts/v1.146.0-browser-node.txt。windeployqt 提示 Cannot open C:/Users/，未包含 Qt 翻译包。
- ActionPanel-1.146.0-win-x64.zip 共 32,588,911 字节，SHA-256 为 4bd798df6acfedf946d27d2675e0fa96c919ba288bf86548c5ee1dc3c84c1724。EXE SHA-256 为 29b77b73f65b22afe9fc8aed72c12ab04618823497a06e4c5486258b728b56fc。

### v1.146.0 公开发布核验

- 远端 main 和标签解引用到提交 fb1b2bf，发布页为 https://github.com/jettcck/ActionPanel/releases/tag/v1.146.0。
- ZIP 和 SHA256SUMS.txt 通过公开链接下载并逐字节比对，均与本地一致。包内 EXE 摘要及 CRC 通过。核验记录见 artifacts/v1.146.0-remote-verification.json。

## v1.147.0 工作流与快捷键支持运行最后使用的动作

- 完整 CTest 7/7 通过，耗时 174.44 秒。离屏搜索专项 130 项通过，含初始化与清理。日志见 artifacts/v1.147.0-package.log 和 artifacts/v1.147.0-search-offscreen.txt。
- 完整 UI 测试 380 项通过、3 项跳过，见 artifacts/v1.147.0-full-ui.txt。新增 superSearchOperationRunLast，分别以 100%、125%、150% 的缩放比例离屏验证。数据模块测试捕获 Explorer 参数并验证启动成功、失败以及运行时目标消失，不启动真实资源管理器。见 artifacts/v1.147.0-explorer-quiet.txt。未执行真实 Windows 搜索窗口、输入法切换和浏览器前台联测。
- 独立 ZIP 在清除 Qt 环境后启动，版本、PE 版本、配置创建、README、ALIGNMENT、CRC 与清单核对通过。记录见 artifacts/v1.147.0-package-smoke.json。本机 CTest 的 UI 超时设置为 360 秒。C、E 两个 NTFS 卷的普通文件移动回归通过。离屏缩放因子 1、1.25、1.5 的菜单、编辑和布局测试通过，见 artifacts/v1.147.0-scale-*.txt。词库与目录重新校验，见 artifacts/v1.147.0-lookup.json。Node 模拟浏览器权限、批量请求与撤销、拒绝授权、标签关闭和网址变化。独立包的本机消息程序通过离线版本、两个客户端握手、拆包和来源检查。为避免切换用户桌面，本轮未执行会呼出真实搜索窗口的 Chrome 和 Edge 联测。见 artifacts/v1.147.0-browser-host.txt 和 artifacts/v1.147.0-browser-node.txt。windeployqt 提示 Cannot open C:/Users/，未包含 Qt 翻译包。
- ActionPanel-1.147.0-win-x64.zip 共 32,591,616 字节，SHA-256 为 38772e4f1183a7e88f445e1f36430185f7612bf1b447711ca2b55c91f743b448。EXE SHA-256 为 d354402373e629f0eabcbd19b17436e7fa11f8c79b50ec606fd0b56ccaec5548。

### v1.147.0 公开发布核验

- 远端 main 和标签解引用到提交 0a6e9df，发布页为 https://github.com/jettcck/ActionPanel/releases/tag/v1.147.0。
- ZIP 和 SHA256SUMS.txt 通过公开链接下载并逐字节比对，均与本地一致。包内 EXE 摘要及 CRC 通过。核验记录见 artifacts/v1.147.0-remote-verification.json。

## v1.148.0 应用操作的五个输入框支持筛选和创建变量

- 完整 CTest 7/7 通过，耗时 174.74 秒。离屏搜索专项 131 项通过，含初始化与清理。日志见 artifacts/v1.148.0-package.log 和 artifacts/v1.148.0-search-offscreen.txt。
- 完整 UI 测试 381 项通过、3 项跳过，见 artifacts/v1.148.0-full-ui.txt。新增 superSearchOperationInputs，分别以 100%、125%、150% 的缩放比例离屏验证。数据模块测试捕获 Explorer 参数并验证启动成功、失败以及运行时目标消失，不启动真实资源管理器。见 artifacts/v1.148.0-explorer-quiet.txt。未执行真实 Windows 搜索窗口、输入法切换和浏览器前台联测。
- 独立 ZIP 在清除 Qt 环境后启动，版本、PE 版本、配置创建、README、ALIGNMENT、CRC 与清单核对通过。记录见 artifacts/v1.148.0-package-smoke.json。本机 CTest 的 UI 超时设置为 360 秒。C、E 两个 NTFS 卷的普通文件移动回归通过。离屏缩放因子 1、1.25、1.5 的菜单、编辑和布局测试通过，见 artifacts/v1.148.0-scale-*.txt。词库与目录重新校验，见 artifacts/v1.148.0-lookup.json。Node 模拟浏览器权限、批量请求与撤销、拒绝授权、标签关闭和网址变化。独立包的本机消息程序通过离线版本、两个客户端握手、拆包和来源检查。为避免切换用户桌面，本轮未执行会呼出真实搜索窗口的 Chrome 和 Edge 联测。见 artifacts/v1.148.0-browser-host.txt 和 artifacts/v1.148.0-browser-node.txt。windeployqt 提示 Cannot open C:/Users/，未包含 Qt 翻译包。
- ActionPanel-1.148.0-win-x64.zip 共 32,593,540 字节，SHA-256 为 41d4750df595cb0fb844542708944a7b115a820ff066bf4ba560a5a92b8922ac。EXE SHA-256 为 a73b7572f38e68a21b30bf8834e3a5199515d712134b95a7d92dbbd41edab1ec。

### v1.148.0 公开发布核验

- 远端 main 和标签解引用到提交 7ce9df3，发布页为 https://github.com/jettcck/ActionPanel/releases/tag/v1.148.0。
- ZIP 和 SHA256SUMS.txt 通过公开链接下载并逐字节比对，均与本地一致。包内 EXE 摘要及 CRC 通过。核验记录见 artifacts/v1.148.0-remote-verification.json。

## v1.149.0 独立的功能快捷键设置页

- 完整 CTest 7/7 通过，耗时 172.91 秒。离屏搜索专项 132 项通过，含初始化与清理。日志见 artifacts/v1.149.0-package.log 和 artifacts/v1.149.0-search-offscreen.txt。
- 完整 UI 测试 382 项通过、3 项跳过，见 artifacts/v1.149.0-full-ui.txt。新增 superSearchFunctionHotkeys，分别以 100%、125%、150% 的缩放比例离屏验证。数据模块测试捕获 Explorer 参数并验证启动成功、失败以及运行时目标消失，不启动真实资源管理器。见 artifacts/v1.149.0-explorer-quiet.txt。未执行真实 Windows 搜索窗口、输入法切换和浏览器前台联测。
- 独立 ZIP 在清除 Qt 环境后启动，版本、PE 版本、配置创建、README、ALIGNMENT、CRC 与清单核对通过。记录见 artifacts/v1.149.0-package-smoke.json。本机 CTest 的 UI 超时设置为 360 秒。C、E 两个 NTFS 卷的普通文件移动回归通过。离屏缩放因子 1、1.25、1.5 的菜单、编辑和布局测试通过，见 artifacts/v1.149.0-scale-*.txt。词库与目录重新校验，见 artifacts/v1.149.0-lookup.json。Node 模拟浏览器权限、批量请求与撤销、拒绝授权、标签关闭和网址变化。独立包的本机消息程序通过离线版本、两个客户端握手、拆包和来源检查。为避免切换用户桌面，本轮未执行会呼出真实搜索窗口的 Chrome 和 Edge 联测。见 artifacts/v1.149.0-browser-host.txt 和 artifacts/v1.149.0-browser-node.txt。windeployqt 提示 Cannot open C:/Users/，未包含 Qt 翻译包。
- ActionPanel-1.149.0-win-x64.zip 共 32,598,219 字节，SHA-256 为 eb19258365fbf02b8506dc3dc59dc6ca6d4bc97b1bc105bec50ca14e5abaf38c。EXE SHA-256 为 beb6e6d88b896bcda8e16916aeb3f42978e7010105145697a063aeb041f56c40。

### v1.149.0 公开发布核验

- 远端 main 和标签解引用到提交 f66a25b，发布页为 https://github.com/jettcck/ActionPanel/releases/tag/v1.149.0。
- ZIP 和 SHA256SUMS.txt 通过公开链接下载并逐字节比对，均与本地一致。包内 EXE 摘要及 CRC 通过。核验记录见 artifacts/v1.149.0-remote-verification.json。

## v1.150.0 设置窗口的分类图标、筛选和页内帮助

- 完整 CTest 7/7 通过，耗时 170.41 秒。离屏搜索专项 133 项通过，含初始化与清理。日志见 artifacts/v1.150.0-package.log 和 artifacts/v1.150.0-search-offscreen.txt。
- 完整 UI 测试 383 项通过、3 项跳过，见 artifacts/v1.150.0-full-ui.txt。新增 superSearchSettingsSidebar，分别以 100%、125%、150% 的缩放比例离屏验证。数据模块测试捕获 Explorer 参数并验证启动成功、失败以及运行时目标消失，不启动真实资源管理器。见 artifacts/v1.150.0-explorer-quiet.txt。未执行真实 Windows 搜索窗口、输入法切换和浏览器前台联测。
- 独立 ZIP 在清除 Qt 环境后启动，版本、PE 版本、配置创建、README、ALIGNMENT、CRC 与清单核对通过。记录见 artifacts/v1.150.0-package-smoke.json。本机 CTest 的 UI 超时设置为 360 秒。C、E 两个 NTFS 卷的普通文件移动回归通过。离屏缩放因子 1、1.25、1.5 的菜单、编辑和布局测试通过，见 artifacts/v1.150.0-scale-*.txt。词库与目录重新校验，见 artifacts/v1.150.0-lookup.json。Node 模拟浏览器权限、批量请求与撤销、拒绝授权、标签关闭和网址变化。独立包的本机消息程序通过离线版本、两个客户端握手、拆包和来源检查。为避免切换用户桌面，本轮未执行会呼出真实搜索窗口的 Chrome 和 Edge 联测。见 artifacts/v1.150.0-browser-host.txt 和 artifacts/v1.150.0-browser-node.txt。windeployqt 提示 Cannot open C:/Users/，未包含 Qt 翻译包。
- ActionPanel-1.150.0-win-x64.zip 共 32,604,339 字节，SHA-256 为 e37355d39f7df63bb4d6568178fb38294652e19cbfc7a4e093b4979332da5f7b。EXE SHA-256 为 ac068bbe8bb8158c3de84126cec5629e8311fab4c27bfb7bb04b8f63146a69da。

### v1.150.0 公开发布核验

- 远端 main 和标签解引用到提交 c0e3506，发布页为 https://github.com/jettcck/ActionPanel/releases/tag/v1.150.0。
- ZIP 和 SHA256SUMS.txt 通过公开链接下载并逐字节比对，均与本地一致。包内 EXE 摘要及 CRC 通过。核验记录见 artifacts/v1.150.0-remote-verification.json。

## v1.151.0 弹出面板的鼠标选项与按键测试区

- 完整 CTest 7/7 通过，耗时 168.30 秒。离屏搜索专项 134 项通过，含初始化与清理。日志见 artifacts/v1.151.0-package.log 和 artifacts/v1.151.0-search-offscreen.txt。
- 完整 UI 测试 384 项通过、3 项跳过，见 artifacts/v1.151.0-full-ui.txt。新增 superSearchPanelPopupMouse，分别以 100%、125%、150% 的缩放比例离屏验证。数据模块测试捕获 Explorer 参数并验证启动成功、失败以及运行时目标消失，不启动真实资源管理器。见 artifacts/v1.151.0-explorer-quiet.txt。未执行真实 Windows 搜索窗口、输入法切换和浏览器前台联测。
- 独立 ZIP 在清除 Qt 环境后启动，版本、PE 版本、配置创建、README、ALIGNMENT、CRC 与清单核对通过。记录见 artifacts/v1.151.0-package-smoke.json。本机 CTest 的 UI 超时设置为 360 秒。C、E 两个 NTFS 卷的普通文件移动回归通过。离屏缩放因子 1、1.25、1.5 的菜单、编辑和布局测试通过，见 artifacts/v1.151.0-scale-*.txt。词库与目录重新校验，见 artifacts/v1.151.0-lookup.json。Node 模拟浏览器权限、批量请求与撤销、拒绝授权、标签关闭和网址变化。独立包的本机消息程序通过离线版本、两个客户端握手、拆包和来源检查。为避免切换用户桌面，本轮未执行会呼出真实搜索窗口的 Chrome 和 Edge 联测。见 artifacts/v1.151.0-browser-host.txt 和 artifacts/v1.151.0-browser-node.txt。windeployqt 提示 Cannot open C:/Users/，未包含 Qt 翻译包。
- ActionPanel-1.151.0-win-x64.zip 共 32,610,168 字节，SHA-256 为 a5719ed427a126d7794e240ed78e2872c94736227f4743a5cf15c4d1bf92d8b9。EXE SHA-256 为 367d7c4c32f592dec92cfab12e8f5eb0d5a523e0110a80b8a20bdd48f51e7cd0。

### v1.151.0 公开发布核验

- 远端 main 和标签解引用到提交 22708bf，发布页为 https://github.com/jettcck/ActionPanel/releases/tag/v1.151.0。
- ZIP 和 SHA256SUMS.txt 通过公开链接下载并逐字节比对，均与本地一致。包内 EXE 摘要及 CRC 通过。核验记录见 artifacts/v1.151.0-remote-verification.json。

## v1.152.0 键盘呼出面板时选择鼠标所在窗口

- 完整 CTest 7/7 通过，耗时 167.49 秒。离屏搜索专项 135 项通过，含初始化与清理。日志见 artifacts/v1.152.0-package.log 和 artifacts/v1.152.0-search-offscreen.txt。
- 完整 UI 测试 385 项通过、3 项跳过，见 artifacts/v1.152.0-full-ui.txt。新增 superSearchPanelPopupKeyboard，分别以 100%、125%、150% 的缩放比例离屏验证。数据模块测试捕获 Explorer 参数并验证启动成功、失败以及运行时目标消失，不启动真实资源管理器。见 artifacts/v1.152.0-explorer-quiet.txt。未执行真实 Windows 搜索窗口、输入法切换和浏览器前台联测。
- 独立 ZIP 在清除 Qt 环境后启动，版本、PE 版本、配置创建、README、ALIGNMENT、CRC 与清单核对通过。记录见 artifacts/v1.152.0-package-smoke.json。本机 CTest 的 UI 超时设置为 360 秒。C、E 两个 NTFS 卷的普通文件移动回归通过。离屏缩放因子 1、1.25、1.5 的菜单、编辑和布局测试通过，见 artifacts/v1.152.0-scale-*.txt。词库与目录重新校验，见 artifacts/v1.152.0-lookup.json。Node 模拟浏览器权限、批量请求与撤销、拒绝授权、标签关闭和网址变化。独立包的本机消息程序通过离线版本、两个客户端握手、拆包和来源检查。为避免切换用户桌面，本轮未执行会呼出真实搜索窗口的 Chrome 和 Edge 联测。见 artifacts/v1.152.0-browser-host.txt 和 artifacts/v1.152.0-browser-node.txt。windeployqt 提示 Cannot open C:/Users/，未包含 Qt 翻译包。
- ActionPanel-1.152.0-win-x64.zip 共 32,611,882 字节，SHA-256 为 042ebed89cb91847f29a87278acf62f5baced99c679a155a9389c8dccfa33583。EXE SHA-256 为 996774b56a5347243ac734ec99844c1bb4aafe624684a0db95dd7f3d8ce31061。

### v1.152.0 公开发布核验

- 远端 main 和标签解引用到提交 ccb5fd7，发布页为 https://github.com/jettcck/ActionPanel/releases/tag/v1.152.0。
- ZIP 和 SHA256SUMS.txt 通过公开链接下载并逐字节比对，均与本地一致。包内 EXE 摘要及 CRC 通过。核验记录见 artifacts/v1.152.0-remote-verification.json。

## v1.153.0 按住鼠标呼出面板，移到动作后松开执行

- 完整 CTest 7/7 通过，耗时 166.36 秒。离屏搜索专项 136 项通过，含初始化与清理。日志见 artifacts/v1.153.0-package.log 和 artifacts/v1.153.0-search-offscreen.txt。
- 完整 UI 测试 386 项通过、3 项跳过，见 artifacts/v1.153.0-full-ui.txt。新增 superSearchPanelRelease，分别以 100%、125%、150% 的缩放比例离屏验证。数据模块测试捕获 Explorer 参数并验证启动成功、失败以及运行时目标消失，不启动真实资源管理器。见 artifacts/v1.153.0-explorer-quiet.txt。未执行真实 Windows 搜索窗口、输入法切换和浏览器前台联测。
- 独立 ZIP 在清除 Qt 环境后启动，版本、PE 版本、配置创建、README、ALIGNMENT、CRC 与清单核对通过。记录见 artifacts/v1.153.0-package-smoke.json。本机 CTest 的 UI 超时设置为 360 秒。C、E 两个 NTFS 卷的普通文件移动回归通过。离屏缩放因子 1、1.25、1.5 的菜单、编辑和布局测试通过，见 artifacts/v1.153.0-scale-*.txt。词库与目录重新校验，见 artifacts/v1.153.0-lookup.json。Node 模拟浏览器权限、批量请求与撤销、拒绝授权、标签关闭和网址变化。独立包的本机消息程序通过离线版本、两个客户端握手、拆包和来源检查。为避免切换用户桌面，本轮未执行会呼出真实搜索窗口的 Chrome 和 Edge 联测。见 artifacts/v1.153.0-browser-host.txt 和 artifacts/v1.153.0-browser-node.txt。windeployqt 提示 Cannot open C:/Users/，未包含 Qt 翻译包。
- ActionPanel-1.153.0-win-x64.zip 共 32,614,175 字节，SHA-256 为 9805c68a673256963043fc06e939cadd4e5a67ed799c0cabdb0fa38669097d41。EXE SHA-256 为 7d1d14fdb5aad8c3cd9a73a64bc7e8de653d88054288c891941a24b9e0d28bb6。

### v1.153.0 公开发布核验

- 远端 main 和标签解引用到提交 e0f7a74，发布页为 https://github.com/jettcck/ActionPanel/releases/tag/v1.153.0。
- ZIP 和 SHA256SUMS.txt 通过公开链接下载并逐字节比对，均与本地一致。包内 EXE 摘要及 CRC 通过。核验记录见 artifacts/v1.153.0-remote-verification.json。

## v1.154.0 应用黑名单与全屏禁用选项

- 完整 CTest 7/7 通过，耗时 168.15 秒。离屏搜索专项 137 项通过，含初始化与清理。日志见 artifacts/v1.154.0-package.log 和 artifacts/v1.154.0-search-offscreen.txt。
- 完整 UI 测试 387 项通过、3 项跳过，见 artifacts/v1.154.0-full-ui.txt。新增 superSearchApplicationBlacklist，分别以 100%、125%、150% 的缩放比例离屏验证。数据模块测试捕获 Explorer 参数并验证启动成功、失败以及运行时目标消失，不启动真实资源管理器。见 artifacts/v1.154.0-explorer-quiet.txt。未执行真实 Windows 搜索窗口、输入法切换和浏览器前台联测。
- 独立 ZIP 在清除 Qt 环境后启动，版本、PE 版本、配置创建、README、ALIGNMENT、CRC 与清单核对通过。记录见 artifacts/v1.154.0-package-smoke.json。本机 CTest 的 UI 超时设置为 360 秒。C、E 两个 NTFS 卷的普通文件移动回归通过。离屏缩放因子 1、1.25、1.5 的菜单、编辑和布局测试通过，见 artifacts/v1.154.0-scale-*.txt。词库与目录重新校验，见 artifacts/v1.154.0-lookup.json。Node 模拟浏览器权限、批量请求与撤销、拒绝授权、标签关闭和网址变化。独立包的本机消息程序通过离线版本、两个客户端握手、拆包和来源检查。为避免切换用户桌面，本轮未执行会呼出真实搜索窗口的 Chrome 和 Edge 联测。见 artifacts/v1.154.0-browser-host.txt 和 artifacts/v1.154.0-browser-node.txt。windeployqt 提示 Cannot open C:/Users/，未包含 Qt 翻译包。
- ActionPanel-1.154.0-win-x64.zip 共 32,624,533 字节，SHA-256 为 587b8002491279ed750c9d53c65252f32219f182e4835e2d88dff68fce929a0e。EXE SHA-256 为 7d6412c09f3e764b3611ca1adf86adf6b9744bd9266561f191ffdb9f3b5af514。

### v1.154.0 公开发布核验

- 远端 main 和标签解引用到提交 87eac96，发布页为 https://github.com/jettcck/ActionPanel/releases/tag/v1.154.0。
- ZIP 和 SHA256SUMS.txt 通过公开链接下载并逐字节比对，均与本地一致。包内 EXE 摘要及 CRC 通过。核验记录见 artifacts/v1.154.0-remote-verification.json。

## v1.155.0 面板底部快捷添加黑名单与常规设置页

- 完整 CTest 7/7 通过，耗时 169.59 秒。离屏搜索专项 138 项通过，含初始化与清理。日志见 artifacts/v1.155.0-package.log 和 artifacts/v1.155.0-search-offscreen.txt。
- 完整 UI 测试 388 项通过、3 项跳过，见 artifacts/v1.155.0-full-ui.txt。新增 superSearchPanelBlacklist，分别以 100%、125%、150% 的缩放比例离屏验证。数据模块测试捕获 Explorer 参数并验证启动成功、失败以及运行时目标消失，不启动真实资源管理器。见 artifacts/v1.155.0-explorer-quiet.txt。未执行真实 Windows 搜索窗口、输入法切换和浏览器前台联测。
- 独立 ZIP 在清除 Qt 环境后启动，版本、PE 版本、配置创建、README、ALIGNMENT、CRC 与清单核对通过。记录见 artifacts/v1.155.0-package-smoke.json。本机 CTest 的 UI 超时设置为 360 秒。C、E 两个 NTFS 卷的普通文件移动回归通过。离屏缩放因子 1、1.25、1.5 的菜单、编辑和布局测试通过，见 artifacts/v1.155.0-scale-*.txt。词库与目录重新校验，见 artifacts/v1.155.0-lookup.json。Node 模拟浏览器权限、批量请求与撤销、拒绝授权、标签关闭和网址变化。独立包的本机消息程序通过离线版本、两个客户端握手、拆包和来源检查。为避免切换用户桌面，本轮未执行会呼出真实搜索窗口的 Chrome 和 Edge 联测。见 artifacts/v1.155.0-browser-host.txt 和 artifacts/v1.155.0-browser-node.txt。windeployqt 提示 Cannot open C:/Users/，未包含 Qt 翻译包。
- ActionPanel-1.155.0-win-x64.zip 共 32,628,645 字节，SHA-256 为 709a3d8a9260375e980e0290183a1ed777b7b7eb8bc57c34157aabdb225e14ea。EXE SHA-256 为 c4fb1eae7c791f64e3248f6c8b2cb4b9600aa43418d7c9867890cf72234f1108。

### v1.155.0 公开发布核验

- 远端 main 和标签解引用到提交 739f9a9，发布页为 https://github.com/jettcck/ActionPanel/releases/tag/v1.155.0。
- ZIP 和 SHA256SUMS.txt 通过公开链接下载并逐字节比对，均与本地一致。包内 EXE 摘要及 CRC 通过。核验记录见 artifacts/v1.155.0-remote-verification.json。

## v1.156.0 长按中键、长按右键和按右键移动

- 完整 CTest 7/7 通过，耗时 169.95 秒。离屏搜索专项 139 项通过，含初始化与清理。日志见 artifacts/v1.156.0-package.log 和 artifacts/v1.156.0-search-offscreen.txt。
- 完整 UI 测试 389 项通过、3 项跳过，见 artifacts/v1.156.0-full-ui.txt。新增 superSearchPanelHold，分别以 100%、125%、150% 的缩放比例离屏验证。数据模块测试捕获 Explorer 参数并验证启动成功、失败以及运行时目标消失，不启动真实资源管理器。见 artifacts/v1.156.0-explorer-quiet.txt。未执行真实 Windows 搜索窗口、输入法切换和浏览器前台联测。
- 独立 ZIP 在清除 Qt 环境后启动，版本、PE 版本、配置创建、README、ALIGNMENT、CRC 与清单核对通过。记录见 artifacts/v1.156.0-package-smoke.json。本机 CTest 的 UI 超时设置为 360 秒。C、E 两个 NTFS 卷的普通文件移动回归通过。离屏缩放因子 1、1.25、1.5 的菜单、编辑和布局测试通过，见 artifacts/v1.156.0-scale-*.txt。词库与目录重新校验，见 artifacts/v1.156.0-lookup.json。Node 模拟浏览器权限、批量请求与撤销、拒绝授权、标签关闭和网址变化。独立包的本机消息程序通过离线版本、两个客户端握手、拆包和来源检查。为避免切换用户桌面，本轮未执行会呼出真实搜索窗口的 Chrome 和 Edge 联测。见 artifacts/v1.156.0-browser-host.txt 和 artifacts/v1.156.0-browser-node.txt。windeployqt 提示 Cannot open C:/Users/，未包含 Qt 翻译包。
- ActionPanel-1.156.0-win-x64.zip 共 32,633,081 字节，SHA-256 为 c7b380c3662b97eb19e6bc0f866e411d546c401ae3f75a63291a14bad68e4831。EXE SHA-256 为 6396972f2dc761503001002ce4cb76e37805d66fc44e1237221d956415063cfe。

### v1.156.0 公开发布核验

- 远端 main 和标签解引用到提交 28c1287，发布页为 https://github.com/jettcck/ActionPanel/releases/tag/v1.156.0。
- ZIP 和 SHA256SUMS.txt 通过公开链接下载并逐字节比对，均与本地一致。包内 EXE 摘要及 CRC 通过。核验记录见 artifacts/v1.156.0-remote-verification.json。

## v1.157.0 不按键画圈呼出面板

- 完整 CTest 7/7 通过，耗时 170.92 秒。离屏搜索专项 140 项通过，含初始化与清理。日志见 artifacts/v1.157.0-package.log 和 artifacts/v1.157.0-search-offscreen.txt。
- 完整 UI 测试 390 项通过、3 项跳过，见 artifacts/v1.157.0-full-ui.txt。新增 superSearchPanelFreeCircle，分别以 100%、125%、150% 的缩放比例离屏验证。数据模块测试捕获 Explorer 参数并验证启动成功、失败以及运行时目标消失，不启动真实资源管理器。见 artifacts/v1.157.0-explorer-quiet.txt。未执行真实 Windows 搜索窗口、输入法切换和浏览器前台联测。
- 独立 ZIP 在清除 Qt 环境后启动，版本、PE 版本、配置创建、README、ALIGNMENT、CRC 与清单核对通过。记录见 artifacts/v1.157.0-package-smoke.json。本机 CTest 的 UI 超时设置为 360 秒。C、E 两个 NTFS 卷的普通文件移动回归通过。离屏缩放因子 1、1.25、1.5 的菜单、编辑和布局测试通过，见 artifacts/v1.157.0-scale-*.txt。词库与目录重新校验，见 artifacts/v1.157.0-lookup.json。Node 模拟浏览器权限、批量请求与撤销、拒绝授权、标签关闭和网址变化。独立包的本机消息程序通过离线版本、两个客户端握手、拆包和来源检查。为避免切换用户桌面，本轮未执行会呼出真实搜索窗口的 Chrome 和 Edge 联测。见 artifacts/v1.157.0-browser-host.txt 和 artifacts/v1.157.0-browser-node.txt。windeployqt 提示 Cannot open C:/Users/，未包含 Qt 翻译包。
- ActionPanel-1.157.0-win-x64.zip 共 32,635,783 字节，SHA-256 为 916310447fa79d0e2e649eda76dfa781a280017d165ee87737ba1e29bf64a3d3。EXE SHA-256 为 1fda7e15671fd3862b6d916df1dd33c50474e08757097b2f8bb4c5f72b1b4f65。

### v1.157.0 公开发布核验

- 远端 main 和标签解引用到提交 03f7c93，发布页为 https://github.com/jettcck/ActionPanel/releases/tag/v1.157.0。
- ZIP 和 SHA256SUMS.txt 通过公开链接下载并逐字节比对，均与本地一致。包内 EXE 摘要及 CRC 通过。核验记录见 artifacts/v1.157.0-remote-verification.json。

## v1.158.0 面板循环翻页与空白按钮菜单开关

- 完整 CTest 7/7 通过，耗时 171.08 秒。离屏搜索专项 141 项通过，含初始化与清理。日志见 artifacts/v1.158.0-package.log 和 artifacts/v1.158.0-search-offscreen.txt。
- 完整 UI 测试 391 项通过、3 项跳过，见 artifacts/v1.158.0-full-ui.txt。新增 superSearchPanelNavigationOptions，分别以 100%、125%、150% 的缩放比例离屏验证。数据模块测试捕获 Explorer 参数并验证启动成功、失败以及运行时目标消失，不启动真实资源管理器。见 artifacts/v1.158.0-explorer-quiet.txt。未执行真实 Windows 搜索窗口、输入法切换和浏览器前台联测。
- 独立 ZIP 在清除 Qt 环境后启动，版本、PE 版本、配置创建、README、ALIGNMENT、CRC 与清单核对通过。记录见 artifacts/v1.158.0-package-smoke.json。本机 CTest 的 UI 超时设置为 360 秒。C、E 两个 NTFS 卷的普通文件移动回归通过。离屏缩放因子 1、1.25、1.5 的菜单、编辑和布局测试通过，见 artifacts/v1.158.0-scale-*.txt。词库与目录重新校验，见 artifacts/v1.158.0-lookup.json。Node 模拟浏览器权限、批量请求与撤销、拒绝授权、标签关闭和网址变化。独立包的本机消息程序通过离线版本、两个客户端握手、拆包和来源检查。为避免切换用户桌面，本轮未执行会呼出真实搜索窗口的 Chrome 和 Edge 联测。见 artifacts/v1.158.0-browser-host.txt 和 artifacts/v1.158.0-browser-node.txt。windeployqt 提示 Cannot open C:/Users/，未包含 Qt 翻译包。
- ActionPanel-1.158.0-win-x64.zip 共 32,637,381 字节，SHA-256 为 78388022d14856c54944f6c4f12a97b369d59757a913e9eb844d207d114e4ccf。EXE SHA-256 为 702dc8d8e1bc4129a235f6ce6fef8968ee1c45faf632faee7d335ee9fb79e534。

### v1.158.0 公开发布核验

- 远端 main 和标签解引用到提交 4b3fc49，发布页为 https://github.com/jettcck/ActionPanel/releases/tag/v1.158.0。
- ZIP 和 SHA256SUMS.txt 通过公开链接下载并逐字节比对，均与本地一致。包内 EXE 摘要及 CRC 通过。核验记录见 artifacts/v1.158.0-remote-verification.json。

## v1.159.0 动作触发按键与设置页记忆

- 完整 CTest 7/7 通过，耗时 245.42 秒。离屏搜索专项 143 项通过，含初始化与清理。日志见 artifacts/v1.159.0-package.log 和 artifacts/v1.159.0-search-offscreen.txt。
- 完整 UI 测试 393 项通过、3 项跳过，见 artifacts/v1.159.0-full-ui.txt。新增 superSearchPanelTriggerKeys、superSearchRememberSettingsPage，分别以 100%、125%、150% 的缩放比例离屏验证。数据模块测试捕获 Explorer 参数并验证启动成功、失败以及运行时目标消失，不启动真实资源管理器。见 artifacts/v1.159.0-explorer-quiet.txt。未执行真实 Windows 搜索窗口、输入法切换和浏览器前台联测。
- 独立 ZIP 在清除 Qt 环境后启动，版本、PE 版本、配置创建、README、ALIGNMENT、CRC 与清单核对通过。记录见 artifacts/v1.159.0-package-smoke.json。本机 CTest 的 UI 超时设置为 360 秒。C、E 两个 NTFS 卷的普通文件移动回归通过。离屏缩放因子 1、1.25、1.5 的菜单、编辑和布局测试通过，见 artifacts/v1.159.0-scale-*.txt。词库与目录重新校验，见 artifacts/v1.159.0-lookup.json。Node 模拟浏览器权限、批量请求与撤销、拒绝授权、标签关闭和网址变化。独立包的本机消息程序通过离线版本、两个客户端握手、拆包和来源检查。为避免切换用户桌面，本轮未执行会呼出真实搜索窗口的 Chrome 和 Edge 联测。见 artifacts/v1.159.0-browser-host.txt 和 artifacts/v1.159.0-browser-node.txt。windeployqt 提示 Cannot open C:/Users/，未包含 Qt 翻译包。
- ActionPanel-1.159.0-win-x64.zip 共 32,650,889 字节，SHA-256 为 24b410bfd6a133562345aa9661256e813bf83f3b06328a0eafd287dd66e9fa43。EXE SHA-256 为 c19102af8217f57ebc89cbec8fda663d7f935bb2be34331575f532c91150253e。

### v1.159.0 公开发布核验

- 远端 main 和标签解引用到提交 3c3549f，发布页为 https://github.com/jettcck/ActionPanel/releases/tag/v1.159.0。
- ZIP 和 SHA256SUMS.txt 通过公开链接下载并逐字节比对，均与本地一致。包内 EXE 摘要及 CRC 通过。核验记录见 artifacts/v1.159.0-remote-verification.json。

## v1.160.0 腰栏应用图标与托盘设置

- 完整 CTest 7/7 通过，耗时 185.65 秒。离屏搜索专项 145 项通过，含初始化与清理。日志见 artifacts/v1.160.0-package.log 和 artifacts/v1.160.0-search-offscreen.txt。
- 完整 UI 测试 395 项通过、3 项跳过，见 artifacts/v1.160.0-full-ui.txt。新增 superSearchContextProcessIcon、superSearchTraySettings，分别以 100%、125%、150% 的缩放比例离屏验证。数据模块测试捕获 Explorer 参数并验证启动成功、失败以及运行时目标消失，不启动真实资源管理器。见 artifacts/v1.160.0-explorer-quiet.txt。通知仅验证触发信号和次数，未实测 Windows 托盘、系统通知和多屏显示。未执行真实 Windows 搜索窗口、输入法切换和浏览器前台联测。
- 独立 ZIP 在清除 Qt 环境后启动，版本、PE 版本、配置创建、README、ALIGNMENT、CRC 与清单核对通过。记录见 artifacts/v1.160.0-package-smoke.json。本机 CTest 的 UI 超时设置为 360 秒。C、E 两个 NTFS 卷的普通文件移动回归通过。离屏缩放因子 1、1.25、1.5 的菜单、编辑和布局测试通过，见 artifacts/v1.160.0-scale-*.txt。词库与目录重新校验，见 artifacts/v1.160.0-lookup.json。Node 模拟浏览器权限、批量请求与撤销、拒绝授权、标签关闭和网址变化。独立包的本机消息程序通过离线版本、两个客户端握手、拆包和来源检查。为避免切换用户桌面，本轮未执行会呼出真实搜索窗口的 Chrome 和 Edge 联测。见 artifacts/v1.160.0-browser-host.txt 和 artifacts/v1.160.0-browser-node.txt。windeployqt 提示 Cannot open C:/Users/，未包含 Qt 翻译包。
- ActionPanel-1.160.0-win-x64.zip 共 32,655,658 字节，SHA-256 为 24aad8d76993350526fef4fb517923dd8be406dd8f3eb1a589fc490e3454842f。EXE SHA-256 为 b4c1888095a9cad50853bc5bbc3303dc1065f515340e4ceb1cb8105963443c4c。

### v1.160.0 公开发布核验

- 远端 main 和标签解引用到提交 df1e444，发布页为 https://github.com/jettcck/ActionPanel/releases/tag/v1.160.0。
- ZIP 和 SHA256SUMS.txt 通过公开链接下载并逐字节比对，均与本地一致。包内 EXE 摘要及 CRC 通过。核验记录见 artifacts/v1.160.0-remote-verification.json。

## v1.161.0 悬浮动作按钮与悬浮动作页

- 完整 CTest 7/7 通过，耗时 176.64 秒。离屏搜索专项 149 项通过，含初始化与清理。日志见 artifacts/v1.161.0-package.log 和 artifacts/v1.161.0-search-offscreen.txt。
- 完整 UI 测试 399 项通过、3 项跳过，见 artifacts/v1.161.0-full-ui.txt。新增 superSearchFloatPanelGestures、superSearchFloatLinkedPage、superSearchFloatTileInput、superSearchFloatStartup，分别以 100%、125%、150% 的缩放比例离屏验证。数据模块测试捕获 Explorer 参数并验证启动成功、失败以及运行时目标消失，不启动真实资源管理器。见 artifacts/v1.161.0-explorer-quiet.txt。悬浮交互使用离屏鼠标事件，单击执行仅使用等待步骤。未实测 Windows 物理鼠标、前台进程切换和多屏显示。未执行真实 Windows 搜索窗口、输入法切换和浏览器前台联测。
- 独立 ZIP 在清除 Qt 环境后启动，版本、PE 版本、配置创建、README、ALIGNMENT、CRC 与清单核对通过。记录见 artifacts/v1.161.0-package-smoke.json。本机 CTest 的 UI 超时设置为 360 秒。C、E 两个 NTFS 卷的普通文件移动回归通过。离屏缩放因子 1、1.25、1.5 的菜单、编辑和布局测试通过，见 artifacts/v1.161.0-scale-*.txt。词库与目录重新校验，见 artifacts/v1.161.0-lookup.json。Node 模拟浏览器权限、批量请求与撤销、拒绝授权、标签关闭和网址变化。独立包的本机消息程序通过离线版本、两个客户端握手、拆包和来源检查。为避免切换用户桌面，本轮未执行会呼出真实搜索窗口的 Chrome 和 Edge 联测。见 artifacts/v1.161.0-browser-host.txt 和 artifacts/v1.161.0-browser-node.txt。windeployqt 提示 Cannot open C:/Users/，未包含 Qt 翻译包。
- ActionPanel-1.161.0-win-x64.zip 共 32,670,072 字节，SHA-256 为 198c65ef2d6d358e5b3f96ebf16df47e22fabe9cbef7210b3f6f192c432fd1df。EXE SHA-256 为 6e321b045f1d8324de9a481580a4a8b0c8b9933f36b26130f3397f24374e1dc2。

### v1.161.0 公开发布核验

- 远端 main 和标签解引用到提交 c968ecb，发布页为 https://github.com/jettcck/ActionPanel/releases/tag/v1.161.0。
- ZIP 和 SHA256SUMS.txt 通过公开链接下载并逐字节比对，均与本地一致。包内 EXE 摘要及 CRC 通过。核验记录见 artifacts/v1.161.0-remote-verification.json。

## v1.162.0 悬浮按钮粘连与联动移动

- 完整 CTest 7/7 通过，耗时 188.62 秒。离屏搜索专项 151 项通过，含初始化与清理。日志见 artifacts/v1.162.0-package.log 和 artifacts/v1.162.0-search-offscreen.txt。
- 完整 UI 测试 401 项通过、3 项跳过，见 artifacts/v1.162.0-full-ui.txt。新增 superSearchFloatingGroups、superSearchFloatingPresentation，分别以 100%、125%、150% 的缩放比例离屏验证。数据模块测试捕获 Explorer 参数并验证启动成功、失败以及运行时目标消失，不启动真实资源管理器。见 artifacts/v1.162.0-explorer-quiet.txt。悬浮交互使用离屏鼠标事件，验证右 Shift 调试信号和参数、背景像素、分组保存与恢复。未实测 Windows 物理鼠标、前台进程切换和多屏显示。未执行真实 Windows 搜索窗口、输入法切换和浏览器前台联测。
- 独立 ZIP 在清除 Qt 环境后启动，版本、PE 版本、配置创建、README、ALIGNMENT、CRC 与清单核对通过。记录见 artifacts/v1.162.0-package-smoke.json。本机 CTest 的 UI 超时设置为 360 秒。C、E 两个 NTFS 卷的普通文件移动回归通过。离屏缩放因子 1、1.25、1.5 的菜单、编辑和布局测试通过，见 artifacts/v1.162.0-scale-*.txt。词库与目录重新校验，见 artifacts/v1.162.0-lookup.json。Node 模拟浏览器权限、批量请求与撤销、拒绝授权、标签关闭和网址变化。独立包的本机消息程序通过离线版本、两个客户端握手、拆包和来源检查。为避免切换用户桌面，本轮未执行会呼出真实搜索窗口的 Chrome 和 Edge 联测。见 artifacts/v1.162.0-browser-host.txt 和 artifacts/v1.162.0-browser-node.txt。windeployqt 提示 Cannot open C:/Users/，未包含 Qt 翻译包。
- ActionPanel-1.162.0-win-x64.zip 共 32,679,179 字节，SHA-256 为 6ca72b645b160fdf0f591d5dd8ba55bdb8a4999d359527895091c7bf93370763。EXE SHA-256 为 60ca80b7ec957020b762220f596f8a178903a232f83074cbb93148256eb27341。

### v1.162.0 公开发布核验

- 远端 main 和标签解引用到提交 139a342，发布页为 https://github.com/jettcck/ActionPanel/releases/tag/v1.162.0。
- ZIP 和 SHA256SUMS.txt 通过公开链接下载并逐字节比对，均与本地一致。包内 EXE 摘要及 CRC 通过。核验记录见 artifacts/v1.162.0-remote-verification.json。

## v1.163.0 组合动作历史版本与本地备份

- 完整 CTest 7/7 通过，耗时 197.64 秒。离屏搜索专项 156 项通过，含初始化与清理。日志见 artifacts/v1.163.0-package.log 和 artifacts/v1.163.0-search-offscreen.txt。
- 完整 UI 测试 406 项通过、3 项跳过，见 artifacts/v1.163.0-full-ui.txt。新增 superSearchDefinitionVersions、superSearchDefinitionFiles、superSearchDefinitionRetention、superSearchDefinitionSession、superSearchDefinitionAutosave，分别以 100%、125%、150% 的缩放比例离屏验证。数据模块测试捕获 Explorer 参数并验证启动成功、失败以及运行时目标消失，不启动真实资源管理器。见 artifacts/v1.163.0-explorer-quiet.txt。在临时目录验证手动与自动历史、文件导入导出、撤销、过期清理及超限拒绝。手动触发定时器信号验证变更去重，未等候真实一分钟。未实测 Windows 原生文件对话框。未执行真实 Windows 搜索窗口、输入法切换和浏览器前台联测。
- 独立 ZIP 在清除 Qt 环境后启动，版本、PE 版本、配置创建、README、ALIGNMENT、CRC 与清单核对通过。记录见 artifacts/v1.163.0-package-smoke.json。本机 CTest 的 UI 超时设置为 360 秒。C、E 两个 NTFS 卷的普通文件移动回归通过。离屏缩放因子 1、1.25、1.5 的菜单、编辑和布局测试通过，见 artifacts/v1.163.0-scale-*.txt。词库与目录重新校验，见 artifacts/v1.163.0-lookup.json。Node 模拟浏览器权限、批量请求与撤销、拒绝授权、标签关闭和网址变化。独立包的本机消息程序通过离线版本、两个客户端握手、拆包和来源检查。为避免切换用户桌面，本轮未执行会呼出真实搜索窗口的 Chrome 和 Edge 联测。见 artifacts/v1.163.0-browser-host.txt 和 artifacts/v1.163.0-browser-node.txt。windeployqt 提示 Cannot open C:/Users/，未包含 Qt 翻译包。
- ActionPanel-1.163.0-win-x64.zip 共 32,702,779 字节，SHA-256 为 9cb024b2f8986b4dad4d71eacb04d4c25a2438d2df35df09f567b80b87ce65b6。EXE SHA-256 为 8245991a11bce30eec97dd73b9a224ba57fd261bb62a8eda882a9c6919519d2c。

### v1.163.0 公开发布核验

- 远端 main 和标签解引用到提交 023adc4，发布页为 https://github.com/jettcck/ActionPanel/releases/tag/v1.163.0。
- ZIP 和 SHA256SUMS.txt 通过公开链接下载并逐字节比对，均与本地一致。包内 EXE 摘要及 CRC 通过。核验记录见 artifacts/v1.163.0-remote-verification.json。

## v1.164.0 组合动作工具箱与模块收藏夹

- 完整 CTest 7/7 通过，耗时 199.35 秒。离屏搜索专项 160 项通过，含初始化与清理。日志见 artifacts/v1.164.0-ctest-final.log、artifacts/v1.164.0-package.log 和 artifacts/v1.164.0-search-offscreen.txt。首次搜索专项中悬浮按钮右 Shift 调试信号未触发，见 artifacts/v1.164.0-search-initial.txt。改为同步投递按下和释放事件后，首次完整复测在释放前检查到线程模拟键状态未就绪，见 artifacts/v1.164.0-ui-shift.txt。独立重复 40 次通过。最终在发出唯一一次释放前最多尝试 5 次建立测试键状态，信号次数与参数断言保持不变。产品逻辑不变，重新构建 UI 测试并重跑完整 CTest、三档缩放、焦点及搜索专项。
- 完整 UI 测试 410 项通过、3 项跳过，见 artifacts/v1.164.0-full-ui.txt。新增 superSearchModuleCategories、superSearchModuleFavorites、superSearchModuleUsage、superSearchModuleAppend，分别以 100%、125%、150% 的缩放比例离屏验证。数据模块测试捕获 Explorer 参数并验证启动成功、失败以及运行时目标消失，不启动真实资源管理器。见 artifacts/v1.164.0-explorer-quiet.txt。工具箱离屏验证 80 个模块的分类、拼音查询、收藏偏好保存与失败回滚、子程序和分支的次数统计、双击追加和撤销。离屏截图使用 Windows 字体目录。帮助链接用测试拦截器验证等待模块的 URL，未实际打开外部网页。未执行真实 Windows 搜索窗口、输入法切换和浏览器前台联测。
- 独立 ZIP 在清除 Qt 环境后启动，版本、PE 版本、配置创建、README、ALIGNMENT、CRC 与清单核对通过。记录见 artifacts/v1.164.0-package-smoke.json。本机 CTest 的 UI 超时设置为 360 秒。C、E 两个 NTFS 卷的普通文件移动回归通过。离屏缩放因子 1、1.25、1.5 的菜单、编辑和布局测试通过，见 artifacts/v1.164.0-scale-*.txt。词库与目录重新校验，见 artifacts/v1.164.0-lookup.json。Node 模拟浏览器权限、批量请求与撤销、拒绝授权、标签关闭和网址变化。独立包的本机消息程序通过离线版本、两个客户端握手、拆包和来源检查。为避免切换用户桌面，本轮未执行会呼出真实搜索窗口的 Chrome 和 Edge 联测。见 artifacts/v1.164.0-browser-host.txt 和 artifacts/v1.164.0-browser-node.txt。windeployqt 提示 Cannot open C:/Users/，未包含 Qt 翻译包。
- ActionPanel-1.164.0-win-x64.zip 共 32,728,805 字节，SHA-256 为 b538ba07de75b730b3fe29e4caaf183d948be615d00bd8e107db7eff90509304。EXE SHA-256 为 166422835da52a3c393b28dc01086a8a67845a402b50b6492ee88bbe619ffe54。

### v1.164.0 公开发布核验

- 远端 main 和标签解引用到提交 eabc42d，发布页为 https://github.com/jettcck/ActionPanel/releases/tag/v1.164.0。
- ZIP 和 SHA256SUMS.txt 通过公开链接下载并逐字节比对，均与本地一致。包内 EXE 摘要及 CRC 通过。核验记录见 artifacts/v1.164.0-remote-verification.json。

## v1.165.0 单分支条件与组合动作保存

- 完整 CTest 7/7 通过，耗时 189.34 秒。离屏搜索专项 165 项通过，含初始化与清理。日志见 artifacts/v1.165.0-package.log 和 artifacts/v1.165.0-search-offscreen.txt。
- 完整 UI 测试 415 项通过、3 项跳过，见 artifacts/v1.165.0-full-ui.txt。新增 superSearchConditionalSteps、superSearchConditionDialog、superSearchDefinitionMenu、superSearchWorkflowSave、superSearchWorkflowSaveFailure，分别以 100%、125%、150% 的缩放比例离屏验证。数据模块测试捕获 Explorer 参数并验证启动成功、失败以及运行时目标消失，不启动真实资源管理器。见 artifacts/v1.165.0-explorer-quiet.txt。单分支执行和读写见 artifacts/v1.165.0-branches.txt。编辑器专项初次在关闭菜单后未触发 Ctrl+I，测试恢复窗口焦点后确认选中行再发送按键，复测见 artifacts/v1.165.0-editor.txt。另测写入失败、自动保存后取消和其他动作隔离。离屏截图使用系统字体目录，帮助链接由测试程序截获。未执行真实 Windows 搜索窗口、输入法切换和浏览器前台联测。
- 独立 ZIP 在清除 Qt 环境后启动，版本、PE 版本、配置创建、README、ALIGNMENT、CRC 与清单核对通过。记录见 artifacts/v1.165.0-package-smoke.json。本机 CTest 的 UI 超时设置为 360 秒。C、E 两个 NTFS 卷的普通文件移动回归通过。离屏缩放因子 1、1.25、1.5 的菜单、编辑和布局测试通过，见 artifacts/v1.165.0-scale-*.txt。词库与目录重新校验，见 artifacts/v1.165.0-lookup.json。Node 模拟浏览器权限、批量请求与撤销、拒绝授权、标签关闭和网址变化。独立包的本机消息程序通过离线版本、两个客户端握手、拆包和来源检查。为避免切换用户桌面，本轮未执行会呼出真实搜索窗口的 Chrome 和 Edge 联测。见 artifacts/v1.165.0-browser-host.txt 和 artifacts/v1.165.0-browser-node.txt。windeployqt 提示 Cannot open C:/Users/，未包含 Qt 翻译包。
- ActionPanel-1.165.0-win-x64.zip 共 32,740,535 字节，SHA-256 为 384b12a332ca7244af44ddd63de1866e7e50c137335c19c3e4005e7166cd70a5。EXE SHA-256 为 def409b4c84d6dd063804c6b7f840d7977d1ae357b0796080acb940689a1afcc。

### v1.165.0 公开发布核验

- 远端 main 和标签解引用到提交 4e76ff4，发布页为 https://github.com/jettcck/ActionPanel/releases/tag/v1.165.0。
- ZIP 和 SHA256SUMS.txt 通过公开链接下载并逐字节比对，均与本地一致。包内 EXE 摘要及 CRC 通过。核验记录见 artifacts/v1.165.0-remote-verification.json。

## v1.166.0 模板动作与步骤行编辑

- 完整 CTest 7/7 通过，耗时 187.74 秒。离屏搜索专项 167 项通过，含初始化与清理。日志见 artifacts/v1.166.0-package.log 和 artifacts/v1.166.0-search-offscreen.txt。
- 完整 UI 测试 417 项通过、3 项跳过，见 artifacts/v1.166.0-full-ui.txt。新增 superSearchActionTemplate、superSearchStepRowTools，分别以 100%、125%、150% 的缩放比例离屏验证。数据模块测试捕获 Explorer 参数并验证启动成功、失败以及运行时目标消失，不启动真实资源管理器。见 artifacts/v1.166.0-explorer-quiet.txt。模板匹配、嵌套依赖、独立副本和同名顺序见 artifacts/v1.166.0-templates.txt。编辑器和面板新建入口、步骤列表行内编辑删除、双击保护及操作撤销见 artifacts/v1.166.0-rows.txt。另用系统字体目录检查离屏截图。未执行真实 Windows 搜索窗口、输入法切换和浏览器前台联测。
- 独立 ZIP 在清除 Qt 环境后启动，版本、PE 版本、配置创建、README、ALIGNMENT、CRC 与清单核对通过。记录见 artifacts/v1.166.0-package-smoke.json。本机 CTest 的 UI 超时设置为 360 秒。C、E 两个 NTFS 卷的普通文件移动回归通过。离屏缩放因子 1、1.25、1.5 的菜单、编辑和布局测试通过，见 artifacts/v1.166.0-scale-*.txt。词库与目录重新校验，见 artifacts/v1.166.0-lookup.json。Node 模拟浏览器权限、批量请求与撤销、拒绝授权、标签关闭和网址变化。独立包的本机消息程序通过离线版本、两个客户端握手、拆包和来源检查。为避免切换用户桌面，本轮未执行会呼出真实搜索窗口的 Chrome 和 Edge 联测。见 artifacts/v1.166.0-browser-host.txt 和 artifacts/v1.166.0-browser-node.txt。windeployqt 提示 Cannot open C:/Users/，未包含 Qt 翻译包。
- ActionPanel-1.166.0-win-x64.zip 共 32,746,026 字节，SHA-256 为 73a710e535ea6c8a221c510fd665acf2f2c1c15a87af3f10b64e01ac6752cfa1。EXE SHA-256 为 98f0b77ef68c939c8f53a429448bc49a917a599deeb07d0462d37414ffdf5d28。

### v1.166.0 公开发布核验

- 远端 main 和标签解引用到提交 982bc19，发布页为 https://github.com/jettcck/ActionPanel/releases/tag/v1.166.0。
- ZIP 和 SHA256SUMS.txt 通过公开链接下载并逐字节比对，均与本地一致。包内 EXE 摘要及 CRC 通过。核验记录见 artifacts/v1.166.0-remote-verification.json。

## v1.167.0 动作内子程序导航与删除

- 完整 CTest 7/7 通过，耗时 186.55 秒。离屏搜索专项 169 项通过，含初始化与清理。日志见 artifacts/v1.167.0-package.log 和 artifacts/v1.167.0-search-offscreen.txt。
- 完整 UI 测试 419 项通过、3 项跳过，见 artifacts/v1.167.0-full-ui.txt。新增 superSearchSubprogramNavigation、superSearchSubprogramRemoval，分别以 100%、125%、150% 的缩放比例离屏验证。数据模块测试捕获 Explorer 参数并验证启动成功、失败以及运行时目标消失，不启动真实资源管理器。见 artifacts/v1.167.0-explorer-quiet.txt。子程序列表、调用步骤导航、编辑、删除确认、引用检查、取消和撤销见 artifacts/v1.167.0-subprograms.txt。另用系统字体目录检查离屏截图。未执行真实 Windows 搜索窗口、输入法切换和浏览器前台联测。
- 独立 ZIP 在清除 Qt 环境后启动，版本、PE 版本、配置创建、README、ALIGNMENT、CRC 与清单核对通过。记录见 artifacts/v1.167.0-package-smoke.json。本机 CTest 的 UI 超时设置为 360 秒。C、E 两个 NTFS 卷的普通文件移动回归通过。离屏缩放因子 1、1.25、1.5 的菜单、编辑和布局测试通过，见 artifacts/v1.167.0-scale-*.txt。词库与目录重新校验，见 artifacts/v1.167.0-lookup.json。Node 模拟浏览器权限、批量请求与撤销、拒绝授权、标签关闭和网址变化。独立包的本机消息程序通过离线版本、两个客户端握手、拆包和来源检查。为避免切换用户桌面，本轮未执行会呼出真实搜索窗口的 Chrome 和 Edge 联测。见 artifacts/v1.167.0-browser-host.txt 和 artifacts/v1.167.0-browser-node.txt。windeployqt 提示 Cannot open C:/Users/，未包含 Qt 翻译包。
- ActionPanel-1.167.0-win-x64.zip 共 32,750,635 字节，SHA-256 为 d6e93a8fe3e379514c1f2449227cf6cfb1ee47133672b9a6fe1701d87eb64b08。EXE SHA-256 为 019c5485d3d915cc690d698b56be557e5d19873e95ed82b881e5979273af6018。

### v1.167.0 公开发布核验

- 远端 main 和标签解引用到提交 fd1f4c4，发布页为 https://github.com/jettcck/ActionPanel/releases/tag/v1.167.0。
- ZIP 和 SHA256SUMS.txt 通过公开链接下载并逐字节比对，均与本地一致。包内 EXE 摘要及 CRC 通过。核验记录见 artifacts/v1.167.0-remote-verification.json。

## v1.168.0 变量行编辑与用途图标

- 完整 CTest 7/7 通过，耗时 205.64 秒。离屏搜索专项 171 项通过，含初始化与清理。日志见 artifacts/v1.168.0-package.log 和 artifacts/v1.168.0-search-offscreen.txt。
- 完整 UI 测试 421 项通过、3 项跳过，见 artifacts/v1.168.0-full-ui.txt。新增 superSearchVariableRowTools、superSearchVariableFilteredRemoval，分别以 100%、125%、150% 的缩放比例离屏验证。数据模块测试捕获 Explorer 参数并验证启动成功、失败以及运行时目标消失，不启动真实资源管理器。见 artifacts/v1.168.0-explorer-quiet.txt。变量行工具、改名引用更新、跨行松开、列表刷新、筛选和按作用域撤销见 artifacts/v1.168.0-variables.txt。另用系统字体目录检查离屏截图。未执行真实 Windows 搜索窗口、输入法切换和浏览器前台联测。
- 独立 ZIP 在清除 Qt 环境后启动，版本、PE 版本、配置创建、README、ALIGNMENT、CRC 与清单核对通过。记录见 artifacts/v1.168.0-package-smoke.json。本机 CTest 的 UI 超时设置为 360 秒。C、E 两个 NTFS 卷的普通文件移动回归通过。离屏缩放因子 1、1.25、1.5 的菜单、编辑和布局测试通过，见 artifacts/v1.168.0-scale-*.txt。词库与目录重新校验，见 artifacts/v1.168.0-lookup.json。Node 模拟浏览器权限、批量请求与撤销、拒绝授权、标签关闭和网址变化。独立包的本机消息程序通过离线版本、两个客户端握手、拆包和来源检查。为避免切换用户桌面，本轮未执行会呼出真实搜索窗口的 Chrome 和 Edge 联测。见 artifacts/v1.168.0-browser-host.txt 和 artifacts/v1.168.0-browser-node.txt。windeployqt 提示 Cannot open C:/Users/，未包含 Qt 翻译包。
- ActionPanel-1.168.0-win-x64.zip 共 32,754,571 字节，SHA-256 为 9786df70bcb91d4baa588ac9800153da341e9de71b5bc32817b5db7c70e695dc。EXE SHA-256 为 c23fd842021bf559194b05c4d7f3b91ef56d94ca6f078f7eea551d874f8a247f。

### v1.168.0 公开发布核验

- 远端 main 和标签解引用到提交 9a8abe0，发布页为 https://github.com/jettcck/ActionPanel/releases/tag/v1.168.0。
- ZIP 和 SHA256SUMS.txt 通过公开链接下载并逐字节比对，均与本地一致。包内 EXE 摘要及 CRC 通过。核验记录见 artifacts/v1.168.0-remote-verification.json。

## v1.169.0 布尔判断表达式助手

- 完整 CTest 7/7 通过，耗时 202.22 秒。离屏搜索专项 174 项通过，含初始化与清理。日志见 artifacts/v1.169.0-package.log 和 artifacts/v1.169.0-search-offscreen.txt。
- 完整 UI 测试 424 项通过、3 项跳过，见 artifacts/v1.169.0-full-ui.txt。新增 superSearchConditionGenerate、superSearchConditionInsert、superSearchConditionScope，分别以 100%、125%、150% 的缩放比例离屏验证。数据模块测试捕获 Explorer 参数并验证启动成功、失败以及运行时目标消失，不启动真实资源管理器。见 artifacts/v1.169.0-explorer-quiet.txt。条件助手生成、插入、选区取反、取消、子程序变量隔离和撤销见 artifacts/v1.169.0-helper.txt。生成公式执行与无效输入校验见 artifacts/v1.169.0-expressions.txt。另用系统字体目录检查离屏截图。未执行真实 Windows 搜索窗口、输入法切换和浏览器前台联测。
- 独立 ZIP 在清除 Qt 环境后启动，版本、PE 版本、配置创建、README、ALIGNMENT、CRC 与清单核对通过。记录见 artifacts/v1.169.0-package-smoke.json。本机 CTest 的 UI 超时设置为 360 秒。C、E 两个 NTFS 卷的普通文件移动回归通过。离屏缩放因子 1、1.25、1.5 的菜单、编辑和布局测试通过，见 artifacts/v1.169.0-scale-*.txt。词库与目录重新校验，见 artifacts/v1.169.0-lookup.json。Node 模拟浏览器权限、批量请求与撤销、拒绝授权、标签关闭和网址变化。独立包的本机消息程序通过离线版本、两个客户端握手、拆包和来源检查。为避免切换用户桌面，本轮未执行会呼出真实搜索窗口的 Chrome 和 Edge 联测。见 artifacts/v1.169.0-browser-host.txt 和 artifacts/v1.169.0-browser-node.txt。windeployqt 提示 Cannot open C:/Users/，未包含 Qt 翻译包。
- ActionPanel-1.169.0-win-x64.zip 共 32,780,011 字节，SHA-256 为 e38920ab97d1640249b156b327c66528c0b18931821719abc1821fff125f4d06。EXE SHA-256 为 ee860975deb9411037a002f9c78084aa02332df4e038d0b9d03e1723a6ef3d13。

### v1.169.0 公开发布核验

- 远端 main 和标签解引用到提交 d1b18db，发布页为 https://github.com/jettcck/ActionPanel/releases/tag/v1.169.0。
- ZIP 和 SHA256SUMS.txt 通过公开链接下载并逐字节比对，均与本地一致。包内 EXE 摘要及 CRC 通过。核验记录见 artifacts/v1.169.0-remote-verification.json。

## v1.170.0 重复步骤参数与计数输出

- 完整 CTest 7/7 通过，耗时 204.82 秒。离屏搜索专项 177 项通过，含初始化与清理。日志见 artifacts/v1.170.0-package.log 和 artifacts/v1.170.0-search-offscreen.txt。
- 完整 UI 测试 427 项通过、3 项跳过，见 artifacts/v1.170.0-full-ui.txt。新增 superSearchRepeatParameters、superSearchRepeatBindings、superSearchRepeatValidation，分别以 100%、125%、150% 的缩放比例离屏验证。数据模块测试捕获 Explorer 参数并验证启动成功、失败以及运行时目标消失，不启动真实资源管理器。见 artifacts/v1.170.0-explorer-quiet.txt。重复参数窗口、计数输出、子程序变量隔离、取消和撤销见 artifacts/v1.170.0-repeat.txt。循环中止、零次、无限循环取消和延迟见 artifacts/v1.170.0-loops.txt。另用系统字体目录检查离屏截图。未执行真实 Windows 搜索窗口、输入法切换和浏览器前台联测。
- 独立 ZIP 在清除 Qt 环境后启动，版本、PE 版本、配置创建、README、ALIGNMENT、CRC 与清单核对通过。记录见 artifacts/v1.170.0-package-smoke.json。本机 CTest 的 UI 超时设置为 360 秒。C、E 两个 NTFS 卷的普通文件移动回归通过。离屏缩放因子 1、1.25、1.5 的菜单、编辑和布局测试通过，见 artifacts/v1.170.0-scale-*.txt。词库与目录重新校验，见 artifacts/v1.170.0-lookup.json。Node 模拟浏览器权限、批量请求与撤销、拒绝授权、标签关闭和网址变化。独立包的本机消息程序通过离线版本、两个客户端握手、拆包和来源检查。为避免切换用户桌面，本轮未执行会呼出真实搜索窗口的 Chrome 和 Edge 联测。见 artifacts/v1.170.0-browser-host.txt 和 artifacts/v1.170.0-browser-node.txt。windeployqt 提示 Cannot open C:/Users/，未包含 Qt 翻译包。
- ActionPanel-1.170.0-win-x64.zip 共 32,787,791 字节，SHA-256 为 1857df2fba08021871f346ddcd258e799e9489a3e694d30c6a577a7a24fbdb77。EXE SHA-256 为 06521e087177a43613bb920b559da3546961b0c95c27025422126439d01266f9。

### v1.170.0 公开发布核验

- 远端 main 和标签解引用到提交 61153cc，发布页为 https://github.com/jettcck/ActionPanel/releases/tag/v1.170.0。
- ZIP 和 SHA256SUMS.txt 通过公开链接下载并逐字节比对，均与本地一致。包内 EXE 摘要及 CRC 通过。核验记录见 artifacts/v1.170.0-remote-verification.json。

## v1.171.0 每个步骤的列表输入与双输出

- 完整 CTest 7/7 通过，耗时 203.87 秒。离屏搜索专项 180 项通过，含初始化与清理。日志见 artifacts/v1.171.0-package.log 和 artifacts/v1.171.0-search-offscreen.txt。
- 完整 UI 测试 430 项通过、3 项跳过，见 artifacts/v1.171.0-full-ui.txt。新增 superSearchEachParameters、superSearchEachListInput、superSearchEachScope，分别以 100%、125%、150% 的缩放比例离屏验证。数据模块测试捕获 Explorer 参数并验证启动成功、失败以及运行时目标消失，不启动真实资源管理器。见 artifacts/v1.171.0-explorer-quiet.txt。每个步骤参数、项与计数输出、列表变量、表达式与 JSON 输入、取消和撤销见 artifacts/v1.171.0-each.txt。列表顺序执行、子程序、循环中止和延迟见 artifacts/v1.171.0-loops.txt。另用系统字体目录检查离屏截图。未执行真实 Windows 搜索窗口、输入法切换和浏览器前台联测。
- 独立 ZIP 在清除 Qt 环境后启动，版本、PE 版本、配置创建、README、ALIGNMENT、CRC 与清单核对通过。记录见 artifacts/v1.171.0-package-smoke.json。本机 CTest 的 UI 超时设置为 360 秒。C、E 两个 NTFS 卷的普通文件移动回归通过。离屏缩放因子 1、1.25、1.5 的菜单、编辑和布局测试通过，见 artifacts/v1.171.0-scale-*.txt。词库与目录重新校验，见 artifacts/v1.171.0-lookup.json。Node 模拟浏览器权限、批量请求与撤销、拒绝授权、标签关闭和网址变化。独立包的本机消息程序通过离线版本、两个客户端握手、拆包和来源检查。为避免切换用户桌面，本轮未执行会呼出真实搜索窗口的 Chrome 和 Edge 联测。见 artifacts/v1.171.0-browser-host.txt 和 artifacts/v1.171.0-browser-node.txt。windeployqt 提示 Cannot open C:/Users/，未包含 Qt 翻译包。
- ActionPanel-1.171.0-win-x64.zip 共 32,793,252 字节，SHA-256 为 c1f052a837e0cf3118a38fd711c87ac971bbf426f2773fae78fb12699db55903。EXE SHA-256 为 bbbc520fe11f9d55a7d61709cc559395b78df0a765f99f62efc35dbc0299bca5。

### v1.171.0 公开发布核验

- 远端 main 和标签解引用到提交 21d57e9，发布页为 https://github.com/jettcck/ActionPanel/releases/tag/v1.171.0。
- ZIP 和 SHA256SUMS.txt 通过公开链接下载并逐字节比对，均与本地一致。包内 EXE 摘要及 CRC 通过。核验记录见 artifacts/v1.171.0-remote-verification.json。

## v1.172.0 跳出循环、跳过后续步骤与停止

- 完整 CTest 7/7 通过，耗时 214.86 秒。离屏搜索专项 183 项通过，含初始化与清理。日志见 artifacts/v1.172.0-package.log 和 artifacts/v1.172.0-search-offscreen.txt。
- 完整 UI 测试 433 项通过、3 项跳过，见 artifacts/v1.172.0-full-ui.txt。新增 superSearchFlowControl、superSearchStopValue、superSearchStopScope，分别以 100%、125%、150% 的缩放比例离屏验证。数据模块测试捕获 Explorer 参数并验证启动成功、失败以及运行时目标消失，不启动真实资源管理器。见 artifacts/v1.172.0-explorer-quiet.txt。跳出循环、跳过后续步骤、停止与返回值、作用域、取消和撤销见 artifacts/v1.172.0-flow-ui.txt。修复重做后参数窗口未打开时测试回调残留的问题，连续运行停止与子程序参数用例通过。多层循环、错误状态与延迟见 artifacts/v1.172.0-flow.txt。另用系统字体目录检查离屏截图。未执行真实 Windows 搜索窗口、输入法切换和浏览器前台联测。
- 独立 ZIP 在清除 Qt 环境后启动，版本、PE 版本、配置创建、README、ALIGNMENT、CRC 与清单核对通过。记录见 artifacts/v1.172.0-package-smoke.json。本机 CTest 的 UI 超时设置为 360 秒。C、E 两个 NTFS 卷的普通文件移动回归通过。离屏缩放因子 1、1.25、1.5 的菜单、编辑和布局测试通过，见 artifacts/v1.172.0-scale-*.txt。词库与目录重新校验，见 artifacts/v1.172.0-lookup.json。Node 模拟浏览器权限、批量请求与撤销、拒绝授权、标签关闭和网址变化。独立包的本机消息程序通过离线版本、两个客户端握手、拆包和来源检查。为避免切换用户桌面，本轮未执行会呼出真实搜索窗口的 Chrome 和 Edge 联测。见 artifacts/v1.172.0-browser-host.txt 和 artifacts/v1.172.0-browser-node.txt。windeployqt 提示 Cannot open C:/Users/，未包含 Qt 翻译包。
- ActionPanel-1.172.0-win-x64.zip 共 32,798,682 字节，SHA-256 为 9cdb09d7dd49f8d026c229b3034741adfa5d5335180a3865720ba872413232df。EXE SHA-256 为 ebf6c40dd2eb01b1f1b347747f26d62666849991a9b0e68719d6d591c284a107。

### v1.172.0 公开发布核验

- 远端 main 和标签解引用到提交 62106cd，发布页为 https://github.com/jettcck/ActionPanel/releases/tag/v1.172.0。
- ZIP 和 SHA256SUMS.txt 通过公开链接下载并逐字节比对，均与本地一致。包内 EXE 摘要及 CRC 通过。核验记录见 artifacts/v1.172.0-remote-verification.json。

## v1.173.0 赋值窗口与失败处理

- 完整 CTest 7/7 通过，耗时 195.18 秒。离屏搜索专项 186 项通过，含初始化与清理。日志见 artifacts/v1.173.0-package.log 和 artifacts/v1.173.0-search-offscreen.txt。
- 完整 UI 测试 436 项通过、3 项跳过，见 artifacts/v1.173.0-full-ui.txt。新增 superSearchAssignmentDialog、superSearchAssignmentInput、superSearchAssignmentScope，分别以 100%、125%、150% 的缩放比例离屏验证。数据模块测试捕获 Explorer 参数并验证启动成功、失败以及运行时目标消失，不启动真实资源管理器。见 artifacts/v1.173.0-explorer-quiet.txt。赋值窗口、输入着色、变量筛选与创建、作用域、取消和撤销见 artifacts/v1.173.0-assign-ui.txt。类型转换、集合复制、失败保留原值、状态输出回滚和重命名见 artifacts/v1.173.0-assign.txt。另用系统字体目录检查 100% 和 150% 离屏截图。未执行真实 Windows 搜索窗口、输入法切换和浏览器前台联测。
- 独立 ZIP 在清除 Qt 环境后启动，版本、PE 版本、配置创建、README、ALIGNMENT、CRC 与清单核对通过。记录见 artifacts/v1.173.0-package-smoke.json。本机 CTest 的 UI 超时设置为 360 秒。C、E 两个 NTFS 卷的普通文件移动回归通过。离屏缩放因子 1、1.25、1.5 的菜单、编辑和布局测试通过，见 artifacts/v1.173.0-scale-*.txt。词库与目录重新校验，见 artifacts/v1.173.0-lookup.json。Node 模拟浏览器权限、批量请求与撤销、拒绝授权、标签关闭和网址变化。独立包的本机消息程序通过离线版本、两个客户端握手、拆包和来源检查。为避免切换用户桌面，本轮未执行会呼出真实搜索窗口的 Chrome 和 Edge 联测。见 artifacts/v1.173.0-browser-host.txt 和 artifacts/v1.173.0-browser-node.txt。windeployqt 提示 Cannot open C:/Users/，未包含 Qt 翻译包。
- ActionPanel-1.173.0-win-x64.zip 共 32,812,589 字节，SHA-256 为 49d208554bd2b00882215f7d5f2e94b7e01a5f6a168588b34dbf08cd49db459b。EXE SHA-256 为 64ace52c11c20f1d2e4d2ad9513f4c0583009ef1889f3815299992839cd69e60。

### v1.173.0 公开发布核验

- 远端 main 和标签解引用到提交 d793573，发布页为 https://github.com/jettcck/ActionPanel/releases/tag/v1.173.0。
- ZIP 和 SHA256SUMS.txt 通过公开链接下载并逐字节比对，均与本地一致。包内 EXE 摘要及 CRC 通过。核验记录见 artifacts/v1.173.0-remote-verification.json。

## v1.174.0 每个步骤的多线程与独立上下文

- 完整 CTest 7/7 通过，耗时 190.18 秒。离屏搜索专项 187 项通过，含初始化与清理。测试日志存放在工程目录外，文件名为 v1.174.0-package.log 和 v1.174.0-search-offscreen.txt。
- 完整 UI 测试 437 项通过、3 项跳过。六个专项用例验证共享及独立变量、集合修改和重新赋值、嵌套循环状态恢复、子程序返回、本地 HTTP 请求重叠、进度回收、取消和重新启动。 100%、125%、150% 离屏缩放验证“每个”的多线程选项、作用域、双输出校验与撤销。日志见 v1.174.0-Workflow-threaded.log 和 v1.174.0-threaded-ui-*.txt。跳过仅用于子进程的用例、交互式热键及真实资源管理器窗口。
- 清除 Qt 环境后隐藏启动独立 ZIP，核对版本、PE 版本、配置创建、文档、CRC 与清单。通过跨卷文件移动、词库、手册、Node 模拟扩展和本机消息握手测试。浏览器前台联测未执行。未打包 Qt 翻译文件。
- ActionPanel-1.174.0-win-x64.zip 共 32,827,361 字节，SHA-256 为 4dfbd0ac0c48cb2e98e0726c1253947e965f76e9558fa68aa3c6d11a601e254d。EXE SHA-256 为 f921fbea5fb0c4afff3fb4e752631cf36c1e2c8cb589bf8b6dff2b70f410d594。

### v1.174.0 公开发布核验

- 远端 main 和标签解引用到提交 a781ec3，发布页为 https://github.com/jettcck/ActionPanel/releases/tag/v1.174.0。
- ZIP 和 SHA256SUMS.txt 经公开链接下载，与本地逐字节一致。包内 EXE 摘要及 CRC 通过。记录见外置 v1.174.0-remote-verification.json。

## v1.175.0 步骤组参数与 WaitAny

- 完整 CTest 7/7 通过，耗时 178.02 秒。离屏搜索专项 189 项通过，含初始化与清理。外置日志为 v1.175.0-package.log 和 v1.175.0-search-offscreen.txt。
- 完整 UI 测试 439 项通过、3 项跳过。在 100%、125%、150% 缩放下验证步骤组参数、两个输出框的对齐、作用域、撤销与网络取消。工作流专项 21 项、网络模块专项 5 项通过，覆盖直接子组、条件、循环、子程序、结果输出、并行 HTTP、WaitAny 嵌套与后台写入、取消、重新启动及 SSE 和 WebSocket 收尾。日志见 v1.175.0-group-ui-*.txt、v1.175.0-Workflow-group.log 及 v1.175.0-DataModule-parallel.log。跳过仅用于子进程的用例、交互式热键及真实资源管理器窗口。
- 清除 Qt 环境后隐藏启动独立 ZIP，核对版本、PE 版本、配置创建、文档、CRC 与清单。通过跨卷文件移动、词库、手册、Node 模拟扩展和本机消息握手测试。浏览器前台联测与原版同屏比对未执行。未打包 Qt 翻译文件。
- ActionPanel-1.175.0-win-x64.zip 共 32,822,472 字节，SHA-256 为 97133ee5bd71cd18a4747caf314c31d942b442264551ac86d3be38d9ccdd78e1。EXE SHA-256 为 0ad937b1526862e929720964fa7ddc2900ce2c0ad958e67acba250ebd02fb689。

### v1.175.0 公开发布核验

- 远端 main 和标签解引用到提交 cd8b286，发布页为 https://github.com/jettcck/ActionPanel/releases/tag/v1.175.0。
- ZIP 和 SHA256SUMS.txt 经公开链接下载，与本地逐字节一致。包内 EXE 摘要及 CRC 通过。记录见外置 v1.175.0-remote-verification.json。

## v1.176.0 运行子程序的参数与成功状态

- 完整 CTest 7/7 通过，耗时 188.00 秒。离屏搜索专项 192 项通过，含初始化与清理。外置日志为 v1.176.0-package.log 和 v1.176.0-search-offscreen.txt。
- 完整 UI 测试 442 项通过、3 项跳过。在 100%、125%、150% 缩放下，运行子程序及相关窗口专项各 13 项通过，覆盖多行输入、变量选择、参数说明、失效映射、目标切换、作用域、旧名称搜索与撤销。工作流专项 18 项通过，覆盖输入、初始化、返回值转换、状态输出、调用边界、调试、取消和异步错误。见 v1.176.0-call-ui-*.txt 和 v1.176.0-Workflow-call.log。跳过仅用于子进程的用例、交互式热键及真实资源管理器窗口。
- 清除 Qt 环境后隐藏启动独立 ZIP，核对版本、PE 版本、配置创建、文档、CRC 与清单。通过跨卷文件移动、词库、手册、Node 模拟扩展和本机消息握手测试。浏览器前台联测与原版同屏比对未执行。未打包 Qt 翻译文件。
- ActionPanel-1.176.0-win-x64.zip 共 32,838,748 字节，SHA-256 为 ce2432afd0dda1c981fabebeb36c12673fd9d74620ec097529caca8283405c7b。EXE SHA-256 为 d960a8beda47696344a3ef2f87d19ada430e1cb6fb01cbcdcb0473c28765c43e。

### v1.176.0 公开发布核验

- 远端 main 和标签解引用到提交 bfa2c6d，发布页为 https://github.com/jettcck/ActionPanel/releases/tag/v1.176.0。
- ZIP 和 SHA256SUMS.txt 经公开链接下载，与本地逐字节一致。包内 EXE 摘要及 CRC 通过。记录见外置 v1.176.0-remote-verification.json。

## v1.177.0 子程序共享列表与词典

- 完整 CTest 7/7 通过，耗时 178.63 秒。离屏搜索专项 193 项通过，含初始化与清理。外置日志为 v1.177.0-package.log 和 v1.177.0-search-offscreen.txt。
- 完整 UI 测试 443 项通过、3 项跳过。三档缩放下子程序窗口相关专项各 14 项通过，覆盖集合提示、变量与表达式绑定、保存和撤销。工作流专项 20 项通过，覆盖参数别名、同值不同对象、嵌套、赋值复制、投影、输出转换失败、调试、状态保存、并行与后台分支。见 v1.177.0-collections-ui-*.txt 和 v1.177.0-Workflow-collections.log。跳过仅用于子进程的用例、交互式热键及真实资源管理器窗口。
- 清除 Qt 环境后隐藏启动独立 ZIP，核对版本、PE 版本、配置创建、文档、CRC 与清单。通过跨卷文件移动、词库、手册、Node 模拟扩展和本机消息握手测试。浏览器前台联测与原版同屏比对未执行。未打包 Qt 翻译文件。
- ActionPanel-1.177.0-win-x64.zip 共 32,842,155 字节，SHA-256 为 e459d6f4413ae2b0715b8ccb1a51b71c0fdf0f4dae416e73dda69559ace1befb。EXE SHA-256 为 340562cb7ce9cc639046d23dc7f82502f33d3b77b480f1532b20e0c24d351a53。

### v1.177.0 公开发布核验

- 远端 main 和标签解引用到提交 67b59b2，发布页为 https://github.com/jettcck/ActionPanel/releases/tag/v1.177.0。
- ZIP 和 SHA256SUMS.txt 经公开链接下载，与本地逐字节一致。包内 EXE 摘要及 CRC 通过。记录见外置 v1.177.0-remote-verification.json。

## v1.178.0 本地公共子程序与跨动作调用

- 完整 CTest 7/7 通过，耗时 183.64 秒。离屏搜索专项 197 项通过，含初始化与清理。外置日志为 v1.178.0-package.log 和 v1.178.0-search-offscreen.txt。
- 完整 UI 测试 447 项通过、3 项跳过。公共库相关的界面专项在 100%、125%、150% 缩放下各 22 项通过，覆盖拖入、折叠高亮、参数改名、多个动作实际执行、取消和历史恢复。工作流专项 15 项、剪贴板专项 3 项通过，覆盖递归、重名、停用、跨配置传输、依赖替换和历史快照。见 v1.178.0-public-ui-*.txt、v1.178.0-Workflow-public.log 和 v1.178.0-Clipboard-public.log。跳过仅用于子进程的用例、交互式热键及真实资源管理器窗口。
- 清除 Qt 环境后隐藏启动独立 ZIP，核对版本、PE 版本、配置创建、文档、CRC 与清单。通过跨卷文件移动、词库、手册、Node 模拟扩展和本机消息握手测试。浏览器前台联测与原版同屏比对未执行。未打包 Qt 翻译文件。
- ActionPanel-1.178.0-win-x64.zip 共 32,868,760 字节，SHA-256 为 15a42d9582555c73e493664d3a3ccaf8b72e0aefac23ce56efa2e95ddbf86e7a。EXE SHA-256 为 abdb56b4065c25bac89183c608c593fda78872e171a5464cc16cd9d20b2908c2。

### v1.178.0 公开发布核验

- 远端 main 和标签解引用到提交 a07b186，发布页为 https://github.com/jettcck/ActionPanel/releases/tag/v1.178.0。
- ZIP 和 SHA256SUMS.txt 经公开链接下载，与本地逐字节一致。包内 EXE 摘要及 CRC 通过。记录见外置 v1.178.0-remote-verification.json。

## v1.179.0 网络共享子程序查询与参数预览

- 完整 CTest 7/7 通过，耗时 182.81 秒。离屏搜索专项 201 项通过，含初始化与清理。外置日志为 v1.179.0-package.log 和 v1.179.0-search-offscreen.txt。
- 完整 UI 测试 452 项通过、3 项跳过。共享子程序相关的界面专项在 100%、125%、150% 下各 20 项通过。实站在 100% 和 150% 下各 3 项通过，核对“文本”首屏 25 项、翻页、直达详情、4 个输入和 1 个输出，以及缩窄窗口时的行高。见 v1.179.0-shared-ui-*.txt 和 v1.179.0-shared-live-*.txt。跳过仅用于子进程的用例、交互式热键及真实资源管理器窗口。
- 清除 Qt 环境后隐藏启动独立 ZIP，核对版本、PE 版本、配置创建、文档、CRC 与清单。通过跨卷文件移动、词库、手册、Node 模拟扩展和本机消息握手测试。浏览器前台联测与原版同屏比对未执行。未打包 Qt 翻译文件。
- ActionPanel-1.179.0-win-x64.zip 共 32,897,224 字节，SHA-256 为 049362204a8414bb4e49cb7b1ffad5c23f6c476e8c5a55fad28d335dc2b0d28c。EXE SHA-256 为 10882d4bfb822678c3bcec8cba98d22f451a82b12b76d1e4174399e18bb51909。

### v1.179.0 公开发布核验

- 远端 main 和标签解引用到提交 febfad0，发布页为 https://github.com/jettcck/ActionPanel/releases/tag/v1.179.0。
- ZIP 和 SHA256SUMS.txt 经公开链接下载，与本地逐字节一致。包内 EXE 摘要及 CRC 通过。记录见外置 v1.179.0-remote-verification.json。

## v1.180.0 动作内子程序使用情况与定位

- 完整 CTest 7/7 通过，耗时 192.15 秒。离屏搜索专项 204 项通过，含初始化与清理。外置日志为 v1.180.0-package.log 和 v1.180.0-search-offscreen.txt。
- 完整 UI 测试 455 项通过、3 项跳过。子程序查找、文件操作和公共库界面专项在 100%、125%、150% 下各 25 项通过，工作流专项 9 项通过。见 v1.180.0-usage-ui-*.txt 和 v1.180.0-Workflow-usage.log。跳过仅用于子进程的用例、交互式热键及真实资源管理器窗口。
- 清除 Qt 环境后隐藏启动独立 ZIP，核对版本、PE 版本、配置创建、文档、CRC 与清单。通过跨卷文件移动、词库、手册、Node 模拟扩展和本机消息握手测试。浏览器前台联测与原版同屏比对未执行。未打包 Qt 翻译文件。
- ActionPanel-1.180.0-win-x64.zip 共 32,911,905 字节，SHA-256 为 77fa3782516335938e2cfb01448a495a63f5104cb88f38fd32fa821227449130。EXE SHA-256 为 8b75463406fd495b7e071c3303ab9e9bba3b845dd00e1e76e82d2f359a04086e。

### v1.180.0 公开发布核验

- 远端 main 和标签解引用到提交 6dbad96，发布页为 https://github.com/jettcck/ActionPanel/releases/tag/v1.180.0。
- ZIP 和 SHA256SUMS.txt 经公开链接下载，与本地逐字节一致。包内 EXE 摘要及 CRC 通过。记录见外置 v1.180.0-remote-verification.json。

## v1.181.0 运行子程序时跳过内部调试输出

- 完整 CTest 7/7 通过，耗时 189.10 秒。离屏搜索专项 205 项通过，含初始化与清理。外置日志为 v1.181.0-package.log 和 v1.181.0-search-offscreen.txt。
- 完整 UI 测试 456 项通过、3 项跳过。子程序参数、分区折叠、调用前后调试日志和历史操作在 100%、125%、150% 下各 18 项通过。工作流专项 18 项通过，覆盖嵌套、错误、取消、断点和步出，见 v1.181.0-call-log-ui-*.txt、v1.181.0-Workflow-call-log.log。首次全套中轮盘测试失败，未输出具体断言，单独和 CTest 各重测四次均通过，重新构建后完整套件通过。跳过仅用于子进程的用例、交互式热键及真实资源管理器窗口。
- 清除 Qt 环境后隐藏启动独立 ZIP，核对版本、PE 版本、配置创建、文档、CRC 与清单。通过跨卷文件移动、词库、手册、Node 模拟扩展和本机消息握手测试。浏览器前台联测与原版同屏比对未执行。未打包 Qt 翻译文件。
- ActionPanel-1.181.0-win-x64.zip 共 32,913,363 字节，SHA-256 为 3969ea3edb669842c723a40dcf5a93a6909e90153646776ca8d42508a72ec7e9。EXE SHA-256 为 478065d25eef0589910f911e586a9c9edaa424eba1aba1c94be77625944781f2。

### v1.181.0 公开发布核验

- 远端 main 和标签解引用到提交 cf9b05f，发布页为 https://github.com/jettcck/ActionPanel/releases/tag/v1.181.0。
- ZIP 和 SHA256SUMS.txt 经公开链接下载，与本地逐字节一致。包内 EXE 摘要及 CRC 通过。记录见外置 v1.181.0-remote-verification.json。

## v1.182.0 按层级浏览调试日志

- 完整 CTest 7/7 通过，耗时 201.01 秒。离屏搜索专项 205 项通过，含初始化与清理。外置日志为 v1.182.0-package.log 和 v1.182.0-search-offscreen.txt。
- 完整 UI 测试 456 项通过、3 项跳过。日志分组、嵌套恢复、截断和转义等工作流专项 20 项通过。日志保存及重开等 UI 专项在 100%、125%、150% 下各 10 项通过。Chrome 和 Edge 无头打开 14 个步骤、8 组的实际 HTML 文件，在 1100、830、425 像素宽视口验证折叠灰底、黄线、双击、回车和保留路径的筛选。见 v1.182.0-debug-browser.json、v1.182.0-Workflow-html.log 和 v1.182.0-html-ui-*.txt。跳过仅用于子进程的用例、交互式热键及真实资源管理器窗口。
- 清除 Qt 环境后隐藏启动独立 ZIP，核对版本、PE 版本、配置创建、文档、CRC 与清单。通过跨卷文件移动、词库、手册、Node 模拟扩展和本机消息握手测试。浏览器前台联测与原版同屏比对未执行。未打包 Qt 翻译文件。
- ActionPanel-1.182.0-win-x64.zip 共 32,918,200 字节，SHA-256 为 397318deea55207ae741c3255febe4ba8bad905d9b505583eef647d8d9b9ae3f。EXE SHA-256 为 81fa24f17eb827fcfa2616cad8d2036d01530074e7266659a668b1e334839d9e。

### v1.182.0 公开发布核验

- 远端 main 和标签解引用到提交 4ac92d6，发布页为 https://github.com/jettcck/ActionPanel/releases/tag/v1.182.0。
- ZIP 和 SHA256SUMS.txt 经公开链接下载，与本地逐字节一致。包内 EXE 摘要及 CRC 通过。记录见外置 v1.182.0-remote-verification.json。

## v1.183.0 调试日志中的输入来源和输出变量

- 完整 CTest 7/7 通过，耗时 199.94 秒。离屏搜索专项 205 项通过，含初始化与清理。外置日志为 v1.183.0-package.log 和 v1.183.0-search-offscreen.txt。
- 完整 UI 测试 456 项通过、3 项跳过。工作流专项 32 项、数据模块专项 5 项。日志打开、步骤编辑和参数窗口在 100%、125%、150% 缩放下各 14 项通过。Chrome 和 Edge 无头验证表达式原文属性、原文筛选和 4 个已提交输出，以及嵌套日志交互。见 v1.183.0-Workflow-io.log、v1.183.0-DataModule-io.log、v1.183.0-io-ui-*.txt、v1.183.0-debug-browser.json。跳过仅用于子进程的用例、交互式热键及真实资源管理器窗口。
- 清除 Qt 环境后隐藏启动独立 ZIP，核对版本、PE 版本、配置创建、文档、CRC 与清单。通过跨卷文件移动、词库、手册、Node 模拟扩展和本机消息握手测试。浏览器前台联测与原版同屏比对未执行。未打包 Qt 翻译文件。
- ActionPanel-1.183.0-win-x64.zip 共 32,928,820 字节，SHA-256 为 bfd5a752911a7bb9a86b435f5eba9cd39d5aed8127c4ac117a903764f5429331。EXE SHA-256 为 277577dc47f7eed6fc3bc8dfa3e3f497edca8a42d0a3f9c4f926b74e11eb7653。

### v1.183.0 公开发布核验

- 远端 main 和标签解引用到提交 69a6d81，发布页为 https://github.com/jettcck/ActionPanel/releases/tag/v1.183.0。
- ZIP 和 SHA256SUMS.txt 经公开链接下载，与本地逐字节一致。包内 EXE 摘要及 CRC 通过。记录见外置 v1.183.0-remote-verification.json。

## v1.184.0 从调试日志定位步骤

- 完整 CTest 7/7 通过，耗时 186.97 秒。离屏搜索专项 205 项通过，含初始化与清理。外置日志为 v1.184.0-package.log 和 v1.184.0-search-offscreen.txt。
- 完整 UI 测试 457 项通过、3 项跳过。核心专项 8 项、工作流专项 35 项，编辑器与实际启动器在三档缩放下各 14 项通过。Chrome 和 Edge 无头检查 7 条步骤链接及鼠标和键盘交互，用事件拦截避免启动系统浏览器协议。详见 v1.184.0--jump.log、v1.184.0-Workflow-jump.log、v1.184.0-jump-ui-*.txt、v1.184.0-debug-browser.json。跳过仅用于子进程的用例、交互式热键及真实资源管理器窗口。
- 清除 Qt 环境后隐藏启动独立 ZIP，核对版本、PE 版本、配置创建、文档、CRC 与清单。通过跨卷文件移动、词库、手册、Node 模拟扩展和本机消息握手测试。浏览器前台联测与原版同屏比对未执行。未打包 Qt 翻译文件。
- ActionPanel-1.184.0-win-x64.zip 共 32,936,861 字节，SHA-256 为 332f4e40222e5a9b1a34f6fb10951abfb2a5c09f656ec2fdd3a8b25188feef6c。EXE SHA-256 为 86e187e2800670008c025006d279abdbfaff0830ed9cdfca64ece7cc197cc6be。

### v1.184.0 公开发布核验

- 远端 main 和标签解引用到提交 0a09e2d，发布页为 https://github.com/jettcck/ActionPanel/releases/tag/v1.184.0。
- ZIP 和 SHA256SUMS.txt 经公开链接下载，与本地逐字节一致。包内 EXE 摘要及 CRC 通过。记录见外置 v1.184.0-remote-verification.json。

## v1.185.0 在调试日志中查看和复制文件

- 完整 CTest 7/7 通过，耗时 182.90 秒。离屏搜索专项 205 项通过，含初始化与清理。外置日志为 v1.185.0-package.log 和 v1.185.0-search-offscreen.txt。
- 完整 UI 测试 458 项通过、3 项跳过。核心专项 9 项、工作流专项 36 项，文件与编辑器在三档缩放下各 15 项通过。Chrome 和 Edge 无头检查两个文件链接、重命名副本和 7 条步骤链接。实际启动器接入独立配置，捕获资源管理器参数并核对离屏剪贴板文件列表，详见 v1.185.0--files.log、v1.185.0-Workflow-files.log、v1.185.0-files-ui-*.txt、v1.185.0-debug-browser.json。跳过仅用于子进程的用例、交互式热键及真实资源管理器窗口。
- 清除 Qt 环境后隐藏启动独立 ZIP，核对版本、PE 版本、配置创建、文档、CRC 与清单。通过跨卷文件移动、词库、手册、Node 模拟扩展和本机消息握手测试。浏览器前台联测与原版同屏比对未执行。未打包 Qt 翻译文件。
- ActionPanel-1.185.0-win-x64.zip 共 32,941,383 字节，SHA-256 为 c3f40a0951b98cc34c0eff434a8437473cd051aafede6e1e361b26be5e7bbe46。EXE SHA-256 为 1e3b58321b516458252386758d3dfc118835a05abc72495566a89d0b4b12a022。

### v1.185.0 公开发布核验

- 远端 main 和标签解引用到提交 0f0d97d，发布页为 https://github.com/jettcck/ActionPanel/releases/tag/v1.185.0。
- ZIP 和 SHA256SUMS.txt 经公开链接下载，与本地逐字节一致。包内 EXE 摘要及 CRC 通过。记录见外置 v1.185.0-remote-verification.json。

## v1.186.0 在组合动作中运行或停止本地动作

- 完整 CTest 7/7 通过，耗时 183.89 秒。离屏搜索专项 207 项通过，含初始化与清理。外置日志为 v1.186.0-package.log 和 v1.186.0-search-offscreen.txt。
- 完整 UI 测试 461 项通过、3 项跳过。工作流专项 45 项，参数编辑、目标选择、作用域、调用方和目标动作调试以及应用操作回归在三档缩放各 21 项通过。详见 v1.186.0-Workflow-invoke.log 和 v1.186.0-invoke-ui-*.txt。跳过仅用于子进程的用例、交互式热键及真实资源管理器窗口。
- 清除 Qt 环境后隐藏启动独立 ZIP，核对版本、PE 版本、配置创建、文档、CRC 与清单。通过跨卷文件移动、词库、手册、Node 模拟扩展和本机消息握手测试。浏览器前台联测与原版同屏比对未执行。未打包 Qt 翻译文件。
- ActionPanel-1.186.0-win-x64.zip 共 32,958,468 字节，SHA-256 为 e052ecdd7bbdafb7d35a14eb30e78ef4aede3b37d997b9669e5946e5ed2a51e5。EXE SHA-256 为 557e27d4d345fc3c95fb786109a7a44b1a4ee6ccd94d67954cc9b4fd9e6f3cc4。

### v1.186.0 公开发布核验

- 远端 main 和标签解引用到提交 01492e5，发布页为 https://github.com/jettcck/ActionPanel/releases/tag/v1.186.0。
- ZIP 和 SHA256SUMS.txt 经公开链接下载，与本地逐字节一致。包内 EXE 摘要及 CRC 通过。记录见外置 v1.186.0-remote-verification.json。

## v1.187.0 重新运行当前动作或停止其它实例

- 完整 CTest 7/7 通过，耗时 183.47 秒。离屏搜索专项 208 项通过，含初始化与清理。外置日志为 v1.187.0-package.log 和 v1.187.0-search-offscreen.txt。
- 完整 UI 测试 463 项通过、3 项跳过。工作流专项 50 项通过，三档缩放各 23 项通过，覆盖参数切换、选中执行、变参递归、停止其它实例、调试与 WaitAny 后台分支状态。详见 v1.187.0-Workflow-self.log 和 v1.187.0-self-ui-*.txt。跳过仅用于子进程的用例、交互式热键及真实资源管理器窗口。
- 清除 Qt 环境后隐藏启动独立 ZIP，核对版本、PE 版本、配置创建、文档、CRC 与清单。通过跨卷文件移动、词库、手册、Node 模拟扩展和本机消息握手测试。浏览器前台联测与原版同屏比对未执行。未打包 Qt 翻译文件。
- ActionPanel-1.187.0-win-x64.zip 共 32,961,798 字节，SHA-256 为 9121231981a5a19c3913da76b019ad4defb1785bbeadd8d68d371260e4d3f607。EXE SHA-256 为 6856bdcdc767ece0a8d951ddf7c8679f9b099a5ecb2c568d0bf5ad9dfa0a0535。

### v1.187.0 公开发布核验

- 远端 main 和标签解引用到提交 c039a57，发布页为 https://github.com/jettcck/ActionPanel/releases/tag/v1.187.0。
- ZIP 和 SHA256SUMS.txt 经公开链接下载，与本地逐字节一致。包内 EXE 摘要及 CRC 通过。记录见外置 v1.187.0-remote-verification.json。

## v1.188.0 为动作定义右键菜单并在工作流中显示

- 完整 CTest 7/7 通过，耗时 183.12 秒。离屏搜索专项 210 项通过，含初始化与清理。外置日志为 v1.188.0-package.log 和 v1.188.0-search-offscreen.txt。
- 完整 UI 测试 467 项通过、3 项跳过。工作流专项 53 项通过，三档缩放各 33 项通过，覆盖选项编辑、预览、缩进、兼容标记、原文传参、右 Shift 调试、取消、过期回调与实时搜索菜单。详见 v1.188.0-Workflow-menu.log 和 v1.188.0-menu-ui-*.txt。跳过仅用于子进程的用例、交互式热键及真实资源管理器窗口。
- 清除 Qt 环境后隐藏启动独立 ZIP，核对版本、PE 版本、配置创建、文档、CRC 与清单。通过跨卷文件移动、词库、手册、Node 模拟扩展和本机消息握手测试。浏览器前台联测与原版同屏比对未执行。未打包 Qt 翻译文件。
- ActionPanel-1.188.0-win-x64.zip 共 32,978,644 字节，SHA-256 为 ba6d77d501c67022c3e5c44799a6715dab813327273aed935bcd898e69444232。EXE SHA-256 为 b06c90aea58e2554f0182a2ace91dce95aa9c89a1d50b276f229664bf973a01e。

### v1.188.0 公开发布核验

- 远端 main 和标签解引用到提交 9b5a41a，发布页为 https://github.com/jettcck/ActionPanel/releases/tag/v1.188.0。
- ZIP 和 SHA256SUMS.txt 经公开链接下载，与本地逐字节一致。包内 EXE 摘要及 CRC 通过。记录见外置 v1.188.0-remote-verification.json。

## v1.189.0 在动作运行时更新右键菜单

- 完整 CTest 7/7 通过，耗时 186.49 秒。离屏搜索专项 211 项通过，含初始化与清理。外置日志为 v1.189.0-package.log 和 v1.189.0-search-offscreen.txt。
- 完整 UI 测试 469 项通过、3 项跳过。数据模块专项 9 项、工作流专项 58 项通过。三档缩放各 41 项通过，覆盖编辑器对齐和预览、变量作用域、固定与附加菜单合并、重启恢复、过期选择、删除及徽标保留。详见 v1.189.0-DataModule-extra.log、v1.189.0-Workflow-extra.log 和 v1.189.0-extra-ui-*.txt。跳过仅用于子进程的用例、交互式热键及真实资源管理器窗口。
- 清除 Qt 环境后隐藏启动独立 ZIP，核对版本、PE 版本、配置创建、文档、CRC 与清单。通过跨卷文件移动、词库、手册、Node 模拟扩展和本机消息握手测试。浏览器前台联测与原版同屏比对未执行。未打包 Qt 翻译文件。
- ActionPanel-1.189.0-win-x64.zip 共 32,992,761 字节，SHA-256 为 6ebea091e9920ef898b1273ee291e39c3c0ff878c06d682b1f1365a8017cd509。EXE SHA-256 为 f11360d0092207f87ca9b3f9321eb0e0de78e51b4c36c0f5f4f5369a0c33f23d。

### v1.189.0 公开发布核验

- 远端 main 和标签解引用到提交 579f5cf，发布页为 https://github.com/jettcck/ActionPanel/releases/tag/v1.189.0。
- ZIP 和 SHA256SUMS.txt 经公开链接下载，与本地逐字节一致。包内 EXE 摘要及 CRC 通过。记录见外置 v1.189.0-remote-verification.json。

## v1.190.0 在悬浮按钮和动作页使用右键菜单

- 完整 CTest 7/7 通过，耗时 204.40 秒。离屏搜索专项 213 项通过，含初始化与清理。外置日志为 v1.190.0-package.log 和 v1.190.0-search-offscreen.txt。
- 完整 UI 测试 472 项通过、3 项跳过。悬浮菜单专项三档缩放各 33 项通过，覆盖固定与附加项、菜单顺序、复制和原文传参、右 Shift、悬浮页收缩、手动网格、徽标刷新、失效项和关闭程序时的调试日志。状态写入失败重试通过。详见 v1.190.0-float-menu-ui-*.txt。跳过仅用于子进程的用例、交互式热键及真实资源管理器窗口。
- 清除 Qt 环境后隐藏启动独立 ZIP，核对版本、PE 版本、配置创建、文档、CRC 与清单。通过跨卷文件移动、词库、手册、Node 模拟扩展和本机消息握手测试。浏览器前台联测与原版同屏比对未执行。未打包 Qt 翻译文件。
- ActionPanel-1.190.0-win-x64.zip 共 33,008,578 字节，SHA-256 为 d2cac0b3c66dc0aa95a6e91e5bcb470cd0eb455d2945a47e37276a1e2b01cf64。EXE SHA-256 为 44453f2967d817bc39eaa8d7fa7f694470647101718989fd61f3b300b30cc704。

### v1.190.0 公开发布核验

- 远端 main 和标签解引用到提交 e972499，发布页为 https://github.com/jettcck/ActionPanel/releases/tag/v1.190.0。
- ZIP 和 SHA256SUMS.txt 经公开链接下载，与本地逐字节一致。包内 EXE 摘要及 CRC 通过。记录见外置 v1.190.0-remote-verification.json。

## v1.191.0 在菜单编辑器里搜索和插入图标

- 完整 CTest 7/7 通过，耗时 190.25 秒。离屏搜索专项 215 项通过，含初始化与清理。外置日志为 v1.191.0-package.log 和 v1.191.0-search-offscreen.txt。
- 完整 UI 测试 475 项通过、3 项跳过。4,295 枚图标逐枚绘制、1,007 个别名解析通过。图标与菜单编辑专项 8 项通过，三档缩放各 37 项通过，覆盖右键插入、替换、四种风格、颜色检查、取消、预览、参数、只读和撤销。详见 v1.191.0-vector-focus.txt 和 v1.191.0-vector-ui-*.txt。跳过仅用于子进程的用例、交互式热键及真实资源管理器窗口。
- 清除 Qt 环境后隐藏启动独立 ZIP，核对版本、PE 版本、配置创建、文档、CRC 与清单。通过跨卷文件移动、词库、手册、Node 模拟扩展和本机消息握手测试。浏览器前台联测与原版同屏比对未执行。未打包 Qt 翻译文件。
- ActionPanel-1.191.0-win-x64.zip 共 33,890,765 字节，SHA-256 为 741c3f55ba0482a01826d718590b64c91fe4c95863552dc3f7065f6e47534017。EXE SHA-256 为 4f500d8e5d0533b486a67e4c8a6ca58cf53b8b6f07a8f3a45ec38f424209eaee。

### v1.191.0 公开发布核验

- 远端 main 和标签解引用到提交 4c63538，发布页为 https://github.com/jettcck/ActionPanel/releases/tag/v1.191.0。
- ZIP 和 SHA256SUMS.txt 经公开链接下载，与本地逐字节一致。包内 EXE 摘要及 CRC 通过。记录见外置 v1.191.0-remote-verification.json。

## v1.192.0 为动作选择矢量图标和颜色

- 完整 CTest 7/7 通过，耗时 199.50 秒。离屏搜索专项 217 项通过，含初始化与清理。外置日志为 v1.192.0-package.log 和 v1.192.0-search-offscreen.txt。
- 完整 UI 测试 477 项通过、3 项跳过。动作图标专项 8 项、三档缩放各 46 项通过，覆盖基础和组合动作、预览卡片、展开路径、选色与外观色、透明度、文件回退、重新载入、撤销重做、面板、搜索、手动悬浮网格以及更换动作后拒绝旧选择。详见 v1.192.0-action-vector-focus.txt 和 v1.192.0-action-vector-ui-*.txt。跳过仅用于子进程的用例、交互式热键及真实资源管理器窗口。
- 清除 Qt 环境后隐藏启动独立 ZIP，核对版本、PE 版本、配置创建、文档、CRC 与清单。通过跨卷文件移动、词库、手册、Node 模拟扩展和本机消息握手测试。浏览器前台联测与原版同屏比对未执行。未打包 Qt 翻译文件。
- ActionPanel-1.192.0-win-x64.zip 共 33,899,823 字节，SHA-256 为 9833ed2d24c5954f150a0dfe001606384084af3235b17e9dbf8acfa237b3a234。EXE SHA-256 为 7f6ed371056318e62a40f28385bab26af356355cf5bc1c399ec4baf84c8e392c。

### v1.192.0 公开发布核验

- 远端 main 和标签解引用到提交 7bd4140，发布页为 https://github.com/jettcck/ActionPanel/releases/tag/v1.192.0。
- ZIP 和 SHA256SUMS.txt 经公开链接下载，与本地逐字节一致。包内 EXE 摘要及 CRC 通过。记录见外置 v1.192.0-remote-verification.json。

## v1.193.0 从腰栏图标库连续拖放图标

- 完整 CTest 7/7 通过，耗时 206.68 秒。离屏搜索专项 219 项通过，含初始化与清理。外置日志为 v1.193.0-package.log 和 v1.193.0-search-offscreen.txt。
- 完整 UI 测试 480 项通过、3 项跳过。图标库专项 13 项，三档缩放各 56 项通过。覆盖腰栏菜单、钉住、右键及键盘复制、两处槽位、连续投放、颜色、空位、忙碌、定义变更、来源变化及退出后读取配置。详见 v1.193.0-library-focus.txt 和 v1.193.0-library-ui-*.txt。跳过仅用于子进程的用例、交互式热键及真实资源管理器窗口。
- 清除 Qt 环境后隐藏启动独立 ZIP，核对版本、PE 版本、配置创建、文档、CRC 与清单。通过跨卷文件移动、词库、手册、Node 模拟扩展和本机消息握手测试。浏览器前台联测与原版同屏比对未执行。未打包 Qt 翻译文件。
- ActionPanel-1.193.0-win-x64.zip 共 33,907,387 字节，SHA-256 为 a8a6cc3b7b459fe035471f43001f722dfe9a640bf45dbccb45c867399642dd37。EXE SHA-256 为 cf06cb71beb6c9a8392db988a15a3a8706fb9827e6a0d1744ce776af36bf663f。

### v1.193.0 公开发布核验

- 远端 main 和标签解引用到提交 7d5609a，发布页为 https://github.com/jettcck/ActionPanel/releases/tag/v1.193.0。
- ZIP 和 SHA256SUMS.txt 经公开链接下载，与本地逐字节一致。包内 EXE 摘要及 CRC 通过。记录见外置 v1.193.0-remote-verification.json。

## v1.194.0 把剪贴板图片粘贴为动作图标

- 完整 CTest 7/7 通过，耗时 192.55 秒。离屏搜索专项 221 项通过，含初始化与清理。外置日志为 v1.194.0-package.log 和 v1.194.0-search-offscreen.txt。
- 完整 UI 测试 483 项通过、3 项跳过。粘贴图标专项 10 项，三档缩放各 59 项通过。覆盖动作右键、卡片菜单和快捷键、图片内嵌、透明及超限图像、撤销重做、剪贴板替换、目标变化、删除源文件后保存和重新加载。详见 v1.194.0-paste-icon-focus.txt 和 v1.194.0-paste-icon-ui-*.txt。跳过仅用于子进程的用例、交互式热键及真实资源管理器窗口。
- 清除 Qt 环境后隐藏启动独立 ZIP，核对版本、PE 版本、配置创建、文档、CRC 与清单。通过跨卷文件移动、词库、手册、Node 模拟扩展和本机消息握手测试。浏览器前台联测与原版同屏比对未执行。未打包 Qt 翻译文件。
- ActionPanel-1.194.0-win-x64.zip 共 33,918,944 字节，SHA-256 为 316ea10292b2c83ee46aaefeeaed58f874292dbb7025d084c121b0e118c7e52f。EXE SHA-256 为 8d0eaba8fdbe0b8f5476d88514a4fe4caabb8798eb6236a0284f2b9e2e0111e8。

### v1.194.0 公开发布核验

- 远端 main 和标签解引用到提交 5b35b0c，发布页为 https://github.com/jettcck/ActionPanel/releases/tag/v1.194.0。
- ZIP 和 SHA256SUMS.txt 经公开链接下载，与本地逐字节一致。包内 EXE 摘要及 CRC 通过。记录见外置 v1.194.0-remote-verification.json。

## v1.195.0 选文件时自动预览系统图标

- 完整 CTest 7/7 通过，耗时 228.54 秒。离屏搜索专项 223 项通过，含初始化与清理。外置日志为 v1.195.0-package.log 和 v1.195.0-search-offscreen.txt。
- 完整 UI 测试 486 项通过、3 项跳过。文件图标专项 12 项，三档缩放各 66 项通过。覆盖文件夹、中文文件名、预览、单次提交、失效路径、取消、忙碌、目标变化、已安装软件、组合动作撤销和配置保存。详见 v1.195.0-file-icon-focus.txt 和 v1.195.0-file-icon-ui-*.txt。跳过仅用于子进程的用例、交互式热键及真实资源管理器窗口。
- 清除 Qt 环境后隐藏启动独立 ZIP，核对版本、PE 版本、配置创建、文档、CRC 与清单。通过跨卷文件移动、词库、手册、Node 模拟扩展和本机消息握手测试。浏览器前台联测与原版同屏比对未执行。未打包 Qt 翻译文件。
- ActionPanel-1.195.0-win-x64.zip 共 33,920,098 字节，SHA-256 为 70053b82cb8ab40e5d7e8e6a2792ec73e7889958fedb787862d1587df267d980。EXE SHA-256 为 5cc0466fbd50bfdce49b3541cf933fd8e219eef82379132ff3b31803830aa89a。

### v1.195.0 公开发布核验

- 远端 main 和标签解引用到提交 cc6cce0，发布页为 https://github.com/jettcck/ActionPanel/releases/tag/v1.195.0。
- ZIP 和 SHA256SUMS.txt 经公开链接下载，与本地逐字节一致。包内 EXE 摘要及 CRC 通过。记录见外置 v1.195.0-remote-verification.json。

## v1.196.0 在打开网址动作里获取网站图标

- 完整 CTest 7/7 通过，耗时 226.00 秒。离屏搜索专项 225 项通过，含初始化与清理。外置日志为 v1.196.0-package.log 和 v1.196.0-search-offscreen.txt。
- 完整 UI 测试 489 项通过、3 项跳过。网站图标专项 10 项，三档缩放各 69 项通过。覆盖站内跳转、中文与实体、相对路径、失效和超限图标、SVG、根目录回退、取消、动作切换和持久化，未联网访问外部测试网站。详见 v1.196.0-site-icon-focus.txt 和 v1.196.0-site-icon-ui-*.txt。跳过仅用于子进程的用例、交互式热键及真实资源管理器窗口。
- 清除 Qt 环境后隐藏启动独立 ZIP，核对版本、PE 版本、配置创建、文档、CRC 与清单。通过跨卷文件移动、词库、手册、Node 模拟扩展和本机消息握手测试。浏览器前台联测与原版同屏比对未执行。未打包 Qt 翻译文件。
- ActionPanel-1.196.0-win-x64.zip 共 33,931,712 字节，SHA-256 为 ea11f27971b9e69d684b111469b233738723437c9314918aed9c93a82ce8a14f。EXE SHA-256 为 125f8f3d7a38405d7d32c9129ea04c868f60dbebd4ffb690f6dee3d5cbb4912a。

### v1.196.0 公开发布核验

- 远端 main 和标签解引用到提交 45483a9，发布页为 https://github.com/jettcck/ActionPanel/releases/tag/v1.196.0。
- ZIP 和 SHA256SUMS.txt 经公开链接下载，与本地逐字节一致。包内 EXE 摘要及 CRC 通过。记录见外置 v1.196.0-remote-verification.json。

## v1.197.0 在动作标题中使用换行符

- 完整 CTest 7/7 通过，耗时 208.24 秒。离屏搜索专项 227 项通过，含初始化与清理。外置日志为 v1.197.0-package.log 和 v1.197.0-search-offscreen.txt。
- 完整 UI 测试 492 项通过、3 项跳过。多行标题专项 12 项，三档缩放各 73 项通过。覆盖换行符、空行、超宽文字、配置原文、两个编辑器、动作槽像素、悬浮按钮和网格。未检查原版轮盘的实际像素。详见 v1.197.0-caption-focus.txt 和 v1.197.0-caption-ui-*.txt。跳过仅用于子进程的用例、交互式热键及真实资源管理器窗口。
- 清除 Qt 环境后隐藏启动独立 ZIP，核对版本、PE 版本、配置创建、文档、CRC 与清单。通过跨卷文件移动、词库、手册、Node 模拟扩展和本机消息握手测试。浏览器前台联测与原版同屏比对未执行。未打包 Qt 翻译文件。
- ActionPanel-1.197.0-win-x64.zip 共 33,934,104 字节，SHA-256 为 455f7dd2f0b5a9e0ebe254e795ed9a9a92a85beb91dc3fcd5ec8c6618e84e5a8。EXE SHA-256 为 726acee5d00475df2029c5e22afb47a203b66bb95f957c221c25d650be9b0eea。

### v1.197.0 公开发布核验

- 远端 main 和标签解引用到提交 a0c84f9，发布页为 https://github.com/jettcck/ActionPanel/releases/tag/v1.197.0。
- ZIP 和 SHA256SUMS.txt 经公开链接下载，与本地逐字节一致。包内 EXE 摘要及 CRC 通过。记录见外置 v1.197.0-remote-verification.json。

## v1.198.0 在选择图标窗口复用已有图标

- 完整 CTest 7/7 通过，耗时 257.74 秒。离屏搜索专项 229 项通过，含初始化与清理。外置日志为 v1.198.0-package.log 和 v1.198.0-search-offscreen.txt。
- 完整 UI 测试 495 项通过、3 项跳过。选择图标窗口专项 11 项，三档缩放各 76 项通过。覆盖搜索、七列网格、分页、去重、复用位图与矢量图标、撤销、源文件失效和选择期间目标变化。详见 v1.198.0-gallery-focus.txt 和 v1.198.0-gallery-ui-*.txt。跳过仅用于子进程的用例、交互式热键及真实资源管理器窗口。
- 清除 Qt 环境后隐藏启动独立 ZIP，核对版本、PE 版本、配置创建、文档、CRC 与清单。通过跨卷文件移动、词库、手册、Node 模拟扩展和本机消息握手测试。浏览器前台联测与原版同屏比对未执行。未打包 Qt 翻译文件。
- ActionPanel-1.198.0-win-x64.zip 共 33,946,836 字节，SHA-256 为 b121ffe664995bee993941cf91f129f1a894eb2c0e5400576a987e9dfea98c23。EXE SHA-256 为 04d53d12c8d0eed8d0bf4ed386770898e87ee03458880d3259dc944f74bdb7ae。

### v1.198.0 公开发布核验

- 远端 main 和标签解引用到提交 caf8168，发布页为 https://github.com/jettcck/ActionPanel/releases/tag/v1.198.0。
- ZIP 和 SHA256SUMS.txt 经公开链接下载，与本地逐字节一致。包内 EXE 摘要及 CRC 通过。记录见外置 v1.198.0-remote-verification.json。

## v1.199.0 裁剪动作图标并保留原图

- 完整 CTest 7/7 通过，耗时 246.41 秒。离屏搜索专项 231 项通过，含初始化与清理。外置日志为 v1.199.0-package.log 和 v1.199.0-search-offscreen.txt。
- 完整 UI 测试 498 项通过、3 项跳过。图标裁剪专项 12 项，三档缩放各 79 项通过。验证有色和透明选区、键盘微调、拖动、缩放、重置、保存重读、撤销、原图变化和执行期间保护。详见 v1.199.0-crop-focus.txt 和 v1.199.0-crop-ui-*.txt。跳过仅用于子进程的用例、交互式热键及真实资源管理器窗口。
- 清除 Qt 环境后隐藏启动独立 ZIP，核对版本、PE 版本、配置创建、文档、CRC 与清单。通过跨卷文件移动、词库、手册、Node 模拟扩展和本机消息握手测试。浏览器前台联测与原版同屏比对未执行。未打包 Qt 翻译文件。
- ActionPanel-1.199.0-win-x64.zip 共 33,953,736 字节，SHA-256 为 eb32dc22c65157e457c8069cdc22453cbb117bbd600bd901b93fd3b3c39ffcd3。EXE SHA-256 为 c7056de7f02c08c6d628c824e279ab974138b7b4a56e650042de4e54c18562de。

### v1.199.0 公开发布核验

- 远端 main 和标签解引用到提交 e0356b6，发布页为 https://github.com/jettcck/ActionPanel/releases/tag/v1.199.0。
- ZIP 和 SHA256SUMS.txt 经公开链接下载，与本地逐字节一致。包内 EXE 摘要及 CRC 通过。记录见外置 v1.199.0-remote-verification.json。

## v1.200.0 图标库灰色预览、网页入口与键盘筛选

- 完整 CTest 7/7 通过，耗时 269.44 秒。离屏搜索专项 233 项通过，含初始化与清理。外置日志为 v1.200.0-package.log 和 v1.200.0-search-offscreen.txt。
- 完整 UI 测试 501 项通过、3 项跳过。图标库工具专项 12 项，三档缩放各 82 项通过。覆盖灰色预览、原色拖放、网页入口、完整标记、风格切换、键盘和窄窗口布局。详见 v1.200.0-vector-tools-focus.txt 和 v1.200.0-vector-tools-ui-*.txt。跳过仅用于子进程的用例、交互式热键及真实资源管理器窗口。
- 清除 Qt 环境后隐藏启动独立 ZIP，核对版本、PE 版本、配置创建、文档、CRC 与清单。通过跨卷文件移动、词库、手册、Node 模拟扩展和本机消息握手测试。浏览器前台联测与原版同屏比对未执行。未打包 Qt 翻译文件。
- ActionPanel-1.200.0-win-x64.zip 共 33,957,143 字节，SHA-256 为 14dd26dfc9bad4dc7808e2984a449586d2524f05d449b780bf91d64b91e46f33。EXE SHA-256 为 983718be7f8bbf8a35a4d44e05cc57d65d3efedcbcd9567899182c8b9603c53e。

### v1.200.0 公开发布核验

- 远端 main 和标签解引用到提交 f4db92a，发布页为 https://github.com/jettcck/ActionPanel/releases/tag/v1.200.0。
- ZIP 和 SHA256SUMS.txt 经公开链接下载，与本地逐字节一致。包内 EXE 摘要及 CRC 通过。记录见外置 v1.200.0-remote-verification.json。

## v1.201.0 从面板空槽直接新建基础动作

- 完整 CTest 7/7 通过，耗时 206.62 秒。离屏搜索专项 235 项通过，含初始化与清理。外置日志为 v1.201.0-package.log 和 v1.201.0-search-offscreen.txt。
- 完整 UI 测试 504 项通过、3 项跳过。新建基础动作专项 13 项，三档缩放各 88 项通过。覆盖菜单分组、九个直接入口、草稿、类型切换、保存重试、网页图标、槽位变化与取消。详见 v1.201.0-basic-focus.txt 和 v1.201.0-basic-ui-*.txt。跳过仅用于子进程的用例、交互式热键及真实资源管理器窗口。
- 清除 Qt 环境后隐藏启动独立 ZIP，核对版本、PE 版本、配置创建、文档、CRC 与清单。通过跨卷文件移动、词库、手册、Node 模拟扩展和本机消息握手测试。浏览器前台联测与原版同屏比对未执行。未打包 Qt 翻译文件。
- ActionPanel-1.201.0-win-x64.zip 共 33,982,859 字节，SHA-256 为 1de07fe54ce5ff3b2f14e65c82c24b1ccfc2d48e6bcd05ef9aae66a91c9b6a62。EXE SHA-256 为 9d6f124b56c1e1c811cf524e389629b770a6c13f26a7c9713dab37caf4829c75。

### v1.201.0 公开发布核验

- 远端 main 和标签解引用到提交 5902dc0，发布页为 https://github.com/jettcck/ActionPanel/releases/tag/v1.201.0。
- ZIP 和 SHA256SUMS.txt 经公开链接下载，与本地逐字节一致。包内 EXE 摘要及 CRC 通过。记录见外置 v1.201.0-remote-verification.json。

## v1.202.0 使用双栏窗口编辑已有基础动作

- 完整 CTest 7/7 通过，耗时 228.36 秒。离屏搜索专项 237 项通过，含初始化与清理。外置日志为 v1.202.0-package.log 和 v1.202.0-search-offscreen.txt。
- 完整 UI 测试 507 项通过、3 项跳过。基础动作编辑专项 14 项，三档缩放各 97 项通过。通过磁盘写入失败和重试、动作修改与删除冲突、跨页引用、文本换行、默认字段和类型转换回归。详见 v1.202.0-basic-edit-focus.txt 和 v1.202.0-basic-edit-ui-*.txt。跳过仅用于子进程的用例、交互式热键及真实资源管理器窗口。
- 清除 Qt 环境后隐藏启动独立 ZIP，核对版本、PE 版本、配置创建、文档、CRC 与清单。通过跨卷文件移动、词库、手册、Node 模拟扩展和本机消息握手测试。浏览器前台联测与原版同屏比对未执行。未打包 Qt 翻译文件。
- ActionPanel-1.202.0-win-x64.zip 共 33,986,366 字节，SHA-256 为 27aff924e1469ffb131b59724afb99b393cedaa6f766e35d3adeb3b89d3b9521。EXE SHA-256 为 29b9b8888b23566ec8654f5c75ad71cfbbf4d069e0254ac63377c49bdb1451ea。

### v1.202.0 公开发布核验

- 远端 main 和标签解引用到提交 a3283f4，发布页为 https://github.com/jettcck/ActionPanel/releases/tag/v1.202.0。
- ZIP 和 SHA256SUMS.txt 经公开链接下载，与本地逐字节一致。包内 EXE 摘要及 CRC 通过。记录见外置 v1.202.0-remote-verification.json。

## v1.203.0 打开网址可选择浏览器和 App 模式

- 完整 CTest 7/7 通过，耗时 212.59 秒。离屏搜索专项 239 项通过，含初始化与清理。外置日志为 v1.203.0-package.log 和 v1.203.0-search-offscreen.txt。
- 完整 UI 测试 510 项通过、3 项跳过。打开网址专项 20 项，三档缩放各 101 项通过。覆盖浏览器选择、系统默认兼容、路径变量重命名、外部启动拦截、前台进程识别、隐藏本机网页导航、窗口缩放和释放。详见 v1.203.0-url-browser-focus.txt 和 v1.203.0-url-browser-ui-*.txt。跳过仅用于子进程的用例、交互式热键及真实资源管理器窗口。
- 清除 Qt 环境后隐藏启动独立 ZIP，核对版本、PE 版本、配置创建、文档、CRC 与清单。通过跨卷文件移动、词库、手册、Node 模拟扩展和本机消息握手测试。浏览器前台联测与原版同屏比对未执行。未打包 Qt 翻译文件。
- ActionPanel-1.203.0-win-x64.zip 共 34,000,003 字节，SHA-256 为 60c2656ccce8ef2f8229529a64ae4d365decfc427e16ac6a7a0dd108a8f3bca2。EXE SHA-256 为 ef7a5ce67dc985ec10290032449193502af54bec310fa84fc8cec2c3a1a614c0。

### v1.203.0 公开发布核验

- 远端 main 和标签解引用到提交 44573aa，发布页为 https://github.com/jettcck/ActionPanel/releases/tag/v1.203.0。
- ZIP 和 SHA256SUMS.txt 经公开链接下载，与本地逐字节一致。包内 EXE 摘要及 CRC 通过。记录见外置 v1.203.0-remote-verification.json。

## v1.204.0 运行程序时可设置窗口风格

- 完整 CTest 7/7 通过，耗时 203.26 秒。离屏搜索专项 241 项通过，含初始化与清理。外置日志为 v1.204.0-package.log 和 v1.204.0-search-offscreen.txt。
- 完整 UI 测试 513 项通过、3 项跳过。运行程序窗口风格专项 29 项，三档缩放各 110 项通过。隐藏子进程读回启动标志和工作目录。拦截 Shell 及管理员启动请求，核对显示方式、参数、旧动作、类型切换、取消与撤销。详见 v1.204.0-launch-style-focus.txt 和 v1.204.0-launch-style-ui-*.txt。跳过仅用于子进程的用例、交互式热键及真实资源管理器窗口。
- 清除 Qt 环境后隐藏启动独立 ZIP，核对版本、PE 版本、配置创建、文档、CRC 与清单。通过跨卷文件移动、词库、手册、Node 模拟扩展和本机消息握手测试。浏览器前台联测与原版同屏比对未执行。未打包 Qt 翻译文件。
- ActionPanel-1.204.0-win-x64.zip 共 34,003,902 字节，SHA-256 为 86ff4183b99793d7ad6d085555b8c825624d6f0e88197553bc77a0e6a8e2b877。EXE SHA-256 为 b44a48484949aed177da93380dbc6c3e0aed84c194b7bfe91240ff0dba9734fa。

### v1.204.0 公开发布核验

- 远端 main 和标签解引用到提交 1fc936d，发布页为 https://github.com/jettcck/ActionPanel/releases/tag/v1.204.0。
- ZIP 和 SHA256SUMS.txt 经公开链接下载，与本地逐字节一致。包内 EXE 摘要及 CRC 通过。记录见外置 v1.204.0-remote-verification.json。

## v1.205.0 备用路径支持逐行查找

- 完整 CTest 7/7 通过，耗时 231.16 秒。离屏搜索专项 243 项通过，含初始化与清理。外置日志为 v1.205.0-package.log 和 v1.205.0-search-offscreen.txt。
- 完整 UI 测试 516 项通过、3 项跳过。多行备用路径专项 32 项，三档缩放各 113 项通过。覆盖路径顺序、文件和目录类型、变量解析与重命名、Shell 请求、失败停止、激活键布局和撤销。详见 v1.205.0-launch-paths-focus.txt 和 v1.205.0-launch-paths-ui-*.txt。跳过仅用于子进程的用例、交互式热键及真实资源管理器窗口。
- 清除 Qt 环境后隐藏启动独立 ZIP，核对版本、PE 版本、配置创建、文档、CRC 与清单。通过跨卷文件移动、词库、手册、Node 模拟扩展和本机消息握手测试。浏览器前台联测与原版同屏比对未执行。未打包 Qt 翻译文件。
- ActionPanel-1.205.0-win-x64.zip 共 34,007,057 字节，SHA-256 为 0d05454e8f319bc048305efae2bfecb84a63008d5b18188908cbcef1981f65ff。EXE SHA-256 为 babe95f4ea8ba91db51b7bf583d8f79b5efe37466957f87ce85fbb60b3613b64。

### v1.205.0 公开发布核验

- 远端 main 和标签解引用到提交 9e94565，发布页为 https://github.com/jettcck/ActionPanel/releases/tag/v1.205.0。
- ZIP 和 SHA256SUMS.txt 经公开链接下载，与本地逐字节一致。包内 EXE 摘要及 CRC 通过。记录见外置 v1.205.0-remote-verification.json。

## v1.206.0 用运行程序动作打开文档和目录

- 完整 CTest 7/7 通过，耗时 232.82 秒。离屏搜索专项 245 项通过，含初始化与清理。外置日志为 v1.206.0-package.log 和 v1.206.0-search-offscreen.txt。
- 完整 UI 测试 519 项通过、3 项跳过。文件关联专项 39 项，三档缩放各 116 项通过。拦截文档、目录、快捷方式和备用目录启动请求，核对程序参数、窗口风格、系统图标、选择取消和过期返回。详见 v1.206.0-launch-association-focus.txt 和 v1.206.0-launch-association-ui-*.txt。跳过仅用于子进程的用例、交互式热键及真实资源管理器窗口。
- 清除 Qt 环境后隐藏启动独立 ZIP，核对版本、PE 版本、配置创建、文档、CRC 与清单。通过跨卷文件移动、词库、手册、Node 模拟扩展和本机消息握手测试。浏览器前台联测与原版同屏比对未执行。未打包 Qt 翻译文件。
- ActionPanel-1.206.0-win-x64.zip 共 34,007,937 字节，SHA-256 为 942c509987185f7f2d61c4c4831e7ce3b3f5f9e372297588b81fc20601d904bf。EXE SHA-256 为 95433576b6ec45c98028e9ff3bafa2d25c97db5d871de6c378f15f09de105b3b。

### v1.206.0 公开发布核验

- 远端 main 和标签解引用到提交 8d57110，发布页为 https://github.com/jettcck/ActionPanel/releases/tag/v1.206.0。
- ZIP 和 SHA256SUMS.txt 经公开链接下载，与本地逐字节一致。包内 EXE 摘要及 CRC 通过。记录见外置 v1.206.0-remote-verification.json。

## v1.207.0 长路径自动折行，参数和网址可展开编辑

- 完整 CTest 7/7 通过，耗时 219.65 秒。离屏搜索专项 247 项通过，含初始化与清理。外置日志为 v1.207.0-package.log 和 v1.207.0-search-offscreen.txt。
- 完整 UI 测试 522 项通过、3 项跳过。长路径与展开编辑专项 32 项，三档缩放各 119 项通过。验证路径折行、窗口缩放、类型切换、取消、超长输入、旧内容保护、Ctrl+Enter 和保存后的参数及网址。详见 v1.207.0-basic-expand-focus.txt 和 v1.207.0-basic-expand-ui-*.txt。跳过仅用于子进程的用例、交互式热键及真实资源管理器窗口。
- 清除 Qt 环境后隐藏启动独立 ZIP，核对版本、PE 版本、配置创建、文档、CRC 与清单。通过跨卷文件移动、词库、手册、Node 模拟扩展和本机消息握手测试。浏览器前台联测与原版同屏比对未执行。未打包 Qt 翻译文件。
- ActionPanel-1.207.0-win-x64.zip 共 34,013,110 字节，SHA-256 为 5f6505aabcd48f42e8678f7d03ed2ab046304d243abcd5c3c1f4229f94b4f3b4。EXE SHA-256 为 881e5d1cb41d4dcb53ee029586e42dc253759fcbbbe2f84a4565d9d07bd19b10。

### v1.207.0 公开发布核验

- 远端 main 和标签解引用到提交 ca62f44，发布页为 https://github.com/jettcck/ActionPanel/releases/tag/v1.207.0。
- ZIP 和 SHA256SUMS.txt 经公开链接下载，与本地逐字节一致。包内 EXE 摘要及 CRC 通过。记录见外置 v1.207.0-remote-verification.json。

## v1.208.0 发送文本支持模拟键入和末尾回车

- 完整 CTest 7/7 通过，耗时 214.75 秒。离屏搜索专项 249 项通过，含初始化与清理。外置日志为 v1.208.0-package.log 和 v1.208.0-search-offscreen.txt。
- 完整 UI 测试 525 项通过、3 项跳过。发送文本专项 29 项，三档缩放各 122 项通过。覆盖模拟键入、粘贴和末尾回车命令，验证无目标窗口、旧配置、三处编辑入口、保存取消与撤销重做。详见 v1.208.0-send-text-focus.txt 和 v1.208.0-send-text-ui-*.txt。跳过仅用于子进程的用例、交互式热键及真实资源管理器窗口。
- 清除 Qt 环境后隐藏启动独立 ZIP，核对版本、PE 版本、配置创建、文档、CRC 与清单。通过跨卷文件移动、词库、手册、Node 模拟扩展和本机消息握手测试。浏览器前台联测与原版同屏比对未执行。未打包 Qt 翻译文件。
- ActionPanel-1.208.0-win-x64.zip 共 34,019,280 字节，SHA-256 为 cb79b463126787e1c7423fdd6c2c5f5d6af39480bed5259180e70399860cd274。EXE SHA-256 为 4f8975d1477c0024cf7d815c76e8b59d7055b76f23569188b404e432f1776ed6。

### v1.208.0 公开发布核验

- 远端 main 和标签解引用到提交 c898221，发布页为 https://github.com/jettcck/ActionPanel/releases/tag/v1.208.0。
- ZIP 和 SHA256SUMS.txt 经公开链接下载，与本地逐字节一致。包内 EXE 摘要及 CRC 通过。记录见外置 v1.208.0-remote-verification.json。

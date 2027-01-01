# 续接记录

## v1.182.0 按层级浏览调试日志

- 已发布并回下载核验，提交 4ac92d6。https://github.com/jettcck/ActionPanel/releases/tag/v1.182.0 无需重做。
- 自 v1.140.0 后按标签计 42 轮，距 80 轮检查点还有 38 轮。下一轮对照调试手册，补齐参数来源标记、表达式悬停原文和输出变量映射。核实失败回滚、子程序局部与调用方的区别。继续离屏测试，工程外复用打包与核验目录。

## v1.181.0 运行子程序时跳过内部调试输出

- 已发布并回下载核验，提交 cf9b05f。https://github.com/jettcck/ActionPanel/releases/tag/v1.181.0 无需重做。
- 自 v1.140.0 后按标签计 41 轮，距 80 轮检查点还有 39 轮。下一轮对照调试手册的 HTML 日志步骤头、分组连线、折叠和筛选，保留变量快照与容量限制。继续离屏验证与外置打包。

## v1.180.0 动作内子程序使用情况与定位

- 已发布并回下载核验，提交 6dbad96。https://github.com/jettcck/ActionPanel/releases/tag/v1.180.0 无需重做。
- 自 v1.140.0 后按标签计 40 轮，距 80 轮检查点还有 40 轮。下一轮对照官方调试手册的步骤组和运行子程序选项，核对跳过内部调试、外部断点和运行结果。继续离屏验证与外置打包。

## v1.179.0 网络共享子程序查询与参数预览

- 已发布并回下载核验，提交 febfad0。https://github.com/jettcck/ActionPanel/releases/tag/v1.179.0 无需重做。
- 自 v1.140.0 后按标签计 39 轮，距 80 轮检查点还有 41 轮。下一轮对照 reference/subprogram.md 的动作内子程序与右键菜单，补齐查找使用情况和定位实际引用。公开网页仅提供参数与客户端入口，继续核对可执行定义来源，保留离屏验证与外置打包。

## v1.178.0 本地公共子程序与跨动作调用

- 已发布并回下载核验，提交 a07b186。https://github.com/jettcck/ActionPanel/releases/tag/v1.178.0 无需重做。
- 自 v1.140.0 后按标签计 38 轮，距 80 轮检查点还有 42 轮。下一轮按 reference/subprogram.md 核对网络共享子程序的公开搜索、详情和打开网页。公开网页的参数说明与可执行定义分开处理，继续核实预览、导入和拖放所需的格式。保持离屏测试和项目外复用打包目录。

## v1.177.0 子程序共享列表与词典

- 已发布并回下载核验，提交 67b59b2。https://github.com/jettcck/ActionPanel/releases/tag/v1.177.0 无需重做。
- 自 v1.140.0 后按标签计 37 轮，距 80 轮检查点还有 43 轮。下一轮按 reference/subprogram.md 和 reference/subprogram-management.md 补齐本地公共子程序库、跨动作使用和管理。继续使用离屏测试，项目外复用部署与核验目录，工程保持在 3 GB 内。

## v1.176.0 运行子程序的参数与成功状态

- 已发布并回下载核验，提交 bfa2c6d。https://github.com/jettcck/ActionPanel/releases/tag/v1.176.0 无需重做。
- 自 v1.140.0 后按标签计 36 轮，距 80 轮检查点还有 44 轮。下一轮按 reference/subprogram.md 实现动作内子程序传入列表和词典的共享内容修改、替换分离和嵌套调用。继续离屏测试，部署与验证均复用项目外的目录，工程保持在 3 GB 内。

## v1.175.0 步骤组参数与 WaitAny

- 已发布并回下载核验，提交 cd8b286。https://github.com/jettcck/ActionPanel/releases/tag/v1.175.0 无需重做。
- 自 v1.140.0 后按标签计 35 轮，距 80 轮检查点还有 45 轮。下一轮对照 reference/subprogram.md 和 reference/call-failure.md 的动作内子程序调用、输入输出映射、失败状态和编辑窗口。保持离屏并隐藏启动，项目控制在 3 GB 内，复用项目外的部署和验证目录。

## v1.174.0 每个步骤的多线程与独立上下文

- 已发布并回下载核验，提交 a781ec3。https://github.com/jettcck/ActionPanel/releases/tag/v1.174.0 无需重做。
- 自 v1.140.0 后按标签计 34 轮，距 80 轮检查点还有 46 轮。下一轮按公开步骤组文档对齐多线程和 WaitAny 窗口，以及首个完成后其他分支继续执行的语义。继续离屏测试和隐藏启动，项目小于 3 GB，部署、压缩包和测试日志置于 E 盘工程外，核验后清理副本。

## v1.173.0 赋值窗口与失败处理

- 已发布并回下载核验，提交 d793573。https://github.com/jettcck/ActionPanel/releases/tag/v1.173.0 无需重做。
- 自 v1.140.0 后按标签计 33 轮，距 80 轮检查点还有 47 轮。第 33 轮后按 reference/each.md 对照多线程、线程独立上下文和集合修改语义。默认离屏，测试不呼出桌面窗口，浏览器只做后台握手和 Node 测试。主项目含 .git 和 build 控制在 3 GB 内，部署打包放 E 盘，核验后清理临时副本。

## v1.172.0 跳出循环、跳过后续步骤与停止

- 已发布并回下载核验，提交 62106cd。https://github.com/jettcck/ActionPanel/releases/tag/v1.172.0 无需重做。
- 自 v1.140.0 后按标签计 32 轮，距 80 轮检查点还有 48 轮。第 32 轮后按 reference/assign.md 对齐赋值模块参数、变量输入输出和类型转换，核对列表、词典副本。每个步骤的多线程和独立上下文仍待实现。默认离屏，测试不呼出桌面窗口，定位模块只验证参数，浏览器只做后台握手和 Node 测试。项目目录含 .git、build 控制在 3 GB 内，打包使用工作区外的 -PackageDirectory 和 -ArchiveDirectory，核验后清理临时副本。额外离屏截图可临时设置 QT_QPA_FONTDIR 指向系统 Fonts 目录。

## v1.171.0 每个步骤的列表输入与双输出

- 已发布并回下载核验，提交 21d57e9。https://github.com/jettcck/ActionPanel/releases/tag/v1.171.0 无需重做。
- 自 v1.140.0 后按标签计 31 轮，距 80 轮检查点还有 49 轮。第 31 轮后按 reference/break.md、reference/continue.md、reference/stop.md 对齐跳出循环、跳过后续步骤与停止模块，复核嵌套循环与子程序返回。每个步骤的多线程和上下文隔离另列待实现项。默认离屏，测试不呼出桌面窗口，定位模块只验证参数，浏览器只做后台握手和 Node 测试。项目目录含 .git、build 控制在 3 GB 内，打包使用工作区外的 -PackageDirectory 和 -ArchiveDirectory，核验后清理临时副本。额外离屏截图可临时设置 QT_QPA_FONTDIR 指向系统 Fonts 目录。

## v1.170.0 重复步骤参数与计数输出

- 已发布并回下载核验，提交 61153cc。https://github.com/jettcck/ActionPanel/releases/tag/v1.170.0 无需重做。
- 自 v1.140.0 后按标签计 30 轮，距 80 轮检查点还有 50 轮。第 30 轮后按 reference/each.md 对齐“每个”模块的列表输入、项与计数输出，保留原有按序执行语义，多线程和独立上下文单独核对。默认离屏，测试不呼出桌面窗口，定位模块只验证参数，浏览器只做后台握手和 Node 测试。项目目录含 .git、build 控制在 3 GB 内，打包使用工作区外的 -PackageDirectory 和 -ArchiveDirectory，核验后清理临时副本。额外离屏截图可临时设置 QT_QPA_FONTDIR 指向系统 Fonts 目录。

## v1.169.0 布尔判断表达式助手

- 已发布并回下载核验，提交 d1b18db。https://github.com/jettcck/ActionPanel/releases/tag/v1.169.0 无需重做。
- 自 v1.140.0 后按标签计 29 轮，距 80 轮检查点还有 51 轮。第 29 轮后按 reference/repeat.md 对齐“重复”模块参数和输出，给中止条件接入布尔助手。默认离屏，测试不呼出桌面窗口，定位模块只验证参数，浏览器只做后台握手和 Node 测试。项目目录含 .git、build 控制在 3 GB 内，打包使用工作区外的 -PackageDirectory 和 -ArchiveDirectory，核验后清理临时副本。额外离屏截图可临时设置 QT_QPA_FONTDIR 指向系统 Fonts 目录。

## v1.168.0 变量行编辑与用途图标

- 已发布并回下载核验，提交 9a8abe0。https://github.com/jettcck/ActionPanel/releases/tag/v1.168.0 无需重做。
- 自 v1.140.0 后按标签计 28 轮，距 80 轮检查点还有 52 轮。第 28 轮后按 reference/if.md 核对布尔表达式助手，优先验证本地表达式解析器对比较和文本条件的支持。默认离屏，测试不呼出桌面窗口，定位模块只验证参数，浏览器只做后台握手和 Node 测试。项目目录含 .git、build 控制在 3 GB 内，打包使用工作区外的 -PackageDirectory 和 -ArchiveDirectory，核验后清理临时副本。额外离屏截图可临时设置 QT_QPA_FONTDIR 指向系统 Fonts 目录。

## v1.167.0 动作内子程序导航与删除

- 已发布并回下载核验，提交 fd1f4c4。https://github.com/jettcck/ActionPanel/releases/tag/v1.167.0 无需重做。
- 自 v1.140.0 后按标签计 27 轮，距 80 轮检查点还有 53 轮。第 27 轮后按 reference/xaction-editor.md 和变量相关公开文档核对变量列表行内编辑、删除和输入输出标记。默认离屏，测试不呼出桌面窗口，定位模块只验证参数，浏览器只做后台握手和 Node 测试。项目目录含 .git、build 控制在 3 GB 内，打包使用工作区外的 -PackageDirectory 和 -ArchiveDirectory，核验后清理临时副本。额外离屏截图可临时设置 QT_QPA_FONTDIR 指向系统 Fonts 目录。

## v1.166.0 模板动作与步骤行编辑

- 已发布并回下载核验，提交 982bc19。https://github.com/jettcck/ActionPanel/releases/tag/v1.166.0 无需重做。
- 自 v1.140.0 后按标签计 26 轮，距 80 轮检查点还有 54 轮。第 26 轮后按 reference/subprogram.md 核对子程序列表的打开、编辑、删除入口和步骤行打开子程序。默认离屏，测试不呼出桌面窗口，定位模块只验证参数，浏览器只做后台握手和 Node 测试。项目目录含 .git、build 控制在 3 GB 内，打包使用工作区外的 -PackageDirectory 和 -ArchiveDirectory，核验后清理临时副本。额外离屏截图可临时设置 QT_QPA_FONTDIR 指向系统 Fonts 目录。

## v1.165.0 单分支条件与组合动作保存

- 已发布并回下载核验，提交 4e76ff4。https://github.com/jettcck/ActionPanel/releases/tag/v1.165.0 无需重做。
- 自 v1.140.0 后按标签计 25 轮，距 80 轮检查点还有 55 轮。第 25 轮后按 reference/xaction-editor.md 继续核对 _template_ 模板动作、步骤左侧蓝色选中线和步骤行编辑、删除图标。默认离屏，测试不呼出桌面窗口，定位模块只验证参数，浏览器只做后台握手和 Node 测试。项目目录含 .git、build 控制在 3 GB 内，打包使用工作区外的 -PackageDirectory 和 -ArchiveDirectory，核验后清理临时副本。额外离屏截图可临时设置 QT_QPA_FONTDIR 指向系统 Fonts 目录。

## v1.164.0 组合动作工具箱与模块收藏夹

- 已发布并回下载核验，提交 eabc42d。https://github.com/jettcck/ActionPanel/releases/tag/v1.164.0 无需重做。
- 自 v1.140.0 后按标签计 24 轮，距 80 轮检查点还有 56 轮。第 24 轮后按 reference/xaction-editor.md 继续核对步骤列表的单分支如果、清空动作和显式保存，保留 Ctrl+S 历史备份。默认离屏，测试不呼出桌面窗口，定位模块只验证参数，浏览器只做后台握手和 Node 测试。项目目录含 .git、build 控制在 3 GB 内，打包使用工作区外的 -PackageDirectory 和 -ArchiveDirectory，核验后清理临时副本。额外离屏截图可临时设置 QT_QPA_FONTDIR 指向系统 Fonts 目录。

## v1.163.0 组合动作历史版本与本地备份

- 已发布并回下载核验，提交 023adc4。https://github.com/jettcck/ActionPanel/releases/tag/v1.163.0 无需重做。
- 自 v1.140.0 后按标签计 23 轮，距 80 轮检查点还有 57 轮。第 23 轮后按 reference/xaction-editor.md 查缺补漏，优先处理模块工具箱的收藏夹、排序和拼音搜索。默认离屏，测试不呼出桌面窗口，定位模块只验证参数，浏览器只做后台握手和 Node 测试。项目目录含 .git、build 控制在 3 GB 内，打包使用工作区外的 -PackageDirectory 和 -ArchiveDirectory，核验后清理临时副本。额外离屏截图可临时设置 QT_QPA_FONTDIR 指向系统 Fonts 目录。

## v1.162.0 悬浮按钮粘连与联动移动

- 已发布并回下载核验，提交 139a342。https://github.com/jettcck/ActionPanel/releases/tag/v1.162.0 无需重做。
- 自 v1.140.0 后按标签计 22 轮，距 80 轮检查点还有 58 轮。第 22 轮后对照常规页的网络和数据、组合动作定时备份和关闭编辑器时保存本地历史，先核对已有历史版本功能。默认离屏，测试不呼出桌面窗口，定位模块只验证参数，浏览器只做后台握手和 Node 测试。项目目录含 .git、build 控制在 3 GB 内，打包使用工作区外的 -PackageDirectory 和 -ArchiveDirectory，核验后清理临时副本。额外离屏截图可临时设置 QT_QPA_FONTDIR 指向系统 Fonts 目录。

## v1.161.0 悬浮动作按钮与悬浮动作页

- 已发布并回下载核验，提交 c968ecb。https://github.com/jettcck/ActionPanel/releases/tag/v1.161.0 无需重做。
- 自 v1.140.0 后按标签计 21 轮，距 80 轮检查点还有 59 轮。第 21 轮后核对悬浮按钮粘连、联动移动和右 Shift 调试，再处理悬浮动作页背景、常规页其他选项。默认离屏，测试不呼出桌面窗口，定位模块只验证参数，浏览器只做后台握手和 Node 测试。项目目录含 .git、build 控制在 3 GB 内，打包使用工作区外的 -PackageDirectory 和 -ArchiveDirectory，核验后清理临时副本。额外离屏截图可临时设置 QT_QPA_FONTDIR 指向系统 Fonts 目录。

## v1.160.0 腰栏应用图标与托盘设置

- 已发布并回下载核验，提交 df1e444。https://github.com/jettcck/ActionPanel/releases/tag/v1.160.0 无需重做。
- 自 v1.140.0 后按标签计 20 轮，距 80 轮检查点还有 60 轮。第 20 轮后核对“常规”中悬浮按钮与动作页自动恢复、默认绑定当前进程和其他设置缺口。默认离屏，测试不呼出桌面窗口，定位模块只验证参数，浏览器只做后台握手和 Node 测试。项目目录含 .git、build 控制在 3 GB 内，打包使用工作区外的 -PackageDirectory 和 -ArchiveDirectory，核验后清理临时副本。额外离屏截图可临时设置 QT_QPA_FONTDIR 指向系统 Fonts 目录。

## v1.159.0 动作触发按键与设置页记忆

- 已发布并回下载核验，提交 3c3549f。https://github.com/jettcck/ActionPanel/releases/tag/v1.159.0 无需重做。
- 自 v1.140.0 后按标签计 19 轮，距 80 轮检查点还有 61 轮。第 19 轮后对照常规页剩余选项，优先核对上下文进程图标、托盘图标颜色和显示启动完成提示。默认离屏，测试不呼出桌面窗口，定位模块只验证参数，浏览器只做后台握手和 Node 测试。项目目录含 .git、build 控制在 3 GB 内，打包使用工作区外的 -PackageDirectory 和 -ArchiveDirectory，核验后清理临时副本。额外离屏截图可临时设置 QT_QPA_FONTDIR 指向系统 Fonts 目录。

## v1.158.0 面板循环翻页与空白按钮菜单开关

- 已发布并回下载核验，提交 4b3fc49。https://github.com/jettcck/ActionPanel/releases/tag/v1.158.0 无需重做。
- 自 v1.140.0 后按标签计 18 轮，距 80 轮检查点还有 62 轮。第 18 轮后核对弹出面板的动作触发按键、常规页记住设置窗口最后打开的页面及其余缺口。 默认离屏，测试不主动呼出桌面窗口，定位模块只验证参数，浏览器只做后台握手和 Node 测试。项目目录含 .git、build 控制在 3 GB 内，打包使用工作区外的 -PackageDirectory 和 -ArchiveDirectory，核验后清理临时副本。 额外离屏截图可临时设置 QT_QPA_FONTDIR 指向系统 Fonts 目录，避免字形显示为方框，毋须复制字体。

## v1.157.0 不按键画圈呼出面板

- 已发布并回下载核验，提交 03f7c93。https://github.com/jettcck/ActionPanel/releases/tag/v1.157.0 无需重做。
- 自 v1.140.0 后按标签计 17 轮，距 80 轮检查点还有 63 轮。第 17 轮后继续核对常规页翻页循环、点击空位显示创建动作菜单及动作触发按键。 默认离屏，测试不主动呼出桌面窗口，定位模块只验证参数，浏览器只做后台握手和 Node 测试。项目目录含 .git、build 控制在 3 GB 内，打包使用工作区外的 -PackageDirectory 和 -ArchiveDirectory，核验后清理临时副本。 额外离屏截图可临时设置 QT_QPA_FONTDIR 指向系统 Fonts 目录，避免字形显示为方框，毋须复制字体。

## v1.156.0 长按中键、长按右键和按右键移动

- 已发布并回下载核验，提交 28c1287。https://github.com/jettcck/ActionPanel/releases/tag/v1.156.0 无需重做。
- 自 v1.140.0 后按标签计 16 轮，距 80 轮检查点还有 64 轮。第 16 轮后核对不按键画圈、长按拖动和常规页其余选项。 默认离屏，测试不主动呼出桌面窗口，定位模块只验证参数，浏览器只做后台握手和 Node 测试。项目目录含 .git、build 控制在 3 GB 内，打包使用工作区外的 -PackageDirectory 和 -ArchiveDirectory，核验后清理临时副本。 额外离屏截图可临时设置 QT_QPA_FONTDIR 指向系统 Fonts 目录，避免字形显示为方框，毋须复制字体。

## v1.155.0 面板底部快捷添加黑名单与常规设置页

- 已发布并回下载核验，提交 739f9a9。https://github.com/jettcck/ActionPanel/releases/tag/v1.155.0 无需重做。
- 自 v1.140.0 后按标签计 15 轮，距 80 轮检查点还有 65 轮。第 15 轮后继续核对长按中键、长按右键、右键移动、画圈与常规设置操作参数。 默认离屏，测试不主动呼出桌面窗口，定位模块只验证参数，浏览器只做后台握手和 Node 测试。项目目录含 .git、build 控制在 3 GB 内，打包使用工作区外的 -PackageDirectory 和 -ArchiveDirectory，核验后清理临时副本。 额外离屏截图可临时设置 QT_QPA_FONTDIR 指向系统 Fonts 目录，避免字形显示为方框，毋须复制字体。

## v1.154.0 应用黑名单与全屏禁用选项

- 已发布并回下载核验，提交 87eac96。https://github.com/jettcck/ActionPanel/releases/tag/v1.154.0 无需重做。
- 自 v1.140.0 后按标签计 14 轮，距 80 轮检查点还有 66 轮。第 14 轮后继续核对面板快捷添加黑名单、长按、右键移动和画圈。 默认离屏，测试不主动呼出桌面窗口，定位模块只验证参数，浏览器只做后台握手和 Node 测试。项目目录含 .git、build 控制在 3 GB 内，打包使用工作区外的 -PackageDirectory 和 -ArchiveDirectory，核验后清理临时副本。 额外离屏截图可临时设置 QT_QPA_FONTDIR 指向系统 Fonts 目录，避免字形显示为方框，毋须复制字体。

## v1.153.0 按住鼠标呼出面板，移到动作后松开执行

- 已发布并回下载核验，提交 e0f7a74。https://github.com/jettcck/ActionPanel/releases/tag/v1.153.0 无需重做。
- 自 v1.140.0 后按标签计 13 轮，距 80 轮检查点还有 67 轮。第 13 轮后继续核对长按、右键移动、画圈和触发黑名单。 默认离屏，测试不主动呼出桌面窗口，定位模块只验证参数，浏览器只做后台握手和 Node 测试。项目目录含 .git、build 控制在 3 GB 内，打包使用工作区外的 -PackageDirectory 和 -ArchiveDirectory，核验后清理临时副本。 额外离屏截图可临时设置 QT_QPA_FONTDIR 指向系统 Fonts 目录，避免字形显示为方框，毋须复制字体。

## v1.152.0 键盘呼出面板时选择鼠标所在窗口

- 已发布并回下载核验，提交 ccb5fd7。https://github.com/jettcck/ActionPanel/releases/tag/v1.152.0 无需重做。
- 自 v1.140.0 后按标签计 12 轮，距 80 轮检查点还有 68 轮。第 12 轮后继续核对松开执行、长按、右键移动和触发黑名单。 默认离屏，测试不主动呼出桌面窗口，定位模块只验证参数，浏览器只做后台握手和 Node 测试。项目目录含 .git、build 控制在 3 GB 内，打包使用工作区外的 -PackageDirectory 和 -ArchiveDirectory，核验后清理临时副本。 额外离屏截图可临时设置 QT_QPA_FONTDIR 指向系统 Fonts 目录，避免字形显示为方框，毋须复制字体。

## v1.151.0 弹出面板的鼠标选项与按键测试区

- 已发布并回下载核验，提交 22708bf。https://github.com/jettcck/ActionPanel/releases/tag/v1.151.0 无需重做。
- 自 v1.140.0 后按标签计 11 轮，距 80 轮检查点还有 69 轮。第 11 轮后继续核对弹出面板的长按、松开执行、窗口激活与应用黑名单。 默认离屏，测试不主动呼出桌面窗口，定位模块只验证参数，浏览器只做后台握手和 Node 测试。项目目录含 .git、build 控制在 3 GB 内，打包使用工作区外的 -PackageDirectory 和 -ArchiveDirectory，核验后清理临时副本。 额外离屏截图可临时设置 QT_QPA_FONTDIR 指向系统 Fonts 目录，避免字形显示为方框，毋须复制字体。

## v1.150.0 设置窗口的分类图标、筛选和页内帮助

- 已发布并回下载核验，提交 c0e3506。https://github.com/jettcck/ActionPanel/releases/tag/v1.150.0 无需重做。
- 自 v1.140.0 后按标签计 10 轮，距 80 轮检查点还有 70 轮。第 10 轮后继续核对弹出面板的鼠标和键盘选项、按键测试区、触发黑名单和工作流差异。 默认离屏，测试不主动呼出桌面窗口，定位模块只验证参数，浏览器只做后台握手和 Node 测试。项目目录含 .git、build 控制在 3 GB 内，打包使用工作区外的 -PackageDirectory 和 -ArchiveDirectory，核验后清理临时副本。 额外离屏截图可临时设置 QT_QPA_FONTDIR 指向系统 Fonts 目录，避免字形显示为方框，毋须复制字体。

## v1.149.0 独立的功能快捷键设置页

- 已发布并回下载核验，提交 f66a25b。https://github.com/jettcck/ActionPanel/releases/tag/v1.149.0 无需重做。
- 自 v1.140.0 后按标签计 9 轮，距 80 轮检查点还有 71 轮。第 9 轮后继续核对面板页布局、设置导航、触发黑名单与工作流差异。 默认离屏，测试不主动呼出桌面窗口，定位模块只验证参数，浏览器只做后台握手和 Node 测试。项目目录含 .git、build 控制在 3 GB 内，打包使用工作区外的 -PackageDirectory 和 -ArchiveDirectory，核验后清理临时副本。 额外离屏截图可临时设置 QT_QPA_FONTDIR 指向系统 Fonts 目录，避免字形显示为方框，毋须复制字体。

## v1.148.0 应用操作的五个输入框支持筛选和创建变量

- 已发布并回下载核验，提交 7ce9df3。https://github.com/jettcck/ActionPanel/releases/tag/v1.148.0 无需重做。
- 自 v1.140.0 后按标签计 8 轮，距 80 轮检查点还有 72 轮。第 8 轮后继续核对功能快捷键、动作页布局与操作选择器差异。 默认离屏，测试不主动呼出桌面窗口，定位模块只验证参数，浏览器只做后台握手和 Node 测试。项目目录含 .git、build 控制在 3 GB 内，打包使用工作区外的 -PackageDirectory 和 -ArchiveDirectory，核验后清理临时副本。 额外离屏截图可临时设置 QT_QPA_FONTDIR 指向系统 Fonts 目录，避免字形显示为方框，毋须复制字体。

## v1.147.0 工作流与快捷键支持运行最后使用的动作

- 已发布并回下载核验，提交 0a6e9df。https://github.com/jettcck/ActionPanel/releases/tag/v1.147.0 无需重做。
- 自 v1.140.0 后按标签计 7 轮，距 80 轮检查点还有 73 轮。第 7 轮后继续核对应用操作输入参数、功能快捷键与面板差异。 默认离屏，测试不主动呼出桌面窗口，定位模块只验证参数，浏览器只做后台握手和 Node 测试。项目目录含 .git、build 控制在 3 GB 内，打包使用工作区外的 -PackageDirectory 和 -ArchiveDirectory，核验后清理临时副本。 额外离屏截图可临时设置 QT_QPA_FONTDIR 指向系统 Fonts 目录，避免字形显示为方框，毋须复制字体。

## v1.146.0 选字浮标与文本悬浮窗动作页

- 已发布并回下载核验，提交 fb1b2bf。https://github.com/jettcck/ActionPanel/releases/tag/v1.146.0 无需重做。
- 自 v1.140.0 后按标签计 6 轮，距 80 轮检查点还有 74 轮。第 6 轮后继续核对运行最后使用的动作、应用操作参数和动作页布局。 默认离屏，测试不主动呼出桌面窗口，定位模块只验证参数，浏览器只做后台握手和 Node 测试。项目目录含 .git、build 控制在 3 GB 内，打包使用工作区外的 -PackageDirectory 和 -ArchiveDirectory，核验后清理临时副本。 额外离屏截图可临时设置 QT_QPA_FONTDIR 指向系统 Fonts 目录，避免字形显示为方框，毋须复制字体。

## v1.145.0 桌面仪表盘同时展开全局与场景动作页

- 已发布并回下载核验，提交 0b0036e。https://github.com/jettcck/ActionPanel/releases/tag/v1.145.0 无需重做。
- 自 v1.140.0 后按标签计 5 轮，距 80 轮检查点还有 75 轮。第 5 轮后继续核对文本悬浮窗、动作页布局和应用操作剩余项。 默认离屏，测试不主动呼出桌面窗口，定位模块只验证参数，浏览器只做后台握手和 Node 测试。项目目录含 .git、build 控制在 3 GB 内，打包使用工作区外的 -PackageDirectory 和 -ArchiveDirectory，核验后清理临时副本。 额外离屏截图可临时设置 QT_QPA_FONTDIR 指向系统 Fonts 目录，避免字形显示为方框，毋须复制字体。

## v1.144.0 应用操作的输出变量支持筛选和就地创建

- 已发布并回下载核验，提交 a23ad4d。https://github.com/jettcck/ActionPanel/releases/tag/v1.144.0 无需重做。
- 自 v1.140.0 后按标签计 4 轮，距 80 轮检查点还有 76 轮。第 4 轮后继续核对应用操作的文本参数变量选择、公共子程序和其余操作。 默认离屏，测试不主动呼出桌面窗口，定位模块只验证参数，浏览器只做后台握手和 Node 测试。项目目录含 .git、build 控制在 3 GB 内，打包使用工作区外的 -PackageDirectory 和 -ArchiveDirectory，核验后清理临时副本。 额外离屏截图可临时设置 QT_QPA_FONTDIR 指向系统 Fonts 目录，避免字形显示为方框，毋须复制字体。

## v1.143.0 应用操作支持筛选动作、场景和动作页并回填 ID

- 已发布并回下载核验，提交 5c8e93a。https://github.com/jettcck/ActionPanel/releases/tag/v1.143.0 无需重做。
- 自 v1.140.0 后按标签计 3 轮，距 80 轮检查点还有 77 轮。第 3 轮后继续核对输出变量的筛选与创建、公共子程序和其余操作。 默认离屏，测试不主动呼出桌面窗口，定位模块只验证参数，浏览器只做后台握手和 Node 测试。项目目录含 .git、build 控制在 3 GB 内，打包使用工作区外的 -PackageDirectory 和 -ArchiveDirectory，核验后清理临时副本。 额外离屏截图可临时设置 QT_QPA_FONTDIR 指向系统 Fonts 目录，避免字形显示为方框，毋须复制字体。

## v1.142.0 悬浮动作支持拖动准星选取屏幕坐标

- 已发布并回下载核验，提交 9aa32cf。https://github.com/jettcck/ActionPanel/releases/tag/v1.142.0 无需重做。
- 自 v1.140.0 后按标签计 2 轮，距 80 轮检查点还有 78 轮。第 2 轮后继续核对操作参数扩展编辑、公共子程序和其余操作。 默认离屏，测试不主动呼出桌面窗口，定位模块只验证参数，浏览器只做后台握手和 Node 测试。项目目录含 .git、build 控制在 3 GB 内，打包使用工作区外的 -PackageDirectory 和 -ArchiveDirectory，核验后清理临时副本。 额外离屏截图可临时设置 QT_QPA_FONTDIR 指向系统 Fonts 目录，避免字形显示为方框，毋须复制字体。

## v1.141.0 操作类型支持变量、表达式和就地创建变量

- 已发布并回下载核验，提交 d8cd586。https://github.com/jettcck/ActionPanel/releases/tag/v1.141.0 无需重做。
- 自 v1.140.0 后按标签计 1 轮，距 80 轮检查点还有 79 轮。新周期第 1 轮后核对操作类型的剩余条目、公共子程序和屏幕取点。 默认离屏，测试不主动呼出桌面窗口，定位模块只验证参数，浏览器只做后台握手和 Node 测试。项目目录含 .git、build 控制在 3 GB 内，打包使用工作区外的 -PackageDirectory 和 -ArchiveDirectory，核验后清理临时副本。 额外离屏截图可临时设置 QT_QPA_FONTDIR 指向系统 Fonts 目录，避免字形显示为方框，毋须复制字体。

## v1.140.0 操作类型列表调整顺序并支持键盘翻页

- 已发布并回下载核验，提交 afb2ffa。https://github.com/jettcck/ActionPanel/releases/tag/v1.140.0 无需重做。

## 第 80 轮压缩续接摘要 · v1.140.0

- 本周期从 v1.60.0 之后计数。v1.61.0 至 v1.140.0 共 80 个版本。下周期从 v1.140.0 后计数，v1.141.0 为第 1 轮。整体复刻尚未完成。
- v1.61.0 至 v1.89.0 补了搜索设置、动作直达词、文本片段、应用和文件索引、网络补全、Everything、浏览器接入、手册与离线词典。v1.90.0 至 v1.119.0 重点为文件菜单、浮窗、分组、浏览器标签和历史、拼音混输、跨卷普通文件及更新期间保持选中。
- v1.120.0 至 v1.129.0 处理文本指令优先级、实时搜索、提示层和菜单。v1.130.0 至 v1.140.0 增加工作流窗口与场景控制、编辑器分组和输出、动作信息、类型检索、悬浮管理、暂停与停止、剪贴板菜单和键盘复位。配置沿用 searchControl，关键入口在 src/datamodules.cpp、src/workflowwindow.cpp 和 src/controller.cpp。
- 先核对 git status、main、标签和 GitHub 正式发布。标签指向功能提交，其后是核验提交。逐版结果见 VERIFICATION.md 和 artifacts/v版本号-remote-verification.json。下一轮从操作类型的变量与表达式、创建变量、公共子程序、屏幕取点等缺口择一。文件菜单、跨盘目录、插件、云端与界面差异仍按 ALIGNMENT.md 和 reference/feature-matrix.md 核对。
- 工作区为 C++20、Qt 6.8.3 和 MSVC 2022 的 ActionPanel，保留原版安装和用户配置。仅用 Qt offscreen、独立配置与 --hidden。测试不主动弹出资源管理器或浏览器，不使用真实剪贴板、物理按键，桌面、多屏和前台联测未执行。Qt 翻译包未包含。
- 每轮单独正式发布，回下载 ZIP 和 SHA256SUMS.txt 核验后再清理临时副本。项目含 .git、build 保持在 3 GB 内。使用 scripts/build.ps1 的 -PackageDirectory 和 -ArchiveDirectory 将打包目录放到项目外。未核实的历史备份保留。


## v1.139.0 托盘和组合动作可重置键盘状态

- 已发布并回下载核验，提交 4fde991。https://github.com/jettcck/ActionPanel/releases/tag/v1.139.0 无需重做。
- 自 v1.60.0 后按标签计 79 轮，距 80 轮检查点还有 1 轮。第 79 轮后核对第 80 轮操作列表顺序与视觉差异，整理压缩检查点。真实桌面、多屏和按键释放未执行。 默认离屏，测试不主动呼出桌面窗口，定位模块只验证参数，浏览器只做后台握手和 Node 测试。项目目录含 .git、build 控制在 3 GB 内，打包使用工作区外的 -PackageDirectory 和 -ArchiveDirectory，核验后清理临时副本。 额外离屏截图可临时设置 QT_QPA_FONTDIR 指向系统 Fonts 目录，避免字形显示为方框，毋须复制字体。

## v1.138.0 组合动作可显示剪贴板上下文菜单

- 已发布并回下载核验，提交 786d9c7。https://github.com/jettcck/ActionPanel/releases/tag/v1.138.0 无需重做。
- 自 v1.60.0 后按标签计 78 轮，距 80 轮检查点还有 2 轮。第 78 轮后核对键盘状态、托盘菜单与设置选项，继续补功能差异。真实桌面和多屏待核。 默认离屏，测试不主动呼出桌面窗口，定位模块只验证参数，浏览器只做后台握手和 Node 测试。项目目录含 .git、build 控制在 3 GB 内，打包使用工作区外的 -PackageDirectory 和 -ArchiveDirectory，核验后清理临时副本。 额外离屏截图可临时设置 QT_QPA_FONTDIR 指向系统 Fonts 目录，避免字形显示为方框，毋须复制字体。

## v1.137.0 组合动作接入暂停恢复与停止运行

- 已发布并回下载核验，提交 89c2c59。https://github.com/jettcck/ActionPanel/releases/tag/v1.137.0 无需重做。
- 自 v1.60.0 后按标签计 77 轮，距 80 轮检查点还有 3 轮。第 77 轮后优先补剪贴板上下文菜单、面板启动参数和托盘操作。真实桌面、多屏和后台动作忽略选项待核。 默认离屏，测试不主动呼出桌面窗口，定位模块只验证参数，浏览器只做后台握手和 Node 测试。项目目录含 .git、build 控制在 3 GB 内，打包使用工作区外的 -PackageDirectory 和 -ArchiveDirectory，核验后清理临时副本。 额外离屏截图可临时设置 QT_QPA_FONTDIR 指向系统 Fonts 目录，避免字形显示为方框，毋须复制字体。

## v1.136.0 托盘与组合动作可关闭所有悬浮按钮

- 已发布并回下载核验，提交 0edb9ba。https://github.com/jettcck/ActionPanel/releases/tag/v1.136.0 无需重做。
- 自 v1.60.0 后按标签计 76 轮，距 80 轮检查点还有 4 轮。第 76 轮后优先核对暂停恢复、停止动作、托盘与公共子程序。真实桌面、取点与多屏待核。 默认离屏，测试不主动呼出桌面窗口，定位模块只验证参数，浏览器只做后台握手和 Node 测试。项目目录含 .git、build 控制在 3 GB 内，打包使用工作区外的 -PackageDirectory 和 -ArchiveDirectory，核验后清理临时副本。 额外离屏截图可临时设置 QT_QPA_FONTDIR 指向系统 Fonts 目录，避免字形显示为方框，毋须复制字体。

## v1.135.0 组合动作可在指定坐标创建悬浮动作

- 已发布并回下载核验，提交 1ea8c5e。https://github.com/jettcck/ActionPanel/releases/tag/v1.135.0 无需重做。
- 自 v1.60.0 后按标签计 75 轮，距 80 轮检查点还有 5 轮。第 75 轮后优先核对关闭所有悬浮按钮、取点和公共子程序等差距。真实桌面和多屏待核。 默认离屏，测试不主动呼出桌面窗口，定位模块只验证参数，浏览器只做后台握手和 Node 测试。项目目录含 .git、build 控制在 3 GB 内，打包使用工作区外的 -PackageDirectory 和 -ArchiveDirectory，核验后清理临时副本。 额外离屏截图可临时设置 QT_QPA_FONTDIR 指向系统 Fonts 目录，避免字形显示为方框，毋须复制字体。

## v1.134.0 组合动作可切换所有悬浮按钮的显示状态

- 已发布并回下载核验，提交 853720d。https://github.com/jettcck/ActionPanel/releases/tag/v1.134.0 无需重做。
- 自 v1.60.0 后按标签计 74 轮，距 80 轮检查点还有 6 轮。第 74 轮后优先补悬浮动作的坐标定位和动作选择，核对关闭全部、公共子程序和类型变量。真实桌面待核。 默认离屏，测试不主动呼出桌面窗口，定位模块只验证参数，浏览器只做后台握手和 Node 测试。项目目录含 .git、build 控制在 3 GB 内，打包使用工作区外的 -PackageDirectory 和 -ArchiveDirectory，核验后清理临时副本。 额外离屏截图可临时设置 QT_QPA_FONTDIR 指向系统 Fonts 目录，避免字形显示为方框，毋须复制字体。

## v1.133.0 应用操作类型可按中文名称或英文代码检索

- 已发布并回下载核验，提交 ea463f3。https://github.com/jettcck/ActionPanel/releases/tag/v1.133.0 无需重做。
- 自 v1.60.0 后按标签计 73 轮，距 80 轮检查点还有 7 轮。第 73 轮后优先核对悬浮动作、切换悬浮按钮和公共子程序。操作类型动态变量、跨卷目录与真实桌面待核。 默认离屏，测试不主动呼出桌面窗口，定位模块只验证参数，浏览器只做后台握手和 Node 测试。项目目录含 .git、build 控制在 3 GB 内，打包使用工作区外的 -PackageDirectory 和 -ArchiveDirectory，核验后清理临时副本。 额外离屏截图可临时设置 QT_QPA_FONTDIR 指向系统 Fonts 目录，避免字形显示为方框，毋须复制字体。

## v1.132.0 组合动作可编辑指定动作和按 ID 读取标题与图标

- 已发布并回下载核验，提交 d10fbab。https://github.com/jettcck/ActionPanel/releases/tag/v1.132.0 无需重做。
- 自 v1.60.0 后按标签计 72 轮，距 80 轮检查点还有 8 轮。第 72 轮后优先核对操作类型下拉框检索、悬浮按钮与公共子程序。文件菜单与跨卷目录、真实桌面待核。 默认离屏，测试不主动呼出桌面窗口，定位模块只验证参数，浏览器只做后台握手和 Node 测试。项目目录含 .git、build 控制在 3 GB 内，打包使用工作区外的 -PackageDirectory 和 -ArchiveDirectory，核验后清理临时副本。 额外离屏截图可临时设置 QT_QPA_FONTDIR 指向系统 Fonts 目录，避免字形显示为方框，毋须复制字体。

## v1.131.0 应用操作编辑器支持折叠分组和失败结果输出

- 已发布并回下载核验，提交 cb538fa。https://github.com/jettcck/ActionPanel/releases/tag/v1.131.0 无需重做。
- 自 v1.60.0 后按标签计 71 轮，距 80 轮检查点还有 9 轮。第 71 轮后优先核对手册操作类型下拉框检索、编辑指定动作、按 ID 读取动作信息和悬浮按钮。文件菜单与跨卷目录、真实桌面待核。 默认离屏，测试不主动呼出桌面窗口，定位模块只验证参数，浏览器只做后台握手和 Node 测试。项目目录含 .git、build 控制在 3 GB 内，打包使用工作区外的 -PackageDirectory 和 -ArchiveDirectory，核验后清理临时副本。 额外离屏截图可临时设置 QT_QPA_FONTDIR 指向系统 Fonts 目录，避免字形显示为方框，毋须复制字体。

## v1.130.0 组合动作可打开面板、轮盘和管理窗口并切换场景

- 已发布并回下载核验，提交 86efd47。https://github.com/jettcck/ActionPanel/releases/tag/v1.130.0 无需重做。
- 自 v1.60.0 后按标签计 70 轮，距 80 轮检查点还有 10 轮。第 70 轮后按 Quicker 操作手册补操作编辑器的常规、输出到变量、其它、失败后停止和错误消息，再核对编辑指定动作、按 ID 读取动作信息和悬浮按钮管理等操作。文件菜单、跨卷目录待核。 默认离屏，测试不主动呼出桌面窗口，定位模块只验证参数，浏览器只做后台握手和 Node 测试。项目目录含 .git、build 控制在 3 GB 内，打包使用工作区外的 -PackageDirectory 和 -ArchiveDirectory，核验后清理临时副本。 额外离屏截图可临时设置 QT_QPA_FONTDIR 指向系统 Fonts 目录，避免字形显示为方框，毋须复制字体。

## v1.129.0 搜索框右键菜单按编辑、搜索和设置分组

- 已发布并回下载核验，提交 536bbe5。https://github.com/jettcck/ActionPanel/releases/tag/v1.129.0 无需重做。
- 自 v1.60.0 后按标签计 69 轮，距 80 轮检查点还有 11 轮。第 69 轮后文件搜索手册仅展示“移动到...”入口，最近目录规则待核。优先按公开的 Quicker 操作手册补工作流配置窗口、场景管理和轮盘等入口，再核查文件菜单与跨卷目录。 默认离屏，测试不主动呼出桌面窗口，定位模块只验证参数，浏览器只做后台握手和 Node 测试。项目目录含 .git、build 控制在 3 GB 内，打包使用工作区外的 -PackageDirectory 和 -ArchiveDirectory，核验后清理临时副本。 额外离屏截图可临时设置 QT_QPA_FONTDIR 指向系统 Fonts 目录，避免字形显示为方框，毋须复制字体。

## v1.128.0 搜索提示按全局来源、功能和触发词分栏显示

- 已发布并回下载核验，提交 f8376ea。https://github.com/jettcck/ActionPanel/releases/tag/v1.128.0 无需重做。
- 自 v1.60.0 后按标签计 68 轮，距 80 轮检查点还有 12 轮。第 68 轮后优先核查手册搜索框右键菜单、窗口与快捷入口的对应关系。 默认离屏，测试不主动呼出桌面窗口，定位模块只验证参数，浏览器只做后台握手和 Node 测试。项目目录含 .git、build 控制在 3 GB 内，打包使用工作区外的 -PackageDirectory 和 -ArchiveDirectory，核验后清理临时副本。 额外离屏截图可临时设置 QT_QPA_FONTDIR 指向系统 Fonts 目录，避免字形显示为方框，毋须复制字体。

## v1.127.0 搜索结果和菜单支持 Windows 文件图标与本地图片预览

- 已发布并回下载核验，提交 5ed0c2e。https://github.com/jettcck/ActionPanel/releases/tag/v1.127.0 无需重做。
- 自 v1.60.0 后按标签计 67 轮，距 80 轮检查点还有 13 轮。第 67 轮后优先核查手册 F1 搜索提示三栏浮层、启用来源、触发词条件和快捷键，再核查窗口菜单。 默认离屏，测试不主动呼出桌面窗口，定位模块只验证参数，浏览器只做后台握手和 Node 测试。项目目录含 .git、build 控制在 3 GB 内，打包使用工作区外的 -PackageDirectory 和 -ArchiveDirectory，核验后清理临时副本。 额外离屏截图可临时设置 QT_QPA_FONTDIR 指向系统 Fonts 目录，避免字形显示为方框，毋须复制字体。

## v1.126.0 工作流可直接打开、切换和关闭实时搜索

- 已发布并回下载核验，提交 2d87fa4。https://github.com/jettcck/ActionPanel/releases/tag/v1.126.0 无需重做。
- 自 v1.60.0 后按标签计 66 轮，距 80 轮检查点还有 14 轮。第 66 轮后继续核对实时搜索文件类型图标、本地预览以及搜索窗口菜单。 默认离屏，测试不主动呼出桌面窗口，定位模块只验证参数，浏览器只做后台握手和 Node 测试。项目目录含 .git、build 控制在 3 GB 内，打包使用工作区外的 -PackageDirectory 和 -ArchiveDirectory，核验后清理临时副本。 额外离屏截图可临时设置 QT_QPA_FONTDIR 指向系统 Fonts 目录，避免字形显示为方框，毋须复制字体。

## v1.125.0 实时搜索支持彩色矢量图标、文字和动作图标

- 已发布并回下载核验，提交 264814f。https://github.com/jettcck/ActionPanel/releases/tag/v1.125.0 无需重做。
- 自 v1.60.0 后按标签计 65 轮，距 80 轮检查点还有 15 轮。第 65 轮后优先核对工作流从面板和快捷键直接打开当前动作实时搜索的路径。 默认离屏，测试不主动呼出桌面窗口，定位模块只验证参数，浏览器只做后台握手和 Node 测试。项目目录含 .git、build 控制在 3 GB 内，打包使用工作区外的 -PackageDirectory 和 -ArchiveDirectory，核验后清理临时副本。 额外离屏截图可临时设置 QT_QPA_FONTDIR 指向系统 Fonts 目录，避免字形显示为方框，毋须复制字体。

## v1.124.0 实时搜索结果分行显示标题和说明

- 已发布并回下载核验，提交 d79039d。https://github.com/jettcck/ActionPanel/releases/tag/v1.124.0 无需重做。
- 自 v1.60.0 后按标签计 64 轮，距 80 轮检查点还有 16 轮。第 64 轮后优先核对实时动作自定义菜单的说明、图标和快捷键。 默认离屏，测试不主动呼出桌面窗口，定位模块只验证参数，浏览器只做后台握手和 Node 测试。项目目录含 .git、build 控制在 3 GB 内，打包使用工作区外的 -PackageDirectory 和 -ArchiveDirectory，核验后清理临时副本。 额外离屏截图可临时设置 QT_QPA_FONTDIR 指向系统 Fonts 目录，避免字形显示为方框，毋须复制字体。

## v1.123.0 后台测试不再打开资源管理器，支持独立打包目录

- 已发布并回下载核验，提交 9f454a9。https://github.com/jettcck/ActionPanel/releases/tag/v1.123.0 无需重做。
- 自 v1.60.0 后按标签计 63 轮，距 80 轮检查点还有 17 轮。第 63 轮后继续核查实时结果行、说明文字和图标。默认离屏，禁止测试主动呼出桌面窗口，定位模块只验证参数，浏览器只做后台握手和 Node 测试。项目目录包含 .git、build 和生成物控制在 3 GB 以内，打包用工作区外的 -PackageDirectory 与 -ArchiveDirectory，核验后删除本轮临时副本。

## v1.122.0 实时搜索的文件结果支持资源管理器、复制、移动和工具菜单

- 已发布并回下载核验，提交 ea0a26a。https://github.com/jettcck/ActionPanel/releases/tag/v1.122.0 无需重做。
- 自 v1.60.0 后按标签计 62 轮，距 80 轮检查点还有 18 轮。下一轮优先消除测试启动资源管理器的行为。常规回归只使用离屏及隐藏进程，不呼出搜索框，不做抢前台的联测。项目目录保持在 3 GB 以下，发布核验结束清理临时副本。后续对照实时结果行、图标和快捷键。

## v1.121.0 钉住实时搜索时保留改名后的关键词和结果

- 已发布并回下载核验，提交 5caae90。https://github.com/jettcck/ActionPanel/releases/tag/v1.121.0 无需重做。
- 自 v1.60.0 后按标签计 61 轮，距 80 轮检查点还有 19 轮。下一项对照动作搜索手册，核对实时动作返回路径时的右键文件菜单与普通文件结果菜单差异。文件最近目录、跨卷文件夹、外部扩展、物理多屏、真实浏览器焦点、手动授权和云端仍待核。

## v1.120.0 普通文本指令优先于同时匹配的正则规则

- 已发布并回下载核验，提交 aa2bc0a。https://github.com/jettcck/ActionPanel/releases/tag/v1.120.0 无需重做。
- 自 v1.60.0 后按标签计 60 轮，距 80 轮检查点还有 20 轮。下一项核对钉住搜索框后运行实时动作、完成回调后保留关键词与结果的行为。外部扩展、文件最近目录、跨卷文件夹、物理多屏、真实浏览器焦点、手动授权和云端仍待核。

## v1.119.0 进入动作后精简搜索框右键菜单

- 已发布并回下载核验，提交 36c830d。https://github.com/jettcck/ActionPanel/releases/tag/v1.119.0 无需重做。
- 自 v1.60.0 后按标签计 59 轮，距 80 轮检查点还有 21 轮。下一项按 Quicker 1.45.5 核对文本指令的普通规则与正则规则优先级，并对照搜索选中与键入触发。原版菜单项、文件最近目录、跨卷文件夹、外部扩展、物理多屏、真实浏览器焦点、手动授权和云端仍待核。

## v1.118.0 搜索框粘贴多行文字时自动合并

- 已发布并回下载核验，提交 c34307f。https://github.com/jettcck/ActionPanel/releases/tag/v1.118.0 无需重做。
- 自 v1.60.0 后按标签计 58 轮，距 80 轮检查点还有 22 轮。下一项核对 Quicker 1.43.51 使用动作搜索时的右键菜单精简及返回原搜索。文件最近目录、跨卷文件夹、外部扩展、物理多屏、真实浏览器焦点、手动授权和云端仍待核。

## v1.117.0 搜索结果中的普通文件可跨盘移动

- 已发布并回下载核验，提交 f6a5923。https://github.com/jettcck/ActionPanel/releases/tag/v1.117.0 无需重做。
- 自 v1.60.0 后按标签计 57 轮，距 80 轮检查点还有 23 轮。下一项按 Quicker 1.45.5 更新记录处理搜索框多行粘贴，再核对动作搜索的右键菜单。文件最近目录、跨卷文件夹、外部扩展、物理多屏、真实浏览器焦点、手动授权和云端仍待核。

## v1.116.0 切换搜索分组时保留选中项

- 已发布并回下载核验，提交 91fd235。https://github.com/jettcck/ActionPanel/releases/tag/v1.116.0 无需重做。
- 自 v1.60.0 后按标签计 56 轮，距 80 轮检查点还有 24 轮。下一项核查搜索结果文件菜单的跨卷移动，保留重名冲突检测和取消后的源文件。外部扩展、物理多屏、真实浏览器焦点、手动授权及云端仍待核。

## v1.115.0 关闭菜单后显示已返回的网络搜索联想词

- 已发布并回下载核验，提交 1f8e427。https://github.com/jettcck/ActionPanel/releases/tag/v1.115.0 无需重做。
- 自 v1.60.0 后按标签计 55 轮，距 80 轮检查点还有 25 轮。下一项核对搜索导航返回全部结果和滚动定位，以及外部扩展、文件跨卷移动、物理多屏、真实浏览器焦点及云端差异。

## v1.114.0 按住鼠标时保持搜索结果位置

- 已发布并回下载核验，提交 ed419d6。https://github.com/jettcck/ActionPanel/releases/tag/v1.114.0 无需重做。
- 自 v1.60.0 后按标签计 54 轮，距 80 轮检查点还有 26 轮。下一项核查搜索框中按键导航、跨组切换与异步建议的交互，继续对照外部扩展、文件跨卷移动、物理多屏、真实浏览器焦点及云端差异。

## v1.113.0 浏览器结果更新时保留正在操作的菜单

- 已发布并回下载核验，提交 27eed9f。https://github.com/jettcck/ActionPanel/releases/tag/v1.113.0 无需重做。
- 自 v1.60.0 后按标签计 53 轮，距 80 轮检查点还有 27 轮。下一项继续核对异步结果更新中的鼠标按下与松开、中键保留、窗口切换和菜单刷新，外部扩展、跨卷移动、物理多屏、浏览器桌面焦点与云端仍待核。

## v1.112.0 汉字、全拼和首字母混合搜索

- 已发布并回下载核验，提交 c2f256f。https://github.com/jettcck/ActionPanel/releases/tag/v1.112.0 无需重做。
- 自 v1.60.0 后按标签计 52 轮，距 80 轮检查点还有 28 轮。下一项按手册对照搜索结果的执行、关闭与键盘菜单体验，继续核对外部扩展、跨卷移动、物理多屏、浏览器桌面焦点和云端。

## v1.111.0 常用多音词支持全拼、首字母和混输

- 已发布并回下载核验，提交 ceec696。https://github.com/jettcck/ActionPanel/releases/tag/v1.111.0 无需重做。
- 自 v1.60.0 后按标签计 51 轮，距 80 轮检查点还有 29 轮。下一项对照搜索手册的键盘操作与结果导航，继续核对外部扩展、跨卷移动、物理多屏、浏览器桌面焦点和云端。

## v1.110.0 文件、程序、窗口和设置支持拼音混输

- 已发布并回下载核验，提交 b23f50f。https://github.com/jettcck/ActionPanel/releases/tag/v1.110.0 无需重做。
- 自 v1.60.0 后按标签计 50 轮，距 80 轮检查点还有 30 轮。下一项对照常用多音词的检索差异，优先核验音乐、银行、重庆、重新加载与长按等用例。外部扩展、跨卷移动、导航、多屏、浏览器焦点及云端仍待核。

## v1.109.0 浏览器和动作搜索支持全拼与首字母混输

- 已发布并回下载核验，提交 9c5de07。https://github.com/jettcck/ActionPanel/releases/tag/v1.109.0 无需重做。
- 自 v1.60.0 后按标签计 49 轮，距 80 轮检查点还有 31 轮。下一项将混输匹配对照到程序、文件、窗口、设置、手册和文本片段等已有首字母入口，复核限定条件与匹配顺序。多音字、外部扩展、跨卷移动、导航、多屏、浏览器焦点及云端仍待核。

## v1.108.0 浏览器分类角标与窄窗网址显示

- 已发布并回下载核验，提交 ec82665。https://github.com/jettcck/ActionPanel/releases/tag/v1.108.0 无需重做。
- 自 v1.60.0 后按标签计 48 轮，距 80 轮检查点还有 32 轮。下一项核查浏览器混合搜索在切组时的键盘导航和目录显示。外部扩展、跨卷移动、导航、多屏、浏览器桌面焦点及云端仍待核。

## v1.107.0 浏览器搜索显示网站图标

- 已发布并回下载核验，提交 f713336。https://github.com/jettcck/ActionPanel/releases/tag/v1.107.0 无需重做。
- 自 v1.60.0 后按标签计 47 轮，距 80 轮检查点还有 33 轮。下一项对照浏览器分类角标、来源标签的视觉差异和长网址布局。外部扩展、跨卷移动、导航、多屏、浏览器桌面焦点及云端仍待核。

## v1.106.0 跨浏览器默认选中与查询中的标签变化

- 已发布并回下载核验，提交 92168b4。https://github.com/jettcck/ActionPanel/releases/tag/v1.106.0 无需重做。
- 自 v1.60.0 后按标签计 46 轮，距 80 轮检查点还有 34 轮。下一项核对浏览器结果图标与网站图标的来源、回退及加载范围。外部扩展、跨卷移动、导航、多屏、浏览器桌面焦点及云端仍待核。

## v1.105.0 浏览器标签、历史和书签支持拼音首字母

- 已发布并回下载核验，提交 b90bb24。https://github.com/jettcck/ActionPanel/releases/tag/v1.105.0 无需重做。
- 自 v1.60.0 后按标签计 45 轮，距 80 轮检查点还有 35 轮。下一项修正浏览器异步结果的默认选中，保留用户选择，排除混合查询中已关闭、替换或跳转的标签。网站图标、外部扩展、跨卷移动、导航、多屏、浏览器桌面焦点及云端仍待核。

## v1.104.0 浏览器历史访问时间、分组与百条结果

- 已发布并回下载核验，提交 49d384b。https://github.com/jettcck/ActionPanel/releases/tag/v1.104.0 无需重做。
- 自 v1.60.0 后按标签计 44 轮，距 80 轮检查点还有 36 轮。下一项核对原版 @ssgn 搜索“搜索功能”的拼音首字母匹配、跨浏览器结果及高亮。外部扩展、跨卷移动、导航、多屏、浏览器桌面焦点及云端仍待核。

## v1.103.0 浏览器网址拖放、复制与失效标签移除

- 已发布并回下载核验，提交 4485a0f。https://github.com/jettcck/ActionPanel/releases/tag/v1.103.0 无需重做。
- 自 v1.60.0 后按标签计 43 轮，距 80 轮检查点还有 37 轮。下一项按官方拖动网址演示核对浏览器历史访问时间、分组名称、浏览器来源标记与结果条数。外部扩展、跨卷移动、导航、多屏、浏览器桌面焦点及云端仍待核。

## v1.102.0 按浏览器切换实时书签与本地结果

- 已发布并回下载核验，提交 727f496。https://github.com/jettcck/ActionPanel/releases/tag/v1.102.0 无需重做。
- 自 v1.60.0 后按标签计 42 轮，距 80 轮检查点还有 38 轮。下一项核对搜索框中浏览器结果拖放、复制和失效目标处理。外部扩展、跨卷移动、导航、多屏、浏览器桌面焦点及云端仍待核。

## v1.101.0 混合搜索的浏览器图标、来源与选中提示

- 已发布并回下载核验，提交 17718e5。https://github.com/jettcck/ActionPanel/releases/tag/v1.101.0 无需重做。
- 自 v1.60.0 后按标签计 41 轮，距 80 轮检查点还有 39 轮。下一项对照浏览器书签的本地与实时来源、刷新及结果菜单。外部扩展、跨卷移动、导航、真实多屏、浏览器桌面焦点及云端仍待核。

## v1.100.0 浏览器历史搜索范围与域名黑名单

- 已发布并回下载核验，提交 864cc94。https://github.com/jettcck/ActionPanel/releases/tag/v1.100.0 无需重做。
- 自 v1.60.0 后按标签计 40 轮，距 80 轮检查点还有 40 轮。下一项对照浏览器标签、历史、书签与窗口混合结果的图标及同名条目选择。外部扩展、跨卷移动、导航、真实多屏、浏览器桌面焦点及云端仍待核。

## v1.99.0 窗口搜索图标、进程名称与焦点切换

- 已发布并回下载核验，提交 0ce8c32。https://github.com/jettcck/ActionPanel/releases/tag/v1.99.0 无需重做。
- 自 v1.60.0 后按标签计 39 轮，距 80 轮检查点还有 41 轮。下一项对照浏览器标签、书签、历史与打开窗口混合搜索的双行样式、图标和重复标题选择。外部扩展、跨卷移动、导航、真实多屏、浏览器桌面焦点及云端仍待核。

## v1.98.0 搜索浮窗布局与自适应高度

- 已发布并回下载核验，提交 031b0a6。https://github.com/jettcck/ActionPanel/releases/tag/v1.98.0 无需重做。
- 自 v1.60.0 后按标签计 38 轮，距 80 轮检查点还有 42 轮。下一项对照已打开窗口的图标、应用徽标、进程名称和匹配标记，核对切换焦点。外部扩展、跨卷移动、导航、真实多屏、桌面焦点及云端仍待核。

## v1.97.0 长列表搜索与跨组操作

- 已发布并回下载核验，提交 db3d355。https://github.com/jettcck/ActionPanel/releases/tag/v1.97.0 无需重做。
- 自 v1.60.0 后按标签计 37 轮，距 80 轮检查点还有 43 轮。下一项对照搜索框边框、输入字号、组标签、留白和空查询高度，检查输入时窗口的屏幕边界。外部扩展、跨卷移动、导航、真实多屏、桌面焦点及云端仍待核。

## v1.96.0 动作与设置搜索双行结果

- 已发布并回下载核验，提交 015f0c7。https://github.com/jettcck/ActionPanel/releases/tag/v1.96.0 无需重做。
- 自 v1.60.0 后按标签计 36 轮，距 80 轮检查点还有 44 轮。下一项核对搜索结果总数、分组上限及默认操作与动作的共存情况。外部扩展、跨卷移动、导航、真实多屏、桌面焦点及云端仍待核。

## v1.95.0 搜索结果分组筛选与数量标签

- 已发布并回下载核验，提交 5247858。https://github.com/jettcck/ActionPanel/releases/tag/v1.95.0 无需重做。
- 自 v1.60.0 后按标签计 35 轮，距 80 轮检查点还有 45 轮。下一项对照动作和设置结果的图标、双行信息、快捷键与选中样式。结果总数、外部扩展、跨卷移动、导航、真实多屏、桌面焦点及云端仍待核。

## v1.94.0 搜索输入框右键编辑与快捷搜索

- 已发布并回下载核验，提交 4b43101。https://github.com/jettcck/ActionPanel/releases/tag/v1.94.0 无需重做。
- 自 v1.60.0 后按标签计 34 轮，距 80 轮检查点还有 46 轮。下一项对照搜索结果右键菜单演示和结果组切换、选中项反馈。第三方扩展、跨卷移动、导航、真实多屏、桌面焦点及云端仍待核。

## v1.93.0 文件搜索工具、设置和菜单样式

- 已发布并回下载核验，提交 4c5aaeb。https://github.com/jettcck/ActionPanel/releases/tag/v1.93.0 无需重做。
- 自 v1.60.0 后按标签计 33 轮，距 80 轮检查点还有 47 轮。下一项核对搜索框其他结果类型的右键菜单、可用动作和选中项反馈。第三方扩展、跨卷移动、导航、真实多屏、桌面焦点及云端仍待核。

## v1.92.0 文件搜索结果移动到文件夹

- 已发布并回下载核验，提交 acb8c9e。https://github.com/jettcck/ActionPanel/releases/tag/v1.92.0 无需重做。
- 自 v1.60.0 后按标签计 32 轮，距 80 轮检查点还有 48 轮。下一项对照文件搜索结果的工具、设置和图标样式，再核对其他类型搜索菜单、导航、真实多屏、浏览器焦点和云端。

## v1.91.0 文件搜索结果接入资源管理器菜单

- 已发布并回下载核验，提交 c28e8f2。https://github.com/jettcck/ActionPanel/releases/tag/v1.91.0 无需重做。
- 自 v1.60.0 后按标签计 31 轮，距 80 轮检查点还有 49 轮。下一项对照文件结果的移动到子菜单、工具和设置入口。还需复核资源管理器前台定位、其他类型搜索菜单、导航、物理多屏、桌面焦点和云端。

## v1.90.0 文件结果位置与复制子菜单

- 已发布并回下载核验，提交 89a52eb。https://github.com/jettcck/ActionPanel/releases/tag/v1.90.0 无需重做。
- 自 v1.60.0 后按标签计 30 轮，距 80 轮检查点还有 50 轮。下一项核对资源管理器原生菜单、文件位置和移动操作，再检查搜索框其他类型菜单、浏览器反馈、导航、物理多屏、桌面焦点和云端。

## v1.89.0 搜索优先级精度与最近使用排序

- 已发布并回下载核验，提交 a973acf。https://github.com/jettcck/ActionPanel/releases/tag/v1.89.0 无需重做。
- 自 v1.60.0 后按标签计 29 轮，距 80 轮检查点还有 51 轮。下一项对照搜索框结果菜单、操作键与界面，核对搜索选中项和浏览器反馈。后续还有导航、动态目录、真实桌面焦点、物理多屏、云端与其他模块。

## v1.88.0 搜索默认处理统一输入框

- 已发布并回下载核验，提交 d5e98cf。https://github.com/jettcck/ActionPanel/releases/tag/v1.88.0 无需重做。
- 自 v1.60.0 后按标签计 28 轮，距 80 轮检查点还有 52 轮。下一项核对搜索设置页的排序权重和最近使用时间、搜索结果列表菜单与原生视觉，随后继续核对导航样式、物理多屏、桌面焦点、云端和其他模块。

## v1.87.0 符号直达词与动作选择

- 已发布并回下载核验，提交 2ba8b93。https://github.com/jettcck/ActionPanel/releases/tag/v1.87.0 无需重做。
- 自 v1.60.0 后按标签计 27 轮，距 80 轮检查点还有 53 轮。下一项按官方截图核对默认处理的单一输入框、模式识别、空白回退与模板预览。后续还有导航样式、动态排序、物理多屏、桌面焦点、云端和其他模块。

## v1.86.0 搜索设置分栏与动作直达词编辑

- 已发布并回下载核验，提交 3773033。https://github.com/jettcck/ActionPanel/releases/tag/v1.86.0 无需重做。
- 自 v1.60.0 后按标签计 26 轮，距 80 轮检查点还有 54 轮。下一项核对动作直达词的符号命令、动作选择器和默认处理模板，再检查导航、真实桌面焦点与物理多屏。在线仓库、文档目录更新、动态排序、云端等未完成。

## v1.85.0 文档搜索与离线英汉词典

- 已发布并回下载核验，提交 fe2a504。https://github.com/jettcck/ActionPanel/releases/tag/v1.85.0 无需重做。
- 自 v1.60.0 后按标签计 25 轮，距 80 轮检查点还有 55 轮。下一项继续对照搜索框设置页的左右分栏、基础设置、动作直达词与默认处理，再核验菜单、真实桌面焦点与物理多屏。后续还有在线仓库、文档目录更新、动态排序、云端和其他页面。

## v1.84.0 网络搜索引擎仓库与排序

- 已发布并回下载核验，提交 56655ff。https://github.com/jettcck/ActionPanel/releases/tag/v1.84.0 无需重做。
- 自 v1.60.0 后按标签计 24 轮，距 80 轮检查点还有 56 轮。下一项对照搜索框设置手册与原生截图，核验简易词典和文档的搜索来源、默认触发、输入与结果样式。另有在线引擎仓库、动态排序、桌面焦点、多屏及云端待核。

## v1.83.0 搜索插件列表与还原默认设置

- 已发布并回下载核验，提交 d7e67cb。https://github.com/jettcck/ActionPanel/releases/tag/v1.83.0 无需重做。
- 自 v1.60.0 后按标签计 23 轮，距 80 轮检查点还有 57 轮。下一项继续对照搜索设置，核验网络搜索引擎列表的排序、预设仓库和增删改流程。后续包括词典、文档、桌面焦点、多屏及云端。

## v1.82.0 浏览器连接诊断、权限与标签切换反馈

- 已发布并回下载核验，提交 a6be0fe。https://github.com/jettcck/ActionPanel/releases/tag/v1.82.0 无需重做。
- 自 v1.60.0 后按标签计 22 轮，距 80 轮检查点还有 58 轮。下一项对照搜索框设置截图，补插件列表图标、触发词和全局权重样式，检查窄窗口与缩放。仍待核对真实前台焦点、搜索引擎仓库和排序、词典、文档、多屏及云端。

## v1.81.0 浏览器标签页、历史和书签实时搜索

- 已发布并回下载核验，提交 748a1bc。https://github.com/jettcck/ActionPanel/releases/tag/v1.81.0 无需重做。
- 自 v1.60.0 后按标签计 21 轮，距 80 轮检查点还有 59 轮。下一项继续核验扩展在 Chrome 和 Edge 的真实装载、连接与标签切换，优化浏览器搜索图标、连接提示和权限管理。其余待核包括搜索引擎仓库和排序、词典、文档、多屏及云端。

## v1.80.0 Everything 文件搜索

- 已发布并回下载核验，提交 cb0476d。https://github.com/jettcck/ActionPanel/releases/tag/v1.80.0 无需重做。
- 自 v1.60.0 后按标签计 20 轮，距 80 轮检查点还有 60 轮。下一项继续对照搜索设置手册，核对浏览器标签与历史的真实数据来源、控制项和结果操作。其余待核包括浏览器扩展、搜索引擎仓库、排序、多屏及云端。

## v1.79.0 书签分组、文件夹层级和快捷操作

- 已发布并回下载核验，提交 64fcaea。https://github.com/jettcck/ActionPanel/releases/tag/v1.79.0 无需重做。
- 自 v1.60.0 后按标签计 19 轮，距 80 轮检查点还有 61 轮。下一项按搜索手册接入文件（Everything）的设置和本机搜索，检查可用的官方接口和本机服务，保留指定位置索引。其余待核包括浏览器扩展、标签与历史、网络搜索仓库和排序、多屏及云端。

## v1.78.0 浏览器书签搜索范围

- 已发布并回下载核验，提交 8befd17。https://github.com/jettcck/ActionPanel/releases/tag/v1.78.0 无需重做。
- 自 v1.60.0 后按标签计 18 轮，距 80 轮检查点还有 62 轮。下一项对照浏览器书签设置，修正勾选标志和布局，核对搜索结果的来源、文件夹层级、菜单和刷新。未连接浏览器扩展。其他待核包括 Everything、浏览器标签与历史、网络搜索仓库和排序、多屏及云端。

## v1.77.0 常用文本粘贴到原输入框

- 已发布并回下载核验，提交 43ca7a3。https://github.com/jettcck/ActionPanel/releases/tag/v1.77.0 无需重做。
- 自 v1.60.0 后按标签计 17 轮，距 80 轮检查点还有 63 轮。下一项按搜索手册核对浏览器书签的范围、触发词和过滤条件。其余待核包括 Everything、浏览器标签与历史、搜索引擎仓库和排序、云端和其他页面。

## v1.76.0 网络搜索自动补全

- 已发布并回下载核验，提交 47f957a。https://github.com/jettcck/ActionPanel/releases/tag/v1.76.0 无需重做。
- 自 v1.60.0 后按标签计 16 轮，距 80 轮检查点还有 64 轮。下一项按搜索框设置手册补齐常用文本直接输入，保留复制和拖放。其余待核包括搜索引擎仓库和排序、Everything、浏览器书签范围、标签与历史、云端和其他页面。

## v1.75.0 网络搜索引擎和自定义网址

- 已发布并回下载核验，提交 897320e。https://github.com/jettcck/ActionPanel/releases/tag/v1.75.0 无需重做。
- 自 v1.60.0 后按标签计 15 轮，距 80 轮检查点还有 65 轮。下一项按搜索框设置手册补齐网络搜索的可选补全请求、JSON 和 JSONP 结果提取及过期请求取消。其余待核包括常用文本直接输入、Everything、浏览器标签与历史、云端和其他页面。

## v1.74.0 常用文本表格编辑器

- 已发布并回下载核验，提交 6bb9d7a。https://github.com/jettcck/ActionPanel/releases/tag/v1.74.0 无需重做。
- 自 v1.60.0 后按标签计 14 轮，距 80 轮检查点还有 66 轮。下一项对照网络搜索扩展的引擎列表、web 和单引擎触发词、自定义网址模板。其余待对照包括常用文本直接输入、Everything、浏览器书签范围、标签与历史、多屏 DPI、跨应用焦点、云端和其他页面。

## v1.73.0 常用文本多文件和匹配条件

- 已发布并回下载核验，提交 f194c8a。https://github.com/jettcck/ActionPanel/releases/tag/v1.73.0 无需重做。
- 自 v1.60.0 后按标签计 13 轮，距 80 轮检查点还有 67 轮。下一项继续常用文本文件的新建、表格编辑与保存。其余待对照包括 Everything、浏览器书签范围、标签与历史、多屏 DPI、跨应用焦点、云端和其他页面。

## v1.72.0 常用文本四栏格式和多行正文

- 已发布并回下载核验，提交 298ca18。https://github.com/jettcck/ActionPanel/releases/tag/v1.72.0 无需重做。
- 自 v1.60.0 后按标签计 12 轮，距 80 轮检查点还有 68 轮。下一项按搜索框设置手册的常用文本截图，增加多数据文件、文件名关键词和 0/1 匹配条件。编辑器、Everything、浏览器标签与历史、云端和其他页面仍待对照。

## v1.71.0 搜索默认操作与附加命令

- 已发布并回下载核验，提交 f2b2103。https://github.com/jettcck/ActionPanel/releases/tag/v1.71.0 无需重做。
- 自 v1.60.0 后按标签计 11 轮，距 80 轮检查点还有 69 轮。下一项按搜索框设置手册补齐常用文本的标题、说明、格式和正文四栏，以及 E 编码换行。多文件、条件筛选、Everything、浏览器标签与历史、多屏 DPI、跨应用焦点、云端和其他页面仍待对照。

## v1.70.0 搜索并执行本地文本指令

- 已发布并回下载核验，提交 7cf4019。https://github.com/jettcck/ActionPanel/releases/tag/v1.70.0 无需重做。
- 自 v1.60.0 后按标签计 10 轮，距 80 轮检查点还有 70 轮。下一项继续对照搜索手册里默认操作的“作为命令打开”“作为网址打开”和自定义附加命令。Everything、浏览器标签与历史、多屏 DPI、跨应用焦点、云端和其他页面仍待对照。

## v1.69.0 文本片段搜索扩展

- 已发布并回下载核验，提交 afd13df。https://github.com/jettcck/ActionPanel/releases/tag/v1.69.0 无需重做。
- 自 v1.60.0 后按标签计 9 轮，距 80 轮检查点还有 71 轮。下一项继续对照搜索手册的本地文本指令搜索、反引号和间隔号触发词，以及选择后的执行行为。Everything、浏览器标签与历史、多屏 DPI、跨应用焦点、云端和其他页面仍待对照。

## v1.68.0 同分搜索结果按最近使用排序

- 已发布并回下载核验，提交 e40fcd4。https://github.com/jettcck/ActionPanel/releases/tag/v1.68.0 无需重做。
- 自 v1.60.0 后按标签计 8 轮，距 80 轮检查点还有 72 轮。下一项对照搜索手册里的常用文本片段扩展和设置。Everything、浏览器标签与历史、多屏 DPI、跨应用焦点、云端和其他页面仍待对照。

## v1.67.0 文件搜索结果双行显示

- 已发布并回下载核验，提交 1b63926。https://github.com/jettcck/ActionPanel/releases/tag/v1.67.0 无需重做。
- 自 v1.60.0 后按标签计 7 轮，距 80 轮检查点还有 73 轮。下一项继续对照搜索扩展的使用时间加权与排序。Everything、浏览器标签与历史、多屏 DPI、跨应用焦点、云端和其他页面仍待对照。

## v1.66.0 指定文件索引目录和类型

- 已发布并回下载核验，提交 a916b2f。https://github.com/jettcck/ActionPanel/releases/tag/v1.66.0 无需重做。
- 自 v1.60.0 后按标签计 6 轮，距 80 轮检查点还有 74 轮。下一项对照文件搜索列表的图标、路径、文件大小、修改时间、分组和快捷键提示。Everything、浏览器标签与历史、使用时间加权、多屏 DPI、跨应用焦点、云端和其他页面仍待对照。

## v1.65.0 搜索框输入法状态

- 已发布并回下载核验，提交 18359c1。https://github.com/jettcck/ActionPanel/releases/tag/v1.65.0 无需重做。
- 自 v1.60.0 后按标签计 5 轮，距 80 轮检查点还有 75 轮。下一项继续文件搜索的指定目录、排除文件夹及扩展名筛选。Everything、浏览器标签与历史、使用时间加权、像素布局、多屏 DPI、跨应用焦点和云端待核。

## v1.64.0 Windows 应用程序索引

- 已发布并回下载核验，提交 a55fe6e。https://github.com/jettcck/ActionPanel/releases/tag/v1.64.0 无需重做。
- 自 v1.60.0 后按标签计 4 轮，距 80 轮检查点还有 76 轮。下一项对照搜索框默认输入法状态与文件指定目录索引。Everything、浏览器标签与历史、使用时间加权、像素布局、多屏 DPI、跨应用焦点和云端仍待核验。

## v1.63.0 搜索扩展设置

- 已发布并回下载核验，提交 1acc1c2。https://github.com/jettcck/ActionPanel/releases/tag/v1.63.0 无需重做。
- 自 v1.60.0 后按标签计 3 轮，距 80 轮检查点还有 77 轮。继续搜索扩展的程序索引与自定义目录、Everything 对接、输入法状态、浏览器标签和历史。原版像素、使用时间加权、跨应用焦点、多屏 DPI 和云端仍待核对。

## v1.62.0 搜索默认处理

- 已发布并回下载核验，提交 22aa337。https://github.com/jettcck/ActionPanel/releases/tag/v1.62.0 无需重做。
- 自 v1.60.0 后按标签计 2 轮，距 80 轮检查点还有 78 轮。下一项继续核对搜索扩展的启用、全局范围、优先级和自定义触发词。Everything、浏览器标签和历史、默认输入法、物理多屏与跨应用焦点待对照。

## v1.61.0 动作直达词

- 已发布并回下载核验，提交 8c39611。https://github.com/jettcck/ActionPanel/releases/tag/v1.61.0 无需重做。
- 自 v1.60.0 后按标签计 1 轮，距 80 轮检查点还有 79 轮。下一项继续搜索默认处理与扩展配置。Everything、浏览器标签和历史、云端、物理多屏与跨应用焦点待对照。

## 第 80 轮压缩续接摘要 · v1.60.0

- 本周期从 v0.80.0 之后计数，已提交并核对 80 个版本标签。下一周期从 v1.60.0 之后计数，满 80 轮再生成摘要。完成度仍以各项验收为准。
- 本机 C++20 / Qt 6.8.3 / MSVC 2022 项目位于 C:\Users\王锦楠\Documents\ActionPanel。仓库 jettcck/ActionPanel，分支 main。先读本文件顶部和 VERIFICATION.md 末尾，核对工作树、GitHub Release、远端标签与 main。版本标签指向功能提交，随后有核验文档提交。
- 本周期前 75 轮已有发布记录。本地数据、动作编辑、触发、菜单、手机、同步及搜索等差异按 ALIGNMENT.md、PLAN.md、reference/feature-matrix.md 追踪。v1.52.0 至 v1.55.0 已覆盖实时结果、窗口定位、触发词与最近动作。
- 第 76 至 80 轮分别交付 Ctrl+G 填写文件名、快速操作预置词、独立搜索设置和提示键、53 个 Windows 设置入口、打开窗口搜索。每轮 CTest 7/7、独立包和两种平台专项通过，发布附件回下载比对通过。证据在 VERIFICATION.md 和 artifacts/v版本号-*。
- 下一项为搜索设置中的动作直达词，按 [设置手册](https://getquicker.net/KC/Manual/Doc/settings-searchsettings) 支持“触发字符加空格”进入指定动作参数或实时搜索。复用 src/supersearch.cpp 中的 beginParameters 和 leaveParameters。继续核对扩展配置、默认处理、Everything、浏览器标签和历史、拼音、云端、多屏 DPI、外部应用焦点及各页面布局。
- Ctrl+G 在外部打开对话框已实测。另存为已识别文件名控件，完整写入与焦点返回仍需验证。系统设置按微软清单核对，未逐页启动。窗口切换受系统前台权限限制。windeployqt 提示翻译路径警告，中文界面和独立启动已单独核对。
- 每轮更新版本和功能说明，使用 scripts/build.ps1 -Package -PackageDirectory 指定新目录。运行独立包、Windows 和离屏搜索专项，检查 Git 差异。可参考本机 artifacts/publish-verified-160.py 的发布和回下载流程，先检查版本和修改清单。不要重发已有版本。


## v1.60.0 搜索和切换已打开的窗口

- 已发布并回下载核验，提交 9b5568e。https://github.com/jettcck/ActionPanel/releases/tag/v1.60.0 无需重做。
- 自 v0.80.0 后按标签计 80 轮，本周期已达 80 轮。下轮从 v1.61.0 动作直达词开始，见检查点。

## v1.59.0 搜索 Windows 系统设置

- 已发布并回下载核验，提交 1e957f5。https://github.com/jettcck/ActionPanel/releases/tag/v1.59.0 无需重做。
- 自 v0.80.0 后按标签计 79 轮，距 80 轮检查点还有 1 轮。下一轮补已打开窗口搜索和最小化恢复，并生成第 80 轮压缩续接摘要。

## v1.58.0 独立搜索框设置页与按住提示

- 已发布并回下载核验，提交 635d144。https://github.com/jettcck/ActionPanel/releases/tag/v1.58.0 无需重做。
- 自 v0.80.0 后按标签计 78 轮，距 80 轮检查点还有 2 轮。下一轮将 # 扩展到 Windows 设置，再补 < 窗口搜索。第 80 轮写入压缩摘要。

## v1.57.0 快速操作预置搜索词

- 已发布并回下载核验，提交 f589c56。https://github.com/jettcck/ActionPanel/releases/tag/v1.57.0 无需重做。
- 自 v0.80.0 后按标签计 77 轮，距 80 轮检查点还有 3 轮。下一轮新增独立搜索框设置页、提示键和显示行数。之后补 Windows 设置与窗口搜索。

## v1.56.0 搜索结果填写文件对话框

- 已发布并回下载核验，提交 4329008。https://github.com/jettcck/ActionPanel/releases/tag/v1.56.0 无需重做。
- 自 v0.80.0 后按标签计 76 轮，距 80 轮检查点还有 4 轮。下一轮接入快速操作的预置搜索词。再补提示键、系统设置和窗口搜索。

## v1.55.0 最近编辑和安装的动作

- 已发布并回下载核验，提交 33f6026。https://github.com/jettcck/ActionPanel/releases/tag/v1.55.0 无需重做。
- 自 v0.80.0 后按标签计 75 轮，距 80 轮检查点还有 5 轮。下一项核对 Ctrl+G 对话框联动。继续补搜索设置、Everything、浏览器扩展、云端、第三方输入焦点和实机多屏。

## v1.54.0 搜索范围与设置页直达

- 已发布并回下载核验，提交 e02e085。https://github.com/jettcck/ActionPanel/releases/tag/v1.54.0 无需重做。
- 自 v0.80.0 后按标签计 74 轮，距 80 轮检查点还有 6 轮。下一轮补搜索框历史动作 le: / li: 及 Ctrl+G 对话框联动。Everything、浏览器扩展、第三方输入焦点、云端及物理多屏尚未验收。

## v1.53.0 搜索框位置与宽度

- 已发布并回下载核验，提交 fe6a969。https://github.com/jettcck/ActionPanel/releases/tag/v1.53.0 无需重做。
- 自 v0.80.0 后按标签计 73 轮，距 80 轮检查点还有 7 轮。下一轮补搜索插件前后置触发词及设置入口，Ctrl+G 对话框联动、最近编辑与安装、跨应用输入焦点、图标和实机多 DPI 待核验。

## v1.52.0 动作实时搜索

- 已发布并回下载核验，提交 7a4bd37。https://github.com/jettcck/ActionPanel/releases/tag/v1.52.0 无需重做。
- 自 v0.80.0 后按标签计 72 轮，距 80 轮检查点还有 8 轮。下一轮补搜索框拖动、调整宽度和恢复默认位置，再做搜索框菜单、搜索设置与 Ctrl+G 对话框联动。图标、外部输入焦点、原版云端和实机多 DPI 仍待实测。

## v1.51.0 搜索历史与复制快捷键

- 已交付搜索历史、复制快捷键和 F1 提示。自 v0.80.0 后按发布标签计 71 轮，距 80 轮检查点还有 9 轮。
- 下一项核对 reference/search-adv 的实时搜索动作、search: 参数与返回结果菜单。继续补搜索框宽度、位置、Ctrl+G 文件对话框联动、共享动作更新、自动同步、原版云端、独立手机 APP、实机多 DPI。

## v1.50.0 搜索框传递动作参数

- v1.50.0 已发布，提交 196a5fe。公开 ZIP、清单及 EXE 回下载核验通过。https://github.com/jettcck/ActionPanel/releases/tag/v1.50.0 无需重做。
- 已交付搜索框 Tab 传递参数与回车运行动作。 自 v0.80.0 后按发布标签计 70 轮，距 80 轮检查点还有 10 轮。
- 继续核对搜索框历史、复制、宽度与位置。实时搜索需单独实现动作开关、search: 请求、返回数据与菜单。自动同步、共享动作更新、原版云端、独立手机 APP、实机多 DPI 仍待补。

## v1.49.0 搜索拖放与复制为动作

- v1.49.0 已发布，提交 191b187。公开 ZIP、清单及 EXE 回下载核验通过。https://github.com/jettcck/ActionPanel/releases/tag/v1.49.0 无需重做。
- 已交付搜索动作拖出悬浮、文件与文本拖放和本地目标复制为动作。 自 v0.80.0 后按发布标签计 69 轮，距 80 轮检查点还有 11 轮。
- 下一项核对 reference/searching.md:240-261 的 Tab 动作参数与实时搜索。共享动作更新、自动同步、原版云端、独立手机 APP、实机多 DPI 仍待补。

## v1.48.0 搜索结果菜单与分组导航

- v1.48.0 已发布，提交 664d95e。公开 ZIP、清单及 EXE 回下载核验通过。https://github.com/jettcck/ActionPanel/releases/tag/v1.48.0 无需重做。
- 已交付超级搜索的键盘导航、结果菜单与类型切换。 自 v0.80.0 后按发布标签计 68 轮，距 80 轮检查点还有 12 轮。
- 下一项核对 reference/searching.md:232 起的搜索结果拖动、悬浮动作与文件拖放。共享动作更新、自动同步、原版云端、独立手机 APP、实机多 DPI 及像素对照待补。

## v1.47.0 搜索图钉与中键保留结果

- v1.47.0 已发布，提交 e46957a。公开 ZIP、清单及 EXE 回下载核验通过。https://github.com/jettcck/ActionPanel/releases/tag/v1.47.0 无需重做。
- 已交付搜索图钉、左键单击执行、中键保留查询与选择、窗口内中键分流。 自 v0.80.0 后按发布标签计 67 轮，距 80 轮检查点还有 13 轮。
- 下一项核对 reference/searching.md:198-209、216-231 的搜索导航、结果右键菜单和 Ctrl+Tab 结果组切换。自动同步、共享动作更新、原版云端、独立手机 APP 与实机多 DPI 待补。

## v1.46.0 标题栏图钉开关

- v1.46.0 已发布，提交 6b6ade2。公开 ZIP、清单及 EXE 回下载核验通过。https://github.com/jettcck/ActionPanel/releases/tag/v1.46.0 无需重做。
- 已交付标题栏图钉显示开关、隐藏时解除置顶、配置兼容及恢复默认。 自 v0.80.0 后按发布标签计 66 轮，距 80 轮检查点还有 14 轮。
- 下一项对照 reference/searching.md:227-229 的搜索图钉和中键执行后保留窗口。自动同步、共享动作更新、原版云端、独立手机 APP 与实机多 DPI 待补。

## v1.45.0 键盘状态检测与热键复位

- v1.45.0 已发布，提交 5e57cc6。公开 ZIP、清单及 EXE 回下载核验通过。https://github.com/jettcck/ActionPanel/releases/tag/v1.45.0 无需重做。
- 已交付工具菜单中的键盘状态、重新检测、手动重置和待处理热键复位。 自 v0.80.0 后按发布标签计 65 轮，距 80 轮检查点还有 15 轮。
- 下一项按公开手册对照主面板键盘翻页、Ctrl 切换与钉住行为。自动同步、共享动作更新、语音、独立手机 APP、原版云端与多 DPI 实测仍待补。

## v1.44.0 重置文本悬浮窗位置

- v1.44.0 已发布，提交 486d2e2。公开 ZIP、清单及 EXE 回下载核验通过。https://github.com/jettcck/ActionPanel/releases/tag/v1.44.0 无需重做。
- 已交付工具菜单中的重置文本悬浮窗位置，含写入失败保护和重启恢复。 自 v0.80.0 后按发布标签计 64 轮，距 80 轮检查点还有 16 轮。
- 下一项核对主菜单的键盘状态与扩展热键复位。自动同步、原版云端、共享动作更新、独立手机 APP 和多屏实测仍待补。

## v1.43.0 数据同步历史与拉取保护

- v1.43.0 已发布，提交 e981134。公开 ZIP、清单及 EXE 回下载核验通过。https://github.com/jettcck/ActionPanel/releases/tag/v1.43.0 无需重做。
- 已交付手动文件夹同步、状态、历史与拉取保护。 自 v0.80.0 后按发布标签计 63 轮，距 80 轮检查点还有 17 轮。
- 下一项对照工具子菜单的重置文本悬浮窗位置与键盘状态。自动同步、原版云端、共享动作更新、独立手机 APP 和多设备实测仍待补。

## v1.42.0 主菜单与动作清单导出

- v1.42.0 已发布，提交 bc44227。公开 ZIP、清单及 EXE 回下载核验通过。https://github.com/jettcck/ActionPanel/releases/tag/v1.42.0 无需重做。
- 主菜单分组、设置定位、同步与工具入口、CSV 动作清单已完成。 自 v0.80.0 后按发布标签计 62 轮，距 80 轮检查点还有 18 轮。
- 下一项核对数据同步子菜单，增加可查看的本机同步历史。其余工具、共享动作更新、原版账号与云端、手机 APP、其他推送操作、实机及多 DPI 仍待补。

## v1.41.0 标题栏扫码与推送状态

- v1.41.0 已发布，提交 66e3e9e。公开 ZIP、清单及 EXE 回下载核验通过。https://github.com/jettcck/ActionPanel/releases/tag/v1.41.0 无需重做。
- 已补标题栏手机扫码入口、旧中继活动状态和提示。 自 v0.80.0 后按发布标签计 61 轮，距 80 轮检查点还有 19 轮。
- 下一项对照主面板菜单，接入应用程序设置、扩展热键、文本指令和工具入口。保留原版云服务、手机 APP、语音输入、其他推送操作、实机跨设备及多 DPI 差异。

## v1.40.0 清除本机推送配置

- v1.40.0 已发布，提交 d220ce2。公开 ZIP、清单及 EXE 回下载核验通过。https://github.com/jettcck/ActionPanel/releases/tag/v1.40.0 无需重做。
- 已接入清除本机推送配置、取消保留、断开后重新配置。仅使用临时配置测试。自 v0.80.0 后按发布标签计 60 轮，距 80 轮检查点还有 20 轮。
- 下一项核对主面板工具栏和头像连接状态提示，尤其是旧中继未发送活动状态时的显示。仍需补独立手机 APP、原版账号与云端、其他推送操作、跨设备和实机多 DPI 对照。

## v1.39.0 手机扫码打开推送工具

- v1.39.0 已发布，提交 89060ba。公开 ZIP、清单及 EXE 回下载核验通过。https://github.com/jettcck/ActionPanel/releases/tag/v1.39.0 无需重做。
- 已完成用户中心手机扫码预览和网址复制。26 个二维码样本及独立包回环通过。自 v0.80.0 后按发布标签计 59 轮。
- 下一项核对主面板头像菜单和推送状态提示，完善本机配置清除及重新配置。原版云服务、独立 APP、其他推送操作、真实跨设备和多 DPI 对照仍待补。

## v1.38.0 手机连接窗口与键盘焦点

- v1.38.0 已发布，提交 fc25ad1。公开 ZIP、清单及 EXE 回下载核验通过。https://github.com/jettcck/ActionPanel/releases/tag/v1.38.0 无需重做。
- 修复 Windows 返回 IP 列表的高度限制，保留选中项，补齐两页切换焦点。完整测试与独立包验证见 VERIFICATION.md。
- 自 v0.80.0 后按发布标签计已推进 58 轮。下一项对照主面板与连接手册补推送工具手机扫码入口。继续保留原版云端、其他推送操作、独立 APP、跨设备和实机 DPI 等差异。

## v1.37.0 推送回执与设备明细

- v1.37.0 已发布，提交 a3d5103。公开 ZIP、清单及 EXE 回下载核验通过。https://github.com/jettcck/ActionPanel/releases/tag/v1.37.0 无需重做。
- 已接入设备明细、等待上限、超时与断线原因、纯文本模式。两实例和网页回环已验证，详见 VERIFICATION.md。
- 下一项核对手机连接窗口在 Windows 从扫码页返回地址列表时的尺寸警告、布局和键盘焦点。保留原版账号与云端、其他推送操作、独立 APP、跨设备和实机 DPI 差异。

## v1.36.0 活动电脑与在线设备

- v1.36.0 已发布，提交 c1c5a67。公开 ZIP、清单及 EXE 回下载核验通过。https://github.com/jettcck/ActionPanel/releases/tag/v1.36.0 无需重做。
- 已支持在线设备列表、活动电脑切换、绿点和灰点、最近活动设备回退、网页选择与取消指定。见 VERIFICATION.md。
- 下一项参照推送服务手册完善网页投递结果、设备明细、超时反馈和纯文本回执。原版账号、官方服务、其他推送操作、独立 APP、实机和多 DPI 对照待补。

## v1.35.0 头像菜单与文字推送

- v1.35.0 已发布，提交 cc51916。公开 ZIP、清单及 EXE 回下载核验通过。https://github.com/jettcck/ActionPanel/releases/tag/v1.35.0 无需重做。
- 头像菜单、独立中继、手机网页复制文字、设备分发和回执已接入。已验证同名设备保留先连接者，错误提示随输入更新清除。
- 下一项对照推送手册补多电脑活动状态、灰点、设为活动客户端和设备列表。原版云服务、其余推送操作、原版独立 APP、真实手机与多 DPI 对照仍待补。

## v1.34.0 手机扫码与地址切换

- v1.34.0 已发布，提交 df71c64。公开 ZIP、清单及 EXE 回下载核验通过。https://github.com/jettcck/ActionPanel/releases/tag/v1.34.0 无需重做。
- 主面板、托盘、设置已接入手机浏览器扫码，支持多地址选择、重新选择及链接复制。使用本地生成二维码，已纠正左上格式信息并独立解码验证。详见 VERIFICATION.md。
- 下一项核对主面板头像菜单、手机连接入口与推送服务菜单层级。继续保留独立 APP 协议、Windows 切换尺寸警告、跨设备和实机多 DPI 等差异。

## v1.33.0 手机浏览器遥控

- v1.33.0 已发布，提交 a8a3d59。公开 ZIP、清单及 EXE 回下载核验通过。https://github.com/jettcck/ActionPanel/releases/tag/v1.33.0 无需重做。
- 已统一托盘、超级搜索和设置页的遥控端口与令牌。新增运行状态、手动复制与设置入口，临时切换不覆盖启动偏好。见 VERIFICATION.md。
- 下一项对照手机连接手册，补多网卡地址选择和切换，再处理扫码。保留原版独立 APP、跨设备、原版实机多 DPI 和其余矩阵差异。

## v1.32.0 WebSocket 剪贴板与粘贴

- v1.32.0 已发布，提交 a836f2c。公开 ZIP、清单及 EXE 回下载核验通过。https://github.com/jettcck/ActionPanel/releases/tag/v1.32.0 无需重做。
- 已实现 copy、paste、pasteimage、设置开关、验证码要求与响应。完整测试及独立包证据见 VERIFICATION.md。图片格式与原版互通尚未实测。
- 下一项对照公开手册的手机 APP 连接设置与 WebSocket 服务页，修正托盘局域网遥控入口使用固定端口 18688、未沿用已配置令牌及开关状态不同步的问题。保留原版实机、跨设备、公共证书、独立手机端及其余功能差异，完整目标继续进行。

## v1.31.0 WebSocket 接收文件

- v1.31.0 已发布，提交 9812d0a。公开 ZIP、清单及 EXE 回下载核验通过。https://github.com/jettcck/ActionPanel/releases/tag/v1.31.0 无需重做。
- 已实现文件接收开关、接收目录、按连接接收 sendfile、保留重名文件和响应。独立包 TLS 文件验证与截图见 VERIFICATION.md。
- 下一项对照公开服务手册研究上行文本与图片的剪贴板操作和回执。独立手机 APP、跨设备、公用证书及原版实机多 DPI 仍有差异，完整目标继续进行。

## v1.30.0 WebSocket 安全连接

- v1.30.0 已发布，提交 5160e1e。公开 ZIP、清单及 EXE 回下载核验通过。https://github.com/jettcck/ActionPanel/releases/tag/v1.30.0 无需重做。
- 已接入 WSS、证书生成、DPAPI、本机指纹与证书导出。独立包 TLS、重启复用与专项验证见 VERIFICATION.md。公共信任链、跨设备和原版实机逐像素对照尚未完成。
- 下一项按 WebSocket 服务手册核对上行文件传输、接收目录、文件名冲突与响应格式。继续保留独立手机 APP 协议和功能矩阵中的差异。

## v1.29.0 WebSocket 服务与广播

- v1.29.0 已发布，提交 bea64f7。公开 ZIP、清单及 EXE 回下载核验通过。https://github.com/jettcck/ActionPanel/releases/tag/v1.29.0 无需重做。
- 独立服务设置、验证码和三种下行模式已接入，完整构建、回环、界面、四档缩放与独立包证据见 VERIFICATION.md。
- 下一项核对 WSS 配置和本地 TLS 运行库。保留跨设备、上行、独立手机 APP 协议、原版窗口实测与其余矩阵差异。完整目标继续进行。

## v1.28.0 WebSocket 客户端与断开通知

- v1.28.0 已发布，提交 c4617d6。公开 ZIP 和校验清单回下载后逐字节一致，远端 EXE 与独立启动版本哈希一致。https://github.com/jettcck/ActionPanel/releases/tag/v1.28.0 无需重做。
- 客户端参数窗已根据手册截图调整，补齐同 ID 替换、websocketclosed 动作通知、并行步骤和 Qt 认证。完整构建、独立包与四档缩放专项见 VERIFICATION.md。
- 下一项对照 WebSocket 服务手册中的客户端广播，核对文本和文件格式。保留公网 WSS、原版实机多 DPI 和功能矩阵中未完成项。目标继续进行。

## v1.27.0 WebSocket 长连接和消息子程序

- v1.27.0 已发布，提交 e2205d5。公开 ZIP 和校验清单回下载后逐字节一致，远端 EXE 与独立启动版本哈希一致。https://github.com/jettcck/ActionPanel/releases/tag/v1.27.0 无需重做。
- 按 ID 建立、发送、查询、关闭与 Data/Response 子程序已接入。Qt 6.8.3 SDK 新增 WebSockets，独立包已核对运行库。完整测试见 VERIFICATION.md。
- 待继续核对 WebSocket 认证选项、断连行为、并行步骤与服务端广播，以及原版窗口、多 DPI 和其余矩阵差异。完整目标仍在进行。

## v1.26.0 HTTP SSE 流式响应

- v1.26.0 已发布，提交 251b7b0。公开 ZIP 和校验清单回下载后逐字节一致，远端 EXE 与独立启动版本哈希一致。https://github.com/jettcck/ActionPanel/releases/tag/v1.26.0 无需重做。
- 已完成逐行处理、执行器与编辑器接入、子程序引用跟踪。Release 构建、CTest 7/7、Windows 和离屏专项、独立 ZIP 冒烟通过，详见 VERIFICATION.md。
- 下一项对照公开 WebSocket 操作手册与已有收发模式，补长连接和子程序事件。原版窗口、多 DPI、桌面启动和其余矩阵差异仍待验证。

## v1.25.0 HTTP 图片与临时文件结果

- v1.25.0 已发布，提交 f8c0f54。公开 ZIP 和校验清单回下载后逐字节一致，远端 EXE 与独立启动版本哈希一致。https://github.com/jettcck/ActionPanel/releases/tag/v1.25.0 无需重做。
- v1.24.0 已发布并核验附件，无需重做。v1.25.0 对齐 HTTP 的文本、图片和文件结果类型。完整构建、CTest 7/7、Windows 及离屏专项和独立包启动已通过，详见 VERIFICATION.md。
- 下一项对照公开 HTTP 手册中的 SSE 流式响应，核对 data 输入参数、逐行子程序调用、取消与编辑器。保留 WebSocket 长连接、原版窗口、多 DPI、桌面启动和其余功能矩阵差异，完整目标继续进行。

## v1.24.0 网络传输进度

- v1.24.0 已发布，提交 9e589d6。公开 ZIP 与 SHA256SUMS.txt 已重新下载并逐字节核对，远端 EXE 与独立启动版本哈希一致。https://github.com/jettcck/ActionPanel/releases/tag/v1.24.0 无需重做。
- v1.23.0 已发布。v1.24.0 补齐 HTTP 和文件传输的可选进度条、取消与并行分行。完整构建、CTest 7/7、Windows 与离屏专项及独立包启动验证通过。最终包和截图证据见 VERIFICATION.md。
- 后续继续按 HTTP 公开手册对齐“结果类型”的文本、图片和临时文件，以及 SSE 逐行子程序。保留 WebSocket 长连接、原版窗口与多 DPI、启动交互等未完成项，完整目标继续进行。

## v1.23.0 continuation

- v1.22.0 已发布并完成远端附件逐字节核验，不要重做。证据见 `VERIFICATION.md` 与 `artifacts/v1.22.0-remote-verification.json`。
- 本轮新增 URI、Windows Shell 命令和快捷方式启动路径。`ActionRunner` 注入路由测试覆盖 URI、`.msc`、`.url` 参数及管理员分支，Shell 分类与错误映射覆盖自动化用例。
- 完整 Release 打包脚本和 CTest 7/7 通过，日志见 `artifacts/v1.23.0-package.log`。独立解压包版本、启动响应、README 与 ALIGNMENT 一致性已核验，记录见 `artifacts/v1.23.0-package-smoke.json`。ZIP SHA-256 为 `632a1336e2d9c9238cd117ef29f349408f0885e4e0aaba2785005330c7909d2d`，EXE SHA-256 为 `de8a62142176e8d67c270bdf069dac4bf27c17dbc3f5286025302058996e76fe`。
- v1.23.0 已提交 `55b5bb5`、推送 `main` 与 annotated tag，并发布到 https://github.com/jettcck/ActionPanel/releases/tag/v1.23.0。公开 ZIP 与 `SHA256SUMS.txt` 已下载并逐字节核对，记录见 `artifacts/v1.23.0-remote-verification.json`。
- 真实 URI、系统管理工具窗口及 UAC 桌面交互尚未验证，原版目标分类范围仍待对照。下一轮继续按 `ALIGNMENT.md`、`PLAN.md` 和 `reference/feature-matrix.md` 对齐完整功能和界面，目标保持 active。

## 历史停点 v1.10.0 已发布并核验远端附件

- 本轮补齐来源页及全部/部分动作复制，代码和策略见 reference/action-page-copy.md。专项核心 15 项、界面最终 10 项通过，完整 CTest 7/7 通过，64.44 秒。
- 初次全量 UI 超时源于旧测试未确认复制弹窗，已修正测试并保留原有断言和 60 秒全量超时。无需重做功能。
- 干净 ZIP 已生成并通过独立清环境启动，包内 README、ALIGNMENT 与工作区一致。日志、目录及哈希见 VERIFICATION.md 的 v1.10.0 local verification。
- 发布提交 2054ff3，标签 v1.10.0 已推送。ZIP 和 SHA256SUMS.txt 远端下载后与本地哈希一致，见 artifacts/v1.10.0-remote-verification.json。无需重复发布。
- 原版仍无可操作窗口，Computer Use 显式启动返回 ShellExecuteW returned 2。独立功能开发继续，复制语义和像素差异保留。
- 发布后继续页间移动、部分动作移动和页菜单等实际差异，完整目标 active。v0.80.0 至 v1.9.0 均无需重做。

## 历史停点

## 最新停点 v1.9.0 已发布并核验远端附件

- v1.9.0 已提交推送、标签并发布，发布提交 cb1c61f。远端 ZIP 和校验清单均已下载，SHA-256 与本地一致，见 artifacts/v1.9.0-remote-verification.json。v0.80.0 无需重做。
- 路径解析 21 组、Windows 专项 70 项、参数窗 4 项、Explorer 11 组规则通过。最终日志见 VERIFICATION.md 的 v1.9.0 最终重建复核。
- 最终 7-Zip 连续 10 轮共 40 次读取通过，见 artifacts/v1.9.0-thirdparty-release-1.txt 至 -10.txt。每次原文本与二进制格式恢复。
- 最终原生单轮通过，见 artifacts/v1.9.0-capture-release-final.txt，覆盖 10 次首轮忽略复制、发送上限、取消、失焦、所有者、延迟格式、三种占用与延后恢复。
- 压力测试仍复现已接受三次输入、目标仅收到一次，日志 artifacts/v1.9.0-capture-publish-5.txt。来源未确认，有限重试耗尽可能返回空选区，README、ALIGNMENT、选中文件对照及发行说明已披露，不能声称问题已消除。
- 复制专用输入使用目标布局扫描码及 10ms 间隔，通用 sendKeys 保持原实现。探针写入和恢复有限重试，写入前检查序号，其他进程新内容优先保留。
- 完整 CTest 7/7、66.06 秒，干净部署目录 dist/ActionPanel-1.9.0-release-64850e168d23492a85bff316c6079a28。最终 ZIP 与 EXE 哈希见 VERIFICATION.md。
- 独立 ZIP 清环境版本查询和启动通过，URI 注册项恢复，见 artifacts/v1.9.0-package-smoke.json。旧 verified 包已过期，本次只发布 dist/ActionPanel-1.9.0-win-x64.zip 的 cc4819... 摘要版本。
- artifacts/release_v19.py 已执行，正文读取 artifacts/v1.9.0-release-notes.md 并含已知输入丢失。无需重复发布本轮。
- 下一步继续真正的功能或界面差异。完整 1:1 目标 active，其他管理器、桌面特殊项目、多标签、原版窗口像素和多 DPI 仍未完成。

## 持续目标

继续对标 Quicker 的完整功能与界面，每轮更新发布 GitHub Release，直到完成逐功能、逐窗口的 1:1 验收。每 80 轮保存续接摘要，避免压缩后重做已完成工作。目标仍在进行，不能把部分模块通过测试视为整体完成。

## 工作区与发布

- 项目目录为 C:\Users\王锦楠\Documents\ActionPanel。
- 仓库为 https://github.com/jettcck/ActionPanel。
- v0.80.0 早已完成。v1.5.0、v1.6.0 已发布，远端附件均已下载并与本地哈希核对。
- v1.7.0 已发布，完整 CTest 7/7、独立 ZIP 启动及远端两个附件下载哈希核验通过，发布提交 befb300。
- v1.8.0 已发布，发布提交 c7ee182。完整 CTest 7/7、最终 Windows 专项 48 项、界面专项 4 项、实机专项 3 项及独立 ZIP 冒烟均通过。远端 ZIP 与校验清单下载核验一致，日志和哈希见 VERIFICATION.md。当前无运行中的构建、测试或发布会话。
- 不要重做 v1.5.0 文件保存模式、扩展名、筛选器、双输出及取消策略，或 v1.6.0 已打开文件夹列表。

## 本轮功能

- v1.6.0 已实现已打开文件夹列表，真实 Shell 枚举和选择已测。旧配置默认保持直接浏览，原版默认值和像素布局待核对。
- v1.7.0 修正 GetSelectedFiles 直接读取旧剪贴板的问题。优先读取目标 Shell 视图，接口不可用时使用可取消的复制捕获，新增首项、名称、数量和排序。
- 选中文件 Windows 专项 19 项、参数编辑器 3 项通过，均含初始化与清理。真实资源管理器当前 1 个选中项目已与 Shell.Application.SelectedItems 核对，未触发复制回退。
- 新字段、行为和剩余差异见 reference/selected-files.md。
- v1.8.0 新增 explorerselection.cpp/h，完整路径、文件名、regex、系统 ICU 全拼和首字母匹配，get/set 字段切换及指定句柄。实机首次发现批量 SVSI_DESELECTOTHERS 只保留最后一项，已修正。空选区 ERROR_NOT_FOUND 兼容已补。
- 最终实机 11 组选择/读取通过，含文件夹、无匹配、多选和清空。artifacts/test-selection-live.ps1 使用独立目录/窗口，测试后已关闭窗口。剪贴板准备重试保持所有断言，最终 Windows 专项 48 项通过。

## 下一步

1. v1.7.0 与 v1.8.0 发布验证已完成，无需重复。继续补齐第三方文件管理器真实复制、桌面/多标签和原版参数窗等剩余差异。
2. 保留原版拼音多音字和完整参数窗的差异记录，不把单模块通过视为整体完成。
3. 第三方复制以本文件最新停点为准。已补入有限重试并通过 7-Zip 重复验收，继续最终打包发布及桌面特殊项目、多标签和原版参数窗。
4. 全局剩余任务以 ALIGNMENT.md、PLAN.md 和 reference/feature-matrix.md 为准，界面、辅助触发、同步和服务端均继续保留在完整目标中。

## 当前参照限制

本地 Quicker 1.45.5.0 当前可捕获的是重复实例提示，点击确认和 Enter 后窗口枚举未变化。主面板、设置及编辑器尚未重新采集。已有主面板截图仅作为历史证据，不能作为最新全窗口验收。
最近 Computer Use 恢复后截图仍为相同提示，工具明确报告目标完整性级别高于 helper。未重复要求用户登录或钉住，独立开发继续。
Qt 部署存在中文 SDK 路径的翻译警告，已发布版本的独立启动通过。原版像素、多 DPI 和完整功能仍未完成对齐。

## v1.11.0 continuation

- v1.11.0 实现动作页部分动作移动到已有页面，保留动作 ID、快捷键和状态。核心覆盖在 `tests/core_tests.cpp`，原版移动对话框 UI 尚未采集和验收。
- 完整构建与 CTest 7/7 通过，独立解压包版本与隔离配置启动通过。日志和哈希见 `VERIFICATION.md` 与 `artifacts/v1.11.0-package-smoke.json`。
- 当前发布步骤为提交并推送 main、推送 v1.11.0 标签、创建 GitHub Release、上传 ZIP 与 SHA256SUMS，再下载两个附件核验哈希。
- 发布后回到 `ALIGNMENT.md`、`PLAN.md` 和功能矩阵继续对齐完整 Quicker 界面与功能，目标保持 active。
- v1.11.0 已发布 Release `https://github.com/jettcck/ActionPanel/releases/tag/v1.11.0`，提交 `6e519f7`，ZIP 和清单远端下载哈希核对通过。下一轮依 ALIGNMENT.md / PLAN.md / reference/feature-matrix.md 推进尚未完成的 Quicker 界面与功能。

## v1.12.0 continuation

- v1.12.0 增加动作页列表右键操作和统一场景迁移逻辑。完整 CTest 7/7、菜单专项 14/14、独立包版本和启动验证通过。
- v1.12.0 已发布，提交 `c0f939d`。两个远端附件均已下载并核对 SHA-256。Release 为 https://github.com/jettcck/ActionPanel/releases/tag/v1.12.0，证据见 VERIFICATION.md。无需重做 v0.80.0 至 v1.12.0。
- 原版 Quicker 页菜单项目、层级和像素尚未采集，完整 1:1 目标保持 active。

## v1.13.0 continuation

- v1.12.0 GitHub Release 已通过附件下载核验。v1.13.0 增加「信息」「复制 ID」及「生成加载动作页的动作」，已通过全量测试、专项和 ZIP 独立启动。
- v1.13.0 已发布，提交 `edaad07`。远端 ZIP 与 SHA256SUMS.txt 已下载并核验，见 https://github.com/jettcck/ActionPanel/releases/tag/v1.13.0 和 VERIFICATION.md。
- 下一轮继续按公开手册补齐从动作页列表拖放到目标场景的交互。页管理像素与原版实际剪贴板格式待对照，完整 1:1 目标继续 active。

## v1.14.0 continuation

- v1.13.0 已发布，公开附件下载哈希已核对。v1.14.0 动作页跨场景拖放已实现，完整构建、30 项专项和独立包启动验证均通过。
- v1.14.0 已发布，提交 9e9c768。两个远端附件均已下载核对。Release https://github.com/jettcck/ActionPanel/releases/tag/v1.14.0。后续继续对照 Quicker 动作页管理窗口交互和全局差异。

## v1.15.0 continuation

- 动作页删除与引用明细已发布，提交 fd52749。完整测试 7/7、专项 37 项、独立包启动和两个附件重新下载核验通过。https://github.com/jettcck/ActionPanel/releases/tag/v1.15.0
- 动态目标未计入引用统计。链接页的删除联动和确认窗口外观仍待原版对照。
- 继续核对主面板临时页退出、分页与场景页记忆。 完整 1:1 目标继续进行。

## v1.16.0 continuation

- 主面板分页与临时页返回已发布，提交 47c16f1。完整测试 7/7、专项 27 项、独立包启动和两个附件重新下载核验通过。https://github.com/jettcck/ActionPanel/releases/tag/v1.16.0
- 临时页返回入口和长页折叠样式尚未与原版逐像素对照。手写笔及多 DPI 实机操作待测。
- 继续核对主面板外观、场景管理窗口与触发交互。 完整 1:1 目标继续进行。

## v1.17.0 continuation

- 主面板工具栏状态绘制与中键收起已发布，提交 f0c05d6。完整 CTest 7/7、全量 UI 199 项、Windows 和离屏专项、独立包启动及公开附件核验通过。https://github.com/jettcck/ActionPanel/releases/tag/v1.17.0
- 首次 UI 崩溃日志保留在 artifacts/v1.17.0-package-first-failure.log。动态按钮轮询增加空指针保护后复测通过。
- 独立图标的原版轮廓、物理鼠标与多屏 DPI 尚未逐项核验。
- 下一轮核对腰栏工具菜单和应用程序管理窗口。完整 1:1 目标继续进行。

## v1.18.0 continuation

- 腰栏工具箱与已安装的软件已发布，提交 a98bb42。全量 CTest 7/7、Windows 和离屏专项各 24 项、独立包启动及两个远端附件回下载核验均通过。https://github.com/jettcck/ActionPanel/releases/tag/v1.18.0
- 工具箱模板和占用槽覆盖行为为本项目选择，商店应用专用入口、原版同 DPI 外观和物理鼠标拖放尚未核对。
- 继续按 reference/run-or-open.md:181-183 对齐基础动作编辑器的软件选择、路径、图标及名称回填和取消行为。 完整 1:1 目标继续进行。

## v1.19.0 continuation

- 基础动作编辑器选择已安装的软件已发布，提交 964fbc4。全量 CTest 7/7、Windows 和离屏专项各 27 项、独立包启动及两个远端附件回下载核验均通过。https://github.com/jettcck/ActionPanel/releases/tag/v1.19.0
- 保留多步骤动作的原名称和图标是本项目的处理方式。系统文件浏览器的手动操作、无开始菜单入口的商店应用和原版同 DPI 外观尚未核对。
- 继续对照 reference/run-or-open.md 的备用路径与工作目录参数，检查编辑器、配置和实际执行分支。 完整 1:1 目标继续进行。

## v1.20.0 continuation

- 启动动作的备用路径与工作目录已发布，提交 ceb77bb。完整 CTest 7/7 通过，耗时 81.11 秒。Windows 和离屏专项各 15 项通过，含初始化与清理。独立包启动及两个远端附件回下载核验均通过。https://github.com/jettcck/ActionPanel/releases/tag/v1.20.0
- 工作目录 0 在目标窗口没有有效目录时会停止动作，这是本项目的处理方式。Windows 11 同一窗口多标签切换和原版同 DPI 界面仍待核对。
- 继续对照 reference/run-or-open.md:172-178 的已运行窗口激活与激活快捷键，核对窗口匹配及未运行时的行为。 完整 1:1 目标继续进行。

## v1.21.0 continuation

- 已运行程序激活代码和编辑器选项已经完成。全量 CTest 7/7、Windows/离屏 UI 各 218 项通过（各 3 项按条件跳过）、实机窗口恢复/快捷键/取消 3 项以及独立 ZIP 冒烟均通过。详细日志和哈希见 `VERIFICATION.md` 的 v1.21.0 部分。
- 本地 `.lnk` 识别使用 Windows Shell COM 解析目标。多实例选择、商店应用路径映射、无窗口时原版回退策略和同 DPI 界面仍待核对。
- 已提交 `1735ccc`、推送 `main` 和 `v1.21.0` 标签，GitHub Release 已发布。ZIP 与 SHA256SUMS 公开下载后逐字节核对一致，见 `VERIFICATION.md` 与 `artifacts/v1.21.0-remote-verification.json`。下一轮继续按 `ALIGNMENT.md`、`PLAN.md` 和 `reference/feature-matrix.md` 推进完整 1:1 对齐，目标保持 active。

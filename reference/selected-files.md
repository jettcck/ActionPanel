# 获取选择的文件模块对照

## 参照

[官方手册](https://getquicker.net/KC/Help/Doc/getselectedfiles)说明支持获取选区和设置选区两种操作。页面快照保存在 artifacts/v1.7.0-getselectedfiles.html。
v1.6.0 及之前直接读取已有剪贴板，可能返回先前复制的文件。

## v1.7.0 已实现范围

GetSelectedFiles 按 ModuleServices.targetWindow 定位资源管理器视图，未指定目标时使用当前前台窗口。
资源管理器按 HWND 匹配，桌面使用 IShellWindows.FindWindowSW 的 SWC_DESKTOP。通过 IServiceProvider、IShellBrowser、IFolderView2 和 IShellItemArray 获取文件系统路径。
接口可用但没有选中文件时返回空结果，不发送 Ctrl+C，也不使用已有剪贴板。

接口不可用时，恢复目标窗口后调用 captureSelectedContent，发送 Ctrl+C 并等待新的剪贴板内容。
waitClipboardMs 接受 0–60000 的整数及动态表达式，默认 300 毫秒。
捕获使用独立探测格式识别本次复制并恢复原剪贴板。v1.7.0 接受本地文件 URL，v1.9.0 增加下述路径文本解析。动作取消在读取前、读取后和等待中检查，取消时不提交变量。

sortBy 支持 none、nameAsc、nameDesc、pathAsc、pathDesc。名称和路径采用忽略大小写的自然排序，默认保留接口返回顺序。原版排序选项尚未逐项对照。

| 参数 | 用途 |
| --- | --- |
| output | 路径列表，保持已有配置字段 |
| firstPath | 第一个路径 |
| names | 不含目录部分的名称列表 |
| firstName | 第一个名称 |
| count | 文件或文件夹数量 |
| isSuccess | 是否获得非空列表 |
| elapsedMs | 耗时，单位毫秒 |
| stopIfFail | 无选区时是否停止，默认 true |

全部输出均可省略。没有选区且允许继续时写入 false、0 和耗时，保留之前的路径与名称输出。任意输出赋值失败时保留整个原上下文。

## 验证证据

- DataModuleTests::selectedFilesUsesShellBeforeCopyAndCommitsAllOutputs
- DataModuleTests::clipboardModulesReadTextImageAndFiles
- DataModuleTests::selectedFilesReadsLiveExplorerWithoutClipboardFallback
- UiTests::selectedFilesParameterDialogPersistsAllOutputsAndSortOptions

Windows 专项 19 passed，界面专项 3 passed，均含初始化与清理。
真实资源管理器集成专项 3 passed，含初始化与清理，读取当前 1 个选中项目并与 Shell.Application.SelectedItems 核对，确认未使用复制回退。
回退内容、等待参数传递及取消事务通过注入服务验证。第三方文件管理器真实复制见 v1.9.0 验证。
首次 Windows 专项遇到系统剪贴板占用，未修改功能代码，重跑后全部通过。

真实 Shell 测试按环境变量 ACTIONPANEL_TEST_SELECTION_HWND 和 ACTIONPANEL_TEST_SELECTION_JSON 显式启用，后者为预期路径 JSON 数组文件。普通 CTest 不依赖用户当前选区，此专项默认跳过。

## v1.8.0 设置选区

operation 缺省为 get，旧配置保持原行为。选择 set 后，paths 指定每行一条规则，hWnd 可省略以使用动作目标窗口，也可填写十进制或 0x 前缀的句柄。paths 和 hWnd 支持变量表达式。count 返回最终选中的项目数。该操作只使用已有 Shell 视图，不打开新窗口。

- 完整路径和文件名采用忽略大小写的精确匹配。完整路径只匹配目标视图中已有的文件。
- regex: 后的表达式匹配文件名，默认区分大小写，可使用 (?i) 等正则选项。
- pinyin: 支持全拼和首字母的子串匹配，保留 ASCII 字母与数字，忽略筛选词中的空格和标点。使用系统 ICU Han-Latin 转写，多音字采用其默认读音。ICU 不可用时报告错误，选区保持不变。
- 多条规则取并集并去重，保持目标视图枚举顺序。空规则或没有匹配项时清空选区并返回 0。
- 修改前完成规则、输出类型、窗口和取消检查。先保存原选区，再清空并批量设置，Shell 调用失败时尝试恢复原选区，恢复失败另行报告。取消在应用选区前检查，外部修改期间不承诺可中断。
- 参数窗口按 get/set 切换输入与输出字段，切换时保留已填写内容。

实现位于 src/explorerselection.cpp，模块接入位于 src/datamodules.cpp。真实 Shell 测试使用独立临时目录和专用窗口，覆盖文件名、文件夹、完整路径、正则、全拼、首字母、多选、无匹配和清空。普通 CTest 默认跳过该实机专项，需配置 ACTIONPANEL_TEST_SET_SELECTION_ROOT 与 ACTIONPANEL_TEST_SET_SELECTION_HWND。

## v1.9.0 第三方复制路径

复制结果带有 URL 列表时仍优先使用列表，不混入同次复制的文本。仅有文本时，按换行拆分，支持完整路径、外侧双引号和 file: 本地 URL。文本中的全部非空项目必须是现有文件或目录，否则整个文本结果为空，继续沿用 stopIfFail 与原子输出策略。

7zFM 的窗口标题必须完整对应一个现有绝对目录。复制前后读到同一目录时，允许把不含路径分隔符、冒号和 . 或 .. 的单个名称拼入该目录。未知管理器不使用相对名称，也不使用 ActionPanel 的工作目录。压缩包内部路径不作为本地文件系统项目处理。

路径统一分隔符、清理路径、忽略大小写去重并保留首次出现顺序。文件 URL 列表延续既有行为，文本路径另行执行存在性校验。

Windows 延迟提供剪贴板格式时，读取本身可能改变序号。捕获在所有者保持相同的前提下重新读取全部字段，仅返回单次序号稳定的快照，所有者改变时不覆盖新内容。保留原有等待时限、取消和前台检查。文本路径移除末尾的空字符填充，包含内部空字符时整体拒绝。Shell COM 读取只在资源管理器或桌面窗口执行。

探针未被替换且目标窗口与控件焦点未变时，允许在原等待时限内最多发送三次 Ctrl+C，重试间隔至少 100 毫秒。剪贴板仍被打开、修饰键未释放或动作取消时不重试。新剪贴板所有者属于其他进程时直接保留新内容。窗口或控件失焦后不返回捕获结果。原生回归程序 SelectionCaptureWindowsTest 使用独立子进程窗口，覆盖首轮复制被忽略、重复读取、三次上限、短时限、取消、控件失焦、其他所有者、延迟格式和延后恢复保护。它需要交互桌面，未加入普通 CTest。

复制专用输入使用目标键盘布局的扫描码，四个按下/抬起事件分别发送，间隔 10 毫秒。通用 sendKeys 保持原行为。读取已声明但暂时不可取的文本、文件或图片格式时，在原等待时限内有限重读。保存原内容前等待剪贴板释放并核对稳定快照，探针写入与恢复各有至多 300 毫秒的占用重试，每次写入前重新核对序号。其他写入者改变序号后终止恢复。原生回归另含读取占用、探针前占用和延后恢复占用。

验证入口为 DataModuleTests::copiedSelectionsResolveOnlyVerifiedPaths 和 DataModuleTests::selectedFilesCopiesFromLiveThirdPartyManager。实机测试由 ACTIONPANEL_TEST_COPY_SELECTION_HWND 与 ACTIONPANEL_TEST_COPY_SELECTION_JSON 显式启用，后者是预期完整路径 JSON 数组。测试采用独立 7-Zip 目录，不依赖用户其他窗口，普通 CTest 默认跳过实机入口。实机专项连续重复，并同时检查文本和包含零字节的自定义剪贴板格式是否恢复。

## 剩余差异

- 原生压力测试曾出现 SendInput 接受三次复制批次、目标只收到一次的情况，有限重试可能耗尽并返回空选区。失去投递的具体来源尚未确认，不能把最终单轮通过解释为该问题已消除。测试同时检查接受的发送批次数和目标收到的次数上限。
- 原版拼音多音字、混合音节规则及特殊文件名的精确匹配语义尚未逐项对照。Shell 故障恢复分支尚未执行故障注入验收。
- 7-Zip 本地目录选区已实测。其他第三方管理器、压缩包内部项目、桌面特殊项目、资源管理器多标签、复制期间目录变更和失效窗口仍待实测。
- 原版排序选项、等待默认值、字体、间距和提示文案尚未逐项核对。

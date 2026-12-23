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
捕获使用独立探测格式识别本次复制并恢复原剪贴板，只接受本地文件 URL。动作取消在读取前、读取后和等待中检查，取消时不提交变量。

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
回退内容、等待参数传递及取消事务通过注入服务验证，第三方文件管理器真实复制尚未执行。
首次 Windows 专项遇到系统剪贴板占用，未修改功能代码，重跑后全部通过。

真实 Shell 测试按环境变量 ACTIONPANEL_TEST_SELECTION_HWND 和 ACTIONPANEL_TEST_SELECTION_JSON 显式启用，后者为预期路径 JSON 数组文件。普通 CTest 不依赖用户当前选区，此专项默认跳过。

## 剩余差异

- 设置选择的文件尚未实现，包含路径、文件名、regex 和 pinyin 规则及指定窗口句柄。
- 第三方管理器、桌面特殊项目、资源管理器多标签和失效窗口仍待实测。
- 原版排序选项、等待默认值、字体、间距和提示文案尚未逐项核对。

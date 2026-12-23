# 文件选择模块对照

## 参照

2026-12-24 读取公开手册，页面快照保存在 artifacts/v1.4.0-selectfile.html 和 artifacts/v1.4.0-selectfolder.html。

- [选择文件](https://getquicker.net/KC/Help/Doc/selectfile)
- [选择文件夹](https://getquicker.net/KC/Help/Doc/selectfolder)

## v1.5.0 已实现范围

选择文件 operation 支持 open、openMultiple 和 save，分别为打开单个、打开多个和保存文件。
title、initialPath、initialFileName 和 defaultExtension 支持动态文本。默认扩展名可带前导点，保存路径没有后缀时由对话框补全。
保存只选择路径，不创建或覆盖文件，已有文件的覆盖确认使用对话框默认行为。

filter 支持手册中的“文本文件|*.txt|图片|*.png;*.jpg”，也继续接受 Qt 的“文本文件 (*.txt);;图片 (*.png *.jpg)”格式。
名称含模式时使用扩展名字段作为实际模式。分号分隔的扩展名列表转换为空格列表。
output 为单个路径文本，openMultiple 时额外提供 outputList，输出 QVariantList。两个输出可分别省略。
旧配置仅含 multiple=true 时仍向 output 写列表，编辑器将其迁移到 openMultiple 与 outputList。

文件选择取消时保持路径输出不变，有 isSuccess 输出时赋 false 并继续，没有成功输出时返回失败并停止动作。
文件夹提供 cancelStops 选项，默认 false。开启时取消返回失败，关闭时可输出 false 并继续。
动作取消关闭对话框并返回失败。任意输出赋值失败都保留原上下文。
动态参数解析失败或筛选格式错误时不打开对话框。
文件夹展示标题、初始路径、显示已打开的文件夹、取消后停止和输出参数。

## v1.6.0 已打开文件夹列表

showOpenFolders 启用后枚举 Windows Shell 中的资源管理器文件夹，排除非文件系统位置、不存在的目录和普通文件，并按路径忽略大小写去重。
列表支持选择按钮、双击和“浏览其他文件夹”。初始路径匹配已打开目录时预选该项，列表为空时直接打开目录选择对话框。
选择前再次检查目录是否存在，目录已删除时保留列表并提示重新选择。取消策略、动作取消和原子输出与普通目录浏览共用。
showOpenFolders 默认 false，以保持历史配置的直接浏览行为。原版默认值与完整列表外观尚未逐项实测。

## 自动验证

- DataModuleTests::filePickerModulesExposeParametersAndValidateOutput
- DataModuleTests::filePickerSelectionAndOutputsAreAtomic
- DataModuleTests::filePickerRejectsInvalidInputsAndRespondsToCancellation
- DataModuleTests::filePickerSaveModesFiltersAndCancelPolicies
- DataModuleTests::filePickerCancelPolicyControlsFollowingWorkflowSteps
- DataModuleTests::folderPickerOffersOpenedFoldersAndKeepsOutputTransactions
- UiTests::filePickerModuleDialogsPersistOptionsAndSeparateFolderFields

自动测试禁用 Windows 原生对话框，操作实际 Qt QFileDialog，包含中文与空格路径、多文件列表、取消、错误输出与回滚。
真实 Windows Shell 路径集成由设置 ACTIONPANEL_TEST_EXPLORER_FOLDER 后新增的 liveShell 数据行验证，可选 ACTIONPANEL_TEST_FOLDER_SCREENSHOT 保存列表截图。
尚未人工验证 Windows 原生外壳对话框和多 DPI 外观。

## 剩余差异

已打开文件夹列表已用真实 Windows Shell 枚举验证。资源管理器多标签、特殊虚拟目录和网络共享仍待对照。
Windows 原生对话框的覆盖确认、系统特殊目录、网络共享和多 DPI 外观仍待实机验证。
原版参数窗口的布局、字体、间距及错误提示文案尚未逐项对照。

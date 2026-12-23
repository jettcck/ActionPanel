# 文件选择模块对照

## 参照

2026-12-24 读取公开手册，页面快照保存在 artifacts/v1.4.0-selectfile.html 和 artifacts/v1.4.0-selectfolder.html。

- [选择文件](https://getquicker.net/KC/Help/Doc/selectfile)
- [选择文件夹](https://getquicker.net/KC/Help/Doc/selectfolder)

## v1.4.0 已实现范围

选择文件的参数为 title、initialPath、filter、multiple、output 和 isSuccess。
multiple 默认为 false，单选输出文本。开启后输出 QVariantList，供列表变量使用。
filter 使用 Qt 的名称筛选语法，例如“文本文件 (*.txt);;图片 (*.png *.jpg)”。
选择文件夹只展示标题、初始路径和输出参数。

取消对话框时保持路径输出不变，并在配置 isSuccess 时输出 false。
动作取消关闭对话框并返回失败。任意输出赋值失败都保留原上下文。
动态标题、初始路径或筛选表达式解析失败时不打开对话框。

## 自动验证

- DataModuleTests::filePickerModulesExposeParametersAndValidateOutput
- DataModuleTests::filePickerSelectionAndOutputsAreAtomic
- DataModuleTests::filePickerRejectsInvalidInputsAndRespondsToCancellation
- UiTests::filePickerModuleDialogsPersistOptionsAndSeparateFolderFields

自动测试禁用 Windows 原生对话框，操作实际 Qt QFileDialog，包含中文与空格路径、多文件列表、取消、错误输出与回滚。
尚未人工验证 Windows 原生外壳对话框和多 DPI 外观。

## 剩余差异

手册中的选择文件支持打开单个、打开多个和保存文件三种操作，另有竖线分隔的筛选器、默认扩展名和初始文件名。
未配置成功输出时，取消选择文件应停止动作。当前取消返回正常。
选择文件夹还有显示已打开文件夹和取消后停止两个选项。当前尚未提供。

<div align="center">

# ✦ ActionPanel

**纯本地、零数据库、高颜值的 Windows 桌面效率动作面板与组合工作流引擎**

![Platform](https://img.shields.io/badge/Platform-Windows%2010%2F11%20x64-0EA5E9?style=flat-square)
![C++](https://img.shields.io/badge/C%2B%2B-20-4F46E5?style=flat-square)
![Qt](https://img.shields.io/badge/Qt-6.8%20Widgets-10B981?style=flat-square)
![Version](https://img.shields.io/badge/Release-v1.13.0-6366F1?style=flat-square)
![Build](https://img.shields.io/badge/MSVC%20%2FW4-0%20Warnings-10B981?style=flat-square)
![Tests](https://img.shields.io/badge/CTest-7%2F7%20Passing-10B981?style=flat-square)

[快速开始](#-快速开始) · [核心特性](#-核心特性) · [74-类工作流模块](#-74-类组合工作流模块) · [无数据库本地配置](#-无数据库本地配置与换机迁移) · [编译与打包](#️-从源码编译与打包) · [功能对齐表](./ALIGNMENT.md)

</div>

---

## ✨ 项目简介

### v1.13.0 变更

- 动作页右键菜单新增「信息」「复制 ID」和「生成加载动作页的动作」。
- 生成的动作存入剪贴板，可粘贴到槽位，运行后按 ID 临时加载原页。信息窗口显示配置中的 JSON 大小。

### v1.12.0 变更

- 动作页列表右键菜单支持重命名、复制或移动动作、调整顺序、移动到其他场景和从当前场景移除。
- 菜单遵守全局兜底页保护以及自有页和附加通用页的排序边界。
- 应用版本与 Windows 文件、产品版本统一从 CMake 项目版本生成。

### v1.11.0 变更

- “复制页…”窗口支持将选定动作移动到已有动作页，按原槽位迁移并保留动作身份；复制仍支持按槽位选择。

### v1.10.0 复制动作页

- 动作副本使用新 ID，编辑副本不修改来源动作，保留槽位和完整动作定义。快捷键不随动作复制，状态数据保持独立。
- 同一来源动作在多个选中槽位出现时，副本页内继续引用同一个新动作。全局区仅列出 12 个可见位置。
- 取消或验证失败不写入副本，链接已有页仍保持共享行为。原版复制窗口布局和重复引用的精确语义待核对，详见 [动作页复制对照](reference/action-page-copy.md)。

### v1.9.0 变更

- “获取选择的文件”兼容第三方管理器复制出的完整路径、引号路径和本地文件 URL 文本。
- 7-Zip 仅复制文件名时，使用复制前后保持一致且确实存在的窗口目录解析，过滤无效路径和含目录跳转的相对路径。
- 保留资源管理器 Shell 优先和文件 URL 优先行为，读取后恢复原剪贴板。详见 [选中文件对照](reference/selected-files.md)。
- 修正 Windows 延迟提供剪贴板格式导致的空结果，补充尾部空字符填充的路径解析。
- 复制遇到剪贴板短暂占用时，在原等待时限内最多发送三次。焦点变化、取消或其他程序复制新内容后停止重试，并保留新内容。
- 探针写入和原内容恢复遇到占用时有限重试，每次核对剪贴板序号。复制专用按键按目标键盘布局发送扫描码，并保持 10 毫秒间隔。
- 已知限制仍包括原生压力测试中的偶发输入未到达目标窗口，有限重试耗尽时可能返回空选区。其他管理器及原版完整界面继续对照。

**ActionPanel** 是一款使用 **C++20 / Qt 6 Widgets / Win32 / WinRT / COM** 从零独立编写的 Windows 本地效率启动器与自动化工作台：

- **纯本地、零数据库、解压即用**：无需安装任何数据库、无需注册云账号，所有动作、场景、触发规则与悬浮窗均以轻量 JSON 保存在本机目录，随时一键备份、换机直接拷贝即迁移。
- **内置可视化配置教程**：前端内置 6 大章节交互式使用指南（支持章节胶囊跳转、文内关键词搜索、直达本机配置目录），打开软件就能零门槛上手。
- **极光靛蓝活力前端**：采用全新极光靛蓝 + 晴空青现代渐变主题，内置 **⚡ 极光靛蓝 / 🌿 薄荷晴空 / 🌙 暗夜玻璃（Win11 毛玻璃）** 一键活力配色预设。
- **工程级质量验收**：MSVC 2022 `/W4 /permissive-` Release **零编译告警**，7 套 CTest（核心、轮盘、手势、动作剪贴板、数据模块、工作流、UI）**100% 全绿通过**。

---

## 🚀 快速开始

### 方式一：直接下载绿色免安装版（推荐）

1. 前往本仓库右侧 [**Releases**](https://github.com/jettcck/ActionPanel/releases) 下载 `ActionPanel-1.13.0-win-x64.zip`（软件内置多镜像自动检测与一键更新，支持启动自动检查、镜像故障转移、SHA-256 校验与覆盖重启）。
2. 解压至任意目录（已内置 Qt 6.8.3 运行库、TLS 插件与 MSVC CRT，无需额外安装运行环境）。
3. 双击运行 `ActionPanel.exe`：
   - 默认按 `Ctrl+Shift+Space` 或 **鼠标中键 / 轻按 Ctrl** 呼出快捷面板；按 `Ctrl+Alt+Space` 呼出**全局超级搜索框**（动作/拼音/计算器/单位换算/浏览器书签/本地文件/系统命令）。
   - 点击面板顶部 `?`、编辑器顶部 **「📖 配置教程」** 或托盘菜单 **「📖 使用与配置指南」** 即可查看内置图文教程。

### 方式二：命令行与外部集成

```powershell
# 查看版本
.\ActionPanel.exe --version

# 使用独立配置文件启动编辑器（含内置示例）
.\ActionPanel.exe --config .\examples\workflow-demo.json --editor

# 外部命令行直接运行指定动作并等待返回 JSON 结果
.\ActionPanel.exe --run-action "日报模板" --parameters "write_to_vars=true&message=Hello" -c
.\ActionPanel.exe "actionpanel:runaction:动作ID?参数内容"
```

---

## 🎯 核心特性

| 模块 | 核心能力 |
| --- | --- |
| **主面板与拼音秒搜** | 3×4 全局区 + 4×4 场景区（按当前前台软件自动切换）、独立分页、场景锁定、钉住置顶、**中文拼音首字母与相关性排序搜索**（如输入 `rbmb` 秒搜「日报模板」）、拖动交换 / `Ctrl` 拖动复制 / `Ctrl+C/X/V` 跨窗口系统剪贴板 |
| **活力外观与毛玻璃** | 自定义按钮尺寸/圆角/间距/字体/背景图/悬停放大、Windows 11 DWM 毛玻璃背景、内置 **极光靛蓝 / 薄荷晴空 / 暗夜玻璃** 一键活力预设 |
| **轮盘菜单 & 鼠标手势** | 内圈 8 格 / 外圈 8~16 格 / 全局扩展轮盘（按住滑动即触发）、鼠标手势轨迹归一化识别与自绘轨迹、按场景继承覆盖 |
| **划词菜单与左键辅助** | 拖选或双击显示选区菜单；按住左键并按下 C/X/V/A/S/D/R/B/Z/I/U、CapsLock 或 X1/X2 后执行复制、剪切、粘贴、全选、搜索、删除、运行、格式编辑及回车 |
| **文本指令分享** | 选中规则后右键“分享”，填写支持 GET 和条件 PUT 的 HTTPS 目录和配置包标题，核对内容后上传。新建使用 `If-None-Match: *`，勾选更新后使用 `If-Match: *`，服务端须支持这些条件。复制生成的 `.aptext.json` 直链，在另一台设备点“从链接下载”，核对规则并选择导入，保存后生效。每包最多 500 条、2 MiB。当前支持直连，不含托管账户、网页分享和重定向。 |
| **快捷键与自动化触发** | 每动作最多 **64 组**独立全局快捷键。文本指令支持正则、动作传参、分组、搜索和批量移动。双击规则可选择操作类型，右键可移组、导出或删除。支持键入纯文本、粘贴纯文本或 HTML、多步骤输入、常用功能和打开或运行。在文本指令、轮盘或手势中选择“键鼠控制”，可粘贴分号分隔的录制数据或本地录制 JSON。例如每行依次填写 `0; KD; LShiftKey;`、`50; KP; D1;`、`0; KU; LShiftKey;`。发送快捷键支持直接录入按键组合，运行动作支持按名称查找。按键 B 可填写 `FILE:D:\示例.txt`，触发时读取并校验文件内容。键入纯文本可用 `{0:yyyy-MM-dd}` 输入当前日期。清除缩写后可向原输入框发送快捷键（如 `Ctrl+B`），也可用“键入内容（按键 B）”发送按键序列，例如 `{HOME}+{END}` 选中当前行。设置可单独关闭文本指令，录入无修饰的单键作为全局默认触发键或为单条规则单独设置，也可排除指定进程。规则可通过本地配置包选择性导入和导出，也可分享到自有 HTTPS 目录，并可设定输入法开启时用退格删除缩写或用 Esc 取消候选。 |
| **桌面悬浮窗** | **设置页 9** 可视化管理悬浮动作按钮（`ActionButton`）、桌面便签（`TextNote`）、触发浮标（`TriggerOrb`），支持按进程自动显隐与拖动位置自动持久化 |
| **快速截图与键鼠录制** | 区域/窗口/全屏截图 + 画笔/矩形/椭圆/箭头/文字/马赛克标注；低级钩子键鼠录制与变速重放 |
| **本地安全与维护** | **设置页 10** 一键校验备份与原子恢复、删除动作自动归档**动作回收站**一键还原、`.apkg.json` 防篡改 SHA256 动作包导入导出、`HKCU\...\Run` 开机自启动管理 |

---

## ⚡ 76 类组合工作流模块

三栏可视化组合动作设计器（模块工具箱 / 嵌套步骤树 / 类型变量与子程序），支持 `{变量}` 插值、`$=` 表达式、`$$` 原文、持久状态变量（2 秒延迟合并缓存）、单步调试与 HTML 调试过程报告：

- **流程控制与子程序**：赋值、如果/否则、每个循环、重复循环、跳出/继续、步骤组（支持忽略错误与日志屏蔽）、动作内子程序调用与变量映射、返回/停止。
- **文本、日期与实用工具**：正则替换/提取、文本/列表/词典处理、UTF/GB18030 文本文件、日期时间计算、**临时路径（支持程序退出自动清理）**、路径提取/组合、系统路径、GUID、随机值、数字比较、**数字转换（含进制与人民币中文大写）**、颜色计算与转换。
- **文件、窗口与系统控制**：文件目录全生命周期 + 回收站 + `.lnk` 解析 + **Win32 目录变更监视（`watch`）**、窗口查找/激活/缩放/置顶/透明度/`SendMessage`/`PostMessage`/子窗口枚举、系统概览/显示器/电源/网络/环境变量/注册表读写删/Core Audio 主音量、剪贴板格式检测与等待变化。
- **网络、视觉与识别**：HTTP 多方法请求与 5xx 重试、文件下载（`Range 206` 断点续传 + SHA256 校验）与 Multipart 上传、RFC 6455 **WebSocket（含断连自动重试）**、SMTP（`STARTTLS`/`SSL`/多附件）、**零依赖离线二维码编解码**（ISO/IEC 18004 + Reed-Solomon 纠错）、**Windows 原生 WinRT OCR**、屏幕找色/多点找色/**多尺度模板找图**/OCR 找字。
- **多语言脚本与宿主集成**：PowerShell / Python / Node.js / WSH (JScript/VBScript) / CMD / **C#（`csc.exe` SHA256 编译缓存 + 变量双向映射）**、Chrome/Edge **CDP 浏览器控制**、RFC 4180 CSV/TSV 与 **Win32 COM `IDispatch` Office 自动化**。

---

## 💾 无数据库本地配置与换机迁移

所有配置默认保存在 `%LOCALAPPDATA%\ActionPanel\`（也可通过 `--config <路径>` 任意指定），换机只需拷贝整个目录即可无损迁移：

```text
%LOCALAPPDATA%\ActionPanel\
├── actions.json                 # 核心配置：动作、步骤、场景、外观、热键、轮盘与手势（v4，兼容 v1/v2/v3 自动备份升级）
├── automation-triggers.json     # 自动化触发规则与文本指令
├── floating-widgets.json        # 桌面悬浮窗配置与记忆位置
├── states/                      # 持久状态变量与按钮角标（徽标）
├── backups/                     # 一键校验配置备份
├── recycle/                     # 动作回收站（删除动作自动归档）
└── activity.log                 # 运行状态日志（不记录隐私剪贴板正文）
```

---

## 🛠️ 从源码编译与打包

### 环境要求

- Windows 10 / Windows 11 x64
- Visual Studio 2022（MSVC C++20 工具集 + Windows SDK）
- CMake 3.24+
- Qt 6.8+（MSVC 2022 64-bit，含 `Widgets`、`Network`、`Svg`、`Test`）

### 一键构建、全量测试与打包

```powershell
# 仅构建并运行 7 套 CTest 自动化测试
.\scripts\build.ps1

# 构建 + 全量测试 + windeployqt 部署 + 生成 Release 压缩包
.\scripts\build.ps1 -Package

# 指定自定义 Qt 安装路径
.\scripts\build.ps1 -QtRoot "C:\Qt\6.8.3\msvc2022_64" -Package
```

构建产物位于 `build\Release\ActionPanel.exe`，绿色部署目录位于 `dist\ActionPanel\`，分发包位于 `dist\ActionPanel-1.7.0-win-x64.zip`。

---

## 📁 项目源码结构

```text
ActionPanel/
├── CMakeLists.txt               # CMake 构建配置与 7 套 CTest 注册
├── scripts/build.ps1            # 一键构建、测试与打包脚本
├── src/
│   ├── main.cpp / controller.*  # 应用入口、单实例通信、托盘、实时触发与悬浮窗调度
│   ├── palettewindow.*          # 3×4 + 4×4 主面板、拼音搜索、拖放与 DWM 毛玻璃
│   ├── editorwindow.*           # 基础动作编辑器与活力主题顶栏
│   ├── workflowwindow.*         # 三栏组合动作设计器与动态参数弹窗
│   ├── settingswindow.*         # 12 页分类设置中心（含自动化、悬浮窗、维护与内置教程）
│   ├── guidecontent.*           # 零数据库内置配置教学文档 HTML
│   ├── theme.*                  # 极光靛蓝活力主题与渐变应用图标
│   ├── circle* / gesture*       # 轮盘菜单与鼠标手势引擎及编辑器
│   ├── floatingwindow.*         # 桌面悬浮按钮 / 文本便签 / 触发浮标
│   ├── automationtriggers.*     # 文本指令、扩展热键与自动触发调度引擎
│   ├── maintenance.*            # 校验备份、动作回收站、.apkg.json 动作包与开机自启
│   ├── *modules.*               # 76 类工作流模块（数据/工具/系统/网络/视觉/宿主脚本）
│   └── pinyinsearch.* / ...     # 拼音检索、状态缓存、热键、低级钩子、外部命令
├── tests/                       # 7 套自动化单元测试与 UI 端到端测试
├── assets/ & examples/          # Font Awesome 图标资源与示例工作流
├── licenses/                    # 第三方组件开源许可（Qt / Font Awesome）
└── reference/                   # 功能对照矩阵与设计参考文档
```

---

## 📚 相关文档

- [ALIGNMENT.md](./ALIGNMENT.md) — 功能实现状态与边界对照表
- [PLAN.md](./PLAN.md) — 分阶段实施路线与完成清单
- [VERIFICATION.md](./VERIFICATION.md) — 各版本编译、原生 Windows 11 测试与清环境实机验证记录
- [THIRD_PARTY.md](./THIRD_PARTY.md) — 第三方库与开源许可证声明

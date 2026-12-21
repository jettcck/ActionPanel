# 本机 Quicker 1.45.5.0 的界面证据

本机程序是 x64 .NET/WPF 桌面自动化工具。界面类存在控制流混淆，部分反编译失败，IL 与独立设置实体仍足以确认面板结构和外观字段。此次分析只涉及面板与外观；参照目录只读，ActionPanel 使用 C++/Qt 实现。

## 关键证据

| 地址 / 位置 | 类型 | 内容 | 意义 |
| --- | --- | --- | --- |
| `Quicker.exe` CLR RVA `0x2000`，72 字节 | PE/CLR | Machine `0x8664`；`.text` 熵 6.241，`.rsrc` 熵 4.579 | 托管 x64，可从界面类型/IL 定位 |
| SHA256 | 文件标识 | `AC815C9280DEE1FF2E476DA5F6035A0451D07D3C0C4E12A02F0861F19FD4D8BD` | 固定此次参照样本 |
| `PopupWindow::RmlVI0y098D`，RVA `0x1a513c`，IL `0036–0057` | IL 调用 | `GlobalBtnCanvas`，行数 3、列数 4、全局 true | 全局区 12 槽；`artifacts/reference-ui/PopupWindow.il:5957` |
| 同方法，IL `01dc–01fd` | IL 调用 | `ContextBtnCanvas`，行数 4、列数 4、全局 false | 上下文区 16 槽；`artifacts/reference-ui/PopupWindow.il:6086` |
| `AppHelper::CreateButtonsOnCanvas`，RVA `0x1047f4` | 方法签名/IL | 参数为 canvas、rowCount、colCount；Left=`col*(buttonSize+space)`，Top=`row*(buttonSize+space)+topSpace` | 验证参数顺序和间距含义；`artifacts/reference-il/Quicker.il:767608` |
| `Quicker.Common.Entities.UiSettings` | 实体默认值 | ButtonSize 77、ButtonSpace 1、FrameBorderWidth 2、FontSize 12、FontWeight 400；按钮白色 | 可扩展的外观项；`artifacts/reference-ui/Quicker.Common.Entities.UiSettings.decompiled.cs:3` |
| 同实体 `:43` | 默认开关 | `EnableZoomEffect = true` | 支持默认启用悬停放大；具体倍率/动画仍待观察 |
| 同实体 | 颜色与显示 | 独立背景/工具栏/文字/图标/悬停色、字体、背景图片及透明度、阴影、模糊模式、长名称缩小 | 后续设置应具有实际渲染行为 |
| `artifacts/quicker-pinned-reference.png` / `quicker-panel-reference.png` | 本地截图 | 灰标题、四列三行白按钮、腰栏圆点与工具、空灰场景、底栏 | 与 IL 交叉验证；截图约 308×623 像素，仅代表此次环境 |

代码中的默认尺寸与本地截图不完全对应，可能存在用户外观设置或缩放差异，原因尚未确认；不能把源码默认值当作当前生效值。ActionPanel 0.8.0 默认 76 像素格、308×620 面板仍是近似，未完成像素验收。

## 已执行与复现

工作目录：`C:\Users\王锦楠\Documents\ActionPanel`。未找到现成 `re_triage.py`，已生成最小 PE/CLR 分诊结果 `artifacts/quicker-ui-triage.json`。ILSpyCmd 9.1.0.7988 位于项目 artifacts，不纳入应用运行依赖。

```powershell
Get-FileHash -LiteralPath 'C:\Program Files\Quicker\Quicker.exe' -Algorithm SHA256
Get-Content -LiteralPath .\artifacts\quicker-ui-triage.json
dotnet .\artifacts\tools\ilspycmd\tools\net8.0\any\ilspycmd.dll --version
dotnet .\artifacts\tools\ilspycmd\tools\net8.0\any\ilspycmd.dll --disable-updatecheck -t Quicker.Common.Entities.UiSettings 'C:\Program Files\Quicker\Quicker.Common.dll'
rg -n -A 15 'IL_0036:.*GlobalBtnCanvas|IL_01dc:.*ContextBtnCanvas' .\artifacts\reference-ui\PopupWindow.il
rg -n -A 185 'void CreateButtonsOnCanvas' .\artifacts\reference-il\Quicker.il
```

`PopupWindow` 的 C# 反编译实际在 async 变换中报 `ArgumentOutOfRangeException`，随后改为 IL 输出成功。`-il -t Quicker.View.PopupWindow` 在该工具版本仍产生整个程序集 IL，已单独提取 PopupWindow；后续应搜索局部文件，避免再次输出整个程序集。

## 未解决项

本地设置、编辑器与其他窗口尚未采集；工具没有枚举出可操作的 Quicker 主窗口。毛玻璃、全部图标、字体/缩放、交互细节和完整功能仍需逐项核验。现有截图与 IL 可以继续支持独立界面开发，不代表已经完成全量对齐。

0.48.0再次尝试：窗口工具最初未枚举Quicker，显式启动后返回“登录Quicker”窗口（id3542948），未操作认证。原有已钉住面板截图仍为历史证据，当前主面板/设置/管理窗口未重新核验。ActionPanel发行窗口也未被工具枚举，显式启动报未暴露可操作窗口，详见 `../VERIFICATION.md` 的0.48.0记录。

# 外部启动动作参照

来源：https://getquicker.net/KC/Manual/Doc/quicker-starter

2026-12-18 获取，原文 `artifacts/quicker-starter.html`，标准库 HTMLParser 提取为 `artifacts/quicker-starter.txt`。

手册记录：动作标识可以为 ID、唯一名称或动作库 ID。`QuickerStarter.exe runaction:标识` 可启动动作；单参数字符串 `runaction:标识 参数` 或 `runaction:标识?参数` 可传参。`-c` / `-c30` 等待动作通过停止模块返回结果；默认等待 20 秒。URI 支持 `quicker:runaction:标识?参数` 以及 debugaction 等其他命令。

ActionPanel 0.20.0 独立实现 `--run-action`/`--parameters` 与 `runaction:` 参数形式，ID 优先和名称精确唯一匹配，冷热启动及同配置实例转发。JSON 请求保留原始参数，通过既有 quicker_in_param/自动写变量路径运行。默认回执表示启动被受理；`--wait 1` 至 `--wait 3600` 等待完成，返回 completed/success/result/timedOut。主程序停止返回可输出解析后的文本，默认子程序返回不设置动作返回值；选择停止整个动作时可从子程序设置动作结果，标记出错返回失败，自然结束返回空文本。超时继续运行，执行失败不弹模态窗口；请求提交后不自动重试，防止回执丢失造成重复执行。通信大小上限 512 KiB，参数 65536 字符，CLI 仍受 Windows 命令行长度约束。

0.34.0 增加 `--debug-action`、`debugaction:标识?参数` 和 `debugaction:标识 参数`，使用已有参数/选择器与完成回执；连续执行并收集 HTML 日志，不在第一步暂停，不改变会话自动调试选择。IPC 增加可选布尔 debug 字段，旧请求缺省 false，错误类型事务拒绝。`actionpanel:runaction:` / `actionpanel:debugaction:` 前缀只支持作为命令行文本解析。

当前实现注册当前用户的 `actionpanel:` URI 协议，并支持 `-c`/`-cN` 控制台等待别名。已有手册记录 `quicker:runaction:`；本项目也兼容 `actionpanel://`、`quicker://` 及路径式 `runaction/`、`debugaction/`。这几种双斜杠与路径式形式是项目扩展，官方手册未确认。百分号编码仅在双斜杠 URI 形式中、完成动作标识与参数拆分后解码，因此参数内编码的问号不会改变命令分隔。不会覆盖本机 quicker 协议。`exesettings:` 打开场景和动作管理器；`settings:` 仅接受页面显示标题或本地页面标识作为定位符。官方页面 ID 映射仍未确认。`showmessage:` 支持无类型的信息提示和 info、success、warning、error 四类消息。success 用绿色完成标记，其余分别使用信息、警告和错误图标。动作库 ID、`installskin:` 和 `previewaction:` 仍未实现。

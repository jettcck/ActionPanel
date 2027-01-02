# 动作徽标

来源：[状态存取](https://getquicker.net/KC/Help/Doc/statestorage)的“更新动作修饰”部分，离线文本为 `../artifacts/statestorage.txt`。官方说明图标在动作左上角、文字在右上角，允许同时显示；空内容清除，动作结束后保留。0.44.0 新增以下操作，沿用 stateStorage 步骤，步骤总数仍为 31。

| operation | 参数 |
| --- | --- |
| setBadgeText | badgeText 徽标文字、badgeBackground 背景色（缺省红 #ff0000）、badgeForeground 文字色（缺省白 #ffffff） |
| setBadgeIcon | badgeIcon：fa:名称:#RRGGBB，如 fa:check:#00ff00 |

各文本参数支持变量、插值和表达式。徽标操作无需 key；参数窗隐藏状态键和读写字段，仅显示相关徽标参数和可选 success 输出。颜色严格为六位十六进制 #RRGGBB；空颜色取默认值。图标名称使用 Font Awesome 4.7，共 786 个名称/别名；不同版本 Quicker 图标库可能有额外名称，尚未完整对照。字体和名称映射来自 FortAwesome 官方 v4.7.0，直接编译到资源中，不需安装字体，原文件及许可出处见 THIRD_PARTY.md。

success 输出先在上下文副本转换，再写磁盘，避免输出类型失败后仍修改徽标。无效颜色/名称或 IO 失败且选择 success 时输出 false；未选择则步骤失败。只有成功写入才发出更新事件。后续步骤失败不会回滚已经设置的徽标。子程序使用主动作 ID；局部运行显式徽标操作同样生效。设置文字保留图标，设置图标保留文字和颜色，清空各自参数只清除各自内容。

数据位于配置旁 states/_action_adorn.json，顶层按动作 ID 索引。每条包含 text/background/foreground/icon；文件锁读取最新版本合并，只更新指定字段，保留其他动作和未知字段，QSaveFile 原子替换，8 MB 限制。读取损坏文件不覆盖，启动记录 ADORNMENT_LOAD_ERROR 并使用默认无徽标显示。字段结构为本项目定义，不声明与 Quicker 修饰文件兼容。

Controller 启动读取并在运行器通知后更新 PaletteWindow。更新现有按钮，不重建网格；全局区、上下文区、搜索、隐藏名称及悬停预览均保留徽标。文字使用 10 px 粗体、15 px 高度，右上对齐，最大半个按钮宽度并省略；图标在左上不超过 18 px，按设备比例渲染。尺寸是当前实现值，未与原版同 DPI 逐像素核验。

v1.190.0 起，悬浮动作、关联页及手动网格同步显示动作徽标。悬浮页和文本悬浮窗复用面板按钮，徽标更新时保留已有控件。手动网格在每个格子内绘制，空格、便签和触发浮标不显示动作徽标。

0.45.0 已增加动作数据清除菜单，同时清除状态和徽标，见 action-data.md。v1.189.0 起，附加菜单与图标、文字分别更新。修饰云备份、外部进程修改文件后自动刷新及完整图标库和原版参数窗对照待补。删除动作不自动删除历史修饰，创建新 ID 不继承旧数据。文档化的正常结束变量保存/两秒缓存差异继续见 variable-state.md、state-storage.md。

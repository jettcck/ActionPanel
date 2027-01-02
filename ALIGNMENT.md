v1.12.0 增加动作页列表右键菜单，提供重命名、动作复制/移动、排序、跨场景移动和移除。菜单与按钮共用场景迁移逻辑，并保护全局兜底页和附加通用页顺序。原版菜单项目、层级和像素尚未实测。

v1.14.0 支持从动作页列表拖放到目标场景，有效目标显示边框，跨场景拖放与按钮、菜单共用迁移逻辑。原版拖动手柄、目标样式和窗口像素待实测。

v1.13.0 补齐公开手册列出的页信息、复制 ID 和生成加载动作页动作。信息窗口显示紧凑 JSON 的字节数。生成的动作使用 ActionPanel 剪贴板格式。原版信息窗口及格式未实测。

# Quicker 功能与界面对照

v1.208.0 根据[发送文本手册](https://getquicker.net/KC/Manual/Doc/send-text)和[表单截图](https://files.getquicker.net/_sitefiles/kc/yuque/0/2019/png/154440/1552739865139-7daf8a61-5747-4a58-9d9b-ddf1816ec43a.png)增加两项复选框。新建时默认模拟键入，已有动作按原配置粘贴。复用本地输入序列，验证了命令内容、无目标窗口、编辑及保存。未向真实应用输入文本或回车，未比较输入法差异。

v1.207.0 根据[运行程序表单](https://files.getquicker.net/_sitefiles/kc/yuque/0/2022/png/272392/1649401484173-5ced55e5-5631-416a-b9ef-2d562f291e44.png)和[打开网址表单](https://files.getquicker.net/_sitefiles/kc/yuque/0/2022/png/272392/1649300693697-4166c21b-d6ef-4ede-b135-f0249cf5be37.png)，路径自动折行，“选择…”与路径框等高，参数和网址增加展开按钮。展开窗口、四行高度上限、快捷键与过期修改提示由本项目实现，原版弹窗行为未实测。

v1.206.0 按[运行程序手册](https://getquicker.net/KC/Manual/Doc/run-or-open)区分直接运行的程序与 Windows 文件关联。用本机临时文档、目录和快捷方式核验路径识别和图标，并拦截系统打开请求。实际关联应用的前台效果未验证。动作管理窗口从已安装列表选择快捷方式且未配置程序专用参数时，沿用“打开文件”类型。

v1.205.0 根据[运行程序手册](https://getquicker.net/KC/Manual/Doc/run-or-open)及[表单截图](https://files.getquicker.net/_sitefiles/kc/yuque/0/2022/png/272392/1649401484173-5ced55e5-5631-416a-b9ef-2d562f291e44.png)，备用路径改用多行编辑，激活窗口快捷键与其他输入框左侧对齐，增加按键语法链接。三个编辑入口都使用原有的 `fallbackPath` 字段。变量求值失败时继续查找、按类型匹配文件或目录、启动失败后停止的规则由本项目定义，原版对这些边界的处理未实测。

v1.204.0 根据[运行程序手册](https://getquicker.net/KC/Manual/Doc/run-or-open)和[运行程序截图](https://files.getquicker.net/_sitefiles/kc/yuque/0/2022/png/272392/1649401484173-5ced55e5-5631-416a-b9ef-2d562f291e44.png)，在工作目录下增加窗口风格和说明文字。截图可确认“普通(Normal)”及控件位置。其余三项按 Windows 的启动显示方式实现，原版下拉文字及顺序尚未实测。用隐藏子进程读回启动标志，通过拦截验证 Shell 和管理员启动请求。未弹出 UAC 或切换桌面窗口。

v1.203.0 对照[打开网址手册](https://getquicker.net/KC/Manual/Doc/open-url)、[浏览器列表](https://files.getquicker.net/_sitefiles/kc/yuque/0/2022/png/272392/1649301916929-698fd05d-d81f-4b8b-a73d-b5ca77a0cb59.png)和[自定义路径](https://files.getquicker.net/_sitefiles/kc/yuque/0/2022/png/272392/1649302575951-3d1623ce-6cf3-42bd-a00e-4b51e3d974be.png)，三个编辑入口提供相同的九个选项。使用 Windows 网页控件承载本地浏览器，在隐藏窗口访问本机测试站点。外部启动参数、App 模式、前台程序匹配和 Windows 11 的 IE 处理已用拦截测试核对。真实浏览器前台联测、原版未识别前台浏览器时的行为和同屏像素核验未执行。

v1.202.0 按[创建和编辑动作](https://getquicker.net/KC/Manual/Doc/create-edit-actions)和[基础动作表单](https://files.getquicker.net/_sitefiles/kc/yuque/0/2022/png/272392/1649401484173-5ced55e5-5631-416a-b9ef-2d562f291e44.png)将已存基础动作接入双栏窗口。管理窗口、组合动作编辑器继续提供各自的高级功能。冲突处理和保留原字段的规则由本项目定义，原版保存冲突行为尚未实测。

v1.201.0 依据[空槽位菜单](https://files.getquicker.net/_sitefiles/kc/yuque/0/2019/png/272392/1563077726628-fd6eee9a-86da-4409-90ec-6625e0222ba3.png)和[网址动作窗口](https://files.getquicker.net/_sitefiles/kc/yuque/0/2022/png/272392/1649300693697-4166c21b-d6ef-4ede-b135-f0249cf5be37.png)增加新建入口和双栏草稿窗口。运行命令复用程序启动，发送文本复用粘贴文本。复制文本和等待仍可从下拉框选择。新建组合动作、已有动作管理、粘贴和添加已有动作入口保留。浏览器选择和窗口风格待补，尺寸、草稿切换与冲突处理未与原版实机核对。

v1.200.0 参考[图标库截图](https://files.getquicker.net/_sitefiles/kc/yuque/0/2021/png/272392/1617598309993-77bd073d-a208-44da-974c-5b2f0251e0fa.png)和[矢量图标手册](https://getquicker.net/KC/Manual/Doc/svg-icon)，补上“灰”和地球按钮。截图未展示点击效果，按预览色切换和手册中的图标网页实现。选择窗口与腰栏图标库共用工具条。字体来源、控件尺寸和原版有差异。

v1.199.0 按[设置图标的操作演示](https://getquicker.net/KC/Manual/Doc/set-action-icon)保留粘贴图片后直接更新预览的行为。额外提供右键裁剪、方形选区、预览和重置。裁剪窗口为本地设计，原版是否有同一入口及其布局尚未确认。矢量图标不进入位图裁剪模式。

v1.198.0 对照[选择图标窗口](https://files.getquicker.net/_sitefiles/kc/yuque/0/2019/png/272392/1553079767216-fed821b9-33cc-41fb-a249-16a88a28a1ef.png)，加入搜索栏、本地文件选择、七列图标、加载更多、站点链接和选择、取消按钮。来源为本地动作图标，不依赖账号。原版上传记录与云端检索未接入。面板新建的网址动作以“打开网页”为默认标题，获取网站图标时也会自动替换。

v1.197.0 对照[多行文字标题截图](https://files.getquicker.net/_sitefiles/kc/yuque/0/2024/png/272392/1710660683176-3a04767d-7a36-4a12-9bb6-b05340c31b2f.png)，补齐无图标时的居中布局、换行显示与实时预览。允许保留图标，在有限的标题区域分行。悬浮网格和轮盘同步处理换行。保留配置原文，搜索索引沿用原有名称。原版字体、逐像素布局与换行过多时的行为待核对。

v1.196.0 对照[获取网站图标演示](https://files.getquicker.net/_sitefiles/kc/yuque/0/2019/gif/272392/1553048214950-7be9ec76-bdcf-47f1-b486-1dda173e7d5d.gif)，在“打开网址”输入框下方加入“获取网站图标”。按点击异步获取 Favicon 和网页标题，支持取消和站内回退。网页标题仅自动填入单步骤的空标题、“新动作”或当前网址标题。仅测试本地 HTTP 服务，跨域图标、需要登录或执行脚本的网站及原版网络行为待核对。

v1.195.0 对照[获取文件图标演示](https://files.getquicker.net/_sitefiles/kc/yuque/0/2019/gif/272392/1553048214949-04e7a317-13da-4bea-8f7e-a0d6f4de3a0d.gif)，补齐单步骤文件浏览后的标题、图标和面板预览。普通文档按 Windows 文件关联取图标，文件夹使用目录图标。保留多步骤动作的自定义外观。文件预览缩略图、目录个性化图标和原版同屏比对待补。

v1.194.0 对照[为动作设置图标](https://getquicker.net/KC/Manual/Doc/set-action-icon)和[矢量图标手册](https://getquicker.net/KC/Manual/Doc/svg-icon)，支持动作右键和编辑器预览卡片粘贴本地图片、截图与小型静态 SVG。用配置内嵌方式保存，保留路径选择方式。裁剪、云图标及真实系统剪贴板的同机对照待补。

v1.193.0 对照[批量设置图标](https://getquicker.net/KC/Manual/Doc/svg-icon)和[复制图标名截图](https://files.getquicker.net/_sitefiles/kc/yuque/0/2021/png/272392/1617598309993-77bd073d-a208-44da-974c-5b2f0251e0fa.png)，补齐腰栏四个菜单项、图标库网格右键复制名称和跨窗口连续拖放。支持自定义颜色，保留离线字库和底部颜色栏。原版灰度按钮、网页入口、真实鼠标和同屏像素仍待核对。

v1.192.0 对照[动作外观](https://files.getquicker.net/_sitefiles/kc/yuque/0/2020/png/272392/1587007316332-20d26f70-8187-475f-a3b1-ef14b3a1d93b.png)和[矢量图标手册](https://getquicker.net/KC/Manual/Doc/svg-icon)，接入图标卡片、文件与图标库、滴管、外观色和清除，保留程序图标和路径编辑入口。见 `reference/vector-icons.md`。批量拖放、云图标和原版逐像素对照待补。

v1.191.0 对照[插入图标名](https://files.getquicker.net/_sitefiles/kc/yuque/0/2020/png/272392/1591801726638-e609fc8d-a6d2-4dd7-8418-1943770442a7.png)、[内置图标选择器](https://files.getquicker.net/_sitefiles/kc/yuque/0/2020/png/272392/1587007600742-3fbe7d41-adc7-41ba-8aaa-e407e7fbd59f.png)和[矢量图标手册](https://getquicker.net/KC/Manual/Doc/svg-icon)，接入菜单行的右键插入、名称筛选、悬停提示、颜色、预览与撤销。使用 Lucide 和 Font Awesome Free。动作外观、批量拖放与同屏像素对照待补。

v1.190.0 对照[悬浮动作按钮](https://getquicker.net/KC/Manual/Doc/floating-button)、[右键菜单示例](https://files.getquicker.net/_sitefiles/kc/yuque/0/2020/png/272392/1585788240586-1256ac0b-3f2d-4023-9f4a-f26df160f363.png)和[悬浮动作页](https://getquicker.net/KC/Manual/Doc/floating-page)，接入关闭、关联进程、编辑、复制、调试运行、动作页、信息、自定义菜单及徽标刷新。旧配置的页面选择规则见 `reference/run-action.md`。保留窗口置顶，更新分享、动作网页、原版同屏与真实多屏鼠标行为待补。

v1.189.0 对照[状态存取手册](https://getquicker.net/KC/Help/Doc/statestorage)和[附加菜单示例](https://files.getquicker.net/_sitefiles/kc/yuque/0/2020/png/272392/1595828340532-0bb78753-2f7d-4297-95fe-2dc762528057.png)，新增运行时设置和清除附加菜单。固定项优先显示。参数、输出、注释和停用选项分组排列。存储方式和旧菜单失效规则见 `reference/state-storage.md`。原版同 DPI 外观和悬浮按钮菜单待核对。

v1.188.0 对照[动作右键菜单](https://files.getquicker.net/_sitefiles/kc/yuque/0/2020/png/272392/1591792990896-03ce30ff-7be1-4a24-b913-9a69989eee14.png)与[步骤示例](https://files.getquicker.net/_sitefiles/kc/yuque/0/2025/png/272392/1737340869842-ed06d83d-24b4-450c-8d32-f6c825ea79da.png)，接入选项页、菜单编辑和预览、带参数运行、右 Shift 调试与仅显示自定义项。详见 `reference/run-action.md`。原版图标全集、动态菜单与悬浮按钮菜单仍待补。

v1.187.0 对照[运行当前动作示例](https://files.getquicker.net/_sitefiles/kc/yuque/0/2025/png/272392/1737340964778-b6939cc1-17b1-43a7-879f-ca52dd2cba01.png)补齐“运行当前动作”和“停止当前动作的其它实例”。两种操作均隐藏目标动作。实例、等待关系、相同参数重复调用的本地规则和限制见 `reference/run-action.md`。动作菜单、原版动作库 ID 与跨配置控制待补。

v1.186.0 新增“运行或停止动作”的运行、停止、实例计数和调试。本地动作按 ID 或完整唯一名称查找，支持后台运行和独立日志，见 `reference/run-action.md`。原版动作库 ID、菜单、重新运行当前动作与停止其它实例待补。

v1.185.0 调试日志按照[手册文件头](https://files.getquicker.net/_sitefiles/kc/yuque/0/2021/png/272392/1631449989529-8df225ed-7ac4-4fd4-aec0-2c25f0d4554f.png)在路径旁显示查看与复制文件。处理见 `src/debuglocation.cpp` 和 `src/controller.cpp`。用例 `workflowDebugFileToolsCopyAndRevealOnlyOriginalLog` 覆盖隔离剪贴板和启动器。原版动作库来源 ID、版本和前台资源管理器交互仍待核实。

v1.184.0 调试日志中的序号可定位编辑器，覆盖分支、重复步骤、选中执行和本地公共子程序。实现见 `src/debuglocation.cpp` 和 `src/controller.cpp`，用例见 `workflowDebugLinksNavigateMainLocalAndPublicWithoutRunning`。链接需匹配正在运行的配置。原版序号格式、文件管理及跨实例行为待核实。

v1.183.0 调试日志补充输入来源、原文提示、列表序号和实际写入的输出变量。实现见 `src/debuglog.cpp` 和 `src/actionrunner.cpp`，测试见 `debugLogInputSourcesAndCommittedDataModuleOutputs`、`debugLogOnlyReportsPublishedBindingsOnFailure`、`debugLogLoopBindingsPrecedeBodyAndCallScopeConversion`。各模块的运行时转换、并行子步骤、步骤定位和文件管理仍待核对。

v1.182.0 HTML 调试页按执行栈分组，补充启动后毫秒数、步骤序号、摘要、折叠灰底、黄线和循环轮次。筛选保留上级路径，变量快照可独立查看。实现见 `src/debuglog.cpp`、`src/stepdescription.cpp` 和 `assets/debuglog.*`，测试见 `debugLogGroupsIterationsBranchesAndNestedCalls`、`debugLogEscapesSummaryScopeAndFileHeader`。本地执行路径采用 1 起始编号。序号定位编辑器、参数来源、输出映射和文件管理仍待补齐。

v1.181.0 按[调试手册](https://getquicker.net/KC/Help/Doc/debug)和[子程序调用截图](https://files.getquicker.net/_sitefiles/kc/yuque/0/2023/png/272392/1684986232862-14216b9a-6413-44ea-bc75-5db327733bc6.png)增加“高级 → 跳过调试输出”。调用窗口改用可折叠分区，底部并列显示停用、运行后延迟、保存和取消。沿用本地目标下拉框，提供是、否两项固定值。原版动态输入、子程序网页入口和日志记录边界尚未实测。

v1.180.0 对照[动作内子程序列表](https://files.getquicker.net/_sitefiles/kc/yuque/0/2020/png/272392/1601947093629-4e715cd7-3991-45b0-8a22-eb8fc02eee2f.png)和[右键菜单](https://files.getquicker.net/_sitefiles/kc/yuque/0/2022/png/272392/1647846289416-bb1354e8-6e57-4fce-9601-9e6756df9e0c.png)补齐标题、帮助、底部图标和“查找使用情况”。查找窗口的筛选、状态和跨范围定位采用本地设计，尚未比对原版结果窗口。云按钮仅辅助查询，尚未接入官网定义导入与分享。

v1.179.0 按[网络共享子程序截图](https://files.getquicker.net/_sitefiles/kc/yuque/0/2020/png/272392/1601955587686-a87dde0f-dde6-4c6f-b99c-5fd28688f8d0.png)增加橙色页签、查询栏、列表和行尾打开按钮。实站检查关键词查询、下一页与公开参数。右键提供参数预览，原版[查看定义和导入](https://files.getquicker.net/_sitefiles/kc/yuque/0/2020/png/272392/1601956274369-e2baffe1-d9a7-48e0-b4c5-731e28687d78.png)、拖入执行、上传与同步仍待实现。

v1.178.0 对照[子程序手册](https://getquicker.net/KC/Help/Doc/subprogram)和编辑器截图。左栏增加公共子程序列表，支持筛选、打开、拖放、查找调用方与高亮已展开步骤。运行、实时搜索、参数改名和历史版本处理跨动作引用。转换与副本规则见 `reference/subprogram-management.md`。网络共享、上传和云同步待实现，前台同屏比对未执行。

v1.177.0 对照 [子程序](https://getquicker.net/KC/Help/Doc/subprogram)和[赋值](https://getquicker.net/KC/Help/Doc/assign)，直接传入列表或词典时共享内容修改，普通赋值创建副本。覆盖嵌套调用、多个参数指向同一集合、并行“每个”、调试、状态保存和取消。集合输入新增悬停和无障碍说明。表达式、失败与并行的处理边界见 `reference/call-failure.md`，未实机核对原版。

v1.176.0 对照[动作内子程序](https://getquicker.net/KC/Help/Doc/subprogram)及其参数截图，补齐“运行子程序”的三段布局、变量与多行输入、展开编辑、插入变量、参数说明、是否成功、输出、注释和停用。保留原有的目标切换、延迟和旧名称搜索。失败时的状态回写、结果提交及失效映射提示见 `reference/call-failure.md`，原版失败输出细节和窗口像素未实机核对。

v1.175.0 对照[步骤组](https://getquicker.net/KC/Help/Doc/group)公开手册和参数截图，增加折叠分区、四个常规选项、是否成功与错误消息输出。并行调度只拆分直接子步骤，子组、条件、循环及子程序保留自身控制流。WaitAny 由首个完成的分支决定状态，普通后台分支可以在前台正常结束后继续。等待全部时按文档顺序合并变量。跨分支跳转、冲突写入和网络任务的结束边界属于本地实现选择，窗口像素和原版运行细节尚未实机核对。

v1.174.0 对照[每个](https://getquicker.net/KC/Help/Doc/each)的多线程说明。按约 50 毫秒间隔启动，支持共享与独立上下文。原列表、词典的内容修改可跨线程生效，重新赋值和投影结果保留在独立上下文。普通赋值、文本、文件和非流式 HTTP 等步骤可以在线程池执行，界面、剪贴板和共享集合修改由所属线程处理。调试仅保留循环外层记录。跳出会取消同一循环的剩余任务，跳过只结束当前项，停止按调用范围处理。原版多线程跳转、嵌套对象别名及窗口像素未实机比对。

v1.173.0 对照[赋值](https://getquicker.net/KC/Help/Doc/assign)的公开示例和截图。常规、输出到变量、其它支持折叠，提供多行输入、变量、表达式、插值、失败后停止以及三个输出。支持文本转列表、逐行键值转词典、集合副本和并行组内赋值。沿用本地步骤的失败约定，允许继续时保留目标原值，状态输出转换失败时回滚本步。原版异常细节、类型转换范围和窗口像素尚未实机对照。

v1.172.0 对照[跳出循环](https://getquicker.net/KC/Help/Doc/break)、[跳过后续步骤](https://getquicker.net/KC/Help/Doc/continue)、[停止](https://getquicker.net/KC/Help/Doc/stop)的公开截图。新增独立图标，紧凑参数窗提供帮助、注释、停用和保存。停止窗口可选操作类型、错误状态和返回值来源。保留本地延迟控件及旧名搜索。混合文本插入时自动加插值前缀，子程序仅显示局部变量。嵌套循环、子程序返回与停止整条调用链已离屏验证，像素和外部调用方的错误处理尚未与原版实测比对。

v1.171.0 对照[每个](https://getquicker.net/KC/Help/Doc/each)的列表变量选择、项和计数输出、注释与停用。支持原有列表表达式与 JSON 数组，保留此前直接绑定的变量名。计数从 0 开始，两个输出均可选。默认按序执行，多线程和线程独立上下文见 v1.174.0。窗口布局、变量图标和输入错误提示与官方截图仍有差异。

v1.170.0 对照[重复](https://getquicker.net/KC/Help/Doc/repeat)的参数截图和说明。窗口按参数、输出和其他分组，保留输入变量选择、展开编辑、插入菜单、计数输出、注释和停用，增加中止条件铅笔与运行延迟。次数、开始值和中止条件使用原有字段，保留循环子步骤。输入固定值时在窗口校验，动态值在执行时校验。原版变量过滤、错误提示和像素尺寸待实测。

v1.169.0 对照[如果与如果/否则](https://getquicker.net/KC/Help/Doc/if)及公开演示，加入铅笔入口、分步展开的判断类型与比较内容、生成和插入按钮、逻辑运算符页。支持本地八种变量类型，主程序可选动作参数，子程序限当前作用域。文本判断前十项和示例公式按演示核对。日期、范围、对象判断、逻辑按钮和窄屏布局采用本地规则，未逐项核实原版。公式使用内置解析器支持的语法子集。

v1.168.0 对照[变量列表](https://getquicker.net/KC/Help/Doc/variables)与[子程序输入和输出](https://getquicker.net/KC/Help/Doc/subprogram)。增加变量行内铅笔、删除图标及输入、输出、状态标记。保留类型、当前值或默认值列和上方操作按钮。行尾和上方按钮使用相同的编辑、删除与撤销逻辑。箭头颜色、状态图形和列宽为本地设计。尚未核实原版的混合标记和删除确认规则。

v1.167.0 对照[子程序](https://getquicker.net/KC/Help/Doc/subprogram)中的动作内子程序章节。列表和调用步骤都提供打开入口，列表增加选中删除和 Delete 快捷键。右键删除和列表按钮共用引用检查和确认，取消删除不会切换当前编辑范围。步骤行也能打开本项目 HTTP 流式响应和 WebSocket 消息处理子程序。公共子程序、在线搜索和共享库尚未接入。

v1.166.0 对照[组合动作编辑器](https://getquicker.net/KC/Help/Doc/xaction-editor)和[公开截图](https://files.getquicker.net/_sitefiles/kc/yuque/0/2020/png/272392/1582003944030-3247b1f5-9b87-4813-a654-f48a80ed4104.png)，补齐 `_template_` 初始化、步骤行模块图标、注释底色、选中蓝线和行尾铅笔、删除入口。图标复用本项目工具箱绘制方式，保留启用复选框、分栏和底部操作按钮。模板只匹配已放到动作页的同名动作，多模板优先级和复制引用到的子程序为本地处理规则。未核实原版同名冲突、依赖复制与连点处理。

v1.165.0 对照[如果和如果/否则](https://getquicker.net/KC/Help/Doc/if)与[动作编辑器](https://getquicker.net/KC/Help/Doc/xaction-editor)。已接入单分支条件、右键互转、两组快捷键和条件参数窗口。原有 `if` 保留双分支，新增 `ifOnly`。表达式沿用现有解析器，布尔表达式助手在 v1.169.0 加入。步骤菜单、保存和按住 Ctrl 保存已接入。清空保留子程序、转单分支前检查非空“否则”、取消时恢复最近手动保存的动作均为本地处理规则。离屏检查了布局与交互，未对照真实桌面逐像素验证。

v1.164.0 对照[动作编辑器的使用](https://getquicker.net/KC/Help/Doc/xaction-editor)、[工具箱截图](https://files.getquicker.net/_sitefiles/kc/yuque/0/2020/png/272392/1582004746404-69600574-26d2-4a9d-bebb-76ca13ec34ee.png)及[帮助目录](reference/help-index.md)。左侧分类图标、右键收藏、左下角工具菜单、拼音搜索、模块提示、帮助入口、双击追加和默认分类已接入。沿用本项目的 8 组分类，部分常用模块也在原分类展示。排序按当前配置中的步骤出现次数或中文名称。自动收藏取前 20 种，保留已有收藏。原版具体数量、统计口径和跨分类分配尚未确认。模块帮助指向相关公开文档，多用途模块仅链接到其中一项。未进行真实 Windows 鼠标和浏览器前台测试。

v1.163.0 对照[动作历史版本](https://getquicker.net/KC/Manual/Doc/action-history)、[常规设置](https://getquicker.net/KC/Manual/Doc/settings-basicinfo)和[组合动作编辑器](reference/xaction-editor.md)。手动备份可填备注，自动历史保留 3 天，手动历史可选 30 天或永久。编辑窗口可从三列历史表加载旧定义、撤销还原、导入和导出。每分钟备份默认关闭，编辑结束会单独保存文件。ActionPanel 使用配置目录下的 `_actionBackups` 和独立格式，未实现账号退出清理、云端备份或原版文件互通。真实 Windows 文件对话框和原版窗口像素未核对。

v1.162.0 对照[悬浮按钮粘连演示](https://files.getquicker.net/_sitefiles/kc/yuque/0/2020/gif/272392/1585793971162-4160a2cb-2298-4ead-95e7-b61badfacc15.gif)、[悬浮动作页](https://getquicker.net/KC/Manual/Doc/floating-page)和 [快捷操作](reference/quick-operations.md)。按钮可吸附到已有按钮的右侧或下方，带动下游按钮一起移动。面板拖出显示预览，可用 Esc 取消，落下时采用最近的可见面板按钮尺寸。吸附范围按目标短边的三分之一取值，限制在 8 到 28 个逻辑像素，原版阈值未确认。左 Shift 编辑，右 Shift 调试。悬浮页共用面板背景和色层。尚未实测真实鼠标、多屏混合缩放和原版的吸附边界。

v1.161.0 对照[悬浮动作按钮](https://getquicker.net/KC/Manual/Doc/floating-button)、[悬浮动作页](https://getquicker.net/KC/Manual/Doc/floating-page)和[常规设置](https://getquicker.net/KC/Manual/Doc/settings-basicinfo)。面板右键、右键拖动、Alt 加左键拖动与 Ctrl 加右键支持创建悬浮项。悬浮页引用原页，沿用面板的图标、名称和空位，保留 4×3 和 4×4 布局。圆标移入展开，移出延迟收起，支持钉住、关联进程、移动和中键关闭。关闭启动恢复时保留配置，可手动重新加载。单个按钮的自动粘连、联动移动、右 Shift 调试和页面自定义背景尚未实现。真实 Windows 鼠标与混合缩放多屏下的焦点、显隐和边缘定位待核。

v1.160.0 对照[常规设置](https://getquicker.net/KC/Manual/Doc/settings-basicinfo)、[腰栏图标截图](https://files.getquicker.net/_sitefiles/kc/yuque/0/2021/png/272392/1616738027915-ab87bbba-df71-43f6-af79-18b14ae64491.png)和[托盘图标和菜单](https://getquicker.net/KC/Manual/Doc/tray-icon)。用前台应用可执行文件的图标显示当前目标，即使锁定场景仍随目标变化。文件不可读时省略图标。托盘图形按三种样式独立绘制。启动通知默认关闭，与手册示例截图的勾选状态有差异。未实测系统通知策略、真实托盘渲染、不同应用封装和多屏切换。

v1.159.0 对照[动作触发按键](https://getquicker.net/KC/Manual/Doc/settings-paneltriggerkeysettings)、[设置页截图](https://files.getquicker.net/_sitefiles/kc/yuque/0/2021/png/272392/1616770308417-823762b9-cb17-46ee-b1c1-7d1140bb2291.png)、[面板角标截图](https://files.getquicker.net/_sitefiles/kc/yuque/0/2021/png/272392/1616812708689-f58d5f9f-dbd4-474a-84b4-942b6a66214d.png)和[常规设置](https://getquicker.net/KC/Manual/Doc/settings-basicinfo)。键盘呼出时使用面板内的单键映射，鼠标呼出可选启用，搜索输入时暂停。截图显示首个上下文键为 V、末格空白，手册没有标明出厂键位，本项目默认 A 至 P。重复键提示原位置，需清除原绑定后再分配。页面记忆使用设置页标识，关闭时保存，可恢复到触发键子页。未验证物理键盘、不同输入法与原版逐像素差异。

v1.158.0 对照[常规设置](https://getquicker.net/KC/Manual/Doc/settings-basicinfo)和[截图](https://files.getquicker.net/_sitefiles/kc/yuque/0/2021/png/272392/1616720487095-07f287c8-b3cc-45d7-bba1-73e4d8a099c2.png)。新建配置的两个开关默认关闭，旧配置没有对应字段时保留原先的循环翻页和空位菜单。按本机可用动作页判断边界，临时页返回原场景、显式页选择和中键关闭面板沿用现有规则。真实触控板与多屏未实测。

v1.157.0 对照[弹出面板手册](https://getquicker.net/KC/Manual/Doc/settings-panelpopupsettings)中的不按键画圈，按轨迹外框、半径变化、绕向、累计转角和闭合程度过滤。50～400 像素参考手册，180 毫秒停顿及 1.8 秒最长轨迹为本项目取值。只在内存中使用有上限的采样点，不保存轨迹。未执行物理鼠标、触控板与混合 DPI 验证。

v1.156.0 对照[弹出面板](https://getquicker.net/KC/Manual/Doc/settings-panelpopupsettings)与[常规设置截图](https://files.getquicker.net/_sitefiles/kc/yuque/0/2021/png/272392/1616720487095-07f287c8-b3cc-45d7-bba1-73e4d8a099c2.png)。三个延迟触发选项初始关闭，阈值设为 7 像素与 400 毫秒，可调整为 1～100 像素与 100～5000 毫秒。普通轮盘和鼠标手势的起始滑动也使用上述阈值，高级手势的独立长按参数保留。移动和长按均未命中时，短按交回当前应用。暂停、禁用或切换窗口不向其他窗口补发点击。模拟测试替代系统鼠标输入，尚未实测硬件、跨进程拖放、管理员窗口与混合缩放。

v1.155.0 对照[黑名单](https://getquicker.net/KC/Manual/Doc/settings-blacklistsettings)、[面板提示图](https://files.getquicker.net/_sitefiles/kc/yuque/0/2021/png/272392/1616821484084-5a99d0c6-e65c-473c-9ed5-9a96a5baf3bb.png)和[常规设置](https://getquicker.net/KC/Manual/Doc/settings-basicinfo)。按本机可用场景判定，已匹配动作页、临时页、搜索、锁定场景、桌面和任务栏不提供快捷禁用。直接写入成功后才刷新运行状态和打开的设置页。开关默认开启，关闭时面板高度减去底部栏的 24 个逻辑像素。常规页先接启动、场景提示、文本悬浮窗和更新，网络和其他选项未齐。真实跨应用切换与不同 DPI 仍待实测。

v1.154.0 对照[黑名单](https://getquicker.net/KC/Manual/Doc/settings-blacklistsettings)、[截图](https://files.getquicker.net/_sitefiles/kc/yuque/0/2021/png/272392/1616819163264-3c84d315-db01-43ed-9bee-723eceecb782.png)、轮盘和扩展热键手册。按前台应用客户端区域是否覆盖所在屏幕判定全屏，直接禁用优先于全屏例外。默认关闭全屏与扩展热键联动。沿用 50 毫秒前台轮询，切换时可能有短暂延迟。独立动作快捷键、快速截图、划词和文本指令等沿用各自规则，未接面板底部快捷添加。拖动取窗、真实全屏与多屏仍待实测。

v1.153.0 按[弹出面板](https://getquicker.net/KC/Manual/Doc/settings-panelpopupsettings)增加松开执行。通过按下与松开的按键、序号和面板命中位置匹配，沿用按钮点击的动作路由。默认关闭，移动至少 4 个物理像素为本项目防误触规则。滚轮左击和热角没有对应的按键释放。真实硬件、混合缩放和长按仍待核。

v1.152.0 对照[弹出面板](https://getquicker.net/KC/Manual/Doc/settings-panelpopupsettings)，加入独立的自动激活鼠标位置窗口选项，键盘触发采用 Windows 屏幕坐标，鼠标触发保留原目标。全局快捷键沿用必填规则。离屏只验证目标选择、回退和选项读写，实际焦点切换与混合缩放多屏仍待核验。

v1.151.0 对照[弹出面板](https://getquicker.net/KC/Manual/Doc/settings-panelpopupsettings)与[参考界面](https://files.getquicker.net/_sitefiles/kc/yuque/0/2021/png/272392/1616739786883-7261c500-fd4c-466a-8f67-5033606a727c.png)，按鼠标、键盘分组，增加按键测试区、独立侧键、Ctrl 组合键和滚轮左击。快速截图和正在运行的手势保留优先处理，侧键仍让位于相同按键的轮盘和手势。长按、右键移动、画圈、松开执行和自动激活指针窗口等仍待补齐。

v1.150.0 对照[软件设置窗口](https://getquicker.net/KC/Manual/Doc/settings-window)和[公开示例](https://files.getquicker.net/_sitefiles/kc/yuque/0/2021/png/272392/1617588426891-d80ac957-0a06-4ea7-8c28-7191fb9c88b9.png)，采用窄图标栏、灰色页面列表、蓝色标题下划线和右下角应用按钮。保留 ActionPanel 的四分类和原有页面标识。右上角问号展开本地说明，未跳转外部网页。分类内容、部分二级页签、字体和像素细节仍有差异。

v1.149.0 对照[功能快捷键](https://getquicker.net/KC/Manual/Doc/settings-functionhotkeys)和[设置截图](https://files.getquicker.net/_sitefiles/kc/yuque/0/2021/png/272392/1616814786792-0e4ecb9e-52b7-4c2b-a1e2-e50fec7a53f2.png)分组，支持八项功能，未添加已过时的手机语音输入和未接入的重新加载挂钩。保留现有设置导航和搜索页绑定。组合键不预设，Ctrl+Break、Ctrl+/ 已支持解析，真实键盘布局及全局触发待核。

v1.148.0 参考[变量手册](https://getquicker.net/KC/Help/Doc/variables)的输入与就地创建行为。五个文本输入框复用变量筛选、类型显示、键盘导航和帮助。主程序列出 quicker_in_param，子程序使用自己的变量。表达式中的光标插入和按说明筛选为本项目交互。

v1.147.0 依据[应用操作](https://getquicker.net/KC/Help/Doc/quickeroperations)及 reference/settings-functionhotkeys.md 接入 runLastAction。按本项目约定，只记本次启动后成功运行的普通动作，在工作流内部同步等待，拦截自身及嵌套重放。快捷键共用修饰键释放等待。原版历史更新时机和物理键盘待核。

v1.146.0 根据[文本悬浮窗](https://getquicker.net/KC/Manual/Doc/text-select-float-panel)与[应用操作](https://getquicker.net/KC/Help/Doc/quickeroperations)接入 toggleTextFloatWindow、托盘、快捷键、拖动和动作页。触发依赖文本光标与鼠标事件，不提取选区。命中时浮标优先于划词菜单。默认页、停留时间和失焦处理采用本项目实现。实际外部应用光标识别和混合缩放多屏待实测。

v1.145.0 参考[仪表盘视图](https://getquicker.net/KC/Manual/Doc/dashboard-view)和[操作参数](https://files.getquicker.net/_sitefiles/kc/yuque/0/2024/png/272392/1724114459359-eb8d042b-a629-43b2-bb51-9f930595e8ae.png)，接入 showDashboardWindow、可选场景标识和快捷键。桌面仪表盘按页展示全局 4×3 与上下文 4×4 槽位，窄屏换行和滚动为本项目适配。真实触屏和多屏待核。

v1.144.0 依据[变量手册](https://getquicker.net/KC/Help/Doc/variables)的步骤内创建与输出绑定说明，应用操作的四个输出框增加创建入口、类型说明和筛选。按变量类型、说明匹配是本项目交互。保留已有变量类型转换规则。

v1.143.0 对照[应用操作参数截图](https://files.getquicker.net/_sitefiles/kc/yuque/0/2024/png/272392/1724116307958-e4908a15-226e-4a27-834f-f2ade34697a5.png)补文本参数旁的展开按钮、目标列表和单个下拉箭头。筛选与写入 ID 使用当前文档，场景和动作页按本机适用范围列出。动态类型沿用完整场景列表，运行时校验具体操作的适用范围。

v1.142.0 对照[悬浮动作的坐标栏](https://files.getquicker.net/_sitefiles/kc/yuque/0/2024/png/272392/1724116307958-e4908a15-226e-4a27-834f-f2ade34697a5.png)补准星按钮。沿用 Qt 全局逻辑坐标，拖放与键盘微调为本项目实现，不抓取屏幕内容。实际多屏混合缩放待核。

v1.141.0 对照[操作类型下拉框](https://getquicker.net/KC/Help/Doc/quickeroperations)和本地 reference/variables.md，接入左侧输入、右侧创建变量和当前范围变量、底部筛选。动态类型显示可选参数，在运行时按实际操作解析。采用现有表达式语法，只接受已实现操作的代码和已登记别名。

v1.140.0 对照[操作列表截图](https://files.getquicker.net/_sitefiles/kc/yuque/0/2024/png/272392/1724116555935-64d78e17-27f3-4e2c-b81f-be266df5b92e.png)与[说明顺序](https://getquicker.net/KC/Help/Doc/quickeroperations)调整已接入选项的排列，补底部放大镜和帮助标识。翻页与首尾快捷键为本项目交互。未接入的操作、变量和创建入口不放置占位按钮。

v1.139.0 按[重置键盘状态](https://getquicker.net/KC/Help/Doc/quickeroperations)增加 ResetKeyboard，并与面板检测窗口共用等待状态复位。Qt 离屏模式不读取或发送系统复位按键，按键释放逻辑由原检测窗口的模拟测试覆盖。物理按键与引导键自动复位待核。

v1.138.0 参考[显示剪贴板上下文菜单](https://getquicker.net/KC/Help/Doc/quickeroperations)增加工作流入口，复用轮盘菜单的内容识别和操作列表。空内容按失败处理为项目约定。只在 Qt 离屏环境中使用隔离剪贴板测试。

v1.137.0 按[操作手册](https://getquicker.net/KC/Help/Doc/quickeroperations)接入 togglePause 和 stopAllActions。暂停沿用 PanelTrigger 范围，不阻止外部调用。中止复用托盘命令，主动中止当前动作时不弹失败提示。后台动作的忽略选项及完整功能快捷键待核。

v1.136.0 按[托盘菜单](https://getquicker.net/KC/Manual/Doc/tray-icon)和[动作操作](https://getquicker.net/KC/Help/Doc/quickeroperations)接入“关闭所有悬浮按钮”。沿用单个悬浮窗的关闭语义，批量只移除动作和网格，先保存再更新窗口及设置。closeFloatButtons 为本项目配置键。

v1.135.0 参考[悬浮动作截图](https://files.getquicker.net/_sitefiles/kc/yuque/0/2024/png/272392/1724116307958-e4908a15-226e-4a27-834f-f2ade34697a5.png)支持 FloatAction、动作标识和 left,top。复用搜索拖出按钮的保存路径，搜索拖出仍按中心定位。重复运行创建独立按钮、越界报错和边缘约束为项目约定，取点工具及真实多屏待核。

v1.134.0 依据[显示状态截图](https://files.getquicker.net/_sitefiles/kc/yuque/0/2024/png/272392/1724116334622-b4eb4b65-8b7f-4484-b44c-a71291f949fd.png)增加 ToggleFloatButtons 四个选项，默认自动。状态在进程切换和重建窗口时保留，不写入悬浮配置。显示全部后首次切换为隐藏、仅处理动作按钮和网格是本项目约定。

v1.133.0 参考[操作类型下拉列表](https://files.getquicker.net/_sitefiles/kc/yuque/0/2024/png/272392/1724116555935-64d78e17-27f3-4e2c-b81f-be266df5b92e.png)对齐名称和浅灰代码、底部筛选框、帮助入口。支持鼠标、键盘和窄屏定位。保留既有配置键和默认类型。操作类型使用固定选项，变量或表达式与创建变量留待后续。

v1.132.0 按[编辑动作](https://files.getquicker.net/_sitefiles/kc/yuque/0/2024/png/272392/1724115260180-9417cb9a-1dfb-421e-974b-4cd4bc5a12ca.png)和[获取动作信息](https://files.getquicker.net/_sitefiles/kc/yuque/0/2024/png/272392/1724116555935-64d78e17-27f3-4e2c-b81f-be266df5b92e.png)补充 editAction、GetActionInfo。复用现有编辑路由，查询只认 ID。图标返回路径或文本是本项目约定。公共子程序 %% 选择器与操作类型检索尚未实现。

v1.131.0 按[操作编辑器示例](https://files.getquicker.net/_sitefiles/kc/yuque/0/2024/png/272392/1724113303819-88882988-633f-43c8-8c1e-1e799bb63ac5.png)补齐三个折叠区、默认勾选、变量选择、注释、停用和延迟。失败默认中止，允许继续时写入状态和错误说明。两个输出一并提交。保留项目原有操作名与配置键，搜索式下拉列表和编辑指定动作待核。

v1.130.0 按[操作模块](https://getquicker.net/KC/Help/Doc/quickeroperations)补齐八种面板、轮盘、设置和动作页操作。轮盘使用点击模式，动作页沿用本机绑定校验。保留原有 searchControl 类型键。物理鼠标与窗口激活、扩展圈、其余应用操作待核。

v1.129.0 按[搜索手册的右键菜单示例](https://files.getquicker.net/_sitefiles/kc/yuque/0/2022/png/272392/1647588213741-9c6e5dc2-bbaf-41c9-bb6e-1718625d0394.png)对齐三组共 12 个命令，普通菜单移除范围子菜单。Shift 加右键与 Ctrl + Shift + F10 打开的独立范围列表为 ActionPanel 本地扩展。使用系统字体目录在 150% 离屏缩放下测得菜单为 377 × 486 像素，真实桌面菜单阴影、文字渲染和焦点仍待核。

v1.128.0 对照[搜索手册](https://getquicker.net/KC/Manual/Doc/searching)的按住提示键示例，使用搜索窗口内的半透明三栏浮层。显示已启用的全局来源、非默认权重、触发词和条件。窄窗口纵向排列，长条件换行。离屏核验布局与按键交互，真实多屏和像素级对照待测。

v1.127.0 对照[动作图标文档](https://getquicker.net/KC/Help/Doc/use-icon-in-actions)，加入文件类型图标、带索引的本机图标、环境变量路径、本地图片和缩略预览。大图预览限制为 6400 万像素和单边 16384 像素。网络图片与远程共享路径未接入。

v1.126.0 按[操作模块](https://getquicker.net/KC/Help/Doc/quickeroperations)与[动作实时搜索](https://getquicker.net/KC/Help/Doc/search-adv)接入显示、关闭、当前动作和指定动作搜索。覆盖动作 ID、唯一名称、搜索词、固定窗口更新与旧查询取消。查询执行器不允许递归打开搜索。其余应用操作及物理热键尚待核对。

v1.125.0 依据[图标格式](https://getquicker.net/KC/Help/Doc/use-icon-in-actions)和[自定义菜单](https://getquicker.net/KC/Help/Doc/action-custom-context-menu)，支持 fa、text、action，含数字字符引用、多级菜单、说明和键盘回调。复用内置 Font Awesome 4.7 字形，部分新版图标及字重使用近似映射。文件预览、网络图标及物理屏幕像素仍待核对。

v1.124.0 按[动作实时搜索示例](https://getquicker.net/KC/Help/Doc/search-adv)调整结果列表。标题、说明、默认放大镜、角标与前九项快捷键均在离屏模式验证。自定义图标沿用本地符号映射，字体、颜色和物理屏幕下的像素差异仍待验证。

v1.123.0 保留用户主动调用的“在资源管理器中定位文件”模块。测试通过模拟启动核对选中文件、打开目录、未找到文件及启动失败，无需操作用户桌面。

v1.122.0 对照[动作搜索开发说明](https://getquicker.net/KC/Help/Doc/search-adv)与[路径菜单截图](https://files.getquicker.net/_sitefiles/kc/yuque/0/2021/png/272392/1624974328289-203e7dfb-065d-46a6-b29a-7f1eb3d31e69.png)，复用文件结果的六个入口。原版第三方资源管理器扩展及云端动作未覆盖，自动菜单仅对现有本机绝对路径扩展。

v1.121.0 对照[Quicker 1.41.5 更新记录](https://getquicker.net/Help/Versions/Version?version=1.41.5.0)核查钉住时实时搜索词和结果保留。本地在动作 ID、执行步骤、变量、子程序和实时搜索开关不变时保留钉住的查询，更新动作标签。原版编辑时的精确刷新条件待实测。

v1.120.0 依据[Quicker 1.45.5 更新记录](https://getquicker.net/Help/Versions/Version?version=1.45.5.0)降低文本指令正则匹配优先级。本地按同一次按键的有效候选处理，同类规则保持原顺序。搜索框对完整普通缩写优先排序，手动选择仍按原规则索引解析。原版搜索评分和同类规则次序待实测。

v1.119.0 依据[Quicker 1.43.51 更新记录](https://getquicker.net/Help/Versions/Version?version=1.43.51.0)在使用动作时收起常规搜索入口。保留文字编辑和窗口操作，退出动作后恢复。公开说明没有列出具体菜单项，保留项目和尺寸待原版实测。

v1.118.0 依据[Quicker 1.45.5 更新记录](https://getquicker.net/Help/Versions/Version?version=1.45.5.0)实现搜索框粘贴多行自动合并。连续换行用一个空格连接，保留行内空白。原版对空行、首尾换行和 Unicode 分隔符的具体处理待实测。

v1.117.0 延续[搜索文件结果菜单](https://files.getquicker.net/_sitefiles/kc/yuque/0/2022/png/272392/1655789152160-f1c8561c-d4a2-47d5-82fd-e171819409d5.png)的“移动到...”入口。普通文件跨卷时使用 Windows 进度回调，支持取消及同名保护。跨卷文件夹、重解析点、最近目录及原版进度窗样式待核。

v1.116.0 对照[搜索手册](https://getquicker.net/KC/Manual/Doc/searching)的结果组切换。筛选当前分组和返回混合列表时按组内顺序定位，避免相同正文的条目被混淆。筛选时显示返回提示。Ctrl+0 是本项目已有快捷键，原版的返回行为和提示位置待实测。

v1.115.0 对照[搜索手册](https://getquicker.net/KC/Manual/Doc/searching)的菜单、保留搜索框与 Ctrl+Tab 切换分组。网络联想词等待当前鼠标或菜单操作结束后再显示，原选中项和当前组保持。联想词取自配置的接口，原版的回包时序未实测。

v1.114.0 对照[搜索手册](https://getquicker.net/KC/Manual/Doc/searching)的左键执行、中键保留和右键菜单。按住结果时暂缓合并浏览器新增结果，右键松开后继续保留到菜单关闭。失去鼠标捕获、窗口停用、按 Esc、换词或结果被撤销时取消点击。原版的异步回包和实体鼠标拖放时序待核。

v1.113.0 对照[搜索手册](https://getquicker.net/KC/Manual/Doc/searching)的右方向键、右键菜单与 Esc 操作。浏览器回包在菜单关闭后合并刷新，保留可用目标及菜单选项。列表中任一标签关闭、查询切换和搜索窗隐藏时撤销菜单。原版多浏览器异步回包时序未实测。

v1.112.0 对照[搜索手册](https://getquicker.net/KC/Manual/Doc/searching)“全局搜索”的汉字、拼音与首字母组合及空格通配。匹配位置按原文汉字计算，动作标题和说明中的多个词按顺序匹配。浏览器仍支持跨字段组合。原版的精确评分与生僻字读音未核实。

v1.111.0 对照[搜索手册](https://getquicker.net/KC/Manual/Doc/searching)，延伸全拼和首字母组合检索。用上一版本地样例验证音乐、银行、重庆、重新加载、长按五项全拼未命中后，在桌面和扩展中增加相邻汉字读音表。保留原有字音匹配，这是一组项目自选的常用词，原版的多音字词库和排序没有公开依据。

v1.110.0 对照[搜索手册](https://getquicker.net/KC/Manual/Doc/searching)，把全拼和首字母的逐字组合接到已有拼音入口。文件依照 pinyin 条件和扩展名过滤，程序与 Windows 设置仍共用 #，手册仍可按页标识检索。词间顺序、原文模式和来源优先级沿用本项目规则。多音字仍用首选读音。

v1.109.0 对照[搜索手册](https://getquicker.net/KC/Manual/Doc/searching)，按“拼音匹配（首字母或完整拼音任意组合）”补齐动作和浏览器搜索。先筛选再截取，回传后按标题、网址和目录排序并标出对应原字。切换分组仍沿用首项选中。Unicode 17.0 字表取 26,710 字首选读音，未按词消歧。其他搜索范围待继续对照。

v1.108.0 对照[搜索手册](https://getquicker.net/KC/Manual/Doc/searching)，按[拖动网址演示](https://files.getquicker.net/_sitefiles/kc/yuque/0/2022/gif/272392/1656466961896-14e4b564-b8e2-4126-8368-dcb378636bae.gif)中的蓝色地球、历史标记、灰色来源名称调整自绘角标与行内间距。长书签目录优先缩短，正文保持网址开头可见。目录宽度和颜色为项目近似值，未实测原版的全部缩放比例。

v1.107.0 对照[搜索手册](https://getquicker.net/KC/Manual/Doc/searching)，对照[拖动网址演示](https://files.getquicker.net/_sitefiles/kc/yuque/0/2022/gif/272392/1656466961896-14e4b564-b8e2-4126-8368-dcb378636bae.gif)的网站图标及右下角类型标记。扩展只对已命中且通过过滤的前 24 个不同网址使用浏览器内置接口，按网址复用，只回传固定尺寸像素，桌面端无网络请求。无图时沿用原有本地图标。本地索引和旧扩展沿用回退，原版缓存和图标间距待核。

v1.106.0 对照[搜索手册](https://getquicker.net/KC/Manual/Doc/searching)，按搜索结果的回车操作和分组切换核对跨浏览器混合搜索。首项跟随最新排序，手动选行按连接和标签编号保留，查询中的失效标签由扩展在发回前排除。此策略依据项目联测确定，原版并发顺序待实测。

v1.105.0 对照[搜索手册](https://getquicker.net/KC/Manual/Doc/searching)，在[拖动示例](https://files.getquicker.net/_sitefiles/kc/yuque/0/2022/gif/272392/1656466961896-14e4b564-b8e2-4126-8368-dcb378636bae.gif)中输入 @ssgn 可见“搜索功能”四字加粗。扩展在条数截断前筛选标题和书签文件夹，桌面端按来源权重合并，区分标题原文、首字母和网址，按词加粗。使用与本地动作一致的常用简体字表，未处理多音字消歧，原版排序权重和网站图标待核。

v1.104.0 对照[搜索手册](https://getquicker.net/KC/Manual/Doc/searching)，按[网址拖动演示](https://files.getquicker.net/_sitefiles/kc/yuque/0/2022/gif/272392/1656466961896-14e4b564-b8e2-4126-8368-dcb378636bae.gif)中的分组名称与顺序、浏览器名称标记和本地访问时间调整。演示可见 100 条历史，项目据此设置单浏览器历史返回上限，原版固定上限未确认。标签、书签各保留 24 条。为兼容旧版，扩展仅对声明支持的桌面端增加容量。网站图标与拼音查询尚待对照。

v1.103.0 对照[搜索手册](https://getquicker.net/KC/Manual/Doc/searching)，依据[拖动文字、网址示例](https://files.getquicker.net/_sitefiles/kc/yuque/0/2022/gif/272392/1656466961896-14e4b564-b8e2-4126-8368-dcb378636bae.gif)保留完整网址和拖动期间的搜索窗口。扩展只通知当前结果中变动的标签编号和对应请求号。桌面端核对连接、查询与编号，移除失效行。旧扩展仍可在切换时核对网址。第三方应用拖放及原版失效提示待核。

v1.102.0 对照[搜索手册](https://getquicker.net/KC/Manual/Doc/searching)，根据[浏览器书签设置](https://getquicker.net/KC/Manual/Doc/settings-searchsettings)区分已授权的实时查询和未连接时的本地书签。按 Chrome 和 Edge 分别控制等待时的显示，其他来源互不影响。本机索引仍可预先加载，查询失败、断开或权限不足时按设置回退。未核实原版的超时策略和右键菜单像素。

v1.101.0 对照[搜索手册](https://getquicker.net/KC/Manual/Doc/searching)，按窗口和浏览器组合触发词增加分类标记、网址与目录命中加粗、完整悬停说明、快捷键读屏信息和逐行操作提示。图标只取自本机常用安装目录或内置绘图，不访问网页。核对在浏览器异步补充结果、切组和恢复全部结果时的同名目标。应用图标和角标为独立实现，原版网站图标和精确间距仍待对照。

v1.100.0 对照[搜索手册](https://getquicker.net/KC/Manual/Doc/searching)，根据[搜索框设置手册](https://getquicker.net/KC/Manual/Doc/settings-searchsettings)的浏览器历史部分，增加逐行域名片段排除、最近 4 天最多 1000 条候选、触发词条件和全局条件。默认按标题与网址分词匹配并支持按序字符，full maxdays:N 使用浏览器的文本查询。保留现有每来源每浏览器 24 条返回上限。原版模糊排序和特殊域名规则仍待核。

v1.99.0 对照[搜索手册](https://getquicker.net/KC/Manual/Doc/searching)，按[窗口搜索示例](https://files.getquicker.net/_sitefiles/kc/yuque/0/2022/png/272392/1655781581777-0e0f6143-24fd-4acc-9547-86363b9f94e3.png)增加应用图标、蓝色窗口徽标、进程文件名、双行信息和命中加粗。最小化状态移到悬停说明，窗口组名称不再随首行状态变化。使用独立测试窗口核对最小化恢复和前台句柄，受系统权限限制的窗口和多桌面仍待验证。

v1.98.0 对照[搜索手册](https://getquicker.net/KC/Manual/Doc/searching)，对照[默认操作示例](https://files.getquicker.net/_sitefiles/kc/yuque/0/2022/png/272392/1656914660475-aff9dbd3-66c0-4dee-b077-660090bffae7.png)和[窗口示例](https://files.getquicker.net/_sitefiles/kc/yuque/0/2022/png/272392/1655781581777-0e0f6143-24fd-4acc-9547-86363b9f94e3.png)，独立绘制分组标签和白色浮窗，混合结果按行收起。保留图钉、错误和模式状态、提示键。使用当前屏幕工作区限制展开位置。阴影、默认宽度与物理多屏仍需对照。

v1.97.0 对照[搜索手册](https://getquicker.net/KC/Manual/Doc/searching)，[分组演示](https://files.getquicker.net/_sitefiles/kc/yuque/0/2022/webp/272392/1655734490669-54626a00-77d9-4b44-b4e1-c5f4dfe382e6.webp)显示 63 个动作、1 个设置和 4 个默认操作。[显示行数说明](https://getquicker.net/KC/Manual/Doc/settings-searchsettings)明确可滚动查看后续条目。移除全局 16 条截断和网络补全的二次截断，保留来源本身的返回范围和显式请求上限。按照演示，在动作命中时保留默认操作组，其他来源独立命中时的精确触发阈值仍待实测。

v1.96.0 对照[搜索手册](https://getquicker.net/KC/Manual/Doc/searching)，参照[搜索结果截图](https://files.getquicker.net/_sitefiles/kc/yuque/0/2022/png/272392/1655780809901-4ba2462b-3f8b-4540-88a4-bec4b7b87d5c.png)和[分组演示](https://files.getquicker.net/_sitefiles/kc/yuque/0/2022/webp/272392/1655734490669-54626a00-77d9-4b44-b4e1-c5f4dfe382e6.webp)绘制动作图标、标题与说明、面板名和页码、设置行及快捷键。多位置按配置顺序显示第一个，悬停列出全部，属于本地约定。原版图标细节和默认字号仍待核。

v1.95.0 对照[搜索手册](https://getquicker.net/KC/Manual/Doc/searching)，按[切换结果组演示](https://files.getquicker.net/_sitefiles/kc/yuque/0/2022/webp/272392/1655734490669-54626a00-77d9-4b44-b4e1-c5f4dfe382e6.webp)更新组边框、蓝色数量和按组筛选。初始保留混合排序，按 Ctrl+0 还原为本地约定。当前最多返回 16 条，完整命中计数及原版逐像素布局仍待核。

v1.94.0 对照[搜索手册](https://getquicker.net/KC/Manual/Doc/searching)，按[输入框右键菜单截图](https://files.getquicker.net/_sitefiles/kc/yuque/0/2022/png/272392/1647588213741-9c6e5dc2-bbaf-41c9-bb6e-1718625d0394.png)排列编辑命令、最近动作、四个搜索入口及设置、恢复、帮助。保留额外的“限定搜索范围”子菜单。使用首个触发词和本地文件优先为本地约定。

v1.93.0 对照[搜索手册](https://getquicker.net/KC/Manual/Doc/searching)，按[搜索文件截图](https://files.getquicker.net/_sitefiles/kc/yuque/0/2022/png/272392/1655789152160-f1c8561c-d4a2-47d5-82fd-e171819409d5.png)补充工具和设置，文件菜单单独使用浅灰选中背景和单色图标。工具命令沿用本项目剪贴板菜单的三种摘要。原版工具完整清单、第三方服务和精确尺寸待核。

v1.92.0 对照[搜索手册](https://getquicker.net/KC/Manual/Doc/searching)，按[文件结果截图](https://files.getquicker.net/_sitefiles/kc/yuque/0/2022/png/272392/1655789152160-f1c8561c-d4a2-47d5-82fd-e171819409d5.png)在复制之后增加“移动到...”子菜单。沿用现有剪贴板菜单的选择路径入口。本地使用不覆盖的同卷移动，跨卷移动与原版最近目录规则待核。

v1.91.0 对照[搜索手册](https://getquicker.net/KC/Manual/Doc/searching)，按[文件菜单示例](https://files.getquicker.net/_sitefiles/kc/yuque/0/2022/png/272392/1655789152160-f1c8561c-d4a2-47d5-82fd-e171819409d5.png)在定位与复制之间接入 Windows IContextMenu。完整扩展菜单在本机测试中出现卡顿，现使用 CMF_NOVERBS 查询标准文件操作并由 Qt 呈现，第三方扩展、原生图标与新式菜单外观仍待对齐。

v1.90.0 对照[搜索手册](https://getquicker.net/KC/Manual/Doc/searching)，对照[快速创建动作截图](https://files.getquicker.net/_sitefiles/kc/yuque/0/2022/png/272392/1655789152160-f1c8561c-d4a2-47d5-82fd-e171819409d5.png)，补充文件所在位置、复制子菜单和七项复制操作。保留执行并保留搜索框入口。资源管理器扩展菜单、移动、第三方工具与像素细节待核。

v1.89.0 对照[搜索手册](https://getquicker.net/KC/Manual/Doc/searching)，按[搜索框设置](https://getquicker.net/KC/Manual/Doc/settings-searchsettings)组合文字匹配、插件优先级与最后使用时间。权重保留到百分位，执行请求按时间衰减，旧版摘要没有时间信息，仅用于同分排序。手册未公开时间公式，本地取最多 8% 和七天半衰期。

v1.88.0 对照[搜索手册](https://getquicker.net/KC/Manual/Doc/searching)，将[搜索框设置](https://getquicker.net/KC/Manual/Doc/settings-searchsettings)中的动作名称、ID 与命令模板合并到一栏，按占位符识别模板，预览复用实际搜索路径。手册未指明空白值的保存规则，本地约定留空使用 %s，沿用原有停用状态和显式停用入口。

v1.87.0 对照[搜索手册](https://getquicker.net/KC/Manual/Doc/searching)，按[搜索框设置截图](https://getquicker.net/KC/Manual/Doc/settings-searchsettings)支持单个大于号和动作图标。补充选择器的片段匹配、唯一名称与完整 ID 输入。其他标点未放开，默认处理仍为独立模式。

v1.86.0 对照[搜索手册](https://getquicker.net/KC/Manual/Doc/searching)，按[搜索框设置页](https://getquicker.net/KC/Manual/Doc/settings-searchsettings)调整左右布局、基础设置顺序、直达词分列和行内操作。窄屏采用单列，保留独立的默认处理模式和原有快捷键、预览入口。页头、导航、图标与原版像素仍有差异。

v1.85.0 对照[搜索手册](https://getquicker.net/KC/Manual/Doc/searching)，接入 ?、？ 文档搜索和 w 加空格的简易词典，支持后置触发、分组、复制和插件设置。目录来自[公开手册](https://getquicker.net/KC/Manual)，英汉释义来自 ECDICT。目录刷新、在线全文搜索、原版词库及结果像素仍待核。

v1.84.0 对照[搜索手册](https://getquicker.net/KC/Manual/Doc/searching)，按[搜索框设置](https://getquicker.net/KC/Manual/Doc/settings-searchsettings)实现仓库分类、网址、补全标志和选择操作。内置仓库支持筛选，另有手动排序与键盘操作。默认引擎不变，保留原来的配置格式。下载次数无对应数据，在线仓库及原版动态排序仍待核。

v1.83.0 对照[搜索手册](https://getquicker.net/KC/Manual/Doc/searching)，按[搜索框设置](https://getquicker.net/KC/Manual/Doc/settings-searchsettings)补齐现有插件的灰色线条图标、全局权重、触发词分色和列表底部的还原入口。长内容按可用宽度省略，完整内容保留在提示和辅助功能文本中。基础设置仍在下方，词典、在线文档和原版整体布局待核。

v1.82.0 对照[搜索手册](https://getquicker.net/KC/Manual/Doc/searching)，按[搜索框设置](https://getquicker.net/KC/Manual/Doc/settings-searchsettings)的扩展弹窗分列消息程序和应用状态、版本、权限及文档入口。仅管理搜索用的书签和历史权限，保留本地书签回退。桌面端区分未连接、权限不足和请求超时。切换回复按连接与请求号匹配。未实现网址同步、跨设备功能和其他浏览器权限，前台焦点及像素待核。

v1.81.0 对照[搜索手册](https://getquicker.net/KC/Manual/Doc/searching)，按[搜索框设置](https://getquicker.net/KC/Manual/Doc/settings-searchsettings)实现 <、!、@ 及后置触发、切换已有标签、查询历史、实时书签与本地书签回退。独立 Manifest V3 扩展和 Native Messaging 程序通过当前用户的本机管道通信。仅支持普通 HTTP(S) 页面，连接使用当前用户首次监听的运行实例。浏览器商店安装、原版协议、跨浏览器前台焦点及像素仍待核。

v1.80.0 对照[搜索手册](https://getquicker.net/KC/Manual/Doc/searching)，参考[文件搜索设置](https://getquicker.net/KC/Manual/Doc/settings-searchsettings)和 [Everything SDK](https://www.voidtools.com/support/everything/sdk/)，增加独立的 Everything 扩展、七条触发词、条件参数、排除路径、两种排序和当前目录。Windows 后台查询使用 QUERY2W，返回前 64 条候选，合并后沿用搜索框展示上限。全局搜索默认关闭，指定位置索引独立保留。原版逐像素、不同客户端版本以及资源管理器多标签行为待核。

v1.79.0 对照[搜索手册](https://getquicker.net/KC/Manual/Doc/searching)，按[搜索框设置](https://getquicker.net/KC/Manual/Doc/settings-searchsettings)的浏览器书签截图调整全局开关、触发词分组、说明和勾选状态。保留原配置。书签行复用双行布局，加入本地书签图标、来源和目录。对同网址不同目录分别展示，原网址用于打开、复制和拖放。目录筛选、刷新菜单和图标是本地实现，未实测原版菜单及像素。浏览器扩展、标签和历史仍待接入。

v1.78.0 对照[搜索手册](https://getquicker.net/KC/Manual/Doc/searching)，按[搜索框设置](https://getquicker.net/KC/Manual/Doc/settings-searchsettings)补齐本地书签读取开关、进程名、注释、指定路径和 %LOCALAPPDATA% 展开。沿用原有默认范围和全局设置，内置 Chrome、Edge、Brave、Vivaldi 和 360ChromeX 路径。异步刷新，配置变化后丢弃旧结果。仅支持本机 Chromium 格式文件，单个文件上限 32 MiB，最多 5 万项。浏览器扩展连接、在线标签和历史待核。

v1.77.0 对照[搜索手册](https://getquicker.net/KC/Manual/Doc/searching)，根据[搜索框设置](https://getquicker.net/KC/Manual/Doc/settings-searchsettings)中常用文本的快速输入用途，选择按回车或单击复制正文并粘贴回原输入框。右键提供复制标题和正文。未捕获外部焦点时沿用复制行为。粘贴前再次核对窗口、进程、控件和剪贴板。原版的具体菜单、剪贴板保留方式及各应用焦点行为待实测。

v1.76.0 对照[搜索手册](https://getquicker.net/KC/Manual/Doc/searching)，按[搜索框设置](https://getquicker.net/KC/Manual/Doc/settings-searchsettings)补齐引擎编辑器的请求网址和 JSONPath。仅指定单个已配置引擎时请求，等待 180 毫秒合并输入，换词、切换模式或隐藏窗口时取消。支持 JSON、标准回调形式的 JSONP，路径支持根、对象字段、数组下标和数组通配符，不支持过滤表达式或脚本。响应上限 256 KiB，超时 3 秒。使用本机 HTTP 服务测试，内置引擎未预填第三方请求。原版图标、排序和在线仓库待核。

v1.75.0 对照[搜索手册](https://getquicker.net/KC/Manual/Doc/searching)，按[搜索框设置](https://getquicker.net/KC/Manual/Doc/settings-searchsettings)的网络搜索示例实现 web、引擎直达词、组合输入、后置触发词和自定义网址。预设 15 个引擎，使用本地文字图标，按配置顺序显示。全局优先级 10.00，最少 2 个字符。普通搜索继续提供低优先级的必应入口。旧配置中的同名动作直达词优先。在线补全、仓库同步和原版动态排序待核。

v1.74.0 对照[搜索手册](https://getquicker.net/KC/Manual/Doc/searching)，按[搜索框设置](https://getquicker.net/KC/Manual/Doc/settings-searchsettings)的常用文本截图实现三列表格、双击编辑、保存、排序和帮助。支持创建和添加文件，新增和删除行。多行内容自动转成 E 格式。原版排序细节、图标和跨屏尺寸未实测。

v1.73.0 对照[搜索手册](https://getquicker.net/KC/Manual/Doc/searching)，按[搜索框设置](https://getquicker.net/KC/Manual/Doc/settings-searchsettings)的常用文本截图增加多文件路径列表和全局、触发词条件。文件名关键词忽略大小写，包含扩展名。沿用单文件配置和原有触发词，不自动占用 t 或 tc。最多 16 个本机文件，每个最多 2 MiB，合计 1 万条。编辑器和原版完整拼音算法待核。

v1.72.0 对照[搜索手册](https://getquicker.net/KC/Manual/Doc/searching)，按[搜索框设置](https://getquicker.net/KC/Manual/Doc/settings-searchsettings)的常用文本说明读取四栏记录。仅空格式和 E 识别为四栏，其余沿用旧文本规则。说明优先显示，缺省预览正文。保留回车复制，原版直接输入、文件管理和多文件条件待核。

v1.71.0 对照[搜索手册](https://getquicker.net/KC/Manual/Doc/searching)，按[搜索框设置](https://getquicker.net/KC/Manual/Doc/settings-searchsettings)末尾两张图实现全局优先级 0.20、最少 0 字、命令开、网址关、附加命令格式和双行结果。手册未给出“结果较少”的阈值，暂取 0 或 1 条实际匹配。网址自动补 HTTPS，单段主机名补 .com，localhost 除外。附加命令初始留空，图标采用本地符号。原版补全范围、排序分值、图标库与像素待核。

v1.70.0 对照[搜索手册](https://getquicker.net/KC/Manual/Doc/searching)，按 reference/searching.md 第 143 至 146 行接入反引号和间隔号触发词，沿用文本指令的启用状态、绑定进程、排除进程、正则分组、参数模板和快速操作。搜索时不清除原输入栏的字符。正则仅在输入完整匹配时允许执行。原版筛选排序与第三方应用焦点行为待核。

v1.69.0 对照[搜索手册](https://getquicker.net/KC/Manual/Doc/searching)，增加文本片段数据文件路径、全局开关、优先级和自定义触发词。默认路径与触发词留空。公开手册没有给出文件格式及执行行为，本项目采用 UTF-8 纯文本或 TSV，每行一条，回车复制。仅加载本地盘符路径，最多 2 MiB、1 万条，文件读取在后台完成。原版片段文件兼容性及原生文件选择器未实测。

v1.68.0 对照[搜索手册](https://getquicker.net/KC/Manual/Doc/searching)，根据[搜索框设置](https://getquicker.net/KC/Manual/Doc/settings-searchsettings)增加最近使用排序。公开手册未说明公式，本项目先按匹配分数与优先级排序，再比较最后执行顺序。仅对非空关键词生效，保留空输入、最近编辑与最近安装的原有顺序。动作、文件、程序、书签、命令和设置项按目标区分。仅记录发出执行请求的顺序，不跟踪外部程序是否成功启动。

v1.67.0 对照[搜索手册](https://getquicker.net/KC/Manual/Doc/searching)，按[文件搜索示例](https://files.getquicker.net/_sitefiles/kc/yuque/0/2022/png/272392/1656913976436-4ea7e18c-070a-4fa7-b709-3c439491f863.png)绘制图标、双行文件名与路径、大小、修改时间、匹配加粗和前九项快捷键。目录不显示大小。大小和时间取索引快照。分组计数以本轮返回的结果为准，窄窗先隐藏时间。图标取系统文件关联，原版同 DPI 像素及网络目录未核对。

v1.66.0 对照[搜索手册](https://getquicker.net/KC/Manual/Doc/searching)，根据[搜索设置](https://getquicker.net/KC/Manual/Doc/settings-searchsettings)增加索引目录、排除名称、文件夹开关和文件扩展名。指定目录递归扫描，跳过联接和符号链接目录，后台任务取消后丢弃旧结果。自定义索引上限为 10 万项及 10 万目录，目录留空时沿用旧版默认位置、两级子目录与 1200 项限制。此轮未接入 Everything。网络共享盘和超大目录耗时待测。

v1.65.0 对照[搜索手册](https://getquicker.net/KC/Manual/Doc/searching)，依据[搜索设置](https://getquicker.net/KC/Manual/Doc/settings-searchsettings)在搜索框首次获得输入焦点时应用开关，保留手动切换、预置文字和动作参数。使用当前 Windows 输入法的开关，不切换系统键盘布局。第三方输入法兼容性和原版选项措辞待核。

v1.64.0 对照[搜索手册](https://getquicker.net/KC/Manual/Doc/searching)，对照[搜索设置](https://getquicker.net/KC/Manual/Doc/settings-searchsettings)增加 Windows 应用程序的独立后台索引。扫描开始菜单、自定义目录和可选的 PATH 目录。路径按 Windows 大小写规则去重，未挂载目录保留配置，跳过目录联接。为控制本地开销，本项目限制 128 行、深度 0 到 32、最多 20000 个程序及 10000 个目录。PATH 默认关闭。尚未验证网络盘和所有 Windows 应用类型。

v1.63.0 对照[搜索手册](https://getquicker.net/KC/Manual/Doc/searching)，根据[搜索设置](https://getquicker.net/KC/Manual/Doc/settings-searchsettings)接入本地动作、设置页、Windows 应用和设置、窗口、计算器、书签与文件的独立开关、全局范围、权重、最少字符数和多触发词。匹配最长前缀，支持后置词和共享触发词。沿用本地文件和书签的全局检索。优先级 0.01 到 100，最少字符 0 到 64，每项最多 32 个触发词为本项目选择。按匹配分值乘权重排序，最近使用时间加权、Everything 和原版像素仍待对照。

v1.62.0 对照[搜索手册](https://getquicker.net/KC/Manual/Doc/searching)，在全局搜索无实际命中时显示默认处理预览。开头的一个半角空格强制触发，显式范围和动作参数模式独立处理。命令模板一次替换原文和 URL 编码占位符。动作名称保存为稳定 ID，删除后停用，保留 Bing 为普通搜索的备选结果。实际命令交给 Windows 打开，第三方协议和原版布局待核。

v1.61.0 对照[搜索手册](https://getquicker.net/KC/Manual/Doc/searching)，根据[搜索设置](https://getquicker.net/KC/Manual/Doc/settings-searchsettings)增加动作直达词，复用 Tab 参数模式和实时查询。按 ID 绑定，忽略大小写，避开内置范围，支持一次粘贴和快速操作预置词。每个配置最多 256 项，单词最多 32 个字符为本项目选择。

v1.60.0 对照[搜索手册](https://getquicker.net/KC/Manual/Doc/searching)，加入 < 窗口搜索，只在指定范围查询时枚举当前桌面的可见外部窗口，不保存结果。跳过隐藏、禁用、工具、不可激活和被系统隐藏的窗口。窗口切换受前台权限限制，浏览器标签仍需独立扩展。

v1.59.0 对照[搜索手册](https://getquicker.net/KC/Manual/Doc/searching)，为 # 接入 53 个常用 [Windows 设置地址](https://learn.microsoft.com/windows/apps/develop/launch/launch-settings)。按固定清单过滤，实际页面是否可用取决于 Windows 版本和硬件，未逐项启动。

v1.58.0 对照[搜索手册](https://getquicker.net/KC/Manual/Doc/searching)，新增独立搜索框设置页，支持按住提示键、显示行数、重置位置和设置预览。入口与[搜索设置手册](https://getquicker.net/KC/Manual/Doc/settings-searchsettings)对照。键位、行数范围与默认值是本项目选择，扩展配置、直达词和默认处理尚未齐全。

v1.57.0 对照[搜索手册](https://getquicker.net/KC/Manual/Doc/searching)，修正 quicker_show_search 原来只打开面板内动作筛选的问题。无预置词时沿用图钉保留查询规则。面板内 Ctrl+F 继续筛选动作。

v1.56.0 对照[搜索手册](https://getquicker.net/KC/Manual/Doc/searching)，加入 Ctrl+G。记录原对话框、进程和文件名栏，写入前复核，保留图钉状态。支持系统文件名组合框和 DirectUI 文件名栏，自绘对话框待验证。

v1.55.0 根据 [搜索框右键菜单](https://getquicker.net/KC/Manual/Doc/searching) 增加 le:、li: 入口。已有 ID 的内容变化视为编辑，新增 ID 视为安装。数据只保存 ID 顺序，首次使用没有历史，不推断旧动作时间。与原版云端安装记录的顺序尚未比对。

v1.54.0 按 [搜索插件与触发词](https://getquicker.net/KC/Manual/Doc/searching) 加入前置和后置触发词、文件类型过滤、拼音首字母、设置页跳转与范围菜单。本地索引有容量和深度上限。Everything、浏览器标签和历史、用户自定义插件仍有差异。部分 Windows 设置见 v1.59.0。

v1.53.0 对照 [搜索框操作](https://getquicker.net/KC/Manual/Doc/searching) 加入两侧拖动、Ctrl+拖动、右键搜索设置和帮助、恢复默认、设置页重置。默认宽度 640，最小宽度 360，显示器缺失时回到鼠标所在屏幕。窗口数据单独写入本机，未实测物理多屏切换。最近编辑与安装入口见 v1.55.0。

v1.52.0 按[动作搜索说明](https://getquicker.net/KC/Help/Doc/search-adv)、[自定义菜单](https://getquicker.net/KC/Help/Doc/action-custom-context-menu)与[操作类型讨论](https://getquicker.net/Common/Topics/ViewTopic/41535)接入实时搜索。支持多行与 JSON、评分、保留窗口、文字与路径菜单、嵌套回调，未知操作只提示。150 毫秒防抖、5 秒超时、最多 256 行、菜单最多 8 层为本项目实现。图标使用本地符号，完整图标库、所有文本菜单项、直接从动作进入实时搜索及跨应用输入焦点待核验。

v1.51.0 参照 [搜索](https://getquicker.net/KC/Manual/Doc/searching) 补充 Alt+方向键浏览历史、Ctrl+C、Ctrl+Shift+C 与按住 F1 显示提示。历史按执行顺序在内存保存，重复查询只保留最新一次，退出即清空。Ctrl+G 文件对话框联动见 v1.56.0。自定义提示键见 v1.58.0。

v1.50.0 参照 [搜索](https://getquicker.net/KC/Manual/Doc/searching) 和[动作开发说明](https://getquicker.net/KC/Help/Doc/search-adv) 加入 Tab 选定动作与回车传参。普通动作仅在提交时启动。实时搜索请求和结果菜单见 v1.52.0。

v1.49.0 参照 [搜索](https://getquicker.net/KC/Manual/Doc/searching) 增加动作拖出悬浮、文件与文本拖放和本地结果复制为动作。落点按可用工作区限制，拖动优先复制，直接输入的网址归入网址组。第三方拖放目标、原版拖动预览与跨屏 DPI 仍待实测。

v1.48.0 参照 [搜索](https://getquicker.net/KC/Manual/Doc/searching) 增加键盘导航、右键菜单与 Ctrl+Tab 结果组切换。当前按动作、命令、文件等类型定位每组首项，保留原排序。输入框中间的右方向键保留光标移动。搜索扩展、结果拖动和原版菜单项逐项对照待补。

v1.47.0 对照 [搜索](https://getquicker.net/KC/Manual/Doc/searching) 的搜索图钉、中键保留和单击执行。全局中键触发保留搜索窗口内的点击。图钉状态在当前进程内生效。结果右键菜单、分组切换和搜索扩展仍待补。

v1.46.0 参照 [面板窗口](https://getquicker.net/KC/Manual/Doc/panel-window) 的“钉住面板”段落，增加显示图钉的外观开关。旧配置默认显示，关闭后取消置顶。方向键分区翻页和单击 Ctrl 切换沿用已有实现。原版开关所在页和不同显示器间的置顶行为尚未实测。

v1.45.0 参照 [面板窗口](https://getquicker.net/KC/Manual/Doc/panel-window) 和 [扩展热键](https://getquicker.net/KC/Manual/Doc/powerkeys) 的排障操作，新增手动键盘检测与重置。按键状态仅在打开、重新检测和重置时读取。原版窗口尺寸和自动重置策略仍待对照。

v1.44.0 对照 [面板窗口](https://getquicker.net/KC/Manual/Doc/panel-window) 的工具子菜单，增加“重置文本悬浮窗位置”。本项目将它应用到已配置的 textNote 便签。默认从当前工作区左上角偏移 120 像素，多张便签按 28 像素错开，空间不足时限制位置。原版坐标、多个窗口的排列和真实混合 DPI 屏幕行为尚未实测。

v1.43.0 对照 [数据同步](https://getquicker.net/KC/Manual/Doc/data-sync) 的“立即同步 / 同步历史”子菜单、维护分类下的独立页面，以及头像左侧的等待、运行、错误指示。当前按整份配置手动同步到共享目录，历史只保存在本机。原版云端、自动触发、按记录合并、真实多设备同步和像素级对照仍待补。

v1.42.0 对照 [面板窗口](https://getquicker.net/KC/Manual/Doc/panel-window) 的菜单顺序、分组、图标和工具子菜单。扩展热键和文本指令分别定位到自动化页的表格与搜索框。数据同步使用本项目的同步目录。工具保留已有设置、动作编辑和手机入口，新增 CSV 清单导出。共享动作更新、账号退出、同步历史、键盘状态和悬浮窗位置重置待对照。

v1.41.0 参照 [面板窗口](https://getquicker.net/KC/Manual/Doc/panel-window) 和 [推送服务](https://getquicker.net/KC/Manual/Doc/connection)，在设置按钮右侧增加扫码按钮，按本地手机遥控的实际运行状态显示。活动和非活动分别用绿点与灰点区分。独立中继未报告活动状态时采用空心圆。保留本项目的帮助入口。原版独立手机 APP 与语音输入尚未接入。

v1.40.0 用户中心增加清除本机推送配置、停止重连和重新配置。该功能用于管理本项目独立中继的本地设置，不会注销云端账号。原版账号管理和云服务尚未接入。

v1.39.0 参照 [推送服务](https://getquicker.net/KC/Manual/Doc/connection) 中用手机打开推送工具的说明，在用户中心提供本地扫码预览和网址复制。二维码仅含独立中继的 HTTPS 首页，不附带登录信息。原版会员中心、官方云端和真实手机扫码待对照。

v1.38.0 调整 [手机连接](https://getquicker.net/KC/Manual/Doc/mobile-app) 窗口，隐藏的扫码页不再限制 IP 列表的高度。返回列表后保留设备地址和键盘焦点。焦点顺序为本项目选择，独立 APP 和实机像素对照仍待补。

v1.37.0 对照 [推送服务](https://getquicker.net/KC/Manual/Doc/connection) 的 JSON 和纯文本回执，增加耗时、错误原因、设备明细和等待超时反馈。复制操作等待设备确认。保留既有 devices 布尔映射，新增 outcomes 描述原因。动作运行和返回值未接入。

v1.36.0 依据 [推送服务手册](https://getquicker.net/KC/Manual/Doc/connection) 的多台电脑连接与已连接设备列表，增加活动设备绿点、非活动灰点、切换菜单和网页选设备。独立中继使用 POST 请求体传递查询参数，离线时按最近激活的顺序回退。官方 GET 接口、同步通知与真实跨设备测试仍待补。

v1.35.0 参照 [主面板](https://getquicker.net/KC/Manual/Doc/panel-window) 和 [推送服务](https://getquicker.net/KC/Manual/Doc/connection) 的头像、用户中心、推送状态、连接切换、推送工具与连接手机 APP 入口。图标和配置页为独立设计。示例中继支持文字复制、设备选择与回执。未接入原版账号、云服务或独立 APP，其他推送操作与跨设备实测仍待补。

v1.34.0 参照 [手机 APP 手册](https://getquicker.net/KC/Manual/Doc/mobile-app) 的连接入口、IP 列表和连接参数窗口，实现主面板菜单“连接手机APP”、单 IP 跳过选择、多个 IP 单击或键盘选择、扫码与“更改…”重选。二维码在本地生成，使用 ActionPanel 浏览器链接，令牌默认遮挡。原版头像菜单、独立 APP 协议、真实手机和多显示器 DPI 对照待补。

v1.33.0 参考 [手机 APP](https://getquicker.net/KC/Manual/Doc/mobile-app) 的手机连接入口，在“手机APP/WebSocket”中显示本项目的浏览器遥控状态、复制地址和设置入口。复用本项目已有的 HTTP 仪表盘，托盘、超级搜索与设置沿用同一端口和令牌。原版独立 APP、扫码配对、多网卡选择与 666 端口协议未实现。

v1.32.0 根据 [WebSocket 服务](https://getquicker.net/KC/Manual/Doc/websocketservice) 和 [推送服务](https://getquicker.net/KC/Manual/Doc/connection) 接入 copy、paste 和 pasteimage。手册说明了图片粘贴的用途，未明确传输格式。二进制和 Base64 两种输入、独立权限、验证码要求和大小限制为本项目选择。原版图片互通、其他上行操作和前台应用实际接收结果仍待对照。

v1.31.0 对照 [WebSocket 服务手册](https://getquicker.net/KC/Manual/Doc/websocketservice) 中的 sendfile 两条消息和响应样例，支持按连接接收二进制文件、保存到带时间戳的路径并返回实际结果。独立接收开关、可选目录、两路并发与 60 秒超时为本项目选择。尚未对齐客户端发起的其他操作和原版实机界面。

v1.30.0 对照 [WebSocket 服务手册](https://getquicker.net/KC/Manual/Doc/websocketservice) 增加“启用安全连接 (wss)”、按网卡列出连接地址、服务端 TLS 1.2 及以上、证书导出与指纹显示。ActionPanel 使用本机生成的自签名证书，客户端需单独信任。Quicker 的 lan.quicker.cc 域名及公共信任链未复现。独立手机 APP、上行操作和真实跨设备验证待补。

v1.29.0 对照 [WebSocket 服务手册](https://getquicker.net/KC/Manual/Doc/websocketservice) 中的设置页、认证响应和下行报文，补充独立设置页、验证码、消息与两种文件广播。服务默认关闭，默认仅本机，局域网和网页连接必须提供验证码。10 秒认证期限、连接和队列上限为本项目选择。原版截图中的 WSS、单独的手机 APP 开关、等待服务器响应和上行操作仍待对齐。

v1.28.0 对照 [WebSocket 手册](https://getquicker.net/KC/Help/Doc/websocket) 的连接、发送两张参数窗截图。相同连接 ID 会关闭旧连接。勾选断开通知后，服务端断开会用 `websocketclosed` 参数运行创建连接的动作。默认关闭通知、运行器忙时排队、附加输出和高级网络选项属于本项目的选择。已补 Qt Basic/Digest 认证、并行分支和分组参数窗。手册未明确要求客户端自动重连，本版提供断开通知，重连由动作决定。服务端广播、原版实机与多 DPI 像素比对待补。

v1.27.0 对照 [WebSocket 操作](https://getquicker.net/KC/Help/Doc/websocket)，补充按 ID 建立、发送、查询和关闭连接，以及 Data 输入和非空 Response 回复。连接采用建立时的动作快照。消息按连接串行处理，单条上限为 32 MiB，队列最多 256 条且累计不超过 32 Mi 个 UTF-16 代码单元。处理失败或队列满时关闭对应连接。此版本未覆盖并行分支长连接、专用账号密码栏、断开自动重连、向本地服务客户端广播和原版布局对比。

v1.26.0 对照 [HTTP 请求手册](https://getquicker.net/KC/Help/Doc/http) 的 SSE 流式响应。每行调用一个带 `data` 输入的动作内子程序，原样保留前缀、注释和空行。当前采用文本结果、UTF-8 解码、单次请求总超时和最多 16 层流式嵌套。回调开始后禁止自动重试。这些限制属于本项目的实现选择。原版参数窗和长时间公网推流待实测。

v1.25.0 对照 [HTTP 请求手册](https://getquicker.net/KC/Help/Doc/http) 的结果类型与输出项，提供文本、图片对象和临时文件路径。文本保留 JSON 输出。文件按块写入，重试时丢弃上次响应。使用随机 .tmp 路径和程序正常退出清理是本项目的选择。原版临时文件命名、保留时间、参数窗口外观和多 DPI 仍待比对。

v1.24.0 对照 [HTTP 手册](https://getquicker.net/KC/Help/Doc/http) 的“显示进度条”选项，覆盖 HTTP 收发、文件上传下载、续传和取消。文件传输共用该选项。默认关闭、并行分行显示及关闭窗口取消整个动作是本项目的选择。原版窗口布局、默认值和多 DPI 表现待核对。

v1.23.0 在“启动程序”中通过 Windows Shell 打开 URI、`.msc`、`.cpl`、`.lnk` 和 `.url`，参数与工作目录传入 ShellExecute。普通 EXE 仍直接启动，管理员选项沿用 `runas`。Shell 请求由注入测试核对，真实系统设置和管理工具窗口、URI 可用性及原版判别范围仍待桌面对照。

v1.22.0 为“启动程序”增加管理员权限选项，以 Windows `runas` 动词请求 UAC 提升，并保持命令行参数和工作目录。取消或启动失败会返回错误。自动测试核对请求参数转义及失败映射，真实 UAC 接受/取消交互和与 Quicker 的控件布局、默认值仍待实机对照。

v1.21.0 为“启动程序”和“打开文件”增加已运行实例激活选项。按 EXE/COM 规范化完整路径筛选进程，快捷方式解析到目标路径；优先恢复可用窗口，也可输入 `^%z`、`^%w` 或 `Ctrl+Alt+Z` 形式的全局激活快捷键。基础编辑器和组合动作参数均支持保存、校验及取消。Windows 实际桌面验证了最小化窗口恢复、快捷键送达和等待中取消。商店应用映射、多实例偏好及无窗口时原版行为待核对。

v1.0.0 新增“在资源管理器中定位文件”模块，支持文件或目录路径、选中文件模式和成功输出，见 DataModuleTests 专项测试。

v1.0.0 新增“Zip 压缩打包”工作流模块。创建模式支持多行源文件或目录、单目录是否保留目录名、密码、备注、0–9 压缩级别和进度选项。解压模式支持目标路径、密码、自动覆盖和覆盖失败忽略。模块按 `stopIfFail` 原子提交 `isSuccess` 与结果路径，执行前及运行中响应取消。7-Zip 由环境变量、PATH 或系统安装目录发现，模块行为由 `DataModuleTests::zipArchiveCreatesExtractsAndReportsFailures` 覆盖。完整 1:1 目标仍在进行。

目标参照为本地 Quicker 1.45.5.0。当前 ActionPanel 为部分实现，尚未达到 1:1。公开手册用来提取行为，具体尺寸、配色、菜单层级和版本差异仍需本地界面复核。本地置顶主面板已作为遮挡窗口捕获，证据 `artifacts/quicker-pinned-reference.png`；设置和编辑器尚未采集，主面板也尚未逐项对照完成。

状态定义：已测 = 所列范围有自动或实际验证；部分 = 有实现但功能/验证不完整；未实现 = 无等价能力；待观察 = 需要本地参照。以下“已测”只覆盖所在行描述。

v0.98.0 增加全局动作页的主机兜底保护，确保至少存在一个不绑定主机的全局页，并过滤当前主机没有可用页的手动场景入口。专项证据为 `CoreTests::globalSceneAlwaysKeepsAnUnboundFallbackPage` 和 `UiTests::profileManagerProtectsTheLastUnboundGlobalPage`。

| 功能 | 当前状态 | 实现/证据 | 剩余差异 |
| --- | --- | --- | --- |
| 四列全局区 + 腰栏 + 四列上下文区 | 部分 | 本地 `PopupWindow` IL 证实 3×4＋4×4；28 槽、默认 308×620、腰栏分页/底栏；分层合成、可调间距/边框/圆角与悬停色已测；来源见 `reference/local-ui-evidence.md` | 图标库、玻璃材质/放大比例和全部尺寸尚未逐项对齐；截图像素不可直接跨 DPI 使用 |
| 全局/通用/桌面/任务栏场景 | 已测（模型） | `model.cpp` / `profilesMatchAliasesFallbackAndSpecialSurfaces` | 真实桌面和任务栏触发待测 |
| 前台进程/别名匹配、无场景回退 | 已测（模型），集成待测 | Win32 `QueryFullProcessImageNameW`，200ms 上下文刷新 | 多进程窗口、浏览器 URL 场景、黑名单未齐 |
| 两区独立分页、圆点、滚轮和方向键 | 部分 | `contextLockAndIndependentPaging`、`paletteLongPageNavigation`、`paletteSceneChoicesAndArrowKeys` 覆盖双区滚轮、方向键、白点和长列表 | 原版长列表布局、手写笔与多 DPI 待实测 |
| 场景锁定、手动场景选择 | 部分 | 右键场景菜单按 ID 选择并锁定，按主机过滤，解锁恢复网址匹配 | 原版菜单布局及桌面鼠标操作待核对 |
| 启动动作的路径和工作目录 | 部分 | reference/run-or-open.md:159-179。v1.20.0 支持 PATH 程序名、主路径缺失时读取备用路径、工作目录 0 和 1。见 launchWithPathNameAndExplicitDirectory、launchLiveExplorerDirectory、launchOptionsWorkflowEditor | 无有效资源管理器目录时中止是本项目选择。多标签切换、系统命令和原版同 DPI 外观待实测 |
| 基础动作选择软件 | 部分 | reference/run-or-open.md:180-183。v1.19.0 从“选择…”菜单进入，支持路径预览、筛选、浏览和保存。见 installedPickerAppliesAndPersists、installedPickerShortcutAndMultipleSteps、installedPickerCancelStaleAndMissing | 单步骤回填动作信息、多步骤保留自定义名称和图标是本项目选择。原版外观、真实浏览对话框及商店专用入口待实测 |
| 腰栏工具窗口菜单 | 部分 | reference/panel-window.md:104-107、reference/run-or-open.md:181-183。v1.18.0 窗口可筛选和拖入全局、上下文槽位，支持启动项路径和图标、动作库网页。见 paletteToolMenuAndFocus、paletteToolboxDropsAndCopies、panelApplicationShortcutPersistsAndRuns | 工具箱模板、已有动作默认复用、占用槽位替换策略为本地实现。无开始菜单入口的商店应用、原版像素、真实鼠标操作待验证 |
| 钉住、置顶、失焦隐藏、Esc、拖动面板 | 部分 | v1.17.0 的工具栏图标随文字色绘制，钉住时图钉竖直，锁定时显示闭锁。见 `paletteToolbarStateAndRendering` | 原版轮廓、真实置顶、失焦、拖动、多屏 DPI 待测 |
| 全部动作搜索 | 已测（名称/说明/拼音/步骤目标排序） | `src/pinyinsearch.*` + `palettewindow.cpp`；`CoreTests::pinyinSearchScoresExactPrefixInitialsDescriptionAndStepTargets`、`UiTests::paletteSearchMatchesChinesePinyinInitialsAndRanksResults` | 完整参数全文检索与原版多音字完整词库待按需扩展 |
| 空槽菜单、新建、编辑、动作复制/剪切/粘贴、位置移除 | 部分 | 八类基础动作快捷创建；面板/场景管理共用系统剪贴板与 Ctrl+C/X/V，完整快照副本、剪切移动、覆盖取消、配置保存和状态隔离已测，见 `reference/action-clipboard.md` | 原版复制命名、热键/状态、占用目标及跨会话策略待实测；跨进程实际剪贴板互通未执行 |
| 面板/场景管理槽位拖动 | 部分，投放事件与控制器已测 | 普通交换/Ctrl创建独立副本，跨全局/上下文/管理窗口、Ctrl切换、链接页、保存恢复及状态隔离，见 `reference/action-slot-drag.md` | 原版占用目标时的策略、跨进程拖动、拖动翻页与真实桌面组合拖动待核验；管理窗口完整布局未齐 |
| 场景与动作管理 | 部分 | `src/profilemanager.*`；v0.95.0 为自定义场景增加基于 UIA 的前台窗口进程拾取按钮；v0.96.0 增加附加通用场景动作页，仅列出通用页、去除已附加项并保持在场景自有页之后，支持后续排序但阻止跨越自有页/附加页边界；v0.97.0 为动作页增加可选适用主机名、当前主机填入和编辑控件，过滤不匹配的分页，并在跨主机时拒绝临时页加载；旧 JSON 不含字段时行为保持通用，见 `CoreTests::pageHostBindingsFilterPagesAndContextProfiles`、`UiTests::profileManagerEditsAndPersistsPageHostBinding` 与 `UiTests::paletteDisplaysOnlyPagesAllowedOnCurrentHost` | 实际桌面拾取及完整管理器布局未与原版逐项对齐；辅助触发管理未齐 |
| 页复制、链接、移动、排序、返回首页 | 部分 | 共享 page ID 实现链接；v1.10.0 支持部分动作复制，v1.11.0 支持保留原动作 ID 的部分动作移动；页列表右键提供信息、复制 ID、生成加载页动作、重命名、复制/移动动作、排序、跨场景移动、移除关联和确认删除页面，菜单和拖放共用迁移规则，排序与兜底保护已测；见 `reference/action-page-copy.md` | 原版临时页返回、复制、移动、删除联动语义和窗口像素待核对 |
| JSON 版本 1/2/3→4 迁移 | 已测 | 原始字节备份；旧 12 槽补齐至 16 槽，动作/位置保留；v4 第 16 槽往返；全局自动放置保持 12 槽 | 大规模历史配置与页跨区链接后四槽显示策略待对照 |
| Ctrl+Shift+Space 全局呼出 | 旧版端到端已测，新版待复测 | RegisterHotKey；冲突回退和空 result 回归 | 新版实际快捷键操作待测 |
| 中键、轻按 Ctrl 触发 | 部分 | v1.17.0 默认中键触发识别面板窗口，空白处中键收起，已占槽和工具按钮保留。见 `paletteMiddleClickDismissal` 和 `middleButtonRoutesPanelClicksLocallyAndCapturesOutsidePairs` | 物理键鼠、多屏及其他触发组合待核对 |
| 托盘菜单、暂停/恢复、取消动作 | 部分 | 菜单接入；全局热键独立于暂停 | 双击时抑制单击、录制工具、悬浮窗菜单等未齐 |
| 运行程序/文件夹/网址、复制/粘贴/等待 | 部分 | `actionrunner.*`；原有顺序/失败/取消/粘贴测试 | 新增任意文件、模拟键、五类脚本、加载页；文件实际打开/按键发送待测；脚本已真实执行 |
| 悬停放大与玻璃背景 | 部分 | 放大预览、鼠标/空格执行、搜索/禁用恢复；DWM 属性开启 3 / 关闭 1 已测 | 原版放大倍率/动画、玻璃材质尚未精确对照；旧系统回退，Windows 合成效果需结合桌面验证 |
| 基础动作图标 | 部分 | 本地位图/ICO/SVG/EXE/DLL 图标，预览/清除/程序提取；面板/搜索/列表与场景接入，失效回退为符号；`iconFile` 可选字段 | 图标库、裁剪/绘制、多资源选择、云图标、完整原版图标参数未齐；图片按路径引用 |
| 组合动作编辑器 | 部分，三栏结构与主要编辑交互已实现 | `workflowwindow.*`；工具箱检索、嵌套分支、参数窗；多选、系统剪贴板跨动作复制/剪切、分组/解组、批量停用/移动、等待插入、步骤与变量撤销/重做已测；清理未使用变量和拖到加号创建类似变量、引用/接口/范围/历史已测，见 `reference/variable-tools.md`；变量超十项筛选、按名称/拖动排序、选择身份/范围/历史已测，见 `reference/variable-list.md`；变量拖入创建赋值、Ctrl 列表创建每个循环、范围校验/历史已测，见 `reference/variable-drag.md`；变量改名与作用域引用/调用映射更新接入，参见 `reference/variable-rename.md`；H 键/右键高亮相同模块或变量使用步骤，范围和清除行为见 `reference/editor-highlight.md`；Ctrl/Shift 滚轮调整后续延迟或等待时长、参数窗、持久化和运行完成边界已接入，见 `reference/editor-delay.md` | 原版像素/布局细节未对照；收藏夹、版本历史等未齐；跨动作复制不自动导入变量/子程序 |
| 变量/词典/列表/表格/动态对象/参数/插值/表达式 | 部分 | `executioncontext.*`；主程序变量可选模块成功输出及正常结束保存/下次恢复的持久状态，失败与取消保留已保存输出，多输出/子程序映射/循环事务已测，见 `reference/variable-state.md`、`reference/variable-state-outputs.md`；八种类型、`$$`/`$=`、索引、短路、三元、String/Math/Convert 部分方法；默认值表达式/插值按范围顺序初始化、失败事务与改名依赖已测，见 `reference/variable-defaults.md`；日期变量、DateTime/TimeSpan 子集及获取日期时间模块已测，见 `reference/datetime.md` | 表格/图片与子程序独立变量状态、完整动态对象及 C# 表达式兼容未实现；完整 .NET 日期/TimeSpan、文化/时区边界未齐；复杂对象按值传递 |
| if/else、each、repeat、break、continue、return | 已测（当前参数范围） | 嵌套执行、循环计数和中止条件、禁用步骤、无限空循环取消、停止与返回值 | 步骤组已测忽略错误、调试输出开关、并行、WaitAny、输出和嵌套恢复。跨分支跳转及原版 UI 差异待核对 |
| 动作内子程序 | 部分，独立上下文已测 | 同名变量隔离、每次初始化、嵌套调用、输入/输出映射、返回和错误恢复；失败后停止开关支持嵌套传播、同步/异步失败恢复、取消与整个动作停止隔离；重命名同步所有调用、副本自身递归重定向、复制名称、删除外部引用保护与撤销/重做；跨动作复制粘贴/文件导入导出携带依赖、递归和同名重映射；主程序可达清理含停用引用保留；独立列表页签、名称筛选/计数、键盘/双击导航、调用高亮、拖入同动作调用与历史刷新已测，见 `reference/subprogram-management.md` | 列表/词典引用语义、公共/网络子程序未齐；原版列表布局、过滤与改名/副本/删除细节未实测 |
| 调试 | 部分 | 步骤前暂停、单步/继续/停止、实时变量；R/Shift+R 运行或调试所选步骤，当前值延续、子程序范围和嵌套调用已测；普通运行最小化等待 3 秒、Shift/Ctrl 修饰键、F5/Ctrl+F5 等待 2 秒调试/运行、所选步骤菜单 Ctrl 延迟/Shift 调试及快照、等待取消已测，见 `reference/editor-run-preparation.md`；HTML 输入/前后变量、嵌套/错误/耗时、自动保存打开和最近日志入口已测，见 `reference/debug-log.md`；面板右键连续调试、会话单动作自动调试、热键/外部/所选步骤路由及删除/重启清理已测，见 `reference/auto-debug.md` | 右 Shift 点击连续调试已接入全局区/上下文区/搜索，左右状态与配置不变经 Windows 测试；真实桌面组合点击未执行。原版完整日志结构、断点、调用栈、从指定步骤连续运行到末尾未齐；局部步骤位置采用截取后的序号，原版入口细节待实测 |
| 状态存取模块 | 部分 | 动作/全局读写、缺失默认值、成功/为空输出、删除、首次输入与原子写入，参见 `reference/state-storage.md`；文字/图标徽标持久化及面板/搜索刷新，见 `reference/action-badges.md`；动作数据确认清除、Shift 打开状态、运行保护及隔离已测；两秒共享缓存、退出/打开刷新、失败保留重试与删除防回写见 `reference/state-cache.md`，见 `reference/action-data.md` | 附加菜单、备份及原版参数窗对照未齐；缓存参数及异常边界仍需原版实测 |
| 文本/列表/词典和文本文件模块 | 部分 | `datamodules.*` 八类模块，专用参数窗；UTF 文件往返、排序/替换/集合处理和完整流水线已测 | 拼音筛选、编码转换、图片文件读取完整边界、复杂对象引用、.NET 正则全部语义未齐 |
| 路径/系统路径/GUID/随机/数字/颜色模块 | 已测（当前参数范围） | `src/utilitymodules.*`、`src/datamodules.cpp`、`src/workflowwindow.cpp`、`src/controller.cpp`；9 类模块（含 `TempPath::autoClean` 退出自动清理、路径提取/组合、系统路径、GUID、随机值、数字比较、数字转换含人民币大写、颜色计算与转换），序列化/改名/运行器与动态参数窗已测，详见 `reference/feature-matrix.md` | 更多文化/本地化细项及原版参数窗像素对齐待补 |
| 文件目录/窗口控制与消息/系统信息/剪贴板等待模块 | 已测（当前参数范围） | `src/systemmodules.*`、`src/datamodules.cpp`、`src/workflowwindow.cpp`；4 类模块（文件目录全生命周期+回收站+属性+`.lnk` 解析+`watch` 目录变更监视、窗口查找/激活/移动缩放/置顶/透明度/标题/SendMessage/PostMessage/子窗口枚举、系统概览/显示器/电源/网络/环境变量/注册表/主音量、剪贴板类型检测/HTML/自定义格式/等待变化），`CheckPathExists` 同步接入 `.lnk` 解析，详见 `reference/feature-matrix.md` | 文件权限 ACL、剪贴板内容类型交互菜单、高级控件自动化及原版参数窗像素对齐待补 |
| 网络与服务模块（HTTP/文件传输/WebSocket/SMTP） | 已测（本地回环协议） | `src/networkmodules.*`、`src/datamodules.cpp`、`src/workflowwindow.cpp`；4 类模块（HTTP 请求多方法/查询/头/Cookie/JSON/重试/取消/实时收发进度、文件下载/Range 206 断点续传/SHA256 校验/原始流与 Multipart 上传、RFC 6455 WebSocket 握手/连接重试/自动 Pong/消息收发、SMTP AUTH PLAIN/LOGIN + RFC 2047/MIME 多附件），均通过本地 `QTcpServer` 回环和动态参数窗测试，详见 `reference/feature-matrix.md` | 公网 HTTPS/STARTTLS/代理实测、WebSocket 服务端广播待补。按 ID 连接和子程序消息事件、HTTP SSE 逐行回调、图片和临时文件结果已在本地回环验证 |
| 视觉与识别模块（二维码/OCR/找色找图找字） | 已测（当前参数范围） | `src/visionmodules.*`、`src/datamodules.cpp`、`src/workflowwindow.cpp`；3 类模块（独立 ISO/IEC 18004 V1–V10 二维码生成/解码与 GF(256) Reed-Solomon 纠错、Windows 原生 WinRT `OcrEngine` 多语言识别与词/行坐标、屏幕与图片单色/多点找色/多尺度模板找图/OCR 找字），详见 `reference/feature-matrix.md` | V11–V40 大容量二维码、透视倾斜强畸变二维码及原版参数窗像素对齐待补 |
| Zip 压缩打包 | 已测（本地 7-Zip） | `StepType::ZipArchive`、`src/datamodules.cpp`、`src/workflowwindow.cpp`；创建/解压、目录展开、密码、备注、级别、覆盖、失败继续和取消，见 `DataModuleTests::zipArchiveCreatesExtractsAndReportsFailures` | 依赖系统 7-Zip；原版精确参数名、进度外观和更多压缩格式仍待本地对照 |
| 界面/图片/剪贴板/文件/系统/计算/网络其余模块 | 部分未实现 | 当前总计 76 类步骤；完整目录见下文索引及 `reference/feature-matrix.md` | 其余扩展模块的参数、行为、错误分支与编辑 UI |
| C#/JavaScript/Python 代码、依赖管理 | 已测（本地多引擎与 C# 编译缓存） | `src/hostmodules.*`（`ScriptExecute`）支持 PowerShell/Python/Node.js/WSH(JScript/VBScript)/CMD 及 .NET C#（`csc.exe` SHA256 编译缓存、程序集 `/r:` 引用、JSON 变量双向映射、超时强杀与取消），实机运行全部通过 | NuGet 自动包下载与原版内置 Roslyn 编辑器待补 |
| Office/Excel/Adobe/AutoCAD/Rhino/浏览器控制 | 已测（CDP 与 COM/CSV 框架） | `src/hostmodules.*`（`BrowserControl` 基于 Chrome/Edge DevTools Protocol 支持标签页/跳转/JS/Cookie/截图；`OfficeAutomation` 支持 RFC 4180 CSV/TSV 单元格读写与通用 Win32 COM `IDispatch` 宿主调用），本地 CDP 与真实 COM 调用已测 | 宿主专用封装（如 Excel 图表/透视表专用向导、Adobe/Rhino 专用命令集）待按需扩展 |
| 轮盘菜单 | 部分 | `circlemodel.*` / `circlewindow.*` / `circleeditor.*`；内圈8、外圈8/16、全局扩展8，场景覆盖/启停、按住移动hook、松开/重复/按键/滚轮执行、参数/菜单/调试、管理拖动与设置保存回滚已测；Windows原生测试和截图见 `reference/circle-implementation.md` | 真实物理输入、多DPI和原版像素/阈值/键名待核验；完整快速操作、高级鼠标/引导键/长按触发自定义场景未齐 |
| 常用功能（快速操作） | 部分 | `quickactionrunner.*` / `controller.*`；应用操作保留完整参数；指定场景、首动作页、预置搜索词、点击选择式轮盘及 WMI 显示器亮度±5%已接入；`QuickOperationItem.cs:270-349`、`Quicker.il:969911-970102` 为本地版本行为依据；参数标题/提示、场景搜索/轮盘选择、亮度档位和限位有回归 | 其他快速操作、剪贴板内容类型菜单与原版实机输入对照未齐；本机可控显示器亮度尚未执行验证 |
| 鼠标手势 | 部分 | `src/gesturemodel.*`、`src/gesturewindow.*`、`src/gestureeditor.*`、`src/paneltrigger.*`；轨迹归一化/匹配、预置与自绘轨迹、场景继承、提示、直接动作、按键规则、重复触发、配置保存、低级鼠标钩子、引导键+移动、长按后移动和触发键冲突已有实现或测试，见 `tests/gesture_tests.cpp` | 真实物理输入、多 DPI 几何和原版提示/阈值仍需对照；高级规则的完整原版编辑布局、引导键组合和多规则优先级尚未逐项复核 |
| 悬浮动作/悬浮页/文本悬浮窗/触发浮标 | 已测（窗口组件、设置页与主控接入） | `src/floatingwindow.*` + `src/settingswindow.*`（页 9）+ `src/controller.*`；支持动作按钮/文本便签/触发浮标无边框置顶窗、拖动持久化、点击触发、前台进程自动显隐与 JSON 往返，`UiTests::floatingWindowSupportsDragClickProcessFilterAndConfigRoundTrip`、`UiTests::controllerWiresAutomationTriggersFloatingWindowsAndMaintenanceSettings` | 多页网格悬浮页模板与淡入动画待补 |
| 快速截图与录制重放 | 部分 | `StepType::ScreenCapture`、`datamodules.*`、`workflowwindow.cpp`；支持当前屏幕、活动窗口和指定区域截图，保存文件、写入剪贴板、输出保存路径，参数校验/序列化/Windows桌面捕获已测；快速截图编辑支持画笔、矩形、椭圆、箭头、文字、马赛克、撤销、复制和保存；键鼠录制支持低级键鼠钩子、鼠标移动开关、准备时间、自动开始、成功输出与失败策略；重放支持 JSON 和 Quicker `延迟;事件键;事件数据` 文本格式、按键、鼠标、滚轮、水平滚轮、绝对/相对移动、点击、文本输入、取消和速度控制，干净构建 7 项测试通过 | 录制窗口真实键鼠操作、重放到外部窗口、多显示器位置和原版快速截图设置/界面尚未完成实机对照 |
| 动作独立全局快捷键 | 部分 | 编辑器与统一管理页设置/清除、搜索；进程黑白名单（白名单优先）、前台动态注册/注销、状态/冲突重试；等待 Ctrl/Alt/Shift 抬起、切换窗口取消等待；面板右键信息菜单直达；原始动作参数、quicker_in_param、QueryString/JSON 写入变量；每动作最多 64 组，各组独立参数/范围/抬键；添加/移除/草稿合并；注册/保存失败回滚、删除注销、撤销/重做；`reference/action-hotkey.md` | 进程刷新有 50ms 轮询延迟；按 ID/唯一名配置目标、进程拾取、其他入口参数与原版完整界面未齐 |
| 扩展热键/文本指令/双击键/热键联动 | 部分（引擎、设置页和钩子回调已测） | v0.73.0 接入即时、Tab、Enter、Space、正则捕获、动作传参和进程过滤。v0.74.0 加入说明、分组、筛选及批量操作。v0.75.0 加入总开关、默认触发键和进程排除列表。v0.76.0 加入本地规则包、冲突预览和选择导入。v0.77.0 加入全局与单条规则的无修饰单键录入。v0.78.0 加入输入法开启时的退格或 Esc 设置。v0.79.0 加入文本指令双击编辑和管理菜单。v0.80.0 加入发送快捷键。v0.81.0 支持模拟按键 B，已用独立 Win32 输入框验证文本替换、快捷键和焦点切换。v0.82.0 支持选择操作类型，新增键入纯文本、两类粘贴、多步骤输入、常用功能与打开或运行。v0.83.0 支持直接录入发送的按键组合、按标题选动作和按键 B 文件。v0.84.0 支持键鼠控制，录制数据在清除缩写前校验，文本指令与轮盘、手势共用输入执行器。v0.85.0 支持向自有 HTTPS 目录分享、按标题更新和从直链选择导入。v0.86.0 自动事件触发支持进程启动和进程退出，首次采样建立基线，按进程名匹配并接入设置页和调度器。v0.87.0 自动事件触发支持非回环网络接口连接和断开，首次采样建立基线并接入设置页和调度器。v0.88.0 自动事件触发支持 Windows 会话、电源、会话结束、显示设置和用户偏好变化，并通过 Qt 原生事件过滤器与 WTS 会话通知接入。v0.89.0 左键辅助可通过 Ctrl+C 捕获外部窗口的当前文本选区，暂存并延迟恢复原剪贴板，检测到期间发生新的复制后跳过恢复以保留用户内容。v0.90.0 左键辅助按 URL、邮箱、文件路径和普通文本分类，并显示对应的打开、定位、邮件、搜索和翻译入口。 | 待实测各输入法、跨屏鼠标、公网服务、真实 Windows 系统事件和原版布局。托管分享及图文详情页待补 |
| 左键辅助/高级鼠标/内容上下文菜单 | 部分 | `src/paneltrigger.*`、`src/selectionassist.*`、`src/settingswindow.*` 和 `src/controller.cpp`；v0.89.0 捕获外部文本选区并延迟恢复剪贴板，v0.90.0 按 URL、邮箱、文件路径、普通文本显示上下文动作，v0.91.0 扩展 HTML、图片和文件 URL 列表，支持保留格式复制、Bing Visual Search、批量打开和定位。v0.92.0 修正纯 HTML、复制格式和剪贴板捕获/恢复隔离，并接入左键按住时 C/X/V/A/S/D/R/B/Z/I/U、CapsLock 与 X1/X2 操作。v0.93.0 增加自定义规则、按下和长按动作、长按时间、进程覆盖、全局黑名单、启用开关、保留原始按键、右键复制或粘贴、X1/X2 粘贴、设置页规则表格和 `QuickActionRunner` 接入；默认映射、规则路由、黑名单、重复按键、长按、Escape 规范化和暂停清理已通过测试 | 浏览器专用上下文、真实物理输入、多 DPI、图片上传流程和原版菜单布局仍待补齐 |
| 外部启动动作 | 部分 | `externalcommand.*`、`main.cpp`；ID 优先/唯一名称、原始参数、冷热启动与同配置实例转发；JSON 受理/完成回执、返回值、超时继续执行、断连/晚到回调隔离；--debug-action/debugaction: 连续日志调试、可选布尔 debug 字段和旧请求缺省；actionpanel: URI 注册与命令行前缀；v0.94.0 增加 actionpanel://、quicker://、路径式 runaction/ 与 debugaction/、百分号编码动作标识和参数、exesettings、settings 设置页定位与 showmessage 提示消息；兼容解析 quicker: 前缀；-c/-cN 控制台等待；歧义/忙碌/类型/保存错误拒绝；`reference/quicker-starter.md` | 动作库标识、installskin、previewaction 和完整原版接口未齐 |
| 自动运行/定时/事件触发 | 部分（已列触发类型已测） | `src/automationtriggers.*` + `src/settingswindow.*`（页 8）+ `src/controller.*`。已接入启动触发、1s 周期/每日定时、前台窗口激活、剪贴板变更、文件/目录变化监听、进程启动、进程退出、网络连接和网络断开，以及 Windows 会话切换、锁定、解锁、登录、注销、远程或控制台连接变化、电源恢复或睡眠、会话结束、显示设置变化和用户偏好变化。进程规则通过 Windows 进程快照按名称比较前后集合，网络规则通过非回环网络接口地址比较前后在线状态，首次采样只建立基线。系统事件通过 Qt 原生消息过滤器处理，Windows 会话事件使用 `WTSRegisterSessionNotification`。文件监听覆盖缺失父目录、目标文件首次创建/修改/删除/重建和目录子项变化。 | 真实锁屏、睡眠、显示器变化和用户偏好变化仍待实机验证，其他原版事件和界面细节待补 |
| 备份恢复/回收站/导入导出/历史/分享/动作库更新 | 已测（本地维护页与自动归档） | `src/maintenance.*` + `src/settingswindow.*`（页 10）+ `src/controller.*`；支持设置页创建/恢复校验备份、删除动作自动归档回收站并一键恢复/清空、`.apkg.json` 防篡改导入导出及冲突策略，`CoreTests::maintenanceBackupRecycleBinPackagesAndStartupWorkEndToEnd`、`UiTests::controllerWiresAutomationTriggersFloatingWindowsAndMaintenanceSettings` | 云端分享服务与在线动作库服务端待补 |
| 数据同步/推送/WebSocket/手机/仪表盘 | 部分实现 | WebSocket 客户端、服务端验证和下行广播 | 公共证书、上行操作、手机 APP、离线和恢复验证 |
| 完整设置、外观/深色主题、开机启动、更新维护 | 部分 | `settingswindow.*`（共 11 个设置页，含自动化触发、悬浮窗管理、备份与维护）+ `src/maintenance.*`（`StartupManager` 真实 Win32 `HKCU\...\Run` 开关与测试隔离已测）；分类/搜索/滚轮/切页关闭保存、外观与 Windows 11 DWM 背景、保存失败回滚已测 | 皮肤分享/主题、自动在线更新与原版像素对照待补 |

官方手册索引：`reference/manual-index.md`（114 个链接）；开发索引：`reference/help-index.md`（187 个链接）。索引包含导航/教程，不等同于模块计数。未逐项实现的目录均保持未实现，不能以十种步骤支持宣称模块兼容。

## 文件选择模块进度

v1.5.0 支持打开单个、打开多个和保存文件，竖线或 Qt 筛选器、默认扩展名、初始目录及文件名、标题、成功输出、路径与列表双输出和动作取消。旧多选配置保持执行行为，编辑时迁移到新字段。文件未配置成功输出时取消停止，文件夹提供取消后停止选项。输出失败保持原变量，见 reference/file-pickers.md。
v1.6.0 增加已打开文件夹列表，支持 Windows Shell 枚举、去重、无效目录过滤、初始项、直接或双击选择、浏览其他目录及取消，选择前再次校验目录。旧配置默认直接浏览。真实资源管理器路径选择已测，原版默认值、列表布局、Windows 原生对话框人工操作、多 DPI 和参数窗像素对照未执行。

## 选中文件模块进度

v1.7.0 的 GetSelectedFiles 优先读取资源管理器或桌面 Shell 选区，接口不可用时使用可取消的复制捕获，避免旧剪贴板结果。增加路径与名称双列表、首项、数量和自然排序，支持原子输出。真实资源管理器选区读取已测，详见 reference/selected-files.md。
v1.8.0 增加设置选区，支持当前或指定窗口、完整路径、文件名、regex 和 pinyin 规则及数量输出，参数窗按操作切换字段。真实资源管理器多选和清空已测，剩余差异继续记录在 reference/selected-files.md。
v1.9.0 增加第三方复制的路径文本解析。7-Zip 窗口标题中的现有目录在复制前后保持一致时，支持将文件名解析为完整路径，已完成真实多选和剪贴板恢复验证。其他第三方管理器、压缩包内项目、桌面和多标签边界、拼音多音字及原版完整参数窗仍待补齐。

v1.9.0 增加剪贴板占用时的稳定快照、读取、探针写入及恢复有限重试。原生压力测试仍观察到已接受输入偶发未投递，有限复制重试耗尽后可能返回空选区，该问题保留为未解决项。

## 下一批验收

1. 在可操作的本地 Quicker 窗口中采集同 DPI 的面板、设置、场景管理、基础动作编辑器；将文档推断替换为版本实证。
2. 继续补齐基础动作的参数、键盘录制/文本串、脚本编码、图标，整理完整设置窗口；逐项运行真实结果。
3. 扩展已有组合动作设计器：补齐变量与表达式语义、子程序管理、完整模块参数和调试；按开发索引逐项扩展模块。
4. 辅助触发、数据/服务继续纳入总目标，最后进行逐功能和逐窗口审计。



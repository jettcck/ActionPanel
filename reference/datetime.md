# 日期时间变量与获取日期时间

来源：[变量](https://getquicker.net/KC/Help/Doc/variables)、[日期时间的处理](https://getquicker.net/KC/Help/Doc/date-time-process)、[获取日期时间](https://getquicker.net/KC/Help/Doc/gettime)、[插值](https://getquicker.net/KC/Help/Doc/interpolation)。抓取的 HTML 与文本保留在 `../artifacts/date-time-process.*`、`../artifacts/gettime.*`。本地 Quicker 1.45.5.0 日期模块窗口与精确错误/文化规则尚未实测。

0.41.0 新增 `datetime` 变量类型，现有类型数值保持不变，JSON 配置仍为版本 4。默认值可为 ISO 日期、`2019-4-1 12:30:00`、斜线日期、数字天数（可负/小数，按当前时间偏移）或空值（当前时间），也可使用前述 `$=`/`$$` 顺序初始化。默认数字天数只在默认值入口解释，普通赋值和外部参数要求有效日期文本或日期对象，不把数字猜作时间戳。日期值通过 QDateTime 保存，可用于变量赋值、主程序/子程序输入输出、参数写入、当前值查看及调试记录；输出到文本缺省为 `yyyy-MM-dd HH:mm:ss`。

表达式支持 `DateTime.Now`、`UtcNow`、`Today`、`DateTime.Parse(text)` 和 `new DateTime(year,month,day[,hour,minute,second[,millisecond]])`；实例支持 Year/Month/Day/Hour/Minute/Second/Millisecond/DayOfYear/DayOfWeek/Date/TimeOfDay，AddYears/AddMonths/AddDays/AddHours/AddMinutes/AddSeconds/AddMilliseconds、Add/Subtract、ToString、ToUniversalTime/ToLocalTime。周日为 0。日期可比较，日期相减得到时间间隔；TimeSpan.FromDays/Hours/Minutes/Seconds/Milliseconds 可构造间隔，支持 TotalDays/Hours/Minutes/Seconds/Milliseconds 与分量、加减/比较/ToString。日期与间隔可加减。日期范围 1–9999 年，精度为毫秒，禁止异常/非有限增量和错误类型，短路分支不求值。

“获取日期时间”模块包含五种来源：当前时间、文本、Unix 秒、Unix 毫秒、日期变量。可选 UTC；不带时区的文本在 UTC 选中时按 UTC 钟面解释，带显式时区的文本保留其时间点；变量来源保留原变量时区。非 UTC 时间戳以本地钟面距 1970-01-01 的差计算，避开夏令时造成的小时偏移；UTC 时间戳使用标准时间点。时间戳输出秒为整数截断，毫秒保留整数。按月→日→时→分→秒的顺序计算增量，月份整数且按目标月末截断；其他增量可为小数。此计算顺序为当前实现选择，原版需实测。

模块可输出原始日期、文本、Unix 时间戳（秒/毫秒）、年/月/日/时/分/秒、周第几天和年第几天。所有输出先校验后一次写入，任何输出类型失败均保留原上下文。文本输出未选择时不计算其格式。输入来源切换会显示相应文本/变量/解析格式控件，所有参数接入配置、撤销重做、变量引用更新及调试输入记录。

格式化支持常见 .NET 样式字段 y/M/d/H/h/m/s/f/F/t/z/K、引号字面量、反斜线及 % 单字段；f/F 最多七位，超过毫秒精度的位补零。支持标准 d/D/t/T/g/G/f/F/m/M/y/Y/r/R/s/u/U/o/O，文化通过 QLocale 选择。o/O 当前为 ISO 毫秒，缺省文本及部分标准格式使用 Qt/本机文化，与 .NET 的 7 位精度、Kind/Unspecified、历法和文化细节仍有差异。自定义解析支持常见日期字段和最多三位小数秒，带时区请使用 ISO 文本并留空解析格式；不支持 ParseExact、Ticks、任意构造/方法、完整 TimeSpan 及 C# 语法。夏令时边界上的日期加减及 ambiguous/invalid 本地时间仍按 Qt 行为，未验证原版语义。

验证证据见 `../VERIFICATION.md`。专项覆盖闰年/月末、日期格式/类型错误、时区与 UTC、本地时间戳夏令时季节、默认值事务、外部参数写入、日期运算/间隔、短路、日期子程序传值、配置往返、模块多输出事务和编辑器条件字段/撤销重做。完整 1:1 目标继续，以上范围不代表完整 .NET 日期兼容。

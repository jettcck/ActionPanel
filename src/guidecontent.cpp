#include "guidecontent.h"

#include <QDir>

namespace ap {

QVector<GuideSection> configGuideSections()
{
    return {
        {QStringLiteral("quickstart"), QStringLiteral("🚀"), QStringLiteral("30 秒上手")},
        {QStringLiteral("appearance"), QStringLiteral("🎨"), QStringLiteral("外观与场景")},
        {QStringLiteral("workflow"), QStringLiteral("⚡"), QStringLiteral("动作与工作流")},
        {QStringLiteral("triggers"), QStringLiteral("🎯"), QStringLiteral("触发与悬浮窗")},
        {QStringLiteral("storage"), QStringLiteral("💾"), QStringLiteral("本地配置与备份")},
        {QStringLiteral("faq"), QStringLiteral("❓"), QStringLiteral("常见问题")},
    };
}

QString configGuideHtml(const QString& dataFolderPath)
{
    const QString pathDisplay = dataFolderPath.trimmed().isEmpty()
        ? QStringLiteral("%APPDATA%\\ActionPanel\\")
        : QDir::toNativeSeparators(dataFolderPath.trimmed());

    QString html = QString::fromUtf8(R"HTML(
<!DOCTYPE html>
<html>
<head>
<meta charset="utf-8">
<style>
  body {
    font-family: "Microsoft YaHei UI", "Segoe UI", sans-serif;
    font-size: 13px;
    line-height: 1.65;
    color: #1E293B;
    background: #F8FAFF;
    margin: 0;
    padding: 8px 10px 24px 10px;
  }
  .hero {
    background-color: #4F46E5;
    color: #FFFFFF;
    border-radius: 14px;
    padding: 18px 20px;
    margin-bottom: 16px;
  }
  .hero h1 {
    margin: 0 0 6px 0;
    font-size: 20px;
    color: #FFFFFF;
  }
  .hero p {
    margin: 0;
    font-size: 13px;
    color: #E0E7FF;
  }
  .card {
    background: #FFFFFF;
    border: 1px solid #E2E8F0;
    border-radius: 12px;
    padding: 14px 16px;
    margin-bottom: 14px;
  }
  h2 {
    margin: 0 0 10px 0;
    font-size: 16px;
    color: #312E81;
    border-bottom: 2px solid #E0E7FF;
    padding-bottom: 6px;
  }
  h3 {
    margin: 10px 0 4px 0;
    font-size: 13.5px;
    color: #1D4ED8;
  }
  ul, ol {
    margin: 6px 0 8px 0;
    padding-left: 20px;
  }
  li {
    margin-bottom: 4px;
  }
  code {
    background: #EEF2FF;
    color: #3730A3;
    padding: 1px 5px;
    border-radius: 4px;
    font-family: Consolas, "Cascadia Mono", monospace;
    font-size: 12px;
  }
  pre {
    background: #0F172A;
    color: #E2E8F0;
    padding: 10px 12px;
    border-radius: 8px;
    font-family: Consolas, "Cascadia Mono", monospace;
    font-size: 12px;
    white-space: pre-wrap;
    margin: 8px 0;
  }
  .tip {
    background: #ECFDF5;
    border-left: 4px solid #10B981;
    color: #065F46;
    padding: 8px 12px;
    border-radius: 6px;
    margin: 8px 0;
  }
  .warn {
    background: #FFFBEB;
    border-left: 4px solid #F59E0B;
    color: #92400E;
    padding: 8px 12px;
    border-radius: 6px;
    margin: 8px 0;
  }
  table {
    width: 100%;
    border-collapse: collapse;
    margin: 8px 0;
    font-size: 12.5px;
  }
  th {
    background: #EEF2FF;
    color: #312E81;
    text-align: left;
    padding: 7px 8px;
    border: 1px solid #C7D2FE;
  }
  td {
    padding: 6px 8px;
    border: 1px solid #E2E8F0;
    background: #FFFFFF;
  }
  .pill {
    display: inline-block;
    padding: 1px 7px;
    border-radius: 10px;
    font-size: 11px;
    font-weight: bold;
    color: #FFFFFF;
    background: #6366F1;
  }
  .swatch {
    display: inline-block;
    padding: 1px 6px;
    border-radius: 4px;
    font-family: Consolas, monospace;
    font-size: 11.5px;
    border: 1px solid #CBD5E1;
  }
</style>
</head>
<body>

<div class="hero">
  <h1>✨ ActionPanel 使用与配置完全指南</h1>
  <p>纯本地运行 · 无需安装数据库 · 所有配置以轻量 JSON 保存在本机目录，解压即用，随时迁移备份。</p>
</div>

<div class="card">
  <a name="quickstart"></a>
  <h2>🚀 1. 30 秒快速上手</h2>
  <ol>
    <li><b>呼出快捷面板</b>：按下全局快捷键 <code>Ctrl+Shift+Space</code>，或开启「鼠标中键弹出 / 轻按 Ctrl 弹出」（可在<b>设置 → 弹出面板</b>随时调整）。</li>
    <li><b>分区说明</b>：面板上方为 <b>3×4 全局区</b>（任意软件都可见），下方为 <b>4×4 场景区</b>（会随当前前台软件自动切换专属动作页）。</li>
    <li><b>拼音首字母秒搜</b>：呼出面板后点击 <code>⌕</code> 或按 <code>Ctrl+F</code>，支持直接输入中文或拼音首字母（如输入 <code>rbmb</code> 秒搜「日报模板」），按回车或点击即可执行。</li>
    <li><b>拖动与复制动作</b>：直接拖动动作格可交换位置；按住 <code>Ctrl</code> 拖动可快速复制独立副本；选中动作按 <code>Ctrl+C / X / V</code> 可跨窗口、跨场景粘贴。</li>
    <li><b>钉住面板</b>：点击右上角 <code>◇</code> 可将面板钉在屏幕最前，方便连续点击常用工具。</li>
  </ol>
  <div class="tip">💡 <b>新手推荐</b>：在面板任意空白格点右键，可一键创建「启动程序 / 打开网页 / 粘贴常用文本 / 运行脚本 / 组合动作」，马上拥有你的第一个专属效率按钮！</div>
</div>

<div class="card">
  <a name="appearance"></a>
  <h2>🎨 2. 外观配色与多软件场景配置</h2>
  <h3>一、打造你的高颜值活力面板</h3>
  <p>打开 <b>设置 → 外观 → 面板窗口外观</b>，可自由调整按钮尺寸、圆角半径、间距、字号、背景图片以及 Windows 11 毛玻璃效果。以下提供 3 套推荐活力配色（直接复制色值填入即可）：</p>
  <table>
    <tr><th>主题风格</th><th>面板背景</th><th>动作按钮</th><th>工具栏</th><th>悬停高亮</th></tr>
    <tr>
      <td><b>极光靛蓝（活力推荐）</b></td>
      <td><span class="swatch">#EEF2FF</span></td>
      <td><span class="swatch">#FFFFFF</span></td>
      <td><span class="swatch">#E0E7FF</span></td>
      <td><span class="swatch">#C7D2FE</span></td>
    </tr>
    <tr>
      <td><b>薄荷晴空（清爽护眼）</b></td>
      <td><span class="swatch">#ECFEFF</span></td>
      <td><span class="swatch">#FFFFFF</span></td>
      <td><span class="swatch">#CCFBF1</span></td>
      <td><span class="swatch">#99F6E4</span></td>
    </tr>
    <tr>
      <td><b>暗夜玻璃（Win11 毛玻璃）</b></td>
      <td><span class="swatch">#B01E293B</span></td>
      <td><span class="swatch">#C8334155</span></td>
      <td><span class="swatch">#D00F172A</span></td>
      <td><span class="swatch">#906366F1</span></td>
    </tr>
  </table>
  <h3>二、按软件自动切换专属场景</h3>
  <ul>
    <li>点击面板腰栏或底栏打开 <b>场景与动作管理</b>，新建场景并填写目标进程名（例如 <code>code.exe</code>、<code>chrome.exe</code>、<code>wechat.exe</code>，多个进程用分号 <code>;</code> 分隔）。</li>
    <li>切换到对应软件后呼出面板，下方 4×4 区域即自动展示该软件的专属快捷动作。</li>
    <li>点击腰栏 <code>♧</code> 可锁定当前场景，右键 <code>♧</code> 可手动切换任意场景。</li>
  </ul>
</div>

<div class="card">
  <a name="workflow"></a>
<h2>⚡ 3. 动作编辑与 76 类组合工作流</h2>
<p>双击动作或点击「组合动作…」进入三栏工作流设计器，支持 <b>76 类内置模块</b>：</p>
  <table>
    <tr><th>模块分类</th><th>常用能力</th></tr>
    <tr><td><b>基础与流程控制</b></td><td>赋值、如果/否则、每个/重复循环、步骤组、子程序调用、返回/停止、等待</td></tr>
    <tr><td><b>文本、日期与工具</b></td><td>正则提取替换、JSON/列表/词典处理、临时路径（支持退出自动清理）、随机数、人民币大写转换、颜色转换</td></tr>
    <tr><td><b>文件、窗口与系统</b></td><td>文件目录增删改/回收站/目录变更监视、Zip 压缩打包与解压、窗口置顶/透明度/消息发送、系统信息/注册表/主音量、等待剪贴板变化</td></tr>
    <tr><td><b>网络、视觉与识别</b></td><td>HTTP 请求、断点续传下载与上传、WebSocket（支持自动重试）、SMTP 发邮件、离线二维码生成/识别、Windows OCR、多尺度屏幕找图/找色/找字</td></tr>
    <tr><td><b>脚本与宿主自动化</b></td><td>PowerShell / Python / Node.js / WSH / CMD / C#（内置编译缓存）、Chrome/Edge 浏览器 CDP 控制、CSV 与 Office COM 自动化</td></tr>
  </table>
  <h3>变量与表达式速查</h3>
  <ul>
    <li><code>{变量名}</code>：在文本参数中插入变量值（如 <code>你好，{userName}</code>）。</li>
    <li><code>$= 表达式</code>：计算动态表达式（如 <code>$= count + 1</code>、<code>$= Math.Round(price, 2)</code>）。</li>
    <li><code>$$原文</code>：强制按纯文本解析，不替换花括号。</li>
    <li>勾选变量的 <b>持久状态（state）</b> 后，变量值会自动保存到本机并在下次运行恢复；按 <code>F5</code> 可单步调试并生成 HTML 调试报告。</li>
  </ul>
</div>

<div class="card">
  <a name="triggers"></a>
  <h2>🎯 4. 快捷键、轮盘、手势、自动化与悬浮窗</h2>
  <ul>
    <li><b>动作独立快捷键</b>（设置 → 动作快捷键）：每个动作最多绑定 <b>64 组</b>全局快捷键，支持进程黑白名单、等待修饰键抬起及传参（通过 <code>quicker_in_param</code> 读取）。</li>
    <li><b>轮盘菜单</b>（设置 → 轮盘菜单）：按住触发键滑动即可触发内圈 8 格 / 外圈 8~16 格动作，支持按场景自定义。</li>
    <li><b>鼠标手势</b>（设置 → 鼠标手势）：按住触发键绘制轨迹执行动作，支持自定义手势轨迹与进程继承。</li>
    <li><b>自动化触发</b>（设置 → 自动化触发）：
      <ul>
        <li><code>startup</code>：软件启动时自动运行</li>
        <li><code>interval</code> / <code>dailyTime</code>：每隔 N 秒或每天指定时刻（如 <code>09:00</code>）自动运行</li>
        <li><code>windowActivated</code>：切换到指定进程窗口时触发</li>
        <li><code>clipboardChanged</code>：剪贴板内容匹配关键字时自动触发</li>
          <li><code>processStarted</code> / <code>processExited</code>：指定进程启动或退出时触发，首次采样只建立运行进程基线</li>
          <li><code>networkConnected</code> / <code>networkDisconnected</code>：非回环网络接口从离线到在线或从在线到离线时触发，首次采样只建立基线</li>
          <li><code>sessionLock</code> / <code>sessionUnlock</code> / <code>sessionLogon</code> / <code>sessionLogoff</code>：Windows 会话锁定、解锁、登录或注销时触发</li>
          <li><code>sessionRemoteConnect</code> / <code>sessionRemoteDisconnect</code> / <code>sessionConsoleConnect</code> / <code>sessionConsoleDisconnect</code>：远程桌面或控制台会话连接状态变化时触发</li>
          <li><code>sessionSwitch</code>：匹配所有会话切换事件，可用匹配目标筛选事件名称</li>
          <li><code>powerResume</code> / <code>powerSuspend</code>：系统从睡眠恢复或进入睡眠时触发</li>
          <li><code>sessionEnding</code>：Windows 关机、重启或注销开始时触发</li>
          <li><code>displaySettingsChanged</code> / <code>userPreferenceChanged</code>：显示配置或 Windows 用户偏好变化时触发，可用匹配目标筛选详细信息</li>
      </ul>
      编辑表格后点击<b>「保存并生效自动化规则」</b>立即生效。
    </li>
    <li><b>桌面悬浮窗</b>（设置 → 悬浮窗管理）：可新建 <code>actionButton</code>（悬浮按钮）、<code>textNote</code>（桌面便签）、<code>triggerOrb</code>（触发浮标），支持按进程自动显隐、自由拖动并自动记忆位置。</li>
  </ul>
</div>

<div class="card">
  <a name="storage"></a>
  <h2>💾 5. 无数据库本地配置目录、备份与迁移</h2>
  <p>ActionPanel <b>不依赖任何外部数据库或云账号</b>，所有配置均以人类可读的 JSON 存储在本地目录：</p>
  <pre>__DATA_PATH__</pre>
  <table>
    <tr><th>文件 / 目录</th><th>说明</th></tr>
    <tr><td><code>config.json</code></td><td>核心配置：全部动作、步骤、场景、面板外观、热键、轮盘与手势</td></tr>
    <tr><td><code>automation-triggers.json</code></td><td>自动化触发规则与文本指令配置</td></tr>
    <tr><td><code>floating-widgets.json</code></td><td>桌面悬浮窗列表、绑定进程及坐标尺寸</td></tr>
    <tr><td><code>states/</code></td><td>动作持久状态变量与按钮角标（徽标）存储</td></tr>
    <tr><td><code>backups/</code></td><td>一键校验配置备份（恢复时自动生成安全回退副本）</td></tr>
    <tr><td><code>recycle/</code></td><td>动作回收站：删除任意动作会自动归档至此，随时一键还原</td></tr>
  </table>
  <div class="tip">✅ <b>备份与换机指南</b>：打开 <b>设置 → 维护 → 备份与维护</b>，可随时「立即备份当前配置」、一键「恢复所选备份」、从「动作回收站」找回误删动作、导入导出 <code>.apkg.json</code> 动作包分享给同事，或开启 <b>Windows 开机自启动</b>。更换电脑时只需拷贝整个配置目录即可无损迁移！</div>
  <h3>命令行与外部集成</h3>
  <pre>ActionPanel.exe --version
ActionPanel.exe --config "D:\my\config.json" --run-action 动作ID或名称 -c</pre>
</div>

<div class="card">
  <a name="faq"></a>
  <h2>❓ 6. 常见问题与排错</h2>
  <ul>
    <li><b>热键无反应或提示冲突？</b>：检查是否与微信、QQ、输入法或 IDE 快捷键冲突；在「设置 → 动作快捷键」中可查看每条快捷键的实时启用状态与冲突提示，也可设置进程白名单避免全局冲突。</li>
    <li><b>误删了重要动作怎么办？</b>：不用慌！删除的动作会自动进入 <b>设置 → 维护 → 备份与维护 → 动作回收站</b>，选中点击「恢复所选动作」即可回到全局区。</li>
    <li><b>忘记配了哪些悬浮窗或规则？</b>：直接在设置左侧搜索框输入关键词（如 <code>悬浮</code>、<code>备份</code>、<code>手势</code>），支持实时跨分类检索设置页。</li>
    <li><b>如何启用 Win11 毛玻璃效果？</b>：在「设置 → 面板窗口外观」勾选「毛玻璃背景（Windows 11）」，并将面板背景与按钮颜色改为带透明度的 8 位色值（例如 <code>#B0FFFFFF</code>）。</li>
  </ul>
  <div class="warn">⚠️ <b>安全提示</b>：导入他人分享的 <code>.apkg.json</code> 动作包或运行包含 PowerShell / Python / C# 脚本的动作前，建议先在动作编辑器中检查脚本步骤内容。</div>
</div>

</body>
</html>
)HTML");

    html.replace(QStringLiteral("__DATA_PATH__"), pathDisplay.toHtmlEscaped());
    return html;
}

} // namespace ap


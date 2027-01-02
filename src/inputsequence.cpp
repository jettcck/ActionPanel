#include "inputsequence.h"
#include "inputrecord.h"
#include <QApplication>
#include <QClipboard>
#include <QFileInfo>
#include <QImage>
#include <QMimeData>
#include <QRegularExpression>
#include <QTextDocument>
#include <QUrl>
#include <windows.h>
#include <algorithm>
#include <cmath>
#include <memory>

namespace ap {
namespace {
constexpr qsizetype MaximumCommands=262144;

int virtualKey(QString name)
{
    name=name.toUpper();
    static const QHash<QString,int> keys{
        {"BACKSPACE",VK_BACK},{"BS",VK_BACK},{"BKSP",VK_BACK},{"BREAK",VK_CANCEL},
        {"CAPSLOCK",VK_CAPITAL},{"DELETE",VK_DELETE},{"DEL",VK_DELETE},{"DOWN",VK_DOWN},
        {"END",VK_END},{"ENTER",VK_RETURN},{"RETURN",VK_RETURN},{"ESC",VK_ESCAPE},{"ESCAPE",VK_ESCAPE},
        {"HELP",VK_HELP},{"HOME",VK_HOME},{"INSERT",VK_INSERT},{"INS",VK_INSERT},{"LEFT",VK_LEFT},
        {"NUMLOCK",VK_NUMLOCK},{"PGDN",VK_NEXT},{"PAGEDOWN",VK_NEXT},{"PGUP",VK_PRIOR},{"PAGEUP",VK_PRIOR},
        {"PRTSC",VK_SNAPSHOT},{"PRINTSCREEN",VK_SNAPSHOT},{"RIGHT",VK_RIGHT},{"SCROLLLOCK",VK_SCROLL},
        {"TAB",VK_TAB},{"UP",VK_UP},{"ADD",VK_ADD},{"SUBTRACT",VK_SUBTRACT},{"MULTIPLY",VK_MULTIPLY},
        {"DIVIDE",VK_DIVIDE},{"DECIMAL",VK_DECIMAL},{"SPACE",VK_SPACE},{"CTRL",VK_CONTROL},
        {"CONTROL",VK_CONTROL},{"SHIFT",VK_SHIFT},{"ALT",VK_MENU},{"WIN",VK_LWIN},
        {"LSHIFT",VK_LSHIFT},{"RSHIFT",VK_RSHIFT},{"LCTRL",VK_LCONTROL},{"RCTRL",VK_RCONTROL},
        {"LALT",VK_LMENU},{"RALT",VK_RMENU}};
    if(keys.contains(name))return keys.value(name);
    if(name.size()==1&&name[0].isLetterOrNumber()&&name[0].unicode()<128)return name[0].unicode();
    bool valid=false;
    if(name.startsWith('#')){const auto number=name.mid(1).toInt(&valid);return valid&&number>0&&number<255?number:0;}
    if(name.startsWith('F')){const auto number=name.mid(1).toInt(&valid);return valid&&number>=1&&number<=24?VK_F1+number-1:0;}
    if(name.size()==2&&name[0]=='D'&&name[1].isDigit())return name[1].unicode();
    return 0;
}

void appendKey(QVector<InputCommand>& commands,int key,bool release)
{
    InputCommand item;item.type=release?InputCommandType::KeyUp:InputCommandType::KeyDown;item.value=key;commands.append(item);
}

class SendKeysParser {
public:
    explicit SendKeysParser(const QString& text):text_(text){}
    bool compile(QVector<InputCommand>& result,QString& error)
    {
        if(!sequence(false,0)){error=QStringLiteral("模拟按键 B 第 %1 个字符：%2").arg(index_+1).arg(error_);return false;}
        if(commands_.size()>MaximumCommands){error=QStringLiteral("按键数量过多。");return false;}
        result=commands_;error.clear();return true;
    }
private:
    bool fail(const QString& message){error_=message;return false;}
    bool sequence(bool group,int depth)
    {
        if(depth>32)return fail(QStringLiteral("按键分组嵌套超过 32 层。"));
        while(index_<text_.size()){
            if(commands_.size()>MaximumCommands)return fail(QStringLiteral("按键数量过多。"));
            if(text_[index_]==')'){
                if(!group)return fail(QStringLiteral("多余的右括号。"));
                ++index_;return true;
            }
            QVector<int> modifiers;
            while(index_<text_.size()){
                const auto symbol=text_[index_];
                const int key=symbol=='^'?VK_CONTROL:symbol=='+'?VK_SHIFT:symbol=='%'?VK_MENU:0;
                if(!key)break;
                ++index_;
                if(!held_.contains(key)){held_.insert(key);modifiers.append(key);appendKey(commands_,key,false);}
            }
            if(index_>=text_.size()||text_[index_]==')')return fail(QStringLiteral("修饰键后缺少按键。"));
            if(text_[index_]=='('){++index_;if(!sequence(true,depth+1))return false;}
            else if(text_[index_]=='{'){if(!brace())return false;}
            else {
                const auto character=text_[index_++];
                if(character.isHighSurrogate()&&index_<text_.size()&&text_[index_].isLowSurrogate()){
                    QString pair(character);pair+=text_[index_++];commands_.append({InputCommandType::Text,pair});
                }else if(!characterKey(character))return false;
            }
            for(auto it=modifiers.crbegin();it!=modifiers.crend();++it){appendKey(commands_,*it,true);held_.remove(*it);}
        }
        return !group||fail(QStringLiteral("分组缺少右括号。"));
    }
    bool brace()
    {
        QString token;
        if(text_.mid(index_,3)=="{}}"){token="}";index_+=3;}
        else {
            const auto end=text_.indexOf('}',index_+1);
            if(end<0)return fail(QStringLiteral("特殊按键缺少右大括号。"));
            token=text_.mid(index_+1,end-index_-1);index_=end+1;
        }
        int repeat=1;
        const auto split=token.lastIndexOf(' ');
        if(split>=0){bool valid=false;repeat=token.mid(split+1).toInt(&valid);token=token.left(split);
            if(!valid||repeat<0||repeat>100000)return fail(QStringLiteral("重复次数需要 0 到 100000 的整数。"));}
        const auto key=virtualKey(token);
        if(!key&&token.size()!=1)return fail(QStringLiteral("未知按键 %1。").arg(token));
        if(key>=VK_F1+16&&key<=VK_F24)return fail(QStringLiteral("模拟按键 B 支持 F1 到 F16。"));
        const bool digitName=token.size()==2&&token[0].toUpper()=='D'&&token[1].isDigit();
        if(token.size()>1&&(token.startsWith('#')||digitName
           ||key==VK_CONTROL||key==VK_SHIFT||key==VK_MENU||key==VK_LWIN||key==VK_LCONTROL||key==VK_RCONTROL
           ||key==VK_LSHIFT||key==VK_RSHIFT||key==VK_LMENU||key==VK_RMENU))
            return fail(QStringLiteral("模拟按键 B 不支持该特殊按键。"));
        for(int i=0;i<repeat;++i){
            if(commands_.size()>MaximumCommands)return fail(QStringLiteral("按键数量过多。"));
            if(token.size()==1){if(!characterKey(token[0],true))return false;}
            else {appendKey(commands_,key,false);appendKey(commands_,key,true);}
        }
        return true;
    }
    bool characterKey(QChar character,bool literal=false)
    {
        if(!literal&&character=='~'){appendKey(commands_,VK_RETURN,false);appendKey(commands_,VK_RETURN,true);return true;}
        if(!literal&&(character=='['||character==']'||character=='}'))return fail(QStringLiteral("该字符需要使用大括号转义。"));
        const SHORT translated=VkKeyScanW(static_cast<wchar_t>(character.unicode()));
        if(translated==-1){commands_.append({InputCommandType::Text,QString(character)});return true;}
        QVector<int> extra;
        for(const auto pair:{qMakePair(1,VK_SHIFT),qMakePair(2,VK_CONTROL),qMakePair(4,VK_MENU)}){
            if((HIBYTE(translated)&pair.first)&&!held_.contains(pair.second)){extra.append(pair.second);appendKey(commands_,pair.second,false);}
        }
        appendKey(commands_,LOBYTE(translated),false);appendKey(commands_,LOBYTE(translated),true);
        for(auto it=extra.crbegin();it!=extra.crend();++it)appendKey(commands_,*it,true);
        return true;
    }
    const QString& text_;
    qsizetype index_=0;
    QVector<InputCommand> commands_;
    QSet<int> held_;
    QString error_;
};

bool mouseButton(const QString& text,int& button)
{
    static const QStringList names{"left","right","middle","x1","x2"};
    button=static_cast<int>(names.indexOf(text.trimmed().toLower()));return button>=0;
}

bool sendInputs(QVector<INPUT>& inputs,QString& error)
{
    if(inputs.isEmpty())return true;
    const auto sent=SendInput(static_cast<UINT>(inputs.size()),inputs.data(),sizeof(INPUT));
    if(sent==inputs.size())return true;
    if(sent>0){
        auto release=inputs[sent-1];
        if(release.type==INPUT_KEYBOARD&&(release.ki.dwFlags&KEYEVENTF_UNICODE)&&!(release.ki.dwFlags&KEYEVENTF_KEYUP)){
            release.ki.dwFlags|=KEYEVENTF_KEYUP;SendInput(1,&release,sizeof(INPUT));
        }
    }
    error=QStringLiteral("Windows 未接受完整输入（%1/%2）。").arg(sent).arg(inputs.size());return false;
}

INPUT keyInput(int key,bool release)
{
    INPUT input{};input.type=INPUT_KEYBOARD;input.ki.wVk=static_cast<WORD>(key);
    if(release)input.ki.dwFlags|=KEYEVENTF_KEYUP;
    if((key>=VK_PRIOR&&key<=VK_DOWN)||key==VK_INSERT||key==VK_DELETE||key==VK_RCONTROL||key==VK_RMENU
       ||key==VK_LWIN||key==VK_RWIN||key==VK_APPS||key==VK_DIVIDE||key==VK_NUMLOCK||key==VK_SNAPSHOT)
        input.ki.dwFlags|=KEYEVENTF_EXTENDEDKEY;
    return input;
}
INPUT mouseInput(int button,bool release)
{
    static const DWORD down[]{MOUSEEVENTF_LEFTDOWN,MOUSEEVENTF_RIGHTDOWN,MOUSEEVENTF_MIDDLEDOWN,MOUSEEVENTF_XDOWN,MOUSEEVENTF_XDOWN};
    static const DWORD up[]{MOUSEEVENTF_LEFTUP,MOUSEEVENTF_RIGHTUP,MOUSEEVENTF_MIDDLEUP,MOUSEEVENTF_XUP,MOUSEEVENTF_XUP};
    INPUT input{};input.type=INPUT_MOUSE;input.mi.dwFlags=release?up[button]:down[button];
    if(button>=3)input.mi.mouseData=button==3?XBUTTON1:XBUTTON2;
    return input;
}
}

bool compileSendKeys(const QString& source,QVector<InputCommand>& commands,QString& error)
{
    return SendKeysParser(source).compile(commands,error);
}

bool compileKeystroke(const QString& source,QVector<InputCommand>& commands,QString& error)
{
    QString text=source;
    text.replace(QRegularExpression(QStringLiteral(R"(\bD([0-9])\b)")),QStringLiteral("\\1"));
    QVector<QVector<quint16>> chords;
    if(!platform::parseKeys(text,chords,error))return false;
    QVector<InputCommand> result;
    for(const auto& chord:chords){
        for(const auto key:chord)appendKey(result,key,false);
        for(auto it=chord.crbegin();it!=chord.crend();++it)appendKey(result,*it,true);
    }
    commands=result;return true;
}

bool compileInputRecord(const QString& source, QVector<InputCommand>& commands, QString& error)
{
    QVector<InputRecordEvent> events;
    if (!decodeInputRecord(source, events, error)) return false;
    QVector<InputCommand> result;
    QSet<int> keys, buttons;
    static const QVector<int> buttonCodes{VK_LBUTTON, VK_RBUTTON, VK_MBUTTON, VK_XBUTTON1, VK_XBUTTON2};
    bool hasInput = false;
    for (qsizetype i = 0; i < events.size(); ++i) {
        const auto& event = events[i];
        const auto fail = [&](const QString& reason) {
            error = QStringLiteral("录制数据第 %1 条：%2").arg(i + 1).arg(reason);
            return false;
        };
        if (event.delayMs) result.append({InputCommandType::Delay, {}, event.delayMs});
        const auto& kind = event.type;
        if (kind == "delay" || kind == "windowChange") continue;
        if (kind == "textInput") {
            if (event.text.isEmpty()) return fail(QStringLiteral("输入文本为空。"));
            result.append({InputCommandType::Text, event.text});
        } else if (kind == "keyDown" || kind == "keyUp" || kind == "keyPress") {
            if (!event.code || event.code >= 255) return fail(QStringLiteral("无效的虚拟键码。"));
            const int key = int(event.code);
            if (kind != "keyDown" && keys.contains(key) != (kind == "keyUp"))
                return fail(QStringLiteral("按键按下与抬起不匹配。"));
            // A held key can generate repeated key-down messages.
            if (kind != "keyUp") { appendKey(result, key, false); keys.insert(key); }
            if (kind != "keyDown") { appendKey(result, key, true); keys.remove(key); }
        } else {
            const bool button = kind == "mouseDown" || kind == "mouseUp" || kind == "mouseClick";
            const bool wheel = kind == "wheel" || kind == "hWheel";
            if (!button && !wheel && kind != "move" && kind != "moveDelta")
                return fail(QStringLiteral("不支持的事件类型 %1。").arg(kind));
            if (event.x != -99999 && event.y != -99999) {
                if (std::abs(qint64(event.x)) > 1000000 || std::abs(qint64(event.y)) > 1000000)
                    return fail(QStringLiteral("鼠标坐标无效。"));
                result.append({kind == "moveDelta" ? InputCommandType::MouseMove : InputCommandType::MouseMoveTo,
                               {}, 0, double(event.x), double(event.y)});
            } else if (!button && !wheel) continue;
            if (button) {
                const int id = int(buttonCodes.indexOf(int(event.code)));
                if (id < 0 || buttons.contains(id) != (kind == "mouseUp"))
                    return fail(QStringLiteral("鼠标键无效或按下与抬起不匹配。"));
                if (kind != "mouseUp") { result.append({InputCommandType::MouseDown, {}, id}); buttons.insert(id); }
                if (kind != "mouseDown") { result.append({InputCommandType::MouseUp, {}, id}); buttons.remove(id); }
            } else if (wheel) {
                if (!event.data) return fail(QStringLiteral("滚轮增量不能为零。"));
                result.append({kind == "wheel" ? InputCommandType::Wheel : InputCommandType::HorizontalWheel,
                               {}, qint32(event.data)});
            }
        }
        hasInput = true;
        if (result.size() > MaximumCommands) return fail(QStringLiteral("输入步骤数量过多。"));
    }
    if (!hasInput) { error = QStringLiteral("录制数据中没有键鼠操作。"); return false; }
    if (!keys.isEmpty() || !buttons.isEmpty()) {
        error = QStringLiteral("录制数据中有未抬起的键盘键或鼠标键。");
        return false;
    }
    if (result.size() > MaximumCommands) { error = QStringLiteral("输入步骤数量过多。"); return false; }
    commands = std::move(result);
    error.clear();
    return true;
}

bool compileInputScript(const QString& source,QVector<InputCommand>& commands,QString& error)
{
    QString text=source;text.replace(";;","\n");
    QVector<InputCommand> result;
    QSet<int> heldKeys,heldButtons;
    const auto lines=text.split('\n');
    for(qsizetype index=0;index<lines.size();++index){
        auto line=lines[index];if(line.endsWith('\r'))line.chop(1);
        if(line.trimmed().isEmpty()||line.trimmed().startsWith("//"))continue;
        const auto fail=[&](const QString& message){error=QStringLiteral("多步骤输入第 %1 行：%2").arg(index+1).arg(message);return false;};
        if(result.size()>MaximumCommands)return fail(QStringLiteral("输入步骤数量过多。"));
        const auto colon=line.indexOf(':');if(colon<0)return fail(QStringLiteral("需要 命令:参数。"));
        const auto name=line.left(colon).trimmed().toLower();const auto value=line.mid(colon+1);
        InputCommand item;item.text=value;
        if(name=="input"||name=="input2"){
            item.type=InputCommandType::Text;
            if(name=="input2"){
                QString decoded;
                for(qsizetype i=0;i<value.size();++i){
                    if(value[i]!='\\'){decoded+=value[i];continue;}
                    if(++i==value.size())return fail(QStringLiteral("转义字符不完整。"));
                    const auto escape=value[i];
                    if(escape=='n')decoded+='\n';else if(escape=='r')decoded+='\r';else if(escape=='t')decoded+='\t';
                    else if(escape=='\\')decoded+='\\';else return fail(QStringLiteral("未知转义字符。"));
                }
                item.text=decoded;
            }
        }else if(name=="sendkeys"||name=="hotkey"){
            QVector<InputCommand> keys;QString detail;
            if(!(name=="sendkeys"?compileSendKeys(value,keys,detail):compileKeystroke(value,keys,detail)))return fail(detail);
            for(const auto& key:keys)if(heldKeys.contains(key.value))return fail(QStringLiteral("快捷输入与已按住的按键冲突。"));
            result+=keys;continue;
        }else if(name=="delay"){
            bool valid=false;item.value=value.trimmed().toInt(&valid);item.type=InputCommandType::Delay;
            if(!valid||item.value<0||item.value>600000)return fail(QStringLiteral("等待时间需要 0 到 600000 毫秒。"));
        }else if(name=="paste")item.type=InputCommandType::PasteText;
        else if(name=="pastefile")item.type=InputCommandType::PasteFiles;
        else if(name=="pasteimage")item.type=InputCommandType::PasteImage;
        else if(name=="keydown"||name=="keyup"||name=="keypress"){
            item.value=virtualKey(value.trimmed());if(!item.value)return fail(QStringLiteral("按键名称无效。"));
            const bool release=name=="keyup";
            if(heldKeys.contains(item.value)!=release)return fail(QStringLiteral("按键按下/抬起必须配对。"));
            item.type=release?InputCommandType::KeyUp:InputCommandType::KeyDown;
            if(name=="keypress"){result.append(item);item.type=InputCommandType::KeyUp;}
            else if(release)heldKeys.remove(item.value);else heldKeys.insert(item.value);
        }else if(name=="moveto"||name=="move"){
            const auto coordinates=value.split(',');if(coordinates.size()!=2)return fail(QStringLiteral("鼠标坐标需要 x,y。"));
            auto x=coordinates[0].trimmed(),y=coordinates[1].trimmed();
            item.percentX=x.endsWith('%');item.percentY=y.endsWith('%');
            if(item.percentX)x.chop(1);if(item.percentY)y.chop(1);
            bool validX=false,validY=false;item.x=x.toDouble(&validX);item.y=y.toDouble(&validY);
            if(!validX||!validY||!std::isfinite(item.x)||!std::isfinite(item.y)||std::abs(item.x)>1000000||std::abs(item.y)>1000000
               ||(name=="move"&&(item.percentX||item.percentY)))return fail(QStringLiteral("鼠标坐标无效。"));
            item.type=name=="move"?InputCommandType::MouseMove:InputCommandType::MouseMoveTo;
        }else if(name=="click"||name=="dbclick"||name=="down"||name=="up"){
            if(!mouseButton(value,item.value))return fail(QStringLiteral("鼠标键名称无效。"));
            const bool release=name=="up";
            if(heldButtons.contains(item.value)!=release)return fail(QStringLiteral("鼠标按下/抬起必须配对。"));
            item.type=release?InputCommandType::MouseUp:InputCommandType::MouseDown;
            if(name=="click"||name=="dbclick"){
                for(int count=0;count<(name=="dbclick"?2:1);++count){
                    item.type=InputCommandType::MouseDown;result.append(item);item.type=InputCommandType::MouseUp;result.append(item);
                }
                continue;
            }
            if(release)heldButtons.remove(item.value);else heldButtons.insert(item.value);
        }else if(name=="wheel"||name=="wheeldelta"||name=="hwheel"||name=="hwheeldelta"){
            bool valid=false;const auto delta=value.trimmed().toInt(&valid);
            if(!valid||std::abs(static_cast<qint64>(delta))>1000000)return fail(QStringLiteral("滚轮数值无效。"));
            item.value=delta*(name.endsWith("delta")?1:WHEEL_DELTA);
            item.type=name.startsWith('h')?InputCommandType::HorizontalWheel:InputCommandType::Wheel;
        }else return fail(QStringLiteral("未知命令 %1。").arg(name));
        result.append(item);
        if(result.size()>MaximumCommands)return fail(QStringLiteral("输入步骤数量过多。"));
    }
    if(result.size()>MaximumCommands){error=QStringLiteral("输入步骤数量过多。");return false;}
    if(!heldKeys.isEmpty()||!heldButtons.isEmpty()){error=QStringLiteral("多步骤输入包含尚未抬起的按键或鼠标键。");return false;}
    commands=result;error.clear();return true;
}

QVector<InputCommand> textInputCommands(const QString& text,bool paste,bool appendEnter)
{
    QVector<InputCommand> result;
    if(!paste)result.append({InputCommandType::Text,text});
    else result.append({text.isEmpty()?InputCommandType::PasteClipboard:InputCommandType::PasteText,text});
    if(appendEnter){
        result.append({InputCommandType::KeyDown,{},VK_RETURN});
        result.append({InputCommandType::KeyUp,{},VK_RETURN});
    }
    return result;
}

InputSequence::InputSequence(QObject* parent):QObject(parent)
{
    timer_.setSingleShot(true);timer_.setTimerType(Qt::PreciseTimer);
    connect(&timer_,&QTimer::timeout,this,&InputSequence::next);
}
InputSequence::~InputSequence(){timer_.stop();releaseHeldInputs();}

bool InputSequence::start(QVector<InputCommand> commands, platform::Window target, QString& error,
                          platform::Window requiredFocus)
{
    if(busy_){error=QStringLiteral("已有输入序列正在运行。");return false;}
    if (requiredFocus) {
        if (!platform::isForeground(target) || platform::focusedControl(target) != requiredFocus) {
            error = QStringLiteral("目标输入框已变化，输入已停止。");
            return false;
        }
    } else if (!platform::restoreWindow(target)) {
        error = QStringLiteral("未找到可恢复的目标窗口。");
        return false;
    }
    requiredFocus_ = requiredFocus;
    commands_=std::move(commands);index_=0;target_=target;busy_=true;preparing_=true;readyWait_.restart();timer_.start(80);error.clear();return true;
}
void InputSequence::cancel(){if(busy_)finish(false,QStringLiteral("输入已取消。"));}
void InputSequence::releaseHeldInputs()
{
    QVector<INPUT> release;
    for(const auto key:heldKeys_)release.append(keyInput(key,true));
    for(const auto button:heldButtons_)release.append(mouseInput(button,true));
    QString error;sendInputs(release,error);heldKeys_.clear();heldButtons_.clear();
}
void InputSequence::finish(bool success,const QString& message)
{
    timer_.stop();releaseHeldInputs();commands_.clear();busy_=false;emit finished(success,message);
}
void InputSequence::next()
{
    if(!busy_)return;
    if (!platform::isForeground(target_) || (requiredFocus_ && platform::focusedControl(target_) != requiredFocus_)) {
        finish(false, QStringLiteral("目标窗口焦点已变化，输入已停止。"));
        return;
    }
    if(preparing_){
        if(!platform::modifiersReleased()){
            if(readyWait_.elapsed()>2000){finish(false,QStringLiteral("等待修饰键松开超时。"));return;}
            timer_.start(25);return;
        }
        preparing_=false;
    }
    if(index_>=commands_.size()){finish(true,QStringLiteral("快速操作已完成。"));return;}
    auto& command=commands_[index_];
    if(command.type==InputCommandType::Delay){++index_;timer_.start(command.value);return;}
    // Limit each Unicode batch so cancellation and focus changes remain observable.
    if(command.type==InputCommandType::Text&&command.text.size()>64){
        auto chunk=command;qsizetype length=64;
        if(command.text[length-1].isHighSurrogate()||command.text[length-1]=='\r')--length;
        chunk.text=command.text.left(length);QString error;
        if(!execute(chunk,error)){finish(false,error);return;}
        command.text.remove(0,length);timer_.start(0);return;
    }
    QString error;if(!execute(command,error)){finish(false,error);return;}
    ++index_;timer_.start(command.type==InputCommandType::PasteText||command.type==InputCommandType::PasteHtml
        ||command.type==InputCommandType::PasteFiles||command.type==InputCommandType::PasteImage
        ||command.type==InputCommandType::PasteClipboard?80:0);
}

bool InputSequence::execute(const InputCommand& command,QString& error)
{
    QVector<INPUT> inputs;
    switch(command.type){
    case InputCommandType::Text:
        for(qsizetype i=0;i<command.text.size();++i){
            const auto character=command.text[i];
            if(character=='\r'&&i+1<command.text.size()&&command.text[i+1]=='\n')continue;
            if(character=='\n'||character=='\r'||character=='\t'){
                const int key=character=='\t'?VK_TAB:VK_RETURN;inputs.append(keyInput(key,false));inputs.append(keyInput(key,true));continue;
            }
            INPUT down{};down.type=INPUT_KEYBOARD;down.ki.wScan=character.unicode();down.ki.dwFlags=KEYEVENTF_UNICODE;
            inputs.append(down);down.ki.dwFlags|=KEYEVENTF_KEYUP;inputs.append(down);
        }
        break;
    case InputCommandType::KeyDown: heldKeys_.insert(command.value);inputs.append(keyInput(command.value,false));break;
    case InputCommandType::KeyUp: inputs.append(keyInput(command.value,true));break;
    case InputCommandType::MouseDown: heldButtons_.insert(command.value);inputs.append(mouseInput(command.value,false));break;
    case InputCommandType::MouseUp: inputs.append(mouseInput(command.value,true));break;
    case InputCommandType::MouseMoveTo:
    case InputCommandType::MouseMove:{
        POINT point{};if(command.type==InputCommandType::MouseMove&&!GetCursorPos(&point)){error=QStringLiteral("读取鼠标坐标失败。");return false;}
        const auto x=point.x+(command.percentX?command.x*(GetSystemMetrics(SM_CXSCREEN)-1)/100:command.x);
        const auto y=point.y+(command.percentY?command.y*(GetSystemMetrics(SM_CYSCREEN)-1)/100:command.y);
        if(!SetCursorPos(qRound(x),qRound(y))){error=QStringLiteral("移动鼠标失败。");return false;}return true;
    }
    case InputCommandType::Wheel:
    case InputCommandType::HorizontalWheel:{
        INPUT input{};input.type=INPUT_MOUSE;input.mi.dwFlags=command.type==InputCommandType::Wheel?MOUSEEVENTF_WHEEL:MOUSEEVENTF_HWHEEL;
        input.mi.mouseData=static_cast<DWORD>(command.value);inputs.append(input);break;
    }
    case InputCommandType::PasteClipboard:
        if(!heldKeys_.isEmpty()){error=QStringLiteral("粘贴前需要抬起已按住的按键。");return false;}
        return platform::paste(target_,error);
    case InputCommandType::PasteText:
    case InputCommandType::PasteHtml:
    case InputCommandType::PasteFiles:
    case InputCommandType::PasteImage:{
        if(!heldKeys_.isEmpty()){error=QStringLiteral("粘贴前需要抬起已按住的按键。");return false;}
        auto mime=std::make_unique<QMimeData>();
        if(command.type==InputCommandType::PasteText)mime->setText(command.text);
        if(command.type==InputCommandType::PasteHtml){QTextDocument document;document.setHtml(command.text);mime->setText(document.toPlainText());mime->setHtml(command.text);}
        if(command.type==InputCommandType::PasteFiles){
            QList<QUrl> files;
            for(const auto& path:command.text.split(';',Qt::SkipEmptyParts)){
                if(!QFileInfo::exists(path.trimmed())){error=QStringLiteral("粘贴文件不存在：%1").arg(path);return false;}
                files.append(QUrl::fromLocalFile(QFileInfo(path.trimmed()).absoluteFilePath()));
            }
            if(files.isEmpty()){error=QStringLiteral("粘贴文件列表为空。");return false;}mime->setUrls(files);
        }
        if(command.type==InputCommandType::PasteImage){
            QImage image(command.text);if(image.isNull()){error=QStringLiteral("读取粘贴图片失败。");return false;}mime->setImageData(image);
        }
        QApplication::clipboard()->setMimeData(mime.release());
        const auto* actual=QApplication::clipboard()->mimeData();
        if(!actual||(command.type==InputCommandType::PasteHtml&&!actual->hasHtml())
           ||(command.type==InputCommandType::PasteText&&actual->text()!=command.text)
           ||(command.type==InputCommandType::PasteFiles&&!actual->hasUrls())
           ||(command.type==InputCommandType::PasteImage&&!actual->hasImage())){error=QStringLiteral("剪贴板写入失败。");return false;}
        return platform::paste(target_,error);
    }
    case InputCommandType::Delay:return true;
    }
    const bool success=sendInputs(inputs,error);
    if(success){
        if(command.type==InputCommandType::KeyUp)heldKeys_.remove(command.value);
        if(command.type==InputCommandType::MouseUp)heldButtons_.remove(command.value);
    }
    return success;
}
}

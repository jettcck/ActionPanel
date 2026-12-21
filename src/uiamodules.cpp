#include "uiamodules.h"
#include <QCheckBox>
#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QSpinBox>
#include <QVBoxLayout>
#include <QVariantList>
#include <QVariantMap>

#include <windows.h>
#include <oleauto.h>
#include <uiautomation.h>
#include <combaseapi.h>

namespace ap {

namespace {

struct ComScope {
    bool init = false;
    ComScope() {
        const HRESULT hr = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
        init = SUCCEEDED(hr);
    }
    ~ComScope() {
        if (init) CoUninitialize();
    }
};

struct UiaRelease {
    template <typename T>
    void operator()(T* p) const { if (p) p->Release(); }
};
template <typename T>
using ComPtr = std::unique_ptr<T, UiaRelease>;

QString bstrToQString(BSTR b)
{
    if (!b) return {};
    return QString::fromWCharArray(b, static_cast<int>(SysStringLen(b)));
}

QString getElementName(IUIAutomationElement* el)
{
    BSTR name = nullptr;
    if (SUCCEEDED(el->get_CurrentName(&name)) && name) {
        const QString s = bstrToQString(name);
        SysFreeString(name);
        return s;
    }
    return {};
}

QString getElementAutomationId(IUIAutomationElement* el)
{
    BSTR aid = nullptr;
    if (SUCCEEDED(el->get_CurrentAutomationId(&aid)) && aid) {
        const QString s = bstrToQString(aid);
        SysFreeString(aid);
        return s;
    }
    return {};
}

QString getElementValue(IUIAutomationElement* el)
{
    IUIAutomationValuePattern* vp = nullptr;
    if (SUCCEEDED(el->GetCurrentPatternAs(UIA_ValuePatternId, IID_IUIAutomationValuePattern, reinterpret_cast<void**>(&vp))) && vp) {
        ComPtr<IUIAutomationValuePattern> guard(vp);
        BSTR val = nullptr;
        if (SUCCEEDED(vp->get_CurrentValue(&val)) && val) {
            const QString s = bstrToQString(val);
            SysFreeString(val);
            return s;
        }
    }
    return getElementName(el);
}

ComPtr<IUIAutomation> createUia()
{
    IUIAutomation* uia = nullptr;
    if (FAILED(CoCreateInstance(CLSID_CUIAutomation, nullptr, CLSCTX_INPROC_SERVER,
                                IID_IUIAutomation, reinterpret_cast<void**>(&uia))) || !uia)
        return {};
    return ComPtr<IUIAutomation>(uia);
}

ComPtr<IUIAutomationElement> findElement(IUIAutomation* uia, IUIAutomationElement* root,
                                         const QString& matchName, const QString& matchAutoId)
{
    IUIAutomationCondition* cond = nullptr;
    if (!matchAutoId.isEmpty()) {
        VARIANT v; VariantInit(&v); v.vt = VT_BSTR;
        v.bstrVal = SysAllocString(reinterpret_cast<const wchar_t*>(matchAutoId.utf16()));
        uia->CreatePropertyCondition(UIA_AutomationIdPropertyId, v, &cond);
        VariantClear(&v);
    } else if (!matchName.isEmpty()) {
        VARIANT v; VariantInit(&v); v.vt = VT_BSTR;
        v.bstrVal = SysAllocString(reinterpret_cast<const wchar_t*>(matchName.utf16()));
        uia->CreatePropertyCondition(UIA_NamePropertyId, v, &cond);
        VariantClear(&v);
    } else {
        uia->CreateTrueCondition(&cond);
    }
    if (!cond) return {};
    ComPtr<IUIAutomationCondition> condGuard(cond);
    IUIAutomationElement* found = nullptr;
    if (FAILED(root->FindFirst(TreeScope_Descendants, cond, &found)) || !found)
        return {};
    return ComPtr<IUIAutomationElement>(found);
}

struct ModuleOp {
    const Step& step;
    ExecutionContext& context;
    QString& error;
    bool ok = true;

    QString raw(const QString& key) const {
        const auto defaults = uiAutomationModuleDefaults(step.type);
        return step.parameters.value(key, defaults.value(key));
    }
    QString text(const QString& key) {
        if (!ok) return {};
        QVariant val;
        if (!context.resolve(raw(key), val, error)) { ok = false; return {}; }
        return ExecutionContext::text(val);
    }
    bool commitOutputs(const QVariantMap& outputs) {
        auto next = context;
        for (auto it = outputs.cbegin(); it != outputs.cend(); ++it) {
            const auto target = raw(it.key());
            if (!target.isEmpty() && !next.assign(target, it.value(), error))
                return false;
        }
        context = std::move(next);
        return true;
    }
    bool fail(const QString& msg) { error = msg; return false; }
    bool failOrRecover(const QString& msg, bool stopIfFail, const QVariantMap& extra = {}) {
        if (stopIfFail) return fail(msg);
        auto out = extra;
        out.insert(QStringLiteral("isSuccess"), false);
        auto next = context;
        for (auto it = out.cbegin(); it != out.cend(); ++it) {
            const auto target = raw(it.key());
            if (!target.isEmpty() && !next.assign(target, it.value(), error))
                return false;
        }
        context = std::move(next);
        error.clear();
        return true;
    }
};

} // namespace

QString queryBrowserUrlViaUia(quintptr hwnd)
{
    if (!hwnd) return {};
    ComScope com;
    auto uia = createUia();
    if (!uia) return {};
    IUIAutomationElement* rawRoot = nullptr;
    if (FAILED(uia->ElementFromHandle(reinterpret_cast<HWND>(hwnd), &rawRoot)) || !rawRoot)
        return {};
    ComPtr<IUIAutomationElement> root(rawRoot);

    VARIANT v; VariantInit(&v); v.vt = VT_I4; v.lVal = UIA_EditControlTypeId;
    IUIAutomationCondition* editCond = nullptr;
    if (FAILED(uia->CreatePropertyCondition(UIA_ControlTypePropertyId, v, &editCond)) || !editCond)
        return {};
    ComPtr<IUIAutomationCondition> condGuard(editCond);

    IUIAutomationElementArray* arr = nullptr;
    if (FAILED(root->FindAll(TreeScope_Descendants, editCond, &arr)) || !arr)
        return {};
    ComPtr<IUIAutomationElementArray> arrGuard(arr);

    int len = 0;
    arr->get_Length(&len);
    const int limit = std::min(len, 12);
    for (int i = 0; i < limit; ++i) {
        IUIAutomationElement* el = nullptr;
        if (FAILED(arr->GetElement(i, &el)) || !el) continue;
        ComPtr<IUIAutomationElement> elGuard(el);
        const QString val = getElementValue(el).trimmed();
        if (val.contains(QLatin1Char('.')) && !val.contains(QLatin1Char(' '))
            && (val.startsWith(QStringLiteral("http://"), Qt::CaseInsensitive)
                || val.startsWith(QStringLiteral("https://"), Qt::CaseInsensitive)
                || val.contains(QLatin1Char('/')))) {
            return val;
        }
    }
    return {};
}

bool isUiAutomationModule(StepType type)
{
    return type == StepType::UiAutomation || type == StepType::CustomForm;
}

QMap<QString, QString> uiAutomationModuleDefaults(StepType type)
{
    if (type == StepType::UiAutomation) {
        return {
            {"operation", "find"}, // find | click | setValue | getValue | listChildren
            {"targetHwnd", ""},
            {"elementName", ""},
            {"automationId", ""},
            {"value", ""},
            {"stopIfFail", "true"},
            {"result", ""},
            {"listResult", ""},
            {"x", ""},
            {"y", ""},
            {"isSuccess", ""}
        };
    }
    if (type == StepType::CustomForm) {
        return {
            {"title", "请输入参数"},
            {"description", ""},
            {"fieldsJson", R"([{"name":"input","label":"内容","type":"text","default":""}])"},
            {"headlessDefaults", "false"}, // when true (or automated tests), returns defaults without modal dialog
            {"stopIfFail", "true"},
            {"dictResult", ""},
            {"result", ""},
            {"isSuccess", ""}
        };
    }
    return {};
}

QVector<ModuleField> uiAutomationModuleFields(StepType type)
{
    auto mkField = [](const QString& key, const QString& label, ModuleFieldKind kind = ModuleFieldKind::Text,
                      const QString& def = {}, bool req = false, const QVector<QPair<QString, QString>>& choices = {}) {
        ModuleField f;
        f.key = key; f.label = label; f.kind = kind; f.initial = def; f.required = req; f.choices = choices;
        return f;
    };
    if (type == StepType::UiAutomation) {
        return {
            mkField("operation", QStringLiteral("操作类型"), ModuleFieldKind::Choice, "find", true, {
                {QStringLiteral("查找控件坐标"), "find"},
                {QStringLiteral("点击控件 (Invoke)"), "click"},
                {QStringLiteral("读取控件文本/值"), "getValue"},
                {QStringLiteral("写入控件值"), "setValue"},
                {QStringLiteral("枚举子控件"), "listChildren"}
            }),
            mkField("targetHwnd", QStringLiteral("目标窗口句柄（留空取前台）")),
            mkField("elementName", QStringLiteral("控件名称 (Name)")),
            mkField("automationId", QStringLiteral("控件 ID (AutomationId)")),
            mkField("value", QStringLiteral("写入的值")),
            mkField("stopIfFail", QStringLiteral("失败后停止"), ModuleFieldKind::Boolean, "true"),
            mkField("result", QStringLiteral("结果文本"), ModuleFieldKind::Output),
            mkField("listResult", QStringLiteral("子控件列表"), ModuleFieldKind::Output),
            mkField("x", QStringLiteral("中心 X"), ModuleFieldKind::Output),
            mkField("y", QStringLiteral("中心 Y"), ModuleFieldKind::Output),
            mkField("isSuccess", QStringLiteral("是否成功"), ModuleFieldKind::Output)
        };
    }
    if (type == StepType::CustomForm) {
        return {
            mkField("title", QStringLiteral("窗口标题"), ModuleFieldKind::Text, QStringLiteral("请输入参数")),
            mkField("description", QStringLiteral("说明文字")),
            mkField("fieldsJson", QStringLiteral("字段定义 JSON"), ModuleFieldKind::Multiline,
                    R"([{"name":"input","label":"内容","type":"text","default":""}])", true),
            mkField("headlessDefaults", QStringLiteral("静默返回默认值（测试用）"), ModuleFieldKind::Boolean, "false"),
            mkField("stopIfFail", QStringLiteral("取消时停止"), ModuleFieldKind::Boolean, "true"),
            mkField("dictResult", QStringLiteral("输出词典变量"), ModuleFieldKind::Output),
            mkField("result", QStringLiteral("输出 JSON 文本"), ModuleFieldKind::Output),
            mkField("isSuccess", QStringLiteral("是否确认"), ModuleFieldKind::Output)
        };
    }
    return {};
}

QString validateUiAutomationModule(const Step& step)
{
    if (step.type == StepType::UiAutomation) {
        const auto op = step.parameters.value(QStringLiteral("operation"), QStringLiteral("find"));
        static const QStringList valid{"find", "click", "setValue", "getValue", "listChildren"};
        if (!valid.contains(op))
            return QStringLiteral("UI Automation 不支持的操作：%1").arg(op);
        return {};
    }
    if (step.type == StepType::CustomForm) {
        if (step.parameters.value(QStringLiteral("fieldsJson")).trimmed().isEmpty())
            return QStringLiteral("自定义表单字段定义（fieldsJson）不能为空。");
        return {};
    }
    return {};
}

QStringList uiAutomationModuleOutputKeys(StepType type)
{
    if (type == StepType::UiAutomation)
        return {"result", "listResult", "x", "y", "isSuccess"};
    if (type == StepType::CustomForm)
        return {"dictResult", "result", "isSuccess"};
    return {};
}

bool executeUiAutomationModule(const Step& step, ExecutionContext& context, QString& error, const ModuleServices& services)
{
    ModuleOp op{step, context, error};
    const bool stopIfFail = op.raw(QStringLiteral("stopIfFail")) != QStringLiteral("false");

    // 1. UiAutomation
    if (step.type == StepType::UiAutomation) {
        const QString method = op.raw(QStringLiteral("operation"));
        const QString hwndStr = op.text(QStringLiteral("targetHwnd")).trimmed();
        const QString elName = op.text(QStringLiteral("elementName")).trimmed();
        const QString autoId = op.text(QStringLiteral("automationId")).trimmed();
        const QString valToSet = op.text(QStringLiteral("value"));
        if (!op.ok) return false;

        HWND hwnd = nullptr;
        if (!hwndStr.isEmpty()) {
            bool numOk = false;
            const qulonglong raw = hwndStr.toULongLong(&numOk, 0);
            if (numOk && raw != 0) hwnd = reinterpret_cast<HWND>(static_cast<quintptr>(raw));
        }
        if (!hwnd && services.targetWindow)
            hwnd = reinterpret_cast<HWND>(services.targetWindow);
        if (!hwnd)
            hwnd = GetForegroundWindow();
        if (!hwnd || !IsWindow(hwnd))
            return op.failOrRecover(QStringLiteral("未找到有效的目标窗口句柄。"), stopIfFail);

        ComScope com;
        auto uia = createUia();
        if (!uia)
            return op.failOrRecover(QStringLiteral("初始化 Windows UI Automation 失败。"), stopIfFail);

        IUIAutomationElement* rawRoot = nullptr;
        if (FAILED(uia->ElementFromHandle(hwnd, &rawRoot)) || !rawRoot)
            return op.failOrRecover(QStringLiteral("无法获取目标窗口的 UIA 根节点。"), stopIfFail);
        ComPtr<IUIAutomationElement> root(rawRoot);

        if (method == QStringLiteral("listChildren")) {
            IUIAutomationCondition* trueCond = nullptr;
            uia->CreateTrueCondition(&trueCond);
            ComPtr<IUIAutomationCondition> condGuard(trueCond);
            IUIAutomationElementArray* arr = nullptr;
            if (FAILED(root->FindAll(TreeScope_Children, trueCond, &arr)) || !arr)
                return op.failOrRecover(QStringLiteral("枚举子控件失败。"), stopIfFail);
            ComPtr<IUIAutomationElementArray> arrGuard(arr);
            int len = 0;
            arr->get_Length(&len);
            QVariantList items;
            for (int i = 0; i < std::min(len, 100); ++i) {
                IUIAutomationElement* child = nullptr;
                if (FAILED(arr->GetElement(i, &child)) || !child) continue;
                ComPtr<IUIAutomationElement> cg(child);
                const QString n = getElementName(child);
                const QString a = getElementAutomationId(child);
                if (!n.isEmpty() || !a.isEmpty())
                    items.append(n.isEmpty() ? a : n);
            }
            return op.commitOutputs({
                {"result", QString::number(items.size())},
                {"listResult", items},
                {"isSuccess", true}
            });
        }

        auto target = findElement(uia.get(), root.get(), elName, autoId);
        if (!target)
            return op.failOrRecover(QStringLiteral("未找到匹配的 UI 控件：%1").arg(elName.isEmpty() ? autoId : elName), stopIfFail);

        RECT rect{};
        target->get_CurrentBoundingRectangle(&rect);
        const int cx = static_cast<int>((rect.left + rect.right) / 2);
        const int cy = static_cast<int>((rect.top + rect.bottom) / 2);

        if (method == QStringLiteral("find")) {
            return op.commitOutputs({
                {"result", getElementName(target.get())},
                {"x", cx},
                {"y", cy},
                {"isSuccess", true}
            });
        }
        if (method == QStringLiteral("getValue")) {
            return op.commitOutputs({
                {"result", getElementValue(target.get())},
                {"x", cx},
                {"y", cy},
                {"isSuccess", true}
            });
        }
        if (method == QStringLiteral("click")) {
            IUIAutomationInvokePattern* inv = nullptr;
            if (SUCCEEDED(target->GetCurrentPatternAs(UIA_InvokePatternId, IID_IUIAutomationInvokePattern, reinterpret_cast<void**>(&inv))) && inv) {
                ComPtr<IUIAutomationInvokePattern> g(inv);
                inv->Invoke();
            } else {
                target->SetFocus();
            }
            return op.commitOutputs({
                {"result", getElementName(target.get())},
                {"x", cx},
                {"y", cy},
                {"isSuccess", true}
            });
        }
        if (method == QStringLiteral("setValue")) {
            IUIAutomationValuePattern* vp = nullptr;
            if (FAILED(target->GetCurrentPatternAs(UIA_ValuePatternId, IID_IUIAutomationValuePattern, reinterpret_cast<void**>(&vp))) || !vp)
                return op.failOrRecover(QStringLiteral("该控件不支持 ValuePattern 写入。"), stopIfFail);
            ComPtr<IUIAutomationValuePattern> g(vp);
            BSTR b = SysAllocString(reinterpret_cast<const wchar_t*>(valToSet.utf16()));
            const HRESULT hr = vp->SetValue(b);
            SysFreeString(b);
            if (FAILED(hr))
                return op.failOrRecover(QStringLiteral("写入控件值失败。"), stopIfFail);
            return op.commitOutputs({
                {"result", valToSet},
                {"x", cx},
                {"y", cy},
                {"isSuccess", true}
            });
        }
        return op.failOrRecover(QStringLiteral("不支持的 UIA 操作：%1").arg(method), stopIfFail);
    }

    // 2. CustomForm
    if (step.type == StepType::CustomForm) {
        const QString title = op.text(QStringLiteral("title"));
        const QString desc = op.text(QStringLiteral("description"));
        const QString fieldsJson = op.text(QStringLiteral("fieldsJson"));
        const bool headlessDefaults = op.raw(QStringLiteral("headlessDefaults")) == QStringLiteral("true");
        if (!op.ok) return false;

        QJsonParseError pe;
        const QJsonDocument doc = QJsonDocument::fromJson(fieldsJson.toUtf8(), &pe);
        if (pe.error != QJsonParseError::NoError || !doc.isArray())
            return op.failOrRecover(QStringLiteral("表单字段 JSON 解析失败：%1").arg(pe.errorString()), stopIfFail);

        const QJsonArray arr = doc.array();
        QVariantMap values;
        if (headlessDefaults) {
            for (const auto& item : arr) {
                const auto f = item.toObject();
                const QString name = f.value(QStringLiteral("name")).toString();
                if (name.isEmpty()) continue;
                const QString type = f.value(QStringLiteral("type")).toString(QStringLiteral("text"));
                if (type == QStringLiteral("checkbox"))
                    values.insert(name, f.value(QStringLiteral("default")).toBool(false));
                else if (type == QStringLiteral("number"))
                    values.insert(name, f.value(QStringLiteral("default")).toInt(0));
                else
                    values.insert(name, f.value(QStringLiteral("default")).toString());
            }
            const QString jsonStr = QString::fromUtf8(QJsonDocument::fromVariant(values).toJson(QJsonDocument::Compact));
            return op.commitOutputs({
                {"dictResult", values},
                {"result", jsonStr},
                {"isSuccess", true}
            });
        }

        QDialog dlg;
        dlg.setObjectName(QStringLiteral("customFormDialog"));
        dlg.setWindowTitle(title.isEmpty() ? QStringLiteral("自定义表单") : title);
        dlg.resize(440, 260);
        auto* root = new QVBoxLayout(&dlg);
        if (!desc.isEmpty()) {
            auto* d = new QLabel(desc, &dlg);
            d->setWordWrap(true);
            root->addWidget(d);
        }
        auto* form = new QFormLayout;
        struct FieldWidget { QString name; QString type; QWidget* widget; };
        QVector<FieldWidget> widgets;
        for (const auto& item : arr) {
            const auto f = item.toObject();
            const QString name = f.value(QStringLiteral("name")).toString();
            if (name.isEmpty()) continue;
            const QString label = f.value(QStringLiteral("label")).toString(name);
            const QString type = f.value(QStringLiteral("type")).toString(QStringLiteral("text"));
            QWidget* w = nullptr;
            if (type == QStringLiteral("checkbox")) {
                auto* cb = new QCheckBox(label, &dlg);
                cb->setChecked(f.value(QStringLiteral("default")).toBool(false));
                w = cb;
                form->addRow(QString(), cb);
            } else if (type == QStringLiteral("number")) {
                auto* sp = new QSpinBox(&dlg);
                sp->setRange(f.value(QStringLiteral("min")).toInt(-1000000), f.value(QStringLiteral("max")).toInt(1000000));
                sp->setValue(f.value(QStringLiteral("default")).toInt(0));
                w = sp;
                form->addRow(label, sp);
            } else if (type == QStringLiteral("select")) {
                auto* combo = new QComboBox(&dlg);
                for (const auto& opt : f.value(QStringLiteral("options")).toArray())
                    combo->addItem(opt.toString());
                const QString def = f.value(QStringLiteral("default")).toString();
                if (!def.isEmpty()) combo->setCurrentText(def);
                w = combo;
                form->addRow(label, combo);
            } else if (type == QStringLiteral("multiline")) {
                auto* te = new QPlainTextEdit(f.value(QStringLiteral("default")).toString(), &dlg);
                te->setMaximumHeight(90);
                w = te;
                form->addRow(label, te);
            } else {
                auto* le = new QLineEdit(f.value(QStringLiteral("default")).toString(), &dlg);
                if (type == QStringLiteral("password"))
                    le->setEchoMode(QLineEdit::Password);
                w = le;
                form->addRow(label, le);
            }
            widgets.append({name, type, w});
        }
        root->addLayout(form);
        auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dlg);
        QObject::connect(buttons, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
        QObject::connect(buttons, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
        root->addWidget(buttons);

        if (dlg.exec() != QDialog::Accepted)
            return op.failOrRecover(QStringLiteral("用户取消了表单输入。"), stopIfFail);

        for (const auto& fw : widgets) {
            if (fw.type == QStringLiteral("checkbox"))
                values.insert(fw.name, qobject_cast<QCheckBox*>(fw.widget)->isChecked());
            else if (fw.type == QStringLiteral("number"))
                values.insert(fw.name, qobject_cast<QSpinBox*>(fw.widget)->value());
            else if (fw.type == QStringLiteral("select"))
                values.insert(fw.name, qobject_cast<QComboBox*>(fw.widget)->currentText());
            else if (fw.type == QStringLiteral("multiline"))
                values.insert(fw.name, qobject_cast<QPlainTextEdit*>(fw.widget)->toPlainText());
            else
                values.insert(fw.name, qobject_cast<QLineEdit*>(fw.widget)->text());
        }
        const QString jsonStr = QString::fromUtf8(QJsonDocument::fromVariant(values).toJson(QJsonDocument::Compact));
        return op.commitOutputs({
            {"dictResult", values},
            {"result", jsonStr},
            {"isSuccess", true}
        });
    }

    return op.fail(QStringLiteral("未知 UIA/表单模块类型。"));
}

} // namespace ap

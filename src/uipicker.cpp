#include "uipicker.h"
#include <QApplication>
#include <QFileInfo>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QPainter>
#include <QPushButton>
#include <QScreen>
#include <QVBoxLayout>

#ifdef Q_OS_WIN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <oleauto.h>
#include <combaseapi.h>
#include <uiautomation.h>
#endif

namespace ap {
namespace {

#ifdef Q_OS_WIN
QString bstrToQString(BSTR bstr)
{
    if (!bstr) return {};
    return QString::fromWCharArray(bstr, static_cast<int>(SysStringLen(bstr)));
}

QString controlTypeNameFromId(CONTROLTYPEID id)
{
    switch (id) {
    case UIA_ButtonControlTypeId: return QStringLiteral("Button");
    case UIA_CalendarControlTypeId: return QStringLiteral("Calendar");
    case UIA_CheckBoxControlTypeId: return QStringLiteral("CheckBox");
    case UIA_ComboBoxControlTypeId: return QStringLiteral("ComboBox");
    case UIA_EditControlTypeId: return QStringLiteral("Edit");
    case UIA_HyperlinkControlTypeId: return QStringLiteral("Hyperlink");
    case UIA_ImageControlTypeId: return QStringLiteral("Image");
    case UIA_ListItemControlTypeId: return QStringLiteral("ListItem");
    case UIA_ListControlTypeId: return QStringLiteral("List");
    case UIA_MenuControlTypeId: return QStringLiteral("Menu");
    case UIA_MenuBarControlTypeId: return QStringLiteral("MenuBar");
    case UIA_MenuItemControlTypeId: return QStringLiteral("MenuItem");
    case UIA_ProgressBarControlTypeId: return QStringLiteral("ProgressBar");
    case UIA_RadioButtonControlTypeId: return QStringLiteral("RadioButton");
    case UIA_ScrollBarControlTypeId: return QStringLiteral("ScrollBar");
    case UIA_SliderControlTypeId: return QStringLiteral("Slider");
    case UIA_SpinnerControlTypeId: return QStringLiteral("Spinner");
    case UIA_StatusBarControlTypeId: return QStringLiteral("StatusBar");
    case UIA_TabControlTypeId: return QStringLiteral("Tab");
    case UIA_TabItemControlTypeId: return QStringLiteral("TabItem");
    case UIA_TextControlTypeId: return QStringLiteral("Text");
    case UIA_ToolBarControlTypeId: return QStringLiteral("ToolBar");
    case UIA_ToolTipControlTypeId: return QStringLiteral("ToolTip");
    case UIA_TreeControlTypeId: return QStringLiteral("Tree");
    case UIA_TreeItemControlTypeId: return QStringLiteral("TreeItem");
    case UIA_CustomControlTypeId: return QStringLiteral("Custom");
    case UIA_GroupControlTypeId: return QStringLiteral("Group");
    case UIA_ThumbControlTypeId: return QStringLiteral("Thumb");
    case UIA_DataGridControlTypeId: return QStringLiteral("DataGrid");
    case UIA_DataItemControlTypeId: return QStringLiteral("DataItem");
    case UIA_DocumentControlTypeId: return QStringLiteral("Document");
    case UIA_SplitButtonControlTypeId: return QStringLiteral("SplitButton");
    case UIA_WindowControlTypeId: return QStringLiteral("Window");
    case UIA_PaneControlTypeId: return QStringLiteral("Pane");
    case UIA_HeaderControlTypeId: return QStringLiteral("Header");
    case UIA_HeaderItemControlTypeId: return QStringLiteral("HeaderItem");
    case UIA_TableControlTypeId: return QStringLiteral("Table");
    case UIA_TitleBarControlTypeId: return QStringLiteral("TitleBar");
    case UIA_SeparatorControlTypeId: return QStringLiteral("Separator");
    default: return {};
    }
}

QString processNameFromPid(DWORD pid)
{
    if (!pid) return {};
    HANDLE h = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    if (!h) return {};
    wchar_t buf[MAX_PATH] = {};
    DWORD sz = MAX_PATH;
    QString out;
    if (QueryFullProcessImageNameW(h, 0, buf, &sz)) {
        out = QFileInfo(QString::fromWCharArray(buf, static_cast<int>(sz))).completeBaseName().toLower();
    }
    CloseHandle(h);
    return out;
}

QString windowTitleAtPoint(int physX, int physY)
{
    POINT pt{physX, physY};
    HWND hw = WindowFromPoint(pt);
    if (!hw) return {};
    HWND root = GetAncestor(hw, GA_ROOT);
    if (root) hw = root;
    wchar_t buf[512] = {};
    const int len = GetWindowTextW(hw, buf, 511);
    return len > 0 ? QString::fromWCharArray(buf, len) : QString();
}
#endif

class HighlightFrame : public QWidget {
public:
    explicit HighlightFrame(QWidget* parent = nullptr)
        : QWidget(parent, Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint | Qt::Tool | Qt::WindowDoesNotAcceptFocus)
    {
        setAttribute(Qt::WA_TranslucentBackground);
        setAttribute(Qt::WA_TransparentForMouseEvents);
        setAttribute(Qt::WA_ShowWithoutActivating);
    }

protected:
    void showEvent(QShowEvent* event) override
    {
        QWidget::showEvent(event);
#ifdef Q_OS_WIN
        HWND hwnd = reinterpret_cast<HWND>(winId());
        LONG_PTR ex = GetWindowLongPtrW(hwnd, GWL_EXSTYLE);
        SetWindowLongPtrW(hwnd, GWL_EXSTYLE, ex | WS_EX_TRANSPARENT | WS_EX_LAYERED | WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW);
#endif
    }

    void paintEvent(QPaintEvent*) override
    {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        p.fillRect(rect(), QColor(239, 68, 68, 28));
        QPen pen(QColor(239, 68, 68), 3);
        p.setPen(pen);
        p.setBrush(Qt::NoBrush);
        p.drawRect(rect().adjusted(1, 1, -2, -2));
    }
};

} // namespace

UiElementInfo inspectUiElementAtPhysical(int physX, int physY)
{
    UiElementInfo info;
#ifdef Q_OS_WIN
    const HRESULT hrInit = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    const bool needUninit = SUCCEEDED(hrInit);

    IUIAutomation* uia = nullptr;
    if (SUCCEEDED(CoCreateInstance(CLSID_CUIAutomation, nullptr, CLSCTX_INPROC_SERVER,
                                   IID_IUIAutomation, reinterpret_cast<void**>(&uia))) && uia) {
        POINT pt{physX, physY};
        IUIAutomationElement* el = nullptr;
        if (SUCCEEDED(uia->ElementFromPoint(pt, &el)) && el) {
            BSTR bName = nullptr;
            if (SUCCEEDED(el->get_CurrentName(&bName)) && bName) {
                info.name = bstrToQString(bName);
                SysFreeString(bName);
            }
            BSTR bAutoId = nullptr;
            if (SUCCEEDED(el->get_CurrentAutomationId(&bAutoId)) && bAutoId) {
                info.automationId = bstrToQString(bAutoId);
                SysFreeString(bAutoId);
            }
            BSTR bClass = nullptr;
            if (SUCCEEDED(el->get_CurrentClassName(&bClass)) && bClass) {
                info.className = bstrToQString(bClass);
                SysFreeString(bClass);
            }
            CONTROLTYPEID ct = 0;
            if (SUCCEEDED(el->get_CurrentControlType(&ct))) {
                info.controlType = controlTypeNameFromId(ct);
            }
            int pid = 0;
            if (SUCCEEDED(el->get_CurrentProcessId(&pid)) && pid > 0) {
                info.processName = processNameFromPid(static_cast<DWORD>(pid));
            }
            RECT rc{};
            if (SUCCEEDED(el->get_CurrentBoundingRectangle(&rc))) {
                info.boundingRect = QRect(rc.left, rc.top, rc.right - rc.left, rc.bottom - rc.top);
            }
            info.windowTitle = windowTitleAtPoint(physX, physY);
            info.valid = !info.name.isEmpty() || !info.automationId.isEmpty()
                      || !info.className.isEmpty() || !info.controlType.isEmpty();
            el->Release();
        }
        uia->Release();
    }

    if (needUninit) CoUninitialize();
#else
    Q_UNUSED(physX);
    Q_UNUSED(physY);
#endif
    return info;
}

UiElementInfo inspectUiElementAtCursor()
{
#ifdef Q_OS_WIN
    POINT pt{};
    if (GetCursorPos(&pt)) {
        return inspectUiElementAtPhysical(pt.x, pt.y);
    }
#endif
    return {};
}

UiPickerDialog::UiPickerDialog(QWidget* parent)
    : QDialog(parent, Qt::WindowStaysOnTopHint | Qt::Tool | Qt::FramelessWindowHint)
{
    setObjectName(QStringLiteral("uiPickerDialog"));
    setWindowTitle(QStringLiteral("ActionPanel · UI 元素靶心拾取器"));
    setStyleSheet(QStringLiteral(
        "QDialog#uiPickerDialog { background:#111827; color:#f9fafb; border:2px solid #ef4444; border-radius:10px; }"
        "QLabel { color:#f9fafb; }"
        "QPushButton { background:#1f2937; color:#f9fafb; border:1px solid #374151; border-radius:6px; padding:5px 12px; }"
        "QPushButton:hover { background:#374151; }"
        "QPushButton#uiPickerCapture { background:#ef4444; border-color:#ef4444; font-weight:600; }"));

    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(14, 12, 14, 12);
    layout->setSpacing(6);

    titleLabel_ = new QLabel(QStringLiteral("🎯 UI 元素拾取器 — 移动鼠标瞄准目标控件"));
    titleLabel_->setStyleSheet(QStringLiteral("font-weight:700; font-size:13px; color:#fca5a5;"));
    layout->addWidget(titleLabel_);

    detailLabel_ = new QLabel(QStringLiteral("按 Ctrl+左键 或按 F2 锁定当前控件 · 按 Esc 取消"));
    detailLabel_->setWordWrap(true);
    detailLabel_->setMinimumWidth(420);
    detailLabel_->setStyleSheet(QStringLiteral("font-family:'Consolas','Microsoft YaHei UI'; font-size:12px; color:#e5e7eb;"));
    layout->addWidget(detailLabel_);

    auto* row = new QHBoxLayout;
    auto* captureBtn = new QPushButton(QStringLiteral("锁定当前控件 (F2)"));
    captureBtn->setObjectName(QStringLiteral("uiPickerCapture"));
    auto* cancelBtn = new QPushButton(QStringLiteral("取消 (Esc)"));
    row->addStretch();
    row->addWidget(captureBtn);
    row->addWidget(cancelBtn);
    layout->addLayout(row);

    connect(captureBtn, &QPushButton::clicked, this, &UiPickerDialog::acceptCurrent);
    connect(cancelBtn, &QPushButton::clicked, this, &QDialog::reject);

    highlightOverlay_ = new HighlightFrame(nullptr);

    if (auto* scr = QGuiApplication::primaryScreen()) {
        const QRect avail = scr->availableGeometry();
        adjustSize();
        move(avail.center().x() - width() / 2, avail.top() + 24);
    }

    pollTimer_.setInterval(65);
    connect(&pollTimer_, &QTimer::timeout, this, &UiPickerDialog::pollCursor);
    pollTimer_.start();
}

UiPickerDialog::~UiPickerDialog()
{
    pollTimer_.stop();
    if (highlightOverlay_) {
        highlightOverlay_->hide();
        delete highlightOverlay_;
        highlightOverlay_ = nullptr;
    }
}

bool UiPickerDialog::pickElement(UiElementInfo& outInfo, QWidget* parent)
{
    UiPickerDialog dlg(parent);
    if (dlg.exec() == QDialog::Accepted && dlg.pickedElement().valid) {
        outInfo = dlg.pickedElement();
        return true;
    }
    return false;
}

void UiPickerDialog::keyPressEvent(QKeyEvent* event)
{
    if (event->key() == Qt::Key_Escape) {
        reject();
        return;
    }
    if (event->key() == Qt::Key_F2 || event->key() == Qt::Key_Return || event->key() == Qt::Key_Enter) {
        acceptCurrent();
        return;
    }
    QDialog::keyPressEvent(event);
}

void UiPickerDialog::closeEvent(QCloseEvent* event)
{
    pollTimer_.stop();
    hideHighlight();
    QDialog::closeEvent(event);
}

void UiPickerDialog::acceptCurrent()
{
    if (current_.valid) {
        picked_ = current_;
        pollTimer_.stop();
        hideHighlight();
        accept();
    }
}

void UiPickerDialog::updateHighlightRect(const QRect& physRect)
{
    if (!highlightOverlay_ || physRect.isEmpty() || physRect.width() < 2 || physRect.height() < 2) {
        hideHighlight();
        return;
    }
    qreal dpr = 1.0;
    if (auto* scr = QGuiApplication::screenAt(physRect.center())) {
        dpr = scr->devicePixelRatio();
    } else if (auto* pri = QGuiApplication::primaryScreen()) {
        dpr = pri->devicePixelRatio();
    }
    const QRect logical(qRound(physRect.x() / dpr), qRound(physRect.y() / dpr),
                        std::max(4, qRound(physRect.width() / dpr)),
                        std::max(4, qRound(physRect.height() / dpr)));
    highlightOverlay_->setGeometry(logical);
    if (!highlightOverlay_->isVisible()) highlightOverlay_->show();
    highlightOverlay_->update();
}

void UiPickerDialog::hideHighlight()
{
    if (highlightOverlay_ && highlightOverlay_->isVisible()) {
        highlightOverlay_->hide();
    }
}

void UiPickerDialog::pollCursor()
{
#ifdef Q_OS_WIN
    if ((GetAsyncKeyState(VK_ESCAPE) & 0x8000) != 0) {
        pollTimer_.stop();
        hideHighlight();
        reject();
        return;
    }

    const bool ctrlDown = (GetAsyncKeyState(VK_CONTROL) & 0x8000) != 0;
    const bool lbtnDown = (GetAsyncKeyState(VK_LBUTTON) & 0x8000) != 0;
    const bool ctrlClick = ctrlDown && lbtnDown;
    const bool f2Down = (GetAsyncKeyState(VK_F2) & 0x8000) != 0;

    POINT pt{};
    if (!GetCursorPos(&pt)) return;
    const QPoint physPos(pt.x, pt.y);

    // Avoid inspecting our own picker HUD dialog
    HWND under = WindowFromPoint(pt);
    HWND rootUnder = under ? GetAncestor(under, GA_ROOT) : nullptr;
    HWND selfHwnd = reinterpret_cast<HWND>(winId());
    if (rootUnder != selfHwnd && physPos != lastPhysPos_) {
        lastPhysPos_ = physPos;
        const auto info = inspectUiElementAtPhysical(pt.x, pt.y);
        if (info.valid) {
            current_ = info;
            updateHighlightRect(info.boundingRect);
            detailLabel_->setText(QStringLiteral(
                "窗口: %1 (%2)\n控件: [%3] Name=\"%4\"  AutomationId=\"%5\"  Class=\"%6\"\n按 Ctrl+左键 或 F2 确认拾取 · Esc 取消")
                .arg(info.windowTitle.left(48),
                     info.processName,
                     info.controlType.isEmpty() ? QStringLiteral("Unknown") : info.controlType,
                     info.name.left(48),
                     info.automationId.left(48),
                     info.className.left(48)));
        }
    }

    if ((ctrlClick && !prevCtrlClick_) || (f2Down && !prevF2_)) {
        if (current_.valid) {
            acceptCurrent();
            return;
        }
    }
    prevCtrlClick_ = ctrlClick;
    prevF2_ = f2Down;
#endif
}

} // namespace ap

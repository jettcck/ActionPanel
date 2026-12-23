#include "selectionassist.h"
#include "platform.h"
#include <QApplication>
#include <QClipboard>
#include <QDesktopServices>
#include <QEvent>
#include <QFileInfo>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QPushButton>
#include <QRegularExpression>
#include <QScreen>
#include <QUrl>
#include <QUrlQuery>

namespace ap {
namespace {

bool isHttpUrl(const QString& text)
{
    if (text.contains(QRegularExpression(QStringLiteral("\\s")))) return false;
    const QUrl url(text, QUrl::StrictMode);
    return url.isValid() && !url.host().isEmpty()
        && (url.scheme().compare(QStringLiteral("http"), Qt::CaseInsensitive) == 0
            || url.scheme().compare(QStringLiteral("https"), Qt::CaseInsensitive) == 0
            || url.scheme().compare(QStringLiteral("ftp"), Qt::CaseInsensitive) == 0);
}

bool isEmailAddress(const QString& text)
{
    static const QRegularExpression pattern(
        QStringLiteral(R"(^[A-Z0-9.!#$%&'*+/=?^_`{|}~-]+@[A-Z0-9](?:[A-Z0-9-]{0,61}[A-Z0-9])?(?:\.[A-Z0-9](?:[A-Z0-9-]{0,61}[A-Z0-9])?)+$)"),
        QRegularExpression::CaseInsensitiveOption);
    return pattern.match(text).hasMatch();
}

bool looksLikeFilePath(const QString& text)
{
    if (text.contains(QRegularExpression(QStringLiteral("[\\r\\n]")))) return false;
    const QUrl url(text, QUrl::StrictMode);
    if (url.scheme().compare(QStringLiteral("file"), Qt::CaseInsensitive) == 0)
        return !url.path().isEmpty();
    return QRegularExpression(QStringLiteral(R"(^[A-Za-z]:[\\/]|^\\\\|^/)")).match(text).hasMatch();
}

} // namespace

SelectionContentKind classifySelectionContent(const QString& text)
{
    const auto value = text.trimmed();
    if (isHttpUrl(value)) return SelectionContentKind::Url;
    if (isEmailAddress(value)) return SelectionContentKind::Email;
    if (looksLikeFilePath(value)) return SelectionContentKind::FilePath;
    return SelectionContentKind::Text;
}

QString selectionContentKindKey(SelectionContentKind kind)
{
    switch (kind) {
    case SelectionContentKind::Url: return QStringLiteral("url");
    case SelectionContentKind::Email: return QStringLiteral("email");
    case SelectionContentKind::FilePath: return QStringLiteral("file");
    case SelectionContentKind::Text: return QStringLiteral("text");
    }
    return QStringLiteral("text");
}

QStringList selectionAssistActionIds(SelectionContentKind kind)
{
    switch (kind) {
    case SelectionContentKind::Url:
        return {QStringLiteral("selCopy"), QStringLiteral("selOpen"), QStringLiteral("selSearch"),
                QStringLiteral("selTranslate"), QStringLiteral("selPanel")};
    case SelectionContentKind::Email:
        return {QStringLiteral("selCopy"), QStringLiteral("selEmail"), QStringLiteral("selSearch"),
                QStringLiteral("selPanel")};
    case SelectionContentKind::FilePath:
        return {QStringLiteral("selCopy"), QStringLiteral("selOpen"), QStringLiteral("selReveal"),
                QStringLiteral("selPanel")};
    case SelectionContentKind::Text:
        return {QStringLiteral("selCopy"), QStringLiteral("selSearch"), QStringLiteral("selTranslate"),
                QStringLiteral("selPanel")};
    }
    return {QStringLiteral("selCopy"), QStringLiteral("selPanel")};
}

SelectionAssistPopup::SelectionAssistPopup(QWidget* parent)
    : QWidget(parent, Qt::Tool | Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint | Qt::WindowDoesNotAcceptFocus)
{
    setObjectName(QStringLiteral("selectionAssistPopup"));
    setAttribute(Qt::WA_TranslucentBackground);
    setAttribute(Qt::WA_ShowWithoutActivating);

    auto* outer = new QHBoxLayout(this);
    outer->setContentsMargins(4, 4, 4, 4);
    auto* container = new QWidget(this);
    container->setObjectName(QStringLiteral("selectionAssistBar"));
    container->setStyleSheet(QStringLiteral(
        "#selectionAssistBar { background: rgba(24, 30, 52, 238); border: 1px solid rgba(99, 102, 241, 180); border-radius: 10px; }"
        "QPushButton { color: #F8FAFC; background: transparent; border: none; border-radius: 6px; padding: 5px 10px; font-size: 12px; font-weight: 600; }"
        "QPushButton:hover { background: rgba(99, 102, 241, 210); }"));
    auto* row = new QHBoxLayout(container);
    row->setContentsMargins(6, 4, 6, 4);
    row->setSpacing(2);

    auto addBtn = [&](const QString& obj, const QString& label, const auto& slot) {
        auto* btn = new QPushButton(label, container);
        btn->setObjectName(obj);
        btn->setFocusPolicy(Qt::NoFocus);
        buttons_.insert(obj, btn);
        connect(btn, &QPushButton::clicked, this, [this, slot] {
            const QString t = text_;
            hide();
            slot(t);
        });
        row->addWidget(btn);
    };

    addBtn(QStringLiteral("selCopy"), QStringLiteral("📋 复制"), [this](const QString& t) {
        QApplication::clipboard()->setText(t);
        emit copyRequested(t);
    });
    addBtn(QStringLiteral("selSearch"), QStringLiteral("🔍 搜索"), [this](const QString& t) {
        QUrl url(QStringLiteral("https://www.bing.com/search"));
        QUrlQuery q;
        q.addQueryItem(QStringLiteral("q"), t);
        url.setQuery(q);
        QDesktopServices::openUrl(url);
        emit searchRequested(t);
    });
    addBtn(QStringLiteral("selTranslate"), QStringLiteral("🌐 翻译"), [this](const QString& t) {
        QUrl url(QStringLiteral("https://translate.google.com/"));
        QUrlQuery q;
        q.addQueryItem(QStringLiteral("sl"), QStringLiteral("auto"));
        q.addQueryItem(QStringLiteral("tl"), QStringLiteral("zh-CN"));
        q.addQueryItem(QStringLiteral("text"), t);
        url.setQuery(q);
        QDesktopServices::openUrl(url);
        emit translateRequested(t);
    });
    addBtn(QStringLiteral("selOpen"), QStringLiteral("⚡ 打开"), [this](const QString& t) {
        emit openTargetRequested(t);
    });
    addBtn(QStringLiteral("selReveal"), QStringLiteral("📁 定位"), [this](const QString& t) {
        emit revealRequested(t);
    });
    addBtn(QStringLiteral("selEmail"), QStringLiteral("✉ 邮件"), [this](const QString& t) {
        QDesktopServices::openUrl(QUrl(QStringLiteral("mailto:") + t));
        emit emailRequested(t);
    });
    addBtn(QStringLiteral("selPanel"), QStringLiteral("✦ 面板"), [this](const QString&) {
        emit runPanelRequested();
    });

    outer->addWidget(container);
    adjustSize();
}

void SelectionAssistPopup::showForSelection(const QString& text, const QPoint& globalPos)
{
    text_ = text.trimmed();
    if (text_.isEmpty()) {
        hide();
        return;
    }
    kind_ = classifySelectionContent(text_);
    const auto visible = selectionAssistActionIds(kind_);
    for (auto it = buttons_.cbegin(); it != buttons_.cend(); ++it)
        it.value()->setVisible(visible.contains(it.key()));
    setProperty("selectionKind", selectionContentKindKey(kind_));
    adjustSize();
    QPoint pos = globalPos + QPoint(12, -height() - 10);
    if (auto* screen = QGuiApplication::screenAt(globalPos)) {
        const QRect avail = screen->availableGeometry();
        if (pos.x() + width() > avail.right())
            pos.setX(avail.right() - width());
        if (pos.x() < avail.left())
            pos.setX(avail.left());
        if (pos.y() < avail.top())
            pos.setY(globalPos.y() + 18);
        if (pos.y() + height() > avail.bottom())
            pos.setY(avail.bottom() - height());
    }
    move(pos);
    show();
    raise();
}

bool SelectionAssistPopup::event(QEvent* event)
{
    if (event->type() == QEvent::WindowDeactivate)
        hide();
    return QWidget::event(event);
}

} // namespace ap

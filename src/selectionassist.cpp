#include "selectionassist.h"
#include "platform.h"
#include <QApplication>
#include <QClipboard>
#include <QDesktopServices>
#include <QEvent>
#include <QFileInfo>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QMimeData>
#include <QPushButton>
#include <QRegularExpression>
#include <QScreen>
#include <QTextDocumentFragment>
#include <QUrl>
#include <QUrlQuery>
#include <algorithm>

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

SelectionContentKind classifySelectionContent(const platform::SelectionCaptureResult& content)
{
    if (!content.urls.isEmpty()) {
        const bool allFiles = std::all_of(content.urls.cbegin(), content.urls.cend(),
            [](const QUrl& url) { return url.isLocalFile(); });
        if (allFiles) return content.urls.size() > 1 ? SelectionContentKind::FileList : SelectionContentKind::FilePath;
        if (content.urls.size() == 1 && isHttpUrl(content.urls.first().toString()))
            return SelectionContentKind::Url;
    }
    if (!content.image.isNull()) return SelectionContentKind::Image;
    if (!content.html.trimmed().isEmpty()) return SelectionContentKind::RichText;
    return classifySelectionContent(content.text);
}

QString selectionContentText(const platform::SelectionCaptureResult& content)
{
    auto text = content.text.trimmed();
    if (text.isEmpty() && !content.html.isEmpty())
        text = QTextDocumentFragment::fromHtml(content.html).toPlainText().trimmed();
    if (text.isEmpty() && !content.urls.isEmpty()) {
        QStringList values;
        for (const auto& url : content.urls)
            values << (url.isLocalFile() ? url.toLocalFile() : url.toString());
        text = values.join(QLatin1Char('\n'));
    }
    return text;
}

QString selectionContentKindKey(SelectionContentKind kind)
{
    switch (kind) {
    case SelectionContentKind::Url: return QStringLiteral("url");
    case SelectionContentKind::Email: return QStringLiteral("email");
    case SelectionContentKind::FilePath: return QStringLiteral("file");
    case SelectionContentKind::FileList: return QStringLiteral("file-list");
    case SelectionContentKind::RichText: return QStringLiteral("rich-text");
    case SelectionContentKind::Image: return QStringLiteral("image");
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
    case SelectionContentKind::FileList:
        return {QStringLiteral("selCopy"), QStringLiteral("selOpenFiles"), QStringLiteral("selRevealFiles"),
                QStringLiteral("selPanel")};
    case SelectionContentKind::RichText:
        return {QStringLiteral("selCopy"), QStringLiteral("selCopyRich"), QStringLiteral("selSearch"),
                QStringLiteral("selTranslate"), QStringLiteral("selPanel")};
    case SelectionContentKind::Image:
        return {QStringLiteral("selCopy"), QStringLiteral("selImageSearch"), QStringLiteral("selPanel")};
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
        auto* mime = new QMimeData;
        if (!content_.text.isEmpty()) mime->setText(content_.text);
        else if (!content_.html.isEmpty()) mime->setText(t);
        if (!content_.image.isNull()) mime->setImageData(content_.image);
        if (!content_.urls.isEmpty()) mime->setUrls(content_.urls);
        QApplication::clipboard()->setMimeData(mime);
        emit copyRequested(t);
    });
    addBtn(QStringLiteral("selCopyRich"), QStringLiteral("保留格式"), [this](const QString& t) {
        auto* mime = new QMimeData;
        mime->setText(content_.text.isEmpty() ? t : content_.text);
        if (!content_.html.isEmpty()) mime->setHtml(content_.html);
        if (!content_.image.isNull()) mime->setImageData(content_.image);
        if (!content_.urls.isEmpty()) mime->setUrls(content_.urls);
        QApplication::clipboard()->setMimeData(mime);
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
        if (content_.urls.size() == 1) {
            const auto& url = content_.urls.first();
            emit openTargetRequested(url.isLocalFile() ? url.toLocalFile() : url.toString());
        } else {
            emit openTargetRequested(t);
        }
    });
    addBtn(QStringLiteral("selReveal"), QStringLiteral("📁 定位"), [this](const QString& t) {
        emit revealRequested(content_.urls.size() == 1 ? content_.urls.first().toLocalFile() : t);
    });
    addBtn(QStringLiteral("selOpenFiles"), QStringLiteral("打开文件"), [this](const QString&) {
        QStringList paths;
        for (const auto& url : content_.urls) paths << url.toLocalFile();
        emit openFilesRequested(paths);
    });
    addBtn(QStringLiteral("selRevealFiles"), QStringLiteral("定位文件"), [this](const QString&) {
        QStringList paths;
        for (const auto& url : content_.urls) paths << url.toLocalFile();
        emit revealFilesRequested(paths);
    });
    addBtn(QStringLiteral("selImageSearch"), QStringLiteral("搜图"), [this](const QString& t) {
        if (!content_.image.isNull()) {
            QApplication::clipboard()->setImage(content_.image);
            QDesktopServices::openUrl(QUrl(QStringLiteral("https://www.bing.com/visualsearch")));
        }
        emit searchRequested(t);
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
    platform::SelectionCaptureResult content;
    content.text = text;
    showForSelection(content, globalPos);
}

void SelectionAssistPopup::showForSelection(const platform::SelectionCaptureResult& content, const QPoint& globalPos)
{
    content_ = content;
    text_ = selectionContentText(content_);
    if (text_.isEmpty() && !content_.image.isNull()) text_ = QStringLiteral("图片");
    if (text_.isEmpty() && content_.html.isEmpty() && content_.image.isNull() && content_.urls.isEmpty()) {
        hide();
        return;
    }
    kind_ = classifySelectionContent(content_);
    const auto visible = selectionAssistActionIds(kind_);
    for (auto it = buttons_.cbegin(); it != buttons_.cend(); ++it)
        it.value()->setVisible(visible.contains(it.key()));
    buttons_.value(QStringLiteral("selCopy"))->setText(kind_ == SelectionContentKind::RichText
        ? QStringLiteral("复制纯文本") : QStringLiteral("📋 复制"));
    buttons_.value(QStringLiteral("selSearch"))->setEnabled(!text_.isEmpty());
    buttons_.value(QStringLiteral("selTranslate"))->setEnabled(!text_.isEmpty());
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

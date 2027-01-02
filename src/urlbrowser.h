#pragma once

#include "model.h"
#include <QStringList>
#include <QUrl>

namespace ap {
struct BrowserChoice {
    QString key;
    QString label;
};

const QList<BrowserChoice>& browserChoices();
QString browserError(const Step& step,bool dynamicPath);
bool supportedBrowserPath(const QString& path);

struct BrowserCommand {
    QString program;
    QStringList arguments;
};

// Called for external browsers only. The URL is always one argument.
BrowserCommand browserCommand(const Step& step,const QString& foregroundPath,bool windows11,QString& error);
bool openLocalBrowser(const QUrl& url,QString& error);

} // namespace ap

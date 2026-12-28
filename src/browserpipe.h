#pragma once
#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDir>

namespace ap {
inline QString browserPipeName()
{
    const auto name=QDir::homePath()+'\n'+QCoreApplication::applicationDirPath();
    return QStringLiteral("ActionPanel.Browser.")+QString::fromLatin1(QCryptographicHash::hash(
        name.toCaseFolded().toUtf8(),QCryptographicHash::Sha256).toHex().left(24));
}
} // namespace ap

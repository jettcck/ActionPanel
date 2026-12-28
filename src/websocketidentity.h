#pragma once

#include <QSslConfiguration>

namespace ap {

// The caller supplies a separate local identity file for each configuration.
// The private key is never placed in the action document or certificate export.
bool loadWebSocketIdentity(const QString& path, bool lan, QSslConfiguration& tls, QString& error);
QStringList webSocketAddresses(bool lan);

} // namespace ap

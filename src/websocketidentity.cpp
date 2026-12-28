#include "websocketidentity.h"
#include "credentialvault.h"

#include <QDateTime>
#include <QtEndian>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkInterface>
#include <QSaveFile>
#include <QScopeGuard>
#include <QSslKey>
#include <QSslSocket>
#include <windows.h>
#include <wincrypt.h>
#include <ncrypt.h>

namespace ap {

QStringList webSocketAddresses(bool lan)
{
    QStringList addresses{"127.0.0.1"};
    if (lan) {
        for (const auto& nic : QNetworkInterface::allInterfaces()) {
            if (!nic.flags().testFlag(QNetworkInterface::IsUp) || nic.flags().testFlag(QNetworkInterface::IsLoopBack))
                continue;
            for (const auto& entry : nic.addressEntries()) {
                const auto ip = entry.ip();
                if (ip.protocol() == QAbstractSocket::IPv4Protocol && !ip.isLoopback() && !ip.isLinkLocal())
                    addresses.append(ip.toString());
            }
        }
        addresses.removeDuplicates();
        addresses.sort();
    }
    return addresses;
}

namespace {
bool encode(LPCSTR type, const void* value, QByteArray& encoded)
{
    DWORD size = 0;
    if (!CryptEncodeObjectEx(X509_ASN_ENCODING, type, value, 0, nullptr, nullptr, &size)) return false;
    encoded.resize(size);
    return CryptEncodeObjectEx(X509_ASN_ENCODING, type, value, 0, nullptr, encoded.data(), &size);
}

// Use an ephemeral provider. No keys or trust anchors are installed in the Windows stores.
bool createIdentity(const QStringList& addresses, QByteArray& certificate, QByteArray& privateKey)
{
    NCRYPT_PROV_HANDLE provider = 0;
    if (NCryptOpenStorageProvider(&provider,MS_KEY_STORAGE_PROVIDER,0) != ERROR_SUCCESS) return false;
    const auto release = qScopeGuard([&]{ NCryptFreeObject(provider); });
    NCRYPT_KEY_HANDLE key = 0;
    if (NCryptCreatePersistedKey(provider,&key,NCRYPT_RSA_ALGORITHM,nullptr,0,0) != ERROR_SUCCESS) return false;
    const auto destroy = qScopeGuard([&]{ NCryptFreeObject(key); });
    DWORD bits = 2048;
    DWORD policy = NCRYPT_ALLOW_EXPORT_FLAG | NCRYPT_ALLOW_PLAINTEXT_EXPORT_FLAG;
    if (NCryptSetProperty(key,NCRYPT_LENGTH_PROPERTY,reinterpret_cast<BYTE*>(&bits),sizeof(bits),0) != ERROR_SUCCESS ||
        NCryptSetProperty(key,NCRYPT_EXPORT_POLICY_PROPERTY,reinterpret_cast<BYTE*>(&policy),sizeof(policy),0) != ERROR_SUCCESS ||
        NCryptFinalizeKey(key,0) != ERROR_SUCCESS) return false;

    BYTE subject[256]{};
    DWORD subjectSize = sizeof(subject);
    if (!CertStrToNameW(X509_ASN_ENCODING,L"CN=ActionPanel WebSocket",CERT_X500_NAME_STR,
                        nullptr,subject,&subjectSize,nullptr)) return false;
    CERT_NAME_BLOB name{subjectSize,subject};
    wchar_t localhost[] = L"localhost";
    QList<CERT_ALT_NAME_ENTRY> entries(addresses.size()+1);
    entries[0].dwAltNameChoice = CERT_ALT_NAME_DNS_NAME;
    entries[0].pwszDNSName = localhost;
    QList<quint32> ips(addresses.size());
    for (qsizetype i = 0; i < addresses.size(); ++i) {
        ips[i] = qToBigEndian(QHostAddress(addresses.at(i)).toIPv4Address());
        entries[i+1].dwAltNameChoice = CERT_ALT_NAME_IP_ADDRESS;
        entries[i+1].IPAddress = {4,reinterpret_cast<BYTE*>(&ips[i])};
    }
    CERT_ALT_NAME_INFO names{static_cast<DWORD>(entries.size()),entries.data()};
    QByteArray san, usage, constraints;
    char serverAuth[] = szOID_PKIX_KP_SERVER_AUTH;
    char* purposes[] = {serverAuth};
    CERT_ENHKEY_USAGE eku{1,purposes};
    CERT_BASIC_CONSTRAINTS2_INFO leaf{};
    if (!encode(X509_ALTERNATE_NAME,&names,san) ||
        !encode(X509_ENHANCED_KEY_USAGE,&eku,usage) ||
        !encode(X509_BASIC_CONSTRAINTS2,&leaf,constraints)) return false;
    const auto extension = [](const char* oid, QByteArray& data, BOOL critical) {
        return CERT_EXTENSION{const_cast<char*>(oid),critical,
            {static_cast<DWORD>(data.size()),reinterpret_cast<BYTE*>(data.data())}};
    };
    CERT_EXTENSION list[]{extension(szOID_SUBJECT_ALT_NAME2,san,FALSE),
                          extension(szOID_ENHANCED_KEY_USAGE,usage,FALSE),
                          extension(szOID_BASIC_CONSTRAINTS2,constraints,TRUE)};
    CERT_EXTENSIONS extensions{3,list};
    char sha256[] = szOID_RSA_SHA256RSA;
    CRYPT_ALGORITHM_IDENTIFIER algorithm{sha256,{}};
    const auto now = QDateTime::currentDateTimeUtc();
    const auto utc = [](const QDateTime& dt) {
        const auto date = dt.date();
        const auto time = dt.time();
        return SYSTEMTIME{WORD(date.year()),WORD(date.month()),0,WORD(date.day()),WORD(time.hour()),
                          WORD(time.minute()),WORD(time.second()),0};
    };
    auto from = utc(now.addSecs(-300));
    auto until = utc(now.addDays(365));
    const auto cert = CertCreateSelfSignCertificate(key,&name,CERT_CREATE_SELFSIGN_NO_KEY_INFO,
                                                     nullptr,&algorithm,&from,&until,&extensions);
    if (!cert) return false;
    const auto freeCert = qScopeGuard([&]{ CertFreeCertificateContext(cert); });
    certificate = QByteArray(reinterpret_cast<const char*>(cert->pbCertEncoded),cert->cbCertEncoded);
    DWORD size = 0;
    const auto exportKey = [&](BYTE* output,DWORD length) {
        return NCryptExportKey(key,0,LEGACY_RSAPRIVATE_BLOB,nullptr,output,length,&size,0) == ERROR_SUCCESS;
    };
    if (!exportKey(nullptr,0)) return false;
    QByteArray blob(size,Qt::Uninitialized);
    const auto wipe = qScopeGuard([&]{ SecureZeroMemory(blob.data(),blob.size()); });
    return exportKey(reinterpret_cast<BYTE*>(blob.data()),size) &&
           encode(PKCS_RSA_PRIVATE_KEY,blob.constData(),privateKey);
}
}

bool loadWebSocketIdentity(const QString& path, bool lan, QSslConfiguration& tls, QString& error)
{
    if (!QSslSocket::supportsSsl()) {
        error = QStringLiteral("没有可用的 TLS 运行库，WSS 服务未启动。");
        return false;
    }
    const auto addresses = webSocketAddresses(lan);
    const auto now = QDateTime::currentDateTimeUtc();
    QByteArray der, keyDer;
    const auto wipe = qScopeGuard([&]{ SecureZeroMemory(keyDer.data(),keyDer.size()); });
    bool generate = !QFileInfo::exists(path);
    if (!generate) {
        QFile file(path);
        if (!file.open(QIODevice::ReadOnly) || file.size() > 65536) {
            error = QStringLiteral("无法读取 WSS 身份文件。");
            return false;
        }
        QString plain;
        if (!CredentialVault::unprotectString(QString::fromLatin1(file.readAll()),plain,error)) return false;
        const auto object = QJsonDocument::fromJson(plain.toUtf8()).object();
        der = QByteArray::fromBase64(object["certificate"].toString().toLatin1());
        keyDer = QByteArray::fromBase64(object["key"].toString().toLatin1());
        const QSslCertificate saved(der,QSsl::Der);
        if (saved.isNull() || keyDer.isEmpty() || !object.value("addresses").isArray()) {
            error = QStringLiteral("WSS 身份文件损坏。");
            return false;
        }
        generate = saved.expiryDate() <= now ||
                   object["addresses"].toArray() != QJsonArray::fromStringList(addresses);
    }
    if (generate && !createIdentity(addresses,der,keyDer)) {
        error = QStringLiteral("Windows 生成 WSS 证书失败，服务未启动。");
        return false;
    }
    const QSslCertificate certificate(der,QSsl::Der);
    const QSslKey key(keyDer,QSsl::Rsa,QSsl::Der,QSsl::PrivateKey);
    if (certificate.isNull() || key.isNull() || certificate.effectiveDate() > QDateTime::currentDateTimeUtc() ||
        certificate.expiryDate() <= now) {
        error = QStringLiteral("WSS 证书或私钥无效，请检查系统时间和 TLS 运行库。");
        return false;
    }
    if (generate) {
        const QJsonObject object{{"certificate",QString::fromLatin1(der.toBase64())},
                                 {"key",QString::fromLatin1(keyDer.toBase64())},
                                 {"addresses",QJsonArray::fromStringList(addresses)}};
        QString sealed;
        if (!CredentialVault::protectString(QString::fromUtf8(QJsonDocument(object).toJson(QJsonDocument::Compact)),
                                            sealed,error)) return false;
        QSaveFile file(path);
        if (!file.open(QIODevice::WriteOnly) || file.write(sealed.toLatin1()) != sealed.size() || !file.commit()) {
            error = QStringLiteral("无法保存 WSS 身份文件，%1").arg(file.errorString());
            return false;
        }
    }
    tls = QSslConfiguration::defaultConfiguration();
    tls.setLocalCertificate(certificate);
    tls.setPrivateKey(key);
    tls.setProtocol(QSsl::TlsV1_2OrLater);
    tls.setPeerVerifyMode(QSslSocket::VerifyNone); // Client authentication uses the WebSocket verification code.
    error.clear();
    return true;
}

} // namespace ap

#include "utilitymodules.h"

#include <QColor>
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QLocale>
#include <QMutex>
#include <QMutexLocker>
#include <QRandomGenerator>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QUrl>
#include <QUuid>
#include <algorithm>
#include <cmath>
#include <limits>
#include <random>
#include <windows.h>
#include <shlobj.h>

namespace ap {
namespace {

using Kind = ModuleFieldKind;

ModuleField field(const QString& key, const QString& label, Kind kind = Kind::Text,
                  const QString& initial = {}, bool required = false)
{
    return {key, label, kind, initial, {}, required};
}

ModuleField choices(const QString& key, const QString& label,
                    const QVector<QPair<QString, QString>>& list)
{
    return {key, label, Kind::Choice, list.isEmpty() ? QString() : list.first().second, list, false};
}

class UtilOp {
public:
    UtilOp(const Step& step, ExecutionContext& context, QString& error)
        : step(step), context(context), error(error) {}

    QString raw(const QString& key) const
    {
        if (step.parameters.contains(key))
            return step.parameters.value(key);
        for (const auto& f : utilityModuleFields(step.type)) {
            if (f.key == key)
                return f.initial;
        }
        return {};
    }

    QVariant value(const QString& key)
    {
        if (!ok)
            return {};
        QVariant resolved;
        if (!context.resolve(raw(key), resolved, error))
            ok = false;
        return resolved;
    }

    QString text(const QString& key)
    {
        return ExecutionContext::text(value(key));
    }

    bool flag(const QString& key)
    {
        bool result = false;
        if (!ExecutionContext::boolean(value(key), result))
            fail(QStringLiteral("选项需要布尔值：%1").arg(key));
        return result;
    }

    bool fail(const QString& message)
    {
        if (error.isEmpty())
            error = message;
        ok = false;
        return false;
    }

    bool commitOutputs(const QMap<QString, QVariant>& values)
    {
        auto next = context;
        for (auto it = values.cbegin(); it != values.cend(); ++it) {
            const auto target = raw(it.key());
            if (!target.isEmpty() && !next.assign(target, it.value(), error))
                return false;
        }
        context = std::move(next);
        return true;
    }

    bool failOrRecover(const QString& message, bool stopIfFail,
                       const QMap<QString, QVariant>& extraOutputs = {})
    {
        if (stopIfFail)
            return fail(message);
        auto outputs = extraOutputs;
        outputs.insert(QStringLiteral("isSuccess"), false);
        auto next = context;
        for (auto it = outputs.cbegin(); it != outputs.cend(); ++it) {
            const auto target = raw(it.key());
            if (!target.isEmpty() && !next.assign(target, it.value(), error))
                return false;
        }
        context = std::move(next);
        error.clear();
        return true;
    }

    const Step& step;
    ExecutionContext& context;
    QString& error;
    bool ok = true;
};

bool hasInvalidFileNameFragment(const QString& fragment)
{
    if (fragment.contains(QStringLiteral("..")))
        return true;
    for (const QChar ch : fragment) {
        if (ch.unicode() < 32 || ch == '/' || ch == '\\' || ch == '<' || ch == '>' || ch == ':'
            || ch == '"' || ch == '|' || ch == '?' || ch == '*') {
            return true;
        }
    }
    return false;
}

QString expandWindowsEnvVars(const QString& input)
{
    if (!input.contains(QLatin1Char('%')))
        return input;
    const auto wide = input.toStdWString();
    const DWORD needed = ExpandEnvironmentStringsW(wide.c_str(), nullptr, 0);
    if (needed == 0 || needed > 32768)
        return input;
    std::wstring buffer(needed, L'\0');
    const DWORD written = ExpandEnvironmentStringsW(wide.c_str(), buffer.data(), needed);
    if (written == 0 || written > needed)
        return input;
    return QString::fromWCharArray(buffer.c_str());
}

QString knownFolderPath(const KNOWNFOLDERID& id)
{
    PWSTR path = nullptr;
    const HRESULT hr = SHGetKnownFolderPath(id, KF_FLAG_DEFAULT, nullptr, &path);
    if (FAILED(hr) || !path)
        return {};
    const QString result = QString::fromWCharArray(path);
    CoTaskMemFree(path);
    return QDir::toNativeSeparators(QDir::cleanPath(result));
}

bool resolveSystemFolder(const QString& folder, const QString& envName, QString& outPath, QString& err)
{
    outPath.clear();
    if (folder == QStringLiteral("envVar")) {
        const auto name = envName.trimmed();
        if (name.isEmpty()) {
            err = QStringLiteral("请填写环境变量名称。");
            return false;
        }
        const auto bytes = name.toLocal8Bit();
        if (!qEnvironmentVariableIsSet(bytes.constData())) {
            err = QStringLiteral("环境变量不存在：%1").arg(name);
            return false;
        }
        outPath = qEnvironmentVariable(bytes.constData());
        return true;
    }
    if (folder == QStringLiteral("desktop"))
        outPath = knownFolderPath(FOLDERID_Desktop);
    else if (folder == QStringLiteral("documents"))
        outPath = knownFolderPath(FOLDERID_Documents);
    else if (folder == QStringLiteral("downloads"))
        outPath = knownFolderPath(FOLDERID_Downloads);
    else if (folder == QStringLiteral("music"))
        outPath = knownFolderPath(FOLDERID_Music);
    else if (folder == QStringLiteral("pictures"))
        outPath = knownFolderPath(FOLDERID_Pictures);
    else if (folder == QStringLiteral("videos"))
        outPath = knownFolderPath(FOLDERID_Videos);
    else if (folder == QStringLiteral("userProfile"))
        outPath = knownFolderPath(FOLDERID_Profile);
    else if (folder == QStringLiteral("appData"))
        outPath = knownFolderPath(FOLDERID_RoamingAppData);
    else if (folder == QStringLiteral("localAppData"))
        outPath = knownFolderPath(FOLDERID_LocalAppData);
    else if (folder == QStringLiteral("commonAppData"))
        outPath = knownFolderPath(FOLDERID_ProgramData);
    else if (folder == QStringLiteral("temp"))
        outPath = QDir::toNativeSeparators(QDir::cleanPath(QDir::tempPath()));
    else if (folder == QStringLiteral("startup"))
        outPath = knownFolderPath(FOLDERID_Startup);
    else if (folder == QStringLiteral("commonStartup"))
        outPath = knownFolderPath(FOLDERID_CommonStartup);
    else if (folder == QStringLiteral("startMenu"))
        outPath = knownFolderPath(FOLDERID_StartMenu);
    else if (folder == QStringLiteral("programFiles"))
        outPath = knownFolderPath(FOLDERID_ProgramFiles);
    else if (folder == QStringLiteral("programFilesX86"))
        outPath = knownFolderPath(FOLDERID_ProgramFilesX86);
    else if (folder == QStringLiteral("windows"))
        outPath = knownFolderPath(FOLDERID_Windows);
    else if (folder == QStringLiteral("system"))
        outPath = knownFolderPath(FOLDERID_System);
    else if (folder == QStringLiteral("fonts"))
        outPath = knownFolderPath(FOLDERID_Fonts);
    else if (folder == QStringLiteral("appDir"))
        outPath = QDir::toNativeSeparators(QDir::cleanPath(QCoreApplication::applicationDirPath()));
    else if (folder == QStringLiteral("currentDir"))
        outPath = QDir::toNativeSeparators(QDir::cleanPath(QDir::currentPath()));
    else {
        err = QStringLiteral("不支持的系统路径类型：%1").arg(folder);
        return false;
    }

    if (outPath.isEmpty()) {
        err = QStringLiteral("无法获取系统路径：%1").arg(folder);
        return false;
    }
    return true;
}

QVector<QPair<QString, QString>> systemFolderChoices(bool includeCustom, bool includeEnvVar)
{
    QVector<QPair<QString, QString>> list;
    if (includeCustom)
        list.append({QStringLiteral("自定义路径"), QStringLiteral("custom")});
    list.append({QStringLiteral("桌面"), QStringLiteral("desktop")});
    list.append({QStringLiteral("文档"), QStringLiteral("documents")});
    list.append({QStringLiteral("下载"), QStringLiteral("downloads")});
    list.append({QStringLiteral("音乐"), QStringLiteral("music")});
    list.append({QStringLiteral("图片"), QStringLiteral("pictures")});
    list.append({QStringLiteral("视频"), QStringLiteral("videos")});
    list.append({QStringLiteral("用户主目录"), QStringLiteral("userProfile")});
    list.append({QStringLiteral("应用数据 (Roaming)"), QStringLiteral("appData")});
    list.append({QStringLiteral("本地应用数据 (Local)"), QStringLiteral("localAppData")});
    list.append({QStringLiteral("公共应用数据 (ProgramData)"), QStringLiteral("commonAppData")});
    list.append({QStringLiteral("临时目录"), QStringLiteral("temp")});
    list.append({QStringLiteral("启动目录"), QStringLiteral("startup")});
    list.append({QStringLiteral("公共启动目录"), QStringLiteral("commonStartup")});
    list.append({QStringLiteral("开始菜单"), QStringLiteral("startMenu")});
    list.append({QStringLiteral("Program Files"), QStringLiteral("programFiles")});
    list.append({QStringLiteral("Program Files (x86)"), QStringLiteral("programFilesX86")});
    list.append({QStringLiteral("Windows 目录"), QStringLiteral("windows")});
    list.append({QStringLiteral("System32 目录"), QStringLiteral("system")});
    list.append({QStringLiteral("字体目录"), QStringLiteral("fonts")});
    list.append({QStringLiteral("当前程序目录"), QStringLiteral("appDir")});
    list.append({QStringLiteral("当前工作目录"), QStringLiteral("currentDir")});
    if (includeEnvVar)
        list.append({QStringLiteral("环境变量"), QStringLiteral("envVar")});
    return list;
}

bool parseStrictNumber(const QVariant& variant, double& out)
{
    const auto id = variant.metaType().id();
    if (id == QMetaType::Bool || !variant.isValid() || variant.isNull())
        return false;
    if (id == QMetaType::Int || id == QMetaType::UInt || id == QMetaType::LongLong
        || id == QMetaType::ULongLong || id == QMetaType::Double || id == QMetaType::Float) {
        const double value = variant.toDouble();
        if (!std::isfinite(value))
            return false;
        out = value;
        return true;
    }
    const auto text = ExecutionContext::text(variant).trimmed();
    if (text.isEmpty())
        return false;
    bool ok = false;
    const double value = text.toDouble(&ok);
    if (!ok || !std::isfinite(value))
        return false;
    out = value;
    return true;
}

double applyRounding(double value, int decimals, const QString& mode)
{
    const double factor = std::pow(10.0, decimals);
    if (!std::isfinite(factor) || factor <= 0.0)
        return value;
    const double scaled = value * factor;
    if (!std::isfinite(scaled))
        return value;
    double rounded = scaled;
    if (mode == QStringLiteral("floor")) {
        rounded = std::floor(scaled);
    } else if (mode == QStringLiteral("ceil")) {
        rounded = std::ceil(scaled);
    } else if (mode == QStringLiteral("truncate")) {
        rounded = std::trunc(scaled);
    } else if (mode == QStringLiteral("halfEven")) {
        const double fl = std::floor(scaled);
        const double frac = scaled - fl;
        if (std::abs(frac - 0.5) < 1e-12) {
            const double evenCheck = std::fmod(std::abs(fl), 2.0);
            rounded = (evenCheck < 0.5) ? fl : (fl + 1.0);
        } else {
            rounded = std::round(scaled);
        }
    } else {
        // halfUp (away from zero on midpoint)
        rounded = (scaled >= 0.0) ? std::floor(scaled + 0.5) : std::ceil(scaled - 0.5);
    }
    double result = rounded / factor;
    if (result == 0.0)
        result = 0.0; // avoid -0.0
    return result;
}

QString formatNumberText(double value, int decimals, bool thousands, const QString& culture)
{
    if (value == 0.0)
        value = 0.0;
    QLocale locale = (culture == QStringLiteral("zhCN")) ? QLocale(QLocale::Chinese, QLocale::China)
        : (culture == QStringLiteral("enUS")) ? QLocale(QLocale::English, QLocale::UnitedStates)
        : QLocale::c();
    if (!thousands)
        locale.setNumberOptions(locale.numberOptions() | QLocale::OmitGroupSeparator);
    else
        locale.setNumberOptions(locale.numberOptions() & ~QLocale::OmitGroupSeparator);
    return locale.toString(value, 'f', decimals);
}

QString extractDriveOrRoot(const QString& cleanPath)
{
    if (cleanPath.startsWith(QStringLiteral("//"))) {
        // UNC path: //server/share/...
        const auto parts = cleanPath.mid(2).split(QLatin1Char('/'), Qt::SkipEmptyParts);
        if (parts.size() >= 2)
            return QStringLiteral("\\\\") + parts[0] + QStringLiteral("\\") + parts[1];
        if (parts.size() == 1)
            return QStringLiteral("\\\\") + parts[0];
        return QStringLiteral("\\\\");
    }
    if (cleanPath.size() >= 2 && cleanPath[0].isLetter() && cleanPath[1] == QLatin1Char(':'))
        return cleanPath.left(2).toUpper() + QStringLiteral("\\");
    if (cleanPath.startsWith(QLatin1Char('/')))
        return QStringLiteral("\\");
    return {};
}

QString formatGuidString(const QUuid& uuid, const QString& format, bool uppercase)
{
    QString raw = uuid.toString(QUuid::WithoutBraces); // xxxxxxxx-xxxx-xxxx-xxxx-xxxxxxxxxxxx
    QString out;
    if (format == QStringLiteral("N")) {
        out = raw;
        out.remove(QLatin1Char('-'));
    } else if (format == QStringLiteral("B")) {
        out = QLatin1Char('{') + raw + QLatin1Char('}');
    } else if (format == QStringLiteral("P")) {
        out = QLatin1Char('(') + raw + QLatin1Char(')');
    } else if (format == QStringLiteral("X")) {
        const auto hex = raw.remove(QLatin1Char('-'));
        const auto p1 = hex.mid(0, 8);
        const auto p2 = hex.mid(8, 4);
        const auto p3 = hex.mid(12, 4);
        QStringList tail;
        for (int i = 16; i < 32; i += 2)
            tail.append(QStringLiteral("0x") + hex.mid(i, 2));
        out = QStringLiteral("{0x%1,0x%2,0x%3,{%4}}").arg(p1, p2, p3, tail.join(QLatin1Char(',')));
    } else {
        out = raw;
    }
    if (uppercase) {
        if (format == QStringLiteral("X")) {
            out = out.toUpper();
            out.replace(QStringLiteral("0X"), QStringLiteral("0x"));
        } else {
            out = out.toUpper();
        }
    } else {
        out = out.toLower();
    }
    return out;
}

QString formatColorOutput(const QColor& color, const QString& fmt)
{
    const auto hex = QStringLiteral("#%1%2%3")
        .arg(color.red(), 2, 16, QLatin1Char('0'))
        .arg(color.green(), 2, 16, QLatin1Char('0'))
        .arg(color.blue(), 2, 16, QLatin1Char('0')).toUpper();
    const auto hexAlpha = QStringLiteral("#%1%2%3%4")
        .arg(color.alpha(), 2, 16, QLatin1Char('0'))
        .arg(color.red(), 2, 16, QLatin1Char('0'))
        .arg(color.green(), 2, 16, QLatin1Char('0'))
        .arg(color.blue(), 2, 16, QLatin1Char('0')).toUpper();
    const auto rgb = QStringLiteral("rgb(%1, %2, %3)").arg(color.red()).arg(color.green()).arg(color.blue());
    const double alphaFloat = std::round((color.alpha() / 255.0) * 1000.0) / 1000.0;
    const auto rgba = QStringLiteral("rgba(%1, %2, %3, %4)")
        .arg(color.red()).arg(color.green()).arg(color.blue()).arg(alphaFloat, 0, 'g', 4);
    int h = 0, s = 0, l = 0;
    color.getHsl(&h, &s, &l);
    if (h < 0) h = 0;
    const auto hsl = QStringLiteral("hsl(%1, %2%, %3%)")
        .arg(h).arg(qRound(s * 100.0 / 255.0)).arg(qRound(l * 100.0 / 255.0));
    int vh = 0, vs = 0, vv = 0;
    color.getHsv(&vh, &vs, &vv);
    if (vh < 0) vh = 0;
    const auto hsv = QStringLiteral("hsv(%1, %2%, %3%)")
        .arg(vh).arg(qRound(vs * 100.0 / 255.0)).arg(qRound(vv * 100.0 / 255.0));

    if (fmt == QStringLiteral("hexAlpha")) return hexAlpha;
    if (fmt == QStringLiteral("rgb")) return rgb;
    if (fmt == QStringLiteral("rgba")) return rgba;
    if (fmt == QStringLiteral("hsl")) return hsl;
    if (fmt == QStringLiteral("hsv")) return hsv;
    if (fmt == QStringLiteral("decimal")) return QString::number(static_cast<quint32>(color.rgba()));
    return hex;
}

} // namespace

QString formatChineseCurrency(double value, QString& error)
{
    if (!std::isfinite(value)) {
        error = QStringLiteral("金额数字无效。");
        return {};
    }
    if (std::abs(value) >= 1e12) {
        error = QStringLiteral("人民币大写仅支持绝对值小于 1 万亿的金额。");
        return {};
    }
    const bool negative = value < -0.0049999999;
    const qint64 centsTotal = static_cast<qint64>(std::llround(std::abs(value) * 100.0));
    if (centsTotal == 0)
        return QStringLiteral("零元整");

    static const QString digits = QStringLiteral("零壹贰叁肆伍陆柒捌玖");
    static const QStringList smallUnits{QString(), QStringLiteral("拾"), QStringLiteral("佰"), QStringLiteral("仟")};
    static const QStringList sectionUnits{QString(), QStringLiteral("万"), QStringLiteral("亿")};

    const qint64 yuan = centsTotal / 100;
    const int jiao = static_cast<int>((centsTotal / 10) % 10);
    const int fen = static_cast<int>(centsTotal % 10);

    QString integerText;
    if (yuan > 0) {
        QVector<int> sections;
        qint64 remaining = yuan;
        while (remaining > 0) {
            sections.append(static_cast<int>(remaining % 10000));
            remaining /= 10000;
        }
        bool needZero = false;
        for (int s = static_cast<int>(sections.size()) - 1; s >= 0; --s) {
            const int section = sections[s];
            if (section == 0) {
                needZero = true;
                continue;
            }
            if (needZero && !integerText.isEmpty()) {
                integerText += digits[0];
                needZero = false;
            }
            QString part;
            bool zeroPending = false;
            int divisor = 1000;
            for (int pos = 3; pos >= 0; --pos) {
                const int d = (section / divisor) % 10;
                divisor /= 10;
                if (d == 0) {
                    if (!part.isEmpty() || !integerText.isEmpty())
                        zeroPending = true;
                } else {
                    if (zeroPending) {
                        part += digits[0];
                        zeroPending = false;
                    }
                    part += digits[d] + smallUnits[pos];
                }
            }
            integerText += part + sectionUnits[s];
        }
        integerText += QStringLiteral("元");
    }

    QString fractionText;
    if (jiao == 0 && fen == 0) {
        fractionText = QStringLiteral("整");
    } else if (jiao == 0) {
        if (!integerText.isEmpty())
            fractionText = QStringLiteral("零") + digits[fen] + QStringLiteral("分");
        else
            fractionText = digits[fen] + QStringLiteral("分");
    } else if (fen == 0) {
        fractionText = digits[jiao] + QStringLiteral("角整");
    } else {
        fractionText = digits[jiao] + QStringLiteral("角") + digits[fen] + QStringLiteral("分");
    }

    return (negative ? QStringLiteral("负") : QString()) + integerText + fractionText;
}

bool parseColorValue(const QString& input, QColor& color)
{
    const auto trimmed = input.trimmed();
    if (trimmed.isEmpty())
        return false;

    static const QRegularExpression rgbRx(
        QStringLiteral("^rgba?\\s*\\(\\s*(\\d+(?:\\.\\d+)?)\\s*,\\s*(\\d+(?:\\.\\d+)?)\\s*,\\s*(\\d+(?:\\.\\d+)?)(?:\\s*,\\s*(\\d+(?:\\.\\d+)?))?\\s*\\)$"),
        QRegularExpression::CaseInsensitiveOption);
    if (const auto m = rgbRx.match(trimmed); m.hasMatch()) {
        const int r = qRound(m.captured(1).toDouble());
        const int g = qRound(m.captured(2).toDouble());
        const int b = qRound(m.captured(3).toDouble());
        if (r < 0 || r > 255 || g < 0 || g > 255 || b < 0 || b > 255)
            return false;
        int a = 255;
        if (!m.captured(4).isEmpty()) {
            const double rawA = m.captured(4).toDouble();
            if (rawA < 0.0 || rawA > 255.0)
                return false;
            a = (rawA <= 1.0 && m.captured(4).contains(QLatin1Char('.'))) ? qRound(rawA * 255.0)
                : (rawA <= 1.0 && trimmed.startsWith(QStringLiteral("rgba"), Qt::CaseInsensitive) && (rawA == 0.0 || rawA == 1.0)) ? qRound(rawA * 255.0)
                : qRound(rawA);
        }
        color = QColor(r, g, b, qBound(0, a, 255));
        return color.isValid();
    }

    static const QRegularExpression hslRx(
        QStringLiteral("^hsla?\\s*\\(\\s*(-?\\d+(?:\\.\\d+)?)\\s*,\\s*(\\d+(?:\\.\\d+)?)%?\\s*,\\s*(\\d+(?:\\.\\d+)?)%?(?:\\s*,\\s*(\\d+(?:\\.\\d+)?))?\\s*\\)$"),
        QRegularExpression::CaseInsensitiveOption);
    if (const auto m = hslRx.match(trimmed); m.hasMatch()) {
        const int h = ((qRound(m.captured(1).toDouble()) % 360) + 360) % 360;
        const double s = m.captured(2).toDouble();
        const double l = m.captured(3).toDouble();
        if (s < 0.0 || s > 100.0 || l < 0.0 || l > 100.0)
            return false;
        int a = 255;
        if (!m.captured(4).isEmpty()) {
            const double rawA = m.captured(4).toDouble();
            if (rawA < 0.0 || rawA > 255.0)
                return false;
            a = rawA <= 1.0 ? qRound(rawA * 255.0) : qRound(rawA);
        }
        color = QColor::fromHslF(static_cast<float>(h / 360.0), static_cast<float>(s / 100.0),
                                 static_cast<float>(l / 100.0), static_cast<float>(qBound(0, a, 255) / 255.0)).toRgb();
        return color.isValid();
    }

    static const QRegularExpression hsvRx(
        QStringLiteral("^hsva?\\s*\\(\\s*(-?\\d+(?:\\.\\d+)?)\\s*,\\s*(\\d+(?:\\.\\d+)?)%?\\s*,\\s*(\\d+(?:\\.\\d+)?)%?(?:\\s*,\\s*(\\d+(?:\\.\\d+)?))?\\s*\\)$"),
        QRegularExpression::CaseInsensitiveOption);
    if (const auto m = hsvRx.match(trimmed); m.hasMatch()) {
        const int h = ((qRound(m.captured(1).toDouble()) % 360) + 360) % 360;
        const double s = m.captured(2).toDouble();
        const double v = m.captured(3).toDouble();
        if (s < 0.0 || s > 100.0 || v < 0.0 || v > 100.0)
            return false;
        int a = 255;
        if (!m.captured(4).isEmpty()) {
            const double rawA = m.captured(4).toDouble();
            if (rawA < 0.0 || rawA > 255.0)
                return false;
            a = rawA <= 1.0 ? qRound(rawA * 255.0) : qRound(rawA);
        }
        color = QColor::fromHsvF(static_cast<float>(h / 360.0), static_cast<float>(s / 100.0),
                                 static_cast<float>(v / 100.0), static_cast<float>(qBound(0, a, 255) / 255.0)).toRgb();
        return color.isValid();
    }

    // Bare 6- or 8-digit hex without '#'
    static const QRegularExpression bareHex(QStringLiteral("^[0-9a-fA-F]{6}([0-9a-fA-F]{2})?$"));
    if (bareHex.match(trimmed).hasMatch()) {
        color = QColor(QLatin1Char('#') + trimmed);
        return color.isValid();
    }

    color = QColor(trimmed);
    return color.isValid();
}

bool isUtilityModule(StepType type)
{
    switch (type) {
    case StepType::TempPath:
    case StepType::PathInfo:
    case StepType::BuildPath:
    case StepType::SystemPath:
    case StepType::GenerateGuid:
    case StepType::RandomValue:
    case StepType::NumberCompare:
    case StepType::NumberConvert:
    case StepType::ColorOperation:
        return true;
    default:
        return false;
    }
}

QVector<ModuleField> utilityModuleFields(StepType type)
{
    if (type == StepType::TempPath) {
        return {
            choices("kind", QStringLiteral("生成类型"),
                    {{QStringLiteral("临时文件路径"), "file"}, {QStringLiteral("临时目录路径"), "dir"}}),
            field("prefix", QStringLiteral("名称前缀"), Kind::Text, "ap_"),
            field("extension", QStringLiteral("文件扩展名"), Kind::Text, ".tmp"),
            field("create", QStringLiteral("立即创建文件或目录"), Kind::Boolean, "false"),
            field("autoClean", QStringLiteral("程序退出时自动清理"), Kind::Boolean, "false"),
            field("baseDir", QStringLiteral("基准目录（留空使用系统临时目录）")),
            field("stopIfFail", QStringLiteral("失败后停止"), Kind::Boolean, "true"),
            field("result", QStringLiteral("生成路径"), Kind::Output),
            field("isSuccess", QStringLiteral("是否成功"), Kind::Output)};
    }
    if (type == StepType::PathInfo) {
        return {
            field("path", QStringLiteral("路径"), Kind::Text, {}, true),
            field("basePath", QStringLiteral("相对路径基准目录（可选）")),
            field("stopIfFail", QStringLiteral("失败后停止"), Kind::Boolean, "true"),
            field("dirName", QStringLiteral("所在目录"), Kind::Output),
            field("fileName", QStringLiteral("文件名"), Kind::Output),
            field("baseName", QStringLiteral("文件主名"), Kind::Output),
            field("extension", QStringLiteral("扩展名"), Kind::Output),
            field("drive", QStringLiteral("驱动器 / 根路径"), Kind::Output),
            field("parentDir", QStringLiteral("父目录"), Kind::Output),
            field("relativePath", QStringLiteral("相对路径"), Kind::Output),
            field("absolutePath", QStringLiteral("绝对路径"), Kind::Output),
            field("normalizedPath", QStringLiteral("规范化路径"), Kind::Output),
            field("uri", QStringLiteral("文件 URI"), Kind::Output),
            field("isSuccess", QStringLiteral("是否成功"), Kind::Output)};
    }
    if (type == StepType::BuildPath) {
        return {
            choices("base", QStringLiteral("基准目录"), systemFolderChoices(true, false)),
            field("basePath", QStringLiteral("自定义基准路径")),
            field("parts", QStringLiteral("子路径片段（每行一段）"), Kind::Multiline),
            field("expandEnv", QStringLiteral("展开环境变量 (%VAR%)"), Kind::Boolean, "true"),
            field("ensureExists", QStringLiteral("自动创建目录"), Kind::Boolean, "false"),
            field("stopIfFail", QStringLiteral("失败后停止"), Kind::Boolean, "true"),
            field("result", QStringLiteral("生成路径"), Kind::Output),
            field("isSuccess", QStringLiteral("是否成功"), Kind::Output)};
    }
    if (type == StepType::SystemPath) {
        return {
            choices("folder", QStringLiteral("系统路径"), systemFolderChoices(false, true)),
            field("envName", QStringLiteral("环境变量名称")),
            field("stopIfFail", QStringLiteral("失败后停止"), Kind::Boolean, "true"),
            field("result", QStringLiteral("路径"), Kind::Output),
            field("isSuccess", QStringLiteral("是否成功"), Kind::Output)};
    }
    if (type == StepType::GenerateGuid) {
        return {
            choices("format", QStringLiteral("格式"),
                    {{QStringLiteral("标准连字符 (D)"), "D"},
                     {QStringLiteral("32位无连字符 (N)"), "N"},
                     {QStringLiteral("大括号包裹 (B)"), "B"},
                     {QStringLiteral("圆括号包裹 (P)"), "P"},
                     {QStringLiteral("十六进制结构 (X)"), "X"}}),
            field("uppercase", QStringLiteral("转为大写"), Kind::Boolean, "false"),
            field("count", QStringLiteral("生成数量 (1–10000)"), Kind::Text, "1"),
            field("stopIfFail", QStringLiteral("失败后停止"), Kind::Boolean, "true"),
            field("result", QStringLiteral("GUID 结果"), Kind::Output),
            field("listResult", QStringLiteral("GUID 列表"), Kind::Output),
            field("isSuccess", QStringLiteral("是否成功"), Kind::Output)};
    }
    if (type == StepType::RandomValue) {
        return {
            choices("mode", QStringLiteral("随机类型"),
                    {{QStringLiteral("随机整数"), "integer"},
                     {QStringLiteral("随机小数"), "decimal"},
                     {QStringLiteral("随机文本"), "text"},
                     {QStringLiteral("随机列表项"), "listItem"}}),
            field("min", QStringLiteral("最小值"), Kind::Text, "0"),
            field("max", QStringLiteral("最大值"), Kind::Text, "100"),
            field("decimals", QStringLiteral("小数位数 (0–15)"), Kind::Text, "2"),
            field("length", QStringLiteral("文本长度"), Kind::Text, "8"),
            choices("charset", QStringLiteral("字符集"),
                    {{QStringLiteral("字母与数字"), "alnum"},
                     {QStringLiteral("小写字母"), "lower"},
                     {QStringLiteral("大写字母"), "upper"},
                     {QStringLiteral("大小写字母"), "letters"},
                     {QStringLiteral("纯数字"), "digits"},
                     {QStringLiteral("十六进制"), "hex"},
                     {QStringLiteral("可打印 ASCII"), "ascii"},
                     {QStringLiteral("自定义字符集"), "custom"}}),
            field("customChars", QStringLiteral("自定义字符集")),
            field("list", QStringLiteral("列表变量"), Kind::Variable),
            field("count", QStringLiteral("生成数量 (1–10000)"), Kind::Text, "1"),
            field("unique", QStringLiteral("不重复抽取"), Kind::Boolean, "false"),
            field("seed", QStringLiteral("随机种子（留空随机）")),
            field("stopIfFail", QStringLiteral("失败后停止"), Kind::Boolean, "true"),
            field("result", QStringLiteral("结果"), Kind::Output),
            field("listResult", QStringLiteral("结果列表"), Kind::Output),
            field("isSuccess", QStringLiteral("是否成功"), Kind::Output)};
    }
    if (type == StepType::NumberCompare) {
        return {
            choices("operation", QStringLiteral("比较方式"),
                    {{QStringLiteral("等于 (=)"), "eq"},
                     {QStringLiteral("不等于 (!=)"), "ne"},
                     {QStringLiteral("大于 (>)"), "gt"},
                     {QStringLiteral("大于等于 (>=)"), "ge"},
                     {QStringLiteral("小于 (<)"), "lt"},
                     {QStringLiteral("小于等于 (<=)"), "le"},
                     {QStringLiteral("在闭区间内 [min, max]"), "betweenInclusive"},
                     {QStringLiteral("在开区间内 (min, max)"), "betweenExclusive"},
                     {QStringLiteral("在区间外"), "outsideRange"}}),
            field("left", QStringLiteral("待比较数字"), Kind::Text, {}, true),
            field("right", QStringLiteral("目标数字")),
            field("min", QStringLiteral("区间下限")),
            field("max", QStringLiteral("区间上限")),
            field("tolerance", QStringLiteral("误差容差 (>= 0)"), Kind::Text, "0"),
            field("treatInvalidAsFalse", QStringLiteral("非数字或空值按 false 处理"), Kind::Boolean, "false"),
            field("stopIfFail", QStringLiteral("失败后停止"), Kind::Boolean, "true"),
            field("result", QStringLiteral("比较结果"), Kind::Output),
            field("isValid", QStringLiteral("输入是否有效"), Kind::Output),
            field("isSuccess", QStringLiteral("是否成功"), Kind::Output)};
    }
    if (type == StepType::NumberConvert) {
        return {
            choices("operation", QStringLiteral("转换方式"),
                    {{QStringLiteral("数字格式化"), "format"},
                     {QStringLiteral("转为整数"), "integer"},
                     {QStringLiteral("转为小数"), "decimal"},
                     {QStringLiteral("转为百分比"), "percent"},
                     {QStringLiteral("转为货币"), "currency"},
                     {QStringLiteral("进制转换"), "baseConvert"},
                     {QStringLiteral("中文大写金额"), "chineseAmount"},
                     {QStringLiteral("数值舍入 / 截断"), "round"}}),
            field("input", QStringLiteral("输入数字"), Kind::Text, {}, true),
            choices("fromBase", QStringLiteral("源进制"),
                    {{QStringLiteral("十进制 (10)"), "10"},
                     {QStringLiteral("二进制 (2)"), "2"},
                     {QStringLiteral("八进制 (8)"), "8"},
                     {QStringLiteral("十六进制 (16)"), "16"}}),
            choices("toBase", QStringLiteral("目标进制"),
                    {{QStringLiteral("十六进制 (16)"), "16"},
                     {QStringLiteral("十进制 (10)"), "10"},
                     {QStringLiteral("二进制 (2)"), "2"},
                     {QStringLiteral("八进制 (8)"), "8"}}),
            field("decimals", QStringLiteral("小数位数 (0–15)"), Kind::Text, "2"),
            choices("roundingMode", QStringLiteral("舍入模式"),
                    {{QStringLiteral("四舍五入"), "halfUp"},
                     {QStringLiteral("银行家舍入 (四舍六入五成双)"), "halfEven"},
                     {QStringLiteral("向下取整"), "floor"},
                     {QStringLiteral("向上取整"), "ceil"},
                     {QStringLiteral("直接截断"), "truncate"}}),
            field("thousands", QStringLiteral("千位分隔符"), Kind::Boolean, "false"),
            field("currencySymbol", QStringLiteral("货币符号"), Kind::Text, QStringLiteral("¥")),
            choices("culture", QStringLiteral("语言文化"),
                    {{QStringLiteral("不变文化 (C)"), "invariant"},
                     {QStringLiteral("中文 (zh-CN)"), "zhCN"},
                     {QStringLiteral("英文 (en-US)"), "enUS"}}),
            field("uppercase", QStringLiteral("进制字母大写"), Kind::Boolean, "true"),
            field("stopIfFail", QStringLiteral("失败后停止"), Kind::Boolean, "true"),
            field("result", QStringLiteral("转换文本"), Kind::Output),
            field("numericResult", QStringLiteral("数值结果"), Kind::Output),
            field("isSuccess", QStringLiteral("是否成功"), Kind::Output)};
    }
    if (type == StepType::ColorOperation) {
        return {
            choices("operation", QStringLiteral("操作类型"),
                    {{QStringLiteral("颜色解析与转换"), "convert"},
                     {QStringLiteral("颜色混合"), "mix"},
                     {QStringLiteral("变亮"), "lighten"},
                     {QStringLiteral("变暗"), "darken"},
                     {QStringLiteral("反色"), "invert"},
                     {QStringLiteral("灰度"), "grayscale"},
                     {QStringLiteral("设置透明度"), "setAlpha"}}),
            field("color", QStringLiteral("颜色"), Kind::Text, "#3366CC", true),
            field("color2", QStringLiteral("第二颜色（混合）"), Kind::Text, "#FFFFFF"),
            choices("outputFormat", QStringLiteral("输出格式"),
                    {{QStringLiteral("HEX (#RRGGBB)"), "hex"},
                     {QStringLiteral("HEX (#AARRGGBB)"), "hexAlpha"},
                     {QStringLiteral("RGB"), "rgb"},
                     {QStringLiteral("RGBA"), "rgba"},
                     {QStringLiteral("HSL"), "hsl"},
                     {QStringLiteral("HSV"), "hsv"},
                     {QStringLiteral("十进制 ARGB"), "decimal"}}),
            field("ratio", QStringLiteral("混合比例 (0–1)"), Kind::Text, "0.5"),
            field("amount", QStringLiteral("调整幅度 (0–1)"), Kind::Text, "0.2"),
            field("alpha", QStringLiteral("透明度 (0–255)"), Kind::Text, "255"),
            field("stopIfFail", QStringLiteral("失败后停止"), Kind::Boolean, "true"),
            field("result", QStringLiteral("结果颜色"), Kind::Output),
            field("hex", QStringLiteral("HEX"), Kind::Output),
            field("hexAlpha", QStringLiteral("HEX (含透明)"), Kind::Output),
            field("rgb", QStringLiteral("RGB"), Kind::Output),
            field("rgba", QStringLiteral("RGBA"), Kind::Output),
            field("hsl", QStringLiteral("HSL"), Kind::Output),
            field("hsv", QStringLiteral("HSV"), Kind::Output),
            field("red", QStringLiteral("红 (R)"), Kind::Output),
            field("green", QStringLiteral("绿 (G)"), Kind::Output),
            field("blue", QStringLiteral("蓝 (B)"), Kind::Output),
            field("alphaOut", QStringLiteral("透明度 (A)"), Kind::Output),
            field("hue", QStringLiteral("色相 (H)"), Kind::Output),
            field("saturation", QStringLiteral("饱和度 (S%)"), Kind::Output),
            field("lightness", QStringLiteral("亮度 (L%)"), Kind::Output),
            field("isSuccess", QStringLiteral("是否成功"), Kind::Output)};
    }
    return {};
}

QString validateUtilityModule(const Step& step)
{
    const auto isExprOrVar = [](const QString& value) {
        return value.startsWith(QStringLiteral("$=")) || value.startsWith(QStringLiteral("$$"))
            || (value.startsWith(QLatin1Char('{')) && value.endsWith(QLatin1Char('}')));
    };

    for (const auto& f : utilityModuleFields(step.type)) {
        const auto value = step.parameters.value(f.key, f.initial);
        if (f.required && value.isEmpty())
            return QStringLiteral("请填写%1。").arg(f.label);
        if (f.kind == Kind::Boolean && !QStringList{"true", "false"}.contains(value) && !isExprOrVar(value))
            return QStringLiteral("%1选项需要 true 或 false。").arg(f.label);
        if (f.kind == Kind::Variable || f.kind == Kind::Output) {
            if (!value.isEmpty() && !validVariableName(value))
                return QStringLiteral("变量名称无效：%1").arg(value);
        }
        if (f.kind == Kind::Choice) {
            bool valid = false;
            for (const auto& c : f.choices)
                if (c.second == value) valid = true;
            if (!valid)
                return QStringLiteral("选项无效：%1").arg(f.label);
        }
    }

    if (step.type == StepType::SystemPath && step.parameters.value("folder", "desktop") == "envVar"
        && step.parameters.value("envName").trimmed().isEmpty()) {
        return QStringLiteral("请填写环境变量名称。");
    }
    if (step.type == StepType::BuildPath && step.parameters.value("base", "custom") == "custom"
        && step.parameters.value("basePath").trimmed().isEmpty()
        && step.parameters.value("parts").trimmed().isEmpty()) {
        return QStringLiteral("请填写自定义基准路径或子路径片段。");
    }
    if (step.type == StepType::GenerateGuid) {
        const auto countText = step.parameters.value("count", "1");
        if (!isExprOrVar(countText)) {
            bool ok = false;
            const int count = countText.toInt(&ok);
            if (!ok || count < 1 || count > 10000)
                return QStringLiteral("生成数量应为 1–10000 的整数。");
        }
    }
    if (step.type == StepType::RandomValue) {
        const auto mode = step.parameters.value("mode", "integer");
        const auto countText = step.parameters.value("count", "1");
        if (!isExprOrVar(countText)) {
            bool ok = false;
            const int count = countText.toInt(&ok);
            if (!ok || count < 1 || count > 10000)
                return QStringLiteral("生成数量应为 1–10000 的整数。");
        }
        if (mode == "text" && step.parameters.value("charset", "alnum") == "custom"
            && step.parameters.value("customChars").isEmpty()) {
            return QStringLiteral("请填写自定义字符集。");
        }
        if (mode == "listItem" && step.parameters.value("list").isEmpty()) {
            return QStringLiteral("请选择列表变量。");
        }
    }
    if (step.type == StepType::NumberCompare) {
        const auto op = step.parameters.value("operation", "eq");
        const bool isRange = op == "betweenInclusive" || op == "betweenExclusive" || op == "outsideRange";
        if (!isRange && step.parameters.value("right").trimmed().isEmpty())
            return QStringLiteral("请填写目标数字。");
        if (isRange && (step.parameters.value("min").trimmed().isEmpty()
                        || step.parameters.value("max").trimmed().isEmpty())) {
            return QStringLiteral("请填写区间下限和上限。");
        }
    }
    if (step.type == StepType::ColorOperation) {
        const auto op = step.parameters.value("operation", "convert");
        if (op == "mix" && step.parameters.value("color2").trimmed().isEmpty())
            return QStringLiteral("请填写第二颜色。");
    }
    return {};
}

bool executeUtilityModule(const Step& step, ExecutionContext& context, QString& error,
                          const ModuleServices& services)
{
    error.clear();
    UtilOp op(step, context, error);
    const auto validation = validateUtilityModule(step);
    if (!validation.isEmpty())
        return op.fail(validation);

    if (services.cancelled && services.cancelled())
        return op.fail(QStringLiteral("操作已取消。"));

    const bool stopIfFail = op.flag("stopIfFail");
    if (!op.ok)
        return false;

    // 1. TempPath
    if (step.type == StepType::TempPath) {
        const auto kind = op.raw("kind");
        const auto prefix = op.text("prefix");
        const auto extRaw = op.text("extension").trimmed();
        const bool create = op.flag("create");
        const bool autoClean = op.flag("autoClean");
        const auto baseDirRaw = op.text("baseDir").trimmed();
        if (!op.ok)
            return false;

        if (hasInvalidFileNameFragment(prefix))
            return op.failOrRecover(QStringLiteral("临时名称前缀包含非法路径字符。"), stopIfFail);

        QString extension;
        if (kind == "file" && !extRaw.isEmpty()) {
            QString cleaned = extRaw;
            while (cleaned.startsWith(QLatin1Char('.')))
                cleaned.remove(0, 1);
            if (cleaned.isEmpty() || hasInvalidFileNameFragment(cleaned))
                return op.failOrRecover(QStringLiteral("文件扩展名无效。"), stopIfFail);
            extension = QLatin1Char('.') + cleaned;
        }

        const QString baseDir = baseDirRaw.isEmpty()
            ? QDir::cleanPath(QDir::tempPath())
            : QDir::cleanPath(expandWindowsEnvVars(baseDirRaw));
        const QString token = QUuid::createUuid().toString(QUuid::Id128);
        const QString fileName = prefix + token + extension;
        const QString fullPath = QDir::toNativeSeparators(QDir(baseDir).filePath(fileName));

        if (create) {
            if (services.cancelled && services.cancelled())
                return op.fail(QStringLiteral("操作已取消。"));
            if (kind == "dir") {
                if (!QDir().mkpath(fullPath))
                    return op.failOrRecover(QStringLiteral("无法创建临时目录：%1").arg(fullPath), stopIfFail);
            } else {
                if (!QDir().mkpath(baseDir))
                    return op.failOrRecover(QStringLiteral("无法创建基准目录：%1").arg(baseDir), stopIfFail);
                QFile file(fullPath);
                if (!file.open(QIODevice::WriteOnly | QIODevice::NewOnly))
                    return op.failOrRecover(QStringLiteral("无法创建临时文件：%1").arg(file.errorString()), stopIfFail);
                file.close();
            }
        }
        if (autoClean)
            registerAutoCleanTempPath(fullPath);
        return op.commitOutputs({{"result", fullPath}, {"isSuccess", true}});
    }

    // 2. PathInfo
    if (step.type == StepType::PathInfo) {
        const auto rawPath = op.text("path").trimmed();
        const auto rawBase = op.text("basePath").trimmed();
        if (!op.ok)
            return false;
        if (rawPath.isEmpty() || rawPath.contains(QChar::Null))
            return op.failOrRecover(QStringLiteral("路径为空或包含无效字符。"), stopIfFail);

        QString cleaned = QDir::cleanPath(rawPath);
        const QString drive = extractDriveOrRoot(cleaned);
        QString stripped = cleaned;
        const bool isRoot = (cleaned == QStringLiteral("/"))
            || (cleaned.size() == 3 && cleaned[0].isLetter() && cleaned[1] == QLatin1Char(':') && cleaned[2] == QLatin1Char('/'))
            || (cleaned.size() == 2 && cleaned[0].isLetter() && cleaned[1] == QLatin1Char(':'));
        if (!isRoot && stripped.endsWith(QLatin1Char('/')))
            stripped.chop(1);

        const QFileInfo info(stripped);
        const QString absolutePath = QDir::toNativeSeparators(QDir::cleanPath(info.absoluteFilePath()));
        const QString normalizedPath = QDir::toNativeSeparators(cleaned);

        QString fileName;
        QString baseName;
        QString extension;
        QString dirName;
        QString parentDir;

        if (isRoot) {
            dirName = QDir::toNativeSeparators(cleaned.endsWith(QLatin1Char('/')) ? cleaned : (cleaned + QLatin1Char('/')));
            parentDir.clear();
        } else {
            fileName = info.fileName();
            const qsizetype dot = fileName.lastIndexOf(QLatin1Char('.'));
            if (dot >= 0 && dot < fileName.size() - 1) {
                baseName = fileName.left(dot);
                extension = fileName.mid(dot);
            } else {
                baseName = fileName;
                extension.clear();
            }
            const QString rawDir = info.path();
            dirName = (rawDir == QStringLiteral(".") && !rawPath.startsWith(QStringLiteral(".")))
                ? QString()
                : QDir::toNativeSeparators(QDir::cleanPath(rawDir));
            QDir parent = QFileInfo(info.absoluteFilePath()).dir();
            parentDir = QDir::toNativeSeparators(QDir::cleanPath(parent.absolutePath()));
        }

        const QDir baseDir(rawBase.isEmpty() ? QDir::currentPath() : QDir::cleanPath(rawBase));
        const QString relativePath = QDir::toNativeSeparators(baseDir.relativeFilePath(info.absoluteFilePath()));
        const QString uri = QUrl::fromLocalFile(info.absoluteFilePath()).toString();

        return op.commitOutputs({
            {"dirName", dirName},
            {"fileName", fileName},
            {"baseName", baseName},
            {"extension", extension},
            {"drive", drive},
            {"parentDir", parentDir},
            {"relativePath", relativePath},
            {"absolutePath", absolutePath},
            {"normalizedPath", normalizedPath},
            {"uri", uri},
            {"isSuccess", true}});
    }

    // 3. BuildPath
    if (step.type == StepType::BuildPath) {
        const auto baseKind = op.raw("base");
        auto basePath = op.text("basePath").trimmed();
        const auto partsText = op.text("parts");
        const bool expandEnv = op.flag("expandEnv");
        const bool ensureExists = op.flag("ensureExists");
        if (!op.ok)
            return false;

        QString combined;
        if (baseKind == QStringLiteral("custom")) {
            combined = expandEnv ? expandWindowsEnvVars(basePath) : basePath;
        } else {
            QString folderErr;
            if (!resolveSystemFolder(baseKind, {}, combined, folderErr))
                return op.failOrRecover(folderErr, stopIfFail);
        }

        const auto lines = partsText.split(QRegularExpression(QStringLiteral("\\r?\\n")), Qt::SkipEmptyParts);
        for (const auto& rawLine : lines) {
            auto segment = rawLine.trimmed();
            if (segment.isEmpty())
                continue;
            if (expandEnv)
                segment = expandWindowsEnvVars(segment);
            if (combined.isEmpty()) {
                combined = segment;
            } else {
                while (segment.startsWith(QLatin1Char('/')) || segment.startsWith(QLatin1Char('\\')))
                    segment.remove(0, 1);
                combined = QDir(combined).filePath(segment);
            }
        }

        if (combined.trimmed().isEmpty())
            return op.failOrRecover(QStringLiteral("生成的路径为空。"), stopIfFail);

        const QString finalPath = QDir::toNativeSeparators(QDir::cleanPath(combined));
        if (ensureExists) {
            if (services.cancelled && services.cancelled())
                return op.fail(QStringLiteral("操作已取消。"));
            if (!QDir().mkpath(finalPath))
                return op.failOrRecover(QStringLiteral("无法创建目录：%1").arg(finalPath), stopIfFail);
        }
        return op.commitOutputs({{"result", finalPath}, {"isSuccess", true}});
    }

    // 4. SystemPath
    if (step.type == StepType::SystemPath) {
        const auto folder = op.raw("folder");
        const auto envName = op.text("envName");
        if (!op.ok)
            return false;
        QString resolved;
        QString folderErr;
        if (!resolveSystemFolder(folder, envName, resolved, folderErr))
            return op.failOrRecover(folderErr, stopIfFail);
        return op.commitOutputs({{"result", resolved}, {"isSuccess", true}});
    }

    // 5. GenerateGuid
    if (step.type == StepType::GenerateGuid) {
        const auto format = op.raw("format");
        const bool uppercase = op.flag("uppercase");
        const auto countVar = op.value("count");
        if (!op.ok)
            return false;

        double countNum = 0;
        if (!parseStrictNumber(countVar, countNum) || std::floor(countNum) != countNum || countNum < 1 || countNum > 10000)
            return op.failOrRecover(QStringLiteral("生成数量应为 1–10000 的整数。"), stopIfFail);
        const int count = static_cast<int>(countNum);

        QVariantList list;
        QStringList texts;
        list.reserve(count);
        texts.reserve(count);
        for (int i = 0; i < count; ++i) {
            const auto text = formatGuidString(QUuid::createUuid(), format, uppercase);
            list.append(text);
            texts.append(text);
        }
        return op.commitOutputs({
            {"result", count == 1 ? texts.first() : texts.join(QStringLiteral("\n"))},
            {"listResult", list},
            {"isSuccess", true}});
    }

    // 6. RandomValue
    if (step.type == StepType::RandomValue) {
        const auto mode = op.raw("mode");
        const auto countVar = op.value("count");
        const bool unique = op.flag("unique");
        const auto seedText = op.text("seed").trimmed();
        if (!op.ok)
            return false;

        double countNum = 0;
        if (!parseStrictNumber(countVar, countNum) || std::floor(countNum) != countNum || countNum < 1 || countNum > 10000)
            return op.failOrRecover(QStringLiteral("生成数量应为 1–10000 的整数。"), stopIfFail);
        const int count = static_cast<int>(countNum);

        std::mt19937_64 engine;
        if (!seedText.isEmpty()) {
            bool seedOk = false;
            const qint64 seed = seedText.toLongLong(&seedOk);
            if (!seedOk)
                return op.failOrRecover(QStringLiteral("随机种子必须为整数。"), stopIfFail);
            engine.seed(static_cast<std::uint64_t>(seed));
        } else {
            std::random_device rd;
            std::seed_seq seq{rd(), rd(), rd(), rd()};
            engine.seed(seq);
        }

        QVariantList results;
        results.reserve(count);

        if (mode == QStringLiteral("integer")) {
            double minD = 0, maxD = 0;
            const auto minV = op.value("min");
            const auto maxV = op.value("max");
            if (!op.ok)
                return false;
            if (!parseStrictNumber(minV, minD) || !parseStrictNumber(maxV, maxD)
                || std::floor(minD) != minD || std::floor(maxD) != maxD) {
                return op.failOrRecover(QStringLiteral("最小值和最大值必须为整数。"), stopIfFail);
            }
            const qint64 lo = static_cast<qint64>(minD);
            const qint64 hi = static_cast<qint64>(maxD);
            if (lo > hi)
                return op.failOrRecover(QStringLiteral("最小值不能大于最大值。"), stopIfFail);

            if (unique) {
                const quint64 span = static_cast<quint64>(hi - lo) + 1ULL;
                if (static_cast<quint64>(count) > span)
                    return op.failOrRecover(QStringLiteral("不重复抽取数量超过整数区间大小。"), stopIfFail);
                if (span <= 100000ULL) {
                    QVector<qint64> pool;
                    pool.reserve(static_cast<qsizetype>(span));
                    for (qint64 v = lo; v <= hi; ++v)
                        pool.append(v);
                    std::shuffle(pool.begin(), pool.end(), engine);
                    for (int i = 0; i < count; ++i)
                        results.append(pool[i]);
                } else {
                    QSet<qint64> seen;
                    std::uniform_int_distribution<qint64> dist(lo, hi);
                    while (results.size() < count) {
                        const qint64 candidate = dist(engine);
                        if (!seen.contains(candidate)) {
                            seen.insert(candidate);
                            results.append(candidate);
                        }
                    }
                }
            } else {
                std::uniform_int_distribution<qint64> dist(lo, hi);
                for (int i = 0; i < count; ++i)
                    results.append(dist(engine));
            }
        } else if (mode == QStringLiteral("decimal")) {
            double lo = 0, hi = 0, decD = 2;
            const auto minV = op.value("min");
            const auto maxV = op.value("max");
            const auto decV = op.value("decimals");
            if (!op.ok)
                return false;
            if (!parseStrictNumber(minV, lo) || !parseStrictNumber(maxV, hi)
                || !parseStrictNumber(decV, decD) || std::floor(decD) != decD || decD < 0 || decD > 15) {
                return op.failOrRecover(QStringLiteral("小数区间或位数参数无效。"), stopIfFail);
            }
            if (lo > hi)
                return op.failOrRecover(QStringLiteral("最小值不能大于最大值。"), stopIfFail);
            const int decimals = static_cast<int>(decD);
            std::uniform_real_distribution<double> dist(lo, hi);
            for (int i = 0; i < count; ++i) {
                const double val = applyRounding(dist(engine), decimals, QStringLiteral("halfUp"));
                results.append(val);
            }
        } else if (mode == QStringLiteral("text")) {
            double lenD = 0;
            const auto lenV = op.value("length");
            const auto charsetKey = op.raw("charset");
            const auto customChars = op.text("customChars");
            if (!op.ok)
                return false;
            if (!parseStrictNumber(lenV, lenD) || std::floor(lenD) != lenD || lenD < 1 || lenD > 100000)
                return op.failOrRecover(QStringLiteral("随机文本长度应为 1–100000 的整数。"), stopIfFail);
            const int length = static_cast<int>(lenD);

            QString alphabet;
            if (charsetKey == "lower") alphabet = QStringLiteral("abcdefghijklmnopqrstuvwxyz");
            else if (charsetKey == "upper") alphabet = QStringLiteral("ABCDEFGHIJKLMNOPQRSTUVWXYZ");
            else if (charsetKey == "letters") alphabet = QStringLiteral("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ");
            else if (charsetKey == "digits") alphabet = QStringLiteral("0123456789");
            else if (charsetKey == "hex") alphabet = QStringLiteral("0123456789abcdef");
            else if (charsetKey == "ascii") {
                for (int c = 33; c <= 126; ++c) alphabet.append(QLatin1Char(static_cast<char>(c)));
            } else if (charsetKey == "custom") alphabet = customChars;
            else alphabet = QStringLiteral("0123456789abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ");

            if (alphabet.isEmpty())
                return op.failOrRecover(QStringLiteral("字符集不能为空。"), stopIfFail);

            std::uniform_int_distribution<qsizetype> dist(0, alphabet.size() - 1);
            for (int i = 0; i < count; ++i) {
                QString generated;
                generated.reserve(length);
                for (int j = 0; j < length; ++j)
                    generated.append(alphabet[dist(engine)]);
                results.append(generated);
            }
        } else if (mode == QStringLiteral("listItem")) {
            const auto listName = op.raw("list");
            const auto listVal = context.values().value(listName);
            if (listVal.metaType().id() != QMetaType::QVariantList)
                return op.failOrRecover(QStringLiteral("请选择有效的列表变量。"), stopIfFail);
            const auto items = listVal.toList();
            if (items.isEmpty())
                return op.failOrRecover(QStringLiteral("列表为空，无法随机抽取。"), stopIfFail);

            if (unique) {
                if (count > items.size())
                    return op.failOrRecover(QStringLiteral("不重复抽取数量大于列表长度。"), stopIfFail);
                QVector<qsizetype> indices(items.size());
                for (qsizetype i = 0; i < items.size(); ++i)
                    indices[i] = i;
                std::shuffle(indices.begin(), indices.end(), engine);
                for (int i = 0; i < count; ++i)
                    results.append(items[indices[i]]);
            } else {
                std::uniform_int_distribution<qsizetype> dist(0, items.size() - 1);
                for (int i = 0; i < count; ++i)
                    results.append(items[dist(engine)]);
            }
        }

        return op.commitOutputs({
            {"result", results.isEmpty() ? QVariant() : results.first()},
            {"listResult", results},
            {"isSuccess", true}});
    }

    // 7. NumberCompare
    if (step.type == StepType::NumberCompare) {
        const auto method = op.raw("operation");
        const auto leftVar = op.value("left");
        const auto tolVar = op.value("tolerance");
        const bool treatInvalidAsFalse = op.flag("treatInvalidAsFalse");
        if (!op.ok)
            return false;

        double tolerance = 0;
        if (!parseStrictNumber(tolVar, tolerance) || tolerance < 0.0)
            return op.failOrRecover(QStringLiteral("误差容差必须为大于等于 0 的数字。"), stopIfFail,
                                    {{"result", false}, {"isValid", false}});

        const bool isRange = method == "betweenInclusive" || method == "betweenExclusive" || method == "outsideRange";
        double leftNum = 0, rightNum = 0, minNum = 0, maxNum = 0;
        bool validInputs = parseStrictNumber(leftVar, leftNum);

        if (isRange) {
            const auto minVar = op.value("min");
            const auto maxVar = op.value("max");
            if (!op.ok)
                return false;
            validInputs = validInputs && parseStrictNumber(minVar, minNum) && parseStrictNumber(maxVar, maxNum);
        } else {
            const auto rightVar = op.value("right");
            if (!op.ok)
                return false;
            validInputs = validInputs && parseStrictNumber(rightVar, rightNum);
        }

        if (!validInputs) {
            if (treatInvalidAsFalse)
                return op.commitOutputs({{"result", false}, {"isValid", false}, {"isSuccess", true}});
            return op.failOrRecover(QStringLiteral("比较输入不是有效数字。"), stopIfFail,
                                    {{"result", false}, {"isValid", false}});
        }

        if (isRange && minNum > maxNum)
            return op.failOrRecover(QStringLiteral("区间下限不能大于区间上限。"), stopIfFail,
                                    {{"result", false}, {"isValid", false}});

        bool matched = false;
        if (method == "eq") matched = std::abs(leftNum - rightNum) <= tolerance;
        else if (method == "ne") matched = std::abs(leftNum - rightNum) > tolerance;
        else if (method == "gt") matched = leftNum > rightNum + tolerance;
        else if (method == "ge") matched = leftNum >= rightNum - tolerance;
        else if (method == "lt") matched = leftNum < rightNum - tolerance;
        else if (method == "le") matched = leftNum <= rightNum + tolerance;
        else if (method == "betweenInclusive") matched = leftNum >= minNum - tolerance && leftNum <= maxNum + tolerance;
        else if (method == "betweenExclusive") matched = leftNum > minNum + tolerance && leftNum < maxNum - tolerance;
        else if (method == "outsideRange") matched = leftNum < minNum - tolerance || leftNum > maxNum + tolerance;

        return op.commitOutputs({{"result", matched}, {"isValid", true}, {"isSuccess", true}});
    }

    // 8. NumberConvert
    if (step.type == StepType::NumberConvert) {
        const auto method = op.raw("operation");
        const auto inputVar = op.value("input");
        const auto decVar = op.value("decimals");
        const auto roundingMode = op.raw("roundingMode");
        const bool thousands = op.flag("thousands");
        const auto currencySymbol = op.text("currencySymbol");
        const auto culture = op.raw("culture");
        const bool uppercase = op.flag("uppercase");
        if (!op.ok)
            return false;

        if (method == QStringLiteral("baseConvert")) {
            const int fromBase = op.raw("fromBase").toInt();
            const int toBase = op.raw("toBase").toInt();
            auto rawText = ExecutionContext::text(inputVar).trimmed();
            bool negative = false;
            if (rawText.startsWith(QLatin1Char('-'))) {
                negative = true;
                rawText.remove(0, 1);
            } else if (rawText.startsWith(QLatin1Char('+'))) {
                rawText.remove(0, 1);
            }
            if (fromBase == 16 && rawText.startsWith(QStringLiteral("0x"), Qt::CaseInsensitive))
                rawText.remove(0, 2);
            else if (fromBase == 2 && rawText.startsWith(QStringLiteral("0b"), Qt::CaseInsensitive))
                rawText.remove(0, 2);
            else if (fromBase == 8 && rawText.startsWith(QStringLiteral("0o"), Qt::CaseInsensitive))
                rawText.remove(0, 2);

            bool ok = false;
            const quint64 magnitude = rawText.toULongLong(&ok, fromBase);
            if (!ok || (negative && magnitude > static_cast<quint64>(std::numeric_limits<qint64>::max())))
                return op.failOrRecover(QStringLiteral("进制转换输入无效或超出 64 位整数范围。"), stopIfFail);

            QString converted = QString::number(magnitude, toBase);
            if (uppercase)
                converted = converted.toUpper();
            if (negative && magnitude != 0)
                converted.prepend(QLatin1Char('-'));
            const qint64 signedVal = negative ? -static_cast<qint64>(magnitude) : static_cast<qint64>(magnitude);
            return op.commitOutputs({{"result", converted}, {"numericResult", signedVal}, {"isSuccess", true}});
        }

        double number = 0;
        if (!parseStrictNumber(inputVar, number))
            return op.failOrRecover(QStringLiteral("输入不是有效数字。"), stopIfFail);

        double decD = 2;
        if (!parseStrictNumber(decVar, decD) || std::floor(decD) != decD || decD < 0 || decD > 15)
            return op.failOrRecover(QStringLiteral("小数位数应为 0–15 的整数。"), stopIfFail);
        const int decimals = static_cast<int>(decD);

        if (method == QStringLiteral("chineseAmount")) {
            QString chineseErr;
            const auto chinese = formatChineseCurrency(number, chineseErr);
            if (!chineseErr.isEmpty())
                return op.failOrRecover(chineseErr, stopIfFail);
            return op.commitOutputs({
                {"result", chinese},
                {"numericResult", applyRounding(number, 2, QStringLiteral("halfUp"))},
                {"isSuccess", true}});
        }

        if (method == QStringLiteral("integer")) {
            const double rounded = applyRounding(number, 0, roundingMode);
            if (rounded < static_cast<double>(std::numeric_limits<qint64>::min())
                || rounded > static_cast<double>(std::numeric_limits<qint64>::max())) {
                return op.failOrRecover(QStringLiteral("整数结果超出范围。"), stopIfFail);
            }
            const qint64 intVal = static_cast<qint64>(rounded);
            const QString formatted = thousands ? formatNumberText(rounded, 0, true, culture) : QString::number(intVal);
            return op.commitOutputs({{"result", formatted}, {"numericResult", intVal}, {"isSuccess", true}});
        }

        if (method == QStringLiteral("percent")) {
            const double pct = applyRounding(number * 100.0, decimals, roundingMode);
            const QString formatted = formatNumberText(pct, decimals, thousands, culture) + QLatin1Char('%');
            return op.commitOutputs({{"result", formatted}, {"numericResult", pct}, {"isSuccess", true}});
        }

        if (method == QStringLiteral("currency")) {
            const double rounded = applyRounding(number, decimals, roundingMode);
            const bool neg = rounded < 0.0;
            const QString body = formatNumberText(std::abs(rounded), decimals, thousands, culture);
            const QString formatted = (neg ? QStringLiteral("-") : QString()) + currencySymbol + body;
            return op.commitOutputs({{"result", formatted}, {"numericResult", rounded}, {"isSuccess", true}});
        }

        // format / decimal / round
        const double rounded = applyRounding(number, decimals, roundingMode);
        const QString formatted = formatNumberText(rounded, decimals, thousands, culture);
        return op.commitOutputs({{"result", formatted}, {"numericResult", rounded}, {"isSuccess", true}});
    }

    // 9. ColorOperation
    if (step.type == StepType::ColorOperation) {
        const auto method = op.raw("operation");
        const auto colorText = op.text("color");
        const auto outputFormat = op.raw("outputFormat");
        if (!op.ok)
            return false;

        QColor color;
        if (!parseColorValue(colorText, color))
            return op.failOrRecover(QStringLiteral("无法解析颜色：%1").arg(colorText), stopIfFail);

        QColor outColor = color;
        if (method == QStringLiteral("mix")) {
            const auto color2Text = op.text("color2");
            const auto ratioVar = op.value("ratio");
            if (!op.ok)
                return false;
            QColor color2;
            if (!parseColorValue(color2Text, color2))
                return op.failOrRecover(QStringLiteral("无法解析第二颜色：%1").arg(color2Text), stopIfFail);
            double ratio = 0.5;
            if (!parseStrictNumber(ratioVar, ratio) || ratio < 0.0 || ratio > 1.0)
                return op.failOrRecover(QStringLiteral("混合比例应为 0–1 的数字。"), stopIfFail);
            outColor = QColor(
                qRound(color.red() * (1.0 - ratio) + color2.red() * ratio),
                qRound(color.green() * (1.0 - ratio) + color2.green() * ratio),
                qRound(color.blue() * (1.0 - ratio) + color2.blue() * ratio),
                qRound(color.alpha() * (1.0 - ratio) + color2.alpha() * ratio));
        } else if (method == QStringLiteral("lighten") || method == QStringLiteral("darken")) {
            const auto amountVar = op.value("amount");
            if (!op.ok)
                return false;
            double amount = 0.2;
            if (!parseStrictNumber(amountVar, amount) || amount < 0.0 || amount > 1.0)
                return op.failOrRecover(QStringLiteral("调整幅度应为 0–1 的数字。"), stopIfFail);
            float h = 0, s = 0, l = 0, a = 1;
            color.getHslF(&h, &s, &l, &a);
            if (h < 0.0f) h = 0.0f;
            const float delta = static_cast<float>(amount);
            const float nextL = (method == QStringLiteral("lighten")) ? qBound(0.0f, l + delta, 1.0f) : qBound(0.0f, l - delta, 1.0f);
            outColor = QColor::fromHslF(h, s, nextL, a).toRgb();
        } else if (method == QStringLiteral("invert")) {
            outColor = QColor(255 - color.red(), 255 - color.green(), 255 - color.blue(), color.alpha());
        } else if (method == QStringLiteral("grayscale")) {
            const int gray = qGray(color.rgb());
            outColor = QColor(gray, gray, gray, color.alpha());
        } else if (method == QStringLiteral("setAlpha")) {
            const auto alphaVar = op.value("alpha");
            if (!op.ok)
                return false;
            double alphaNum = 255;
            if (!parseStrictNumber(alphaVar, alphaNum) || alphaNum < 0.0 || alphaNum > 255.0)
                return op.failOrRecover(QStringLiteral("透明度应为 0–255 的数字。"), stopIfFail);
            outColor.setAlpha(qRound(alphaNum));
        }

        int h = 0, s = 0, l = 0;
        outColor.getHsl(&h, &s, &l);
        if (h < 0) h = 0;

        return op.commitOutputs({
            {"result", formatColorOutput(outColor, outputFormat)},
            {"hex", formatColorOutput(outColor, QStringLiteral("hex"))},
            {"hexAlpha", formatColorOutput(outColor, QStringLiteral("hexAlpha"))},
            {"rgb", formatColorOutput(outColor, QStringLiteral("rgb"))},
            {"rgba", formatColorOutput(outColor, QStringLiteral("rgba"))},
            {"hsl", formatColorOutput(outColor, QStringLiteral("hsl"))},
            {"hsv", formatColorOutput(outColor, QStringLiteral("hsv"))},
            {"red", outColor.red()},
            {"green", outColor.green()},
            {"blue", outColor.blue()},
            {"alphaOut", outColor.alpha()},
            {"hue", h},
            {"saturation", qRound(s * 100.0 / 255.0)},
            {"lightness", qRound(l * 100.0 / 255.0)},
            {"isSuccess", true}});
    }

    return op.fail(QStringLiteral("未知工具模块类型。"));
}

namespace {
QMutex g_autoCleanMutex;
QStringList g_autoCleanPaths;
}

void registerAutoCleanTempPath(const QString& path)
{
    if (path.trimmed().isEmpty())
        return;
    QMutexLocker lock(&g_autoCleanMutex);
    if (!g_autoCleanPaths.contains(path))
        g_autoCleanPaths.append(path);
}

int autoCleanTempPathCount()
{
    QMutexLocker lock(&g_autoCleanMutex);
    return static_cast<int>(g_autoCleanPaths.size());
}

int cleanupAutoTempPaths()
{
    QStringList paths;
    {
        QMutexLocker lock(&g_autoCleanMutex);
        paths = std::move(g_autoCleanPaths);
        g_autoCleanPaths.clear();
    }
    int removed = 0;
    for (const auto& p : paths) {
        const QFileInfo fi(p);
        if (!fi.exists())
            continue;
        if (fi.isDir()) {
            if (QDir(p).removeRecursively())
                ++removed;
        } else {
            if (QFile::remove(p))
                ++removed;
        }
    }
    return removed;
}

} // namespace ap

#include "visionmodules.h"

#include <QApplication>
#include <QBuffer>
#include <QClipboard>
#include <QColor>
#include <QCoreApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QImage>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QPainter>
#include <QRegularExpression>
#include <QSaveFile>
#include <QScreen>
#include <QVariantList>
#include <QVariantMap>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <limits>
#include <numeric>
#include <vector>

#include <windows.h>
#include <roapi.h>
#include <winrt/base.h>
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.Globalization.h>
#include <winrt/Windows.Graphics.Imaging.h>
#include <winrt/Windows.Media.Ocr.h>
#include <winrt/Windows.Storage.Streams.h>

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

class VisOp {
public:
    VisOp(const Step& step, ExecutionContext& context, QString& error)
        : step(step), context(context), error(error) {}

    QString raw(const QString& key) const
    {
        if (step.parameters.contains(key))
            return step.parameters.value(key);
        for (const auto& f : visionModuleFields(step.type)) {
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

// ============================================================================
// Desktop / Image Loading Helpers
// ============================================================================

QImage captureDesktopRect(const QRect& rect)
{
    if (rect.width() <= 0 || rect.height() <= 0)
        return {};
    const HDC desktop = GetDC(nullptr);
    if (!desktop)
        return {};
    const HDC memory = CreateCompatibleDC(desktop);
    if (!memory) {
        ReleaseDC(nullptr, desktop);
        return {};
    }
    const HBITMAP bitmap = CreateCompatibleBitmap(desktop, rect.width(), rect.height());
    if (!bitmap) {
        DeleteDC(memory);
        ReleaseDC(nullptr, desktop);
        return {};
    }
    const HGDIOBJ previous = SelectObject(memory, bitmap);
    const BOOL copied = BitBlt(memory, 0, 0, rect.width(), rect.height(), desktop,
                               rect.left(), rect.top(), SRCCOPY | CAPTUREBLT);
    QImage image;
    if (copied) {
        image = QImage(rect.size(), QImage::Format_ARGB32);
        BITMAPINFO info{};
        info.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
        info.bmiHeader.biWidth = rect.width();
        info.bmiHeader.biHeight = -rect.height();
        info.bmiHeader.biPlanes = 1;
        info.bmiHeader.biBitCount = 32;
        info.bmiHeader.biCompression = BI_RGB;
        if (GetDIBits(memory, bitmap, 0, static_cast<UINT>(rect.height()), image.bits(),
                      &info, DIB_RGB_COLORS) != static_cast<int>(rect.height())) {
            image = {};
        } else {
            for (int y = 0; y < image.height(); ++y) {
                auto* pixels = reinterpret_cast<QRgb*>(image.scanLine(y));
                for (int x = 0; x < image.width(); ++x)
                    pixels[x] |= 0xff000000u;
            }
        }
    }
    SelectObject(memory, previous);
    DeleteObject(bitmap);
    DeleteDC(memory);
    ReleaseDC(nullptr, desktop);
    return image;
}

QRect virtualDesktopRect()
{
    const int vx = GetSystemMetrics(SM_XVIRTUALSCREEN);
    const int vy = GetSystemMetrics(SM_YVIRTUALSCREEN);
    const int vw = GetSystemMetrics(SM_CXVIRTUALSCREEN);
    const int vh = GetSystemMetrics(SM_CYVIRTUALSCREEN);
    if (vw > 0 && vh > 0)
        return QRect(vx, vy, vw, vh);
    if (auto* screen = QGuiApplication::primaryScreen())
        return screen->geometry();
    return QRect(0, 0, 1920, 1080);
}

bool resolveImageSource(VisOp& op, const QString& sourceType, const QString& imageKey,
                        const QString& regionKey, QImage& outImage, QPoint& outOrigin, QString& err)
{
    outOrigin = QPoint(0, 0);
    if (sourceType == "variable") {
        const auto name = op.raw(imageKey).trimmed();
        const auto var = op.context.values().contains(name) ? op.context.values().value(name) : op.value(imageKey);
        if (!op.ok)
            return false;
        outImage = var.value<QImage>();
        if (outImage.isNull() && var.metaType().id() == QMetaType::QByteArray)
            outImage = QImage::fromData(var.toByteArray());
        if (outImage.isNull()) {
            err = QStringLiteral("图片变量为空或不是有效图片。");
            return false;
        }
        return true;
    }
    if (sourceType == "file") {
        const auto path = op.text(imageKey).trimmed();
        if (!op.ok)
            return false;
        if (path.isEmpty() || !QFileInfo::exists(path)) {
            err = QStringLiteral("图片文件不存在：%1").arg(path);
            return false;
        }
        outImage = QImage(path);
        if (outImage.isNull()) {
            err = QStringLiteral("无法加载图片文件：%1").arg(path);
            return false;
        }
        return true;
    }
    if (sourceType == "clipboard") {
        outImage = QApplication::clipboard()->image();
        if (outImage.isNull()) {
            err = QStringLiteral("剪贴板中没有有效图片。");
            return false;
        }
        return true;
    }
    if (sourceType == "screen" || sourceType == "region") {
        QRect rect = virtualDesktopRect();
        if (sourceType == "region") {
            const auto regionText = op.text(regionKey).trimmed();
            if (!op.ok)
                return false;
            const auto parts = regionText.split(QRegularExpression(QStringLiteral("[,;，；\\s]+")), Qt::SkipEmptyParts);
            if (parts.size() != 4) {
                err = QStringLiteral("屏幕区域格式应为 x,y,width,height。");
                return false;
            }
            bool ok0 = false, ok1 = false, ok2 = false, ok3 = false;
            const int x = parts[0].toInt(&ok0);
            const int y = parts[1].toInt(&ok1);
            const int w = parts[2].toInt(&ok2);
            const int h = parts[3].toInt(&ok3);
            if (!ok0 || !ok1 || !ok2 || !ok3 || w <= 0 || h <= 0 || w > 32768 || h > 32768) {
                err = QStringLiteral("屏幕区域坐标或尺寸无效。");
                return false;
            }
            rect = QRect(x, y, w, h);
        }
        outOrigin = rect.topLeft();
        outImage = captureDesktopRect(rect);
        if (outImage.isNull()) {
            err = QStringLiteral("捕获屏幕图像失败。");
            return false;
        }
        return true;
    }
    err = QStringLiteral("不支持的图像来源：%1").arg(sourceType);
    return false;
}

// ============================================================================
// ISO/IEC 18004 QR Code (Versions 1..10, L/M/Q/H, GF(256) Reed-Solomon)
// ============================================================================

namespace qr {

struct EcSpec {
    int ecPerBlock;
    int numBlocks;
};

constexpr int kMaxVersion = 10;
constexpr int kTotalCodewords[kMaxVersion + 1] = {
    0, 26, 44, 70, 100, 134, 172, 196, 242, 292, 346
};

// ecl: 0=L, 1=M, 2=Q, 3=H
constexpr EcSpec kEcSpecs[4][kMaxVersion + 1] = {
    // L
    {{0, 0}, {7, 1}, {10, 1}, {15, 1}, {20, 1}, {26, 1}, {18, 2}, {20, 2}, {24, 2}, {30, 2}, {18, 4}},
    // M
    {{0, 0}, {10, 1}, {16, 1}, {26, 1}, {18, 2}, {24, 2}, {16, 4}, {18, 4}, {22, 4}, {22, 5}, {26, 5}},
    // Q
    {{0, 0}, {13, 1}, {22, 1}, {18, 2}, {26, 2}, {18, 4}, {24, 4}, {18, 6}, {22, 6}, {20, 8}, {24, 8}},
    // H
    {{0, 0}, {17, 1}, {28, 1}, {22, 2}, {16, 4}, {22, 4}, {28, 4}, {26, 5}, {26, 6}, {24, 8}, {28, 8}},
};

constexpr int kEclFormatBits[4] = {1, 0, 3, 2}; // L=01, M=00, Q=11, H=10

std::vector<int> alignmentCenters(int version)
{
    switch (version) {
    case 1: return {};
    case 2: return {6, 18};
    case 3: return {6, 22};
    case 4: return {6, 26};
    case 5: return {6, 30};
    case 6: return {6, 34};
    case 7: return {6, 22, 38};
    case 8: return {6, 24, 42};
    case 9: return {6, 26, 46};
    case 10: return {6, 28, 50};
    default: return {};
    }
}

struct Gf256 {
    uint8_t exp[512]{};
    uint8_t log[256]{};

    Gf256()
    {
        int x = 1;
        for (int i = 0; i < 255; ++i) {
            exp[i] = static_cast<uint8_t>(x);
            log[x] = static_cast<uint8_t>(i);
            x <<= 1;
            if (x & 0x100)
                x ^= 0x11D;
        }
        for (int i = 255; i < 512; ++i)
            exp[i] = exp[i - 255];
    }

    uint8_t mul(uint8_t a, uint8_t b) const
    {
        if (a == 0 || b == 0) return 0;
        return exp[log[a] + log[b]];
    }

    uint8_t div(uint8_t a, uint8_t b) const
    {
        if (a == 0) return 0;
        return exp[(log[a] + 255 - log[b]) % 255];
    }

    uint8_t inv(uint8_t a) const
    {
        return exp[255 - log[a]];
    }
};

const Gf256& gf()
{
    static const Gf256 table;
    return table;
}

std::vector<uint8_t> rsComputeRemainder(const std::vector<uint8_t>& data, int ecLen)
{
    const auto& g = gf();
    std::vector<uint8_t> gen(static_cast<size_t>(ecLen) + 1, 0);
    gen[0] = 1;
    for (int i = 0; i < ecLen; ++i) {
        const uint8_t root = g.exp[i];
        for (int j = i + 1; j >= 1; --j)
            gen[j] = static_cast<uint8_t>(gen[j] ^ g.mul(gen[j - 1], root));
    }
    std::vector<uint8_t> rem(static_cast<size_t>(ecLen), 0);
    for (uint8_t byte : data) {
        const uint8_t factor = static_cast<uint8_t>(byte ^ rem[0]);
        rem.erase(rem.begin());
        rem.push_back(0);
        if (factor != 0) {
            for (int i = 0; i < ecLen; ++i)
                rem[i] = static_cast<uint8_t>(rem[i] ^ g.mul(gen[i + 1], factor));
        }
    }
    return rem;
}

// Reed-Solomon error correction (Berlekamp-Massey + Chien search + Forney)
bool rsDecodeBlock(std::vector<uint8_t>& codeword, int ecLen)
{
    const auto& g = gf();
    const int n = static_cast<int>(codeword.size());
    std::vector<uint8_t> syndromes(static_cast<size_t>(ecLen), 0);
    bool hasError = false;
    for (int i = 0; i < ecLen; ++i) {
        uint8_t eval = 0;
        const uint8_t x = g.exp[i];
        for (int j = 0; j < n; ++j)
            eval = static_cast<uint8_t>(g.mul(eval, x) ^ codeword[j]);
        syndromes[i] = eval;
        if (eval != 0)
            hasError = true;
    }
    if (!hasError)
        return true;

    std::vector<uint8_t> C = {1};
    std::vector<uint8_t> B = {1};
    int L = 0;
    int m = 1;
    uint8_t b = 1;

    for (int r = 0; r < ecLen; ++r) {
        uint8_t d = syndromes[r];
        for (int i = 1; i <= L; ++i)
            d = static_cast<uint8_t>(d ^ g.mul(C[i], syndromes[r - i]));
        if (d == 0) {
            ++m;
        } else {
            const auto T = C;
            const uint8_t coef = g.div(d, b);
            if (C.size() < B.size() + static_cast<size_t>(m))
                C.resize(B.size() + static_cast<size_t>(m), 0);
            for (size_t i = 0; i < B.size(); ++i)
                C[i + static_cast<size_t>(m)] = static_cast<uint8_t>(C[i + static_cast<size_t>(m)] ^ g.mul(coef, B[i]));
            if (2 * L <= r) {
                L = r + 1 - L;
                B = T;
                b = d;
                m = 1;
            } else {
                ++m;
            }
        }
    }

    if (L > ecLen / 2)
        return false;

    // Chien search for error positions
    std::vector<int> errPos;
    std::vector<uint8_t> errInvLoc;
    for (int i = 0; i < n; ++i) {
        const uint8_t xInv = g.exp[(255 - i) % 255]; // X_k^{-1} for power i (from LSB)
        uint8_t eval = 0;
        uint8_t powX = 1;
        for (size_t j = 0; j < C.size(); ++j) {
            eval = static_cast<uint8_t>(eval ^ g.mul(C[j], powX));
            powX = g.mul(powX, xInv);
        }
        if (eval == 0) {
            errPos.push_back(n - 1 - i);
            errInvLoc.push_back(xInv);
        }
    }
    if (static_cast<int>(errPos.size()) != L)
        return false;

    // Compute error evaluator polynomial Omega(x) = S(x)*C(x) mod x^{ecLen}
    std::vector<uint8_t> omega(static_cast<size_t>(ecLen), 0);
    for (int i = 0; i < ecLen; ++i) {
        for (size_t j = 0; j < C.size() && i + static_cast<int>(j) < ecLen; ++j)
            omega[i + j] = static_cast<uint8_t>(omega[i + j] ^ g.mul(syndromes[i], C[j]));
    }

    // Forney algorithm (first consecutive root = alpha^0 = 1)
    for (size_t idx = 0; idx < errPos.size(); ++idx) {
        const uint8_t xInv = errInvLoc[idx];
        uint8_t num = 0;
        uint8_t powX = 1;
        for (int j = 0; j < ecLen; ++j) {
            num = static_cast<uint8_t>(num ^ g.mul(omega[j], powX));
            powX = g.mul(powX, xInv);
        }
        uint8_t den = 0;
        powX = 1;
        for (size_t j = 1; j < C.size(); j += 2) {
            den = static_cast<uint8_t>(den ^ g.mul(C[j], powX));
            powX = g.mul(powX, g.mul(xInv, xInv));
        }
        if (den == 0)
            return false;
        const uint8_t mag = g.mul(g.inv(xInv), g.div(num, den));
        codeword[errPos[idx]] = static_cast<uint8_t>(codeword[errPos[idx]] ^ mag);
    }

    // Re-verify all syndromes == 0
    for (int i = 0; i < ecLen; ++i) {
        uint8_t eval = 0;
        const uint8_t x = g.exp[i];
        for (int j = 0; j < n; ++j)
            eval = static_cast<uint8_t>(g.mul(eval, x) ^ codeword[j]);
        if (eval != 0)
            return false;
    }
    return true;
}

uint16_t computeFormatBits(int ecl, int mask)
{
    const int data = (kEclFormatBits[ecl] << 3) | (mask & 7);
    int rem = data;
    for (int i = 0; i < 10; ++i)
        rem = (rem << 1) ^ ((rem >> 9) * 0x537);
    return static_cast<uint16_t>(((data << 10) | rem) ^ 0x5412);
}

uint32_t computeVersionBits(int version)
{
    int rem = version;
    for (int i = 0; i < 12; ++i)
        rem = (rem << 1) ^ ((rem >> 11) * 0x1F25);
    return static_cast<uint32_t>((version << 12) | rem);
}

bool maskCondition(int mask, int r, int c)
{
    switch (mask) {
    case 0: return ((r + c) % 2) == 0;
    case 1: return (r % 2) == 0;
    case 2: return (c % 3) == 0;
    case 3: return ((r + c) % 3) == 0;
    case 4: return (((r / 2) + (c / 3)) % 2) == 0;
    case 5: return ((r * c) % 2 + (r * c) % 3) == 0;
    case 6: return ((((r * c) % 2) + ((r * c) % 3)) % 2) == 0;
    case 7: return ((((r + c) % 2) + ((r * c) % 3)) % 2) == 0;
    default: return false;
    }
}

struct Matrix {
    int size = 0;
    std::vector<uint8_t> modules;
    std::vector<uint8_t> isFunc;

    explicit Matrix(int n) : size(n), modules(static_cast<size_t>(n * n), 0), isFunc(static_cast<size_t>(n * n), 0) {}

    bool get(int r, int c) const { return modules[static_cast<size_t>(r * size + c)] != 0; }
    void setFunc(int r, int c, bool dark)
    {
        if (r >= 0 && r < size && c >= 0 && c < size) {
            modules[static_cast<size_t>(r * size + c)] = dark ? 1 : 0;
            isFunc[static_cast<size_t>(r * size + c)] = 1;
        }
    }
    void setData(int r, int c, bool dark)
    {
        modules[static_cast<size_t>(r * size + c)] = dark ? 1 : 0;
    }
    bool func(int r, int c) const { return isFunc[static_cast<size_t>(r * size + c)] != 0; }
};

void drawFunctionPatterns(Matrix& m, int version)
{
    const int n = m.size;
    // Timing patterns
    for (int i = 0; i < n; ++i) {
        m.setFunc(6, i, (i % 2) == 0);
        m.setFunc(i, 6, (i % 2) == 0);
    }
    // Finder patterns + separators
    const auto drawFinder = [&](int cr, int cc) {
        for (int dr = -4; dr <= 4; ++dr) {
            for (int dc = -4; dc <= 4; ++dc) {
                const int dist = std::max(std::abs(dr), std::abs(dc));
                const bool dark = (dist != 2 && dist != 4);
                m.setFunc(cr + dr, cc + dc, dark);
            }
        }
    };
    drawFinder(3, 3);
    drawFinder(3, n - 4);
    drawFinder(n - 4, 3);

    // Alignment patterns
    const auto centers = alignmentCenters(version);
    for (size_t i = 0; i < centers.size(); ++i) {
        for (size_t j = 0; j < centers.size(); ++j) {
            if ((i == 0 && j == 0) || (i == 0 && j == centers.size() - 1)
                || (i == centers.size() - 1 && j == 0))
                continue;
            const int cr = centers[i], cc = centers[j];
            for (int dr = -2; dr <= 2; ++dr) {
                for (int dc = -2; dc <= 2; ++dc) {
                    const int dist = std::max(std::abs(dr), std::abs(dc));
                    m.setFunc(cr + dr, cc + dc, dist != 1);
                }
            }
        }
    }

    // Reserve format areas + dark module
    for (int i = 0; i <= 5; ++i) m.setFunc(8, i, false);
    m.setFunc(8, 7, false);
    m.setFunc(8, 8, false);
    m.setFunc(7, 8, false);
    for (int i = 9; i < 15; ++i) m.setFunc(14 - i, 8, false);
    for (int i = 0; i < 8; ++i) m.setFunc(8, n - 1 - i, false);
    for (int i = 8; i < 15; ++i) m.setFunc(n - 15 + i, 8, false);
    m.setFunc(n - 8, 8, true); // dark module

    // Version info for V >= 7
    if (version >= 7) {
        const uint32_t bits = computeVersionBits(version);
        for (int i = 0; i < 18; ++i) {
            const bool dark = ((bits >> i) & 1u) != 0;
            const int a = n - 11 + (i % 3);
            const int b = i / 3;
            m.setFunc(a, b, dark);
            m.setFunc(b, a, dark);
        }
    }
}

void drawFormatBits(Matrix& m, uint16_t bits)
{
    const int n = m.size;
    for (int i = 0; i <= 5; ++i) m.setFunc(i, 8, ((bits >> i) & 1u) != 0);
    m.setFunc(7, 8, ((bits >> 6) & 1u) != 0);
    m.setFunc(8, 8, ((bits >> 7) & 1u) != 0);
    m.setFunc(8, 7, ((bits >> 8) & 1u) != 0);
    for (int i = 9; i < 15; ++i) m.setFunc(8, 14 - i, ((bits >> i) & 1u) != 0);

    for (int i = 0; i < 8; ++i) m.setFunc(8, n - 1 - i, ((bits >> i) & 1u) != 0);
    for (int i = 8; i < 15; ++i) m.setFunc(n - 15 + i, 8, ((bits >> i) & 1u) != 0);
    m.setFunc(n - 8, 8, true);
}

int computePenalty(const Matrix& m)
{
    const int n = m.size;
    int penalty = 0;
    // Rule 1: adjacent runs >= 5
    for (int r = 0; r < n; ++r) {
        bool prev = m.get(r, 0);
        int run = 1;
        for (int c = 1; c < n; ++c) {
            if (m.get(r, c) == prev) {
                ++run;
            } else {
                if (run >= 5) penalty += 3 + (run - 5);
                prev = !prev;
                run = 1;
            }
        }
        if (run >= 5) penalty += 3 + (run - 5);
    }
    for (int c = 0; c < n; ++c) {
        bool prev = m.get(0, c);
        int run = 1;
        for (int r = 1; r < n; ++r) {
            if (m.get(r, c) == prev) {
                ++run;
            } else {
                if (run >= 5) penalty += 3 + (run - 5);
                prev = !prev;
                run = 1;
            }
        }
        if (run >= 5) penalty += 3 + (run - 5);
    }
    // Rule 2: 2x2 blocks
    for (int r = 0; r < n - 1; ++r) {
        for (int c = 0; c < n - 1; ++c) {
            const bool v = m.get(r, c);
            if (m.get(r, c + 1) == v && m.get(r + 1, c) == v && m.get(r + 1, c + 1) == v)
                penalty += 3;
        }
    }
    // Rule 4: dark ratio balance
    int dark = 0;
    for (uint8_t b : m.modules)
        dark += (b != 0 ? 1 : 0);
    const int total = n * n;
    const int k = std::abs(dark * 20 - total * 10) / total;
    penalty += k * 10;
    return penalty;
}

bool encodeQr(const QByteArray& payload, int ecl, Matrix& outMatrix, int& outVersion, QString& err)
{
    if (ecl < 0 || ecl > 3) ecl = 1;
    // Choose smallest version 1..10 that fits Byte-mode payload
    int version = -1;
    for (int v = 1; v <= kMaxVersion; ++v) {
        const auto spec = kEcSpecs[ecl][v];
        const int dataCodewords = kTotalCodewords[v] - spec.ecPerBlock * spec.numBlocks;
        const int countBits = (v <= 9) ? 8 : 16;
        const int neededBits = 4 + countBits + static_cast<int>(payload.size()) * 8;
        if (neededBits <= dataCodewords * 8) {
            version = v;
            break;
        }
    }
    if (version < 0) {
        err = QStringLiteral("二维码文本内容过长，超过所选容错级别下 V10 最大容量（%1 字节）。").arg(payload.size());
        return false;
    }

    const auto spec = kEcSpecs[ecl][version];
    const int totalCw = kTotalCodewords[version];
    const int dataCw = totalCw - spec.ecPerBlock * spec.numBlocks;

    // Build bit stream
    std::vector<uint8_t> bits;
    const auto appendBits = [&](uint32_t val, int len) {
        for (int i = len - 1; i >= 0; --i)
            bits.push_back(static_cast<uint8_t>((val >> i) & 1u));
    };
    appendBits(0b0100, 4); // Byte mode
    appendBits(static_cast<uint32_t>(payload.size()), (version <= 9) ? 8 : 16);
    for (char ch : payload)
        appendBits(static_cast<uint8_t>(ch), 8);

    const int capacityBits = dataCw * 8;
    const int terminator = std::min(4, capacityBits - static_cast<int>(bits.size()));
    appendBits(0, terminator);
    while ((bits.size() % 8) != 0)
        bits.push_back(0);

    std::vector<uint8_t> dataBytes;
    dataBytes.reserve(static_cast<size_t>(dataCw));
    for (size_t i = 0; i < bits.size(); i += 8) {
        uint8_t b = 0;
        for (int j = 0; j < 8; ++j)
            b = static_cast<uint8_t>((b << 1) | bits[i + j]);
        dataBytes.push_back(b);
    }
    uint8_t pad = 0xEC;
    while (static_cast<int>(dataBytes.size()) < dataCw) {
        dataBytes.push_back(pad);
        pad = (pad == 0xEC) ? 0x11 : 0xEC;
    }

    // Split into blocks & compute RS EC
    const int numBlocks = spec.numBlocks;
    const int shortBlocks = numBlocks - (dataCw % numBlocks);
    const int shortDataLen = dataCw / numBlocks;
    std::vector<std::vector<uint8_t>> dataBlocks(static_cast<size_t>(numBlocks));
    std::vector<std::vector<uint8_t>> ecBlocks(static_cast<size_t>(numBlocks));
    int pos = 0;
    for (int b = 0; b < numBlocks; ++b) {
        const int len = shortDataLen + (b >= shortBlocks ? 1 : 0);
        dataBlocks[b].assign(dataBytes.begin() + pos, dataBytes.begin() + pos + len);
        ecBlocks[b] = rsComputeRemainder(dataBlocks[b], spec.ecPerBlock);
        pos += len;
    }

    // Interleave data and EC codewords
    std::vector<uint8_t> finalCw;
    finalCw.reserve(static_cast<size_t>(totalCw));
    const int maxDataLen = shortDataLen + (shortBlocks < numBlocks ? 1 : 0);
    for (int i = 0; i < maxDataLen; ++i) {
        for (int b = 0; b < numBlocks; ++b) {
            if (i < static_cast<int>(dataBlocks[b].size()))
                finalCw.push_back(dataBlocks[b][i]);
        }
    }
    for (int i = 0; i < spec.ecPerBlock; ++i) {
        for (int b = 0; b < numBlocks; ++b)
            finalCw.push_back(ecBlocks[b][i]);
    }

    // Place into matrix and pick best mask 0..7
    const int n = 4 * version + 17;
    Matrix base(n);
    drawFunctionPatterns(base, version);

    int bitIdx = 0;
    const int totalDataBits = static_cast<int>(finalCw.size()) * 8;
    for (int right = n - 1; right >= 1; right -= 2) {
        if (right == 6) right = 5;
        const bool upward = (((right + 1) / 2) % 2) == 0;
        for (int vert = 0; vert < n; ++vert) {
            const int r = upward ? (n - 1 - vert) : vert;
            for (int j = 0; j < 2; ++j) {
                const int c = right - j;
                if (!base.func(r, c)) {
                    bool dark = false;
                    if (bitIdx < totalDataBits)
                        dark = ((finalCw[bitIdx / 8] >> (7 - (bitIdx % 8))) & 1u) != 0;
                    base.setData(r, c, dark);
                    ++bitIdx;
                }
            }
        }
    }

    int bestPenalty = std::numeric_limits<int>::max();
    Matrix best(n);
    for (int mask = 0; mask < 8; ++mask) {
        Matrix candidate = base;
        for (int r = 0; r < n; ++r) {
            for (int c = 0; c < n; ++c) {
                if (!candidate.func(r, c) && maskCondition(mask, r, c))
                    candidate.setData(r, c, !candidate.get(r, c));
            }
        }
        drawFormatBits(candidate, computeFormatBits(ecl, mask));
        const int p = computePenalty(candidate);
        if (p < bestPenalty) {
            bestPenalty = p;
            best = std::move(candidate);
        }
    }
    outMatrix = std::move(best);
    outVersion = version;
    return true;
}

QImage renderQrMatrix(const Matrix& m, int pixelSize, int marginModules, const QColor& fg, const QColor& bg)
{
    const int totalModules = m.size + 2 * marginModules;
    const int scale = std::max(1, pixelSize / totalModules);
    const int exactSize = totalModules * scale;
    QImage img(exactSize, exactSize, QImage::Format_ARGB32);
    img.fill(bg);
    QPainter painter(&img);
    painter.setPen(Qt::NoPen);
    painter.setBrush(fg);
    for (int r = 0; r < m.size; ++r) {
        for (int c = 0; c < m.size; ++c) {
            if (m.get(r, c))
                painter.drawRect((c + marginModules) * scale, (r + marginModules) * scale, scale, scale);
        }
    }
    painter.end();
    if (pixelSize > 0 && exactSize != pixelSize)
        return img.scaled(pixelSize, pixelSize, Qt::IgnoreAspectRatio, Qt::FastTransformation);
    return img;
}

// ============================================================================
// QR Code Decoder (Finder pattern localization + format matching + RS decode)
// ============================================================================

struct FinderCandidate {
    double x = 0;
    double y = 0;
    double moduleSize = 0;
    int count = 1;
};

int popcount16(uint16_t v)
{
    int c = 0;
    while (v) {
        v &= static_cast<uint16_t>(v - 1);
        ++c;
    }
    return c;
}

bool decodeMatrix(const Matrix& raw, QString& outText, int& outVersion, QString& outEcl)
{
    const int n = raw.size;
    if (n < 21 || ((n - 17) % 4) != 0)
        return false;
    const int version = (n - 17) / 4;
    if (version < 1 || version > kMaxVersion)
        return false;

    // Read both format copies
    uint16_t fmt1 = 0;
    for (int i = 0; i <= 5; ++i) fmt1 |= static_cast<uint16_t>((raw.get(i, 8) ? 1 : 0) << i);
    fmt1 |= static_cast<uint16_t>((raw.get(7, 8) ? 1 : 0) << 6);
    fmt1 |= static_cast<uint16_t>((raw.get(8, 8) ? 1 : 0) << 7);
    fmt1 |= static_cast<uint16_t>((raw.get(8, 7) ? 1 : 0) << 8);
    for (int i = 9; i < 15; ++i) fmt1 |= static_cast<uint16_t>((raw.get(8, 14 - i) ? 1 : 0) << i);

    uint16_t fmt2 = 0;
    for (int i = 0; i < 8; ++i) fmt2 |= static_cast<uint16_t>((raw.get(8, n - 1 - i) ? 1 : 0) << i);
    for (int i = 8; i < 15; ++i) fmt2 |= static_cast<uint16_t>((raw.get(n - 15 + i, 8) ? 1 : 0) << i);

    int bestEcl = -1, bestMask = -1, bestDist = 100;
    for (int ecl = 0; ecl < 4; ++ecl) {
        for (int mask = 0; mask < 8; ++mask) {
            const uint16_t valid = computeFormatBits(ecl, mask);
            const int d1 = popcount16(static_cast<uint16_t>(fmt1 ^ valid));
            const int d2 = popcount16(static_cast<uint16_t>(fmt2 ^ valid));
            const int d = std::min(d1, d2);
            if (d < bestDist) {
                bestDist = d;
                bestEcl = ecl;
                bestMask = mask;
            }
        }
    }
    if (bestEcl < 0 || bestDist > 3)
        return false;

    // Mark function modules on template matrix
    Matrix funcMask(n);
    drawFunctionPatterns(funcMask, version);

    // Extract raw codewords
    const int totalCw = kTotalCodewords[version];
    std::vector<uint8_t> codewords(static_cast<size_t>(totalCw), 0);
    int bitIdx = 0;
    for (int right = n - 1; right >= 1; right -= 2) {
        if (right == 6) right = 5;
        const bool upward = (((right + 1) / 2) % 2) == 0;
        for (int vert = 0; vert < n; ++vert) {
            const int r = upward ? (n - 1 - vert) : vert;
            for (int j = 0; j < 2; ++j) {
                const int c = right - j;
                if (!funcMask.func(r, c) && bitIdx < totalCw * 8) {
                    const bool bit = raw.get(r, c) ^ maskCondition(bestMask, r, c);
                    if (bit)
                        codewords[bitIdx / 8] |= static_cast<uint8_t>(1u << (7 - (bitIdx % 8)));
                    ++bitIdx;
                }
            }
        }
    }

    // De-interleave blocks & RS decode
    const auto spec = kEcSpecs[bestEcl][version];
    const int dataCw = totalCw - spec.ecPerBlock * spec.numBlocks;
    const int numBlocks = spec.numBlocks;
    const int shortBlocks = numBlocks - (dataCw % numBlocks);
    const int shortDataLen = dataCw / numBlocks;
    const int maxDataLen = shortDataLen + (shortBlocks < numBlocks ? 1 : 0);

    std::vector<std::vector<uint8_t>> blocks(static_cast<size_t>(numBlocks));
    for (int b = 0; b < numBlocks; ++b) {
        const int len = shortDataLen + (b >= shortBlocks ? 1 : 0);
        blocks[b].reserve(static_cast<size_t>(len + spec.ecPerBlock));
    }
    int cwPos = 0;
    for (int i = 0; i < maxDataLen; ++i) {
        for (int b = 0; b < numBlocks; ++b) {
            const int len = shortDataLen + (b >= shortBlocks ? 1 : 0);
            if (i < len && cwPos < totalCw)
                blocks[b].push_back(codewords[cwPos++]);
        }
    }
    for (int i = 0; i < spec.ecPerBlock; ++i) {
        for (int b = 0; b < numBlocks; ++b) {
            if (cwPos < totalCw)
                blocks[b].push_back(codewords[cwPos++]);
        }
    }

    std::vector<uint8_t> dataStream;
    dataStream.reserve(static_cast<size_t>(dataCw));
    for (int b = 0; b < numBlocks; ++b) {
        if (!rsDecodeBlock(blocks[b], spec.ecPerBlock))
            return false;
        const int len = shortDataLen + (b >= shortBlocks ? 1 : 0);
        dataStream.insert(dataStream.end(), blocks[b].begin(), blocks[b].begin() + len);
    }

    // Parse bit segments
    int bitPos = 0;
    const int totalBits = static_cast<int>(dataStream.size()) * 8;
    const auto readBits = [&](int count, uint32_t& outVal) -> bool {
        if (bitPos + count > totalBits)
            return false;
        outVal = 0;
        for (int i = 0; i < count; ++i) {
            const uint8_t bit = static_cast<uint8_t>((dataStream[bitPos / 8] >> (7 - (bitPos % 8))) & 1u);
            outVal = (outVal << 1) | bit;
            ++bitPos;
        }
        return true;
    };

    QByteArray decodedBytes;
    static const char* kAlnum = "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ $%*+-./:";

    while (bitPos + 4 <= totalBits) {
        uint32_t mode = 0;
        if (!readBits(4, mode) || mode == 0)
            break;
        if (mode == 0b0111) { // ECI
            uint32_t first = 0;
            if (!readBits(8, first)) return false;
            if ((first & 0x80) != 0) {
                uint32_t extra = 0;
                if (!readBits((first & 0x40) ? 16 : 8, extra)) return false;
            }
            continue;
        }
        if (mode == 0b0100) { // Byte mode
            uint32_t count = 0;
            if (!readBits((version <= 9) ? 8 : 16, count)) return false;
            for (uint32_t i = 0; i < count; ++i) {
                uint32_t byteVal = 0;
                if (!readBits(8, byteVal)) return false;
                decodedBytes.append(static_cast<char>(byteVal));
            }
        } else if (mode == 0b0001) { // Numeric mode
            uint32_t count = 0;
            if (!readBits((version <= 9) ? 10 : 12, count)) return false;
            while (count >= 3) {
                uint32_t v = 0;
                if (!readBits(10, v) || v >= 1000) return false;
                decodedBytes.append(QByteArray::number(v).rightJustified(3, '0'));
                count -= 3;
            }
            if (count == 2) {
                uint32_t v = 0;
                if (!readBits(7, v) || v >= 100) return false;
                decodedBytes.append(QByteArray::number(v).rightJustified(2, '0'));
            } else if (count == 1) {
                uint32_t v = 0;
                if (!readBits(4, v) || v >= 10) return false;
                decodedBytes.append(QByteArray::number(v));
            }
        } else if (mode == 0b0010) { // Alphanumeric mode
            uint32_t count = 0;
            if (!readBits((version <= 9) ? 9 : 11, count)) return false;
            while (count >= 2) {
                uint32_t v = 0;
                if (!readBits(11, v) || v >= 45 * 45) return false;
                decodedBytes.append(kAlnum[v / 45]);
                decodedBytes.append(kAlnum[v % 45]);
                count -= 2;
            }
            if (count == 1) {
                uint32_t v = 0;
                if (!readBits(6, v) || v >= 45) return false;
                decodedBytes.append(kAlnum[v]);
            }
        } else {
            return false;
        }
    }

    outText = QString::fromUtf8(decodedBytes);
    outVersion = version;
    static const char* kEclNames[4] = {"L", "M", "Q", "H"};
    outEcl = QString::fromLatin1(kEclNames[bestEcl]);
    return true;
}

bool decodeQrImage(const QImage& source, QString& outText, int& outVersion, QString& outEcl)
{
    if (source.isNull() || source.width() < 21 || source.height() < 21)
        return false;

    const QImage gray = source.convertToFormat(QImage::Format_Grayscale8);
    const int w = gray.width();
    const int h = gray.height();

    // Compute Otsu / mean threshold
    uint64_t sum = 0;
    int minV = 255, maxV = 0;
    for (int y = 0; y < h; ++y) {
        const uchar* row = gray.constScanLine(y);
        for (int x = 0; x < w; ++x) {
            sum += row[x];
            if (row[x] < minV) minV = row[x];
            if (row[x] > maxV) maxV = row[x];
        }
    }
    if (maxV - minV < 20)
        return false;
    const int threshold = (minV + maxV) / 2;

    std::vector<uint8_t> bin(static_cast<size_t>(w * h), 0);
    for (int y = 0; y < h; ++y) {
        const uchar* row = gray.constScanLine(y);
        for (int x = 0; x < w; ++x)
            bin[static_cast<size_t>(y * w + x)] = (row[x] < threshold) ? 1 : 0;
    }

    const auto isDark = [&](int x, int y) -> bool {
        if (x < 0 || x >= w || y < 0 || y >= h) return false;
        return bin[static_cast<size_t>(y * w + x)] != 0;
    };

    const auto checkRatio = [](const int state[5]) -> bool {
        int total = state[0] + state[1] + state[2] + state[3] + state[4];
        if (total < 7) return false;
        const double unit = total / 7.0;
        const double tol = unit * 0.55;
        return std::abs(state[0] - unit) <= tol
            && std::abs(state[1] - unit) <= tol
            && std::abs(state[2] - 3.0 * unit) <= 3.0 * tol
            && std::abs(state[3] - unit) <= tol
            && std::abs(state[4] - unit) <= tol;
    };

    const auto verifyVertical = [&](int cx, int cy, int maxCount, double& outCenterY, double& outModule) -> bool {
        int state[5]{};
        int y = cy;
        while (y >= 0 && isDark(cx, y)) { ++state[2]; --y; }
        if (y < 0) return false;
        while (y >= 0 && !isDark(cx, y) && state[1] <= maxCount) { ++state[1]; --y; }
        if (state[1] == 0 || state[1] > maxCount) return false;
        while (y >= 0 && isDark(cx, y) && state[0] <= maxCount) { ++state[0]; --y; }
        if (state[0] == 0 || state[0] > maxCount) return false;
        const int topY = y + 1;

        y = cy + 1;
        while (y < h && isDark(cx, y)) { ++state[2]; ++y; }
        if (y >= h) return false;
        while (y < h && !isDark(cx, y) && state[3] <= maxCount) { ++state[3]; ++y; }
        if (state[3] == 0 || state[3] > maxCount) return false;
        while (y < h && isDark(cx, y) && state[4] <= maxCount) { ++state[4]; ++y; }
        if (state[4] == 0 || state[4] > maxCount) return false;
        const int botY = y;

        if (!checkRatio(state))
            return false;
        outCenterY = (topY + botY) * 0.5;
        outModule = (botY - topY) / 7.0;
        return true;
    };

    std::vector<FinderCandidate> candidates;
    const int rowStep = std::max(1, h / 250);
    for (int y = 0; y < h; y += rowStep) {
        int state[5]{};
        int cur = 0;
        for (int x = 0; x < w; ++x) {
            if (isDark(x, y)) {
                if ((cur & 1) == 1) ++cur;
                ++state[cur];
            } else {
                if ((cur & 1) == 0) {
                    if (cur == 4) {
                        if (checkRatio(state)) {
                            const int total = state[0] + state[1] + state[2] + state[3] + state[4];
                            const double cx = x - state[4] - state[3] - state[2] * 0.5;
                            double cy = y, modY = total / 7.0;
                            if (verifyVertical(static_cast<int>(std::round(cx)), y, state[2], cy, modY)) {
                                const double mod = (total / 7.0 + modY) * 0.5;
                                bool merged = false;
                                for (auto& cand : candidates) {
                                    if (std::abs(cand.x - cx) <= mod * 2.5 && std::abs(cand.y - cy) <= mod * 2.5) {
                                        cand.x = (cand.x * cand.count + cx) / (cand.count + 1);
                                        cand.y = (cand.y * cand.count + cy) / (cand.count + 1);
                                        cand.moduleSize = (cand.moduleSize * cand.count + mod) / (cand.count + 1);
                                        ++cand.count;
                                        merged = true;
                                        break;
                                    }
                                }
                                if (!merged)
                                    candidates.push_back({cx, cy, mod, 1});
                            }
                        }
                        state[0] = state[2];
                        state[1] = state[3];
                        state[2] = state[4];
                        state[3] = 1;
                        state[4] = 0;
                        cur = 3;
                    } else {
                        ++state[++cur];
                    }
                } else {
                    ++state[cur];
                }
            }
        }
        if (cur == 4 && checkRatio(state)) {
            const int total = state[0] + state[1] + state[2] + state[3] + state[4];
            const double cx = w - state[4] - state[3] - state[2] * 0.5;
            double cy = y, modY = total / 7.0;
            if (verifyVertical(static_cast<int>(std::round(cx)), y, state[2], cy, modY)) {
                const double mod = (total / 7.0 + modY) * 0.5;
                bool merged = false;
                for (auto& cand : candidates) {
                    if (std::abs(cand.x - cx) <= mod * 2.5 && std::abs(cand.y - cy) <= mod * 2.5) {
                        cand.x = (cand.x * cand.count + cx) / (cand.count + 1);
                        cand.y = (cand.y * cand.count + cy) / (cand.count + 1);
                        cand.moduleSize = (cand.moduleSize * cand.count + mod) / (cand.count + 1);
                        ++cand.count;
                        merged = true;
                        break;
                    }
                }
                if (!merged)
                    candidates.push_back({cx, cy, mod, 1});
            }
        }
    }

    if (candidates.size() < 3)
        return false;

    std::sort(candidates.begin(), candidates.end(),
              [](const FinderCandidate& a, const FinderCandidate& b) { return a.count > b.count; });
    const size_t limit = std::min<size_t>(candidates.size(), 6);

    const auto dist = [](const FinderCandidate& a, const FinderCandidate& b) {
        return std::hypot(a.x - b.x, a.y - b.y);
    };

    // Try triplets of top candidates
    for (size_t i = 0; i < limit; ++i) {
        for (size_t j = i + 1; j < limit; ++j) {
            for (size_t k = j + 1; k < limit; ++k) {
                FinderCandidate pts[3] = {candidates[i], candidates[j], candidates[k]};
                const double d01 = dist(pts[0], pts[1]);
                const double d12 = dist(pts[1], pts[2]);
                const double d02 = dist(pts[0], pts[2]);

                int tlIdx = 0, aIdx = 1, bIdx = 2;
                if (d12 >= d01 && d12 >= d02) { tlIdx = 0; aIdx = 1; bIdx = 2; }
                else if (d02 >= d01 && d02 >= d12) { tlIdx = 1; aIdx = 0; bIdx = 2; }
                else { tlIdx = 2; aIdx = 0; bIdx = 1; }

                const auto& tl = pts[tlIdx];
                auto pA = pts[aIdx];
                auto pB = pts[bIdx];
                // Cross product (pA - tl) x (pB - tl): for standard screen coords (x right, y down),
                // TR=(+,0), BL=(0,+) => cross(TR - TL, BL - TL) = (+) * (+) - 0 > 0
                const double cross = (pA.x - tl.x) * (pB.y - tl.y) - (pA.y - tl.y) * (pB.x - tl.x);
                const auto& tr = (cross > 0) ? pA : pB;
                const auto& bl = (cross > 0) ? pB : pA;

                const double avgMod = (tl.moduleSize + tr.moduleSize + bl.moduleSize) / 3.0;
                if (avgMod < 0.5) continue;

                const double distTop = dist(tl, tr);
                const double distLeft = dist(tl, bl);
                const int estDim = static_cast<int>(std::round(((distTop + distLeft) * 0.5) / avgMod)) + 7;

                // Try candidate dimensions near estDim matching 4*V+17
                for (int delta = -4; delta <= 4; ++delta) {
                    const int dim = estDim + delta;
                    if (dim < 21 || dim > 4 * kMaxVersion + 17 || ((dim - 17) % 4) != 0)
                        continue;

                    // Affine grid sampling: center of (3,3) is tl, (3, dim-4) is tr, (dim-4, 3) is bl
                    const double span = static_cast<double>(dim - 7);
                    const double ux = (tr.x - tl.x) / span;
                    const double uy = (tr.y - tl.y) / span;
                    const double vx = (bl.x - tl.x) / span;
                    const double vy = (bl.y - tl.y) / span;

                    Matrix sampled(dim);
                    for (int r = 0; r < dim; ++r) {
                        for (int c = 0; c < dim; ++c) {
                            const double dc = c - 3.0;
                            const double dr = r - 3.0;
                            const double sx = tl.x + dc * ux + dr * vx;
                            const double sy = tl.y + dc * uy + dr * vy;
                            const int ix = static_cast<int>(std::round(sx));
                            const int iy = static_cast<int>(std::round(sy));
                            int darkVotes = 0;
                            int totalVotes = 0;
                            if (avgMod >= 3.0) {
                                for (int oy = -1; oy <= 1; ++oy) {
                                    for (int ox = -1; ox <= 1; ++ox) {
                                        if (isDark(ix + ox, iy + oy)) ++darkVotes;
                                        ++totalVotes;
                                    }
                                }
                                sampled.setData(r, c, darkVotes * 2 >= totalVotes);
                            } else {
                                sampled.setData(r, c, isDark(ix, iy));
                            }
                        }
                    }

                    if (decodeMatrix(sampled, outText, outVersion, outEcl))
                        return true;
                }
            }
        }
    }
    return false;
}

} // namespace qr

// ============================================================================
// Windows WinRT OCR Helper
// ============================================================================

bool runWinRtOcr(const QImage& source, const QString& languageTag, QString& outText,
                 QVariantList& outLines, QString& outLangUsed, QString& error)
{
    if (source.isNull() || source.width() <= 0 || source.height() <= 0) {
        error = QStringLiteral("待识别图片为空。");
        return false;
    }

    try {
        // Initialize apartment if needed (tolerates already-initialized STA/MTA)
        const HRESULT hr = RoInitialize(RO_INIT_MULTITHREADED);
        const bool shouldUninit = SUCCEEDED(hr);
        struct RoGuard {
            bool uninit;
            ~RoGuard() { if (uninit) RoUninitialize(); }
        } guard{shouldUninit};

        using namespace winrt::Windows::Globalization;
        using namespace winrt::Windows::Graphics::Imaging;
        using namespace winrt::Windows::Media::Ocr;
        using namespace winrt::Windows::Storage::Streams;

        OcrEngine engine{nullptr};
        const QString lang = languageTag.trimmed();
        if (lang.isEmpty() || lang.compare("auto", Qt::CaseInsensitive) == 0) {
            engine = OcrEngine::TryCreateFromUserProfileLanguages();
            if (!engine) {
                const auto available = OcrEngine::AvailableRecognizerLanguages();
                if (available.Size() > 0)
                    engine = OcrEngine::TryCreateFromLanguage(available.GetAt(0));
            }
        } else {
            const Language requested(lang.toStdWString());
            if (!OcrEngine::IsLanguageSupported(requested)) {
                error = QStringLiteral("系统未安装所选 OCR 语言包：%1").arg(lang);
                return false;
            }
            engine = OcrEngine::TryCreateFromLanguage(requested);
        }
        if (!engine) {
            error = QStringLiteral("未能初始化 Windows OCR 引擎（系统可能未安装任何 OCR 语言包）。");
            return false;
        }
        outLangUsed = QString::fromStdWString(engine.RecognizerLanguage().LanguageTag().c_str());

        // Ensure dimensions within WinRT OcrEngine max
        QImage rgba = source.convertToFormat(QImage::Format_RGBA8888);
        const uint32_t maxDim = OcrEngine::MaxImageDimension();
        if (static_cast<uint32_t>(rgba.width()) > maxDim || static_cast<uint32_t>(rgba.height()) > maxDim)
            rgba = rgba.scaled(static_cast<int>(maxDim), static_cast<int>(maxDim), Qt::KeepAspectRatio, Qt::SmoothTransformation);
        const double scaleX = rgba.width() > 0 ? static_cast<double>(source.width()) / rgba.width() : 1.0;
        const double scaleY = rgba.height() > 0 ? static_cast<double>(source.height()) / rgba.height() : 1.0;

        const uint32_t byteSize = static_cast<uint32_t>(rgba.width() * rgba.height() * 4);
        DataWriter writer;
        const auto* ptr = rgba.constBits();
        const int stride = rgba.bytesPerLine();
        if (stride == rgba.width() * 4) {
            writer.WriteBytes(winrt::array_view<const uint8_t>(ptr, ptr + byteSize));
        } else {
            std::vector<uint8_t> packed(byteSize);
            for (int y = 0; y < rgba.height(); ++y)
                std::memcpy(packed.data() + static_cast<size_t>(y) * rgba.width() * 4,
                            rgba.constScanLine(y), static_cast<size_t>(rgba.width()) * 4);
            writer.WriteBytes(winrt::array_view<const uint8_t>(packed.data(), packed.data() + packed.size()));
        }
        const IBuffer buf = writer.DetachBuffer();
        const SoftwareBitmap bitmap = SoftwareBitmap::CreateCopyFromBuffer(
            buf, BitmapPixelFormat::Rgba8, rgba.width(), rgba.height(), BitmapAlphaMode::Premultiplied);

        const OcrResult ocrResult = engine.RecognizeAsync(bitmap).get();
        outLines.clear();
        QStringList fullLines;
        for (const auto& line : ocrResult.Lines()) {
            const QString lineText = QString::fromStdWString(line.Text().c_str());
            fullLines.append(lineText);

            double minX = 1e9, minY = 1e9, maxX = -1e9, maxY = -1e9;
            QVariantList wordsList;
            for (const auto& word : line.Words()) {
                const auto r = word.BoundingRect();
                const double wx = r.X * scaleX;
                const double wy = r.Y * scaleY;
                const double ww = r.Width * scaleX;
                const double wh = r.Height * scaleY;
                minX = std::min<double>(minX, wx);
                minY = std::min<double>(minY, wy);
                maxX = std::max<double>(maxX, wx + ww);
                maxY = std::max<double>(maxY, wy + wh);
                wordsList.append(QVariantMap{
                    {"text", QString::fromStdWString(word.Text().c_str())},
                    {"x", qRound(wx)},
                    {"y", qRound(wy)},
                    {"width", qRound(ww)},
                    {"height", qRound(wh)}});
            }
            if (minX > maxX) {
                minX = minY = maxX = maxY = 0;
            }
            outLines.append(QVariantMap{
                {"text", lineText},
                {"x", qRound(minX)},
                {"y", qRound(minY)},
                {"width", qRound(maxX - minX)},
                {"height", qRound(maxY - minY)},
                {"words", wordsList}});
        }
        outText = fullLines.join(QStringLiteral("\n"));
        return true;
    } catch (const winrt::hresult_error& ex) {
        error = QStringLiteral("Windows OCR 识别失败：%1").arg(QString::fromStdWString(ex.message().c_str()));
        return false;
    } catch (const std::exception& ex) {
        error = QStringLiteral("Windows OCR 识别异常：%1").arg(QString::fromUtf8(ex.what()));
        return false;
    }
}

// ============================================================================
// Color & Image Matching Helpers
// ============================================================================

bool parseHexOrNamedColor(const QString& text, QColor& out)
{
    const auto trimmed = text.trimmed();
    if (trimmed.isEmpty())
        return false;
    if (trimmed.startsWith(QLatin1Char('#'))) {
        out = QColor(trimmed);
        return out.isValid();
    }
    const auto rgbParts = trimmed.split(QRegularExpression(QStringLiteral("[,\\s]+")), Qt::SkipEmptyParts);
    if (rgbParts.size() == 3) {
        bool ok0 = false, ok1 = false, ok2 = false;
        const int r = rgbParts[0].toInt(&ok0);
        const int g = rgbParts[1].toInt(&ok1);
        const int b = rgbParts[2].toInt(&ok2);
        if (ok0 && ok1 && ok2 && r >= 0 && r <= 255 && g >= 0 && g <= 255 && b >= 0 && b <= 255) {
            out = QColor(r, g, b);
            return true;
        }
    }
    out = QColor(trimmed);
    return out.isValid();
}

bool colorWithinTolerance(QRgb pixel, const QColor& target, int tolerance)
{
    return std::abs(qRed(pixel) - target.red()) <= tolerance
        && std::abs(qGreen(pixel) - target.green()) <= tolerance
        && std::abs(qBlue(pixel) - target.blue()) <= tolerance;
}

} // namespace

QImage connectionQrImage(const QByteArray& url, int maxPixels)
{
    if (url.isEmpty() || url.size()>271 || maxPixels<29 || maxPixels>4096) return {};
    qr::Matrix matrix(21);
    int version=0;
    QString error;
    if (!qr::encodeQr(url,1,matrix,version,error) && !qr::encodeQr(url,0,matrix,version,error)) return {};
    const int side=matrix.size+8;
    if (maxPixels<side) return {};
    return qr::renderQrMatrix(matrix,(maxPixels/side)*side,4,Qt::black,Qt::white);
}

bool isVisionModule(StepType type)
{
    switch (type) {
    case StepType::QrCode:
    case StepType::OcrRecognize:
    case StepType::ScreenFind:
        return true;
    default:
        return false;
    }
}

QVector<ModuleField> visionModuleFields(StepType type)
{
    if (type == StepType::QrCode) {
        return {
            choices("operation", QStringLiteral("操作类型"),
                    {{QStringLiteral("生成二维码"), "generate"},
                     {QStringLiteral("识别二维码"), "decode"}}),
            field("text", QStringLiteral("二维码文本内容"), Kind::Multiline),
            choices("ecLevel", QStringLiteral("容错级别"),
                    {{QStringLiteral("M (15% 推荐)"), "M"},
                     {QStringLiteral("L (7% 高容量)"), "L"},
                     {QStringLiteral("Q (25%)"), "Q"},
                     {QStringLiteral("H (30% 高容错)"), "H"}}),
            field("size", QStringLiteral("图片尺寸（像素）"), Kind::Text, "256"),
            field("margin", QStringLiteral("静区边距（模块数）"), Kind::Text, "4"),
            field("foreground", QStringLiteral("前景色"), Kind::Text, "#000000"),
            field("background", QStringLiteral("背景色"), Kind::Text, "#FFFFFF"),
            field("savePath", QStringLiteral("保存图片路径（可选）")),
            field("copyToClipboard", QStringLiteral("复制到剪贴板"), Kind::Boolean, "false"),
            choices("sourceType", QStringLiteral("待识别图片来源"),
                    {{QStringLiteral("图片变量"), "variable"},
                     {QStringLiteral("图片文件"), "file"},
                     {QStringLiteral("剪贴板图片"), "clipboard"},
                     {QStringLiteral("屏幕区域"), "region"}}),
            field("imageSource", QStringLiteral("图片变量或文件路径")),
            field("region", QStringLiteral("屏幕区域 (x,y,width,height)")),
            field("stopIfFail", QStringLiteral("失败后停止"), Kind::Boolean, "true"),
            field("result", QStringLiteral("识别文本 / 保存路径"), Kind::Output),
            field("imageOutput", QStringLiteral("生成的图片变量"), Kind::Output),
            field("version", QStringLiteral("二维码版本"), Kind::Output),
            field("isSuccess", QStringLiteral("是否成功"), Kind::Output)};
    }
    if (type == StepType::OcrRecognize) {
        return {
            choices("sourceType", QStringLiteral("图片来源"),
                    {{QStringLiteral("图片变量"), "variable"},
                     {QStringLiteral("图片文件"), "file"},
                     {QStringLiteral("剪贴板图片"), "clipboard"},
                     {QStringLiteral("全屏截图"), "screen"},
                     {QStringLiteral("屏幕区域"), "region"}}),
            field("imageSource", QStringLiteral("图片变量或文件路径")),
            field("region", QStringLiteral("屏幕区域 (x,y,width,height)")),
            field("language", QStringLiteral("识别语言标签（auto / zh-Hans-CN / en-US）"), Kind::Text, "auto"),
            field("stopIfFail", QStringLiteral("失败后停止"), Kind::Boolean, "true"),
            field("result", QStringLiteral("识别全文"), Kind::Output),
            field("lines", QStringLiteral("识别行列表（含坐标）"), Kind::Output),
            field("languageUsed", QStringLiteral("实际使用语言"), Kind::Output),
            field("elapsedMs", QStringLiteral("耗时（毫秒）"), Kind::Output),
            field("isSuccess", QStringLiteral("是否成功"), Kind::Output)};
    }
    if (type == StepType::ScreenFind) {
        return {
            choices("operation", QStringLiteral("查找类型"),
                    {{QStringLiteral("查找颜色"), "findColor"},
                     {QStringLiteral("多点找色"), "findMultiColor"},
                     {QStringLiteral("查找图片（模板匹配）"), "findImage"},
                     {QStringLiteral("屏幕找字（OCR 定位）"), "findText"}}),
            choices("sourceType", QStringLiteral("查找来源"),
                    {{QStringLiteral("屏幕区域"), "region"},
                     {QStringLiteral("全屏"), "screen"},
                     {QStringLiteral("图片变量"), "variable"},
                     {QStringLiteral("图片文件"), "file"}}),
            field("imageSource", QStringLiteral("源图片变量或路径")),
            field("region", QStringLiteral("查找区域 (x,y,width,height)")),
            field("color", QStringLiteral("目标颜色（#RRGGBB 或 R,G,B）"), Kind::Text, "#FF0000"),
            field("colorOffsets", QStringLiteral("多点偏移（每行 dx,dy,#RRGGBB）"), Kind::Multiline),
            field("tolerance", QStringLiteral("颜色容差 (0–255)"), Kind::Text, "10"),
            field("templateSource", QStringLiteral("模板图片变量或路径")),
            field("similarity", QStringLiteral("相似度阈值 (0.1–1.0)"), Kind::Text, "0.9"),
            field("scaleMin", QStringLiteral("最小缩放比例 (0.5–2.0)"), Kind::Text, "1.0"),
            field("scaleMax", QStringLiteral("最大缩放比例 (0.5–2.0)"), Kind::Text, "1.0"),
            field("scaleStep", QStringLiteral("缩放步长 (0.05–0.5)"), Kind::Text, "0.1"),
            field("searchText", QStringLiteral("查找文本（支持包含或正则）")),
            field("useRegex", QStringLiteral("使用正则匹配"), Kind::Boolean, "false"),
            field("ignoreCase", QStringLiteral("忽略大小写"), Kind::Boolean, "true"),
            field("language", QStringLiteral("OCR 语言（auto / zh-Hans-CN / en-US）"), Kind::Text, "auto"),
            field("maxResults", QStringLiteral("最多返回数量 (1–100)"), Kind::Text, "10"),
            field("stopIfFail", QStringLiteral("未找到时报错停止"), Kind::Boolean, "false"),
            field("found", QStringLiteral("是否找到"), Kind::Output),
            field("x", QStringLiteral("首个匹配 X 坐标"), Kind::Output),
            field("y", QStringLiteral("首个匹配 Y 坐标"), Kind::Output),
            field("centerX", QStringLiteral("首个匹配中心 X"), Kind::Output),
            field("centerY", QStringLiteral("首个匹配中心 Y"), Kind::Output),
            field("score", QStringLiteral("最佳相似度"), Kind::Output),
            field("matches", QStringLiteral("所有匹配坐标列表"), Kind::Output),
            field("count", QStringLiteral("匹配数量"), Kind::Output),
            field("isSuccess", QStringLiteral("是否成功"), Kind::Output)};
    }
    return {};
}

QString validateVisionModule(const Step& step)
{
    const auto isExprOrVar = [](const QString& value) {
        return value.startsWith(QStringLiteral("$=")) || value.startsWith(QStringLiteral("$$"))
            || (value.startsWith(QLatin1Char('{')) && value.endsWith(QLatin1Char('}')));
    };

    for (const auto& f : visionModuleFields(step.type)) {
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

    if (step.type == StepType::QrCode) {
        const auto op = step.parameters.value("operation", "generate");
        if (op == "generate" && step.parameters.value("text").isEmpty())
            return QStringLiteral("请填写二维码文本内容。");
    }
    if (step.type == StepType::ScreenFind) {
        const auto op = step.parameters.value("operation", "findColor");
        if (op == "findText" && step.parameters.value("searchText").isEmpty())
            return QStringLiteral("请填写要查找的文本。");
        if (op == "findImage" && step.parameters.value("templateSource").isEmpty())
            return QStringLiteral("请填写模板图片变量或路径。");
    }
    return {};
}

bool executeVisionModule(const Step& step, ExecutionContext& context, QString& error,
                         const ModuleServices& services)
{
    error.clear();
    VisOp op(step, context, error);
    const auto validation = validateVisionModule(step);
    if (!validation.isEmpty())
        return op.fail(validation);

    if (services.cancelled && services.cancelled())
        return op.fail(QStringLiteral("视觉识别操作已取消。"));

    const bool stopIfFail = op.flag("stopIfFail");
    if (!op.ok)
        return false;

    // 1. QrCode
    if (step.type == StepType::QrCode) {
        const auto method = op.raw("operation");
        if (method == "generate") {
            const auto content = op.text("text");
            const auto eclStr = op.raw("ecLevel");
            const auto sizeText = op.text("size").trimmed();
            const auto marginText = op.text("margin").trimmed();
            const auto fgText = op.text("foreground").trimmed();
            const auto bgText = op.text("background").trimmed();
            const auto savePath = op.text("savePath").trimmed();
            const bool copyClip = op.flag("copyToClipboard");
            if (!op.ok)
                return false;

            bool sOk = false, mOk = false;
            const int pixelSize = sizeText.toInt(&sOk);
            const int margin = marginText.toInt(&mOk);
            if (!sOk || pixelSize < 21 || pixelSize > 4096)
                return op.failOrRecover(QStringLiteral("二维码尺寸应为 21–4096 像素。"), stopIfFail);
            if (!mOk || margin < 0 || margin > 20)
                return op.failOrRecover(QStringLiteral("静区边距应为 0–20 个模块。"), stopIfFail);

            QColor fg, bg;
            if (!parseHexOrNamedColor(fgText, fg) || !parseHexOrNamedColor(bgText, bg))
                return op.failOrRecover(QStringLiteral("前景色或背景色格式无效。"), stopIfFail);

            int ecl = 1;
            if (eclStr == "L") ecl = 0;
            else if (eclStr == "M") ecl = 1;
            else if (eclStr == "Q") ecl = 2;
            else if (eclStr == "H") ecl = 3;

            qr::Matrix matrix(21);
            int version = 0;
            QString encErr;
            if (!qr::encodeQr(content.toUtf8(), ecl, matrix, version, encErr))
                return op.failOrRecover(encErr, stopIfFail);

            const QImage img = qr::renderQrMatrix(matrix, pixelSize, margin, fg, bg);
            if (!savePath.isEmpty()) {
                const QFileInfo info(savePath);
                if (!QDir().mkpath(info.absolutePath()))
                    return op.failOrRecover(QStringLiteral("无法创建保存目录：%1").arg(info.absolutePath()), stopIfFail);
                if (!img.save(savePath))
                    return op.failOrRecover(QStringLiteral("保存二维码图片失败：%1").arg(savePath), stopIfFail);
            }
            if (copyClip)
                QApplication::clipboard()->setImage(img);

            return op.commitOutputs({
                {"result", savePath.isEmpty() ? content : QDir::toNativeSeparators(QFileInfo(savePath).absoluteFilePath())},
                {"imageOutput", QVariant::fromValue(img)},
                {"version", version},
                {"isSuccess", true}});
        }

        // Decode QR
        const auto sourceType = op.raw("sourceType");
        QImage img;
        QPoint origin;
        QString srcErr;
        if (!resolveImageSource(op, sourceType, QStringLiteral("imageSource"), QStringLiteral("region"), img, origin, srcErr)) {
            if (!op.ok) return false;
            return op.failOrRecover(srcErr, stopIfFail);
        }
        QString decodedText, eclName;
        int version = 0;
        if (!qr::decodeQrImage(img, decodedText, version, eclName))
            return op.failOrRecover(QStringLiteral("未在图片中识别到有效二维码。"), stopIfFail);

        return op.commitOutputs({
            {"result", decodedText},
            {"version", version},
            {"isSuccess", true}});
    }

    // 2. OcrRecognize
    if (step.type == StepType::OcrRecognize) {
        const auto sourceType = op.raw("sourceType");
        const auto language = op.text("language");
        if (!op.ok)
            return false;

        QElapsedTimer timer;
        timer.start();
        QImage img;
        QPoint origin;
        QString srcErr;
        if (!resolveImageSource(op, sourceType, QStringLiteral("imageSource"), QStringLiteral("region"), img, origin, srcErr)) {
            if (!op.ok) return false;
            return op.failOrRecover(srcErr, stopIfFail, {{"elapsedMs", timer.elapsed()}});
        }
        if (services.cancelled && services.cancelled())
            return op.fail(QStringLiteral("OCR 识别已取消。"));

        QString textOut, langUsed, ocrErr;
        QVariantList linesOut;
        if (!runWinRtOcr(img, language, textOut, linesOut, langUsed, ocrErr))
            return op.failOrRecover(ocrErr, stopIfFail, {{"elapsedMs", timer.elapsed()}});

        // Offset coordinates by screen region origin
        if (origin != QPoint(0, 0)) {
            for (auto& lineVar : linesOut) {
                auto lineMap = lineVar.toMap();
                lineMap["x"] = lineMap["x"].toInt() + origin.x();
                lineMap["y"] = lineMap["y"].toInt() + origin.y();
                auto words = lineMap["words"].toList();
                for (auto& wVar : words) {
                    auto wMap = wVar.toMap();
                    wMap["x"] = wMap["x"].toInt() + origin.x();
                    wMap["y"] = wMap["y"].toInt() + origin.y();
                    wVar = wMap;
                }
                lineMap["words"] = words;
                lineVar = lineMap;
            }
        }

        return op.commitOutputs({
            {"result", textOut},
            {"lines", linesOut},
            {"languageUsed", langUsed},
            {"elapsedMs", timer.elapsed()},
            {"isSuccess", true}});
    }

    // 3. ScreenFind
    if (step.type == StepType::ScreenFind) {
        const auto method = op.raw("operation");
        const auto sourceType = op.raw("sourceType");
        const auto maxResText = op.text("maxResults").trimmed();
        if (!op.ok)
            return false;

        bool mOk = false;
        const int maxResults = maxResText.toInt(&mOk);
        if (!mOk || maxResults < 1 || maxResults > 100)
            return op.failOrRecover(QStringLiteral("最多返回数量应为 1–100。"), stopIfFail);

        QImage img;
        QPoint origin;
        QString srcErr;
        if (!resolveImageSource(op, sourceType, QStringLiteral("imageSource"), QStringLiteral("region"), img, origin, srcErr)) {
            if (!op.ok) return false;
            return op.failOrRecover(srcErr, stopIfFail);
        }
        img = img.convertToFormat(QImage::Format_ARGB32);

        QVariantList matches;
        double bestScore = 0.0;

        if (method == "findColor" || method == "findMultiColor") {
            const auto colorText = op.text("color");
            const auto tolText = op.text("tolerance").trimmed();
            const auto offsetsText = op.text("colorOffsets");
            if (!op.ok)
                return false;

            QColor targetColor;
            if (!parseHexOrNamedColor(colorText, targetColor))
                return op.failOrRecover(QStringLiteral("目标颜色格式无效：%1").arg(colorText), stopIfFail);
            bool tOk = false;
            const int tol = tolText.toInt(&tOk);
            if (!tOk || tol < 0 || tol > 255)
                return op.failOrRecover(QStringLiteral("颜色容差应为 0–255。"), stopIfFail);

            struct ColorOffset { int dx; int dy; QColor color; };
            std::vector<ColorOffset> offsets;
            if (method == "findMultiColor") {
                const auto lines = offsetsText.split(QRegularExpression(QStringLiteral("\\r?\\n")), Qt::SkipEmptyParts);
                for (const auto& line : lines) {
                    const auto parts = line.trimmed().split(QRegularExpression(QStringLiteral("[,;，；\\s]+")), Qt::SkipEmptyParts);
                    if (parts.size() < 3)
                        return op.failOrRecover(QStringLiteral("多点偏移格式无效（需 dx,dy,#RRGGBB）：%1").arg(line), stopIfFail);
                    bool oxOk = false, oyOk = false;
                    const int dx = parts[0].toInt(&oxOk);
                    const int dy = parts[1].toInt(&oyOk);
                    QColor c;
                    if (!oxOk || !oyOk || !parseHexOrNamedColor(parts[2], c))
                        return op.failOrRecover(QStringLiteral("多点偏移参数无效：%1").arg(line), stopIfFail);
                    offsets.push_back({dx, dy, c});
                }
            }

            const int w = img.width(), h = img.height();
            for (int y = 0; y < h && matches.size() < maxResults; ++y) {
                if ((y & 63) == 0 && services.cancelled && services.cancelled())
                    return op.fail(QStringLiteral("找色操作已取消。"));
                const auto* row = reinterpret_cast<const QRgb*>(img.constScanLine(y));
                for (int x = 0; x < w && matches.size() < maxResults; ++x) {
                    if (!colorWithinTolerance(row[x], targetColor, tol))
                        continue;
                    bool allMatch = true;
                    for (const auto& off : offsets) {
                        const int nx = x + off.dx, ny = y + off.dy;
                        if (nx < 0 || nx >= w || ny < 0 || ny >= h
                            || !colorWithinTolerance(img.pixel(nx, ny), off.color, tol)) {
                            allMatch = false;
                            break;
                        }
                    }
                    if (allMatch) {
                        matches.append(QVariantMap{
                            {"x", origin.x() + x},
                            {"y", origin.y() + y},
                            {"centerX", origin.x() + x},
                            {"centerY", origin.y() + y},
                            {"width", 1},
                            {"height", 1},
                            {"score", 1.0}});
                        bestScore = 1.0;
                    }
                }
            }
        } else if (method == "findImage") {
            const auto simText = op.text("similarity").trimmed();
            if (!op.ok)
                return false;
            bool sOk = false;
            const double similarity = simText.toDouble(&sOk);
            if (!sOk || !std::isfinite(similarity) || similarity < 0.1 || similarity > 1.0)
                return op.failOrRecover(QStringLiteral("相似度阈值应为 0.1–1.0。"), stopIfFail);

            // Load template from variable or file path
            QImage tpl;
            const auto tplRaw = op.raw("templateSource").trimmed();
            if (op.context.values().contains(tplRaw)) {
                tpl = op.context.values().value(tplRaw).value<QImage>();
            }
            if (tpl.isNull()) {
                const auto tplPath = op.text("templateSource").trimmed();
                if (!op.ok) return false;
                tpl = QImage(tplPath);
            }
            if (tpl.isNull())
                return op.failOrRecover(QStringLiteral("模板图片无效或无法加载。"), stopIfFail);

            tpl = tpl.convertToFormat(QImage::Format_ARGB32);
            const int sw = img.width(), sh = img.height();

            bool sMinOk = false, sMaxOk = false, sStepOk = false;
            const double scaleMin = op.text("scaleMin").trimmed().toDouble(&sMinOk);
            const double scaleMax = op.text("scaleMax").trimmed().toDouble(&sMaxOk);
            const double scaleStep = op.text("scaleStep").trimmed().toDouble(&sStepOk);
            if (!op.ok)
                return false;
            if (!sMinOk || !sMaxOk || !sStepOk || scaleMin < 0.5 || scaleMax > 2.0 || scaleMin > scaleMax || scaleStep < 0.05 || scaleStep > 0.5)
                return op.failOrRecover(QStringLiteral("模板缩放比例参数无效。"), stopIfFail);

            std::vector<double> scales;
            if (std::abs(scaleMax - scaleMin) < 1e-6) {
                scales.push_back(scaleMin);
            } else {
                for (double sc = scaleMin; sc <= scaleMax + 1e-6 && scales.size() < 21; sc += scaleStep)
                    scales.push_back(sc);
            }

            struct SamplePt { int x; int y; int r; int g; int b; };
            struct MatchHit { int x; int y; int w; int h; double scale; double score; };
            std::vector<MatchHit> hits;
            bool anyValidScale = false;

            for (double sc : scales) {
                QImage curTpl = (std::abs(sc - 1.0) < 1e-4)
                    ? tpl
                    : tpl.scaled(std::max(1, qRound(tpl.width() * sc)),
                                 std::max(1, qRound(tpl.height() * sc)),
                                 Qt::IgnoreAspectRatio, Qt::SmoothTransformation)
                          .convertToFormat(QImage::Format_ARGB32);
                const int tw = curTpl.width(), th = curTpl.height();
                if (tw > sw || th > sh)
                    continue;
                anyValidScale = true;

                std::vector<SamplePt> allPts;
                allPts.reserve(static_cast<size_t>(tw * th));
                for (int ty = 0; ty < th; ++ty) {
                    const auto* trow = reinterpret_cast<const QRgb*>(curTpl.constScanLine(ty));
                    for (int tx = 0; tx < tw; ++tx) {
                        if (qAlpha(trow[tx]) >= 128)
                            allPts.push_back({tx, ty, qRed(trow[tx]), qGreen(trow[tx]), qBlue(trow[tx])});
                    }
                }
                if (allPts.empty())
                    continue;

                std::vector<SamplePt> coarsePts;
                const size_t strideStep = std::max<size_t>(1, allPts.size() / 16);
                for (size_t i = 0; i < allPts.size(); i += strideStep)
                    coarsePts.push_back(allPts[i]);

                const double maxDiffAll = (1.0 - similarity) * 255.0 * 3.0 * static_cast<double>(allPts.size());
                const double maxDiffCoarse = (1.0 - std::max(0.0, similarity - 0.15)) * 255.0 * 3.0 * static_cast<double>(coarsePts.size());

                for (int y = 0; y <= sh - th; ++y) {
                    if ((y & 31) == 0 && services.cancelled && services.cancelled())
                        return op.fail(QStringLiteral("找图操作已取消。"));
                    for (int x = 0; x <= sw - tw; ++x) {
                        double coarseDiff = 0.0;
                        for (const auto& p : coarsePts) {
                            const QRgb px = reinterpret_cast<const QRgb*>(img.constScanLine(y + p.y))[x + p.x];
                            coarseDiff += std::abs(qRed(px) - p.r) + std::abs(qGreen(px) - p.g) + std::abs(qBlue(px) - p.b);
                            if (coarseDiff > maxDiffCoarse)
                                break;
                        }
                        if (coarseDiff > maxDiffCoarse)
                            continue;

                        double totalDiff = 0.0;
                        bool okMatch = true;
                        for (const auto& p : allPts) {
                            const QRgb px = reinterpret_cast<const QRgb*>(img.constScanLine(y + p.y))[x + p.x];
                            totalDiff += std::abs(qRed(px) - p.r) + std::abs(qGreen(px) - p.g) + std::abs(qBlue(px) - p.b);
                            if (totalDiff > maxDiffAll) {
                                okMatch = false;
                                break;
                            }
                        }
                        if (okMatch) {
                            const double score = 1.0 - totalDiff / (255.0 * 3.0 * static_cast<double>(allPts.size()));
                            hits.push_back({x, y, tw, th, sc, score});
                        }
                    }
                }
            }
            if (!anyValidScale)
                return op.failOrRecover(QStringLiteral("模板图片尺寸大于目标查找图像。"), stopIfFail);

            // Sort by score descending and apply non-maximum suppression (overlap > 50%)
            std::sort(hits.begin(), hits.end(), [](const MatchHit& a, const MatchHit& b) { return a.score > b.score; });
            std::vector<MatchHit> kept;
            for (const auto& hit : hits) {
                bool overlaps = false;
                for (const auto& prev : kept) {
                    if (std::abs(hit.x - prev.x) < std::max(hit.w, prev.w) / 2
                        && std::abs(hit.y - prev.y) < std::max(hit.h, prev.h) / 2) {
                        overlaps = true;
                        break;
                    }
                }
                if (!overlaps) {
                    kept.push_back(hit);
                    if (static_cast<int>(kept.size()) >= maxResults)
                        break;
                }
            }
            for (const auto& hit : kept) {
                matches.append(QVariantMap{
                    {"x", origin.x() + hit.x},
                    {"y", origin.y() + hit.y},
                    {"centerX", origin.x() + hit.x + hit.w / 2},
                    {"centerY", origin.y() + hit.y + hit.h / 2},
                    {"width", hit.w},
                    {"height", hit.h},
                    {"scale", hit.scale},
                    {"score", hit.score}});
                bestScore = std::max(bestScore, hit.score);
            }
        } else if (method == "findText") {
            const auto needle = op.text("searchText");
            const bool useRegex = op.flag("useRegex");
            const bool ignoreCase = op.flag("ignoreCase");
            const auto language = op.text("language");
            if (!op.ok)
                return false;

            QRegularExpression regex;
            if (useRegex) {
                regex = QRegularExpression(needle, ignoreCase ? QRegularExpression::CaseInsensitiveOption : QRegularExpression::NoPatternOption);
                if (!regex.isValid())
                    return op.failOrRecover(QStringLiteral("查找文本正则表达式无效：%1").arg(regex.errorString()), stopIfFail);
            }

            QString fullText, langUsed, ocrErr;
            QVariantList ocrLines;
            if (!runWinRtOcr(img, language, fullText, ocrLines, langUsed, ocrErr))
                return op.failOrRecover(ocrErr, stopIfFail);

            for (const auto& lineVar : ocrLines) {
                if (matches.size() >= maxResults)
                    break;
                const auto lineMap = lineVar.toMap();
                const QString lineText = lineMap.value("text").toString();
                const bool matched = useRegex
                    ? regex.match(lineText).hasMatch()
                    : lineText.contains(needle, ignoreCase ? Qt::CaseInsensitive : Qt::CaseSensitive);
                if (matched) {
                    const int lx = origin.x() + lineMap.value("x").toInt();
                    const int ly = origin.y() + lineMap.value("y").toInt();
                    const int lw = lineMap.value("width").toInt();
                    const int lh = lineMap.value("height").toInt();
                    matches.append(QVariantMap{
                        {"text", lineText},
                        {"x", lx},
                        {"y", ly},
                        {"centerX", lx + lw / 2},
                        {"centerY", ly + lh / 2},
                        {"width", lw},
                        {"height", lh},
                        {"score", 1.0}});
                    bestScore = 1.0;
                }
            }
        } else {
            return op.fail(QStringLiteral("不支持的查找类型：%1").arg(method));
        }

        const bool found = !matches.isEmpty();
        const auto first = found ? matches.first().toMap() : QVariantMap{};
        QMap<QString, QVariant> outs{
            {"found", found},
            {"x", found ? first.value("x").toInt() : -1},
            {"y", found ? first.value("y").toInt() : -1},
            {"centerX", found ? first.value("centerX").toInt() : -1},
            {"centerY", found ? first.value("centerY").toInt() : -1},
            {"score", bestScore},
            {"matches", matches},
            {"count", matches.size()},
            {"isSuccess", found}};

        if (!found && stopIfFail)
            return op.fail(QStringLiteral("未找到匹配目标。"));
        return op.commitOutputs(outs);
    }

    return op.fail(QStringLiteral("未知视觉模块类型。"));
}

} // namespace ap

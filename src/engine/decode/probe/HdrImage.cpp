#include "engine/decode/probe/HdrImage.h"

#include <QByteArray>
#include <QFile>
#include <QFileInfo>
#include <QtEndian>
#include <QtCore/qfloat16.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>

namespace drift {
namespace {

constexpr int kMaxSide = 8192;       // a larger picture is always reduced to this
constexpr int kMaxFileSide = 1 << 17; // sizes above this are treated as a corrupt header
constexpr qint64 kMaxHeaderBytes = 1 << 20;
constexpr qint64 kMaxBlockBytes = qint64(256) << 20;

QString tr(const char *text) { return QObject::tr(text); }

bool fail(QString *error, const QString &message)
{
    if (error)
        *error = message;
    return false;
}

// ---- half-precision floats ---------------------------------------------------------------

const float *halfTable()
{
    static const std::vector<float> table = [] {
        std::vector<float> t(65536);
        for (uint32_t h = 0; h < 65536; ++h) {
            const uint32_t sign = (h & 0x8000u) << 16;
            const uint32_t exp = (h >> 10) & 0x1fu;
            const uint32_t man = h & 0x3ffu;
            uint32_t bits;
            if (exp == 0) {
                if (man == 0) {
                    bits = sign;
                } else {
                    float f = std::ldexp(float(man), -24);
                    std::memcpy(&bits, &f, 4);
                    bits |= sign;
                }
            } else if (exp == 31) {
                bits = sign | 0x7f800000u | (man << 13);
            } else {
                bits = sign | ((exp + 112) << 23) | (man << 13);
            }
            std::memcpy(&t[h], &bits, 4);
        }
        return t;
    }();
    return table.data();
}

// ---- reducing to the output size ---------------------------------------------------------

void fitSize(int sw, int sh, int maxW, int maxH, int *dw, int *dh)
{
    double scale = 1.0;
    if (maxW > 0)
        scale = std::min(scale, double(maxW) / sw);
    if (maxH > 0)
        scale = std::min(scale, double(maxH) / sh);
    scale = std::min(scale, double(kMaxSide) / std::max(sw, sh));
    *dw = std::max(1, int(std::lround(sw * scale)));
    *dh = std::max(1, int(std::lround(sh * scale)));
}

// Adds source rows into the output cell each pixel falls in; finish() divides by the cell's
// pixel count, which is an exact area average for whole-pixel cells.
class Accumulator
{
public:
    Accumulator(int sw, int sh, int dw, int dh)
        : m_sw(sw), m_sh(sh), m_dw(dw), m_dh(dh)
        , m_sum(size_t(dw) * dh * 4, 0.0f)
        , m_cx(dw, 0), m_cy(dh, 0), m_mapX(sw)
    {
        for (int x = 0; x < sw; ++x) {
            m_mapX[x] = int(int64_t(x) * dw / sw);
            ++m_cx[m_mapX[x]];
        }
        for (int y = 0; y < sh; ++y)
            ++m_cy[int(int64_t(y) * dh / sh)];
    }

    void addRow(int sy, const float *rgba)
    {
        if (sy < 0 || sy >= m_sh)
            return;
        float *row = m_sum.data() + size_t(int64_t(sy) * m_dh / m_sh) * m_dw * 4;
        if (m_dw == m_sw) {
            for (int i = 0; i < m_sw * 4; ++i)
                row[i] += rgba[i];
            return;
        }
        for (int x = 0; x < m_sw; ++x) {
            float *d = row + size_t(m_mapX[x]) * 4;
            d[0] += rgba[x * 4];
            d[1] += rgba[x * 4 + 1];
            d[2] += rgba[x * 4 + 2];
            d[3] += rgba[x * 4 + 3];
        }
    }

    void finish(std::vector<float> *out)
    {
        for (int y = 0; y < m_dh; ++y) {
            for (int x = 0; x < m_dw; ++x) {
                const float inv = 1.0f / float(m_cx[x] * m_cy[y]);
                float *p = m_sum.data() + (size_t(y) * m_dw + x) * 4;
                for (int c = 0; c < 4; ++c)
                    p[c] *= inv;
            }
        }
        *out = std::move(m_sum);
    }

private:
    int m_sw, m_sh, m_dw, m_dh;
    std::vector<float> m_sum;
    std::vector<int> m_cx, m_cy, m_mapX;
};

// ---- OpenEXR -----------------------------------------------------------------------------

enum ExrCompression { kNone = 0, kRle, kZips, kZip, kPiz, kPxr24, kB44, kB44a, kDwaa, kDwab };
enum ExrPixel { kUint = 0, kHalf = 1, kFloat = 2 };

struct ExrChannel
{
    QByteArray name;
    int type = kHalf;
    bool pLinear = false;
    int xs = 1, ys = 1;
    int bytes() const { return type == kHalf ? 2 : 4; }
};

struct ExrHeader
{
    QList<ExrChannel> channels;
    int compression = kNone;
    int x0 = 0, y0 = 0, x1 = -1, y1 = -1;
    int lineOrder = 0;
    qint64 tableOffset = 0;
    int width() const { return x1 - x0 + 1; }
    int height() const { return y1 - y0 + 1; }
    int linesPerBlock() const
    {
        switch (compression) {
        case kZip: case kPxr24: return 16;
        case kPiz: case kB44: case kB44a: case kDwaa: return 32;
        case kDwab: return 256;
        default: return 1;
        }
    }
};

bool readExactly(QFile &f, void *dst, qint64 n)
{
    return f.read(static_cast<char *>(dst), n) == n;
}

bool parseExrHeader(QFile &f, ExrHeader *h, QString *error)
{
    quint8 start[8];
    if (!readExactly(f, start, 8) || qFromLittleEndian<quint32>(start) != 20000630u)
        return fail(error, tr("This is not an OpenEXR picture."));
    const quint32 flags = qFromLittleEndian<quint32>(start + 4);
    if (flags & 0x200u)
        return fail(error, tr("Tiled OpenEXR files are not supported yet."));
    if (flags & 0x800u)
        return fail(error, tr("Deep OpenEXR files are not supported."));
    if (flags & 0x1000u)
        return fail(error, tr("Multi-part OpenEXR files are not supported yet."));

    bool haveChannels = false, haveCompression = false, haveWindow = false;
    for (;;) {
        if (f.pos() > kMaxHeaderBytes)
            return fail(error, tr("The OpenEXR header is damaged."));
        QByteArray name;
        char ch;
        while (f.getChar(&ch) && ch != 0 && name.size() < 256)
            name.append(ch);
        if (name.isEmpty())
            break; // the empty name ends the header
        QByteArray type;
        while (f.getChar(&ch) && ch != 0 && type.size() < 256)
            type.append(ch);
        qint32 size = 0;
        if (!readExactly(f, &size, 4))
            return fail(error, tr("The OpenEXR header is damaged."));
        size = qFromLittleEndian(size);
        if (size < 0 || size > kMaxHeaderBytes)
            return fail(error, tr("The OpenEXR header is damaged."));
        const QByteArray value = f.read(size);
        if (value.size() != size)
            return fail(error, tr("The OpenEXR header is damaged."));
        const uchar *v = reinterpret_cast<const uchar *>(value.constData());
        if (name == "channels") {
            qint64 i = 0;
            while (i < size && v[i] != 0) {
                ExrChannel c;
                const qint64 e = value.indexOf('\0', int(i));
                if (e < 0 || e + 17 > size)
                    return fail(error, tr("The OpenEXR channel list is damaged."));
                c.name = value.mid(int(i), int(e - i));
                const uchar *p = v + e + 1;
                c.type = qFromLittleEndian<qint32>(p);
                c.pLinear = p[4] != 0;
                c.xs = qFromLittleEndian<qint32>(p + 8);
                c.ys = qFromLittleEndian<qint32>(p + 12);
                if (c.type < 0 || c.type > 2 || c.xs < 1 || c.ys < 1)
                    return fail(error, tr("The OpenEXR channel list is damaged."));
                h->channels.append(c);
                i = e + 17;
            }
            haveChannels = true;
        } else if (name == "compression" && size >= 1) {
            h->compression = v[0];
            haveCompression = true;
        } else if (name == "dataWindow" && size >= 16) {
            h->x0 = qFromLittleEndian<qint32>(v);
            h->y0 = qFromLittleEndian<qint32>(v + 4);
            h->x1 = qFromLittleEndian<qint32>(v + 8);
            h->y1 = qFromLittleEndian<qint32>(v + 12);
            haveWindow = true;
        } else if (name == "lineOrder" && size >= 1) {
            h->lineOrder = v[0];
        }
    }
    if (!haveChannels || !haveCompression || !haveWindow || h->channels.isEmpty())
        return fail(error, tr("The OpenEXR header is incomplete."));
    const qint64 w = qint64(h->x1) - h->x0 + 1, ht = qint64(h->y1) - h->y0 + 1;
    if (w < 1 || ht < 1 || w > kMaxFileSide || ht > kMaxFileSide)
        return fail(error, tr("The OpenEXR picture has an impossible size."));
    h->tableOffset = f.pos();
    return true;
}

// ---- compression: zlib, RLE ----

QByteArray inflateBytes(const uchar *data, int size, int expected)
{
    QByteArray framed(4 + size, Qt::Uninitialized);
    qToBigEndian<quint32>(quint32(expected), framed.data());
    std::memcpy(framed.data() + 4, data, size_t(size));
    QByteArray out = qUncompress(framed);
    return out.size() == expected ? out : QByteArray();
}

// Undoes the byte delta and the even/odd split the ZIP and RLE compressors apply.
QByteArray undoPredictorAndReorder(const QByteArray &in)
{
    const int n = int(in.size());
    QByteArray t = in;
    uchar *p = reinterpret_cast<uchar *>(t.data());
    for (int i = 1; i < n; ++i)
        p[i] = uchar(int(p[i - 1]) + int(p[i]) - 128);
    QByteArray out(n, Qt::Uninitialized);
    uchar *o = reinterpret_cast<uchar *>(out.data());
    const uchar *a = p;
    const uchar *b = p + (n + 1) / 2;
    int i = 0;
    while (i < n) {
        o[i++] = *a++;
        if (i < n)
            o[i++] = *b++;
    }
    return out;
}

QByteArray decodeRle(const uchar *in, int size, int expected)
{
    QByteArray out;
    out.reserve(expected);
    int i = 0;
    while (i < size) {
        const int c = int(qint8(in[i++]));
        if (c < 0) {
            const int n = -c;
            if (i + n > size)
                return {};
            out.append(reinterpret_cast<const char *>(in + i), n);
            i += n;
        } else {
            if (i >= size)
                return {};
            out.append(c + 1, char(in[i++]));
        }
        if (out.size() > expected)
            return {};
    }
    return out.size() == expected ? out : QByteArray();
}

// ---- compression: PIZ (Huffman + wavelet) ----

constexpr int kHufEncBits = 16;
constexpr int kHufEncSize = (1 << kHufEncBits) + 1;
constexpr int kHufDecBits = 14;
constexpr int kHufDecSize = 1 << kHufDecBits;
constexpr int kHufDecMask = kHufDecSize - 1;
constexpr int kShortZeroRun = 59;
constexpr int kLongZeroRun = 63;
constexpr int kShortestLongRun = 2 + kLongZeroRun - kShortZeroRun;

struct HufDec
{
    int len = 0;
    int lit = 0;
    int longIndex = -1;
};

class BitSource
{
public:
    BitSource(const uchar *p, qint64 n) : m_p(p), m_end(p + n) {}
    bool atEnd() const { return m_p >= m_end; }
    bool overrun() const { return m_over; }
    uint64_t bits(int n, uint64_t &c, int &lc)
    {
        while (lc < n) {
            c = (c << 8) | next();
            lc += 8;
        }
        lc -= n;
        return (c >> lc) & ((uint64_t(1) << n) - 1);
    }
    uint32_t next()
    {
        if (m_p >= m_end) {
            m_over = true;
            return 0;
        }
        return *m_p++;
    }
    const uchar *pos() const { return m_p; }

private:
    const uchar *m_p;
    const uchar *m_end;
    bool m_over = false;
};

bool hufUncompress(const uchar *in, int nIn, uint16_t *raw, int nRaw)
{
    if (nIn == 0)
        return nRaw == 0;
    if (nIn < 20)
        return false;
    const uint32_t im = qFromLittleEndian<quint32>(in);
    const uint32_t iM = qFromLittleEndian<quint32>(in + 4);
    const uint32_t nBits = qFromLittleEndian<quint32>(in + 12);
    if (im >= uint32_t(kHufEncSize) || iM >= uint32_t(kHufEncSize) || im > iM)
        return false;

    BitSource src(in + 20, nIn - 20);
    std::vector<uint64_t> hcode(kHufEncSize, 0);
    uint64_t c = 0;
    int lc = 0;
    for (uint32_t i = im; i <= iM; ++i) {
        const uint64_t l = hcode[i] = src.bits(6, c, lc);
        if (src.overrun())
            return false;
        if (l == uint64_t(kLongZeroRun)) {
            const uint32_t run = uint32_t(src.bits(8, c, lc)) + kShortestLongRun;
            if (i + run > iM + 1)
                return false;
            for (uint32_t k = 0; k < run; ++k)
                hcode[i + k] = 0;
            i += run - 1;
        } else if (l >= uint64_t(kShortZeroRun)) {
            const uint32_t run = uint32_t(l) - kShortZeroRun + 2;
            if (i + run > iM + 1)
                return false;
            for (uint32_t k = 0; k < run; ++k)
                hcode[i + k] = 0;
            i += run - 1;
        }
    }
    const uchar *dataStart = src.pos();
    const qint64 dataBytes = (in + nIn) - dataStart;
    if (qint64(nBits) > dataBytes * 8)
        return false;

    // Canonical code table.
    {
        uint64_t n[59] = {};
        for (int i = 0; i < kHufEncSize; ++i)
            n[hcode[i]] += 1;
        uint64_t cc = 0;
        for (int i = 58; i > 0; --i) {
            const uint64_t nc = (cc + n[i]) >> 1;
            n[i] = cc;
            cc = nc;
        }
        for (int i = 0; i < kHufEncSize; ++i) {
            const int l = int(hcode[i]);
            if (l > 0)
                hcode[i] = uint64_t(l) | (n[l]++ << 6);
        }
    }

    // Decoding table: short codes index it directly, long ones are listed per slot.
    std::vector<HufDec> dec(kHufDecSize);
    std::vector<std::vector<int>> longLists;
    for (uint32_t i = im; i <= iM; ++i) {
        const uint64_t code = hcode[i] >> 6;
        const int l = int(hcode[i] & 63);
        if (code >> l)
            return false;
        if (l > kHufDecBits) {
            HufDec &pl = dec[size_t(code >> (l - kHufDecBits))];
            if (pl.len)
                return false;
            if (pl.longIndex < 0) {
                pl.longIndex = int(longLists.size());
                longLists.emplace_back();
            }
            ++pl.lit;
            longLists[size_t(pl.longIndex)].push_back(int(i));
        } else if (l) {
            const uint64_t first = code << (kHufDecBits - l);
            const uint64_t count = uint64_t(1) << (kHufDecBits - l);
            for (uint64_t k = 0; k < count; ++k) {
                HufDec &pl = dec[size_t(first + k)];
                if (pl.len || pl.longIndex >= 0)
                    return false;
                pl.len = l;
                pl.lit = int(i);
            }
        }
    }

    const uchar *p = dataStart;
    const uchar *ie = dataStart + (qint64(nBits) + 7) / 8;
    uint16_t *out = raw;
    uint16_t *oe = raw + nRaw;
    c = 0;
    lc = 0;
    const int rlc = int(iM);

    auto getCode = [&](int po) -> bool {
        if (po == rlc) {
            if (lc < 8) {
                c = (c << 8) | (p < ie ? *p : 0);
                ++p;
                lc += 8;
            }
            lc -= 8;
            const int cs = int((c >> lc) & 0xff);
            if (out == raw || out + cs > oe)
                return false;
            const uint16_t s = out[-1];
            for (int k = 0; k < cs; ++k)
                *out++ = s;
        } else if (out < oe) {
            *out++ = uint16_t(po);
        } else {
            return false;
        }
        return true;
    };

    while (p < ie) {
        c = (c << 8) | *p++;
        lc += 8;
        while (lc >= kHufDecBits) {
            const HufDec &pl = dec[size_t((c >> (lc - kHufDecBits)) & kHufDecMask)];
            if (pl.len) {
                lc -= pl.len;
                if (!getCode(pl.lit))
                    return false;
            } else {
                if (pl.longIndex < 0)
                    return false;
                const std::vector<int> &list = longLists[size_t(pl.longIndex)];
                bool matched = false;
                for (int sym : list) {
                    const int l = int(hcode[size_t(sym)] & 63);
                    while (lc < l && p < ie) {
                        c = (c << 8) | *p++;
                        lc += 8;
                    }
                    if (lc >= l && (hcode[size_t(sym)] >> 6) == ((c >> (lc - l)) & ((uint64_t(1) << l) - 1))) {
                        lc -= l;
                        if (!getCode(sym))
                            return false;
                        matched = true;
                        break;
                    }
                }
                if (!matched)
                    return false;
            }
        }
    }
    const int tail = int((8 - qint64(nBits)) & 7);
    c >>= tail;
    lc -= tail;
    while (lc > 0) {
        const HufDec &pl = dec[size_t((c << (kHufDecBits - lc)) & kHufDecMask)];
        if (!pl.len)
            return false;
        lc -= pl.len;
        if (!getCode(pl.lit))
            return false;
    }
    return out == oe;
}

inline void wdec14(uint16_t l, uint16_t h, uint16_t &a, uint16_t &b)
{
    const int ls = int16_t(l);
    const int hs = int16_t(h);
    const int ai = ls + (hs & 1) + (hs >> 1);
    a = uint16_t(ai);
    b = uint16_t(ai - hs);
}

inline void wdec16(uint16_t l, uint16_t h, uint16_t &a, uint16_t &b)
{
    const int m = l;
    const int d = h;
    const int bb = (m - (d >> 1)) & 0xffff;
    const int aa = (d + bb - (1 << 15)) & 0xffff;
    b = uint16_t(bb);
    a = uint16_t(aa);
}

void wav2Decode(uint16_t *in, int nx, int ox, int ny, int oy, uint16_t mx)
{
    const bool w14 = mx < (1 << 14);
    const int n = nx > ny ? ny : nx;
    int p = 1;
    while (p <= n)
        p <<= 1;
    p >>= 1;
    int p2 = p;
    p >>= 1;
    auto dec = [&](uint16_t l, uint16_t h, uint16_t &a, uint16_t &b) {
        if (w14)
            wdec14(l, h, a, b);
        else
            wdec16(l, h, a, b);
    };
    while (p >= 1) {
        uint16_t *py = in;
        uint16_t *ey = in + ptrdiff_t(oy) * (ny - p2);
        const ptrdiff_t oy1 = ptrdiff_t(oy) * p;
        const ptrdiff_t oy2 = ptrdiff_t(oy) * p2;
        const ptrdiff_t ox1 = ptrdiff_t(ox) * p;
        const ptrdiff_t ox2 = ptrdiff_t(ox) * p2;
        uint16_t i00, i01, i10, i11;
        for (; py <= ey; py += oy2) {
            uint16_t *px = py;
            uint16_t *ex = py + ptrdiff_t(ox) * (nx - p2);
            for (; px <= ex; px += ox2) {
                uint16_t *p01 = px + ox1;
                uint16_t *p10 = px + oy1;
                uint16_t *p11 = p10 + ox1;
                dec(*px, *p10, i00, i10);
                dec(*p01, *p11, i01, i11);
                dec(i00, i01, *px, *p01);
                dec(i10, i11, *p10, *p11);
            }
            if (nx & p) {
                uint16_t *p10 = px + oy1;
                dec(*px, *p10, i00, *p10);
                *px = i00;
            }
        }
        if (ny & p) {
            uint16_t *px = py;
            uint16_t *ex = py + ptrdiff_t(ox) * (nx - p2);
            for (; px <= ex; px += ox2) {
                uint16_t *p01 = px + ox1;
                dec(*px, *p01, i00, *p01);
                *px = i00;
            }
        }
        p2 = p;
        p >>= 1;
    }
}

// Raw scanline-ordered bytes (line by line, channel by channel) of one PIZ block.
QByteArray decodePiz(const uchar *in, int size, const ExrHeader &h, int nLines, int expected)
{
    constexpr int kBitmapSize = 8192;
    if (size < 4)
        return {};
    int pos = 0;
    const int minNonZero = qFromLittleEndian<quint16>(in);
    const int maxNonZero = qFromLittleEndian<quint16>(in + 2);
    pos = 4;
    if (maxNonZero >= kBitmapSize)
        return {};
    std::vector<uint8_t> bitmap(kBitmapSize, 0);
    if (minNonZero <= maxNonZero) {
        const int n = maxNonZero - minNonZero + 1;
        if (pos + n > size)
            return {};
        std::memcpy(bitmap.data() + minNonZero, in + pos, size_t(n));
        pos += n;
    }
    std::vector<uint16_t> lut(65536, 0);
    int k = 0;
    for (int i = 0; i < 65536; ++i) {
        if (i == 0 || (bitmap[size_t(i >> 3)] & (1 << (i & 7))))
            lut[size_t(k++)] = uint16_t(i);
    }
    const uint16_t maxValue = uint16_t(k - 1);

    if (pos + 4 > size)
        return {};
    const int length = qFromLittleEndian<qint32>(in + pos);
    pos += 4;
    if (length < 0 || pos + length > size)
        return {};

    const int w = h.width();
    struct Plane { int size; size_t start; };
    std::vector<Plane> planes;
    size_t total = 0;
    for (const ExrChannel &c : h.channels) {
        const int s = c.type == kHalf ? 1 : 2;
        planes.push_back({s, total});
        total += size_t(w) * nLines * s;
    }
    std::vector<uint16_t> tmp(total, 0);
    if (!hufUncompress(in + pos, length, tmp.data(), int(total)))
        return {};
    for (const Plane &pl : planes) {
        for (int j = 0; j < pl.size; ++j)
            wav2Decode(tmp.data() + pl.start + j, w, pl.size, nLines, w * pl.size, maxValue);
    }
    for (uint16_t &v : tmp)
        v = lut[v];

    QByteArray out(expected, Qt::Uninitialized);
    uchar *o = reinterpret_cast<uchar *>(out.data());
    std::vector<size_t> cursor(planes.size());
    for (size_t i = 0; i < planes.size(); ++i)
        cursor[i] = planes[i].start;
    for (int y = 0; y < nLines; ++y) {
        for (size_t i = 0; i < planes.size(); ++i) {
            const size_t count = size_t(w) * planes[i].size;
            for (size_t j = 0; j < count; ++j) {
                qToLittleEndian<quint16>(tmp[cursor[i] + j], o);
                o += 2;
            }
            cursor[i] += count;
        }
    }
    return out;
}

// ---- compression: PXR24 ----

QByteArray decodePxr24(const uchar *in, int size, const ExrHeader &h, int nLines, int expected)
{
    const int w = h.width();
    qint64 packed = 0;
    for (int y = 0; y < nLines; ++y) {
        for (const ExrChannel &c : h.channels)
            packed += qint64(w) * (c.type == kHalf ? 2 : c.type == kFloat ? 3 : 4);
    }
    const QByteArray flat = inflateBytes(in, size, int(packed));
    if (flat.isEmpty())
        return {};
    QByteArray out(expected, Qt::Uninitialized);
    uchar *o = reinterpret_cast<uchar *>(out.data());
    const uchar *p = reinterpret_cast<const uchar *>(flat.constData());
    for (int y = 0; y < nLines; ++y) {
        for (const ExrChannel &c : h.channels) {
            uint32_t pixel = 0;
            if (c.type == kHalf) {
                const uchar *p0 = p, *p1 = p + w;
                p += 2 * w;
                for (int x = 0; x < w; ++x) {
                    pixel += (uint32_t(p0[x]) << 8) | p1[x];
                    qToLittleEndian<quint16>(quint16(pixel), o);
                    o += 2;
                }
            } else if (c.type == kFloat) {
                const uchar *p0 = p, *p1 = p + w, *p2 = p + 2 * w;
                p += 3 * w;
                for (int x = 0; x < w; ++x) {
                    pixel += (uint32_t(p0[x]) << 24) | (uint32_t(p1[x]) << 16) | (uint32_t(p2[x]) << 8);
                    qToLittleEndian<quint32>(pixel, o);
                    o += 4;
                }
            } else {
                const uchar *p0 = p, *p1 = p + w, *p2 = p + 2 * w, *p3 = p + 3 * w;
                p += 4 * w;
                for (int x = 0; x < w; ++x) {
                    pixel += (uint32_t(p0[x]) << 24) | (uint32_t(p1[x]) << 16) | (uint32_t(p2[x]) << 8) | p3[x];
                    qToLittleEndian<quint32>(pixel, o);
                    o += 4;
                }
            }
        }
    }
    return out;
}

// ---- compression: B44 / B44A ----

void unpack14(const uchar *b, uint16_t s[16])
{
    s[0] = uint16_t((b[0] << 8) | b[1]);
    const int shift = b[2] >> 2;
    const int bias = 0x20 << shift;
    s[4] = uint16_t(s[0] + ((((b[2] << 4) | (b[3] >> 4)) & 0x3f) << shift) - bias);
    s[8] = uint16_t(s[4] + ((((b[3] << 2) | (b[4] >> 6)) & 0x3f) << shift) - bias);
    s[12] = uint16_t(s[8] + ((b[4] & 0x3f) << shift) - bias);
    s[1] = uint16_t(s[0] + ((b[5] >> 2) << shift) - bias);
    s[5] = uint16_t(s[4] + ((((b[5] << 4) | (b[6] >> 4)) & 0x3f) << shift) - bias);
    s[9] = uint16_t(s[8] + ((((b[6] << 2) | (b[7] >> 6)) & 0x3f) << shift) - bias);
    s[13] = uint16_t(s[12] + ((b[7] & 0x3f) << shift) - bias);
    s[2] = uint16_t(s[1] + ((b[8] >> 2) << shift) - bias);
    s[6] = uint16_t(s[5] + ((((b[8] << 4) | (b[9] >> 4)) & 0x3f) << shift) - bias);
    s[10] = uint16_t(s[9] + ((((b[9] << 2) | (b[10] >> 6)) & 0x3f) << shift) - bias);
    s[14] = uint16_t(s[13] + ((b[10] & 0x3f) << shift) - bias);
    s[3] = uint16_t(s[2] + ((b[11] >> 2) << shift) - bias);
    s[7] = uint16_t(s[6] + ((((b[11] << 4) | (b[12] >> 4)) & 0x3f) << shift) - bias);
    s[11] = uint16_t(s[10] + ((((b[12] << 2) | (b[13] >> 6)) & 0x3f) << shift) - bias);
    s[15] = uint16_t(s[14] + ((b[13] & 0x3f) << shift) - bias);
    for (int i = 0; i < 16; ++i)
        s[i] = (s[i] & 0x8000) ? uint16_t(s[i] & 0x7fff) : uint16_t(~s[i]);
}

void unpack3(const uchar *b, uint16_t s[16])
{
    uint16_t t = uint16_t((b[0] << 8) | b[1]);
    t = (t & 0x8000) ? uint16_t(t & 0x7fff) : uint16_t(~t);
    for (int i = 0; i < 16; ++i)
        s[i] = t;
}

QByteArray decodeB44(const uchar *in, int size, const ExrHeader &h, int nLines, int expected)
{
    const int w = h.width();
    std::vector<QByteArray> planes;
    int pos = 0;
    for (const ExrChannel &c : h.channels) {
        if (c.pLinear)
            return {};
        QByteArray plane(w * nLines * c.bytes(), Qt::Uninitialized);
        if (c.type != kHalf) {
            if (pos + plane.size() > size)
                return {};
            std::memcpy(plane.data(), in + pos, size_t(plane.size()));
            pos += int(plane.size());
        } else {
            uchar *dst = reinterpret_cast<uchar *>(plane.data());
            for (int y = 0; y < nLines; y += 4) {
                for (int x = 0; x < w; x += 4) {
                    uint16_t s[16];
                    if (pos + 3 > size)
                        return {};
                    if (in[pos + 2] >= (13 << 2)) {
                        unpack3(in + pos, s);
                        pos += 3;
                    } else {
                        if (pos + 14 > size)
                            return {};
                        unpack14(in + pos, s);
                        pos += 14;
                    }
                    const int nx = std::min(4, w - x);
                    const int ny = std::min(4, nLines - y);
                    for (int yy = 0; yy < ny; ++yy) {
                        for (int xx = 0; xx < nx; ++xx)
                            qToLittleEndian<quint16>(s[yy * 4 + xx], dst + 2 * (size_t(y + yy) * w + x + xx));
                    }
                }
            }
        }
        planes.push_back(plane);
    }
    QByteArray out(expected, Qt::Uninitialized);
    uchar *o = reinterpret_cast<uchar *>(out.data());
    for (int y = 0; y < nLines; ++y) {
        for (size_t i = 0; i < planes.size(); ++i) {
            const int row = w * h.channels[int(i)].bytes();
            std::memcpy(o, planes[i].constData() + size_t(y) * row, size_t(row));
            o += row;
        }
    }
    return out;
}


// ---- compression: DWAA / DWAB ----
//
// The lossy DCT format of OpenEXR 2 and later (Poly Haven's EXR maps use it). This follows the
// reference decoder in OpenEXR (src/lib/OpenEXRCore/internal_dwa_*.h, BSD-3-Clause,
// Copyright (c) Contributors to the OpenEXR Project, Industrial Light & Magic): the same
// stream layout, zig-zag order, 709 colour transform and half-float lookup, with a plain
// scalar inverse DCT. Colour channels (R, G, B) are coded as one three-plane DCT group, Y / BY / RY as
// single planes, A and anything else losslessly.

enum DwaScheme { kDwaUnknown = 0, kDwaLossy = 1, kDwaRle = 2 };

struct DwaRule
{
    QByteArray suffix;
    int scheme = kDwaUnknown;
    int type = kHalf;
    int csc = -1;
    bool nocase = false;
};

QList<DwaRule> dwaDefaultRules(bool legacy)
{
    QList<DwaRule> rules;
    const auto add = [&](const char *name, int scheme, int csc) {
        for (int t : {int(kHalf), int(kFloat)}) {
            rules.append({QByteArray(name), scheme, t, csc, legacy});
        }
    };
    if (legacy) {
        for (const char *n : {"r", "red"}) add(n, kDwaLossy, 0);
        for (const char *n : {"g", "grn", "green"}) add(n, kDwaLossy, 1);
        for (const char *n : {"b", "blu", "blue"}) add(n, kDwaLossy, 2);
        for (const char *n : {"y", "by", "ry"}) add(n, kDwaLossy, -1);
    } else {
        add("R", kDwaLossy, 0);
        add("G", kDwaLossy, 1);
        add("B", kDwaLossy, 2);
        add("Y", kDwaLossy, -1);
        add("BY", kDwaLossy, -1);
        add("RY", kDwaLossy, -1);
    }
    for (int t : {int(kUint), int(kHalf), int(kFloat)})
        rules.append({legacy ? QByteArray("a") : QByteArray("A"), kDwaRle, t, -1, legacy});
    return rules;
}

bool dwaReadRules(const uchar *p, int size, QList<DwaRule> *rules)
{
    int i = 0;
    while (i < size) {
        const int end = QByteArray::fromRawData(reinterpret_cast<const char *>(p) + i, size - i).indexOf('\0');
        if (end < 0 || i + end + 3 > size)
            return false;
        DwaRule r;
        r.suffix = QByteArray(reinterpret_cast<const char *>(p) + i, end);
        const int value = p[i + end + 1];
        r.type = p[i + end + 2];
        r.csc = (value >> 4) - 1;
        r.scheme = (value >> 2) & 3;
        r.nocase = (value & 1) != 0;
        if (r.csc < -1 || r.csc >= 3 || r.scheme > kDwaRle || r.type > kFloat)
            return false;
        rules->append(r);
        i += end + 3;
    }
    return true;
}

const std::vector<uint16_t> &dwaToLinear()
{
    static const std::vector<uint16_t> table = [] {
        std::vector<uint16_t> t(65536);
        const float *half = halfTable();
        for (uint32_t x = 0; x < 65536; ++x) {
            if (x == 0 || (x & 0x7c00) == 0x7c00) {
                t[x] = 0;
                continue;
            }
            float f = half[x];
            const float sign = f < 0.0f ? -1.0f : 1.0f;
            f = std::fabs(f);
            float px, py;
            if (f <= 1.0f) {
                px = f;
                py = 2.2f;
            } else {
                px = 9.02501329156f; // e^2.2
                py = f - 1.0f;
            }
            const qfloat16 h(sign * std::pow(px, py));
            std::memcpy(&t[x], &h, 2);
        }
        return t;
    }();
    return table;
}

inline uint16_t floatToHalfBits(float v)
{
    const qfloat16 h(v);
    uint16_t bits;
    std::memcpy(&bits, &h, 2);
    return bits;
}

void dctInverse8x8(float *data)
{
    static const float a = .5f * std::cos(3.14159f / 4.0f);
    static const float b = .5f * std::cos(3.14159f / 16.0f);
    static const float c = .5f * std::cos(3.14159f / 8.0f);
    static const float d = .5f * std::cos(3.f * 3.14159f / 16.0f);
    static const float e = .5f * std::cos(5.f * 3.14159f / 16.0f);
    static const float f = .5f * std::cos(3.f * 3.14159f / 8.0f);
    static const float g = .5f * std::cos(7.f * 3.14159f / 16.0f);
    float alpha[4], beta[4], theta[4], gamma[4];
    for (int row = 0; row < 8; ++row) {
        float *r = data + row * 8;
        alpha[0] = c * r[2]; alpha[1] = f * r[2]; alpha[2] = c * r[6]; alpha[3] = f * r[6];
        beta[0] = b * r[1] + d * r[3] + e * r[5] + g * r[7];
        beta[1] = d * r[1] - g * r[3] - b * r[5] - e * r[7];
        beta[2] = e * r[1] - b * r[3] + g * r[5] + d * r[7];
        beta[3] = g * r[1] - e * r[3] + d * r[5] - b * r[7];
        theta[0] = a * (r[0] + r[4]); theta[3] = a * (r[0] - r[4]);
        theta[1] = alpha[0] + alpha[3]; theta[2] = alpha[1] - alpha[2];
        gamma[0] = theta[0] + theta[1]; gamma[1] = theta[3] + theta[2];
        gamma[2] = theta[3] - theta[2]; gamma[3] = theta[0] - theta[1];
        r[0] = gamma[0] + beta[0]; r[1] = gamma[1] + beta[1]; r[2] = gamma[2] + beta[2]; r[3] = gamma[3] + beta[3];
        r[4] = gamma[3] - beta[3]; r[5] = gamma[2] - beta[2]; r[6] = gamma[1] - beta[1]; r[7] = gamma[0] - beta[0];
    }
    for (int col = 0; col < 8; ++col) {
        alpha[0] = c * data[16 + col]; alpha[1] = f * data[16 + col];
        alpha[2] = c * data[48 + col]; alpha[3] = f * data[48 + col];
        beta[0] = b * data[8 + col] + d * data[24 + col] + e * data[40 + col] + g * data[56 + col];
        beta[1] = d * data[8 + col] - g * data[24 + col] - b * data[40 + col] - e * data[56 + col];
        beta[2] = e * data[8 + col] - b * data[24 + col] + g * data[40 + col] + d * data[56 + col];
        beta[3] = g * data[8 + col] - e * data[24 + col] + d * data[40 + col] - b * data[56 + col];
        theta[0] = a * (data[col] + data[32 + col]); theta[3] = a * (data[col] - data[32 + col]);
        theta[1] = alpha[0] + alpha[3]; theta[2] = alpha[1] - alpha[2];
        gamma[0] = theta[0] + theta[1]; gamma[1] = theta[3] + theta[2];
        gamma[2] = theta[3] - theta[2]; gamma[3] = theta[0] - theta[1];
        data[col] = gamma[0] + beta[0]; data[8 + col] = gamma[1] + beta[1];
        data[16 + col] = gamma[2] + beta[2]; data[24 + col] = gamma[3] + beta[3];
        data[32 + col] = gamma[3] - beta[3]; data[40 + col] = gamma[2] - beta[2];
        data[48 + col] = gamma[1] - beta[1]; data[56 + col] = gamma[0] - beta[0];
    }
}

// The reading order of the 8x8 block: coefficient k of the picture grid is zig-zag entry kZigZag[k].
const int kZigZag[64] = {
    0, 1, 5, 6, 14, 15, 27, 28, 2, 4, 7, 13, 16, 26, 29, 42,
    3, 8, 12, 17, 25, 30, 41, 43, 9, 11, 18, 24, 31, 40, 44, 53,
    10, 19, 23, 32, 39, 45, 52, 54, 20, 22, 33, 38, 46, 51, 55, 60,
    21, 34, 37, 47, 50, 56, 59, 61, 35, 36, 48, 49, 57, 58, 62, 63};

struct DwaStreams
{
    const uint16_t *ac = nullptr;
    const uint16_t *acEnd = nullptr;
    const uint16_t *dc = nullptr;
    const uint16_t *dcEnd = nullptr;
};

// One group of 1 (single plane) or 3 (R, G, B) lossy planes of width x height. `rows[plane][y]`
// is where row y of the plane's half-float output goes.
bool dwaDecodeLossy(DwaStreams &st, int planes, uint8_t *const *const *rows, int width, int height,
                    bool linearise)
{
    const int blocksX = (width + 7) / 8, blocksY = (height + 7) / 8;
    const float *half = halfTable();
    const std::vector<uint16_t> &toLinear = dwaToLinear();
    const uint16_t *dcPlane[3];
    if (size_t(st.dcEnd - st.dc) < size_t(planes) * blocksX * blocksY)
        return false;
    for (int p = 0; p < planes; ++p)
        dcPlane[p] = st.dc + size_t(p) * blocksX * blocksY;
    st.dc += size_t(planes) * blocksX * blocksY;

    for (int by = 0; by < blocksY; ++by) {
        for (int bx = 0; bx < blocksX; ++bx) {
            float block[3][64];
            for (int p = 0; p < planes; ++p) {
                uint16_t zig[64] = {};
                zig[0] = qFromLittleEndian<quint16>(dcPlane[p]++);
                int comp = 1, lastNonZero = 0;
                while (comp < 64) {
                    if (st.ac >= st.acEnd)
                        return false;
                    const uint16_t val = qFromLittleEndian<quint16>(st.ac);
                    if ((val & 0xff00) == 0xff00) {
                        const int count = val & 0xff;
                        comp += count == 0 ? 64 : count;
                    } else {
                        if (comp < 64)
                            zig[comp] = val;
                        lastNonZero = comp;
                        ++comp;
                    }
                    ++st.ac;
                }
                if (lastNonZero == 0) {
                    const float v = half[zig[0]] * 3.535536e-01f * 3.535536e-01f;
                    for (float &x : block[p])
                        x = v;
                } else {
                    for (int k = 0; k < 64; ++k)
                        block[p][k] = half[zig[kZigZag[k]]];
                    dctInverse8x8(block[p]);
                }
            }
            if (planes == 3) {
                for (int i = 0; i < 64; ++i) {
                    const float s0 = block[0][i], s1 = block[1][i], s2 = block[2][i];
                    block[0][i] = s0 + 1.5747f * s2;
                    block[1][i] = s0 - 0.1873f * s1 - 0.4682f * s2;
                    block[2][i] = s0 + 1.8556f * s1;
                }
            }
            for (int p = 0; p < planes; ++p) {
                for (int yy = 0; yy < 8 && by * 8 + yy < height; ++yy) {
                    uint8_t *dst = rows[p][by * 8 + yy] + size_t(bx) * 16;
                    for (int xx = 0; xx < 8 && bx * 8 + xx < width; ++xx) {
                        uint16_t v = floatToHalfBits(block[p][yy * 8 + xx]);
                        if (linearise)
                            v = toLinear[v];
                        qToLittleEndian<quint16>(v, dst + xx * 2);
                    }
                }
            }
        }
    }
    return true;
}

QByteArray decodeDwa(const uchar *in, int size, const ExrHeader &h, int nLines, int expected, QString *why)
{
    constexpr int kHeader = 11 * 8;
    const auto bad = [&](const char *text) {
        if (why)
            *why = QObject::tr(text);
        return QByteArray();
    };
    if (size < kHeader)
        return bad("A DWA block is too short.");
    quint64 c[11];
    for (int i = 0; i < 11; ++i)
        c[i] = qFromLittleEndian<quint64>(in + i * 8);
    const quint64 version = c[0], unkRaw = c[1], unkPacked = c[2], acPacked = c[3], dcPacked = c[4],
                  rlePacked = c[5], rleSize = c[6], rleRaw = c[7], acCount = c[8], dcCount = c[9],
                  acMode = c[10];
    const quint64 limit = quint64(size);
    if (version > 2 || unkPacked > limit || acPacked > limit || dcPacked > limit || rlePacked > limit
        || unkRaw > quint64(expected) || rleRaw > quint64(expected) || rleSize > quint64(expected) * 2 + 1024
        || acCount > quint64(expected) * 2 || dcCount > quint64(expected))
        return bad("A DWA block is damaged.");

    int pos = kHeader;
    QList<DwaRule> rules;
    if (version < 2) {
        rules = dwaDefaultRules(true);
    } else {
        if (pos + 2 > size)
            return bad("A DWA block is damaged.");
        const int ruleSize = qFromLittleEndian<quint16>(in + pos);
        if (ruleSize < 2 || pos + ruleSize > size || !dwaReadRules(in + pos + 2, ruleSize - 2, &rules))
            return bad("A DWA block is damaged.");
        pos += ruleSize;
    }
    if (quint64(pos) + unkPacked + acPacked + dcPacked + rlePacked > limit)
        return bad("A DWA block is damaged.");
    const uchar *unkIn = in + pos;
    const uchar *acIn = unkIn + unkPacked;
    const uchar *dcIn = acIn + acPacked;
    const uchar *rleIn = dcIn + dcPacked;

    const int w = h.width();
    const int nCh = int(h.channels.size());
    std::vector<int> scheme(size_t(nCh), kDwaUnknown);
    struct Group { int idx[3] = {-1, -1, -1}; QByteArray prefix; };
    std::vector<Group> groups;
    for (int ci = 0; ci < nCh; ++ci) {
        const QByteArray &name = h.channels[ci].name;
        const int dot = name.lastIndexOf('.');
        const QByteArray suffix = dot < 0 ? name : name.mid(dot + 1);
        const QByteArray prefix = dot < 0 ? QByteArray() : name.left(dot + 1);
        int gi = -1;
        for (size_t k = 0; k < groups.size(); ++k) {
            if (groups[k].prefix == prefix)
                gi = int(k);
        }
        if (gi < 0) {
            groups.push_back(Group());
            groups.back().prefix = prefix;
            gi = int(groups.size()) - 1;
        }
        for (const DwaRule &r : rules) {
            if (r.type != h.channels[ci].type)
                continue;
            const bool same = r.nocase ? suffix.toLower() == r.suffix.toLower() : suffix == r.suffix;
            if (!same)
                continue;
            scheme[size_t(ci)] = r.scheme;
            if (r.csc >= 0)
                groups[size_t(gi)].idx[r.csc] = ci;
        }
    }

    // Plain data: "unknown" channels are zlib-packed scanlines, alpha-like ones are run-length coded bytes.
    QByteArray unknown, rle;
    if (unkPacked) {
        unknown = inflateBytes(unkIn, int(unkPacked), int(unkRaw));
        if (unknown.size() != qint64(unkRaw))
            return bad("A DWA block is damaged.");
    }
    if (rleRaw) {
        const QByteArray packed = inflateBytes(rleIn, int(rlePacked), int(rleSize));
        if (packed.isEmpty())
            return bad("A DWA block is damaged.");
        rle = decodeRle(reinterpret_cast<const uchar *>(packed.constData()), int(packed.size()), int(rleRaw));
        if (rle.isEmpty())
            return bad("A DWA block is damaged.");
    }
    std::vector<uint16_t> acBuf, dcBuf;
    if (acPacked) {
        acBuf.resize(size_t(acCount));
        if (acMode == 0) {
            if (!hufUncompress(acIn, int(acPacked), acBuf.data(), int(acCount)))
                return bad("A DWA block is damaged.");
        } else if (acMode == 1) {
            const QByteArray raw = inflateBytes(acIn, int(acPacked), int(acCount * 2));
            if (raw.size() != qint64(acCount * 2))
                return bad("A DWA block is damaged.");
            for (size_t i = 0; i < acBuf.size(); ++i)
                acBuf[i] = qFromLittleEndian<quint16>(raw.constData() + 2 * i);
        } else {
            return bad("A DWA block is damaged.");
        }
    }
    if (dcPacked) {
        const QByteArray planar = inflateBytes(dcIn, int(dcPacked), int(dcCount * 2));
        if (planar.size() != qint64(dcCount * 2))
            return bad("A DWA block is damaged.");
        const QByteArray flat = undoPredictorAndReorder(planar);
        dcBuf.resize(size_t(dcCount));
        for (size_t i = 0; i < dcBuf.size(); ++i)
            dcBuf[i] = qFromLittleEndian<quint16>(flat.constData() + 2 * i);
    } else if (dcCount != 0) {
        return bad("A DWA block is damaged.");
    }

    QByteArray out(expected, '\0');
    uint8_t *o = reinterpret_cast<uint8_t *>(out.data());
    qint64 lineBytes = 0;
    std::vector<qint64> chOff(static_cast<size_t>(nCh));
    for (int ci = 0; ci < nCh; ++ci) {
        chOff[size_t(ci)] = lineBytes;
        lineBytes += qint64(w) * h.channels[ci].bytes();
    }
    std::vector<std::vector<uint8_t *>> rowPtr(static_cast<size_t>(nCh));
    for (int ci = 0; ci < nCh; ++ci) {
        for (int y = 0; y < nLines; ++y)
            rowPtr[size_t(ci)].push_back(o + y * lineBytes + chOff[size_t(ci)]);
    }

    DwaStreams st;
    st.ac = acBuf.data();
    st.acEnd = acBuf.data() + acBuf.size();
    st.dc = dcBuf.data();
    st.dcEnd = dcBuf.data() + dcBuf.size();
    std::vector<bool> done(size_t(nCh), false);

    // Colour groups first, then the single lossy planes, in channel order.
    for (const Group &g : groups) {
        if (g.idx[0] < 0 || g.idx[1] < 0 || g.idx[2] < 0)
            continue;
        for (int k = 0; k < 3; ++k) {
            if (scheme[size_t(g.idx[k])] != kDwaLossy || h.channels[g.idx[k]].type != kHalf)
                return bad("This OpenEXR picture stores float colour with DWA, which is not supported yet.");
        }
        uint8_t *const *rows[3] = {rowPtr[size_t(g.idx[0])].data(), rowPtr[size_t(g.idx[1])].data(),
                                   rowPtr[size_t(g.idx[2])].data()};
        if (!dwaDecodeLossy(st, 3, rows, w, nLines, true))
            return bad("A DWA block is damaged.");
        for (int k = 0; k < 3; ++k)
            done[size_t(g.idx[k])] = true;
    }
    qint64 unknownPos = 0, rlePos = 0;
    for (int ci = 0; ci < nCh; ++ci) {
        if (done[size_t(ci)])
            continue;
        const ExrChannel &ch = h.channels[ci];
        const qint64 planeBytes = qint64(w) * nLines * ch.bytes();
        if (scheme[size_t(ci)] == kDwaLossy) {
            if (ch.type != kHalf)
                return bad("This OpenEXR picture stores float data with DWA, which is not supported yet.");
            uint8_t *const *rows[1] = {rowPtr[size_t(ci)].data()};
            if (!dwaDecodeLossy(st, 1, rows, w, nLines, !ch.pLinear))
                return bad("A DWA block is damaged.");
        } else if (scheme[size_t(ci)] == kDwaRle) {
            if (rlePos + planeBytes > rle.size())
                return bad("A DWA block is damaged.");
            const uchar *src = reinterpret_cast<const uchar *>(rle.constData()) + rlePos;
            const int bytes = ch.bytes();
            for (int y = 0; y < nLines; ++y) {
                for (int x = 0; x < w; ++x) {
                    for (int b = 0; b < bytes; ++b)
                        rowPtr[size_t(ci)][size_t(y)][x * bytes + b] = src[qint64(b) * w * nLines + qint64(y) * w + x];
                }
            }
            rlePos += planeBytes;
        } else {
            if (unknownPos + planeBytes > unknown.size())
                return bad("A DWA block is damaged.");
            const uchar *src = reinterpret_cast<const uchar *>(unknown.constData()) + unknownPos;
            for (int y = 0; y < nLines; ++y)
                std::memcpy(rowPtr[size_t(ci)][size_t(y)], src + qint64(y) * w * ch.bytes(), size_t(w) * ch.bytes());
            unknownPos += planeBytes;
        }
    }
    return out;
}

// Which channels become red, green, blue and alpha. Index -1 = absent. `gray` = one channel
// feeds all three colours.
struct ChannelMap
{
    int r = -1, g = -1, b = -1, a = -1;
    bool gray = false;
    bool ok() const { return gray ? r >= 0 : (r >= 0 && g >= 0 && b >= 0); }
};

ChannelMap mapChannels(const ExrHeader &h)
{
    auto last = [](const QByteArray &n) {
        const int dot = n.lastIndexOf('.');
        return dot < 0 ? n : n.mid(dot + 1);
    };
    auto prefix = [](const QByteArray &n) {
        const int dot = n.lastIndexOf('.');
        return dot < 0 ? QByteArray() : n.left(dot + 1);
    };
    ChannelMap m;
    const auto find = [&](const QByteArray &pre, const char *base) {
        for (int i = 0; i < h.channels.size(); ++i) {
            if (prefix(h.channels[i].name) == pre && last(h.channels[i].name) == base)
                return i;
        }
        return -1;
    };
    // The first layer that has all of R, G and B; the base layer ("") wins when several do.
    QList<QByteArray> prefixes;
    prefixes.append(QByteArray());
    for (const ExrChannel &c : h.channels) {
        if (!prefixes.contains(prefix(c.name)))
            prefixes.append(prefix(c.name));
    }
    for (const QByteArray &pre : prefixes) {
        const int r = find(pre, "R"), g = find(pre, "G"), b = find(pre, "B");
        if (r >= 0 && g >= 0 && b >= 0) {
            m.r = r; m.g = g; m.b = b; m.a = find(pre, "A");
            return m;
        }
    }
    for (const QByteArray &pre : prefixes) {
        const int y = find(pre, "Y");
        if (y >= 0) {
            m.r = y; m.gray = true; m.a = find(pre, "A");
            return m;
        }
    }
    m.r = 0; // any single channel, shown as grey
    m.gray = true;
    return m;
}

bool readExr(QFile &f, int maxWidth, int maxHeight, HdrFloatImage *out, QString *error)
{
    ExrHeader h;
    if (!parseExrHeader(f, &h, error))
        return false;
    const ChannelMap map = mapChannels(h);
    if (!map.ok())
        return fail(error, tr("This OpenEXR picture has no colour channels."));
    for (int idx : {map.r, map.g, map.b, map.a}) {
        if (idx >= 0 && (h.channels[idx].xs != 1 || h.channels[idx].ys != 1))
            return fail(error, tr("This OpenEXR picture uses subsampled channels, which are not supported."));
    }

    const int w = h.width(), ht = h.height();
    int dw = 0, dh = 0;
    fitSize(w, ht, maxWidth, maxHeight, &dw, &dh);
    const int per = h.linesPerBlock();
    const int chunks = (ht + per - 1) / per;
    f.seek(h.tableOffset);
    QByteArray table = f.read(qint64(chunks) * 8);
    if (table.size() != qint64(chunks) * 8)
        return fail(error, tr("The OpenEXR file is incomplete."));
    const uchar *tab = reinterpret_cast<const uchar *>(table.constData());

    // Where each channel starts inside one raw scanline.
    QList<qint64> chOffset;
    qint64 lineBytes = 0;
    for (const ExrChannel &c : h.channels) {
        chOffset.append(lineBytes);
        lineBytes += qint64(w) * c.bytes();
    }
    const float *half = halfTable();

    Accumulator acc(w, ht, dw, dh);
    std::vector<float> row(size_t(w) * 4);
    for (int ci = 0; ci < chunks; ++ci) {
        const qint64 offset = qint64(qFromLittleEndian<quint64>(tab + size_t(ci) * 8));
        if (offset <= 0 || !f.seek(offset))
            return fail(error, tr("The OpenEXR file is incomplete."));
        qint32 head[2];
        if (!readExactly(f, head, 8))
            return fail(error, tr("The OpenEXR file is incomplete."));
        const int y = qFromLittleEndian(head[0]);
        const int dataSize = qFromLittleEndian(head[1]);
        if (dataSize < 0 || dataSize > kMaxBlockBytes || y < h.y0 || y > h.y1)
            return fail(error, tr("The OpenEXR file is damaged."));
        const QByteArray data = f.read(dataSize);
        if (data.size() != dataSize)
            return fail(error, tr("The OpenEXR file is incomplete."));
        const int nLines = std::min(per, h.y1 - y + 1);
        const qint64 expected = lineBytes * nLines;
        const uchar *d = reinterpret_cast<const uchar *>(data.constData());

        QByteArray raw;
        if (dataSize == expected || h.compression == kNone) {
            raw = data;
        } else {
            switch (h.compression) {
            case kRle:
                raw = undoPredictorAndReorder(decodeRle(d, dataSize, int(expected)));
                break;
            case kZips:
            case kZip:
                raw = undoPredictorAndReorder(inflateBytes(d, dataSize, int(expected)));
                break;
            case kPiz:
                raw = decodePiz(d, dataSize, h, nLines, int(expected));
                break;
            case kPxr24:
                raw = decodePxr24(d, dataSize, h, nLines, int(expected));
                break;
            case kDwaa:
            case kDwab: {
                QString why;
                raw = decodeDwa(d, dataSize, h, nLines, int(expected), &why);
                if (raw.isEmpty() && !why.isEmpty())
                    return fail(error, why);
                break;
            }
            default:
                raw = decodeB44(d, dataSize, h, nLines, int(expected));
                break;
            }
        }
        if (raw.size() != expected)
            return fail(error, tr("The OpenEXR file is damaged (a block would not decompress)."));
        const uchar *rp = reinterpret_cast<const uchar *>(raw.constData());

        const auto sample = [&](int channel, const uchar *line, int x) -> float {
            const ExrChannel &c = h.channels[channel];
            const uchar *p = line + chOffset[channel] + qint64(x) * c.bytes();
            if (c.type == kHalf)
                return half[qFromLittleEndian<quint16>(p)];
            const quint32 bits = qFromLittleEndian<quint32>(p);
            if (c.type == kFloat) {
                float v;
                std::memcpy(&v, &bits, 4);
                return v;
            }
            return float(bits);
        };

        for (int l = 0; l < nLines; ++l) {
            const uchar *line = rp + qint64(l) * lineBytes;
            for (int x = 0; x < w; ++x) {
                const float r = sample(map.r, line, x);
                row[size_t(x) * 4 + 0] = r;
                row[size_t(x) * 4 + 1] = map.gray ? r : sample(map.g, line, x);
                row[size_t(x) * 4 + 2] = map.gray ? r : sample(map.b, line, x);
                row[size_t(x) * 4 + 3] = map.a >= 0 ? sample(map.a, line, x) : 1.0f;
            }
            acc.addRow(y - h.y0 + l, row.data());
        }
    }
    out->width = dw;
    out->height = dh;
    out->sourceWidth = w;
    out->sourceHeight = ht;
    out->hasAlpha = map.a >= 0;
    acc.finish(&out->rgba);
    return true;
}

// ---- Radiance RGBE -----------------------------------------------------------------------

class ByteReader
{
public:
    explicit ByteReader(QIODevice *d) : m_d(d) {}
    int get()
    {
        if (m_pos >= m_buf.size()) {
            m_buf = m_d->read(1 << 16);
            m_pos = 0;
            if (m_buf.isEmpty())
                return -1;
        }
        return uchar(m_buf[m_pos++]);
    }
    bool line(QByteArray *out)
    {
        out->clear();
        for (;;) {
            const int c = get();
            if (c < 0)
                return !out->isEmpty();
            if (c == '\n')
                return true;
            if (out->size() > 4096)
                return false;
            out->append(char(c));
        }
    }

private:
    QIODevice *m_d;
    QByteArray m_buf;
    int m_pos = 0;
};

struct RadianceHeader
{
    int width = 0, height = 0;
    bool flipY = false, flipX = false;
};

bool parseRadianceHeader(ByteReader &in, RadianceHeader *h, QString *error)
{
    QByteArray line;
    if (!in.line(&line) || !(line.startsWith("#?RADIANCE") || line.startsWith("#?RGBE")))
        return fail(error, tr("This is not a Radiance (.hdr) picture."));
    bool rgbe = false;
    for (int guard = 0; guard < 256; ++guard) {
        if (!in.line(&line))
            return fail(error, tr("The Radiance header is damaged."));
        if (line.trimmed().isEmpty())
            break;
        if (line.startsWith("FORMAT=")) {
            if (line.trimmed() == "FORMAT=32-bit_rle_rgbe")
                rgbe = true;
            else
                return fail(error, tr("Only RGBE Radiance pictures are supported."));
        }
    }
    if (!rgbe) // pictures without a FORMAT line are RGBE by definition
        rgbe = true;
    if (!in.line(&line))
        return fail(error, tr("The Radiance header is damaged."));
    const QList<QByteArray> t = line.simplified().split(' ');
    if (t.size() != 4 || t[0].size() != 2 || t[2].size() != 2)
        return fail(error, tr("The Radiance size line is damaged."));
    bool okA = false, okB = false;
    const int a = t[1].toInt(&okA), b = t[3].toInt(&okB);
    if (!okA || !okB || a < 1 || b < 1 || a > kMaxFileSide || b > kMaxFileSide)
        return fail(error, tr("The Radiance picture has an impossible size."));
    if (t[0][1] != 'Y' || t[2][1] != 'X')
        return fail(error, tr("Rotated Radiance pictures are not supported."));
    h->height = a;
    h->width = b;
    h->flipY = t[0][0] == '+';
    h->flipX = t[2][0] == '-';
    return true;
}

bool readRadiance(QFile &f, int maxWidth, int maxHeight, HdrFloatImage *out, QString *error)
{
    ByteReader in(&f);
    RadianceHeader h;
    if (!parseRadianceHeader(in, &h, error))
        return false;
    const int w = h.width, ht = h.height;
    int dw = 0, dh = 0;
    fitSize(w, ht, maxWidth, maxHeight, &dw, &dh);
    Accumulator acc(w, ht, dw, dh);
    std::vector<uint8_t> scan(size_t(w) * 4);
    std::vector<float> row(size_t(w) * 4);
    const auto truncated = [&] { return fail(error, tr("The Radiance picture is incomplete.")); };

    for (int y = 0; y < ht; ++y) {
        int b[4];
        for (int &v : b) {
            if ((v = in.get()) < 0)
                return truncated();
        }
        if (w >= 8 && w < 32768 && b[0] == 2 && b[1] == 2 && !(b[2] & 128)) {
            if (((b[2] << 8) | b[3]) != w)
                return fail(error, tr("The Radiance picture is damaged."));
            for (int ch = 0; ch < 4; ++ch) {
                int x = 0;
                while (x < w) {
                    int count = in.get();
                    if (count < 0)
                        return truncated();
                    if (count > 128) {
                        count -= 128;
                        const int v = in.get();
                        if (v < 0 || x + count > w)
                            return fail(error, tr("The Radiance picture is damaged."));
                        for (int k = 0; k < count; ++k)
                            scan[size_t(x++) * 4 + ch] = uint8_t(v);
                    } else {
                        if (count == 0 || x + count > w)
                            return fail(error, tr("The Radiance picture is damaged."));
                        for (int k = 0; k < count; ++k) {
                            const int v = in.get();
                            if (v < 0)
                                return truncated();
                            scan[size_t(x++) * 4 + ch] = uint8_t(v);
                        }
                    }
                }
            }
        } else {
            // Flat pixels, with the old run-length form (1,1,1,n repeats the pixel before).
            int x = 0, shift = 0;
            int px[4] = {b[0], b[1], b[2], b[3]};
            for (;;) {
                if (px[0] == 1 && px[1] == 1 && px[2] == 1) {
                    if (x == 0)
                        return fail(error, tr("The Radiance picture is damaged."));
                    int count = px[3] << shift;
                    if (x + count > w)
                        return fail(error, tr("The Radiance picture is damaged."));
                    for (; count > 0; --count, ++x)
                        std::memcpy(&scan[size_t(x) * 4], &scan[size_t(x - 1) * 4], 4);
                    shift += 8;
                } else {
                    for (int k = 0; k < 4; ++k)
                        scan[size_t(x) * 4 + k] = uint8_t(px[k]);
                    ++x;
                    shift = 0;
                }
                if (x >= w)
                    break;
                for (int &v : px) {
                    if ((v = in.get()) < 0)
                        return truncated();
                }
            }
        }
        for (int x = 0; x < w; ++x) {
            const uint8_t *p = &scan[size_t(x) * 4];
            float *o = &row[size_t(h.flipX ? w - 1 - x : x) * 4];
            if (p[3]) {
                const float f1 = std::ldexp(1.0f, int(p[3]) - 136);
                o[0] = p[0] * f1;
                o[1] = p[1] * f1;
                o[2] = p[2] * f1;
            } else {
                o[0] = o[1] = o[2] = 0.0f;
            }
            o[3] = 1.0f;
        }
        acc.addRow(h.flipY ? ht - 1 - y : y, row.data());
    }
    out->width = dw;
    out->height = dh;
    out->sourceWidth = w;
    out->sourceHeight = ht;
    out->hasAlpha = false;
    acc.finish(&out->rgba);
    return true;
}

bool isExrSuffix(const QString &path)
{
    return QFileInfo(path).suffix().compare(QLatin1String("exr"), Qt::CaseInsensitive) == 0;
}

inline float encodeSrgb(float v)
{
    v = std::min(1.0f, std::max(0.0f, v));
    return v <= 0.0031308f ? 12.92f * v : 1.055f * std::pow(v, 1.0f / 2.4f) - 0.055f;
}

// Narkowicz's fit of the ACES filmic curve.
inline float filmic(float x)
{
    return (x * (2.51f * x + 0.03f)) / (x * (2.43f * x + 0.59f) + 0.14f);
}

} // namespace

bool isHdrStillSuffix(const QString &path)
{
    const QString s = QFileInfo(path).suffix().toLower();
    return s == QLatin1String("exr") || s == QLatin1String("hdr");
}

QSize hdrImageSize(const QString &path, QString *error)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) {
        fail(error, tr("The picture could not be opened."));
        return {};
    }
    if (isExrSuffix(path)) {
        ExrHeader h;
        if (!parseExrHeader(f, &h, error))
            return {};
        return QSize(h.width(), h.height());
    }
    ByteReader in(&f);
    RadianceHeader h;
    if (!parseRadianceHeader(in, &h, error))
        return {};
    return QSize(h.width, h.height);
}

bool readHdrFloatImage(const QString &path, int maxWidth, int maxHeight, HdrFloatImage *out,
                       QString *error)
{
    if (!out)
        return false;
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly))
        return fail(error, tr("The picture could not be opened."));
    *out = HdrFloatImage();
    return isExrSuffix(path) ? readExr(f, maxWidth, maxHeight, out, error)
                             : readRadiance(f, maxWidth, maxHeight, out, error);
}

QImage toneMapHdrImage(const HdrFloatImage &image)
{
    if (image.width < 1 || image.height < 1
        || image.rgba.size() != size_t(image.width) * image.height * 4)
        return {};
    const size_t pixels = size_t(image.width) * image.height;

    // Colour is premultiplied by alpha in EXR; undo that for the brightness statistics too.
    const auto colour = [&](size_t i, float *rgb) {
        const float *p = &image.rgba[i * 4];
        float a = image.hasAlpha ? p[3] : 1.0f;
        const float inv = a > 1e-6f ? 1.0f / a : 0.0f;
        for (int c = 0; c < 3; ++c) {
            float v = p[c] * (image.hasAlpha ? inv : 1.0f);
            rgb[c] = std::isfinite(v) ? std::max(0.0f, v) : 0.0f;
        }
    };

    float peak = 0.0f;
    double logSum = 0.0;
    for (size_t i = 0; i < pixels; ++i) {
        float rgb[3];
        colour(i, rgb);
        peak = std::max(peak, std::max(rgb[0], std::max(rgb[1], rgb[2])));
        const float lum = 0.2126f * rgb[0] + 0.7152f * rgb[1] + 0.0722f * rgb[2];
        logSum += std::log(double(lum) + 1e-4);
    }
    const bool hdr = peak > 1.0001f;
    float exposure = 1.0f;
    if (hdr) {
        const float key = float(std::exp(logSum / double(pixels)));
        exposure = std::min(5.0f, std::max(0.2f, 0.18f / std::max(key, 1e-4f)));
    }

    QImage img(image.width, image.height, image.hasAlpha ? QImage::Format_ARGB32 : QImage::Format_RGB32);
    for (int y = 0; y < image.height; ++y) {
        QRgb *line = reinterpret_cast<QRgb *>(img.scanLine(y));
        for (int x = 0; x < image.width; ++x) {
            const size_t i = size_t(y) * image.width + x;
            float rgb[3];
            colour(i, rgb);
            int v[3];
            for (int c = 0; c < 3; ++c) {
                const float lin = hdr ? filmic(rgb[c] * exposure) : rgb[c];
                v[c] = int(encodeSrgb(lin) * 255.0f + 0.5f);
            }
            const float a = image.hasAlpha ? std::min(1.0f, std::max(0.0f, image.rgba[i * 4 + 3])) : 1.0f;
            line[x] = qRgba(v[0], v[1], v[2], int(a * 255.0f + 0.5f));
        }
    }
    return img;
}

QImage decodeHdrImage(const QString &path, int maxWidth, int maxHeight, QString *error)
{
    HdrFloatImage image;
    if (!readHdrFloatImage(path, maxWidth, maxHeight, &image, error))
        return {};
    return toneMapHdrImage(image);
}

} // namespace drift

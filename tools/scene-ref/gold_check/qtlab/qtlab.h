#pragma once
// Test-only stand-in for the Qt Core types the scene draft headers use (QString with UTF-16
// semantics, QStringList, QChar, QJson*, QHash, QSet, QVector/QList, QRectF, QByteArray, QFile,
// QDirIterator, QCryptographicHash). It lets tools/scene-ref/gold_check compile the native title
// code in a sandbox without Qt. It is NOT part of the application and is never linked into it.
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <functional>
#include <initializer_list>
#include <map>
#include <memory>
#include <set>
#include <sstream>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

using qint64 = long long;
using quint32 = std::uint32_t;
using qsizetype = long long;
using uint = unsigned int;
using qreal = double;
using char32 = char32_t;

namespace Qt {
enum DateFormat { TextDate, ISODate };
enum CaseSensitivity { CaseInsensitive, CaseSensitive };
enum SplitBehaviorFlags { KeepEmptyParts, SkipEmptyParts };
}

class QByteArray
{
public:
    std::string s;
    QByteArray() = default;
    QByteArray(const char *x) : s(x ? x : "") {}
    QByteArray(const char *x, qsizetype n) : s(x, size_t(n)) {}
    QByteArray(const std::string &x) : s(x) {}
    const char *constData() const { return s.c_str(); }
    const char *data() const { return s.c_str(); }
    char *data() { return s.data(); }
    qsizetype size() const { return qsizetype(s.size()); }
    bool isEmpty() const { return s.empty(); }
    bool operator==(const char *o) const { return s == o; }
    bool operator!=(const char *o) const { return s != o; }
    bool operator==(const QByteArray &o) const { return s == o.s; }
    char at(qsizetype i) const { return s[size_t(i)]; }
    char operator[](qsizetype i) const { return s[size_t(i)]; }
    QByteArray toHex() const
    {
        static const char *d = "0123456789abcdef";
        std::string o;
        for (unsigned char c : s)
            o += d[c >> 4], o += d[c & 15];
        return QByteArray(o);
    }
    bool startsWith(const char *p) const { return s.rfind(p, 0) == 0; }
};

class QChar
{
public:
    char16_t u = 0;
    QChar() = default;
    constexpr QChar(char16_t c) : u(c) {}
    QChar(char c) : u(char16_t((unsigned char)c)) {}
    QChar(int c) : u(char16_t(c)) {}
    char16_t unicode() const { return u; }
    bool operator==(QChar o) const { return u == o.u; }
    bool operator!=(QChar o) const { return u != o.u; }
    bool operator==(char c) const { return u == char16_t((unsigned char)c); }
    bool operator!=(char c) const { return u != char16_t((unsigned char)c); }
    bool operator<(QChar o) const { return u < o.u; }
    bool isSpace() const { return u == ' ' || u == '\t' || u == '\n' || u == '\r' || u == 0x0b || u == 0x0c || u == 0xa0 || u == 0x85 || u == 0x2028 || u == 0x2029 || (u >= 0x2000 && u <= 0x200a) || u == 0x3000 || u == 0x1680 || u == 0x202f || u == 0x205f; }
    bool isDigit() const { return u >= '0' && u <= '9'; }
    bool isHighSurrogate() const { return u >= 0xd800 && u < 0xdc00; }
    bool isLowSurrogate() const { return u >= 0xdc00 && u < 0xe000; }
    bool isSurrogate() const { return u >= 0xd800 && u < 0xe000; }
    bool isLetter() const;
    bool isUpper() const;
    bool isLower() const;
    bool isLetterOrNumber() const { return isLetter() || isDigit(); }
    bool isPunct() const { return (u >= 0x21 && u <= 0x2f) || (u >= 0x3a && u <= 0x40) || (u >= 0x5b && u <= 0x60) || (u >= 0x7b && u <= 0x7e) || (u >= 0x2010 && u <= 0x2027); }
    bool isMark() const { return (u >= 0x300 && u < 0x370) || (u >= 0x1ab0 && u < 0x1b00) || (u >= 0x1dc0 && u < 0x1e00) || (u >= 0x20d0 && u < 0x2100) || (u >= 0xfe20 && u < 0xfe30); }
    QChar toUpper() const;
    QChar toLower() const;
    static bool isHighSurrogate(char32_t c) { return c >= 0xd800 && c < 0xdc00; }
    static char32_t surrogateToUcs4(QChar h, QChar l) { return 0x10000 + ((char32_t(h.u) - 0xd800) << 10) + (char32_t(l.u) - 0xdc00); }
    enum Category { Mark_NonSpacing, Other };
    Category category() const { return isMark() ? Mark_NonSpacing : Other; }
    int combiningClass() const { return isMark() ? 230 : 0; }
    static int combiningClass(char32_t c) { return QChar(char16_t(c)).combiningClass(); }
    char toLatin1() const { return u < 256 ? char(u) : 0; }
    int digitValue() const { return isDigit() ? u - '0' : -1; }
};
inline QChar QChar::toUpper() const
{
    if (u >= 'a' && u <= 'z')
        return QChar(char16_t(u - 32));
    if ((u >= 0xe0 && u <= 0xfe && u != 0xf7))
        return QChar(char16_t(u - 32));
    if (u >= 0x100 && u < 0x180 && (u & 1) && u != 0x131 && u != 0x138 && u != 0x149 && u != 0x17f)
        return QChar(char16_t(u - 1));
    if (u >= 0x218 && u <= 0x21b && (u & 1))
        return QChar(char16_t(u - 1));
    if (u == 0xff)
        return QChar(char16_t(0x178));
    if (u >= 0x3b1 && u <= 0x3c9 && u != 0x3c2)
        return QChar(char16_t(u - 32));
    if (u >= 0x430 && u <= 0x44f)
        return QChar(char16_t(u - 32));
    if (u >= 0x450 && u <= 0x45f)
        return QChar(char16_t(u - 80));
    return *this;
}
inline QChar QChar::toLower() const
{
    if (u >= 'A' && u <= 'Z')
        return QChar(char16_t(u + 32));
    if ((u >= 0xc0 && u <= 0xde && u != 0xd7))
        return QChar(char16_t(u + 32));
    if (u >= 0x100 && u < 0x180 && !(u & 1) && u != 0x130 && u != 0x138)
        return QChar(char16_t(u + 1));
    if (u >= 0x218 && u <= 0x21b && !(u & 1))
        return QChar(char16_t(u + 1));
    if (u >= 0x391 && u <= 0x3a9)
        return QChar(char16_t(u + 32));
    if (u >= 0x410 && u <= 0x42f)
        return QChar(char16_t(u + 32));
    return *this;
}
inline bool QChar::isUpper() const { return toLower() != *this; }
inline bool QChar::isLower() const { return toUpper() != *this; }
inline bool QChar::isLetter() const
{
    return (u >= 'a' && u <= 'z') || (u >= 'A' && u <= 'Z') || (u >= 0xc0 && u <= 0x24f && u != 0xd7 && u != 0xf7) || (u >= 0x370 && u < 0x530) || (u >= 0x1e00 && u < 0x2000);
}

struct QLatin1Char : QChar
{
    constexpr explicit QLatin1Char(char c) : QChar(char16_t((unsigned char)c)) {}
};

struct QLatin1String
{
    const char *s;
    constexpr explicit QLatin1String(const char *x) : s(x) {}
    size_t size() const { return std::strlen(s); }
};
using QLatin1StringView = QLatin1String;

class QStringList;

class QString
{
public:
    std::u16string d;
    QString() = default;
    QString(const char *x) { *this = fromUtf8(x); }
    QString(const char16_t *x) : d(x) {}
    QString(const std::u16string &x) : d(x) {}
    QString(QLatin1String l) { for (const char *p = l.s; *p; ++p) d.push_back(char16_t((unsigned char)*p)); }
    QString(QChar c) : d(1, c.u) {}
    QString(qsizetype n, QChar c) : d(size_t(n), c.u) {}
    QString(const QChar *c, qsizetype n) { for (qsizetype i = 0; i < n; ++i) d.push_back(c[i].u); }

    static QString fromUtf8(const char *s, qsizetype n = -1)
    {
        if (!s)
            return {};
        const size_t len = n < 0 ? std::strlen(s) : size_t(n);
        std::u32string u;
        for (size_t i = 0; i < len;) {
            unsigned char c = (unsigned char)s[i];
            char32_t cp;
            int k;
            if (c < 0x80) cp = c, k = 1;
            else if ((c >> 5) == 6) cp = c & 31, k = 2;
            else if ((c >> 4) == 14) cp = c & 15, k = 3;
            else cp = c & 7, k = 4;
            for (int j = 1; j < k && i + j < len; ++j)
                cp = (cp << 6) | ((unsigned char)s[i + j] & 63);
            i += size_t(k);
            u.push_back(cp);
        }
        return fromUcs4(u.data(), qsizetype(u.size()));
    }
    static QString fromUtf8(const QByteArray &b) { return fromUtf8(b.s.c_str(), b.size()); }
    static QString fromLatin1(const char *s, qsizetype n = -1)
    {
        QString o;
        const size_t len = n < 0 ? std::strlen(s) : size_t(n);
        for (size_t i = 0; i < len; ++i)
            o.d.push_back(char16_t((unsigned char)s[i]));
        return o;
    }
    static QString fromLatin1(const QByteArray &b) { return fromLatin1(b.s.c_str(), b.size()); }
    static QString fromStdString(const std::string &s) { return fromUtf8(s.c_str(), qsizetype(s.size())); }
    static QString fromUcs4(const char32_t *u, qsizetype n = -1)
    {
        QString o;
        if (n < 0) { n = 0; while (u[n]) ++n; }
        for (qsizetype i = 0; i < n; ++i) {
            char32_t c = u[i];
            if (c >= 0x10000) {
                c -= 0x10000;
                o.d.push_back(char16_t(0xd800 + (c >> 10)));
                o.d.push_back(char16_t(0xdc00 + (c & 0x3ff)));
            } else
                o.d.push_back(char16_t(c));
        }
        return o;
    }
    static QString fromUcs4(const uint *u, qsizetype n) { std::u32string s; for (qsizetype i = 0; i < n; ++i) s.push_back(char32_t(u[i])); return fromUcs4(s.data(), n); }
    std::u32string ucs4() const
    {
        std::u32string o;
        for (size_t i = 0; i < d.size(); ++i) {
            char16_t c = d[i];
            if (c >= 0xd800 && c < 0xdc00 && i + 1 < d.size()) {
                o.push_back(0x10000 + ((char32_t(c) - 0xd800) << 10) + (char32_t(d[i + 1]) - 0xdc00));
                ++i;
            } else
                o.push_back(c);
        }
        return o;
    }
    std::vector<uint> toUcs4() const { std::vector<uint> v; for (char32_t c : ucs4()) v.push_back(uint(c)); return v; }
    QByteArray toUtf8() const
    {
        std::string o;
        for (char32_t c : ucs4()) {
            if (c < 0x80) o += char(c);
            else if (c < 0x800) o += char(0xc0 | (c >> 6)), o += char(0x80 | (c & 63));
            else if (c < 0x10000) o += char(0xe0 | (c >> 12)), o += char(0x80 | ((c >> 6) & 63)), o += char(0x80 | (c & 63));
            else o += char(0xf0 | (c >> 18)), o += char(0x80 | ((c >> 12) & 63)), o += char(0x80 | ((c >> 6) & 63)), o += char(0x80 | (c & 63));
        }
        return QByteArray(o);
    }
    QByteArray toLatin1() const { std::string o; for (char16_t c : d) o += char(c < 256 ? c : '?'); return QByteArray(o); }
    QByteArray toLocal8Bit() const { return toUtf8(); }
    std::string toStdString() const { return toUtf8().s; }

    qsizetype size() const { return qsizetype(d.size()); }
    qsizetype length() const { return size(); }
    qsizetype count() const { return size(); }
    bool isEmpty() const { return d.empty(); }
    bool isNull() const { return d.empty(); }
    QChar at(qsizetype i) const { return QChar(d[size_t(i)]); }
    QChar operator[](qsizetype i) const { return QChar(d[size_t(i)]); }
    QChar front() const { return QChar(d.front()); }
    QChar back() const { return QChar(d.back()); }
    const QChar *constData() const { return reinterpret_cast<const QChar *>(d.data()); }
    const QChar *data() const { return constData(); }
    const QChar *unicode() const { return constData(); }
    const char16_t *utf16() const { return d.c_str(); }
    struct CIt { const char16_t *p; QChar operator*() const { return QChar(*p); } CIt &operator++() { ++p; return *this; } bool operator!=(const CIt &o) const { return p != o.p; } bool operator==(const CIt &o) const { return p == o.p; } };
    CIt begin() const { return {d.data()}; }
    CIt end() const { return {d.data() + d.size()}; }

    QString mid(qsizetype p, qsizetype n = -1) const
    {
        if (p < 0) { if (n >= 0) n += p; p = 0; }
        if (p >= size()) return {};
        return QString(d.substr(size_t(p), n < 0 ? std::u16string::npos : size_t(std::max<qsizetype>(0, n))));
    }
    QString sliced(qsizetype p, qsizetype n = -1) const { return mid(p, n); }
    QString left(qsizetype n) const { return n < 0 ? *this : QString(d.substr(0, size_t(n))); }
    QString first(qsizetype n) const { return left(n); }
    QString right(qsizetype n) const { return n >= size() ? *this : QString(d.substr(d.size() - size_t(n))); }
    QString last(qsizetype n) const { return right(n); }
    QString chopped(qsizetype n) const { return left(size() - n); }
    void chop(qsizetype n) { d.resize(size_t(std::max<qsizetype>(0, size() - n))); }
    void truncate(qsizetype n) { if (n < size()) d.resize(size_t(n)); }
    void clear() { d.clear(); }
    void reserve(qsizetype) {}
    QString &append(const QString &o) { d += o.d; return *this; }
    QString &append(QChar c) { d.push_back(c.u); return *this; }
    QString &prepend(const QString &o) { d = o.d + d; return *this; }
    QString &insert(qsizetype p, const QString &o) { d.insert(size_t(p), o.d); return *this; }
    QString &remove(qsizetype p, qsizetype n) { d.erase(size_t(p), size_t(n)); return *this; }
    QString &remove(const QString &s) { return replace(s, QString()); }
    QString &remove(QChar c) { d.erase(std::remove(d.begin(), d.end(), c.u), d.end()); return *this; }
    void push_back(QChar c) { d.push_back(c.u); }
    QString &operator+=(const QString &o) { d += o.d; return *this; }
    QString &operator+=(QChar c) { d.push_back(c.u); return *this; }
    QString &operator+=(const char *c) { return *this += QString(c); }
    QString &operator+=(QLatin1String c) { return *this += QString(c); }
    bool operator==(const QString &o) const { return d == o.d; }
    bool operator!=(const QString &o) const { return d != o.d; }
    bool operator==(QLatin1String o) const { return *this == QString(o); }
    bool operator!=(QLatin1String o) const { return *this != QString(o); }
    bool operator==(const char *o) const { return *this == QString(o); }
    bool operator!=(const char *o) const { return *this != QString(o); }
    bool operator<(const QString &o) const { return d < o.d; }

    qsizetype indexOf(const QString &s, qsizetype from = 0) const { auto p = d.find(s.d, size_t(std::max<qsizetype>(0, from))); return p == std::u16string::npos ? -1 : qsizetype(p); }
    qsizetype indexOf(QChar c, qsizetype from = 0) const { auto p = d.find(c.u, size_t(std::max<qsizetype>(0, from))); return p == std::u16string::npos ? -1 : qsizetype(p); }
    qsizetype indexOf(QLatin1String s, qsizetype from = 0) const { return indexOf(QString(s), from); }
    qsizetype lastIndexOf(const QString &s) const { auto p = d.rfind(s.d); return p == std::u16string::npos ? -1 : qsizetype(p); }
    qsizetype lastIndexOf(QChar c, qsizetype from = -1) const { auto p = d.rfind(c.u, from < 0 ? std::u16string::npos : size_t(from)); return p == std::u16string::npos ? -1 : qsizetype(p); }
    bool contains(const QString &s, Qt::CaseSensitivity = Qt::CaseSensitive) const { return indexOf(s) >= 0; }
    bool contains(QChar c) const { return indexOf(c) >= 0; }
    bool contains(QLatin1String s) const { return indexOf(QString(s)) >= 0; }
    bool startsWith(const QString &s) const { return d.rfind(s.d, 0) == 0; }
    bool startsWith(QChar c) const { return !d.empty() && d[0] == c.u; }
    bool startsWith(QLatin1String s) const { return startsWith(QString(s)); }
    bool endsWith(const QString &s, Qt::CaseSensitivity cs = Qt::CaseSensitive) const
    {
        if (s.size() > size()) return false;
        QString tail = right(s.size());
        return cs == Qt::CaseSensitive ? tail == s : tail.toLower() == s.toLower();
    }
    bool endsWith(QChar c) const { return !d.empty() && d.back() == c.u; }
    bool endsWith(QLatin1String s, Qt::CaseSensitivity cs = Qt::CaseSensitive) const { return endsWith(QString(s), cs); }
    qsizetype count(QChar c) const { return std::count(d.begin(), d.end(), c.u); }
    QString &replace(const QString &a, const QString &b)
    {
        if (a.isEmpty()) return *this;
        size_t p = 0;
        while ((p = d.find(a.d, p)) != std::u16string::npos) { d.replace(p, a.d.size(), b.d); p += b.d.size(); }
        return *this;
    }
    QString &replace(QChar a, QChar b) { for (auto &c : d) if (c == a.u) c = b.u; return *this; }
    QString &replace(QChar a, const QString &b) { return replace(QString(a), b); }
    QString &replace(QLatin1String a, QLatin1String b) { return replace(QString(a), QString(b)); }
    QString &replace(qsizetype p, qsizetype n, const QString &b) { d.replace(size_t(p), size_t(n), b.d); return *this; }
    QString trimmed() const
    {
        qsizetype a = 0, b = size();
        while (a < b && at(a).isSpace()) ++a;
        while (b > a && at(b - 1).isSpace()) --b;
        return mid(a, b - a);
    }
    QString simplified() const
    {
        QString o; bool sp = false;
        for (QChar c : trimmed()) { if (c.isSpace()) { sp = true; continue; } if (sp) o += QChar(' '); sp = false; o += c; }
        return o;
    }
    QString toUpper() const { QString o = *this; for (auto &c : o.d) c = QChar(c).toUpper().u; for (size_t i = 0; i < o.d.size(); ++i) if (o.d[i] == 0xdf) { o.d[i] = 'S'; o.d.insert(o.d.begin() + long(i), u'S'); } return o; }
    QString toLower() const { QString o = *this; for (auto &c : o.d) c = QChar(c).toLower().u; return o; }
    QString repeated(qsizetype n) const { QString o; for (qsizetype i = 0; i < n; ++i) o += *this; return o; }
    enum NormalizationForm { NormalizationForm_D, NormalizationForm_C, NormalizationForm_KD, NormalizationForm_KC };
    QString normalized(NormalizationForm f) const;
    QStringList split(const QString &sep, Qt::SplitBehaviorFlags b = Qt::KeepEmptyParts) const;
    QStringList split(const class QRegularExpression &re, Qt::SplitBehaviorFlags b = Qt::KeepEmptyParts) const;
    QStringList split(QChar sep, Qt::SplitBehaviorFlags b = Qt::KeepEmptyParts) const;
    QString section(QChar sep, qsizetype start, qsizetype end = -1) const;
    QString section(const QString &sep, qsizetype start, qsizetype end = -1) const;

    double toDouble(bool *ok = nullptr) const
    {
        std::string s = trimmed().toStdString();
        char *e = nullptr;
        double v = std::strtod(s.c_str(), &e);
        bool good = !s.empty() && e && *e == 0;
        if (ok) *ok = good;
        return good ? v : 0.0;
    }
    float toFloat(bool *ok = nullptr) const { return float(toDouble(ok)); }
    int toInt(bool *ok = nullptr, int base = 10) const
    {
        std::string s = toStdString();
        char *e = nullptr;
        long v = std::strtol(s.c_str(), &e, base);
        bool good = !s.empty() && e && *e == 0;
        if (ok) *ok = good;
        return good ? int(v) : 0;
    }
    long long toLongLong(bool *ok = nullptr) const { std::string s = toStdString(); char *e = nullptr; long long v = std::strtoll(s.c_str(), &e, 10); bool good = !s.empty() && e && *e == 0; if (ok) *ok = good; return good ? v : 0; }
    static QString number(long long n) { return QString(std::to_string(n).c_str()); }
    static QString number(int n) { return number((long long)n); }
    static QString number(unsigned n) { return number((long long)n); }
    static QString number(long n) { return number((long long)n); }
    static QString number(unsigned long n) { return number((long long)n); }
    static QString number(double v, char f = 'g', int prec = 6)
    {
        char buf[64];
        char fmt[8] = {'%', '.', 0};
        std::snprintf(fmt, sizeof fmt, "%%.%d%c", prec, f);
        std::snprintf(buf, sizeof buf, fmt, v);
        return QString(buf);
    }
    QString arg(const QString &a) const { return sub(a); }
    QString arg(QLatin1String a) const { return sub(QString(a)); }
    QString arg(const char *a) const { return sub(QString(a)); }
    QString arg(QChar a) const { return sub(QString(a)); }
    QString arg(int a, int fw = 0, int base = 10, QChar fill = QChar(' ')) const { return arg((long long)a, fw, base, fill); }
    QString arg(unsigned a) const { return sub(number(a)); }
    QString arg(long a) const { return sub(number(a)); }
    QString arg(unsigned long a) const { return sub(number(a)); }
    QString arg(long long a, int fw = 0, int base = 10, QChar fill = QChar(' ')) const
    {
        (void)base;
        QString v = number(a);
        while (v.size() < fw) v.prepend(QString(fill));
        return sub(v);
    }
    QString arg(double a, int fw = 0, char f = 'g', int prec = -1) const { (void)fw; return sub(number(a, f, prec < 0 ? 6 : prec)); }
    template <class A, class B, class... R>
    QString arg(const A &a, const B &b, const R &...r) const
    {
        if constexpr (std::is_convertible_v<A, QString> && std::is_convertible_v<B, QString>)
            return arg(QString(a)).arg(QString(b), r...);
        else
            return argN(a, b, r...);
    }

private:
    template <class A, class... R> QString argN(const A &a, const R &...r) const { return arg(a).arg(r...); }
    QString sub(const QString &v) const
    {
        int best = 100;
        for (size_t i = 0; i + 1 < d.size(); ++i)
            if (d[i] == '%' && d[i + 1] >= '1' && d[i + 1] <= '9')
                best = std::min(best, int(d[i + 1] - '0'));
        if (best == 100) return *this;
        QString key = QString("%") + number(best);
        QString o = *this;
        o.replace(key, v);
        return o;
    }

public:
    friend QString operator+(const QString &a, const QString &b) { QString o = a; o.d += b.d; return o; }
    friend QString operator+(const QString &a, const char *b) { return a + QString(b); }
    friend QString operator+(const char *a, const QString &b) { return QString(a) + b; }
    friend QString operator+(const QString &a, QChar b) { return a + QString(b); }
    friend QString operator+(QChar a, const QString &b) { return QString(a) + b; }
    friend QString operator+(const QString &a, QLatin1String b) { return a + QString(b); }
    friend QString operator+(QLatin1String a, const QString &b) { return QString(a) + b; }
};
using QStringView = QString;
inline bool operator==(QLatin1String a, const QString &b) { return b == a; }
inline bool operator==(const char *a, const QString &b) { return b == a; }

#define QStringLiteral(s) QString(u"" s)
#define QByteArrayLiteral(s) QByteArray(s)
#define qPrintable(str_) ((str_).toUtf8().s.c_str())
#define qUtf8Printable(s) qPrintable(s)
#define Q_UNUSED(x) (void)(x)
#define Q_ASSERT(x) ((void)0)
#define Q_LIKELY(x) (x)
#define Q_UNLIKELY(x) (x)

template <class T>
class QList : public std::vector<T>
{
public:
    using std::vector<T>::vector;
    QList() = default;
    QList(const std::vector<T> &v) : std::vector<T>(v) {}
    qsizetype size() const { return qsizetype(std::vector<T>::size()); }
    qsizetype count() const { return size(); }
    qsizetype length() const { return size(); }
    bool isEmpty() const { return this->empty(); }
    const T &at(qsizetype i) const { return (*this)[size_t(i)]; }
    T value(qsizetype i, const T &def = T()) const { return i >= 0 && i < size() ? (*this)[size_t(i)] : def; }
    const T &first() const { return this->front(); }
    T &first() { return this->front(); }
    const T &last() const { return this->back(); }
    T &last() { return this->back(); }
    const T &constFirst() const { return this->front(); }
    const T &constLast() const { return this->back(); }
    void append(const T &v) { this->push_back(v); }
    void append(const QList<T> &v) { this->insert(this->end(), v.begin(), v.end()); }
    void prepend(const T &v) { this->insert(this->begin(), v); }
    void removeAt(qsizetype i) { this->erase(this->begin() + long(i)); }
    void removeLast() { this->pop_back(); }
    void removeFirst() { this->erase(this->begin()); }
    T takeLast() { T v = this->back(); this->pop_back(); return v; }
    T takeFirst() { T v = this->front(); this->erase(this->begin()); return v; }
    void insert(qsizetype i, const T &v) { std::vector<T>::insert(this->begin() + long(i), v); }
    using std::vector<T>::insert;
    bool contains(const T &v) const { return std::find(this->begin(), this->end(), v) != this->end(); }
    qsizetype indexOf(const T &v) const { auto it = std::find(this->begin(), this->end(), v); return it == this->end() ? -1 : qsizetype(it - this->begin()); }
    QList mid(qsizetype p, qsizetype n = -1) const
    {
        QList o;
        for (qsizetype i = p; i < size() && (n < 0 || i < p + n); ++i) o.push_back((*this)[size_t(i)]);
        return o;
    }
    QList &operator<<(const T &v) { this->push_back(v); return *this; }
    QList &operator<<(const QList &v) { append(v); return *this; }
    QList &operator+=(const T &v) { this->push_back(v); return *this; }
    QList &operator+=(const QList &v) { append(v); return *this; }
    QList operator+(const QList &v) const { QList o = *this; o.append(v); return o; }
    void fill(const T &v, qsizetype n = -1) { if (n >= 0) this->assign(size_t(n), v); else std::fill(this->begin(), this->end(), v); }
    const T *constData() const { return this->data(); }
    void squeeze() {}
};
template <class T> using QVector = QList<T>;

class QStringList : public QList<QString>
{
public:
    using QList<QString>::QList;
    QStringList() = default;
    QStringList(const QList<QString> &l) : QList<QString>(l) {}
    QStringList(std::initializer_list<QString> l) : QList<QString>(l) {}
    QString join(const QString &sep) const { QString o; for (size_t i = 0; i < size_t(size()); ++i) { if (i) o += sep; o += (*this)[i]; } return o; }
    QString join(QChar sep) const { return join(QString(sep)); }
    bool contains(const QString &s) const { return QList<QString>::contains(s); }
    bool contains(QLatin1String s) const { return QList<QString>::contains(QString(s)); }
    QStringList mid(qsizetype p, qsizetype n = -1) const { return QStringList(QList<QString>::mid(p, n)); }
    QStringList &operator<<(const QString &v) { push_back(v); return *this; }
    QStringList &operator<<(const QStringList &v) { append(v); return *this; }
};
inline QStringList QString::split(const QString &sep, Qt::SplitBehaviorFlags b) const
{
    QStringList o;
    if (sep.isEmpty()) { for (QChar c : *this) o << QString(c); return o; }
    size_t p = 0;
    for (;;) {
        size_t q = d.find(sep.d, p);
        QString part(d.substr(p, q == std::u16string::npos ? std::u16string::npos : q - p));
        if (!(b == Qt::SkipEmptyParts && part.isEmpty())) o << part;
        if (q == std::u16string::npos) break;
        p = q + sep.d.size();
    }
    return o;
}
inline QStringList QString::split(QChar sep, Qt::SplitBehaviorFlags b) const { return split(QString(sep), b); }
inline QString QString::section(const QString &sep, qsizetype start, qsizetype end) const
{
    QStringList parts = split(sep);
    const qsizetype n = parts.size();
    if (start < 0) start += n;
    if (end < 0) end += n;
    QStringList o;
    for (qsizetype i = std::max<qsizetype>(0, start); i <= end && i < n; ++i) o << parts[size_t(i)];
    return o.join(sep);
}
inline QString QString::section(QChar sep, qsizetype start, qsizetype end) const { return section(QString(sep), start, end); }

// NFC for the Latin letters the tests use (Romanian and common accents): base + combining mark.
inline QString QString::normalized(NormalizationForm f) const
{
    static const std::map<std::pair<char16_t, char16_t>, char16_t> comp = {
        {{'A', 0x306}, 0x102}, {{'a', 0x306}, 0x103}, {{'A', 0x302}, 0xc2}, {{'a', 0x302}, 0xe2}, {{'I', 0x302}, 0xce},
        {{'i', 0x302}, 0xee}, {{'S', 0x326}, 0x218}, {{'s', 0x326}, 0x219}, {{'T', 0x326}, 0x21a}, {{'t', 0x326}, 0x21b},
        {{'S', 0x327}, 0x15e}, {{'s', 0x327}, 0x15f}, {{'T', 0x327}, 0x162}, {{'t', 0x327}, 0x163}, {{'e', 0x301}, 0xe9},
        {{'E', 0x301}, 0xc9}, {{'a', 0x301}, 0xe1}, {{'o', 0x308}, 0xf6}, {{'u', 0x308}, 0xfc}, {{'n', 0x303}, 0xf1}};
    if (f == NormalizationForm_D || f == NormalizationForm_KD) {
        QString o;
        for (char16_t c : d) {
            bool done = false;
            for (auto &kv : comp)
                if (kv.second == c) { o.d.push_back(kv.first.first); o.d.push_back(kv.first.second); done = true; break; }
            if (!done) o.d.push_back(c);
        }
        return o;
    }
    QString o;
    for (char16_t c : d) {
        if (!o.d.empty()) {
            auto it = comp.find({o.d.back(), c});
            if (it != comp.end()) { o.d.back() = it->second; continue; }
        }
        o.d.push_back(c);
    }
    return o;
}

namespace std {
template <> struct hash<QString> { size_t operator()(const QString &s) const { return hash<u16string>()(s.d); } };
}

template <class K, class V>
class QHash
{
public:
    std::map<K, V> m;
    QHash() = default;
    QHash(std::initializer_list<std::pair<const K, V>> l) : m(l) {}
    V value(const K &k, const V &def = V()) const { auto it = m.find(k); return it == m.end() ? def : it->second; }
    bool contains(const K &k) const { return m.count(k) > 0; }
    V &operator[](const K &k) { return m[k]; }
    V operator[](const K &k) const { return value(k); }
    void insert(const K &k, const V &v) { m[k] = v; }
    qsizetype size() const { return qsizetype(m.size()); }
    bool isEmpty() const { return m.empty(); }
    void clear() { m.clear(); }
    void remove(const K &k) { m.erase(k); }
    QList<K> keys() const { QList<K> o; for (auto &kv : m) o.push_back(kv.first); return o; }
    QList<V> values() const { QList<V> o; for (auto &kv : m) o.push_back(kv.second); return o; }
    struct iterator
    {
        typename std::map<K, V>::iterator it;
        V &operator*() { return it->second; }
        V *operator->() { return &it->second; }
        const K &key() const { return it->first; }
        V &value() { return it->second; }
        iterator &operator++() { ++it; return *this; }
        bool operator!=(const iterator &o) const { return it != o.it; }
        bool operator==(const iterator &o) const { return it == o.it; }
    };
    struct const_iterator
    {
        typename std::map<K, V>::const_iterator it;
        const V &operator*() const { return it->second; }
        const V *operator->() const { return &it->second; }
        const K &key() const { return it->first; }
        const V &value() const { return it->second; }
        const_iterator &operator++() { ++it; return *this; }
        bool operator!=(const const_iterator &o) const { return it != o.it; }
        bool operator==(const const_iterator &o) const { return it == o.it; }
    };
    iterator find(const K &k) { return {m.find(k)}; }
    const_iterator find(const K &k) const { return {m.find(k)}; }
    const_iterator constFind(const K &k) const { return {m.find(k)}; }
    iterator begin() { return {m.begin()}; }
    iterator end() { return {m.end()}; }
    const_iterator begin() const { return {m.begin()}; }
    const_iterator end() const { return {m.end()}; }
    const_iterator cbegin() const { return {m.begin()}; }
    const_iterator cend() const { return {m.end()}; }
    const_iterator constEnd() const { return {m.end()}; }
};
template <class K, class V> using QMap = QHash<K, V>;

template <class T>
class QSet
{
public:
    std::set<T> s;
    QSet() = default;
    QSet(std::initializer_list<T> l) : s(l) {}
    bool contains(const T &v) const { return s.count(v) > 0; }
    void insert(const T &v) { s.insert(v); }
    qsizetype size() const { return qsizetype(s.size()); }
    bool isEmpty() const { return s.empty(); }
    auto begin() const { return s.begin(); }
    auto end() const { return s.end(); }
};

struct QPointF
{
    double xp = 0, yp = 0;
    QPointF() = default;
    QPointF(double x, double y) : xp(x), yp(y) {}
    double x() const { return xp; }
    double y() const { return yp; }
};
class QRectF
{
public:
    double xp = 0, yp = 0, wp = 0, hp = 0;
    QRectF() = default;
    QRectF(double x, double y, double w, double h) : xp(x), yp(y), wp(w), hp(h) {}
    double x() const { return xp; }
    double y() const { return yp; }
    double width() const { return wp; }
    double height() const { return hp; }
    double left() const { return xp; }
    double top() const { return yp; }
    double right() const { return xp + wp; }
    double bottom() const { return yp + hp; }
    bool isEmpty() const { return wp <= 0 || hp <= 0; }
    bool isValid() const { return wp > 0 && hp > 0; }
    QPointF center() const { return {xp + wp / 2, yp + hp / 2}; }
};

// ---- JSON ----------------------------------------------------------------------------------
class QJsonArray;
class QJsonObject;
class QJsonValue
{
public:
    enum Type { Null, Bool, Double, String, Array, Object, Undefined };
    Type t = Null;
    bool b = false;
    double n = 0;
    QString s;
    std::shared_ptr<QJsonArray> a;
    std::shared_ptr<QJsonObject> o;
    QJsonValue(Type tt = Null) : t(tt) {}
    QJsonValue(bool v) : t(Bool), b(v) {}
    QJsonValue(double v) : t(Double), n(v) {}
    QJsonValue(int v) : t(Double), n(v) {}
    QJsonValue(long long v) : t(Double), n(double(v)) {}
    QJsonValue(const QString &v) : t(String), s(v) {}
    QJsonValue(const char *v) : t(String), s(v) {}
    QJsonValue(QLatin1String v) : t(String), s(v) {}
    QJsonValue(const QJsonArray &v);
    QJsonValue(const QJsonObject &v);
    Type type() const { return t; }
    bool isNull() const { return t == Null; }
    bool isUndefined() const { return t == Undefined; }
    bool isBool() const { return t == Bool; }
    bool isDouble() const { return t == Double; }
    bool isString() const { return t == String; }
    bool isArray() const { return t == Array; }
    bool isObject() const { return t == Object; }
    double toDouble(double def = 0) const { return t == Double ? n : def; }
    int toInt(int def = 0) const { return t == Double && n == std::floor(n) ? int(n) : def; }
    long long toInteger(long long def = 0) const { return t == Double ? (long long)n : def; }
    bool toBool(bool def = false) const { return t == Bool ? b : def; }
    QString toString(const QString &def = QString()) const { return t == String ? s : def; }
    QJsonArray toArray() const;
    QJsonObject toObject() const;
    QJsonValue operator[](const QString &k) const;
    QJsonValue operator[](qsizetype i) const;
    bool operator==(const QJsonValue &o) const;
    bool operator!=(const QJsonValue &o) const { return !(*this == o); }
};
class QJsonArray
{
public:
    std::vector<QJsonValue> v;
    QJsonArray() = default;
    QJsonArray(std::initializer_list<QJsonValue> l) : v(l) {}
    qsizetype size() const { return qsizetype(v.size()); }
    qsizetype count() const { return size(); }
    bool isEmpty() const { return v.empty(); }
    QJsonValue at(qsizetype i) const { return i >= 0 && i < size() ? v[size_t(i)] : QJsonValue(QJsonValue::Undefined); }
    QJsonValue operator[](qsizetype i) const { return at(i); }
    QJsonValue first() const { return at(0); }
    QJsonValue last() const { return at(size() - 1); }
    void append(const QJsonValue &x) { v.push_back(x); }
    void push_back(const QJsonValue &x) { v.push_back(x); }
    auto begin() const { return v.begin(); }
    auto end() const { return v.end(); }
    bool operator==(const QJsonArray &o) const { return v == o.v; }
};
class QJsonObject
{
public:
    std::map<QString, QJsonValue> m;
    QJsonObject() = default;
    QJsonObject(std::initializer_list<std::pair<const QString, QJsonValue>> l) : m(l) {}
    QJsonValue value(const QString &k) const { auto it = m.find(k); return it == m.end() ? QJsonValue(QJsonValue::Undefined) : it->second; }
    QJsonValue value(QLatin1String k) const { return value(QString(k)); }
    QJsonValue value(const char *k) const { return value(QString(k)); }
    QJsonValue operator[](const QString &k) const { return value(k); }
    QJsonValue operator[](const char *k) const { return value(QString(k)); }
    QJsonValue operator[](QLatin1String k) const { return value(QString(k)); }
    bool contains(const QString &k) const { return m.count(k) > 0; }
    bool contains(QLatin1String k) const { return contains(QString(k)); }
    bool contains(const char *k) const { return contains(QString(k)); }
    void insert(const QString &k, const QJsonValue &v) { m[k] = v; }
    void remove(const QString &k) { m.erase(k); }
    QStringList keys() const { QStringList o; for (auto &kv : m) o << kv.first; return o; }
    qsizetype size() const { return qsizetype(m.size()); }
    bool isEmpty() const { return m.empty(); }
    bool operator==(const QJsonObject &o) const { return m == o.m; }
    struct const_iterator
    {
        std::map<QString, QJsonValue>::const_iterator it;
        const QString &key() const { return it->first; }
        const QJsonValue &value() const { return it->second; }
        const QJsonValue &operator*() const { return it->second; }
        const_iterator &operator++() { ++it; return *this; }
        bool operator!=(const const_iterator &o) const { return it != o.it; }
        bool operator==(const const_iterator &o) const { return it == o.it; }
    };
    const_iterator begin() const { return {m.begin()}; }
    const_iterator end() const { return {m.end()}; }
    const_iterator constBegin() const { return {m.begin()}; }
    const_iterator constEnd() const { return {m.end()}; }
    const_iterator find(const QString &k) const { return {m.find(k)}; }
    const_iterator constFind(const QString &k) const { return {m.find(k)}; }
};
inline QJsonValue::QJsonValue(const QJsonArray &v) : t(Array), a(std::make_shared<QJsonArray>(v)) {}
inline QJsonValue::QJsonValue(const QJsonObject &v) : t(Object), o(std::make_shared<QJsonObject>(v)) {}
inline QJsonArray QJsonValue::toArray() const { return t == Array && a ? *a : QJsonArray(); }
inline QJsonObject QJsonValue::toObject() const { return t == Object && o ? *o : QJsonObject(); }
inline QJsonValue QJsonValue::operator[](const QString &k) const { return toObject().value(k); }
inline QJsonValue QJsonValue::operator[](qsizetype i) const { return toArray().at(i); }
inline bool QJsonValue::operator==(const QJsonValue &x) const
{
    if (t != x.t) return false;
    switch (t) {
    case Bool: return b == x.b;
    case Double: return n == x.n;
    case String: return s == x.s;
    case Array: return toArray() == x.toArray();
    case Object: return toObject() == x.toObject();
    default: return true;
    }
}

class QJsonDocument
{
public:
    QJsonValue root;
    static QJsonDocument fromJson(const QByteArray &b)
    {
        QJsonDocument d;
        size_t i = 0;
        d.root = parse(b.s, i);
        return d;
    }
    QJsonObject object() const { return root.toObject(); }
    QJsonArray array() const { return root.toArray(); }
    bool isObject() const { return root.isObject(); }
    bool isNull() const { return root.isNull(); }

private:
    static void ws(const std::string &s, size_t &i) { while (i < s.size() && (s[i] == ' ' || s[i] == '\n' || s[i] == '\r' || s[i] == '\t')) ++i; }
    static QJsonValue parse(const std::string &s, size_t &i)
    {
        ws(s, i);
        if (i >= s.size()) return {};
        char c = s[i];
        if (c == '{') {
            QJsonObject o; ++i; ws(s, i);
            if (s[i] == '}') { ++i; return o; }
            for (;;) {
                ws(s, i);
                QString k = parse(s, i).toString();
                ws(s, i); ++i; // :
                o.insert(k, parse(s, i));
                ws(s, i);
                if (s[i] == ',') { ++i; continue; }
                ++i; break;
            }
            return o;
        }
        if (c == '[') {
            QJsonArray a; ++i; ws(s, i);
            if (s[i] == ']') { ++i; return a; }
            for (;;) {
                a.append(parse(s, i));
                ws(s, i);
                if (s[i] == ',') { ++i; continue; }
                ++i; break;
            }
            return a;
        }
        if (c == '"') {
            std::string o; ++i;
            while (s[i] != '"') {
                if (s[i] == '\\') {
                    ++i;
                    char e = s[i++];
                    if (e == 'n') o += '\n'; else if (e == 't') o += '\t'; else if (e == 'r') o += '\r'; else if (e == 'b') o += '\b'; else if (e == 'f') o += '\f';
                    else if (e == 'u') {
                        unsigned cp = unsigned(std::stoul(s.substr(i, 4), nullptr, 16)); i += 4;
                        if (cp >= 0xd800 && cp < 0xdc00 && s[i] == '\\' && s[i + 1] == 'u') { unsigned lo = unsigned(std::stoul(s.substr(i + 2, 4), nullptr, 16)); i += 6; cp = 0x10000 + ((cp - 0xd800) << 10) + (lo - 0xdc00); }
                        char32_t u32[2] = {char32_t(cp), 0};
                        o += QString::fromUcs4(u32, 1).toUtf8().s;
                    } else o += e;
                } else o += s[i++];
            }
            ++i;
            return QString::fromUtf8(o.c_str(), qsizetype(o.size()));
        }
        if (s.compare(i, 4, "true") == 0) { i += 4; return true; }
        if (s.compare(i, 5, "false") == 0) { i += 5; return false; }
        if (s.compare(i, 4, "null") == 0) { i += 4; return QJsonValue(); }
        size_t j = i;
        while (j < s.size() && (std::isdigit((unsigned char)s[j]) || s[j] == '-' || s[j] == '+' || s[j] == '.' || s[j] == 'e' || s[j] == 'E')) ++j;
        double v = std::strtod(s.substr(i, j - i).c_str(), nullptr);
        i = j;
        return v;
    }
};

// ---- files ---------------------------------------------------------------------------------
class QIODevice
{
public:
    enum OpenModeFlag { ReadOnly = 1, WriteOnly = 2 };
};
class QFile
{
public:
    std::string path;
    std::string data;
    QFile(const QString &p) : path(p.toStdString()) {}
    bool open(int)
    {
        std::ifstream f(path, std::ios::binary);
        if (!f) return false;
        std::stringstream ss;
        ss << f.rdbuf();
        data = ss.str();
        return true;
    }
    QByteArray readAll() const { return QByteArray(data); }
    static bool exists(const QString &p) { return std::filesystem::exists(p.toStdString()); }
};
namespace QDir_ { }
class QDir
{
public:
    enum Filter { Files = 1, Dirs = 2, NoDotAndDotDot = 4 };
};
class QDirIterator
{
public:
    enum IteratorFlag { NoIteratorFlags = 0, Subdirectories = 2 };
    std::vector<std::string> found;
    size_t i = 0;
    QDirIterator(const QString &dir, const QStringList &names, int, int)
    {
        std::error_code ec;
        if (!std::filesystem::exists(dir.toStdString(), ec)) return;
        for (auto it = std::filesystem::recursive_directory_iterator(dir.toStdString(), std::filesystem::directory_options::follow_directory_symlink, ec);
             it != std::filesystem::recursive_directory_iterator(); it.increment(ec)) {
            if (ec) break;
            if (!it->is_regular_file(ec)) continue;
            const std::string n = it->path().filename().string();
            for (const QString &w : names)
                if (w.toStdString() == n) found.push_back(it->path().string());
        }
        std::sort(found.begin(), found.end());
    }
    bool hasNext() const { return i < found.size(); }
    QString next() { return QString::fromStdString(found[i++]); }
};

// SHA-256 (FIPS 180-4), enough for QCryptographicHash::hash(…, Sha256).
class QCryptographicHash
{
public:
    enum Algorithm { Sha256 };
    static QByteArray hash(const QByteArray &in, Algorithm)
    {
        static const uint32_t K[64] = {
            0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5, 0x3956c25b, 0x59f111f1, 0x923f82a4, 0xab1c5ed5, 0xd807aa98, 0x12835b01, 0x243185be, 0x550c7dc3, 0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174,
            0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc, 0x2de92c6f, 0x4a7484aa, 0x5cb0a9dc, 0x76f988da, 0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7, 0xc6e00bf3, 0xd5a79147, 0x06ca6351, 0x14292967,
            0x27b70a85, 0x2e1b2138, 0x4d2c6dfc, 0x53380d13, 0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85, 0xa2bfe8a1, 0xa81a664b, 0xc24b8b70, 0xc76c51a3, 0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070,
            0x19a4c116, 0x1e376c08, 0x2748774c, 0x34b0bcb5, 0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f, 0x682e6ff3, 0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208, 0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2};
        uint32_t h[8] = {0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a, 0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19};
        std::string m = in.s;
        const uint64_t bits = uint64_t(m.size()) * 8;
        m += char(0x80);
        while (m.size() % 64 != 56) m += char(0);
        for (int i = 7; i >= 0; --i) m += char((bits >> (i * 8)) & 0xff);
        auto ror = [](uint32_t x, int n) { return (x >> n) | (x << (32 - n)); };
        for (size_t c = 0; c < m.size(); c += 64) {
            uint32_t w[64];
            for (int i = 0; i < 16; ++i)
                w[i] = uint32_t((unsigned char)m[c + i * 4]) << 24 | uint32_t((unsigned char)m[c + i * 4 + 1]) << 16 | uint32_t((unsigned char)m[c + i * 4 + 2]) << 8 | uint32_t((unsigned char)m[c + i * 4 + 3]);
            for (int i = 16; i < 64; ++i) {
                uint32_t s0 = ror(w[i - 15], 7) ^ ror(w[i - 15], 18) ^ (w[i - 15] >> 3), s1 = ror(w[i - 2], 17) ^ ror(w[i - 2], 19) ^ (w[i - 2] >> 10);
                w[i] = w[i - 16] + s0 + w[i - 7] + s1;
            }
            uint32_t a = h[0], b = h[1], cc = h[2], d = h[3], e = h[4], f = h[5], g = h[6], hh = h[7];
            for (int i = 0; i < 64; ++i) {
                uint32_t S1 = ror(e, 6) ^ ror(e, 11) ^ ror(e, 25), ch = (e & f) ^ (~e & g), t1 = hh + S1 + ch + K[i] + w[i];
                uint32_t S0 = ror(a, 2) ^ ror(a, 13) ^ ror(a, 22), mj = (a & b) ^ (a & cc) ^ (b & cc), t2 = S0 + mj;
                hh = g, g = f, f = e, e = d + t1, d = cc, cc = b, b = a, a = t1 + t2;
            }
            h[0] += a, h[1] += b, h[2] += cc, h[3] += d, h[4] += e, h[5] += f, h[6] += g, h[7] += hh;
        }
        std::string o;
        for (uint32_t v : h) for (int i = 3; i >= 0; --i) o += char((v >> (i * 8)) & 0xff);
        return QByteArray(o);
    }
};

#include <regex>
class QRegularExpressionMatch
{
public:
    std::vector<QString> caps;
    bool ok = false;
    bool hasMatch() const { return ok; }
    QString captured(int i) const { return i < int(caps.size()) ? caps[size_t(i)] : QString(); }
};
class QRegularExpression
{
public:
    QString p;
    QRegularExpression(const QString &x = QString()) : p(x) {}
    std::regex re() const { return std::regex(p.toStdString(), std::regex::ECMAScript); }
    QRegularExpressionMatch match(const QString &s) const
    {
        QRegularExpressionMatch m;
        std::smatch sm;
        const std::string str = s.toStdString();
        const std::regex r = re();
        if (std::regex_search(str, sm, r)) {
            m.ok = true;
            for (size_t i = 0; i < sm.size(); ++i)
                m.caps.push_back(QString::fromStdString(sm[i].matched ? sm[i].str() : std::string()));
        }
        return m;
    }
};
inline QStringList QString::split(const QRegularExpression &re, Qt::SplitBehaviorFlags b) const
{
    QStringList o;
    const std::string str = toStdString();
    const std::regex r = re.re();
    std::sregex_token_iterator it(str.begin(), str.end(), r, -1), end;
    for (; it != end; ++it) {
        QString part = QString::fromStdString(*it);
        if (!(b == Qt::SkipEmptyParts && part.isEmpty())) o << part;
    }
    return o;
}
class QDate
{
public:
    int y = 2000, m = 1, d = 1;
    QDate() = default;
    QDate(int a, int b, int c) : y(a), m(b), d(c) {}
    bool isValid() const { return m >= 1 && m <= 12 && d >= 1 && d <= 31; }
    int year() const { return y; }
    int month() const { return m; }
    int day() const { return d; }
    int dayOfWeek() const { static const int t[] = {0, 3, 2, 5, 0, 3, 5, 1, 4, 6, 2, 4}; int yy = y - (m < 3); int w = (yy + yy / 4 - yy / 100 + yy / 400 + t[m - 1] + d) % 7; return w == 0 ? 7 : w; }
    static QDate fromString(const QString &s, Qt::DateFormat) { return fromString(s, QString()); }
    static QDate fromString(const QString &s, const QString &) { QStringList p = s.split('-'); if (p.size() != 3) return QDate(0, 0, 0); return QDate(p[0].toInt(), p[1].toInt(), p[2].toInt()); }
    QString toString(const QString &) const { char b[32]; std::snprintf(b, 32, "%04d-%02d-%02d", y, m, d); return QString(b); }
};

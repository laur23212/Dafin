#pragma once
// Test-only stand-in for the few Qt types SceneShapes.cpp uses (QString, QPointF, QRectF, QVector,
// QList, QJson*). It exists so the shape geometry can be compiled and compared with the reference in
// a sandbox without Qt. It is NOT part of the application and never linked into it.
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <fstream>
#include <initializer_list>
#include <map>
#include <sstream>
#include <string>
#include <variant>
#include <vector>

using qint64 = long long;
#define QStringLiteral(s) QString(s)

struct QLatin1String
{
    const char *s;
    explicit QLatin1String(const char *x) : s(x) {}
};

class QString
{
public:
    std::string s;
    QString() = default;
    QString(const char *x) : s(x) {}
    QString(const std::string &x) : s(x) {}
    QString(QLatin1String l) : s(l.s) {}
    bool isEmpty() const { return s.empty(); }
    bool operator==(const QString &o) const { return s == o.s; }
    bool operator!=(const QString &o) const { return s != o.s; }
    bool operator==(QLatin1String o) const { return s == o.s; }
    bool operator!=(QLatin1String o) const { return s != o.s; }
    bool operator<(const QString &o) const { return s < o.s; }
    QString operator+(const QString &o) const { return QString(s + o.s); }
    bool contains(const QString &o) const { return s.find(o.s) != std::string::npos; }
    QString arg(const QString &a) const { return sub(a.s); }
    QString arg(int a) const { return sub(std::to_string(a)); }
    QString arg(qint64 a) const { return sub(std::to_string(a)); }
    template<class... R> QString arg(const QString &a, const R &...r) const { return arg(a).arg(r...); }

private:
    QString sub(const std::string &v) const
    {
        int best = 100;
        for (size_t i = 0; i + 1 < s.size(); ++i)
            if (s[i] == '%' && s[i + 1] >= '1' && s[i + 1] <= '9')
                best = std::min(best, s[i + 1] - '0');
        if (best == 100)
            return *this;
        std::string out, key = "%" + std::to_string(best);
        size_t p = s.find(key);
        out = s.substr(0, p) + v + s.substr(p + key.size());
        return QString(out);
    }
};

struct QPointF
{
    double xp = 0, yp = 0;
    QPointF() = default;
    QPointF(double x, double y) : xp(x), yp(y) {}
    double x() const { return xp; }
    double y() const { return yp; }
    bool operator==(const QPointF &o) const { return xp == o.xp && yp == o.yp; }
};

struct QRectF
{
    double x0 = 0, y0 = 0, x1 = 0, y1 = 0;
    QRectF() = default;
    QRectF(const QPointF &a, const QPointF &b) : x0(a.x()), y0(a.y()), x1(b.x()), y1(b.y()) {}
    double left() const { return x0; }
    double top() const { return y0; }
    double right() const { return x1; }
    double bottom() const { return y1; }
};

template<class T> class QList;

template<class T> class QVector : public std::vector<T>
{
public:
    using std::vector<T>::vector;
    QVector() = default;
    QVector(int n) : std::vector<T>(size_t(n)) {}
    QVector(std::initializer_list<T> l) : std::vector<T>(l) {}
    int size() const { return int(std::vector<T>::size()); }
    bool isEmpty() const { return this->empty(); }
    T &first() { return this->front(); }
    const T &first() const { return this->front(); }
    T &last() { return this->back(); }
    const T &last() const { return this->back(); }
    void removeLast() { this->pop_back(); }
    void append(const T &v) { this->push_back(v); }
    QVector &operator<<(const T &v) { this->push_back(v); return *this; }
    QVector &operator+=(const QVector &o) { this->insert(this->end(), o.begin(), o.end()); return *this; }
    T &operator[](int i) { return std::vector<T>::operator[](size_t(i)); }
    const T &operator[](int i) const { return std::vector<T>::operator[](size_t(i)); }
    T value(int i) const { return i >= 0 && i < size() ? (*this)[i] : T(); }
};

template<class T> class QList : public QVector<T>
{
public:
    using QVector<T>::QVector;
    QList() = default;
    QList(std::initializer_list<T> l) : QVector<T>(l) {}
    QList &operator<<(const T &v) { this->push_back(v); return *this; }
    QList &operator<<(const QList &o) { this->insert(this->end(), o.begin(), o.end()); return *this; }
};

class QJsonArray;
class QJsonObject;
class QJsonValue;

class QJsonValue
{
public:
    enum Kind { Undefined, Null, Bool, Double, String, Array, Object };
    Kind k = Undefined;
    bool b = false;
    double d = 0;
    QString str;
    std::vector<QJsonValue> arr;
    std::map<QString, QJsonValue> obj;
    QJsonValue() = default;
    QJsonValue(int v) : k(Double), d(v) {}
    QJsonValue(double v) : k(Double), d(v) {}
    QJsonValue(bool v) : k(Bool), b(v) {}
    QJsonValue(const char *v) : k(String), str(v) {}
    QJsonValue(const QString &v) : k(String), str(v) {}
    QJsonValue(const QJsonArray &a);
    QJsonValue(const QJsonObject &o);
    bool isUndefined() const { return k == Undefined; }
    bool isNull() const { return k == Null; }
    bool isDouble() const { return k == Double; }
    bool isArray() const { return k == Array; }
    bool isObject() const { return k == Object; }
    double toDouble(double def = 0) const { return k == Double ? d : def; }
    bool toBool(bool def = false) const { return k == Bool ? b : def; }
    QString toString() const { return k == String ? str : QString(); }
    QJsonArray toArray() const;
    QJsonObject toObject() const;
};

class QJsonArray
{
public:
    std::vector<QJsonValue> v;
    QJsonArray() = default;
    QJsonArray(std::initializer_list<QJsonValue> l) : v(l) {}
    int size() const { return int(v.size()); }
    QJsonValue operator[](int i) const { return v[size_t(i)]; }
    QJsonValue at(int i) const { return v[size_t(i)]; }
    void append(const QJsonValue &x) { v.push_back(x); }
    auto begin() const { return v.begin(); }
    auto end() const { return v.end(); }
};

class QJsonObject
{
public:
    std::map<QString, QJsonValue> m;
    QJsonObject() = default;
    QJsonObject(std::initializer_list<std::pair<const QString, QJsonValue>> l) : m(l) {}
    bool contains(const QString &k) const { return m.count(k) > 0; }
    QJsonValue value(const QString &k) const { auto it = m.find(k); return it == m.end() ? QJsonValue() : it->second; }
    void insert(const QString &k, const QJsonValue &x) { m[k] = x; }
};

inline QJsonValue::QJsonValue(const QJsonArray &a) : k(Array), arr(a.v) {}
inline QJsonValue::QJsonValue(const QJsonObject &o) : k(Object), obj(o.m) {}
inline QJsonArray QJsonValue::toArray() const { QJsonArray a; if (k == Array) a.v = arr; return a; }
inline QJsonObject QJsonValue::toObject() const { QJsonObject o; if (k == Object) o.m = obj; return o; }

// A small JSON reader for the harness.
struct JsonReader
{
    const std::string &s;
    size_t i = 0;
    void ws() { while (i < s.size() && isspace((unsigned char)s[i])) ++i; }
    QJsonValue parse()
    {
        ws();
        char c = s[i];
        if (c == '{') {
            ++i; QJsonObject o; ws();
            if (s[i] == '}') { ++i; return QJsonValue(o); }
            for (;;) { ws(); QString key = str(); ws(); ++i; o.insert(key, parse()); ws(); if (s[i++] == '}') break; }
            return QJsonValue(o);
        }
        if (c == '[') {
            ++i; QJsonArray a; ws();
            if (s[i] == ']') { ++i; return QJsonValue(a); }
            for (;;) { a.append(parse()); ws(); if (s[i++] == ']') break; }
            return QJsonValue(a);
        }
        if (c == '"') return QJsonValue(str());
        if (s.compare(i, 4, "true") == 0) { i += 4; return QJsonValue(true); }
        if (s.compare(i, 5, "false") == 0) { i += 5; return QJsonValue(false); }
        if (s.compare(i, 4, "null") == 0) { i += 4; QJsonValue v; v.k = QJsonValue::Null; return v; }
        size_t j = i;
        double d = std::stod(s.substr(i), &j);
        i += j;
        return QJsonValue(d);
    }
    QString str()
    {
        std::string o; ++i;
        while (s[i] != '"') { if (s[i] == '\\') { ++i; o += s[i] == 'n' ? '\n' : s[i]; } else o += s[i]; ++i; }
        ++i;
        return QString(o);
    }
};
inline QJsonValue readJsonFile(const std::string &path)
{
    std::ifstream f(path);
    std::stringstream ss;
    ss << f.rdbuf();
    std::string t = ss.str();
    JsonReader r{t};
    return r.parse();
}

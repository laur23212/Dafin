#include "core/scene/SceneFx.h"

// Binary64 maths must not be contracted into FMAs or reordered (the reference is plain Python floats).
#if defined(__clang__)
#pragma clang fp contract(off)
#elif defined(_MSC_VER)
#pragma fp_contract(off)
#pragma float_control(precise, on, push)
#endif

#include <QJsonArray>
#include <QJsonObject>
#include <QRegularExpression>
#include <QSet>

#include <algorithm>
#include <cmath>
#include <functional>

namespace drift::scene::motion {

namespace {

constexpr double kMaxFreqHz = 120.0;
constexpr quint32 kM32 = 0xFFFFFFFFu;

const QStringList kTypes = {QStringLiteral("wiggle"), QStringLiteral("loop"), QStringLiteral("link"),
                            QStringLiteral("timeOffset"), QStringLiteral("expr")};
const QStringList kTransformKeys = {QStringLiteral("anchor"), QStringLiteral("position"), QStringLiteral("rotationDeg"),
                                    QStringLiteral("scale"), QStringLiteral("opacity")};
const QStringList kCameraKeys = {QStringLiteral("position"),      QStringLiteral("anchorWorld"),  QStringLiteral("rotationDeg"),
                                 QStringLiteral("focalLengthPx"), QStringLiteral("zoom"),         QStringLiteral("principalPointPx"),
                                 QStringLiteral("nearPlanePx"),   QStringLiteral("nearFadePx")};

[[noreturn]] void fail(const QString &m)
{
    throw fx::Error{m};
}

QString q(const char *s)
{
    return QString::fromUtf8(s);
}

// Python's repr of a float (shortest round trip).
QString pyFloat(double v)
{
    if (std::isnan(v))
        return QStringLiteral("nan");
    if (std::isinf(v))
        return v < 0 ? QStringLiteral("-inf") : QStringLiteral("inf");
    QString s;
    for (int p = 1; p <= 17; ++p) {
        s = QString::number(v, 'g', p);
        if (s.toDouble() == v)
            break;
    }
    if (!s.contains(QLatin1Char('.')) && !s.contains(QLatin1Char('e')))
        s += QStringLiteral(".0");
    return s;
}

// ---- the expression whitelist ---------------------------------------------------------------------

struct FnSpec
{
    const char *name;
    int lo, hi;
};
const FnSpec kFuncs[] = {{"min", 2, 8}, {"max", 2, 8}, {"clamp", 3, 3}, {"lerp", 3, 3},
                         {"mapRange", 5, 5}, {"sin", 1, 1}, {"cos", 1, 1}, {"noise", 4, 4}};
constexpr int kMaxDepth = 24;

struct Token
{
    enum Kind { Num, Name, Str, Op, End } kind = End;
    double num = 0.0;
    QString text;
};

QList<Token> tokenize(QString src)
{
    while (!src.isEmpty() && src.at(src.size() - 1).isSpace())
        src.chop(1);
    QList<Token> out;
    int pos = 0;
    const int n = src.size();
    const auto isDigit = [&](int i) { return i < n && src.at(i) >= QLatin1Char('0') && src.at(i) <= QLatin1Char('9'); };
    while (pos < n) {
        while (pos < n && src.at(pos).isSpace())
            ++pos;
        if (pos >= n)
            break;
        const QChar c = src.at(pos);
        Token t;
        if (isDigit(pos) || (c == QLatin1Char('.') && isDigit(pos + 1))) {
            int e = pos;
            if (c != QLatin1Char('.')) {
                while (isDigit(e))
                    ++e;
                if (e < n && src.at(e) == QLatin1Char('.'))
                    ++e;
            } else {
                ++e;
            }
            while (isDigit(e))
                ++e;
            int x = e;
            if (x < n && (src.at(x) == QLatin1Char('e') || src.at(x) == QLatin1Char('E'))) {
                ++x;
                if (x < n && (src.at(x) == QLatin1Char('+') || src.at(x) == QLatin1Char('-')))
                    ++x;
                if (isDigit(x)) {
                    while (isDigit(x))
                        ++x;
                    e = x;
                }
            }
            t.kind = Token::Num;
            t.num = src.mid(pos, e - pos).toDouble();
            pos = e;
        } else if (c.isLetter() && c.unicode() < 128 || c == QLatin1Char('_')) {
            int e = pos + 1;
            while (e < n && ((src.at(e).unicode() < 128 && src.at(e).isLetterOrNumber()) || src.at(e) == QLatin1Char('_')))
                ++e;
            t.kind = Token::Name;
            t.text = src.mid(pos, e - pos);
            pos = e;
        } else if (c == QLatin1Char('"')) {
            const int close = src.indexOf(QLatin1Char('"'), pos + 1);
            const QString body = close < 0 ? QString() : src.mid(pos + 1, close - pos - 1);
            if (close >= 0 && !body.contains(QLatin1Char('\\'))) {
                t.kind = Token::Str;
                t.text = body;
                pos = close + 1;
            } else {
                t.kind = Token::Op;
                t.text = QString(c);
                ++pos;
            }
        } else {
            t.kind = Token::Op;
            t.text = QString(c);
            ++pos;
        }
        out << t;
    }
    return out;
}

Expr numNode(double v)
{
    Expr e;
    e.kind = Expr::Num;
    e.num = v;
    return e;
}

Expr callNode(const QString &name, std::vector<Expr> args, const QString &where)
{
    if (name == QLatin1String("prop")) {
        // handled by the caller (a quoted path)
        fail(QStringLiteral("%1: prop() takes one quoted property path, e.g. prop(\"rig.transform.rotationDeg\")").arg(where));
    }
    const FnSpec *spec = nullptr;
    for (const FnSpec &f : kFuncs)
        if (name == QLatin1String(f.name))
            spec = &f;
    if (!spec)
        fail(QStringLiteral("%1: %2 is not an allowed function (min, max, clamp, lerp, mapRange, sin, cos, noise, prop)")
                 .arg(where, fx::pyRepr(name)));
    const int n = int(args.size());
    if (n < spec->lo || n > spec->hi) {
        const QString want = spec->lo == spec->hi ? QString::number(spec->lo) : QStringLiteral("%1 to %2").arg(spec->lo).arg(spec->hi);
        fail(QStringLiteral("%1: %2() takes %3 arguments, not %4").arg(where, name, want).arg(n));
    }
    Expr e;
    e.kind = Expr::Call;
    e.fn = name;
    e.args = std::move(args);
    return e;
}

Expr parseString(const QString &src, const QString &where)
{
    if (src.size() > fx::kMaxExprChars)
        fail(QStringLiteral("%1: an expression is at most %2 characters").arg(where).arg(fx::kMaxExprChars));
    const QList<Token> toks = tokenize(src);
    if (toks.isEmpty())
        fail(QStringLiteral("%1: the expression is empty").arg(where));
    int pos = 0;
    const auto peek = [&]() -> Token { return pos < toks.size() ? toks.at(pos) : Token(); };
    const auto take = [&]() -> Token {
        const Token t = peek();
        ++pos;
        return t;
    };
    const auto isOp = [&](const Token &t, const char *c) { return t.kind == Token::Op && t.text == QLatin1String(c); };
    const auto wantOp = [&](const char *c) {
        if (!isOp(take(), c))
            fail(QStringLiteral("%1: expected %2 in %3").arg(where, fx::pyRepr(q(c)), fx::pyRepr(src)));
    };
    std::function<Expr(int)> additive, term, unary, primary;
    additive = [&](int d) {
        Expr a = term(d);
        while (isOp(peek(), "+") || isOp(peek(), "-")) {
            const QString op = take().text;
            Expr b = term(d);
            Expr e;
            e.kind = Expr::Bin;
            e.op = op.at(0).toLatin1();
            e.args = {std::move(a), std::move(b)};
            a = std::move(e);
        }
        return a;
    };
    term = [&](int d) {
        Expr a = unary(d);
        while (isOp(peek(), "*") || isOp(peek(), "/")) {
            const QString op = take().text;
            Expr b = unary(d);
            Expr e;
            e.kind = Expr::Bin;
            e.op = op.at(0).toLatin1();
            e.args = {std::move(a), std::move(b)};
            a = std::move(e);
        }
        return a;
    };
    unary = [&](int d) {
        if (d > kMaxDepth)
            fail(QStringLiteral("%1: the expression is nested too deeply").arg(where));
        if (isOp(peek(), "-")) {
            take();
            Expr e;
            e.kind = Expr::Neg;
            e.args = {unary(d + 1)};
            return e;
        }
        if (isOp(peek(), "+")) {
            take();
            return unary(d + 1);
        }
        return primary(d + 1);
    };
    primary = [&](int d) -> Expr {
        const Token t = take();
        if (t.kind == Token::Num)
            return numNode(t.num);
        if (isOp(t, "(")) {
            Expr a = additive(d + 1);
            wantOp(")");
            return a;
        }
        if (t.kind == Token::Name) {
            if (isOp(peek(), "(")) {
                take();
                std::vector<Expr> args;
                QStringList strs;
                bool anyStr = false;
                if (!isOp(peek(), ")")) {
                    for (;;) {
                        if (peek().kind == Token::Str) {
                            strs << take().text;
                            anyStr = true;
                            args.push_back(Expr()); // placeholder, a path
                        } else {
                            strs << QString();
                            args.push_back(additive(d + 1));
                        }
                        if (isOp(peek(), ",")) {
                            take();
                            continue;
                        }
                        break;
                    }
                }
                wantOp(")");
                if (t.text == QLatin1String("prop")) {
                    if (args.size() != 1 || !anyStr)
                        fail(QStringLiteral("%1: prop() takes one quoted property path, e.g. prop(\"rig.transform.rotationDeg\")").arg(where));
                    Expr e;
                    e.kind = Expr::Prop;
                    e.path = strs.at(0);
                    return e;
                }
                const FnSpec *spec = nullptr;
                for (const FnSpec &f : kFuncs)
                    if (t.text == QLatin1String(f.name))
                        spec = &f;
                if (!spec)
                    fail(QStringLiteral("%1: %2 is not an allowed function (min, max, clamp, lerp, mapRange, sin, cos, noise, prop)")
                             .arg(where, fx::pyRepr(t.text)));
                const int n = int(args.size());
                if (n < spec->lo || n > spec->hi) {
                    const QString want = spec->lo == spec->hi ? QString::number(spec->lo) : QStringLiteral("%1 to %2").arg(spec->lo).arg(spec->hi);
                    fail(QStringLiteral("%1: %2() takes %3 arguments, not %4").arg(where, t.text, want).arg(n));
                }
                if (anyStr)
                    fail(QStringLiteral("%1: %2() takes numbers, not text").arg(where, t.text));
                return callNode(t.text, std::move(args), where);
            }
            Expr e;
            e.kind = Expr::Var;
            if (t.text == QLatin1String("time"))
                e.var = 0;
            else if (t.text == QLatin1String("value"))
                e.var = 1;
            else if (t.text == QLatin1String("index"))
                e.var = 2;
            else
                fail(QStringLiteral("%1: unknown name %2 in %3 (use time, value, index or prop(\"path\"))")
                         .arg(where, fx::pyRepr(t.text), fx::pyRepr(src)));
            return e;
        }
        if (t.kind == Token::End)
            fail(QStringLiteral("%1: the expression ends too early: %2").arg(where, fx::pyRepr(src)));
        const QString v = t.kind == Token::Num ? pyFloat(t.num) : fx::pyRepr(t.text);
        fail(QStringLiteral("%1: unexpected %2 in %3").arg(where, v, fx::pyRepr(src)));
    };
    Expr ast = additive(0);
    if (pos != toks.size()) {
        const Token &t = toks.at(pos);
        fail(QStringLiteral("%1: unexpected %2 in %3").arg(where, t.kind == Token::Num ? pyFloat(t.num) : fx::pyRepr(t.text), fx::pyRepr(src)));
    }
    return ast;
}

Expr parseJson(const QJsonValue &j, const QString &where, int depth)
{
    if (depth > kMaxDepth)
        fail(QStringLiteral("%1: the expression is nested too deeply").arg(where));
    if (j.isBool())
        fail(QStringLiteral("%1: a number, not true/false").arg(where));
    if (j.isDouble())
        return numNode(j.toDouble());
    if (!j.isObject())
        fail(QStringLiteral("%1: an expression node is a number or an object").arg(where));
    const QJsonObject o = j.toObject();
    const QStringList keys = o.keys();
    const auto sameKeys = [&](std::initializer_list<const char *> want) {
        QStringList w;
        for (const char *k : want)
            w << q(k);
        w.sort();
        return keys == w;
    };
    if (sameKeys({"var"}) && o.value(QStringLiteral("var")).isString()) {
        const QString v = o.value(QStringLiteral("var")).toString();
        if (v == QLatin1String("time") || v == QLatin1String("value") || v == QLatin1String("index")) {
            Expr e;
            e.kind = Expr::Var;
            e.var = v == QLatin1String("time") ? 0 : (v == QLatin1String("value") ? 1 : 2);
            return e;
        }
    }
    if (sameKeys({"prop"}) && o.value(QStringLiteral("prop")).isString()) {
        Expr e;
        e.kind = Expr::Prop;
        e.path = o.value(QStringLiteral("prop")).toString();
        return e;
    }
    if (sameKeys({"op", "args"}) && o.value(QStringLiteral("args")).isArray()) {
        std::vector<Expr> args;
        for (const QJsonValue &x : o.value(QStringLiteral("args")).toArray())
            args.push_back(parseJson(x, where, depth + 1));
        const QString op = o.value(QStringLiteral("op")).toString();
        if (op == QLatin1String("neg") && args.size() == 1) {
            Expr e;
            e.kind = Expr::Neg;
            e.args = std::move(args);
            return e;
        }
        if ((op == QLatin1String("+") || op == QLatin1String("-") || op == QLatin1String("*") || op == QLatin1String("/")) && args.size() == 2) {
            Expr e;
            e.kind = Expr::Bin;
            e.op = op.at(0).toLatin1();
            e.args = std::move(args);
            return e;
        }
    }
    if (sameKeys({"fn", "args"}) && o.value(QStringLiteral("fn")).isString() && o.value(QStringLiteral("args")).isArray()) {
        std::vector<Expr> args;
        for (const QJsonValue &x : o.value(QStringLiteral("args")).toArray())
            args.push_back(parseJson(x, where, depth + 1));
        return callNode(o.value(QStringLiteral("fn")).toString(), std::move(args), where);
    }
    fail(QStringLiteral("%1: not an allowed expression node").arg(where));
}

void collectProps(const Expr &e, QStringList &out)
{
    if (e.kind == Expr::Prop)
        out << e.path;
    for (const Expr &a : e.args)
        collectProps(a, out);
}

void setProps(Expr &e, const std::function<void(Expr &)> &fn)
{
    if (e.kind == Expr::Prop)
        fn(e);
    for (Expr &a : e.args)
        setProps(a, fn);
}

bool finiteOrFail(double x, QString *what)
{
    if (std::isfinite(x))
        return true;
    if (what)
        *what = QStringLiteral("a non-finite number");
    return false;
}

bool evalNode(const Expr &e, double time, double value, double index, const std::function<bool(const Expr &, double &)> &prop,
              double &out, QString *what)
{
    switch (e.kind) {
    case Expr::Num:
        out = e.num;
        return true;
    case Expr::Var:
        out = e.var == 0 ? time : (e.var == 1 ? value : index);
        return true;
    case Expr::Neg: {
        double a;
        if (!evalNode(e.args[0], time, value, index, prop, a, what))
            return false;
        out = -a;
        return true;
    }
    case Expr::Prop:
        return prop(e, out);
    case Expr::Bin: {
        double x, y;
        if (!evalNode(e.args[0], time, value, index, prop, x, what) || !evalNode(e.args[1], time, value, index, prop, y, what))
            return false;
        switch (e.op) {
        case '+':
            out = x + y;
            break;
        case '-':
            out = x - y;
            break;
        case '*':
            out = x * y;
            break;
        default:
            if (y == 0.0) {
                if (what)
                    *what = QStringLiteral("a division by zero");
                return false;
            }
            out = x / y;
            break;
        }
        return finiteOrFail(out, what);
    }
    case Expr::Call:
        break;
    }
    std::vector<double> a(e.args.size());
    for (size_t i = 0; i < e.args.size(); ++i)
        if (!evalNode(e.args[i], time, value, index, prop, a[i], what))
            return false;
    const QString &n = e.fn;
    if (n == QLatin1String("min")) {
        double r = a[0];
        for (size_t i = 1; i < a.size(); ++i)
            r = a[i] < r ? a[i] : r;
        out = r;
        return true;
    }
    if (n == QLatin1String("max")) {
        double r = a[0];
        for (size_t i = 1; i < a.size(); ++i)
            r = a[i] > r ? a[i] : r;
        out = r;
        return true;
    }
    if (n == QLatin1String("clamp")) {
        double x = a[0];
        x = x < a[1] ? a[1] : x;
        out = x > a[2] ? a[2] : x;
        return true;
    }
    if (n == QLatin1String("lerp")) {
        out = a[0] + (a[1] - a[0]) * a[2];
        return finiteOrFail(out, what);
    }
    if (n == QLatin1String("mapRange")) {
        if (a[2] == a[1]) {
            if (what)
                *what = QStringLiteral("mapRange with an empty input range");
            return false;
        }
        out = a[3] + (a[4] - a[3]) * ((a[0] - a[1]) / (a[2] - a[1]));
        return finiteOrFail(out, what);
    }
    if (n == QLatin1String("sin") || n == QLatin1String("cos")) {
        if (!std::isfinite(a[0])) {
            if (what)
                *what = QStringLiteral("sin/cos of a non-finite number");
            return false;
        }
        out = n == QLatin1String("sin") ? std::sin(a[0]) : std::cos(a[0]);
        return true;
    }
    // noise(time, rateHz, seed, channel)
    for (double v : a)
        if (!std::isfinite(v)) {
            if (what)
                *what = QStringLiteral("noise of a non-finite number");
            return false;
        }
    const auto wrap32 = [](double v) {
        double m = std::fmod(std::floor(v), 4294967296.0);
        if (m < 0)
            m += 4294967296.0;
        return quint32(m);
    };
    out = noise(a[0], a[1], wrap32(a[2]), int(qint32(wrap32(a[3]))));
    return true;
}

// ---- properties ----------------------------------------------------------------------------------

struct PropRef
{
    QString actorId;
    bool camera = false, transform = false;
    QString key;
    int comp = -1;
    QString path;
    QString base() const { return QStringLiteral("%1.%2%3").arg(actorId, transform ? QStringLiteral("transform.") : QString(), key); }
};

PropRef resolvePath(const Scene &sc, const QJsonValue &pathV, const QString &where, bool allowComp = true)
{
    if (!pathV.isString() || pathV.toString().isEmpty())
        fail(QStringLiteral("%1: a property path is a non-empty string").arg(where));
    const QString path = pathV.toString();
    QList<const Actor *> byLen;
    for (const Actor &a : sc.actors)
        byLen << &a;
    std::stable_sort(byLen.begin(), byLen.end(), [](const Actor *a, const Actor *b) { return a->id.size() > b->id.size(); });
    const Actor *actor = nullptr;
    QString rest;
    for (const Actor *a : byLen)
        if (path.startsWith(a->id + QLatin1Char('.'))) {
            actor = a;
            rest = path.mid(a->id.size() + 1);
            break;
        }
    if (!actor)
        fail(QStringLiteral("%1: %2 must start with the id of an actor and a dot").arg(where, fx::pyRepr(path)));
    if (!actor->parent.isEmpty())
        fail(QStringLiteral("%1: %2: only top-level actors have motion properties").arg(where, fx::pyRepr(path)));
    int comp = -1;
    static const QRegularExpression compRe(QStringLiteral("^(.+)\\.([xyz])$"));
    const QRegularExpressionMatch m = compRe.match(rest);
    if (m.hasMatch()) {
        rest = m.captured(1);
        comp = QStringLiteral("xyz").indexOf(m.captured(2));
        if (!allowComp)
            fail(QStringLiteral("%1: %2: a component (.x .y .z) is not allowed here").arg(where, fx::pyRepr(path)));
    }
    PropRef p;
    p.actorId = actor->id;
    p.comp = comp;
    p.path = path;
    p.camera = actor->type == QLatin1String("camera");
    if (rest.startsWith(QLatin1String("transform."))) {
        const QString key = rest.mid(10);
        if (p.camera || !kTransformKeys.contains(key))
            fail(QStringLiteral("%1: %2: %3 has no property %4").arg(where, fx::pyRepr(path), actor->id, fx::pyRepr(rest)));
        p.transform = true;
        p.key = key;
        return p;
    }
    const bool ok = p.camera ? kCameraKeys.contains(rest) : rest == QLatin1String("depthPx");
    if (!ok)
        fail(QStringLiteral("%1: %2: %3 has no property %4").arg(where, fx::pyRepr(path), actor->id, fx::pyRepr(rest)));
    p.key = rest;
    return p;
}

Track *trackFor(MotionRig &rig, const PropRef &p)
{
    if (p.camera) {
        if (!rig.camera)
            return nullptr;
        Camera &c = *rig.camera;
        if (p.key == QLatin1String("position"))
            return &c.position;
        if (p.key == QLatin1String("anchorWorld"))
            return &c.anchorWorld;
        if (p.key == QLatin1String("rotationDeg"))
            return &c.rotationDeg;
        if (p.key == QLatin1String("focalLengthPx"))
            return &c.focalLengthPx;
        if (p.key == QLatin1String("zoom"))
            return &c.zoom;
        if (p.key == QLatin1String("principalPointPx"))
            return &c.principalPointPx;
        if (p.key == QLatin1String("nearPlanePx"))
            return &c.nearPlanePx;
        return &c.nearFadePx;
    }
    auto it = rig.nodes.find(p.actorId);
    if (it == rig.nodes.end())
        return nullptr;
    Node &n = it.value();
    if (!p.transform)
        return &n.depthPx;
    if (p.key == QLatin1String("anchor"))
        return &n.transform.anchor;
    if (p.key == QLatin1String("position"))
        return n.transform.hasPosition ? &n.transform.position : &n.transform.anchor; // inherits the anchor
    if (p.key == QLatin1String("rotationDeg"))
        return &n.transform.rotationDeg;
    if (p.key == QLatin1String("scale"))
        return &n.transform.scale;
    return &n.transform.opacity;
}

int dimsOf(const Track &t)
{
    return t.keys.isEmpty() ? int(t.constant.size()) : int(t.keys.first().v.size());
}

} // namespace

// ---- Track and the chain ---------------------------------------------------------------------------

Vec Track::rawAt(double t) const
{
    if (keys.isEmpty())
        return constant;
    if (t <= keys.first().t)
        return keys.first().v;
    for (int i = 0; i + 1 < keys.size(); ++i) {
        const Key &a = keys.at(i), &b = keys.at(i + 1);
        if (t < b.t) {
            const double e = a.ease((t - a.t) / (b.t - a.t));
            const int n = int(qMin(a.v.size(), b.v.size()));
            Vec out(n);
            for (int c = 0; c < n; ++c)
                out[c] = a.v.at(c) + (b.v.at(c) - a.v.at(c)) * e;
            return out;
        }
    }
    return keys.last().v;
}

Vec Track::at(double t) const
{
    if (!fx)
        return rawAt(t);
    Vec out;
    QString what;
    if (fx->eval(*this, t, out, &what))
        return out;
    fx->hits.fetch_add(1, std::memory_order_relaxed);
    return rawAt(t);
}

bool FxChain::eval(const Track &self, double t, Vec &out, QString *what) const
{
    // 1. time stage
    double tt = t;
    for (const FxItem &it : items)
        if (it.type == FxItem::TimeOffset && it.enabled)
            tt = tt + it.seconds;
    const FxItem *loop = nullptr;
    for (const FxItem &it : items)
        if (it.type == FxItem::Loop && it.enabled) {
            loop = &it;
            break;
        }
    bool haveExtra = false;
    double extra = 0.0;
    if (loop && !self.keys.isEmpty()) {
        const double t0 = self.keys.first().t, t1 = self.keys.last().t;
        const double length = t1 - t0;
        if (tt > t0) {
            const double d = tt - t0;
            const double n = std::floor(d / length);
            if (loop->loopMode == FxItem::PingPong) {
                const double m = d - 2.0 * length * std::floor(d / (2.0 * length));
                tt = t0 + (m <= length ? m : 2.0 * length - m);
            } else {
                tt = t0 + (d - length * n);
                if (loop->loopMode == FxItem::Offset && n > 0) {
                    haveExtra = true;
                    extra = n;
                }
            }
        }
    }
    // 2. keyframes
    Vec vs = self.rawAt(tt);
    if (haveExtra) {
        const Vec first = self.rawAt(self.keys.first().t), last = self.rawAt(self.keys.last().t);
        for (int c = 0; c < vs.size(); ++c)
            vs[c] = vs[c] + extra * (last[c] - first[c]);
    }
    // 3. value stage, in list order
    const std::shared_ptr<const FxGraph> graph = this->graph.lock();
    const int n = int(vs.size());
    for (const FxItem &it : items) {
        if (it.type == FxItem::Loop || it.type == FxItem::TimeOffset || !it.enabled)
            continue;
        const int c0 = it.comp < 0 ? 0 : it.comp, c1 = it.comp < 0 ? n : it.comp + 1;
        for (int c = c0; c < c1; ++c) {
            if (it.type == FxItem::Wiggle) {
                const double amp = it.ampIsList ? it.ampList.value(c) : it.ampScalar;
                vs[c] = vs[c] + amp * noise(t, it.freqHz, it.seed, c);
            } else if (it.type == FxItem::Link) {
                Vec src;
                if (graph) {
                    const auto f = graph->props.constFind(it.sourceBase);
                    if (f != graph->props.constEnd())
                        src = f->at(t);
                }
                double s = 0.0;
                if (it.sourceComp >= 0)
                    s = src.size() > 1 ? src.value(it.sourceComp) : src.value(0);
                else
                    s = src.size() > 1 ? src.value(c) : src.value(0);
                const double lin = s * it.scale + it.offset;
                vs[c] = it.linkAdd ? vs[c] + lin : lin;
            } else {
                const auto prop = [&](const Expr &p, double &o) {
                    Vec r;
                    if (graph) {
                        const auto f = graph->props.constFind(p.propBase);
                        if (f != graph->props.constEnd())
                            r = f->at(t);
                    }
                    if (p.propComp < 0 && r.size() > 1) {
                        if (what)
                            *what = QStringLiteral("prop(%1) is a vector").arg(fx::pyRepr(p.path));
                        return false;
                    }
                    o = p.propComp >= 0 && r.size() > 1 ? r.value(p.propComp) : r.value(0);
                    return true;
                };
                double r;
                if (!evalNode(it.ast, t, vs[c], double(c), prop, r, what))
                    return false;
                vs[c] = r;
            }
        }
        for (double x : std::as_const(vs))
            if (!std::isfinite(x)) {
                if (what) {
                    static const char *names[] = {"wiggle", "loop", "link", "timeOffset", "expr"};
                    *what = QStringLiteral("%1 %2").arg(QLatin1String(names[int(it.type)]), it.id);
                }
                return false;
            }
    }
    out = vs;
    return true;
}

// ---- public helpers -----------------------------------------------------------------------------------

namespace fx {

QString pyRepr(const QString &s)
{
    // Python's repr for the ASCII text that ids, paths and expressions are made of.
    const bool single = s.contains(QLatin1Char('\''));
    const bool dbl = s.contains(QLatin1Char('"'));
    const QChar quote = (single && !dbl) ? QLatin1Char('"') : QLatin1Char('\'');
    QString out(quote);
    for (const QChar c : s) {
        if (c == quote || c == QLatin1Char('\\'))
            out += QLatin1Char('\\');
        out += c;
    }
    out += quote;
    return out;
}

Expr parseExpression(const QJsonValue &v, const QString &where)
{
    if (v.isString())
        return parseString(v.toString(), where);
    if (v.isUndefined() || v.isNull())
        fail(QStringLiteral("%1: an expression is a string").arg(where));
    return parseJson(v, where, 0);
}

QJsonValue exprToJson(const Expr &e)
{
    switch (e.kind) {
    case Expr::Num:
        return e.num;
    case Expr::Var:
        return QJsonObject{{QStringLiteral("var"), e.var == 0 ? QStringLiteral("time") : (e.var == 1 ? QStringLiteral("value") : QStringLiteral("index"))}};
    case Expr::Prop:
        return QJsonObject{{QStringLiteral("prop"), e.path}};
    case Expr::Neg:
        return QJsonObject{{QStringLiteral("op"), QStringLiteral("neg")}, {QStringLiteral("args"), QJsonArray{exprToJson(e.args[0])}}};
    case Expr::Bin:
        return QJsonObject{{QStringLiteral("op"), QString(QLatin1Char(e.op))},
                           {QStringLiteral("args"), QJsonArray{exprToJson(e.args[0]), exprToJson(e.args[1])}}};
    case Expr::Call: {
        QJsonArray a;
        for (const Expr &x : e.args)
            a << exprToJson(x);
        return QJsonObject{{QStringLiteral("fn"), e.fn}, {QStringLiteral("args"), a}};
    }
    }
    return {};
}

QStringList exprProps(const Expr &e)
{
    QStringList out;
    collectProps(e, out);
    return out;
}

bool evalExpr(const Expr &e, double time, double value, double index, const std::function<bool(const Expr &, double &)> &prop,
              double &out, QString *what)
{
    return evalNode(e, time, value, index, prop, out, what);
}

QList<PropInfo> targetableProperties(const Scene &scene, const MotionRig &rigIn)
{
    MotionRig &rig = const_cast<MotionRig &>(rigIn); // trackFor reads only
    QList<PropInfo> out;
    for (const Actor &a : scene.actors) {
        if (!a.parent.isEmpty())
            continue;
        const bool cam = a.type == QLatin1String("camera");
        QStringList keys;
        if (cam)
            keys = kCameraKeys;
        else {
            for (const QString &k : kTransformKeys)
                keys << QStringLiteral("transform.") + k;
            keys << QStringLiteral("depthPx");
        }
        for (const QString &k : std::as_const(keys)) {
            PropRef p;
            p.actorId = a.id;
            p.camera = cam;
            p.transform = k.startsWith(QLatin1String("transform."));
            p.key = p.transform ? k.mid(10) : k;
            const Track *t = trackFor(rig, p);
            if (t)
                out.push_back({QStringLiteral("%1.%2").arg(a.id, k), dimsOf(*t)});
        }
    }
    return out;
}

void apply(const Scene &sc, MotionRig &rig)
{
    const QJsonValue rawV = sc.raw.value(QStringLiteral("motionFx"));
    static const auto isTruthy = [](const QJsonValue &v) {
        if (v.isBool())
            return v.toBool();
        if (v.isDouble())
            return v.toDouble() != 0.0;
        if (v.isObject())
            return !v.toObject().isEmpty();
        if (v.isArray())
            return !v.toArray().isEmpty();
        if (v.isString())
            return !v.toString().isEmpty();
        return false;
    };
    if (!isTruthy(rawV))
        return;
    if (!rawV.isArray() || rawV.toArray().size() > kMaxItems)
        fail(QStringLiteral("motionFx: a list of at most %1 items").arg(kMaxItems));
    const QJsonArray raw = rawV.toArray();

    // ---- parse every item ------------------------------------------------------------------------
    struct Parsed
    {
        FxItem item;
        PropRef prop, src;
        QList<PropRef> refs;
    };
    QList<Parsed> items;
    QSet<QString> seen;
    static const QRegularExpression idRe(QStringLiteral("^[A-Za-z0-9_.\\-]{1,64}$"));
    static const QSet<QString> common = {QStringLiteral("id"), QStringLiteral("target"), QStringLiteral("type"), QStringLiteral("enabled")};
    const auto allowed = [&](const QString &typ) {
        QSet<QString> s = common;
        if (typ == QLatin1String("wiggle"))
            s += {QStringLiteral("freqHz"), QStringLiteral("amp"), QStringLiteral("seed")};
        else if (typ == QLatin1String("loop"))
            s += {QStringLiteral("mode")};
        else if (typ == QLatin1String("link"))
            s += {QStringLiteral("source"), QStringLiteral("scale"), QStringLiteral("offset"), QStringLiteral("mode")};
        else if (typ == QLatin1String("timeOffset"))
            s += {QStringLiteral("seconds")};
        else
            s += {QStringLiteral("expr")};
        return s;
    };
    const auto num = [&](const QJsonValue &raw, const QString &where, double lo, double hi, const QString &rng) {
        // Dafin: a number may be a v1 param expression ({"expr": "..."}, docs/scene-titles.md "Params and
        // bindings"), as everywhere else in a scene; the Motion Graphics Speed control binds a wiggle's rate so.
        QJsonValue v = raw;
        if (raw.isObject() && raw.toObject().size() == 1 && raw.toObject().contains(QStringLiteral("expr"))) {
            QString err;
            const QVariant r = evalExpression(raw.toObject().value(QStringLiteral("expr")).toString(), sc.values, &err);
            if (!err.isEmpty())
                fail(QStringLiteral("%1: %2").arg(where, err));
            v = r.toDouble();
        }
        if (!v.isDouble() || !std::isfinite(v.toDouble()))
            fail(QStringLiteral("%1: must be a finite number").arg(where));
        if (v.toDouble() < lo || v.toDouble() > hi)
            fail(QStringLiteral("%1: must be %2").arg(where, rng));
        return v.toDouble();
    };
    for (int i = 0; i < raw.size(); ++i) {
        QString w = QStringLiteral("motionFx[%1]").arg(i);
        if (!raw.at(i).isObject())
            fail(QStringLiteral("%1: must be an object").arg(w));
        const QJsonObject r = raw.at(i).toObject();
        const QString typ = r.value(QStringLiteral("type")).isString() ? r.value(QStringLiteral("type")).toString() : QString();
        if (!kTypes.contains(typ))
            fail(QStringLiteral("%1: type must be one of %2").arg(w, kTypes.join(QStringLiteral(", "))));
        const QSet<QString> ok = allowed(typ);
        for (const QString &k : r.keys())
            if (!ok.contains(k))
                fail(QStringLiteral("%1: unknown key %2 for a %3").arg(w, pyRepr(k), typ));
        const QJsonValue idV = r.value(QStringLiteral("id"));
        if (!idV.isString() || !idRe.match(idV.toString()).hasMatch())
            fail(QStringLiteral("%1: \"id\" is required (letters, digits, - _ ., at most 64)").arg(w));
        const QString iid = idV.toString();
        if (seen.contains(iid))
            fail(QStringLiteral("%1: duplicate motionFx id %2").arg(w, pyRepr(iid)));
        seen.insert(iid);
        w = QStringLiteral("motionFx[%1] (%2)").arg(i).arg(iid);
        const QJsonValue en = r.contains(QStringLiteral("enabled")) ? r.value(QStringLiteral("enabled")) : QJsonValue(true);
        if (!en.isBool())
            fail(QStringLiteral("%1.enabled: must be true or false").arg(w));
        Parsed p;
        p.prop = resolvePath(sc, r.value(QStringLiteral("target")), w + QStringLiteral(".target"));
        FxItem &it = p.item;
        it.id = iid;
        it.enabled = en.toBool();
        it.target = r.value(QStringLiteral("target")).toString();
        it.targetBase = p.prop.base();
        it.comp = p.prop.comp;
        if (typ == QLatin1String("wiggle")) {
            it.type = FxItem::Wiggle;
            it.freqHz = num(r.contains(QStringLiteral("freqHz")) ? r.value(QStringLiteral("freqHz")) : QJsonValue(2.0),
                            w + QStringLiteral(".freqHz"), 1e-6, kMaxFreqHz, QStringLiteral("above 0 and at most 120"));
            const QJsonValue seed = r.contains(QStringLiteral("seed")) ? r.value(QStringLiteral("seed")) : QJsonValue(1);
            if (!seed.isDouble() || seed.toDouble() != std::floor(seed.toDouble()) || seed.toDouble() < 0 || seed.toDouble() > 4294967295.0)
                fail(QStringLiteral("%1.seed: an integer in [0, 4294967295]").arg(w));
            it.seed = quint32(seed.toDouble());
            if (!r.contains(QStringLiteral("amp")))
                fail(QStringLiteral("%1: a wiggle needs \"amp\"").arg(w));
            const QJsonValue amp = r.value(QStringLiteral("amp"));
            const QString aw = w + QStringLiteral(".amp");
            if (amp.isArray()) {
                const QJsonArray arr = amp.toArray();
                if (arr.size() < 1 || arr.size() > 3)
                    fail(QStringLiteral("%1: a number or a list of 1 to 3 numbers").arg(aw));
                it.ampIsList = true;
                for (const QJsonValue &x : arr)
                    it.ampList << num(x, aw, -1e6, 1e6, QStringLiteral("at most 1000000 in size"));
            } else {
                it.ampScalar = num(amp, aw, -1e6, 1e6, QStringLiteral("at most 1000000 in size"));
            }
        } else if (typ == QLatin1String("loop")) {
            it.type = FxItem::Loop;
            const QString mode = r.contains(QStringLiteral("mode")) ? r.value(QStringLiteral("mode")).toString(QStringLiteral("?")) : QStringLiteral("cycle");
            if (mode == QLatin1String("cycle"))
                it.loopMode = FxItem::Cycle;
            else if (mode == QLatin1String("pingpong"))
                it.loopMode = FxItem::PingPong;
            else if (mode == QLatin1String("offset"))
                it.loopMode = FxItem::Offset;
            else
                fail(QStringLiteral("%1.mode: must be one of cycle, pingpong, offset").arg(w));
            if (p.prop.comp >= 0)
                fail(QStringLiteral("%1: a loop applies to the whole property, not one component").arg(w));
        } else if (typ == QLatin1String("timeOffset")) {
            it.type = FxItem::TimeOffset;
            if (!r.contains(QStringLiteral("seconds")))
                fail(QStringLiteral("%1: a timeOffset needs \"seconds\"").arg(w));
            it.seconds = num(r.value(QStringLiteral("seconds")), w + QStringLiteral(".seconds"), -3600.0, 3600.0, QStringLiteral("at most 3600 in size"));
            if (p.prop.comp >= 0)
                fail(QStringLiteral("%1: a timeOffset applies to the whole property, not one component").arg(w));
        } else if (typ == QLatin1String("link")) {
            it.type = FxItem::Link;
            if (!r.contains(QStringLiteral("source")))
                fail(QStringLiteral("%1: a link needs \"source\"").arg(w));
            p.src = resolvePath(sc, r.value(QStringLiteral("source")), w + QStringLiteral(".source"));
            it.source = r.value(QStringLiteral("source")).toString();
            it.sourceBase = p.src.base();
            it.sourceComp = p.src.comp;
            it.scale = num(r.contains(QStringLiteral("scale")) ? r.value(QStringLiteral("scale")) : QJsonValue(1.0), w + QStringLiteral(".scale"),
                           -1e6, 1e6, QStringLiteral("at most 1000000 in size"));
            it.offset = num(r.contains(QStringLiteral("offset")) ? r.value(QStringLiteral("offset")) : QJsonValue(0.0), w + QStringLiteral(".offset"),
                            -1e6, 1e6, QStringLiteral("at most 1000000 in size"));
            const QString mode = r.contains(QStringLiteral("mode")) ? r.value(QStringLiteral("mode")).toString(QStringLiteral("?")) : QStringLiteral("replace");
            if (mode != QLatin1String("replace") && mode != QLatin1String("add"))
                fail(QStringLiteral("%1.mode: must be one of replace, add").arg(w));
            it.linkAdd = mode == QLatin1String("add");
        } else {
            it.type = FxItem::ExprItem;
            if (!r.contains(QStringLiteral("expr")))
                fail(QStringLiteral("%1: an expr needs \"expr\"").arg(w));
            const QJsonValue e = r.value(QStringLiteral("expr"));
            it.ast = parseExpression(e, w + QStringLiteral(".expr"));
            it.exprText = e.isString() ? e.toString() : QString();
            for (const QString &path : exprProps(it.ast))
                p.refs << resolvePath(sc, path, QStringLiteral("%1.expr prop(%2)").arg(w, pyRepr(path)));
            int k = 0;
            setProps(it.ast, [&](Expr &pe) {
                pe.propBase = p.refs.at(k).base();
                pe.propComp = p.refs.at(k).comp;
                ++k;
            });
        }
        items << p;
    }
    if (items.isEmpty())
        return;

    // ---- per property ---------------------------------------------------------------------------------
    QStringList order;
    QHash<QString, QList<int>> groups;
    for (int i = 0; i < items.size(); ++i) {
        const QString b = items.at(i).item.targetBase;
        if (!groups.contains(b))
            order << b;
        groups[b] << i;
    }
    for (const QString &path : std::as_const(order)) {
        const QList<int> &its = groups[path];
        if (its.size() > kMaxPerTarget)
            fail(QStringLiteral("motionFx: at most %1 modifiers on %2").arg(kMaxPerTarget).arg(path));
        for (FxItem::Type typ : {FxItem::TimeOffset, FxItem::Loop}) {
            int count = 0;
            for (int i : its)
                count += items.at(i).item.type == typ;
            if (count > 1)
                fail(QStringLiteral("motionFx: only one %1 per property (%2)")
                         .arg(typ == FxItem::TimeOffset ? QStringLiteral("timeOffset") : QStringLiteral("loop"), path));
        }
    }
    const auto dims = [&](const PropRef &p) {
        const Track *t = trackFor(rig, p);
        return t ? dimsOf(*t) : 1;
    };
    for (Parsed &p : items) {
        FxItem &it = p.item;
        const int n = dims(p.prop);
        const int tgt = it.comp >= 0 ? 1 : n;
        if (it.comp >= 0 && it.comp >= n)
            fail(QStringLiteral("motionFx (%1): %2 has no such component").arg(it.id, it.target));
        if (it.type == FxItem::Wiggle && it.ampIsList && it.ampList.size() != 1 && it.ampList.size() != tgt)
            fail(QStringLiteral("motionFx (%1).amp: %2 numbers are needed for %3").arg(it.id).arg(tgt).arg(it.target));
        if (it.type == FxItem::Wiggle && it.ampIsList && it.ampList.size() == 1) {
            it.ampScalar = it.ampList.first();
            it.ampIsList = false;
        }
        if (it.type == FxItem::Link) {
            const int sdims = dims(p.src);
            const int sn = it.sourceComp >= 0 ? 1 : sdims;
            if (it.sourceComp >= 0 && it.sourceComp >= sdims)
                fail(QStringLiteral("motionFx (%1): %2 has no such component").arg(it.id, it.source));
            if (sn != 1 && sn != tgt) {
                if (tgt == 1)
                    fail(QStringLiteral("motionFx (%1): %2 has %3 numbers and %4 is one number; pick a component (.x .y .z)")
                             .arg(it.id, it.source).arg(sn).arg(it.target));
                fail(QStringLiteral("motionFx (%1): %2 has %3 numbers, %4 needs %5 (or one number, or pick a component .x .y .z)")
                         .arg(it.id, it.source).arg(sn).arg(it.target).arg(tgt));
            }
        }
        if (it.type == FxItem::ExprItem)
            for (const PropRef &r : std::as_const(p.refs)) {
                const int pn = r.comp >= 0 ? 1 : dims(r);
                if (pn != 1)
                    fail(QStringLiteral("motionFx (%1): prop(%2) is a vector; add .x, .y or .z").arg(it.id, pyRepr(r.path)));
            }
    }

    // ---- the dependency graph (enabled items), cycles are errors -------------------------------------
    QHash<QString, QSet<QString>> deps;
    for (const Parsed &p : items) {
        if (!p.item.enabled)
            continue;
        QSet<QString> &d = deps[p.item.targetBase];
        if (p.item.type == FxItem::Link)
            d.insert(p.item.sourceBase);
        for (const PropRef &r : p.refs)
            d.insert(r.base());
    }
    QHash<QString, int> state;
    std::function<void(const QString &, QStringList)> visit = [&](const QString &p, QStringList chain) {
        if (state.value(p) == 2)
            return;
        if (state.value(p) == 1) {
            QStringList cyc = chain.mid(chain.indexOf(p));
            cyc << p;
            fail(QStringLiteral("motionFx: dependency cycle %1").arg(cyc.join(QStringLiteral(" -> "))));
        }
        state[p] = 1;
        QStringList next = QStringList(deps.value(p).begin(), deps.value(p).end());
        next.sort();
        for (const QString &q2 : std::as_const(next))
            visit(q2, chain + QStringList{p});
        state[p] = 2;
    };
    QStringList keysSorted = deps.keys();
    keysSorted.sort();
    for (const QString &p : std::as_const(keysSorted))
        visit(p, {});

    // ---- attach the chains ------------------------------------------------------------------------------
    auto graph = std::make_shared<FxGraph>();
    QList<std::pair<QString, Track *>> tracks;
    for (const QString &path : std::as_const(order)) {
        const QList<int> &its = groups[path];
        const PropRef &prop = items.at(its.first()).prop;
        Track *tr = nullptr;
        if (prop.transform && prop.key == QLatin1String("position")) {
            auto it = rig.nodes.find(prop.actorId);
            Node &n = it.value();
            if (!n.transform.hasPosition) { // position defaults to the anchor: start from its plain keys
                n.transform.position = n.transform.anchor;
                n.transform.position.fx.reset();
                n.transform.hasPosition = true;
            }
            tr = &n.transform.position;
        } else {
            tr = trackFor(rig, prop);
        }
        auto chain = std::make_shared<FxChain>();
        chain->graph = graph;
        for (int i : its) {
            chain->items << items.at(i).item;
            if (items.at(i).item.type == FxItem::Loop && (tr->keys.size() < 2))
                fail(QStringLiteral("motionFx (%1): a loop needs at least two keys on %2").arg(items.at(i).item.id, items.at(i).item.target));
        }
        if (tr->keys.isEmpty() && !chain->items.isEmpty()) {
            // a constant is a one-key track in the reference: same values; keep it a constant here
        }
        tr->fx = chain;
        tracks << std::make_pair(path, tr);
    }
    // the graph: every addressable property, modifiers included
    for (const Parsed &p : items) {
        Q_UNUSED(p)
    }
    for (const Actor &a : sc.actors) {
        if (!a.parent.isEmpty())
            continue;
        const bool cam = a.type == QLatin1String("camera");
        QStringList keys;
        if (cam)
            keys = kCameraKeys;
        else {
            for (const QString &k : kTransformKeys)
                keys << QStringLiteral("transform.") + k;
            keys << QStringLiteral("depthPx");
        }
        for (const QString &k : std::as_const(keys)) {
            PropRef pr;
            pr.actorId = a.id;
            pr.camera = cam;
            pr.transform = k.startsWith(QLatin1String("transform."));
            pr.key = pr.transform ? k.mid(10) : k;
            const Track *t = trackFor(rig, pr);
            if (t)
                graph->props.insert(QStringLiteral("%1.%2").arg(a.id, k), *t);
        }
    }
    rig.fxGraph = graph;

    // ---- the constraints stage: every result finite on every frame and key time; the camera still builds ---
    const double fps = sc.fps, dur = sc.duration;
    QSet<double> times;
    const int frames = int(std::floor(dur * fps + 1e-9));
    for (int i = 0; i <= frames; ++i)
        times.insert(double(i) / fps);
    for (const auto &pr : std::as_const(tracks)) {
        if (pr.second->keys.isEmpty())
            times.insert(0.0);
        for (const Key &k : pr.second->keys)
            times.insert(k.t);
    }
    QList<double> ts(times.begin(), times.end());
    std::sort(ts.begin(), ts.end());
    QSet<QString> cams;
    for (const auto &pr : std::as_const(tracks)) {
        for (double t : std::as_const(ts)) {
            Vec out;
            QString what;
            if (!pr.second->fx->eval(*pr.second, t, out, &what)) {
                if (what.isEmpty())
                    what = QStringLiteral("a non-finite number");
                fail(QStringLiteral("%1: the motion gives %2 at t=%3 s (finite numbers only)").arg(pr.first, what, QString::number(t, 'g', 4)));
            }
        }
        if (pr.first.startsWith(rig.camera ? rig.camera->id + QLatin1Char('.') : QStringLiteral("\x01")))
            cams.insert(pr.first);
    }
    if (rig.camera && !cams.isEmpty())
        for (double t : std::as_const(ts)) {
            QString err;
            if (!cameraAt(*rig.camera, t, std::nullopt, &err))
                fail(err);
        }
}

} // namespace fx

} // namespace drift::scene::motion

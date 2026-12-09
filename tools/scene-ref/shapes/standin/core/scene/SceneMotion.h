#pragma once
// Test-only stand-in for core/scene/SceneMotion.h: only the animated value (Track) the shape layer
// reads, with the reference's interpolation (scene_motion.value). The real header is not used here.
#include "qtmini.h"

#include <algorithm>
#include <optional>

namespace drift::scene::motion {
using Vec = QVector<double>;

struct Key
{
    double t = 0;
    Vec v;
    QString ease;
};

struct Track
{
    Vec constant;
    QList<Key> keys;
    bool scalar = true;
    Track() = default;
    Track(std::initializer_list<double> c, bool isScalar) : constant(c), scalar(isScalar) {}
    bool isKeyed() const { return !keys.isEmpty(); }
    static double ease(const QString &name, double u)
    {
        u = std::max(0.0, std::min(1.0, u));
        if (name == QLatin1String("easeOutCubic"))
            return 1 - (1 - u) * (1 - u) * (1 - u);
        if (name == QLatin1String("linear"))
            return u;
        return u * u * (3 - 2 * u);
    }
    Vec at(double t) const
    {
        if (keys.isEmpty())
            return constant;
        if (t <= keys.first().t)
            return keys.first().v;
        for (int i = 0; i + 1 < keys.size(); ++i) {
            const Key &a = keys[i], &b = keys[i + 1];
            if (t < b.t) {
                const double e = ease(a.ease, (t - a.t) / (b.t - a.t));
                Vec out;
                for (int j = 0; j < a.v.size(); ++j)
                    out << a.v[j] + (b.v.value(j) - a.v[j]) * e;
                return out;
            }
        }
        return keys.last().v;
    }
    double num(double t) const { const Vec v = at(t); return v.isEmpty() ? 0.0 : v.first(); }
};

inline std::optional<Track> parseTrack(const QJsonValue &v, const QString &, QString *)
{
    Track tr;
    const auto vec = [](const QJsonValue &x, bool *scalar) {
        Vec o;
        if (x.isArray()) {
            for (const QJsonValue &e : x.toArray())
                o << e.toDouble();
            *scalar = false;
        } else {
            o << x.toDouble();
            *scalar = true;
        }
        return o;
    };
    if (v.isObject() && v.toObject().contains(QStringLiteral("keys"))) {
        for (const QJsonValue &kv : v.toObject().value(QStringLiteral("keys")).toArray()) {
            const QJsonObject k = kv.toObject();
            Key key;
            key.t = k.value(QStringLiteral("t")).toDouble();
            key.v = vec(k.value(QStringLiteral("v")), &tr.scalar);
            key.ease = k.value(QStringLiteral("ease")).toString();
            tr.keys << key;
        }
    } else {
        tr.constant = vec(v, &tr.scalar);
    }
    return tr;
}
} // namespace drift::scene::motion

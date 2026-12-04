#include "core/project/SceneSun.h"

#include <QString>

#include <algorithm>
#include <cmath>

namespace drift {

namespace {

double finiteOr(const QJsonObject &o, const char *key, double fallback)
{
    const double v = o.value(QLatin1String(key)).toDouble(fallback);
    return std::isfinite(v) ? v : fallback;
}

} // namespace

QString sceneSunGroundToString(SceneSun::Ground ground)
{
    switch (ground) {
    case SceneSun::Ground::Auto:
        return QStringLiteral("auto");
    case SceneSun::Ground::Fixed:
        return QStringLiteral("fixed");
    case SceneSun::Ground::Off:
    default:
        return QStringLiteral("off");
    }
}

SceneSun::Ground sceneSunGroundFromString(const QString &text)
{
    if (text == QLatin1String("auto"))
        return SceneSun::Ground::Auto;
    if (text == QLatin1String("fixed"))
        return SceneSun::Ground::Fixed;
    return SceneSun::Ground::Off;
}

bool SceneSun::isDefault() const
{
    const SceneSun d;
    return enabled == d.enabled && azimuth == d.azimuth && elevation == d.elevation
           && strength == d.strength && softness == d.softness && ground == d.ground
           && groundY == d.groundY;
}

QJsonObject SceneSun::toJson() const
{
    return QJsonObject{
        {QStringLiteral("enabled"), enabled},
        {QStringLiteral("azimuth"), azimuth},
        {QStringLiteral("elevation"), elevation},
        {QStringLiteral("strength"), strength},
        {QStringLiteral("softness"), softness},
        {QStringLiteral("ground"), sceneSunGroundToString(ground)},
        {QStringLiteral("groundY"), groundY},
    };
}

SceneSun SceneSun::fromJson(const QJsonObject &o)
{
    SceneSun sun;
    if (o.isEmpty())
        return sun;
    sun.enabled = o.value(QStringLiteral("enabled")).toBool(false);
    sun.azimuth = std::fmod(finiteOr(o, "azimuth", sun.azimuth), 360.0);
    if (sun.azimuth < 0.0)
        sun.azimuth += 360.0;
    sun.elevation = std::clamp(finiteOr(o, "elevation", sun.elevation), 1.0, 90.0);
    sun.strength = std::clamp(finiteOr(o, "strength", sun.strength), 0.0, 1.0);
    sun.softness = std::clamp(finiteOr(o, "softness", sun.softness), 0.0, 1.0);
    sun.ground = sceneSunGroundFromString(o.value(QStringLiteral("ground")).toString());
    sun.groundY = finiteOr(o, "groundY", 0.0);
    return sun;
}

} // namespace drift

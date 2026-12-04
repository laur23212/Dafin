#pragma once

#include <QJsonObject>

namespace drift {

// Dafin: the project's sun. One light for the whole 3D world whose only job is shadows: every 3D
// model clip that casts (Clip::castShadow) throws a shadow along the sun's direction onto every
// model that receives (Clip::receiveShadow), and, with a ground, onto an invisible floor that
// darkens whatever is drawn below the models (a street photo behind a car). It adds no light of
// its own, so turning it on darkens the shadowed parts and leaves everything else as it was.
//
// Direction: `azimuth` turns around the vertical axis (0 = the sun is in front of the scene, on
// the viewer's side, so shadows fall away from the viewer; 90 = from the right), `elevation` is the
// sun's height above the horizon. Off (the default) costs nothing: no shadow map is drawn.
struct SceneSun
{
    enum class Ground { Off, Auto, Fixed };

    bool enabled = false;
    double azimuth = 30.0;   // degrees
    double elevation = 50.0; // degrees, 1 .. 90
    double strength = 0.55;  // how dark a full shadow is, 0 .. 1
    double softness = 0.35;  // edge blur, 0 (hard) .. 1
    // The shadow-only floor: Off, Auto (at the bottom of the lowest shadow-casting model), or at
    // `groundY` (world px from the canvas top, + down, like every y in the world).
    Ground ground = Ground::Off;
    double groundY = 0.0;

    bool isDefault() const;
    QJsonObject toJson() const;
    static SceneSun fromJson(const QJsonObject &o);
};

QString sceneSunGroundToString(SceneSun::Ground ground);
SceneSun::Ground sceneSunGroundFromString(const QString &text);

} // namespace drift

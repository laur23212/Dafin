// SceneDraftBase.h — what every draft1x title shares: the actor it is made from and the frame
// drawing interface (SceneDraftEffects.h, SceneDraftHighlights.h).
#pragma once

#include "SceneDraftOps.h"
#include "SceneGoldEffects.h"

#include <QJsonObject>
#include <QString>

#include <memory>
#include <optional>

namespace drift::scene::draft {

struct DraftActor
{
    QString kind;
    QString font; // the scene's font key, for the favourites (one font each)
    std::optional<QString> text, secondary;
    QJsonObject effect; // the scene's effect object (69A/B/C carry their measured graphic here)
    // the text shaper kept for drawing frames (the Stage 73–76 titles lay out text per frame)
    std::shared_ptr<const GoldText> live;
};

class DraftEffect
{
public:
    virtual ~DraftEffect() = default;
    virtual void draw(Rgba &f, double t) const = 0;
    // Scripts written after Stage 60 froze their hold on its first frame.
    double holdA = -1, holdB = -1, holdT = 0;
    void freeze(double a, double b)
    {
        holdA = a, holdB = b;
        int n = 0;
        while (n / 25.0 < a)
            ++n;
        holdT = n / 25.0;
    }
    double timeFor(double t) const { return holdA >= 0 && t >= holdA && t <= holdB ? holdT : t; }
};

} // namespace drift::scene::draft

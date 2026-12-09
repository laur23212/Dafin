// Generated from AppController::sceneQuery (AppControllerScene.cpp) for the harness: same calls, no Skia boxes.
QVariantMap harnessSceneQuery(const QJsonObject &doc, const QJsonObject &params, const QString &query, const QVariantMap &args)
{
    namespace ui = drift::scene::ui;
const QJsonObject a = QJsonObject::fromVariantMap(args);
    
    
    const double t = a.value(QStringLiteral("t")).toDouble(0.0);
    const auto done = [](const QJsonValue &v) {
        return QVariantMap{{QStringLiteral("ok"), true}, {QStringLiteral("value"), v.toVariant()}};
    };
    if (query == QLatin1String("describe"))
        return done(drift::scene::tools::describe(a, doc, QHash<QString, QRectF>{}, params));
    // Motion expressions (docs/scene-fx-ui.md): what the Add Motion menu, the panels, the badges and the pick whip ask.
    if (query == QLatin1String("motionList"))
        return done(drift::scene::tools::listMotion(a, doc, params));
    if (query == QLatin1String("motionMenu"))
        return done(ui::addMotionMenu(doc, a.value(QStringLiteral("target")).toString(), params));
    if (query == QLatin1String("motionPanel"))
        return done(ui::motionPanel(doc, a.value(QStringLiteral("kind")).toString(), a.value(QStringLiteral("target")).toString(),
                                    a.value(QStringLiteral("id")).toString(), params));
    if (query == QLatin1String("motionRows"))
        return done(ui::motionRows(doc, t, params));
    if (query == QLatin1String("motionBadges"))
        return done(ui::motionBadges(doc));
    if (query == QLatin1String("pickwhipTargets"))
        return done(ui::pickwhipTargets(doc, a.value(QStringLiteral("target")).toString(), params));
    if (query == QLatin1String("layerRows"))
        return done(ui::layerRows(doc, t, QHash<QString, QRectF>{}, params));
    if (query == QLatin1String("presetInfos"))
        return done(ui::presetInfos());
    if (query == QLatin1String("presetPreview"))
        return done(ui::presetPreview(doc, a.value(QStringLiteral("preset")).toString(), a.value(QStringLiteral("start")).toDouble(0.0),
                                      a.value(QStringLiteral("duration")).toDouble(2.0), a.value(QStringLiteral("intensity")).toDouble(1.0),
                                      params));
    if (query == QLatin1String("cameraPath"))
        return done(ui::cameraPath(doc, a.value(QStringLiteral("t0")).toDouble(0.0), a.value(QStringLiteral("t1")).toDouble(t), 24, params));
    if (query == QLatin1String("cameraLane"))
        return done(ui::cameraLane(doc, params));
    if (query == QLatin1String("cameraSummary"))
        return done(ui::cameraSummary(doc, t, params));
    if (query == QLatin1String("visibleRegion"))
        return done(ui::visibleRegion(doc, t, params));
    if (query == QLatin1String("depthRuler"))
        return done(ui::depthRuler(doc, params));
    if (query == QLatin1String("actorBoxes")) { // {id: [x, y, w, h]} at rest, design px (empty without Skia)
        QJsonObject boxes;
        const QHash<QString, QRectF> rest = QHash<QString, QRectF>{};
        for (auto it = rest.begin(); it != rest.end(); ++it)
            boxes.insert(it.key(), QJsonArray{it.value().x(), it.value().y(), it.value().width(), it.value().height()});
        return done(boxes);
    }
    // Masks and mattes (docs/scene-mask-ui.md): what the mask list, the matte section and the preview gizmo ask.
    if (query == QLatin1String("maskRows"))
        return done(ui::maskRows(doc, a.value(QStringLiteral("actor")).toString(), t, params));
    if (query == QLatin1String("mattePanel"))
        return done(ui::mattePanel(doc, a.value(QStringLiteral("actor")).toString(), QHash<QString, QRectF>{}, params));
    if (query == QLatin1String("maskGizmo"))
        return done(ui::maskGizmo(doc, a.value(QStringLiteral("actor")).toString(), a.value(QStringLiteral("mask")).toString(), t, params));
    if (query == QLatin1String("featherFromDrag"))
        return done(ui::featherFromDrag(a.value(QStringLiteral("start")).toDouble(0.0), a.value(QStringLiteral("drag")).toDouble(0.0)));
    if (query == QLatin1String("shapeFromDrag"))
        return done(ui::shapeFromDrag(a.value(QStringLiteral("shape")).toString(), a.value(QStringLiteral("x0")).toDouble(), a.value(QStringLiteral("y0")).toDouble(),
                                      a.value(QStringLiteral("x1")).toDouble(), a.value(QStringLiteral("y1")).toDouble(),
                                      a.value(QStringLiteral("fromCenter")).toBool(), a.value(QStringLiteral("square")).toBool()));
    if (query == QLatin1String("simplifyStroke"))
        return done(drift::scene::edit::simplifyStroke(a.value(QStringLiteral("points")).toArray(), a.value(QStringLiteral("tolerance")).toDouble(1.5)));
    if (query == QLatin1String("blurState"))
        return done(ui::blurState(doc));
    if (query == QLatin1String("blurPresets"))
        return done(ui::blurPresets());
    if (query == QLatin1String("blurQualities"))
        return done(ui::blurQualities());
    if (query == QLatin1String("parentChoices"))
        return done(ui::parentChoices(doc, a.value(QStringLiteral("child")).toString(), params));
    return {{QStringLiteral("ok"), false}, {QStringLiteral("error"), QStringLiteral("unknown scene question '%1'").arg(query)}};
}

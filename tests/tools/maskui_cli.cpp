// Dafin: runs scene mask tools and panel queries from a JSON script, for tools/scene-ref/masks/ui_shots.py
// (the UI screenshots are drawn from what this prints, so they show what the core really answers). Core
// only, no Qt Quick.
//
//   maskui_cli script.json      script: {"doc": <scene>, "steps": [{"tool", "args"} ...], "t": seconds,
//                                        "actor": id, "mask": id}
//   prints {"ok", "errors": [...], "doc", "rows", "matte", "gizmo", "layers"} at the end of the steps.
#include "core/scene/SceneMaskUi.h"
#include "core/scene/SceneMotionTools.h"
#include "core/scene/SceneMotionUi.h"

#include <QCoreApplication>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <cstdio>

using namespace drift::scene;

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    if (argc < 2)
        return 2;
    QFile f(QString::fromLocal8Bit(argv[1]));
    if (!f.open(QIODevice::ReadOnly))
        return 3;
    const QJsonObject script = QJsonDocument::fromJson(f.readAll()).object();
    QJsonObject doc = script.value(QStringLiteral("doc")).toObject();
    QJsonArray errors;
    for (const QJsonValue &sv : script.value(QStringLiteral("steps")).toArray()) {
        const QJsonObject st = sv.toObject();
        const ui::Outcome o = tools::run(st.value(QStringLiteral("tool")).toString(), st.value(QStringLiteral("args")).toObject(), doc);
        if (o.ok)
            doc = o.doc;
        else
            errors.append(QJsonObject{{QStringLiteral("tool"), st.value(QStringLiteral("tool"))}, {QStringLiteral("error"), o.error}});
    }
    const double t = script.value(QStringLiteral("t")).toDouble(0.0);
    const QString actor = script.value(QStringLiteral("actor")).toString(), mask = script.value(QStringLiteral("mask")).toString();
    QJsonObject out{{QStringLiteral("errors"), errors},
                    {QStringLiteral("doc"), doc},
                    {QStringLiteral("rows"), ui::maskRows(doc, actor, t)},
                    {QStringLiteral("matte"), ui::mattePanel(doc, actor)},
                    {QStringLiteral("layers"), ui::layerRows(doc, t)}};
    if (!mask.isEmpty())
        out.insert(QStringLiteral("gizmo"), ui::maskGizmo(doc, actor, mask, t));
    std::fputs(QJsonDocument(out).toJson(QJsonDocument::Compact).constData(), stdout);
    return 0;
}

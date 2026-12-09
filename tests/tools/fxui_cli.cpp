// Dafin: runs scene motion tools and panel queries from a JSON script, for tools/scene-ref/fx/ui_shots.py (the UI
// screenshots are drawn from what this prints, so they show what the core really answers). Core only, no Qt Quick.
//
//   fxui_cli script.json    script: {"doc": <scene>, "steps": [{"tool", "args"} ...], "t": seconds, "target": path,
//                                    "panel": kind, "id": motion id}
//   prints {"errors", "doc", "list", "menu", "pickwhip", "panel"} at the end of the steps.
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
    QJsonObject args{{QStringLiteral("t"), script.value(QStringLiteral("t")).toDouble(0.0)}};
    if (script.contains(QStringLiteral("target")))
        args.insert(QStringLiteral("target"), script.value(QStringLiteral("target")));
    if (script.contains(QStringLiteral("panel")))
        args.insert(QStringLiteral("panel"), script.value(QStringLiteral("panel")));
    if (script.contains(QStringLiteral("id")))
        args.insert(QStringLiteral("id"), script.value(QStringLiteral("id")));
    QJsonObject out = tools::listMotion(args, doc);
    out.insert(QStringLiteral("errors"), errors);
    out.insert(QStringLiteral("doc"), doc);
    std::fputs(QJsonDocument(out).toJson(QJsonDocument::Compact).constData(), stdout);
    return 0;
}

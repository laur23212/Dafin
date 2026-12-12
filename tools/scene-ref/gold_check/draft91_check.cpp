// Stand-alone check of the Stage 91–103 native titles (SceneDraftStage91.h) with FreeType + HarfBuzz
// text: ./lab.sh draft91_check && ./draft91_check <scene.json> <fps> [k=v …] <frame>… → out_<frame>.rgba
// k=v sets a param (text=…, secondary=…, color=#rrggbb) before the scene's {param} slots are filled.
#include "ft_text.h"
#include "engine/render2d/scene/SceneDraftStage91.h"
using namespace drift::scene;
int main(int argc, char **argv)
{
    FT_Init_FreeType(&lib);
    QFile fi(argv[1]);
    fi.open(QIODevice::ReadOnly);
    QJsonObject sc = QJsonDocument::fromJson(fi.readAll()).object();
    FtText txt;
    QJsonObject fonts = sc["fonts"].toObject();
    for (auto k : fonts.keys())
        txt.paths[k] = findFont(fonts[k].toObject()["file"].toString(), fonts[k].toObject()["sha256"].toString());
    QHash<QString, QString> defs;
    for (auto p : sc["params"].toArray())
        defs[p.toObject()["id"].toString()] = p.toObject()["default"].toString();
    int i = 3;
    for (; i < argc && std::strchr(argv[i], '='); ++i) {
        const QString kv = QString::fromUtf8(argv[i]);
        defs[kv.section('=', 0, 0)] = kv.section('=', 1);
    }
    auto fmt = [&](QString s) { for (auto k : defs.keys()) s.replace("{" + k + "}", defs[k]); return s; };
    QJsonObject a = sc["actors"].toArray()[0].toObject();
    QJsonObject e = a["effect"].toObject();
    for (auto k : e.keys())
        if (e[k].isString())
            e.insert(k, fmt(e[k].toString()));
    draft::DraftActor da;
    da.kind = e["type"].toString();
    da.font = a["font"].toString();
    da.text = fmt(a["text"].toString());
    if (e.contains("secondary"))
        da.secondary = e["secondary"].toString();
    da.effect = e;
    auto fx = draft::makeStage91(txt, da);
    if (!fx) {
        fprintf(stderr, "no effect\n");
        return 1;
    }
    const double fps = atof(argv[2]);
    for (; i < argc; i++) {
        int fr = atoi(argv[i]);
        draft::Rgba f(draft::FW, draft::FH);
        fx->draw(f, fx->timeFor(fr / fps));
        char p[64];
        snprintf(p, 64, "out_%04d.rgba", fr);
        std::ofstream o(p, std::ios::binary);
        o.write((char *)f.p.data(), f.p.size());
    }
}

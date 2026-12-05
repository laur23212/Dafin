// Stand-alone check of the Stage 77–88 native titles (SceneDraftStage77.h) with FreeType + HarfBuzz
// text: ./build.sh draft77_check && ./draft77_check <scene.json> <fps> <frame>… → out_<frame>.rgba
#include "ft_text.h"
#include "engine/render2d/scene/SceneDraftStage77.h"
using namespace drift::scene;
int main(int argc,char**argv){ FT_Init_FreeType(&lib);
  QFile fi(argv[1]); fi.open(QIODevice::ReadOnly); QJsonObject sc=QJsonDocument::fromJson(fi.readAll()).object();
  FtText txt; QJsonObject fonts=sc["fonts"].toObject(); for(auto k:fonts.keys()) txt.paths[k]=findFont(fonts[k].toObject()["file"].toString(),fonts[k].toObject()["sha256"].toString());
  QHash<QString,QString> defs; for(auto p:sc["params"].toArray()) defs[p.toObject()["id"].toString()]=p.toObject()["default"].toString();
  auto fmt=[&](QString s){ for(auto k:defs.keys()) s.replace("{"+k+"}",defs[k]); return s; };
  QJsonObject a=sc["actors"].toArray()[0].toObject(); QJsonObject e=a["effect"].toObject();
  for(auto k:e.keys()) if(e[k].isString()) e.insert(k,fmt(e[k].toString()));
  draft::DraftActor da; da.kind=e["type"].toString(); da.font=a["font"].toString(); da.text=fmt(a["text"].toString()); if(e.contains("secondary")) da.secondary=e["secondary"].toString(); da.effect=e;
  auto fx=draft::makeStage77(txt,da); if(!fx){fprintf(stderr,"no effect\n");return 1;}
  const double fps=atof(argv[2]);
  for(int i=3;i<argc;i++){ int fr=atoi(argv[i]); draft::Rgba f(draft::FW,draft::FH); fx->draw(f,fx->timeFor(fr/fps)); char p[64]; snprintf(p,64,"out_%04d.rgba",fr); std::ofstream o(p,std::ios::binary); o.write((char*)f.p.data(),f.p.size()); }
}

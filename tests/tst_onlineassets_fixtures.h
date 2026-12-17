// Canned provider responses for tst_onlineassets. A separate header because moc cannot
// parse multi-line raw string literals in the file it generates code for.
#pragma once

namespace fixtures {

const char kPixabayPage[] = R"({"total":3,"totalHits":3,"hits":[
            {"id":1,"pageURL":"https://pixabay.com/videos/id-1/","tags":"sea, waves, beach, sun","duration":9,"user":"bob","user_id":5,
             "videos":{"large":{"url":"","width":0,"height":0,"size":0,"thumbnail":""},
                       "medium":{"url":"https://p/m.mp4","width":1280,"height":720,"size":100,"thumbnail":"https://p/m.jpg"},
                       "small":{"url":"https://p/s.mp4","width":960,"height":540,"size":50,"thumbnail":"https://p/s.jpg"},
                       "tiny":{"url":"https://p/t.mp4","width":640,"height":360,"size":10,"thumbnail":"https://p/t.jpg"}}}]})";

const char kPixabayEmpty[] = R"({"totalHits":2,"hits":[]})";

const char kFreesoundPage[] = R"({"count":1,"next":"https://freesound.org/apiv2/search/text/?page=2","results":[
            {"id":42,"name":"door slam.wav","username":"foley","duration":1.5,"license":"https://creativecommons.org/licenses/by/4.0/",
             "previews":{"preview-hq-mp3":"https://f/hq.mp3","preview-lq-mp3":"https://f/lq.mp3"},
             "images":{"waveform_m":"https://f/w.png"},"url":"https://freesound.org/s/42/","type":"wav"}]})";

const char kJamendoPage[] = R"({"headers":{"status":"success","code":0,"results_count":2},"results":[
            {"id":"1","name":"Allowed","duration":"120","artist_name":"A","image":"https://j/1.jpg","audio":"https://j/1.mp3",
             "audiodownload":"https://j/1-dl.mp3","audiodownload_allowed":true,"license_ccurl":"http://creativecommons.org/licenses/by-sa/3.0/"},
            {"id":"2","name":"Blocked","duration":"90","artist_name":"B","audio":"https://j/2.mp3","audiodownload":"https://j/2-dl.mp3",
             "audiodownload_allowed":false,"license_ccurl":"http://creativecommons.org/licenses/by-nc/3.0/"}]})";

const char kJamendoFailed[] = R"({"headers":{"status":"failed","code":5,"error_message":"Your credential is not authorized."},"results":[]})";

const char kOpenversePage[] = R"({"result_count":30,"page_count":2,"page_size":20,"page":1,"results":[
            {"id":"abc","title":"Rain","creator":"Kim","url":"https://o/rain.mp3","thumbnail":null,"duration":61500,
             "license":"by","license_version":"4.0","license_url":"https://creativecommons.org/licenses/by/4.0/",
             "attribution":"\"Rain\" by Kim is licensed under CC BY 4.0.","foreign_landing_url":"https://freesound.org/s/1/","category":"sound_effect"}]})";

const char kDafinIndex[] = R"({"version":1,"items":[
            {"id":"heart","kind":"sticker","title":"Heart pop","tags":"love","file":"stickers/heart.json","license":"CC0 1.0"},
            {"id":"lt","kind":"title","title":"Lower third","tags":"name","file":"titles/lt.json","editableText":true},
            {"id":"remote","kind":"sticker","title":"Wave","file":"https://raw.example/wave.json","license":"Apache-2.0"},
            {"id":"bad","kind":"nope","file":"x.json"}]})";

const char kCatalogItem[] = R"({"files":[{"width":3840,"link":"4k"},{"width":640,"link":"sd"},{"width":1920,"link":"hd"}],
                                       "user":{"name":"Ann"}})";

const char kMiniLottie[] = R"({"v":"5.7.4","fr":30,"ip":0,"op":30,"w":64,"h":64,"layers":[]})";

const char kNotLottie[] = R"({"html":"<p>not an animation</p>"})";

const char kNewerSchema[] = R"({"schemaVersion":99,"assets":[{"key":"x:1","localPath":"/tmp"}]})";

// ─── Dafin: sources added with the Pexels removal ───────────────────────────────────────────

const char kCoverrPage[] = R"({"page":0,"pages":3,"page_size":2,"total":5,"hits":[
            {"id":"abc","title":"Sunset over the sea","slug":"sunset-over-the-sea","thumbnail":"https://c/t.jpg",
             "duration":"12.5","max_width":1920,"max_height":1080,
             "urls":{"mp4":"https://c/full.mp4","mp4_preview":"https://c/prev.mp4","mp4_download":"https://c/dl.mp4"}},
            {"id":"nofile","title":"No file","urls":{}}]})";

const char kWikimediaPage[] = R"({"continue":{"gsroffset":2,"continue":"gsroffset||"},"query":{"pages":[
            {"pageid":20,"title":"File:Second_clip.webm","index":2,"imageinfo":[{"url":"https://upload.wikimedia.org/wikipedia/commons/b/bc/Second_clip.webm",
              "thumburl":"https://t/2.jpg","mime":"video/webm","width":1280,"height":720,"duration":31.2,"size":900,
              "descriptionurl":"https://commons.wikimedia.org/wiki/File:Second_clip.webm",
              "extmetadata":{"LicenseShortName":{"value":"CC BY-SA 4.0"},"Artist":{"value":"<a href=\"//x\">Ana</a> &amp; Bo"},
                             "LicenseUrl":{"value":"https://creativecommons.org/licenses/by-sa/4.0"}}}]},
            {"pageid":10,"title":"File:First_clip.ogv","index":1,"imageinfo":[{"url":"https://upload.wikimedia.org/wikipedia/commons/a/ab/First_clip.ogv",
              "thumburl":"https://t/1.jpg","mime":"video/ogg","width":640,"height":480,"extmetadata":{}}]},
            {"pageid":30,"title":"File:A_photo.jpg","index":3,"imageinfo":[{"url":"https://u/p.jpg","mime":"image/jpeg"}]}]}})";

const char kArchiveSearch[] = R"({"response":{"numFound":3,"start":0,"docs":[
            {"identifier":"old_film_1","title":"An Old Film","creator":["Studio A","Studio B"],
             "licenseurl":"http://creativecommons.org/publicdomain/mark/1.0/"},
            {"identifier":"cc_film","title":"CC Film","licenseurl":"https://creativecommons.org/licenses/by-nc/3.0/"}]}})";

const char kArchiveMetadata[] = R"({"files":[
            {"name":"film.ogv","format":"Ogg Video","size":"500"},
            {"name":"film_512kb.mp4","format":"512Kb MPEG4","size":"300"},
            {"name":"film.mp4","format":"h.264","size":"900"},
            {"name":"film.thumbs/film_000001.jpg","format":"Thumbnail","size":"10"},
            {"name":"poster.jpg","format":"JPEG","size":"40","source":"derivative"},
            {"name":"poster_orig.png","format":"PNG","size":"80","source":"original"}]})";

const char kNasaSearch[] = R"({"collection":{"metadata":{"total_hits":40},"links":[{"rel":"next","href":"https://n/next"}],"items":[
            {"href":"http://images-assets.nasa.gov/video/Launch_1/collection.json",
             "data":[{"nasa_id":"Launch_1","title":"Launch","media_type":"video","center":"KSC"}],
             "links":[{"href":"https://n/launch.jpg","rel":"preview","render":"image"}]},
            {"href":"https://n/img/collection.json","data":[{"nasa_id":"PIA1","title":"Mars","media_type":"image"}],
             "links":[{"href":"https://n/mars.jpg","rel":"preview"}]}]}})";

const char kNasaAssets[] = R"(["http://images-assets.nasa.gov/video/Launch_1/Launch_1~mobile.mp4",
            "http://images-assets.nasa.gov/video/Launch_1/Launch_1~orig.mp4",
            "http://images-assets.nasa.gov/video/Launch_1/Launch_1~small.jpg"])";

const char kIconifySearch[] = R"({"icons":["mdi:arrow-left","tabler:arrow-up","bad"],"total":2,"limit":32,"start":0,
            "collections":{"mdi":{"name":"Material Design Icons","author":{"name":"Pictogrammers","url":"https://p"},
                                  "license":{"title":"Apache 2.0","spdx":"Apache-2.0","url":"https://a"}},
                           "tabler":{"name":"Tabler Icons","license":{"title":"MIT","spdx":"MIT"}}}})";

const char kGiphyPage[] = R"({"data":[{"id":"g1","title":"Party Hat Sticker","username":"bob","url":"https://giphy.com/stickers/g1",
              "images":{"original":{"url":"https://media.giphy.com/media/g1/giphy.gif?cid=1","width":"480","height":"480"},
                        "fixed_height":{"url":"https://media.giphy.com/media/g1/200.gif"},
                        "fixed_height_still":{"url":"https://media.giphy.com/media/g1/200_s.gif"}}}],
            "pagination":{"total_count":3,"count":1,"offset":0}})";

// The shape of the Magnific API's icon list (Flaticon's catalogue): a premium icon, one without
// thumbnails, and a list with more pages.
const char kFlaticonPage[] = R"({"data":[
              {"id":25694,"name":"home","slug":"home","free_svg":true,"created":"2016-01-01T00:00:00Z",
               "style":{"id":1,"name":"Lineal"},"family":{"id":2,"name":"Outline","total":10},
               "author":{"id":3,"name":"Freepik","slug":"freepik","assets":1},
               "thumbnails":[{"url":"https://cdn/64.png","width":64,"height":64},
                             {"url":"https://cdn/512.png","width":512,"height":512},
                             {"url":"https://cdn/128.png","width":128,"height":128}]},
              {"id":2,"name":"crown","slug":"crown","free_svg":false,"author":{"name":"Ann"},
               "thumbnails":[{"url":"https://cdn/crown.png","width":128,"height":128}]},
              {"id":3,"name":"empty","free_svg":true,"thumbnails":[]}],
            "meta":{"pagination":{"current_page":1,"per_page":3,"last_page":4,"total":12}}})";

const char kFlaticonDownload[] = R"({"data":{"filename":"home.svg","url":"https://downloadscdn/home.svg?token=t"}})";

// The shape of Lordicon's /v1/icons answer (a bare array); a premium icon (preview only) and one
// without a JSON link are left out. kLordiconLateLink expires in 2100, kLordiconOldLink in 1970.
const char kLordiconLateLink[] = "https://api.lordicon.com/eyJhbGciOiJIUzI1NiIsInR5cCI6IkpXVCJ9.eyJmYW1pbHkiOiJ3aXJlZCIsInN0eWxlIjoib3V0bGluZSIsImluZGV4IjozLCJ0eXBlIjoiSlNPTiIsImV4cCI6NDEwMjQ0NDgwMH0.sig.json";
const char kLordiconOldLink[] = "https://api.lordicon.com/eyJhbGciOiJIUzI1NiIsInR5cCI6IkpXVCJ9.eyJmYW1pbHkiOiJ3aXJlZCIsInN0eWxlIjoib3V0bGluZSIsImluZGV4IjozLCJ0eXBlIjoiSlNPTiIsImV4cCI6MTAwMH0.sig.json";
const char kLordiconPage[] = R"([
              {"family":"wired","style":"outline","index":3,"name":"avatar-man","title":"Avatar Man","premium":false,
               "files":{"preview":"https://api.lordicon.com/p3.svg","svg":"https://api.lordicon.com/s3.svg",
                        "json":"https://api.lordicon.com/eyJhbGciOiJIUzI1NiIsInR5cCI6IkpXVCJ9.eyJmYW1pbHkiOiJ3aXJlZCIsInN0eWxlIjoib3V0bGluZSIsImluZGV4IjozLCJ0eXBlIjoiSlNPTiIsImV4cCI6NDEwMjQ0NDgwMH0.sig.json"}},
              {"family":"system","style":"regular","index":2,"name":"crown","title":"Crown","premium":true,
               "files":{"preview":"https://api.lordicon.com/p2.svg"}},
              {"family":"system","style":"solid","index":5,"name":"bin","title":"Bin","premium":false,"files":{}}])";

const char kSketchfabSearch[] = R"({"results":[{"uid":"u1","name":"Red Car","viewerUrl":"https://sketchfab.com/3d-models/red-car-u1",
              "user":{"displayName":"Ann","profileUrl":"https://sketchfab.com/ann"},
              "thumbnails":{"images":[{"url":"https://s/1024.jpg","width":1024},{"url":"https://s/448.jpg","width":448},
                                      {"url":"https://s/100.jpg","width":100}]},
              "license":{"label":"CC Attribution"},"animationCount":1,"archives":{"glb":{"size":12345}}},
             {"uid":"u2","name":"Tree","license":"by-nc"}],
            "cursors":{"next":"24","previous":null},"next":"https://api.sketchfab.com/v3/search?cursor=24"})";

const char kSketchfabDownload[] = R"({"gltf":{"url":"https://s3/zip","size":10,"expires":300},
            "glb":{"url":"https://s3/model.glb","size":9,"expires":300}})";

// The shape of Poly Pizza's v1.1 answer: a total and a results list, no cursor.
const char kPolyPizzaPage[] = R"({"total":2,"results":[
            {"ID":"p1","Title":"Bench","Creator":{"Username":"Quaternius","PURL":"https://poly.pizza/u/q"},
             "Thumbnail":"https://p/t.webp","Download":"https://p/m.glb","Licence":"CC0 1.0","Animated":false,"Tri Count":500},
            {"ID":"p2","Title":"No file"}]})";

} // namespace fixtures

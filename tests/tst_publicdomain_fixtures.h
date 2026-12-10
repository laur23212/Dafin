#pragma once
// Stored service answers for tst_publicdomain.cpp (kept out of the test file: moc cannot read raw strings inside macros).
inline const char *kJson0 = R"JSON({"objectID":436535,"isPublicDomain":true,"title":"Wheat Field with Cypresses",
            "artistDisplayName":"Vincent van Gogh","primaryImage":"https://images.metmuseum.org/a.jpg",
            "primaryImageSmall":"https://images.metmuseum.org/a-small.jpg","objectURL":"https://www.metmuseum.org/art/collection/search/436535"})JSON";
inline const char *kJson1 = R"JSON({"objectID":1,"isPublicDomain":false,"title":"x","primaryImage":"https://i/x.jpg"})JSON";
inline const char *kJson2 = R"JSON({"objectID":2,"isPublicDomain":true,"title":"x","primaryImage":""})JSON";
inline const char *kJson3 = R"JSON({"status":200,"responseCode":1,"response":{"rowCount":120,"rows":[
          {"id":"edanmdm-chndm_1995-50-22","title":"Textile fragment","content":{"descriptiveNonRepeating":{
             "data_source":"Cooper Hewitt, Smithsonian Design Museum","record_link":"https://www.si.edu/object/x",
             "online_media":{"mediaCount":2,"media":[
               {"type":"Images","usage":{"access":"Usage conditions apply"},"content":"https://ids.si.edu/ids/deliveryService?id=A"},
               {"type":"Images","thumbnail":"https://ids.si.edu/ids/deliveryService?id=B&max=200","usage":{"access":"CC0"},"content":"https://ids.si.edu/ids/deliveryService?id=B"}]}}}},
          {"id":"edanmdm-none","title":"No media","content":{"descriptiveNonRepeating":{}}}]}})JSON";
inline const char *kJson4 = R"JSON({"pagination":{"next":"https://www.loc.gov/photos/?sp=2","total":50},"results":[
          {"id":"http://www.loc.gov/item/2017645977/","url":"https://www.loc.gov/item/2017645977/","title":"Bridge","image_url":["https://tile.loc.gov/s.jpg","https://tile.loc.gov/l.jpg"],
           "rights_advisory":["No known restrictions on publication."]},
          {"id":"http://www.loc.gov/item/2000/","url":"https://www.loc.gov/item/2000/","title":"Held","image_url":["https://tile.loc.gov/h.jpg"],"rights_advisory":["Rights status not evaluated."]},
          {"id":"http://www.loc.gov/item/3/","title":"No picture","image_url":[]}]})JSON";
inline const char *kJson5 = R"JSON({"success":true,"totalResults":300,"items":[
          {"id":"/9200/a","type":"VIDEO","title":["Film one"],"rights":["http://creativecommons.org/publicdomain/mark/1.0/"],
           "edmPreview":["https://api.europeana.eu/thumbnail/v2/url.json?uri=x"],"edmIsShownBy":["https://archive.example/film.mp4"],"guid":"https://www.europeana.eu/item/9200/a","dataProvider":["Film Archive"]},
          {"id":"/9200/b","type":"VIDEO","title":["Viewer only"],"rights":["http://creativecommons.org/licenses/by/4.0/"],"edmIsShownBy":["https://archive.example/player?id=1"]},
          {"id":"/9200/c","type":"VIDEO","title":["Closed"],"rights":["http://rightsstatements.org/vocab/InC/1.0/"],"edmIsShownBy":["https://x/c.mp4"]},
          {"id":"/9200/d","type":"IMAGE","title":["Photo"],"rights":["http://creativecommons.org/licenses/by/4.0/"],"edmIsShownBy":["https://x/d.jpg"]}]})JSON";
inline const char *kJson6 = R"JSON({"info":{"total":9},"data":[
          {"id":1,"title":"Cup","share_license_status":"CC0","url":"https://www.clevelandart.org/art/1","creators":[{"description":"Anon"}],
           "images":{"web":{"url":"https://cma/web.jpg"},"print":{"url":"https://cma/print.jpg"}}},
          {"id":2,"title":"Restricted","share_license_status":"Copyrighted","images":{"web":{"url":"https://cma/w2.jpg"}}}]})JSON";
inline const char *kJson7 = R"JSON({"pagination":{"total":4,"total_pages":2,"current_page":1},
          "config":{"iiif_url":"https://www.artic.edu/iiif/2"},"data":[
          {"id":27992,"title":"A Sunday on La Grande Jatte","artist_display":"Georges Seurat\nFrench","image_id":"abc","is_public_domain":true},
          {"id":5,"title":"No image","image_id":null,"is_public_domain":true},
          {"id":6,"title":"Not PD","image_id":"zzz","is_public_domain":false}]})JSON";
inline const char *kJson8 = R"JSON({
          "bellapais_abbey_cloister":{"name":"Bellapais Abbey Cloister","type":0,"categories":["outdoor","urban"],"tags":["abbey"],"authors":{"Jane":"All"},"download_count":500,"thumbnail_url":"https://cdn.polyhaven.com/asset_img/thumbs/bellapais.png?width=256&height=256"},
          "terracotta_floor_tiles":{"name":"Terracotta Floor Tiles","type":1,"categories":["floor"],"tags":["tiles"],"authors":{"Rob":"All"},"download_count":900},
          "baseball_01":{"name":"Baseball 01","type":2,"categories":["sports"],"tags":["ball"],"authors":{"Max":"All","Lee":"All"},"download_count":300}})JSON";
inline const char *kJson9 = R"JSON({"hdri":{"1k":{"hdr":{"url":"https://dl.polyhaven.org/a_1k.hdr"}},"4k":{"hdr":{"url":"https://dl.polyhaven.org/a_4k.hdr"},"exr":{"url":"https://dl.polyhaven.org/a_4k.exr"}}}})JSON";
inline const char *kJson10 = R"JSON({"Diffuse":{"2k":{"jpg":{"url":"https://dl.polyhaven.org/d_2k.jpg"}},"4k":{"jpg":{"url":"https://dl.polyhaven.org/d_4k.jpg"},"png":{"url":"https://dl.polyhaven.org/d_4k.png"}}},"nor_gl":{"4k":{"exr":{"url":"https://dl.polyhaven.org/n.exr"}}}})JSON";
inline const char *kJson11 = R"JSON({"gltf":{"2k":{"gltf":{"url":"https://dl.polyhaven.org/m_2k.gltf","include":{
            "m.bin":{"url":"https://dl.polyhaven.org/m.bin"},"textures/m_diff_2k.jpg":{"url":"https://dl.polyhaven.org/m_diff_2k.jpg"},
            "textures/bad":{"url":"http://insecure.example/x"}}}}}})JSON";

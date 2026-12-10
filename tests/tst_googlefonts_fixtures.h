#pragma once
// Stored service answers for tst_googlefonts.cpp (kept out of the test file: moc cannot read raw strings inside macros).
inline const char *kJson0 = R"JSON([
          {"id":"open-sans","family":"Open Sans","weights":[300,400,700],"styles":["normal","italic"],"defSubset":"latin","category":"sans-serif","type":"google"},
          {"id":"open-sans-condensed","family":"Open Sans Condensed","weights":[300],"styles":["normal"],"type":"google"},
          {"id":"some-icons","family":"Some Icons","type":"icons"}])JSON";
inline const char *kJson1 = R"JSON({"id":"abel","defSubset":"latin","variants":{
          "300":{"normal":{"latin":{"url":{"ttf":"https://cdn.jsdelivr.net/fontsource/fonts/abel@latest/latin-300-normal.ttf"}}}},
          "400":{"normal":{"latin":{"url":{"ttf":"https://cdn.jsdelivr.net/fontsource/fonts/abel@latest/latin-400-normal.ttf"}}},
                 "italic":{"latin":{"url":{"ttf":"https://cdn.jsdelivr.net/fontsource/fonts/abel@latest/latin-400-italic.ttf"}}}},
          "700":{"normal":{"latin":{"url":{"ttf":"https://cdn.jsdelivr.net/fontsource/fonts/abel@latest/latin-700-normal.ttf"}}}},
          "900":{"normal":{"latin":{"url":{"woff2":"https://x/only-woff.woff2"}}}}}})JSON";

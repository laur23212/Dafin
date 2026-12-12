# Scene Title fonts

The exact font files the approved Scene Title proofs were drawn with (`docs/scene-titles.md`,
Fonts). A scene names each file with its sha256, and the native renderer
(`src/engine/render2d/scene/ScenePainter.cpp`) only accepts the file whose sha256 matches. Files of
the same name elsewhere can be different cuts: `title-fonts/noto-serif/NotoSerif-Regular.ttf` is
cut from the variable font and draws the "02" of Step Focus differently.

Two subfolders hold other cuts under the same family names: `inter-4.1/` (the Inter 4.1 release the
Stage 54–67 library was drawn with; the root InterDisplay files are Debian's 4.0) and `filmora/` (the
fonts of the creator's own Filmora titles, unmodified). Both renderers look through subfolders and
pick a file by its sha256, so a scene gets exactly its cut.

They are kept apart from `title-fonts/` on purpose: FontCatalog lists everything in `title-fonts/`,
and a second "Noto Serif" there would clash with the one the ChatGPT titles use. The build copies
this folder to `<appDir>/scene-fonts` (`Contents/Resources/scene-fonts` on macOS); the installers
ship it.

All files are the Debian/Ubuntu package files, byte for byte, under the SIL Open Font License 1.1
(`OFL-Noto.txt`, `OFL-Inter.txt`), except FreeSerif (GNU FreeFont: GPL-3+ with the font exception,
which lets documents and renders embed it freely; `COPYING-FreeFont.txt`), the ParaType PT fonts
(ParaType Free Font License, `COPYING-ParaType.txt`) and Roboto Slab (Apache 2.0, `COPYING-RobotoSlab.txt`).

| File | sha256 | Package |
|---|---|---|
| NotoSansDisplay-Regular.ttf | 3dd456595e9226472ab8adaf9408400c671b97dbba241d883d05e2ab70ceadac | fonts-noto-core 20201225-2 |
| NotoSansDisplay-SemiBold.ttf | 9fa1f6b9fc7d95e0aa49ec75a90ce858e0a4c55b839811eb64abb7798afc94fd | fonts-noto-extra 20201225-2 |
| NotoSerif-Regular.ttf | 9d7583b7dc9e812afd32a14280c5cac3160012efe50c8d08938f4fea266ff67f | fonts-noto-core 20201225-2 |
| InterDisplay-SemiBold.otf | 12aec2b9f93d2c7a977dad5dac3427516b15e7041b578052b0aba9f9a9b0774f | fonts-inter 4.0+ds-1 |
| NotoSansSymbols2-Regular.ttf | 876598db5f1e3bef2bc77c4d94c5b0d5d2c1620be4878a06f18fb5434e331688 | fonts-noto-core 20201225-2 (Version 2.003) |
| Inter-Regular.otf | be6d709dcb730ddaf050cbdae6fe89bd56d5d14dc66885639bbf6f06bd03521b | fonts-inter 4.0+ds-1 |
| NotoSerif-SemiBoldItalic.ttf | fbf7c52746a6d0308cc137938d6a7c44fd40ee2db6bbf54d3df59851598d68fc | fonts-noto-extra 20201225-2 |
| InterDisplay-Regular.otf | 42263268dce7a1217d590dd44675fa624438cc767b3c37e9a149f2a40c406ca0 | fonts-inter 4.0+ds-1 |
| Inter-Medium.otf | 1e65171fccd6f445b7742728454620ec2867356c849af78e71bf2c4f0e3d97ba | fonts-inter 4.0+ds-1 |
| NotoSansDisplay-Medium.ttf | 0d7de6c6a264dfa9b0e93efc1338414bff20f79aaf9ff85e3a9fc901bdf9dbea | fonts-noto-extra 20201225-2 |
| NotoSansDisplay-SemiCondensedExtraBold.ttf | b224e7ec937a28e4b7f4925acf5be35ac480489fac28f598185f3e1af91473a4 | fonts-noto-extra 20201225-2 (Stage03b C revision) |
| NotoSansDisplay-SemiCondensedMedium.ttf | 1d1ab248177e1fd53daf9f481215e27ddf948578b8d99c51962de399f7a77e96 | fonts-noto-extra 20201225-2 (Stage03b C revision) |
| FreeSerif.ttf | c57bf5de095af4e070c2acb5bce634316409ed4203b5098f4fdadb691dc7b3d2 | fonts-freefont-ttf 20211204+svn4273-2 (Stage03b A); GPL-3+ with the font exception, `COPYING-FreeFont.txt` |
| InterDisplay-Medium.otf | cf438d4cd4979fda59150c773af3381d5b18627826672234846722bb6d06b86c | fonts-inter 4.0+ds-1 (Part5 Stage05) |
| NotoSerifDisplay-Medium.ttf | ae125c4ab952dd4e9c70beb9b4b7a268ed541b4d5f609935c00ace16e7409d19 | fonts-noto-extra 20201225-2 (Part5 Stage05) |
| PTS75F.ttf | 576b59732fff967895eba1eed0fc5f8cdb069ea31fde878c0cdc36aa2d4615ef | fonts-paratype 20181108-3 (PT Sans Bold) |
| PTC55F.ttf | 17831d9f44e62fb9b80c91827af8eafa51cb0f61529a7176c9c5135555384e70 | fonts-paratype 20181108-3 (PT Sans Caption) |
| PTC75F.ttf | 9a1a5425abb2f16d85cd8a677879b59b595c5c55014b0fc60233f810aedd7292 | fonts-paratype 20181108-3 (PT Sans Caption Bold) |
| PTF55F.ttf | d074251529defb38523f3d89cfadfc2491515b32c22f154a8fc6b4c184415a69 | fonts-paratype 20181108-3 (PT Serif) |
| PTF75F.ttf | 71a57caa616bec6f7266bddb176defd481f4edfca357123d4d3d8bb942b10f26 | fonts-paratype 20181108-3 (PT Serif Bold) |
| RobotoSlab-Bold.otf | f860d0a2b4323863d94f76d579d4ddb54048c87d07f3bff936f40c22d7cb49dd | fonts-roboto-slab 1.100263+20170512-2 |
| EBGaramond12-Regular.ttf | 689aa494b0eb1913085eaeb84d28b18e3b788b45dddbb3083a676d2e8896b5a4 | fonts-ebgaramond-extra 0.016+git20210310.42d4f9f2-1 (OFL) |
| EBGaramond12-Bold.ttf | 3209fd31257e096b80c84e49d611ddb513d57d3b2f4dd20719d2ae102906fe1e | fonts-ebgaramond-extra 0.016+git20210310.42d4f9f2-1 (OFL; Dark Chapter A v2, Chapter A v4) |
| NotoSansDisplay-Black.ttf | 4bf498b3b6a4b3fe311b8771c001cef5077a339f329649542d237cc284d3b13d | fonts-noto-extra 20201225-2 (Stage09 Word Shift B7) |
| NotoSansDisplay-SemiCondensedBold.ttf | 7b2e466a506a2f6ce6ee807dd97fc157acc11d5c7c88dcb4c7af5729ae427906 | fonts-noto-extra 20201225-2 (Stage09 Split Motion C1) |
| NotoSerifDisplay-SemiBold.ttf | 74c84080364d7a2a313abb524b8601ba14fe719d6c5cb400599861c38578fa40 | fonts-noto-extra 20201225-2 (Stage11 Phrase Reflow) |
| NotoSansDisplay-Light.ttf | b2938eecdbdacbbcc9fab3641268d02afb0c0896335ab12331793195de019197 | fonts-noto-extra 20201225-2 (Stage10 Typography Morph) |
| InterDisplay-ExtraBold.otf | 7f233cb770bedfb0e4d1d5bada87dade7505513b020ca4b1ae2566fa358263b4 | fonts-inter 4.0+ds-1 (Golden 25A, 26A, 39A) |
| InterDisplay-Bold.otf | 4253eed76d9014a469d7449934e54250497ee007f4d58dab4ddefe9f759b1970 | fonts-inter 4.0+ds-1 (Golden 32A, 33A, 34A, 35A, 48A, 49A) |
| InterDisplay-Black.otf | c0ebb676933a45d73d16fea70c875f9f2b711b585c69b15962b7f2a890b5f8e8 | fonts-inter 4.0+ds-1 (Golden 25A, 26B, 27B, 28B, 28C, 29A, 29C, 30B) |
| NotoSerifDisplay-BoldItalic.ttf | d3c055380d05e41732096c337226afe96640e7eaeaf7d1294556545b95ccc123 | fonts-noto-extra 20201225-2 (Golden 25B) |
| NotoSerifDisplay-ExtraLight.ttf | 492dccca49ec4cfe08eb99fa911003be314dc6373f6aaf1285861724f17b5c3b | fonts-noto-extra 20201225-2 (Golden 26C) |
| NotoSerifDisplay-Bold.ttf | 8666c2488e681a31670f9fc0b5d59fa4f21f2a0664a76876fe49ebd832f673c7 | fonts-noto-extra 20201225-2 (Golden 26C) |
| NotoSerifDisplay-SemiBoldItalic.ttf | a526accf800873339a9568f16a30229a05070cb9a31825011c3819e99c98532a | fonts-noto-extra 20201225-2 (Golden 27A) |
| NotoSerifDisplay-Italic.ttf | 96ad3a5588b1d6e564589d236b8fa1839e8169a6b87a055340c36b87904e93e0 | fonts-noto-extra 20201225-2 (Golden 27C) |
| NotoSerifDisplay-MediumItalic.ttf | 862ef9d1adc931b504f5c35f39a7fe25ba25397f22f680ba3d07704a9664e12e | fonts-noto-extra 20201225-2 (Golden 28A) |
| NotoSerifDisplay-Regular.ttf | bcdc596729c24044e28c54815ecbe6004f83b10169a49a51160b22f59116249f | fonts-noto-extra 20201225-2 (Golden 30A) |
| Lato-Heavy.ttf | 4ce7ec20cd9c391b271b4149ad8cf5a71301d98965403f14fc5530d017146dbb | fonts-lato 2.015-1 (OFL) |
| inter-4.1/InterDisplay-Bold.otf | d7a7394984bbb3bc3c3e507a6618d34e006c94f27c7105d0ef4376667aeaf4ee | Inter 4.1 release (github.com/rsms/inter, Inter-4.1.zip extras/otf; Stage 54–67 library) |
| inter-4.1/InterDisplay-Medium.otf | 9a17712bbd6da13b7ce9beb056d19fe15648799a11d5c35f8086a1270a0d13b2 | Inter 4.1 release (github.com/rsms/inter, Inter-4.1.zip extras/otf; Stage 54–67 library) |
| inter-4.1/InterDisplay-Regular.otf | 35c1f7437dd6d63f4e60a49144df4b4e4edc190e13ffc1e54b86083747fe3acf | Inter 4.1 release (github.com/rsms/inter, Inter-4.1.zip extras/otf; Stage 54–67 library) |
| inter-4.1/InterDisplay-ExtraBold.otf | 0c69ed0a858246e986f4205947fdb631cf0e0eda00bee13e3665e0745d47786b | Inter 4.1 release (github.com/rsms/inter, Inter-4.1.zip extras/otf; Stages 73–76) |
| filmora/Baloo2-Bold.ttf | 31a2115ea92ea3ae2c5d3cec385be100fcf076c6507ff3ec60722ddfff884b91 | the creator's Filmora title 1_Art_Title_30 (Art 30), unmodified (OFL) |
| filmora/Montserrat-ExtraBoldItalic.ttf | 0336d05365d450e7baf8e336428daeb0571d63da843312d1703c96015c0afbec | the creator's Filmora title 1_Art_Title_27 (Art 27), unmodified (OFL) |
| filmora/RubikMonoOne-Regular.ttf | 09711b5ef181d57e357932e47f1dbd0aa0db66f0e6a8e1693ca96d849d9a298a | the creator's Filmora title 1_Art_Title_33 (Art 33), unmodified (OFL) |
| filmora/FugazOne-Regular.ttf | 14fd5becce8b0ae987e44b3f9fa9e3e6c87463e9585ac15db6c8271462068a62 | the creator's Filmora title 1_Clean_Title_Design_Title_14, unmodified (OFL) |
| filmora/Merriweather-BlackItalic.ttf | 1e0e3b15b0667c8e7eca1ee84d3a4b1d9791b47abe3b28d06e678a8c15a91482 | the creator's Filmora title 1_Basic_Font_Title_24, unmodified (OFL) |
| filmora/Koulen-Regular.ttf | 9d037a49fc1cbf0668502ba5f1951fdf7ab579e2d732d0c85173731827650dc8 | the creator's Filmora title 1_Old_Texture_Text, unmodified (OFL) |
| filmora/SourceHanSansCN-Bold.otf | 97e5eff6dd208ccb814726458c8c7ab4b59327c62b9ee8df3440e7e835209ab9 | the creator's Filmora title 1_1_Film_Frame_Title_03 (思源黑体 CN Bold), unmodified (Apache-2.0) |

`NotoSerif-SemiBoldItalic.ttf` and `InterDisplay-Regular.otf` are **not** proof fonts. They draw the reconstructed Chapter C title (`presets/scene-titles/`),
whose original script and font are lost (`FONT_UNKNOWN`); they are the closest installed files, not the original.

Stage10's effects run in the fx1x profile (docs/scene-titles.md).

NotoSansSymbols2-Regular.ttf draws the Mac key glyphs `⌘ ⌥ ⇧ ⌃` of the Smart Keycaps
(`docs/scene-keycaps.md`). It was recovered from the official Debian package
`fonts-noto-core_20201225-2_all.deb` (package sha256 97978d09b68445fcf85342b106cd2e812d7813e3d5626f9884a5f344c3a55973,
checked before and after extraction). The approved Stage13C script names this file by path only; its
bytes are proven against the original frames by `test_parity.py --keycaps13c`, not by the hash alone.

Added for the Stage 77–88 titles (`docs/scene-titles.md`):

| File | sha256 | Package |
|---|---|---|
| inter-4.1/InterDisplay-Black.otf | 84ca5a51b3303c01b48cdd271637d3d20c263e09d00ec0ff2a945f122492a4d0 | Inter 4.1 (also in title-fonts/ref-inter-display) |
| inter-4.1/Inter-Regular.otf | d4f2b9e148059a15f014cb0f0b8fea8cd11bfa447dd483bedf1b0adc0e2ba799 | Inter 4.1 (also in title-fonts/ref-inter) |
| inter-4.1/Inter-Medium.otf | 6c222ed2c3660524dd0c14fb745e00fee65c5361ab28f60fba6730bf4e648763 | Inter 4.1 (also in title-fonts/ref-inter) |
| NotoSansDisplay-Bold.ttf | 1640ba8acb852d9e00406e166d1fc0cedd62a4c20342fd92f1f6dbc7baa61de2 | fonts-noto-core 20201225-2 |
| noto-sans/NotoSans-Regular.ttf | 6b04c8dd65af6b73eb4279472ed1580b29102d6496a377340e80a40cdb3b22c9 | Noto Sans (OFL, `noto-sans/OFL.txt`), a newer build than the proofs' Debian 2.004 |
| dejavu/DejaVuSerif.ttf | 8deba7c78917fb06eafa38f73434b8f50f2b733cf4374bbf54be814699115dc4 | DejaVu Fonts 2.37 (Bitstream Vera licence, `dejavu/LICENSE.txt`); the proofs' Debian file is another build of the same outlines and draws the same frames |
| dejavu/DejaVuSerif-Bold.ttf | 8ffc6ac18d52250940d4cafddb415ed5ed63925b0f68c82e71bd6956eb2b0053 | DejaVu Fonts 2.37, as above |
| NotoSansDisplay-CondensedBlack.ttf | 62fd7c1bd61bbb211c6d6b9bd065044043319bdcd318aea93867265da08027b2 | fonts-noto-core 20201225-2 (googlefonts/noto-fonts 217e0ab6) |
| NotoSansDisplay-CondensedBlackItalic.ttf | 5613ee5a17c6296e214978082f13a35fd087f3c0c085cea693ed3e764c5699a6 | fonts-noto-extra 20201225-2 (googlefonts/noto-fonts 217e0ab6) |
| NotoSansDisplay-CondensedBold.ttf | 1f07421ff2325605e4b2e50fe0735bc74db03595a4bc3acafa2ee89e598510ab | fonts-noto-extra 20201225-2 |
| NotoSansDisplay-CondensedSemiBold.ttf | f910575c2f0dc5729486a277e18e22455e8966e48a6441b286c0f59dfb01730c | fonts-noto-extra 20201225-2 |
| NotoSansDisplay-ExtraCondensedBlack.ttf | ed4127baab97bc1d3bca4656f9edeb097a7f6cc1b1bc37a031122b1c7e101006 | fonts-noto-extra 20201225-2 (googlefonts/noto-fonts 217e0ab6) |
| NotoSerifDisplay-CondensedBlack.ttf | 0724766abdd17e54d8f8c02096594528528ac69854186380d7a4f6a5c23d24e9 | fonts-noto-core 20201225-2 (googlefonts/noto-fonts 7dca4ca5) |
| NotoSerifDisplay-Light.ttf | 3fa2add1cc11485f57e27f3a25929bfb0e613ad74b420298c331c99bf4c72336 | fonts-noto-core 20201225-2 |
| NotoSans-CondensedBlack.ttf | 9c4b0096bf6e7dd51afef8205da8fe6f20c398210443351c473a016b30b95d7f | fonts-noto-core 20201225-2 (googlefonts/noto-fonts c58682b2) |
| lato-google/Lato-Regular.ttf | d636e4683231f931eda222d588e944d082bfd3bdba02f928bee461c0f185b251 | Lato 2.015 (OFL, `lato-google/OFL-Lato.txt`), Google Fonts' build; the 96A/96B proofs used Debian fonts-lato 2.015-1 |
| lato-google/Lato-Black.ttf | 808c62839c62dbce7de689af7603666fc7f8b81e0df537d8a5212c87580d4337 | as above |
| source-sans-3/SourceSans3-VF.ttf | 042fe2cc0b933e328410d7acbd0aa6a1873dca5aef81875f4bc214b08825c7b9 | Source Sans 3 3.052 variable (OFL, `source-sans-3/OFL-SourceSans3.txt`); stands in for Cantarell-VF 0.303 in 102C, which could not be obtained |
| ponomar/Ponomar-Regular.ttf | 993e3b12863b26483630ba61c01b4501d4aae6948cd02b8d81e98a2be7678ac6 | Ponomar Unicode (SIL OFL 1.1, `ponomar/OFL.txt`) |

Not here on purpose: **Kogaion SC FR** (86A Vecernie). Its licence is personal use only and forbids
redistribution, so Dafin cannot ship it; the title uses it only if the user has installed the file.

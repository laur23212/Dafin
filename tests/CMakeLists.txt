# qt_standard_project_setup points Windows executables at the top build dir, which would share
# drift's staged effects/ — core-only in packaged builds — and the tests need the full set.
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}")

qt_add_executable(tst_mediaprobe tst_mediaprobe.cpp)
target_link_libraries(tst_mediaprobe PRIVATE Qt6::Test driftengine)
add_test(NAME MediaProbe COMMAND tst_mediaprobe)

qt_add_executable(tst_core tst_core.cpp)
target_include_directories(tst_core PRIVATE ../src)
target_link_libraries(tst_core PRIVATE Qt6::Test driftcore)
target_compile_definitions(tst_core PRIVATE DRIFT_TEST_DATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/data")
add_test(NAME Core COMMAND tst_core)

# Dafin: the rules that fit a text box around its text.
qt_add_executable(tst_textboxfit tst_textboxfit.cpp)
target_include_directories(tst_textboxfit PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(tst_textboxfit PRIVATE Qt6::Gui Qt6::Test)
add_test(NAME TextBoxFit COMMAND tst_textboxfit)

# Dafin: Filmora's text shapes (core/text/TextWarp.h): the warp maths, header only, no Skia.
qt_add_executable(tst_textwarp tst_textwarp.cpp)
target_include_directories(tst_textwarp PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(tst_textwarp PRIVATE Qt6::Gui Qt6::Test)
add_test(NAME TextWarp COMMAND tst_textwarp)

# Dafin: places that must notice a speed curve (audio tempo of a reversed ramp, beat-cache identity,
# tracker placement). Pure logic, no GPU, no decoder.
qt_add_executable(tst_speedcurveidentity tst_speedcurveidentity.cpp)
target_include_directories(tst_speedcurveidentity PRIVATE ../src)
target_link_libraries(tst_speedcurveidentity PRIVATE Qt6::Test driftcore)
add_test(NAME SpeedCurveIdentity COMMAND tst_speedcurveidentity)

# Dafin: planning behind the Beat markers and Auto ducking buttons.
qt_add_executable(tst_beatduck tst_beatduck.cpp)
target_include_directories(tst_beatduck PRIVATE ../src)
target_link_libraries(tst_beatduck PRIVATE Qt6::Test driftcore)
add_test(NAME BeatDuck COMMAND tst_beatduck)

# Dafin: AI › Smart short clips (segment scoring, sentence boundaries, reframe) and AI › Media
# auto-tagging (tag storage and the media bin search).
qt_add_executable(tst_aishorts tst_aishorts.cpp)
target_include_directories(tst_aishorts PRIVATE ../src)
target_link_libraries(tst_aishorts PRIVATE Qt6::Test driftcore)
add_test(NAME AiShorts COMMAND tst_aishorts)
# Dafin: Smart Shorts preview span through a clip's speed, speed curve and direction.
qt_add_executable(tst_shortspan tst_shortspan.cpp)
target_include_directories(tst_shortspan PRIVATE ../src)
target_link_libraries(tst_shortspan PRIVATE Qt6::Test driftcore)
add_test(NAME ShortSpan COMMAND tst_shortspan)
# Dafin: titles, stickers and pictures settle next to the video (TrackSettle).
qt_add_executable(tst_tracksettle tst_tracksettle.cpp)
target_include_directories(tst_tracksettle PRIVATE ../src)
target_link_libraries(tst_tracksettle PRIVATE Qt6::Test driftcore)
add_test(NAME TrackSettle COMMAND tst_tracksettle)
qt_add_executable(tst_snapsticky tst_snapsticky.cpp)
target_include_directories(tst_snapsticky PRIVATE ../src)
target_link_libraries(tst_snapsticky PRIVATE Qt6::Test driftcore)
add_test(NAME SnapSticky COMMAND tst_snapsticky)

# Dafin: look files, replaced looks and the Looks panel's thumbnail frame (no GPU).
qt_add_executable(tst_looks
    tst_looks.cpp
    ../src/app/color/LookThumbnailService.cpp
    ../src/ui/imageproviders/color/ColorImageProvider.cpp)
target_include_directories(tst_looks PRIVATE ../src)
target_link_libraries(tst_looks PRIVATE Qt6::Test Qt6::Quick Qt6::Concurrent driftengine)
add_test(NAME Looks COMMAND tst_looks)
set_tests_properties(Looks PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

# Dafin: workspaces, separate timelines in one project.
qt_add_executable(tst_workspaces tst_workspaces.cpp)
target_include_directories(tst_workspaces PRIVATE ../src)
target_link_libraries(tst_workspaces PRIVATE Qt6::Test driftcore)
add_test(NAME Workspaces COMMAND tst_workspaces)

# Dafin: media references a project holds, and the guarded cleanup of the downloads folder.
qt_add_executable(tst_mediareferences tst_mediareferences.cpp ../src/app/online/library/SessionFiles.cpp)
target_include_directories(tst_mediareferences PRIVATE ../src)
target_link_libraries(tst_mediareferences PRIVATE Qt6::Test driftcore)
add_test(NAME MediaReferences COMMAND tst_mediareferences)

qt_add_executable(tst_keyframeview
    tst_keyframeview.cpp
    ../src/app/editor/sessions/KeyframeCurves.cpp
    ../src/app/editor/sessions/KeyframeRows.cpp
    ../src/app/editor/sessions/KeyframeSelection.cpp
    ../src/app/editor/sessions/KeyframeTimeView.cpp)
target_include_directories(tst_keyframeview PRIVATE ../src)
target_link_libraries(tst_keyframeview PRIVATE Qt6::Test Qt6::Core driftcore)
add_test(NAME KeyframeView COMMAND tst_keyframeview)

qt_add_executable(tst_polylinedraft
    tst_polylinedraft.cpp
    ../src/app/editor/sessions/PolylineDraft.cpp)
target_include_directories(tst_polylinedraft PRIVATE ../src)
target_link_libraries(tst_polylinedraft PRIVATE Qt6::Test Qt6::Core)
add_test(NAME PolylineDraft COMMAND tst_polylinedraft)

# Dafin: GPU encoder -> CPU fallback decisions (pure logic, no GPU needed).
qt_add_executable(tst_hwencodefallback
    tst_hwencodefallback.cpp
    ../src/engine/encode/export/HwEncodeFallback.cpp)
target_include_directories(tst_hwencodefallback PRIVATE ../src)
target_link_libraries(tst_hwencodefallback PRIVATE Qt6::Test Qt6::Core)
add_test(NAME HwEncodeFallback COMMAND tst_hwencodefallback)

# Dafin: NVENC export's in-flight frames when a CUDA copy fails (pure logic, simulated GPU).
qt_add_executable(tst_nv12exportqueue
    tst_nv12exportqueue.cpp
    ../src/engine/encode/export/Nv12ExportQueue.cpp)
target_include_directories(tst_nv12exportqueue PRIVATE ../src)
target_link_libraries(tst_nv12exportqueue PRIVATE Qt6::Test Qt6::Core)
add_test(NAME Nv12ExportQueue COMMAND tst_nv12exportqueue)

# Dafin: route counters and GPU identity classification (pure logic).
qt_add_executable(tst_routestats
    tst_routestats.cpp
    ../src/engine/diagnostics/RouteStats.cpp)
target_include_directories(tst_routestats PRIVATE ../src)
target_link_libraries(tst_routestats PRIVATE Qt6::Test Qt6::Core)
add_test(NAME RouteStats COMMAND tst_routestats)

# Dafin: `dafin --bench` statistics, go/stop rules and phase timers (pure logic, C1).
qt_add_executable(tst_benchstats
    tst_benchstats.cpp
    ../src/engine/diagnostics/BenchStats.cpp
    ../src/engine/diagnostics/BenchPhases.cpp)
target_include_directories(tst_benchstats PRIVATE ../src)
target_link_libraries(tst_benchstats PRIVATE Qt6::Test Qt6::Core)
add_test(NAME BenchStats COMMAND tst_benchstats)
# Dafin: the AI chat window's saved conversations (pure QtCore, temporary folder).
qt_add_executable(tst_chatstore
    tst_chatstore.cpp
    ../src/app/assistant/ChatStore.cpp)
target_include_directories(tst_chatstore PRIVATE ../src)
target_link_libraries(tst_chatstore PRIVATE Qt6::Test Qt6::Core)
add_test(NAME ChatStore COMMAND tst_chatstore)
# Dafin: which outside assistants count as connected to Agent access (pure logic, clock passed in).
qt_add_executable(tst_agentpresence
    tst_agentpresence.cpp
    ../src/app/mcp/AgentPresence.cpp)
target_include_directories(tst_agentpresence PRIVATE ../src)
target_link_libraries(tst_agentpresence PRIVATE Qt6::Test Qt6::Core)
add_test(NAME AgentPresence COMMAND tst_agentpresence)
# Dafin: CUDA <-> GL interop error handling with a simulated driver (no GPU).
qt_add_executable(tst_cudaglinterop
    tst_cudaglinterop.cpp
    ../src/engine/gpu/CudaGlInterop.cpp)
target_include_directories(tst_cudaglinterop PRIVATE ../src)
target_link_libraries(tst_cudaglinterop PRIVATE Qt6::Test Qt6::Core)
add_test(NAME CudaGlInterop COMMAND tst_cudaglinterop)

# Dafin: what a GL fence answer means for slot reuse (scripted waits, no GL).
qt_add_executable(tst_gpufencegate tst_gpufencegate.cpp)
target_include_directories(tst_gpufencegate PRIVATE ../src)
target_link_libraries(tst_gpufencegate PRIVATE Qt6::Test Qt6::Core)
add_test(NAME GpuFenceGate COMMAND tst_gpufencegate)

# Dafin: a package pass must not sample the buffer it draws into, plus the inventory of every
# shipped package that gates turning the warning into an error.
qt_add_executable(tst_gpupackagealias
    tst_gpupackagealias.cpp
    ../src/engine/packages/GpuPackageParse.cpp
    ../src/core/base/ConfinedPath.cpp)
target_include_directories(tst_gpupackagealias PRIVATE ../src)
target_compile_definitions(tst_gpupackagealias PRIVATE DAFIN_SOURCE_DIR="${CMAKE_SOURCE_DIR}")
target_link_libraries(tst_gpupackagealias PRIVATE Qt6::Test Qt6::Core Qt6::Gui)
add_test(NAME GpuPackageAlias COMMAND tst_gpupackagealias)

qt_add_executable(tst_trackeroverlay tst_trackeroverlay.cpp)
target_include_directories(tst_trackeroverlay PRIVATE ../src)
target_link_libraries(tst_trackeroverlay PRIVATE Qt6::Test Qt6::Core Qt6::Gui)
add_test(NAME TrackerOverlay COMMAND tst_trackeroverlay)

# Qt-free: the graph editor's maths (exact easing, speed graph, snapping, multi-select, time remap).
add_executable(tst_curvegraph tst_curvegraph.cpp ../src/core/animation/CurveGraph.cpp)
target_include_directories(tst_curvegraph PRIVATE ../src)
target_compile_features(tst_curvegraph PRIVATE cxx_std_20)
add_test(NAME CurveGraph COMMAND tst_curvegraph)

qt_add_executable(tst_curveedit
    tst_curveedit.cpp
    ../src/ui/color/CurveEdit.cpp)
target_include_directories(tst_curveedit PRIVATE ../src)
target_link_libraries(tst_curveedit PRIVATE Qt6::Test Qt6::Core driftengine)
add_test(NAME CurveEdit COMMAND tst_curveedit)

qt_add_executable(tst_colorwheel tst_colorwheel.cpp)
target_include_directories(tst_colorwheel PRIVATE ../src)
target_link_libraries(tst_colorwheel PRIVATE Qt6::Test Qt6::Core Qt6::Gui)
add_test(NAME ColorWheel COMMAND tst_colorwheel)

# Dafin: the Color Warper's maths and its text (shared with GIMPCraft).
qt_add_executable(tst_colorwarp tst_colorwarp.cpp)
target_include_directories(tst_colorwarp PRIVATE ../src)
target_link_libraries(tst_colorwarp PRIVATE Qt6::Test Qt6::Core driftcore)
add_test(NAME ColorWarp COMMAND tst_colorwarp)

# Dafin: HDR10/HLG export maths, converter, half-float LUT bake and real encoded files.
qt_add_executable(tst_hdrexport tst_hdrexport.cpp)
target_include_directories(tst_hdrexport PRIVATE ../src)
target_link_libraries(tst_hdrexport PRIVATE Qt6::Test Qt6::Core Qt6::Gui driftengine)
add_test(NAME HdrExport COMMAND tst_hdrexport)
# CPU (swscale) and GPU (NV12 shader) pick the same YUV->RGB matrix and range for tagged SDR frames.
qt_add_executable(tst_yuvmatrix tst_yuvmatrix.cpp)
target_include_directories(tst_yuvmatrix PRIVATE ../src)
target_link_libraries(tst_yuvmatrix PRIVATE Qt6::Test Qt6::Core FFmpeg::FFmpeg)
add_test(NAME YuvMatrix COMMAND tst_yuvmatrix)

qt_add_executable(tst_pdfsource tst_pdfsource.cpp)
target_include_directories(tst_pdfsource PRIVATE ../src)
target_link_libraries(tst_pdfsource PRIVATE Qt6::Test driftcore)
add_test(NAME PdfSource COMMAND tst_pdfsource)

qt_add_executable(tst_editorstate
    tst_editorstate.cpp
    # Compiled here rather than in driftapp: they read the DRIFT_VERSION/endpoint defines, which
    # the app sets to release values and this test pins to its own, or they carry QML_ELEMENT.
    ../src/app/online/addons/AddonManager.cpp
    ../src/app/mcp/protocol/McpProtocol.cpp
    ../src/ui/theme/ThemeManager.cpp
    ../src/app/online/marketplace/MarketSourceBrowser.cpp
    ../src/app/online/marketplace/MarketTransport.cpp
    ../src/app/online/market/MarketIdentity.cpp
    # Dafin: the Titles tab's card renderer (image://textstyle), which the app compiles itself.
    ../src/ui/imageproviders/TextStylePreviewImageProvider.cpp
    # Dafin: the export queue and its editor hookup, which the test drives for a queued render timeline.
    ../src/app/editor/export/ExportQueue.cpp
    ../src/app/editor/export/ExportQueueEditor.cpp
    ../src/app/platform/OsNotifier.cpp
)
target_include_directories(tst_editorstate PRIVATE ../src)
# driftapp holds the multicam provider too, not just the store: the id QML addresses a tile by is
# parsed there. Costs a Qt6::Quick link, but needs no QML engine — requestImage is called directly.
target_link_libraries(tst_editorstate PRIVATE Qt6::Test Qt6::Gui Qt6::Quick Qt6::Multimedia Qt6::Concurrent Qt6::Network driftapp driftcore driftengine)
target_compile_definitions(tst_editorstate PRIVATE
    DRIFT_TEST_DENOISE_MODEL_DIR="${CMAKE_SOURCE_DIR}/models/deepfilternet3"
    DRIFT_VERSION="${PROJECT_VERSION}")
if(DRIFT_WITH_SKIA)
    target_compile_definitions(tst_editorstate PRIVATE DRIFT_WITH_SKIA)
endif()
# Dafin: past MSVC's default limit of sections per object file since the speech engines.
if(MSVC)
    target_compile_options(tst_editorstate PRIVATE /bigobj)
endif()
add_test(NAME EditorState COMMAND tst_editorstate)
drift_copy_effects(tst_editorstate)
drift_copy_audio_effects(tst_editorstate)
drift_copy_transitions(tst_editorstate)

qt_add_executable(tst_playback
    tst_playback.cpp
    ../src/playback/PlaybackClock.cpp
    ../src/playback/AudioOutputChannel.cpp
)
target_include_directories(tst_playback PRIVATE ../src)
target_link_libraries(tst_playback PRIVATE Qt6::Test Qt6::Multimedia driftcore)
add_test(NAME Playback COMMAND tst_playback)

qt_add_executable(tst_layoutstore tst_layoutstore.cpp ../src/app/editor/LayoutStore.cpp)
target_include_directories(tst_layoutstore PRIVATE ../src)
# Qt6::Gui for QScreen: restoring a window means checking it against the displays
# that are actually attached now.
target_link_libraries(tst_layoutstore PRIVATE Qt6::Test Qt6::Gui)
add_test(NAME LayoutStore COMMAND tst_layoutstore)
# Screen-dependent assertions, and saveWindowState deliberately drops the window
# position under Wayland (the compositor owns it there). Pin the platform so the
# test means the same thing on a dev machine as it does headless in CI.
set_tests_properties(LayoutStore PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

# Dafin: favorites and user groups of the asset tabs and the font list.
qt_add_executable(tst_assetgroups tst_assetgroups.cpp ../src/app/editor/AssetGroupStore.cpp)
target_include_directories(tst_assetgroups PRIVATE ../src)
target_link_libraries(tst_assetgroups PRIVATE Qt6::Test Qt6::Core)
add_test(NAME AssetGroups COMMAND tst_assetgroups)

# Dafin: Titles panel categories and search tags (presets/title-index.json) and the search ranking.
qt_add_executable(tst_titleindex tst_titleindex.cpp ../src/core/text/TitleIndex.cpp)
target_include_directories(tst_titleindex PRIVATE ../src)
target_compile_definitions(tst_titleindex PRIVATE DAFIN_TITLE_INDEX_NO_RESOURCE
    DAFIN_SOURCE_DIR="${CMAKE_SOURCE_DIR}")
target_link_libraries(tst_titleindex PRIVATE Qt6::Test Qt6::Core)
add_test(NAME TitleIndex COMMAND tst_titleindex)

# Dafin: timing of the library cards' hover previews (CardFramePlayer). Pure logic.
qt_add_executable(tst_cardplayback tst_cardplayback.cpp)
target_include_directories(tst_cardplayback PRIVATE ../src)
target_link_libraries(tst_cardplayback PRIVATE Qt6::Test Qt6::Core)
add_test(NAME CardPlayback COMMAND tst_cardplayback)

qt_add_executable(tst_projectsafety tst_projectsafety.cpp ../src/app/editor/ProjectSafety.cpp)
target_include_directories(tst_projectsafety PRIVATE ../src)
target_link_libraries(tst_projectsafety PRIVATE Qt6::Test Qt6::Core)
add_test(NAME ProjectSafety COMMAND tst_projectsafety)

qt_add_executable(tst_diagnosticslog tst_diagnosticslog.cpp ../src/app/platform/DiagnosticsLog.cpp)
target_include_directories(tst_diagnosticslog PRIVATE ../src)
target_link_libraries(tst_diagnosticslog PRIVATE Qt6::Test Qt6::Core Qt6::Gui driftcore)
add_test(NAME DiagnosticsLog COMMAND tst_diagnosticslog)

qt_add_executable(tst_updateasset tst_updateasset.cpp ../src/app/online/updates/UpdateAsset.cpp
    ../src/app/online/updates/UpdateSafety.cpp)
target_include_directories(tst_updateasset PRIVATE ../src)
target_link_libraries(tst_updateasset PRIVATE Qt6::Test)
target_compile_definitions(tst_updateasset PRIVATE DAFIN_SOURCE_DIR="${CMAKE_SOURCE_DIR}")
add_test(NAME UpdateAsset COMMAND tst_updateasset)

qt_add_executable(tst_uifont tst_uifont.cpp)
target_link_libraries(tst_uifont PRIVATE Qt6::Test Qt6::Gui)
target_compile_definitions(tst_uifont PRIVATE
    DRIFT_TEST_UI_FONT_DIR="${CMAKE_SOURCE_DIR}/resources/fonts")
add_test(NAME UiFont COMMAND tst_uifont)
# Font matching only, no window: offscreen keeps the result the same on a dev machine as in CI.
set_tests_properties(UiFont PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

qt_add_executable(tst_addonpackage tst_addonpackage.cpp)
target_include_directories(tst_addonpackage PRIVATE ../src)
target_link_libraries(tst_addonpackage PRIVATE Qt6::Test driftengine)
target_compile_definitions(tst_addonpackage PRIVATE
    DRIFT_TEST_DATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/data")
add_test(NAME AddonPackage COMMAND tst_addonpackage)

# Dafin: the 43 exact reference fonts (title-fonts/ref-*): hashes, weights, Romanian letters.
qt_add_executable(tst_referencefonts tst_referencefonts.cpp)
target_include_directories(tst_referencefonts PRIVATE ../src)
target_link_libraries(tst_referencefonts PRIVATE Qt6::Test Qt6::Gui driftengine)
target_compile_definitions(tst_referencefonts PRIVATE
    DRIFT_TEST_DATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/data")
add_test(NAME ReferenceFonts COMMAND tst_referencefonts)
set_tests_properties(ReferenceFonts PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

qt_add_executable(tst_addoncatalog
    tst_addoncatalog.cpp
    ../src/app/online/addons/AddonCatalog.cpp
)
target_include_directories(tst_addoncatalog PRIVATE ../src)
target_link_libraries(tst_addoncatalog PRIVATE Qt6::Test Qt6::Core)
add_test(NAME AddonCatalog COMMAND tst_addoncatalog)

qt_add_executable(tst_marketidentity
    tst_marketidentity.cpp
    ../src/app/online/market/MarketIdentity.cpp
)
target_include_directories(tst_marketidentity PRIVATE ../src)
target_link_libraries(tst_marketidentity PRIVATE Qt6::Test Qt6::Core)
target_compile_definitions(tst_marketidentity PRIVATE
    DRIFT_MARKET_API_URL=""
    # Valid hex on purpose: it is the shape that used to be silently decoded.
    DRIFT_MARKET_CLIENT_KEY="0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef"
    DRIFT_VERSION="0")
add_test(NAME MarketIdentity COMMAND tst_marketidentity)

qt_add_executable(tst_marketplace
    tst_marketplace.cpp
    ../src/app/online/market/MarketIdentity.cpp
    ../src/app/online/marketplace/MarketTransport.cpp
    ../src/app/online/marketplace/MarketplaceManifest.cpp
    ../src/app/online/marketplace/MarketSourceBrowser.cpp
    ../src/app/online/marketplace/MarketInstall.cpp
    ../src/app/online/marketplace/StockInstaller.cpp
    ../src/app/online/marketplace/CommunityInstaller.cpp
    ../src/app/online/marketplace/MarketInstallRouter.cpp
    ../src/app/online/assets/DriftAssetStore.cpp
    ../src/app/online/assets/SfxLibrary.cpp
    ../src/app/online/downloads/DownloadCenter.cpp
)
target_include_directories(tst_marketplace PRIVATE ../src)
target_link_libraries(tst_marketplace PRIVATE Qt6::Test Qt6::Core Qt6::Network Qt6::Qml)
target_compile_definitions(tst_marketplace PRIVATE
    DRIFT_MARKET_API_URL=""
    DRIFT_MARKET_CLIENT_KEY="0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef"
    DRIFT_VERSION="0")
qt_add_resources(tst_marketplace "marketplace_default"
    PREFIX "/"
    BASE ../resources
    FILES ../resources/marketplace/default-manifest.json
)
add_test(NAME Marketplace COMMAND tst_marketplace)

qt_add_executable(tst_downloads
    tst_downloads.cpp
    ../src/app/online/downloads/DownloadCenter.cpp
)
target_include_directories(tst_downloads PRIVATE ../src)
target_link_libraries(tst_downloads PRIVATE Qt6::Test Qt6::Core)
add_test(NAME Downloads COMMAND tst_downloads)

# Dafin: what a job reports when cancel and success race (JobRegistry alone, no GUI, no models).
qt_add_executable(tst_jobregistry
    tst_jobregistry.cpp
    ../src/app/jobs/JobRegistry.cpp
)
target_include_directories(tst_jobregistry PRIVATE ../src)
target_link_libraries(tst_jobregistry PRIVATE Qt6::Test Qt6::Core)
add_test(NAME JobRegistry COMMAND tst_jobregistry)

# Dafin: a cloud call told to stop while it waits out a rate limit sends no retry (local sockets).
qt_add_executable(tst_cloudcancel
    tst_cloudcancel.cpp
    ../src/app/online/CloudProviders.cpp
)
target_include_directories(tst_cloudcancel PRIVATE ../src)
target_link_libraries(tst_cloudcancel PRIVATE Qt6::Test Qt6::Core Qt6::Network Qt6::Concurrent driftcore)
add_test(NAME CloudCancel COMMAND tst_cloudcancel)

qt_add_executable(tst_projectbundle tst_projectbundle.cpp)
target_include_directories(tst_projectbundle PRIVATE ../src)
# zstd directly: the test forges a manifest to exercise the format version gate.
target_link_libraries(tst_projectbundle PRIVATE Qt6::Test driftengine ${DRIFT_ZSTD_TARGET})
add_test(NAME ProjectBundle COMMAND tst_projectbundle)

# Dafin: ZIP archives as project containers. tst_zipstore is plain C++ (no Qt): reading, zip64,
# safe rewrite, and the crash matrix that proves an interrupted append is always rolled back.
add_executable(tst_zipstore tst_zipstore.cpp ../src/core/base/zip/ZipStore.cpp)
target_include_directories(tst_zipstore PRIVATE ../src)
target_link_libraries(tst_zipstore PRIVATE ZLIB::ZLIB)
add_test(NAME ZipStore COMMAND tst_zipstore)

qt_add_executable(tst_zipproject tst_zipproject.cpp)
target_include_directories(tst_zipproject PRIVATE ../src)
target_link_libraries(tst_zipproject PRIVATE Qt6::Test driftengine ZLIB::ZLIB)
add_test(NAME ZipProject COMMAND tst_zipproject)

# Dafin's AI › Vocal remover: the streaming separation and the editor side (Vocals only / Both,
# one undo step) with a stand-in model, so the 304 MB HTDemucs download is not needed. Built like
# tst_editorstate, which also drives a real AppController.
qt_add_executable(tst_vocalremover
    tst_vocalremover.cpp
    ../src/app/online/addons/AddonManager.cpp
    ../src/app/mcp/protocol/McpProtocol.cpp
    ../src/ui/theme/ThemeManager.cpp
    ../src/app/online/marketplace/MarketSourceBrowser.cpp
    ../src/app/online/marketplace/MarketTransport.cpp
    ../src/app/online/market/MarketIdentity.cpp
    ../src/ui/imageproviders/TextStylePreviewImageProvider.cpp
)
target_include_directories(tst_vocalremover PRIVATE ../src)
target_link_libraries(tst_vocalremover PRIVATE Qt6::Test Qt6::Gui Qt6::Quick Qt6::Multimedia Qt6::Concurrent Qt6::Network driftapp driftcore driftengine)
target_compile_definitions(tst_vocalremover PRIVATE DRIFT_VERSION="${PROJECT_VERSION}")
add_test(NAME VocalRemover COMMAND tst_vocalremover)
set_tests_properties(VocalRemover PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

# AI › Improve accent: cutting, timing and voice matching on synthetic speech, and the editor side
# (one clip, a track, words, restore, one undo step) with a stand-in for audio.cpp's program, so no
# model is needed. Built like tst_vocalremover.
qt_add_executable(tst_accent
    tst_accent.cpp
    ../src/app/online/addons/AddonManager.cpp
    ../src/app/mcp/protocol/McpProtocol.cpp
    ../src/ui/theme/ThemeManager.cpp
    ../src/app/online/marketplace/MarketSourceBrowser.cpp
    ../src/app/online/marketplace/MarketTransport.cpp
    ../src/app/online/market/MarketIdentity.cpp
    ../src/ui/imageproviders/TextStylePreviewImageProvider.cpp
)
target_include_directories(tst_accent PRIVATE ../src)
target_link_libraries(tst_accent PRIVATE Qt6::Test Qt6::Gui Qt6::Quick Qt6::Multimedia Qt6::Concurrent Qt6::Network driftapp driftcore driftengine)
target_compile_definitions(tst_accent PRIVATE DRIFT_VERSION="${PROJECT_VERSION}")
add_test(NAME Accent COMMAND tst_accent)
set_tests_properties(Accent PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

# Dafin's FFmpeg audio tools (loudnorm, afftdn, silencedetect) on synthetic audio.
qt_add_executable(tst_audiotools tst_audiotools.cpp)
target_include_directories(tst_audiotools PRIVATE ../src)
target_link_libraries(tst_audiotools PRIVATE Qt6::Test driftengine)
add_test(NAME AudioTools COMMAND tst_audiotools)

qt_add_executable(tst_engine
    tst_engine.cpp
    # Diagnostics live in the playback layer but are engine-shaped: a collector plus a
    # plain-text rendering, exactly like DebugReport, and tested alongside it.
    ../src/playback/stats/PlaybackStats.cpp
    ../src/playback/stats/PlaybackDiagnostics.cpp
)
target_include_directories(tst_engine PRIVATE ../src)
target_link_libraries(tst_engine PRIVATE Qt6::Test Qt6::Gui Qt6::OpenGL driftengine driftcore)
if(MSVC)
    target_compile_options(tst_engine PRIVATE /bigobj)
endif()
target_compile_definitions(tst_engine PRIVATE
    DRIFT_TEST_EFFECTS_DIR="${CMAKE_SOURCE_DIR}/effects"
    # Beauty / makeup packages live in the effects.core addon (drift-addons staging), not the
    # bundled VideoEd/effects tree. Optional so a checkout without the sibling repo still builds.
    DRIFT_TEST_ADDON_EFFECTS_DIR="${CMAKE_SOURCE_DIR}/../drift-addons/staging/effects-core/effects"
    DRIFT_TEST_TRANSITIONS_DIR="${CMAKE_SOURCE_DIR}/transitions"
    DRIFT_TEST_FONTS_DIR="${CMAKE_SOURCE_DIR}/fonts"
    DRIFT_TEST_EMOJI_FONT_DIR="${CMAKE_SOURCE_DIR}/emoji-fonts"
    DRIFT_TEST_AUDIO_EFFECTS_DIR="${CMAKE_SOURCE_DIR}/audio-effects"
    DRIFT_TEST_LOOKS_DIR="${CMAKE_SOURCE_DIR}/looks"
    DRIFT_TEST_DATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/data"
    # Not committed (models/ is gitignored). The denoise tests skip when it is absent so a
    # checkout without the model still passes.
    DRIFT_TEST_DENOISE_MODEL_DIR="${CMAKE_SOURCE_DIR}/models/deepfilternet3"
    # Staged by drift-addons/recipes/fetch-*.py; the model tests skip when absent.
    DRIFT_TEST_VAD_MODEL_DIR="${CMAKE_SOURCE_DIR}/../drift-addons/staging/silero-vad/models/silero-vad"
)
if(DRIFT_WITH_SKIA)
    target_compile_definitions(tst_engine PRIVATE DRIFT_WITH_SKIA)
endif()
add_test(NAME Engine COMMAND tst_engine)
drift_copy_effects(tst_engine)
drift_copy_transitions(tst_engine)

# Dafin: alpha-correct GPU compositing (blend over transparent, crossfade, fallback, Skia edges).
qt_add_executable(tst_alphacomposite tst_alphacomposite.cpp)
target_include_directories(tst_alphacomposite PRIVATE ../src)
target_link_libraries(tst_alphacomposite PRIVATE Qt6::Test Qt6::Gui Qt6::OpenGL driftengine driftcore)
target_compile_definitions(tst_alphacomposite PRIVATE
    DRIFT_TEST_TRANSITIONS_DIR="${CMAKE_SOURCE_DIR}/transitions")
if(DRIFT_WITH_SKIA)
    target_link_libraries(tst_alphacomposite PRIVATE Skia::Skia)
    target_compile_definitions(tst_alphacomposite PRIVATE DRIFT_WITH_SKIA)
endif()
add_test(NAME AlphaComposite COMMAND tst_alphacomposite)
drift_copy_transitions(tst_alphacomposite)

# Dafin: the editable texts of Scene Titles (fields per scene, key tokens, caret index); no Skia.
qt_add_executable(tst_scenetextslots tst_scenetextslots.cpp)
target_include_directories(tst_scenetextslots PRIVATE ../src)
target_link_libraries(tst_scenetextslots PRIVATE Qt6::Test driftcore)
target_compile_definitions(tst_scenetextslots PRIVATE DAFIN_SOURCE_DIR="${CMAKE_SOURCE_DIR}")
add_test(NAME SceneTextSlots COMMAND tst_scenetextslots)

# Dafin: the Google Drive style sync (Settings > Style), against a fake Drive in the test itself.
qt_add_executable(tst_style_sync tst_style_sync.cpp
    ../src/app/style/StyleProfile.cpp
    ../src/app/style/StyleStore.cpp
    ../src/app/style/StyleSyncPlan.cpp
    ../src/app/style/StyleDriveClient.cpp
)
target_include_directories(tst_style_sync PRIVATE ../src)
target_link_libraries(tst_style_sync PRIVATE Qt6::Test Qt6::Network driftcore)
# Lets the client's endpoints be pointed at the fake (compiled only into this test).
set_source_files_properties(../src/app/style/StyleDriveClient.cpp PROPERTIES COMPILE_DEFINITIONS DAFIN_STYLE_DRIVE_TESTING)
add_test(NAME StyleSync COMMAND tst_style_sync)

if(DRIFT_WITH_SKIA)
    qt_add_executable(tst_skia tst_skia.cpp)
    target_include_directories(tst_skia PRIVATE ../src)
    # Skia::Skia directly: the test's painters draw with SkCanvas themselves.
    target_link_libraries(tst_skia PRIVATE Qt6::Test Qt6::Gui Qt6::OpenGL driftengine Skia::Skia)
    target_compile_definitions(tst_skia PRIVATE
        DRIFT_TEST_FONTS_DIR="${CMAKE_SOURCE_DIR}/fonts"
        DRIFT_TEST_EMOJI_FONT_DIR="${CMAKE_SOURCE_DIR}/emoji-fonts")
    add_test(NAME Skia COMMAND tst_skia)

    qt_add_executable(tst_vector tst_vector.cpp)
    target_include_directories(tst_vector PRIVATE ../src)
    target_link_libraries(tst_vector PRIVATE Qt6::Test Qt6::Gui Qt6::OpenGL driftengine driftcore)
    target_compile_definitions(tst_vector PRIVATE DRIFT_TEST_DATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/data")
    add_test(NAME Vector COMMAND tst_vector)

    # Dafin: Scene Titles, loader and native renderer against tools/scene-ref (headless, CPU raster).
    qt_add_executable(tst_scenetitle tst_scenetitle.cpp)
    target_include_directories(tst_scenetitle PRIVATE ../src)
    target_link_libraries(tst_scenetitle PRIVATE Qt6::Test Qt6::Gui driftengine driftcore)
    target_compile_definitions(tst_scenetitle PRIVATE DRIFT_TEST_DATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/data"
        DAFIN_SOURCE_DIR="${CMAKE_SOURCE_DIR}")
    add_test(NAME SceneTitle COMMAND tst_scenetitle)

    # Dafin: the Python reference of Scene Titles and Smart Keycaps (docs/scene-keycaps.md). Headless; it only
    # needs numpy, Pillow and OpenCV, so it is registered only where this Python has them.
    find_program(DAFIN_SCENE_PYTHON NAMES python3 python)
    if(DAFIN_SCENE_PYTHON)
        execute_process(COMMAND "${DAFIN_SCENE_PYTHON}" -I -c "import numpy, PIL, cv2"
            RESULT_VARIABLE _dafin_scene_py_rc OUTPUT_QUIET ERROR_QUIET)
        if(_dafin_scene_py_rc EQUAL 0)
            add_test(NAME SceneRefPython
                COMMAND "${DAFIN_SCENE_PYTHON}" -I "${CMAKE_SOURCE_DIR}/tools/scene-ref/test_scene_ref.py")
            add_test(NAME SmartKeycapsPython
                COMMAND "${DAFIN_SCENE_PYTHON}" -I "${CMAKE_SOURCE_DIR}/tools/scene-ref/test_keycaps.py")
        else()
            message(STATUS "Dafin: numpy/Pillow/OpenCV not found for ${DAFIN_SCENE_PYTHON}; scene-ref Python tests not registered")
        endif()
    endif()
endif()

qt_add_executable(tst_mcp
    tst_mcp.cpp
    ../src/app/online/fonts/GoogleFonts.cpp
    ../src/app/mcp/protocol/McpSession.cpp
    ../src/app/platform/RunningInstances.cpp
    ../src/app/platform/StaleMouseGuard.cpp
    ../src/app/mcp/tools/McpCatalog.cpp
    ../src/app/mcp/protocol/McpProtocol.cpp
    ../src/app/mcp/transport/McpHttp.cpp
    ../src/ui/imageproviders/segment/SegmentImageStore.cpp
    ../src/playback/preview/ClipPreviewImageStore.cpp
    ../src/ui/imageproviders/multicam/MulticamImageStore.cpp
    ../src/app/editor/AppController.cpp
    ../src/app/editor/appcontroller/AppControllerClipModel.cpp
    ../src/app/editor/appcontroller/AppControllerInternal.cpp
    ../src/app/editor/appcontroller/AppControllerTimeline.cpp
    ../src/app/editor/appcontroller/AppControllerSubtitleMulticam.cpp
    ../src/app/editor/appcontroller/AppControllerAdjustments.cpp
    ../src/app/editor/appcontroller/AppControllerScene3d.cpp
    ../src/app/editor/appcontroller/AppControllerClipProps.cpp
    ../src/app/editor/appcontroller/AppControllerComposite.cpp
    ../src/app/editor/appcontroller/AppControllerVector.cpp
    ../src/app/editor/appcontroller/AppControllerKeyframes.cpp
    ../src/app/editor/appcontroller/AppControllerEffects.cpp
    ../src/app/editor/appcontroller/AppControllerTracks.cpp
    ../src/app/editor/AssetGroupStore.cpp
    ../src/app/editor/appcontroller/AppControllerProject.cpp
    ../src/app/editor/appcontroller/AppControllerTextLayers.cpp
    ../src/app/editor/appcontroller/AppControllerDafin.cpp
    ../src/app/editor/appcontroller/AppControllerScene.cpp
    ../src/app/editor/appcontroller/AppControllerSplitScreen.cpp
    ../src/app/editor/appcontroller/AppControllerSpeed.cpp
    ../src/app/editor/appcontroller/AppControllerBeatsDucking.cpp
    ../src/app/editor/appcontroller/AppControllerPresetPreview.cpp
    ../src/app/editor/appcontroller/AppControllerTemplates.cpp
    ../src/app/mcp/McpController.cpp
    ../src/app/mcp/AgentPresence.cpp
    ../src/app/mcp/McpSafety.cpp
    ../src/app/mcp/ChatGptConnector.cpp
    ../src/app/assistant/ModelCatalog.cpp
    ../src/app/assistant/AssistantController.cpp
    ../src/app/assistant/ChatStore.cpp
    ../src/app/assistant/LocalLlm.cpp
    ../src/app/assistant/LlmProtocol.cpp
    ../src/app/assistant/LlmTransport.cpp
    ../src/app/mcp/AgentImageLog.cpp
    ../src/app/editor/PreferencesController.cpp
    ../src/app/GraphicsApiChoice.cpp
    ../src/app/editor/ProjectFileController.cpp
    ../src/app/platform/DiagnosticsLog.cpp
    ../src/app/editor/ProjectSafety.cpp
    ../src/app/editor/ProjectScanner.cpp
    ../src/app/bin/AssetPreviewController.cpp
    ../src/app/editor/sessions/SpeedCurveController.cpp
    ../src/app/editor/sessions/CurveEditorController.cpp
    ../src/app/editor/sessions/KeyframeController.cpp
    ../src/app/editor/sessions/KeyframeCurves.cpp
    ../src/app/editor/sessions/KeyframeCurvesModel.cpp
    ../src/app/editor/sessions/KeyframeRows.cpp
    ../src/app/editor/sessions/KeyframeRowsModel.cpp
    ../src/app/editor/sessions/KeyframeSelection.cpp
    ../src/app/editor/sessions/KeyframeTimeView.cpp
    ../src/app/editor/sessions/MaskEditSession.cpp
    ../src/app/editor/sessions/MaskStackModel.cpp
    ../src/app/editor/sessions/MaskingController.cpp
    ../src/app/editor/sessions/SubtitleController.cpp
    ../src/app/editor/sessions/MogrtTitleController.cpp
    ../src/app/editor/sessions/WorkspaceController.cpp
    ../src/app/editor/sessions/MotionGraphicsController.cpp
    ../src/app/online/library/MogrtInfo.cpp
    ../src/app/online/library/MogrtRenderer.cpp
    ../src/app/editor/sessions/SubtitleCueModel.cpp
    ../src/app/editor/sessions/SubtitleCueFilterModel.cpp
    ../src/app/jobs/vision/SegmentationController.cpp
    ../src/app/jobs/vision/SceneDetectController.cpp
    ../src/app/jobs/vision/DepthController.cpp
    ../src/app/jobs/audio/DenoiseController.cpp
    ../src/app/jobs/audio/AudioAlignController.cpp
    ../src/app/jobs/ai/AiToolsController.cpp
    ../src/app/jobs/ai/ShortClipsController.cpp
    ../src/app/jobs/ai/MediaTaggingController.cpp
    ../src/app/jobs/audio/AudioToolsController.cpp
    ../src/app/jobs/ai/VocalRemoverController.cpp
    ../src/app/jobs/audio/AccentController.cpp
    ../src/app/jobs/audio/AccentEngine.cpp
    ../src/app/jobs/audio/AccentIntonation.cpp
    ../src/app/color/ColorController.cpp
    ../src/app/color/ScopesController.cpp
    ../src/app/color/LookThumbnailService.cpp
    ../src/ui/imageproviders/color/ColorImageProvider.cpp
    ../src/app/jobs/vision/RestoreController.cpp
    ../src/app/jobs/vision/FaceTrackingController.cpp
    ../src/app/jobs/vision/StabilizeController.cpp
    ../src/app/jobs/vision/TrackingController.cpp
    ../src/app/jobs/vision/TrackerListModel.cpp
    ../src/app/bin/MediaBinController.cpp
    ../src/app/bin/SourceLabController.cpp
    ../src/app/jobs/audio/TtsController.cpp
    # Dafin: the voice engines TtsController builds (Chatterbox, Supertonic, MOSS, and the ones
    # audio.cpp runs, which find its engine through AiMusic).
    ../src/app/jobs/audio/TtsEngine.cpp
    ../src/app/jobs/audio/TtsEngines.cpp
    ../src/app/jobs/audio/AudioCppTts.cpp
    ../src/app/jobs/audio/AiMusic.cpp
    ../src/app/jobs/audio/MossTts.cpp
    ../src/app/jobs/audio/VoiceLibrary.cpp
    ../src/ui/preview/Outliner3dModel.cpp
    ../src/ui/preview/PreviewController.cpp
    ../src/ui/preview/PreviewControllerModels.cpp
    ../src/ui/preview/PreviewControllerPilot.cpp
    ../src/ui/preview/PreviewControllerPilotMoves.cpp
    ../src/ui/preview/PreviewControllerPilotPath.cpp
    ../src/app/online/addons/AddonCatalog.cpp
    ../src/app/online/addons/DirectAddons.cpp
    ../src/app/online/addons/AddonManager.cpp
    ../src/app/jobs/JobRegistry.cpp
    ../src/app/online/CloudProviders.cpp
    ../src/app/bin/AssetLibrary.cpp
    ../src/app/bin/BinFolderListModel.cpp
    ../src/app/editor/TimelineClipsModel.cpp
    ../src/ui/timeline/ClipThumbnailStore.cpp
    ../src/playback/PlaybackEngine.cpp
    ../src/playback/PlaybackClock.cpp
    ../src/playback/AudioOutputChannel.cpp
    ../src/playback/preview/CompositorService.cpp
    ../src/playback/stats/PerfLog.cpp
    ../src/playback/stats/PlaybackStats.cpp
    ../src/playback/stats/PlaybackDiagnostics.cpp
    ../src/playback/preview/ClipPreviewPlayer.cpp
    ../src/app/mcp/tools/McpDispatcher.cpp
    ../src/app/mcp/tools/McpDispatcherExtended.cpp
    ../src/app/mcp/tools/McpTracking.cpp
    ../src/app/mcp/tools/McpColor.cpp
    ../src/app/mcp/tools/McpAiFeatures.cpp
    ../src/app/mcp/tools/McpCreative.cpp
    ../src/ui/theme/ThemeManager.cpp
    ../src/app/mcp/tools/McpEffectAuthoring.cpp
    ../src/app/mcp/protocol/McpValidate.cpp
    ../src/app/mcp/tools/McpMarket.cpp
    ../src/app/mcp/tools/McpSkill.cpp
    ../src/app/mcp/tools/McpReport.cpp
    ../src/app/mcp/McpFailureLog.cpp
    ../src/app/mcp/McpCli.cpp
    ../src/app/style/StyleProfile.cpp
    ../src/app/style/StyleStore.cpp
    ../src/app/style/StyleSyncPlan.cpp
    ../src/app/online/marketplace/MarketInstall.cpp
    ../src/app/online/marketplace/StockInstaller.cpp
    ../src/app/online/marketplace/MarketSourceBrowser.cpp
    ../src/app/online/marketplace/MarketplaceManifest.cpp
    ../src/app/online/marketplace/CommunityInstaller.cpp
    ../src/app/online/marketplace/MarketInstallRouter.cpp
    ../src/app/online/assets/SfxLibrary.cpp
    ../src/app/online/library/SessionFiles.cpp
    ../src/app/online/downloads/DownloadCenter.cpp
    ../src/app/online/marketplace/MarketTransport.cpp
    ../src/app/online/assets/DriftAssetStore.cpp
    ../src/app/online/market/MarketIdentity.cpp
    ../src/app/mcp/transport/McpServer.cpp
    ../src/app/mcp/transport/McpStdio.cpp
    ../src/app/mcp/transport/McpBridge.cpp
    ../src/app/mcp/transport/McpStdioServer.cpp
    ../src/app/workers/WorkerSupervisor.cpp
    ../src/app/workers/WorkerChannel.cpp
)
target_include_directories(tst_mcp PRIVATE ../src)
if(MSVC)
    target_compile_options(tst_mcp PRIVATE /bigobj)
endif()
target_link_libraries(tst_mcp PRIVATE Qt6::Test Qt6::Gui Qt6::Quick Qt6::Network Qt6::Multimedia Qt6::Concurrent driftcore driftengine)
target_compile_definitions(tst_mcp PRIVATE DRIFT_VERSION="${PROJECT_VERSION}"
    DRIFT_TEST_DATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/data")
add_test(NAME Mcp COMMAND tst_mcp)
drift_copy_effects(tst_mcp)
drift_copy_transitions(tst_mcp)

qt_add_executable(tst_thememanager
    tst_thememanager.cpp
    ../src/ui/theme/ThemeManager.cpp
    ../src/core/base/ZipArchive.cpp
    ../src/engine/platform/AndroidUri.cpp)
target_include_directories(tst_thememanager PRIVATE ../src)
target_compile_definitions(tst_thememanager PRIVATE
    "DRIFT_MAIN_CPP=\"${CMAKE_SOURCE_DIR}/src/app/main.cpp\""
    "DAFIN_BUNDLED_THEMES_DIR=\"${CMAKE_SOURCE_DIR}/resources/themes/bundled\""
)
target_link_libraries(tst_thememanager PRIVATE Qt6::Test Qt6::Qml Qt6::Quick ZLIB::ZLIB)
qt_add_resources(tst_thememanager "drift_themes"
    PREFIX "/themes"
    BASE "${CMAKE_SOURCE_DIR}/resources/themes"
    FILES
        "${CMAKE_SOURCE_DIR}/resources/themes/dark.json"
        "${CMAKE_SOURCE_DIR}/resources/themes/light.json"
        "${CMAKE_SOURCE_DIR}/resources/themes/graphite.json"
        "${CMAKE_SOURCE_DIR}/resources/themes/frost.json"
        "${CMAKE_SOURCE_DIR}/resources/themes/filmora.json"
        "${CMAKE_SOURCE_DIR}/resources/themes/theme.schema.json"
)
add_test(NAME ThemeManager COMMAND tst_thememanager)
set_tests_properties(ThemeManager PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

# Runs lupdate and fails if i18n/*.ts would change — i.e. someone added qsTr/tr and
# did not run `cmake --build build --target update_translations`. Skipped where lupdate cannot
# parse QML: there the test would rewrite the checkout's catalogs without their QML strings
# before failing on the diff it caused itself (#167).
if(DRIFT_LUPDATE_HAS_QML)
    add_test(NAME Translations
        COMMAND ${CMAKE_COMMAND}
            -DSOURCE_DIR=${CMAKE_SOURCE_DIR}
            -DBINARY_DIR=${CMAKE_BINARY_DIR}
            -DCONFIG=$<CONFIG>
            -P ${CMAKE_SOURCE_DIR}/cmake/CheckTranslations.cmake
    )
else()
    message(STATUS "lupdate has no QML support; skipping the Translations test.")
endif()

set(_drift_windowbackdrop_platform)
foreach(_src ${DRIFT_BACKDROP_PLATFORM_SOURCES})
    list(APPEND _drift_windowbackdrop_platform "${CMAKE_SOURCE_DIR}/${_src}")
endforeach()
qt_add_executable(tst_windowbackdrop
    tst_windowbackdrop.cpp
    ../src/ui/theme/backdrop/WindowBackdrop.cpp
    ../src/ui/theme/ThemeManager.cpp
    ../src/core/base/ZipArchive.cpp
    ../src/engine/platform/AndroidUri.cpp
    ${_drift_windowbackdrop_platform}
)
target_include_directories(tst_windowbackdrop PRIVATE ../src)
target_compile_definitions(tst_windowbackdrop PRIVATE
    "DRIFT_MAIN_CPP=\"${CMAKE_SOURCE_DIR}/src/app/main.cpp\""
    ${DRIFT_BACKDROP_PLATFORM_DEFS}
)
target_link_libraries(tst_windowbackdrop PRIVATE Qt6::Test Qt6::Qml Qt6::Quick ZLIB::ZLIB ${DRIFT_BACKDROP_PLATFORM_LIBS})
qt_add_resources(tst_windowbackdrop "drift_themes"
    PREFIX "/themes"
    BASE "${CMAKE_SOURCE_DIR}/resources/themes"
    FILES
        "${CMAKE_SOURCE_DIR}/resources/themes/dark.json"
        "${CMAKE_SOURCE_DIR}/resources/themes/light.json"
        "${CMAKE_SOURCE_DIR}/resources/themes/graphite.json"
        "${CMAKE_SOURCE_DIR}/resources/themes/frost.json"
        "${CMAKE_SOURCE_DIR}/resources/themes/filmora.json"
        "${CMAKE_SOURCE_DIR}/resources/themes/theme.schema.json"
)
add_test(NAME WindowBackdrop COMMAND tst_windowbackdrop)
set_tests_properties(WindowBackdrop PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

qt_add_executable(tst_workspacestore tst_workspacestore.cpp ../src/app/editor/WorkspaceStore.cpp)
target_include_directories(tst_workspacestore PRIVATE ../src)
target_link_libraries(tst_workspacestore PRIVATE Qt6::Test Qt6::Core)
qt_add_resources(tst_workspacestore "workspace_presets"
    PREFIX "/workspaces"
    BASE ../resources/workspaces
    FILES
        ../resources/workspaces/filmora.json
        ../resources/workspaces/filmora-classic.json
        ../resources/workspaces/layout-default.json
        ../resources/workspaces/layout-organize.json
        ../resources/workspaces/layout-timeline.json
        ../resources/workspaces/layout-classic.json
        ../resources/workspaces/layout-dual.json
        ../resources/workspaces/layout-premiere.json
        ../resources/workspaces/layout-resolve.json
        ../resources/workspaces/edit.json
        ../resources/workspaces/edit-portrait.json
        ../resources/workspaces/source-lab.json
        ../resources/workspaces/audio.json
        ../resources/workspaces/record.json
        ../resources/workspaces/subtitles.json
        ../resources/workspaces/ai.json
        ../resources/workspaces/color.json
        ../resources/workspaces/keyframes.json
        ../resources/workspaces/masking-tracking.json
        ../resources/workspaces/3d.json
        ../resources/workspaces/motion-graphics.json
)
add_test(NAME WorkspaceStore COMMAND tst_workspacestore)

# Online asset providers, search, credentials, downloads and the local asset database.
set(DAFIN_ASSET_LIBRARY_SOURCES
    ../src/app/online/library/AssetProvider.cpp
    ../src/app/online/library/AssetSearchService.cpp
    ../src/app/online/library/AuthManager.cpp
    ../src/app/online/library/DownloadManager.cpp
    ../src/core/project/sources/LottieJson.cpp
    ../src/app/online/library/LocalAssetDatabase.cpp
    ../src/app/online/library/ProviderRegistry.cpp
    ../src/app/online/library/SecretStore.cpp
    ../src/app/online/library/SessionFiles.cpp
    ../src/app/online/library/ThumbnailCache.cpp
    ../src/app/online/library/providers/DafinLibraryProvider.cpp
    ../src/app/online/library/providers/DafinSoundEffectsProvider.cpp
    ../src/app/online/library/providers/CatalogProvider.cpp
    ../src/app/online/library/providers/FreesoundProvider.cpp
    ../src/app/online/library/providers/JamendoProvider.cpp
    ../src/app/online/library/providers/OpenverseProvider.cpp
    ../src/app/online/library/providers/PixabayProvider.cpp
    ../src/app/online/library/providers/CoverrProvider.cpp
    ../src/app/online/library/providers/ArchiveProviders.cpp
    ../src/app/online/library/providers/PublicDomainProviders.cpp
    ../src/app/online/library/providers/PolyHavenProvider.cpp
    ../src/app/online/library/providers/StickerProviders.cpp
    ../src/app/online/library/providers/ModelProviders.cpp)
qt_add_executable(tst_onlineassets tst_onlineassets.cpp ${DAFIN_ASSET_LIBRARY_SOURCES}
    ../src/core/base/ResourceBudget.cpp) # Dafin: ThumbnailCache reads the resource budget
target_include_directories(tst_onlineassets PRIVATE ../src)
target_compile_definitions(tst_onlineassets PRIVATE DAFIN_SOURCE_DIR="${CMAKE_SOURCE_DIR}")
target_link_libraries(tst_onlineassets PRIVATE Qt6::Test Qt6::Core Qt6::Network Qt6::Gui Qt6::Quick Qt6::Concurrent)
if(WIN32)
    target_link_libraries(tst_onlineassets PRIVATE crypt32)
endif()
add_test(NAME OnlineAssets COMMAND tst_onlineassets)

# Dafin: museum / archive providers and Poly Haven (parsers on stored answers), and Google Fonts (list +
# file picking; the font store is stubbed in the test).
qt_add_executable(tst_publicdomain tst_publicdomain.cpp ${DAFIN_ASSET_LIBRARY_SOURCES}
    ../src/core/base/ResourceBudget.cpp)
target_include_directories(tst_publicdomain PRIVATE ../src)
target_link_libraries(tst_publicdomain PRIVATE Qt6::Test Qt6::Core Qt6::Network Qt6::Gui Qt6::Quick Qt6::Concurrent)
if(WIN32)
    target_link_libraries(tst_publicdomain PRIVATE crypt32)
endif()
add_test(NAME PublicDomain COMMAND tst_publicdomain)
qt_add_executable(tst_googlefonts tst_googlefonts.cpp ../src/app/online/fonts/GoogleFonts.cpp)
target_include_directories(tst_googlefonts PRIVATE ../src)
target_link_libraries(tst_googlefonts PRIVATE Qt6::Test Qt6::Core Qt6::Network Qt6::Gui)
add_test(NAME GoogleFonts COMMAND tst_googlefonts)

# Long-press drag reordering of the header, preview transport and timeline toolbar buttons.
find_package(Qt6 COMPONENTS QuickTest QUIET)
if(TARGET Qt6::QuickTest)
    set(_barreorder_imports "${CMAKE_CURRENT_BINARY_DIR}/barreorder_imports")
    foreach(_file BarReorder.qml BarReorderHandle.qml BarReorderLayer.qml BarSlot.qml
                  BarWrapRow.qml BarWrapLayout.js)
        configure_file(../src/qml/components/controls/${_file} "${_barreorder_imports}/Drift/${_file}" COPYONLY)
    endforeach()
    configure_file(../src/qml/components/tutorial/TourTarget.qml "${_barreorder_imports}/Drift/TourTarget.qml" COPYONLY)
    configure_file(qml/barreorder/stub/Tutorial.qml "${_barreorder_imports}/Drift/Tutorial.qml" COPYONLY)
    configure_file(qml/barreorder/stub/Theme.qml "${_barreorder_imports}/Drift/Theme.qml" COPYONLY)
    configure_file(qml/barreorder/stub/qmldir "${_barreorder_imports}/Drift/qmldir" COPYONLY)
    qt_add_executable(tst_barreorder tst_barreorder.cpp)
    target_compile_definitions(tst_barreorder PRIVATE
        BARREORDER_IMPORTS="${_barreorder_imports}"
        QUICK_TEST_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/qml/barreorder")
    target_link_libraries(tst_barreorder PRIVATE Qt6::QuickTest Qt6::Test Qt6::Quick Qt6::Qml)
    add_test(NAME BarReorder COMMAND tst_barreorder)
    set_tests_properties(BarReorder PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

    # Shortcut recording must not leak a held key's autorepeat to global shortcuts once the
    # capture it ended has already finished (EL-UI-NQ #1 — see ShortcutCaptureField.qml).
    set(_shortcutcapture_imports "${CMAKE_CURRENT_BINARY_DIR}/shortcutcapture_imports")
    configure_file(../src/qml/components/shell/ShortcutCaptureField.qml
        "${_shortcutcapture_imports}/Drift/ShortcutCaptureField.qml" COPYONLY)
    configure_file(qml/shortcutcapture/stub/Theme.qml "${_shortcutcapture_imports}/Drift/Theme.qml" COPYONLY)
    configure_file(qml/shortcutcapture/stub/EditorState.qml "${_shortcutcapture_imports}/Drift/EditorState.qml" COPYONLY)
    configure_file(qml/shortcutcapture/stub/Toasts.qml "${_shortcutcapture_imports}/Drift/Toasts.qml" COPYONLY)
    configure_file(qml/shortcutcapture/stub/qmldir "${_shortcutcapture_imports}/Drift/qmldir" COPYONLY)
    qt_add_executable(tst_shortcutcapture tst_shortcutcapture.cpp)
    target_compile_definitions(tst_shortcutcapture PRIVATE
        SHORTCUTCAPTURE_IMPORTS="${_shortcutcapture_imports}"
        QUICK_TEST_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/qml/shortcutcapture")
    target_link_libraries(tst_shortcutcapture PRIVATE Qt6::QuickTest Qt6::Test Qt6::Quick Qt6::Qml)
    add_test(NAME ShortcutCapture COMMAND tst_shortcutcapture)
    set_tests_properties(ShortcutCapture PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

    # The timeline drag-select scrolls at the edges (TimelineMarqueeScroll.qml).
    qt_add_executable(tst_marqueescroll tst_marqueescroll.cpp)
    target_compile_definitions(tst_marqueescroll PRIVATE
        QUICK_TEST_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/qml/marqueescroll")
    target_link_libraries(tst_marqueescroll PRIVATE Qt6::QuickTest Qt6::Test Qt6::Quick Qt6::Qml)
    add_test(NAME MarqueeScroll COMMAND tst_marqueescroll)
    set_tests_properties(MarqueeScroll PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

    # What the search box says about the AI conversation while it is closed (ChatBrief.js).
    qt_add_executable(tst_chatbrief tst_chatbrief.cpp)
    target_compile_definitions(tst_chatbrief PRIVATE
        QUICK_TEST_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/qml/chatbrief")
    target_link_libraries(tst_chatbrief PRIVATE Qt6::QuickTest Qt6::Test Qt6::Quick Qt6::Qml)
    add_test(NAME ChatBrief COMMAND tst_chatbrief)
    set_tests_properties(ChatBrief PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

    # The AI chat window's helpers: chat list groups, assistant switcher, header button (AssistantChatLogic.js).
    qt_add_executable(tst_assistantchat tst_assistantchat.cpp)
    target_compile_definitions(tst_assistantchat PRIVATE
        QUICK_TEST_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/qml/assistantchat")
    target_link_libraries(tst_assistantchat PRIVATE Qt6::QuickTest Qt6::Test Qt6::Quick Qt6::Qml)
    add_test(NAME AssistantChat COMMAND tst_assistantchat)
    set_tests_properties(AssistantChat PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

    # Export settings worked out from the timeline's files (ExportSuggest.js).
    qt_add_executable(tst_exportsuggest tst_exportsuggest.cpp)
    target_compile_definitions(tst_exportsuggest PRIVATE
        QUICK_TEST_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/qml/exportsuggest")
    target_link_libraries(tst_exportsuggest PRIVATE Qt6::QuickTest Qt6::Test Qt6::Quick Qt6::Qml)
    add_test(NAME ExportSuggest COMMAND tst_exportsuggest)
    set_tests_properties(ExportSuggest PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

    # The donation window's addresses and link, pinned character for character (DonationOptions.js).
    qt_add_executable(tst_donate tst_donate.cpp)
    target_compile_definitions(tst_donate PRIVATE
        QUICK_TEST_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/qml/donate")
    target_link_libraries(tst_donate PRIVATE Qt6::QuickTest Qt6::Test Qt6::Quick Qt6::Qml)
    add_test(NAME Donate COMMAND tst_donate)
    set_tests_properties(Donate PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
endif()
set_tests_properties(OnlineAssets PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen;DAFIN_PLAIN_SECRETS=1")

# The whole QML shell has to build. A property that overrides one of Item's FINAL properties
# (`layer`, say) or a type that is missing makes Qt log "Cannot override FINAL property" or
# "Type X unavailable", and the interface does not load. No other test reaches every dialog and
# panel, so this one starts the real app (--check-qml: its own settings folders, no first-run
# page, quits by itself) and fails on those messages or on an interface that cannot be built.
# Linux only: it needs a display (CI runs ctest under xvfb), and the QML errors are the same
# on every platform.
if(TARGET drift AND UNIX AND NOT APPLE AND NOT ANDROID)
    add_test(NAME ShellQmlLoads COMMAND drift --check-qml --verbose)
    set_tests_properties(ShellQmlLoads PROPERTIES
        TIMEOUT 180
        FAIL_REGULAR_EXPRESSION "Cannot override FINAL;Type [A-Za-z0-9_.]+ unavailable;is not a type;could not build its interface")
endif()

qt_add_executable(tst_searchindex tst_searchindex.cpp ../src/app/editor/SearchIndex.cpp)
target_include_directories(tst_searchindex PRIVATE ../src)
target_link_libraries(tst_searchindex PRIVATE Qt6::Test Qt6::Core)
target_compile_definitions(tst_searchindex PRIVATE DRIFT_SOURCE_DIR="${CMAKE_SOURCE_DIR}")
add_test(NAME SearchIndex COMMAND tst_searchindex)

qt_add_executable(tst_tracking tst_tracking.cpp ../src/engine/tracking/MotionTracking.cpp)
target_include_directories(tst_tracking PRIVATE ../src)
target_link_libraries(tst_tracking PRIVATE Qt6::Test Qt6::Core Qt6::Gui)
add_test(NAME Tracking COMMAND tst_tracking)

qt_add_executable(tst_transform3d tst_transform3d.cpp)
target_include_directories(tst_transform3d PRIVATE ../src)
target_link_libraries(tst_transform3d PRIVATE Qt6::Test Qt6::Gui driftengine driftcore)
add_test(NAME Transform3d COMMAND tst_transform3d)

# Dafin: building a 3D scene (sun shadows, 360° sky, camera follow, real size, scene objects). The
# picture tests need OpenGL (Xvfb + Mesa in CI) and skip without it.
qt_add_executable(tst_scene3d tst_scene3d.cpp)
target_include_directories(tst_scene3d PRIVATE ../src)
target_link_libraries(tst_scene3d PRIVATE Qt6::Test Qt6::Gui Qt6::OpenGL driftengine driftcore)
target_compile_definitions(tst_scene3d PRIVATE DRIFT_TEST_DATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/data")
add_test(NAME Scene3d COMMAND tst_scene3d)

# Dafin: .gltf / glTF zip packed into one .glb at import, read back through the model loader
# (compiled in here with cgltf, so the test needs no GPU, FFmpeg or the rest of driftengine).
qt_add_executable(tst_gltfpackage
    tst_gltfpackage.cpp
    ../src/engine/render3d/models/ModelAsset.cpp
    ../src/engine/render3d/models/ModelAnimation.cpp)
target_include_directories(tst_gltfpackage PRIVATE ../src)
target_include_directories(tst_gltfpackage SYSTEM PRIVATE ${CMAKE_SOURCE_DIR}/third_party/cgltf)
target_link_libraries(tst_gltfpackage PRIVATE Qt6::Test Qt6::Core Qt6::Gui driftcore)
target_compile_definitions(tst_gltfpackage PRIVATE DRIFT_TEST_DATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/data")
add_test(NAME GltfPackage COMMAND tst_gltfpackage)

# Dafin: .mogrt template titles — the project-file state, reading a template's controls, and the
# converter queue against a stand-in script (Unix only).
qt_add_executable(tst_mogrt
    tst_mogrt.cpp
    ../src/app/online/library/MogrtInfo.cpp
    ../src/app/online/library/MogrtRenderer.cpp)
target_include_directories(tst_mogrt PRIVATE ../src)
target_link_libraries(tst_mogrt PRIVATE Qt6::Test Qt6::Core Qt6::Gui driftcore ZLIB::ZLIB)
add_test(NAME Mogrt COMMAND tst_mogrt)

# Pure C++ (no Qt): the automatic preview quality's step rules.
add_executable(tst_adaptivepolicy tst_adaptivepolicy.cpp)
target_include_directories(tst_adaptivepolicy PRIVATE ../src)
add_test(NAME AdaptivePolicy COMMAND tst_adaptivepolicy)

# Dafin: pure C++ (no Qt): the Pilot keyframe camera's flight maths, the card bend and the 360° /
# 180° / VR sky formats, with their GLSL compiled as C++ and checked against them.
add_executable(tst_pilotflight tst_pilotflight.cpp
    ../src/engine/render3d/scene/PilotFlight.cpp
    ../src/engine/render3d/scene/CardBend.cpp
    ../src/engine/render3d/scene/SkyFormat.cpp)
target_include_directories(tst_pilotflight PRIVATE ../src)
add_test(NAME PilotFlight COMMAND tst_pilotflight)

# Dafin: pure C++ (no Qt): the Pilot's camera moves (orbit, dolly zoom, FPV route, ninja walk...).
add_executable(tst_cameramoves tst_cameramoves.cpp
    ../src/engine/render3d/scene/CameraMoves.cpp
    ../src/engine/render3d/scene/PilotFlight.cpp
    ../src/engine/render3d/scene/CardBend.cpp)
target_include_directories(tst_cameramoves PRIVATE ../src)
add_test(NAME CameraMoves COMMAND tst_cameramoves)

# Pure C++ (no Qt): when a start-up goes to safe mode.
add_executable(tst_safemode tst_safemode.cpp)
target_include_directories(tst_safemode PRIVATE ../src)
add_test(NAME SafeMode COMMAND tst_safemode)
# Dafin, pure C++ (no Qt): when a computer counts as weak, the software-OpenGL relaunch and
# low-spec mode (core/base/LowSpec.h).
add_executable(tst_lowspec tst_lowspec.cpp)
target_include_directories(tst_lowspec PRIVATE ../src)
add_test(NAME LowSpec COMMAND tst_lowspec)
# Dafin, pure C++ (no Qt): when other programs have filled the graphics card, so Auto decodes the
# preview on the processor (engine/gpu/device/CardMemory.h).
add_executable(tst_cardmemory tst_cardmemory.cpp)
target_include_directories(tst_cardmemory PRIVATE ../src)
add_test(NAME CardMemory COMMAND tst_cardmemory)
# Dafin, pure C++ (no Qt): when a Linux hybrid laptop draws on its NVIDIA card
# (engine/gpu/device/GpuOffload.h).
add_executable(tst_gpuoffload tst_gpuoffload.cpp)
target_include_directories(tst_gpuoffload PRIVATE ../src)
add_test(NAME GpuOffload COMMAND tst_gpuoffload)
# Dafin, pure C++ (no Qt): when an enlarged Linux desktop needs the interface fitted to the screen
# (app/platform/UiScaleFit.h).
add_executable(tst_uiscalefit tst_uiscalefit.cpp)
target_include_directories(tst_uiscalefit PRIVATE ../src)
add_test(NAME UiScaleFit COMMAND tst_uiscalefit)
# Dafin: heavy work in a separate process — the supervisor's heartbeat timeout, crash and cancel
# handling and the watchdog's restart, against the test binary itself as a stand-in worker.
qt_add_executable(tst_workers
    tst_workers.cpp
    ../src/app/workers/WorkerSupervisor.cpp
    ../src/app/workers/WorkerChannel.cpp)
target_include_directories(tst_workers PRIVATE ../src)
target_link_libraries(tst_workers PRIVATE Qt6::Test Qt6::Core)
add_test(NAME Workers COMMAND tst_workers)

# Dafin: proxy media — heavy-clip rules, GPU encoder fallback order, settings, cache cap and clear.
qt_add_executable(tst_proxypolicy tst_proxypolicy.cpp)
target_include_directories(tst_proxypolicy PRIVATE ../src)
target_link_libraries(tst_proxypolicy PRIVATE Qt6::Test Qt6::Gui driftengine driftcore)
add_test(NAME ProxyPolicy COMMAND tst_proxypolicy)
set_tests_properties(ProxyPolicy PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

# Dafin: background export queue — the frozen render snapshot (independent of later edits, JSON
# round trip) and the queue (order, reorder, cancel, hardware → CPU fallback) with a stand-in runner.
qt_add_executable(tst_exportqueue
    tst_exportqueue.cpp
    ../src/app/editor/export/ExportQueue.cpp)
target_include_directories(tst_exportqueue PRIVATE ../src)
target_link_libraries(tst_exportqueue PRIVATE Qt6::Test Qt6::Core Qt6::Gui driftcore)
add_test(NAME ExportQueue COMMAND tst_exportqueue)
set_tests_properties(ExportQueue PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

# Dafin: log file rotation, report scrubbing and the GitHub issue link (no GUI, no network).
qt_add_executable(tst_diagnostics
    tst_diagnostics.cpp
    ../src/app/diagnostics/AppLog.cpp
    ../src/app/diagnostics/DiagnosticsReport.cpp)
target_include_directories(tst_diagnostics PRIVATE ../src)
target_link_libraries(tst_diagnostics PRIVATE Qt6::Test Qt6::Core)
add_test(NAME Diagnostics COMMAND tst_diagnostics)

# Dafin: linked Filmora effect folders — shader conversion, categories, packages written, rescans
# that only redo what changed, Art titles and multi-element Scene Titles (made-up fixtures, no
# GUI, no GL).
qt_add_executable(tst_linkedlibraries
    tst_linkedlibraries.cpp
    ../src/engine/packages/linked/FilmoraLibraryImporter.cpp
    ../src/engine/packages/linked/FilmoraTitleConverter.cpp
    ../src/engine/packages/linked/FilmoraTextArt.cpp
    ../src/core/scene/SceneTitle.cpp
    ../src/core/scene/SceneMotion.cpp
    ../src/core/scene/SceneFx.cpp
    ../src/core/scene/SceneMaskKernel.cpp
    ../src/core/scene/SceneShapes.cpp
    ../src/core/scene/SceneKeycaps.cpp)
target_include_directories(tst_linkedlibraries PRIVATE ../src)
target_compile_definitions(tst_linkedlibraries PRIVATE DAFIN_SOURCE_DIR="${CMAKE_SOURCE_DIR}")
target_link_libraries(tst_linkedlibraries PRIVATE Qt6::Test Qt6::Core)
add_test(NAME LinkedLibraries COMMAND tst_linkedlibraries)
# Dafin: Scene Title v2 motion layer, core only (no Skia, no GL): loader rules, seeded noise, tier A
# matrices of the seven golden scenes against tools/scene-ref/motion/golden/matrices.json, and the
# edit API (docs/scene-titles.md, "Camera and motion (v2)"). tst_scenetitle adds tier B (frames).
qt_add_executable(tst_scenemotion
    tst_scenemotion.cpp
    ../src/core/scene/SceneTitle.cpp
    ../src/core/scene/SceneMotion.cpp
    ../src/core/scene/SceneFx.cpp
    ../src/core/scene/SceneMotionEdit.cpp
    ../src/core/scene/SceneMaskKernel.cpp
    ../src/core/scene/SceneShapesEdit.cpp
    ../src/core/scene/SceneShapes.cpp
    ../src/core/scene/SceneKeycaps.cpp)
target_include_directories(tst_scenemotion PRIVATE ../src)
target_compile_definitions(tst_scenemotion PRIVATE DAFIN_SOURCE_DIR="${CMAKE_SOURCE_DIR}"
    DRIFT_TEST_DATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/data")
if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(tst_scenemotion PRIVATE -ffp-contract=off -fno-fast-math)
endif()
target_link_libraries(tst_scenemotion PRIVATE Qt6::Test Qt6::Core)
add_test(NAME SceneMotion COMMAND tst_scenemotion)
# Dafin: the logic of the Scene Title camera UI and its MCP tools (core/scene/SceneMotionUi): presets on an
# existing camera, Reframe maths, recording keys, layer rows, parent refusals, Unparent and bake, depth
# staging, motion-blur presets, describe_scene. Core only, headless.
qt_add_executable(tst_scenemotionui
    tst_scenemotionui.cpp
    ../src/core/scene/SceneTitle.cpp
    ../src/core/scene/SceneMotion.cpp
    ../src/core/scene/SceneFx.cpp
    ../src/core/scene/SceneMotionEdit.cpp
    ../src/core/scene/SceneMotionUi.cpp
    ../src/core/scene/SceneMotionTools.cpp
    ../src/core/scene/SceneFxEdit.cpp
    ../src/core/scene/SceneFxUi.cpp
    ../src/core/scene/SceneMaskKernel.cpp
    ../src/core/scene/SceneMaskEdit.cpp
    ../src/core/scene/SceneMaskUi.cpp
    ../src/core/scene/SceneKeycaps.cpp
    ../src/core/scene/SceneShapes.cpp
    ../src/core/scene/SceneShapesEdit.cpp)
target_include_directories(tst_scenemotionui PRIVATE ../src)
target_compile_definitions(tst_scenemotionui PRIVATE DAFIN_SOURCE_DIR="${CMAKE_SOURCE_DIR}"
    DRIFT_TEST_DATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/data")
if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(tst_scenemotionui PRIVATE -ffp-contract=off -fno-fast-math)
endif()
target_link_libraries(tst_scenemotionui PRIVATE Qt6::Test Qt6::Core)
add_test(NAME SceneMotionUi COMMAND tst_scenemotionui)
# Dafin: Scene Title masks and track mattes, core only (no Skia, no GL): the loader's refusals, evaluated mask
# numbers, projected outlines and plane sums against tools/scene-ref/masks/golden (tier A), the edit API, the
# panel logic and one parity test per MCP tool (docs/scene-titles.md, "Masks and mattes (v2)").
qt_add_executable(tst_scenemask
    tst_scenemask.cpp
    ../src/core/scene/SceneTitle.cpp
    ../src/core/scene/SceneMotion.cpp
    ../src/core/scene/SceneFx.cpp
    ../src/core/scene/SceneMotionEdit.cpp
    ../src/core/scene/SceneMotionUi.cpp
    ../src/core/scene/SceneMotionTools.cpp
    ../src/core/scene/SceneFxEdit.cpp
    ../src/core/scene/SceneFxUi.cpp
    ../src/core/scene/SceneMaskKernel.cpp
    ../src/core/scene/SceneMaskEdit.cpp
    ../src/core/scene/SceneMaskUi.cpp
    ../src/core/scene/SceneKeycaps.cpp
    ../src/core/scene/SceneShapes.cpp
    ../src/core/scene/SceneShapesEdit.cpp)
target_include_directories(tst_scenemask PRIVATE ../src)
target_compile_definitions(tst_scenemask PRIVATE DAFIN_SOURCE_DIR="${CMAKE_SOURCE_DIR}"
    DRIFT_TEST_DATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/data")
if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(tst_scenemask PRIVATE -ffp-contract=off -fno-fast-math)
endif()
target_link_libraries(tst_scenemask PRIVATE Qt6::Test Qt6::Core)
add_test(NAME SceneMask COMMAND tst_scenemask)
# Dafin: Scene Title motion expressions (wiggle, loop, link, time offset, formulas), core only: the reference
# values and matrices of 6 golden scenes at 1e-9 (tier A), the 64 refusal sentences, the edit API, the panel
# logic and one parity test per MCP tool (docs/scene-titles.md, "Motion expressions (v2)").
qt_add_executable(tst_scenefx
    tst_scenefx.cpp
    ../src/core/scene/SceneTitle.cpp
    ../src/core/scene/SceneMotion.cpp
    ../src/core/scene/SceneFx.cpp
    ../src/core/scene/SceneFxEdit.cpp
    ../src/core/scene/SceneFxUi.cpp
    ../src/core/scene/SceneMotionEdit.cpp
    ../src/core/scene/SceneMotionUi.cpp
    ../src/core/scene/SceneMotionTools.cpp
    ../src/core/scene/SceneMaskKernel.cpp
    ../src/core/scene/SceneMaskEdit.cpp
    ../src/core/scene/SceneMaskUi.cpp
    ../src/core/scene/SceneKeycaps.cpp
    ../src/core/scene/SceneShapes.cpp
    ../src/core/scene/SceneShapesEdit.cpp)
target_include_directories(tst_scenefx PRIVATE ../src)
target_compile_definitions(tst_scenefx PRIVATE DAFIN_SOURCE_DIR="${CMAKE_SOURCE_DIR}"
    DRIFT_TEST_DATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/data")
if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(tst_scenefx PRIVATE -ffp-contract=off -fno-fast-math)
endif()
target_link_libraries(tst_scenefx PRIVATE Qt6::Test Qt6::Core)
add_test(NAME SceneFx COMMAND tst_scenefx)
# Dafin: the Motion Graphics workspace's core, headless (docs/motion-graphics-workspace.md): starter presets,
# pinned controls, authoring <-> clip documents, the Media library, updating an asset's uses, the
# save -> insert -> edit round trip, and one parity test per MCP tool.
qt_add_executable(tst_motiongraphics
    tst_motiongraphics.cpp
    ../src/core/scene/MotionGraphics.cpp
    ../src/core/scene/MotionGraphicsTools.cpp
    ../src/core/scene/SceneMotionTools.cpp
    ../src/core/scene/SceneMaskUi.cpp
    ../src/core/scene/SceneTitle.cpp
    ../src/core/scene/SceneMotion.cpp
    ../src/core/scene/SceneFx.cpp
    ../src/core/scene/SceneFxEdit.cpp
    ../src/core/scene/SceneFxUi.cpp
    ../src/core/scene/SceneMotionEdit.cpp
    ../src/core/scene/SceneMotionUi.cpp
    ../src/core/scene/SceneMaskKernel.cpp
    ../src/core/scene/SceneMaskEdit.cpp
    ../src/core/scene/SceneShapes.cpp
    ../src/core/scene/SceneShapesEdit.cpp
    ../src/core/scene/SceneKeycaps.cpp)
target_include_directories(tst_motiongraphics PRIVATE ../src)
target_compile_definitions(tst_motiongraphics PRIVATE DAFIN_SOURCE_DIR="${CMAKE_SOURCE_DIR}")
if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(tst_motiongraphics PRIVATE -ffp-contract=off -fno-fast-math)
endif()
target_link_libraries(tst_motiongraphics PRIVATE Qt6::Test Qt6::Core)
add_test(NAME MotionGraphics COMMAND tst_motiongraphics)
# Dafin: Scene Title v2 shapes, core only: path actor loader rules and tier A (geometry of the six
# golden scenes against tools/scene-ref/shapes/golden/geometry.json, 1e-9 relative).
qt_add_executable(tst_sceneshapes
    tst_sceneshapes.cpp
    ../src/core/scene/SceneTitle.cpp
    ../src/core/scene/SceneMotion.cpp
    ../src/core/scene/SceneShapes.cpp
    ../src/core/scene/SceneShapesEdit.cpp
    ../src/core/scene/SceneKeycaps.cpp
    ../src/core/scene/SceneFx.cpp)
target_include_directories(tst_sceneshapes PRIVATE ../src)
target_compile_definitions(tst_sceneshapes PRIVATE DAFIN_SOURCE_DIR="${CMAKE_SOURCE_DIR}")
if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(tst_sceneshapes PRIVATE -ffp-contract=off -fno-fast-math)
endif()
target_link_libraries(tst_sceneshapes PRIVATE Qt6::Test Qt6::Core)
add_test(NAME SceneShapes COMMAND tst_sceneshapes)
# Dafin: the strict .wfp reader and the Filmora importer's compatibility report — size, CRC,
# deflate-end, duplicate-name, ZIP64 and path checks on archives built in the test and on the 14
# synthetic fixtures of the Stage 21 Pass 4 research (carried as bytes in WfpFixtures.h; the six
# malformed ones are read only here, never by the application). No GUI, no GL, no media.
qt_add_executable(tst_wfpsafe tst_wfpsafe.cpp)
target_include_directories(tst_wfpsafe PRIVATE ../src)
target_link_libraries(tst_wfpsafe PRIVATE Qt6::Test Qt6::Core Qt6::Gui driftcore ZLIB::ZLIB)
add_test(NAME WfpSafe COMMAND tst_wfpsafe)
set_tests_properties(WfpSafe PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen" TIMEOUT 120)
# Dafin (C20): robust Filmora import — relinking by verified identity, rational fps, proven-only speed
# ramps, the cancellable single-apply import (tst_wfpimport), and effect paths confined to their folder
# (tst_confinedpath; it compiles GpuPackageParse.cpp itself so it needs no engine, GL or media).
qt_add_executable(tst_wfpimport tst_wfpimport.cpp)
target_include_directories(tst_wfpimport PRIVATE ../src)
target_link_libraries(tst_wfpimport PRIVATE Qt6::Test Qt6::Core Qt6::Gui driftcore ZLIB::ZLIB)
add_test(NAME WfpImport COMMAND tst_wfpimport)
set_tests_properties(WfpImport PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen" TIMEOUT 120)
qt_add_executable(tst_confinedpath tst_confinedpath.cpp ../src/engine/packages/GpuPackageParse.cpp)
target_include_directories(tst_confinedpath PRIVATE ../src)
target_link_libraries(tst_confinedpath PRIVATE Qt6::Test Qt6::Core Qt6::Gui driftcore)
add_test(NAME ConfinedPath COMMAND tst_confinedpath)
set_tests_properties(ConfinedPath PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen" TIMEOUT 120)
# Dafin: the native .exr / .hdr reader (every EXR compression Poly Haven uses, Radiance RGBE, tone mapping).
# Compiles HdrImage.cpp itself; the fixtures are tests/data/hdr (made by make_fixtures.py).
qt_add_executable(tst_hdrimage tst_hdrimage.cpp ../src/engine/decode/probe/HdrImage.cpp)
target_include_directories(tst_hdrimage PRIVATE ../src)
target_compile_definitions(tst_hdrimage PRIVATE DAFIN_SOURCE_DIR="${CMAKE_SOURCE_DIR}")
target_link_libraries(tst_hdrimage PRIVATE Qt6::Test Qt6::Core Qt6::Gui)
add_test(NAME HdrImage COMMAND tst_hdrimage)
set_tests_properties(HdrImage PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen" TIMEOUT 120)
# Dafin: tutorial content — tutorial.json is valid, feature ids are unique, and every tour target
# is an element in the QML sources or on tests/tutorial/known_missing.txt. Plain Python, no Qt.
find_package(Python3 QUIET COMPONENTS Interpreter)
if(Python3_Interpreter_FOUND)
    add_test(NAME TutorialContent
        COMMAND ${Python3_EXECUTABLE} -I ${CMAKE_CURRENT_SOURCE_DIR}/tutorial/check_tutorial.py
                ${CMAKE_SOURCE_DIR})
endif()

# Dafin: smooth slow motion — which two real source frames a between-frames time falls between,
# and what to show there (pure arithmetic on decoder timestamps, no decoder needed).
qt_add_executable(tst_frameinterp
    tst_frameinterp.cpp
    ../src/engine/decode/interp/FrameBracket.cpp
    ../src/engine/decode/interp/FrameBlend.cpp
    ../src/engine/decode/interp/LinearLight.cpp
    ../src/engine/decode/interp/FlowEstimator.cpp
    ../src/engine/decode/interp/FlowSynth.cpp
    ../src/engine/decode/interp/FlowCache.cpp)
target_include_directories(tst_frameinterp PRIVATE ../src)
target_link_libraries(tst_frameinterp PRIVATE Qt6::Test Qt6::Gui Qt6::Core)
add_test(NAME FrameInterp COMMAND tst_frameinterp)

# Dafin: the Romanian voice engines (Supertonic 3, MOSS-TTS v1.5) without their model downloads:
# text preparation, diacritics, chunking, the engine picker, the MOSS reference WAV, blob hashes.
# Only what it tests: the engine helpers and the MOSS client, not driftapp (whose AppController
# needs the add-on manager the app compiles itself).
qt_add_executable(tst_romanianspeech
    tst_romanianspeech.cpp
    ../src/app/jobs/audio/TtsEngine.cpp
    ../src/app/jobs/audio/MossTts.cpp
)
target_include_directories(tst_romanianspeech PRIVATE ../src)
target_link_libraries(tst_romanianspeech PRIVATE Qt6::Test Qt6::Network driftcore driftengine)
add_test(NAME RomanianSpeech COMMAND tst_romanianspeech)

# Dafin AI music (Audio › AI music) without the models or audio.cpp: request checks, where a song
# is made on given hardware, each model's command line, finding an installed model, reading the log.
qt_add_executable(tst_aimusic
    tst_aimusic.cpp
    ../src/app/jobs/audio/AiMusic.cpp
)
target_include_directories(tst_aimusic PRIVATE ../src)
target_link_libraries(tst_aimusic PRIVATE Qt6::Test driftcore driftengine)
add_test(NAME AiMusic COMMAND tst_aimusic)

#include <QtTest>
#include "app/jobs/vision/SceneDetectController.h"
#include "app/editor/PreferencesController.h"
#include "app/editor/ProjectFileController.h"
#include "app/mcp/McpController.h"
#include "core/project/sources/GltfPackage.h"
#include "core/project/Transcript.h"
#include "core/edit/ProtectedRanges.h"
#include "core/animation/SpeedRamp.h"
#include "app/assistant/AssistantController.h"
#include "app/assistant/LlmTransport.h"
#include "app/assistant/ModelCatalog.h"
#include "app/assistant/LocalLlm.h"
#include "app/online/addons/DirectAddons.h"
#include "app/mcp/ChatGptConnector.h"
#include "app/online/library/SecretStore.h"
#include "app/online/CloudProviders.h"

#include <algorithm>
#include <QAbstractSocket>
#include <QBuffer>
#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDataStream>
#include <QDir>
#include <QEventLoop>
#include <QFile>
#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QObject>
#include <QProcess>
#include <QScopeGuard>
#include <QSettings>
#include <QStandardPaths>
#include <QTcpServer>
#include <QTcpSocket>
#include <QHostAddress>
#include <QImage>
#include <QTemporaryDir>
#include <QTimer>
#include <QUrlQuery>

#include <atomic>
#include <thread>

#include "app/mcp/tools/McpCatalog.h"
#include "app/mcp/tools/McpDispatcher.h"
#include "app/mcp/tools/McpSkill.h"
#include "app/mcp/tools/McpReport.h"
#include "app/mcp/McpFailureLog.h"
#include "app/mcp/McpCli.h"
#include "app/mcp/transport/McpServer.h"
#include "engine/audio/analysis/FileLoudness.h"
#include "engine/decode/probe/MediaProbe.h"
#include "app/style/StyleProfile.h"
#include "app/style/StyleStore.h"
#include "app/mcp/protocol/McpJson.h"
#include "app/mcp/tools/McpMarket.h"
#include "app/mcp/protocol/McpProtocol.h"
#include "app/mcp/protocol/McpSession.h"
#include "app/mcp/transport/McpBridge.h"
#include "app/platform/RunningInstances.h"
#include "app/mcp/transport/McpStdio.h"
#include "engine/addons/AddonRegistry.h"
#include "engine/addons/AddonPackage.h"
#include "engine/packages/audio/AudioEffectCatalog.h"
#include "engine/ml/audio/AstClassifier.h"
#include "engine/ml/audio/ClapTagger.h"
#include "engine/ml/vision/depth/DepthSidecar.h"
#include "engine/packages/effects/EffectCatalog.h"
#include "engine/gpu/GlRuntime.h"
#include "engine/packages/transitions/TransitionCatalog.h"
#include "engine/compositor/GpuCompositor.h"
#include "engine/ml/vision/detection/ObjectDetector.h"
#include "engine/render2d/pdf/PdfiumRuntime.h"
#include "core/effects/EffectStackStore.h"
#include "app/online/addons/AddonManager.h"
#include "app/editor/AppController.h"
#include "app/editor/sessions/MotionGraphicsController.h"
#include "core/scene/MotionGraphics.h"
#include "ui/preview/PreviewController.h"
#include "core/edit/TimelineOps.h"
#include "engine/render3d/scene/SceneCamera3d.h"
#include "TestZip.h"
#include "app/bin/AssetLibrary.h"
#include "app/bin/MediaBinController.h"
#include "app/online/downloads/DownloadCenter.h"
#include "app/online/assets/DriftAssetStore.h"
#include "app/online/assets/SfxLibrary.h"
#include "app/online/marketplace/CommunityInstaller.h"
#include "app/online/marketplace/MarketInstallRouter.h"
#include "app/online/marketplace/MarketplaceManifest.h"
#include "app/online/marketplace/StockInstaller.h"

#include "core/scene/SceneTitle.h"

#include <cmath>
#include <QtMath>
#include <functional>
#include <cstdio>

class McpTest : public QObject
{
    Q_OBJECT

private slots:
    void skillOpsReadTheKnowledgeFolder();
    void builtInSkillIsTasteEngine093();
    void styleProfilesMergeWithinACategory();
    void styleStoreSavesExportsImportsAndDeletes();
    void styleOpsReadTheStyleFolder();
    void catalogListsToolboxes();
    void sceneToolboxExposesSchemas();
    void sceneOpsRequireAnalysisFirst();
    void sceneWorkflowEndToEnd();
    void sceneSeekFollowsTheClipsOwnMapping_data();
    void sceneSeekFollowsTheClipsOwnMapping();
    void aiCapabilitiesReportsMissingModels();
    void audioTagToolsNeedTheirAddons();
    void audioTagToolsAnalyseImportedAudio();
    void catalogOpsIncludeWhen();
    void toolboxDescriptionsIncludeWhen();
    void segmentationOutputDefaultsToAdjustment();
    void toolboxAnnotationsPresent();
    void toolboxUnknownIsError();
    void toolboxReturnsSchemas();
    void protocolInitializeAndToolsList();
    void protocolUnknownOp();
    void protocolNotificationHasNoReply();
    void sessionFileRoundTrip();
    void sessionFileMissing();
    void sessionRegistryListsInstancesNewestFirst();
    void sessionRegistryPrunesDeadInstances();
    void stdioBridgeStaysOnAttachedInstance();
    void bridgeServesToolsWithoutInstance();
    void bridgeRefusesToGuessBetweenInstances();
    void bridgeLaunchRejectsMissingProject();
    void bridgeNotificationBatchSendsNothing();
    void isolatedSessionLeavesUserStateAlone();
    void sessionRecordReportsProjectLoad();
    void extractionSweepSparesOtherInstances();
    void startupLockExcludesConcurrentStartup();
    void quitInstanceOnlyEndsIsolatedSessions();
    void bridgeCloseRefusesUsersEditor();
    void sessionRecordTracksProject();
    void stdioFramingIsNewlineDelimited();
    void stdioWriteEscapesEmbeddedNewlines();
    void stdioReadsNewlineDelimited();
    void stdioReadsCrlfBomAndBlankLines();
    void stdioReadsLegacyContentLength();
    void stdioReadsLargeMessage();
    void stdioReadsEofAndTrailingMessage();
    void serverRequiresBearerToken();
    void serverInitializeWithToken();
    void serverNotificationReturns202();
    void usageCountsCallsRetriesAndReplySizes();
    void usageNamesTheClientAndMeasuresServerCalls();
    void webAccessOpensOnlyTheSecretPathWhileOn();
    void launchCommandsKeepToKnownModelNames();
    void mcpStartOnLaunchAppliesOnlyWhenInvoked();
    void mcpDisablingResetsStartOnLaunch();
    void applyUnknownOp();
    void depthToolsSampleAndClear();
    void catalogDispatcherParity();
    void authoredEffectLifecycle();
    void effectPresetHousekeeping();
    void textResultRoundsNumbers();
    void validateRejectsWrongType();
    void setTransformWrites3dPose();
    void clipCropRoundTrip();
    void validateEnumAndRange();
    void effectParamWritesRejectUnknownKeys();
    void setTransformKeysOnlyAnimatedOrAutoKeyed();
    void transformLayerTools();
    void faceAndDepthEffectsStayOffAdjustmentLayers();
    void unknownOpSuggests();
    void listEffectsCompactAndById();
    void listEmojiHasIds();
    void listHistoryLimitAndShort();
    void applyFailureNotDuplicated();
    void searchFindsOps();
    void captureBeyondEndFlags();
    void previewViewTools();
    void applyBatchStopsAndUndoRevertsPrefix();
    void lockedTrackRefusesPlacementAndAssembly();
    void aRefusedBatchDoesNotAdvertiseAnEdit();
    void agentWritesWaitForAManualGesture();
    void aBatchEndsOnlyTheGestureItStarted();
    void inspectIsCompact();
    void inspectDetailRowIsCompact();
    void inspectClipAndTrackFilters();
    void mergeClipsMergesSubtitleTrack();
    void generateSubtitlesRejectsOverlappingSources();
    void inspectJobsCollapsed();
    void inspectIncludesProjectFields();
    void placeHonorsOverlapToggle();
    void workAreaRoundTrip();
    void exportOptionsAndSettings();
    void exportDoesNotInheritAudioOnlyFromAnEarlierRender();
    void exportVideoRequiresPath();
    void projectSetupRoundTrip();
    void projectSetupAnswersLayoutChooser();
    void newProjectWithCanvas();
    void closeProjectShowsStartScreen();
    void captureDoesNotInsertClip();
    void framesUniformReturnsN();
    void framesChangesDedupesFourShotClip();
    void framesAtRendersExactTimes();
    void framesClipModeReportsSourceAndTimeline();
    void framesReturnPathWritesJpeg();
    void activityPeaksLandOnCuts();
    void activityClipModeSkipsAudioWhenAsked();
    void waveformImageReturnsPngAndSummary();
    void applyRejectsWaveformImage();
    void toolboxEndpointAllowsFramesAndActivity();
    void listScenesExposesThumb();
    void marketOpsNeedConfiguredService();
    void marketStatusAndSectionSearch();
    void marketSearchPagesWithMore();
    void marketPreviewReturnsRawImage();
    void marketInstallPlacesAsOneUndoStep();
    void marketDownloadsListInjectedJobs();
    void marketCancelAndRetryRouteByKind();
    void marketDownloadAliasStillInstalls();
    void marketLibrarySourcesRouteToTheBridge();
    void batchAOpsReachTheEditor();
    void trackingToolboxDrivesTheTracker();
    void colorToolboxGradesClips();
    void aiFeatureOpsReachTheControllers();
    void creativeOpsReachThePanels();
    void cliParsesTheCommandLine();
    void cliRunsOneCallAndExits();
    void voiceAddonIdIsInstallable();
    void sceneOpsAcceptClipRef();
    void addEffectReportsHost();
    void graphicsAtTheSameTimeStackOnTheirOwnLanes();
    void autoReframeKeepsTheSourceAspectAndReportsItsScale();
    void splitClipKeepsEffectsOnBothHalves();
    void framesFlagsBeyondEnd();
    void inspectRevisionUnchanged();
    void listEffectsIncludesParams();
    void audioToolboxReturnsSchemas();
    void waveformReturnsPeaksOnFirstCall();
    void waveformReportsSilenceAsZero();
    void detectBeatsRejectsShortRange();
    void detectBeatsFindsClickTempoAndPublishes();
    void splitOnBeatsCutsAndUndoesAsOneStep();
    void snapClipsToBeatsRespectsMaxDistance();
    void setVolumeRoundTrips();
    void writingAtAKeyframeReadbackTimeReusesTheKey();
    void keyframeWritesStayInsideTheClip();
    void keyframeEasingThroughMcp();
    void setEasingThroughMcp();
    void setBezierHandlesThroughMcp();
    void setTimeRemapThroughMcp();
    void describeCurveThroughMcp();
    void normalizeVolumeIsRelativeAndIdempotent();
    void duckUnderIsIdempotentAndKeepsTheEnvelope();
    void audioReadOpsAreNotUndoable();
    void armedBeatGridMakesMoveClipSnap();
    void undoExemptOpsMatchCatalogLimitations();
    void selectionBasedOpsExcludePlayheadOps();
    void inspectReportsSelectionAndUndo();
    void listHistoryLabelsApplyBatch();
    void applyRefsReachEarlierResults();
    void applyAtomicRollsBackAndRefusesUndoExemptOps();
    void historyDiffShowsTheLastEdit();
    void editReportFindsAmateurTells();
    void editReportOpMeasuresTheMix();
    void exportReportHoldsAFileToItsPlatform();
    void verifyExportMeasuresAFileOnDisk();
    void failureLogKeepsArgumentNamesOnly();
    void declickCutsFadesEveryHardCut();
    void undoToRestoresSnapshot();
    void setRippleIsNotUndoable();
    void closeGapClosesOneHole();
    void reimportOfFileChangedInPlaceReprobes();
    void refreshInFlightAcrossProjectReplaceIsDropped();
    void replaceInFlightAcrossProjectReplaceIsDropped();
    void replaceInFlightSurvivesBinModelRefresh();
    void saveProjectWithoutPathUsesCurrent();
    void detectSilenceFindsInjectedGap();
    void removeSilenceCutsMiddleGapWithDeclick();
    void removeSilenceKeepsSeparatedVideo();
    void getTranscriptReadsPhrasesAndWords();
    void generateSubtitlesUsesStoredTranscript();
    void transcribeReportsCachedAndJobs();
    void cloudOpsNeedKeyAndConsent();
    void localVoiceOpsValidateArgs();
    void scribeResponseBecomesTranscript();
    void keepRangesRebuildsLinkedPair();
    void assembleAppendsMultiAssetEdl();
    void cutWordsByTextAndIndex();
    // Dafin safety gates
    void protectedRangesRoundTripAndOldFilesLoad();
    void protectedRangeBlocksCutWordsAndKeepRanges();
    void protectedRangeBlocksRemoveSilence();
    void confirmGateNeedsARealClick();
    void confirmReasonCoversOverwriteAndUnprotect();
    void variantLinkMatchesContentNotTitle();
    // Dafin AI Assist
    void assistantProtocolBothProviders();
    void assistantNoNetworkUntilReady();
    void assistantToolLoopRunsAndEnds();
    void assistantFramesNotSentWhenOff();
    void assistantQuestionNeedsTheButton();
    void assistantStopClosesOpenCalls();
    void assistantIrreversibleNeedsAClick();
    void assistantKeyNeverLeaks();
    void assistantBuiltInSkillIsTheDefault();
    void assistantReadsLongSkillFilesInPages();
    void chatGptParsesTunnelAddress();
    void chatGptPromptHoldsTheAddress();
    void chatGptPicksAssetPerPlatform();
    void chatGptChecksumFromRelease();
    void chatGptConnectorStartsIdleAndStopIsSafe();
    void modelCatalogParsesAndFilters();
    void localAiResolvesAModelFromHuggingFace();
    void localAiResolvesTheEngineFromGitHub();
    void aiMusicResolvesEveryPieceOfAModel();
    void aiMusicEnginePicksThePortableBuild();
    void localAiModelCanBeInstalledInAnotherFolder();
    void localAiInstallLocationWindowHelpers();
    void localAiFitSaysWhatThisPcCanRun();
    void localAiProviderNeedsNoKeyAndAsksNoThinking();
    void localAiFindsOllamaAndLmStudioModels();
    void localAiModelListIsCheckedAndExtends();
    void localAiUpdatesStayInTheSizeClass();
    void localAiSmallModelsGetTheShortKnowledge();
    void modelCatalogKeepsCurrent();
    void assistantModelListNeedsConsent();
    void aiFillPlacesExactlyAndKeepsVersions();
    void vectorEditsFollowTheClipWhenARowIsInserted();
    void aiFillAssistantHasEveryTool();
    void aiFillNeedsSetupAndAKnownClip();
    void aiFillLandsOnEmptyTimelineSpace();
    void aiFillPromptKnowsWhenNothingIsUnder();
    void aiFillVersionsKeepTheCanvasTarget();
    void aiFillRequestCarriesTheCanvasTarget();
    void getWaveformImageReportsWords();
    void setEffectStringParamSetsFileParam();
    void addShapeReturnsMintedId();
    void shapeStyleLayersAndKeyframes();
    void motionToolboxIsCatalogued();
    void addLottieReportsDocument();
    void setLottieSlotValidatesTypes();
    void inspectLottieAddsNothing();
    void addSvgShowsInCapture();
    void svgOverridesThroughMcp();
    void importSvgBecomesVectorAsset();
    void model3dToolboxIsCatalogued();
    void pilotAndPanoramaTools();
    void pilotCameraMoves();
    void view360Tools();
    void importGlbBecomesModel3dAsset();
    void newModelsOccludeByDepth();
    void gltfPackagesImportAsOneGlb();
    void sceneBuildingTools();
    void pdfClipOptionsAndKeyframes();
    void model3dKeyframesAndOptions();
    void sceneCameraTools();
    // Dafin: Motion Graphics workspace (docs/motion-graphics-workspace.md): one parity test per tool, and undo isolation.
    void mgParityCreateMotionGraphic();
    void mgParityOpenInWorkspace();
    void mgParityPinProperty();
    void mgParitySaveToMedia();
    void mgParityInsertMotionGraphic();
    void mgParityUpdateAssetInstances();
    void mgParityAddMotionGraphicLayer();
    void mgUndoInWorkspaceNeverReachesTheMainTimeline();
    void paritySceneAddPath();
    void paritySceneSetNode();
    void paritySceneRemoveNode();
    void paritySceneSetClosed();
    void paritySceneSetStroke();
    void paritySceneSetFill();
    void paritySceneSetTrim();
    void paritySceneSetDrawOn();
    void paritySceneAddOperator();
    void paritySceneSetOperator();
    void paritySceneRemoveOperator();
    void paritySceneClearOperators();
    void paritySceneApplyPreset();
    void parityDescribeScene();
    void lottieBatchUndoesAsOneStep();
    void setTextStyleAcceptsAnimation();
    void textKeyframesThroughSetKeyframe();
    void importMediaTakesLottieBundles();
    void historyEntriesHaveHashes();
    void undoToByHash();
    void snapshotFileHashMatchesHistory();
    void linearHistoryDropsRedo();
    void updateBookmarkKeepsTimeWhenAtOmitted();
    void setMaskRoundTripsFreeformPoints();
    void setTransitionKindRejectsUnknownId();
    void textOpsRejectWrongClipKindAndUnknownPreset();
    void shapeOpsRejectUnknownKindAndWrongClip();
    void applyTextLookSameLookMergesParams();
    void paintDiscoveryOpsListPresets();
    void duplicateLayerAndUserPresetLifecycle();
    void rotationOpsRoundTripThroughInspect();
    void binFolderOps();
};

static QJsonObject rpc(const QString &method, const QJsonObject &params = {}, int id = 1)
{
    QJsonObject o{
        {QStringLiteral("jsonrpc"), QStringLiteral("2.0")},
        {QStringLiteral("id"), id},
        {QStringLiteral("method"), method},
    };
    if (!params.isEmpty())
        o.insert(QStringLiteral("params"), params);
    return o;
}

static QByteArray httpPost(quint16 port, const QByteArray &auth, const QByteArray &body,
                           int *statusOut = nullptr, const QByteArray &path = "/mcp")
{
    QTcpSocket socket;
    QEventLoop loop;
    QObject::connect(&socket, &QTcpSocket::connected, &loop, &QEventLoop::quit);
    QTimer::singleShot(2000, &loop, &QEventLoop::quit);
    socket.connectToHost(QStringLiteral("127.0.0.1"), port);
    if (socket.state() != QAbstractSocket::ConnectedState)
        loop.exec();
    if (socket.state() != QAbstractSocket::ConnectedState)
        return {};

    QByteArray req = "POST " + path + " HTTP/1.1\r\nHost: 127.0.0.1\r\nContent-Type: application/json\r\n";
    if (!auth.isEmpty()) {
        req += "Authorization: ";
        req += auth;
        req += "\r\n";
    }
    req += "Content-Length: " + QByteArray::number(body.size()) + "\r\nConnection: close\r\n\r\n";
    req += body;
    socket.write(req);

    QByteArray response;
    QObject::connect(&socket, &QTcpSocket::readyRead, &loop, [&]() {
        response += socket.readAll();
        if (response.contains("\r\n\r\n")) {
            const int sep = response.indexOf("\r\n\r\n");
            const QByteArray header = response.left(sep);
            const int length = [&] {
                const QByteArray lower = header.toLower();
                const int at = lower.indexOf("content-length:");
                if (at < 0)
                    return 0;
                return header.mid(at + 15).trimmed().toInt();
            }();
            if (response.size() >= sep + 4 + length)
                loop.quit();
        }
    });
    QObject::connect(&socket, &QTcpSocket::disconnected, &loop, &QEventLoop::quit);
    QTimer::singleShot(5000, &loop, &QEventLoop::quit);
    loop.exec();
    response += socket.readAll();

    const int sep = response.indexOf("\r\n\r\n");
    if (sep < 0)
        return {};
    if (statusOut) {
        const QByteArray line = response.left(response.indexOf('\n'));
        const auto parts = line.split(' ');
        *statusOut = parts.size() >= 2 ? parts.at(1).toInt() : 0;
    }
    return response.mid(sep + 4);
}

void McpTest::catalogListsToolboxes()
{
    const QJsonObject cat = drift::mcp::catalogPayload();
    QVERIFY(cat.value(QStringLiteral("ok")).toBool());
    const QJsonArray boxes = cat.value(QStringLiteral("toolboxes")).toArray();
    QCOMPARE(boxes.size(), 27); // 22 + camera, scenetitle, motiongraphics, tracking, color
    QStringList names;
    for (const QJsonValue &v : boxes)
        names.append(v.toObject().value(QStringLiteral("name")).toString());
    QVERIFY(names.contains(QStringLiteral("media")));
    QVERIFY(names.contains(QStringLiteral("timeline")));
    QVERIFY(names.contains(QStringLiteral("canvas")));
    QVERIFY(names.contains(QStringLiteral("project")));
    QVERIFY(names.contains(QStringLiteral("audio")));
    QVERIFY(names.contains(QStringLiteral("scene")));
    QVERIFY(names.contains(QStringLiteral("multicam")));
}

void McpTest::catalogOpsIncludeWhen()
{
    const QJsonObject compact = drift::mcp::catalogPayload();
    QVERIFY(!compact.contains(QStringLiteral("endpoints")));
    QVERIFY(!compact.contains(QStringLiteral("guide")));
    QVERIFY(!compact.contains(QStringLiteral("hint")));
    // Budgets, not targets: ~420 ops (raised for 5.0.0: camera, masks, motion expressions, scene shapes and
    // Motion Graphics toolboxes, ~29.5 KB / ~14.3 KB) with one-line "when" hints. Raise only with new ops.
    const qsizetype compactSize = QJsonDocument(compact).toJson(QJsonDocument::Compact).size();
    QVERIFY2(compactSize < 36000, qPrintable(QStringLiteral("compact catalog is %1 bytes").arg(compactSize)));
    const qsizetype briefSize = QJsonDocument(drift::mcp::catalogPayload({{QStringLiteral("brief"), true}}))
                                    .toJson(QJsonDocument::Compact).size();
    QVERIFY2(briefSize < 17000, qPrintable(QStringLiteral("brief catalog is %1 bytes").arg(briefSize)));

    const QJsonObject cat = drift::mcp::catalogPayload(
        {{QStringLiteral("guide"), true}, {QStringLiteral("endpoints"), true}});
    const QJsonArray boxes = cat.value(QStringLiteral("toolboxes")).toArray();
    QVERIFY(cat.contains(QStringLiteral("endpoints")));
    QVERIFY(cat.contains(QStringLiteral("guide")));
    const QString guide = cat.value(QStringLiteral("guide")).toString();
    QVERIFY(guide.contains(QStringLiteral("YOUR own tools")));
    QString limitations;
    for (const QJsonValue &v : cat.value(QStringLiteral("limitations")).toArray())
        limitations += v.toString();
    QVERIFY(limitations.contains(QStringLiteral("filesystem tools")));
    for (const QJsonValue &v : boxes) {
        const QJsonArray ops = v.toObject().value(QStringLiteral("ops")).toArray();
        QVERIFY(!ops.isEmpty());
        for (const QJsonValue &op : ops) {
            const QString line = op.toString();
            const int sep = line.indexOf(QStringLiteral(" — "));
            QVERIFY2(sep > 0, qPrintable(line));
            const QString when = line.mid(sep + 3);
            QVERIFY2(when.split(QLatin1Char(' ')).size() >= 3, qPrintable(line));
            QVERIFY2(when.size() <= 72, qPrintable(line));
        }
    }
}

// The cutout now always lands as a mask layer, so "adjustment" is the default. The two older
// spellings stay in the enum: repointing them silently would change what every existing agent
// call does, and dropping them would make previously valid calls fail.
void McpTest::segmentationOutputDefaultsToAdjustment()
{
    const QJsonObject payload = drift::mcp::toolboxPayload(QStringLiteral("segmentation"));
    const QJsonArray tools = payload.value(QStringLiteral("tools")).toArray();

    int checked = 0;
    for (const QJsonValue &v : tools) {
        const QJsonObject tool = v.toObject();
        const QString name = tool.value(QStringLiteral("name")).toString();
        if (name != QLatin1String("segment_clip") && name != QLatin1String("run_segmentation"))
            continue;

        const QJsonObject output = tool.value(QStringLiteral("inputSchema"))
                                       .toObject()
                                       .value(QStringLiteral("properties"))
                                       .toObject()
                                       .value(QStringLiteral("output"))
                                       .toObject();
        QVERIFY2(!output.isEmpty(), qPrintable(name));
        QCOMPARE(output.value(QStringLiteral("default")).toString(), QStringLiteral("adjustment"));

        QStringList values;
        for (const QJsonValue &e : output.value(QStringLiteral("enum")).toArray())
            values.append(e.toString());
        QVERIFY2(values.contains(QStringLiteral("adjustment")), qPrintable(name));
        QVERIFY2(values.contains(QStringLiteral("clips")), qPrintable(name));
        QVERIFY2(values.contains(QStringLiteral("mask")), qPrintable(name));

        // The description must not still promise the old two-track behaviour.
        QVERIFY2(!output.value(QStringLiteral("description"))
                      .toString()
                      .contains(QStringLiteral("splits the subject onto its own clip")),
                 qPrintable(name));
        ++checked;
    }
    QCOMPARE(checked, 2);
}

void McpTest::toolboxDescriptionsIncludeWhen()
{
    const QJsonObject payload = drift::mcp::toolboxPayload(QStringLiteral("timeline"));
    const QJsonArray tools = payload.value(QStringLiteral("tools")).toArray();
    bool sawAddTrack = false;
    for (const QJsonValue &v : tools) {
        const QJsonObject tool = v.toObject();
        if (tool.value(QStringLiteral("name")).toString() == QLatin1String("add_track")) {
            sawAddTrack = true;
            QVERIFY(tool.value(QStringLiteral("description")).toString().startsWith(QStringLiteral("When:")));
            const QJsonObject type =
                tool.value(QStringLiteral("inputSchema")).toObject()
                    .value(QStringLiteral("properties")).toObject()
                    .value(QStringLiteral("type")).toObject();
            QVERIFY(type.contains(QStringLiteral("enum")));
        }
    }
    QVERIFY(sawAddTrack);
}

void McpTest::toolboxAnnotationsPresent()
{
    const QJsonObject payload = drift::mcp::toolboxPayload(QStringLiteral("media"));
    const QJsonArray tools = payload.value(QStringLiteral("tools")).toArray();
    bool sawList = false;
    bool sawRename = false;
    for (const QJsonValue &v : tools) {
        const QJsonObject tool = v.toObject();
        const QString name = tool.value(QStringLiteral("name")).toString();
        if (name == QLatin1String("list_assets")) {
            sawList = true;
            const QJsonObject ann = tool.value(QStringLiteral("annotations")).toObject();
            QVERIFY(ann.value(QStringLiteral("readOnlyHint")).toBool());
            QVERIFY(ann.value(QStringLiteral("idempotentHint")).toBool());
        }
        if (name == QLatin1String("rename_asset"))
            sawRename = true;
    }
    QVERIFY(sawList);
    QVERIFY(sawRename);
    QVERIFY(drift::mcp::toolboxNames().contains(QStringLiteral("project")));
}

void McpTest::toolboxUnknownIsError()
{
    const QJsonObject payload = drift::mcp::toolboxPayload(QStringLiteral("nope"));
    QCOMPARE(payload.value(QStringLiteral("ok")).toBool(), false);
    QCOMPARE(payload.value(QStringLiteral("error")).toString(), QStringLiteral("unknown_toolbox"));
}

void McpTest::toolboxReturnsSchemas()
{
    const QJsonObject payload = drift::mcp::toolboxPayload(QStringLiteral("timeline"));
    QVERIFY(payload.value(QStringLiteral("ok")).toBool());
    const QJsonArray tools = payload.value(QStringLiteral("tools")).toArray();
    QVERIFY(tools.size() >= 8);
    bool sawPlace = false;
    for (const QJsonValue &v : tools) {
        if (v.toObject().value(QStringLiteral("name")).toString() == QLatin1String("place_clip")) {
            sawPlace = true;
            QVERIFY(v.toObject().contains(QStringLiteral("inputSchema")));
        }
    }
    QVERIFY(sawPlace);
}

void McpTest::protocolInitializeAndToolsList()
{
    const QJsonValue init = drift::mcp::handleJsonRpc(rpc(QStringLiteral("initialize")), {}, {});
    QVERIFY(init.isObject());
    QCOMPARE(init.toObject().value(QStringLiteral("result")).toObject()
                 .value(QStringLiteral("serverInfo")).toObject()
                 .value(QStringLiteral("name")).toString(),
             QStringLiteral("dafin"));

    const QString instructions = init.toObject().value(QStringLiteral("result")).toObject()
                                     .value(QStringLiteral("instructions")).toString();
    QVERIFY(instructions.contains(QStringLiteral("frames(")));
    QVERIFY(instructions.size() < 1600);

    const QJsonValue listed = drift::mcp::handleJsonRpc(rpc(QStringLiteral("tools/list")), {}, {});
    const QJsonArray tools =
        listed.toObject().value(QStringLiteral("result")).toObject().value(QStringLiteral("tools")).toArray();
    QCOMPARE(tools.size(), 8);
    QStringList names;
    for (const QJsonValue &v : tools)
        names.append(v.toObject().value(QStringLiteral("name")).toString());
    for (const char *expected : {"catalog", "toolbox", "apply", "inspect", "capture", "frames", "activity", "search"})
        QVERIFY2(names.contains(QLatin1String(expected)), expected);
}

void McpTest::protocolNotificationHasNoReply()
{
    const QJsonObject note{
        {QStringLiteral("jsonrpc"), QStringLiteral("2.0")},
        {QStringLiteral("method"), QStringLiteral("notifications/initialized")},
    };
    const QJsonValue reply = drift::mcp::handleJsonRpc(note, {}, {});
    QVERIFY(reply.isUndefined());

    const QJsonValue batch = drift::mcp::handleJsonRpc(QJsonArray{note}, {}, {});
    QVERIFY(batch.isUndefined());
}

void McpTest::protocolUnknownOp()
{
    bool called = false;
    const QJsonValue reply = drift::mcp::handleJsonRpc(
        rpc(QStringLiteral("tools/call"),
            {{QStringLiteral("name"), QStringLiteral("not_a_tool")},
             {QStringLiteral("arguments"), QJsonObject{}}}),
        {},
        [&](const QString &, const QJsonObject &) {
            called = true;
            return QJsonObject{};
        });
    QVERIFY(!called);
    const QJsonArray content = reply.toObject()
                                   .value(QStringLiteral("result"))
                                   .toObject()
                                   .value(QStringLiteral("content"))
                                   .toArray();
    QVERIFY(!content.isEmpty());
    const auto payload = QJsonDocument::fromJson(
                             content.at(0).toObject().value(QStringLiteral("text")).toString().toUtf8())
                             .object();
    QCOMPARE(payload.value(QStringLiteral("error")).toString(), QStringLiteral("unknown_op"));
}

void McpTest::sessionFileRoundTrip()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString path = dir.filePath(QStringLiteral("session.json"));
    qputenv("DRIFT_MCP_SESSION_PATH", path.toUtf8());
    drift::mcp::SessionInfo info;
    info.port = 4731;
    info.token = QStringLiteral("abc123");
    QVERIFY(drift::mcp::writeSessionFile(info));
    const QList<drift::mcp::SessionInfo> sessions = drift::mcp::listSessions();
    QCOMPARE(sessions.size(), 1);
    QCOMPARE(sessions.at(0).port, quint16(4731));
    QCOMPARE(sessions.at(0).token, QStringLiteral("abc123"));
    drift::mcp::removeSessionFile();
    QVERIFY(!QFile::exists(path));
    qunsetenv("DRIFT_MCP_SESSION_PATH");
}

void McpTest::sessionFileMissing()
{
    qputenv("DRIFT_MCP_SESSION_PATH", "/tmp/drift-mcp-does-not-exist-test.json");
    drift::mcp::SessionInfo attached;
    QString error;
    QVERIFY(!drift::mcp::resolveAttachedSession(&attached, &error));
    QVERIFY(error.contains(QStringLiteral("Agent access")));
    qunsetenv("DRIFT_MCP_SESSION_PATH");
}

namespace {

void writeRegistryRecord(const QDir &dir, const QString &name, const QJsonObject &record)
{
    QFile file(dir.filePath(name));
    QVERIFY(file.open(QIODevice::WriteOnly));
    file.write(QJsonDocument(record).toJson(QJsonDocument::Compact));
}

} // namespace

// Two editors open at once must both stay reachable: each keeps its own record, and the
// bridge's default is the most recently started one.
void McpTest::sessionRegistryListsInstancesNewestFirst()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    qputenv("DRIFT_MCP_SESSION_DIR", dir.path().toUtf8());
    const auto restore = qScopeGuard([] { qunsetenv("DRIFT_MCP_SESSION_DIR"); });

    drift::mcp::SessionInfo mine;
    mine.port = 4731;
    mine.token = QStringLiteral("older");
    mine.startedAt = 1000;
    mine.project = QStringLiteral("/projects/a.json");
    QVERIFY(drift::mcp::writeSessionFile(mine));
    QVERIFY(QFile::exists(dir.filePath(
        QStringLiteral("%1.json").arg(QCoreApplication::applicationPid()))));

    // Stands in for a second instance; it only has to carry a live pid.
    writeRegistryRecord(QDir(dir.path()), QStringLiteral("other.json"),
                        {{QStringLiteral("port"), 4732},
                         {QStringLiteral("token"), QStringLiteral("newer")},
                         {QStringLiteral("pid"), QCoreApplication::applicationPid()},
                         {QStringLiteral("startedAt"), 2000},
                         {QStringLiteral("headless"), true}});

    const QList<drift::mcp::SessionInfo> sessions = drift::mcp::listSessions();
    QCOMPARE(sessions.size(), 2);
    QCOMPARE(sessions.at(0).token, QStringLiteral("newer"));
    QVERIFY(sessions.at(0).headless);
    QCOMPARE(sessions.at(1).token, QStringLiteral("older"));
    QCOMPARE(sessions.at(1).project, QStringLiteral("/projects/a.json"));

    // Stopping one instance leaves the other registered.
    drift::mcp::removeSessionFile();
    const QList<drift::mcp::SessionInfo> remaining = drift::mcp::listSessions();
    QCOMPARE(remaining.size(), 1);
    QCOMPARE(remaining.at(0).token, QStringLiteral("newer"));
}

// A bridge stays on the instance it first attached to: a newer editor opening must not
// take over its next call, while the attached instance's token rotation still reaches it.
void McpTest::stdioBridgeStaysOnAttachedInstance()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    qputenv("DRIFT_MCP_SESSION_DIR", dir.path().toUtf8());
    const auto restore = qScopeGuard([] { qunsetenv("DRIFT_MCP_SESSION_DIR"); });

    drift::mcp::SessionInfo mine;
    mine.port = 4731;
    mine.token = QStringLiteral("first");
    mine.startedAt = 1000;
    mine.projectName = QStringLiteral("Project A");
    QVERIFY(drift::mcp::writeSessionFile(mine));

    drift::mcp::SessionInfo attached;
    QString error;
    QVERIFY(drift::mcp::resolveAttachedSession(&attached, &error));
    QCOMPARE(attached.port, quint16(4731));

    // A newer instance appears under another live pid...
    QProcess sleeper;
    sleeper.start(QStringLiteral("sleep"), {QStringLiteral("30")});
    if (!sleeper.waitForStarted())
        QSKIP("needs a `sleep` process to stand in for a second instance");
    const auto stopSleeper = qScopeGuard([&] {
        sleeper.kill();
        sleeper.waitForFinished();
    });
    writeRegistryRecord(QDir(dir.path()), QStringLiteral("other.json"),
                        {{QStringLiteral("port"), 4732},
                         {QStringLiteral("token"), QStringLiteral("other")},
                         {QStringLiteral("pid"), sleeper.processId()},
                         {QStringLiteral("startedAt"), 2000}});

    // ...and the attached one rotates its token.
    mine.token = QStringLiteral("rotated");
    QVERIFY(drift::mcp::writeSessionFile(mine));

    QVERIFY(drift::mcp::resolveAttachedSession(&attached, &error));
    QCOMPARE(attached.port, quint16(4731));
    QCOMPARE(attached.token, QStringLiteral("rotated"));

    // Once the attached instance turns access off, the bridge reports it instead of
    // moving to the other one.
    drift::mcp::removeSessionFile();
    QVERIFY(!drift::mcp::resolveAttachedSession(&attached, &error));
    QVERIFY2(error.contains(QStringLiteral("Project A")), qPrintable(error));
    QVERIFY2(error.contains(QStringLiteral("Agent access is off")), qPrintable(error));
}

// An instance that crashed never removes its record; it must not shadow a live one.
void McpTest::sessionRegistryPrunesDeadInstances()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    qputenv("DRIFT_MCP_SESSION_DIR", dir.path().toUtf8());
    const auto restore = qScopeGuard([] { qunsetenv("DRIFT_MCP_SESSION_DIR"); });

    // Above every platform's pid range.
    const QString stale = dir.filePath(QStringLiteral("stale.json"));
    writeRegistryRecord(QDir(dir.path()), QStringLiteral("stale.json"),
                        {{QStringLiteral("port"), 4733},
                         {QStringLiteral("token"), QStringLiteral("dead")},
                         {QStringLiteral("pid"), qint64(1) << 40},
                         {QStringLiteral("startedAt"), 9999}});
    // Unreadable records may be mid-write by their owner and are left alone.
    const QString junk = dir.filePath(QStringLiteral("junk.json"));
    {
        QFile file(junk);
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write("{");
    }

    QVERIFY(drift::mcp::listSessions().isEmpty());
    QVERIFY(!QFile::exists(stale));
    QVERIFY(QFile::exists(junk));
}

void McpTest::sessionRecordTracksProject()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    qputenv("DRIFT_MCP_SESSION_DIR", dir.path().toUtf8());
    const auto restore = qScopeGuard([] { qunsetenv("DRIFT_MCP_SESSION_DIR"); });

    AssetLibrary library;
    AppController state(&library);
    state.mcp()->setEnabled(true);
    QVERIFY2(state.mcp()->running(), qPrintable(state.mcp()->error()));

    state.projectFile()->setProjectName(QStringLiteral("Registry Test"));
    QList<drift::mcp::SessionInfo> sessions = drift::mcp::listSessions();
    QCOMPARE(sessions.size(), 1);
    QCOMPARE(sessions.at(0).port, quint16(state.mcp()->port()));
    QCOMPARE(sessions.at(0).token, state.mcp()->token());
    QCOMPARE(sessions.at(0).projectName, QStringLiteral("Registry Test"));
    QVERIFY(!sessions.at(0).headless);
    QVERIFY(sessions.at(0).startedAt > 0);

    state.mcp()->setEnabled(false);
    QVERIFY(drift::mcp::listSessions().isEmpty());
}

namespace {

QJsonObject bridgeCall(drift::mcp::StdioBridge &bridge, const QString &method,
                       const QJsonObject &params = {})
{
    QJsonObject request{{QStringLiteral("jsonrpc"), QStringLiteral("2.0")},
                        {QStringLiteral("id"), 1},
                        {QStringLiteral("method"), method}};
    if (!params.isEmpty())
        request.insert(QStringLiteral("params"), params);
    return QJsonDocument::fromJson(
               bridge.handle(QJsonDocument(request).toJson(QJsonDocument::Compact)))
        .object();
}

// The text payload of a tools/call reply through the bridge.
QJsonObject bridgeTool(drift::mcp::StdioBridge &bridge, const QString &name,
                       const QJsonObject &args = {})
{
    const QJsonObject reply = bridgeCall(
        bridge, QStringLiteral("tools/call"),
        {{QStringLiteral("name"), name}, {QStringLiteral("arguments"), args}});
    const QJsonArray content = reply.value(QStringLiteral("result")).toObject()
                                   .value(QStringLiteral("content")).toArray();
    return QJsonDocument::fromJson(
               content.at(0).toObject().value(QStringLiteral("text")).toString().toUtf8())
        .object();
}

// Forwarding blocks on a socket while the in-process server answers on this thread, so
// the bridge runs on its own thread and this one keeps the event loop turning.
QJsonObject bridgeToolOffThread(drift::mcp::StdioBridge &bridge, const QString &name,
                                const QJsonObject &args = {})
{
    QJsonObject result;
    std::atomic<bool> done{false};
    std::thread worker([&] {
        result = bridgeTool(bridge, name, args);
        done = true;
    });
    QElapsedTimer timer;
    timer.start();
    while (!done && timer.elapsed() < 20000)
        QCoreApplication::processEvents(QEventLoop::AllEvents, 50);
    worker.join();
    return result;
}

} // namespace

// With no editor running an agent must still see the whole tool list — launch_instance
// above all — rather than a dead server.
void McpTest::bridgeServesToolsWithoutInstance()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    qputenv("DRIFT_MCP_SESSION_DIR", dir.path().toUtf8());
    const auto restore = qScopeGuard([] { qunsetenv("DRIFT_MCP_SESSION_DIR"); });

    drift::mcp::StdioBridge bridge;
    const QJsonObject init = bridgeCall(bridge, QStringLiteral("initialize"));
    QVERIFY(init.value(QStringLiteral("result")).toObject()
                .value(QStringLiteral("instructions")).toString()
                .contains(QStringLiteral("use_instance")));

    const QJsonArray tools = bridgeCall(bridge, QStringLiteral("tools/list"))
                                 .value(QStringLiteral("result")).toObject()
                                 .value(QStringLiteral("tools")).toArray();
    QStringList names;
    for (const QJsonValue &tool : tools)
        names.append(tool.toObject().value(QStringLiteral("name")).toString());
    for (const QString &name : {QStringLiteral("catalog"), QStringLiteral("inspect"),
                                QStringLiteral("instances"), QStringLiteral("use_instance"),
                                QStringLiteral("launch_instance")})
        QVERIFY2(names.contains(name), qPrintable(name));

    const QJsonObject inspect = bridgeTool(bridge, QStringLiteral("inspect"));
    QCOMPARE(inspect.value(QStringLiteral("error")).toString(), QStringLiteral("no_instance"));
    QVERIFY(inspect.value(QStringLiteral("detail")).toString().contains(QStringLiteral("launch_instance")));

    const QJsonObject listed = bridgeTool(bridge, QStringLiteral("instances"));
    QVERIFY(listed.value(QStringLiteral("ok")).toBool());
    QVERIFY(listed.value(QStringLiteral("instances")).toArray().isEmpty());
}

// With two instances open, a bridge that guessed could put edits into the wrong project:
// it lists them and waits for use_instance, then forwards to the chosen one.
void McpTest::bridgeRefusesToGuessBetweenInstances()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    qputenv("DRIFT_MCP_SESSION_DIR", dir.path().toUtf8());
    const auto restore = qScopeGuard([] { qunsetenv("DRIFT_MCP_SESSION_DIR"); });

    AssetLibrary library;
    AppController state(&library);
    state.projectFile()->setProjectName(QStringLiteral("Mine"));
    state.mcp()->setEnabled(true);
    QVERIFY2(state.mcp()->running(), qPrintable(state.mcp()->error()));
    const auto stopServer = qScopeGuard([&] { state.mcp()->setEnabled(false); });

    QProcess sleeper;
    sleeper.start(QStringLiteral("sleep"), {QStringLiteral("30")});
    if (!sleeper.waitForStarted())
        QSKIP("needs a `sleep` process to stand in for a second instance");
    const auto stopSleeper = qScopeGuard([&] {
        sleeper.kill();
        sleeper.waitForFinished();
    });
    writeRegistryRecord(QDir(dir.path()), QStringLiteral("other.json"),
                        {{QStringLiteral("port"), 1},
                         {QStringLiteral("token"), QStringLiteral("other")},
                         {QStringLiteral("pid"), sleeper.processId()},
                         {QStringLiteral("projectName"), QStringLiteral("Theirs")},
                         {QStringLiteral("startedAt"), QDateTime::currentMSecsSinceEpoch() + 1000}});

    drift::mcp::StdioBridge bridge;
    const QJsonObject refused = bridgeTool(bridge, QStringLiteral("inspect"));
    QCOMPARE(refused.value(QStringLiteral("error")).toString(), QStringLiteral("no_instance"));
    const QString detail = refused.value(QStringLiteral("detail")).toString();
    QVERIFY2(detail.contains(QStringLiteral("Mine")) && detail.contains(QStringLiteral("Theirs")),
             qPrintable(detail));

    const QJsonArray rows = bridgeTool(bridge, QStringLiteral("instances"))
                                .value(QStringLiteral("instances")).toArray();
    QCOMPARE(rows.size(), 2);
    for (const QJsonValue &row : rows) {
        QVERIFY(!row.toObject().contains(QStringLiteral("token")));
        QVERIFY(!row.toObject().value(QStringLiteral("attached")).toBool());
    }

    QCOMPARE(bridgeTool(bridge, QStringLiteral("use_instance"), {{QStringLiteral("id"), 999999999}})
                 .value(QStringLiteral("error")).toString(),
             QStringLiteral("not_found"));

    const qint64 self = QCoreApplication::applicationPid();
    const QJsonObject chosen =
        bridgeTool(bridge, QStringLiteral("use_instance"), {{QStringLiteral("id"), self}});
    QVERIFY2(chosen.value(QStringLiteral("ok")).toBool(), qPrintable(QJsonDocument(chosen).toJson()));
    QCOMPARE(chosen.value(QStringLiteral("instance")).toObject().value(QStringLiteral("name")).toString(),
             QStringLiteral("Mine"));
    QCOMPARE(bridge.attached().pid, self);

    const QJsonObject inspected = bridgeToolOffThread(bridge, QStringLiteral("inspect"));
    QVERIFY2(inspected.contains(QStringLiteral("revision")),
             qPrintable(QJsonDocument(inspected).toJson()));
}

void McpTest::bridgeLaunchRejectsMissingProject()
{
    drift::mcp::StdioBridge bridge;
    const QJsonObject result =
        bridgeTool(bridge, QStringLiteral("launch_instance"),
                   {{QStringLiteral("project"), QStringLiteral("/nonexistent/drift-project.json")}});
    QCOMPARE(result.value(QStringLiteral("error")).toString(), QStringLiteral("not_found"));
}

void McpTest::bridgeNotificationBatchSendsNothing()
{
    drift::mcp::StdioBridge bridge;
    const QByteArray batch =
        R"([{"jsonrpc":"2.0","method":"notifications/initialized"},)"
        R"({"jsonrpc":"2.0","method":"notifications/initialized"}])";
    QVERIFY(bridge.handle(batch).isEmpty());
}

// An agent's instance runs next to the user's editor under the same settings profile: it
// must not reopen the user's last project, offer their crash recovery, or rewrite the
// recovery file or lastSessionPath the user's own next launch depends on.
void McpTest::isolatedSessionLeavesUserStateAlone()
{
    QStandardPaths::setTestModeEnabled(true);
    const QString org = QCoreApplication::organizationName();
    const QString app = QCoreApplication::applicationName();
    QCoreApplication::setOrganizationName(QStringLiteral("DriftMcpTest"));
    QCoreApplication::setApplicationName(QStringLiteral("DriftMcpTest"));
    const QString recoveryPath = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation)
        + QStringLiteral("/recovery/autosave.json");
    const auto restore = qScopeGuard([&] {
        QSettings().remove(QStringLiteral("lastSessionPath"));
        QFile::remove(recoveryPath);
        QCoreApplication::setOrganizationName(org);
        QCoreApplication::setApplicationName(app);
        QStandardPaths::setTestModeEnabled(false);
    });

    const QString userProject = QStringLiteral("/user/project.drift");
    QSettings().setValue(QStringLiteral("lastSessionPath"), userProject);
    QVERIFY(QDir().mkpath(QFileInfo(recoveryPath).absolutePath()));
    const QByteArray userRecovery =
        R"({"__recovery":{"originalPath":"/user/project.drift","projectName":"Users work"}})";
    {
        QFile file(recoveryPath);
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write(userRecovery);
    }

    AssetLibrary library;
    AppController state(&library);
    state.preferences()->setReopenLastProject(true);
    QVERIFY(state.projectFile()->recoveryAvailable());
    state.projectFile()->setIsolatedSession(true);
    QVERIFY(!state.projectFile()->recoveryAvailable());
    QVERIFY(!state.projectFile()->restoreLastSessionIfEnabled());

    state.projectFile()->setCurrentProjectPath(QStringLiteral("/agent/other.drift"));
    state.projectFile()->setDirty(true);
    state.projectFile()->flushRecoverySnapshot();
    state.projectFile()->newProject(); // deletes the recovery file in a normal session

    QCOMPARE(QSettings().value(QStringLiteral("lastSessionPath")).toString(), userProject);
    QFile file(recoveryPath);
    QVERIFY(file.open(QIODevice::ReadOnly));
    QCOMPARE(file.readAll(), userRecovery);
}

// launch_instance waits on these fields: registering is not the same as the startup
// project having opened, and a failed open has to be reported rather than look like success.
void McpTest::sessionRecordReportsProjectLoad()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    qputenv("DRIFT_MCP_SESSION_DIR", dir.path().toUtf8());
    const auto restore = qScopeGuard([] { qunsetenv("DRIFT_MCP_SESSION_DIR"); });

    AssetLibrary library;
    AppController state(&library);
    state.mcp()->setEnabled(true);
    QVERIFY2(state.mcp()->running(), qPrintable(state.mcp()->error()));
    const auto stopServer = qScopeGuard([&] { state.mcp()->setEnabled(false); });

    drift::mcp::SessionInfo record = drift::mcp::listSessions().value(0);
    QVERIFY(!record.loading);
    QVERIFY(!record.hasLoaded);

    const QString broken = dir.filePath(QStringLiteral("broken.json"));
    {
        QFile file(broken);
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write("{ not json");
    }
    QSignalSpy finished(state.projectFile(), &ProjectFileController::projectLoadFinished);
    state.projectFile()->loadProjectJson(QUrl::fromLocalFile(broken));
    QVERIFY(drift::mcp::listSessions().value(0).loading);
    QVERIFY(finished.wait(10000));

    record = drift::mcp::listSessions().value(0);
    QVERIFY(!record.loading);
    QVERIFY(record.hasLoaded);
    QVERIFY(!record.loadOk);
    QVERIFY(!record.loadMessage.isEmpty());
}

// Startup reclaims projects/<id> dirs that no recent or recovery snapshot names. Those say
// nothing about another Drift running beside this one — an isolated agent session writes
// neither — so with one alive the sweep must leave everything that might be its media.
void McpTest::extractionSweepSparesOtherInstances()
{
    QStandardPaths::setTestModeEnabled(true);
    const QString org = QCoreApplication::organizationName();
    const QString app = QCoreApplication::applicationName();
    QCoreApplication::setOrganizationName(QStringLiteral("DriftSweepTest"));
    QCoreApplication::setApplicationName(QStringLiteral("DriftSweepTest"));
    const QString base = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    const auto restore = qScopeGuard([&] {
        QDir(base).removeRecursively();
        QSettings().remove(QStringLiteral("recentProjects"));
        QCoreApplication::setOrganizationName(org);
        QCoreApplication::setApplicationName(app);
        QStandardPaths::setTestModeEnabled(false);
    });
    QSettings().remove(QStringLiteral("recentProjects"));
    QFile::remove(base + QStringLiteral("/recovery/autosave.json"));

    const QString orphan = base + QStringLiteral("/projects/other-instance-project");
    QVERIFY(QDir().mkpath(orphan));

    QProcess sleeper;
    sleeper.start(QStringLiteral("sleep"), {QStringLiteral("30")});
    if (!sleeper.waitForStarted())
        QSKIP("needs a `sleep` process to stand in for another instance");
    const QString marker =
        base + QStringLiteral("/instances/") + QString::number(sleeper.processId());
    QVERIFY(QDir().mkpath(QFileInfo(marker).absolutePath()));
    {
        QFile file(marker);
        QVERIFY(file.open(QIODevice::WriteOnly));
    }

    {
        AssetLibrary library;
        AppController state(&library);
    }
    QVERIFY(QDir(orphan).exists());

    // Once that instance is gone, its marker is pruned and the sweep runs as before.
    sleeper.kill();
    sleeper.waitForFinished();
    {
        AssetLibrary library;
        AppController state(&library);
    }
    QVERIFY(!QFile::exists(marker));
    QVERIFY(!QDir(orphan).exists());
}

// The sweep holds this from registering until its last deletion, so an instance starting
// meanwhile cannot register or extract anything until the sweep is over.
void McpTest::startupLockExcludesConcurrentStartup()
{
    QStandardPaths::setTestModeEnabled(true);
    const QString org = QCoreApplication::organizationName();
    const QString app = QCoreApplication::applicationName();
    QCoreApplication::setOrganizationName(QStringLiteral("DriftSweepTest"));
    QCoreApplication::setApplicationName(QStringLiteral("DriftSweepTest"));
    const auto restore = qScopeGuard([&] {
        QDir(QStandardPaths::writableLocation(QStandardPaths::AppDataLocation)).removeRecursively();
        QCoreApplication::setOrganizationName(org);
        QCoreApplication::setApplicationName(app);
        QStandardPaths::setTestModeEnabled(false);
    });

    auto first = drift::instances::lockStartup(1000);
    QVERIFY(first);
    QVERIFY(!drift::instances::lockStartup(200));
    first.reset();
    QVERIFY(drift::instances::lockStartup(1000));
}

// quit_instance is reachable over plain HTTP too, so the instance itself refuses to end the
// user's editor; an agent's own instance still keeps unsaved work unless told to discard it.
// (The accepting path quits the process, so it is exercised end to end, not here.)
void McpTest::quitInstanceOnlyEndsIsolatedSessions()
{
    AssetLibrary library;
    AppController state(&library);
    drift::mcp::McpDispatcher dispatcher(&state);

    QCOMPARE(dispatcher.applyOne(QStringLiteral("quit_instance"), {{QStringLiteral("discard"), true}})
                 .value(QStringLiteral("error")).toString(),
             QStringLiteral("not_isolated"));

    state.projectFile()->setIsolatedSession(true);
    state.projectFile()->setDirty(true);
    QCOMPARE(dispatcher.applyOne(QStringLiteral("quit_instance"), {})
                 .value(QStringLiteral("error")).toString(),
             QStringLiteral("unsaved_changes"));
}

void McpTest::bridgeCloseRefusesUsersEditor()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    qputenv("DRIFT_MCP_SESSION_DIR", dir.path().toUtf8());
    const auto restore = qScopeGuard([] { qunsetenv("DRIFT_MCP_SESSION_DIR"); });

    AssetLibrary library;
    AppController state(&library);
    state.mcp()->setEnabled(true);
    QVERIFY2(state.mcp()->running(), qPrintable(state.mcp()->error()));
    const auto stopServer = qScopeGuard([&] { state.mcp()->setEnabled(false); });

    drift::mcp::StdioBridge bridge;
    const QJsonObject refused = bridgeTool(bridge, QStringLiteral("close_instance"),
                                           {{QStringLiteral("id"), QCoreApplication::applicationPid()}});
    QCOMPARE(refused.value(QStringLiteral("error")).toString(), QStringLiteral("not_isolated"));
    QCOMPARE(bridgeTool(bridge, QStringLiteral("close_instance"), {{QStringLiteral("id"), 999999999}})
                 .value(QStringLiteral("error")).toString(),
             QStringLiteral("not_found"));
    QVERIFY(!drift::mcp::listSessions().value(0).isolated);
}

void McpTest::serverRequiresBearerToken()
{
    QTemporaryDir dir;
    qputenv("DRIFT_MCP_SESSION_PATH", dir.filePath(QStringLiteral("s.json")).toUtf8());
    AssetLibrary library;
    AppController state(&library);
    state.mcp()->setEnabled(true);
    QVERIFY2(state.mcp()->running(), qPrintable(state.mcp()->error()));
    int status = 0;
    httpPost(quint16(state.mcp()->port()), {},
             QJsonDocument(rpc(QStringLiteral("ping"))).toJson(QJsonDocument::Compact), &status);
    QCOMPARE(status, 401);
    state.mcp()->setEnabled(false);
    QVERIFY(!state.mcp()->running());
    qunsetenv("DRIFT_MCP_SESSION_PATH");
}

void McpTest::serverInitializeWithToken()
{
    QTemporaryDir dir;
    qputenv("DRIFT_MCP_SESSION_PATH", dir.filePath(QStringLiteral("s.json")).toUtf8());
    AssetLibrary library;
    AppController state(&library);
    state.mcp()->setEnabled(true);
    QVERIFY(state.mcp()->running());
    int status = 0;
    const QByteArray auth = "Bearer " + state.mcp()->token().toUtf8();
    const QByteArray body = httpPost(
        quint16(state.mcp()->port()), auth,
        QJsonDocument(rpc(QStringLiteral("initialize"))).toJson(QJsonDocument::Compact), &status);
    QCOMPARE(status, 200);
    const auto doc = QJsonDocument::fromJson(body);
    QCOMPARE(doc.object().value(QStringLiteral("result")).toObject()
                 .value(QStringLiteral("serverInfo")).toObject()
                 .value(QStringLiteral("name")).toString(),
             QStringLiteral("dafin"));
    QVERIFY(QFile::exists(dir.filePath(QStringLiteral("s.json"))));
    state.mcp()->setEnabled(false);
    QVERIFY(!QFile::exists(dir.filePath(QStringLiteral("s.json"))));
    qunsetenv("DRIFT_MCP_SESSION_PATH");
}

void McpTest::serverNotificationReturns202()
{
    QTemporaryDir dir;
    qputenv("DRIFT_MCP_SESSION_PATH", dir.filePath(QStringLiteral("s.json")).toUtf8());
    AssetLibrary library;
    AppController state(&library);
    state.mcp()->setEnabled(true);
    QVERIFY2(state.mcp()->running(), qPrintable(state.mcp()->error()));
    int status = 0;
    const QByteArray auth = "Bearer " + state.mcp()->token().toUtf8();
    const QJsonObject note{
        {QStringLiteral("jsonrpc"), QStringLiteral("2.0")},
        {QStringLiteral("method"), QStringLiteral("notifications/initialized")},
    };
    httpPost(quint16(state.mcp()->port()), auth, QJsonDocument(note).toJson(QJsonDocument::Compact),
             &status);
    QCOMPARE(status, 202);
    state.mcp()->setEnabled(false);
    qunsetenv("DRIFT_MCP_SESSION_PATH");
}

// The monitor only reports what Dafin measures: calls, time, failures, repeated failures and
// the size of Dafin's own replies. A call counts as a retry only when the same tool with the
// same arguments had just failed.
void McpTest::usageCountsCallsRetriesAndReplySizes()
{
    drift::mcp::McpUsage usage;
    const QJsonObject textResult{
        {QStringLiteral("content"),
         QJsonArray{QJsonObject{{QStringLiteral("type"), QStringLiteral("text")},
                                {QStringLiteral("text"), QStringLiteral("12345678")}}}},
    };
    const QJsonObject imageResult{
        {QStringLiteral("content"),
         QJsonArray{QJsonObject{{QStringLiteral("type"), QStringLiteral("image")},
                                {QStringLiteral("data"), QStringLiteral("AAAA")}},
                    QJsonObject{{QStringLiteral("type"), QStringLiteral("text")},
                                {QStringLiteral("text"), QStringLiteral("ab")}}}},
    };
    const QJsonObject argsA{{QStringLiteral("clip"), QStringLiteral("a")}};
    const QJsonObject argsB{{QStringLiteral("clip"), QStringLiteral("b")}};

    usage.record(QStringLiteral("apply"), argsA, textResult, false, 40);
    usage.record(QStringLiteral("apply"), argsB, textResult, false, 10); // other args: not a retry
    usage.record(QStringLiteral("apply"), argsA, textResult, true, 20);  // same args after a failure
    usage.record(QStringLiteral("apply"), argsA, textResult, true, 20);  // the failure was cleared
    usage.record(QStringLiteral("frames"), {}, imageResult, true, 300);

    const QVariantMap totals = usage.totals();
    QCOMPARE(totals.value(QStringLiteral("calls")).toInt(), 5);
    QCOMPARE(totals.value(QStringLiteral("errors")).toInt(), 2);
    QCOMPARE(totals.value(QStringLiteral("retries")).toInt(), 1);
    QCOMPARE(totals.value(QStringLiteral("totalMs")).toInt(), 390);
    QCOMPARE(totals.value(QStringLiteral("textBytes")).toInt(), 4 * 8 + 2);
    QCOMPARE(totals.value(QStringLiteral("imageBytes")).toInt(), 4);
    QCOMPARE(totals.value(QStringLiteral("approxTokens")).toInt(), (4 * 8 + 2 + 3) / 4);

    const QVariantList rows = usage.rows();
    QCOMPARE(rows.size(), 2);
    QCOMPARE(rows.at(0).toMap().value(QStringLiteral("tool")).toString(), QStringLiteral("apply"));
    QCOMPARE(rows.at(0).toMap().value(QStringLiteral("maxMs")).toInt(), 40);
    QCOMPARE(rows.at(0).toMap().value(QStringLiteral("avgMs")).toInt(), 22);
    QVERIFY(usage.report().contains(QStringLiteral("not sent to Dafin")));

    usage.reset();
    QVERIFY(usage.isEmpty());
    QCOMPARE(usage.totals().value(QStringLiteral("calls")).toInt(), 0);
}

void McpTest::usageNamesTheClientAndMeasuresServerCalls()
{
    QTemporaryDir dir;
    qputenv("DRIFT_MCP_SESSION_PATH", dir.filePath(QStringLiteral("s.json")).toUtf8());
    AssetLibrary library;
    AppController state(&library);
    state.mcp()->setEnabled(true);
    QVERIFY2(state.mcp()->running(), qPrintable(state.mcp()->error()));
    const quint16 port = quint16(state.mcp()->port());
    const QByteArray auth = "Bearer " + state.mcp()->token().toUtf8();
    QVERIFY(state.mcp()->usageClient().isEmpty());

    int status = 0;
    httpPost(port, auth,
             QJsonDocument(rpc(QStringLiteral("initialize"),
                               {{QStringLiteral("clientInfo"),
                                 QJsonObject{{QStringLiteral("name"), QStringLiteral("test-client")},
                                             {QStringLiteral("version"), QStringLiteral("1.2")}}}}))
                 .toJson(QJsonDocument::Compact),
             &status);
    QCOMPARE(status, 200);
    QCOMPARE(state.mcp()->usageClient(), QStringLiteral("test-client 1.2"));

    httpPost(port, auth,
             QJsonDocument(rpc(QStringLiteral("tools/call"),
                               {{QStringLiteral("name"), QStringLiteral("catalog")},
                                {QStringLiteral("arguments"),
                                 QJsonObject{{QStringLiteral("brief"), true}}}}))
                 .toJson(QJsonDocument::Compact),
             &status);
    QCOMPARE(status, 200);
    const QVariantMap totals = state.mcp()->usageTotals();
    QCOMPARE(totals.value(QStringLiteral("calls")).toInt(), 1);
    QCOMPARE(totals.value(QStringLiteral("errors")).toInt(), 0);
    QVERIFY(totals.value(QStringLiteral("textBytes")).toInt() > 0);
    QCOMPARE(state.mcp()->usageRows().at(0).toMap().value(QStringLiteral("tool")).toString(),
             QStringLiteral("catalog"));

    state.mcp()->resetUsage();
    QCOMPARE(state.mcp()->usageTotals().value(QStringLiteral("calls")).toInt(), 0);
    state.mcp()->setEnabled(false);
    qunsetenv("DRIFT_MCP_SESSION_PATH");
}

// Web access is the one way to reach the editor without the bearer token, so it has to be
// closed by default, closed again by the switch, and answer only for the right secret.
void McpTest::webAccessOpensOnlyTheSecretPathWhileOn()
{
    QTemporaryDir dir;
    qputenv("DRIFT_MCP_SESSION_PATH", dir.filePath(QStringLiteral("s.json")).toUtf8());
    AssetLibrary library;
    AppController state(&library);
    state.mcp()->setEnabled(true);
    QVERIFY2(state.mcp()->running(), qPrintable(state.mcp()->error()));
    const quint16 port = quint16(state.mcp()->port());
    const QByteArray ping =
        QJsonDocument(rpc(QStringLiteral("initialize"))).toJson(QJsonDocument::Compact);

    QVERIFY(!state.mcp()->webAccess());
    QVERIFY(state.mcp()->webPath().isEmpty());
    QVERIFY(state.mcp()->chatGptUrl(QStringLiteral("https://x.example.com")).isEmpty());

    state.mcp()->setWebAccess(true);
    QVERIFY(state.mcp()->webAccess());
    const QString path = state.mcp()->webPath();
    QVERIFY(path.startsWith(QStringLiteral("/w/")));
    QVERIFY(path.endsWith(QStringLiteral("/mcp")));

    int status = 0;
    httpPost(port, {}, ping, &status, path.toUtf8());
    QCOMPARE(status, 200);
    httpPost(port, {}, ping, &status, "/w/not-the-secret/mcp");
    QCOMPARE(status, 404);
    // The secret opens the homepage endpoint only, never a pinned toolbox.
    httpPost(port, {}, ping, &status, path.toUtf8().chopped(4) + "/mcp/timeline");
    QCOMPARE(status, 404);
    // The plain path still wants the token.
    httpPost(port, {}, ping, &status);
    QCOMPARE(status, 401);

    QCOMPARE(state.mcp()->chatGptUrl(QStringLiteral("https://abc.trycloudflare.com/")),
             QStringLiteral("https://abc.trycloudflare.com") + path);
    QVERIFY(state.mcp()->chatGptUrl(QStringLiteral("http://abc.trycloudflare.com")).isEmpty());
    QVERIFY(state.mcp()->chatGptUrl(QStringLiteral("not an address")).isEmpty());

    // A new key replaces the secret too: the old address stops working.
    state.mcp()->rotateToken();
    httpPost(port, {}, ping, &status, path.toUtf8());
    QCOMPARE(status, 404);
    httpPost(port, {}, ping, &status, state.mcp()->webPath().toUtf8());
    QCOMPARE(status, 200);

    const QString openPath = state.mcp()->webPath();
    state.mcp()->setWebAccess(false);
    QVERIFY(state.mcp()->webPath().isEmpty());
    httpPost(port, {}, ping, &status, openPath.toUtf8());
    QCOMPARE(status, 404);

    // Turning access off also forgets web access.
    state.mcp()->setWebAccess(true);
    state.mcp()->setEnabled(false);
    QVERIFY(!state.mcp()->webAccess());
    qunsetenv("DRIFT_MCP_SESSION_PATH");
}

// A model name ends up in a command the user pastes into a terminal.
void McpTest::launchCommandsKeepToKnownModelNames()
{
    AssetLibrary library;
    AppController state(&library);
    McpController *mcp = state.mcp();
    const QString claudeBefore = mcp->assistantModel();
    const QString codexBefore = mcp->codexModel();

    mcp->setAssistantModel(QString());
    QCOMPARE(mcp->claudeLaunchCommand(), QStringLiteral("claude"));
    mcp->setAssistantModel(QStringLiteral("sonnet"));
    QCOMPARE(mcp->claudeLaunchCommand(), QStringLiteral("claude --model sonnet"));
    mcp->setAssistantModel(QStringLiteral("sonnet; rm -rf ~"));
    QCOMPARE(mcp->assistantModel(), QStringLiteral("sonnet"));

    mcp->setCodexModel(QString());
    QCOMPARE(mcp->codexLaunchCommand(), QStringLiteral("codex"));
    mcp->setCodexModel(QStringLiteral("some-model_1.5"));
    QCOMPARE(mcp->codexLaunchCommand(), QStringLiteral("codex --model some-model_1.5"));
    mcp->setCodexModel(QStringLiteral("x; rm -rf ~"));
    QCOMPARE(mcp->codexModel(), QStringLiteral("some-model_1.5"));
    mcp->setCodexModel(QStringLiteral("a b"));
    QCOMPARE(mcp->codexModel(), QStringLiteral("some-model_1.5"));

    mcp->setAssistantModel(claudeBefore);
    mcp->setCodexModel(codexBefore);
}

// Regression for the constructor starting the server itself: that raced headless mode's
// own --mcp-port/--mcp-token setup (the later start() was a same-instance no-op against
// the wrong port/token) and started HTTP even for a stdio-only headless run. Construction
// must only load the preference; only applyStartOnLaunch() (the GUI's own call) may
// act on it.
void McpTest::mcpStartOnLaunchAppliesOnlyWhenInvoked()
{
    // Without an organization name QSettings can't write on Windows.
    const QString org = QCoreApplication::organizationName();
    const QString app = QCoreApplication::applicationName();
    QCoreApplication::setOrganizationName(QStringLiteral("DriftMcpTest"));
    QCoreApplication::setApplicationName(QStringLiteral("DriftMcpTest"));
    const auto restore = qScopeGuard([&] {
        QSettings().remove(QStringLiteral("mcp/startOnLaunch"));
        QCoreApplication::setOrganizationName(org);
        QCoreApplication::setApplicationName(app);
    });
    QTemporaryDir dir;
    qputenv("DRIFT_MCP_SESSION_PATH", dir.filePath(QStringLiteral("s.json")).toUtf8());
    QSettings().setValue(QStringLiteral("mcp/startOnLaunch"), true);

    AssetLibrary library;
    AppController state(&library);
    QVERIFY(state.mcp()->startOnLaunch());
    QVERIFY(!state.mcp()->running());

    state.mcp()->applyStartOnLaunch();
    QVERIFY2(state.mcp()->running(), qPrintable(state.mcp()->error()));

    state.mcp()->setEnabled(false);
    qunsetenv("DRIFT_MCP_SESSION_PATH");
}

// The preference is a standing intent to reopen access unattended, so an explicit
// "turn access off" has to clear it — otherwise the very next launch would reopen access
// nobody currently wants, silently.
void McpTest::mcpDisablingResetsStartOnLaunch()
{
    // Without an organization name QSettings can't write on Windows.
    const QString org = QCoreApplication::organizationName();
    const QString app = QCoreApplication::applicationName();
    QCoreApplication::setOrganizationName(QStringLiteral("DriftMcpTest"));
    QCoreApplication::setApplicationName(QStringLiteral("DriftMcpTest"));
    const auto restore = qScopeGuard([&] {
        QSettings().remove(QStringLiteral("mcp/startOnLaunch"));
        QCoreApplication::setOrganizationName(org);
        QCoreApplication::setApplicationName(app);
    });
    QTemporaryDir dir;
    qputenv("DRIFT_MCP_SESSION_PATH", dir.filePath(QStringLiteral("s.json")).toUtf8());
    QSettings().remove(QStringLiteral("mcp/startOnLaunch"));

    AssetLibrary library;
    AppController state(&library);
    state.mcp()->setEnabled(true);
    state.mcp()->setStartOnLaunch(true);
    QVERIFY(state.mcp()->startOnLaunch());
    QVERIFY(QSettings().value(QStringLiteral("mcp/startOnLaunch")).toBool());

    state.mcp()->setEnabled(false);
    QVERIFY(!state.mcp()->startOnLaunch());
    QVERIFY(!QSettings().value(QStringLiteral("mcp/startOnLaunch")).toBool());

    qunsetenv("DRIFT_MCP_SESSION_PATH");
}

void McpTest::applyUnknownOp()
{
    AssetLibrary library;
    AppController state(&library);
    drift::mcp::McpDispatcher dispatcher(&state);
    const QJsonObject result =
        dispatcher.applyOne(QStringLiteral("not_real"), {});
    QCOMPARE(result.value(QStringLiteral("ok")).toBool(), false);
    QCOMPARE(result.value(QStringLiteral("error")).toString(), QStringLiteral("unknown_op"));
}

void McpTest::depthToolsSampleAndClear()
{
    AssetLibrary library;
    AppController state(&library);
    drift::mcp::McpDispatcher dispatcher(&state);
    state.addTextClip(QStringLiteral("Deep"), 0.0);
    const int track = state.selectedTrack();
    const int clip = state.selectedClip();
    const QString id = state.mcp()->compactClip(track, clip).value(QStringLiteral("id")).toString();
    const QJsonObject at{{QStringLiteral("clip"), id}, {QStringLiteral("x"), 0.25},
                         {QStringLiteral("y"), 0.5}};

    QJsonObject result = dispatcher.applyOne(QStringLiteral("sample_depth"), at);
    QVERIFY(!result.value(QStringLiteral("ok")).toBool());
    QCOMPARE(result.value(QStringLiteral("error")).toString(), QStringLiteral("no_depth"));

    // Left half near, right half far.
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString depthPath = dir.filePath(QStringLiteral("text.driftdepth"));
    {
        drift::DepthSidecarWriter writer;
        QString error;
        QVERIFY(writer.open(depthPath, QSize(16, 8), QStringLiteral("test"), &error));
        std::vector<float> disparity(16 * 8);
        for (int y = 0; y < 8; ++y)
            for (int x = 0; x < 16; ++x)
                disparity[size_t(y * 16 + x)] = x < 8 ? 1.0f : 0.0f;
        QVERIFY(writer.writeFrame(0, disparity.data(), &error));
        QVERIFY2(writer.finish(&error), qPrintable(error));
    }
    state.project()->tracks()[track].clips[clip].depthPath = depthPath;

    result = dispatcher.applyOne(QStringLiteral("sample_depth"), at);
    QVERIFY2(result.value(QStringLiteral("ok")).toBool(), qPrintable(QJsonDocument(result).toJson()));
    QVERIFY(result.value(QStringLiteral("depth")).toDouble() > 0.99);
    QJsonObject far = at;
    far.insert(QStringLiteral("x"), 0.9);
    far.insert(QStringLiteral("time"), 0.5);
    QVERIFY(dispatcher.applyOne(QStringLiteral("sample_depth"), far)
                .value(QStringLiteral("depth")).toDouble() < 0.01);

    QVERIFY(dispatcher.applyOne(QStringLiteral("clear_depth"), {{QStringLiteral("clip"), id}})
                .value(QStringLiteral("ok")).toBool());
    QVERIFY(state.project()->tracks().at(track).clips.at(clip).depthPath.isEmpty());

    // Behind Subject's clip is chosen by id through set_effect_param.
    QVERIFY(dispatcher.applyOne(QStringLiteral("add_effect"),
                                {{QStringLiteral("clip"), id}, {QStringLiteral("effect"), QStringLiteral("depth.occlude")}})
                .value(QStringLiteral("ok")).toBool());
    const QJsonObject pick = dispatcher.applyOne(
        QStringLiteral("set_effect_param"),
        {{QStringLiteral("clip"), id}, {QStringLiteral("index"), 0},
         {QStringLiteral("key"), QStringLiteral("target")}, {QStringLiteral("value"), id}});
    QVERIFY2(pick.value(QStringLiteral("ok")).toBool(), qPrintable(QJsonDocument(pick).toJson()));
    QCOMPARE(state.effectClipTarget(track, clip, 0, QStringLiteral("target"))
                 .value(QStringLiteral("id")).toString(), id);

    // A text clip has no pixels to estimate, and the test environment has no model either way.
    QVERIFY(!dispatcher.applyOne(QStringLiteral("estimate_depth"), {{QStringLiteral("clip"), id}})
                 .value(QStringLiteral("ok")).toBool());
}

void McpTest::applyBatchStopsAndUndoRevertsPrefix()
{
    AssetLibrary library;
    AppController state(&library);
    state.addTextClip(QStringLiteral("Hello"), 0.0);
    const int track = state.selectedTrack();
    const int clip = state.selectedClip();
    QVERIFY(track >= 0);
    const QString id = state.mcp()->compactClip(track, clip).value(QStringLiteral("id")).toString();
    QVERIFY(!id.isEmpty());

    drift::mcp::McpDispatcher dispatcher(&state);
    const QJsonObject batch = dispatcher.apply(QJsonObject{
        {QStringLiteral("ops"),
         QJsonArray{
             QJsonObject{{QStringLiteral("tool"), QStringLiteral("set_duration")},
                         {QStringLiteral("args"),
                          QJsonObject{{QStringLiteral("clip"), id},
                                      {QStringLiteral("duration"), 2.0}}}},
             QJsonObject{{QStringLiteral("tool"), QStringLiteral("not_real")},
                         {QStringLiteral("args"), QJsonObject{}}},
         }},
    });
    QCOMPARE(batch.value(QStringLiteral("ok")).toBool(), false);
    QCOMPARE(batch.value(QStringLiteral("error")).toString(), QStringLiteral("apply_failed"));
    QCOMPARE(batch.value(QStringLiteral("stopped")).toInt(), 1);
    QCOMPARE(state.mcp()->compactClip(track, clip).value(QStringLiteral("duration")).toDouble(), 2.0);

    QVERIFY(state.undoAvailable());
    state.undo();
    QVERIFY(state.mcp()->compactClip(track, clip).value(QStringLiteral("duration")).toDouble() > 2.0);
}

// A lane the person locked is not a destination, for the agent any more than for a drag. Locks
// arrive with an imported Filmora or Premiere project (FilmoraProjectParser reads `lock`), and
// only stackPlan() was reading the flag: place_clip and assemble wrote straight through it.
void McpTest::lockedTrackRefusesPlacementAndAssembly()
{
    AssetLibrary library;
    AppController state(&library);
    drift::mcp::McpDispatcher dispatcher(&state);

    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString path = dir.filePath(QStringLiteral("still.png"));
    QImage image(8, 8, QImage::Format_RGB32);
    image.fill(Qt::red);
    QVERIFY(image.save(path));
    const QJsonObject imported = dispatcher.applyOne(QStringLiteral("import_media"),
                                                     {{QStringLiteral("paths"), QJsonArray{path}}});
    QVERIFY2(imported.value(QStringLiteral("ok")).toBool(),
             qPrintable(QJsonDocument(imported).toJson(QJsonDocument::Compact)));
    const QJsonArray rows = dispatcher.applyOne(QStringLiteral("list_assets"), {})
                                .value(QStringLiteral("assets")).toArray();
    QCOMPARE(rows.size(), 1);
    const QString asset = rows.at(0).toObject().value(QStringLiteral("id")).toString();
    QVERIFY(!asset.isEmpty());

    // The lane this still would have landed on, locked before anything is placed. A new project
    // starts without a lane that takes pictures, so one is added first.
    bool hasImageLane = false;
    for (int i = 0; i < state.project()->tracks().size(); ++i)
        hasImageLane = hasImageLane || state.trackAcceptsKind(i, QStringLiteral("image"));
    if (!hasImageLane) {
        drift::Track lane{.type = drift::TrackType::Shape};
        lane.id = QStringLiteral("image-lane");
        state.project()->tracks().append(lane);
    }
    int target = -1;
    for (int i = 0; i < state.project()->tracks().size(); ++i) {
        if (state.trackAcceptsKind(i, QStringLiteral("image"))) {
            target = i;
            break;
        }
    }
    QVERIFY(target >= 0);
    state.project()->tracks()[target].locked = true;
    const int revision = state.mcp()->revision();

    // Asked for by name: refused, and refused before anything is written.
    const QJsonObject refused = dispatcher.applyOne(QStringLiteral("place_clip"),
                                                    {{QStringLiteral("asset"), asset},
                                                     {QStringLiteral("track"), target},
                                                     {QStringLiteral("at"), 0.0}});
    QCOMPARE(refused.value(QStringLiteral("ok")).toBool(), false);
    QCOMPARE(refused.value(QStringLiteral("error")).toString(), QStringLiteral("type_mismatch"));
    QVERIFY(state.project()->tracks().at(target).clips.isEmpty());
    QCOMPARE(state.mcp()->revision(), revision);
    QVERIFY(!state.undoAvailable());

    // Chosen automatically: the locked lane is skipped and a usable one is made, rather than
    // the clip being written into it.
    const QJsonObject placed = dispatcher.applyOne(QStringLiteral("place_clip"),
                                                   {{QStringLiteral("asset"), asset},
                                                    {QStringLiteral("at"), 0.0}});
    QVERIFY2(placed.value(QStringLiteral("ok")).toBool(),
             qPrintable(QJsonDocument(placed).toJson(QJsonDocument::Compact)));
    QVERIFY(!placed.value(QStringLiteral("id")).toString().isEmpty());
    // Wherever the usable lane ended up, nothing was added to the locked one. Placing a clip
    // inserts a lane, so the locked lane's index has moved — it is found by its flag.
    int lockedNow = -1;
    for (int i = 0; i < state.project()->tracks().size(); ++i) {
        if (state.project()->tracks().at(i).locked) {
            QVERIFY(state.project()->tracks().at(i).clips.isEmpty());
            lockedNow = i;
        }
    }
    QVERIFY(lockedNow >= 0);

    // assemble refuses the same destination, and does it before the batch opens.
    const int beforeAssemble = state.mcp()->revision();
    const QJsonObject assembleRefused = dispatcher.applyOne(
        QStringLiteral("assemble"),
        {{QStringLiteral("edl"), QJsonArray{QJsonObject{{QStringLiteral("asset"), asset},
                                                        {QStringLiteral("start"), 0.0},
                                                        {QStringLiteral("end"), 1.0}}}},
         {QStringLiteral("track"), lockedNow}});
    QCOMPARE(assembleRefused.value(QStringLiteral("ok")).toBool(), false);
    QCOMPARE(assembleRefused.value(QStringLiteral("error")).toString(), QStringLiteral("type_mismatch"));
    QCOMPARE(state.mcp()->revision(), beforeAssemble);
}

// A batch whose ops all refused has written nothing, so it must announce nothing. endBatch used
// to settle unconditionally, which bumped the edit revision every client polls and made a
// refusal indistinguishable from a successful edit.
void McpTest::aRefusedBatchDoesNotAdvertiseAnEdit()
{
    AssetLibrary library;
    AppController state(&library);
    state.addTextClip(QStringLiteral("Hello"), 0.0);
    drift::mcp::McpDispatcher dispatcher(&state);

    const int revision = state.mcp()->revision();
    const bool couldUndo = state.undoAvailable();
    const QJsonObject batch = dispatcher.apply(QJsonObject{
        {QStringLiteral("ops"),
         QJsonArray{QJsonObject{{QStringLiteral("tool"), QStringLiteral("not_real")},
                                {QStringLiteral("args"), QJsonObject{}}}}}});
    QCOMPARE(batch.value(QStringLiteral("ok")).toBool(), false);
    QCOMPARE(batch.value(QStringLiteral("stopped")).toInt(), 0);
    QCOMPARE(state.mcp()->revision(), revision);
    QCOMPARE(state.undoAvailable(), couldUndo);

    // A batch that does write still settles and still announces itself.
    const QString id = state.mcp()->clipId(state.selectedTrack(), state.selectedClip());
    QVERIFY(!id.isEmpty());
    const QJsonObject real = dispatcher.apply(QJsonObject{
        {QStringLiteral("ops"),
         QJsonArray{QJsonObject{{QStringLiteral("tool"), QStringLiteral("set_duration")},
                                {QStringLiteral("args"), QJsonObject{{QStringLiteral("clip"), id},
                                                                     {QStringLiteral("duration"), 2.0}}}}}}});
    QVERIFY2(real.value(QStringLiteral("ok")).toBool(),
             qPrintable(QJsonDocument(real).toJson(QJsonDocument::Compact)));
    QVERIFY(state.mcp()->revision() > revision);
    QVERIFY(state.undoAvailable());
}

// One writer at a time. While a gesture is held the project is part way through the person's
// edit and the undo baseline is theirs, so an agent write waits instead of publishing into it.
void McpTest::agentWritesWaitForAManualGesture()
{
    AssetLibrary library;
    AppController state(&library);
    state.addTextClip(QStringLiteral("Hello"), 0.0);
    drift::mcp::McpDispatcher dispatcher(&state);
    const QString id = state.mcp()->clipId(state.selectedTrack(), state.selectedClip());
    QVERIFY(!id.isEmpty());

    state.beginPreviewDrag(QStringLiteral("Speed changed"));
    const QJsonObject refused = dispatcher.applyOne(QStringLiteral("set_duration"),
                                                    {{QStringLiteral("clip"), id},
                                                     {QStringLiteral("duration"), 2.0}});
    QCOMPARE(refused.value(QStringLiteral("ok")).toBool(), false);
    QCOMPARE(refused.value(QStringLiteral("error")).toString(), QStringLiteral("busy"));
    // Reading is untouched, so the agent can still look at the project while it waits. Through
    // applyOne, the same gate the write just hit.
    QVERIFY(dispatcher.applyOne(QStringLiteral("list_assets"), {})
                .value(QStringLiteral("ok")).toBool());
    QVERIFY(dispatcher.inspect({}).value(QStringLiteral("ok")).toBool());

    state.commitPreviewDrag();
    const QJsonObject done = dispatcher.applyOne(QStringLiteral("set_duration"),
                                                 {{QStringLiteral("clip"), id},
                                                  {QStringLiteral("duration"), 2.0}});
    QVERIFY2(done.value(QStringLiteral("ok")).toBool(),
             qPrintable(QJsonDocument(done).toJson(QJsonDocument::Compact)));
}

// endBatch cleans up a gesture it opened itself, and leaves alone one the person is holding.
// Clearing theirs used to discard their gesture's baseline silently: the writes they had
// already made stopped being undoable, and their release then rolled the project back over
// whatever the batch had just published.
void McpTest::aBatchEndsOnlyTheGestureItStarted()
{
    AssetLibrary library;
    AppController state(&library);
    state.addTextClip(QStringLiteral("Hello"), 0.0);

    state.beginPreviewDrag(QStringLiteral("Speed changed"));
    QVERIFY(state.previewDragActive());
    const int grabbedTrack = state.previewDragTrack();
    QVERIFY(grabbedTrack >= 0);
    // A background job's batch (a scene split or a caption run finishing) closing mid-gesture.
    state.mcp()->beginBatch();
    state.mcp()->endBatch(QStringLiteral("Split at scene changes"), false);
    QVERIFY(state.previewDragActive());
    QCOMPARE(state.previewDragTrack(), grabbedTrack);
    state.commitPreviewDrag();

    // A gesture the batch itself opened is still its own to close.
    state.mcp()->beginBatch();
    state.beginPreviewDrag(QStringLiteral("Mask changed"));
    QVERIFY(state.previewDragActive());
    state.mcp()->endBatch(QStringLiteral("MCP: set_mask"), false);
    QVERIFY(!state.previewDragActive());
}

void McpTest::inspectIsCompact()
{
    AssetLibrary library;
    AppController state(&library);
    state.addTextClip(QStringLiteral("Hello"), 0.0);
    drift::mcp::McpDispatcher dispatcher(&state);
    const QJsonObject summary = dispatcher.inspect({});
    QVERIFY(summary.value(QStringLiteral("ok")).toBool());
    QVERIFY(summary.contains(QStringLiteral("tracks")));
    QVERIFY(summary.contains(QStringLiteral("overlap")));
    QCOMPARE(summary.value(QStringLiteral("overlap")).toBool(), false);
    QVERIFY(!summary.contains(QStringLiteral("work_in")));
    QVERIFY(!summary.toVariantMap().contains(QStringLiteral("effects")));
    QCOMPARE(summary.value(QStringLiteral("path")).toString(), QString());
    QCOMPARE(summary.value(QStringLiteral("dirty")).toBool(), true);
    QVERIFY(summary.contains(QStringLiteral("background")));
    QVERIFY(summary.contains(QStringLiteral("export")));
    QVERIFY(!summary.contains(QStringLiteral("package")));
    const QJsonObject withClips = dispatcher.inspect({{QStringLiteral("clips"), true}});
    const QJsonArray tracks = withClips.value(QStringLiteral("tracks")).toArray();
    QVERIFY(!tracks.isEmpty());
    QVERIFY(tracks.at(0).toObject().contains(QStringLiteral("items")));
}

namespace {

QByteArray readFile(const QString &path)
{
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
}

QJsonObject firstItemOfKind(const QJsonObject &inspect, const QString &kind)
{
    const QJsonArray tracks = inspect.value(QStringLiteral("tracks")).toArray();
    for (const QJsonValue &t : tracks) {
        const QJsonArray items = t.toObject().value(QStringLiteral("items")).toArray();
        for (const QJsonValue &item : items) {
            if (item.toObject().value(QStringLiteral("kind")).toString() == kind)
                return item.toObject();
        }
    }
    return {};
}

int serialisedSize(const QJsonObject &o)
{
    return QJsonDocument(o).toJson(QJsonDocument::Compact).size();
}

} // namespace

void McpTest::inspectDetailRowIsCompact()
{
    AssetLibrary library;
    AppController state(&library);
    drift::mcp::McpDispatcher dispatcher(&state);

    QVERIFY(dispatcher.applyOne(QStringLiteral("add_text"),
                                {{QStringLiteral("text"), QStringLiteral("Hello")},
                                 {QStringLiteral("at"), 0.0}})
                .value(QStringLiteral("ok"))
                .toBool());
    const QJsonArray shapes = dispatcher.applyOne(QStringLiteral("list_shapes"), {})
                                  .value(QStringLiteral("shapes"))
                                  .toArray();
    if (!shapes.isEmpty()) {
        QVERIFY(dispatcher.applyOne(QStringLiteral("add_shape"),
                                    {{QStringLiteral("shape"),
                                      shapes.at(0).toObject().value(QStringLiteral("id")).toString()},
                                     {QStringLiteral("at"), 10.0}})
                    .value(QStringLiteral("ok"))
                    .toBool());
    }
    drift::Track videoTrack{.type = drift::TrackType::Video};
    drift::Clip video;
    video.id = QStringLiteral("plain-video");
    video.type = drift::ClipType::Video;
    video.name = QStringLiteral("clip.mp4");
    video.path = QStringLiteral("/nonexistent/clip.mp4");
    video.timelineStart = drift::secondsToUs(20.0);
    video.timelineDuration = drift::secondsToUs(5.0);
    video.srcOut = drift::secondsToUs(5.0);
    videoTrack.clips.append(video);
    state.project()->tracks().append(videoTrack);

    const QJsonObject inspect = dispatcher.inspect(
        {{QStringLiteral("clips"), true}, {QStringLiteral("detail"), true}});
    QVERIFY(inspect.value(QStringLiteral("ok")).toBool());

    const QJsonObject text = firstItemOfKind(inspect, QStringLiteral("text"));
    QVERIFY(!text.isEmpty());
    QVERIFY(text.contains(QStringLiteral("textStyle")));
    QVERIFY(text.contains(QStringLiteral("textContent")));
    QVERIFY(!text.contains(QStringLiteral("shapeStyle")));
    QVERIFY(!text.contains(QStringLiteral("mask")));
    QVERIFY(!text.contains(QStringLiteral("stabilizeMode")));
    QVERIFY(!text.contains(QStringLiteral("stabilized")));
    QVERIFY(!text.contains(QStringLiteral("filmstripPath")));
    QVERIFY(!text.contains(QStringLiteral("thumbnailPath")));
    QVERIFY(!text.contains(QStringLiteral("canFaceTrack")));
    QVERIFY(!text.contains(QStringLiteral("keyframes")));
    QVERIFY(!text.contains(QStringLiteral("animated")));
    QVERIFY(!text.contains(QStringLiteral("reverse")));
    QVERIFY(!text.contains(QStringLiteral("fadeShape")));
    const QJsonObject transform = text.value(QStringLiteral("transform")).toObject();
    for (const char *key : {"x", "y", "w", "h", "rotation", "opacity"})
        QVERIFY2(transform.contains(QLatin1String(key)), key);

    const QJsonObject plain = firstItemOfKind(inspect, QStringLiteral("video"));
    QVERIFY(!plain.isEmpty());
    QVERIFY(!plain.contains(QStringLiteral("textStyle")));
    QVERIFY(!plain.contains(QStringLiteral("textContent")));
    QVERIFY(plain.contains(QStringLiteral("transform")));
    QVERIFY2(serialisedSize(plain) < 1000, qPrintable(QString::number(serialisedSize(plain))));
    QVERIFY2(serialisedSize(text) < 1600, qPrintable(QString::number(serialisedSize(text))));

    if (!shapes.isEmpty()) {
        const QJsonObject shape = firstItemOfKind(inspect, QStringLiteral("shape"));
        QVERIFY(!shape.isEmpty());
        QVERIFY(shape.contains(QStringLiteral("shapeStyle")));
        QVERIFY(!shape.contains(QStringLiteral("textStyle")));
    }

    const QJsonObject verbose = dispatcher.inspect({{QStringLiteral("clips"), true},
                                                    {QStringLiteral("detail"), true},
                                                    {QStringLiteral("verbose"), true}});
    const QJsonObject full = firstItemOfKind(verbose, QStringLiteral("text"));
    QVERIFY(full.contains(QStringLiteral("keyframes")));
    QVERIFY(full.contains(QStringLiteral("shapeStyle")));
    QVERIFY(full.contains(QStringLiteral("stabilizeMode")));
    QVERIFY(full.contains(QStringLiteral("filmstripPath")));
    QVERIFY(!full.contains(QStringLiteral("transform")));
}

void McpTest::inspectClipAndTrackFilters()
{
    AssetLibrary library;
    AppController state(&library);
    drift::mcp::McpDispatcher dispatcher(&state);

    const QJsonObject a = dispatcher.applyOne(
        QStringLiteral("add_text"),
        {{QStringLiteral("text"), QStringLiteral("A")}, {QStringLiteral("at"), 0.0}});
    QVERIFY(a.value(QStringLiteral("ok")).toBool());
    const QJsonObject b = dispatcher.applyOne(
        QStringLiteral("add_text"),
        {{QStringLiteral("text"), QStringLiteral("B")}, {QStringLiteral("at"), 10.0}});
    QVERIFY(b.value(QStringLiteral("ok")).toBool());
    const QString idB = b.value(QStringLiteral("id")).toString();
    QVERIFY(!idB.isEmpty());

    const QJsonObject one = dispatcher.inspect({{QStringLiteral("clip"), idB}});
    QVERIFY(one.value(QStringLiteral("ok")).toBool());
    const QJsonArray tracks = one.value(QStringLiteral("tracks")).toArray();
    QCOMPARE(tracks.size(), 1);
    const QJsonArray items = tracks.at(0).toObject().value(QStringLiteral("items")).toArray();
    QCOMPARE(items.size(), 1);
    const QJsonObject row = items.at(0).toObject();
    QCOMPARE(row.value(QStringLiteral("id")).toString(), idB);
    QVERIFY(row.contains(QStringLiteral("textStyle")));
    QVERIFY(row.contains(QStringLiteral("transform")));
    QCOMPARE(one.value(QStringLiteral("clips")).toInt(), 2);

    const QJsonObject missing = dispatcher.inspect({{QStringLiteral("clip"), QStringLiteral("no-such-clip")}});
    QCOMPARE(missing.value(QStringLiteral("ok")).toBool(), false);
    QCOMPARE(missing.value(QStringLiteral("error")).toString(), QStringLiteral("bad_args"));
    QVERIFY(missing.value(QStringLiteral("detail")).toString().contains(QStringLiteral("no-such-clip")));

    const int trackIndex = tracks.at(0).toObject().value(QStringLiteral("i")).toInt();
    const QJsonObject track = dispatcher.inspect({{QStringLiteral("track"), trackIndex},
                                                  {QStringLiteral("clips"), true}});
    QVERIFY(track.value(QStringLiteral("ok")).toBool());
    QCOMPARE(track.value(QStringLiteral("tracks")).toArray().size(), 1);
    QCOMPARE(track.value(QStringLiteral("tracks")).toArray().at(0).toObject()
                 .value(QStringLiteral("items")).toArray().size(),
             2);

    const QJsonObject badTrack = dispatcher.inspect({{QStringLiteral("track"), 99}});
    QCOMPARE(badTrack.value(QStringLiteral("ok")).toBool(), false);
    QCOMPARE(badTrack.value(QStringLiteral("error")).toString(), QStringLiteral("bad_args"));
}

void McpTest::mergeClipsMergesSubtitleTrack()
{
    AssetLibrary library;
    AppController state(&library);
    drift::mcp::McpDispatcher dispatcher(&state);

    drift::Project &project = *state.project();
    project.tracks().clear();
    project.tracks().append(drift::Track{.type = drift::TrackType::Subtitle});
    for (int i = 0; i < 3; ++i) {
        drift::Clip clip;
        clip.id = QStringLiteral("sub-%1").arg(i);
        clip.type = drift::ClipType::Subtitle;
        clip.timelineStart = drift::secondsToUs(4.0 * i);
        clip.timelineDuration = drift::secondsToUs(2.0);
        clip.srcOut = clip.timelineDuration;
        clip.subtitleCues = {drift::SubtitleCue{0, drift::secondsToUs(1.0), QStringLiteral("c%1").arg(i)}};
        project.tracks()[0].clips.append(clip);
    }

    const QJsonObject badTrack =
        dispatcher.applyOne(QStringLiteral("merge_clips"), {{QStringLiteral("track"), 5}});
    QCOMPARE(badTrack.value(QStringLiteral("error")).toString(), QStringLiteral("bad_args"));

    const QJsonObject merged =
        dispatcher.applyOne(QStringLiteral("merge_clips"), {{QStringLiteral("track"), 0}});
    QVERIFY2(merged.value(QStringLiteral("ok")).toBool(), qPrintable(QJsonDocument(merged).toJson()));
    QCOMPARE(state.project()->tracks().at(0).clips.size(), 1);
    QCOMPARE(state.project()->tracks().at(0).clips.at(0).subtitleCues.size(), 3);
    QCOMPARE(state.project()->tracks().at(0).clips.at(0).subtitleCues.at(2).startUs, drift::secondsToUs(8.0));
}

void McpTest::generateSubtitlesRejectsOverlappingSources()
{
    AssetLibrary library;
    AppController state(&library);
    drift::mcp::McpDispatcher dispatcher(&state);

    drift::Project &project = *state.project();
    project.tracks().clear();
    project.tracks().append(drift::Track{.type = drift::TrackType::Audio});
    project.tracks().append(drift::Track{.type = drift::TrackType::Audio});
    for (int i = 0; i < 2; ++i) {
        drift::Clip clip;
        clip.id = QStringLiteral("audio-%1").arg(i);
        clip.type = drift::ClipType::Audio;
        clip.path = QStringLiteral("/tmp/does-not-matter.wav");
        clip.timelineStart = drift::secondsToUs(1.0 * i);
        clip.timelineDuration = drift::secondsToUs(3.0);
        clip.srcOut = clip.timelineDuration;
        project.tracks()[i].clips.append(clip);
    }

    const QJsonObject overlap = dispatcher.applyOne(
        QStringLiteral("generate_subtitles"),
        {{QStringLiteral("clips"), QJsonArray{QStringLiteral("audio-0"), QStringLiteral("audio-1")}}});
    QCOMPARE(overlap.value(QStringLiteral("ok")).toBool(), false);
    QCOMPARE(overlap.value(QStringLiteral("error")).toString(), QStringLiteral("bad_args"));
    QVERIFY(!state.subtitleGenerating());

    const QJsonObject missingEnd = dispatcher.applyOne(
        QStringLiteral("generate_subtitles"), {{QStringLiteral("track"), 0}, {QStringLiteral("start"), 0.0}});
    QCOMPARE(missingEnd.value(QStringLiteral("error")).toString(), QStringLiteral("bad_args"));

    const QJsonObject emptyRange = dispatcher.applyOne(
        QStringLiteral("generate_subtitles"),
        {{QStringLiteral("track"), 0}, {QStringLiteral("start"), 10.0}, {QStringLiteral("end"), 20.0}});
    QCOMPARE(emptyRange.value(QStringLiteral("error")).toString(), QStringLiteral("bad_args"));
}

void McpTest::inspectJobsCollapsed()
{
    AssetLibrary library;
    AppController state(&library);
    drift::mcp::McpDispatcher dispatcher(&state);
    const QJsonObject inspect = dispatcher.inspect({{QStringLiteral("detail"), true}});
    QVERIFY(inspect.value(QStringLiteral("ok")).toBool());
    for (const char *key : {"package", "subtitleGen", "reverseRender", "sceneDetect", "jobs", "beats"})
        QVERIFY2(!inspect.contains(QLatin1String(key)), key);
    QVERIFY(inspect.contains(QStringLiteral("export")));
    QVERIFY(inspect.contains(QStringLiteral("bookmarks")));
    QCOMPARE(inspect.value(QStringLiteral("undo")).toObject().value(QStringLiteral("hash")).toString().size(), 12);
}

void McpTest::inspectIncludesProjectFields()
{
    AssetLibrary library;
    AppController state(&library);
    drift::mcp::McpDispatcher dispatcher(&state);
    const QJsonObject inspect = dispatcher.inspect({});
    QVERIFY(inspect.contains(QStringLiteral("path")));
    QVERIFY(inspect.contains(QStringLiteral("dirty")));
    QVERIFY(inspect.contains(QStringLiteral("background")));
    const QJsonObject exportState = inspect.value(QStringLiteral("export")).toObject();
    QVERIFY(exportState.contains(QStringLiteral("active")));
    QVERIFY(exportState.contains(QStringLiteral("progress")));
}

void McpTest::placeHonorsOverlapToggle()
{
    AssetLibrary library;
    AppController state(&library);
    drift::mcp::McpDispatcher dispatcher(&state);

    const QJsonObject first = dispatcher.applyOne(
        QStringLiteral("add_text"),
        {{QStringLiteral("text"), QStringLiteral("A")}, {QStringLiteral("at"), 0.0}});
    QVERIFY(first.value(QStringLiteral("ok")).toBool());

    const QJsonObject gapped = dispatcher.applyOne(
        QStringLiteral("add_text"),
        {{QStringLiteral("text"), QStringLiteral("B")}, {QStringLiteral("at"), 1.0}});
    QVERIFY(gapped.value(QStringLiteral("ok")).toBool());
    QVERIFY(gapped.value(QStringLiteral("start")).toDouble() > 4.0);

    QVERIFY(state.undoAvailable());
    state.undo();

    const QJsonObject overlapOn = dispatcher.applyOne(
        QStringLiteral("set_overlap"), {{QStringLiteral("enabled"), true}});
    QVERIFY(overlapOn.value(QStringLiteral("ok")).toBool());
    QCOMPARE(overlapOn.value(QStringLiteral("overlap")).toBool(), true);

    const QJsonObject overlapping = dispatcher.applyOne(
        QStringLiteral("add_text"),
        {{QStringLiteral("text"), QStringLiteral("B")}, {QStringLiteral("at"), 1.0}});
    QVERIFY(overlapping.value(QStringLiteral("ok")).toBool());
    QCOMPARE(overlapping.value(QStringLiteral("start")).toDouble(), 1.0);
    QVERIFY(!overlapping.contains(QStringLiteral("reason")));
    QCOMPARE(dispatcher.inspect({}).value(QStringLiteral("overlap")).toBool(), true);
}

void McpTest::workAreaRoundTrip()
{
    AssetLibrary library;
    AppController state(&library);
    drift::mcp::McpDispatcher dispatcher(&state);

    const QJsonObject bad = dispatcher.applyOne(
        QStringLiteral("set_work_area"),
        {{QStringLiteral("in"), 5.0}, {QStringLiteral("out"), 1.0}});
    QCOMPARE(bad.value(QStringLiteral("ok")).toBool(), false);

    const QJsonObject set = dispatcher.applyOne(
        QStringLiteral("set_work_area"),
        {{QStringLiteral("in"), 1.5}, {QStringLiteral("out"), 4.0}});
    QVERIFY(set.value(QStringLiteral("ok")).toBool());
    QCOMPARE(set.value(QStringLiteral("work_in")).toDouble(), 1.5);
    QCOMPARE(set.value(QStringLiteral("work_out")).toDouble(), 4.0);

    const QJsonObject inspect = dispatcher.inspect({});
    QCOMPARE(inspect.value(QStringLiteral("work_in")).toDouble(), 1.5);
    QCOMPARE(inspect.value(QStringLiteral("work_out")).toDouble(), 4.0);

    const QJsonObject cleared = dispatcher.applyOne(QStringLiteral("clear_work_area"), {});
    QVERIFY(cleared.value(QStringLiteral("ok")).toBool());
    QVERIFY(!dispatcher.inspect({}).contains(QStringLiteral("work_in")));
}

// Omitted export settings carry over from the last render, which is handy for a bitrate and a trap
// for a mode: a build did an audio-only mix check, then asked for the video export without
// restating audio_only, and got an audio file back with nothing to say so.
void McpTest::exportDoesNotInheritAudioOnlyFromAnEarlierRender()
{
    QStandardPaths::setTestModeEnabled(true);
    const QString org = QCoreApplication::organizationName();
    const QString app = QCoreApplication::applicationName();
    QCoreApplication::setOrganizationName(QStringLiteral("DriftMcpTest"));
    QCoreApplication::setApplicationName(QStringLiteral("DriftMcpTest"));
    const auto restore = qScopeGuard([&] {
        QSettings().remove(QStringLiteral("export"));
        QSettings().remove(QStringLiteral("export-agent"));
        QCoreApplication::setOrganizationName(org);
        QCoreApplication::setApplicationName(app);
        QStandardPaths::setTestModeEnabled(false);
    });
    QSettings().remove(QStringLiteral("export"));
    QSettings().remove(QStringLiteral("export-agent"));

    QTemporaryDir dir;
    QVERIFY(dir.isValid());

    AssetLibrary library;
    AppController state(&library);
    state.addTextClip(QStringLiteral("Hi"), 0.0);
    drift::mcp::McpDispatcher dispatcher(&state);

    // Stand in for an earlier audio-only mix check.
    state.mcp()->rememberExportSettings({{QStringLiteral("audioOnly"), true},
                                     {QStringLiteral("audioBitrateKbps"), 256}});
    QCOMPARE(state.mcp()->lastExportSettings().value(QStringLiteral("audioBitrateKbps")).toInt(), 256);

    // A later export that says nothing about audio_only must still be a video.
    const QString out = dir.filePath(QStringLiteral("out.mp4"));
    const QJsonObject exported = dispatcher.applyOne(
        QStringLiteral("export_video"),
        {{QStringLiteral("path"), out},
         {QStringLiteral("video"), QStringLiteral("h264")}, {QStringLiteral("crf"), 30},
         {QStringLiteral("scale"), QStringLiteral("480p")}});
    QVERIFY2(exported.value(QStringLiteral("ok")).toBool(),
             qPrintable(QJsonDocument(exported).toJson(QJsonDocument::Compact)));

    // export_video is async; spin until the encoder is done with it.
    const QString written = exported.value(QStringLiteral("path")).toString();
    QTRY_VERIFY_WITH_TIMEOUT(!state.exportInProgress(), 180000);
    QVERIFY2(QFileInfo::exists(written), qPrintable(state.lastMessage()));
    const QString ffprobe = QStandardPaths::findExecutable(QStringLiteral("ffprobe"));
    if (ffprobe.isEmpty())
        QSKIP("ffprobe not available to inspect the export");
    QProcess probe;
    probe.start(ffprobe,
                {QStringLiteral("-v"), QStringLiteral("error"), QStringLiteral("-select_streams"),
                 QStringLiteral("v:0"), QStringLiteral("-show_entries"),
                 QStringLiteral("stream=codec_type"), QStringLiteral("-of"),
                 QStringLiteral("csv=p=0"), written});
    QVERIFY(probe.waitForFinished(60000));
    const QString streams = QString::fromUtf8(probe.readAllStandardOutput());
    QVERIFY2(streams.contains(QStringLiteral("video")),
             "the export came back with no video stream — audio_only was inherited");

    // The useful half of the inheritance is untouched.
    QCOMPARE(state.mcp()->lastExportSettings().value(QStringLiteral("audioBitrateKbps")).toInt(), 256);
    // And the export dialog's own memory was not written by an agent export.
    QSettings gui;
    gui.beginGroup(QStringLiteral("export"));
    QVERIFY2(gui.childKeys().isEmpty(),
             qPrintable(QStringLiteral("an agent export wrote the GUI store: %1")
                            .arg(gui.childKeys().join(QStringLiteral(", ")))));
}

void McpTest::exportOptionsAndSettings()
{
    QStandardPaths::setTestModeEnabled(true);
    const QString org = QCoreApplication::organizationName();
    const QString app = QCoreApplication::applicationName();
    QCoreApplication::setOrganizationName(QStringLiteral("DriftMcpTest"));
    QCoreApplication::setApplicationName(QStringLiteral("DriftMcpTest"));
    const auto restore = qScopeGuard([&] {
        QSettings().remove(QStringLiteral("export"));
        QCoreApplication::setOrganizationName(org);
        QCoreApplication::setApplicationName(app);
        QStandardPaths::setTestModeEnabled(false);
    });
    QSettings().remove(QStringLiteral("export"));

    AssetLibrary library;
    AppController state(&library);
    drift::mcp::McpDispatcher dispatcher(&state);

    const QJsonObject options = dispatcher.applyOne(QStringLiteral("list_export_options"), {});
    QVERIFY(options.value(QStringLiteral("ok")).toBool());
    QVERIFY(!options.value(QStringLiteral("video")).toArray().isEmpty());
    QVERIFY(!options.value(QStringLiteral("fps")).toArray().isEmpty());
    QVERIFY(options.contains(QStringLiteral("gif")));
}

void McpTest::exportVideoRequiresPath()
{
    QStandardPaths::setTestModeEnabled(true);
    const QString org = QCoreApplication::organizationName();
    const QString app = QCoreApplication::applicationName();
    QCoreApplication::setOrganizationName(QStringLiteral("DriftMcpTest"));
    QCoreApplication::setApplicationName(QStringLiteral("DriftMcpTest"));
    const auto restore = qScopeGuard([&] {
        QSettings().remove(QStringLiteral("export"));
        QCoreApplication::setOrganizationName(org);
        QCoreApplication::setApplicationName(app);
        QStandardPaths::setTestModeEnabled(false);
    });
    QSettings().remove(QStringLiteral("export"));

    AssetLibrary library;
    AppController state(&library);
    drift::mcp::McpDispatcher dispatcher(&state);

    const QJsonObject missing = dispatcher.applyOne(QStringLiteral("export_video"), {});
    QCOMPARE(missing.value(QStringLiteral("ok")).toBool(), false);
    QCOMPARE(missing.value(QStringLiteral("error")).toString(), QStringLiteral("bad_args"));

    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString outPath = dir.filePath(QStringLiteral("out.mp4"));
    const QJsonObject started = dispatcher.applyOne(
        QStringLiteral("export_video"), {{QStringLiteral("path"), outPath}});
    if (started.value(QStringLiteral("ok")).toBool()) {
        QVERIFY(started.value(QStringLiteral("started")).toBool());
        const QJsonObject status = dispatcher.applyOne(QStringLiteral("export_status"), {});
        QVERIFY(status.contains(QStringLiteral("busy")));
        QVERIFY(status.contains(QStringLiteral("progress")));
    }
}

void McpTest::projectSetupRoundTrip()
{
    AssetLibrary library;
    AppController state(&library);
    drift::mcp::McpDispatcher dispatcher(&state);

    const QJsonObject setup = dispatcher.applyOne(
        QStringLiteral("set_project_setup"),
        {{QStringLiteral("width"), 1280}, {QStringLiteral("height"), 720}, {QStringLiteral("fps"), 30}});
    QVERIFY(setup.value(QStringLiteral("ok")).toBool());
    QCOMPARE(setup.value(QStringLiteral("w")).toInt(), 1280);
    QCOMPARE(setup.value(QStringLiteral("h")).toInt(), 720);
    QCOMPARE(setup.value(QStringLiteral("fps")).toInt(), 30);

    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString path = dir.filePath(QStringLiteral("test.drift"));
    const QJsonObject saved = dispatcher.applyOne(
        QStringLiteral("save_project"), {{QStringLiteral("path"), path}});
    QVERIFY(saved.value(QStringLiteral("ok")).toBool());
    QVERIFY(QFile::exists(path));
}

void McpTest::projectSetupAnswersLayoutChooser()
{
    AssetLibrary library;
    AppController state(&library);
    drift::mcp::McpDispatcher dispatcher(&state);

    state.projectFile()->newProject();
    QVERIFY(!state.projectLayoutChosen());
    const QJsonObject setup = dispatcher.applyOne(
        QStringLiteral("set_project_setup"),
        {{QStringLiteral("width"), 1080}, {QStringLiteral("height"), 1920}, {QStringLiteral("fps"), 30}});
    QVERIFY(setup.value(QStringLiteral("ok")).toBool());
    QVERIFY(state.projectLayoutChosen());
}

void McpTest::newProjectWithCanvas()
{
    AssetLibrary library;
    AppController state(&library);
    drift::mcp::McpDispatcher dispatcher(&state);
    state.addTextClip(QStringLiteral("Keep"), 0.0);
    auto clipCount = [](AppController &s) {
        int n = 0;
        for (const QVariant &t : s.tracks())
            n += t.toMap().value(QStringLiteral("clips")).toList().size();
        return n;
    };

    // Bad args are rejected before the open timeline is discarded.
    const QJsonObject bad = dispatcher.applyOne(QStringLiteral("new_project"), {{QStringLiteral("width"), 1080}});
    QVERIFY(!bad.value(QStringLiteral("ok")).toBool());
    QCOMPARE(clipCount(state), 1);

    const QJsonObject created = dispatcher.applyOne(
        QStringLiteral("new_project"),
        {{QStringLiteral("width"), 1080}, {QStringLiteral("height"), 1920}, {QStringLiteral("fps"), 25}});
    QVERIFY(created.value(QStringLiteral("ok")).toBool());
    QCOMPARE(clipCount(state), 0);
    QCOMPARE(state.projectFile()->projectWidth(), 1080);
    QCOMPARE(state.projectFile()->projectHeight(), 1920);
    QCOMPARE(state.projectFile()->projectFps(), 25);
    QVERIFY(state.projectLayoutChosen());
    QVERIFY(!state.projectFile()->hasUnsavedChanges());

    // Without a canvas the defaults are used and the user is still not prompted.
    state.projectFile()->newProject();
    QVERIFY(!state.projectLayoutChosen());
    QVERIFY(dispatcher.applyOne(QStringLiteral("new_project"), {}).value(QStringLiteral("ok")).toBool());
    QVERIFY(state.projectLayoutChosen());
}

void McpTest::closeProjectShowsStartScreen()
{
    AssetLibrary library;
    AppController state(&library);
    drift::mcp::McpDispatcher dispatcher(&state);
    state.addTextClip(QStringLiteral("Gone"), 0.0);
    QSignalSpy startScreen(state.projectFile(), &ProjectFileController::startScreenRequested);

    QVERIFY(dispatcher.applyOne(QStringLiteral("close_project"), {}).value(QStringLiteral("ok")).toBool());
    int clips = 0;
    for (const QVariant &t : state.tracks())
        clips += t.toMap().value(QStringLiteral("clips")).toList().size();
    QCOMPARE(clips, 0);
    QVERIFY(!state.projectFile()->hasUnsavedChanges());
    QCOMPARE(startScreen.count(), 1);
    QCOMPARE(startScreen.at(0).at(0).toBool(), true);

    // new_project and load_project are the agent's ways back off the start screen.
    QVERIFY(dispatcher.applyOne(QStringLiteral("new_project"), {}).value(QStringLiteral("ok")).toBool());
    QCOMPARE(startScreen.count(), 2);
    QCOMPARE(startScreen.at(1).at(0).toBool(), false);

    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString path = dir.filePath(QStringLiteral("closed.drift"));
    QVERIFY(dispatcher.applyOne(QStringLiteral("save_project"), {{QStringLiteral("path"), path}})
                .value(QStringLiteral("ok")).toBool());
    QVERIFY(dispatcher.applyOne(QStringLiteral("close_project"), {}).value(QStringLiteral("ok")).toBool());
    QCOMPARE(startScreen.count(), 3);
    QVERIFY(dispatcher.applyOne(QStringLiteral("load_project"), {{QStringLiteral("path"), path}})
                .value(QStringLiteral("ok")).toBool());
    QCOMPARE(startScreen.count(), 4);
    QCOMPARE(startScreen.at(3).at(0).toBool(), false);
}

void McpTest::captureDoesNotInsertClip()
{
    AssetLibrary library;
    AppController state(&library);
    state.addTextClip(QStringLiteral("Hello"), 0.0);
    auto clipCount = [](AppController &s) {
        int n = 0;
        for (const QVariant &t : s.tracks())
            n += t.toMap().value(QStringLiteral("clips")).toList().size();
        return n;
    };
    const int before = clipCount(state);
    const QJsonObject result = state.mcp()->captureFrame(-1.0, false);
    QCOMPARE(clipCount(state), before);
    if (result.value(QStringLiteral("isError")).toBool())
        QSKIP("Compositor could not produce a frame in this environment");
    QVERIFY(result.value(QStringLiteral("content")).toArray().size() >= 1);
}

void McpTest::inspectRevisionUnchanged()
{
    AssetLibrary library;
    AppController state(&library);
    drift::mcp::McpDispatcher dispatcher(&state);
    const QJsonObject first = dispatcher.inspect({});
    QVERIFY(first.value(QStringLiteral("ok")).toBool());
    QVERIFY(first.contains(QStringLiteral("revision")));
    const int revision = first.value(QStringLiteral("revision")).toInt();
    const QJsonObject unchanged = dispatcher.inspect({{QStringLiteral("since"), revision}});
    QVERIFY(unchanged.value(QStringLiteral("ok")).toBool());
    QCOMPARE(unchanged.value(QStringLiteral("unchanged")).toBool(), true);
    QCOMPARE(unchanged.value(QStringLiteral("revision")).toInt(), revision);
}

void McpTest::listEffectsIncludesParams()
{
    AssetLibrary library;
    AppController state(&library);
    drift::mcp::McpDispatcher dispatcher(&state);
    const QJsonObject compact = dispatcher.applyOne(QStringLiteral("list_effects"), {});
    QVERIFY(compact.value(QStringLiteral("ok")).toBool());
    const QJsonObject cats = compact.value(QStringLiteral("cats")).toObject();
    QVERIFY(!cats.isEmpty());
    bool sawParams = false;
    for (auto it = cats.begin(); it != cats.end() && !sawParams; ++it) {
        for (const QJsonValue &row : it.value().toArray()) {
            const QString id = row.toObject().value(QStringLiteral("id")).toString();
            const QJsonObject one = dispatcher.applyOne(QStringLiteral("list_effects"), {{QStringLiteral("id"), id}});
            QVERIFY(one.value(QStringLiteral("ok")).toBool());
            const QJsonArray effects = one.value(QStringLiteral("effects")).toArray();
            QCOMPARE(effects.size(), 1);
            const QJsonArray params = effects.at(0).toObject().value(QStringLiteral("params")).toArray();
            if (!params.isEmpty()) {
                sawParams = true;
                QVERIFY(params.at(0).toObject().contains(QStringLiteral("key")));
                break;
            }
        }
    }
    QVERIFY(sawParams);
}

// --- audio -------------------------------------------------------------------------------
//
// The audio ops need real PCM, so these generate fixtures with the ffmpeg CLI the same way
// tst_editorstate does, and skip when it is not installed.

namespace {

QString ffmpegPath()
{
    return QStandardPaths::findExecutable(QStringLiteral("ffmpeg"));
}

bool runFfmpeg(const QStringList &args)
{
    QProcess proc;
    proc.start(ffmpegPath(), QStringList{QStringLiteral("-y")} + args);
    return proc.waitForFinished(60000) && proc.exitCode() == 0;
}

// Broadband noise bursts every 0.5 s — 120 BPM, and broadband so every FFT bin jumps at once,
// which is what the spectral-flux detector keys on.
bool writeClickTrack(const QString &path, int seconds)
{
    return runFfmpeg({QStringLiteral("-f"), QStringLiteral("lavfi"), QStringLiteral("-i"),
                      QStringLiteral("aevalsrc=0.9*random(0)*exp(-mod(t\\,0.5)*80):s=48000:d=%1")
                          .arg(seconds),
                      QStringLiteral("-c:a"), QStringLiteral("pcm_s16le"), path});
}

// Two seconds of tone then two of digital silence, concatenated rather than gated so the tail
// is genuinely zero. The gain is there because ffmpeg's sine filter emits at -18 dBFS (0.125
// linear); these peaks are linear, so without it "loud" and "quiet" would be a factor of 8
// apart instead of the full scale the assertions read as.
bool writeHalfSilentTone(const QString &path)
{
    return runFfmpeg({QStringLiteral("-f"), QStringLiteral("lavfi"), QStringLiteral("-i"),
                      QStringLiteral("sine=frequency=440:sample_rate=48000:duration=2"),
                      QStringLiteral("-f"), QStringLiteral("lavfi"), QStringLiteral("-i"),
                      QStringLiteral("anullsrc=r=48000:cl=mono:d=2"),
                      QStringLiteral("-filter_complex"),
                      QStringLiteral("[0:a]volume=8[loud];[loud][1:a]concat=n=2:v=0:a=1[out]"),
                      QStringLiteral("-map"), QStringLiteral("[out]"), QStringLiteral("-c:a"),
                      QStringLiteral("pcm_s16le"), path});
}

// Tone, 1.5 s of silence, tone: a gap in the middle that remove_silence has to cut out.
bool writeToneGapTone(const QString &path)
{
    return runFfmpeg({QStringLiteral("-f"), QStringLiteral("lavfi"), QStringLiteral("-i"),
                      QStringLiteral("sine=frequency=440:sample_rate=48000:duration=1"),
                      QStringLiteral("-f"), QStringLiteral("lavfi"), QStringLiteral("-i"),
                      QStringLiteral("anullsrc=r=48000:cl=mono:d=1.5"),
                      QStringLiteral("-f"), QStringLiteral("lavfi"), QStringLiteral("-i"),
                      QStringLiteral("sine=frequency=440:sample_rate=48000:duration=1"),
                      QStringLiteral("-filter_complex"),
                      QStringLiteral("[0:a]volume=8[a];[2:a]volume=8[b];[a][1:a][b]concat=n=3:v=0:a=1[out]"),
                      QStringLiteral("-map"), QStringLiteral("[out]"), QStringLiteral("-c:a"),
                      QStringLiteral("pcm_s16le"), path});
}

// Same soundtrack under a test pattern.
bool writeVideoToneGapTone(const QString &path)
{
    return runFfmpeg({QStringLiteral("-f"), QStringLiteral("lavfi"), QStringLiteral("-i"),
                      QStringLiteral("testsrc=size=160x120:rate=25:duration=3.5"),
                      QStringLiteral("-f"), QStringLiteral("lavfi"), QStringLiteral("-i"),
                      QStringLiteral("sine=frequency=440:sample_rate=48000:duration=1"),
                      QStringLiteral("-f"), QStringLiteral("lavfi"), QStringLiteral("-i"),
                      QStringLiteral("anullsrc=r=48000:cl=mono:d=1.5"),
                      QStringLiteral("-f"), QStringLiteral("lavfi"), QStringLiteral("-i"),
                      QStringLiteral("sine=frequency=440:sample_rate=48000:duration=1"),
                      QStringLiteral("-filter_complex"),
                      QStringLiteral("[1:a]volume=8[a];[3:a]volume=8[b];[a][2:a][b]concat=n=3:v=0:a=1[out]"),
                      QStringLiteral("-map"), QStringLiteral("0:v"), QStringLiteral("-map"), QStringLiteral("[out]"),
                      QStringLiteral("-c:v"), QStringLiteral("libx264"), QStringLiteral("-pix_fmt"), QStringLiteral("yuv420p"),
                      QStringLiteral("-c:a"), QStringLiteral("aac"), path});
}

// Imports `path` and drops it on the timeline at `at`, returning the new clip's UUID.
QString importAndPlace(drift::mcp::McpDispatcher &dispatcher, const QString &path, double at)
{
    const QJsonObject imported = dispatcher.applyOne(
        QStringLiteral("import_media"),
        {{QStringLiteral("paths"), QJsonArray{path}}});
    if (!imported.value(QStringLiteral("ok")).toBool())
        return {};

    const QJsonArray assets = imported.value(QStringLiteral("assets")).toArray();
    if (assets.isEmpty())
        return {};
    const QString assetId = assets.at(0).toObject().value(QStringLiteral("id")).toString();

    const QJsonObject placed = dispatcher.applyOne(
        QStringLiteral("place_clip"),
        {{QStringLiteral("asset"), assetId}, {QStringLiteral("at"), at}});
    if (!placed.value(QStringLiteral("ok")).toBool())
        return {};
    return placed.value(QStringLiteral("id")).toString();
}

} // namespace

// A file rewritten at the same path (as a TTS pipeline does: render to a temp name, rename over
// the old one) used to come back from import_media as the old asset — old duration, old audio —
// and the same again after reopening the project.
void McpTest::reimportOfFileChangedInPlaceReprobes()
{
    if (ffmpegPath().isEmpty())
        QSKIP("ffmpeg not available to generate audio fixtures");

    AssetLibrary library;
    AppController state(&library);
    drift::mcp::McpDispatcher dispatcher(&state);
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString path = dir.filePath(QStringLiteral("vo.wav"));
    const auto rewrite = [&](int seconds) {
        const QString staged = dir.filePath(QStringLiteral("staged.wav"));
        return writeClickTrack(staged, seconds) && QFile::remove(path) && QFile::rename(staged, path);
    };
    const auto clipSeconds = [&](const QString &clipId) {
        for (const drift::Track &track : state.project()->tracks())
            for (const drift::Clip &clip : track.clips)
                if (clip.id == clipId)
                    return drift::usToSeconds(clip.timelineDuration);
        return -1.0;
    };

    QVERIFY(writeClickTrack(path, 4));
    const QString first = importAndPlace(dispatcher, path, 0.0);
    QVERIFY(!first.isEmpty());
    QCOMPARE(qRound(clipSeconds(first)), 4);
    const QString assetId = state.project()->assetOrder().first();

    // Same path, shorter content. Re-importing re-probes the row in place.
    QVERIFY(rewrite(2));
    const QJsonObject again = dispatcher.applyOne(QStringLiteral("import_media"),
                                                  {{QStringLiteral("paths"), QJsonArray{path}}});
    QVERIFY2(again.value(QStringLiteral("ok")).toBool(), qPrintable(QJsonDocument(again).toJson()));
    QCOMPARE(again.value(QStringLiteral("reprobed")).toArray(), QJsonArray{assetId});
    QVERIFY(!again.contains(QStringLiteral("stale")));
    const QJsonObject row = again.value(QStringLiteral("assets")).toArray().first().toObject();
    QCOMPARE(row.value(QStringLiteral("id")).toString(), assetId);
    QCOMPARE(qRound(row.value(QStringLiteral("dur")).toDouble()), 2);
    // The clip already placed no longer reaches past the end of its media.
    QCOMPARE(qRound(clipSeconds(first)), 2);

    // New clips get the new length.
    const QString second = importAndPlace(dispatcher, path, 10.0);
    QVERIFY(!second.isEmpty());
    QCOMPARE(qRound(clipSeconds(second)), 2);

    // Unchanged since: a plain re-import leaves the row alone.
    const QJsonObject unchanged = dispatcher.applyOne(QStringLiteral("import_media"),
                                                      {{QStringLiteral("paths"), QJsonArray{path}}});
    QVERIFY(!unchanged.contains(QStringLiteral("reprobed")));

    // refresh_asset re-reads it on request, changed or not.
    const QJsonObject refreshed = dispatcher.applyOne(QStringLiteral("refresh_asset"),
                                                      {{QStringLiteral("asset"), assetId}});
    QVERIFY2(refreshed.value(QStringLiteral("ok")).toBool(),
             qPrintable(QJsonDocument(refreshed).toJson()));
    QCOMPARE(refreshed.value(QStringLiteral("stale")).toBool(), false);

    // Changed while the project was closed: opening it re-probes the row.
    const QString projectPath = dir.filePath(QStringLiteral("p.drift"));
    QVERIFY(dispatcher.applyOne(QStringLiteral("save_project"), {{QStringLiteral("path"), projectPath}})
                .value(QStringLiteral("ok")).toBool());
    QVERIFY(rewrite(3));
    const QJsonObject loaded = dispatcher.applyOne(QStringLiteral("load_project"),
                                                   {{QStringLiteral("path"), projectPath}});
    QVERIFY2(loaded.value(QStringLiteral("ok")).toBool(), qPrintable(QJsonDocument(loaded).toJson()));
    // Settled by the time load_project answers, so the next place_clip sees the new length.
    const QString loadedId = state.project()->assetOrder().first();
    QCOMPARE(loaded.value(QStringLiteral("reprobed")).toArray(), QJsonArray{loadedId});
    QVERIFY(!library.isImportPending(loadedId));
    QCOMPARE(qRound(drift::usToSeconds(state.project()->asset(loadedId)->durationUs)), 3);

    // A refresh that fails is reported as stale, fingerprint or not: here the asset has none
    // (as in a project saved before it existed) and the file is no longer media at all.
    drift::MediaAsset *asset = state.project()->asset(loadedId);
    asset->sourceSize = 0;
    asset->sourceModifiedMs = 0;
    {
        QFile garbage(path);
        QVERIFY(garbage.open(QIODevice::WriteOnly | QIODevice::Truncate));
        garbage.write("not audio");
    }
    QElapsedTimer waited;
    waited.start();
    const QJsonObject failed = dispatcher.applyOne(QStringLiteral("refresh_asset"),
                                                   {{QStringLiteral("asset"), loadedId}});
    QVERIFY2(failed.value(QStringLiteral("ok")).toBool(), qPrintable(QJsonDocument(failed).toJson()));
    QCOMPARE(failed.value(QStringLiteral("stale")).toBool(), true);
    // A refused probe changes no metadata; the wait must still wake on it, not sit out its cap.
    QVERIFY2(waited.elapsed() < 5000, qPrintable(QString::number(waited.elapsed())));
    const QJsonObject reimported = dispatcher.applyOne(QStringLiteral("import_media"),
                                                       {{QStringLiteral("paths"), QJsonArray{path}}});
    QCOMPARE(reimported.value(QStringLiteral("stale")).toArray(), QJsonArray{loadedId});
    QVERIFY(!reimported.contains(QStringLiteral("reprobed")));
}

// Asset ids survive a reload, so a refresh probe started before the asset set was replaced can
// land on the reloaded asset of the same id. It must be dropped, not take the refresh mark of the
// probe the reloaded asset started — that left the second probe to land as a plain replace and
// reset the name, trim and rotation the user gave the asset.
void McpTest::refreshInFlightAcrossProjectReplaceIsDropped()
{
    if (ffmpegPath().isEmpty())
        QSKIP("ffmpeg not available to generate audio fixtures");

    AssetLibrary library;
    AppController state(&library);
    drift::mcp::McpDispatcher dispatcher(&state);
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString path = dir.filePath(QStringLiteral("vo.wav"));
    QVERIFY(writeClickTrack(path, 2));
    QVERIFY(!importAndPlace(dispatcher, path, 0.0).isEmpty());
    const QString assetId = state.project()->assetOrder().first();
    QVERIFY(dispatcher.applyOne(QStringLiteral("rename_asset"),
                                {{QStringLiteral("asset"), assetId}, {QStringLiteral("name"), QStringLiteral("Custom")}})
                .value(QStringLiteral("ok")).toBool());

    QVERIFY(library.startRefreshProbe(0));
    // What a load does to the bin, minus the worker-thread open that would let the first probe
    // land before it.
    library.setProject(state.project(), true);
    QVERIFY(library.startRefreshProbe(0));

    QTRY_VERIFY_WITH_TIMEOUT(!library.isImportPending(assetId), 15000);
    // Let a late first probe land, had it not been dropped.
    QTest::qWait(200);
    QCOMPARE(state.project()->asset(assetId)->name, QStringLiteral("Custom"));
    QVERIFY(!library.isRefreshPending(assetId));
}

// A reload may not need to start a new probe for this id. The old replace result must still be
// invalidated rather than changing the freshly loaded asset to a file it never referenced.
void McpTest::replaceInFlightAcrossProjectReplaceIsDropped()
{
    if (ffmpegPath().isEmpty())
        QSKIP("ffmpeg not available to generate audio fixtures");

    AssetLibrary library;
    AppController state(&library);
    drift::mcp::McpDispatcher dispatcher(&state);
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString path = dir.filePath(QStringLiteral("vo.wav"));
    const QString other = dir.filePath(QStringLiteral("other.wav"));
    QVERIFY(writeClickTrack(path, 2));
    QVERIFY(writeClickTrack(other, 3));
    QVERIFY(!importAndPlace(dispatcher, path, 0.0).isEmpty());
    const QString assetId = state.project()->assetOrder().first();

    QSignalSpy probed(&library, &AssetLibrary::assetSourceProbed);
    QVERIFY(library.startReplaceProbe(0, other));
    library.setProject(state.project(), true);
    QVERIFY(!library.isImportPending(assetId));
    QTest::qWait(500);
    QCOMPARE(probed.count(), 0);
    QCOMPARE(state.project()->asset(assetId)->path, QFileInfo(path).absoluteFilePath());
}

// setProject() also runs as a plain model refresh on the same document (template import, collect
// media), with the asset still there. A replace probe in flight then is still the one that ends
// the replace: dropping it left the row busy for good, and an edit waiting on it never finished.
void McpTest::replaceInFlightSurvivesBinModelRefresh()
{
    if (ffmpegPath().isEmpty())
        QSKIP("ffmpeg not available to generate audio fixtures");

    AssetLibrary library;
    AppController state(&library);
    drift::mcp::McpDispatcher dispatcher(&state);
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString path = dir.filePath(QStringLiteral("vo.wav"));
    const QString other = dir.filePath(QStringLiteral("other.wav"));
    QVERIFY(writeClickTrack(path, 2));
    QVERIFY(writeClickTrack(other, 3));
    QVERIFY(!importAndPlace(dispatcher, path, 0.0).isEmpty());
    const QString assetId = state.project()->assetOrder().first();

    QSignalSpy finished(state.bin(), &MediaBinController::replaceFinished);
    QVERIFY(state.bin()->replaceSource(0, QUrl::fromLocalFile(other)));
    QCOMPARE(state.bin()->replacingAssetId(), assetId);
    library.setProject(state.project());

    QTRY_COMPARE_WITH_TIMEOUT(finished.count(), 1, 15000);
    QVERIFY(finished.at(0).at(0).toBool());
    QVERIFY(state.bin()->replacingAssetId().isEmpty());
    QCOMPARE(state.project()->asset(assetId)->path, QFileInfo(other).absoluteFilePath());
}

void McpTest::audioToolboxReturnsSchemas()
{
    const QJsonObject payload = drift::mcp::toolboxPayload(QStringLiteral("audio"));
    QVERIFY(payload.value(QStringLiteral("ok")).toBool());
    const QJsonArray tools = payload.value(QStringLiteral("tools")).toArray();
    QCOMPARE(tools.size(), 24); // Dafin: + declick_cuts, set_audio_stream

    QStringList names;
    for (const QJsonValue &v : tools) {
        const QJsonObject tool = v.toObject();
        names.append(tool.value(QStringLiteral("name")).toString());
        QVERIFY(tool.contains(QStringLiteral("inputSchema")));
    }
    QVERIFY(names.contains(QStringLiteral("get_waveform")));
    QVERIFY(names.contains(QStringLiteral("detect_beats")));
    QVERIFY(names.contains(QStringLiteral("split_on_beats")));
    QVERIFY(names.contains(QStringLiteral("snap_clips_to_beats")));
    QVERIFY(names.contains(QStringLiteral("set_volume")));
    QVERIFY(names.contains(QStringLiteral("detect_silence")));
    QVERIFY(names.contains(QStringLiteral("remove_silence")));
    QVERIFY(names.contains(QStringLiteral("analyze_loudness")));
    QVERIFY(names.contains(QStringLiteral("normalize_volume")));
    QVERIFY(names.contains(QStringLiteral("duck_under")));
    QVERIFY(names.contains(QStringLiteral("clear_beat_analysis")));
    QVERIFY(names.contains(QStringLiteral("audio_measure")));
    QVERIFY(names.contains(QStringLiteral("audio_events")));
    QVERIFY(names.contains(QStringLiteral("audio_sync")));
    QVERIFY(names.contains(QStringLiteral("audio_sheet")));
    QVERIFY(names.contains(QStringLiteral("audio_tag")));
    QVERIFY(names.contains(QStringLiteral("audio_find")));
    QVERIFY(names.contains(QStringLiteral("audio_rank")));
    QVERIFY(names.contains(QStringLiteral("audio_presence")));

    // detect_beats is on /mcp/audio, not the homepage.
    QCOMPARE(drift::mcp::toolboxForOp(QStringLiteral("detect_beats")), QStringLiteral("audio"));
}

// The whole reason these ops call the engine directly instead of the QML getters: those come
// back empty the first time and repaint on a signal, which an agent never sees.
void McpTest::waveformReturnsPeaksOnFirstCall()
{
    if (ffmpegPath().isEmpty())
        QSKIP("ffmpeg not available to generate a test clip");
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString source = dir.filePath(QStringLiteral("tone.wav"));
    QVERIFY(writeHalfSilentTone(source));

    AssetLibrary library;
    AppController state(&library);
    drift::mcp::McpDispatcher dispatcher(&state);

    const QString clip = importAndPlace(dispatcher, source, 0.0);
    QVERIFY(!clip.isEmpty());

    const QJsonObject result = dispatcher.applyOne(
        QStringLiteral("get_waveform"),
        {{QStringLiteral("clip"), clip}, {QStringLiteral("buckets"), 64}});
    QVERIFY2(result.value(QStringLiteral("ok")).toBool(),
             qPrintable(QJsonDocument(result).toJson(QJsonDocument::Compact)));
    QCOMPARE(result.value(QStringLiteral("source")).toString(), QStringLiteral("clip"));

    const QJsonArray peaks = result.value(QStringLiteral("peaks")).toArray();
    QCOMPARE(peaks.size(), 64);
    for (const QJsonValue &v : peaks)
        QVERIFY(v.toDouble() >= 0.0 && v.toDouble() <= 1.0);
    QVERIFY2(result.value(QStringLiteral("max")).toDouble() > 0.2,
             qPrintable(QString::number(result.value(QStringLiteral("max")).toDouble())));
}

// reduceDensePeaks floors silence at 0.05 so a quiet lane still draws; these peaks must not,
// or "is this stretch empty" becomes unanswerable.
void McpTest::waveformReportsSilenceAsZero()
{
    if (ffmpegPath().isEmpty())
        QSKIP("ffmpeg not available to generate a test clip");
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString source = dir.filePath(QStringLiteral("half-tone.wav"));
    QVERIFY(writeHalfSilentTone(source));

    AssetLibrary library;
    AppController state(&library);
    drift::mcp::McpDispatcher dispatcher(&state);
    QVERIFY(!importAndPlace(dispatcher, source, 0.0).isEmpty());

    const QString assetId = state.mcp()->inspect(false)
                                .value(QStringLiteral("assets")).toArray().at(0).toObject()
                                .value(QStringLiteral("id")).toString();
    QVERIFY(!assetId.isEmpty());

    const QJsonObject loud = dispatcher.applyOne(
        QStringLiteral("get_waveform"),
        {{QStringLiteral("asset"), assetId}, {QStringLiteral("start"), 0.0},
         {QStringLiteral("duration"), 1.5}, {QStringLiteral("buckets"), 16}});
    QVERIFY2(loud.value(QStringLiteral("ok")).toBool(),
             qPrintable(QJsonDocument(loud).toJson(QJsonDocument::Compact)));
    QVERIFY2(loud.value(QStringLiteral("max")).toDouble() > 0.2,
             qPrintable(QJsonDocument(loud).toJson(QJsonDocument::Compact)));

    const QJsonObject quiet = dispatcher.applyOne(
        QStringLiteral("get_waveform"),
        {{QStringLiteral("asset"), assetId}, {QStringLiteral("start"), 2.5},
         {QStringLiteral("duration"), 1.0}, {QStringLiteral("buckets"), 16}});
    QVERIFY(quiet.value(QStringLiteral("ok")).toBool());
    QCOMPARE(quiet.value(QStringLiteral("max")).toDouble(), 0.0);
}

void McpTest::detectBeatsRejectsShortRange()
{
    AssetLibrary library;
    AppController state(&library);
    drift::mcp::McpDispatcher dispatcher(&state);

    const QJsonObject tooShort = dispatcher.applyOne(
        QStringLiteral("detect_beats"), {{QStringLiteral("duration"), 1.0}});
    QCOMPARE(tooShort.value(QStringLiteral("ok")).toBool(), false);
    QCOMPARE(tooShort.value(QStringLiteral("error")).toString(), QStringLiteral("bad_args"));

    const QJsonObject tooLong = dispatcher.applyOne(
        QStringLiteral("detect_beats"), {{QStringLiteral("duration"), 5000.0}});
    QCOMPARE(tooLong.value(QStringLiteral("error")).toString(), QStringLiteral("bad_args"));

    const QJsonObject missing = dispatcher.applyOne(QStringLiteral("detect_beats"), {});
    QCOMPARE(missing.value(QStringLiteral("error")).toString(), QStringLiteral("bad_args"));
}

void McpTest::detectBeatsFindsClickTempoAndPublishes()
{
    if (ffmpegPath().isEmpty())
        QSKIP("ffmpeg not available to generate a test clip");
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString source = dir.filePath(QStringLiteral("clicks.wav"));
    QVERIFY(writeClickTrack(source, 12));

    AssetLibrary library;
    AppController state(&library);
    drift::mcp::McpDispatcher dispatcher(&state);
    QVERIFY(!importAndPlace(dispatcher, source, 0.0).isEmpty());

    const QJsonObject beats = dispatcher.applyOne(
        QStringLiteral("detect_beats"),
        {{QStringLiteral("start"), 0.0}, {QStringLiteral("duration"), 10.0}});
    QVERIFY2(beats.value(QStringLiteral("ok")).toBool(),
             qPrintable(QJsonDocument(beats).toJson(QJsonDocument::Compact)));

    const double bpm = beats.value(QStringLiteral("bpm")).toDouble();
    QVERIFY2(std::abs(bpm - 120.0) < 3.0, qPrintable(QStringLiteral("bpm %1").arg(bpm)));
    QVERIFY(!beats.value(QStringLiteral("beats")).toArray().isEmpty());
    QVERIFY(!beats.value(QStringLiteral("onsets")).toArray().isEmpty());
    QCOMPARE(beats.value(QStringLiteral("cached")).toBool(), false);

    // The same range comes back from cache rather than re-mixing.
    const QJsonObject again = dispatcher.applyOne(
        QStringLiteral("detect_beats"),
        {{QStringLiteral("start"), 0.0}, {QStringLiteral("duration"), 10.0}});
    QCOMPARE(again.value(QStringLiteral("cached")).toBool(), true);

    // And the editor sees the same analysis the agent got.
    const QJsonObject detail = dispatcher.inspect({{QStringLiteral("detail"), true}});
    const QJsonObject state_ = detail.value(QStringLiteral("beats")).toObject();
    QCOMPARE(state_.value(QStringLiteral("analysed")).toBool(), true);
    QCOMPARE(state_.value(QStringLiteral("stale")).toBool(), false);
    QVERIFY(std::abs(state_.value(QStringLiteral("bpm")).toDouble() - bpm) < 0.5);

    // Arming the layers is what turns beats into snap targets.
    const QJsonObject layers = dispatcher.applyOne(
        QStringLiteral("set_beat_layers"), {{QStringLiteral("grid"), true}});
    QVERIFY(layers.value(QStringLiteral("ok")).toBool());
    QCOMPARE(layers.value(QStringLiteral("gridVisible")).toBool(), true);
    QVERIFY(layers.value(QStringLiteral("snapTargets")).toInt() > 0);
}

void McpTest::splitOnBeatsCutsAndUndoesAsOneStep()
{
    if (ffmpegPath().isEmpty())
        QSKIP("ffmpeg not available to generate a test clip");
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString source = dir.filePath(QStringLiteral("clicks.wav"));
    QVERIFY(writeClickTrack(source, 12));

    AssetLibrary library;
    AppController state(&library);
    drift::mcp::McpDispatcher dispatcher(&state);
    const QString clip = importAndPlace(dispatcher, source, 0.0);
    QVERIFY(!clip.isEmpty());

    const QJsonObject beats = dispatcher.applyOne(
        QStringLiteral("detect_beats"),
        {{QStringLiteral("start"), 0.0}, {QStringLiteral("duration"), 10.0}});
    QVERIFY(beats.value(QStringLiteral("ok")).toBool());
    if (beats.value(QStringLiteral("beats")).toArray().isEmpty())
        QSKIP("no tempo found in the generated click track");

    const int clipsBefore = dispatcher.inspect({}).value(QStringLiteral("clips")).toInt();

    const QJsonObject split = dispatcher.applyOne(
        QStringLiteral("split_on_beats"),
        {{QStringLiteral("clip"), clip}, {QStringLiteral("unit"), QStringLiteral("bar")}});
    QVERIFY2(split.value(QStringLiteral("ok")).toBool(),
             qPrintable(QJsonDocument(split).toJson(QJsonDocument::Compact)));

    const QJsonArray produced = split.value(QStringLiteral("clips")).toArray();
    QVERIFY(produced.size() > 1);
    QCOMPARE(produced.at(0).toString(), clip); // the original id names the first piece
    for (const QJsonValue &v : produced)
        QVERIFY(state.mcp()->locateClip(v.toString()).first >= 0);
    QCOMPARE(dispatcher.inspect({}).value(QStringLiteral("clips")).toInt(),
             clipsBefore + produced.size() - 1);

    // However many cuts it made, it is one step.
    QVERIFY(state.undoAvailable());
    state.undo();
    QCOMPARE(dispatcher.inspect({}).value(QStringLiteral("clips")).toInt(), clipsBefore);
}

void McpTest::snapClipsToBeatsRespectsMaxDistance()
{
    if (ffmpegPath().isEmpty())
        QSKIP("ffmpeg not available to generate a test clip");
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString source = dir.filePath(QStringLiteral("clicks.wav"));
    QVERIFY(writeClickTrack(source, 12));

    AssetLibrary library;
    AppController state(&library);
    drift::mcp::McpDispatcher dispatcher(&state);
    QVERIFY(!importAndPlace(dispatcher, source, 0.0).isEmpty());

    const QJsonObject beats = dispatcher.applyOne(
        QStringLiteral("detect_beats"),
        {{QStringLiteral("start"), 0.0}, {QStringLiteral("duration"), 10.0}});
    QVERIFY(beats.value(QStringLiteral("ok")).toBool());
    if (beats.value(QStringLiteral("beats")).toArray().isEmpty())
        QSKIP("no tempo found in the generated click track");

    // A title on its own lane, deliberately nowhere near a beat.
    const QJsonObject text = dispatcher.applyOne(
        QStringLiteral("add_text"),
        {{QStringLiteral("text"), QStringLiteral("A")}, {QStringLiteral("at"), 20.0}});
    QVERIFY(text.value(QStringLiteral("ok")).toBool());
    const QString title = text.value(QStringLiteral("id")).toString();

    const QJsonObject snapped = dispatcher.applyOne(
        QStringLiteral("snap_clips_to_beats"),
        {{QStringLiteral("clips"), QJsonArray{title}}, {QStringLiteral("max_distance"), 0.25}});
    QVERIFY(snapped.value(QStringLiteral("ok")).toBool());
    QCOMPARE(snapped.value(QStringLiteral("moved")).toArray().size(), 0);

    const QJsonArray skipped = snapped.value(QStringLiteral("skipped")).toArray();
    QCOMPARE(skipped.size(), 1);
    QCOMPARE(skipped.at(0).toObject().value(QStringLiteral("reason")).toString(),
             QStringLiteral("too_far"));

    // With a wide enough window it does move, and reports where it actually landed.
    const QJsonObject wide = dispatcher.applyOne(
        QStringLiteral("snap_clips_to_beats"),
        {{QStringLiteral("clips"), QJsonArray{title}}, {QStringLiteral("max_distance"), 60.0}});
    QVERIFY(wide.value(QStringLiteral("ok")).toBool());
    const QJsonArray moved = wide.value(QStringLiteral("moved")).toArray();
    QCOMPARE(moved.size(), 1);
    QVERIFY(moved.at(0).toObject().contains(QStringLiteral("to")));
}

// normalize_volume measures the clip *through* its current volume, so the correction has to be
// relative to it. Writing the gain absolutely threw the existing level away and made a second call
// with the same target land somewhere else.
// duck_under used to sample one rest level at the playhead and write it flat at every span, and
// to append keys on every run rather than replacing the ones it wrote. Run twice with the same
// arguments it therefore pumped, because each pass read its rest level off the curve the previous
// pass had already pulled down.
void McpTest::duckUnderIsIdempotentAndKeepsTheEnvelope()
{
    if (ffmpegPath().isEmpty())
        QSKIP("ffmpeg not available to generate a test clip");
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString voice = dir.filePath(QStringLiteral("voice.wav"));
    QVERIFY(writeHalfSilentTone(voice)); // 2 s of tone then 2 s of silence
    const QString bed = dir.filePath(QStringLiteral("bed.wav"));
    QVERIFY(runFfmpeg({QStringLiteral("-f"), QStringLiteral("lavfi"), QStringLiteral("-i"),
                       QStringLiteral("sine=frequency=220:sample_rate=48000:duration=12"),
                       QStringLiteral("-c:a"), QStringLiteral("pcm_s16le"), bed}));

    AssetLibrary library;
    AppController state(&library);
    drift::mcp::McpDispatcher dispatcher(&state);

    const QString music = importAndPlace(dispatcher, bed, 0.0);
    QVERIFY(!music.isEmpty());

    // The voice needs its own lane, and it must not start at zero: with `start - attack` clamped to
    // the head of the clip, the key times would stop depending on the attack at all.
    const QJsonObject importedVoice = dispatcher.applyOne(
        QStringLiteral("import_media"), {{QStringLiteral("paths"), QJsonArray{voice}}});
    QVERIFY2(importedVoice.value(QStringLiteral("ok")).toBool(),
             qPrintable(QJsonDocument(importedVoice).toJson(QJsonDocument::Compact)));
    const QJsonObject placedVoice = dispatcher.applyOne(
        QStringLiteral("place_clip"),
        {{QStringLiteral("asset"), QStringLiteral("voice.wav")}, {QStringLiteral("at"), 2.0},
         {QStringLiteral("new_track"), true}});
    QVERIFY2(placedVoice.value(QStringLiteral("ok")).toBool(),
             qPrintable(QJsonDocument(placedVoice).toJson(QJsonDocument::Compact)));
    const QString speech = placedVoice.value(QStringLiteral("id")).toString();
    QCOMPARE(placedVoice.value(QStringLiteral("start")).toDouble(), 2.0);

    const auto duck = [&](double attack) {
        return dispatcher.applyOne(
            QStringLiteral("duck_under"),
            {{QStringLiteral("clip"), music}, {QStringLiteral("over_clips"), QJsonArray{speech}},
             {QStringLiteral("amount"), 0.3}, {QStringLiteral("attack"), attack}});
    };
    const auto volumeKeys = [&] {
        const QJsonObject keys = dispatcher.applyOne(
            QStringLiteral("list_keyframes"),
            {{QStringLiteral("clip"), music}, {QStringLiteral("prop"), QStringLiteral("volume")}});
        return keys.value(QStringLiteral("keys")).toArray();
    };

    const QJsonObject first = duck(0.12);
    QVERIFY2(first.value(QStringLiteral("ok")).toBool(),
             qPrintable(QJsonDocument(first).toJson(QJsonDocument::Compact)));
    const QJsonArray afterFirst = volumeKeys();
    QVERIFY2(afterFirst.size() >= 4,
             qPrintable(QStringLiteral("expected a dip, got %1 keys").arg(afterFirst.size())));

    // Re-running with a different attack moves the key times. The op owns those windows, so the
    // second pass must replace its own work rather than interleaving a second set of keys.
    const QJsonObject moved = duck(0.4);
    QVERIFY2(moved.value(QStringLiteral("ok")).toBool(),
             qPrintable(QJsonDocument(moved).toJson(QJsonDocument::Compact)));
    const QJsonArray afterMoved = volumeKeys();
    QVERIFY2(afterMoved.size() == afterFirst.size(),
             qPrintable(QStringLiteral("keys grew from %1 to %2 when the attack changed")
                            .arg(afterFirst.size()).arg(afterMoved.size())));

    // And the rest level must not have crept toward the ducked level on the way.
    QCOMPARE(moved.value(QStringLiteral("rest")).toDouble(),
             first.value(QStringLiteral("rest")).toDouble());

    // Running it again unchanged must leave the curve exactly as it was.
    const QJsonObject second = duck(0.4);
    QVERIFY2(second.value(QStringLiteral("ok")).toBool(),
             qPrintable(QJsonDocument(second).toJson(QJsonDocument::Compact)));
    const QJsonArray afterSecond = volumeKeys();
    QCOMPARE(afterSecond.size(), afterMoved.size());
    for (int i = 0; i < afterMoved.size(); ++i) {
        const QJsonObject a = afterMoved.at(i).toObject();
        const QJsonObject b = afterSecond.at(i).toObject();
        QVERIFY2(qAbs(a.value(QStringLiteral("value")).toDouble()
                      - b.value(QStringLiteral("value")).toDouble()) < 1e-6,
                 qPrintable(QStringLiteral("key %1 moved from %2 to %3 on a repeat run")
                                .arg(i)
                                .arg(a.value(QStringLiteral("value")).toDouble())
                                .arg(b.value(QStringLiteral("value")).toDouble())));
    }
}

void McpTest::normalizeVolumeIsRelativeAndIdempotent()
{
    if (ffmpegPath().isEmpty())
        QSKIP("ffmpeg not available to generate a test clip");
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString source = dir.filePath(QStringLiteral("tone.wav"));
    QVERIFY(writeHalfSilentTone(source));

    AssetLibrary library;
    AppController state(&library);
    drift::mcp::McpDispatcher dispatcher(&state);
    const QString clip = importAndPlace(dispatcher, source, 0.0);
    QVERIFY(!clip.isEmpty());

    const QJsonObject first = dispatcher.applyOne(
        QStringLiteral("normalize_volume"),
        {{QStringLiteral("clip"), clip}, {QStringLiteral("target_lufs"), -20.0}});
    QVERIFY2(first.value(QStringLiteral("ok")).toBool(),
             qPrintable(QJsonDocument(first).toJson(QJsonDocument::Compact)));
    const double firstVolume = first.value(QStringLiteral("value")).toDouble();
    QVERIFY(firstVolume > 0.0);

    // Already at the target: the second pass must barely move it.
    const QJsonObject second = dispatcher.applyOne(
        QStringLiteral("normalize_volume"),
        {{QStringLiteral("clip"), clip}, {QStringLiteral("target_lufs"), -20.0}});
    QVERIFY2(second.value(QStringLiteral("ok")).toBool(),
             qPrintable(QJsonDocument(second).toJson(QJsonDocument::Compact)));
    const double secondVolume = second.value(QStringLiteral("value")).toDouble();
    QVERIFY2(qAbs(secondVolume - firstVolume) < 0.05 * firstVolume,
             qPrintable(QStringLiteral("first %1 then %2").arg(firstVolume).arg(secondVolume)));
    QVERIFY2(qAbs(second.value(QStringLiteral("measured_lufs")).toDouble() + 20.0) < 1.0,
             qPrintable(QStringLiteral("measured %1 after normalising to -20")
                            .arg(second.value(QStringLiteral("measured_lufs")).toDouble())));
}

// Times come back over MCP rounded to 3 decimals, so a caller that reads a keyframe's time and
// writes a new value at it is up to 500 us away from the key it means. The write used to mint a
// second key beside the first, which then fought with it on playback.
// Keyframe times are relative to the clip, and the write was clamped only at the low end. A write
// made with the playhead past the clip stored a key beyond its end — one that can never render but
// still bends the curve up to it — and the whole class of stray keys was invisible until something
// drifted on screen.
void McpTest::keyframeWritesStayInsideTheClip()
{
    AssetLibrary library;
    AppController state(&library);
    drift::mcp::McpDispatcher dispatcher(&state);

    const QJsonObject text = dispatcher.applyOne(
        QStringLiteral("add_text"),
        {{QStringLiteral("text"), QStringLiteral("A")}, {QStringLiteral("at"), 2.0}});
    QVERIFY(text.value(QStringLiteral("ok")).toBool());
    const QString clip = text.value(QStringLiteral("id")).toString();
    const double start = text.value(QStringLiteral("start")).toDouble();
    const double end = start + text.value(QStringLiteral("dur")).toDouble();
    QVERIFY(end > start);

    // Well past the end, and well before the start.
    for (const double at : {end + 5.0, start - 5.0}) {
        QVERIFY(dispatcher
                    .applyOne(QStringLiteral("set_keyframe"),
                              {{QStringLiteral("clip"), clip},
                               {QStringLiteral("prop"), QStringLiteral("opacity")},
                               {QStringLiteral("at"), at}, {QStringLiteral("value"), 0.5}})
                    .value(QStringLiteral("ok"))
                    .toBool());
    }

    const QJsonObject keys = dispatcher.applyOne(
        QStringLiteral("list_keyframes"),
        {{QStringLiteral("clip"), clip}, {QStringLiteral("prop"), QStringLiteral("opacity")}});
    QVERIFY(keys.value(QStringLiteral("ok")).toBool());
    for (const QJsonValue &v : keys.value(QStringLiteral("keys")).toArray()) {
        const double at = v.toObject().value(QStringLiteral("seconds")).toDouble();
        QVERIFY2(at >= start - 1e-6 && at <= end + 1e-6,
                 qPrintable(QStringLiteral("key at %1 is outside the clip [%2, %3]")
                                .arg(at).arg(start).arg(end)));
    }
}

void McpTest::writingAtAKeyframeReadbackTimeReusesTheKey()
{
    AssetLibrary library;
    AppController state(&library);
    drift::mcp::McpDispatcher dispatcher(&state);

    const QJsonObject text = dispatcher.applyOne(
        QStringLiteral("add_text"),
        {{QStringLiteral("text"), QStringLiteral("A")}, {QStringLiteral("at"), 0.0}});
    QVERIFY(text.value(QStringLiteral("ok")).toBool());
    const QString clip = text.value(QStringLiteral("id")).toString();

    // A time that does not survive 3-decimal rounding intact.
    const double awkward = 1.23456;
    QVERIFY(dispatcher
                .applyOne(QStringLiteral("set_keyframe"),
                          {{QStringLiteral("clip"), clip}, {QStringLiteral("prop"), QStringLiteral("opacity")},
                           {QStringLiteral("at"), awkward}, {QStringLiteral("value"), 0.4}})
                .value(QStringLiteral("ok"))
                .toBool());

    const QJsonObject read = dispatcher.applyOne(
        QStringLiteral("list_keyframes"),
        {{QStringLiteral("clip"), clip}, {QStringLiteral("prop"), QStringLiteral("opacity")}});
    QVERIFY(read.value(QStringLiteral("ok")).toBool());
    QCOMPARE(read.value(QStringLiteral("keys")).toArray().size(), 1);
    const double exact = read.value(QStringLiteral("keys")).toArray().at(0).toObject()
                             .value(QStringLiteral("seconds")).toDouble();
    // What a client actually receives: replies are rounded to 3 decimals on the way out, so this
    // is the number the caller has to write back with. In-process the dispatcher hands back full
    // precision, so round it here the way the wire would.
    const double reported = std::round(exact * 1000.0) / 1000.0;
    QVERIFY2(!qFuzzyCompare(reported, exact), "the rounded time was expected to differ");

    // Writing at the time the reply gave must land on the key that is already there.
    QVERIFY(dispatcher
                .applyOne(QStringLiteral("set_keyframe"),
                          {{QStringLiteral("clip"), clip}, {QStringLiteral("prop"), QStringLiteral("opacity")},
                           {QStringLiteral("at"), reported}, {QStringLiteral("value"), 0.9}})
                .value(QStringLiteral("ok"))
                .toBool());

    const QJsonObject after = dispatcher.applyOne(
        QStringLiteral("list_keyframes"),
        {{QStringLiteral("clip"), clip}, {QStringLiteral("prop"), QStringLiteral("opacity")}});
    const QJsonArray keys = after.value(QStringLiteral("keys")).toArray();
    QVERIFY2(keys.size() == 1,
             qPrintable(QStringLiteral("expected one key, got %1").arg(keys.size())));
    QCOMPARE(keys.at(0).toObject().value(QStringLiteral("value")).toDouble(), 0.9);

    // A key the author really did put close by is still its own key.
    QVERIFY(dispatcher
                .applyOne(QStringLiteral("set_keyframe"),
                          {{QStringLiteral("clip"), clip}, {QStringLiteral("prop"), QStringLiteral("opacity")},
                           {QStringLiteral("at"), awkward + 0.02}, {QStringLiteral("value"), 0.1}})
                .value(QStringLiteral("ok"))
                .toBool());
    const QJsonObject distinct = dispatcher.applyOne(
        QStringLiteral("list_keyframes"),
        {{QStringLiteral("clip"), clip}, {QStringLiteral("prop"), QStringLiteral("opacity")}});
    QCOMPARE(distinct.value(QStringLiteral("keys")).toArray().size(), 2);
}

void McpTest::keyframeEasingThroughMcp()
{
    AssetLibrary library;
    AppController state(&library);
    drift::mcp::McpDispatcher dispatcher(&state);

    const QJsonObject text = dispatcher.applyOne(
        QStringLiteral("add_text"),
        {{QStringLiteral("text"), QStringLiteral("A")}, {QStringLiteral("at"), 0.0}});
    QVERIFY(text.value(QStringLiteral("ok")).toBool());
    const QString clip = text.value(QStringLiteral("id")).toString();
    for (const double at : {0.0, 1.0, 2.0}) {
        QVERIFY(dispatcher
                    .applyOne(QStringLiteral("set_keyframe"),
                              {{QStringLiteral("clip"), clip}, {QStringLiteral("prop"), QStringLiteral("opacity")},
                               {QStringLiteral("at"), at}, {QStringLiteral("value"), 0.2 * (at + 1.0)}})
                    .value(QStringLiteral("ok"))
                    .toBool());
    }

    const QJsonObject presets = dispatcher.applyOne(QStringLiteral("list_easing_presets"), {});
    QVERIFY(presets.value(QStringLiteral("ok")).toBool());
    QStringList ids;
    for (const QJsonValue &v : presets.value(QStringLiteral("presets")).toArray()) {
        ids.append(v.toObject().value(QStringLiteral("id")).toString());
        QVERIFY(!v.toObject().contains(QStringLiteral("samples")));
    }
    QVERIFY(ids.contains(QStringLiteral("elasticOut")));
    QVERIFY(ids.contains(QStringLiteral("linear")));

    auto keysOf = [&]() {
        return dispatcher
            .applyOne(QStringLiteral("list_keyframes"),
                      {{QStringLiteral("clip"), clip}, {QStringLiteral("prop"), QStringLiteral("opacity")}})
            .value(QStringLiteral("keys"))
            .toArray();
    };
    auto setEasing = [&](QJsonObject extra) {
        extra.insert(QStringLiteral("clip"), clip);
        extra.insert(QStringLiteral("prop"), QStringLiteral("opacity"));
        return dispatcher.applyOne(QStringLiteral("set_keyframe_easing"), extra);
    };

    QVERIFY(setEasing({{QStringLiteral("at"), 0.0}, {QStringLiteral("preset"), QStringLiteral("cubicOut")}})
                .value(QStringLiteral("ok"))
                .toBool());
    QCOMPARE(keysOf().at(0).toObject().value(QStringLiteral("segmentEasing")).toString(), QStringLiteral("cubicOut"));
    QVERIFY(!keysOf().at(2).toObject().contains(QStringLiteral("segmentEasing")));

    QVERIFY(setEasing({{QStringLiteral("at"), 1.0},
                       {QStringLiteral("bezier"), QJsonArray{0.1, 0.7, 0.2, 1.0}}})
                .value(QStringLiteral("ok"))
                .toBool());
    const QJsonObject bezier = keysOf().at(1).toObject().value(QStringLiteral("segmentEasing")).toObject();
    QCOMPARE(bezier.value(QStringLiteral("kind")).toString(), QStringLiteral("bezier"));
    QCOMPARE(bezier.value(QStringLiteral("x1")).toDouble(), 0.1);

    QVERIFY(setEasing({{QStringLiteral("at"), 0.0}, {QStringLiteral("fn"), QStringLiteral("bounceOut")}})
                .value(QStringLiteral("ok"))
                .toBool());
    // bounceOut at the default amplitude and period is the built-in preset, so the readback names it.
    QCOMPARE(keysOf().at(0).toObject().value(QStringLiteral("segmentEasing")).toString(), QStringLiteral("bounceOut"));

    QVERIFY(setEasing({{QStringLiteral("all"), true}, {QStringLiteral("preset"), QStringLiteral("expoIn")}})
                .value(QStringLiteral("ok"))
                .toBool());
    QCOMPARE(keysOf().at(0).toObject().value(QStringLiteral("segmentEasing")).toString(), QStringLiteral("expoIn"));
    QCOMPARE(keysOf().at(1).toObject().value(QStringLiteral("segmentEasing")).toString(), QStringLiteral("expoIn"));

    const QJsonObject unknown = setEasing({{QStringLiteral("at"), 0.0}, {QStringLiteral("preset"), QStringLiteral("noSuchCurve")}});
    QVERIFY(!unknown.value(QStringLiteral("ok")).toBool());
    QCOMPARE(unknown.value(QStringLiteral("error")).toString(), QStringLiteral("bad_args"));

    const QJsonObject twoShapes = setEasing({{QStringLiteral("at"), 0.0}, {QStringLiteral("preset"), QStringLiteral("linear")},
                                             {QStringLiteral("fn"), QStringLiteral("elasticIn")}});
    QVERIFY(!twoShapes.value(QStringLiteral("ok")).toBool());
    QCOMPARE(twoShapes.value(QStringLiteral("error")).toString(), QStringLiteral("bad_args"));
}

// --- Graph editor tools: one parity test per tool --------------------------------------------
namespace {
QString makeThreeKeyClip(drift::mcp::McpDispatcher &dispatcher)
{
    const QJsonObject text = dispatcher.applyOne(QStringLiteral("add_text"),
                                                 {{QStringLiteral("text"), QStringLiteral("A")}, {QStringLiteral("at"), 0.0}});
    const QString clip = text.value(QStringLiteral("id")).toString();
    for (const double at : {0.0, 1.0, 2.0}) {
        dispatcher.applyOne(QStringLiteral("set_keyframe"),
                            {{QStringLiteral("clip"), clip}, {QStringLiteral("prop"), QStringLiteral("opacity")},
                             {QStringLiteral("at"), at}, {QStringLiteral("value"), 0.2 * (at + 1.0)}});
    }
    return clip;
}
} // namespace

void McpTest::setEasingThroughMcp()
{
    AssetLibrary library;
    AppController state(&library);
    drift::mcp::McpDispatcher dispatcher(&state);
    const QString clip = makeThreeKeyClip(dispatcher);
    auto keys = [&]() {
        return dispatcher.applyOne(QStringLiteral("list_keyframes"),
                                   {{QStringLiteral("clip"), clip}, {QStringLiteral("prop"), QStringLiteral("opacity")}})
            .value(QStringLiteral("keys")).toArray();
    };
    auto ease = [&](const QString &preset, QJsonObject extra = {}) {
        extra.insert(QStringLiteral("clip"), clip);
        extra.insert(QStringLiteral("prop"), QStringLiteral("opacity"));
        extra.insert(QStringLiteral("preset"), preset);
        return dispatcher.applyOne(QStringLiteral("set_easing"), extra);
    };

    // Smooth is the engine's own Ease: handles a third of the span, flat.
    QJsonObject result = ease(QStringLiteral("smooth"), {{QStringLiteral("at"), 0.0}});
    QVERIFY(result.value(QStringLiteral("ok")).toBool());
    QCOMPARE(result.value(QStringLiteral("preset")).toString(), QStringLiteral("smooth"));
    const QJsonObject first = keys().at(0).toObject();
    QVERIFY(qAbs(first.value(QStringLiteral("outDx")).toDouble() - 1.0 / 3.0) < 1e-5); // seconds; a third of the 1 s span
    QCOMPARE(first.value(QStringLiteral("outDy")).toDouble(), 0.0);

    QVERIFY(ease(QStringLiteral("bounce"), {{QStringLiteral("at"), 0.0}}).value(QStringLiteral("ok")).toBool());
    QCOMPARE(keys().at(0).toObject().value(QStringLiteral("segmentEasing")).toString(), QStringLiteral("bounceOut"));
    QVERIFY(ease(QStringLiteral("linear"), {{QStringLiteral("all"), true}}).value(QStringLiteral("ok")).toBool());
    QCOMPARE(keys().at(1).toObject().value(QStringLiteral("segmentEasing")).toString(), QStringLiteral("linear"));
    QVERIFY(ease(QStringLiteral("overshoot"), {{QStringLiteral("at"), 1.0}}).value(QStringLiteral("ok")).toBool());
    QVERIFY(ease(QStringLiteral("easeOut"), {{QStringLiteral("at"), 1.0}}).value(QStringLiteral("ok")).toBool());

    const QJsonObject bad = ease(QStringLiteral("wobbly"), {{QStringLiteral("at"), 0.0}});
    QVERIFY(!bad.value(QStringLiteral("ok")).toBool());
    QCOMPARE(bad.value(QStringLiteral("error")).toString(), QStringLiteral("bad_args"));
}

void McpTest::setBezierHandlesThroughMcp()
{
    AssetLibrary library;
    AppController state(&library);
    drift::mcp::McpDispatcher dispatcher(&state);
    const QString clip = makeThreeKeyClip(dispatcher);
    auto handles = [&](QJsonObject extra) {
        extra.insert(QStringLiteral("clip"), clip);
        extra.insert(QStringLiteral("prop"), QStringLiteral("opacity"));
        return dispatcher.applyOne(QStringLiteral("set_bezier_handles"), extra);
    };
    const QJsonObject good = handles({{QStringLiteral("at"), 1.0}, {QStringLiteral("inDx"), -0.4}, {QStringLiteral("inDy"), -0.1},
                                      {QStringLiteral("outDx"), 0.5}, {QStringLiteral("outDy"), 0.2},
                                      {QStringLiteral("corner"), true}});
    QVERIFY(good.value(QStringLiteral("ok")).toBool());
    const QJsonObject key = dispatcher.applyOne(QStringLiteral("list_keyframes"),
                                                {{QStringLiteral("clip"), clip}, {QStringLiteral("prop"), QStringLiteral("opacity")}})
                                .value(QStringLiteral("keys")).toArray().at(1).toObject();
    QVERIFY(key.value(QStringLiteral("corner")).toBool());
    QVERIFY(key.value(QStringLiteral("outDx")).toDouble() > 0.0);
    QVERIFY(key.value(QStringLiteral("inDx")).toDouble() < 0.0);

    // Every handle field is required, wrong-way and too-long handles are refused.
    QVERIFY(!handles({{QStringLiteral("at"), 1.0}, {QStringLiteral("outDx"), 0.5}}).value(QStringLiteral("ok")).toBool());
    QVERIFY(!handles({{QStringLiteral("at"), 1.0}, {QStringLiteral("inDx"), 0.4}, {QStringLiteral("inDy"), 0.0},
                      {QStringLiteral("outDx"), 0.5}, {QStringLiteral("outDy"), 0.0}}).value(QStringLiteral("ok")).toBool());
    const QJsonObject tooLong = handles({{QStringLiteral("at"), 1.0}, {QStringLiteral("inDx"), -0.4}, {QStringLiteral("inDy"), 0.0},
                                         {QStringLiteral("outDx"), 5.0}, {QStringLiteral("outDy"), 0.0}});
    QVERIFY(!tooLong.value(QStringLiteral("ok")).toBool());
    QCOMPARE(tooLong.value(QStringLiteral("error")).toString(), QStringLiteral("bad_args"));
    QVERIFY(!handles({{QStringLiteral("at"), 1.5}, {QStringLiteral("inDx"), 0.0}, {QStringLiteral("inDy"), 0.0},
                      {QStringLiteral("outDx"), 0.0}, {QStringLiteral("outDy"), 0.0}}).value(QStringLiteral("ok")).toBool());
}

void McpTest::setTimeRemapThroughMcp()
{
    AssetLibrary library;
    AppController state(&library);
    drift::mcp::McpDispatcher dispatcher(&state);
    // The conversion of points to a ramp is covered exactly by tst_curvegraph; here: the tool's own
    // checks. (A media-backed clip is needed to apply a ramp; text clips cannot carry one.)
    const QString clip = makeThreeKeyClip(dispatcher);
    auto remap = [&](const QJsonArray &points, QJsonObject extra = {}) {
        extra.insert(QStringLiteral("clip"), clip);
        extra.insert(QStringLiteral("points"), points);
        return dispatcher.applyOne(QStringLiteral("set_time_remap"), extra);
    };
    auto point = [](double timeline, double source) {
        return QJsonObject{{QStringLiteral("timeline"), timeline}, {QStringLiteral("source"), source}};
    };
    QCOMPARE(remap({point(0, 0)}).value(QStringLiteral("error")).toString(), QStringLiteral("bad_args"));
    QCOMPARE(remap({point(0, 0), point(0, 1)}).value(QStringLiteral("error")).toString(), QStringLiteral("bad_args"));
    QCOMPARE(remap({point(0, 1), point(1, 0)}).value(QStringLiteral("error")).toString(), QStringLiteral("bad_args"));
    QCOMPARE(remap({point(0, 0), point(1, 1)}, {{QStringLiteral("interpolation"), QStringLiteral("magic")}})
                 .value(QStringLiteral("error")).toString(),
             QStringLiteral("bad_args"));
    QCOMPARE(remap({QJsonObject{{QStringLiteral("timeline"), 0}}, point(1, 1)}).value(QStringLiteral("error")).toString(),
             QStringLiteral("bad_args"));
    // Valid points on a clip that cannot carry a ramp are refused the way set_speed_curve refuses.
    const QJsonObject onText = remap({point(0, 0), point(2, 1), point(3, 2)});
    QVERIFY(!onText.value(QStringLiteral("ok")).toBool());
    QCOMPARE(onText.value(QStringLiteral("error")).toString(), QStringLiteral("bad_args"));
}

void McpTest::describeCurveThroughMcp()
{
    AssetLibrary library;
    AppController state(&library);
    drift::mcp::McpDispatcher dispatcher(&state);
    const QString clip = makeThreeKeyClip(dispatcher);
    QVERIFY(dispatcher.applyOne(QStringLiteral("set_easing"),
                                {{QStringLiteral("clip"), clip}, {QStringLiteral("prop"), QStringLiteral("opacity")},
                                 {QStringLiteral("preset"), QStringLiteral("smooth")}, {QStringLiteral("all"), true}})
                .value(QStringLiteral("ok")).toBool());
    const QJsonObject curve = dispatcher.applyOne(
        QStringLiteral("describe_curve"),
        {{QStringLiteral("clip"), clip}, {QStringLiteral("prop"), QStringLiteral("opacity")}, {QStringLiteral("samples"), 64}});
    QVERIFY(curve.value(QStringLiteral("ok")).toBool());
    QCOMPARE(curve.value(QStringLiteral("keys")).toArray().size(), 3);
    const QJsonArray samples = curve.value(QStringLiteral("samples")).toArray();
    QCOMPARE(samples.size(), 65);
    QCOMPARE(samples.first().toObject().value(QStringLiteral("value")).toDouble(), 0.2);
    QVERIFY(qAbs(samples.last().toObject().value(QStringLiteral("value")).toDouble() - 0.6) < 1e-9);
    // Smooth over 0.2 in 1 s peaks at 1.5 * 0.2 = 0.3 per second, in the middle of a segment (not at a key).
    QVERIFY(qAbs(curve.value(QStringLiteral("peakSpeed")).toDouble() - 0.3) < 5e-3);
    QVERIFY(qAbs(curve.value(QStringLiteral("min")).toDouble() - 0.2) < 1e-9);
    QVERIFY(qAbs(curve.value(QStringLiteral("max")).toDouble() - 0.6) < 1e-9);

    QVERIFY(!dispatcher.applyOne(QStringLiteral("describe_curve"), {{QStringLiteral("clip"), clip}}).value(QStringLiteral("ok")).toBool());
    QVERIFY(!dispatcher.applyOne(QStringLiteral("describe_curve"),
                                 {{QStringLiteral("clip"), clip}, {QStringLiteral("what"), QStringLiteral("nope")}})
                 .value(QStringLiteral("ok")).toBool());
    QVERIFY(!dispatcher.applyOne(QStringLiteral("describe_curve"),
                                 {{QStringLiteral("clip"), clip}, {QStringLiteral("prop"), QStringLiteral("volume")}})
                 .value(QStringLiteral("ok")).toBool());
}

void McpTest::setVolumeRoundTrips()
{
    AssetLibrary library;
    AppController state(&library);
    drift::mcp::McpDispatcher dispatcher(&state);

    const QJsonObject text = dispatcher.applyOne(
        QStringLiteral("add_text"),
        {{QStringLiteral("text"), QStringLiteral("A")}, {QStringLiteral("at"), 0.0}});
    QVERIFY(text.value(QStringLiteral("ok")).toBool());
    const QString clip = text.value(QStringLiteral("id")).toString();

    const QJsonObject set = dispatcher.applyOne(
        QStringLiteral("set_volume"),
        {{QStringLiteral("clip"), clip}, {QStringLiteral("value"), 0.5}});
    QVERIFY2(set.value(QStringLiteral("ok")).toBool(),
             qPrintable(QJsonDocument(set).toJson(QJsonDocument::Compact)));
    QCOMPARE(set.value(QStringLiteral("value")).toDouble(), 0.5);
    QCOMPARE(set.value(QStringLiteral("volumeKeys")).toInt(), 1);

    const QJsonObject keys = dispatcher.applyOne(
        QStringLiteral("list_keyframes"),
        {{QStringLiteral("clip"), clip}, {QStringLiteral("prop"), QStringLiteral("volume")}});
    QVERIFY(keys.value(QStringLiteral("ok")).toBool());
    const QJsonArray points = keys.value(QStringLiteral("keys")).toArray();
    QCOMPARE(points.size(), 1);
    QCOMPARE(points.at(0).toObject().value(QStringLiteral("value")).toDouble(), 0.5);

    // Out of range is refused by the schema range before the mixer sees it.
    const QJsonObject loud = dispatcher.applyOne(
        QStringLiteral("set_volume"),
        {{QStringLiteral("clip"), clip}, {QStringLiteral("value"), 9.0}});
    QCOMPARE(loud.value(QStringLiteral("error")).toString(), QStringLiteral("bad_args"));
    QVERIFY(loud.value(QStringLiteral("detail")).toString().contains(QStringLiteral("0..2")));
}

void McpTest::audioReadOpsAreNotUndoable()
{
    AssetLibrary library;
    AppController state(&library);
    drift::mcp::McpDispatcher dispatcher(&state);

    const QJsonObject result = dispatcher.apply(
        {{QStringLiteral("ops"),
          QJsonArray{QJsonObject{{QStringLiteral("tool"), QStringLiteral("audio_summary")}},
                     QJsonObject{{QStringLiteral("tool"), QStringLiteral("list_shapes")}},
                     QJsonObject{{QStringLiteral("tool"), QStringLiteral("set_beat_layers")},
                                 {QStringLiteral("args"),
                                  QJsonObject{{QStringLiteral("grid"), true}}}}}}});
    QVERIFY2(result.value(QStringLiteral("ok")).toBool(),
             qPrintable(QJsonDocument(result).toJson(QJsonDocument::Compact)));
    QVERIFY(!state.undoAvailable());
}

// The payoff of the whole toolbox: extraSnapTargets() already feeds drift::snapTime, so arming
// the grid makes every ordinary placement op quantise without asking for it. Nothing in the
// audio ops themselves would fail if this stopped working, so it needs its own test.
void McpTest::armedBeatGridMakesMoveClipSnap()
{
    if (ffmpegPath().isEmpty())
        QSKIP("ffmpeg not available to generate a test clip");
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString source = dir.filePath(QStringLiteral("clicks.wav"));
    QVERIFY(writeClickTrack(source, 12));

    AssetLibrary library;
    AppController state(&library);
    drift::mcp::McpDispatcher dispatcher(&state);
    QVERIFY(!importAndPlace(dispatcher, source, 0.0).isEmpty());

    const QJsonObject beats = dispatcher.applyOne(
        QStringLiteral("detect_beats"),
        {{QStringLiteral("start"), 0.0}, {QStringLiteral("duration"), 10.0}});
    QVERIFY(beats.value(QStringLiteral("ok")).toBool());
    const QJsonArray grid = beats.value(QStringLiteral("beats")).toArray();
    if (grid.isEmpty())
        QSKIP("no tempo found in the generated click track");

    // Two beats, seconds apart. They have to be different targets: snapTime does not exclude the
    // clip being moved, so aiming the armed move at where the unarmed one already parked the
    // clip would snap it to itself at distance 0 and prove nothing.
    //
    // Mid-range, so neither is near the targets snapTime always has (0, the playhead, and every
    // clip edge). The title goes on its own text track, so the music clip is not in its way.
    double unarmedBeat = 0.0;
    double beat = 0.0;
    for (const QJsonValue &v : grid) {
        const double t = v.toDouble();
        if (unarmedBeat <= 0.0 && t > 3.0)
            unarmedBeat = t;
        else if (unarmedBeat > 0.0 && t > unarmedBeat + 2.0) {
            beat = t;
            break;
        }
    }
    if (unarmedBeat <= 0.0 || beat <= 0.0)
        QSKIP("no usable pair of beats in the analysed range");

    const QJsonObject text = dispatcher.applyOne(
        QStringLiteral("add_text"),
        {{QStringLiteral("text"), QStringLiteral("A")}, {QStringLiteral("at"), 30.0}});
    QVERIFY(text.value(QStringLiteral("ok")).toBool());
    const QString title = text.value(QStringLiteral("id")).toString();

    // Grid off: the clip lands exactly where it was told, 40 ms off the beat.
    const QJsonObject unarmed = dispatcher.applyOne(
        QStringLiteral("move_clip"),
        {{QStringLiteral("clip"), title}, {QStringLiteral("at"), unarmedBeat + 0.04}});
    QVERIFY(unarmed.value(QStringLiteral("ok")).toBool());
    QVERIFY2(std::abs(unarmed.value(QStringLiteral("placed")).toDouble() - (unarmedBeat + 0.04))
                 < 0.005,
             qPrintable(QJsonDocument(unarmed).toJson(QJsonDocument::Compact)));

    const QJsonObject layers = dispatcher.applyOne(QStringLiteral("set_beat_layers"),
                                                   {{QStringLiteral("grid"), true}});
    QVERIFY2(layers.value(QStringLiteral("snapTargets")).toInt() > 0,
             qPrintable(QJsonDocument(layers).toJson(QJsonDocument::Compact)));

    // Grid on: the same 40 ms miss is now pulled onto the beat.
    const QJsonObject armed = dispatcher.applyOne(
        QStringLiteral("move_clip"),
        {{QStringLiteral("clip"), title}, {QStringLiteral("at"), beat + 0.04}});
    QVERIFY(armed.value(QStringLiteral("ok")).toBool());
    QVERIFY2(std::abs(armed.value(QStringLiteral("placed")).toDouble() - beat) < 0.005,
             qPrintable(QStringLiteral("beat=%1 targets=%2 reply=%3")
                            .arg(beat)
                            .arg(layers.value(QStringLiteral("snapTargets")).toInt())
                            .arg(QString::fromUtf8(
                                QJsonDocument(armed).toJson(QJsonDocument::Compact)))));
}

// --- scene toolbox ----------------------------------------------------------

void McpTest::sceneToolboxExposesSchemas()
{
    const QJsonObject box = drift::mcp::toolboxPayload(QStringLiteral("scene"));
    QVERIFY(box.value(QStringLiteral("ok")).toBool());

    QStringList names;
    for (const QJsonValue &v : box.value(QStringLiteral("tools")).toArray())
        names.append(v.toObject().value(QStringLiteral("name")).toString());

    for (const char *expected : {"detect_scenes", "list_scenes", "describe_clip", "find_scenes",
                                 "split_on_scenes", "bookmark_scenes"}) {
        QVERIFY2(names.contains(QLatin1String(expected)), expected);
    }

    // ai_capabilities belongs to the ai toolbox, not scene.
    const QJsonObject ai = drift::mcp::toolboxPayload(QStringLiteral("ai"));
    QStringList aiNames;
    for (const QJsonValue &v : ai.value(QStringLiteral("tools")).toArray())
        aiNames.append(v.toObject().value(QStringLiteral("name")).toString());
    QVERIFY(aiNames.contains(QStringLiteral("ai_capabilities")));
}

void McpTest::sceneSeekFollowsTheClipsOwnMapping_data()
{
    // kind: plain, freeze, ramp (0.5x -> 4x) or montage (preset). want < 0: no closed form, checked
    // by mapping the result forward through the clip instead.
    QTest::addColumn<QString>("kind");
    QTest::addColumn<double>("start");
    QTest::addColumn<double>("srcIn");
    QTest::addColumn<double>("srcOut");
    QTest::addColumn<double>("speed");
    QTest::addColumn<bool>("reverse");
    QTest::addColumn<double>("scene");
    QTest::addColumn<double>("want");
    const QString plain = QStringLiteral("plain");
    QTest::newRow("1x") << plain << 10.0 << 2.0 << 6.0 << 1.0 << false << 3.0 << 11.0;
    QTest::newRow("2x") << plain << 10.0 << 0.0 << 8.0 << 2.0 << false << 5.0 << 12.5;
    QTest::newRow("reverse") << plain << 10.0 << 0.0 << 4.0 << 1.0 << true << 1.0 << 13.0;
    QTest::newRow("reverse 2x") << plain << 10.0 << 0.0 << 8.0 << 2.0 << true << 6.0 << 11.0;
    // The second piece of a split: its own trim, its own timeline start.
    QTest::newRow("split piece") << plain << 20.0 << 4.0 << 8.0 << 1.0 << false << 5.0 << 21.0;
    QTest::newRow("split, scene before piece") << plain << 20.0 << 4.0 << 8.0 << 1.0 << false << 2.0 << 20.0;
    // A freeze frame holds the moment it was made from, from its first frame.
    QTest::newRow("freeze") << QStringLiteral("freeze") << 10.0 << 3.0 << 0.0 << 0.0 << false << 3.0 << 10.0;
    QTest::newRow("ramp") << QStringLiteral("ramp") << 10.0 << 0.0 << 8.0 << 0.0 << false << 2.0 << -1.0;
    QTest::newRow("ramp late") << QStringLiteral("ramp") << 10.0 << 0.0 << 8.0 << 0.0 << false << 6.5 << -1.0;
    QTest::newRow("ramp reversed") << QStringLiteral("ramp") << 10.0 << 0.0 << 8.0 << 0.0 << true << 2.0 << -1.0;
    QTest::newRow("montage") << QStringLiteral("montage") << 10.0 << 1.0 << 9.0 << 0.0 << false << 4.0 << -1.0;
}

// Stage 35: seekTo spread source time linearly over the clip and flipped reverse by hand, which is
// only right at constant speed. Over a ramp a scene landed seconds away from where it plays. The
// seek now uses the clip's own source -> clip-local mapping, as MCP's scene tools do.
void McpTest::sceneSeekFollowsTheClipsOwnMapping()
{
    QFETCH(QString, kind);
    QFETCH(double, start);
    QFETCH(double, srcIn);
    QFETCH(double, srcOut);
    QFETCH(double, speed);
    QFETCH(bool, reverse);
    QFETCH(double, scene);
    QFETCH(double, want);

    drift::Clip clip;
    clip.id = QStringLiteral("c");
    clip.timelineStart = drift::secondsToUs(start);
    if (kind == QLatin1String("freeze")) {
        drift::makeFreezeFrame(clip, drift::secondsToUs(srcIn), drift::secondsToUs(2.0));
        QVERIFY(drift::isFreezeFrameClip(clip));
    } else {
        clip.srcIn = drift::secondsToUs(srcIn);
        clip.srcOut = drift::secondsToUs(srcOut);
        clip.reverse = reverse;
        if (kind == QLatin1String("ramp")) {
            drift::SpeedPoint slow;
            slow.pos = 0.0;
            slow.speed = 0.5;
            drift::SpeedPoint fast;
            fast.pos = 1.0;
            fast.speed = 4.0;
            clip.speedCurve.setPoints({slow, fast});
            clip.syncDurationFromSpeedCurve();
        } else if (kind == QLatin1String("montage")) {
            clip.speedCurve = drift::speedRampPresetCurve(QStringLiteral("montage"));
            QVERIFY(clip.hasSpeedCurve());
            clip.syncDurationFromSpeedCurve();
        } else {
            clip.speed = speed;
            clip.timelineDuration = drift::TimeUs(std::llround(double(clip.srcOut - clip.srcIn) / speed));
        }
    }

    const drift::TimeUs sourceUs = drift::secondsToUs(scene);
    const drift::TimeUs at = SceneDetectController::sceneTimelineUs(clip, sourceUs);
    QVERIFY2(at >= clip.timelineStart && at <= clip.timelineEnd(),
             qPrintable(QStringLiteral("%1 s is outside the clip").arg(drift::usToSeconds(at))));

    if (want >= 0.0) {
        QVERIFY2(qAbs(at - drift::secondsToUs(want)) <= 1,
                 qPrintable(QStringLiteral("landed at %1 s, want %2 s").arg(drift::usToSeconds(at)).arg(want)));
        return;
    }
    // Ramps: playing the clip at the seek position shows the scene's first frame (within a ms).
    const drift::TimeUs shown = clip.timelineToSourceUs(at);
    QVERIFY2(qAbs(shown - sourceUs) <= 1000,
             qPrintable(QStringLiteral("seek to %1 s shows source %2 s, want %3 s")
                            .arg(drift::usToSeconds(at)).arg(drift::usToSeconds(shown)).arg(scene)));
}

void McpTest::sceneOpsRequireAnalysisFirst()
{
    AssetLibrary library;
    AppController state(&library);
    drift::mcp::McpDispatcher dispatcher(&state);

    // Reading before scanning must say so, rather than returning an empty success that an
    // agent would read as "this clip has no scenes".
    for (const char *tool : {"list_scenes", "describe_clip"}) {
        const QJsonObject result = dispatcher.applyOne(QLatin1String(tool), {});
        QCOMPARE(result.value(QStringLiteral("ok")).toBool(), false);
        QCOMPARE(result.value(QStringLiteral("error")).toString(), QStringLiteral("not_found"));
    }

    // find_scenes searches the cache rather than the live analysis, so an empty timeline is a
    // legitimate empty result, not an error.
    const QJsonObject found = dispatcher.applyOne(QStringLiteral("find_scenes"), {});
    QVERIFY(found.value(QStringLiteral("ok")).toBool());
    QCOMPARE(found.value(QStringLiteral("n")).toInt(), 0);

    // Scene detection on a text clip is a bad request, not a crash.
    state.addTextClip(QStringLiteral("Hello"), 0.0);
    const QString id =
        state.mcp()->compactClip(state.selectedTrack(), state.selectedClip())
            .value(QStringLiteral("id")).toString();
    const QJsonObject onText = dispatcher.applyOne(
        QStringLiteral("detect_scenes"), QJsonObject{{QStringLiteral("clip"), id}});
    QCOMPARE(onText.value(QStringLiteral("ok")).toBool(), false);
    QCOMPARE(onText.value(QStringLiteral("error")).toString(), QStringLiteral("bad_args"));
}

void McpTest::sceneWorkflowEndToEnd()
{
    const QString ffmpeg = ffmpegPath();
    if (ffmpeg.isEmpty())
        QSKIP("ffmpeg not available to generate a test clip");

    QTemporaryDir dir;
    QVERIFY(dir.isValid());

    // Four visually distinct three-second shots, so the cuts are at 3, 6 and 9 seconds.
    QStringList parts;
    for (int i = 0; i < 4; ++i) {
        const QString part = dir.filePath(QStringLiteral("part%1.mp4").arg(i));
        QProcess proc;
        proc.start(ffmpeg, {QStringLiteral("-y"),
                            QStringLiteral("-f"), QStringLiteral("lavfi"),
                            QStringLiteral("-i"),
                            QStringLiteral("testsrc2=size=320x180:rate=30:duration=3"),
                            QStringLiteral("-filter:v"),
                            QStringLiteral("hue=h=%1").arg(i * 90),
                            QStringLiteral("-c:v"), QStringLiteral("libx264"),
                            QStringLiteral("-preset"), QStringLiteral("ultrafast"),
                            QStringLiteral("-pix_fmt"), QStringLiteral("yuv420p"), part});
        QVERIFY(proc.waitForFinished(120000) && proc.exitCode() == 0);
        parts.append(part);
    }

    const QString listFile = dir.filePath(QStringLiteral("list.txt"));
    {
        QFile f(listFile);
        QVERIFY(f.open(QIODevice::WriteOnly));
        for (const QString &part : parts)
            f.write(QStringLiteral("file '%1'\n").arg(part).toUtf8());
    }
    const QString source = dir.filePath(QStringLiteral("cuts.mp4"));
    {
        QProcess proc;
        proc.start(ffmpeg, {QStringLiteral("-y"), QStringLiteral("-f"), QStringLiteral("concat"),
                            QStringLiteral("-safe"), QStringLiteral("0"),
                            QStringLiteral("-i"), listFile,
                            QStringLiteral("-c"), QStringLiteral("copy"), source});
        QVERIFY(proc.waitForFinished(120000) && proc.exitCode() == 0);
    }

    AssetLibrary library;
    AppController state(&library);

    drift::Project &project = *state.project();
    drift::Track track{.type = drift::TrackType::Video};
    drift::Clip clip;
    clip.id = QStringLiteral("scene-clip");
    clip.type = drift::ClipType::Video;
    clip.path = source;
    clip.timelineStart = 0;
    clip.timelineDuration = drift::secondsToUs(12.0);
    clip.srcIn = 0;
    clip.srcOut = drift::secondsToUs(12.0);
    track.clips.append(clip);
    project.tracks().clear();
    project.tracks().append(track);

    drift::mcp::McpDispatcher dispatcher(&state);
    const QJsonObject clipRef{{QStringLiteral("clip"), QStringLiteral("scene-clip")}};

    QSignalSpy finished(state.scenes(), &SceneDetectController::finished);
    const QJsonObject started = dispatcher.applyOne(QStringLiteral("detect_scenes"), clipRef);
    QVERIFY2(started.value(QStringLiteral("ok")).toBool(),
             qPrintable(started.value(QStringLiteral("detail")).toString()));

    // Either it started asynchronously, or a previous run left a usable cache entry.
    if (!started.value(QStringLiteral("cached")).toBool()) {
        QVERIFY(started.value(QStringLiteral("started")).toBool());
        QVERIFY2(finished.wait(180000), "scene detection did not finish");
        QVERIFY2(finished.at(0).at(0).toBool(), qPrintable(finished.at(0).at(1).toString()));
    }

    // The async job is advertised where the catalog says it is.
    const QJsonObject inspect = dispatcher.inspect(
        QJsonObject{{QStringLiteral("detail"), true}});
    const QJsonObject sceneState =
        inspect.value(QStringLiteral("jobs")).toObject().value(QStringLiteral("sceneDetect")).toObject();
    QCOMPARE(sceneState.value(QStringLiteral("active")).toBool(), false);
    QCOMPARE(sceneState.value(QStringLiteral("clip")).toString(), QStringLiteral("scene-clip"));

    const QJsonObject listed = dispatcher.applyOne(QStringLiteral("list_scenes"), {});
    QVERIFY(listed.value(QStringLiteral("ok")).toBool());
    const QJsonArray scenes = listed.value(QStringLiteral("scenes")).toArray();
    QCOMPARE(scenes.size(), 4);

    // Boundaries land on the real cuts, and the timeline mapping is filled in.
    const double expected[] = {0.0, 3.0, 6.0, 9.0};
    for (int i = 0; i < scenes.size(); ++i) {
        const QJsonObject scene = scenes.at(i).toObject();
        QVERIFY2(std::abs(scene.value(QStringLiteral("start")).toDouble() - expected[i]) < 0.1,
                 qPrintable(QStringLiteral("scene %1 starts at %2")
                                .arg(i)
                                .arg(scene.value(QStringLiteral("start")).toDouble())));
        // This clip is untrimmed and unretimed, so source and timeline times coincide.
        QVERIFY(std::abs(scene.value(QStringLiteral("timeline_start")).toDouble()
                         - scene.value(QStringLiteral("start")).toDouble())
                < 0.01);
    }

    // Asking for labels without the model must fail with a message naming what to install,
    // so an agent can relay it instead of retrying. The dispatcher resolves the clip before
    // the op sees with_objects, which is why this needs a real clip rather than an empty ref.
    if (!drift::ObjectDetector::modelPresent()) {
        QJsonObject labelled = clipRef;
        labelled.insert(QStringLiteral("with_objects"), true);
        const QJsonObject refused = dispatcher.applyOne(QStringLiteral("detect_scenes"), labelled);
        QCOMPARE(refused.value(QStringLiteral("ok")).toBool(), false);
        QVERIFY2(refused.value(QStringLiteral("detail")).toString().contains(
                     QStringLiteral("object-model")),
                 qPrintable(refused.value(QStringLiteral("detail")).toString()));
    }

    // describe_clip summarises the same analysis in one call.
    const QJsonObject described = dispatcher.applyOne(QStringLiteral("describe_clip"), {});
    QVERIFY(described.value(QStringLiteral("ok")).toBool());
    QCOMPARE(described.value(QStringLiteral("scenes")).toInt(), 4);
    QCOMPARE(described.value(QStringLiteral("cuts")).toInt(), 3);
    QCOMPARE(described.value(QStringLiteral("objects_scanned")).toBool(), false);

    // find_scenes reaches the same clip through the on-disk cache.
    const QJsonObject found = dispatcher.applyOne(QStringLiteral("find_scenes"), {});
    QVERIFY(found.value(QStringLiteral("ok")).toBool());
    QCOMPARE(found.value(QStringLiteral("n")).toInt(), 4);

    // bookmark_scenes marks the three interior boundaries, not the clip's own start.
    const QJsonObject marked = dispatcher.applyOne(QStringLiteral("bookmark_scenes"), clipRef);
    QVERIFY(marked.value(QStringLiteral("ok")).toBool());
    QCOMPARE(marked.value(QStringLiteral("added")).toInt(), 3);

    // split_on_scenes: the id passed in still names the first piece, and however many cuts it
    // made it collapses into a single undo step.
    const QJsonObject split = dispatcher.applyOne(QStringLiteral("split_on_scenes"), clipRef);
    QVERIFY2(split.value(QStringLiteral("ok")).toBool(),
             qPrintable(split.value(QStringLiteral("detail")).toString()));
    QCOMPARE(split.value(QStringLiteral("clips")).toArray().size(), 4);
    QCOMPARE(split.value(QStringLiteral("clips")).toArray().at(0).toString(),
             QStringLiteral("scene-clip"));
    QCOMPARE(project.tracks().at(0).clips.size(), 4);

    QVERIFY(state.undoAvailable());
    state.undo();
    QCOMPARE(project.tracks().at(0).clips.size(), 1);
}

void McpTest::audioTagToolsNeedTheirAddons()
{
    AssetLibrary library;
    AppController state(&library);
    drift::mcp::McpDispatcher dispatcher(&state);
    const QJsonObject args{{QStringLiteral("term"), QStringLiteral("zzqx not a sound")},
                           {QStringLiteral("start"), 0.0},
                           {QStringLiteral("duration"), 5.0}};

    const QJsonObject find = dispatcher.applyOne(QStringLiteral("audio_find"), args);
    QVERIFY(!find.value(QStringLiteral("ok")).toBool());
    if (!drift::ClapTagger::modelPresent()) {
        // Missing add-on: the same shape as detect_silence method:vad, with the install call.
        QCOMPARE(find.value(QStringLiteral("error")).toString(), QStringLiteral("addon_missing"));
        QVERIFY(find.value(QStringLiteral("detail")).toString().contains(QStringLiteral("install_addon({id:\"audio.clap\"})")));
        QCOMPARE(dispatcher.applyOne(QStringLiteral("audio_rank"), args).value(QStringLiteral("error")).toString(),
                 QStringLiteral("addon_missing"));
        QCOMPARE(dispatcher.applyOne(QStringLiteral("audio_tag"), args).value(QStringLiteral("error")).toString(),
                 QStringLiteral("addon_missing"));
        return;
    }
    if (find.value(QStringLiteral("error")).toString() == QLatin1String("addon_missing"))
        QSKIP("Audio tagging model present but unusable here (no ONNX Runtime)");
    QCOMPARE(find.value(QStringLiteral("error")).toString(), QStringLiteral("unknown_term"));
    QVERIFY(!find.value(QStringLiteral("closest")).toArray().isEmpty());
}

void McpTest::audioTagToolsAnalyseImportedAudio()
{
    const QString refDir = qEnvironmentVariable("DRIFT_AUDIO_REFDATA_DIR");
    if (refDir.isEmpty() || ffmpegPath().isEmpty() || !drift::ClapTagger::modelPresent()
        || !drift::AstClassifier::modelPresent()) {
        QSKIP("Set DRIFT_AUDIO_REFDATA_DIR, DRIFT_AUDIO_CLAP_MODEL_DIR and DRIFT_AUDIO_AST_MODEL_DIR (and have ffmpeg) to run");
    }
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString source = dir.filePath(QStringLiteral("film.wav"));
    QVERIFY(runFfmpeg({QStringLiteral("-f"), QStringLiteral("f32le"), QStringLiteral("-ar"), QStringLiteral("48000"),
                       QStringLiteral("-ac"), QStringLiteral("1"), QStringLiteral("-i"),
                       QDir(refDir).filePath(QStringLiteral("film_window_0_10s.wav48k.f32")),
                       QStringLiteral("-c:a"), QStringLiteral("pcm_s16le"), source}));

    AssetLibrary library;
    AppController state(&library);
    drift::mcp::McpDispatcher dispatcher(&state);
    QVERIFY(!importAndPlace(dispatcher, source, 0.0).isEmpty());
    const QJsonObject range{{QStringLiteral("start"), 0.0}, {QStringLiteral("duration"), 10.0}};
    auto call = [&](const char *tool, QJsonObject args) {
        for (auto it = range.begin(); it != range.end(); ++it)
            args.insert(it.key(), it.value());
        const QJsonObject r = dispatcher.applyOne(QString::fromLatin1(tool), args);
        if (!r.value(QStringLiteral("ok")).toBool())
            qWarning("%s: %s", tool, qPrintable(QJsonDocument(r).toJson(QJsonDocument::Compact)));
        return r;
    };
    if (call("audio_presence", {}).value(QStringLiteral("error")).toString() == QLatin1String("addon_missing"))
        QSKIP("Audio models present but unusable here (no ONNX Runtime)");

    const QJsonObject presence = call("audio_presence", {});
    QVERIFY(presence.value(QStringLiteral("ok")).toBool());
    QVERIFY(presence.value(QStringLiteral("music_seconds")).toDouble() > 5.0);
    QVERIFY(!presence.value(QStringLiteral("segments")).toArray().isEmpty());

    const QJsonObject tag = call("audio_tag", {});
    QVERIFY(tag.value(QStringLiteral("ok")).toBool());
    QVERIFY(!tag.value(QStringLiteral("sections")).toArray().isEmpty());
    QVERIFY(!tag.value(QStringLiteral("events")).toArray().isEmpty());
    QVERIFY(tag.value(QStringLiteral("models")).toObject().value(QStringLiteral("ast")).toBool());

    const QJsonObject find = call("audio_find", {{QStringLiteral("term"), QStringLiteral("a warm analog synth pad")}});
    QVERIFY(find.value(QStringLiteral("ok")).toBool());
    const QJsonArray moments = find.value(QStringLiteral("moments")).toArray();
    QVERIFY(!moments.isEmpty());
    QVERIFY(moments.first().toObject().value(QStringLiteral("z")).toDouble() > 1.5);

    const QJsonObject unknown = call("audio_find", {{QStringLiteral("term"), QStringLiteral("warm analog synth")}});
    QCOMPARE(unknown.value(QStringLiteral("error")).toString(), QStringLiteral("unknown_term"));
    QVERIFY(unknown.value(QStringLiteral("closest")).toArray().contains(QStringLiteral("a warm analog synth pad")));

    const QJsonObject rank = dispatcher.applyOne(QStringLiteral("audio_rank"), {{QStringLiteral("term"), QStringLiteral("a warm analog synth pad")}});
    QVERIFY2(rank.value(QStringLiteral("ok")).toBool(), qPrintable(QJsonDocument(rank).toJson(QJsonDocument::Compact)));
    QCOMPARE(rank.value(QStringLiteral("results")).toArray().size(), 1);

    const QJsonObject sheet = call("audio_sheet", {{QStringLiteral("return"), QStringLiteral("path")}, {QStringLiteral("frames"), false}});
    QVERIFY2(sheet.value(QStringLiteral("ok")).toBool(), qPrintable(QJsonDocument(sheet).toJson(QJsonDocument::Compact)));
    QVERIFY(!sheet.value(QStringLiteral("sections")).toArray().isEmpty());
    QVERIFY(sheet.value(QStringLiteral("presence")).toObject().value(QStringLiteral("music_seconds")).toDouble() > 5.0);
    QVERIFY(QFileInfo::exists(sheet.value(QStringLiteral("path")).toString()));
    const QJsonObject untagged = call("audio_sheet", {{QStringLiteral("return"), QStringLiteral("path")}, {QStringLiteral("frames"), false}, {QStringLiteral("tags"), false}});
    QVERIFY(untagged.value(QStringLiteral("ok")).toBool());
    QVERIFY(!untagged.contains(QStringLiteral("sections")));
}

void McpTest::aiCapabilitiesReportsMissingModels()
{
    AssetLibrary library;
    AppController state(&library);
    drift::mcp::McpDispatcher dispatcher(&state);

    const QJsonObject result = dispatcher.applyOne(QStringLiteral("ai_capabilities"), {});
    QVERIFY(result.value(QStringLiteral("ok")).toBool());

    const QJsonArray models = result.value(QStringLiteral("models")).toArray();
    QVERIFY(models.size() >= 5);

    bool sawObjectModel = false;
    for (const QJsonValue &v : models) {
        const QJsonObject model = v.toObject();
        QVERIFY(model.contains(QStringLiteral("installed")));
        QVERIFY(!model.value(QStringLiteral("unlocks")).toString().isEmpty());
        if (model.value(QStringLiteral("kind")).toString() == QLatin1String("object-model")) {
            sawObjectModel = true;
            // Whether it is installed depends on the machine, so assert the report agrees
            // with reality rather than baking in either answer — claiming a capability that
            // then fails is the bug this op exists to prevent.
            QCOMPARE(model.value(QStringLiteral("installed")).toBool(),
                     drift::ObjectDetector::modelPresent());
        }
    }
    QVERIFY(sawObjectModel);

    // The runtime matters as much as the models: a model with nothing to execute it is not a
    // capability, so the report must name one either way.
    QVERIFY(!result.value(QStringLiteral("runtime")).toString().isEmpty());
}

void McpTest::undoExemptOpsMatchCatalogLimitations()
{
    const QJsonObject cat = drift::mcp::catalogPayload();
    QString blob;
    for (const QJsonValue &v : cat.value(QStringLiteral("limitations")).toArray())
        blob += v.toString() + QLatin1Char(' ');
    for (const QString &op : drift::mcp::undoExemptOps())
        QVERIFY2(blob.contains(op), qPrintable(op));
}

void McpTest::selectionBasedOpsExcludePlayheadOps()
{
    const QStringList ops = drift::mcp::selectionBasedOps();
    QVERIFY(ops.contains(QStringLiteral("separate_audio")));
    QVERIFY(ops.contains(QStringLiteral("copy_selection")));
    QVERIFY(!ops.contains(QStringLiteral("freeze_frame")));
    QVERIFY(!ops.contains(QStringLiteral("paste_at_playhead")));

    const QJsonObject cat = drift::mcp::catalogPayload({{QStringLiteral("guide"), true}});
    const QString guide = cat.value(QStringLiteral("guide")).toString();
    QVERIFY(guide.contains(QStringLiteral("freeze_frame and paste_at_playhead are playhead-based")));
}

void McpTest::inspectReportsSelectionAndUndo()
{
    AssetLibrary library;
    AppController state(&library);
    drift::mcp::McpDispatcher dispatcher(&state);

    const QJsonObject empty = dispatcher.inspect({});
    QVERIFY(empty.value(QStringLiteral("ok")).toBool());
    QVERIFY(!empty.contains(QStringLiteral("selection")));
    const QJsonObject undo0 = empty.value(QStringLiteral("undo")).toObject();
    QCOMPARE(undo0.value(QStringLiteral("can")).toBool(), false);
    QCOMPARE(undo0.value(QStringLiteral("depth")).toInt(), 0);

    const QJsonObject added = dispatcher.applyOne(
        QStringLiteral("add_text"),
        {{QStringLiteral("text"), QStringLiteral("Hello")}, {QStringLiteral("at"), 0.0}});
    QVERIFY(added.value(QStringLiteral("ok")).toBool());
    const QString id = added.value(QStringLiteral("id")).toString();
    QVERIFY(!id.isEmpty());

    const QJsonObject withSel = dispatcher.inspect({});
    const QJsonObject sel = withSel.value(QStringLiteral("selection")).toObject();
    QCOMPARE(sel.value(QStringLiteral("clip")).toString(), id);
    QVERIFY(sel.contains(QStringLiteral("track")));
    QVERIFY(sel.contains(QStringLiteral("index")));
    const QJsonObject undo1 = withSel.value(QStringLiteral("undo")).toObject();
    QCOMPARE(undo1.value(QStringLiteral("can")).toBool(), true);
    QVERIFY(undo1.value(QStringLiteral("depth")).toInt() >= 1);

    QVERIFY(dispatcher.applyOne(QStringLiteral("clear_selection"), {}).value(QStringLiteral("ok")).toBool());
    QVERIFY(!dispatcher.inspect({}).contains(QStringLiteral("selection")));
}

void McpTest::listHistoryLabelsApplyBatch()
{
    AssetLibrary library;
    AppController state(&library);
    drift::mcp::McpDispatcher dispatcher(&state);

    const QJsonObject batch = dispatcher.apply(
        {{QStringLiteral("ops"),
          QJsonArray{QJsonObject{{QStringLiteral("tool"), QStringLiteral("add_text")},
                                 {QStringLiteral("args"),
                                  QJsonObject{{QStringLiteral("text"), QStringLiteral("A")},
                                              {QStringLiteral("at"), 0.0}}}}}}});
    QVERIFY(batch.value(QStringLiteral("ok")).toBool());

    const QJsonObject history = dispatcher.applyOne(QStringLiteral("list_history"), {});
    QVERIFY(history.value(QStringLiteral("ok")).toBool());
    const QJsonArray entries = history.value(QStringLiteral("entries")).toArray();
    QCOMPARE(entries.size(), 2);
    QCOMPARE(entries.last().toObject().value(QStringLiteral("label")).toString(),
             QStringLiteral("Origin"));
    QCOMPARE(history.value(QStringLiteral("current")).toInt(), 1);
    const QString label = entries.first().toObject().value(QStringLiteral("label")).toString();
    QVERIFY2(label.contains(QStringLiteral("add_text")), qPrintable(label));
    const QString shortHash = entries.first().toObject().value(QStringLiteral("short")).toString();
    QCOMPARE(shortHash.size(), 12);
    QCOMPARE(history.value(QStringLiteral("hash")).toString().size(), 64);
    QCOMPARE(history.value(QStringLiteral("short")).toString(), shortHash);
    QVERIFY(history.value(QStringLiteral("hash")).toString().startsWith(shortHash));
}

void McpTest::undoToRestoresSnapshot()
{
    AssetLibrary library;
    AppController state(&library);
    drift::mcp::McpDispatcher dispatcher(&state);

    QVERIFY(dispatcher.applyOne(QStringLiteral("add_text"),
                                {{QStringLiteral("text"), QStringLiteral("A")},
                                 {QStringLiteral("at"), 0.0}})
                .value(QStringLiteral("ok"))
                .toBool());
    QVERIFY(dispatcher.applyOne(QStringLiteral("add_text"),
                                {{QStringLiteral("text"), QStringLiteral("B")},
                                 {QStringLiteral("at"), 0.0}})
                .value(QStringLiteral("ok"))
                .toBool());

    const QJsonObject history = dispatcher.applyOne(QStringLiteral("list_history"), {});
    QCOMPARE(history.value(QStringLiteral("current")).toInt(), 2);
    QCOMPARE(dispatcher.inspect({}).value(QStringLiteral("clips")).toInt(), 2);

    const QJsonObject jumped = dispatcher.applyOne(QStringLiteral("undo_to"),
                                                   {{QStringLiteral("index"), 1}});
    QVERIFY(jumped.value(QStringLiteral("ok")).toBool());
    QCOMPARE(jumped.value(QStringLiteral("index")).toInt(), 1);
    QCOMPARE(dispatcher.inspect({}).value(QStringLiteral("clips")).toInt(), 1);
}

void McpTest::setRippleIsNotUndoable()
{
    AssetLibrary library;
    AppController state(&library);
    drift::mcp::McpDispatcher dispatcher(&state);

    const QJsonObject result = dispatcher.applyOne(QStringLiteral("set_ripple"),
                                                   {{QStringLiteral("enabled"), true}});
    QVERIFY(result.value(QStringLiteral("ok")).toBool());
    QCOMPARE(result.value(QStringLiteral("ripple")).toBool(), true);
    QCOMPARE(state.rippleEnabled(), true);
    QVERIFY(!state.undoAvailable());
}

void McpTest::closeGapClosesOneHole()
{
    AssetLibrary library;
    AppController state(&library);
    drift::mcp::McpDispatcher dispatcher(&state);

    QVERIFY(dispatcher.applyOne(QStringLiteral("set_overlap"), {{QStringLiteral("enabled"), true}})
                .value(QStringLiteral("ok"))
                .toBool());

    const QJsonObject a = dispatcher.applyOne(
        QStringLiteral("add_text"),
        {{QStringLiteral("text"), QStringLiteral("A")}, {QStringLiteral("at"), 0.0}});
    QVERIFY(a.value(QStringLiteral("ok")).toBool());
    const QJsonObject b = dispatcher.applyOne(
        QStringLiteral("add_text"),
        {{QStringLiteral("text"), QStringLiteral("B")}, {QStringLiteral("at"), 10.0}});
    QVERIFY(b.value(QStringLiteral("ok")).toBool());
    QCOMPARE(b.value(QStringLiteral("start")).toDouble(), 10.0);

    const int track = b.value(QStringLiteral("track")).toInt();
    const double gapAt = a.value(QStringLiteral("start")).toDouble()
                         + a.value(QStringLiteral("dur")).toDouble();
    const QJsonObject closed = dispatcher.applyOne(
        QStringLiteral("close_gap"),
        {{QStringLiteral("track"), track}, {QStringLiteral("at"), gapAt}});
    QVERIFY(closed.value(QStringLiteral("ok")).toBool());

    const QJsonObject inspect = dispatcher.inspect({{QStringLiteral("clips"), true}});
    const QJsonArray items = inspect.value(QStringLiteral("tracks")).toArray().at(track).toObject()
                                 .value(QStringLiteral("items")).toArray();
    QVERIFY(items.size() >= 2);
    const QString bid = b.value(QStringLiteral("id")).toString();
    bool found = false;
    for (const QJsonValue &v : items) {
        const QJsonObject clip = v.toObject();
        if (clip.value(QStringLiteral("id")).toString() != bid)
            continue;
        found = true;
        QCOMPARE(clip.value(QStringLiteral("start")).toDouble(), gapAt);
    }
    QVERIFY(found);
}

void McpTest::saveProjectWithoutPathUsesCurrent()
{
    AssetLibrary library;
    AppController state(&library);
    drift::mcp::McpDispatcher dispatcher(&state);

    const QJsonObject neverSaved = dispatcher.applyOne(QStringLiteral("save_project"), {});
    QCOMPARE(neverSaved.value(QStringLiteral("ok")).toBool(), false);
    QCOMPARE(neverSaved.value(QStringLiteral("error")).toString(), QStringLiteral("bad_args"));

    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString path = dir.filePath(QStringLiteral("named.drift"));
    QVERIFY(dispatcher.applyOne(QStringLiteral("save_project"), {{QStringLiteral("path"), path}})
                .value(QStringLiteral("ok"))
                .toBool());

    const QJsonObject again = dispatcher.applyOne(QStringLiteral("save_project"), {});
    QVERIFY2(again.value(QStringLiteral("ok")).toBool(),
             qPrintable(QJsonDocument(again).toJson(QJsonDocument::Compact)));
    QCOMPARE(again.value(QStringLiteral("path")).toString(), path);

    // saveAs has to name the copy: falling back to the current path would rewrite the project it
    // was asked to leave alone.
    const QJsonObject noPath = dispatcher.applyOne(QStringLiteral("save_project"),
                                                  {{QStringLiteral("saveAs"), true}});
    QCOMPARE(noPath.value(QStringLiteral("ok")).toBool(), false);
    const QJsonObject samePath =
        dispatcher.applyOne(QStringLiteral("save_project"),
                            {{QStringLiteral("path"), path}, {QStringLiteral("saveAs"), true}});
    QCOMPARE(samePath.value(QStringLiteral("ok")).toBool(), false);

    const QByteArray originalBytes = readFile(path);
    QVERIFY(!originalBytes.isEmpty());
    const QString copyPath = dir.filePath(QStringLiteral("named-v2.drift"));
    QVERIFY(dispatcher
                .applyOne(QStringLiteral("save_project"),
                          {{QStringLiteral("path"), copyPath}, {QStringLiteral("saveAs"), true}})
                .value(QStringLiteral("ok"))
                .toBool());
    QCOMPARE(state.projectFile()->currentProjectPath(), copyPath);
    QCOMPARE(readFile(path), originalBytes);
}

void McpTest::detectSilenceFindsInjectedGap()
{
    if (ffmpegPath().isEmpty())
        QSKIP("ffmpeg not available to generate a test clip");
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString source = dir.filePath(QStringLiteral("half-tone.wav"));
    QVERIFY(writeHalfSilentTone(source));

    AssetLibrary library;
    AppController state(&library);
    drift::mcp::McpDispatcher dispatcher(&state);
    const QString clip = importAndPlace(dispatcher, source, 0.0);
    QVERIFY(!clip.isEmpty());

    const QJsonObject result = dispatcher.applyOne(
        QStringLiteral("detect_silence"),
        {{QStringLiteral("clip"), clip},
         {QStringLiteral("threshold"), 0.02},
         {QStringLiteral("min_duration"), 0.35}});
    QVERIFY2(result.value(QStringLiteral("ok")).toBool(),
             qPrintable(QJsonDocument(result).toJson(QJsonDocument::Compact)));
    QCOMPARE(result.value(QStringLiteral("source")).toString(), QStringLiteral("clip"));
    const QJsonArray ranges = result.value(QStringLiteral("ranges")).toArray();
    QVERIFY2(!ranges.isEmpty(), qPrintable(QJsonDocument(result).toJson(QJsonDocument::Compact)));
    const QJsonObject gap = ranges.last().toObject();
    QVERIFY(gap.value(QStringLiteral("start")).toDouble() > 1.5);
    QVERIFY(gap.value(QStringLiteral("end")).toDouble() > 3.0);
}

void McpTest::setEffectStringParamSetsFileParam()
{
    AssetLibrary library;
    AppController state(&library);
    drift::mcp::McpDispatcher dispatcher(&state);

    const QJsonObject listed = dispatcher.applyOne(QStringLiteral("list_effects"),
                                                   {{QStringLiteral("id"), QStringLiteral("face_swap")}});
    if (!listed.value(QStringLiteral("ok")).toBool())
        QSKIP("face_swap effect is not in the test catalog");

    const QJsonObject added = dispatcher.applyOne(
        QStringLiteral("add_text"),
        {{QStringLiteral("text"), QStringLiteral("Face")}, {QStringLiteral("at"), 0.0}});
    QVERIFY(added.value(QStringLiteral("ok")).toBool());
    const QString clip = added.value(QStringLiteral("id")).toString();

    const QJsonObject fx = dispatcher.applyOne(
        QStringLiteral("add_effect"),
        {{QStringLiteral("clip"), clip}, {QStringLiteral("effect"), QStringLiteral("face_swap")}});
    QVERIFY2(fx.value(QStringLiteral("ok")).toBool(),
             qPrintable(QJsonDocument(fx).toJson(QJsonDocument::Compact)));

    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString image = dir.filePath(QStringLiteral("face.png"));
    {
        QFile f(image);
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write(QByteArray::fromHex("89504e470d0a1a0a"));
    }

    const QJsonObject set = dispatcher.applyOne(
        QStringLiteral("set_effect_string_param"),
        {{QStringLiteral("clip"), clip},
         {QStringLiteral("index"), 0},
         {QStringLiteral("key"), QStringLiteral("sourceImage")},
         {QStringLiteral("value"), image}});
    QVERIFY2(set.value(QStringLiteral("ok")).toBool(),
             qPrintable(QJsonDocument(set).toJson(QJsonDocument::Compact)));
}

void McpTest::addShapeReturnsMintedId()
{
    AssetLibrary library;
    AppController state(&library);
    drift::mcp::McpDispatcher dispatcher(&state);

    const QJsonObject shapes = dispatcher.applyOne(QStringLiteral("list_shapes"), {});
    QVERIFY(shapes.value(QStringLiteral("ok")).toBool());
    const QJsonArray list = shapes.value(QStringLiteral("shapes")).toArray();
    if (list.isEmpty())
        QSKIP("no builtin shapes");
    const QString shapeId = list.at(0).toObject().value(QStringLiteral("id")).toString();
    QVERIFY(!shapeId.isEmpty());

    const QJsonObject added = dispatcher.applyOne(
        QStringLiteral("add_shape"),
        {{QStringLiteral("shape"), shapeId}, {QStringLiteral("at"), 0.0}});
    QVERIFY2(added.value(QStringLiteral("ok")).toBool(),
             qPrintable(QJsonDocument(added).toJson(QJsonDocument::Compact)));
    QVERIFY(!added.value(QStringLiteral("id")).toString().isEmpty());
    QCOMPARE(added.value(QStringLiteral("n")).toInt(), 1);
}


// Dafin: Scene Title v2 shapes. Parity: each MCP scene_* tool must leave the clip's document exactly as the
// AppController call the editor's panels make (same core), as one undo step, and the document must load.
namespace {
struct SceneParity
{
    AssetLibrary libraryA, libraryB;
    AppController a{&libraryA};
    AppController b{&libraryB};
    drift::mcp::McpDispatcher da{&a};
    drift::mcp::McpDispatcher db{&b};
    int ta = -1, ca = -1, tb = -1, cb = -1;
    QString clipA;

    bool open()
    {
        if (!a.addSceneTitleClip(QStringLiteral("dafin.golden.beyond"), 0.0).value(QStringLiteral("ok")).toBool()
            || !b.addSceneTitleClip(QStringLiteral("dafin.golden.beyond"), 0.0).value(QStringLiteral("ok")).toBool())
            return false;
        ta = a.selectedTrack();
        ca = a.selectedClip();
        tb = b.selectedTrack();
        cb = b.selectedClip();
        clipA = a.clipAt(ta, ca).value(QStringLiteral("id")).toString();
        return true;
    }
    QJsonObject docA() const { return a.project()->tracks().at(ta).clips.at(ca).scene.document; }
    QJsonObject docB() const { return b.project()->tracks().at(tb).clips.at(cb).scene.document; }
    // A path "p" with four points on both sides, through the controller.
    void seedPath()
    {
        const QVariantList pts{QVariantList{300, 700}, QVariantList{700, 300}, QVariantList{1100, 700}, QVariantList{1500, 300}};
        a.sceneAddPath(ta, ca, pts, false, QStringLiteral("p"));
        b.sceneAddPath(tb, cb, pts, false, QStringLiteral("p"));
    }
    // Runs `tool` over MCP on A and `ui` on B; documents equal, one undo step, edit really happened.
    void check(const QString &tool, QJsonObject args, const std::function<QVariantMap()> &ui, const QString &where)
    {
        const QJsonObject before = docA();
        const int undoBefore = a.undoIndex();
        args.insert(QStringLiteral("clip"), clipA);
        const QJsonObject r = da.applyOne(tool, args);
        QVERIFY2(r.value(QStringLiteral("ok")).toBool(), qPrintable(where + QStringLiteral(": ") + QJsonDocument(r).toJson(QJsonDocument::Compact)));
        const QVariantMap u = ui();
        QVERIFY2(u.value(QStringLiteral("ok")).toBool(), qPrintable(where + QStringLiteral(": ") + u.value(QStringLiteral("error")).toString()));
        QVERIFY2(docA() != before, qPrintable(where + QStringLiteral(": nothing changed")));
        QCOMPARE(docA(), docB());
        QCOMPARE(a.undoIndex(), undoBefore + 1);
        QVERIFY(drift::scene::loadScene(docA(), a.project()->tracks().at(ta).clips.at(ca).scene.params).has_value());
    }
};
} // namespace

#define SCENE_PARITY_OPEN(p) \
    SceneParity p;           \
    if (!p.open())           \
        QSKIP("Beyond is not in this build's scene catalog")


void McpTest::paritySceneAddPath()
{
    SCENE_PARITY_OPEN(p);
    const QJsonArray pts{QJsonArray{100, 100}, QJsonArray{400, 300}, QJsonArray{800, 100}};
    p.check(QStringLiteral("scene_add_path"), {{QStringLiteral("points"), pts}, {QStringLiteral("id"), QStringLiteral("p")}},
            [&] { return p.b.sceneAddPath(p.tb, p.cb, pts.toVariantList(), false, QStringLiteral("p")); }, QStringLiteral("add_path"));
    QCOMPARE(p.docA().value(QStringLiteral("version")).toInt(), 2);
}

void McpTest::paritySceneSetNode()
{
    SCENE_PARITY_OPEN(p);
    p.seedPath();
    p.check(QStringLiteral("scene_set_node"),
            {{QStringLiteral("actor"), QStringLiteral("p")}, {QStringLiteral("index"), 1}, {QStringLiteral("x"), 720}, {QStringLiteral("y"), 260},
             {QStringLiteral("in"), QJsonArray{-90, 0}}, {QStringLiteral("out"), QJsonArray{90, 0}}},
            [&] { return p.b.sceneSetNode(p.tb, p.cb, QStringLiteral("p"), 1, 720, 260, -90, 0, 90, 0); }, QStringLiteral("set_node"));
}

void McpTest::paritySceneRemoveNode()
{
    SCENE_PARITY_OPEN(p);
    p.seedPath();
    p.check(QStringLiteral("scene_remove_node"), {{QStringLiteral("actor"), QStringLiteral("p")}, {QStringLiteral("index"), 3}},
            [&] { return p.b.sceneRemoveNode(p.tb, p.cb, QStringLiteral("p"), 3); }, QStringLiteral("remove_node"));
}

void McpTest::paritySceneSetClosed()
{
    SCENE_PARITY_OPEN(p);
    p.seedPath();
    p.check(QStringLiteral("scene_set_closed"), {{QStringLiteral("actor"), QStringLiteral("p")}, {QStringLiteral("closed"), true}},
            [&] { return p.b.sceneSetPathClosed(p.tb, p.cb, QStringLiteral("p"), true); }, QStringLiteral("set_closed"));
}

void McpTest::paritySceneSetStroke()
{
    SCENE_PARITY_OPEN(p);
    p.seedPath();
    const QJsonObject stroke{{QStringLiteral("width"), 14}, {QStringLiteral("cap"), QStringLiteral("round")}, {QStringLiteral("dash"), QJsonArray{1, 26}}};
    p.check(QStringLiteral("scene_set_stroke"), {{QStringLiteral("actor"), QStringLiteral("p")}, {QStringLiteral("stroke"), stroke}},
            [&] { return p.b.sceneSetPathStroke(p.tb, p.cb, QStringLiteral("p"), stroke.toVariantMap()); }, QStringLiteral("set_stroke"));
    const QJsonObject s = p.docA().value(QStringLiteral("actors")).toArray().last().toObject().value(QStringLiteral("stroke")).toObject();
    QCOMPARE(s.value(QStringLiteral("width")).toInt(), 14);
}

void McpTest::paritySceneSetFill()
{
    SCENE_PARITY_OPEN(p);
    p.seedPath();
    p.a.sceneSetPathClosed(p.ta, p.ca, QStringLiteral("p"), true);
    p.b.sceneSetPathClosed(p.tb, p.cb, QStringLiteral("p"), true);
    // Beyond has no palette, so the fill is a hex colour (a palette name it lacks would be refused).
    p.check(QStringLiteral("scene_set_fill"), {{QStringLiteral("actor"), QStringLiteral("p")}, {QStringLiteral("fill"), QStringLiteral("#7bd1c0")}},
            [&] { return p.b.sceneSetPathFill(p.tb, p.cb, QStringLiteral("p"), QStringLiteral("#7bd1c0")); }, QStringLiteral("set_fill"));
}

void McpTest::paritySceneSetTrim()
{
    SCENE_PARITY_OPEN(p);
    p.seedPath();
    p.check(QStringLiteral("scene_set_trim"),
            {{QStringLiteral("actor"), QStringLiteral("p")}, {QStringLiteral("start"), 0.1}, {QStringLiteral("end"), 0.8}},
            [&] { return p.b.sceneSetPathTrim(p.tb, p.cb, QStringLiteral("p"), 0.1, 0.8, 0.0); }, QStringLiteral("set_trim"));
}

void McpTest::paritySceneSetDrawOn()
{
    SCENE_PARITY_OPEN(p);
    p.seedPath();
    p.check(QStringLiteral("scene_set_draw_on"),
            {{QStringLiteral("actor"), QStringLiteral("p")}, {QStringLiteral("start"), 0.2}, {QStringLiteral("duration"), 1.2}},
            [&] { return p.b.sceneSetPathDrawOn(p.tb, p.cb, QStringLiteral("p"), 0.2, 1.2); }, QStringLiteral("draw_on"));
}

void McpTest::paritySceneAddOperator()
{
    SCENE_PARITY_OPEN(p);
    p.seedPath();
    const QJsonObject values{{QStringLiteral("count"), 8}, {QStringLiteral("rotationStepDeg"), 45}};
    p.check(QStringLiteral("scene_add_operator"),
            {{QStringLiteral("actor"), QStringLiteral("p")}, {QStringLiteral("type"), QStringLiteral("repeater")}, {QStringLiteral("values"), values}},
            [&] { return p.b.sceneAddOperator(p.tb, p.cb, QStringLiteral("p"), QStringLiteral("repeater"), values.toVariantMap()); },
            QStringLiteral("add_operator"));
    // more than 256 copies is refused with the loader's words, and nothing is stored
    const QJsonObject bad = p.da.applyOne(QStringLiteral("scene_add_operator"),
                                          {{QStringLiteral("clip"), p.clipA}, {QStringLiteral("actor"), QStringLiteral("p")},
                                           {QStringLiteral("type"), QStringLiteral("repeater")},
                                           {QStringLiteral("values"), QJsonObject{{QStringLiteral("count"), 300}}}});
    QVERIFY(!bad.value(QStringLiteral("ok")).toBool());
}

void McpTest::paritySceneSetOperator()
{
    SCENE_PARITY_OPEN(p);
    p.seedPath();
    p.a.sceneApplyOperatorPreset(p.ta, p.ca, QStringLiteral("p"), QStringLiteral("radialBurst"));
    p.b.sceneApplyOperatorPreset(p.tb, p.cb, QStringLiteral("p"), QStringLiteral("radialBurst"));
    const QJsonObject values{{QStringLiteral("count"), 6}, {QStringLiteral("rotationStepDeg"), 60}};
    p.check(QStringLiteral("scene_set_operator"), {{QStringLiteral("actor"), QStringLiteral("p")}, {QStringLiteral("index"), 0}, {QStringLiteral("values"), values}},
            [&] { return p.b.sceneSetOperator(p.tb, p.cb, QStringLiteral("p"), 0, values.toVariantMap()); }, QStringLiteral("set_operator"));
}

void McpTest::paritySceneRemoveOperator()
{
    SCENE_PARITY_OPEN(p);
    p.seedPath();
    p.a.sceneApplyOperatorPreset(p.ta, p.ca, QStringLiteral("p"), QStringLiteral("grid"));
    p.b.sceneApplyOperatorPreset(p.tb, p.cb, QStringLiteral("p"), QStringLiteral("grid"));
    p.check(QStringLiteral("scene_remove_operator"), {{QStringLiteral("actor"), QStringLiteral("p")}, {QStringLiteral("index"), 1}},
            [&] { return p.b.sceneRemoveOperator(p.tb, p.cb, QStringLiteral("p"), 1); }, QStringLiteral("remove_operator"));
}

void McpTest::paritySceneClearOperators()
{
    SCENE_PARITY_OPEN(p);
    p.seedPath();
    p.a.sceneApplyOperatorPreset(p.ta, p.ca, QStringLiteral("p"), QStringLiteral("trail"));
    p.b.sceneApplyOperatorPreset(p.tb, p.cb, QStringLiteral("p"), QStringLiteral("trail"));
    p.check(QStringLiteral("scene_clear_operators"), {{QStringLiteral("actor"), QStringLiteral("p")}},
            [&] { return p.b.sceneClearOperators(p.tb, p.cb, QStringLiteral("p")); }, QStringLiteral("clear_operators"));
    QVERIFY(!p.docA().value(QStringLiteral("actors")).toArray().last().toObject().contains(QStringLiteral("operators")));
}

void McpTest::paritySceneApplyPreset()
{
    SCENE_PARITY_OPEN(p);
    p.seedPath();
    for (const QString &preset : p.a.sceneOperatorPresets())
        p.check(QStringLiteral("scene_apply_preset"), {{QStringLiteral("actor"), QStringLiteral("p")}, {QStringLiteral("preset"), preset}},
                [&] { return p.b.sceneApplyOperatorPreset(p.tb, p.cb, QStringLiteral("p"), preset); }, preset);
    const QJsonObject bad = p.da.applyOne(QStringLiteral("scene_apply_preset"),
                                          {{QStringLiteral("clip"), p.clipA}, {QStringLiteral("actor"), QStringLiteral("p")}, {QStringLiteral("preset"), QStringLiteral("nope")}});
    QVERIFY(!bad.value(QStringLiteral("ok")).toBool());
}

void McpTest::parityDescribeScene()
{
    SCENE_PARITY_OPEN(p);
    p.seedPath();
    const int undoBefore = p.a.undoIndex();
    const QJsonObject r = p.da.applyOne(QStringLiteral("describe_scene"), {{QStringLiteral("clip"), p.clipA}});
    QVERIFY(r.value(QStringLiteral("ok")).toBool());
    QCOMPARE(r.value(QStringLiteral("document")).toObject(), p.docA()); // read-only: the same document, no edit
    QCOMPARE(p.a.undoIndex(), undoBefore);
    // the four presets the panel offers are the ones the agent can list
    QVERIFY(p.a.sceneOperatorPresets().contains(QStringLiteral("ripple")));
}

// set_shape_style takes a layer patch, the whole stack or the legacy flat keys; the layer tools
// and set_keyframe reach a shape's stack the way they reach a caption's.
void McpTest::shapeStyleLayersAndKeyframes()
{
    AssetLibrary library;
    AppController state(&library);
    drift::mcp::McpDispatcher dispatcher(&state);
    const QJsonObject added = dispatcher.applyOne(QStringLiteral("add_shape"),
                                                  {{QStringLiteral("shape"), QStringLiteral("star")}, {QStringLiteral("at"), 0.0}});
    QVERIFY(added.value(QStringLiteral("ok")).toBool());
    const QString id = added.value(QStringLiteral("id")).toString();
    const int track = state.selectedTrack();
    const int clip = state.selectedClip();
    const auto layers = [&] {
        return state.clipAt(track, clip).value(QStringLiteral("shapeStyle")).toMap().value(QStringLiteral("layers")).toList();
    };
    const auto layerNamed = [&](const QString &layerId) {
        for (const QVariant &v : layers())
            if (v.toMap().value(QStringLiteral("id")).toString() == layerId)
                return v.toMap();
        return QVariantMap();
    };

    // Legacy flat keys with the corrected enum spellings.
    QJsonObject r = dispatcher.applyOne(QStringLiteral("set_shape_style"),
                                        {{QStringLiteral("clip"), id},
                                         {QStringLiteral("style"), QJsonObject{{QStringLiteral("fillKind"), QStringLiteral("radial")},
                                                                               {QStringLiteral("fill"), QStringLiteral("#ff0000")},
                                                                               {QStringLiteral("strokeStyle"), QStringLiteral("dashdot")},
                                                                               {QStringLiteral("points"), 8}}}});
    QVERIFY2(r.value(QStringLiteral("ok")).toBool(), qPrintable(QJsonDocument(r).toJson(QJsonDocument::Compact)));
    QCOMPARE(layerNamed(QStringLiteral("fill")).value(QStringLiteral("paint")).toMap().value(QStringLiteral("kind")).toString(),
             QStringLiteral("gradient"));
    QCOMPARE(layerNamed(QStringLiteral("stroke")).value(QStringLiteral("dash")).toString(), QStringLiteral("dashdot"));
    QCOMPARE(state.clipAt(track, clip).value(QStringLiteral("shapeStyle")).toMap().value(QStringLiteral("points")).toInt(), 8);

    // A layer patch.
    r = dispatcher.applyOne(QStringLiteral("set_shape_style"),
                            {{QStringLiteral("clip"), id},
                             {QStringLiteral("style"), QJsonObject{{QStringLiteral("layer"), QJsonObject{{QStringLiteral("id"), QStringLiteral("stroke")},
                                                                                                        {QStringLiteral("width"), 7.0},
                                                                                                        {QStringLiteral("strokeAlign"), QStringLiteral("outside")}}}}}});
    QVERIFY(r.value(QStringLiteral("ok")).toBool());
    QCOMPARE(layerNamed(QStringLiteral("stroke")).value(QStringLiteral("width")).toDouble(), 7.0);
    QCOMPARE(layerNamed(QStringLiteral("stroke")).value(QStringLiteral("strokeAlign")).toString(), QStringLiteral("outside"));

    // The layer tools.
    r = dispatcher.applyOne(QStringLiteral("add_shape_layer"), {{QStringLiteral("clip"), id}, {QStringLiteral("kind"), QStringLiteral("glow")}});
    QVERIFY2(r.value(QStringLiteral("ok")).toBool(), qPrintable(QJsonDocument(r).toJson(QJsonDocument::Compact)));
    const QString glowId = r.value(QStringLiteral("layerId")).toString();
    QVERIFY(!glowId.isEmpty());
    QVERIFY(glowId != id);
    QCOMPARE(layers().size(), 3);
    r = dispatcher.applyOne(QStringLiteral("set_text_layer"),
                            {{QStringLiteral("clip"), id}, {QStringLiteral("id"), glowId},
                             {QStringLiteral("layer"), QJsonObject{{QStringLiteral("blur"), 30.0}}}});
    QVERIFY(r.value(QStringLiteral("ok")).toBool());
    QCOMPARE(layerNamed(glowId).value(QStringLiteral("blur")).toDouble(), 30.0);
    r = dispatcher.applyOne(QStringLiteral("remove_shape_layer"), {{QStringLiteral("clip"), id}, {QStringLiteral("id"), glowId}});
    QVERIFY(r.value(QStringLiteral("ok")).toBool());
    QCOMPARE(layers().size(), 2);

    // Keyframes on a knob and a layer field.
    r = dispatcher.applyOne(QStringLiteral("set_keyframe"),
                            {{QStringLiteral("clip"), id}, {QStringLiteral("prop"), QStringLiteral("shape.cornerRadius")},
                             {QStringLiteral("at"), 0.0}, {QStringLiteral("value"), 0.0}});
    QVERIFY(r.value(QStringLiteral("ok")).toBool());
    r = dispatcher.applyOne(QStringLiteral("set_keyframe"),
                            {{QStringLiteral("clip"), id}, {QStringLiteral("prop"), QStringLiteral("shape.cornerRadius")},
                             {QStringLiteral("at"), 2.0}, {QStringLiteral("value"), 40.0}});
    QVERIFY(r.value(QStringLiteral("ok")).toBool());
    r = dispatcher.applyOne(QStringLiteral("set_keyframe"),
                            {{QStringLiteral("clip"), id}, {QStringLiteral("prop"), QStringLiteral("shape.layer.fill.gradient.angle")},
                             {QStringLiteral("at"), 1.0}, {QStringLiteral("value"), 180.0}});
    QVERIFY(r.value(QStringLiteral("ok")).toBool());
    const QJsonObject listed = dispatcher.applyOne(QStringLiteral("list_keyframes"),
                                                   {{QStringLiteral("clip"), id}, {QStringLiteral("prop"), QStringLiteral("shape.cornerRadius")}});
    QCOMPARE(listed.value(QStringLiteral("keys")).toArray().size(), 2);
    QCOMPARE(state.propertyValueAt(track, clip, QStringLiteral("shape.cornerRadius"), 1.0, 0.0), 20.0);
    QVERIFY(state.clipAnimatedProperties(track, clip).contains(QStringLiteral("shape.layer.fill.gradient.angle")));
    // Colour fan-out onto the stroke layer.
    state.setClipColorKeyframe(track, clip, QStringLiteral("shape.layer.stroke.color"), 1.0, QColor(0, 128, 255));
    QCOMPARE(state.propertyValueAt(track, clip, QStringLiteral("shape.layer.stroke.color.b"), 1.0, 0.0), 1.0);
}

namespace {

QString lottieFixture()
{
    QFile file(QStringLiteral(DRIFT_TEST_DATA_DIR "/vector/slide.json"));
    if (!file.open(QIODevice::ReadOnly))
        return {};
    return QString::fromUtf8(file.readAll());
}

int totalClips(AppController &s)
{
    int n = 0;
    for (const QVariant &t : s.tracks())
        n += t.toMap().value(QStringLiteral("clips")).toList().size();
    return n;
}

// A mixed timeline whose next edit makes normalisation insert a row in front of the generated
// clip's row. Two SVG clips sit on the row directly above it, each carrying an effect that has not
// been hoisted onto an adjustment lane yet (what an older project file, an importer or a batch
// with undo suspended hands the editor). The first pushProjectEdit hoists both onto ONE new lane
// of two adjustment clips, inserted between the SVG row and the generated row, so every index from
// the generated row down moves by one and a stale (track, clip) lands on a real but wrong clip
// (an adjustment) instead of reading out of bounds.
struct MixedTimeline
{
    QString generatedId;     // the second AI Fill clip on its row (clip index 1)
    int generatedTrack = -1; // its row before the first edit
    QString svgFirstId;
    QString svgSecondId;
};

void buildMixedTimeline(AppController &state, const QString &doc, MixedTimeline *out)
{
    drift::mcp::McpDispatcher dispatcher(&state);
    const QJsonObject svg = dispatcher.applyOne(
        QStringLiteral("add_svg"),
        {{QStringLiteral("svg"), QStringLiteral("<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"160\" height=\"90\">"
                                                "<rect width=\"160\" height=\"90\" fill=\"#3366cc\"/></svg>")},
         {QStringLiteral("at"), 0.0}});
    QVERIFY2(svg.value(QStringLiteral("ok")).toBool(), qPrintable(QJsonDocument(svg).toJson(QJsonDocument::Compact)));
    out->svgFirstId = svg.value(QStringLiteral("id")).toString();

    // Two AI Fill clips on one row: the second is at clip index 1.
    QVariantMap region{{QStringLiteral("start"), 0.0}, {QStringLiteral("end"), 1.0}, {QStringLiteral("track"), -1},
                       {QStringLiteral("prompt"), QStringLiteral("first")}, {QStringLiteral("requestId"), QStringLiteral("m1")},
                       {QStringLiteral("title"), QStringLiteral("One")}};
    const QVariantMap first = state.commitAiFill(region, doc);
    QVERIFY2(first.value(QStringLiteral("ok")).toBool(), qPrintable(first.value(QStringLiteral("error")).toString()));
    region.insert(QStringLiteral("start"), 2.0);
    region.insert(QStringLiteral("end"), 4.5);
    region.insert(QStringLiteral("track"), first.value(QStringLiteral("track")));
    region.insert(QStringLiteral("requestId"), QStringLiteral("m2"));
    region.insert(QStringLiteral("title"), QStringLiteral("Two"));
    const QVariantMap second = state.commitAiFill(region, doc);
    QVERIFY2(second.value(QStringLiteral("ok")).toBool(), qPrintable(second.value(QStringLiteral("error")).toString()));
    out->generatedId = second.value(QStringLiteral("id")).toString();
    QCOMPARE(second.value(QStringLiteral("track")).toInt(), first.value(QStringLiteral("track")).toInt());
    QCOMPARE(second.value(QStringLiteral("index")).toInt(), 1);

    // Second SVG on the first SVG's row, clear of it in time.
    drift::Project *project = state.project();
    const QVariantList svgLoc = state.locateClip(out->svgFirstId);
    QVERIFY(svgLoc.size() == 2);
    QVERIFY2(svgLoc.at(0).toInt() != second.value(QStringLiteral("track")).toInt(), "the SVG must not share the generated row");
    drift::Clip svgSecond = project->tracks().at(svgLoc.at(0).toInt()).clips.at(svgLoc.at(1).toInt());
    svgSecond.id = QStringLiteral("mixed-svg-second");
    svgSecond.timelineStart += svgSecond.timelineDuration + drift::secondsToUs(1.0);
    project->tracks()[svgLoc.at(0).toInt()].clips.append(svgSecond);
    out->svgSecondId = svgSecond.id;

    // Put the SVG row directly in front of the generated row in list order.
    QList<drift::Track> &tracks = project->tracks();
    drift::Track svgRow = tracks.takeAt(svgLoc.at(0).toInt());
    const int generatedRow = state.locateClip(out->generatedId).at(0).toInt();
    tracks.insert(generatedRow, svgRow);
    out->generatedTrack = generatedRow + 1;
    QCOMPARE(state.locateClip(out->generatedId).at(0).toInt(), out->generatedTrack);

    // The effects stay on the clips, un-hoisted: the next pushProjectEdit moves them.
    drift::Effect effect;
    effect.catalogId = QStringLiteral("adjust.contrast");
    tracks[generatedRow].clips[0].effects.append(effect);
    tracks[generatedRow].clips[1].effects.append(effect);
}

} // namespace

void McpTest::motionToolboxIsCatalogued()
{
    QVERIFY(drift::mcp::toolboxNames().contains(QStringLiteral("motion")));
    for (const char *op : {"add_lottie", "add_svg", "inspect_lottie", "set_lottie_source", "set_lottie_options",
                           "set_lottie_slot", "list_lottie_slots", "get_lottie_source"}) {
        QVERIFY2(drift::mcp::isKnownOp(QLatin1String(op)), op);
        QCOMPARE(drift::mcp::toolboxForOp(QLatin1String(op)), QStringLiteral("motion"));
    }
    QVERIFY(drift::mcp::isReadOnlyOp(QStringLiteral("inspect_lottie")));
    QVERIFY(drift::mcp::isReadOnlyOp(QStringLiteral("list_lottie_slots")));
    QVERIFY(drift::mcp::isReadOnlyOp(QStringLiteral("get_lottie_source")));
    QVERIFY(!drift::mcp::isReadOnlyOp(QStringLiteral("add_lottie")));
    const QJsonObject box = drift::mcp::toolboxPayload(QStringLiteral("motion"));
    QVERIFY(box.value(QStringLiteral("ok")).toBool());
}

void McpTest::addLottieReportsDocument()
{
    AssetLibrary library;
    AppController state(&library);
    if (!state.vectorSupportAvailable())
        QSKIP("built without Skia");
    drift::mcp::McpDispatcher dispatcher(&state);

    const QJsonObject added = dispatcher.applyOne(
        QStringLiteral("add_lottie"),
        {{QStringLiteral("json"), lottieFixture()}, {QStringLiteral("at"), 1.0},
         {QStringLiteral("loop"), QStringLiteral("loop")},
         {QStringLiteral("slots"), QJsonObject{{QStringLiteral("accent"), QStringLiteral("#0000ff")}}}});
    QVERIFY2(added.value(QStringLiteral("ok")).toBool(), qPrintable(QJsonDocument(added).toJson(QJsonDocument::Compact)));
    const QString id = added.value(QStringLiteral("id")).toString();
    QVERIFY(!id.isEmpty());
    QCOMPARE(added.value(QStringLiteral("durationSec")).toDouble(), 2.0);
    QCOMPARE(added.value(QStringLiteral("width")).toInt(), 200);
    QCOMPARE(added.value(QStringLiteral("height")).toInt(), 100);
    QCOMPARE(added.value(QStringLiteral("fps")).toDouble(), 30.0);
    QCOMPARE(added.value(QStringLiteral("slots")).toArray().size(), 1);
    QCOMPARE(added.value(QStringLiteral("slots")).toArray().at(0).toObject().value(QStringLiteral("id")).toString(), QStringLiteral("accent"));
    QVERIFY(added.value(QStringLiteral("unsupported")).toArray().isEmpty());
    QVERIFY(!added.contains(QStringLiteral("slotErrors")));
    QVERIFY(!added.contains(QStringLiteral("ignored")));

    // The clip is on a graphic track, runs the animation's own length, and carries the override.
    const QPair<int, int> loc = state.mcp()->locateClip(id);
    QVERIFY(loc.first >= 0);
    const QVariantMap clip = state.clipAt(loc.first, loc.second);
    QCOMPARE(clip.value(QStringLiteral("kind")).toString(), QStringLiteral("vector"));
    QCOMPARE(clip.value(QStringLiteral("duration")).toDouble(), 2.0);
    const QVariantMap vector = clip.value(QStringLiteral("vector")).toMap();
    QCOMPARE(vector.value(QStringLiteral("loop")).toString(), QStringLiteral("loop"));
    QVERIFY(vector.value(QStringLiteral("inline")).toBool());
    QCOMPARE(vector.value(QStringLiteral("slots")).toMap().value(QStringLiteral("accent")).toString(), QStringLiteral("#ff0000ff"));

    const QJsonObject listed = dispatcher.applyOne(QStringLiteral("list_lottie_slots"), {{QStringLiteral("clip"), id}});
    QVERIFY(listed.value(QStringLiteral("ok")).toBool());
    QCOMPARE(listed.value(QStringLiteral("n")).toInt(), 1);
    QCOMPARE(listed.value(QStringLiteral("slots")).toArray().at(0).toObject().value(QStringLiteral("value")).toString(), QStringLiteral("#ff0000ff"));

    const QJsonObject source = dispatcher.applyOne(QStringLiteral("get_lottie_source"), {{QStringLiteral("clip"), id}});
    QVERIFY(source.value(QStringLiteral("ok")).toBool());
    QVERIFY(source.value(QStringLiteral("source")).toString().contains(QStringLiteral("\"nm\": \"Slide\"")));
    QCOMPARE(source.value(QStringLiteral("hash")).toString().size(), 64);

    // Options patch, then an inspect through the clip reference.
    const QJsonObject opts = dispatcher.applyOne(QStringLiteral("set_lottie_options"),
                                                 {{QStringLiteral("clip"), id}, {QStringLiteral("fit"), QStringLiteral("cover")}, {QStringLiteral("offset"), 0.5}});
    QVERIFY2(opts.value(QStringLiteral("ok")).toBool(), qPrintable(QJsonDocument(opts).toJson(QJsonDocument::Compact)));
    const QVariantMap after = state.clipAt(loc.first, loc.second).value(QStringLiteral("vector")).toMap();
    QCOMPARE(after.value(QStringLiteral("fit")).toString(), QStringLiteral("cover"));
    QCOMPARE(after.value(QStringLiteral("offset")).toDouble(), 0.5);
    const QJsonObject inspected = dispatcher.applyOne(QStringLiteral("inspect_lottie"), {{QStringLiteral("clip"), id}});
    QVERIFY(inspected.value(QStringLiteral("ok")).toBool());
    QCOMPARE(inspected.value(QStringLiteral("layers")).toArray().size(), 1);

    // Garbage is refused up front, not placed.
    const int before = totalClips(state);
    const QJsonObject bad = dispatcher.applyOne(QStringLiteral("add_lottie"), {{QStringLiteral("json"), QStringLiteral("{\"nope\":1}")}});
    QVERIFY(!bad.value(QStringLiteral("ok")).toBool());
    QCOMPARE(totalClips(state), before);
}

void McpTest::setLottieSlotValidatesTypes()
{
    AssetLibrary library;
    AppController state(&library);
    if (!state.vectorSupportAvailable())
        QSKIP("built without Skia");
    drift::mcp::McpDispatcher dispatcher(&state);
    const QJsonObject added = dispatcher.applyOne(QStringLiteral("add_lottie"),
                                                  {{QStringLiteral("json"), lottieFixture()}, {QStringLiteral("at"), 0.0}});
    QVERIFY(added.value(QStringLiteral("ok")).toBool());
    const QString id = added.value(QStringLiteral("id")).toString();

    QJsonObject r = dispatcher.applyOne(QStringLiteral("set_lottie_slot"),
                                        {{QStringLiteral("clip"), id}, {QStringLiteral("name"), QStringLiteral("accent")}, {QStringLiteral("value"), 3.5}});
    QVERIFY(!r.value(QStringLiteral("ok")).toBool());
    QVERIFY(r.value(QStringLiteral("detail")).toString().contains(QStringLiteral("color")));

    r = dispatcher.applyOne(QStringLiteral("set_lottie_slot"),
                            {{QStringLiteral("clip"), id}, {QStringLiteral("name"), QStringLiteral("nosuch")}, {QStringLiteral("value"), QStringLiteral("#ff0000")}});
    QVERIFY(!r.value(QStringLiteral("ok")).toBool());
    QVERIFY(r.value(QStringLiteral("detail")).toString().contains(QStringLiteral("accent")));

    r = dispatcher.applyOne(QStringLiteral("set_lottie_slot"),
                            {{QStringLiteral("clip"), id}, {QStringLiteral("name"), QStringLiteral("accent")},
                             {QStringLiteral("value"), QJsonArray{0.0, 1.0, 0.0}}});
    QVERIFY2(r.value(QStringLiteral("ok")).toBool(), qPrintable(QJsonDocument(r).toJson(QJsonDocument::Compact)));
    const QPair<int, int> loc = state.mcp()->locateClip(id);
    QCOMPARE(state.clipAt(loc.first, loc.second).value(QStringLiteral("vector")).toMap()
                 .value(QStringLiteral("slots")).toMap().value(QStringLiteral("accent")).toString(),
             QStringLiteral("#ff00ff00"));

    r = dispatcher.applyOne(QStringLiteral("set_lottie_slot"),
                            {{QStringLiteral("clip"), id}, {QStringLiteral("name"), QStringLiteral("accent")}, {QStringLiteral("value"), QJsonValue::Null}});
    QVERIFY(r.value(QStringLiteral("ok")).toBool());
    QVERIFY(r.value(QStringLiteral("cleared")).toBool());
    QVERIFY(state.clipAt(loc.first, loc.second).value(QStringLiteral("vector")).toMap()
                .value(QStringLiteral("slots")).toMap().isEmpty());
}

void McpTest::inspectLottieAddsNothing()
{
    AssetLibrary library;
    AppController state(&library);
    if (!state.vectorSupportAvailable())
        QSKIP("built without Skia");
    drift::mcp::McpDispatcher dispatcher(&state);
    const int before = totalClips(state);
    const bool undoBefore = state.undoAvailable();

    const QJsonObject report = dispatcher.applyOne(QStringLiteral("inspect_lottie"), {{QStringLiteral("json"), lottieFixture()}});
    QVERIFY2(report.value(QStringLiteral("ok")).toBool(), qPrintable(QJsonDocument(report).toJson(QJsonDocument::Compact)));
    QCOMPARE(report.value(QStringLiteral("durationSec")).toDouble(), 2.0);
    QCOMPARE(report.value(QStringLiteral("markers")).toArray().size(), 2);
    QCOMPARE(totalClips(state), before);
    QCOMPARE(state.undoAvailable(), undoBefore);

    const QJsonObject svg = dispatcher.applyOne(
        QStringLiteral("inspect_lottie"),
        {{QStringLiteral("svg"), QStringLiteral("<svg xmlns=\"http://www.w3.org/2000/svg\" viewBox=\"0 0 10 5\"><rect width=\"5\" height=\"5\"><animate attributeName=\"x\" to=\"5\" dur=\"1s\"/></rect></svg>")}});
    QVERIFY(svg.value(QStringLiteral("ok")).toBool());
    QCOMPARE(svg.value(QStringLiteral("kind")).toString(), QStringLiteral("svg"));
    QCOMPARE(svg.value(QStringLiteral("unsupported")).toArray().size(), 1);

    const QJsonObject bad = dispatcher.applyOne(QStringLiteral("inspect_lottie"), {{QStringLiteral("json"), QStringLiteral("nonsense")}});
    QVERIFY(!bad.value(QStringLiteral("ok")).toBool());
}

void McpTest::addSvgShowsInCapture()
{
    AssetLibrary library;
    AppController state(&library);
    if (!state.vectorSupportAvailable())
        QSKIP("built without Skia");
    state.projectFile()->setProjectResolution(160, 90);
    drift::mcp::McpDispatcher dispatcher(&state);
    const QJsonObject added = dispatcher.applyOne(
        QStringLiteral("add_svg"),
        {{QStringLiteral("svg"), QStringLiteral("<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"160\" height=\"90\"><rect width=\"160\" height=\"90\" fill=\"#00ff00\"/></svg>")},
         {QStringLiteral("at"), 0.0}, {QStringLiteral("fit"), QStringLiteral("stretch")}});
    QVERIFY2(added.value(QStringLiteral("ok")).toBool(), qPrintable(QJsonDocument(added).toJson(QJsonDocument::Compact)));
    QCOMPARE(added.value(QStringLiteral("kind")).toString(), QStringLiteral("svg"));
    QCOMPARE(added.value(QStringLiteral("width")).toInt(), 160);

    const QJsonObject capture = state.mcp()->captureFrame(0.5, false);
    if (capture.value(QStringLiteral("isError")).toBool())
        QSKIP("Compositor could not produce a frame in this environment");
    QByteArray jpeg;
    for (const QJsonValue &part : capture.value(QStringLiteral("content")).toArray()) {
        if (part.toObject().value(QStringLiteral("type")).toString() == QLatin1String("image"))
            jpeg = QByteArray::fromBase64(part.toObject().value(QStringLiteral("data")).toString().toLatin1());
    }
    QImage frame;
    QVERIFY(frame.loadFromData(jpeg, "JPEG"));
    const QRgb centre = frame.pixel(frame.width() / 2, frame.height() / 2);
    QVERIFY2(qGreen(centre) > 180 && qRed(centre) < 80 && qBlue(centre) < 80,
             qPrintable(QString::number(centre, 16)));
}

// add_svg takes slots, inspect_lottie lists the elements they address, set_lottie_slot validates
// the key against them, and the scalar/colour overrides keyframe through set_keyframe.
void McpTest::svgOverridesThroughMcp()
{
    AssetLibrary library;
    AppController state(&library);
    if (!state.vectorSupportAvailable())
        QSKIP("built without Skia");
    drift::mcp::McpDispatcher dispatcher(&state);
    const QString svg = QStringLiteral(
        "<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"200\" height=\"100\">"
        "<rect id=\"box\" width=\"100\" height=\"100\" fill=\"#00ff00\"/>"
        "<circle cx=\"150\" cy=\"50\" r=\"40\" fill=\"#0000ff\"/></svg>");
    const QJsonObject added = dispatcher.applyOne(
        QStringLiteral("add_svg"),
        {{QStringLiteral("svg"), svg}, {QStringLiteral("at"), 0.0},
         {QStringLiteral("slots"), QJsonObject{{QStringLiteral("svg.box.fill"), QStringLiteral("#ff0000")},
                                               {QStringLiteral("svg.nope.fill"), QStringLiteral("#ff0000")}}}});
    QVERIFY2(added.value(QStringLiteral("ok")).toBool(), qPrintable(QJsonDocument(added).toJson(QJsonDocument::Compact)));
    const QString id = added.value(QStringLiteral("id")).toString();
    const QJsonArray elements = added.value(QStringLiteral("elements")).toArray();
    QCOMPARE(elements.size(), 1);
    QCOMPARE(elements.at(0).toObject().value(QStringLiteral("id")).toString(), QStringLiteral("box"));
    QCOMPARE(elements.at(0).toObject().value(QStringLiteral("fill")).toString(), QStringLiteral("#00ff00"));
    QCOMPARE(added.value(QStringLiteral("slotErrors")).toArray().size(), 1);
    const QPair<int, int> loc = state.mcp()->locateClip(id);
    const QVariantMap overrides = state.clipAt(loc.first, loc.second).value(QStringLiteral("vector")).toMap()
                                      .value(QStringLiteral("slots")).toMap();
    QCOMPARE(overrides.size(), 1);
    QCOMPARE(overrides.value(QStringLiteral("svg.box.fill")).toString(), QStringLiteral("#ffff0000"));

    const QJsonObject inspected = dispatcher.applyOne(QStringLiteral("inspect_lottie"), {{QStringLiteral("clip"), id}});
    QCOMPARE(inspected.value(QStringLiteral("elements")).toArray().size(), 1);

    QJsonObject r = dispatcher.applyOne(QStringLiteral("set_lottie_slot"),
                                        {{QStringLiteral("clip"), id}, {QStringLiteral("name"), QStringLiteral("svg.nope.fill")},
                                         {QStringLiteral("value"), QStringLiteral("#ff0000")}});
    QVERIFY(!r.value(QStringLiteral("ok")).toBool());
    r = dispatcher.applyOne(QStringLiteral("set_lottie_slot"),
                            {{QStringLiteral("clip"), id}, {QStringLiteral("name"), QStringLiteral("svg.fill")},
                             {QStringLiteral("value"), QStringLiteral("not-a-colour")}});
    QVERIFY(!r.value(QStringLiteral("ok")).toBool());
    r = dispatcher.applyOne(QStringLiteral("set_lottie_slot"),
                            {{QStringLiteral("clip"), id}, {QStringLiteral("name"), QStringLiteral("svg.opacity")},
                             {QStringLiteral("value"), 0.5}});
    QVERIFY2(r.value(QStringLiteral("ok")).toBool(), qPrintable(QJsonDocument(r).toJson(QJsonDocument::Compact)));
    const QJsonObject listed = dispatcher.applyOne(QStringLiteral("list_lottie_slots"), {{QStringLiteral("clip"), id}});
    // The four whole-drawing keys plus the one element override.
    QCOMPARE(listed.value(QStringLiteral("slots")).toArray().size(), 5);

    r = dispatcher.applyOne(QStringLiteral("set_keyframe"),
                            {{QStringLiteral("clip"), id}, {QStringLiteral("prop"), QStringLiteral("vector.svg.box.fill.g")},
                             {QStringLiteral("at"), 1.0}, {QStringLiteral("value"), 1.0}});
    QVERIFY2(r.value(QStringLiteral("ok")).toBool(), qPrintable(QJsonDocument(r).toJson(QJsonDocument::Compact)));
    QVERIFY(state.clipAnimatedProperties(loc.first, loc.second).contains(QStringLiteral("vector.svg.box.fill.g")));
    QCOMPARE(state.keyframePropertyLabel(loc.first, loc.second, QStringLiteral("vector.svg.box.fill.g")),
             QStringLiteral("#box · Fill · Green"));
    state.setClipColorKeyframe(loc.first, loc.second, QStringLiteral("vector.svg.fill"), 0.5, QColor(0, 0, 255));
    QCOMPARE(state.propertyValueAt(loc.first, loc.second, QStringLiteral("vector.svg.fill.b"), 0.5, 0.0), 1.0);
    // Ids keep their case through the prop pipeline (element existence is the renderer's
    // business: an unknown id draws nothing different).
    r = dispatcher.applyOne(QStringLiteral("set_keyframe"),
                            {{QStringLiteral("clip"), id}, {QStringLiteral("prop"), QStringLiteral("vector.svg.Box.opacity")},
                             {QStringLiteral("at"), 1.0}, {QStringLiteral("value"), 1.0}});
    QVERIFY(state.clipAnimatedProperties(loc.first, loc.second).contains(QStringLiteral("vector.svg.Box.opacity")));
    QVERIFY(!state.clipAnimatedProperties(loc.first, loc.second).contains(QStringLiteral("vector.svg.box.opacity")));
    // visible and a bare colour key are not scalars.
    for (const char *bad : {"vector.svg.box.visible", "vector.svg.box.fill", "vector.svg.box.nope"}) {
        dispatcher.applyOne(QStringLiteral("set_keyframe"),
                            {{QStringLiteral("clip"), id}, {QStringLiteral("prop"), QLatin1String(bad)},
                             {QStringLiteral("at"), 1.0}, {QStringLiteral("value"), 1.0}});
        QVERIFY2(!state.clipAnimatedProperties(loc.first, loc.second).contains(QLatin1String(bad)), bad);
    }

    // Clearing the slot drops its keyframes too.
    r = dispatcher.applyOne(QStringLiteral("set_lottie_slot"),
                            {{QStringLiteral("clip"), id}, {QStringLiteral("name"), QStringLiteral("svg.box.fill")},
                             {QStringLiteral("value"), QJsonValue::Null}});
    QVERIFY(r.value(QStringLiteral("ok")).toBool());
    QVERIFY(!state.clipAnimatedProperties(loc.first, loc.second).contains(QStringLiteral("vector.svg.box.fill.g")));
}

// A .svg dropped into the bin is a vector asset now, and places as a vector clip.
void McpTest::importSvgBecomesVectorAsset()
{
    QStandardPaths::setTestModeEnabled(true);
    const auto restore = qScopeGuard([] { QStandardPaths::setTestModeEnabled(false); });
    AssetLibrary library;
    AppController state(&library);
    if (!state.vectorSupportAvailable())
        QSKIP("built without Skia");
    drift::mcp::McpDispatcher dispatcher(&state);

    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString path = dir.filePath("logo.svg");
    QFile file(path);
    QVERIFY(file.open(QIODevice::WriteOnly));
    file.write("<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"120\" height=\"80\"><rect width=\"120\" height=\"80\" fill=\"#ff0000\"/></svg>");
    file.close();
    const QJsonObject imported = dispatcher.applyOne(QStringLiteral("import_media"),
                                                     {{QStringLiteral("paths"), QJsonArray{path}}});
    QVERIFY2(imported.value(QStringLiteral("ok")).toBool(), qPrintable(QJsonDocument(imported).toJson(QJsonDocument::Compact)));
    const QJsonArray rows = dispatcher.applyOne(QStringLiteral("list_assets"), {}).value(QStringLiteral("assets")).toArray();
    QCOMPARE(rows.size(), 1);
    QCOMPARE(rows.at(0).toObject().value(QStringLiteral("kind")).toString(), QStringLiteral("vector"));

    const QJsonObject placed = dispatcher.applyOne(QStringLiteral("place_clip"),
                                                   {{QStringLiteral("asset"), rows.at(0).toObject().value(QStringLiteral("id")).toString()},
                                                    {QStringLiteral("at"), 0.0}});
    QVERIFY2(placed.value(QStringLiteral("ok")).toBool(), qPrintable(QJsonDocument(placed).toJson(QJsonDocument::Compact)));
    const QPair<int, int> loc = state.mcp()->locateClip(placed.value(QStringLiteral("id")).toString());
    const QVariantMap clip = state.clipAt(loc.first, loc.second);
    QCOMPARE(clip.value(QStringLiteral("kind")).toString(), QStringLiteral("vector"));
    QCOMPARE(clip.value(QStringLiteral("vector")).toMap().value(QStringLiteral("kind")).toString(), QStringLiteral("svg"));
    QCOMPARE(clip.value(QStringLiteral("vector")).toMap().value(QStringLiteral("width")).toInt(), 120);
    QCOMPARE(clip.value(QStringLiteral("duration")).toDouble(), drift::usToSeconds(drift::imageClipDurationUs()));
}

void McpTest::model3dToolboxIsCatalogued()
{
    QVERIFY(drift::mcp::toolboxNames().contains(QStringLiteral("model3d")));
    for (const char *op : {"add_model3d", "inspect_model3d", "set_model3d_source", "set_model3d_options"}) {
        QVERIFY2(drift::mcp::isKnownOp(QLatin1String(op)), op);
        QCOMPARE(drift::mcp::toolboxForOp(QLatin1String(op)), QStringLiteral("model3d"));
    }
    QVERIFY(drift::mcp::isReadOnlyOp(QStringLiteral("inspect_model3d")));
    QVERIFY(!drift::mcp::isReadOnlyOp(QStringLiteral("add_model3d")));
    const QJsonObject box = drift::mcp::toolboxPayload(QStringLiteral("model3d"));
    QVERIFY(box.value(QStringLiteral("ok")).toBool());
}

// Dafin: the Pilot keyframe camera, 360° / VR output and sky formats over MCP
// (docs/pilot-keyframe-camera.md): flying shows only in the preview until a key; the first key adds
// a camera and keys it where the pilot is, then moves the playhead on; a clip flies the same way.
// Dafin: the Pilot's camera moves over MCP (docs/pilot-keyframe-camera.md, "Camera moves"): a move
// is written as ordinary camera keys from the playhead in one undo step; an orbit keeps its distance
// to the subject, a dolly zoom keys the lens so the subject keeps its size, and what a move needs
// is asked for.
void McpTest::pilotCameraMoves()
{
    AssetLibrary library;
    AppController state(&library);
    drift::mcp::McpDispatcher dispatcher(&state);
    const auto call = [&dispatcher](const char *tool, const QJsonObject &args) {
        return dispatcher.applyOne(QLatin1String(tool), args);
    };
    const auto dump = [](const QJsonObject &o) { return QJsonDocument(o).toJson(QJsonDocument::Compact); };

    const QJsonObject text = call("add_text", {{QStringLiteral("text"), QStringLiteral("Subject")}, {QStringLiteral("at"), 0.0}});
    QVERIFY2(text.value(QStringLiteral("ok")).toBool(), dump(text).constData());
    const QString title = text.value(QStringLiteral("id")).toString();
    state.setPlayheadSeconds(0.0);

    const QJsonObject list = call("pilot_move", {{QStringLiteral("list"), true}});
    QVERIFY2(list.value(QStringLiteral("ok")).toBool(), dump(list).constData());
    QCOMPARE(list.value(QStringLiteral("moves")).toArray().size(), 21);
    QVERIFY(!call("pilot_move", {}).value(QStringLiteral("ok")).toBool());
    QVERIFY(!call("pilot_move", {{QStringLiteral("move"), QStringLiteral("loop-the-loop")}}).value(QStringLiteral("ok")).toBool());
    // The hand-off needs its second subject.
    QVERIFY(!call("pilot_move", {{QStringLiteral("move"), QStringLiteral("orbit-handoff")},
                                 {QStringLiteral("subject"), title}}).value(QStringLiteral("ok")).toBool());

    // Planning writes nothing.
    const QJsonObject plan = call("pilot_move", {{QStringLiteral("move"), QStringLiteral("orbit")},
                                                 {QStringLiteral("subject"), title},
                                                 {QStringLiteral("planOnly"), true}});
    QVERIFY2(plan.value(QStringLiteral("ok")).toBool(), dump(plan).constData());
    QVERIFY(plan.value(QStringLiteral("keys")).toInt() >= 2);
    QVERIFY(!plan.value(QStringLiteral("path")).toArray().isEmpty());
    QCOMPARE(drift::cameraTrackIndex(state.project()->tracks()), -1);

    // A quarter orbit to the right in 3 s: a camera is added and keyed, the eye stays as far from
    // the title as it started, and it ends a quarter turn round.
    const QJsonObject orbit = call("pilot_move", {{QStringLiteral("move"), QStringLiteral("orbit")},
                                                  {QStringLiteral("subject"), title},
                                                  {QStringLiteral("seconds"), 3.0},
                                                  {QStringLiteral("angle"), 90.0},
                                                  {QStringLiteral("side"), QStringLiteral("right")}});
    QVERIFY2(orbit.value(QStringLiteral("ok")).toBool(), dump(orbit).constData());
    QVERIFY(orbit.value(QStringLiteral("createdCamera")).toBool());
    QVERIFY(!orbit.value(QStringLiteral("fitted")).toBool());
    QVERIFY(qAbs(orbit.value(QStringLiteral("seconds")).toDouble() - 3.0) < 1e-6);
    const int camTrack = drift::cameraTrackIndex(state.project()->tracks());
    QVERIFY(camTrack >= 0);
    const QSizeF canvas(state.project()->width(), state.project()->height());
    const auto eyeAt = [&](double seconds) {
        const drift::Clip &camera = state.project()->tracks().at(camTrack).clips.at(0);
        return drift::sceneCameraEye(drift::sceneCameraFromClip(camera, drift::secondsToUs(seconds), 1.0, canvas,
                                                                state.project()->tracks()));
    };
    QPair<int, int> loc = state.mcp()->locateClip(title);
    const drift::Clip &titleClip = state.project()->tracks().at(loc.first).clips.at(loc.second);
    const QVector3D centre = drift::clipLayoutCentreAt(titleClip, 0, canvas);
    const QVector3D e0 = eyeAt(0.0);
    const QVector3D e3 = eyeAt(3.0);
    const QVector3D e15 = eyeAt(1.5);
    const auto level = [](const QVector3D &v) { return std::hypot(double(v.x()), double(v.z())); };
    QVERIFY(qAbs(level(e0 - centre) - level(e3 - centre)) < 1.0);
    QVERIFY(qAbs(level(e15 - centre) - level(e0 - centre)) < 1.5); // within the keys' tolerance
    const QVector3D a(e0.x() - centre.x(), 0.f, e0.z() - centre.z()); // level: the orbit keeps its height
    const QVector3D b(e3.x() - centre.x(), 0.f, e3.z() - centre.z());
    QVERIFY(qAbs(e3.y() - e0.y()) < 1.0);
    const double turned = qRadiansToDegrees(std::acos(std::clamp(double(QVector3D::dotProduct(a, b) / (a.length() * b.length())), -1.0, 1.0)));
    QVERIFY2(qAbs(turned - 90.0) < 0.5, QByteArray::number(turned).constData());
    const drift::Clip &camera = state.project()->tracks().at(camTrack).clips.at(0);
    QCOMPARE(camera.transformX.keyframes().size(), orbit.value(QStringLiteral("keys")).toInt());

    // One undo step takes the whole move back.
    state.undo();
    QCOMPARE(drift::cameraTrackIndex(state.project()->tracks()), -1);

    // A dolly zoom keys the lens: lens over distance stays the same, so the title keeps its size.
    const QJsonObject dolly = call("pilot_move", {{QStringLiteral("move"), QStringLiteral("dolly-zoom")},
                                                  {QStringLiteral("subject"), title},
                                                  {QStringLiteral("seconds"), 2.0},
                                                  {QStringLiteral("travel"), 0.5}});
    QVERIFY2(dolly.value(QStringLiteral("ok")).toBool(), dump(dolly).constData());
    const int dollyTrack = drift::cameraTrackIndex(state.project()->tracks());
    const drift::Clip &dollyCam = state.project()->tracks().at(dollyTrack).clips.at(0);
    QVERIFY(!dollyCam.perspective.isEmpty());
    double ratio0 = 0.0;
    for (double t : {0.0, 0.5, 1.0, 1.5, 2.0}) {
        const drift::SceneCamera3d cam = drift::sceneCameraFromClip(dollyCam, drift::secondsToUs(t), 1.0, canvas,
                                                                    state.project()->tracks());
        const double ratio = cam.zoom / double((drift::sceneCameraEye(cam) - centre).length());
        if (t == 0.0)
            ratio0 = ratio;
        QVERIFY2(qAbs(ratio / ratio0 - 1.0) < 3e-3, QByteArray::number(ratio / ratio0).constData());
    }
    QVERIFY(dollyCam.perspective.evaluateAt(drift::secondsToUs(2.0)) < dollyCam.perspective.evaluateAt(0) * 0.6);

    // Applying again over the same time replaces those keys, it does not pile them up.
    const int before = dollyCam.positionZ.keyframes().size();
    QVERIFY(call("pilot_move", {{QStringLiteral("move"), QStringLiteral("dolly-zoom")},
                                {QStringLiteral("subject"), title},
                                {QStringLiteral("seconds"), 2.0},
                                {QStringLiteral("travel"), 0.5}}).value(QStringLiteral("ok")).toBool());
    QCOMPARE(state.project()->tracks().at(dollyTrack).clips.at(0).positionZ.keyframes().size(), before);

    // A route in world points flies an FPV move that banks (rolls).
    state.undo();
    state.undo();
    QCOMPARE(drift::cameraTrackIndex(state.project()->tracks()), -1);
    const QVector3D start = drift::sceneCameraEye(drift::defaultSceneCamera(canvas));
    QJsonArray route;
    route.append(QJsonObject{{QStringLiteral("x"), double(start.x()) + 200.0}, {QStringLiteral("y"), double(start.y())},
                             {QStringLiteral("z"), double(start.z()) + 1500.0}});
    route.append(QJsonObject{{QStringLiteral("x"), double(start.x()) + 1500.0}, {QStringLiteral("y"), double(start.y())},
                             {QStringLiteral("z"), double(start.z()) + 2600.0}});
    const QJsonObject fpv = call("pilot_move", {{QStringLiteral("move"), QStringLiteral("fpv-route")},
                                                {QStringLiteral("route"), route},
                                                {QStringLiteral("seconds"), 3.0}});
    QVERIFY2(fpv.value(QStringLiteral("ok")).toBool(), dump(fpv).constData());
    const int fpvTrack = drift::cameraTrackIndex(state.project()->tracks());
    QVERIFY(!state.project()->tracks().at(fpvTrack).clips.at(0).rotation.isEmpty());
    state.undo();

    // Draw path: without points it says what to do; with them, a fixed look keeps the heading the
    // whole way and the eye passes through the last point.
    QVERIFY(!call("pilot_move", {{QStringLiteral("move"), QStringLiteral("path")}}).value(QStringLiteral("ok")).toBool());
    QJsonArray points;
    points.append(QJsonObject{{QStringLiteral("x"), double(start.x()) + 400.0}, {QStringLiteral("y"), double(start.y()) - 300.0},
                              {QStringLiteral("z"), double(start.z()) + 1200.0}});
    points.append(QJsonObject{{QStringLiteral("x"), double(start.x()) - 200.0}, {QStringLiteral("y"), double(start.y()) - 500.0},
                              {QStringLiteral("z"), double(start.z()) + 2400.0}});
    const QJsonObject drawn = call("pilot_move", {{QStringLiteral("move"), QStringLiteral("path")},
                                                  {QStringLiteral("points"), points},
                                                  {QStringLiteral("look"), QStringLiteral("fixed")},
                                                  {QStringLiteral("seconds"), 4.0}});
    QVERIFY2(drawn.value(QStringLiteral("ok")).toBool(), dump(drawn).constData());
    const int pathTrack = drift::cameraTrackIndex(state.project()->tracks());
    const drift::Clip &pathCam = state.project()->tracks().at(pathTrack).clips.at(0);
    const QVector3D end = drift::sceneCameraEye(drift::sceneCameraFromClip(pathCam, drift::secondsToUs(4.0), 1.0, canvas,
                                                                           state.project()->tracks()));
    QVERIFY((end - QVector3D(float(start.x()) - 200.f, float(start.y()) - 500.f, float(start.z()) + 2400.f)).length() < 1.0f);
    for (double t : {0.0, 1.3, 2.7, 4.0})
        QVERIFY(qAbs(pathCam.rotationY.evaluateAt(drift::secondsToUs(t))) < 1e-6);
}

void McpTest::pilotAndPanoramaTools()
{
    AssetLibrary library;
    AppController state(&library);
    drift::mcp::McpDispatcher dispatcher(&state);
    const auto call = [&dispatcher](const char *tool, const QJsonObject &args) {
        return dispatcher.applyOne(QLatin1String(tool), args);
    };
    const auto dump = [](const QJsonObject &o) { return QJsonDocument(o).toJson(QJsonDocument::Compact); };

    const QJsonObject text = call("add_text", {{QStringLiteral("text"), QStringLiteral("Hello")}, {QStringLiteral("at"), 0.0}});
    QVERIFY2(text.value(QStringLiteral("ok")).toBool(), dump(text).constData());
    const QString title = text.value(QStringLiteral("id")).toString();
    state.setPlayheadSeconds(0.0);
    QVERIFY(!call("pilot_state", {}).value(QStringLiteral("on")).toBool());

    // Turn 30 degrees right, fly 120 px forward: nothing is written yet.
    QJsonObject st = call("pilot_fly", {{QStringLiteral("lookRight"), 30.0}, {QStringLiteral("forward"), 120.0}});
    QVERIFY2(st.value(QStringLiteral("ok")).toBool(), dump(st).constData());
    QVERIFY(st.value(QStringLiteral("on")).toBool());
    QVERIFY(st.value(QStringLiteral("dirty")).toBool());
    QCOMPARE(drift::cameraTrackIndex(state.project()->tracks()), -1);

    // The key adds a camera and keys it there, then moves on a second.
    const QJsonObject keyed = call("pilot_key", {});
    QVERIFY2(keyed.value(QStringLiteral("ok")).toBool(), dump(keyed).constData());
    QVERIFY(keyed.value(QStringLiteral("keyed")).toObject().value(QStringLiteral("createdCamera")).toBool());
    QVERIFY(!keyed.value(QStringLiteral("dirty")).toBool());
    const int camTrack = drift::cameraTrackIndex(state.project()->tracks());
    QVERIFY(camTrack >= 0);
    const drift::Clip &camera = state.project()->tracks().at(camTrack).clips.at(0);
    const QSizeF canvas(state.project()->width(), state.project()->height());
    const drift::SceneCamera3d rest = drift::defaultSceneCamera(canvas);
    QVERIFY(qAbs(camera.rotationY.evaluateAt(0) - 30.0) < 1e-6);
    QVERIFY(qAbs(camera.positionZ.evaluateAt(0) - (rest.positionZ + 120.0 * std::cos(qDegreesToRadians(30.0)))) < 1e-3);
    QVERIFY(qAbs(camera.transformX.evaluateAt(0) - (rest.positionX + 120.0 * std::sin(qDegreesToRadians(30.0)))) < 1e-3);
    QVERIFY(qAbs(state.playheadSeconds() - 1.0) < 1e-6);

    // A title flies the same way: W pushes it away along the camera's heading.
    st = call("pilot_camera", {{QStringLiteral("target"), title}});
    QVERIFY2(st.value(QStringLiteral("ok")).toBool(), dump(st).constData());
    QCOMPARE(st.value(QStringLiteral("target")).toString(), title);
    QVERIFY(call("pilot_fly", {{QStringLiteral("forward"), 200.0}, {QStringLiteral("thickness"), 12.0}})
                .value(QStringLiteral("ok")).toBool());
    QVERIFY(call("pilot_key", {}).value(QStringLiteral("ok")).toBool());
    QPair<int, int> loc = state.mcp()->locateClip(title);
    const double z = state.propertyValueAt(loc.first, loc.second, QStringLiteral("z"), 1.0, 0.0);
    QVERIFY2(qAbs(z - 200.0 * std::cos(qDegreesToRadians(30.0))) < 1e-3, QByteArray::number(z).constData());
    QVERIFY(qAbs(state.propertyValueAt(loc.first, loc.second, QStringLiteral("thickness"), 1.0, 0.0) - 12.0) < 1e-6);

    // Leaving keeps an unkeyed move as an edit would: the camera's x is animated (one key), so it
    // holds the value.
    QVERIFY(call("pilot_camera", {{QStringLiteral("target"), QStringLiteral("camera")}}).value(QStringLiteral("ok")).toBool());
    QVERIFY(call("pilot_fly", {{QStringLiteral("right"), 50.0}}).value(QStringLiteral("dirty")).toBool());
    QVERIFY(!call("pilot_camera", {{QStringLiteral("on"), false}}).value(QStringLiteral("on")).toBool());
    QVERIFY(!state.preview()->pilot());

    // 360° output and the sky format.
    QJsonObject pano = call("set_project_panorama", {{QStringLiteral("mode"), QStringLiteral("360")},
                                                     {QStringLiteral("stereo"), QStringLiteral("top-bottom")}});
    QVERIFY2(pano.value(QStringLiteral("ok")).toBool(), dump(pano).constData());
    QCOMPARE(pano.value(QStringLiteral("mode")).toString(), QStringLiteral("360"));
    QCOMPARE(state.project()->panorama(), 1);
    QCOMPARE(state.project()->panoramaStereo(), 1);
    const QJsonObject size = pano.value(QStringLiteral("suggestedSize")).toObject();
    QCOMPARE(size.value(QStringLiteral("height")).toInt(), state.project()->width()); // two 2:1 eyes stacked
    QVERIFY(!call("set_project_panorama", {{QStringLiteral("mode"), QStringLiteral("720")}}).value(QStringLiteral("ok")).toBool());
    QVERIFY(!call("set_sky_format", {{QStringLiteral("clip"), title}, {QStringLiteral("projection"), QStringLiteral("180")}})
                 .value(QStringLiteral("ok")).toBool());

    // The 360° view in a 360° project is the editor's own: nothing is written, the export is
    // unchanged, and the overlays measure through it.
    state.setPlayheadSeconds(0.0);
    QJsonObject view = call("get_view_360", {});
    QVERIFY2(view.value(QStringLiteral("available")).toBool(), dump(view).constData());
    QCOMPARE(view.value(QStringLiteral("kind")).toString(), QStringLiteral("view"));
    QCOMPARE(view.value(QStringLiteral("span")).toInt(), 360);
    const drift::Clip cameraBefore = state.project()->tracks().at(camTrack).clips.at(0);
    view = call("set_view_360", {{QStringLiteral("yaw"), 120.0}, {QStringLiteral("pitch"), 20.0}, {QStringLiteral("fov"), 70.0}});
    QVERIFY2(view.value(QStringLiteral("ok")).toBool(), dump(view).constData());
    QVERIFY(qAbs(view.value(QStringLiteral("yaw")).toDouble() - 120.0) < 1e-6);
    QVERIFY(qAbs(view.value(QStringLiteral("pitch")).toDouble() - 20.0) < 1e-6);
    QVERIFY(qAbs(view.value(QStringLiteral("fov")).toDouble() - 70.0) < 1e-6);
    QCOMPARE(view.value(QStringLiteral("heading")).toString(), QStringLiteral("right"));
    QVERIFY(view.value(QStringLiteral("moved")).toBool());
    QVERIFY(view.value(QStringLiteral("previewOnly")).toBool());
    const drift::Clip &cameraAfter = state.project()->tracks().at(camTrack).clips.at(0);
    QCOMPARE(cameraAfter.rotationY.keyframes().size(), cameraBefore.rotationY.keyframes().size());
    QVERIFY(qAbs(cameraAfter.rotationY.evaluateAt(0) - cameraBefore.rotationY.evaluateAt(0)) < 1e-9);
    QVERIFY(qAbs(cameraAfter.perspective.evaluateAt(0) - cameraBefore.perspective.evaluateAt(0)) < 1e-9);
    // The title is on the map, seen from the camera's eye.
    const QJsonArray markers = view.value(QStringLiteral("markers")).toArray();
    QVERIFY2(!markers.isEmpty(), dump(view).constData());
    QCOMPARE(markers.at(0).toObject().value(QStringLiteral("track")).toInt(), loc.first);
    view = call("set_view_360", {{QStringLiteral("front"), true}});
    QVERIFY(view.value(QStringLiteral("atFront")).toBool());
    // The pilot starts from what is on screen, and turning the view while it flies turns its camera.
    view = call("set_view_360", {{QStringLiteral("lookRight"), 45.0}});
    QVERIFY(qAbs(view.value(QStringLiteral("yaw")).toDouble() - 45.0) < 1e-6);
    QVERIFY(call("pilot_camera", {{QStringLiteral("on"), true}}).value(QStringLiteral("ok")).toBool());
    QVERIFY(qAbs(call("pilot_state", {}).value(QStringLiteral("yaw")).toDouble() - 45.0) < 1e-6);
    QVERIFY(!call("pilot_state", {}).value(QStringLiteral("dirty")).toBool());
    QVERIFY(call("pilot_camera", {{QStringLiteral("on"), false}}).value(QStringLiteral("ok")).toBool());

    QVERIFY(call("undo", {}).value(QStringLiteral("ok")).toBool());
    QCOMPARE(state.project()->panorama(), 0);
    // A flat project with no 360° clip has nothing to look round.
    QVERIFY(!call("get_view_360", {}).value(QStringLiteral("available")).toBool());
    QVERIFY(!call("set_view_360", {{QStringLiteral("yaw"), 10.0}}).value(QStringLiteral("ok")).toBool());
}

void McpTest::view360Tools()
{
    QStandardPaths::setTestModeEnabled(true);
    const auto restore = qScopeGuard([] { QStandardPaths::setTestModeEnabled(false); });
    AssetLibrary library;
    AppController state(&library);
    drift::mcp::McpDispatcher dispatcher(&state);
    const auto call = [&dispatcher](const char *tool, const QJsonObject &args) {
        return dispatcher.applyOne(QLatin1String(tool), args);
    };
    const auto dump = [](const QJsonObject &o) { return QJsonDocument(o).toJson(QJsonDocument::Compact); };

    // A flat project with a 360° picture as its sky.
    const QJsonObject imported = call("import_media", {{QStringLiteral("paths"),
                                                        QJsonArray{QStringLiteral(DRIFT_TEST_DATA_DIR "/still.webp")}}});
    QVERIFY2(imported.value(QStringLiteral("ok")).toBool(), dump(imported).constData());
    const QJsonArray rows = call("list_assets", {}).value(QStringLiteral("assets")).toArray();
    QVERIFY(!rows.isEmpty());
    const QJsonObject placed = call("place_clip", {{QStringLiteral("asset"), rows.at(0).toObject().value(QStringLiteral("id")).toString()},
                                                   {QStringLiteral("at"), 0.0}});
    QVERIFY2(placed.value(QStringLiteral("ok")).toBool(), dump(placed).constData());
    const QString sky = placed.value(QStringLiteral("id")).toString();
    QVERIFY(call("set_sky", {{QStringLiteral("clip"), sky}, {QStringLiteral("enabled"), true}}).value(QStringLiteral("ok")).toBool());
    state.setPlayheadSeconds(0.0);

    // A sky has no box on the canvas: dragging the picture looks around instead of moving it.
    const QPair<int, int> skyLoc = state.mcp()->locateClip(sky);
    for (const QVariant &box : state.preview()->clipsAtPlayhead(0)) {
        QVERIFY(!(box.toMap().value(QStringLiteral("track")).toInt() == skyLoc.first
                  && box.toMap().value(QStringLiteral("clip")).toInt() == skyLoc.second));
    }

    QJsonObject view = call("get_view_360", {});
    QVERIFY2(view.value(QStringLiteral("available")).toBool(), dump(view).constData());
    QCOMPARE(view.value(QStringLiteral("kind")).toString(), QStringLiteral("camera"));
    QVERIFY(!view.value(QStringLiteral("previewOnly")).toBool());
    QCOMPARE(drift::cameraTrackIndex(state.project()->tracks()), -1);

    // A look here is the shot: it turns the scene camera (made for it) in one undo step, and only
    // its turn: the eye is left alone.
    view = call("set_view_360", {{QStringLiteral("yaw"), 40.0}, {QStringLiteral("pitch"), -10.0}});
    QVERIFY2(view.value(QStringLiteral("ok")).toBool(), dump(view).constData());
    QVERIFY(!view.value(QStringLiteral("moved")).toBool()); // written, nothing pending
    const int camTrack = drift::cameraTrackIndex(state.project()->tracks());
    QVERIFY(camTrack >= 0);
    const drift::Clip &camera = state.project()->tracks().at(camTrack).clips.at(0);
    QVERIFY(qAbs(camera.rotationY.evaluateAt(0) - 40.0) < 1e-6);
    QVERIFY(qAbs(camera.rotationX.evaluateAt(0) + 10.0) < 1e-6);
    const QSizeF canvas(state.project()->width(), state.project()->height());
    const drift::SceneCamera3d eye = drift::sceneCameraFromClip(camera, 0, 1.0, canvas, state.project()->tracks());
    const drift::SceneCamera3d rest = drift::defaultSceneCamera(canvas);
    QVERIFY(qAbs(eye.positionZ - rest.positionZ) < 1e-6);
    QVERIFY(qAbs(call("get_view_360", {}).value(QStringLiteral("yaw")).toDouble() - 40.0) < 1e-6);

    // One step: undo takes the turn and the camera it needed.
    QVERIFY(call("undo", {}).value(QStringLiteral("ok")).toBool());
    QCOMPARE(drift::cameraTrackIndex(state.project()->tracks()), -1);
    QVERIFY(qAbs(call("get_view_360", {}).value(QStringLiteral("yaw")).toDouble()) < 1e-6);
}

void McpTest::importGlbBecomesModel3dAsset()
{
    QStandardPaths::setTestModeEnabled(true);
    const auto restore = qScopeGuard([] { QStandardPaths::setTestModeEnabled(false); });
    AssetLibrary library;
    AppController state(&library);
    drift::mcp::McpDispatcher dispatcher(&state);

    const QString path = QStringLiteral(DRIFT_TEST_DATA_DIR "/cube.glb");
    QVERIFY(QFileInfo::exists(path));
    const QJsonObject imported = dispatcher.applyOne(QStringLiteral("import_media"),
                                                     {{QStringLiteral("paths"), QJsonArray{path}}});
    QVERIFY2(imported.value(QStringLiteral("ok")).toBool(), qPrintable(QJsonDocument(imported).toJson(QJsonDocument::Compact)));
    const QJsonArray rows = dispatcher.applyOne(QStringLiteral("list_assets"), {}).value(QStringLiteral("assets")).toArray();
    QCOMPARE(rows.size(), 1);
    QCOMPARE(rows.at(0).toObject().value(QStringLiteral("kind")).toString(), QStringLiteral("model3d"));

    const QJsonObject placed = dispatcher.applyOne(QStringLiteral("place_clip"),
                                                   {{QStringLiteral("asset"), rows.at(0).toObject().value(QStringLiteral("id")).toString()},
                                                    {QStringLiteral("at"), 0.0}});
    QVERIFY2(placed.value(QStringLiteral("ok")).toBool(), qPrintable(QJsonDocument(placed).toJson(QJsonDocument::Compact)));
    const QPair<int, int> loc = state.mcp()->locateClip(placed.value(QStringLiteral("id")).toString());
    const QVariantMap clip = state.clipAt(loc.first, loc.second);
    QCOMPARE(clip.value(QStringLiteral("kind")).toString(), QStringLiteral("model3d"));
    const QVariantMap model = clip.value(QStringLiteral("model3d")).toMap();
    QCOMPARE(model.value(QStringLiteral("path")).toString(), path);
    QVERIFY(!model.contains(QStringLiteral("scale")));
    QVERIFY(clip.value(QStringLiteral("layer3d")).toBool());
    QCOMPARE(model.value(QStringLiteral("loop")).toString(), QStringLiteral("loop"));
    QVERIFY(model.value(QStringLiteral("animations")).toList().isEmpty());
    QCOMPARE(clip.value(QStringLiteral("duration")).toDouble(), drift::usToSeconds(drift::imageClipDurationUs()));
    // The overlay box is the model's bounding-box front face, centred on the canvas.
    bool found = false;
    for (const QVariant &entry : state.preview()->clipsAtPlayhead()) {
        const QVariantMap m = entry.toMap();
        if (m.value(QStringLiteral("kind")).toString() != QLatin1String("model3d"))
            continue;
        found = true;
        const double cx = m.value(QStringLiteral("x")).toDouble() + m.value(QStringLiteral("width")).toDouble() / 2.0;
        const double cy = m.value(QStringLiteral("y")).toDouble() + m.value(QStringLiteral("height")).toDouble() / 2.0;
        QVERIFY(std::abs(cx - state.projectFile()->projectWidth() / 2.0) < 1.0);
        QVERIFY(std::abs(cy - state.projectFile()->projectHeight() / 2.0) < 1.0);
        QVERIFY(m.value(QStringLiteral("height")).toDouble() > state.projectFile()->projectHeight() * 0.3);
        QVERIFY(m.value(QStringLiteral("height")).toDouble() < state.projectFile()->projectHeight() * 0.8);
    }
    QVERIFY(found);

    const QJsonObject inspected = dispatcher.applyOne(QStringLiteral("inspect_model3d"),
                                                      {{QStringLiteral("clip"), placed.value(QStringLiteral("id")).toString()}});
    QVERIFY2(inspected.value(QStringLiteral("ok")).toBool(), qPrintable(QJsonDocument(inspected).toJson(QJsonDocument::Compact)));
    QCOMPARE(inspected.value(QStringLiteral("vertexCount")).toInt(), 8);
    QVERIFY(inspected.contains(QStringLiteral("model3d")));
}

void McpTest::pdfClipOptionsAndKeyframes()
{
    QStandardPaths::setTestModeEnabled(true);
    const auto restore = qScopeGuard([] { QStandardPaths::setTestModeEnabled(false); });
    AssetLibrary library;
    AppController state(&library);
    drift::mcp::McpDispatcher dispatcher(&state);

    // The smallest document PDFium (when installed) still opens: one empty A4 page. Offsets in the
    // xref are not checked by PDFium's repair pass, so the table is left empty.
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString path = dir.filePath(QStringLiteral("one.pdf"));
    QFile file(path);
    QVERIFY(file.open(QIODevice::WriteOnly));
    file.write("%PDF-1.4\n1 0 obj<</Type/Catalog/Pages 2 0 R>>endobj\n"
               "2 0 obj<</Type/Pages/Kids[3 0 R]/Count 1>>endobj\n"
               "3 0 obj<</Type/Page/Parent 2 0 R/MediaBox[0 0 595 842]>>endobj\n"
               "trailer<</Root 1 0 R/Size 4>>\n%%EOF\n");
    file.close();

    const QJsonObject imported = dispatcher.applyOne(QStringLiteral("import_media"),
                                                     {{QStringLiteral("paths"), QJsonArray{path}}});
    QVERIFY2(imported.value(QStringLiteral("ok")).toBool(), qPrintable(QJsonDocument(imported).toJson(QJsonDocument::Compact)));
    const QJsonArray rows = dispatcher.applyOne(QStringLiteral("list_assets"), {}).value(QStringLiteral("assets")).toArray();
    QCOMPARE(rows.size(), 1);
    QCOMPARE(rows.at(0).toObject().value(QStringLiteral("kind")).toString(), QStringLiteral("pdf"));
    const QJsonObject placed = dispatcher.applyOne(QStringLiteral("place_clip"),
                                                   {{QStringLiteral("asset"), rows.at(0).toObject().value(QStringLiteral("id")).toString()},
                                                    {QStringLiteral("at"), 0.0}});
    QVERIFY2(placed.value(QStringLiteral("ok")).toBool(), qPrintable(QJsonDocument(placed).toJson(QJsonDocument::Compact)));
    const QString id = placed.value(QStringLiteral("id")).toString();
    const QPair<int, int> loc = state.mcp()->locateClip(id);
    QCOMPARE(state.clipAt(loc.first, loc.second).value(QStringLiteral("kind")).toString(), QStringLiteral("pdf"));

    for (const char *op : {"inspect_pdf", "set_pdf_options"}) {
        QVERIFY2(drift::mcp::isKnownOp(QLatin1String(op)), op);
        QCOMPARE(drift::mcp::toolboxForOp(QLatin1String(op)), QStringLiteral("media"));
    }
    QVERIFY(drift::mcp::isReadOnlyOp(QStringLiteral("inspect_pdf")));
    QVERIFY(!drift::mcp::isReadOnlyOp(QStringLiteral("set_pdf_options")));

    QJsonObject r = dispatcher.applyOne(QStringLiteral("set_pdf_options"),
                                        {{QStringLiteral("clip"), id}, {QStringLiteral("firstPage"), 1},
                                         {QStringLiteral("layout"), QStringLiteral("grid")},
                                         {QStringLiteral("gridColumns"), 3}, {QStringLiteral("gap"), 20.0}});
    QVERIFY2(r.value(QStringLiteral("ok")).toBool(), qPrintable(QJsonDocument(r).toJson(QJsonDocument::Compact)));
    QVariantMap pdf = state.clipAt(loc.first, loc.second).value(QStringLiteral("pdf")).toMap();
    QCOMPARE(pdf.value(QStringLiteral("layout")).toString(), QStringLiteral("grid"));
    QCOMPARE(pdf.value(QStringLiteral("gridColumns")).toInt(), 3);
    QCOMPARE(pdf.value(QStringLiteral("gap")).toDouble(), 20.0);

    for (const QJsonObject &bad : {QJsonObject{{QStringLiteral("clip"), id}, {QStringLiteral("gridColumns"), 21}},
                                   QJsonObject{{QStringLiteral("clip"), id}, {QStringLiteral("gap"), 201.0}},
                                   QJsonObject{{QStringLiteral("clip"), id}, {QStringLiteral("firstPage"), 0}},
                                   QJsonObject{{QStringLiteral("clip"), id}, {QStringLiteral("layout"), QStringLiteral("spiral")}},
                                   QJsonObject{{QStringLiteral("clip"), id}}}) {
        r = dispatcher.applyOne(QStringLiteral("set_pdf_options"), bad);
        QVERIFY(!r.value(QStringLiteral("ok")).toBool());
        QCOMPARE(r.value(QStringLiteral("error")).toString(), QStringLiteral("bad_args"));
    }

    r = dispatcher.applyOne(QStringLiteral("set_keyframe"),
                            {{QStringLiteral("clip"), id}, {QStringLiteral("prop"), QStringLiteral("pdf.scrollY")},
                             {QStringLiteral("at"), 0.0}, {QStringLiteral("value"), 0.0}});
    QVERIFY2(r.value(QStringLiteral("ok")).toBool(), qPrintable(QJsonDocument(r).toJson(QJsonDocument::Compact)));
    r = dispatcher.applyOne(QStringLiteral("set_keyframe"),
                            {{QStringLiteral("clip"), id}, {QStringLiteral("prop"), QStringLiteral("pdf.scrollY")},
                             {QStringLiteral("at"), 2.0}, {QStringLiteral("value"), 4.0}});
    QVERIFY(r.value(QStringLiteral("ok")).toBool());
    QVERIFY(state.clipAnimatedProperties(loc.first, loc.second).contains(QStringLiteral("pdf.scrollY")));
    QCOMPARE(state.propertyValueAt(loc.first, loc.second, QStringLiteral("pdf.scrollY"), 1.0, 0.0), 2.0);
    r = dispatcher.applyOne(QStringLiteral("set_keyframe"),
                            {{QStringLiteral("clip"), id}, {QStringLiteral("prop"), QStringLiteral("pdf.nope")},
                             {QStringLiteral("at"), 0.0}, {QStringLiteral("value"), 1.0}});
    QVERIFY(!r.value(QStringLiteral("ok")).toBool());
    QCOMPARE(r.value(QStringLiteral("error")).toString(), QStringLiteral("bad_args"));

    const bool addon = drift::pdfium::available();
    r = dispatcher.applyOne(QStringLiteral("inspect_pdf"), {{QStringLiteral("path"), path}});
    QVERIFY2(r.value(QStringLiteral("ok")).toBool(), qPrintable(QJsonDocument(r).toJson(QJsonDocument::Compact)));
    QCOMPARE(r.value(QStringLiteral("addonAvailable")).toBool(), addon);
    QCOMPARE(r.value(QStringLiteral("addonId")).toString(), QStringLiteral("pdfium"));
    if (addon)
        QCOMPARE(r.value(QStringLiteral("pageCount")).toInt(), 1);
    else
        QCOMPARE(r.value(QStringLiteral("pageCount")).toInt(), 0);
    r = dispatcher.applyOne(QStringLiteral("inspect_pdf"), {{QStringLiteral("clip"), id}});
    QVERIFY2(r.value(QStringLiteral("ok")).toBool(), qPrintable(QJsonDocument(r).toJson(QJsonDocument::Compact)));
    QCOMPARE(r.value(QStringLiteral("layout")).toString(), QStringLiteral("grid"));
    QVERIFY(r.contains(QStringLiteral("scrollY")) && r.contains(QStringLiteral("zoom")));
    QVERIFY(r.value(QStringLiteral("keyframes")).toObject().contains(QStringLiteral("scrollY")));
    QVERIFY(!dispatcher.applyOne(QStringLiteral("inspect_pdf"), {{QStringLiteral("path"), QStringLiteral("/nope.pdf")}})
                 .value(QStringLiteral("ok")).toBool());
    QVERIFY(!dispatcher.applyOne(QStringLiteral("inspect_pdf"), {}).value(QStringLiteral("ok")).toBool());
}

// Dafin: a new mesh model clip sorts by depth from the start, set_transform switches it, a flat
// clip refuses it, and "Turn on for all 3D models" catches the ones switched off, as one undo step.
void McpTest::newModelsOccludeByDepth()
{
    AssetLibrary library;
    AppController state(&library);
    drift::mcp::McpDispatcher dispatcher(&state);

    const QString path = QStringLiteral(DRIFT_TEST_DATA_DIR "/cube.glb");
    const QJsonObject a = dispatcher.applyOne(QStringLiteral("add_model3d"),
                                              {{QStringLiteral("path"), path}, {QStringLiteral("at"), 0.0}});
    QVERIFY2(a.value(QStringLiteral("ok")).toBool(), qPrintable(QJsonDocument(a).toJson(QJsonDocument::Compact)));
    const QJsonObject b = dispatcher.applyOne(QStringLiteral("add_model3d"),
                                              {{QStringLiteral("path"), path}, {QStringLiteral("at"), 0.0}});
    QVERIFY2(b.value(QStringLiteral("ok")).toBool(), qPrintable(QJsonDocument(b).toJson(QJsonDocument::Compact)));
    const QString idA = a.value(QStringLiteral("id")).toString();
    const QString idB = b.value(QStringLiteral("id")).toString();
    const auto occludes = [&](const QString &id) {
        const QPair<int, int> loc = state.mcp()->locateClip(id);
        return state.clipAt(loc.first, loc.second).value(QStringLiteral("depthOcclude")).toBool();
    };
    QVERIFY(occludes(idA));
    QVERIFY(occludes(idB));

    const QJsonObject off = dispatcher.applyOne(QStringLiteral("set_transform"),
                                                {{QStringLiteral("clip"), idA}, {QStringLiteral("depthOcclude"), false}});
    QVERIFY2(off.value(QStringLiteral("ok")).toBool(), qPrintable(QJsonDocument(off).toJson(QJsonDocument::Compact)));
    QVERIFY(!off.contains(QStringLiteral("depthOcclude")));
    QVERIFY(!occludes(idA));
    QVERIFY(occludes(idB));

    QCOMPARE(state.setAllModelsDepthOcclude(true), 1);
    QVERIFY(occludes(idA));
    QCOMPARE(state.setAllModelsDepthOcclude(true), 0); // nothing left to change, no undo step
    QVERIFY(dispatcher.applyOne(QStringLiteral("undo"), {}).value(QStringLiteral("ok")).toBool());
    QVERIFY(!occludes(idA));
    QVERIFY(occludes(idB));

    // A flat clip has no depth to sort by: refused, and nothing of the call lands.
    const QJsonObject text = dispatcher.applyOne(QStringLiteral("add_text"),
                                                 {{QStringLiteral("text"), QStringLiteral("Hello")},
                                                  {QStringLiteral("at"), 0.0}});
    QVERIFY2(text.value(QStringLiteral("ok")).toBool(), qPrintable(QJsonDocument(text).toJson(QJsonDocument::Compact)));
    const QString textId = text.value(QStringLiteral("id")).toString();
    const QJsonObject refused = dispatcher.applyOne(QStringLiteral("set_transform"),
                                                    {{QStringLiteral("clip"), textId},
                                                     {QStringLiteral("x"), 123.0},
                                                     {QStringLiteral("depthOcclude"), true}});
    QVERIFY(!refused.value(QStringLiteral("ok")).toBool());
    const QPair<int, int> textLoc = state.mcp()->locateClip(textId);
    QVERIFY(!state.clipAt(textLoc.first, textLoc.second).value(QStringLiteral("depthOcclude")).toBool());
    QVERIFY(state.propertyValueAt(textLoc.first, textLoc.second, QStringLiteral("x"), 0.0, 0.0) != 123.0);
}

// Dafin: building a 3D scene through MCP — real size, the sun, a 360° sky, scene objects, merging
// model clips into one and the camera riding along with a clip.
void McpTest::sceneBuildingTools()
{
    QStandardPaths::setTestModeEnabled(true);
    const auto restore = qScopeGuard([] { QStandardPaths::setTestModeEnabled(false); });
    AssetLibrary library;
    AppController state(&library);
    drift::mcp::McpDispatcher dispatcher(&state);
    const auto call = [&](const char *tool, const QJsonObject &args) {
        return dispatcher.applyOne(QString::fromLatin1(tool), args);
    };
    const auto dump = [](const QJsonObject &o) { return QJsonDocument(o).toJson(QJsonDocument::Compact); };
    const QString cube = QStringLiteral(DRIFT_TEST_DATA_DIR "/cube.glb");

    // Real size: a clip placed at the default fit, then set to the file's true size.
    const QJsonObject a = call("add_model3d", {{QStringLiteral("path"), cube}, {QStringLiteral("at"), 0.0}});
    QVERIFY2(a.value(QStringLiteral("ok")).toBool(), dump(a).constData());
    const QString host = a.value(QStringLiteral("id")).toString();
    const QJsonObject real = call("model3d_real_size", {{QStringLiteral("clip"), host}, {QStringLiteral("pxPerMetre"), 50.0}});
    QVERIFY2(real.value(QStringLiteral("ok")).toBool(), dump(real).constData());
    QPair<int, int> loc = state.mcp()->locateClip(host);
    const QVariantList size = state.clipAt(loc.first, loc.second).value(QStringLiteral("model3d")).toMap()
                                  .value(QStringLiteral("realSize")).toList();
    QCOMPARE(size.size(), 3);
    const double w = state.propertyValueAt(loc.first, loc.second, QStringLiteral("width"), 0.0, 0.0);
    QVERIFY2(std::abs(w - size.at(0).toDouble() * 50.0) < 0.5, qPrintable(QString::number(w)));
    QVERIFY(std::abs(real.value(QStringLiteral("w")).toDouble() - w) < 0.5);
    // With real size for new models on, the next one arrives at it.
    const QJsonObject b = call("add_model3d", {{QStringLiteral("path"), cube}, {QStringLiteral("at"), 0.0},
                                               {QStringLiteral("realSize"), true}});
    QVERIFY2(b.value(QStringLiteral("ok")).toBool(), dump(b).constData());
    const QString other = b.value(QStringLiteral("id")).toString();

    // The sun: saved only once touched, out-of-range values refused, and one undo step.
    QVERIFY(!state.project()->toJson().contains(QStringLiteral("sun")));
    QCOMPARE(call("get_sun", {}).value(QStringLiteral("enabled")).toBool(), false);
    QVERIFY(!call("set_sun", {{QStringLiteral("elevation"), 400.0}}).value(QStringLiteral("ok")).toBool());
    QVERIFY(!state.project()->toJson().contains(QStringLiteral("sun")));
    const QJsonObject sun = call("set_sun", {{QStringLiteral("enabled"), true}, {QStringLiteral("elevation"), 60.0},
                                             {QStringLiteral("ground"), QStringLiteral("auto")}});
    QVERIFY2(sun.value(QStringLiteral("ok")).toBool(), dump(sun).constData());
    QCOMPARE(sun.value(QStringLiteral("elevation")).toDouble(), 60.0);
    QCOMPARE(sun.value(QStringLiteral("ground")).toString(), QStringLiteral("auto"));
    QVERIFY(state.project()->toJson().contains(QStringLiteral("sun")));
    QVERIFY(!call("set_sun", {{QStringLiteral("ground"), QStringLiteral("sideways")}}).value(QStringLiteral("ok")).toBool());
    QVERIFY(!call("set_sun", {}).value(QStringLiteral("ok")).toBool());
    QVERIFY(call("undo", {}).value(QStringLiteral("ok")).toBool());
    QCOMPARE(call("get_sun", {}).value(QStringLiteral("enabled")).toBool(), false);
    QVERIFY(call("redo", {}).value(QStringLiteral("ok")).toBool());
    QCOMPARE(call("get_sun", {}).value(QStringLiteral("enabled")).toBool(), true);
    // Shadow switches ride on set_model3d_options.
    QVERIFY(call("set_model3d_options", {{QStringLiteral("clip"), other}, {QStringLiteral("castShadow"), false}})
                .value(QStringLiteral("ok")).toBool());
    loc = state.mcp()->locateClip(other);
    QCOMPARE(state.clipAt(loc.first, loc.second).value(QStringLiteral("castShadow")).toBool(), false);
    QCOMPARE(state.clipAt(loc.first, loc.second).value(QStringLiteral("receiveShadow")).toBool(), true);

    // Scene objects: added at real size, moved, hidden, listed, removed; each one undo step.
    const QJsonObject added = call("add_model3d_object", {{QStringLiteral("clip"), host}, {QStringLiteral("path"), cube},
                                                          {QStringLiteral("x"), 300.0}, {QStringLiteral("name"), QStringLiteral("Box")}});
    QVERIFY2(added.value(QStringLiteral("ok")).toBool(), dump(added).constData());
    QCOMPARE(added.value(QStringLiteral("index")).toInt(), 0);
    QVERIFY(!call("add_model3d_object", {{QStringLiteral("clip"), host}, {QStringLiteral("path"), QStringLiteral("/no/such.glb")}})
                 .value(QStringLiteral("ok")).toBool());
    const QJsonObject moved = call("set_model3d_object", {{QStringLiteral("clip"), host}, {QStringLiteral("object"), 0},
                                                          {QStringLiteral("z"), 250.0}, {QStringLiteral("rotationY"), 45.0},
                                                          {QStringLiteral("hidden"), true}});
    QVERIFY2(moved.value(QStringLiteral("ok")).toBool(), dump(moved).constData());
    QJsonArray objects = call("list_model3d_objects", {{QStringLiteral("clip"), host}}).value(QStringLiteral("objects")).toArray();
    QCOMPARE(objects.size(), 1);
    QJsonObject box = objects.at(0).toObject();
    QCOMPARE(box.value(QStringLiteral("name")).toString(), QStringLiteral("Box"));
    QCOMPARE(box.value(QStringLiteral("x")).toDouble(), 300.0);
    QCOMPARE(box.value(QStringLiteral("z")).toDouble(), 250.0);
    QCOMPARE(box.value(QStringLiteral("rotationY")).toDouble(), 45.0);
    QVERIFY(box.value(QStringLiteral("hidden")).toBool());
    QVERIFY(call("undo", {}).value(QStringLiteral("ok")).toBool());
    box = call("list_model3d_objects", {{QStringLiteral("clip"), host}}).value(QStringLiteral("objects")).toArray().at(0).toObject();
    QCOMPARE(box.value(QStringLiteral("z")).toDouble(), 0.0);
    QVERIFY(!box.value(QStringLiteral("hidden")).toBool());
    // Saved with the project and read back.
    {
        const drift::Project loaded = drift::Project::fromJson(state.project()->toJson());
        bool found = false;
        for (const drift::Track &track : loaded.tracks()) {
            for (const drift::Clip &clip : track.clips) {
                if (clip.id == host) {
                    QCOMPARE(clip.model3d.objects.size(), 1);
                    QCOMPARE(clip.model3d.objects.first().x, 300.0);
                    found = true;
                }
            }
        }
        QVERIFY(found);
    }

    // Merging the other model clip in: it becomes a second object and its clip is gone.
    const QJsonObject merged = call("merge_model3d_clips", {{QStringLiteral("clip"), host},
                                                            {QStringLiteral("clips"), QJsonArray{other}}});
    QVERIFY2(merged.value(QStringLiteral("ok")).toBool(), dump(merged).constData());
    QCOMPARE(merged.value(QStringLiteral("merged")).toInt(), 1);
    QCOMPARE(state.mcp()->locateClip(other).first, -1);
    objects = call("list_model3d_objects", {{QStringLiteral("clip"), host}}).value(QStringLiteral("objects")).toArray();
    QCOMPARE(objects.size(), 2);
    QVERIFY(call("undo", {}).value(QStringLiteral("ok")).toBool());
    QVERIFY(state.mcp()->locateClip(other).first >= 0);
    QCOMPARE(call("list_model3d_objects", {{QStringLiteral("clip"), host}}).value(QStringLiteral("objects")).toArray().size(), 1);
    QVERIFY(!call("merge_model3d_clips", {{QStringLiteral("clip"), host}, {QStringLiteral("clips"), QJsonArray{host}}})
                 .value(QStringLiteral("ok")).toBool());
    QVERIFY(call("remove_model3d_object", {{QStringLiteral("clip"), host}, {QStringLiteral("object"), 0}})
                .value(QStringLiteral("ok")).toBool());
    QVERIFY(!call("remove_model3d_object", {{QStringLiteral("clip"), host}, {QStringLiteral("object"), 0}})
                 .value(QStringLiteral("ok")).toBool());

    // A 360° sky: images and video only.
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString pano = dir.filePath(QStringLiteral("pano.png"));
    QImage image(64, 32, QImage::Format_RGB32);
    image.fill(Qt::blue);
    QVERIFY(image.save(pano));
    QVERIFY(call("import_media", {{QStringLiteral("paths"), QJsonArray{pano}}}).value(QStringLiteral("ok")).toBool());
    QString asset;
    for (const QJsonValue &row : call("list_assets", {}).value(QStringLiteral("assets")).toArray()) {
        if (row.toObject().value(QStringLiteral("path")).toString().endsWith(QLatin1String("pano.png"))
            || row.toObject().value(QStringLiteral("name")).toString().startsWith(QLatin1String("pano")))
            asset = row.toObject().value(QStringLiteral("id")).toString();
    }
    QVERIFY(!asset.isEmpty());
    const QJsonObject placed = call("place_clip", {{QStringLiteral("asset"), asset}, {QStringLiteral("at"), 0.0}});
    QVERIFY2(placed.value(QStringLiteral("ok")).toBool(), dump(placed).constData());
    const QString sky = placed.value(QStringLiteral("id")).toString();
    QVERIFY2(call("set_sky", {{QStringLiteral("clip"), sky}, {QStringLiteral("enabled"), true}}).value(QStringLiteral("ok")).toBool(),
             "set_sky");
    loc = state.mcp()->locateClip(sky);
    QVERIFY(state.clipAt(loc.first, loc.second).value(QStringLiteral("sky")).toBool());
    QVERIFY(!call("set_sky", {{QStringLiteral("clip"), host}, {QStringLiteral("enabled"), true}}).value(QStringLiteral("ok")).toBool());

    // Camera follow: the camera's eye moves with the clip it follows.
    const QJsonObject camera = call("add_camera", {});
    QVERIFY2(camera.value(QStringLiteral("ok")).toBool(), dump(camera).constData());
    loc = state.mcp()->locateClip(host);
    const double x0 = state.propertyValueAt(loc.first, loc.second, QStringLiteral("x"), 0.0, 0.0);
    state.setClipKeyframe(loc.first, loc.second, QStringLiteral("x"), 0.0, x0);
    state.setClipKeyframe(loc.first, loc.second, QStringLiteral("x"), 2.0, x0 + 400.0);
    const QJsonArray eyeBefore = call("get_camera_state", {{QStringLiteral("at"), 1.0}}).value(QStringLiteral("eye")).toArray();
    const QJsonObject follow = call("camera_follow", {{QStringLiteral("target"), host}});
    QVERIFY2(follow.value(QStringLiteral("ok")).toBool(), dump(follow).constData());
    const QJsonObject after = call("get_camera_state", {{QStringLiteral("at"), 1.0}});
    const QJsonArray eyeAfter = after.value(QStringLiteral("eye")).toArray();
    QVERIFY(after.contains(QStringLiteral("follow")));
    // Half-way through the move the car has gone 200 px; the camera clip starts at 0.
    QVERIFY2(std::abs(eyeAfter.at(0).toDouble() - eyeBefore.at(0).toDouble() - 200.0) < 1.0,
             qPrintable(QStringLiteral("%1 -> %2").arg(eyeBefore.at(0).toDouble()).arg(eyeAfter.at(0).toDouble())));
    QVERIFY(!call("camera_follow", {{QStringLiteral("target"), QStringLiteral("nope")}}).value(QStringLiteral("ok")).toBool());
    QVERIFY(call("camera_follow", {{QStringLiteral("target"), QString()}}).value(QStringLiteral("ok")).toBool());
    QVERIFY(!call("get_camera_state", {{QStringLiteral("at"), 1.0}}).contains(QStringLiteral("follow")));
}

// Dafin: a .gltf with its sidecars, or Sketchfab's zip of one, lands in Media and on the timeline
// as the single .glb it packs into (GltfPackage.h), under app data.
void McpTest::gltfPackagesImportAsOneGlb()
{
    QStandardPaths::setTestModeEnabled(true);
    const auto restore = qScopeGuard([] { QStandardPaths::setTestModeEnabled(false); });
    AssetLibrary library;
    AppController state(&library);
    drift::mcp::McpDispatcher dispatcher(&state);

    const QString gltf = QStringLiteral(DRIFT_TEST_DATA_DIR "/model/gltf/textured/scene.gltf");
    const QJsonObject imported = dispatcher.applyOne(QStringLiteral("import_media"),
                                                     {{QStringLiteral("paths"), QJsonArray{gltf}}});
    QVERIFY2(imported.value(QStringLiteral("ok")).toBool(), qPrintable(QJsonDocument(imported).toJson(QJsonDocument::Compact)));
    QCOMPARE(library.count(), 1);
    const QVariantMap asset = library.assetAt(0);
    QCOMPARE(asset.value(QStringLiteral("kind")).toString(), QStringLiteral("model3d"));
    const QString glb = asset.value(QStringLiteral("path")).toString();
    QVERIFY2(glb.endsWith(QStringLiteral("/scene.glb")), qPrintable(glb));
    QVERIFY(glb.startsWith(drift::gltf::convertedModelRoot()));

    const QString zip = QStringLiteral(DRIFT_TEST_DATA_DIR "/model/gltf/textured-sketchfab.zip");
    const QJsonObject added = dispatcher.applyOne(QStringLiteral("add_model3d"),
                                                  {{QStringLiteral("path"), zip}, {QStringLiteral("at"), 0.0}});
    QVERIFY2(added.value(QStringLiteral("ok")).toBool(), qPrintable(QJsonDocument(added).toJson(QJsonDocument::Compact)));
    const QString clipPath = added.value(QStringLiteral("model3d")).toObject().value(QStringLiteral("path")).toString();
    QVERIFY2(clipPath.endsWith(QStringLiteral("/textured-sketchfab.glb")), qPrintable(clipPath));
    QCOMPARE(added.value(QStringLiteral("vertexCount")).toInt(), 4);
    QVERIFY(!added.value(QStringLiteral("model3d")).toObject().value(QStringLiteral("isSplat")).toBool());

    // A package that cannot be packed says why instead of "not supported".
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString broken = dir.filePath(QStringLiteral("broken.gltf"));
    QFile file(broken);
    QVERIFY(file.open(QIODevice::WriteOnly));
    file.write(R"({"asset":{"version":"2.0"},"buffers":[{"uri":"../secret.bin","byteLength":4}]})");
    file.close();
    const QJsonObject refused = dispatcher.applyOne(QStringLiteral("add_model3d"), {{QStringLiteral("path"), broken}});
    QVERIFY(!refused.value(QStringLiteral("ok")).toBool());
    QVERIFY2(QJsonDocument(refused).toJson().contains("outside"), qPrintable(QJsonDocument(refused).toJson(QJsonDocument::Compact)));
}

void McpTest::model3dKeyframesAndOptions()
{
    AssetLibrary library;
    AppController state(&library);
    drift::mcp::McpDispatcher dispatcher(&state);

    const QString path = QStringLiteral(DRIFT_TEST_DATA_DIR "/cube.glb");
    const QJsonObject missing = dispatcher.applyOne(QStringLiteral("add_model3d"),
                                                    {{QStringLiteral("path"), QStringLiteral("/nope/none.glb")}});
    QVERIFY(!missing.value(QStringLiteral("ok")).toBool());

    const QJsonObject added = dispatcher.applyOne(QStringLiteral("add_model3d"),
                                                  {{QStringLiteral("path"), path}, {QStringLiteral("at"), 0.0},
                                                   {QStringLiteral("rotY"), 30.0}, {QStringLiteral("loop"), QStringLiteral("hold")},
                                                   {QStringLiteral("duration"), 4.0}});
    QVERIFY2(added.value(QStringLiteral("ok")).toBool(), qPrintable(QJsonDocument(added).toJson(QJsonDocument::Compact)));
    const QString id = added.value(QStringLiteral("id")).toString();
    const QPair<int, int> loc = state.mcp()->locateClip(id);
    const int track = loc.first;
    const int clip = loc.second;
    // A model is a 3D layer: the old rotY shorthand lands on the clip's own rotation, turned the
    // other way because the world's z points away from the viewer.
    QVariantMap model = state.clipAt(track, clip).value(QStringLiteral("model3d")).toMap();
    QCOMPARE(state.propertyValueAt(track, clip, QStringLiteral("rotationY"), 0.0, 0.0), -30.0);
    QVERIFY(state.clipAt(track, clip).value(QStringLiteral("layer3d")).toBool());
    QCOMPARE(model.value(QStringLiteral("loop")).toString(), QStringLiteral("hold"));
    QCOMPARE(state.clipAt(track, clip).value(QStringLiteral("duration")).toDouble(), 4.0);
    const auto boxSpan = [&]() {
        return std::max(state.propertyValueAt(track, clip, QStringLiteral("width"), 0.0, 0.0),
                        state.propertyValueAt(track, clip, QStringLiteral("height"), 0.0, 0.0));
    };
    // Its largest extent starts at half the canvas height.
    QCOMPARE(boxSpan(), state.projectFile()->projectHeight() * 0.5);

    QJsonObject r = dispatcher.applyOne(QStringLiteral("set_keyframe"),
                                        {{QStringLiteral("clip"), id}, {QStringLiteral("prop"), QStringLiteral("model3d.rotY")},
                                         {QStringLiteral("at"), 0.0}, {QStringLiteral("value"), 0.0}});
    QVERIFY2(r.value(QStringLiteral("ok")).toBool(), qPrintable(QJsonDocument(r).toJson(QJsonDocument::Compact)));
    r = dispatcher.applyOne(QStringLiteral("set_keyframe"),
                            {{QStringLiteral("clip"), id}, {QStringLiteral("prop"), QStringLiteral("model3d.rotY")},
                             {QStringLiteral("at"), 2.0}, {QStringLiteral("value"), 180.0}});
    QVERIFY(r.value(QStringLiteral("ok")).toBool());
    // The legacy key keyframes the clip's rotationY.
    QCOMPARE(state.propertyValueAt(track, clip, QStringLiteral("rotationY"), 1.0, 0.0), -90.0);
    QVERIFY(state.clipAnimatedProperties(track, clip).contains(QStringLiteral("rotationY")));
    // And the light keys still live on the model.
    r = dispatcher.applyOne(QStringLiteral("set_keyframe"),
                            {{QStringLiteral("clip"), id}, {QStringLiteral("prop"), QStringLiteral("model3d.light1_x")},
                             {QStringLiteral("at"), 0.0}, {QStringLiteral("value"), 0.25}});
    QVERIFY2(r.value(QStringLiteral("ok")).toBool(), qPrintable(QJsonDocument(r).toJson(QJsonDocument::Compact)));
    QVERIFY(state.clipAnimatedProperties(track, clip).contains(QStringLiteral("model3d.light1_x")));
    QCOMPARE(state.keyframePropertyLabel(track, clip, QStringLiteral("model3d.light1_x")), QStringLiteral("Light 1 left / right"));

    const QJsonObject nope = dispatcher.applyOne(QStringLiteral("set_keyframe"),
                                                 {{QStringLiteral("clip"), id}, {QStringLiteral("prop"), QStringLiteral("model3d.nope")},
                                                  {QStringLiteral("at"), 0.0}, {QStringLiteral("value"), 1.0}});
    QVERIFY(!nope.value(QStringLiteral("ok")).toBool());
    QCOMPARE(nope.value(QStringLiteral("error")).toString(), QStringLiteral("bad_args"));

    // Options: the schema bounds depth before the clamp ever sees it.
    r = dispatcher.applyOne(QStringLiteral("set_model3d_options"),
                            {{QStringLiteral("clip"), id}, {QStringLiteral("depth"), 3.0}});
    QVERIFY(!r.value(QStringLiteral("ok")).toBool());
    QCOMPARE(r.value(QStringLiteral("error")).toString(), QStringLiteral("bad_args"));
    // The scale shorthand resizes the box about its centre, and the animation index clamps on a
    // static file.
    const double centreX = state.propertyValueAt(track, clip, QStringLiteral("x"), 0.0, 0.0)
                           + state.propertyValueAt(track, clip, QStringLiteral("width"), 0.0, 0.0) / 2.0;
    r = dispatcher.applyOne(QStringLiteral("set_model3d_options"),
                            {{QStringLiteral("clip"), id}, {QStringLiteral("scale"), 0.8}, {QStringLiteral("animation"), 5}});
    QVERIFY2(r.value(QStringLiteral("ok")).toBool(), qPrintable(QJsonDocument(r).toJson(QJsonDocument::Compact)));
    QCOMPARE(boxSpan(), state.projectFile()->projectHeight() * 0.8);
    QCOMPARE(state.propertyValueAt(track, clip, QStringLiteral("x"), 0.0, 0.0)
                 + state.propertyValueAt(track, clip, QStringLiteral("width"), 0.0, 0.0) / 2.0,
             centreX);
    model = state.clipAt(track, clip).value(QStringLiteral("model3d")).toMap();
    QCOMPARE(model.value(QStringLiteral("animation")).toInt(), 0);
    // modelScale / modelScaleZ are plain options too, default 1, and clamp.
    QCOMPARE(model.value(QStringLiteral("modelScale")).toDouble(), 1.0);
    QCOMPARE(model.value(QStringLiteral("modelScaleZ")).toDouble(), 1.0);
    r = dispatcher.applyOne(QStringLiteral("set_model3d_options"),
                            {{QStringLiteral("clip"), id}, {QStringLiteral("modelScale"), 2.0},
                             {QStringLiteral("modelScaleZ"), 0.5}});
    QVERIFY2(r.value(QStringLiteral("ok")).toBool(), qPrintable(QJsonDocument(r).toJson(QJsonDocument::Compact)));
    model = state.clipAt(track, clip).value(QStringLiteral("model3d")).toMap();
    QCOMPARE(model.value(QStringLiteral("modelScale")).toDouble(), 2.0);
    QCOMPARE(model.value(QStringLiteral("modelScaleZ")).toDouble(), 0.5);
    state.undo();
    // depth clamps to the old 0..1 and becomes the eye distance.
    QCOMPARE(state.setModel3dOptions(track, clip, {{QStringLiteral("depth"), 3.0}}), QString());
    QCOMPARE(state.propertyValueAt(track, clip, QStringLiteral("perspective"), 0.0, 0.0),
             state.projectFile()->projectHeight() / 2.0);
    QVERIFY(!state.setModel3dOptions(track, clip, {{QStringLiteral("nope"), 1.0}}).isEmpty());
    state.undo();
    state.undo();
    QCOMPARE(boxSpan(), state.projectFile()->projectHeight() * 0.5);

    // The canvas grips size and spin a model like any clip.
    state.previewSetClipRect(track, clip, 10.0, 20.0, 300.0, 200.0);
    state.previewSetClipRotation(track, clip, 45.0);
    state.commitPreviewDrag();
    QCOMPARE(state.propertyValueAt(track, clip, QStringLiteral("rotation"), 0.0, 0.0), 45.0);
    QCOMPARE(state.propertyValueAt(track, clip, QStringLiteral("width"), 0.0, 0.0), 300.0);
    QCOMPARE(state.propertyValueAt(track, clip, QStringLiteral("height"), 0.0, 0.0), 200.0);
    QCOMPARE(state.propertyValueAt(track, clip, QStringLiteral("x"), 0.0, 0.0), 10.0);

    // The overlay box is the clip's rect, as for any 3D layer.
    bool found = false;
    for (const QVariant &entry : state.preview()->clipsAtPlayhead()) {
        const QVariantMap m = entry.toMap();
        if (m.value(QStringLiteral("track")).toInt() != track || m.value(QStringLiteral("clip")).toInt() != clip)
            continue;
        found = true;
        QCOMPARE(m.value(QStringLiteral("width")).toDouble(), 300.0);
        QVERIFY(m.value(QStringLiteral("layer3d")).toBool());
    }
    QVERIFY(found);
}

void McpTest::sceneCameraTools()
{
    AssetLibrary library;
    AppController state(&library);
    state.addTextClip(QStringLiteral("Subject"), 0.0);
    const QString subject = state.mcp()->compactClip(state.selectedTrack(), state.selectedClip()).value(QStringLiteral("id")).toString();
    drift::mcp::McpDispatcher dispatcher(&state);
    auto call = [&](const char *tool, const QJsonObject &args) {
        return dispatcher.applyOne(QString::fromLatin1(tool), args);
    };

    for (const char *tool : {"reset_camera", "camera_move", "camera_look_at"}) {
        QJsonObject args{{QStringLiteral("target"), QJsonObject{{QStringLiteral("x"), 1}, {QStringLiteral("y"), 1}}},
                         {QStringLiteral("move"), QStringLiteral("pan_left")},
                         {QStringLiteral("start"), 0.5}, {QStringLiteral("end"), 1.5}};
        const QJsonObject r = call(tool, args);
        QVERIFY(!r.value(QStringLiteral("ok")).toBool());
        QCOMPARE(r.value(QStringLiteral("error")).toString(), QStringLiteral("not_found"));
    }
    QVERIFY(!call("get_camera_state", {}).value(QStringLiteral("active")).toBool());

    const QJsonObject added = call("add_camera", {});
    QVERIFY2(added.value(QStringLiteral("ok")).toBool(), qPrintable(QJsonDocument(added).toJson(QJsonDocument::Compact)));
    const QString camera = added.value(QStringLiteral("clip")).toString();

    QJsonObject cs = call("get_camera_state", {{QStringLiteral("at"), 0.5}});
    QVERIFY(cs.value(QStringLiteral("active")).toBool());
    QCOMPARE(cs.value(QStringLiteral("clip")).toString(), camera);
    QCOMPARE(cs.value(QStringLiteral("rotationY")).toDouble(), 0.0);
    QCOMPARE(cs.value(QStringLiteral("eye")).toArray().size(), 3);
    // The eye is in the 3D world: in front of the canvas centre, z away from the viewer.
    QCOMPARE(cs.value(QStringLiteral("eye")).toArray().at(2).toDouble(), -cs.value(QStringLiteral("zoom")).toDouble());
    const double halfWidth = state.project()->width() / 2.0;
    const double halfHeight = state.project()->height() / 2.0;
    QCOMPARE(cs.value(QStringLiteral("eye")).toArray().at(0).toDouble(), halfWidth);
    QCOMPARE(cs.value(QStringLiteral("eye")).toArray().at(1).toDouble(), halfHeight);
    // The same value in the other lens units: the default is a 50 mm lens.
    QVERIFY(qAbs(cs.value(QStringLiteral("focalLength")).toDouble() - 50.0) < 1e-6);
    QVERIFY(qAbs(cs.value(QStringLiteral("fov")).toDouble() - 26.99) < 0.01);
    QVERIFY(!cs.value(QStringLiteral("aimAtTarget")).toBool());

    // Off-centre point to the right and above: yaws right (positive), pitches up (positive), no roll.
    QJsonObject look = call("camera_look_at", {{QStringLiteral("target"), QJsonObject{{QStringLiteral("x"), halfWidth + 400}, {QStringLiteral("y"), halfHeight - 200}}}});
    QVERIFY2(look.value(QStringLiteral("ok")).toBool(), qPrintable(QJsonDocument(look).toJson(QJsonDocument::Compact)));
    cs = call("get_camera_state", {{QStringLiteral("at"), 0.0}});
    QVERIFY(cs.value(QStringLiteral("rotationY")).toDouble() > 1.0);
    QVERIFY(cs.value(QStringLiteral("rotationX")).toDouble() > 1.0);
    QCOMPARE(cs.value(QStringLiteral("rotation")).toDouble(), 0.0);
    QVERIFY(qAbs(cs.value(QStringLiteral("eye")).toArray().at(0).toDouble() - halfWidth) < 0.1);
    // A clip as target works and a camera cannot look at itself.
    QVERIFY(call("camera_look_at", {{QStringLiteral("target"), subject}}).value(QStringLiteral("ok")).toBool());
    QVERIFY(!call("camera_look_at", {{QStringLiteral("target"), camera}}).value(QStringLiteral("ok")).toBool());
    QVERIFY(!call("camera_look_at", {{QStringLiteral("target"), QJsonObject{{QStringLiteral("x"), 1}}}}).value(QStringLiteral("ok")).toBool());
    QVERIFY(!call("camera_look_at", {}).value(QStringLiteral("ok")).toBool());

    // Locking on the target writes the point of interest and leaves the rotation offset at zero.
    QVERIFY(call("camera_look_at", {{QStringLiteral("target"), QJsonObject{{QStringLiteral("x"), halfWidth + 400}, {QStringLiteral("y"), halfHeight}}},
                                    {QStringLiteral("aimAtTarget"), true}}).value(QStringLiteral("ok")).toBool());
    cs = call("get_camera_state", {{QStringLiteral("at"), 0.0}});
    QVERIFY(cs.value(QStringLiteral("aimAtTarget")).toBool());
    QCOMPARE(cs.value(QStringLiteral("poi")).toArray().at(0).toDouble(), halfWidth + 400);
    QCOMPARE(cs.value(QStringLiteral("rotationY")).toDouble(), 0.0);

    // reset clears it, the zoom and the aim included.
    QVERIFY(call("reset_camera", {}).value(QStringLiteral("ok")).toBool());
    cs = call("get_camera_state", {});
    QCOMPARE(cs.value(QStringLiteral("rotationY")).toDouble(), 0.0);
    QCOMPARE(cs.value(QStringLiteral("x")).toDouble(), halfWidth);
    QVERIFY(!cs.value(QStringLiteral("aimAtTarget")).toBool());
    const double restZ = cs.value(QStringLiteral("z")).toDouble();

    // A move writes two keys; the middle sits between them; it is one undo step.
    const QJsonObject move = call("camera_move", {{QStringLiteral("move"), QStringLiteral("dolly_in")},
                                                  {QStringLiteral("start"), 0.0}, {QStringLiteral("end"), 2.0},
                                                  {QStringLiteral("amount"), 400}, {QStringLiteral("easing"), QStringLiteral("linear")}});
    QVERIFY2(move.value(QStringLiteral("ok")).toBool(), qPrintable(QJsonDocument(move).toJson(QJsonDocument::Compact)));
    const QJsonObject keys = call("list_keyframes", {{QStringLiteral("clip"), camera}, {QStringLiteral("prop"), QStringLiteral("z")}});
    QCOMPARE(keys.value(QStringLiteral("keys")).toArray().size(), 2);
    const double z0 = call("get_camera_state", {{QStringLiteral("at"), 0.0}}).value(QStringLiteral("z")).toDouble();
    const double zm = call("get_camera_state", {{QStringLiteral("at"), 1.0}}).value(QStringLiteral("z")).toDouble();
    const double z1 = call("get_camera_state", {{QStringLiteral("at"), 2.0}}).value(QStringLiteral("z")).toDouble();
    QCOMPARE(z0, restZ);
    QVERIFY(qAbs(z1 - (restZ + 400.0)) < 1e-6);
    QVERIFY(zm > z0 && zm < z1);
    state.undo();
    QVERIFY(call("list_keyframes", {{QStringLiteral("clip"), camera}, {QStringLiteral("prop"), QStringLiteral("z")}}).value(QStringLiteral("keys")).toArray().isEmpty());
    state.redo();

    // A pan turns in place: the eye stays at the start's eye while rotationY moves.
    const double eyeX = call("get_camera_state", {{QStringLiteral("at"), 3.0}}).value(QStringLiteral("eye")).toArray().at(0).toDouble();
    QVERIFY(call("camera_move", {{QStringLiteral("move"), QStringLiteral("pan_right")}, {QStringLiteral("start"), 3.0}, {QStringLiteral("end"), 4.0}})
                .value(QStringLiteral("ok")).toBool());
    const QJsonObject panned = call("get_camera_state", {{QStringLiteral("at"), 4.0}});
    QVERIFY(panned.value(QStringLiteral("rotationY")).toDouble() > 1.0);
    QVERIFY(qAbs(panned.value(QStringLiteral("eye")).toArray().at(0).toDouble() - eyeX) < 0.1);
    // Orbit around a point moves the eye.
    QVERIFY(call("camera_move", {{QStringLiteral("move"), QStringLiteral("orbit_right")}, {QStringLiteral("start"), 4.2}, {QStringLiteral("end"), 4.9}})
                .value(QStringLiteral("ok")).toBool());
    QVERIFY(call("get_camera_state", {{QStringLiteral("at"), 4.9}}).value(QStringLiteral("eye")).toArray().at(0).toDouble() > halfWidth + 100.0);

    // Bad arguments.
    QVERIFY(!call("camera_move", {{QStringLiteral("move"), QStringLiteral("zoom")}, {QStringLiteral("start"), 0}, {QStringLiteral("end"), 1}}).value(QStringLiteral("ok")).toBool());
    QCOMPARE(call("camera_move", {{QStringLiteral("move"), QStringLiteral("crane_up")}, {QStringLiteral("start"), 2}, {QStringLiteral("end"), 1}}).value(QStringLiteral("error")).toString(), QStringLiteral("bad_args"));
    QCOMPARE(call("camera_move", {{QStringLiteral("move"), QStringLiteral("crane_up")}, {QStringLiteral("start"), 0}, {QStringLiteral("end"), 1}, {QStringLiteral("amount"), -5}}).value(QStringLiteral("error")).toString(), QStringLiteral("bad_args"));
    QCOMPARE(call("camera_move", {{QStringLiteral("move"), QStringLiteral("crane_up")}, {QStringLiteral("start"), 0}, {QStringLiteral("end"), 9999}}).value(QStringLiteral("error")).toString(), QStringLiteral("bad_args"));
    QVERIFY(!call("camera_move", {{QStringLiteral("move"), QStringLiteral("crane_up")}, {QStringLiteral("start"), 0}}).value(QStringLiteral("ok")).toBool());
    QVERIFY(!call("camera_move", {{QStringLiteral("move"), QStringLiteral("crane_up")}, {QStringLiteral("start"), 0}, {QStringLiteral("end"), 1}, {QStringLiteral("easing"), QStringLiteral("bounce")}}).value(QStringLiteral("ok")).toBool());
    QVERIFY(!call("get_camera_state", {{QStringLiteral("clip"), subject}}).value(QStringLiteral("ok")).toBool());
}

void McpTest::lottieBatchUndoesAsOneStep()
{
    AssetLibrary library;
    AppController state(&library);
    if (!state.vectorSupportAvailable())
        QSKIP("built without Skia");
    drift::mcp::McpDispatcher dispatcher(&state);
    const QJsonObject added = dispatcher.applyOne(QStringLiteral("add_lottie"),
                                                  {{QStringLiteral("json"), lottieFixture()}, {QStringLiteral("at"), 0.0}});
    QVERIFY(added.value(QStringLiteral("ok")).toBool());
    const QString id = added.value(QStringLiteral("id")).toString();
    const QPair<int, int> loc = state.mcp()->locateClip(id);

    const QJsonObject batch = dispatcher.apply(QJsonObject{
        {QStringLiteral("ops"),
         QJsonArray{
             QJsonObject{{QStringLiteral("tool"), QStringLiteral("set_lottie_slot")},
                         {QStringLiteral("args"), QJsonObject{{QStringLiteral("clip"), id}, {QStringLiteral("name"), QStringLiteral("accent")},
                                                              {QStringLiteral("value"), QStringLiteral("#00ff00")}}}},
             QJsonObject{{QStringLiteral("tool"), QStringLiteral("set_lottie_options")},
                         {QStringLiteral("args"), QJsonObject{{QStringLiteral("clip"), id}, {QStringLiteral("loop"), QStringLiteral("pingpong")}}}},
         }},
    });
    QVERIFY2(batch.value(QStringLiteral("ok")).toBool(), qPrintable(QJsonDocument(batch).toJson(QJsonDocument::Compact)));
    QVariantMap vector = state.clipAt(loc.first, loc.second).value(QStringLiteral("vector")).toMap();
    QCOMPARE(vector.value(QStringLiteral("loop")).toString(), QStringLiteral("pingpong"));
    QCOMPARE(vector.value(QStringLiteral("slots")).toMap().size(), 1);

    state.undo();
    vector = state.clipAt(loc.first, loc.second).value(QStringLiteral("vector")).toMap();
    QCOMPARE(vector.value(QStringLiteral("loop")).toString(), QStringLiteral("hold"));
    QVERIFY(vector.value(QStringLiteral("slots")).toMap().isEmpty());
}

// The style schema now spells out every key setTextStyle accepts, so an animation patch is
// applied rather than listed under ignored.
void McpTest::setTextStyleAcceptsAnimation()
{
    AssetLibrary library;
    AppController state(&library);
    state.addTextClip(QStringLiteral("Hello"), 0.0);
    const int track = state.selectedTrack();
    const int clip = state.selectedClip();
    const QString id = state.mcp()->compactClip(track, clip).value(QStringLiteral("id")).toString();
    drift::mcp::McpDispatcher dispatcher(&state);
    const QJsonObject r = dispatcher.applyOne(
        QStringLiteral("set_text"),
        {{QStringLiteral("clip"), id},
         {QStringLiteral("style"), QJsonObject{
             {QStringLiteral("animIn"), QJsonObject{{QStringLiteral("kind"), QStringLiteral("slideUp")}, {QStringLiteral("duration"), 0.8},
                                                     {QStringLiteral("unit"), QStringLiteral("word")}}},
             {QStringLiteral("outlineEnabled"), true},
             {QStringLiteral("outlineWidth"), 3.0},
             {QStringLiteral("fillKind"), QStringLiteral("linearGradient")},
             {QStringLiteral("colorSecondary"), QStringLiteral("#0000ff")},
             {QStringLiteral("pathBend"), 25.0},
             {QStringLiteral("accent"), QJsonObject{{QStringLiteral("rule"), QStringLiteral("everyNth")}, {QStringLiteral("n"), 3}}}}}});
    QVERIFY2(r.value(QStringLiteral("ok")).toBool(), qPrintable(QJsonDocument(r).toJson(QJsonDocument::Compact)));
    QVERIFY2(!r.contains(QStringLiteral("ignored")), qPrintable(QJsonDocument(r).toJson(QJsonDocument::Compact)));
    const QVariantMap style = state.clipAt(track, clip).value(QStringLiteral("textStyle")).toMap();
    QCOMPARE(style.value(QStringLiteral("animIn")).toMap().value(QStringLiteral("kind")).toString(), QStringLiteral("slideUp"));
    QCOMPARE(style.value(QStringLiteral("animIn")).toMap().value(QStringLiteral("unit")).toString(), QStringLiteral("word"));
    QCOMPARE(style.value(QStringLiteral("outlineWidth")).toDouble(), 3.0);
    QCOMPARE(style.value(QStringLiteral("accent")).toMap().value(QStringLiteral("rule")).toString(), QStringLiteral("everyNth"));
    QCOMPARE(style.value(QStringLiteral("fillKind")).toString(), QStringLiteral("linearGradient"));
    QCOMPARE(style.value(QStringLiteral("colorSecondary")).toString(), QStringLiteral("#ff0000ff"));
    QCOMPARE(style.value(QStringLiteral("pathBend")).toDouble(), 25.0);
}

void McpTest::textKeyframesThroughSetKeyframe()
{
    AssetLibrary library;
    AppController state(&library);
    state.addTextClip(QStringLiteral("Grow"), 0.0);
    const int track = state.selectedTrack();
    const int clip = state.selectedClip();
    const QString id = state.mcp()->compactClip(track, clip).value(QStringLiteral("id")).toString();
    drift::mcp::McpDispatcher dispatcher(&state);

    QJsonObject r = dispatcher.applyOne(QStringLiteral("set_keyframe"),
                                        {{QStringLiteral("clip"), id}, {QStringLiteral("prop"), QStringLiteral("text.pixelSize")},
                                         {QStringLiteral("at"), 0.0}, {QStringLiteral("value"), 30.0}});
    QVERIFY2(r.value(QStringLiteral("ok")).toBool(), qPrintable(QJsonDocument(r).toJson(QJsonDocument::Compact)));
    r = dispatcher.applyOne(QStringLiteral("set_keyframe"),
                            {{QStringLiteral("clip"), id}, {QStringLiteral("prop"), QStringLiteral("text.pixelSize")},
                             {QStringLiteral("at"), 2.0}, {QStringLiteral("value"), 90.0}});
    QVERIFY(r.value(QStringLiteral("ok")).toBool());
    // camelCase survives normalisation: the key lands on the style, not on "text.pixelsize".
    const QJsonObject listed = dispatcher.applyOne(QStringLiteral("list_keyframes"),
                                                   {{QStringLiteral("clip"), id}, {QStringLiteral("prop"), QStringLiteral("text.pixelSize")}});
    QVERIFY(listed.value(QStringLiteral("ok")).toBool());
    QCOMPARE(listed.value(QStringLiteral("keys")).toArray().size(), 2);
    QCOMPARE(state.propertyValueAt(track, clip, QStringLiteral("text.pixelSize"), 1.0, 0.0), 60.0);
    QVERIFY(state.clipAnimatedProperties(track, clip).contains(QStringLiteral("text.pixelSize")));

    const QVariantMap style = state.clipAt(track, clip).value(QStringLiteral("textStyle")).toMap();
    QCOMPARE(style.value(QStringLiteral("keyframes")).toMap().value(QStringLiteral("pixelSize")).toMap()
                 .value(QStringLiteral("points")).toList().size(), 2);
    // The static scalar mirrors the last key written, so a detail row still reads sensibly.
    QCOMPARE(style.value(QStringLiteral("pixelSize")).toInt(), 90);

    // An unknown text key mints no track and is reported, not swallowed.
    const QJsonObject nope = dispatcher.applyOne(QStringLiteral("set_keyframe"),
                                                 {{QStringLiteral("clip"), id}, {QStringLiteral("prop"), QStringLiteral("text.nope")},
                                                  {QStringLiteral("at"), 0.0}, {QStringLiteral("value"), 1.0}});
    QVERIFY(!nope.value(QStringLiteral("ok")).toBool());
    QCOMPARE(nope.value(QStringLiteral("error")).toString(), QStringLiteral("bad_args"));
    QVERIFY(!state.clipAnimatedProperties(track, clip).contains(QStringLiteral("text.nope")));
    QCOMPARE(state.clipAt(track, clip).value(QStringLiteral("textStyle")).toMap()
                 .value(QStringLiteral("keyframes")).toMap().size(), 1);

    // Colour fan-out.
    state.setClipColorKeyframe(track, clip, QStringLiteral("text.color"), 1.0, QColor(0, 128, 255));
    QCOMPARE(state.propertyValueAt(track, clip, QStringLiteral("text.color.b"), 1.0, 0.0), 1.0);
    // The legacy colour key lands on the fill layer's canonical track.
    QVERIFY(state.clipAnimatedProperties(track, clip).contains(QStringLiteral("text.layer.fill.color.r")));
    QCOMPARE(state.propertyValueAt(track, clip, QStringLiteral("text.layer.fill.color.b"), 1.0, 0.0), 1.0);
}

void McpTest::importMediaTakesLottieBundles()
{
    QStandardPaths::setTestModeEnabled(true);
    const auto restore = qScopeGuard([] { QStandardPaths::setTestModeEnabled(false); });
    AssetLibrary library;
    AppController state(&library);
    if (!state.vectorSupportAvailable())
        QSKIP("built without Skia");
    drift::mcp::McpDispatcher dispatcher(&state);

    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString bundle = dir.filePath("slide.lottie");
    QVERIFY(writeStoredZip(bundle, {
        {QStringLiteral("manifest.json"), "{\"animations\":[{\"id\":\"slide\"}]}"},
        {QStringLiteral("animations/slide.json"), lottieFixture().toUtf8()},
    }));
    const QJsonObject imported = dispatcher.applyOne(QStringLiteral("import_media"),
                                                     {{QStringLiteral("paths"), QJsonArray{bundle}}});
    QVERIFY2(imported.value(QStringLiteral("ok")).toBool(), qPrintable(QJsonDocument(imported).toJson(QJsonDocument::Compact)));
    QVERIFY(!imported.contains(QStringLiteral("missing")));

    const QJsonObject assets = dispatcher.applyOne(QStringLiteral("list_assets"), {});
    const QJsonArray rows = assets.value(QStringLiteral("assets")).toArray();
    QCOMPARE(rows.size(), 1);
    const QJsonObject asset = rows.at(0).toObject();
    QCOMPARE(asset.value(QStringLiteral("kind")).toString(), QStringLiteral("vector"));
    QCOMPARE(asset.value(QStringLiteral("name")).toString(), QStringLiteral("Slide"));

    // The bin asset places as a vector clip that runs the animation's own length.
    const QJsonObject placed = dispatcher.applyOne(QStringLiteral("place_clip"),
                                                   {{QStringLiteral("asset"), asset.value(QStringLiteral("id")).toString()}, {QStringLiteral("at"), 0.0}});
    QVERIFY2(placed.value(QStringLiteral("ok")).toBool(), qPrintable(QJsonDocument(placed).toJson(QJsonDocument::Compact)));
    const QPair<int, int> loc = state.mcp()->locateClip(placed.value(QStringLiteral("id")).toString());
    const QVariantMap clip = state.clipAt(loc.first, loc.second);
    QCOMPARE(clip.value(QStringLiteral("kind")).toString(), QStringLiteral("vector"));
    QCOMPARE(clip.value(QStringLiteral("duration")).toDouble(), 2.0);
    QVERIFY(!clip.value(QStringLiteral("vector")).toMap().value(QStringLiteral("inline")).toBool());
    QCOMPARE(clip.value(QStringLiteral("vector")).toMap().value(QStringLiteral("width")).toInt(), 200);
}

void McpTest::historyEntriesHaveHashes()
{
    AssetLibrary library;
    AppController state(&library);
    drift::mcp::McpDispatcher dispatcher(&state);

    const QJsonObject empty = dispatcher.applyOne(QStringLiteral("list_history"), {});
    QCOMPARE(empty.value(QStringLiteral("entries")).toArray().size(), 1);
    QCOMPARE(empty.value(QStringLiteral("current")).toInt(), 0);
    QCOMPARE(empty.value(QStringLiteral("hash")).toString().size(), 64);

    QVERIFY(dispatcher.applyOne(QStringLiteral("add_text"),
                                {{QStringLiteral("text"), QStringLiteral("A")},
                                 {QStringLiteral("at"), 0.0}})
                .value(QStringLiteral("ok"))
                .toBool());
    const QJsonObject hist = dispatcher.applyOne(QStringLiteral("list_history"), {});
    const QJsonArray entries = hist.value(QStringLiteral("entries")).toArray();
    QCOMPARE(entries.size(), 2);
    QVERIFY(entries.at(0).toObject().value(QStringLiteral("short")).toString()
            != entries.at(1).toObject().value(QStringLiteral("short")).toString());
    const QString undoHash = dispatcher.inspect({}).value(QStringLiteral("undo")).toObject()
                                 .value(QStringLiteral("hash")).toString();
    QCOMPARE(undoHash.size(), 12);
    QVERIFY(hist.value(QStringLiteral("hash")).toString().startsWith(undoHash));
}

void McpTest::undoToByHash()
{
    AssetLibrary library;
    AppController state(&library);
    drift::mcp::McpDispatcher dispatcher(&state);

    QVERIFY(dispatcher.applyOne(QStringLiteral("add_text"),
                                {{QStringLiteral("text"), QStringLiteral("A")},
                                 {QStringLiteral("at"), 0.0}})
                .value(QStringLiteral("ok"))
                .toBool());
    QVERIFY(dispatcher.applyOne(QStringLiteral("add_text"),
                                {{QStringLiteral("text"), QStringLiteral("B")},
                                 {QStringLiteral("at"), 0.0}})
                .value(QStringLiteral("ok"))
                .toBool());

    const QJsonObject history = dispatcher.applyOne(QStringLiteral("list_history"), {});
    const QJsonArray entries = history.value(QStringLiteral("entries")).toArray();
    QCOMPARE(entries.size(), 3);
    QCOMPARE(entries.at(1).toObject().value(QStringLiteral("index")).toInt(), 1);
    const QString prefix = entries.at(1).toObject().value(QStringLiteral("short")).toString();
    QCOMPARE(prefix.size(), 12);

    const QJsonObject jumped = dispatcher.applyOne(QStringLiteral("undo_to"),
                                                   {{QStringLiteral("hash"), prefix}});
    QVERIFY2(jumped.value(QStringLiteral("ok")).toBool(),
             qPrintable(QJsonDocument(jumped).toJson(QJsonDocument::Compact)));
    QCOMPARE(jumped.value(QStringLiteral("index")).toInt(), 1);
    QVERIFY(jumped.value(QStringLiteral("hash")).toString().startsWith(prefix));
    QCOMPARE(dispatcher.inspect({}).value(QStringLiteral("clips")).toInt(), 1);
}

void McpTest::snapshotFileHashMatchesHistory()
{
    QStandardPaths::setTestModeEnabled(true);
    const auto restore = qScopeGuard([] { QStandardPaths::setTestModeEnabled(false); });

    AssetLibrary library;
    AppController state(&library);
    drift::mcp::McpDispatcher dispatcher(&state);

    QVERIFY(dispatcher.applyOne(QStringLiteral("add_text"),
                                {{QStringLiteral("text"), QStringLiteral("Snap")},
                                 {QStringLiteral("at"), 0.0}})
                .value(QStringLiteral("ok"))
                .toBool());

    const QJsonObject history = dispatcher.applyOne(QStringLiteral("list_history"), {});
    const QString hash = history.value(QStringLiteral("hash")).toString();
    QVERIFY(hash.size() == 64);

    const QJsonObject snap = dispatcher.applyOne(QStringLiteral("take_snapshot"),
                                                 {{QStringLiteral("label"), QStringLiteral("keep")}});
    QVERIFY2(snap.value(QStringLiteral("ok")).toBool(),
             qPrintable(QJsonDocument(snap).toJson(QJsonDocument::Compact)));
    QCOMPARE(snap.value(QStringLiteral("hash")).toString(), hash);
    const QString path = snap.value(QStringLiteral("path")).toString();
    QVERIFY(QFile::exists(path));

    QFile file(path);
    QVERIFY(file.open(QIODevice::ReadOnly));
    const QByteArray json = file.readAll();
    QCOMPARE(QString::fromLatin1(QCryptographicHash::hash(json, QCryptographicHash::Sha256).toHex()),
             hash);

    const QJsonObject listed = dispatcher.applyOne(QStringLiteral("list_snapshots"), {});
    QVERIFY(listed.value(QStringLiteral("ok")).toBool());
    QVERIFY(listed.value(QStringLiteral("n")).toInt() >= 1);
}

void McpTest::linearHistoryDropsRedo()
{
    AssetLibrary library;
    AppController state(&library);
    drift::mcp::McpDispatcher dispatcher(&state);

    QVERIFY(dispatcher.applyOne(QStringLiteral("add_text"),
                                {{QStringLiteral("text"), QStringLiteral("A")},
                                 {QStringLiteral("at"), 0.0}})
                .value(QStringLiteral("ok"))
                .toBool());
    QVERIFY(dispatcher.applyOne(QStringLiteral("add_text"),
                                {{QStringLiteral("text"), QStringLiteral("B")},
                                 {QStringLiteral("at"), 0.0}})
                .value(QStringLiteral("ok"))
                .toBool());

    const QJsonObject before = dispatcher.applyOne(QStringLiteral("list_history"), {});
    QCOMPARE(before.value(QStringLiteral("entries")).toArray().at(0).toObject()
                 .value(QStringLiteral("index")).toInt(), 2);
    const QString dropped = before.value(QStringLiteral("entries")).toArray().at(0).toObject()
                                .value(QStringLiteral("short")).toString();

    QVERIFY(dispatcher.applyOne(QStringLiteral("undo_to"), {{QStringLiteral("index"), 1}})
                .value(QStringLiteral("ok"))
                .toBool());
    QVERIFY(dispatcher.applyOne(QStringLiteral("add_text"),
                                {{QStringLiteral("text"), QStringLiteral("C")},
                                 {QStringLiteral("at"), 0.0}})
                .value(QStringLiteral("ok"))
                .toBool());

    const QJsonObject after = dispatcher.applyOne(QStringLiteral("list_history"), {});
    QCOMPARE(after.value(QStringLiteral("current")).toInt(), 2);
    QCOMPARE(after.value(QStringLiteral("entries")).toArray().size(), 3);
    QStringList hashes;
    for (const QJsonValue &v : after.value(QStringLiteral("entries")).toArray())
        hashes.append(v.toObject().value(QStringLiteral("short")).toString());
    QVERIFY(!hashes.contains(dropped));
    const QJsonObject missing = dispatcher.applyOne(QStringLiteral("undo_to"),
                                                    {{QStringLiteral("hash"), dropped}});
    QCOMPARE(missing.value(QStringLiteral("ok")).toBool(), false);
    QCOMPARE(missing.value(QStringLiteral("error")).toString(), QStringLiteral("not_found"));
}

namespace {

// The framing helpers take a FILE*, so a pipe is not needed: a temporary file seeded
// with the bytes a client would have written reads back identically.
std::FILE *stdioFixture(const QByteArray &input)
{
    std::FILE *f = std::tmpfile();
    if (!f)
        return nullptr;
    std::fwrite(input.constData(), 1, static_cast<size_t>(input.size()), f);
    std::rewind(f);
    return f;
}

QByteArray readAllFrom(std::FILE *f)
{
    std::rewind(f);
    QByteArray out;
    char buf[4096];
    size_t n = 0;
    while ((n = std::fread(buf, 1, sizeof(buf), f)) > 0)
        out.append(buf, static_cast<int>(n));
    return out;
}

} // namespace

// #135: Drift used to answer with LSP-style "Content-Length: N\r\n\r\n{...}". The MCP
// stdio transport is newline-delimited JSON, so the official SDK's reader choked on the
// header line and then stalled forever on a body with no trailing newline.
void McpTest::stdioFramingIsNewlineDelimited()
{
    std::FILE *out = std::tmpfile();
    QVERIFY(out);
    const auto close = qScopeGuard([out] { std::fclose(out); });

    drift::mcp::writeStdioMessage(
        out, QByteArray(R"({"jsonrpc":"2.0","id":1,"result":{"ok":true}})"));

    const QByteArray written = readAllFrom(out);
    QVERIFY(!written.contains("Content-Length"));
    QVERIFY(written.endsWith('\n'));
    QCOMPARE(written.count('\n'), 1);

    const QJsonObject parsed = QJsonDocument::fromJson(written.trimmed()).object();
    QCOMPARE(parsed.value(QStringLiteral("id")).toInt(), 1);
}

void McpTest::stdioWriteEscapesEmbeddedNewlines()
{
    std::FILE *out = std::tmpfile();
    QVERIFY(out);
    const auto close = qScopeGuard([out] { std::fclose(out); });

    const QJsonObject body{{QStringLiteral("text"), QStringLiteral("first\nsecond")}};
    drift::mcp::writeStdioMessage(out, QJsonDocument(body).toJson(QJsonDocument::Indented));

    const QByteArray written = readAllFrom(out);
    // Indented input, one line out: the message must not carry a raw newline.
    QCOMPARE(written.count('\n'), 1);
    QCOMPARE(QJsonDocument::fromJson(written).object().value(QStringLiteral("text")).toString(),
             QStringLiteral("first\nsecond"));
}

void McpTest::stdioReadsNewlineDelimited()
{
    const QByteArray first = R"({"jsonrpc":"2.0","id":1,"method":"initialize"})";
    const QByteArray second = R"({"jsonrpc":"2.0","method":"notifications/initialized"})";
    std::FILE *in = stdioFixture(first + "\n" + second + "\n");
    QVERIFY(in);
    const auto close = qScopeGuard([in] { std::fclose(in); });

    QCOMPARE(drift::mcp::readStdioMessage(in), first);
    QCOMPARE(drift::mcp::readStdioMessage(in), second);
    QVERIFY(drift::mcp::readStdioMessage(in).isEmpty());
}

// A UTF-8 BOM or a leading blank line used to knock the reader into header-block mode,
// where it waited for a blank line a newline-delimited client never sends.
void McpTest::stdioReadsCrlfBomAndBlankLines()
{
    const QByteArray message = R"({"jsonrpc":"2.0","id":7,"method":"tools/list"})";
    std::FILE *in = stdioFixture(QByteArray("\xEF\xBB\xBF") + "\r\n" + message + "\r\n");
    QVERIFY(in);
    const auto close = qScopeGuard([in] { std::fclose(in); });

    QCOMPARE(drift::mcp::readStdioMessage(in), message);
}

void McpTest::stdioReadsLegacyContentLength()
{
    const QByteArray message = R"({"jsonrpc":"2.0","id":2,"method":"tools/list"})";
    std::FILE *in = stdioFixture("Content-Length: " + QByteArray::number(message.size())
                                 + "\r\nContent-Type: application/json\r\n\r\n" + message);
    QVERIFY(in);
    const auto close = qScopeGuard([in] { std::fclose(in); });

    QCOMPARE(drift::mcp::readStdioMessage(in), message);
}

// The old reader gave up at 64 KB, which an apply({ops:[...]}) batch can exceed.
void McpTest::stdioReadsLargeMessage()
{
    const QJsonObject body{{QStringLiteral("id"), 3},
                           {QStringLiteral("blob"), QString(200000, QLatin1Char('x'))}};
    const QByteArray message = QJsonDocument(body).toJson(QJsonDocument::Compact);
    QVERIFY(message.size() > 64 * 1024);

    std::FILE *in = stdioFixture(message + "\n");
    QVERIFY(in);
    const auto close = qScopeGuard([in] { std::fclose(in); });

    QCOMPARE(drift::mcp::readStdioMessage(in), message);
}

void McpTest::stdioReadsEofAndTrailingMessage()
{
    const QByteArray message = R"({"jsonrpc":"2.0","id":4,"method":"tools/list"})";
    std::FILE *unterminated = stdioFixture(message);
    QVERIFY(unterminated);
    const auto closeOne = qScopeGuard([unterminated] { std::fclose(unterminated); });
    // A client that closes without a trailing newline still gets its last message through.
    QCOMPARE(drift::mcp::readStdioMessage(unterminated), message);
    QVERIFY(drift::mcp::readStdioMessage(unterminated).isEmpty());

    std::FILE *empty = stdioFixture({});
    QVERIFY(empty);
    const auto closeTwo = qScopeGuard([empty] { std::fclose(empty); });
    QVERIFY(drift::mcp::readStdioMessage(empty).isEmpty());
}

// --- discoverability, validation and token diet ------------------------------------------

namespace {

QJsonObject firstTextPayload(const QJsonObject &result)
{
    const QJsonArray content = result.value(QStringLiteral("content")).toArray();
    return QJsonDocument::fromJson(content.at(0).toObject().value(QStringLiteral("text")).toString().toUtf8())
        .object();
}

QString addTextClip(drift::mcp::McpDispatcher &dispatcher, const QString &text = QStringLiteral("A"))
{
    return dispatcher.applyOne(QStringLiteral("add_text"),
                               {{QStringLiteral("text"), text}, {QStringLiteral("at"), 0.0}})
        .value(QStringLiteral("id"))
        .toString();
}

} // namespace

// Every op the catalog advertises has a handler — with empty args it may fail bad_args or
// not_found, but never unknown_op.
void McpTest::catalogDispatcherParity()
{
    QStandardPaths::setTestModeEnabled(true);
    const auto restore = qScopeGuard([] { QStandardPaths::setTestModeEnabled(false); });

    AssetLibrary library;
    AppController state(&library);
    drift::mcp::McpDispatcher dispatcher(&state);

    const QStringList names = drift::mcp::opNames();
    QVERIFY(names.size() > 200);
    for (const QString &name : names) {
        const QJsonObject result = dispatcher.applyOne(name, {});
        QVERIFY2(result.value(QStringLiteral("error")).toString() != QLatin1String("unknown_op"), qPrintable(name));
        QVERIFY2(drift::mcp::isKnownOp(name), qPrintable(name));
        QVERIFY2(!drift::mcp::toolboxForOp(name).isEmpty(), qPrintable(name));
    }
    dispatcher.applyOne(QStringLiteral("pause"), {});
}

void McpTest::authoredEffectLifecycle()
{
    QStandardPaths::setTestModeEnabled(true);
    const QString appData = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    const auto restore = qScopeGuard([&] {
        for (const char *sub : {"effects", "transitions", "audio-effects", "exports"})
            QDir(QDir(appData).filePath(QString::fromLatin1(sub))).removeRecursively();
        reloadEffectCatalog();
        reloadTransitionCatalog();
        reloadAudioEffectCatalog();
        QStandardPaths::setTestModeEnabled(false);
    });

    AssetLibrary library;
    AddonManager addons;
    AppController state(&library);
    state.setAddonManager(&addons);
    drift::mcp::McpDispatcher dispatcher(&state);
    const auto call = [&](const char *op, const QJsonObject &args) {
        return dispatcher.applyOne(QString::fromLatin1(op), args);
    };

    const QJsonObject guide = call("effect_authoring_guide", {{QStringLiteral("kind"), QStringLiteral("audio_effect")}});
    QVERIFY(guide.value(QStringLiteral("ok")).toBool());
    QVERIFY(guide.value(QStringLiteral("processors")).toArray().size() > 0);
    const QJsonObject pedals = guide.value(QStringLiteral("pedals")).toObject();
    QVERIFY(pedals.value(QStringLiteral("pedals")).toArray().size() > 26);
    QVERIFY(pedals.value(QStringLiteral("modulators")).toArray().size() == 3);

    const QJsonObject manifest{
        {QStringLiteral("displayName"), QStringLiteral("Test Tint")},
        {QStringLiteral("category"), QStringLiteral("color")},
        {QStringLiteral("parameters"), QJsonArray{QJsonObject{{QStringLiteral("identifier"), QStringLiteral("amount")},
                                                              {QStringLiteral("type"), QStringLiteral("float")},
                                                              {QStringLiteral("defaultValue"), 0.5}}}},
        {QStringLiteral("pipeline"),
         QJsonObject{{QStringLiteral("intermediateBuffers"), QJsonArray{}},
                     {QStringLiteral("passes"),
                      QJsonArray{QJsonObject{{QStringLiteral("passIndex"), 0},
                                             {QStringLiteral("fragmentShader"), QStringLiteral("main.frag")},
                                             {QStringLiteral("inputs"), QJsonArray{QJsonObject{{QStringLiteral("type"), QStringLiteral("source_texture")}}}},
                                             {QStringLiteral("output"), QJsonObject{{QStringLiteral("type"), QStringLiteral("canvas")}}}}}}}},
    };
    const QString good = QStringLiteral(
        "#version 330 core\nin vec2 v_texCoord; out vec4 fragColor;\nuniform sampler2D u_currentTexture; uniform float amount;\n"
        "void main() { vec4 c = texture(u_currentTexture, v_texCoord); fragColor = vec4(c.rgb * amount, c.a); }\n");
    const auto effectArgs = [&](const QString &frag) {
        return QJsonObject{{QStringLiteral("kind"), QStringLiteral("effect")},
                           {QStringLiteral("slug"), QStringLiteral("test_tint")},
                           {QStringLiteral("manifest"), manifest},
                           {QStringLiteral("files"), QJsonObject{{QStringLiteral("main.frag"), frag}}}};
    };
    const QString target = QDir(appData).filePath(QStringLiteral("effects/test_tint"));

    QJsonObject missing = effectArgs(good);
    missing.insert(QStringLiteral("files"), QJsonObject{});
    QCOMPARE(call("create_effect", missing).value(QStringLiteral("error")).toString(), QStringLiteral("bad_manifest"));
    QVERIFY(!QFileInfo::exists(target));

    if (drift::gl::runtime().available()) {
        const QJsonObject broken = call("create_effect", effectArgs(QStringLiteral("#version 330 core\nvoid main() { nope; }\n")));
        QCOMPARE(broken.value(QStringLiteral("error")).toString(), QStringLiteral("shader_compile_failed"));
        QVERIFY(!broken.value(QStringLiteral("errors")).toArray().isEmpty());
        QVERIFY(!QFileInfo::exists(target));
    }

    const QJsonObject created = call("create_effect", effectArgs(good));
    QVERIFY2(created.value(QStringLiteral("ok")).toBool(), qPrintable(QJsonDocument(created).toJson()));
    QCOMPARE(created.value(QStringLiteral("id")).toString(), QStringLiteral("user.test_tint"));
    const EffectPresetEntry *def = effectDefForId(QStringLiteral("user.test_tint"));
    QVERIFY(def);
    QCOMPARE(QDir::cleanPath(def->gpu.packageDir), QDir::cleanPath(target));
    QCOMPARE(call("create_effect", effectArgs(good)).value(QStringLiteral("error")).toString(), QStringLiteral("exists"));

    QJsonObject updateArgs = effectArgs(QString(good).replace(QStringLiteral("c.rgb * amount"), QStringLiteral("c.rgb + amount")));
    updateArgs.remove(QStringLiteral("slug"));
    updateArgs.insert(QStringLiteral("id"), QStringLiteral("user.test_tint"));
    QVERIFY(call("update_effect", updateArgs).value(QStringLiteral("ok")).toBool());
    const QJsonObject src = call("get_effect_source", {{QStringLiteral("kind"), QStringLiteral("effect")},
                                                       {QStringLiteral("id"), QStringLiteral("user.test_tint")}});
    QVERIFY(src.value(QStringLiteral("user")).toBool());
    QCOMPARE(src.value(QStringLiteral("uses")).toInt(), 0);
    QVERIFY(!call("get_effect_source", {{QStringLiteral("kind"), QStringLiteral("effect")},
                                        {QStringLiteral("id"), QStringLiteral("adjust.brightness")}})
                 .contains(QStringLiteral("uses")));
    {
        const QJsonObject listed = call("list_effects", {{QStringLiteral("id"), QStringLiteral("user.test_tint")}});
        QVERIFY(listed.value(QStringLiteral("effects")).toArray().at(0).toObject().value(QStringLiteral("user")).toBool());
        const QJsonObject bundledRow = call("list_effects", {{QStringLiteral("id"), QStringLiteral("adjust.brightness")}});
        QVERIFY(!bundledRow.value(QStringLiteral("effects")).toArray().at(0).toObject().contains(QStringLiteral("user")));
    }
    QVERIFY(src.value(QStringLiteral("files")).toObject().value(QStringLiteral("main.frag")).toString().contains(QStringLiteral("c.rgb + amount")));

    const QJsonObject bundled = call("update_effect", {{QStringLiteral("kind"), QStringLiteral("effect")},
                                                       {QStringLiteral("id"), QStringLiteral("adjust.brightness")},
                                                       {QStringLiteral("manifest"), manifest}});
    QCOMPARE(bundled.value(QStringLiteral("error")).toString(), QStringLiteral("not_user_effect"));

    QTemporaryDir tmp;
    const QString out = tmp.filePath(QStringLiteral("tint.driftfx"));
    const QJsonObject exported = call("export_effect", {{QStringLiteral("kind"), QStringLiteral("effect")},
                                                        {QStringLiteral("id"), QStringLiteral("user.test_tint")},
                                                        {QStringLiteral("path"), out}});
    QVERIFY2(exported.value(QStringLiteral("ok")).toBool(), qPrintable(QJsonDocument(exported).toJson()));
    QString error;
    const auto info = drift::addon::readManifest(exported.value(QStringLiteral("path")).toString(), &error,
                                                 drift::addon::Container::User);
    QVERIFY2(info.has_value(), qPrintable(error));
    QCOMPARE(info->provides.first().kind, QStringLiteral("effects"));
    const QString reinstall = tmp.filePath(QStringLiteral("reinstall"));
    QVERIFY2(drift::addon::install(exported.value(QStringLiteral("path")).toString(), reinstall, {}, nullptr, &error,
                                   drift::addon::Container::User),
             qPrintable(error));
    QVERIFY(QFile::exists(reinstall + QStringLiteral("/effects/test_tint/main.frag")));

    QVERIFY(call("delete_effect", {{QStringLiteral("kind"), QStringLiteral("effect")},
                                   {QStringLiteral("id"), QStringLiteral("user.test_tint")}})
                .value(QStringLiteral("ok")).toBool());
    QVERIFY(!effectDefForId(QStringLiteral("user.test_tint")));
    QVERIFY(!QFileInfo::exists(target));

    QCOMPARE(call("import_effect", {{QStringLiteral("path"), QStringLiteral("relative.driftfx")}}).value(QStringLiteral("error")).toString(),
             QStringLiteral("bad_args"));
    QCOMPARE(call("import_effect", {{QStringLiteral("path"), tmp.filePath(QStringLiteral("nope.driftfx"))}}).value(QStringLiteral("error")).toString(),
             QStringLiteral("not_found"));
    const QString junk = tmp.filePath(QStringLiteral("junk.driftfx"));
    QFile junkFile(junk);
    QVERIFY(junkFile.open(QIODevice::WriteOnly));
    junkFile.write("not a package");
    junkFile.close();
    QCOMPARE(call("import_effect", {{QStringLiteral("path"), junk}}).value(QStringLiteral("error")).toString(),
             QStringLiteral("bad_package"));

    const QJsonObject imported = call("import_effect", {{QStringLiteral("path"), out}});
    QVERIFY2(imported.value(QStringLiteral("ok")).toBool(), qPrintable(QJsonDocument(imported).toJson()));
    QCOMPARE(imported.value(QStringLiteral("ids")).toArray().at(0).toString(), QStringLiteral("user.test_tint"));
    QCOMPARE(imported.value(QStringLiteral("kind")).toString(), QStringLiteral("effect"));
    QVERIFY(effectDefForId(QStringLiteral("user.test_tint")));
    QCOMPARE(call("import_effect", {{QStringLiteral("path"), out}}).value(QStringLiteral("error")).toString(), QStringLiteral("exists"));
    QVERIFY(call("import_effect", {{QStringLiteral("path"), out}, {QStringLiteral("overwrite"), true}}).value(QStringLiteral("ok")).toBool());

    // The imported effect applies to a clip, and the use count follows it.
    const QString holder = addTextClip(dispatcher);
    QVERIFY(!holder.isEmpty());
    const QJsonObject applied = call("add_effect", {{QStringLiteral("clip"), holder}, {QStringLiteral("effect"), QStringLiteral("user.test_tint")}});
    QVERIFY2(applied.value(QStringLiteral("ok")).toBool(), qPrintable(QJsonDocument(applied).toJson()));
    {
        const drift::Clip &clip = state.project()->tracks().at(state.selectedTrack()).clips.at(state.selectedClip());
        QCOMPARE(clip.effects.size(), 1);
        QCOMPARE(clip.effects.first().catalogId, QStringLiteral("user.test_tint"));
    }
    QCOMPARE(call("get_effect_source", {{QStringLiteral("kind"), QStringLiteral("effect")}, {QStringLiteral("id"), QStringLiteral("user.test_tint")}})
                 .value(QStringLiteral("uses")).toInt(), 1);
    QVERIFY(call("delete_effect", {{QStringLiteral("kind"), QStringLiteral("effect")}, {QStringLiteral("id"), QStringLiteral("user.test_tint")},
                                   {QStringLiteral("force"), true}}).value(QStringLiteral("ok")).toBool());

    const QJsonObject audio = call("create_effect", {{QStringLiteral("kind"), QStringLiteral("audio_effect")},
                                                     {QStringLiteral("slug"), QStringLiteral("test_echo")},
                                                     {QStringLiteral("manifest"), QJsonObject{{QStringLiteral("processor"), QStringLiteral("echo")}}}});
    QVERIFY2(audio.value(QStringLiteral("ok")).toBool(), qPrintable(QJsonDocument(audio).toJson()));
    QVERIFY(audioEffectDefForId(QStringLiteral("user.test_echo")));
    const QJsonObject badAudio = call("create_effect", {{QStringLiteral("kind"), QStringLiteral("audio_effect")},
                                                        {QStringLiteral("slug"), QStringLiteral("test_nope")},
                                                        {QStringLiteral("manifest"), QJsonObject{{QStringLiteral("processor"), QStringLiteral("nope")}}}});
    QCOMPARE(badAudio.value(QStringLiteral("error")).toString(), QStringLiteral("bad_manifest"));

    // The graph example the guide shows has to be one Drift accepts.
    const QString guideText = call("effect_authoring_guide", {{QStringLiteral("kind"), QStringLiteral("audio_effect")}})
                                  .value(QStringLiteral("guide")).toString();
    const int start = guideText.indexOf(QStringLiteral("{\"displayName\": \"Swirl\""));
    const int end = guideText.indexOf(QStringLiteral("\n\n- chain runs in order"), start);
    QVERIFY(start > 0 && end > start);
    QJsonParseError parseError;
    const QJsonObject example = QJsonDocument::fromJson(guideText.mid(start, end - start).toUtf8(), &parseError).object();
    QVERIFY2(parseError.error == QJsonParseError::NoError, qPrintable(parseError.errorString()));
    const QJsonObject graph = call("create_effect", {{QStringLiteral("kind"), QStringLiteral("audio_effect")},
                                                     {QStringLiteral("slug"), QStringLiteral("test_swirl")},
                                                     {QStringLiteral("manifest"), example}});
    QVERIFY2(graph.value(QStringLiteral("ok")).toBool(), qPrintable(QJsonDocument(graph).toJson()));
    QVERIFY(audioEffectDefForId(QStringLiteral("user.test_swirl")));
    QVERIFY(audioEffectDefForId(QStringLiteral("user.test_swirl"))->graph->modulators.size() == 1);

    QJsonObject transition = manifest;
    QJsonObject pipeline = transition.value(QStringLiteral("pipeline")).toObject();
    QJsonArray passes = pipeline.value(QStringLiteral("passes")).toArray();
    QJsonObject pass = passes.at(0).toObject();
    pass.insert(QStringLiteral("inputs"), QJsonArray{QJsonObject{{QStringLiteral("type"), QStringLiteral("source_texture")}, {QStringLiteral("index"), 0}},
                                                    QJsonObject{{QStringLiteral("type"), QStringLiteral("source_texture")}, {QStringLiteral("index"), 1}}});
    passes[0] = pass;
    pipeline.insert(QStringLiteral("passes"), passes);
    transition.insert(QStringLiteral("pipeline"), pipeline);
    const QJsonObject made = call("create_effect", {{QStringLiteral("kind"), QStringLiteral("transition")},
                                                    {QStringLiteral("slug"), QStringLiteral("test_mix")},
                                                    {QStringLiteral("manifest"), transition},
                                                    {QStringLiteral("files"), QJsonObject{{QStringLiteral("main.frag"), QStringLiteral(
        "#version 330 core\nin vec2 v_texCoord; out vec4 fragColor;\nuniform sampler2D u_fromTexture; uniform sampler2D u_toTexture;\n"
        "uniform float u_progress; uniform float amount;\n"
        "void main() { fragColor = mix(texture(u_fromTexture, v_texCoord), texture(u_toTexture, v_texCoord), u_progress * amount); }\n")}}}});
    QVERIFY2(made.value(QStringLiteral("ok")).toBool(), qPrintable(QJsonDocument(made).toJson()));
    QVERIFY(transitionDefForId(QStringLiteral("user.test_mix")));

    // A created transition lands between two clips.
    QVERIFY(call("set_overlap", {{QStringLiteral("enabled"), true}}).value(QStringLiteral("ok")).toBool());
    const QJsonObject first = call("add_text", {{QStringLiteral("text"), QStringLiteral("A")}, {QStringLiteral("at"), 10.0}});
    const QJsonObject second = call("add_text", {{QStringLiteral("text"), QStringLiteral("B")},
                                                 {QStringLiteral("at"), 10.0 + first.value(QStringLiteral("dur")).toDouble()}});
    QVERIFY(second.value(QStringLiteral("ok")).toBool());
    const QJsonObject placed = call("add_transition", {{QStringLiteral("clip"), first.value(QStringLiteral("id")).toString()},
                                                       {QStringLiteral("kind"), QStringLiteral("user.test_mix")}});
    QVERIFY2(placed.value(QStringLiteral("ok")).toBool(), qPrintable(QJsonDocument(placed).toJson()));
    QCOMPARE(placed.value(QStringLiteral("kind")).toString(), QStringLiteral("user.test_mix"));
    bool onTrack = false;
    for (const drift::Transition &t : state.project()->tracks().at(placed.value(QStringLiteral("track")).toInt()).transitions)
        onTrack = onTrack || t.kindId == QLatin1String("user.test_mix");
    QVERIFY(onTrack);
    QCOMPARE(call("get_effect_source", {{QStringLiteral("kind"), QStringLiteral("transition")}, {QStringLiteral("id"), QStringLiteral("user.test_mix")}})
                 .value(QStringLiteral("uses")).toInt(), 1);
}

void McpTest::effectPresetHousekeeping()
{
    QStandardPaths::setTestModeEnabled(true);
    const auto restore = qScopeGuard([] {
        QFile::remove(drift::EffectStackStore::storePath());
        drift::EffectStackStore::instance().reload();
        QStandardPaths::setTestModeEnabled(false);
    });
    QFile::remove(drift::EffectStackStore::storePath());
    drift::EffectStackStore::instance().reload();

    AssetLibrary library;
    AppController state(&library);
    drift::mcp::McpDispatcher dispatcher(&state);
    const auto call = [&](const char *op, const QJsonObject &args) {
        return dispatcher.applyOne(QString::fromLatin1(op), args);
    };
    const QString clip = addTextClip(dispatcher);
    QVERIFY(call("add_effect", {{QStringLiteral("clip"), clip}, {QStringLiteral("effect"), QStringLiteral("adjust.brightness")}}).value(QStringLiteral("ok")).toBool());
    QVERIFY(call("add_effect", {{QStringLiteral("clip"), clip}, {QStringLiteral("effect"), QStringLiteral("adjust.contrast")}}).value(QStringLiteral("ok")).toBool());

    const auto presetCount = [&](const QString &id, const char *key) {
        for (const QJsonValue &v : call("list_user_effect_presets", {}).value(QStringLiteral("presets")).toArray()) {
            if (v.toObject().value(QStringLiteral("id")).toString() == id)
                return v.toObject().value(QLatin1String(key)).toInt();
        }
        return -1;
    };

    const QJsonObject whole = call("save_effect_preset", {{QStringLiteral("clip"), clip}, {QStringLiteral("label"), QStringLiteral("Both")}});
    QVERIFY2(whole.value(QStringLiteral("ok")).toBool(), qPrintable(QJsonDocument(whole).toJson()));
    QCOMPARE(presetCount(whole.value(QStringLiteral("id")).toString(), "effectCount"), 2);

    const QJsonObject one = call("save_effect_preset", {{QStringLiteral("clip"), clip}, {QStringLiteral("label"), QStringLiteral("Second")},
                                                        {QStringLiteral("effect_index"), 1}});
    QVERIFY2(one.value(QStringLiteral("ok")).toBool(), qPrintable(QJsonDocument(one).toJson()));
    const QString presetId = one.value(QStringLiteral("id")).toString();
    QCOMPARE(presetCount(presetId, "effectCount"), 1);
    QCOMPARE(call("save_effect_preset", {{QStringLiteral("clip"), clip}, {QStringLiteral("label"), QStringLiteral("x")},
                                         {QStringLiteral("effect_index"), 9}}).value(QStringLiteral("error")).toString(),
             QStringLiteral("bad_args"));
    QCOMPARE(call("save_effect_preset", {{QStringLiteral("clip"), clip}, {QStringLiteral("label"), QStringLiteral("x")},
                                         {QStringLiteral("effect_index"), 0}, {QStringLiteral("audio"), true}}).value(QStringLiteral("error")).toString(),
             QStringLiteral("bad_args"));

    QVERIFY(call("rename_effect_preset", {{QStringLiteral("preset"), presetId}, {QStringLiteral("label"), QStringLiteral("Renamed")}}).value(QStringLiteral("ok")).toBool());
    bool renamed = false;
    for (const QJsonValue &v : call("list_user_effect_presets", {}).value(QStringLiteral("presets")).toArray())
        renamed = renamed || (v.toObject().value(QStringLiteral("id")).toString() == presetId
                              && v.toObject().value(QStringLiteral("label")).toString() == QLatin1String("Renamed"));
    QVERIFY(renamed);
    QCOMPARE(call("rename_effect_preset", {{QStringLiteral("preset"), QStringLiteral("nope")}, {QStringLiteral("label"), QStringLiteral("x")}})
                 .value(QStringLiteral("error")).toString(), QStringLiteral("not_found"));

    QTemporaryDir dir;
    const QString file = dir.filePath(QStringLiteral("stack.json"));
    QVERIFY(call("export_effect_preset", {{QStringLiteral("preset"), presetId}, {QStringLiteral("path"), file}}).value(QStringLiteral("ok")).toBool());
    QVERIFY(QFile::exists(file));
    QVERIFY(call("delete_effect_preset", {{QStringLiteral("preset"), presetId}}).value(QStringLiteral("ok")).toBool());
    QCOMPARE(presetCount(presetId, "effectCount"), -1);
    QCOMPARE(call("delete_effect_preset", {{QStringLiteral("preset"), presetId}}).value(QStringLiteral("error")).toString(), QStringLiteral("not_found"));

    QCOMPARE(call("import_effect_preset", {{QStringLiteral("path"), dir.filePath(QStringLiteral("none.json"))}}).value(QStringLiteral("error")).toString(),
             QStringLiteral("not_found"));
    const QJsonObject imported = call("import_effect_preset", {{QStringLiteral("path"), file}});
    QVERIFY2(imported.value(QStringLiteral("ok")).toBool(), qPrintable(QJsonDocument(imported).toJson()));
    QCOMPARE(presetCount(imported.value(QStringLiteral("id")).toString(), "effectCount"), 1);
}

void McpTest::textResultRoundsNumbers()
{
    const QJsonObject payload{
        {QStringLiteral("ok"), true},
        {QStringLiteral("score"), 0.2154654667582434},
        {QStringLiteral("fps"), 29.97002997},
        {QStringLiteral("n"), 3},
        {QStringLiteral("list"), QJsonArray{1.23456, 2.0}},
        {QStringLiteral("nested"), QJsonObject{{QStringLiteral("pos"), 0.123456789}, {QStringLiteral("t"), 1.00049}}},
    };
    const QJsonObject result = drift::mcp::textResult(payload);
    const QString text = result.value(QStringLiteral("content")).toArray().at(0).toObject()
                             .value(QStringLiteral("text")).toString();
    QVERIFY(!text.contains(QStringLiteral("0.2154654667582434")));
    const QJsonObject parsed = QJsonDocument::fromJson(text.toUtf8()).object();
    QCOMPARE(parsed.value(QStringLiteral("score")).toDouble(), 0.215);
    QCOMPARE(parsed.value(QStringLiteral("fps")).toDouble(), 29.97003);
    QCOMPARE(parsed.value(QStringLiteral("n")).toInt(), 3);
    QCOMPARE(parsed.value(QStringLiteral("list")).toArray().at(0).toDouble(), 1.235);
    QCOMPARE(parsed.value(QStringLiteral("list")).toArray().at(1).toDouble(), 2.0);
    const QJsonObject nested = parsed.value(QStringLiteral("nested")).toObject();
    QCOMPARE(nested.value(QStringLiteral("pos")).toDouble(), 0.123457);
    QCOMPARE(nested.value(QStringLiteral("t")).toDouble(), 1.0);
    QCOMPARE(result.value(QStringLiteral("isError")).toBool(), false);
}

static QJsonObject inspectRow(drift::mcp::McpDispatcher &dispatcher, const QString &clip)
{
    return dispatcher.inspect({{QStringLiteral("clip"), clip}}).value(QStringLiteral("tracks")).toArray().at(0).toObject()
        .value(QStringLiteral("items")).toArray().at(0).toObject();
}

void McpTest::clipCropRoundTrip()
{
    AssetLibrary library;
    AppController state(&library);
    drift::mcp::McpDispatcher dispatcher(&state);

    drift::MediaAsset asset;
    asset.id = QStringLiteral("crop-asset");
    asset.kind = drift::MediaKind::Video;
    asset.path = QStringLiteral("/nonexistent/crop.mp4");
    asset.width = 1920;
    asset.height = 1080;
    state.project()->addAsset(asset);

    drift::Track track{.type = drift::TrackType::Video};
    drift::Clip video;
    video.id = QStringLiteral("crop-clip");
    video.type = drift::ClipType::Video;
    video.assetId = asset.id;
    video.path = asset.path;
    video.timelineDuration = drift::secondsToUs(5.0);
    video.srcOut = drift::secondsToUs(5.0);
    track.clips.append(video);
    state.project()->tracks().clear();
    state.project()->tracks().append(track);
    const QJsonObject clipRef{{QStringLiteral("clip"), video.id}};

    const QJsonObject initial = dispatcher.applyOne(QStringLiteral("get_clip_crop"), clipRef);
    QVERIFY2(initial.value(QStringLiteral("ok")).toBool(), qPrintable(QJsonDocument(initial).toJson(QJsonDocument::Compact)));
    QVERIFY(!initial.value(QStringLiteral("crop")).toObject().value(QStringLiteral("cropped")).toBool());
    QCOMPARE(initial.value(QStringLiteral("crop")).toObject().value(QStringLiteral("w")).toDouble(), 1.0);
    QCOMPARE(initial.value(QStringLiteral("crop")).toObject().value(QStringLiteral("sourceWidth")).toInt(), 1920);

    QJsonObject pixels = clipRef;
    pixels.insert(QStringLiteral("units"), QStringLiteral("pixels"));
    pixels.insert(QStringLiteral("x"), 480);
    pixels.insert(QStringLiteral("y"), 270);
    pixels.insert(QStringLiteral("w"), 960);
    pixels.insert(QStringLiteral("h"), 540);
    const QJsonObject set = dispatcher.applyOne(QStringLiteral("set_clip_crop"), pixels);
    QVERIFY2(set.value(QStringLiteral("ok")).toBool(), qPrintable(QJsonDocument(set).toJson(QJsonDocument::Compact)));
    QVERIFY(set.value(QStringLiteral("crop")).toObject().value(QStringLiteral("cropped")).toBool());
    QCOMPARE(set.value(QStringLiteral("crop")).toObject().value(QStringLiteral("x")).toDouble(), 0.25);
    QCOMPARE(set.value(QStringLiteral("crop")).toObject().value(QStringLiteral("h")).toDouble(), 0.5);
    QCOMPARE(set.value(QStringLiteral("crop")).toObject().value(QStringLiteral("pixels")).toObject().value(QStringLiteral("width")).toInt(), 960);
    QCOMPARE(state.project()->tracks().at(0).clips.at(0).sourceFrame, QRectF(0.25, 0.25, 0.5, 0.5));
    QCOMPARE(inspectRow(dispatcher, video.id).value(QStringLiteral("crop")).toArray().size(), 4);

    // Omitted fields keep their value; the window stays inside the source.
    QJsonObject nudge = clipRef;
    nudge.insert(QStringLiteral("x"), 0.9);
    const QJsonObject nudged = dispatcher.applyOne(QStringLiteral("set_clip_crop"), nudge);
    QVERIFY(nudged.value(QStringLiteral("ok")).toBool());
    QCOMPARE(nudged.value(QStringLiteral("crop")).toObject().value(QStringLiteral("x")).toDouble(), 0.5);
    QCOMPARE(nudged.value(QStringLiteral("crop")).toObject().value(QStringLiteral("w")).toDouble(), 0.5);

    // Straighten: set, kept when a later call omits it, saved with the project, cleared by reset.
    QJsonObject level = clipRef;
    level.insert(QStringLiteral("angle"), -3.5);
    const QJsonObject levelled = dispatcher.applyOne(QStringLiteral("set_clip_crop"), level);
    QVERIFY2(levelled.value(QStringLiteral("ok")).toBool(), qPrintable(QJsonDocument(levelled).toJson(QJsonDocument::Compact)));
    QCOMPARE(levelled.value(QStringLiteral("crop")).toObject().value(QStringLiteral("angle")).toDouble(), -3.5);
    QJsonObject widen = clipRef;
    widen.insert(QStringLiteral("x"), 0.0);
    const QJsonObject widened = dispatcher.applyOne(QStringLiteral("set_clip_crop"), widen);
    QCOMPARE(widened.value(QStringLiteral("crop")).toObject().value(QStringLiteral("angle")).toDouble(), -3.5);
    QCOMPARE(state.project()->tracks().at(0).clips.at(0).sourceFrameAngle, -3.5);
    QCOMPARE(inspectRow(dispatcher, video.id).value(QStringLiteral("cropAngle")).toDouble(), -3.5);
    {
        const drift::Project reloaded = drift::Project::fromJson(state.project()->toJson());
        QCOMPARE(reloaded.tracks().at(0).clips.at(0).sourceFrameAngle, -3.5);
    }

    QJsonObject bad = clipRef;
    bad.insert(QStringLiteral("w"), 0);
    QCOMPARE(dispatcher.applyOne(QStringLiteral("set_clip_crop"), bad).value(QStringLiteral("error")).toString(),
             QStringLiteral("bad_args"));

    QJsonObject reset = clipRef;
    reset.insert(QStringLiteral("reset"), true);
    const QJsonObject cleared = dispatcher.applyOne(QStringLiteral("set_clip_crop"), reset);
    QVERIFY(cleared.value(QStringLiteral("ok")).toBool());
    QVERIFY(!cleared.value(QStringLiteral("crop")).toObject().value(QStringLiteral("cropped")).toBool());
    QCOMPARE(state.project()->tracks().at(0).clips.at(0).sourceFrameAngle, 0.0);
    QVERIFY(!inspectRow(dispatcher, video.id).contains(QStringLiteral("crop")));
    QVERIFY(!inspectRow(dispatcher, video.id).contains(QStringLiteral("cropAngle")));
    QVERIFY(!inspectRow(dispatcher, video.id).contains(QStringLiteral("sourceFrameAngle")));

    // Pixels follow the clip's own orientation correction, not the bin asset's.
    state.project()->tracks()[0].clips[0].rotationCorrection = 90;
    const QJsonObject turned = dispatcher.applyOne(QStringLiteral("get_clip_crop"), clipRef)
                                   .value(QStringLiteral("crop")).toObject();
    QCOMPARE(turned.value(QStringLiteral("sourceWidth")).toInt(), 1080);
    QCOMPARE(turned.value(QStringLiteral("sourceHeight")).toInt(), 1920);

    // The canvas box follows that orientation too: a portrait 1080x1920 view fitted to a 1920x1080
    // canvas is 607.5x1080; cropping it to half height makes it twice as wide, not half as tall.
    state.project()->setResolution(1920, 1080);
    drift::Clip &turnedClip = state.project()->tracks()[0].clips[0];
    turnedClip.transformW.setKeyframe(0, 607.5);
    turnedClip.transformH.setKeyframe(0, 1080.0);
    QJsonObject halfHeight = clipRef;
    halfHeight.insert(QStringLiteral("h"), 0.5);
    QVERIFY(dispatcher.applyOne(QStringLiteral("set_clip_crop"), halfHeight).value(QStringLiteral("ok")).toBool());
    QCOMPARE(state.propertyValueAt(0, 0, QStringLiteral("width"), 0.0, 0.0), 1215.0);
    QCOMPARE(state.propertyValueAt(0, 0, QStringLiteral("height"), 0.0, 0.0), 1080.0);
    QVERIFY(drift::mcp::isReadOnlyOp(QStringLiteral("get_clip_crop")));
    QVERIFY(!drift::mcp::isReadOnlyOp(QStringLiteral("set_clip_crop")));

    const QString text = addTextClip(dispatcher);
    QCOMPARE(dispatcher.applyOne(QStringLiteral("get_clip_crop"), {{QStringLiteral("clip"), text}})
                 .value(QStringLiteral("error")).toString(),
             QStringLiteral("type_mismatch"));
}

void McpTest::setTransformWrites3dPose()
{
    AssetLibrary library;
    AppController state(&library);
    drift::mcp::McpDispatcher dispatcher(&state);
    const QString clip = addTextClip(dispatcher);
    QVERIFY(!clip.isEmpty());

    const QJsonObject r = dispatcher.applyOne(
        QStringLiteral("set_transform"), {{QStringLiteral("clip"), clip}, {QStringLiteral("rotationY"), -30.0}});
    QVERIFY2(r.value(QStringLiteral("ok")).toBool(), qPrintable(QJsonDocument(r).toJson(QJsonDocument::Compact)));
    // Writing a 3D value makes the clip a 3D layer, or the write would render nothing.
    QVERIFY(r.value(QStringLiteral("layer3d")).toBool());
    QCOMPARE(r.value(QStringLiteral("rotationY")).toDouble(), -30.0);
    QCOMPARE(r.value(QStringLiteral("z")).toDouble(), 0.0);
    QCOMPARE(r.value(QStringLiteral("perspective")).toDouble(), drift::defaultClipPerspective(state.project()->height()));

    const QPair<int, int> loc = state.mcp()->locateClip(clip);
    QVariantMap box;
    for (const QVariant &entry : state.preview()->clipsAtPlayhead()) {
        const QVariantMap m = entry.toMap();
        if (m.value(QStringLiteral("track")).toInt() == loc.first
            && m.value(QStringLiteral("clip")).toInt() == loc.second)
            box = m;
    }
    QCOMPARE(box.value(QStringLiteral("rotationY")).toDouble(), -30.0);

    // Hit-testing goes through the projection (a negative Y rotation swings the right edge away): the flat box's own edge is outside the tilted quad.
    const double cx = box.value(QStringLiteral("x")).toDouble() + box.value(QStringLiteral("width")).toDouble() / 2;
    const double cy = box.value(QStringLiteral("y")).toDouble() + box.value(QStringLiteral("height")).toDouble() / 2;
    QCOMPARE(state.preview()->clipAtCanvasPoint(cx, cy).value(QStringLiteral("clip")).toInt(), loc.second);
    const double flatRight = box.value(QStringLiteral("x")).toDouble() + box.value(QStringLiteral("width")).toDouble() - 1;
    QVERIFY(state.preview()->clipAtCanvasPoint(flatRight, cy).isEmpty());

    // The anchor point is the pivot: unset until written, then reported with the other 3D fields.
    QVERIFY(!r.contains(QStringLiteral("anchorX")));
    const QJsonObject anchored = dispatcher.applyOne(
        QStringLiteral("set_transform"),
        {{QStringLiteral("clip"), clip}, {QStringLiteral("anchorX"), 12.0}, {QStringLiteral("anchorY"), 34.0},
         {QStringLiteral("anchorZ"), -5.0}});
    QVERIFY2(anchored.value(QStringLiteral("ok")).toBool(), qPrintable(QJsonDocument(anchored).toJson(QJsonDocument::Compact)));
    QCOMPARE(anchored.value(QStringLiteral("anchorX")).toDouble(), 12.0);
    QCOMPARE(anchored.value(QStringLiteral("anchorY")).toDouble(), 34.0);
    QCOMPARE(anchored.value(QStringLiteral("anchorZ")).toDouble(), -5.0);
    QCOMPARE(state.propertyValueAt(loc.first, loc.second, QStringLiteral("anchorX"), 0.0, 0.0), 12.0);
    state.undo();
    QVERIFY(state.clipAt(loc.first, loc.second).value(QStringLiteral("keyframes")).toMap()
                .value(QStringLiteral("anchorX")).toMap().value(QStringLiteral("points")).toList().isEmpty());
    state.redo();

    const QJsonObject pushed = dispatcher.applyOne(
        QStringLiteral("set_transform"), {{QStringLiteral("clip"), clip}, {QStringLiteral("z"), 500.0}});
    QCOMPARE(pushed.value(QStringLiteral("z")).toDouble(), 500.0);

    // Switching 3D off flattens the clip: the pose goes back to zero.
    const QJsonObject flat = dispatcher.applyOne(
        QStringLiteral("set_transform"), {{QStringLiteral("clip"), clip}, {QStringLiteral("layer3d"), false}});
    QVERIFY(flat.value(QStringLiteral("ok")).toBool());
    QVERIFY(!flat.contains(QStringLiteral("rotationY")));
    QVERIFY(!state.preview()->clipAtCanvasPoint(flatRight, cy).isEmpty());
    QCOMPARE(state.propertyValueAt(loc.first, loc.second, QStringLiteral("rotationY"), 0.0, 0.0), 0.0);
    QCOMPARE(state.propertyValueAt(loc.first, loc.second, QStringLiteral("z"), 0.0, 0.0), 0.0);

    // The inspector switch: on with nothing set yet, off clears what was set since.
    state.setClipLayer3d(loc.first, loc.second, true);
    QVERIFY(state.clipAt(loc.first, loc.second).value(QStringLiteral("layer3d")).toBool());
    state.setClipKeyframe(loc.first, loc.second, QStringLiteral("rotationX"), 0.0, 20.0);
    state.setClipLayer3d(loc.first, loc.second, false);
    QVERIFY(!state.clipAt(loc.first, loc.second).value(QStringLiteral("layer3d")).toBool());
    QCOMPARE(state.propertyValueAt(loc.first, loc.second, QStringLiteral("rotationX"), 0.0, 0.0), 0.0);
    state.undo();
    QCOMPARE(state.propertyValueAt(loc.first, loc.second, QStringLiteral("rotationX"), 0.0, 0.0), 20.0);

    // A quarter turn on the gizmo's screen-plane ring writes the spin to the clip.
    box.insert(QStringLiteral("rotationY"), 0.0);
    box.insert(QStringLiteral("z"), 0.0);
    state.preview()->setGizmoTool(QStringLiteral("rotate"));
    state.preview()->setGizmoOrientation(QStringLiteral("global"));
    const QVariantMap rings = state.preview()->gizmoGeometry(box, 1.0, 1.0);
    const QPointF origin = rings.value(QStringLiteral("origin")).toPointF();
    QPointF ringStart;
    for (const QVariant &h : rings.value(QStringLiteral("handles")).toList()) {
        const QVariantMap handle = h.toMap();
        if (handle.value(QStringLiteral("id")).toString() == QLatin1String("z"))
            ringStart = handle.value(QStringLiteral("front")).toList().first().toList().first().toPointF();
    }
    const double radius = QLineF(origin, ringStart).length();
    QVERIFY(radius > 10);
    state.previewSetClipKeyframe(loc.first, loc.second, QStringLiteral("rotationY"), 0.0, 0.0);
    const QVariantMap turned = state.preview()->applyGizmoDrag(box, QStringLiteral("z"), origin.x() + radius,
                                                           origin.y(), origin.x(), origin.y() + radius,
                                                           true, 1.0);
    state.commitPreviewDrag();
    QCOMPARE(turned.value(QStringLiteral("rotation")).toDouble(), 90.0);
    QCOMPARE(state.propertyValueAt(loc.first, loc.second, QStringLiteral("rotation"), 0.0, 0.0), 90.0);

    const QJsonObject reset = dispatcher.applyOne(QStringLiteral("reset_transform"), {{QStringLiteral("clip"), clip}});
    QVERIFY(reset.value(QStringLiteral("ok")).toBool());
    QCOMPARE(state.propertyValueAt(loc.first, loc.second, QStringLiteral("rotationY"), 0.0, 0.0), 0.0);
    QCOMPARE(state.propertyValueAt(loc.first, loc.second, QStringLiteral("perspective"), 0.0, 0.0),
             drift::defaultClipPerspective(state.project()->height()));
}

void McpTest::validateRejectsWrongType()
{
    AssetLibrary library;
    AppController state(&library);
    drift::mcp::McpDispatcher dispatcher(&state);
    const QString clip = addTextClip(dispatcher);
    QVERIFY(!clip.isEmpty());

    const QJsonObject wrong = dispatcher.applyOne(
        QStringLiteral("set_transform"), {{QStringLiteral("clip"), clip}, {QStringLiteral("x"), QStringLiteral("abc")}});
    QCOMPARE(wrong.value(QStringLiteral("error")).toString(), QStringLiteral("type_mismatch"));
    QCOMPARE(wrong.value(QStringLiteral("detail")).toString(),
             QStringLiteral("x: expected number, got string \"abc\""));

    // Numeric strings are what existing agents send, so they still pass.
    const QJsonObject lenient = dispatcher.applyOne(
        QStringLiteral("set_transform"), {{QStringLiteral("clip"), clip}, {QStringLiteral("x"), QStringLiteral("10")}});
    QVERIFY2(lenient.value(QStringLiteral("ok")).toBool(),
             qPrintable(QJsonDocument(lenient).toJson(QJsonDocument::Compact)));
    QCOMPARE(lenient.value(QStringLiteral("x")).toDouble(), 10.0);

    const QJsonObject missing = dispatcher.applyOne(
        QStringLiteral("set_volume"), {{QStringLiteral("clip"), clip}, {QStringLiteral("volume"), 0.5}});
    QCOMPARE(missing.value(QStringLiteral("error")).toString(), QStringLiteral("bad_args"));
    const QString detail = missing.value(QStringLiteral("detail")).toString();
    QVERIFY2(detail.startsWith(QStringLiteral("value required — ")), qPrintable(detail));
    QVERIFY2(detail.endsWith(QStringLiteral("(got: clip, volume)")), qPrintable(detail));

    const QJsonObject notAnArray = dispatcher.applyOne(
        QStringLiteral("import_media"), {{QStringLiteral("paths"), QStringLiteral("/tmp/x.mp4")}});
    QCOMPARE(notAnArray.value(QStringLiteral("error")).toString(), QStringLiteral("type_mismatch"));

    // Nothing passed at all is a bad request, not a missing clip.
    const QJsonObject noRef = dispatcher.applyOne(QStringLiteral("reset_transform"), {});
    QCOMPARE(noRef.value(QStringLiteral("error")).toString(), QStringLiteral("bad_args"));
    QVERIFY(noRef.value(QStringLiteral("detail")).toString().contains(QStringLiteral("track+index")));
    const QJsonObject badId = dispatcher.applyOne(QStringLiteral("reset_transform"),
                                                  {{QStringLiteral("clip"), QStringLiteral("nope")}});
    QCOMPARE(badId.value(QStringLiteral("error")).toString(), QStringLiteral("not_found"));
    QVERIFY(badId.value(QStringLiteral("detail")).toString().contains(QStringLiteral("clip nope not found")));
    const QJsonObject badIndex = dispatcher.applyOne(
        QStringLiteral("reset_transform"), {{QStringLiteral("track"), 7}, {QStringLiteral("index"), 3}});
    QCOMPARE(badIndex.value(QStringLiteral("error")).toString(), QStringLiteral("not_found"));
    QCOMPARE(badIndex.value(QStringLiteral("detail")).toString(), QStringLiteral("no clip at track 7 index 3"));
}

void McpTest::validateEnumAndRange()
{
    AssetLibrary library;
    AppController state(&library);
    drift::mcp::McpDispatcher dispatcher(&state);
    const QString clip = addTextClip(dispatcher);

    const QJsonObject badEnum = dispatcher.applyOne(QStringLiteral("list_scenes"),
                                                    {{QStringLiteral("sort"), QStringLiteral("weird")}});
    QCOMPARE(badEnum.value(QStringLiteral("error")).toString(), QStringLiteral("bad_args"));
    QCOMPARE(badEnum.value(QStringLiteral("detail")).toString(), QStringLiteral("sort must be one of time, score"));

    // Case does not matter for enums; this one then fails downstream for lack of a scan.
    const QJsonObject upper = dispatcher.applyOne(QStringLiteral("list_scenes"),
                                                  {{QStringLiteral("sort"), QStringLiteral("SCORE")}});
    QCOMPARE(upper.value(QStringLiteral("error")).toString(), QStringLiteral("not_found"));

    const QJsonObject tooLoud = dispatcher.applyOne(
        QStringLiteral("set_volume"), {{QStringLiteral("clip"), clip}, {QStringLiteral("value"), 3.0}});
    QCOMPARE(tooLoud.value(QStringLiteral("error")).toString(), QStringLiteral("bad_args"));
    QCOMPARE(tooLoud.value(QStringLiteral("detail")).toString(), QStringLiteral("value must be 0..2"));

    const QJsonObject huge = dispatcher.applyOne(
        QStringLiteral("get_waveform"), {{QStringLiteral("clip"), clip}, {QStringLiteral("buckets"), 99999999}});
    QCOMPARE(huge.value(QStringLiteral("error")).toString(), QStringLiteral("bad_args"));
    QVERIFY(huge.value(QStringLiteral("detail")).toString().contains(QStringLiteral("1..4096")));

    // Unknown keys are not errors; they are echoed back so a misspelling is visible.
    const QJsonObject extra = dispatcher.applyOne(
        QStringLiteral("set_transform"),
        {{QStringLiteral("clip"), clip}, {QStringLiteral("opacity"), 0.5}, {QStringLiteral("bogus"), 1}});
    QVERIFY2(extra.value(QStringLiteral("ok")).toBool(),
             qPrintable(QJsonDocument(extra).toJson(QJsonDocument::Compact)));
    QCOMPARE(extra.value(QStringLiteral("ignored")).toArray(), QJsonArray{QStringLiteral("bogus")});

    // Nested schemas are checked too.
    const QJsonObject badMask = dispatcher.applyOne(
        QStringLiteral("set_mask"),
        {{QStringLiteral("clip"), clip},
         {QStringLiteral("mask"), QJsonObject{{QStringLiteral("shape"), QStringLiteral("ellipse")},
                                              {QStringLiteral("x"), 5}}}});
    QCOMPARE(badMask.value(QStringLiteral("error")).toString(), QStringLiteral("bad_args"));
    QCOMPARE(badMask.value(QStringLiteral("detail")).toString(), QStringLiteral("mask.x must be 0..1"));

    // split_clip names the clip range it was aiming at.
    const QJsonObject outside = dispatcher.applyOne(
        QStringLiteral("split_clip"), {{QStringLiteral("clip"), clip}, {QStringLiteral("at"), 500.0}});
    QCOMPARE(outside.value(QStringLiteral("error")).toString(), QStringLiteral("bad_args"));
    QVERIFY2(outside.value(QStringLiteral("detail")).toString().startsWith(QStringLiteral("at=500 is outside clip [0, ")),
             qPrintable(outside.value(QStringLiteral("detail")).toString()));
}

// set_transform moves a lone key rather than minting a second one, so a static clip stays static;
// only an animated property, or auto-key, gets a key at the playhead.
void McpTest::setTransformKeysOnlyAnimatedOrAutoKeyed()
{
    AssetLibrary library;
    AppController state(&library);
    state.addTextClip(QStringLiteral("Hello"), 0.0);
    drift::mcp::McpDispatcher dispatcher(&state);
    const auto clip = [&state]() -> const drift::Clip & { return state.project()->tracks().at(0).clips.at(0); };
    const auto setX = [&](double x) {
        const QJsonObject r = dispatcher.applyOne(
            QStringLiteral("set_transform"),
            {{QStringLiteral("track"), 0}, {QStringLiteral("index"), 0}, {QStringLiteral("x"), x}});
        QVERIFY2(r.value(QStringLiteral("ok")).toBool(), qPrintable(QJsonDocument(r).toJson(QJsonDocument::Compact)));
    };

    state.setAutoKeyEnabled(false);
    state.setPlayheadSeconds(2.0);
    setX(100.0);
    QCOMPARE(clip().transformX.keyframes().size(), 1);
    QCOMPARE(clip().transformX.evaluateAt(0), 100.0);

    state.setAutoKeyEnabled(true);
    state.setPlayheadSeconds(3.0);
    setX(200.0);
    QCOMPARE(clip().transformX.keyframes().size(), 2);

    state.setAutoKeyEnabled(false);
    state.setPlayheadSeconds(1.0);
    setX(50.0);
    QCOMPARE(clip().transformX.keyframes().size(), 3);
    QCOMPARE(clip().transformX.evaluateAt(drift::secondsToUs(1.0) - clip().timelineStart), 50.0);
}

void McpTest::transformLayerTools()
{
    AssetLibrary library;
    AppController state(&library);
    drift::mcp::McpDispatcher dispatcher(&state);
    state.project()->tracks().clear();
    for (const QString &name : {QStringLiteral("top"), QStringLiteral("bottom")}) {
        drift::Track track{.type = drift::TrackType::Text};
        drift::Clip clip;
        clip.id = name;
        clip.name = name;
        clip.type = drift::ClipType::Text;
        clip.timelineDuration = drift::secondsToUs(3.0);
        clip.srcOut = clip.timelineDuration;
        track.clips.append(clip);
        state.project()->tracks().append(track);
    }
    state.project()->ensureTrackIds();
    const auto dump = [](const QJsonObject &r) { return QJsonDocument(r).toJson(QJsonDocument::Compact); };
    const QString top = QStringLiteral("top");
    const QString bottom = QStringLiteral("bottom");
    const int trackCount = state.project()->tracks().size();

    QJsonObject r = dispatcher.applyOne(QStringLiteral("make_transform_layer"),
                                        {{QStringLiteral("clips"), QJsonArray{top, bottom}},
                                         {QStringLiteral("name"), QStringLiteral("Group")}});
    QVERIFY2(r.value(QStringLiteral("ok")).toBool(), dump(r).constData());
    QCOMPARE(r.value(QStringLiteral("track")).toInt(), 0);
    QCOMPARE(r.value(QStringLiteral("span")).toObject().value(QStringLiteral("covers")).toArray(),
             (QJsonArray{1, 2}));
    QCOMPARE(state.project()->tracks().at(0).clips.at(0).name, QStringLiteral("Group"));
    const QString layerClip = r.value(QStringLiteral("clip")).toString();
    // A fresh transform clip has no size keys; it reports the canvas it fills, not 0x0.
    const QVariantMap compact = state.mcp()->compactClip(0, 0, true);
    QCOMPARE(compact.value(QStringLiteral("w")).toDouble(), double(state.project()->width()));
    QCOMPARE(compact.value(QStringLiteral("h")).toDouble(), double(state.project()->height()));

    // Moving the layer reports what it parents; a child's own set_transform says it is parented.
    r = dispatcher.applyOne(QStringLiteral("set_transform"),
                            {{QStringLiteral("clip"), layerClip}, {QStringLiteral("x"), 100.0},
                             {QStringLiteral("w"), 960.0}, {QStringLiteral("h"), 540.0}});
    QVERIFY2(r.value(QStringLiteral("ok")).toBool(), dump(r).constData());
    r = dispatcher.applyOne(QStringLiteral("set_transform"),
                            {{QStringLiteral("clip"), top}, {QStringLiteral("opacity"), 0.5}});
    QCOMPARE(r.value(QStringLiteral("parented")).toArray(), QJsonArray{0});

    // inspect: the layer's scope and span, the covered tracks' parent, the clip's kind.
    const QJsonObject inspect = state.mcp()->inspect({true, false, false, false, -1, -1, QString()});
    const QJsonArray rows = inspect.value(QStringLiteral("tracks")).toArray();
    const QJsonObject layerRow = rows.at(0).toObject();
    QCOMPARE(layerRow.value(QStringLiteral("scope")).toString(), QStringLiteral("range"));
    QCOMPARE(layerRow.value(QStringLiteral("span_end")).toInt(), 2);
    QCOMPARE(layerRow.value(QStringLiteral("items")).toArray().at(0).toObject()
                 .value(QStringLiteral("adjustmentKind")).toString(),
             QStringLiteral("transform"));
    QCOMPARE(rows.at(2).toObject().value(QStringLiteral("transformedBy")).toArray(), QJsonArray{0});

    // Narrow the span, by index and by clip; a bad end names the valid ones.
    r = dispatcher.applyOne(QStringLiteral("set_transform_span"),
                            {{QStringLiteral("track"), 0}, {QStringLiteral("end"), 1}});
    QVERIFY2(r.value(QStringLiteral("ok")).toBool(), dump(r).constData());
    QCOMPARE(r.value(QStringLiteral("span")).toObject().value(QStringLiteral("covers")).toArray(), QJsonArray{1});
    r = dispatcher.applyOne(QStringLiteral("set_transform_span"),
                            {{QStringLiteral("track"), 0}, {QStringLiteral("end_clip"), bottom}});
    QCOMPARE(r.value(QStringLiteral("span")).toObject().value(QStringLiteral("end")).toInt(), 2);
    r = dispatcher.applyOne(QStringLiteral("set_transform_span"),
                            {{QStringLiteral("track"), 0}, {QStringLiteral("end"), 0}});
    QCOMPARE(r.value(QStringLiteral("error")).toString(), QStringLiteral("bad_args"));
    QVERIFY(r.value(QStringLiteral("detail")).toString().contains(QStringLiteral("valid: [1, 2]")));

    // add_track transform, spanning to the track named (numbered before the add). Ending on "top"
    // would cut through the first layer's span, so that is refused; "bottom" nests it.
    r = dispatcher.applyOne(QStringLiteral("add_track"),
                            {{QStringLiteral("type"), QStringLiteral("transform")},
                             {QStringLiteral("span_end"), 1}});
    QCOMPARE(r.value(QStringLiteral("error")).toString(), QStringLiteral("bad_args"));
    QCOMPARE(state.project()->tracks().size(), trackCount + 1);
    r = dispatcher.applyOne(QStringLiteral("add_track"),
                            {{QStringLiteral("type"), QStringLiteral("transform")},
                             {QStringLiteral("span_end"), 2}});
    QVERIFY2(r.value(QStringLiteral("ok")).toBool(), dump(r).constData());
    QVERIFY(!r.value(QStringLiteral("clip")).toString().isEmpty());
    QCOMPARE(r.value(QStringLiteral("span")).toObject().value(QStringLiteral("covers")).toArray(),
             (QJsonArray{2, 3}));
    QCOMPARE(state.project()->tracks().size(), trackCount + 2);
}

// A standalone adjustment grades the canvas, which has no face landmarks or depth map, so these
// effects used to be accepted there and then do nothing.
void McpTest::faceAndDepthEffectsStayOffAdjustmentLayers()
{
    AssetLibrary library;
    AppController state(&library);
    state.addTextClip(QStringLiteral("Hello"), 0.0);
    state.addAdjustmentClip(0.0, 2.0);
    const int adjustmentTrack = state.selectedTrack();
    QVERIFY(state.project()->tracks().at(adjustmentTrack).isAdjustment());
    drift::mcp::McpDispatcher dispatcher(&state);

    QJsonObject r = dispatcher.applyOne(QStringLiteral("add_effect"),
                                        {{QStringLiteral("track"), adjustmentTrack}, {QStringLiteral("index"), 0},
                                         {QStringLiteral("effect"), QStringLiteral("depth.fog")}});
    QCOMPARE(r.value(QStringLiteral("error")).toString(), QStringLiteral("bad_args"));
    QVERIFY(r.value(QStringLiteral("detail")).toString().contains(QStringLiteral("clip")));
    r = dispatcher.applyOne(QStringLiteral("add_effect"),
                            {{QStringLiteral("track"), adjustmentTrack}, {QStringLiteral("index"), 0},
                             {QStringLiteral("effect"), QStringLiteral("adjust.contrast")}});
    QVERIFY(r.value(QStringLiteral("ok")).toBool());

    // On a clip it is still welcome, and a gap drop refuses it instead of making a dud layer.
    const int textTrack = adjustmentTrack == 0 ? 1 : 0;
    QVERIFY(state.effectFitsTrack(textTrack, QStringLiteral("depth.fog")));
    QVERIFY(!state.effectFitsTrack(-1, QStringLiteral("depth.fog")));
}

// These writes used to return ok whatever you sent them: a misspelt key was stored in the project
// as a stray parameter the renderer ignored, so a build could drift for an hour before anyone
// noticed a setting had never taken.
void McpTest::effectParamWritesRejectUnknownKeys()
{
    AssetLibrary library;
    AppController state(&library);
    state.addTextClip(QStringLiteral("Hello"), 0.0);
    drift::mcp::McpDispatcher dispatcher(&state);

    const QJsonObject added = dispatcher.applyOne(
        QStringLiteral("add_effect"),
        {{QStringLiteral("track"), 0}, {QStringLiteral("index"), 0},
         {QStringLiteral("effect"), QStringLiteral("adjust.contrast")}});
    QVERIFY2(added.value(QStringLiteral("ok")).toBool(),
             qPrintable(QJsonDocument(added).toJson(QJsonDocument::Compact)));

    // A real parameter still works.
    const QJsonObject good = dispatcher.applyOne(
        QStringLiteral("set_effect_param"),
        {{QStringLiteral("track"), 0}, {QStringLiteral("index"), 0},
         {QStringLiteral("key"), QStringLiteral("contrast")}, {QStringLiteral("value"), 1.4}});
    QVERIFY2(good.value(QStringLiteral("ok")).toBool(),
             qPrintable(QJsonDocument(good).toJson(QJsonDocument::Compact)));

    // A misspelt one does not.
    const QJsonObject typo = dispatcher.applyOne(
        QStringLiteral("set_effect_param"),
        {{QStringLiteral("track"), 0}, {QStringLiteral("index"), 0},
         {QStringLiteral("key"), QStringLiteral("contrastt")}, {QStringLiteral("value"), 1.4}});
    QCOMPARE(typo.value(QStringLiteral("error")).toString(), QStringLiteral("not_found"));
    QVERIFY2(typo.value(QStringLiteral("detail")).toString().contains(QStringLiteral("contrastt")),
             qPrintable(typo.value(QStringLiteral("detail")).toString()));

    // Neither does a stack index that is not there.
    const QJsonObject badIndex = dispatcher.applyOne(
        QStringLiteral("set_effect_param"),
        {{QStringLiteral("track"), 0}, {QStringLiteral("index"), 7},
         {QStringLiteral("key"), QStringLiteral("contrast")}, {QStringLiteral("value"), 1.4}});
    QCOMPARE(badIndex.value(QStringLiteral("error")).toString(), QStringLiteral("not_found"));

    // And the typo was not left behind in the project.
    const QJsonObject row = state.mcp()->inspect({true, true, false, false, 0, 0, QString()});
    QVERIFY2(!QJsonDocument(row).toJson(QJsonDocument::Compact).contains("contrastt"),
             "the rejected key was stored anyway");
}

void McpTest::unknownOpSuggests()
{
    AssetLibrary library;
    AppController state(&library);
    drift::mcp::McpDispatcher dispatcher(&state);

    const QJsonObject typo = dispatcher.applyOne(QStringLiteral("set_transformx"), {});
    QCOMPARE(typo.value(QStringLiteral("error")).toString(), QStringLiteral("unknown_op"));
    QVERIFY2(typo.value(QStringLiteral("detail")).toString().contains(QStringLiteral("set_transform (canvas)")),
             qPrintable(typo.value(QStringLiteral("detail")).toString()));

    const QJsonObject homepage = dispatcher.applyOne(QStringLiteral("inspect"), {});
    QCOMPARE(homepage.value(QStringLiteral("error")).toString(), QStringLiteral("unknown_op"));
    QVERIFY(homepage.value(QStringLiteral("detail")).toString().contains(QStringLiteral("homepage tool")));

    const QJsonObject nothing = dispatcher.applyOne(QStringLiteral("zzzzqqq"), {});
    QCOMPARE(nothing.value(QStringLiteral("error")).toString(), QStringLiteral("unknown_op"));
    QVERIFY(nothing.value(QStringLiteral("detail")).toString().contains(QStringLiteral("search")));

    QCOMPARE(drift::mcp::nearestOps(QStringLiteral("split-clip")).value(0), QStringLiteral("split_clip"));

    // Same shape from the protocol layer, which rejects unknown names before the handler runs.
    const QJsonValue reply = drift::mcp::handleJsonRpc(
        rpc(QStringLiteral("tools/call"),
            {{QStringLiteral("name"), QStringLiteral("set_transformx")}, {QStringLiteral("arguments"), QJsonObject{}}}),
        {}, [](const QString &, const QJsonObject &) { return QJsonObject{}; });
    const QJsonObject payload = firstTextPayload(reply.toObject().value(QStringLiteral("result")).toObject());
    QCOMPARE(payload.value(QStringLiteral("error")).toString(), QStringLiteral("unknown_op"));
    QVERIFY(payload.value(QStringLiteral("detail")).toString().contains(QStringLiteral("set_transform")));
}

void McpTest::listEffectsCompactAndById()
{
    AssetLibrary library;
    AppController state(&library);
    drift::mcp::McpDispatcher dispatcher(&state);

    const QJsonObject compact = dispatcher.applyOne(QStringLiteral("list_effects"), {});
    QVERIFY(compact.value(QStringLiteral("ok")).toBool());
    const QJsonObject cats = compact.value(QStringLiteral("cats")).toObject();
    QVERIFY(!cats.isEmpty());
    QVERIFY(compact.value(QStringLiteral("n")).toInt() > 0);
    const QByteArray text = QJsonDocument(compact).toJson(QJsonDocument::Compact);
    // Compact means a short line per effect, so the budget grows with the catalog.
    QVERIFY2(text.size() < 150 * compact.value(QStringLiteral("n")).toInt(),
             QByteArray::number(text.size()).constData());
    QVERIFY(!text.contains("\"params\""));

    QStringList ids;
    for (auto it = cats.begin(); it != cats.end(); ++it) {
        for (const QJsonValue &row : it.value().toArray())
            ids.append(row.toObject().value(QStringLiteral("id")).toString());
    }
    QVERIFY(!ids.isEmpty());

    const QJsonObject byId = dispatcher.applyOne(QStringLiteral("list_effects"), {{QStringLiteral("id"), ids.first()}});
    QVERIFY(byId.value(QStringLiteral("ok")).toBool());
    QCOMPARE(byId.value(QStringLiteral("effects")).toArray().size(), 1);
    QCOMPARE(byId.value(QStringLiteral("effects")).toArray().at(0).toObject().value(QStringLiteral("id")).toString(),
             ids.first());

    const QJsonObject byCat = dispatcher.applyOne(QStringLiteral("list_effects"), {{QStringLiteral("cat"), cats.begin().key()}});
    QVERIFY(byCat.value(QStringLiteral("ok")).toBool());
    QCOMPARE(byCat.value(QStringLiteral("effects")).toArray().size(), cats.begin().value().toArray().size());

    const QJsonObject byQ = dispatcher.applyOne(QStringLiteral("list_effects"), {{QStringLiteral("q"), ids.first().left(4)}});
    QVERIFY(byQ.value(QStringLiteral("ok")).toBool());
    QVERIFY(byQ.value(QStringLiteral("n")).toInt() >= 1);

    // Aliases: '.' and '_' are interchangeable and case does not matter.
    QString dotted;
    for (const QString &id : ids) {
        if (id.contains(QLatin1Char('.'))) {
            dotted = id;
            break;
        }
    }
    if (!dotted.isEmpty()) {
        QString alias = dotted;
        alias.replace(QLatin1Char('.'), QLatin1Char('_'));
        const QJsonObject resolved = dispatcher.applyOne(QStringLiteral("list_effects"),
                                                         {{QStringLiteral("id"), alias.toUpper()}});
        QVERIFY2(resolved.value(QStringLiteral("ok")).toBool(), qPrintable(alias));
        QCOMPARE(resolved.value(QStringLiteral("effects")).toArray().at(0).toObject().value(QStringLiteral("id")).toString(),
                 dotted);
    }

    const QString clip = addTextClip(dispatcher);
    const QString typo = ids.first() + QLatin1Char('x');
    const QJsonObject added = dispatcher.applyOne(
        QStringLiteral("add_effect"), {{QStringLiteral("clip"), clip}, {QStringLiteral("effect"), typo}});
    QCOMPARE(added.value(QStringLiteral("error")).toString(), QStringLiteral("not_found"));
    const QString detail = added.value(QStringLiteral("detail")).toString();
    QVERIFY2(detail.contains(QStringLiteral("did you mean")) && detail.contains(ids.first()), qPrintable(detail));
    QVERIFY2(detail.contains(QStringLiteral("list_effects({q:")), qPrintable(detail));

    const QJsonObject unknown = dispatcher.applyOne(QStringLiteral("list_effects"),
                                                    {{QStringLiteral("id"), QStringLiteral("zzzzz")}});
    QCOMPARE(unknown.value(QStringLiteral("error")).toString(), QStringLiteral("not_found"));

    // The same modes exist for the other two catalogs.
    QVERIFY(dispatcher.applyOne(QStringLiteral("list_transitions"), {}).contains(QStringLiteral("cats")));
    QVERIFY(dispatcher.applyOne(QStringLiteral("list_audio_effects"), {}).contains(QStringLiteral("cats")));
}

void McpTest::listEmojiHasIds()
{
    AssetLibrary library;
    AppController state(&library);
    drift::mcp::McpDispatcher dispatcher(&state);

    const QJsonObject unfiltered = dispatcher.applyOne(QStringLiteral("list_emoji"), {});
    QCOMPARE(unfiltered.value(QStringLiteral("error")).toString(), QStringLiteral("bad_args"));

    const QJsonObject smiles = dispatcher.applyOne(QStringLiteral("list_emoji"), {{QStringLiteral("q"), QStringLiteral("smil")}});
    QVERIFY(smiles.value(QStringLiteral("ok")).toBool());
    QVERIFY(smiles.contains(QStringLiteral("groups")));
    const QJsonArray rows = smiles.value(QStringLiteral("emoji")).toArray();
    QVERIFY(rows.size() <= 50);
    for (const QJsonValue &v : rows) {
        const QJsonObject row = v.toObject();
        QVERIFY(!row.value(QStringLiteral("id")).toString().isEmpty());
        QVERIFY(!row.value(QStringLiteral("label")).toString().isEmpty());
        QVERIFY(!row.contains(QStringLiteral("emoji")));
    }

    const QJsonObject fonts = dispatcher.applyOne(QStringLiteral("list_fonts"), {});
    QVERIFY(fonts.value(QStringLiteral("ok")).toBool());
    const QJsonArray fontRows = fonts.value(QStringLiteral("fonts")).toArray();
    QVERIFY(fontRows.size() <= 100);
    for (const QJsonValue &v : fontRows)
        QVERIFY(!v.toObject().value(QStringLiteral("label")).toString().isEmpty());

    const QJsonObject shapes = dispatcher.applyOne(QStringLiteral("list_shapes"), {{QStringLiteral("q"), QStringLiteral("zzzz-none")}});
    QVERIFY(shapes.value(QStringLiteral("ok")).toBool());
    QCOMPARE(shapes.value(QStringLiteral("n")).toInt(), 0);
}

void McpTest::listHistoryLimitAndShort()
{
    AssetLibrary library;
    AppController state(&library);
    drift::mcp::McpDispatcher dispatcher(&state);
    for (const char *text : {"A", "B", "C"})
        QVERIFY(!addTextClip(dispatcher, QLatin1String(text)).isEmpty());

    const QJsonObject all = dispatcher.applyOne(QStringLiteral("list_history"), {});
    QVERIFY(all.value(QStringLiteral("ok")).toBool());
    const QJsonArray entries = all.value(QStringLiteral("entries")).toArray();
    QCOMPARE(entries.size(), 4);
    QCOMPARE(all.value(QStringLiteral("total")).toInt(), 4);
    QCOMPARE(entries.at(0).toObject().value(QStringLiteral("index")).toInt(), 3);
    QCOMPARE(entries.at(3).toObject().value(QStringLiteral("label")).toString(), QStringLiteral("Origin"));
    const QJsonObject newest = entries.at(0).toObject();
    QCOMPARE(newest.value(QStringLiteral("short")).toString().size(), 12);
    QVERIFY(!newest.contains(QStringLiteral("hash")));
    QVERIFY(!newest.contains(QStringLiteral("snapshot")));
    QCOMPARE(all.value(QStringLiteral("hash")).toString().size(), 64);
    QCOMPARE(all.value(QStringLiteral("short")).toString(), all.value(QStringLiteral("hash")).toString().left(12));

    const QJsonObject two = dispatcher.applyOne(QStringLiteral("list_history"), {{QStringLiteral("limit"), 2}});
    QCOMPARE(two.value(QStringLiteral("entries")).toArray().size(), 2);
    QCOMPARE(two.value(QStringLiteral("total")).toInt(), 4);
    QCOMPARE(two.value(QStringLiteral("entries")).toArray().at(1).toObject().value(QStringLiteral("index")).toInt(), 2);
}

void McpTest::applyFailureNotDuplicated()
{
    AssetLibrary library;
    AppController state(&library);
    drift::mcp::McpDispatcher dispatcher(&state);

    const QJsonObject batch = dispatcher.apply(QJsonObject{
        {QStringLiteral("ops"),
         QJsonArray{
             QJsonObject{{QStringLiteral("tool"), QStringLiteral("add_text")},
                         {QStringLiteral("args"), QJsonObject{{QStringLiteral("text"), QStringLiteral("A")}}}},
             QJsonObject{{QStringLiteral("tool"), QStringLiteral("not_real")}},
             QJsonObject{{QStringLiteral("tool"), QStringLiteral("add_text")},
                         {QStringLiteral("args"), QJsonObject{{QStringLiteral("text"), QStringLiteral("B")}}}},
         }},
    });
    QCOMPARE(batch.value(QStringLiteral("error")).toString(), QStringLiteral("apply_failed"));
    QCOMPARE(batch.value(QStringLiteral("stopped")).toInt(), 1);
    QCOMPARE(batch.value(QStringLiteral("tool")).toString(), QStringLiteral("not_real"));
    QCOMPARE(batch.value(QStringLiteral("done")).toArray().size(), 1);
    QCOMPARE(batch.value(QStringLiteral("failed")).toObject().value(QStringLiteral("error")).toString(),
             QStringLiteral("unknown_op"));
    QCOMPARE(dispatcher.inspect({}).value(QStringLiteral("clips")).toInt(), 1);
}

void McpTest::searchFindsOps()
{
    const QJsonObject fade = drift::mcp::searchOps(QStringLiteral("fade"));
    QVERIFY(fade.value(QStringLiteral("ok")).toBool());
    const QJsonArray hits = fade.value(QStringLiteral("hits")).toArray();
    QVERIFY(!hits.isEmpty() && hits.size() <= 8);
    QStringList names;
    for (const QJsonValue &v : hits)
        names.append(v.toObject().value(QStringLiteral("name")).toString());
    QVERIFY2(names.contains(QStringLiteral("set_fade")), qPrintable(names.join(QLatin1Char(' '))));
    QVERIFY(hits.at(0).toObject().value(QStringLiteral("name")).toString().contains(QStringLiteral("fade")));
    QVERIFY(hits.at(0).toObject().contains(QStringLiteral("args")));
    QVERIFY(!hits.at(0).toObject().contains(QStringLiteral("inputSchema")));

    const QJsonObject exact = drift::mcp::searchOps(QStringLiteral("split_clip"), 8, true);
    const QJsonObject first = exact.value(QStringLiteral("hits")).toArray().at(0).toObject();
    QCOMPARE(first.value(QStringLiteral("name")).toString(), QStringLiteral("split_clip"));
    QCOMPARE(first.value(QStringLiteral("toolbox")).toString(), QStringLiteral("timeline"));

    const QJsonObject withSchema = drift::mcp::searchOps(QStringLiteral("snap_clips_to_beats"), 1, true);
    QCOMPARE(withSchema.value(QStringLiteral("hits")).toArray().size(), 1);
    if (withSchema.value(QStringLiteral("n")).toInt() <= 3)
        QVERIFY(withSchema.value(QStringLiteral("hits")).toArray().at(0).toObject().contains(QStringLiteral("inputSchema")));

    QCOMPARE(drift::mcp::searchOps(QStringLiteral("   ")).value(QStringLiteral("error")).toString(), QStringLiteral("bad_args"));

    // toolbox({ops}) reaches across toolboxes.
    const QJsonObject picked = drift::mcp::toolboxPayload({}, {QStringLiteral("set_fade"), QStringLiteral("detect_beats"), QStringLiteral("nope")});
    QVERIFY(picked.value(QStringLiteral("ok")).toBool());
    QCOMPARE(picked.value(QStringLiteral("tools")).toArray().size(), 2);
    QCOMPARE(picked.value(QStringLiteral("unknown")).toArray(), QJsonArray{QStringLiteral("nope")});
    QCOMPARE(drift::mcp::toolboxPayload({}).value(QStringLiteral("error")).toString(), QStringLiteral("bad_args"));
}

void McpTest::captureBeyondEndFlags()
{
    AssetLibrary library;
    AppController state(&library);
    state.addTextClip(QStringLiteral("Hello"), 0.0);
    const double dur = state.durationSeconds();
    QVERIFY(dur > 0.0);

    const QJsonObject result = state.mcp()->captureFrame(dur + 100.0, false);
    if (result.value(QStringLiteral("isError")).toBool())
        QSKIP("Compositor could not produce a frame in this environment");
    const QJsonObject meta = firstTextPayload(result);
    QCOMPARE(meta.value(QStringLiteral("beyond_end")).toBool(), true);
    QCOMPARE(meta.value(QStringLiteral("dur")).toDouble(), dur);

    const QJsonObject inside = state.mcp()->captureFrame(0.0, false);
    QVERIFY(!firstTextPayload(inside).contains(QStringLiteral("beyond_end")));
}

void McpTest::previewViewTools()
{
    AssetLibrary library;
    AppController state(&library);
    drift::mcp::McpDispatcher dispatcher(&state);
    auto call = [&](const QJsonObject &args) {
        return dispatcher.applyOne(QStringLiteral("set_preview_view"), args);
    };

    QCOMPARE(state.mcp()->inspect(false).value(QStringLiteral("preview_mode")).toString(), QStringLiteral("2d"));

    const QJsonObject on = call({{QStringLiteral("mode"), QStringLiteral("3d")}});
    QVERIFY(on.value(QStringLiteral("ok")).toBool());
    QCOMPARE(on.value(QStringLiteral("mode")).toString(), QStringLiteral("3d"));
    QVERIFY(state.preview()->viewport3dOpen());
    QCOMPARE(state.mcp()->inspect(false).value(QStringLiteral("preview_mode")).toString(), QStringLiteral("3d"));

    const QJsonObject moved = call({{QStringLiteral("axis"), QStringLiteral("top")},
                                    {QStringLiteral("orbit"), QJsonArray{30, 0}},
                                    {QStringLiteral("dolly"), 2}});
    QVERIFY(moved.value(QStringLiteral("ok")).toBool());
    QVERIFY(moved.value(QStringLiteral("pitch")).toDouble() > 80.0);
    QVERIFY(moved.value(QStringLiteral("yaw")).toDouble() != 0.0);

    const QJsonObject lt = call({{QStringLiteral("look_through"), true}});
    QCOMPARE(lt.value(QStringLiteral("look_through")).toBool(), true);
    QCOMPARE(state.mcp()->inspect(false).value(QStringLiteral("look_through")).toBool(), true);

    const QJsonObject back = call({{QStringLiteral("mode"), QStringLiteral("2d")}, {QStringLiteral("reset"), true}});
    QCOMPARE(back.value(QStringLiteral("mode")).toString(), QStringLiteral("3d"));
    QCOMPARE(back.value(QStringLiteral("look_through")).toBool(), false);

    for (const QJsonObject &bad : {QJsonObject{{QStringLiteral("mode"), QStringLiteral("4d")}},
                                   QJsonObject{{QStringLiteral("axis"), QStringLiteral("up")}},
                                   QJsonObject{{QStringLiteral("orbit"), QJsonArray{1}}},
                                   QJsonObject{{QStringLiteral("pan"), QJsonArray{1, 2, 3}}}})
        QCOMPARE(call(bad).value(QStringLiteral("error")).toString(), QStringLiteral("bad_args"));
    QVERIFY(state.preview()->viewport3dOpen());

    QVERIFY(dispatcher.capture({{QStringLiteral("view"), QStringLiteral("sideways")}})
                .value(QStringLiteral("isError")).toBool());

    state.addTextClip(QStringLiteral("Hello"), 0.0);
    const QJsonObject shot = state.mcp()->captureFrame(0.0, false, true);
    if (shot.value(QStringLiteral("isError")).toBool())
        QSKIP("Compositor could not produce a frame in this environment");
    QCOMPARE(firstTextPayload(shot).value(QStringLiteral("view")).toString(), QStringLiteral("editor3d"));
}

namespace {

// Four visually distinct shots of three seconds each: moving test pattern, colour bars, a
// Mandelbrot zoom, then flat blue. Scene changes at 3, 6 and 9 s.
bool writeFourShotClip(const QString &path)
{
    return runFfmpeg({QStringLiteral("-f"), QStringLiteral("lavfi"), QStringLiteral("-i"),
                      QStringLiteral("testsrc2=size=320x180:rate=30:duration=3"),
                      QStringLiteral("-f"), QStringLiteral("lavfi"), QStringLiteral("-i"),
                      QStringLiteral("smptebars=size=320x180:rate=30:duration=3"),
                      QStringLiteral("-t"), QStringLiteral("3"), QStringLiteral("-f"),
                      QStringLiteral("lavfi"), QStringLiteral("-i"),
                      QStringLiteral("mandelbrot=size=320x180:rate=30"),
                      QStringLiteral("-f"), QStringLiteral("lavfi"), QStringLiteral("-i"),
                      QStringLiteral("color=c=blue:size=320x180:rate=30:duration=3"),
                      QStringLiteral("-f"), QStringLiteral("lavfi"), QStringLiteral("-i"),
                      QStringLiteral("sine=frequency=440:beep_factor=4:sample_rate=48000:duration=12"),
                      QStringLiteral("-filter_complex"),
                      QStringLiteral("[0:v][1:v][2:v][3:v]concat=n=4:v=1:a=0[v]"),
                      QStringLiteral("-map"), QStringLiteral("[v]"), QStringLiteral("-map"),
                      QStringLiteral("4:a"), QStringLiteral("-c:v"), QStringLiteral("libx264"),
                      QStringLiteral("-preset"), QStringLiteral("ultrafast"),
                      QStringLiteral("-pix_fmt"), QStringLiteral("yuv420p"), QStringLiteral("-c:a"),
                      QStringLiteral("aac"), QStringLiteral("-shortest"), path});
}

QJsonObject firstText(const QJsonObject &raw)
{
    const QJsonArray content = raw.value(QStringLiteral("content")).toArray();
    for (const QJsonValue &v : content) {
        const QJsonObject block = v.toObject();
        if (block.value(QStringLiteral("type")).toString() == QLatin1String("text"))
            return QJsonDocument::fromJson(block.value(QStringLiteral("text")).toString().toUtf8()).object();
    }
    return raw;
}

QJsonObject imageBlock(const QJsonObject &raw)
{
    for (const QJsonValue &v : raw.value(QStringLiteral("content")).toArray()) {
        const QJsonObject block = v.toObject();
        if (block.value(QStringLiteral("type")).toString() == QLatin1String("image"))
            return block;
    }
    return {};
}

bool nearAny(const QJsonArray &frames, double target, double tolerance)
{
    for (const QJsonValue &v : frames) {
        if (qAbs(v.toObject().value(QStringLiteral("t")).toDouble() - target) <= tolerance)
            return true;
    }
    return false;
}

} // namespace

void McpTest::framesUniformReturnsN()
{
    AssetLibrary library;
    AppController state(&library);
    state.addTextClip(QStringLiteral("Hello"), 0.0);
    drift::mcp::McpDispatcher dispatcher(&state);

    const QJsonObject raw = dispatcher.frames({{QStringLiteral("sample"), QStringLiteral("uniform")},
                                               {QStringLiteral("n"), 6},
                                               {QStringLiteral("start"), 0},
                                               {QStringLiteral("end"), 3}});
    if (raw.value(QStringLiteral("isError")).toBool())
        QSKIP("Compositor could not produce a frame in this environment");
    const QJsonObject meta = firstText(raw);
    const QJsonArray frames = meta.value(QStringLiteral("frames")).toArray();
    QCOMPARE(frames.size(), 6);
    QCOMPARE(meta.value(QStringLiteral("grid")).toString(), QStringLiteral("3x2"));
    QCOMPARE(imageBlock(raw).value(QStringLiteral("mimeType")).toString(), QStringLiteral("image/jpeg"));
    QCOMPARE(frames.at(0).toObject().value(QStringLiteral("t")).toDouble(), 0.0);
    double last = -1.0;
    for (const QJsonValue &v : frames) {
        const double t = v.toObject().value(QStringLiteral("t")).toDouble();
        QVERIFY(t > last);
        last = t;
    }
    QVERIFY(meta.value(QStringLiteral("w")).toInt() <= 1456);
}

void McpTest::framesChangesDedupesFourShotClip()
{
    // The isError guard below is not enough here: a compositor that cannot draw still answers,
    // with the same blank frame at every sample, and the changes sampler dedupes those down to
    // the single frame this used to fail on. Nothing about dedupe is observable without one.
    if (!GpuCompositor::isAvailable())
        QSKIP("No GPU compositor available");
    if (ffmpegPath().isEmpty())
        QSKIP("ffmpeg not available to generate a test clip");
    QTemporaryDir dir;
    const QString source = dir.filePath(QStringLiteral("shots.mp4"));
    QVERIFY(writeFourShotClip(source));

    AssetLibrary library;
    AppController state(&library);
    drift::mcp::McpDispatcher dispatcher(&state);
    QVERIFY(!importAndPlace(dispatcher, source, 0.0).isEmpty());

    const QJsonObject raw = dispatcher.frames({{QStringLiteral("sample"), QStringLiteral("changes")},
                                               {QStringLiteral("n"), 12}});
    if (raw.value(QStringLiteral("isError")).toBool())
        QSKIP("Compositor could not produce a frame in this environment");
    const QJsonObject meta = firstText(raw);
    const QJsonArray frames = meta.value(QStringLiteral("frames")).toArray();
    QVERIFY2(frames.size() >= 4 && frames.size() <= 8,
             qPrintable(QJsonDocument(frames).toJson(QJsonDocument::Compact)));
    QVERIFY(meta.value(QStringLiteral("skipped")).toInt() >= 30);
    QVERIFY(nearAny(frames, 3.0, 0.5));
    QVERIFY(nearAny(frames, 6.0, 0.5));
    QVERIFY(nearAny(frames, 9.0, 0.5));
    QCOMPARE(frames.at(0).toObject().value(QStringLiteral("diff")).toInt(), 0);
}

void McpTest::framesAtRendersExactTimes()
{
    AssetLibrary library;
    AppController state(&library);
    state.addTextClip(QStringLiteral("Hello"), 0.0);
    drift::mcp::McpDispatcher dispatcher(&state);
    QVERIFY(dispatcher.applyOne(QStringLiteral("set_duration"), {{QStringLiteral("track"), 0}, {QStringLiteral("index"), 0}, {QStringLiteral("duration"), 12}}).value(QStringLiteral("ok")).toBool());

    const QJsonObject raw = dispatcher.frames({{QStringLiteral("at"), QJsonArray{1, 5, 10.5}}});
    if (raw.value(QStringLiteral("isError")).toBool())
        QSKIP("Compositor could not produce a frame in this environment");
    const QJsonObject meta = firstText(raw);
    QCOMPARE(meta.value(QStringLiteral("sample")).toString(), QStringLiteral("at"));
    const QJsonArray frames = meta.value(QStringLiteral("frames")).toArray();
    QCOMPARE(frames.size(), 3);
    QCOMPARE(frames.at(2).toObject().value(QStringLiteral("t")).toDouble(), 10.5);
}

void McpTest::framesClipModeReportsSourceAndTimeline()
{
    if (ffmpegPath().isEmpty())
        QSKIP("ffmpeg not available to generate a test clip");
    QTemporaryDir dir;
    const QString source = dir.filePath(QStringLiteral("shots.mp4"));
    QVERIFY(writeFourShotClip(source));

    AssetLibrary library;
    AppController state(&library);
    drift::mcp::McpDispatcher dispatcher(&state);
    const QString clip = importAndPlace(dispatcher, source, 2.0);
    QVERIFY(!clip.isEmpty());
    QVERIFY(dispatcher.applyOne(QStringLiteral("set_trim"),
                                {{QStringLiteral("clip"), clip}, {QStringLiteral("in"), 1.0},
                                 {QStringLiteral("out"), 11.0}})
                .value(QStringLiteral("ok")).toBool());

    const QJsonObject raw = dispatcher.frames({{QStringLiteral("clip"), clip},
                                               {QStringLiteral("sample"), QStringLiteral("uniform")},
                                               {QStringLiteral("n"), 4}});
    QVERIFY2(!raw.value(QStringLiteral("isError")).toBool(),
             qPrintable(QJsonDocument(firstText(raw)).toJson(QJsonDocument::Compact)));
    const QJsonObject meta = firstText(raw);
    QCOMPARE(meta.value(QStringLiteral("space")).toString(), QStringLiteral("source"));
    const QJsonObject first = meta.value(QStringLiteral("frames")).toArray().at(0).toObject();
    QCOMPARE(first.value(QStringLiteral("t")).toDouble(), 1.0);
    QCOMPARE(first.value(QStringLiteral("tl")).toDouble(), 2.0);
}

void McpTest::framesReturnPathWritesJpeg()
{
    QStandardPaths::setTestModeEnabled(true);
    AssetLibrary library;
    AppController state(&library);
    state.addTextClip(QStringLiteral("Hello"), 0.0);
    drift::mcp::McpDispatcher dispatcher(&state);

    const QJsonObject raw = dispatcher.frames({{QStringLiteral("sample"), QStringLiteral("uniform")},
                                               {QStringLiteral("n"), 2},
                                               {QStringLiteral("return"), QStringLiteral("path")}});
    if (raw.value(QStringLiteral("isError")).toBool())
        QSKIP("Compositor could not produce a frame in this environment");
    const QJsonObject meta = firstText(raw);
    const QString path = meta.value(QStringLiteral("path")).toString();
    QVERIFY(QFile::exists(path));
    const QImage sheet(path);
    QCOMPARE(sheet.width(), meta.value(QStringLiteral("w")).toInt());
    QCOMPARE(sheet.height(), meta.value(QStringLiteral("h")).toInt());
    QFile::remove(path);
}

void McpTest::activityPeaksLandOnCuts()
{
    if (ffmpegPath().isEmpty())
        QSKIP("ffmpeg not available to generate a test clip");
    QTemporaryDir dir;
    const QString source = dir.filePath(QStringLiteral("shots.mp4"));
    QVERIFY(writeFourShotClip(source));

    AssetLibrary library;
    AppController state(&library);
    drift::mcp::McpDispatcher dispatcher(&state);
    QVERIFY(!importAndPlace(dispatcher, source, 0.0).isEmpty());

    const QJsonObject reply = dispatcher.activity({{QStringLiteral("samples"), 120},
                                                   {QStringLiteral("peaks"), 3}});
    if (!reply.value(QStringLiteral("ok")).toBool()
        && reply.value(QStringLiteral("error")).toString() == QLatin1String("capture_failed"))
        QSKIP("Compositor could not produce a frame in this environment");
    QVERIFY2(reply.value(QStringLiteral("ok")).toBool(),
             qPrintable(QJsonDocument(reply).toJson(QJsonDocument::Compact)));
    QCOMPARE(reply.value(QStringLiteral("content")).toArray().size(), 120);
    QCOMPARE(reply.value(QStringLiteral("audio")).toArray().size(), 120);
    const double step = reply.value(QStringLiteral("step")).toDouble();
    const QJsonArray peaks = reply.value(QStringLiteral("peaks")).toArray();
    QCOMPARE(peaks.size(), 3);
    for (double cut : {3.0, 6.0, 9.0}) {
        bool found = false;
        for (const QJsonValue &v : peaks)
            found = found || qAbs(v.toObject().value(QStringLiteral("t")).toDouble() - cut) <= step + 0.001;
        QVERIFY2(found, qPrintable(QJsonDocument(peaks).toJson(QJsonDocument::Compact)));
    }
}

void McpTest::activityClipModeSkipsAudioWhenAsked()
{
    if (ffmpegPath().isEmpty())
        QSKIP("ffmpeg not available to generate a test clip");
    QTemporaryDir dir;
    const QString source = dir.filePath(QStringLiteral("shots.mp4"));
    QVERIFY(writeFourShotClip(source));

    AssetLibrary library;
    AppController state(&library);
    drift::mcp::McpDispatcher dispatcher(&state);
    const QString clip = importAndPlace(dispatcher, source, 0.0);
    QVERIFY(!clip.isEmpty());

    const QJsonObject reply = dispatcher.activity({{QStringLiteral("clip"), clip},
                                                   {QStringLiteral("samples"), 24},
                                                   {QStringLiteral("audio"), false}});
    QVERIFY2(reply.value(QStringLiteral("ok")).toBool(),
             qPrintable(QJsonDocument(reply).toJson(QJsonDocument::Compact)));
    QCOMPARE(reply.value(QStringLiteral("space")).toString(), QStringLiteral("source"));
    QVERIFY(!reply.contains(QStringLiteral("audio")));
    QCOMPARE(reply.value(QStringLiteral("content")).toArray().size(), 24);
}

void McpTest::waveformImageReturnsPngAndSummary()
{
    if (ffmpegPath().isEmpty())
        QSKIP("ffmpeg not available to generate a test clip");
    QTemporaryDir dir;
    const QString source = dir.filePath(QStringLiteral("tone.wav"));
    QVERIFY(writeHalfSilentTone(source));

    AssetLibrary library;
    AppController state(&library);
    drift::mcp::McpDispatcher dispatcher(&state);
    QVERIFY(!importAndPlace(dispatcher, source, 0.0).isEmpty());

    const QJsonObject raw = dispatcher.applyOne(QStringLiteral("get_waveform"),
                                                {{QStringLiteral("start"), 0},
                                                 {QStringLiteral("duration"), 4},
                                                 {QStringLiteral("image"), true},
                                                 {QStringLiteral("spectrogram"), true}});
    QVERIFY2(raw.contains(QStringLiteral("content")),
             qPrintable(QJsonDocument(raw).toJson(QJsonDocument::Compact)));
    QCOMPARE(raw.value(QStringLiteral("content")).toArray().size(), 2);
    QCOMPARE(imageBlock(raw).value(QStringLiteral("mimeType")).toString(), QStringLiteral("image/png"));
    const QJsonObject meta = firstText(raw);
    QCOMPARE(meta.value(QStringLiteral("buckets")).toInt(), 50);
    const QJsonArray silence = meta.value(QStringLiteral("silence")).toArray();
    QCOMPARE(silence.size(), 1);
    const double silentStart = silence.at(0).toObject().value(QStringLiteral("start")).toDouble();
    QVERIFY2(silentStart >= 1.9 && silentStart <= 2.2, qPrintable(QString::number(silentStart)));
    QVERIFY(meta.value(QStringLiteral("image")).toObject().value(QStringLiteral("lanes")).toArray().contains(QStringLiteral("spectrogram")));
}

void McpTest::applyRejectsWaveformImage()
{
    AssetLibrary library;
    AppController state(&library);
    drift::mcp::McpDispatcher dispatcher(&state);
    const QJsonObject reply = dispatcher.apply(
        {{QStringLiteral("ops"),
          QJsonArray{QJsonObject{{QStringLiteral("tool"), QStringLiteral("get_waveform")},
                                 {QStringLiteral("args"), QJsonObject{{QStringLiteral("start"), 0},
                                                                      {QStringLiteral("duration"), 1},
                                                                      {QStringLiteral("image"), true}}}}}}});
    QVERIFY(!reply.value(QStringLiteral("ok")).toBool());
    QCOMPARE(reply.value(QStringLiteral("failed")).toObject().value(QStringLiteral("error")).toString(),
             QStringLiteral("bad_args"));
}

void McpTest::toolboxEndpointAllowsFramesAndActivity()
{
    AssetLibrary library;
    AppController state(&library);
    drift::mcp::McpDispatcher dispatcher(&state);
    const auto handler = [&dispatcher](const QString &name, const QJsonObject &args) {
        if (name == QLatin1String("activity"))
            return drift::mcp::textResult(dispatcher.activity(args));
        return drift::mcp::textResult(dispatcher.applyOne(name, args));
    };
    const QJsonObject request{{QStringLiteral("jsonrpc"), QStringLiteral("2.0")},
                              {QStringLiteral("id"), 1},
                              {QStringLiteral("method"), QStringLiteral("tools/call")},
                              {QStringLiteral("params"),
                               QJsonObject{{QStringLiteral("name"), QStringLiteral("activity")},
                                           {QStringLiteral("arguments"), QJsonObject{}}}}};
    const QJsonObject response =
        drift::mcp::handleJsonRpc(request, QStringLiteral("scene"), handler).toObject();
    const QJsonObject result = firstText(response.value(QStringLiteral("result")).toObject());
    QVERIFY(result.value(QStringLiteral("error")).toString() != QLatin1String("wrong_endpoint"));
}

void McpTest::listScenesExposesThumb()
{
    if (ffmpegPath().isEmpty())
        QSKIP("ffmpeg not available to generate a test clip");
    QTemporaryDir dir;
    const QString source = dir.filePath(QStringLiteral("shots.mp4"));
    QVERIFY(writeFourShotClip(source));

    AssetLibrary library;
    AppController state(&library);
    drift::mcp::McpDispatcher dispatcher(&state);
    const QString clip = importAndPlace(dispatcher, source, 0.0);
    QVERIFY(!clip.isEmpty());

    const QJsonObject started = dispatcher.applyOne(QStringLiteral("detect_scenes"),
                                                    {{QStringLiteral("clip"), clip}});
    QVERIFY2(started.value(QStringLiteral("ok")).toBool(),
             qPrintable(QJsonDocument(started).toJson(QJsonDocument::Compact)));
    QTRY_VERIFY_WITH_TIMEOUT(
        !state.mcp()->inspect(false, -1, true, false).value(QStringLiteral("jobs")).toObject()
             .value(QStringLiteral("sceneDetect")).toObject().value(QStringLiteral("active")).toBool()
            && dispatcher.applyOne(QStringLiteral("list_scenes"), {}).value(QStringLiteral("ok")).toBool(),
        30000);

    const QJsonObject scenes = dispatcher.applyOne(QStringLiteral("list_scenes"), {});
    const QJsonArray rows = scenes.value(QStringLiteral("scenes")).toArray();
    QVERIFY(rows.size() >= 3);
    for (const QJsonValue &v : rows) {
        const QJsonObject row = v.toObject();
        const double thumb = row.value(QStringLiteral("thumb")).toDouble();
        QVERIFY(thumb >= row.value(QStringLiteral("start")).toDouble());
        QVERIFY(thumb <= row.value(QStringLiteral("end")).toDouble());
        const double tl = row.value(QStringLiteral("timeline_thumb")).toDouble();
        QVERIFY(tl >= row.value(QStringLiteral("timeline_start")).toDouble() - 0.001);
        QVERIFY(tl <= row.value(QStringLiteral("timeline_end")).toDouble() + 0.001);
    }

    const QJsonObject raw = dispatcher.frames({{QStringLiteral("sample"), QStringLiteral("scenes")}});
    if (raw.value(QStringLiteral("isError")).toBool())
        QSKIP("Compositor could not produce a frame in this environment");
    const QJsonObject meta = firstText(raw);
    const QJsonArray frames = meta.value(QStringLiteral("frames")).toArray();
    QCOMPARE(frames.size(), rows.size());
    QVERIFY(!meta.contains(QStringLiteral("unscanned")));
    for (int i = 0; i < frames.size(); ++i)
        QCOMPARE(frames.at(i).toObject().value(QStringLiteral("scene")).toInt(), i);
}

void McpTest::sceneOpsAcceptClipRef()
{
    if (ffmpegPath().isEmpty())
        QSKIP("ffmpeg not available to generate a test clip");
    QTemporaryDir dir;
    const QString source = dir.filePath(QStringLiteral("shots.mp4"));
    QVERIFY(writeFourShotClip(source));

    AssetLibrary library;
    AppController state(&library);
    drift::mcp::McpDispatcher dispatcher(&state);
    const QString scanned = importAndPlace(dispatcher, source, 0.0);
    const QString other = importAndPlace(dispatcher, source, 12.0);
    QVERIFY(!scanned.isEmpty() && !other.isEmpty());
    QVERIFY(dispatcher.applyOne(QStringLiteral("set_trim"),
                                {{QStringLiteral("clip"), other}, {QStringLiteral("in"), 6.0},
                                 {QStringLiteral("out"), 12.0}})
                .value(QStringLiteral("ok")).toBool());

    QVERIFY(dispatcher.applyOne(QStringLiteral("detect_scenes"), {{QStringLiteral("clip"), scanned}})
                .value(QStringLiteral("ok")).toBool());
    QTRY_VERIFY_WITH_TIMEOUT(
        dispatcher.applyOne(QStringLiteral("list_scenes"), {}).value(QStringLiteral("ok")).toBool(), 30000);

    const QJsonObject described = dispatcher.applyOne(QStringLiteral("describe_clip"), {{QStringLiteral("clip"), scanned}});
    QVERIFY(described.value(QStringLiteral("ok")).toBool());
    QCOMPARE(described.value(QStringLiteral("clip")).toString(), scanned);
    QVERIFY(!described.contains(QStringLiteral("ignored")));

    const QJsonObject unscanned = dispatcher.applyOne(QStringLiteral("describe_clip"), {{QStringLiteral("clip"), other}});
    QVERIFY(!unscanned.value(QStringLiteral("ok")).toBool());
    QCOMPARE(unscanned.value(QStringLiteral("error")).toString(), QStringLiteral("not_found"));
    QVERIFY(unscanned.value(QStringLiteral("detail")).toString().contains(other));

    const QJsonObject listed = dispatcher.applyOne(QStringLiteral("list_scenes"), {{QStringLiteral("clip"), other}});
    QVERIFY(!listed.value(QStringLiteral("ok")).toBool());

    QVERIFY(dispatcher.applyOne(QStringLiteral("detect_scenes"), {{QStringLiteral("clip"), other}})
                .value(QStringLiteral("ok")).toBool());
    QTRY_VERIFY_WITH_TIMEOUT(
        dispatcher.applyOne(QStringLiteral("list_scenes"), {{QStringLiteral("clip"), other}}).value(QStringLiteral("ok")).toBool(), 30000);
    const QJsonObject first = dispatcher.applyOne(QStringLiteral("list_scenes"), {{QStringLiteral("clip"), scanned}});
    QVERIFY2(first.value(QStringLiteral("ok")).toBool(),
             qPrintable(QJsonDocument(first).toJson(QJsonDocument::Compact)));
    QCOMPARE(first.value(QStringLiteral("clip")).toString(), scanned);
    QVERIFY(first.value(QStringLiteral("total")).toInt() >= 3);
}

// Emoji, stickers, shapes, Lottie and 3D models all map onto one track type. Adding two at the
// same moment used to push the second down the timeline to the next free gap, so a graphic quietly
// appeared somewhere other than where it was asked for. They should stack instead.
// The crop window lives in normalised source coordinates, where the two axes are different lengths
// in pixels. Relating them by the target aspect alone treated them as square: the written box came
// out square by arithmetic, the picture was stretched, and a 4K source was blown up about 3x for a
// 9:16 request. The box has to keep the source's own aspect, and the caller has to be told how hard
// the crop is pushing the source.
void McpTest::autoReframeKeepsTheSourceAspectAndReportsItsScale()
{
    if (ffmpegPath().isEmpty())
        QSKIP("ffmpeg not available to generate a test clip");
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString source = dir.filePath(QStringLiteral("wide.mp4"));
    QVERIFY(runFfmpeg({QStringLiteral("-f"), QStringLiteral("lavfi"), QStringLiteral("-i"),
                       QStringLiteral("testsrc2=size=3840x2160:rate=30:duration=1"),
                       QStringLiteral("-c:v"), QStringLiteral("libx264"),
                       QStringLiteral("-preset"), QStringLiteral("ultrafast"),
                       QStringLiteral("-pix_fmt"), QStringLiteral("yuv420p"), source}));

    AssetLibrary library;
    AppController state(&library);
    drift::mcp::McpDispatcher dispatcher(&state);
    const QString clip = importAndPlace(dispatcher, source, 0.0);
    QVERIFY(!clip.isEmpty());

    const QJsonObject reframed = dispatcher.applyOne(
        QStringLiteral("auto_reframe"),
        {{QStringLiteral("clip"), clip}, {QStringLiteral("aspect"), 0.5625},
         {QStringLiteral("mode"), QStringLiteral("center")}});
    QVERIFY2(reframed.value(QStringLiteral("ok")).toBool(),
             qPrintable(QJsonDocument(reframed).toJson(QJsonDocument::Compact)));

    // A 9:16 slice of a 4K frame is still about 730 px wide, which is more than the 608 px the
    // fitted window needs — so this crop is a downscale and the picture stays sharp. (The same
    // crop of a 1080p source genuinely is an upscale, and the reply says so.)
    QVERIFY2(reframed.contains(QStringLiteral("scale")), "the reply should say how far the crop pushes the source");
    QVERIFY2(!reframed.value(QStringLiteral("upscaled")).toBool(),
             qPrintable(QStringLiteral("scale %1").arg(reframed.value(QStringLiteral("scale")).toDouble())));

    const QJsonObject keys = dispatcher.applyOne(
        QStringLiteral("list_keyframes"),
        {{QStringLiteral("clip"), clip}, {QStringLiteral("prop"), QStringLiteral("width")}});
    const QJsonObject heights = dispatcher.applyOne(
        QStringLiteral("list_keyframes"),
        {{QStringLiteral("clip"), clip}, {QStringLiteral("prop"), QStringLiteral("height")}});
    QVERIFY(keys.value(QStringLiteral("ok")).toBool() && heights.value(QStringLiteral("ok")).toBool());
    const QJsonArray ws = keys.value(QStringLiteral("keys")).toArray();
    const QJsonArray hs = heights.value(QStringLiteral("keys")).toArray();
    QVERIFY(!ws.isEmpty() && ws.size() == hs.size());

    for (int i = 0; i < ws.size(); ++i) {
        const double w = ws.at(i).toObject().value(QStringLiteral("value")).toDouble();
        const double h = hs.at(i).toObject().value(QStringLiteral("value")).toDouble();
        QVERIFY(w > 0.0 && h > 0.0);
        // The source is 16:9; anything else means the picture is being stretched.
        QVERIFY2(qAbs(w / h - 16.0 / 9.0) < 0.02,
                 qPrintable(QStringLiteral("box %1x%2 has aspect %3, not the source's 1.778")
                                .arg(w).arg(h).arg(w / h)));
    }
}

void McpTest::graphicsAtTheSameTimeStackOnTheirOwnLanes()
{
    AssetLibrary library;
    AppController state(&library);
    drift::mcp::McpDispatcher dispatcher(&state);

    const QJsonObject shape = dispatcher.applyOne(
        QStringLiteral("add_shape"),
        {{QStringLiteral("shape"), QStringLiteral("circle")}, {QStringLiteral("at"), 2.0}});
    QVERIFY2(shape.value(QStringLiteral("ok")).toBool(),
             qPrintable(QJsonDocument(shape).toJson(QJsonDocument::Compact)));
    const QJsonObject second = dispatcher.applyOne(
        QStringLiteral("add_shape"),
        {{QStringLiteral("shape"), QStringLiteral("star")}, {QStringLiteral("at"), 2.0}});
    QVERIFY2(second.value(QStringLiteral("ok")).toBool(),
             qPrintable(QJsonDocument(second).toJson(QJsonDocument::Compact)));

    const QJsonObject rows = state.mcp()->inspect(true, -1, true, false);
    QList<double> starts;
    QSet<int> lanes;
    for (const QJsonValue &track : rows.value(QStringLiteral("tracks")).toArray()) {
        const QJsonObject t = track.toObject();
        for (const QJsonValue &item : t.value(QStringLiteral("items")).toArray()) {
            if (item.toObject().value(QStringLiteral("kind")).toString() != QLatin1String("shape"))
                continue;
            starts.append(item.toObject().value(QStringLiteral("start")).toDouble());
            lanes.insert(t.value(QStringLiteral("i")).toInt());
        }
    }
    QCOMPARE(starts.size(), 2);
    for (const double start : starts) {
        QVERIFY2(qAbs(start - 2.0) < 1e-6,
                 qPrintable(QStringLiteral("a shape landed at %1 instead of 2.0").arg(start)));
    }
    QVERIFY2(lanes.size() == 2,
             qPrintable(QStringLiteral("expected two lanes, got %1").arg(lanes.size())));
}

void McpTest::addEffectReportsHost()
{
    AssetLibrary library;
    AppController state(&library);
    state.addTextClip(QStringLiteral("Hello"), 0.0);
    drift::mcp::McpDispatcher dispatcher(&state);
    const QJsonObject before = state.mcp()->inspect(false, -1, false, false);

    const QJsonObject added = dispatcher.applyOne(
        QStringLiteral("add_effect"),
        {{QStringLiteral("track"), 0}, {QStringLiteral("index"), 0}, {QStringLiteral("effect"), QStringLiteral("stylize_vignette")}});
    QVERIFY2(added.value(QStringLiteral("ok")).toBool(),
             qPrintable(QJsonDocument(added).toJson(QJsonDocument::Compact)));
    QCOMPARE(added.value(QStringLiteral("effect")).toString(), QStringLiteral("stylize.vignette"));
    QCOMPARE(added.value(QStringLiteral("index")).toInt(), 0);

    const QJsonObject after = state.mcp()->inspect(false, -1, false, false);
    const bool newLane = after.value(QStringLiteral("tracks")).toArray().size()
                         > before.value(QStringLiteral("tracks")).toArray().size();
    QCOMPARE(added.contains(QStringLiteral("host")), newLane);
    if (newLane) {
        const QJsonObject host = added.value(QStringLiteral("host")).toObject();
        QCOMPARE(host.value(QStringLiteral("kind")).toString(), QStringLiteral("adjustment"));
        QVERIFY(!host.value(QStringLiteral("clip")).toString().isEmpty());
        const QJsonObject row = state.mcp()->inspect({true, true, false, false, -1, -1,
                                                  host.value(QStringLiteral("clip")).toString()});
        QVERIFY(row.value(QStringLiteral("ok")).toBool());
    }
}

// The agent-facing half of the same defect: through MCP a split clip used to come back with the
// grade on the head only, and the caller had no way to see it except by rendering a still.
void McpTest::splitClipKeepsEffectsOnBothHalves()
{
    AssetLibrary library;
    AppController state(&library);
    state.addTextClip(QStringLiteral("Hello"), 0.0);
    drift::mcp::McpDispatcher dispatcher(&state);

    const QJsonObject added = dispatcher.applyOne(
        QStringLiteral("add_effect"),
        {{QStringLiteral("track"), 0}, {QStringLiteral("index"), 0},
         {QStringLiteral("effect"), QStringLiteral("stylize_vignette")}});
    QVERIFY2(added.value(QStringLiteral("ok")).toBool(),
             qPrintable(QJsonDocument(added).toJson(QJsonDocument::Compact)));

    const double splitAt = drift::usToSeconds(state.project()->tracks().at(0).clips.at(0).timelineEnd()) / 2.0;
    const QJsonObject split = dispatcher.applyOne(
        QStringLiteral("split_clip"),
        {{QStringLiteral("track"), 0}, {QStringLiteral("index"), 0}, {QStringLiteral("at"), splitAt}});
    QVERIFY2(split.value(QStringLiteral("ok")).toBool(),
             qPrintable(QJsonDocument(split).toJson(QJsonDocument::Compact)));

    for (const QJsonValue &id : split.value(QStringLiteral("clips")).toArray()) {
        const QJsonObject row = state.mcp()->inspect({true, true, false, false, -1, -1, id.toString()});
        QVERIFY2(row.value(QStringLiteral("ok")).toBool(), qPrintable(id.toString()));
        int effects = 0;
        for (const QJsonValue &track : row.value(QStringLiteral("tracks")).toArray()) {
            for (const QJsonValue &item : track.toObject().value(QStringLiteral("items")).toArray()) {
                if (item.toObject().value(QStringLiteral("id")).toString() == id.toString())
                    effects = item.toObject().value(QStringLiteral("effects")).toArray().size();
            }
        }
        QVERIFY2(effects == 1,
                 qPrintable(QStringLiteral("half %1 reports %2 effects").arg(id.toString()).arg(effects)));
    }
}

void McpTest::framesFlagsBeyondEnd()
{
    AssetLibrary library;
    AppController state(&library);
    state.addTextClip(QStringLiteral("Hello"), 0.0);
    drift::mcp::McpDispatcher dispatcher(&state);

    const QJsonObject raw = dispatcher.frames({{QStringLiteral("at"), QJsonArray{1, 40}}});
    if (raw.value(QStringLiteral("isError")).toBool())
        QSKIP("Compositor could not produce a frame in this environment");
    const QJsonObject meta = firstText(raw);
    QCOMPARE(meta.value(QStringLiteral("beyond_end")).toInt(), 1);
    QCOMPARE(meta.value(QStringLiteral("dur")).toDouble(), 5.0);
    const QJsonArray frames = meta.value(QStringLiteral("frames")).toArray();
    QVERIFY(!frames.at(0).toObject().contains(QStringLiteral("beyond_end")));
    QVERIFY(frames.at(1).toObject().value(QStringLiteral("beyond_end")).toBool());
}

namespace {

// Stands in for the marketplace API: enough of /api/v1/marketplace for a stock listing, an
// install job that is ready at once, and the file it points at.
class FakeMarket : public QObject
{
public:
    QTcpServer server;
    int downloadsPosted = 0;
    QString lastSort;

    QString base() const { return QStringLiteral("http://127.0.0.1:%1").arg(server.serverPort()); }

    bool start()
    {
        if (!server.listen(QHostAddress::LocalHost))
            return false;
        connect(&server, &QTcpServer::newConnection, this, [this] {
            while (QTcpSocket *sock = server.nextPendingConnection()) {
                connect(sock, &QTcpSocket::readyRead, this, [this, sock] { handle(sock); });
                connect(sock, &QTcpSocket::disconnected, sock, &QObject::deleteLater);
            }
        });
        return true;
    }

    static QByteArray toneWav()
    {
        const int rate = 8000;
        const int frames = rate;
        QByteArray pcm;
        pcm.reserve(frames * 2);
        for (int i = 0; i < frames; ++i) {
            const qint16 v = qint16(12000.0 * std::sin(2.0 * M_PI * 440.0 * i / rate));
            pcm.append(char(v & 0xff));
            pcm.append(char((v >> 8) & 0xff));
        }
        QByteArray wav;
        QDataStream out(&wav, QIODevice::WriteOnly);
        out.setByteOrder(QDataStream::LittleEndian);
        out.writeRawData("RIFF", 4);
        out << quint32(36 + pcm.size());
        out.writeRawData("WAVEfmt ", 8);
        out << quint32(16) << quint16(1) << quint16(1) << quint32(rate) << quint32(rate * 2)
            << quint16(2) << quint16(16);
        out.writeRawData("data", 4);
        out << quint32(pcm.size());
        wav.append(pcm);
        return wav;
    }

    void handle(QTcpSocket *sock)
    {
        QByteArray buf = sock->property("buf").toByteArray() + sock->readAll();
        const int headerEnd = buf.indexOf("\r\n\r\n");
        if (headerEnd < 0) {
            sock->setProperty("buf", buf);
            return;
        }
        const QByteArray header = buf.left(headerEnd);
        int contentLength = 0;
        for (const QByteArray &line : header.split('\n')) {
            if (line.toLower().startsWith("content-length:"))
                contentLength = line.mid(15).trimmed().toInt();
        }
        if (buf.size() < headerEnd + 4 + contentLength) {
            sock->setProperty("buf", buf);
            return;
        }
        const QList<QByteArray> requestLine = header.split('\n').first().trimmed().split(' ');
        const QByteArray method = requestLine.value(0);
        const QUrl requestUrl = QUrl::fromEncoded(requestLine.value(1));
        const QString path = requestUrl.path();
        const QUrlQuery query(requestUrl);

        int status = 200;
        QByteArray type = "application/json";
        QByteArray body;
        const QByteArray wav = toneWav();
        const QString fileUrl = base() + QStringLiteral("/file/tone.wav");
        const QJsonObject item{{QStringLiteral("id"), QStringLiteral("tone-1")},
                               {QStringLiteral("source"), QStringLiteral("stock.audio")},
                               {QStringLiteral("mediaKind"), QStringLiteral("audio")},
                               {QStringLiteral("title"), QStringLiteral("Test tone")},
                               {QStringLiteral("durationMs"), 1000},
                               {QStringLiteral("extra"), QJsonObject{{QStringLiteral("provider"), QStringLiteral("fake")},
                                                                      {QStringLiteral("creator"), QStringLiteral("Drift")}}},
                               {QStringLiteral("thumbUrl"), base() + QStringLiteral("/thumb.jpg")},
                               {QStringLiteral("variants"), QJsonArray{QJsonObject{{QStringLiteral("id"), QStringLiteral("wav")}, {QStringLiteral("label"), QStringLiteral("WAV")}}}}};
        const QJsonObject quota{{QStringLiteral("limit"), 5}, {QStringLiteral("remaining"), 4}, {QStringLiteral("window"), QStringLiteral("day")}};
        const QJsonObject readyJob{{QStringLiteral("id"), QStringLiteral("stock_job-1")},
                                   {QStringLiteral("source"), QStringLiteral("stock.audio")},
                                   {QStringLiteral("status"), QStringLiteral("ready")},
                                   {QStringLiteral("progress"), 1},
                                   {QStringLiteral("files"),
                                    QJsonArray{QJsonObject{{QStringLiteral("role"), QStringLiteral("main")},
                                                           {QStringLiteral("name"), QStringLiteral("tone.wav")},
                                                           {QStringLiteral("url"), fileUrl},
                                                           {QStringLiteral("size"), wav.size()},
                                                           {QStringLiteral("sha256"), QString::fromLatin1(QCryptographicHash::hash(wav, QCryptographicHash::Sha256).toHex())},
                                                           {QStringLiteral("mime"), QStringLiteral("audio/wav")}}}}};
        if (path == QLatin1String("/api/v1/marketplace")) {
            const QJsonObject binding{{QStringLiteral("id"), QStringLiteral("stock.audio")}, {QStringLiteral("sort"), QStringLiteral("popular")}};
            body = QJsonDocument(QJsonObject{
                {QStringLiteral("schema"), 1},
                {QStringLiteral("features"), QJsonObject{{QStringLiteral("previews"), true}}},
                {QStringLiteral("sources"),
                 QJsonObject{{QStringLiteral("stock.audio"),
                              QJsonObject{{QStringLiteral("kind"), QStringLiteral("stock")},
                                          {QStringLiteral("label"), QStringLiteral("Audio")},
                                          {QStringLiteral("mediaKind"), QStringLiteral("audio")},
                                          {QStringLiteral("searchable"), true},
                                          {QStringLiteral("canResolve"), false},
                                          {QStringLiteral("categories"),
                                           QJsonArray{QJsonObject{{QStringLiteral("id"), QStringLiteral("sfx")},
                                                                  {QStringLiteral("label"), QStringLiteral("SFX")},
                                                                  {QStringLiteral("children"), QJsonArray()}}}}}}}},
                {QStringLiteral("pages"),
                 QJsonArray{QJsonObject{{QStringLiteral("id"), QStringLiteral("audio")},
                                        {QStringLiteral("title"), QStringLiteral("Audio")},
                                        {QStringLiteral("sections"),
                                         QJsonArray{QJsonObject{{QStringLiteral("id"), QStringLiteral("browser")},
                                                                {QStringLiteral("type"), QStringLiteral("stock-browser")},
                                                                {QStringLiteral("source"), binding}}}}}}}}).toJson(QJsonDocument::Compact);
        } else if (path == QLatin1String("/api/v1/marketplace/sources/stock.audio/items/tone-1")) {
            QJsonObject detail = item;
            detail.insert(QStringLiteral("description"), QStringLiteral("A plain 440 Hz tone"));
            detail.insert(QStringLiteral("webUrl"), QStringLiteral("https://example.test/tone-1"));
            body = QJsonDocument(detail).toJson(QJsonDocument::Compact);
        } else if (path == QLatin1String("/thumb.jpg")) {
            QImage thumb(32, 16, QImage::Format_RGB32);
            thumb.fill(Qt::darkCyan);
            QBuffer png(&body);
            png.open(QIODevice::WriteOnly);
            thumb.save(&png, "PNG");
            type = "image/png";
        } else if (path == QLatin1String("/api/v1/marketplace/sources/stock.audio/items")
                   && query.queryItemValue(QStringLiteral("q")) == QLatin1String("limited")) {
            status = 429;
            body = QJsonDocument(QJsonObject{{QStringLiteral("code"), QStringLiteral("rate_limited")}, {QStringLiteral("detail"), QStringLiteral("slow down")}}).toJson(QJsonDocument::Compact);
        } else if (path == QLatin1String("/api/v1/marketplace/sources/stock.audio/items")) {
            lastSort = query.queryItemValue(QStringLiteral("sort"));
            // Two pages: tone-1 with a cursor, then tone-2 (whose install fails server-side).
            if (query.queryItemValue(QStringLiteral("cursor")) == QLatin1String("p2")) {
                QJsonObject second = item;
                second.insert(QStringLiteral("id"), QStringLiteral("tone-2"));
                second.insert(QStringLiteral("title"), QStringLiteral("Second tone"));
                body = QJsonDocument(QJsonObject{{QStringLiteral("items"), QJsonArray{second}}, {QStringLiteral("quota"), quota}}).toJson(QJsonDocument::Compact);
            } else {
                body = QJsonDocument(QJsonObject{{QStringLiteral("items"), QJsonArray{item}}, {QStringLiteral("quota"), quota},
                                                 {QStringLiteral("nextCursor"), QStringLiteral("p2")}}).toJson(QJsonDocument::Compact);
            }
        } else if (path == QLatin1String("/api/v1/marketplace/installs") && method == "POST") {
            ++downloadsPosted;
            const QJsonObject posted = QJsonDocument::fromJson(buf.mid(headerEnd + 4, contentLength)).object();
            if (posted.value(QStringLiteral("itemId")).toString() == QLatin1String("tone-2")) {
                status = 404;
                body = QJsonDocument(QJsonObject{{QStringLiteral("code"), QStringLiteral("not_found")}, {QStringLiteral("detail"), QStringLiteral("gone")}}).toJson(QJsonDocument::Compact);
            } else {
                status = 201;
                body = QJsonDocument(readyJob).toJson(QJsonDocument::Compact);
            }
        } else if (path == QLatin1String("/file/tone.wav")) {
            type = "audio/wav";
            body = wav;
        } else {
            status = 404;
            body = QJsonDocument(QJsonObject{{QStringLiteral("code"), QStringLiteral("not_found")}, {QStringLiteral("detail"), QStringLiteral("no such route")}}).toJson(QJsonDocument::Compact);
        }
        QByteArray response = "HTTP/1.1 " + QByteArray::number(status) + (status == 200 ? " OK" : status == 201 ? " Created" : " Not Found")
                              + "\r\nContent-Type: " + type + "\r\nContent-Length: " + QByteArray::number(body.size())
                              + "\r\nConnection: close\r\n\r\n" + body;
        sock->setProperty("buf", QByteArray());
        sock->write(response);
        sock->flush();
        sock->disconnectFromHost();
    }
};

} // namespace

namespace {

// Everything the market toolbox needs, built the way the app builds it, minus the QML.
struct MarketRig
{
    explicit MarketRig(AssetLibrary &library)
        : manifest(nullptr, nullptr, cacheDir.path())
        , router(&stock, &assets, &sfx, &community, DownloadCenter::instance())
    {
        stock.setAssetLibrary(&library);
    }

    McpMarketContext context() { return {&manifest, &router, DownloadCenter::instance(), &stock}; }

    QTemporaryDir cacheDir;
    StockInstaller stock;
    DriftAssetStore assets;
    SfxLibrary sfx;
    CommunityInstaller community;
    MarketplaceManifest manifest;
    MarketInstallRouter router;
};

QJsonObject apply1(drift::mcp::McpDispatcher &dispatcher, const char *tool, const QJsonObject &args = {})
{
    return dispatcher.applyOne(QLatin1String(tool), args);
}

QString dump(const QJsonObject &o)
{
    return QString::fromUtf8(QJsonDocument(o).toJson(QJsonDocument::Compact));
}

} // namespace

void McpTest::marketOpsNeedConfiguredService()
{
    QStandardPaths::setTestModeEnabled(true);
    AssetLibrary library;
    AppController state(&library);
    drift::mcp::McpDispatcher dispatcher(&state);

    QJsonObject reply = dispatcher.applyOne(QStringLiteral("market_search"), {{QStringLiteral("q"), QStringLiteral("x")}});
    QCOMPARE(reply.value(QStringLiteral("error")).toString(), QStringLiteral("market_unavailable"));
    reply = dispatcher.applyOne(QStringLiteral("market_status"), {});
    QVERIFY(reply.value(QStringLiteral("ok")).toBool());
    QVERIFY(!reply.value(QStringLiteral("configured")).toBool());

    qputenv("DRIFT_MARKET_API_URL", "http://127.0.0.1:9/api/v1");
    const auto unset = qScopeGuard([] { qunsetenv("DRIFT_MARKET_API_URL"); });
    MarketRig rig(library);
    state.setMarketplace(rig.context());

    reply = dispatcher.applyOne(QStringLiteral("market_status"), {});
    QVERIFY(reply.value(QStringLiteral("configured")).toBool());
}

void McpTest::marketStatusAndSectionSearch()
{
    QStandardPaths::setTestModeEnabled(true);
    FakeMarket fake;
    QVERIFY(fake.start());
    qputenv("DRIFT_MARKET_API_URL", (fake.base() + QStringLiteral("/api/v1")).toUtf8());
    const auto unset = qScopeGuard([] { qunsetenv("DRIFT_MARKET_API_URL"); });

    AssetLibrary library;
    AppController state(&library);
    MarketRig rig(library);
    state.setMarketplace(rig.context());
    drift::mcp::McpDispatcher dispatcher(&state);

    const QJsonObject status = apply1(dispatcher, "market_status", {{QStringLiteral("refresh"), true}, {QStringLiteral("layout"), true}});
    QVERIFY2(status.value(QStringLiteral("ok")).toBool(), qPrintable(dump(status)));
    QVERIFY(status.value(QStringLiteral("configured")).toBool());
    QVERIFY(!status.value(QStringLiteral("offline")).toBool());
    QVERIFY(status.value(QStringLiteral("features")).toObject().value(QStringLiteral("previews")).toBool());
    const QJsonArray sources = status.value(QStringLiteral("sources")).toArray();
    QCOMPARE(sources.size(), 1);
    QCOMPARE(sources.at(0).toObject().value(QStringLiteral("id")).toString(), QStringLiteral("stock.audio"));
    QCOMPARE(sources.at(0).toObject().value(QStringLiteral("categories")).toArray().at(0).toObject().value(QStringLiteral("id")).toString(),
             QStringLiteral("sfx"));
    const QJsonObject page = status.value(QStringLiteral("pages")).toArray().at(0).toObject();
    QCOMPARE(page.value(QStringLiteral("id")).toString(), QStringLiteral("audio"));
    const QJsonObject section = page.value(QStringLiteral("sections")).toArray().at(0).toObject();
    QCOMPARE(section.value(QStringLiteral("id")).toString(), QStringLiteral("browser"));
    QCOMPARE(section.value(QStringLiteral("source")).toString(), QStringLiteral("stock.audio"));

    const QJsonObject plain = apply1(dispatcher, "market_status");
    QVERIFY(!plain.contains(QStringLiteral("pages")));
    const QJsonObject one = apply1(dispatcher, "market_status", {{QStringLiteral("source"), QStringLiteral("stock.audio")}});
    QCOMPARE(one.value(QStringLiteral("sources")).toArray().size(), 1);
    QCOMPARE(one.value(QStringLiteral("sources")).toArray().at(0).toObject().value(QStringLiteral("label")).toString(), QStringLiteral("Audio"));
    QCOMPARE(apply1(dispatcher, "market_status", {{QStringLiteral("source"), QStringLiteral("nope")}}).value(QStringLiteral("error")).toString(),
             QStringLiteral("not_found"));

    const QJsonObject bySection = apply1(dispatcher, "market_search", {{QStringLiteral("section"), QStringLiteral("audio/browser")}});
    QVERIFY2(bySection.value(QStringLiteral("ok")).toBool(), qPrintable(dump(bySection)));
    QCOMPARE(bySection.value(QStringLiteral("source")).toString(), QStringLiteral("stock.audio"));
    QCOMPARE(fake.lastSort, QStringLiteral("popular"));
    const QJsonObject row = bySection.value(QStringLiteral("items")).toArray().at(0).toObject();
    QCOMPARE(row.value(QStringLiteral("id")).toString(), QStringLiteral("tone-1"));
    QCOMPARE(row.value(QStringLiteral("kind")).toString(), QStringLiteral("audio"));
    QCOMPARE(row.value(QStringLiteral("dur")).toDouble(), 1.0);
    QCOMPARE(row.value(QStringLiteral("by")).toString(), QStringLiteral("Drift"));
    QCOMPARE(row.value(QStringLiteral("variants")).toInt(), 1);
    QVERIFY(row.value(QStringLiteral("tags")).isArray());
    QVERIFY(!row.value(QStringLiteral("thumb")).toString().isEmpty());
    QVERIFY(!row.value(QStringLiteral("installed")).toBool());

    const QJsonObject overridden = apply1(dispatcher, "market_search", {{QStringLiteral("section"), QStringLiteral("audio/browser")}, {QStringLiteral("sort"), QStringLiteral("newest")}});
    QVERIFY(overridden.value(QStringLiteral("ok")).toBool());
    QCOMPARE(fake.lastSort, QStringLiteral("newest"));

    QCOMPARE(apply1(dispatcher, "market_search", {{QStringLiteral("section"), QStringLiteral("audio/missing")}}).value(QStringLiteral("error")).toString(),
             QStringLiteral("not_found"));
    QCOMPARE(apply1(dispatcher, "market_search", {{QStringLiteral("q"), QStringLiteral("x")}}).value(QStringLiteral("error")).toString(),
             QStringLiteral("bad_args"));
    QCOMPARE(apply1(dispatcher, "market_search", {{QStringLiteral("source"), QStringLiteral("stock.hologram")}}).value(QStringLiteral("error")).toString(),
             QStringLiteral("not_found"));
    QCOMPARE(apply1(dispatcher, "market_search", {{QStringLiteral("type"), QStringLiteral("hologram")}}).value(QStringLiteral("error")).toString(),
             QStringLiteral("bad_args"));

    const QJsonObject limited = apply1(dispatcher, "market_search", {{QStringLiteral("source"), QStringLiteral("stock.audio")}, {QStringLiteral("q"), QStringLiteral("limited")}});
    QVERIFY(!limited.value(QStringLiteral("ok")).toBool());
    QCOMPARE(limited.value(QStringLiteral("error")).toString(), QStringLiteral("rate_limited"));

    const QJsonObject item = apply1(dispatcher, "market_item", {{QStringLiteral("source"), QStringLiteral("stock.audio")}, {QStringLiteral("id"), QStringLiteral("tone-1")}});
    QVERIFY2(item.value(QStringLiteral("ok")).toBool(), qPrintable(dump(item)));
    const QJsonObject full = item.value(QStringLiteral("item")).toObject();
    QCOMPARE(full.value(QStringLiteral("description")).toString(), QStringLiteral("A plain 440 Hz tone"));
    QCOMPARE(full.value(QStringLiteral("web_url")).toString(), QStringLiteral("https://example.test/tone-1"));
    QCOMPARE(full.value(QStringLiteral("variants")).toArray().at(0).toObject().value(QStringLiteral("id")).toString(), QStringLiteral("wav"));
}

void McpTest::marketSearchPagesWithMore()
{
    QStandardPaths::setTestModeEnabled(true);
    FakeMarket fake;
    QVERIFY(fake.start());
    qputenv("DRIFT_MARKET_API_URL", (fake.base() + QStringLiteral("/api/v1")).toUtf8());
    const auto unset = qScopeGuard([] { qunsetenv("DRIFT_MARKET_API_URL"); });

    AssetLibrary library;
    AppController state(&library);
    MarketRig rig(library);
    state.setMarketplace(rig.context());
    drift::mcp::McpDispatcher dispatcher(&state);
    QVERIFY(apply1(dispatcher, "market_status", {{QStringLiteral("refresh"), true}}).value(QStringLiteral("ok")).toBool());

    const QJsonObject source{{QStringLiteral("source"), QStringLiteral("stock.audio")}};
    QJsonObject firstArgs = source;
    firstArgs.insert(QStringLiteral("q"), QStringLiteral("tone"));
    const QJsonObject first = apply1(dispatcher, "market_search", firstArgs);
    QVERIFY2(first.value(QStringLiteral("ok")).toBool(), qPrintable(dump(first)));
    QCOMPARE(first.value(QStringLiteral("items")).toArray().size(), 1);
    QVERIFY(first.value(QStringLiteral("has_more")).toBool());
    QCOMPARE(first.value(QStringLiteral("next_cursor")).toString(), QStringLiteral("p2"));
    QCOMPARE(first.value(QStringLiteral("offset")).toInt(), 0);
    QCOMPARE(first.value(QStringLiteral("quota")).toObject().value(QStringLiteral("remaining")).toInt(), 4);

    QJsonObject moreArgs = source;
    moreArgs.insert(QStringLiteral("more"), true);
    const QJsonObject second = apply1(dispatcher, "market_search", moreArgs);
    QVERIFY2(second.value(QStringLiteral("ok")).toBool(), qPrintable(dump(second)));
    QCOMPARE(second.value(QStringLiteral("offset")).toInt(), 1);
    QCOMPARE(second.value(QStringLiteral("items")).toArray().size(), 1);
    QCOMPARE(second.value(QStringLiteral("items")).toArray().at(0).toObject().value(QStringLiteral("id")).toString(), QStringLiteral("tone-2"));
    QVERIFY(!second.value(QStringLiteral("has_more")).toBool());
    QVERIFY(!second.contains(QStringLiteral("next_cursor")));
    QCOMPARE(apply1(dispatcher, "market_search", moreArgs).value(QStringLiteral("error")).toString(), QStringLiteral("not_found"));

    QJsonObject cursorArgs = source;
    cursorArgs.insert(QStringLiteral("cursor"), QStringLiteral("p2"));
    const QJsonObject resumed = apply1(dispatcher, "market_search", cursorArgs);
    QVERIFY2(resumed.value(QStringLiteral("ok")).toBool(), qPrintable(dump(resumed)));
    QCOMPARE(resumed.value(QStringLiteral("items")).toArray().at(0).toObject().value(QStringLiteral("id")).toString(), QStringLiteral("tone-2"));

    const QJsonObject alias = apply1(dispatcher, "market_search", {{QStringLiteral("type"), QStringLiteral("audio")}});
    QCOMPARE(alias.value(QStringLiteral("source")).toString(), QStringLiteral("stock.audio"));
}

void McpTest::marketPreviewReturnsRawImage()
{
    QStandardPaths::setTestModeEnabled(true);
    FakeMarket fake;
    QVERIFY(fake.start());
    qputenv("DRIFT_MARKET_API_URL", (fake.base() + QStringLiteral("/api/v1")).toUtf8());
    const auto unset = qScopeGuard([] { qunsetenv("DRIFT_MARKET_API_URL"); });

    AssetLibrary library;
    AppController state(&library);
    MarketRig rig(library);
    state.setMarketplace(rig.context());
    drift::mcp::McpDispatcher dispatcher(&state);
    QVERIFY(apply1(dispatcher, "market_status", {{QStringLiteral("refresh"), true}}).value(QStringLiteral("ok")).toBool());
    // The item cache outlives a test, so list again to pick up this server's thumbnail URL.
    QVERIFY(apply1(dispatcher, "market_search", {{QStringLiteral("source"), QStringLiteral("stock.audio")}}).value(QStringLiteral("ok")).toBool());

    const QJsonObject args{{QStringLiteral("source"), QStringLiteral("stock.audio")}, {QStringLiteral("id"), QStringLiteral("tone-1")}};
    const QJsonObject raw = apply1(dispatcher, "market_preview", args);
    QVERIFY2(drift::mcp::isRawResult(raw), qPrintable(dump(raw)));
    QVERIFY(!raw.value(QStringLiteral("isError")).toBool());
    const QJsonArray content = raw.value(QStringLiteral("content")).toArray();
    QCOMPARE(content.size(), 2);
    const QJsonObject meta = QJsonDocument::fromJson(content.at(0).toObject().value(QStringLiteral("text")).toString().toUtf8()).object();
    QCOMPARE(meta.value(QStringLiteral("mime")).toString(), QStringLiteral("image/png"));
    QCOMPARE(meta.value(QStringLiteral("w")).toInt(), 32);
    QCOMPARE(meta.value(QStringLiteral("h")).toInt(), 16);
    QVERIFY(QFile::exists(meta.value(QStringLiteral("path")).toString()));
    QCOMPARE(content.at(1).toObject().value(QStringLiteral("type")).toString(), QStringLiteral("image"));
    QCOMPARE(content.at(1).toObject().value(QStringLiteral("mimeType")).toString(), QStringLiteral("image/jpeg"));
    QVERIFY(!content.at(1).toObject().value(QStringLiteral("data")).toString().isEmpty());

    QJsonObject metaOnly = args;
    metaOnly.insert(QStringLiteral("image"), false);
    const QJsonObject plain = apply1(dispatcher, "market_preview", metaOnly);
    QVERIFY(!drift::mcp::isRawResult(plain));
    QVERIFY(plain.value(QStringLiteral("ok")).toBool());
    QCOMPARE(plain.value(QStringLiteral("path")).toString(), meta.value(QStringLiteral("path")).toString());

    QJsonObject noPreview = args;
    noPreview.insert(QStringLiteral("what"), QStringLiteral("preview"));
    QCOMPARE(apply1(dispatcher, "market_preview", noPreview).value(QStringLiteral("error")).toString(), QStringLiteral("not_found"));

    const QJsonObject batched = dispatcher.apply(
        {{QStringLiteral("ops"), QJsonArray{QJsonObject{{QStringLiteral("tool"), QStringLiteral("market_preview")}, {QStringLiteral("args"), args}}}}});
    QVERIFY(!batched.value(QStringLiteral("ok")).toBool());
    QCOMPARE(batched.value(QStringLiteral("failed")).toObject().value(QStringLiteral("error")).toString(), QStringLiteral("bad_args"));
}

void McpTest::marketInstallPlacesAsOneUndoStep()
{
    QStandardPaths::setTestModeEnabled(true);
    FakeMarket fake;
    QVERIFY(fake.start());
    qputenv("DRIFT_MARKET_API_URL", (fake.base() + QStringLiteral("/api/v1")).toUtf8());
    const auto unset = qScopeGuard([] { qunsetenv("DRIFT_MARKET_API_URL"); });

    AssetLibrary library;
    AppController state(&library);
    MarketRig rig(library);
    state.setMarketplace(rig.context());
    drift::mcp::McpDispatcher dispatcher(&state);
    DownloadCenter::instance()->clearFinished();
    QVERIFY(apply1(dispatcher, "market_status", {{QStringLiteral("refresh"), true}}).value(QStringLiteral("ok")).toBool());

    const QJsonObject item{{QStringLiteral("source"), QStringLiteral("stock.audio")}, {QStringLiteral("id"), QStringLiteral("tone-1")}};
    const auto historyTotal = [&] { return apply1(dispatcher, "list_history").value(QStringLiteral("total")).toInt(); };

    QJsonObject lone = item;
    lone.insert(QStringLiteral("place"), QJsonObject{{QStringLiteral("at"), 0}});
    QCOMPARE(apply1(dispatcher, "market_install", lone).value(QStringLiteral("error")).toString(), QStringLiteral("bad_args"));
    QCOMPARE(fake.downloadsPosted, 0);

    QJsonObject relative = item;
    relative.insert(QStringLiteral("dir"), QStringLiteral("relative/dir"));
    QCOMPARE(apply1(dispatcher, "market_install", relative).value(QStringLiteral("error")).toString(), QStringLiteral("bad_args"));

    // A job the service refuses is a failure, not {ok:true}.
    QVERIFY(apply1(dispatcher, "market_search", {{QStringLiteral("source"), QStringLiteral("stock.audio")}}).value(QStringLiteral("ok")).toBool());
    QVERIFY(apply1(dispatcher, "market_search", {{QStringLiteral("source"), QStringLiteral("stock.audio")}, {QStringLiteral("more"), true}}).value(QStringLiteral("ok")).toBool());
    const QJsonObject failed = apply1(dispatcher, "market_install", {{QStringLiteral("source"), QStringLiteral("stock.audio")}, {QStringLiteral("id"), QStringLiteral("tone-2")}, {QStringLiteral("wait"), 30}});
    QVERIFY2(!failed.value(QStringLiteral("ok")).toBool(), qPrintable(dump(failed)));
    QCOMPARE(failed.value(QStringLiteral("job")).toObject().value(QStringLiteral("status")).toString(), QStringLiteral("failed"));
    QVERIFY(!failed.value(QStringLiteral("error")).toString().isEmpty());
    DownloadCenter::instance()->clearFinished();

    const int before = historyTotal();
    QJsonObject placing = item;
    placing.insert(QStringLiteral("wait"), 30);
    placing.insert(QStringLiteral("place"), QJsonObject{{QStringLiteral("at"), 0}});
    const QJsonObject reply = apply1(dispatcher, "market_install", placing);
    QVERIFY2(reply.value(QStringLiteral("ok")).toBool(), qPrintable(dump(reply)));
    const QJsonObject result = reply.value(QStringLiteral("result")).toObject();
    const QString asset = result.value(QStringLiteral("asset")).toString();
    QVERIFY(!asset.isEmpty());
    QCOMPARE(reply.value(QStringLiteral("job")).toObject().value(QStringLiteral("status")).toString(), QStringLiteral("done"));
    QVERIFY(!reply.value(QStringLiteral("clip")).toString().isEmpty());
    QCOMPARE(reply.value(QStringLiteral("requested")).toDouble(), 0.0);
    QVERIFY(reply.contains(QStringLiteral("placed")));
    QCOMPARE(historyTotal() - before, 1);
    QCOMPARE(fake.downloadsPosted, 2);

    bool inBin = false;
    for (const QJsonValue &v : apply1(dispatcher, "list_assets").value(QStringLiteral("assets")).toArray())
        inBin = inBin || v.toObject().value(QStringLiteral("id")).toString() == asset;
    QVERIFY(inBin);
    QVERIFY(QFile::exists(result.value(QStringLiteral("path")).toString()));

    const QJsonObject done = apply1(dispatcher, "market_search", {{QStringLiteral("source"), QStringLiteral("stock.audio")}});
    QVERIFY(done.value(QStringLiteral("items")).toArray().at(0).toObject().value(QStringLiteral("installed")).toBool());

    QFile::remove(result.value(QStringLiteral("path")).toString());
    DownloadCenter::instance()->clearFinished();
}

void McpTest::marketDownloadsListInjectedJobs()
{
    QStandardPaths::setTestModeEnabled(true);
    AssetLibrary library;
    AppController state(&library);
    MarketRig rig(library);
    state.setMarketplace(rig.context());
    drift::mcp::McpDispatcher dispatcher(&state);
    DownloadCenter *center = DownloadCenter::instance();
    center->clearFinished();
    const auto cleanup = qScopeGuard([center] {
        DownloadCenter::Job stop;
        stop.id = QStringLiteral("addon:demo");
        stop.kind = QStringLiteral("addon");
        stop.status = QStringLiteral("cancelled");
        center->upsert(stop);
        center->clearFinished();
    });

    DownloadCenter::Job addon;
    addon.id = QStringLiteral("addon:demo");
    addon.kind = QStringLiteral("addon");
    addon.title = QStringLiteral("Demo addon");
    addon.status = QStringLiteral("downloading");
    addon.progress = 0.4;
    addon.cancellable = true;
    center->upsert(addon);
    DownloadCenter::Job update;
    update.id = QStringLiteral("update");
    update.kind = QStringLiteral("update");
    update.title = QStringLiteral("Drift update");
    update.status = QStringLiteral("failed");
    update.error = QStringLiteral("boom");
    update.retryable = true;
    center->upsert(update);

    const QJsonObject all = apply1(dispatcher, "market_downloads");
    QVERIFY2(all.value(QStringLiteral("ok")).toBool(), qPrintable(dump(all)));
    QCOMPARE(all.value(QStringLiteral("n")).toInt(), 2);
    QCOMPARE(all.value(QStringLiteral("active")).toInt(), 1);
    QJsonObject addonRow;
    for (const QJsonValue &v : all.value(QStringLiteral("jobs")).toArray()) {
        if (v.toObject().value(QStringLiteral("kind")).toString() == QLatin1String("addon"))
            addonRow = v.toObject();
    }
    QCOMPARE(addonRow.value(QStringLiteral("id")).toString(), QStringLiteral("addon:demo"));
    QCOMPARE(addonRow.value(QStringLiteral("status")).toString(), QStringLiteral("downloading"));
    QVERIFY(addonRow.value(QStringLiteral("cancellable")).toBool());

    const QJsonObject onlyUpdate = apply1(dispatcher, "market_downloads", {{QStringLiteral("kind"), QStringLiteral("update")}});
    QCOMPARE(onlyUpdate.value(QStringLiteral("n")).toInt(), 1);
    const QJsonObject updateRow = onlyUpdate.value(QStringLiteral("jobs")).toArray().at(0).toObject();
    QCOMPARE(updateRow.value(QStringLiteral("error")).toString(), QStringLiteral("boom"));
    QVERIFY(updateRow.value(QStringLiteral("retryable")).toBool());

    const QJsonObject downloads = dispatcher.inspect({{QStringLiteral("detail"), true}}).value(QStringLiteral("jobs")).toObject().value(QStringLiteral("downloads")).toObject();
    QCOMPARE(downloads.value(QStringLiteral("active")).toInt(), 1);
    QCOMPARE(downloads.value(QStringLiteral("byKind")).toObject().value(QStringLiteral("addon")).toInt(), 1);

    QCOMPARE(apply1(dispatcher, "market_downloads", {{QStringLiteral("clear"), true}}).value(QStringLiteral("n")).toInt(), 1);
}

void McpTest::marketCancelAndRetryRouteByKind()
{
    QStandardPaths::setTestModeEnabled(true);
    AssetLibrary library;
    AppController state(&library);
    MarketRig rig(library);
    state.setMarketplace(rig.context());
    drift::mcp::McpDispatcher dispatcher(&state);
    DownloadCenter *center = DownloadCenter::instance();
    center->clearFinished();

    QStringList calls;
    center->registerHandler(QStringLiteral("addon"),
                            [&calls](const QString &id) { calls << QStringLiteral("cancel ") + id; },
                            [&calls](const QString &id) { calls << QStringLiteral("retry ") + id; });
    center->registerHandler(QStringLiteral("update"),
                            [&calls](const QString &id) { calls << QStringLiteral("cancel ") + id; },
                            [&calls](const QString &id) { calls << QStringLiteral("retry ") + id; });
    const auto cleanup = qScopeGuard([center] {
        center->registerHandler(QStringLiteral("addon"), {}, {});
        center->registerHandler(QStringLiteral("update"), {}, {});
        DownloadCenter::Job stop;
        stop.id = QStringLiteral("addon:demo");
        stop.kind = QStringLiteral("addon");
        stop.status = QStringLiteral("cancelled");
        center->upsert(stop);
        center->clearFinished();
    });

    DownloadCenter::Job addon;
    addon.id = QStringLiteral("addon:demo");
    addon.kind = QStringLiteral("addon");
    addon.status = QStringLiteral("downloading");
    addon.cancellable = true;
    addon.retryable = true;
    center->upsert(addon);
    DownloadCenter::Job update;
    update.id = QStringLiteral("update");
    update.kind = QStringLiteral("update");
    update.status = QStringLiteral("failed");
    update.retryable = true;
    center->upsert(update);

    QCOMPARE(apply1(dispatcher, "market_cancel_download", {{QStringLiteral("id"), QStringLiteral("nope")}}).value(QStringLiteral("error")).toString(),
             QStringLiteral("not_found"));
    QCOMPARE(apply1(dispatcher, "market_retry_download", {{QStringLiteral("id"), QStringLiteral("nope")}}).value(QStringLiteral("error")).toString(),
             QStringLiteral("not_found"));

    const QJsonObject cancelled = apply1(dispatcher, "market_cancel_download", {{QStringLiteral("id"), QStringLiteral("addon:demo")}});
    QVERIFY2(cancelled.value(QStringLiteral("ok")).toBool(), qPrintable(dump(cancelled)));
    QCOMPARE(cancelled.value(QStringLiteral("job")).toObject().value(QStringLiteral("id")).toString(), QStringLiteral("addon:demo"));
    QCOMPARE(calls, QStringList{QStringLiteral("cancel addon:demo")});

    QCOMPARE(apply1(dispatcher, "market_cancel_download", {{QStringLiteral("id"), QStringLiteral("update")}}).value(QStringLiteral("error")).toString(),
             QStringLiteral("conflict"));
    QCOMPARE(apply1(dispatcher, "market_retry_download", {{QStringLiteral("id"), QStringLiteral("addon:demo")}}).value(QStringLiteral("error")).toString(),
             QStringLiteral("conflict"));

    const QJsonObject retried = apply1(dispatcher, "market_retry_download", {{QStringLiteral("id"), QStringLiteral("update")}});
    QVERIFY2(retried.value(QStringLiteral("ok")).toBool(), qPrintable(dump(retried)));
    QCOMPARE(calls, (QStringList{QStringLiteral("cancel addon:demo"), QStringLiteral("retry update")}));

    QSignalSpy opened(&rig.manifest, &MarketplaceManifest::openRequested);
    QVERIFY(apply1(dispatcher, "market_open", {{QStringLiteral("tab"), QStringLiteral("downloads")}}).value(QStringLiteral("opened")).toBool());
    QCOMPARE(opened.size(), 1);
    QCOMPARE(opened.at(0).at(1).toString(), QStringLiteral("downloads"));
    QCOMPARE(apply1(dispatcher, "market_open", {{QStringLiteral("page"), QStringLiteral("nowhere")}}).value(QStringLiteral("error")).toString(),
             QStringLiteral("not_found"));
}

void McpTest::marketDownloadAliasStillInstalls()
{
    QStandardPaths::setTestModeEnabled(true);
    FakeMarket fake;
    QVERIFY(fake.start());
    qputenv("DRIFT_MARKET_API_URL", (fake.base() + QStringLiteral("/api/v1")).toUtf8());
    const auto unset = qScopeGuard([] { qunsetenv("DRIFT_MARKET_API_URL"); });

    AssetLibrary library;
    AppController state(&library);
    MarketRig rig(library);
    state.setMarketplace(rig.context());
    drift::mcp::McpDispatcher dispatcher(&state);
    DownloadCenter::instance()->clearFinished();

    QVERIFY(drift::mcp::isKnownOp(QStringLiteral("market_download")));
    for (const QJsonValue &tool : drift::mcp::toolboxDirectTools(QStringLiteral("market")))
        QVERIFY(tool.toObject().value(QStringLiteral("name")).toString() != QLatin1String("market_download"));

    const QJsonObject job = apply1(dispatcher, "market_download", {{QStringLiteral("source"), QStringLiteral("stock.audio")}, {QStringLiteral("id"), QStringLiteral("tone-1")}, {QStringLiteral("wait"), 30}});
    QVERIFY2(job.value(QStringLiteral("ok")).toBool(), qPrintable(dump(job)));
    QVERIFY(!job.value(QStringLiteral("result")).toObject().value(QStringLiteral("asset")).toString().isEmpty());
    QCOMPARE(fake.downloadsPosted, 1);
    QFile::remove(job.value(QStringLiteral("result")).toObject().value(QStringLiteral("path")).toString());
    DownloadCenter::instance()->clearFinished();
}

namespace {

// Stands in for the online asset library (the Stock Media panel's providers): every call the
// market toolbox routes to a library.* source lands here, and an install drops a real file in
// the bin so place works.
class FakeLibrary : public drift::mcp::McpLibraryBridge
{
public:
    explicit FakeLibrary(AssetLibrary &bin) : m_bin(bin) {}

    int searches = 0;
    QString lastProvider;
    QString lastQuery;
    QString cancelled;

    QJsonArray sources(const QString &only) override
    {
        QJsonArray rows;
        for (const char *id : {"library.video", "library.image"}) {
            if (only.isEmpty() || only == QLatin1String(id))
                rows.append(QJsonObject{{QStringLiteral("id"), QLatin1String(id)}, {QStringLiteral("kind"), QStringLiteral("library")}});
        }
        return rows;
    }
    QJsonObject search(const QJsonObject &args) override
    {
        ++searches;
        lastProvider = args.value(QStringLiteral("provider")).toString();
        if (!args.value(QStringLiteral("more")).toBool())
            lastQuery = args.value(QStringLiteral("q")).toString();
        const QJsonObject item{{QStringLiteral("id"), QStringLiteral("internet-archive:reel")},
                               {QStringLiteral("source"), args.value(QStringLiteral("source"))}};
        return drift::mcp::ok({{QStringLiteral("source"), args.value(QStringLiteral("source"))},
                               {QStringLiteral("items"), QJsonArray{item}}});
    }
    QJsonObject item(const QJsonObject &args) override
    {
        return drift::mcp::ok({{QStringLiteral("item"), QJsonObject{{QStringLiteral("id"), args.value(QStringLiteral("id"))}}}});
    }
    QString previewFile(const QJsonObject &, QJsonObject *, QJsonObject *error) override
    {
        *error = drift::mcp::err("not_found", QStringLiteral("no preview"));
        return {};
    }
    QJsonObject install(const QJsonObject &args) override { return landFile(args.value(QStringLiteral("id")).toString()); }
    QJsonArray jobs() override
    {
        return {QJsonObject{{QStringLiteral("id"), QStringLiteral("nasa:slow")}, {QStringLiteral("kind"), QStringLiteral("library")},
                            {QStringLiteral("status"), QStringLiteral("downloading")}}};
    }
    bool hasJob(const QString &id) const override { return id == QLatin1String("nasa:slow"); }
    QJsonObject cancel(const QString &id) override
    {
        cancelled = id;
        return drift::mcp::ok();
    }
    QJsonObject retry(const QString &) override { return drift::mcp::ok(); }
    QJsonObject importUrl(const QJsonObject &args) override
    {
        if (!args.value(QStringLiteral("url")).toString().startsWith(QLatin1String("https://")))
            return drift::mcp::err("bad_args", QStringLiteral("https only"));
        return landFile(QStringLiteral("link:file"));
    }

private:
    QJsonObject landFile(const QString &key)
    {
        const QString path = m_dir.filePath(QString(key).replace(QLatin1Char(':'), QLatin1Char('-')) + QStringLiteral(".wav"));
        QFile file(path);
        if (!file.open(QIODevice::WriteOnly) || file.write(FakeMarket::toneWav()) <= 0)
            return drift::mcp::err("io_error", path);
        file.close();
        const QStringList ids = m_bin.importLocalPaths({path});
        return drift::mcp::ok({{QStringLiteral("result"), QJsonObject{{QStringLiteral("asset"), ids.value(0)}, {QStringLiteral("path"), path}}},
                               {QStringLiteral("job"), QJsonObject{{QStringLiteral("id"), key}, {QStringLiteral("status"), QStringLiteral("done")}}}});
    }

    AssetLibrary &m_bin;
    QTemporaryDir m_dir;
};

} // namespace

// Dafin: the Stock Media panel's providers (library.*) are market sources an agent can find,
// search, install and place, without the marketplace service; import_url takes a direct link.
void McpTest::marketLibrarySourcesRouteToTheBridge()
{
    QStandardPaths::setTestModeEnabled(true);
    AssetLibrary library;
    AppController state(&library);
    FakeLibrary fake(library);
    McpMarketContext context;
    context.library = &fake;
    state.setMarketplace(context);
    drift::mcp::McpDispatcher dispatcher(&state);

    QVERIFY(drift::mcp::isKnownOp(QStringLiteral("import_url")));
    bool listed = false;
    for (const QJsonValue &tool : drift::mcp::toolboxDirectTools(QStringLiteral("media")))
        listed = listed || tool.toObject().value(QStringLiteral("name")).toString() == QLatin1String("import_url");
    QVERIFY(listed);

    const QJsonObject status = apply1(dispatcher, "market_status");
    QVERIFY2(status.value(QStringLiteral("ok")).toBool(), qPrintable(dump(status)));
    QVERIFY(!status.value(QStringLiteral("configured")).toBool());
    QCOMPARE(status.value(QStringLiteral("sources")).toArray().size(), 2);
    QCOMPARE(apply1(dispatcher, "market_status", {{QStringLiteral("source"), QStringLiteral("library.image")}})
                 .value(QStringLiteral("sources")).toArray().size(), 1);
    QCOMPARE(apply1(dispatcher, "market_status", {{QStringLiteral("source"), QStringLiteral("library.hologram")}})
                 .value(QStringLiteral("error")).toString(), QStringLiteral("not_found"));
    QCOMPARE(apply1(dispatcher, "market_status", {{QStringLiteral("source"), QStringLiteral("stock.video")}})
                 .value(QStringLiteral("error")).toString(), QStringLiteral("not_found"));
    // Marketplace sources still need the service.
    QCOMPARE(apply1(dispatcher, "market_search", {{QStringLiteral("source"), QStringLiteral("stock.video")}})
                 .value(QStringLiteral("error")).toString(), QStringLiteral("market_unavailable"));

    const QJsonObject found = apply1(dispatcher, "market_search", {{QStringLiteral("source"), QStringLiteral("library.video")},
                                                                   {QStringLiteral("provider"), QStringLiteral("internet-archive")},
                                                                   {QStringLiteral("q"), QStringLiteral("newsreel")}});
    QVERIFY2(found.value(QStringLiteral("ok")).toBool(), qPrintable(dump(found)));
    QCOMPARE(fake.lastProvider, QStringLiteral("internet-archive"));
    QCOMPARE(fake.lastQuery, QStringLiteral("newsreel"));
    // more:true with no source continues the last (library) search.
    QVERIFY(apply1(dispatcher, "market_search", {{QStringLiteral("more"), true}}).value(QStringLiteral("ok")).toBool());
    QCOMPARE(fake.searches, 2);

    const QJsonObject item{{QStringLiteral("source"), QStringLiteral("library.video")}, {QStringLiteral("id"), QStringLiteral("internet-archive:reel")}};
    QVERIFY(apply1(dispatcher, "market_item", item).value(QStringLiteral("ok")).toBool());
    QJsonObject variant = item;
    variant.insert(QStringLiteral("variant"), QStringLiteral("hd"));
    QCOMPARE(apply1(dispatcher, "market_install", variant).value(QStringLiteral("error")).toString(), QStringLiteral("bad_args"));

    const auto historyTotal = [&] { return apply1(dispatcher, "list_history").value(QStringLiteral("total")).toInt(); };
    int before = historyTotal();
    QJsonObject placing = item;
    placing.insert(QStringLiteral("wait"), 30);
    placing.insert(QStringLiteral("place"), QJsonObject{{QStringLiteral("at"), 0}});
    const QJsonObject installed = apply1(dispatcher, "market_install", placing);
    QVERIFY2(installed.value(QStringLiteral("ok")).toBool(), qPrintable(dump(installed)));
    QVERIFY(!installed.value(QStringLiteral("clip")).toString().isEmpty());
    QCOMPARE(historyTotal() - before, 1);

    const QJsonObject downloads = apply1(dispatcher, "market_downloads");
    QVERIFY2(downloads.value(QStringLiteral("ok")).toBool(), qPrintable(dump(downloads)));
    QCOMPARE(downloads.value(QStringLiteral("active")).toInt(), 1);
    QCOMPARE(downloads.value(QStringLiteral("jobs")).toArray().at(0).toObject().value(QStringLiteral("kind")).toString(), QStringLiteral("library"));
    QVERIFY(apply1(dispatcher, "market_cancel_download", {{QStringLiteral("id"), QStringLiteral("nasa:slow")}}).value(QStringLiteral("ok")).toBool());
    QCOMPARE(fake.cancelled, QStringLiteral("nasa:slow"));

    QCOMPARE(apply1(dispatcher, "import_url", {{QStringLiteral("url"), QStringLiteral("http://example.com/a.mp4")}})
                 .value(QStringLiteral("error")).toString(), QStringLiteral("bad_args"));
    QCOMPARE(apply1(dispatcher, "import_url", {{QStringLiteral("url"), QStringLiteral("https://example.com/a.wav")},
                                               {QStringLiteral("wait"), 0}, {QStringLiteral("place"), QJsonObject{{QStringLiteral("at"), 0}}}})
                 .value(QStringLiteral("error")).toString(), QStringLiteral("bad_args"));
    before = historyTotal();
    const QJsonObject linked = apply1(dispatcher, "import_url", {{QStringLiteral("url"), QStringLiteral("https://example.com/a.wav")},
                                                                 {QStringLiteral("place"), QJsonObject{{QStringLiteral("at"), 10}}}});
    QVERIFY2(linked.value(QStringLiteral("ok")).toBool(), qPrintable(dump(linked)));
    QVERIFY(!linked.value(QStringLiteral("clip")).toString().isEmpty());
    QCOMPARE(historyTotal() - before, 1);
}

// Batch A: the mixer fields on set_track, run_action, adjustment layers, speed-ramp presets, the
// audio stream choice, the add-on lifecycle and open_settings.
void McpTest::batchAOpsReachTheEditor()
{
    QStandardPaths::setTestModeEnabled(true);
    AssetLibrary library;
    AppController state(&library);
    drift::mcp::McpDispatcher dispatcher(&state);

    for (const char *op : {"run_action", "add_adjustment_clip", "set_audio_stream", "uninstall_addon",
                           "install_addon_file", "list_addon_updates", "open_settings"})
        QVERIFY2(drift::mcp::isKnownOp(QLatin1String(op)), op);
    QVERIFY(drift::mcp::isReadOnlyOp(QStringLiteral("list_addon_updates")));

    // set_track: the mixer strip.
    QJsonObject r = apply1(dispatcher, "add_track", {{QStringLiteral("type"), QStringLiteral("audio")}});
    QVERIFY2(r.value(QStringLiteral("ok")).toBool(), qPrintable(dump(r)));
    const int track = r.value(QStringLiteral("track")).toInt();
    r = apply1(dispatcher, "set_track", {{QStringLiteral("track"), track}, {QStringLiteral("volume"), 0.5},
                                         {QStringLiteral("pan"), -0.25}, {QStringLiteral("solo"), true},
                                         {QStringLiteral("name"), QStringLiteral("Dialog")}});
    QVERIFY2(r.value(QStringLiteral("ok")).toBool(), qPrintable(dump(r)));
    QCOMPARE(r.value(QStringLiteral("volume")).toDouble(), 0.5);
    QCOMPARE(r.value(QStringLiteral("pan")).toDouble(), -0.25);
    QVERIFY(r.value(QStringLiteral("solo")).toBool());
    QCOMPARE(r.value(QStringLiteral("name")).toString(), QStringLiteral("Dialog"));
    QCOMPARE(state.trackVolume(track), 0.5);
    QCOMPARE(apply1(dispatcher, "set_track", {{QStringLiteral("track"), track}, {QStringLiteral("name"), QString()}})
                 .value(QStringLiteral("name")).toString(), QString());
    QCOMPARE(apply1(dispatcher, "set_track", {{QStringLiteral("track"), track}, {QStringLiteral("pan"), 3}})
                 .value(QStringLiteral("ok")).toBool(), false);

    // run_action: runnable ids run, dialog ids name the op to use instead.
    bool splitRunnable = false;
    for (const QJsonValue &v : apply1(dispatcher, "list_shortcuts").value(QStringLiteral("actions")).toArray()) {
        const QJsonObject a = v.toObject();
        if (a.value(QStringLiteral("id")).toString() == QLatin1String("split"))
            splitRunnable = a.value(QStringLiteral("runnable")).toBool();
        if (a.value(QStringLiteral("id")).toString() == QLatin1String("open"))
            QVERIFY(!a.value(QStringLiteral("runnable")).toBool());
    }
    QVERIFY(splitRunnable);
    r = apply1(dispatcher, "run_action", {{QStringLiteral("id"), QStringLiteral("goToStart")}});
    QVERIFY2(r.value(QStringLiteral("ok")).toBool(), qPrintable(dump(r)));
    QCOMPARE(r.value(QStringLiteral("playhead")).toDouble(), 0.0);
    r = apply1(dispatcher, "run_action", {{QStringLiteral("id"), QStringLiteral("save")}});
    QCOMPARE(r.value(QStringLiteral("error")).toString(), QStringLiteral("unsupported"));
    QVERIFY(r.value(QStringLiteral("detail")).toString().contains(QStringLiteral("save_project")));
    QCOMPARE(apply1(dispatcher, "run_action", {{QStringLiteral("id"), QStringLiteral("launchRocket")}})
                 .value(QStringLiteral("error")).toString(), QStringLiteral("not_found"));

    // add_adjustment_clip: a plain adjustment layer at 0 for 2 s; an unknown effect is refused.
    QVERIFY(!apply1(dispatcher, "add_adjustment_clip", {{QStringLiteral("effect"), QStringLiteral("no.such.effect")}})
                 .value(QStringLiteral("ok")).toBool());
    r = apply1(dispatcher, "add_adjustment_clip", {{QStringLiteral("at"), 0}, {QStringLiteral("dur"), 2}});
    QVERIFY2(r.value(QStringLiteral("ok")).toBool(), qPrintable(dump(r)));
    const QString adjustment = r.value(QStringLiteral("id")).toString();
    QVERIFY(!adjustment.isEmpty());
    const QPair<int, int> at = state.mcp()->locateClip(adjustment);
    QVERIFY(state.project()->tracks().at(at.first).clips.at(at.second).type == drift::ClipType::Adjustment);
    QCOMPARE(apply1(dispatcher, "add_adjustment_clip", {{QStringLiteral("dur"), -1}})
                 .value(QStringLiteral("error")).toString(), QStringLiteral("bad_args"));

    // Speed-ramp presets: checked, and an adjustment layer cannot be ramped.
    const QJsonObject onAdjustment{{QStringLiteral("clip"), adjustment}};
    QJsonObject ramp = onAdjustment;
    ramp.insert(QStringLiteral("preset"), QStringLiteral("hero"));
    QCOMPARE(apply1(dispatcher, "set_speed_curve", ramp).value(QStringLiteral("error")).toString(), QStringLiteral("bad_args"));
    ramp.insert(QStringLiteral("points"), QJsonArray{});
    QVERIFY(apply1(dispatcher, "set_speed_curve", ramp).value(QStringLiteral("detail")).toString().contains(QStringLiteral("not both")));

    // set_audio_stream lists a clip's streams; a clip with none takes no index.
    r = apply1(dispatcher, "set_audio_stream", onAdjustment);
    QVERIFY2(r.value(QStringLiteral("ok")).toBool(), qPrintable(dump(r)));
    QCOMPARE(r.value(QStringLiteral("streams")).toArray().size(), 0);
    QJsonObject stream = onAdjustment;
    stream.insert(QStringLiteral("stream"), 1);
    QCOMPARE(apply1(dispatcher, "set_audio_stream", stream).value(QStringLiteral("error")).toString(), QStringLiteral("bad_args"));

    // No add-on manager here: the lifecycle ops say so instead of crashing.
    QVERIFY(!apply1(dispatcher, "uninstall_addon", {{QStringLiteral("id"), QStringLiteral("whisper.small")}})
                 .value(QStringLiteral("ok")).toBool());
    QVERIFY(!apply1(dispatcher, "list_addon_updates").value(QStringLiteral("ok")).toBool());

    // open_settings: unknown pages refused, no window means needs_gui, a listener gets the page.
    QCOMPARE(apply1(dispatcher, "open_settings", {{QStringLiteral("page"), QStringLiteral("secrets")}})
                 .value(QStringLiteral("error")).toString(), QStringLiteral("bad_args"));
    QCOMPARE(apply1(dispatcher, "open_settings", {{QStringLiteral("page"), QStringLiteral("ai")}})
                 .value(QStringLiteral("error")).toString(), QStringLiteral("needs_gui"));
    QString page;
    QString target;
    QObject::connect(state.mcp(), &McpController::settingsPageRequested, &state, [&](const QString &p) { page = p; });
    QObject::connect(state.mcp(), &McpController::extrasRequested, &state, [&](const QString &t) { target = t; });
    QVERIFY(apply1(dispatcher, "open_settings", {{QStringLiteral("page"), QStringLiteral("assetproviders")}})
                .value(QStringLiteral("ok")).toBool());
    QCOMPARE(page, QStringLiteral("assetproviders"));
    QVERIFY(apply1(dispatcher, "open_settings", {{QStringLiteral("page"), QStringLiteral("extras")},
                                                 {QStringLiteral("addon"), QStringLiteral("whisper.small")}})
                .value(QStringLiteral("ok")).toBool());
    QCOMPARE(target, QStringLiteral("addon:whisper.small"));
}

// Batch B: the tracking toolbox over TrackingController. The video is never decoded here (no
// track_motion run), so a clip with a missing file is enough: trackers, targets and refusals only.
void McpTest::trackingToolboxDrivesTheTracker()
{
    QStandardPaths::setTestModeEnabled(true);
    AssetLibrary library;
    AppController state(&library);
    drift::mcp::McpDispatcher dispatcher(&state);

    QVERIFY(drift::mcp::toolboxNames().contains(QStringLiteral("tracking")));
    for (const char *op : {"list_trackers", "add_tracker", "set_tracker", "track_motion", "tracking_status",
                           "cancel_tracking", "attach_to_tracker", "detach_from_tracker", "add_tracker_mask",
                           "remove_tracker", "tracker_frame", "follow_object", "stop_follow"})
        QVERIFY2(drift::mcp::isKnownOp(QLatin1String(op)), op);

    drift::Track videoTrack{.type = drift::TrackType::Video};
    drift::Clip video;
    video.id = QStringLiteral("tracked-video");
    video.type = drift::ClipType::Video;
    video.name = QStringLiteral("street.mp4");
    video.path = QStringLiteral("/nonexistent/street.mp4");
    video.timelineStart = drift::secondsToUs(20.0);
    video.timelineDuration = drift::secondsToUs(5.0);
    video.srcOut = drift::secondsToUs(5.0);
    videoTrack.clips.append(video);
    state.project()->tracks().append(videoTrack);
    const QJsonObject onVideo{{QStringLiteral("clip"), video.id}};
    const auto with = [&](QJsonObject extra) {
        for (auto it = onVideo.constBegin(); it != onVideo.constEnd(); ++it)
            extra.insert(it.key(), it.value());
        return extra;
    };

    QJsonObject r = apply1(dispatcher, "tracking_status");
    QVERIFY(r.value(QStringLiteral("ok")).toBool());
    QVERIFY(!r.value(QStringLiteral("busy")).toBool());
    QCOMPARE(apply1(dispatcher, "cancel_tracking").value(QStringLiteral("cancelled")).toBool(), false);
    r = apply1(dispatcher, "list_trackers", onVideo);
    QVERIFY2(r.value(QStringLiteral("ok")).toBool(), qPrintable(dump(r)));
    QCOMPARE(r.value(QStringLiteral("trackers")).toArray().size(), 0);

    // add_tracker: a point at 21 s; outside the clip and a three-corner region are refused.
    QCOMPARE(apply1(dispatcher, "add_tracker", with({{QStringLiteral("x"), 0.5}, {QStringLiteral("y"), 0.4}, {QStringLiteral("at"), 30.0}}))
                 .value(QStringLiteral("error")).toString(), QStringLiteral("bad_args"));
    r = apply1(dispatcher, "add_tracker", with({{QStringLiteral("x"), 0.5}, {QStringLiteral("y"), 0.4},
                                                {QStringLiteral("at"), 21.0}, {QStringLiteral("name"), QStringLiteral("Car")}}));
    QVERIFY2(r.value(QStringLiteral("ok")).toBool(), qPrintable(dump(r)));
    const QString point = r.value(QStringLiteral("tracker")).toString();
    QVERIFY(!point.isEmpty());
    QCOMPARE(r.value(QStringLiteral("kind")).toString(), QStringLiteral("point"));
    QCOMPARE(r.value(QStringLiteral("name")).toString(), QStringLiteral("Car"));
    QVERIFY(std::abs(r.value(QStringLiteral("referenceSeconds")).toDouble() - 21.0) < 0.05);

    QJsonArray three;
    for (double x : {0.1, 0.9, 0.9})
        three.append(QJsonObject{{QStringLiteral("x"), x}, {QStringLiteral("y"), 0.2}});
    QCOMPARE(apply1(dispatcher, "add_tracker", with({{QStringLiteral("region"), three}})).value(QStringLiteral("error")).toString(),
             QStringLiteral("bad_args"));
    QJsonArray four = three;
    four.append(QJsonObject{{QStringLiteral("x"), 0.1}, {QStringLiteral("y"), 0.8}});
    r = apply1(dispatcher, "add_tracker", with({{QStringLiteral("region"), four}}));
    QVERIFY2(r.value(QStringLiteral("ok")).toBool(), qPrintable(dump(r)));
    const QString planar = r.value(QStringLiteral("tracker")).toString();
    QCOMPARE(r.value(QStringLiteral("kind")).toString(), QStringLiteral("planar"));
    QCOMPARE(apply1(dispatcher, "list_trackers", onVideo).value(QStringLiteral("trackers")).toArray().size(), 2);

    // set_tracker and tracker_frame.
    r = apply1(dispatcher, "set_tracker", with({{QStringLiteral("tracker"), point}, {QStringLiteral("solve"), QStringLiteral("translateRotate")},
                                                {QStringLiteral("min_confidence"), 0.6}}));
    QVERIFY2(r.value(QStringLiteral("ok")).toBool(), qPrintable(dump(r)));
    QCOMPARE(r.value(QStringLiteral("solve")).toString(), QStringLiteral("translateRotate"));
    QVERIFY(std::abs(r.value(QStringLiteral("minConfidence")).toDouble() - 0.6) < 1e-6);
    r = apply1(dispatcher, "tracker_frame", with({{QStringLiteral("tracker"), point}, {QStringLiteral("at"), 21.0}}));
    QVERIFY2(r.value(QStringLiteral("ok")).toBool(), qPrintable(dump(r)));
    const QJsonObject p0 = r.value(QStringLiteral("points")).toArray().at(0).toObject();
    QVERIFY(std::abs(p0.value(QStringLiteral("x")).toDouble() - 0.5) < 1e-3);
    QVERIFY(std::abs(p0.value(QStringLiteral("y")).toDouble() - 0.4) < 1e-3);
    QCOMPARE(r.value(QStringLiteral("confidence")).toArray().size(), 20);
    QCOMPARE(apply1(dispatcher, "tracker_frame", with({{QStringLiteral("tracker"), QStringLiteral("trk_missing")}}))
                 .value(QStringLiteral("error")).toString(), QStringLiteral("not_found"));

    // track_motion refusals that need no decoding.
    QCOMPARE(apply1(dispatcher, "track_motion", with({{QStringLiteral("tracker"), point}, {QStringLiteral("wait"), 0}}))
                 .value(QStringLiteral("error")).toString(), QStringLiteral("bad_args")); // both needs wait
    QCOMPARE(apply1(dispatcher, "track_motion", with({{QStringLiteral("tracker"), point}, {QStringLiteral("from"), 2.0}}))
                 .value(QStringLiteral("error")).toString(), QStringLiteral("bad_args"));

    // attach_to_tracker: a title over the video follows the point; its own clip cannot.
    r = apply1(dispatcher, "add_text", {{QStringLiteral("text"), QStringLiteral("Taxi")}, {QStringLiteral("at"), 20.5}});
    QVERIFY2(r.value(QStringLiteral("ok")).toBool(), qPrintable(dump(r)));
    const QString title = r.value(QStringLiteral("id")).toString();
    QVERIFY(!title.isEmpty());
    QCOMPARE(apply1(dispatcher, "attach_to_tracker", with({{QStringLiteral("tracker"), point}, {QStringLiteral("target"), video.id}}))
                 .value(QStringLiteral("error")).toString(), QStringLiteral("bad_args"));
    r = apply1(dispatcher, "attach_to_tracker", with({{QStringLiteral("tracker"), point}, {QStringLiteral("target"), title},
                                                      {QStringLiteral("mode"), QStringLiteral("follow")}}));
    QVERIFY2(r.value(QStringLiteral("ok")).toBool(), qPrintable(dump(r)));
    QCOMPARE(r.value(QStringLiteral("targets")).toArray().at(0).toObject().value(QStringLiteral("mode")).toString(),
             QStringLiteral("followClip"));
    r = apply1(dispatcher, "list_trackers", {{QStringLiteral("clip"), title}});
    QCOMPARE(r.value(QStringLiteral("driven_by")).toArray().size(), 1);
    r = apply1(dispatcher, "detach_from_tracker", with({{QStringLiteral("tracker"), point}, {QStringLiteral("target"), title}}));
    QVERIFY2(r.value(QStringLiteral("ok")).toBool(), qPrintable(dump(r)));
    QCOMPARE(r.value(QStringLiteral("targets")).toArray().size(), 0);

    // follow_object / stop_follow refusals.
    QCOMPARE(apply1(dispatcher, "follow_object", {{QStringLiteral("clip"), title}, {QStringLiteral("x"), 1.5}, {QStringLiteral("y"), 0.5}})
                 .value(QStringLiteral("error")).toString(), QStringLiteral("bad_args"));
    QCOMPARE(apply1(dispatcher, "stop_follow", {{QStringLiteral("clip"), title}}).value(QStringLiteral("error")).toString(),
             QStringLiteral("not_found"));

    // remove_tracker.
    r = apply1(dispatcher, "remove_tracker", with({{QStringLiteral("tracker"), planar}}));
    QVERIFY2(r.value(QStringLiteral("ok")).toBool(), qPrintable(dump(r)));
    QCOMPARE(apply1(dispatcher, "list_trackers", onVideo).value(QStringLiteral("trackers")).toArray().size(), 1);
}

// Batch C: the color toolbox over ColorController. Nothing is decoded: grades, looks and finishing
// effects are project edits, so clips with missing files are enough.
void McpTest::colorToolboxGradesClips()
{
    QStandardPaths::setTestModeEnabled(true);
    AssetLibrary library;
    AppController state(&library);
    drift::mcp::McpDispatcher dispatcher(&state);

    QVERIFY(drift::mcp::toolboxNames().contains(QStringLiteral("color")));
    for (const char *op : {"get_grade", "grade_clip", "reset_grade", "list_looks", "apply_look", "import_look",
                           "rename_look", "remove_look", "set_finishing", "grade_timeline", "copy_grade_to_all",
                           "grade_bypass"})
        QVERIFY2(drift::mcp::isKnownOp(QLatin1String(op)), op);

    drift::Track videoTrack{.type = drift::TrackType::Video};
    for (int i = 0; i < 2; ++i) {
        drift::Clip video;
        video.id = QStringLiteral("graded-%1").arg(i);
        video.type = drift::ClipType::Video;
        video.name = QStringLiteral("shot%1.mp4").arg(i);
        video.path = QStringLiteral("/nonexistent/shot%1.mp4").arg(i);
        video.timelineStart = drift::secondsToUs(5.0 * i);
        video.timelineDuration = drift::secondsToUs(5.0);
        video.srcOut = drift::secondsToUs(5.0);
        videoTrack.clips.append(video);
    }
    state.project()->tracks().append(videoTrack);
    drift::Track audioTrack{.type = drift::TrackType::Audio};
    drift::Clip music;
    music.id = QStringLiteral("music");
    music.type = drift::ClipType::Audio;
    music.path = QStringLiteral("/nonexistent/music.wav");
    music.timelineDuration = drift::secondsToUs(10.0);
    music.srcOut = drift::secondsToUs(10.0);
    audioTrack.clips.append(music);
    state.project()->tracks().append(audioTrack);
    const QJsonObject first{{QStringLiteral("clip"), QStringLiteral("graded-0")}};
    const auto with = [&](QJsonObject extra) {
        extra.insert(QStringLiteral("clip"), QStringLiteral("graded-0"));
        return extra;
    };
    const auto exposureOf = [](const QJsonObject &grade) {
        return grade.value(QStringLiteral("params")).toObject().value(QStringLiteral("exposure")).toDouble();
    };

    // get_grade: neutral, with the value list; audio cannot be graded.
    QJsonObject r = apply1(dispatcher, "get_grade", first);
    QVERIFY2(r.value(QStringLiteral("ok")).toBool(), qPrintable(dump(r)));
    QCOMPARE(r.value(QStringLiteral("clip")).toString(), QStringLiteral("graded-0"));
    QVERIFY(!r.value(QStringLiteral("hasGrade")).toBool());
    bool hasExposure = false;
    for (const QJsonValue &spec : r.value(QStringLiteral("specs")).toArray())
        hasExposure = hasExposure || spec.toObject().value(QStringLiteral("key")).toString() == QLatin1String("exposure");
    QVERIFY(hasExposure);
    QVERIFY(r.value(QStringLiteral("finishingSpecs")).toObject().contains(QStringLiteral("film_grain")));
    QCOMPARE(apply1(dispatcher, "get_grade", {{QStringLiteral("clip"), QStringLiteral("music")}})
                 .value(QStringLiteral("error")).toString(), QStringLiteral("type_mismatch"));

    // grade_clip: one undo step; bad keys, ranges and curves change nothing.
    const int undoBefore = state.undoIndex();
    r = apply1(dispatcher, "grade_clip", with({{QStringLiteral("params"), QJsonObject{{QStringLiteral("exposure"), 0.5},
                                                                                     {QStringLiteral("saturation"), 0.75},
                                                                                     {QStringLiteral("gain"), QJsonArray{0.1, 0.0}}}}}));
    QVERIFY2(r.value(QStringLiteral("ok")).toBool(), qPrintable(dump(r)));
    QVERIFY(r.value(QStringLiteral("hasGrade")).toBool());
    QVERIFY(std::abs(exposureOf(r) - 0.5) < 1e-6);
    QVERIFY(r.value(QStringLiteral("modifiedGroups")).toArray().contains(QStringLiteral("Light")));
    QCOMPARE(state.undoIndex(), undoBefore + 1);
    QCOMPARE(apply1(dispatcher, "grade_clip", with({{QStringLiteral("params"), QJsonObject{{QStringLiteral("glow"), 1.0}}}}))
                 .value(QStringLiteral("error")).toString(), QStringLiteral("bad_args"));
    QCOMPARE(apply1(dispatcher, "grade_clip", with({{QStringLiteral("params"), QJsonObject{{QStringLiteral("exposure"), 9.0}}}}))
                 .value(QStringLiteral("error")).toString(), QStringLiteral("bad_args"));
    QCOMPARE(apply1(dispatcher, "grade_clip", with({{QStringLiteral("params"), QJsonObject{{QStringLiteral("curveMaster"),
                                                                                           QJsonArray{QJsonArray{0.5, 0.5}}}}}}))
                 .value(QStringLiteral("error")).toString(), QStringLiteral("bad_args"));
    QCOMPARE(state.undoIndex(), undoBefore + 1);
    r = apply1(dispatcher, "grade_clip", with({{QStringLiteral("params"), QJsonObject{{QStringLiteral("curveMaster"),
                                                                                     QJsonArray{QJsonArray{0.0, 0.05}, QJsonArray{0.5, 0.55}, QJsonArray{1.0, 1.0}}}}}}));
    QVERIFY2(r.value(QStringLiteral("ok")).toBool(), qPrintable(dump(r)));
    QVERIFY(r.value(QStringLiteral("modifiedGroups")).toArray().contains(QStringLiteral("Curves")));

    // reset_grade: one group, then everything.
    r = apply1(dispatcher, "reset_grade", with({{QStringLiteral("groups"), QJsonArray{QStringLiteral("Light")}}}));
    QVERIFY2(r.value(QStringLiteral("ok")).toBool(), qPrintable(dump(r)));
    QVERIFY(std::abs(exposureOf(r)) < 1e-6);
    QVERIFY(r.value(QStringLiteral("modifiedGroups")).toArray().contains(QStringLiteral("Color")));
    QCOMPARE(apply1(dispatcher, "reset_grade", with({{QStringLiteral("groups"), QJsonArray{QStringLiteral("Sparkle")}}}))
                 .value(QStringLiteral("error")).toString(), QStringLiteral("bad_args"));
    r = apply1(dispatcher, "reset_grade", first);
    QCOMPARE(r.value(QStringLiteral("modifiedGroups")).toArray().size(), 0);

    // Looks: unknown ids refused; a .cube imports, applies, renames and is removed.
    QVERIFY(apply1(dispatcher, "list_looks").value(QStringLiteral("ok")).toBool());
    QCOMPARE(apply1(dispatcher, "apply_look", with({{QStringLiteral("look"), QStringLiteral("no-such-look")}}))
                 .value(QStringLiteral("error")).toString(), QStringLiteral("not_found"));
    QCOMPARE(apply1(dispatcher, "import_look", {{QStringLiteral("path"), QStringLiteral("relative.cube")}})
                 .value(QStringLiteral("error")).toString(), QStringLiteral("bad_args"));
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString cubePath = dir.filePath(QStringLiteral("Warm Test.cube"));
    {
        QFile cube(cubePath);
        QVERIFY(cube.open(QIODevice::WriteOnly | QIODevice::Text));
        cube.write("TITLE \"Warm Test\"\nLUT_3D_SIZE 2\n"
                   "0 0 0\n1 0 0\n0 1 0\n1 1 0\n0 0 1\n1 0 1\n0 1 1\n1 1 1\n");
    }
    r = apply1(dispatcher, "import_look", with({{QStringLiteral("path"), cubePath}, {QStringLiteral("amount"), 0.6}}));
    QVERIFY2(r.value(QStringLiteral("ok")).toBool(), qPrintable(dump(r)));
    const QString lookId = r.value(QStringLiteral("look")).toObject().value(QStringLiteral("id")).toString();
    QVERIFY(!lookId.isEmpty());
    QVERIFY(r.value(QStringLiteral("look")).toObject().value(QStringLiteral("userInstalled")).toBool());
    QCOMPARE(r.value(QStringLiteral("grade")).toObject().value(QStringLiteral("params")).toObject()
                 .value(QStringLiteral("look")).toString(), lookId);
    r = apply1(dispatcher, "rename_look", {{QStringLiteral("look"), lookId}, {QStringLiteral("name"), QStringLiteral("Sunset")}});
    QVERIFY2(r.value(QStringLiteral("ok")).toBool(), qPrintable(dump(r)));
    QCOMPARE(r.value(QStringLiteral("look")).toObject().value(QStringLiteral("label")).toString(), QStringLiteral("Sunset"));
    QCOMPARE(apply1(dispatcher, "remove_look", {{QStringLiteral("look"), lookId}}).value(QStringLiteral("error")).toString(),
             QStringLiteral("conflict")); // graded-0 uses it
    r = apply1(dispatcher, "apply_look", with({{QStringLiteral("look"), QStringLiteral("none")}}));
    QVERIFY2(r.value(QStringLiteral("ok")).toBool(), qPrintable(dump(r)));
    r = apply1(dispatcher, "remove_look", {{QStringLiteral("look"), lookId}});
    QVERIFY2(r.value(QStringLiteral("ok")).toBool(), qPrintable(dump(r)));

    // Finishing: add, tune, refuse unknown values, remove.
    r = apply1(dispatcher, "set_finishing", with({{QStringLiteral("effect"), QStringLiteral("film_grain")}, {QStringLiteral("on"), true}}));
    QVERIFY2(r.value(QStringLiteral("ok")).toBool(), qPrintable(dump(r)));
    QVERIFY(r.value(QStringLiteral("finishing")).toObject().value(QStringLiteral("present")).toBool());
    QCOMPARE(apply1(dispatcher, "set_finishing", with({{QStringLiteral("effect"), QStringLiteral("film_grain")},
                                                       {QStringLiteral("params"), QJsonObject{{QStringLiteral("sparkle"), 1.0}}}}))
                 .value(QStringLiteral("error")).toString(), QStringLiteral("bad_args"));
    QCOMPARE(apply1(dispatcher, "set_finishing", with({{QStringLiteral("effect"), QStringLiteral("lens_flare")}}))
                 .value(QStringLiteral("error")).toString(), QStringLiteral("bad_args"));
    r = apply1(dispatcher, "set_finishing", with({{QStringLiteral("effect"), QStringLiteral("film_grain")}, {QStringLiteral("on"), false}}));
    QVERIFY(!r.value(QStringLiteral("finishing")).toObject().value(QStringLiteral("present")).toBool());

    // copy_grade_to_all reaches the other video clip; bypass is preview-only.
    QVERIFY(apply1(dispatcher, "grade_clip", with({{QStringLiteral("params"), QJsonObject{{QStringLiteral("exposure"), 0.3}}}}))
                .value(QStringLiteral("ok")).toBool());
    r = apply1(dispatcher, "copy_grade_to_all", first);
    QVERIFY2(r.value(QStringLiteral("ok")).toBool(), qPrintable(dump(r)));
    QCOMPARE(r.value(QStringLiteral("applied")).toInt(), 1);
    QVERIFY(std::abs(exposureOf(apply1(dispatcher, "get_grade", {{QStringLiteral("clip"), QStringLiteral("graded-1")}})) - 0.3) < 1e-6);
    const int undoBypass = state.undoIndex();
    QVERIFY(apply1(dispatcher, "grade_bypass", with({{QStringLiteral("on"), true}})).value(QStringLiteral("bypass")).toBool());
    QVERIFY(!apply1(dispatcher, "grade_bypass", with({{QStringLiteral("on"), false}})).value(QStringLiteral("bypass")).toBool());
    QCOMPARE(state.undoIndex(), undoBypass);

    // grade_timeline: made once, found the second time.
    r = apply1(dispatcher, "grade_timeline", {{QStringLiteral("params"), QJsonObject{{QStringLiteral("contrast"), 0.2}}}});
    QVERIFY2(r.value(QStringLiteral("ok")).toBool(), qPrintable(dump(r)));
    QVERIFY(r.value(QStringLiteral("created")).toBool());
    const QString timelineGrade = r.value(QStringLiteral("clip")).toString();
    QVERIFY(!timelineGrade.isEmpty());
    r = apply1(dispatcher, "grade_timeline");
    QVERIFY(!r.value(QStringLiteral("created")).toBool());
    QCOMPARE(r.value(QStringLiteral("clip")).toString(), timelineGrade);
}

// Batch D: restore, stems, short clips, tagging and AI Fill. No models are installed here, so the
// model-backed ops must refuse with model_missing (naming the add-on) or a clear reason; AI Fill
// needs no model and is exercised end to end when the vector renderer is built in.
void McpTest::aiFeatureOpsReachTheControllers()
{
    QStandardPaths::setTestModeEnabled(true);
    AssetLibrary library;
    AppController state(&library);
    drift::mcp::McpDispatcher dispatcher(&state);

    for (const char *op : {"list_restore_models", "restore_clip", "separate_stems", "find_highlights",
                           "make_short_clips", "tag_media", "list_media_tags", "remove_media_tags", "ai_fill",
                           "ai_fill_versions", "switch_ai_fill_version", "ai_feature_status", "cancel_ai_feature",
                           "list_accents", "improve_accent"})
        QVERIFY2(drift::mcp::isKnownOp(QLatin1String(op)), op);

    drift::Track videoTrack{.type = drift::TrackType::Video};
    drift::Clip video;
    video.id = QStringLiteral("long-video");
    video.type = drift::ClipType::Video;
    video.name = QStringLiteral("talk.mp4");
    video.path = QStringLiteral("/nonexistent/talk.mp4");
    video.timelineDuration = drift::secondsToUs(60.0);
    video.srcOut = drift::secondsToUs(60.0);
    videoTrack.clips.append(video);
    state.project()->tracks().append(videoTrack);
    const QJsonObject onVideo{{QStringLiteral("clip"), video.id}};
    const auto errorOf = [&](const char *op, const QJsonObject &args = {}) {
        return apply1(dispatcher, op, args).value(QStringLiteral("error")).toString();
    };

    // Status and cancel with nothing running.
    QJsonObject r = apply1(dispatcher, "ai_feature_status");
    QVERIFY2(r.value(QStringLiteral("ok")).toBool(), qPrintable(dump(r)));
    QVERIFY(r.contains(QStringLiteral("stems")));
    QVERIFY(r.contains(QStringLiteral("highlights")));
    QVERIFY(r.contains(QStringLiteral("tagging")));
    QCOMPARE(apply1(dispatcher, "cancel_ai_feature", {{QStringLiteral("feature"), QStringLiteral("stems")}})
                 .value(QStringLiteral("cancelled")).toBool(), false);
    QCOMPARE(errorOf("cancel_ai_feature", {{QStringLiteral("feature"), QStringLiteral("restore")}}), QStringLiteral("bad_args"));

    // Accents: each says what it still needs, and a run without it names the same add-ons.
    r = apply1(dispatcher, "list_accents");
    const QJsonArray accents = r.value(QStringLiteral("accents")).toArray();
    QCOMPARE(accents.size(), 9);
    QCOMPARE(accents.first().toObject().value(QStringLiteral("id")).toString(), QStringLiteral("en-us"));
    QCOMPARE(errorOf("improve_accent", {{QStringLiteral("track"), 99}}), QStringLiteral("not_found"));
    QJsonObject accentArgs = onVideo;
    accentArgs.insert(QStringLiteral("accent"), QStringLiteral("klingon"));
    QCOMPARE(errorOf("improve_accent", accentArgs), QStringLiteral("bad_args"));
    if (!accents.last().toObject().value(QStringLiteral("ready")).toBool()) {
        accentArgs.insert(QStringLiteral("accent"), QStringLiteral("neutral"));
        r = apply1(dispatcher, "improve_accent", accentArgs);
        QCOMPARE(r.value(QStringLiteral("error")).toString(), QStringLiteral("model_missing"));
        QCOMPARE(r.value(QStringLiteral("addons")).toArray(),
                 accents.last().toObject().value(QStringLiteral("addons")).toArray());
    }

    // Restore: the model list answers; a run needs models (and a model id).
    r = apply1(dispatcher, "list_restore_models");
    QVERIFY2(r.value(QStringLiteral("ok")).toBool(), qPrintable(dump(r)));
    const QString restoreError = errorOf("restore_clip", onVideo);
    QVERIFY2(restoreError == QLatin1String(r.value(QStringLiteral("models")).toArray().isEmpty() ? "model_missing" : "bad_args"),
             qPrintable(restoreError));

    // Stems: no HTDemucs here.
    r = apply1(dispatcher, "separate_stems", onVideo);
    QVERIFY(!r.value(QStringLiteral("ok")).toBool());
    if (r.value(QStringLiteral("error")).toString() == QLatin1String("model_missing"))
        QVERIFY(r.value(QStringLiteral("addons")).toArray().contains(QStringLiteral("htdemucs.v4")));
    QCOMPARE(errorOf("separate_stems", {{QStringLiteral("clip"), video.id}, {QStringLiteral("output"), QStringLiteral("drums")}}),
             QStringLiteral("bad_args")); // the schema's enum refuses it before any model check

    // Short clips: a clip with no bin media cannot be analyzed; nothing to make yet.
    QCOMPARE(errorOf("find_highlights", onVideo), QStringLiteral("type_mismatch"));
    QCOMPARE(errorOf("make_short_clips"), QStringLiteral("bad_state"));

    // Tagging: the list answers; tagging needs a model; unknown assets are refused.
    r = apply1(dispatcher, "list_media_tags");
    QVERIFY2(r.value(QStringLiteral("ok")).toBool(), qPrintable(dump(r)));
    QCOMPARE(r.value(QStringLiteral("media")).toArray().size(), 0);
    if (!r.value(QStringLiteral("canSee")).toBool() && !r.value(QStringLiteral("canHear")).toBool())
        QCOMPARE(errorOf("tag_media"), QStringLiteral("model_missing"));
    QCOMPARE(errorOf("remove_media_tags", {{QStringLiteral("asset"), QStringLiteral("no-such-asset")}}), QStringLiteral("not_found"));

    // AI Fill: exactly one source; a non-fill clip has no versions.
    QCOMPARE(errorOf("ai_fill", {{QStringLiteral("start"), 1.0}, {QStringLiteral("end"), 3.0}}), QStringLiteral("bad_args"));
    QCOMPARE(errorOf("ai_fill_versions", onVideo), QStringLiteral("not_found"));
    if (!state.vectorSupportAvailable())
        return;
    const auto svgDoc = [](const char *fill) {
        return QStringLiteral("<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"320\" height=\"180\">"
                              "<circle cx=\"160\" cy=\"90\" r=\"60\" fill=\"%1\"/></svg>").arg(QLatin1String(fill));
    };
    QCOMPARE(errorOf("ai_fill", {{QStringLiteral("start"), 1.0}, {QStringLiteral("end"), 3.0},
                                 {QStringLiteral("svg"), svgDoc("#ff0000")}, {QStringLiteral("path"), QStringLiteral("/x.svg")}}),
             QStringLiteral("bad_args"));
    r = apply1(dispatcher, "ai_fill", {{QStringLiteral("start"), 1.0}, {QStringLiteral("end"), 3.0},
                                       {QStringLiteral("svg"), svgDoc("#ff0000")}, {QStringLiteral("prompt"), QStringLiteral("a red dot")},
                                       {QStringLiteral("title"), QStringLiteral("Dot")}});
    QVERIFY2(r.value(QStringLiteral("ok")).toBool(), qPrintable(dump(r)));
    const QString fill = r.value(QStringLiteral("id")).toString();
    QVERIFY(!fill.isEmpty());
    r = apply1(dispatcher, "ai_fill", {{QStringLiteral("clip"), fill}, {QStringLiteral("svg"), svgDoc("#00aa00")},
                                       {QStringLiteral("prompt"), QStringLiteral("make it green")}});
    QVERIFY2(r.value(QStringLiteral("ok")).toBool(), qPrintable(dump(r)));
    r = apply1(dispatcher, "ai_fill_versions", {{QStringLiteral("clip"), fill}});
    QVERIFY2(r.value(QStringLiteral("ok")).toBool(), qPrintable(dump(r)));
    QCOMPARE(r.value(QStringLiteral("versions")).toArray().size(), 2);
    QCOMPARE(errorOf("switch_ai_fill_version", {{QStringLiteral("clip"), fill}, {QStringLiteral("index"), 5}}), QStringLiteral("bad_args"));
    r = apply1(dispatcher, "switch_ai_fill_version", {{QStringLiteral("clip"), fill}, {QStringLiteral("index"), 0}});
    QVERIFY2(r.value(QStringLiteral("ok")).toBool(), qPrintable(dump(r)));
    QCOMPARE(r.value(QStringLiteral("current")).toInt(), 0);
    QCOMPARE(errorOf("ai_fill", {{QStringLiteral("clip"), video.id}, {QStringLiteral("svg"), svgDoc("#0000ff")}}),
             QStringLiteral("not_found"));
}

void McpTest::creativeOpsReachThePanels()
{
    QStandardPaths::setTestModeEnabled(true);
    AssetLibrary library;
    AppController state(&library);
    drift::mcp::McpDispatcher dispatcher(&state);

    for (const char *op : {"list_split_layouts", "add_split_screen", "get_split_screen", "set_split_screen",
                           "set_split_cell", "list_masks", "add_mask", "edit_mask", "mask_path_key",
                           "convert_clip_to_mask", "mask_to_effect_layer", "list_face_props", "add_face_prop",
                           "import_face_props", "list_title_templates", "template_controls", "set_template_control",
                           "install_title_template", "import_font", "install_google_font", "source_marks",
                           "set_source_ranges", "edit_source_markers", "rate_asset", "make_subclips",
                           "auto_split_source"})
        QVERIFY2(drift::mcp::isKnownOp(QLatin1String(op)), op);

    drift::Track videoTrack{.type = drift::TrackType::Video};
    drift::Clip video;
    video.id = QStringLiteral("picture");
    video.type = drift::ClipType::Video;
    video.name = QStringLiteral("shot.mp4");
    video.path = QStringLiteral("/nonexistent/shot.mp4");
    video.timelineDuration = drift::secondsToUs(10.0);
    video.srcOut = drift::secondsToUs(10.0);
    videoTrack.clips.append(video);
    state.project()->tracks().append(videoTrack);
    const QJsonObject onVideo{{QStringLiteral("clip"), video.id}};
    const auto errorOf = [&](const char *op, const QJsonObject &args = {}) {
        return apply1(dispatcher, op, args).value(QStringLiteral("error")).toString();
    };

    // Split screen: the layouts answer; an unknown one is refused; a split screen clip is made and edited.
    QJsonObject r = apply1(dispatcher, "list_split_layouts");
    QVERIFY2(r.value(QStringLiteral("ok")).toBool(), qPrintable(dump(r)));
    const QJsonArray layouts = r.value(QStringLiteral("layouts")).toArray();
    QVERIFY(!layouts.isEmpty());
    QCOMPARE(errorOf("add_split_screen", {{QStringLiteral("layout"), QStringLiteral("no-such-layout")}}), QStringLiteral("not_found"));
    QCOMPARE(errorOf("get_split_screen", onVideo), QStringLiteral("type_mismatch"));
    QCOMPARE(errorOf("add_split_screen", {{QStringLiteral("layout"), layouts.first()[QStringLiteral("id")].toString()},
                                          {QStringLiteral("clips"), QJsonArray{video.id}}}),
             QStringLiteral("bad_args")); // one clip is not a split screen
    r = apply1(dispatcher, "add_split_screen", {{QStringLiteral("layout"), layouts.first()[QStringLiteral("id")].toString()},
                                                {QStringLiteral("at"), 20.0}});
    QVERIFY2(r.value(QStringLiteral("ok")).toBool(), qPrintable(dump(r)));
    const QString split = r.value(QStringLiteral("clip")).toString();
    QVERIFY(!split.isEmpty());
    const int cells = layouts.first()[QStringLiteral("cells")].toInt();
    QCOMPARE(r.value(QStringLiteral("cellViews")).toArray().size(), cells);
    r = apply1(dispatcher, "set_split_screen", {{QStringLiteral("clip"), split}, {QStringLiteral("border_width"), 6.0},
                                                {QStringLiteral("border_color"), QStringLiteral("#ff0000")}});
    QVERIFY2(r.value(QStringLiteral("ok")).toBool(), qPrintable(dump(r)));
    QCOMPARE(errorOf("set_split_cell", {{QStringLiteral("clip"), split}, {QStringLiteral("cell"), cells}}), QStringLiteral("bad_args"));
    QCOMPARE(errorOf("set_split_cell", {{QStringLiteral("clip"), split}, {QStringLiteral("cell"), 0}, {QStringLiteral("zoom"), 2.0}}),
             QStringLiteral("bad_state")); // an empty cell has nothing to frame

    // Masks: a rectangle is drawn, listed, edited and removed.
    r = apply1(dispatcher, "list_masks", onVideo);
    QVERIFY2(r.value(QStringLiteral("ok")).toBool(), qPrintable(dump(r)));
    QCOMPARE(r.value(QStringLiteral("masks")).toArray().size(), 0);
    QCOMPARE(errorOf("add_mask", {{QStringLiteral("clip"), video.id}, {QStringLiteral("type"), QStringLiteral("polygon")},
                                  {QStringLiteral("points"), QJsonArray{QJsonObject{{QStringLiteral("x"), 0.1}, {QStringLiteral("y"), 0.1}}}}}),
             QStringLiteral("bad_args"));
    r = apply1(dispatcher, "add_mask", {{QStringLiteral("clip"), video.id}, {QStringLiteral("type"), QStringLiteral("ellipse")}});
    QVERIFY2(r.value(QStringLiteral("ok")).toBool(), qPrintable(dump(r)));
    const QString mask = r.value(QStringLiteral("mask")).toString();
    QVERIFY(!mask.isEmpty());
    QCOMPARE(r.value(QStringLiteral("masks")).toArray().size(), 1);
    r = apply1(dispatcher, "edit_mask", {{QStringLiteral("mask"), mask}, {QStringLiteral("invert"), true}});
    QVERIFY2(r.value(QStringLiteral("ok")).toBool(), qPrintable(dump(r)));
    QCOMPARE(apply1(dispatcher, "list_masks", onVideo).value(QStringLiteral("masks")).toArray().first()[QStringLiteral("invert")].toBool(), true);
    QCOMPARE(errorOf("edit_mask", {{QStringLiteral("mask"), QStringLiteral("no-such-mask")}}), QStringLiteral("not_found"));
    QVERIFY(apply1(dispatcher, "edit_mask", {{QStringLiteral("mask"), mask}, {QStringLiteral("remove"), true}}).value(QStringLiteral("ok")).toBool());
    QCOMPARE(apply1(dispatcher, "list_masks", onVideo).value(QStringLiteral("masks")).toArray().size(), 0);

    // Face props, title templates and fonts: the lists answer; bad ids and paths are refused.
    QVERIFY(apply1(dispatcher, "list_face_props").value(QStringLiteral("ok")).toBool());
    QCOMPARE(errorOf("add_face_prop", {{QStringLiteral("clip"), video.id}, {QStringLiteral("prop"), QStringLiteral("no-such-prop")}}),
             QStringLiteral("not_found"));
    QCOMPARE(errorOf("import_face_props", {{QStringLiteral("path"), QStringLiteral("/nonexistent/props.zip")}}), QStringLiteral("not_found"));
    r = apply1(dispatcher, "list_title_templates", {{QStringLiteral("limit"), 5}});
    QVERIFY2(r.value(QStringLiteral("ok")).toBool(), qPrintable(dump(r)));
    QVERIFY(r.value(QStringLiteral("templates")).toArray().size() <= 5);
    QCOMPARE(errorOf("template_controls", onVideo), QStringLiteral("type_mismatch"));
    QCOMPARE(errorOf("install_title_template", {{QStringLiteral("path"), QStringLiteral("/nonexistent/title.json")}}), QStringLiteral("not_found"));
    QCOMPARE(errorOf("import_font", {{QStringLiteral("path"), QStringLiteral("relative.ttf")}}), QStringLiteral("not_found"));
    QCOMPARE(errorOf("install_google_font"), QStringLiteral("bad_args"));

    // Source Lab: an unknown bin item is refused; ratings are -1..1 (the schema).
    QCOMPARE(errorOf("source_marks", {{QStringLiteral("asset"), QStringLiteral("no-such-asset")}}), QStringLiteral("not_found"));
    QCOMPARE(errorOf("rate_asset", {{QStringLiteral("asset"), QStringLiteral("no-such-asset")}, {QStringLiteral("rating"), 3}}),
             QStringLiteral("bad_args"));
}

void McpTest::cliParsesTheCommandLine()
{
    using drift::mcp::parseCliArguments;
    const QByteArray batch = R"([{"tool":"add_text","args":{"text":"Hi"}},{"tool":"seek","args":{"t":1}}])";
    const auto reader = [&](const QString &path, bool *ok) {
        *ok = path == QLatin1String("ops.json") || path == QLatin1String("-") || path == QLatin1String("args.json")
              || path == QLatin1String("bad.json");
        if (path == QLatin1String("args.json"))
            return QByteArray(R"({"text":"From a file"})");
        if (path == QLatin1String("bad.json"))
            return QByteArray(R"({"nothing":1})");
        return batch;
    };
    const auto parse = [&](const QStringList &args) { return parseCliArguments(QStringList{QStringLiteral("dafin")} + args, reader); };

    QVERIFY(drift::mcp::isCliCall({QStringLiteral("dafin"), QStringLiteral("--call"), QStringLiteral("inspect")}));
    QVERIFY(!drift::mcp::isCliCall({QStringLiteral("dafin"), QStringLiteral("--headless")}));

    drift::mcp::CliRequest r = parse({QStringLiteral("--call"), QStringLiteral("inspect")});
    QVERIFY2(r.error.isEmpty(), qPrintable(r.error));
    QCOMPARE(r.tool, QStringLiteral("inspect"));
    QVERIFY(r.args.isEmpty());

    // key=value: JSON values when they parse, text otherwise.
    r = parse({QStringLiteral("--call"), QStringLiteral("add_text"), QStringLiteral("text=Hello world"), QStringLiteral("at=2.5"),
               QStringLiteral("bold=true"), QStringLiteral("list=[1,2]"), QStringLiteral("name=\"7\""), QStringLiteral("--compact")});
    QVERIFY2(r.error.isEmpty(), qPrintable(r.error));
    QCOMPARE(r.args.value(QStringLiteral("text")).toString(), QStringLiteral("Hello world"));
    QCOMPARE(r.args.value(QStringLiteral("at")).toDouble(), 2.5);
    QCOMPARE(r.args.value(QStringLiteral("bold")).toBool(), true);
    QCOMPARE(r.args.value(QStringLiteral("list")).toArray().size(), 2);
    QCOMPARE(r.args.value(QStringLiteral("name")).toString(), QStringLiteral("7"));
    QVERIFY(r.compact);

    r = parse({QStringLiteral("--call"), QStringLiteral("add_text"), QStringLiteral(R"({"text":"Hi","at":1})")});
    QCOMPARE(r.args.value(QStringLiteral("at")).toInt(), 1);
    r = parse({QStringLiteral("--call"), QStringLiteral("add_text"), QStringLiteral("@args.json")});
    QCOMPARE(r.args.value(QStringLiteral("text")).toString(), QStringLiteral("From a file"));
    QVERIFY(!parse({QStringLiteral("--call"), QStringLiteral("add_text"), QStringLiteral("{bad")}).error.isEmpty());
    QVERIFY(!parse({QStringLiteral("--call"), QStringLiteral("add_text"), QStringLiteral("@missing.json")}).error.isEmpty());
    QVERIFY(!parse({QStringLiteral("--call")}).error.isEmpty());
    QVERIFY(!parse({QStringLiteral("--call"), QStringLiteral("add_text"), QStringLiteral("stray")}).error.isEmpty());
    QVERIFY(!parse({QStringLiteral("--frobnicate")}).error.isEmpty());
    QVERIFY(!parse({}).error.isEmpty());

    // --run: a list of ops, apply's own {ops}, or one op; --atomic only for batches.
    r = parse({QStringLiteral("--run"), QStringLiteral("ops.json"), QStringLiteral("--atomic"), QStringLiteral("--project"),
               QStringLiteral("film.drift"), QStringLiteral("--save")});
    QVERIFY2(r.error.isEmpty(), qPrintable(r.error));
    QCOMPARE(r.tool, QStringLiteral("apply"));
    QCOMPARE(r.args.value(QStringLiteral("ops")).toArray().size(), 2);
    QCOMPARE(r.args.value(QStringLiteral("atomic")).toBool(), true);
    QCOMPARE(r.projectPath, QStringLiteral("film.drift"));
    QVERIFY(r.save);
    QVERIFY(!parse({QStringLiteral("--run"), QStringLiteral("bad.json")}).error.isEmpty());
    QVERIFY(!parse({QStringLiteral("--call"), QStringLiteral("inspect"), QStringLiteral("--atomic")}).error.isEmpty());
    QVERIFY(!parse({QStringLiteral("--call"), QStringLiteral("inspect"), QStringLiteral("--run"), QStringLiteral("ops.json")}).error.isEmpty());

    // --attach takes an optional pid and never a project.
    r = parse({QStringLiteral("--call"), QStringLiteral("inspect"), QStringLiteral("--attach"), QStringLiteral("4242")});
    QVERIFY(r.attach);
    QCOMPARE(r.pid, qint64(4242));
    r = parse({QStringLiteral("--attach"), QStringLiteral("--call"), QStringLiteral("inspect")});
    QVERIFY2(r.error.isEmpty() && r.attach && r.pid == 0, qPrintable(r.error));
    QVERIFY(!parse({QStringLiteral("--call"), QStringLiteral("inspect"), QStringLiteral("--attach"), QStringLiteral("film.drift")}).error.isEmpty());
    QVERIFY(parse({QStringLiteral("--call"), QStringLiteral("x"), QStringLiteral("-h")}).help);
}

void McpTest::cliRunsOneCallAndExits()
{
    QStandardPaths::setTestModeEnabled(true);
    AssetLibrary library;
    AppController state(&library);
    drift::mcp::McpDispatcher dispatcher(&state);
    const drift::mcp::CliRunner real = [&](const QString &name, const QJsonObject &args) {
        return drift::mcp::runTool(dispatcher, name, args);
    };
    const auto request = [](const QString &tool, const QJsonObject &args = {}) {
        drift::mcp::CliRequest r;
        r.tool = tool;
        r.args = args;
        return r;
    };
    const auto json = [](const QByteArray &bytes) { return QJsonDocument::fromJson(bytes).object(); };

    // A tool and an op through the real dispatcher.
    drift::mcp::CliOutcome o = drift::mcp::runCliRequest(request(QStringLiteral("catalog"), {{QStringLiteral("brief"), true}}), real);
    QCOMPARE(o.exitCode, 0);
    QVERIFY2(json(o.out).value(QStringLiteral("toolboxes")).isArray(), o.out.left(200).constData());
    o = drift::mcp::runCliRequest(request(QStringLiteral("add_text"), {{QStringLiteral("text"), QStringLiteral("Hi")}, {QStringLiteral("at"), 0.0}}), real);
    QVERIFY2(o.exitCode == 0, o.out.constData());
    QCOMPARE(json(drift::mcp::runCliRequest(request(QStringLiteral("inspect")), real).out).value(QStringLiteral("clips")).toInt(), 1);

    // A failed op exits 1 with its error; a bad command line exits 2 with the usage.
    o = drift::mcp::runCliRequest(request(QStringLiteral("seek"), {{QStringLiteral("at"), QStringLiteral("soon")}}), real);
    QCOMPARE(o.exitCode, 1);
    QCOMPARE(json(o.out).value(QStringLiteral("ok")).toBool(), false);
    drift::mcp::CliRequest bad;
    bad.error = QStringLiteral("Unknown option");
    o = drift::mcp::runCliRequest(bad, real);
    QCOMPARE(o.exitCode, 2);
    QVERIFY(o.err.contains("--call"));

    // No editor to attach to exits 3.
    const drift::mcp::CliRunner nobody = [](const QString &, const QJsonObject &) {
        return drift::mcp::textResult(drift::mcp::err("no_instance", QStringLiteral("No running Dafin")));
    };
    QCOMPARE(drift::mcp::runCliRequest(request(QStringLiteral("inspect")), nobody).exitCode, 3);

    // An image reply is written to --out, else described.
    const QByteArray png("\x89PNG fake", 9);
    const drift::mcp::CliRunner picture = [&](const QString &, const QJsonObject &) {
        return QJsonObject{{QStringLiteral("content"), QJsonArray{QJsonObject{{QStringLiteral("type"), QStringLiteral("image")},
                                                                              {QStringLiteral("mimeType"), QStringLiteral("image/png")},
                                                                              {QStringLiteral("data"), QString::fromLatin1(png.toBase64())}},
                                                                  QJsonObject{{QStringLiteral("type"), QStringLiteral("text")},
                                                                              {QStringLiteral("text"), QStringLiteral(R"({"ok":true,"t":1})")}}}},
                           {QStringLiteral("isError"), false}};
    };
    QTemporaryDir dir;
    drift::mcp::CliRequest capture = request(QStringLiteral("capture"));
    capture.outPath = dir.filePath(QStringLiteral("frame.png"));
    o = drift::mcp::runCliRequest(capture, picture);
    QCOMPARE(o.exitCode, 0);
    QFile written(capture.outPath);
    QVERIFY(written.open(QIODevice::ReadOnly));
    QCOMPARE(written.readAll(), png);
    QCOMPARE(json(o.out).value(QStringLiteral("content")).toArray().first()[QStringLiteral("written")].toString(), capture.outPath);
    o = drift::mcp::runCliRequest(request(QStringLiteral("capture")), picture);
    QVERIFY(json(o.out).value(QStringLiteral("content")).toArray().first()[QStringLiteral("hint")].toString().contains(QStringLiteral("--out")));

    // --save: a failed save exits 1; a clean inspect afterwards reports saved.
    QStringList calls;
    bool saveWorks = false;
    const drift::mcp::CliRunner saving = [&](const QString &name, const QJsonObject &) {
        calls << name;
        if (name == QLatin1String("save_project"))
            return drift::mcp::textResult(saveWorks ? drift::mcp::ok({}) : drift::mcp::err("bad_args", QStringLiteral("never saved")));
        if (name == QLatin1String("inspect"))
            return drift::mcp::textResult(drift::mcp::ok({{QStringLiteral("dirty"), false}}));
        return drift::mcp::textResult(drift::mcp::ok({}));
    };
    drift::mcp::CliRequest save = request(QStringLiteral("add_text"));
    save.save = true;
    o = drift::mcp::runCliRequest(save, saving);
    QCOMPARE(o.exitCode, 1);
    QCOMPARE(json(o.out).value(QStringLiteral("save")).toObject().value(QStringLiteral("error")).toString(), QStringLiteral("bad_args"));
    saveWorks = true;
    calls.clear();
    o = drift::mcp::runCliRequest(save, saving);
    QCOMPARE(o.exitCode, 0);
    QCOMPARE(json(o.out).value(QStringLiteral("saved")).toBool(), true);
    QCOMPARE(calls, (QStringList{QStringLiteral("add_text"), QStringLiteral("save_project"), QStringLiteral("inspect")}));
}

void McpTest::voiceAddonIdIsInstallable()
{
    QStandardPaths::setTestModeEnabled(true);
    AssetLibrary library;
    AddonManager addons;
    AppController state(&library);
    state.setAddonManager(&addons);
    drift::mcp::McpDispatcher dispatcher(&state);

    // The add-on local_tts_status names is in the add-on list the app ships (the Speech tab's model;
    // tst_mcp does not compile that list in, so read the file).
    const QString id = dispatcher.applyOne(QStringLiteral("local_tts_status"), {}).value(QStringLiteral("addon_id")).toString();
    QCOMPARE(id, QStringLiteral("tts.chatterbox-multilingual"));
    QFile shipped(QStringLiteral(DRIFT_TEST_DATA_DIR "/../../resources/addons/default-catalog.json"));
    QVERIFY(shipped.open(QIODevice::ReadOnly));
    QVERIFY(shipped.readAll().contains(QByteArray("\"id\": \"") + id.toUtf8() + '"'));
    QJsonObject r;

    // ...and an id with nothing to install (here the add-on's kind) is refused instead of a silent ok.
    r = dispatcher.applyOne(QStringLiteral("install_addon"), {{QStringLiteral("id"), QStringLiteral("tts-model")}});
    QCOMPARE(r.value(QStringLiteral("error")).toString(), QStringLiteral("not_found"));
    QVERIFY(r.value(QStringLiteral("unknown")).toArray().contains(QStringLiteral("tts-model")));
}

// The detail row of one clip from inspect({clip}).
void McpTest::updateBookmarkKeepsTimeWhenAtOmitted()
{
    AssetLibrary library;
    AppController state(&library);
    drift::mcp::McpDispatcher dispatcher(&state);
    QVERIFY(dispatcher.applyOne(QStringLiteral("add_bookmark"), {{QStringLiteral("at"), 4.5}, {QStringLiteral("label"), QStringLiteral("a")}})
                .value(QStringLiteral("ok")).toBool());
    const QJsonObject renamed = dispatcher.applyOne(QStringLiteral("update_bookmark"),
                                                    {{QStringLiteral("index"), 0}, {QStringLiteral("label"), QStringLiteral("b")}});
    QVERIFY2(renamed.value(QStringLiteral("ok")).toBool(), qPrintable(QJsonDocument(renamed).toJson(QJsonDocument::Compact)));
    QCOMPARE(renamed.value(QStringLiteral("at")).toDouble(), 4.5);
    const QJsonArray marks = dispatcher.inspect({{QStringLiteral("detail"), true}}).value(QStringLiteral("bookmarks")).toArray();
    QCOMPARE(marks.size(), 1);
    QCOMPARE(marks.at(0).toObject().value(QStringLiteral("at")).toDouble(), 4.5);
    QCOMPARE(marks.at(0).toObject().value(QStringLiteral("label")).toString(), QStringLiteral("b"));
    QCOMPARE(dispatcher.applyOne(QStringLiteral("update_bookmark"), {{QStringLiteral("index"), 7}, {QStringLiteral("label"), QStringLiteral("c")}})
                 .value(QStringLiteral("error")).toString(), QStringLiteral("not_found"));
}

// The "read the mask from inspect, merge, send it back" workflow the description prescribes must
// validate: inspect emits points as {x,y} objects.
void McpTest::setMaskRoundTripsFreeformPoints()
{
    AssetLibrary library;
    AppController state(&library);
    drift::mcp::McpDispatcher dispatcher(&state);
    const QJsonObject added = dispatcher.applyOne(QStringLiteral("add_text"), {{QStringLiteral("text"), QStringLiteral("m")}, {QStringLiteral("at"), 0.0}});
    const QString id = added.value(QStringLiteral("id")).toString();
    QVERIFY(!id.isEmpty());
    QJsonObject r = dispatcher.applyOne(QStringLiteral("set_mask"),
                                        {{QStringLiteral("clip"), id},
                                         {QStringLiteral("mask"), QJsonObject{{QStringLiteral("shape"), QStringLiteral("freeform")},
                                                                              {QStringLiteral("points"), QJsonArray{QJsonArray{0.1, 0.1}, QJsonArray{0.9, 0.1}, QJsonArray{0.5, 0.9}}}}}});
    QVERIFY2(r.value(QStringLiteral("ok")).toBool(), qPrintable(QJsonDocument(r).toJson(QJsonDocument::Compact)));
    QJsonObject mask = inspectRow(dispatcher, id).value(QStringLiteral("mask")).toObject();
    QCOMPARE(mask.value(QStringLiteral("points")).toArray().size(), 3);
    QVERIFY(mask.value(QStringLiteral("points")).toArray().at(0).isObject());
    mask.remove(QStringLiteral("animated"));
    mask.remove(QStringLiteral("pathKeyCount"));
    mask.remove(QStringLiteral("keyframes"));
    mask.insert(QStringLiteral("invert"), true);
    r = dispatcher.applyOne(QStringLiteral("set_mask"), {{QStringLiteral("clip"), id}, {QStringLiteral("mask"), mask}});
    QVERIFY2(r.value(QStringLiteral("ok")).toBool(), qPrintable(QJsonDocument(r).toJson(QJsonDocument::Compact)));
    QVERIFY2(!r.contains(QStringLiteral("ignored")), qPrintable(QJsonDocument(r).toJson(QJsonDocument::Compact)));
    const QVariantMap after = state.clipAt(state.selectedTrack(), state.selectedClip()).value(QStringLiteral("mask")).toMap();
    QVERIFY(after.value(QStringLiteral("invert")).toBool());
    QCOMPARE(after.value(QStringLiteral("points")).toList().size(), 3);
    QCOMPARE(after.value(QStringLiteral("shape")).toString(), QStringLiteral("freeform"));
}

void McpTest::setTransitionKindRejectsUnknownId()
{
    AssetLibrary library;
    AppController state(&library);
    drift::mcp::McpDispatcher dispatcher(&state);
    QVERIFY(dispatcher.applyOne(QStringLiteral("set_overlap"), {{QStringLiteral("enabled"), true}}).value(QStringLiteral("ok")).toBool());
    const QJsonObject a = dispatcher.applyOne(QStringLiteral("add_text"), {{QStringLiteral("text"), QStringLiteral("A")}, {QStringLiteral("at"), 0.0}});
    const double dur = a.value(QStringLiteral("dur")).toDouble();
    const QJsonObject b = dispatcher.applyOne(QStringLiteral("add_text"), {{QStringLiteral("text"), QStringLiteral("B")}, {QStringLiteral("at"), dur}});
    QVERIFY(b.value(QStringLiteral("ok")).toBool());
    // list_transitions rows carry the id add_transition / set_transition_kind take.
    const QJsonObject listed = dispatcher.applyOne(QStringLiteral("list_transitions"), {{QStringLiteral("id"), QStringLiteral("crossfade")}});
    QVERIFY2(listed.value(QStringLiteral("ok")).toBool(), qPrintable(QJsonDocument(listed).toJson(QJsonDocument::Compact)));
    QCOMPARE(listed.value(QStringLiteral("transitions")).toArray().at(0).toObject().value(QStringLiteral("id")).toString(), QStringLiteral("crossfade"));
    const QJsonObject added = dispatcher.applyOne(QStringLiteral("add_transition"),
                                                  {{QStringLiteral("clip"), a.value(QStringLiteral("id")).toString()}, {QStringLiteral("kind"), QStringLiteral("crossfade")},
                                                   {QStringLiteral("duration"), 0.5}});
    if (!added.value(QStringLiteral("ok")).toBool())
        QSKIP("no transition between text clips in this build");
    const int track = added.value(QStringLiteral("track")).toInt();
    const QString id = added.value(QStringLiteral("id")).toString();
    QVERIFY(!id.isEmpty());
    const QJsonObject bad = dispatcher.applyOne(QStringLiteral("set_transition_kind"),
                                                {{QStringLiteral("track"), track}, {QStringLiteral("id"), id}, {QStringLiteral("kind"), QStringLiteral("crossfadeX")}});
    QCOMPARE(bad.value(QStringLiteral("error")).toString(), QStringLiteral("not_found"));
    QVERIFY(bad.value(QStringLiteral("detail")).toString().contains(QStringLiteral("crossfade")));
    const QJsonObject good = dispatcher.applyOne(QStringLiteral("set_transition_kind"),
                                                 {{QStringLiteral("track"), track}, {QStringLiteral("id"), id}, {QStringLiteral("kind"), QStringLiteral("Crossfade")}});
    QVERIFY2(good.value(QStringLiteral("ok")).toBool(), qPrintable(QJsonDocument(good).toJson(QJsonDocument::Compact)));
    QCOMPARE(good.value(QStringLiteral("kind")).toString(), QStringLiteral("crossfade"));
}

void McpTest::textOpsRejectWrongClipKindAndUnknownPreset()
{
    AssetLibrary library;
    AppController state(&library);
    drift::mcp::McpDispatcher dispatcher(&state);
    const QJsonObject text = dispatcher.applyOne(QStringLiteral("add_text"), {{QStringLiteral("text"), QStringLiteral("t")}, {QStringLiteral("at"), 0.0}});
    const QString textId = text.value(QStringLiteral("id")).toString();
    const QJsonObject shape = dispatcher.applyOne(QStringLiteral("add_shape"), {{QStringLiteral("shape"), QStringLiteral("circle")}, {QStringLiteral("at"), 0.0}});
    const QString shapeId = shape.value(QStringLiteral("id")).toString();
    QVERIFY(!textId.isEmpty() && !shapeId.isEmpty());

    QJsonObject r = dispatcher.applyOne(QStringLiteral("add_text"), {{QStringLiteral("text"), QStringLiteral("x")}, {QStringLiteral("preset"), QStringLiteral("titel")}});
    QCOMPARE(r.value(QStringLiteral("error")).toString(), QStringLiteral("not_found"));
    QVERIFY2(r.value(QStringLiteral("detail")).toString().contains(QStringLiteral("title")), qPrintable(r.value(QStringLiteral("detail")).toString()));

    r = dispatcher.applyOne(QStringLiteral("apply_text_preset"), {{QStringLiteral("clip"), textId}, {QStringLiteral("preset"), QStringLiteral("nope")}});
    QCOMPARE(r.value(QStringLiteral("error")).toString(), QStringLiteral("not_found"));
    r = dispatcher.applyOne(QStringLiteral("apply_text_preset"), {{QStringLiteral("clip"), textId}, {QStringLiteral("preset"), QStringLiteral("neon")}});
    QVERIFY2(r.value(QStringLiteral("ok")).toBool(), qPrintable(QJsonDocument(r).toJson(QJsonDocument::Compact)));
    QCOMPARE(inspectRow(dispatcher, textId).value(QStringLiteral("textStyle")).toObject().value(QStringLiteral("packId")).toString(),
             QStringLiteral("neon"));

    for (const char *op : {"apply_text_preset", "apply_text_look", "set_text_animation", "clear_text_animation", "set_text", "apply_text_style_to_all"}) {
        r = dispatcher.applyOne(QLatin1String(op), {{QStringLiteral("clip"), shapeId}, {QStringLiteral("preset"), QStringLiteral("neon")},
                                                    {QStringLiteral("look"), QStringLiteral("neon")}, {QStringLiteral("which"), QStringLiteral("in")},
                                                    {QStringLiteral("text"), QStringLiteral("x")}});
        QCOMPARE(r.value(QStringLiteral("error")).toString(), QStringLiteral("type_mismatch"));
    }

    // list_text_presets says enough to pick a pack without applying it.
    const QJsonObject presets = dispatcher.applyOne(QStringLiteral("list_text_presets"), {{QStringLiteral("q"), QStringLiteral("hormozi")}});
    QCOMPARE(presets.value(QStringLiteral("n")).toInt(), 1);
    const QJsonObject pack = presets.value(QStringLiteral("presets")).toArray().at(0).toObject();
    QCOMPARE(pack.value(QStringLiteral("accent")).toString(), QStringLiteral("firstWord"));
    QVERIFY(!pack.value(QStringLiteral("font")).toString().isEmpty());
    QVERIFY(!pack.value(QStringLiteral("anim")).toObject().value(QStringLiteral("in")).toString().isEmpty());
}

void McpTest::shapeOpsRejectUnknownKindAndWrongClip()
{
    AssetLibrary library;
    AppController state(&library);
    drift::mcp::McpDispatcher dispatcher(&state);
    QJsonObject r = dispatcher.applyOne(QStringLiteral("add_shape"), {{QStringLiteral("shape"), QStringLiteral("blob")}});
    QCOMPARE(r.value(QStringLiteral("error")).toString(), QStringLiteral("not_found"));

    const QJsonObject listed = dispatcher.applyOne(QStringLiteral("list_shapes"), {{QStringLiteral("q"), QStringLiteral("circle")}});
    const QJsonObject circle = listed.value(QStringLiteral("shapes")).toArray().at(0).toObject();
    QCOMPARE(circle.value(QStringLiteral("kind")).toString(), QStringLiteral("ellipse"));
    QCOMPARE(circle.value(QStringLiteral("aspect")).toDouble(), 1.0);

    const QJsonObject shape = dispatcher.applyOne(QStringLiteral("add_shape"), {{QStringLiteral("shape"), QStringLiteral("circle")}, {QStringLiteral("at"), 0.0}});
    const QString shapeId = shape.value(QStringLiteral("id")).toString();
    QVERIFY(!shapeId.isEmpty());
    r = dispatcher.applyOne(QStringLiteral("set_shape_style"), {{QStringLiteral("clip"), shapeId}, {QStringLiteral("style"), QJsonObject{{QStringLiteral("kind"), QStringLiteral("blob")}}}});
    QCOMPARE(r.value(QStringLiteral("error")).toString(), QStringLiteral("bad_args"));
    r = dispatcher.applyOne(QStringLiteral("set_shape_style"), {{QStringLiteral("clip"), shapeId}, {QStringLiteral("style"), QJsonObject{{QStringLiteral("kind"), QStringLiteral("star")}, {QStringLiteral("points"), 7}}}});
    QVERIFY2(r.value(QStringLiteral("ok")).toBool(), qPrintable(QJsonDocument(r).toJson(QJsonDocument::Compact)));
    const QVariantMap style = state.clipAt(state.selectedTrack(), state.selectedClip()).value(QStringLiteral("shapeStyle")).toMap();
    QCOMPARE(style.value(QStringLiteral("kind")).toString(), QStringLiteral("star"));
    QCOMPARE(style.value(QStringLiteral("points")).toInt(), 7);

    // gradient.center and texture.offset are schema'd now, so a patch using them is not "ignored".
    r = dispatcher.applyOne(QStringLiteral("set_shape_layer"),
                            {{QStringLiteral("clip"), shapeId}, {QStringLiteral("id"), QStringLiteral("fill")},
                             {QStringLiteral("layer"), QJsonObject{{QStringLiteral("paint"), QJsonObject{{QStringLiteral("kind"), QStringLiteral("gradient")},
                                                                                                       {QStringLiteral("gradient"), QJsonObject{{QStringLiteral("kind"), QStringLiteral("radial")},
                                                                                                                                                {QStringLiteral("center"), QJsonArray{0.25, 0.75}}}}}}}}});
    QVERIFY2(r.value(QStringLiteral("ok")).toBool() && !r.contains(QStringLiteral("ignored")), qPrintable(QJsonDocument(r).toJson(QJsonDocument::Compact)));

    const QJsonObject text = dispatcher.applyOne(QStringLiteral("add_text"), {{QStringLiteral("text"), QStringLiteral("t")}, {QStringLiteral("at"), 0.0}});
    r = dispatcher.applyOne(QStringLiteral("set_shape_style"), {{QStringLiteral("clip"), text.value(QStringLiteral("id")).toString()},
                                                                {QStringLiteral("style"), QJsonObject{{QStringLiteral("cornerRadius"), 4}}}});
    QCOMPARE(r.value(QStringLiteral("error")).toString(), QStringLiteral("type_mismatch"));
}

void McpTest::applyTextLookSameLookMergesParams()
{
    AssetLibrary library;
    AppController state(&library);
    drift::mcp::McpDispatcher dispatcher(&state);
    const QString id = dispatcher.applyOne(QStringLiteral("add_text"), {{QStringLiteral("text"), QStringLiteral("t")}, {QStringLiteral("at"), 0.0}})
                           .value(QStringLiteral("id")).toString();
    const QJsonObject looks = dispatcher.applyOne(QStringLiteral("list_text_looks"), {});
    QJsonObject shadow;
    for (const QJsonValue &v : looks.value(QStringLiteral("looks")).toArray()) {
        if (v.toObject().value(QStringLiteral("id")).toString() == QLatin1String("shadow"))
            shadow = v.toObject();
    }
    const QJsonArray params = shadow.value(QStringLiteral("params")).toArray();
    if (params.size() < 2)
        QSKIP("shadow look has fewer than two params");
    const QString a = params.at(0).toObject().value(QStringLiteral("id")).toString();
    const QString b = params.at(1).toObject().value(QStringLiteral("id")).toString();
    const double aMax = params.at(0).toObject().value(QStringLiteral("max")).toDouble(1.0);
    const double bMax = params.at(1).toObject().value(QStringLiteral("max")).toDouble(1.0);

    QVERIFY(dispatcher.applyOne(QStringLiteral("apply_text_look"), {{QStringLiteral("clip"), id}, {QStringLiteral("look"), QStringLiteral("shadow")},
                                                                     {QStringLiteral("params"), QJsonObject{{a, aMax}}}}).value(QStringLiteral("ok")).toBool());
    QVERIFY(dispatcher.applyOne(QStringLiteral("apply_text_look"), {{QStringLiteral("clip"), id}, {QStringLiteral("look"), QStringLiteral("shadow")},
                                                                     {QStringLiteral("params"), QJsonObject{{b, bMax}}}}).value(QStringLiteral("ok")).toBool());
    const QVariantMap lookParams = state.clipAt(state.selectedTrack(), state.selectedClip()).value(QStringLiteral("textStyle")).toMap()
                                       .value(QStringLiteral("lookParams")).toMap();
    QVERIFY2(lookParams.contains(a) && lookParams.contains(b), qPrintable(QJsonDocument(QJsonObject::fromVariantMap(lookParams)).toJson(QJsonDocument::Compact)));
}

void McpTest::paintDiscoveryOpsListPresets()
{
    AssetLibrary library;
    AppController state(&library);
    drift::mcp::McpDispatcher dispatcher(&state);
    const QJsonObject gradients = dispatcher.applyOne(QStringLiteral("list_gradient_presets"), {});
    QVERIFY(gradients.value(QStringLiteral("n")).toInt() >= 10);
    QStringList ids;
    for (const QJsonValue &v : gradients.value(QStringLiteral("presets")).toArray()) {
        ids.append(v.toObject().value(QStringLiteral("id")).toString());
        QVERIFY(v.toObject().value(QStringLiteral("stops")).toArray().size() >= 2);
    }
    QVERIFY(ids.contains(QStringLiteral("sunset")) && ids.contains(QStringLiteral("gold")));
    QCOMPARE(dispatcher.applyOne(QStringLiteral("list_gradient_presets"), {{QStringLiteral("q"), QStringLiteral("gold")}}).value(QStringLiteral("n")).toInt(), 1);

    const QJsonObject effects = dispatcher.applyOne(QStringLiteral("list_text_effects"), {});
    QCOMPARE(effects.value(QStringLiteral("n")).toInt(), 6);
    bool shine = false;
    for (const QJsonValue &v : effects.value(QStringLiteral("effects")).toArray()) {
        if (v.toObject().value(QStringLiteral("id")).toString() == QLatin1String("shine")) {
            shine = true;
            QVERIFY(!v.toObject().value(QStringLiteral("params")).toArray().isEmpty());
        }
    }
    QVERIFY(shine);
    QCOMPARE(drift::mcp::toolboxForOp(QStringLiteral("list_text_presets")), QStringLiteral("text"));
    QCOMPARE(drift::mcp::toolboxForOp(QStringLiteral("list_fonts")), QStringLiteral("text"));
}

void McpTest::duplicateLayerAndUserPresetLifecycle()
{
    QStandardPaths::setTestModeEnabled(true);
    const auto restore = qScopeGuard([] { QStandardPaths::setTestModeEnabled(false); });
    AssetLibrary library;
    AppController state(&library);
    drift::mcp::McpDispatcher dispatcher(&state);
    const QString id = dispatcher.applyOne(QStringLiteral("add_text"), {{QStringLiteral("text"), QStringLiteral("t")}, {QStringLiteral("at"), 0.0}})
                           .value(QStringLiteral("id")).toString();
    const int before = state.clipAt(state.selectedTrack(), state.selectedClip()).value(QStringLiteral("textStyle")).toMap()
                           .value(QStringLiteral("layers")).toList().size();
    const QJsonObject dup = dispatcher.applyOne(QStringLiteral("duplicate_text_layer"), {{QStringLiteral("clip"), id}, {QStringLiteral("id"), QStringLiteral("fill")}});
    QVERIFY2(dup.value(QStringLiteral("ok")).toBool(), qPrintable(QJsonDocument(dup).toJson(QJsonDocument::Compact)));
    QVERIFY(!dup.value(QStringLiteral("layerId")).toString().isEmpty());
    QCOMPARE(state.clipAt(state.selectedTrack(), state.selectedClip()).value(QStringLiteral("textStyle")).toMap()
                 .value(QStringLiteral("layers")).toList().size(), before + 1);
    QCOMPARE(dispatcher.applyOne(QStringLiteral("duplicate_text_layer"), {{QStringLiteral("clip"), id}, {QStringLiteral("id"), QStringLiteral("nope")}})
                 .value(QStringLiteral("error")).toString(), QStringLiteral("bad_args"));

    const QJsonObject saved = dispatcher.applyOne(QStringLiteral("save_text_preset"), {{QStringLiteral("clip"), id}, {QStringLiteral("label"), QStringLiteral("Mine")}});
    QVERIFY2(saved.value(QStringLiteral("ok")).toBool(), qPrintable(QJsonDocument(saved).toJson(QJsonDocument::Compact)));
    const QString presetId = saved.value(QStringLiteral("id")).toString();
    QVERIFY(presetId.startsWith(QLatin1String("user:")));
    QVERIFY(dispatcher.applyOne(QStringLiteral("rename_user_text_preset"), {{QStringLiteral("preset"), presetId}, {QStringLiteral("label"), QStringLiteral("Ours")}})
                .value(QStringLiteral("ok")).toBool());
    bool renamed = false;
    for (const QJsonValue &v : dispatcher.applyOne(QStringLiteral("list_user_text_presets"), {}).value(QStringLiteral("presets")).toArray())
        renamed = renamed || (v.toObject().value(QStringLiteral("id")).toString() == presetId && v.toObject().value(QStringLiteral("label")).toString() == QLatin1String("Ours"));
    QVERIFY(renamed);
    QTemporaryDir dir;
    const QString file = dir.filePath(QStringLiteral("ours.drifttext"));
    QVERIFY(dispatcher.applyOne(QStringLiteral("export_user_text_preset"), {{QStringLiteral("preset"), presetId}, {QStringLiteral("path"), file}})
                .value(QStringLiteral("ok")).toBool());
    QVERIFY(QFile::exists(file));
    QVERIFY(dispatcher.applyOne(QStringLiteral("delete_user_text_preset"), {{QStringLiteral("preset"), presetId}}).value(QStringLiteral("ok")).toBool());
    QCOMPARE(dispatcher.applyOne(QStringLiteral("delete_user_text_preset"), {{QStringLiteral("preset"), presetId}}).value(QStringLiteral("error")).toString(),
             QStringLiteral("not_found"));
    QCOMPARE(dispatcher.applyOne(QStringLiteral("rename_user_text_preset"), {{QStringLiteral("preset"), QStringLiteral("neon")}, {QStringLiteral("label"), QStringLiteral("x")}})
                 .value(QStringLiteral("error")).toString(), QStringLiteral("not_found"));
    const QJsonObject imported = dispatcher.applyOne(QStringLiteral("import_user_text_preset"), {{QStringLiteral("path"), file}});
    QVERIFY2(imported.value(QStringLiteral("ok")).toBool(), qPrintable(QJsonDocument(imported).toJson(QJsonDocument::Compact)));
    const QString importedId = imported.value(QStringLiteral("id")).toString();
    QVERIFY(importedId.startsWith(QLatin1String("user:")));
    QVERIFY(dispatcher.applyOne(QStringLiteral("apply_text_preset"), {{QStringLiteral("clip"), id}, {QStringLiteral("preset"), importedId}}).value(QStringLiteral("ok")).toBool());
    QVERIFY(dispatcher.applyOne(QStringLiteral("delete_user_text_preset"), {{QStringLiteral("preset"), importedId}}).value(QStringLiteral("ok")).toBool());
    QCOMPARE(dispatcher.applyOne(QStringLiteral("rename_text_animation_preset"), {{QStringLiteral("preset"), QStringLiteral("fade")}, {QStringLiteral("label"), QStringLiteral("x")}})
                 .value(QStringLiteral("error")).toString(), QStringLiteral("not_found"));
    // Preset-store ops never touch the project, so they sit outside the undo stack.
    for (const char *op : {"rename_user_text_preset", "delete_user_text_preset", "export_user_text_preset", "import_user_text_preset",
                           "rename_text_animation_preset", "delete_text_animation_preset", "export_text_animation_preset"})
        QVERIFY2(drift::mcp::undoExemptOps().contains(QLatin1String(op)), op);
}

void McpTest::rotationOpsRoundTripThroughInspect()
{
    if (ffmpegPath().isEmpty())
        QSKIP("ffmpeg not available to generate a test clip");
    QTemporaryDir dir;
    const QString source = dir.filePath(QStringLiteral("shots.mp4"));
    QVERIFY(writeFourShotClip(source));
    AssetLibrary library;
    AppController state(&library);
    drift::mcp::McpDispatcher dispatcher(&state);
    const QString clip = importAndPlace(dispatcher, source, 0.0);
    QVERIFY(!clip.isEmpty());

    QJsonObject r = dispatcher.applyOne(QStringLiteral("set_clip_orientation"), {{QStringLiteral("clip"), clip}, {QStringLiteral("degrees"), 90}});
    QVERIFY2(r.value(QStringLiteral("ok")).toBool(), qPrintable(QJsonDocument(r).toJson(QJsonDocument::Compact)));
    QCOMPARE(r.value(QStringLiteral("orientation")).toInt(), 90);
    QCOMPARE(inspectRow(dispatcher, clip).value(QStringLiteral("orientation")).toInt(), 90);
    QVERIFY(dispatcher.applyOne(QStringLiteral("undo"), {}).value(QStringLiteral("ok")).toBool());
    QCOMPARE(inspectRow(dispatcher, clip).value(QStringLiteral("orientation")).toInt(), 0);

    const QString text = dispatcher.applyOne(QStringLiteral("add_text"), {{QStringLiteral("text"), QStringLiteral("t")}, {QStringLiteral("at"), 0.0}})
                             .value(QStringLiteral("id")).toString();
    QCOMPARE(dispatcher.applyOne(QStringLiteral("set_clip_orientation"), {{QStringLiteral("clip"), text}, {QStringLiteral("degrees"), 90}})
                 .value(QStringLiteral("error")).toString(), QStringLiteral("type_mismatch"));

    const QJsonObject assets = dispatcher.applyOne(QStringLiteral("list_assets"), {});
    const QString asset = assets.value(QStringLiteral("assets")).toArray().at(0).toObject().value(QStringLiteral("id")).toString();
    r = dispatcher.applyOne(QStringLiteral("set_asset_rotation"), {{QStringLiteral("asset"), asset}, {QStringLiteral("degrees"), 180}});
    QVERIFY2(r.value(QStringLiteral("ok")).toBool(), qPrintable(QJsonDocument(r).toJson(QJsonDocument::Compact)));
    QVERIFY(r.value(QStringLiteral("changed")).toBool());
    QCOMPARE(library.assetAt(0).value(QStringLiteral("rotationOverride")).toInt(), 180);
    QVERIFY(!dispatcher.applyOne(QStringLiteral("set_asset_rotation"), {{QStringLiteral("asset"), asset}, {QStringLiteral("degrees"), 180}})
                 .value(QStringLiteral("changed")).toBool());
    QCOMPARE(dispatcher.applyOne(QStringLiteral("set_asset_rotation"), {{QStringLiteral("asset"), QStringLiteral("nope")}, {QStringLiteral("degrees"), 0}})
                 .value(QStringLiteral("error")).toString(), QStringLiteral("not_found"));
}

void McpTest::binFolderOps()
{
    if (ffmpegPath().isEmpty())
        QSKIP("ffmpeg not available to generate audio fixtures");
    QTemporaryDir dir;
    const QString a = dir.filePath(QStringLiteral("a.wav"));
    const QString b = dir.filePath(QStringLiteral("b.wav"));
    QVERIFY(writeClickTrack(a, 1));
    QVERIFY(writeClickTrack(b, 1));
    AssetLibrary library;
    AppController state(&library);
    drift::mcp::McpDispatcher dispatcher(&state);
    auto call = [&](const char *tool, const QJsonObject &args) {
        const QJsonObject r = dispatcher.applyOne(QLatin1String(tool), args);
        if (!r.value(QStringLiteral("ok")).toBool())
            qWarning().noquote() << tool << QJsonDocument(r).toJson(QJsonDocument::Compact);
        return r;
    };

    const QString voice = call("create_folder", {{QStringLiteral("name"), QStringLiteral("Voice")}}).value(QStringLiteral("id")).toString();
    QVERIFY(!voice.isEmpty());
    const QString takes = call("create_folder", {{QStringLiteral("name"), QStringLiteral("Takes")}, {QStringLiteral("parent"), QStringLiteral("voice")}})
                              .value(QStringLiteral("id")).toString();
    QVERIFY(!takes.isEmpty());
    QVERIFY(call("import_media", {{QStringLiteral("paths"), QJsonArray{a}}, {QStringLiteral("folder"), takes}}).value(QStringLiteral("ok")).toBool());
    QVERIFY(call("import_media", {{QStringLiteral("paths"), QJsonArray{b}}}).value(QStringLiteral("ok")).toBool());
    QCOMPARE(state.bin()->currentFolderId(), QString());

    QJsonArray assets = call("list_assets", {}).value(QStringLiteral("assets")).toArray();
    QCOMPARE(assets.at(0).toObject().value(QStringLiteral("folderId")).toString(), takes);
    QCOMPARE(assets.at(1).toObject().value(QStringLiteral("folderId")).toString(), QString());

    QJsonObject r = call("move_asset_to_folder", {{QStringLiteral("asset"), 1}, {QStringLiteral("folder"), voice}});
    QVERIFY(r.value(QStringLiteral("changed")).toBool());
    const QJsonArray folders = call("list_folders", {}).value(QStringLiteral("folders")).toArray();
    QCOMPARE(folders.size(), 2);
    QCOMPARE(folders.at(0).toObject().value(QStringLiteral("count")).toInt(), 1);
    QCOMPARE(folders.at(1).toObject().value(QStringLiteral("parentId")).toString(), voice);

    QVERIFY(call("rename_folder", {{QStringLiteral("folder"), takes}, {QStringLiteral("name"), QStringLiteral("Raw")}})
                .value(QStringLiteral("changed")).toBool());
    QCOMPARE(dispatcher.applyOne(QStringLiteral("move_asset_to_folder"), {{QStringLiteral("asset"), 0}, {QStringLiteral("folder"), QStringLiteral("nope")}})
                 .value(QStringLiteral("error")).toString(), QStringLiteral("not_found"));

    // Plain delete lifts the children; recursive drops the whole subtree and its assets in one undo step.
    r = call("delete_folder", {{QStringLiteral("folder"), takes}});
    QVERIFY(r.value(QStringLiteral("ok")).toBool());
    QCOMPARE(library.assetAt(0).value(QStringLiteral("folderId")).toString(), voice);
    QVERIFY(call("undo", {}).value(QStringLiteral("ok")).toBool());
    QCOMPARE(library.assetAt(0).value(QStringLiteral("folderId")).toString(), takes);

    r = call("delete_folder", {{QStringLiteral("folder"), voice}, {QStringLiteral("recursive"), true}});
    QCOMPARE(r.value(QStringLiteral("removedAssets")).toInt(), 2);
    QCOMPARE(library.count(), 0);
    QCOMPARE(state.bin()->folderModel()->count(), 0);
    QVERIFY(call("undo", {}).value(QStringLiteral("ok")).toBool());
    QCOMPARE(library.count(), 2);
    QCOMPARE(state.bin()->folderModel()->count(), 2);

    QVERIFY(!importAndPlace(dispatcher, a, 0.0).isEmpty());
    QCOMPARE(dispatcher.applyOne(QStringLiteral("delete_folder"), {{QStringLiteral("folder"), voice}, {QStringLiteral("recursive"), true}})
                 .value(QStringLiteral("error")).toString(), QStringLiteral("in_use"));
    QCOMPARE(state.bin()->folderModel()->count(), 2);
}

void McpTest::removeSilenceCutsMiddleGapWithDeclick()
{
    if (ffmpegPath().isEmpty())
        QSKIP("ffmpeg not available to generate a test clip");
    QTemporaryDir dir;
    const QString source = dir.filePath(QStringLiteral("gap.wav"));
    QVERIFY(writeToneGapTone(source));

    AssetLibrary library;
    AppController state(&library);
    drift::mcp::McpDispatcher dispatcher(&state);
    const QString clip = importAndPlace(dispatcher, source, 0.0);
    QVERIFY(!clip.isEmpty());

    const QJsonObject result = dispatcher.applyOne(QStringLiteral("remove_silence"),
                                                   {{QStringLiteral("clip"), clip}});
    QVERIFY2(result.value(QStringLiteral("ok")).toBool(),
             qPrintable(QJsonDocument(result).toJson(QJsonDocument::Compact)));
    QCOMPARE(result.value(QStringLiteral("removed")).toArray().size(), 1);

    int track = -1;
    for (int t = 0; t < state.project()->tracks().size(); ++t) {
        for (const drift::Clip &c : state.project()->tracks().at(t).clips) {
            if (c.id == clip)
                track = t;
        }
    }
    QVERIFY(track >= 0);
    const QList<drift::Clip> &clips = state.project()->tracks().at(track).clips;
    QCOMPARE(clips.size(), 2);
    QCOMPARE(clips[0].id, clip);
    QCOMPARE(clips[1].timelineStart, clips[0].timelineEnd());
    QCOMPARE(clips[0].audioFadeOutUs, drift::secondsToUs(0.03));
    QCOMPARE(clips[1].audioFadeInUs, drift::secondsToUs(0.03));
    const double total = drift::usToSeconds(clips[1].timelineEnd());
    QVERIFY2(total > 2.0 && total < 2.6, qPrintable(QString::number(total)));

    // One undo step brings the whole clip back.
    QVERIFY(dispatcher.applyOne(QStringLiteral("undo"), {}).value(QStringLiteral("ok")).toBool());
    QCOMPARE(state.project()->tracks().at(track).clips.size(), 1);
}

void McpTest::removeSilenceKeepsSeparatedVideo()
{
    if (ffmpegPath().isEmpty())
        QSKIP("ffmpeg not available to generate a test clip");
    QTemporaryDir dir;
    const QString source = dir.filePath(QStringLiteral("gap.mp4"));
    if (!writeVideoToneGapTone(source))
        QSKIP("ffmpeg could not encode a test video");

    AssetLibrary library;
    AppController state(&library);
    drift::mcp::McpDispatcher dispatcher(&state);
    const QString clip = importAndPlace(dispatcher, source, 0.0);
    QVERIFY(!clip.isEmpty());
    const QJsonObject separated = dispatcher.applyOne(QStringLiteral("separate_audio"),
                                                      {{QStringLiteral("clip"), clip}});
    QVERIFY2(separated.value(QStringLiteral("ok")).toBool(),
             qPrintable(QJsonDocument(separated).toJson(QJsonDocument::Compact)));

    const QJsonObject result = dispatcher.applyOne(QStringLiteral("remove_silence"),
                                                   {{QStringLiteral("clip"), clip}});
    QVERIFY2(result.value(QStringLiteral("ok")).toBool(),
             qPrintable(QJsonDocument(result).toJson(QJsonDocument::Compact)));
    // The picture used to read as silent (its audio lives on the partner) and got deleted.
    int videoPieces = 0;
    int audioPieces = 0;
    drift::TimeUs videoEnd = 0;
    drift::TimeUs audioEnd = 0;
    for (const drift::Track &t : state.project()->tracks()) {
        for (const drift::Clip &c : t.clips) {
            if (t.type == drift::TrackType::Audio) {
                ++audioPieces;
                audioEnd = qMax(audioEnd, c.timelineEnd());
            } else if (c.type == drift::ClipType::Video) {
                ++videoPieces;
                videoEnd = qMax(videoEnd, c.timelineEnd());
            }
        }
    }
    QCOMPARE(videoPieces, 2);
    QCOMPARE(audioPieces, 2);
    QCOMPARE(videoEnd, audioEnd);
}

namespace {

// Places `source` and gives its asset a synthetic word-level transcript: "hello world" at
// 0.2–0.9 s, a pause, "um" at 1.5 s, then "second phrase here" from 2.0 s.
QString placeWithTranscript(drift::mcp::McpDispatcher &dispatcher, AppController &state, const QString &source)
{
    const QString clip = importAndPlace(dispatcher, source, 0.0);
    if (clip.isEmpty())
        return {};
    QString assetId;
    for (const drift::Track &t : state.project()->tracks()) {
        for (const drift::Clip &c : t.clips) {
            if (c.id == clip)
                assetId = c.assetId;
        }
    }
    auto t = std::make_shared<drift::Transcript>();
    t->engine = QStringLiteral("test");
    t->language = QStringLiteral("en");
    t->wordTimingsAligned = true;
    t->source = drift::SourceFingerprint::of(state.project()->asset(assetId)->path);
    auto add = [&](double a, double b, const QString &text, drift::TranscriptTokenType type = drift::TranscriptTokenType::Word) {
        drift::TranscriptWord w;
        w.startUs = drift::secondsToUs(a);
        w.endUs = drift::secondsToUs(b);
        w.text = text;
        w.type = type;
        t->words.append(w);
    };
    add(0.2, 0.5, QStringLiteral("Hello"));
    add(0.55, 0.9, QStringLiteral("world."));
    add(1.5, 1.7, QStringLiteral("um"), drift::TranscriptTokenType::Filler);
    add(2.0, 2.3, QStringLiteral("Second"));
    add(2.35, 2.7, QStringLiteral("phrase"));
    add(2.75, 3.1, QStringLiteral("here."));
    state.project()->setTranscript(assetId, t);
    return clip;
}

} // namespace

void McpTest::getTranscriptReadsPhrasesAndWords()
{
    if (ffmpegPath().isEmpty())
        QSKIP("ffmpeg not available to generate a test clip");
    QTemporaryDir dir;
    const QString source = dir.filePath(QStringLiteral("half-tone.wav"));
    QVERIFY(writeHalfSilentTone(source));
    AssetLibrary library;
    AppController state(&library);
    drift::mcp::McpDispatcher dispatcher(&state);
    const QString clip = placeWithTranscript(dispatcher, state, source);
    QVERIFY(!clip.isEmpty());

    QJsonObject r = dispatcher.applyOne(QStringLiteral("get_transcript"),
                                        {{QStringLiteral("clip"), clip}, {QStringLiteral("break_on_silence"), 0.25}});
    QVERIFY2(r.value(QStringLiteral("ok")).toBool(), qPrintable(QJsonDocument(r).toJson(QJsonDocument::Compact)));
    const QJsonArray phrases = r.value(QStringLiteral("phrases")).toArray();
    QCOMPARE(phrases.size(), 3);
    QCOMPARE(phrases.at(0).toObject().value(QStringLiteral("text")).toString(), QStringLiteral("Hello world."));
    QCOMPARE(phrases.at(2).toObject().value(QStringLiteral("words")).toArray().at(0).toInt(), 3);
    QVERIFY(r.value(QStringLiteral("compact")).toString().startsWith(QStringLiteral("[0.20-0.90] Hello world.")));

    r = dispatcher.applyOne(QStringLiteral("get_transcript"),
                            {{QStringLiteral("clip"), clip}, {QStringLiteral("view"), QStringLiteral("words")},
                             {QStringLiteral("limit"), 2}});
    QCOMPARE(r.value(QStringLiteral("words")).toArray().size(), 2);
    QCOMPARE(r.value(QStringLiteral("next_offset")).toInt(), 2);
    QCOMPARE(r.value(QStringLiteral("total")).toInt(), 6);

    // Timeline view follows the clip: trimmed to start at 1 s and moved to 10 s, "Second" is at 11 s.
    int tr = -1, cl = -1;
    for (int t = 0; t < state.project()->tracks().size(); ++t)
        for (int c = 0; c < state.project()->tracks().at(t).clips.size(); ++c)
            if (state.project()->tracks().at(t).clips.at(c).id == clip) { tr = t; cl = c; }
    drift::Clip &c = state.project()->tracks()[tr].clips[cl];
    c.srcIn = drift::secondsToUs(1.0);
    c.timelineDuration = c.srcOut - c.srcIn;
    c.timelineStart = drift::secondsToUs(10.0);
    r = dispatcher.applyOne(QStringLiteral("get_transcript"),
                            {{QStringLiteral("clip"), clip}, {QStringLiteral("view"), QStringLiteral("words")}});
    const QJsonArray words = r.value(QStringLiteral("words")).toArray();
    QCOMPARE(words.size(), 4);
    QCOMPARE(words.at(1).toObject().value(QStringLiteral("i")).toInt(), 3);
    QVERIFY(qAbs(words.at(1).toObject().value(QStringLiteral("start")).toDouble() - 11.0) < 1e-3);
}

void McpTest::generateSubtitlesUsesStoredTranscript()
{
    if (ffmpegPath().isEmpty())
        QSKIP("ffmpeg not available to generate a test clip");
    QTemporaryDir dir;
    const QString source = dir.filePath(QStringLiteral("half-tone.wav"));
    QVERIFY(writeHalfSilentTone(source));
    AssetLibrary library;
    AppController state(&library);
    drift::mcp::McpDispatcher dispatcher(&state);
    const QString clip = placeWithTranscript(dispatcher, state, source);
    QVERIFY(!clip.isEmpty());
    const QJsonObject r = dispatcher.applyOne(QStringLiteral("generate_subtitles"),
                                              {{QStringLiteral("clip"), clip}, {QStringLiteral("max_words_per_cue"), 2}});
    QVERIFY2(r.value(QStringLiteral("ok")).toBool(), qPrintable(QJsonDocument(r).toJson(QJsonDocument::Compact)));
    // Synchronous from the stored words: the caption clip exists already.
    const drift::Clip *subs = nullptr;
    for (const drift::Track &t : state.project()->tracks())
        for (const drift::Clip &c : t.clips)
            if (c.type == drift::ClipType::Subtitle)
                subs = &c;
    QVERIFY(subs);
    QCOMPARE(subs->subtitleCues.first().text, QStringLiteral("Hello world."));
    QCOMPARE(subs->subtitleCues.first().startUs, drift::secondsToUs(0.2));
}

void McpTest::transcribeReportsCachedAndJobs()
{
    if (ffmpegPath().isEmpty())
        QSKIP("ffmpeg not available to generate a test clip");
    QTemporaryDir dir;
    const QString source = dir.filePath(QStringLiteral("half-tone.wav"));
    QVERIFY(writeHalfSilentTone(source));
    AssetLibrary library;
    AppController state(&library);
    drift::mcp::McpDispatcher dispatcher(&state);
    const QString clip = placeWithTranscript(dispatcher, state, source);
    const QJsonObject r = dispatcher.applyOne(QStringLiteral("transcribe"), {{QStringLiteral("clip"), clip}});
    QVERIFY2(r.value(QStringLiteral("ok")).toBool(), qPrintable(QJsonDocument(r).toJson(QJsonDocument::Compact)));
    QCOMPARE(r.value(QStringLiteral("cached")).toArray().size(), 1);
    QVERIFY(r.value(QStringLiteral("jobs")).toArray().isEmpty());
    QCOMPARE(dispatcher.applyOne(QStringLiteral("get_job"), {{QStringLiteral("id"), QStringLiteral("nope")}})
                 .value(QStringLiteral("error")).toString(),
             QStringLiteral("not_found"));
}

void McpTest::cloudOpsNeedKeyAndConsent()
{
    QStandardPaths::setTestModeEnabled(true);
    const QString org = QCoreApplication::organizationName();
    const QString app = QCoreApplication::applicationName();
    QCoreApplication::setOrganizationName(QStringLiteral("DriftMcpTest"));
    QCoreApplication::setApplicationName(QStringLiteral("DriftMcpTest"));
    const QByteArray envEleven = qgetenv("ELEVENLABS_API_KEY");
    const QByteArray envFish = qgetenv("FISH_API_KEY");
    qunsetenv("ELEVENLABS_API_KEY");
    qunsetenv("FISH_API_KEY");
    const auto restore = qScopeGuard([&] {
        QSettings().remove(QStringLiteral("cloud"));
        QCoreApplication::setOrganizationName(org);
        QCoreApplication::setApplicationName(app);
        QStandardPaths::setTestModeEnabled(false);
        if (!envEleven.isEmpty())
            qputenv("ELEVENLABS_API_KEY", envEleven);
        if (!envFish.isEmpty())
            qputenv("FISH_API_KEY", envFish);
    });
    QSettings().remove(QStringLiteral("cloud"));

    AssetLibrary library;
    AppController state(&library);
    drift::mcp::McpDispatcher dispatcher(&state);
    const QJsonObject tts = {{QStringLiteral("text"), QStringLiteral("Hello")},
                             {QStringLiteral("voice"), QStringLiteral("v1")}};
    QCOMPARE(dispatcher.applyOne(QStringLiteral("tts_generate"), tts).value(QStringLiteral("error")).toString(),
             QStringLiteral("not_configured"));

    state.cloudProviders()->setApiKey(QStringLiteral("elevenlabs"), QStringLiteral("sk_test_1234567890"));
    QCOMPARE(dispatcher.applyOne(QStringLiteral("tts_generate"), tts).value(QStringLiteral("error")).toString(),
             QStringLiteral("consent_required"));
    QCOMPARE(dispatcher.applyOne(QStringLiteral("sfx_generate"), {{QStringLiteral("prompt"), QStringLiteral("rain")}})
                 .value(QStringLiteral("error")).toString(),
             QStringLiteral("consent_required"));

    const QJsonObject status = dispatcher.applyOne(QStringLiteral("cloud_provider_status"), {});
    QVERIFY(status.value(QStringLiteral("ok")).toBool());
    const QJsonObject eleven = status.value(QStringLiteral("elevenlabs")).toObject();
    QVERIFY(eleven.value(QStringLiteral("configured")).toBool());
    QCOMPARE(eleven.value(QStringLiteral("key_source")).toString(), QStringLiteral("settings"));
    QVERIFY(!eleven.value(QStringLiteral("consent")).toBool());
    QVERIFY(!QJsonDocument(status).toJson().contains("sk_test"));
    QVERIFY(!status.value(QStringLiteral("fish")).toObject().value(QStringLiteral("configured")).toBool());

    QCOMPARE(dispatcher.applyOne(QStringLiteral("tts_generate"),
                                 {{QStringLiteral("provider"), QStringLiteral("fish")}, {QStringLiteral("text"), QStringLiteral("Hi")}})
                 .value(QStringLiteral("error")).toString(),
             QStringLiteral("not_configured"));
    QCOMPARE(dispatcher.applyOne(QStringLiteral("tts_generate"), {{QStringLiteral("text"), QString(5001, QLatin1Char('a'))}})
                 .value(QStringLiteral("error")).toString(),
             QStringLiteral("bad_args"));
}

void McpTest::localVoiceOpsValidateArgs()
{
    AssetLibrary library;
    AppController state(&library);
    drift::mcp::McpDispatcher dispatcher(&state);
    const auto call = [&](const char *tool, const QJsonObject &args) {
        return dispatcher.applyOne(QString::fromLatin1(tool), args);
    };
    const auto code = [](const QJsonObject &r) { return r.value(QStringLiteral("error")).toString(); };

    // The model addon may or may not be installed here; none of this needs it.
    const QJsonObject status = call("local_tts_status", {});
    QVERIFY(status.value(QStringLiteral("ok")).toBool());
    QVERIFY(status.contains(QStringLiteral("available")));
    QVERIFY(status.contains(QStringLiteral("model_loaded")));
    QVERIFY(status.contains(QStringLiteral("loading")));
    QCOMPARE(status.value(QStringLiteral("addon_id")).toString(), QStringLiteral("tts.chatterbox-multilingual"));
    QVERIFY(!status.value(QStringLiteral("languages")).toArray().isEmpty());
    QVERIFY(!status.value(QStringLiteral("last_voice")).toString().isEmpty());
    QVERIFY(!status.value(QStringLiteral("last_language")).toString().isEmpty());
    QVERIFY(status.value(QStringLiteral("last_exaggeration")).toDouble() > 0.0);

    const QJsonArray voices = call("list_local_voices", {}).value(QStringLiteral("voices")).toArray();
    QVERIFY(!voices.isEmpty());
    QCOMPARE(voices.first().toObject().value(QStringLiteral("id")).toString(), QStringLiteral("default"));
    QVERIFY(voices.first().toObject().value(QStringLiteral("built_in")).toBool());

    QCOMPARE(code(call("rename_voice", {{QStringLiteral("voice"), QStringLiteral("nope")}, {QStringLiteral("name"), QStringLiteral("x")}})),
             QStringLiteral("not_found"));
    QCOMPARE(code(call("rename_voice", {{QStringLiteral("voice"), QStringLiteral("default")}, {QStringLiteral("name"), QStringLiteral("x")}})),
             QStringLiteral("bad_args"));
    QCOMPARE(code(call("remove_voice", {{QStringLiteral("voice"), QStringLiteral("nope")}})), QStringLiteral("not_found"));
    QCOMPARE(code(call("remove_voice", {{QStringLiteral("voice"), QStringLiteral("default")}})), QStringLiteral("bad_args"));

    QCOMPARE(code(call("add_voice", {{QStringLiteral("path"), QStringLiteral("/tmp/a.wav")}})), QStringLiteral("bad_args"));
    QCOMPARE(code(call("add_voice", {{QStringLiteral("name"), QStringLiteral("Me")}})), QStringLiteral("bad_args"));
    QCOMPARE(code(call("add_voice", {{QStringLiteral("name"), QStringLiteral("Me")},
                                     {QStringLiteral("path"), QStringLiteral("/nonexistent/sample.wav")}})),
             QStringLiteral("not_found"));
    QCOMPARE(code(call("add_voice", {{QStringLiteral("name"), QStringLiteral("Me")}, {QStringLiteral("clip"), QStringLiteral("missing")}})),
             QStringLiteral("not_found"));

    const auto local = [](QJsonObject extra) {
        extra.insert(QStringLiteral("provider"), QStringLiteral("local"));
        return extra;
    };
    QCOMPARE(code(call("tts_generate", local({}))), QStringLiteral("bad_args"));
    QCOMPARE(code(call("tts_generate", local({{QStringLiteral("text"), QStringLiteral("Hi")}, {QStringLiteral("voice"), QStringLiteral("nope")}}))),
             QStringLiteral("not_found"));
    QCOMPARE(code(call("tts_generate", local({{QStringLiteral("text"), QStringLiteral("Hi")}, {QStringLiteral("language"), QStringLiteral("xx")}}))),
             QStringLiteral("bad_args"));
    QCOMPARE(code(call("tts_generate", local({{QStringLiteral("text"), QStringLiteral("Hi")}, {QStringLiteral("exaggeration"), 9}}))),
             QStringLiteral("bad_args"));
    QCOMPARE(code(call("tts_generate", local({{QStringLiteral("text"), QString(5001, QLatin1Char('a'))}}))), QStringLiteral("bad_args"));

    QCOMPARE(code(call("voiceover_from_subtitles", {{QStringLiteral("clip"), QStringLiteral("missing")}})), QStringLiteral("not_found"));
}

void McpTest::scribeResponseBecomesTranscript()
{
    const QByteArray json = R"json({"language_code":"en","text":"Um hello (laughter) there","words":[
        {"text":"Um","start":0.1,"end":0.3,"type":"word","speaker_id":"speaker_1","logprob":-0.1},
        {"text":" ","start":0.3,"end":0.35,"type":"spacing","speaker_id":"speaker_1"},
        {"text":"hello","start":0.35,"end":0.8,"type":"word","speaker_id":"speaker_1","logprob":-0.05},
        {"text":"(laughter)","start":0.9,"end":1.4,"type":"audio_event","speaker_id":"speaker_0"},
        {"text":"there","start":1.5,"end":1.9,"type":"word","speaker_id":"speaker_0","logprob":-2.0},
        {"text":"x","start":null,"end":null,"type":"word"}]})json";
    const auto t = drift::cloud::transcriptFromScribe(QJsonDocument::fromJson(json).object(), QStringLiteral("scribe_v2"));
    QCOMPARE(t->engine, QStringLiteral("elevenlabs:scribe_v2"));
    QCOMPARE(t->words.size(), 5);
    QCOMPARE(t->words[0].type, drift::TranscriptTokenType::Filler);
    QCOMPARE(t->words[1].type, drift::TranscriptTokenType::Spacing);
    QCOMPARE(t->words[3].type, drift::TranscriptTokenType::AudioEvent);
    QVERIFY(t->diarized);
    QCOMPARE(t->speakers.size(), 2);
    // Numbered by first appearance, whatever Scribe called them.
    QCOMPARE(t->words[0].speaker, qint16(0));
    QCOMPARE(t->words[4].speaker, qint16(1));
    QVERIFY(std::abs(t->words[2].confidence - std::exp(-0.05f)) < 1e-4f);
}

namespace {
QList<drift::Clip> clipsOnTrackOf(const AppController &state, const QString &clipId, int *trackOut = nullptr)
{
    for (int t = 0; t < state.project()->tracks().size(); ++t)
        for (const drift::Clip &c : state.project()->tracks().at(t).clips)
            if (c.id == clipId) {
                if (trackOut)
                    *trackOut = t;
                return state.project()->tracks().at(t).clips;
            }
    return {};
}
} // namespace

void McpTest::keepRangesRebuildsLinkedPair()
{
    if (ffmpegPath().isEmpty())
        QSKIP("ffmpeg not available");
    QTemporaryDir dir;
    const QString source = dir.filePath(QStringLiteral("gap.mp4"));
    if (!writeVideoToneGapTone(source))
        QSKIP("ffmpeg could not encode a test video");
    AssetLibrary library;
    AppController state(&library);
    drift::mcp::McpDispatcher dispatcher(&state);
    const QString clip = importAndPlace(dispatcher, source, 0.0);
    QVERIFY(dispatcher.applyOne(QStringLiteral("separate_audio"), {{QStringLiteral("clip"), clip}})
                .value(QStringLiteral("ok")).toBool());

    // Second tone first, then the first: a reorder.
    const QJsonObject r = dispatcher.applyOne(
        QStringLiteral("keep_ranges"),
        {{QStringLiteral("clip"), clip},
         {QStringLiteral("ranges"), QJsonArray{QJsonObject{{QStringLiteral("start"), 2.5}, {QStringLiteral("end"), 3.5}},
                                               QJsonObject{{QStringLiteral("start"), 0.0}, {QStringLiteral("end"), 1.0}}}}});
    QVERIFY2(r.value(QStringLiteral("ok")).toBool(), qPrintable(QJsonDocument(r).toJson(QJsonDocument::Compact)));
    QCOMPARE(r.value(QStringLiteral("clips")).toArray().size(), 2);
    QVERIFY(qAbs(r.value(QStringLiteral("duration")).toDouble() - 2.0) < 0.01);

    int videoTrack = -1;
    const QList<drift::Clip> video = clipsOnTrackOf(state, clip, &videoTrack);
    QCOMPARE(video.size(), 2);
    QCOMPARE(video[0].srcIn, drift::secondsToUs(2.5));
    for (int t = 0; t < state.project()->tracks().size(); ++t) {
        if (state.project()->tracks().at(t).type != drift::TrackType::Audio)
            continue;
        const QList<drift::Clip> &audio = state.project()->tracks().at(t).clips;
        QCOMPARE(audio.size(), 2);
        QCOMPARE(audio[0].srcIn, drift::secondsToUs(2.5));
        QCOMPARE(audio[1].timelineStart, video[1].timelineStart);
        QCOMPARE(audio[1].linkId, video[1].linkId);
    }
    QVERIFY(dispatcher.applyOne(QStringLiteral("undo"), {}).value(QStringLiteral("ok")).toBool());
    QCOMPARE(clipsOnTrackOf(state, clip).size(), 1);
}

void McpTest::assembleAppendsMultiAssetEdl()
{
    if (ffmpegPath().isEmpty())
        QSKIP("ffmpeg not available");
    QTemporaryDir dir;
    const QString a = dir.filePath(QStringLiteral("a.wav"));
    const QString b = dir.filePath(QStringLiteral("b.wav"));
    QVERIFY(writeToneGapTone(a));
    QVERIFY(writeHalfSilentTone(b));
    AssetLibrary library;
    AppController state(&library);
    drift::mcp::McpDispatcher dispatcher(&state);
    const QJsonObject imported = dispatcher.applyOne(QStringLiteral("import_media"), {{QStringLiteral("paths"), QJsonArray{a, b}}});
    const QJsonArray assets = imported.value(QStringLiteral("assets")).toArray();
    QCOMPARE(assets.size(), 2);
    const QString idA = assets.at(0).toObject().value(QStringLiteral("id")).toString();
    const QString idB = assets.at(1).toObject().value(QStringLiteral("id")).toString();

    const QJsonObject r = dispatcher.applyOne(
        QStringLiteral("assemble"),
        {{QStringLiteral("edl"), QJsonArray{
              QJsonObject{{QStringLiteral("asset"), idA}, {QStringLiteral("start"), 2.5}, {QStringLiteral("end"), 3.5}},
              QJsonObject{{QStringLiteral("asset"), idB}, {QStringLiteral("start"), 0.5}, {QStringLiteral("end"), 1.5}},
              QJsonObject{{QStringLiteral("asset"), idA}, {QStringLiteral("start"), 0.0}, {QStringLiteral("end"), 0.5}}}}});
    QVERIFY2(r.value(QStringLiteral("ok")).toBool(), qPrintable(QJsonDocument(r).toJson(QJsonDocument::Compact)));
    const QJsonArray clips = r.value(QStringLiteral("clips")).toArray();
    QCOMPARE(clips.size(), 3);
    QVERIFY(qAbs(clips.at(1).toObject().value(QStringLiteral("start")).toDouble() - 1.0) < 0.01);
    QVERIFY(qAbs(r.value(QStringLiteral("end")).toDouble() - 2.5) < 0.01);
    // One step back empties the timeline again.
    QVERIFY(dispatcher.applyOne(QStringLiteral("undo"), {}).value(QStringLiteral("ok")).toBool());
    int total = 0;
    for (const drift::Track &t : state.project()->tracks())
        total += t.clips.size();
    QCOMPARE(total, 0);
}

void McpTest::cutWordsByTextAndIndex()
{
    if (ffmpegPath().isEmpty())
        QSKIP("ffmpeg not available");
    QTemporaryDir dir;
    const QString source = dir.filePath(QStringLiteral("half-tone.wav"));
    QVERIFY(writeHalfSilentTone(source));
    AssetLibrary library;
    AppController state(&library);
    drift::mcp::McpDispatcher dispatcher(&state);
    const QString clip = placeWithTranscript(dispatcher, state, source);

    const QJsonObject dry = dispatcher.applyOne(QStringLiteral("cut_words"),
                                                {{QStringLiteral("clip"), clip}, {QStringLiteral("text"), QStringLiteral("um")},
                                                 {QStringLiteral("dry_run"), true}});
    QVERIFY2(dry.value(QStringLiteral("ok")).toBool(), qPrintable(QJsonDocument(dry).toJson(QJsonDocument::Compact)));
    QCOMPARE(clipsOnTrackOf(state, clip).size(), 1);
    const QJsonObject cut = dry.value(QStringLiteral("removed")).toArray().at(0).toObject();
    // Gap before "um" is 0.9–1.5, after it 1.7–2.0: the cut keeps 50 ms beside the kept words.
    QVERIFY(qAbs(cut.value(QStringLiteral("start")).toDouble() - 0.95) < 1e-3);
    QVERIFY(qAbs(cut.value(QStringLiteral("end")).toDouble() - 1.95) < 1e-3);

    QJsonObject r = dispatcher.applyOne(QStringLiteral("cut_words"),
                                        {{QStringLiteral("clip"), clip}, {QStringLiteral("text"), QStringLiteral("um")}});
    QVERIFY(r.value(QStringLiteral("ok")).toBool());
    QList<drift::Clip> pieces = clipsOnTrackOf(state, clip);
    QCOMPARE(pieces.size(), 2);
    QCOMPARE(pieces[0].timelineEnd(), drift::secondsToUs(0.95));
    QCOMPARE(pieces[1].srcIn, drift::secondsToUs(1.95));
    QCOMPARE(pieces[1].timelineStart, pieces[0].timelineEnd());

    // By index on the (now second) piece: word 4 is "phrase".
    r = dispatcher.applyOne(QStringLiteral("cut_words"),
                            {{QStringLiteral("clip"), pieces[1].id}, {QStringLiteral("words"), QJsonArray{QJsonValue(QJsonArray{4, 4})}}});
    QVERIFY2(r.value(QStringLiteral("ok")).toBool(), qPrintable(QJsonDocument(r).toJson(QJsonDocument::Compact)));
    QCOMPARE(r.value(QStringLiteral("removed_words")).toArray().at(0).toObject().value(QStringLiteral("text")).toString(),
             QStringLiteral("phrase"));
    QCOMPARE(clipsOnTrackOf(state, clip).size(), 3);

    QCOMPARE(dispatcher.applyOne(QStringLiteral("cut_words"), {{QStringLiteral("clip"), clip}, {QStringLiteral("text"), QStringLiteral("zebra")}})
                 .value(QStringLiteral("error")).toString(),
             QStringLiteral("not_found"));
}

void McpTest::getWaveformImageReportsWords()
{
    if (ffmpegPath().isEmpty())
        QSKIP("ffmpeg not available");
    QTemporaryDir dir;
    const QString source = dir.filePath(QStringLiteral("half-tone.wav"));
    QVERIFY(writeHalfSilentTone(source));
    AssetLibrary library;
    AppController state(&library);
    drift::mcp::McpDispatcher dispatcher(&state);
    const QString clip = placeWithTranscript(dispatcher, state, source);
    const QJsonObject reply = dispatcher.applyOne(QStringLiteral("get_waveform"),
                                                  {{QStringLiteral("clip"), clip}, {QStringLiteral("image"), true}});
    // An image reply carries its metadata as the text part beside the PNG.
    const QJsonObject r = QJsonDocument::fromJson(
        reply.value(QStringLiteral("content")).toArray().at(0).toObject().value(QStringLiteral("text")).toString().toUtf8()).object();
    QVERIFY2(r.value(QStringLiteral("ok")).toBool(), qPrintable(QJsonDocument(reply).toJson(QJsonDocument::Compact).left(400)));
    const QJsonArray words = r.value(QStringLiteral("words")).toArray();
    QCOMPARE(words.size(), 6);
    QCOMPARE(words.at(3).toObject().value(QStringLiteral("i")).toInt(), 3);
    QVERIFY(r.value(QStringLiteral("image")).toObject().value(QStringLiteral("lanes")).toArray().contains(QStringLiteral("words")));
}

// ---- Dafin safety gates ---------------------------------------------------------------------

namespace {

QString assetOfClip(const AppController &state, const QString &clipId)
{
    for (const drift::Track &t : state.project()->tracks())
        for (const drift::Clip &c : t.clips)
            if (c.id == clipId)
                return c.assetId;
    return {};
}

QJsonObject protectArgs(const QString &asset, double a, double b, const QString &reason = {})
{
    return {{QStringLiteral("ranges"),
             QJsonArray{QJsonObject{{QStringLiteral("asset"), asset},
                                    {QStringLiteral("start"), a},
                                    {QStringLiteral("end"), b},
                                    {QStringLiteral("reason"), reason}}}}};
}

QString errorOf(const QJsonObject &r)
{
    return r.value(QStringLiteral("error")).toString();
}

QByteArray compact(const QJsonObject &r)
{
    return QJsonDocument(r).toJson(QJsonDocument::Compact);
}

} // namespace

void McpTest::protectedRangesRoundTripAndOldFilesLoad()
{
    drift::Project project;
    // A project without protection saves exactly as before: no new keys.
    QVERIFY(!project.toJson().contains(QStringLiteral("protectedRanges")));
    QVERIFY(!project.toJson().contains(QStringLiteral("variantLink")));

    drift::ProtectedRange range;
    range.assetId = QStringLiteral("a1");
    range.srcStartUs = drift::secondsToUs(2.0);
    range.srcEndUs = drift::secondsToUs(3.5);
    range.reason = QStringLiteral("Backup warning");
    project.setProtectedRanges({range});
    drift::VariantLink link;
    link.otherProject = QStringLiteral("/tmp/portrait.drift");
    link.assetId = QStringLiteral("a1");
    link.contentHash = QStringLiteral("abc");
    link.contentSize = 42;
    link.srcEndUs = drift::secondsToUs(10.0);
    project.setVariantLink(link);

    // Part of the undoable state (toJson(false)), so it changes the history hash.
    QVERIFY(project.toJson(false).contains(QStringLiteral("protectedRanges")));
    QString error;
    const drift::Project back = drift::Project::fromJson(project.toJson(), &error);
    QVERIFY2(error.isEmpty(), qPrintable(error));
    QCOMPARE(back.protectedRanges().size(), 1);
    QVERIFY(back.protectedRanges().first() == range);
    QVERIFY(back.variantLink() == link);

    QJsonObject old = project.toJson();
    old.remove(QStringLiteral("protectedRanges"));
    old.remove(QStringLiteral("variantLink"));
    const drift::Project older = drift::Project::fromJson(old, &error);
    QVERIFY(older.protectedRanges().isEmpty());
    QVERIFY(!older.variantLink().isSet());
}

void McpTest::protectedRangeBlocksCutWordsAndKeepRanges()
{
    if (ffmpegPath().isEmpty())
        QSKIP("ffmpeg not available to generate a test clip");
    QTemporaryDir dir;
    const QString source = dir.filePath(QStringLiteral("half-tone.wav"));
    QVERIFY(writeHalfSilentTone(source));
    AssetLibrary library;
    AppController state(&library);
    drift::mcp::McpDispatcher dispatcher(&state);
    const QString clip = placeWithTranscript(dispatcher, state, source);
    QVERIFY(!clip.isEmpty());
    const QString asset = assetOfClip(state, clip);

    // "Second phrase here." (2.0-3.1 s) is the warning that must stay. Adding it asks nobody.
    QJsonObject r = dispatcher.applyOne(QStringLiteral("set_protected_ranges"),
                                        protectArgs(asset, 2.0, 3.1, QStringLiteral("warning")));
    QVERIFY2(r.value(QStringLiteral("ok")).toBool(), compact(r));
    QCOMPARE(r.value(QStringLiteral("n")).toInt(), 1);
    const QString hashBefore = state.project()->contentHash();

    const QJsonObject phraseCut{{QStringLiteral("clip"), clip}, {QStringLiteral("text"), QStringLiteral("phrase")}};
    QJsonObject dry = phraseCut;
    dry.insert(QStringLiteral("dry_run"), true);
    r = dispatcher.applyOne(QStringLiteral("cut_words"), dry);
    QCOMPARE(errorOf(r), QStringLiteral("protected_range"));
    QCOMPARE(r.value(QStringLiteral("protected")).toArray().size(), 1);
    r = dispatcher.applyOne(QStringLiteral("cut_words"), phraseCut);
    QCOMPARE(errorOf(r), QStringLiteral("protected_range"));
    QCOMPARE(state.project()->contentHash(), hashBefore);

    // A cut outside the protected footage still works.
    r = dispatcher.applyOne(QStringLiteral("cut_words"),
                            {{QStringLiteral("clip"), clip}, {QStringLiteral("text"), QStringLiteral("um")}});
    QVERIFY2(r.value(QStringLiteral("ok")).toBool(), compact(r));

    // keep_ranges that would drop the warning (rebuilding the piece that plays it from 0-1 s
    // only) is refused and leaves the project as it was.
    const QString playsWarning = clipsOnTrackOf(state, clip).last().id;
    const QString hashMid = state.project()->contentHash();
    r = dispatcher.applyOne(QStringLiteral("keep_ranges"),
                            {{QStringLiteral("clip"), playsWarning},
                             {QStringLiteral("ranges"), QJsonArray{QJsonObject{{QStringLiteral("start"), 0.0},
                                                                               {QStringLiteral("end"), 1.0}}}}});
    QCOMPARE(errorOf(r), QStringLiteral("protected_range"));
    QCOMPARE(state.project()->contentHash(), hashMid);
}

void McpTest::protectedRangeBlocksRemoveSilence()
{
    if (ffmpegPath().isEmpty())
        QSKIP("ffmpeg not available to generate a test clip");
    QTemporaryDir dir;
    const QString source = dir.filePath(QStringLiteral("gap.wav"));
    QVERIFY(writeToneGapTone(source));
    AssetLibrary library;
    AppController state(&library);
    drift::mcp::McpDispatcher dispatcher(&state);
    const QString clip = importAndPlace(dispatcher, source, 0.0);
    QVERIFY(!clip.isEmpty());

    // A deliberate pause (the gap) the creator wants kept.
    QJsonObject r = dispatcher.applyOne(QStringLiteral("set_protected_ranges"),
                                        protectArgs(assetOfClip(state, clip), 1.3, 2.0));
    QVERIFY2(r.value(QStringLiteral("ok")).toBool(), compact(r));
    const QString hashBefore = state.project()->contentHash();
    r = dispatcher.applyOne(QStringLiteral("remove_silence"), {{QStringLiteral("clip"), clip}});
    QCOMPARE(errorOf(r), QStringLiteral("protected_range"));
    QCOMPARE(state.project()->contentHash(), hashBefore);
    QCOMPARE(clipsOnTrackOf(state, clip).size(), 1);
}

void McpTest::confirmGateNeedsARealClick()
{
    if (ffmpegPath().isEmpty())
        QSKIP("ffmpeg not available to generate a test clip");
    QTemporaryDir dir;
    const QString source = dir.filePath(QStringLiteral("gap.wav"));
    QVERIFY(writeToneGapTone(source));
    AssetLibrary library;
    AppController state(&library);
    drift::mcp::McpDispatcher dispatcher(&state);
    McpController *mcp = state.mcp();
    const QString clip = importAndPlace(dispatcher, source, 0.0);
    const QString asset = assetOfClip(state, clip);
    const QJsonObject unprotect{{QStringLiteral("ranges"), QJsonArray{}}};
    QVERIFY(dispatcher.applyOne(QStringLiteral("set_protected_ranges"), protectArgs(asset, 0.2, 0.8))
                .value(QStringLiteral("ok")).toBool());

    // No dialog registered (headless, tests): the gate is not armed, nothing waits.
    const bool wasOn = mcp->confirmIrreversible();
    const auto restore = qScopeGuard([&] { mcp->setConfirmIrreversible(wasOn); });
    mcp->setConfirmIrreversible(true);
    mcp->registerConfirmUi();
    mcp->setConfirmTimeoutMs(50);

    // Nobody answers: refused after the timeout. A forged "confirm" argument changes nothing.
    QString lastId;
    int asked = 0;
    auto conn = QObject::connect(mcp, &McpController::confirmationRequested, mcp,
                                 [&](const QString &id, const QString &, const QString &) {
                                     lastId = id;
                                     ++asked;
                                 });
    QJsonObject forged = unprotect;
    forged.insert(QStringLiteral("confirm"), true);
    QJsonObject r = dispatcher.applyOne(QStringLiteral("set_protected_ranges"), forged);
    QCOMPARE(errorOf(r), QStringLiteral("not_confirmed"));
    QCOMPARE(asked, 1);
    QCOMPARE(state.project()->protectedRanges().size(), 1);
    // The old request id is dead: answering it now does nothing.
    mcp->answerConfirmation(lastId, true);
    QObject::disconnect(conn);

    // A wrong id is ignored; the real one with "Don't allow" is a refusal.
    conn = QObject::connect(mcp, &McpController::confirmationRequested, mcp,
                            [&](const QString &id, const QString &, const QString &) {
                                mcp->answerConfirmation(QStringLiteral("not-the-id"), true);
                                mcp->answerConfirmation(id, false);
                            });
    r = dispatcher.applyOne(QStringLiteral("set_protected_ranges"), unprotect);
    QCOMPARE(errorOf(r), QStringLiteral("not_confirmed"));
    QVERIFY(r.value(QStringLiteral("detail")).toString().contains(QStringLiteral("declined")));
    QObject::disconnect(conn);

    // Inside an apply batch the same gate applies.
    r = dispatcher.apply({{QStringLiteral("ops"),
                           QJsonArray{QJsonObject{{QStringLiteral("tool"), QStringLiteral("set_protected_ranges")},
                                                  {QStringLiteral("args"), unprotect}}}}});
    QVERIFY(!r.value(QStringLiteral("ok")).toBool());
    QCOMPARE(state.project()->protectedRanges().size(), 1);

    // The real click allows it.
    conn = QObject::connect(mcp, &McpController::confirmationRequested, mcp,
                            [&](const QString &id, const QString &, const QString &) {
                                mcp->answerConfirmation(id, true);
                            });
    r = dispatcher.applyOne(QStringLiteral("set_protected_ranges"), unprotect);
    QVERIFY2(r.value(QStringLiteral("ok")).toBool(), compact(r));
    QVERIFY(state.project()->protectedRanges().isEmpty());
    QObject::disconnect(conn);

    // Adding protection never asks; with the setting off nothing asks.
    asked = 0;
    conn = QObject::connect(mcp, &McpController::confirmationRequested, mcp,
                            [&](const QString &, const QString &, const QString &) { ++asked; });
    QVERIFY(dispatcher.applyOne(QStringLiteral("set_protected_ranges"), protectArgs(asset, 0.2, 0.8))
                .value(QStringLiteral("ok")).toBool());
    mcp->setConfirmIrreversible(false);
    QVERIFY(dispatcher.applyOne(QStringLiteral("set_protected_ranges"), unprotect)
                .value(QStringLiteral("ok")).toBool());
    QCOMPARE(asked, 0);
    QObject::disconnect(conn);
}

void McpTest::confirmReasonCoversOverwriteAndUnprotect()
{
    AssetLibrary library;
    AppController state(&library);
    McpController *mcp = state.mcp();
    QTemporaryDir dir;
    const QString existing = dir.filePath(QStringLiteral("out.mp4"));
    QFile f(existing);
    QVERIFY(f.open(QIODevice::WriteOnly));
    f.write("x");
    f.close();
    QVERIFY(!mcp->confirmReason(QStringLiteral("export_video"), {{QStringLiteral("path"), existing}}).isEmpty());
    QVERIFY(mcp->confirmReason(QStringLiteral("export_video"),
                               {{QStringLiteral("path"), dir.filePath(QStringLiteral("new.mp4"))}})
                .isEmpty());
    QVERIFY(!mcp->confirmReason(QStringLiteral("set_beat_layers"), {}).isEmpty());
    QVERIFY(!mcp->confirmReason(QStringLiteral("restore_snapshot"), {}).isEmpty());
    QVERIFY(!mcp->confirmReason(QStringLiteral("reset_shortcuts"), {}).isEmpty());
    QVERIFY(!mcp->confirmReason(QStringLiteral("import_theme"), {{QStringLiteral("replace"), true}}).isEmpty());
    QVERIFY(mcp->confirmReason(QStringLiteral("import_theme"), {}).isEmpty());
    // Ordinary, undoable edits never ask.
    QVERIFY(mcp->confirmReason(QStringLiteral("cut_words"), {}).isEmpty());
    QVERIFY(mcp->confirmReason(QStringLiteral("add_track"), {}).isEmpty());
}

void McpTest::variantLinkMatchesContentNotTitle()
{
    if (ffmpegPath().isEmpty())
        QSKIP("ffmpeg not available to generate a test clip");
    QTemporaryDir dir;
    const QString landscape = dir.filePath(QStringLiteral("tutorial.wav"));
    QVERIFY(writeToneGapTone(landscape));
    // The same recording under another name, and a different recording under the same name.
    const QString copy = dir.filePath(QStringLiteral("renamed copy.wav"));
    QVERIFY(QFile::copy(landscape, copy));
    QDir(dir.path()).mkdir(QStringLiteral("other"));
    const QString sameTitle = dir.filePath(QStringLiteral("other/tutorial.wav"));
    QVERIFY(writeHalfSilentTone(sameTitle));

    const QString hash = drift::sampledContentHash(landscape);
    QVERIFY(!hash.isEmpty());
    QCOMPARE(drift::sampledContentHash(copy), hash);
    QVERIFY(drift::sampledContentHash(sameTitle) != hash);

    AssetLibrary library;
    AppController state(&library);
    drift::mcp::McpDispatcher dispatcher(&state);
    const QString clip = importAndPlace(dispatcher, copy, 0.0);
    const QJsonObject base{{QStringLiteral("clip"), clip},
                           {QStringLiteral("start"), 0.0},
                           {QStringLiteral("end"), 3.0},
                           {QStringLiteral("other_project"), dir.filePath(QStringLiteral("landscape.drift"))}};

    QJsonObject args = base;
    args.insert(QStringLiteral("expect_hash"), drift::sampledContentHash(sameTitle));
    QCOMPARE(errorOf(dispatcher.applyOne(QStringLiteral("link_variant"), args)), QStringLiteral("source_mismatch"));

    args = base;
    args.insert(QStringLiteral("expect_hash"), hash);
    args.insert(QStringLiteral("expect_start"), 5.0);
    args.insert(QStringLiteral("expect_end"), 9.0);
    QCOMPARE(errorOf(dispatcher.applyOne(QStringLiteral("link_variant"), args)), QStringLiteral("range_mismatch"));

    args = base;
    args.insert(QStringLiteral("expect_hash"), hash);
    args.insert(QStringLiteral("expect_start"), 0.5);
    args.insert(QStringLiteral("expect_end"), 3.0);
    QJsonObject r = dispatcher.applyOne(QStringLiteral("link_variant"), args);
    QVERIFY2(r.value(QStringLiteral("ok")).toBool(), compact(r));
    QVERIFY(r.value(QStringLiteral("linked")).toBool());
    QCOMPARE(r.value(QStringLiteral("hash")).toString(), hash);
    QVERIFY(r.value(QStringLiteral("source_unchanged")).toBool());

    r = dispatcher.applyOne(QStringLiteral("clear_variant_link"), {});
    QVERIFY(r.value(QStringLiteral("ok")).toBool());
    QVERIFY(!state.project()->variantLink().isSet());
}

// ---- Dafin AI Assist ------------------------------------------------------------------------

namespace {

using namespace dafin::assistant;

// Answers from a queue, synchronously; with an empty queue the request stays open (for Stop).
class FakeTransport : public LlmTransport
{
public:
    QList<LlmRequest> requests;
    QList<QByteArray> replies;
    Done pending;
    void post(const LlmRequest &request, Done done) override
    {
        requests.append(request);
        if (replies.isEmpty()) {
            pending = done;
            return;
        }
        done(200, replies.takeFirst(), {});
    }
    void abort() override { pending = {}; }
    QJsonObject body(int i) const { return QJsonDocument::fromJson(requests.at(i).body).object(); }
};

class MemorySecrets : public dafin::assets::SecretStore
{
public:
    QHash<QString, QByteArray> values;
    bool write(const QString &key, const QByteArray &secret) override { values.insert(key, secret); return true; }
    std::optional<QByteArray> read(const QString &key) override
    {
        if (!values.contains(key))
            return std::nullopt;
        return values.value(key);
    }
    bool remove(const QString &key) override { return values.remove(key) > 0; }
    QString backendName() const override { return QStringLiteral("memory"); }
    bool isEncrypted() const override { return true; }
};

QByteArray anthropicToolUse(const QList<QPair<QString, QJsonObject>> &calls, const QString &text = {})
{
    QJsonArray content;
    if (!text.isEmpty())
        content.append(QJsonObject{{"type", "text"}, {"text", text}});
    int n = 0;
    for (const auto &[name, input] : calls)
        content.append(QJsonObject{{"type", "tool_use"}, {"id", QStringLiteral("toolu_%1").arg(++n)}, {"name", name}, {"input", input}});
    return QJsonDocument(QJsonObject{{"type", "message"},
                                     {"content", content},
                                     {"stop_reason", "tool_use"},
                                     {"usage", QJsonObject{{"input_tokens", 120}, {"output_tokens", 30}, {"cache_read_input_tokens", 80}}}})
        .toJson(QJsonDocument::Compact);
}

QByteArray anthropicText(const QString &text)
{
    return QJsonDocument(QJsonObject{{"type", "message"},
                                     {"content", QJsonArray{QJsonObject{{"type", "text"}, {"text", text}}}},
                                     {"stop_reason", "end_turn"},
                                     {"usage", QJsonObject{{"input_tokens", 200}, {"output_tokens", 15}}}})
        .toJson(QJsonDocument::Compact);
}

// An assistant set up for Anthropic with a key and consent, on a fake network.
struct AssistantRig
{
    QTemporaryDir dir;
    AssetLibrary library;
    AppController state{&library};
    AssistantController assistant{&state, dir.filePath(QStringLiteral("settings.ini"))};
    FakeTransport *net = nullptr;
    MemorySecrets *secrets = nullptr;
    QByteArray savedAnthropic = qgetenv("ANTHROPIC_API_KEY");
    QByteArray savedOpenAi = qgetenv("OPENAI_API_KEY");

    explicit AssistantRig(bool setUp = true)
    {
        qunsetenv("ANTHROPIC_API_KEY");
        qunsetenv("OPENAI_API_KEY");
        auto transport = std::make_unique<FakeTransport>();
        net = transport.get();
        assistant.setTransport(std::move(transport));
        auto store = std::make_unique<MemorySecrets>();
        secrets = store.get();
        assistant.setSecretStore(std::move(store));
        assistant.setUsageLogPath(dir.filePath(QStringLiteral("usage.csv")));
        if (setUp) {
            assistant.setProvider(QStringLiteral("anthropic"));
            assistant.setApiKey(QStringLiteral("sk-test-SECRET123"));
            assistant.setConsent(true);
        }
    }
    ~AssistantRig()
    {
        if (!savedAnthropic.isEmpty())
            qputenv("ANTHROPIC_API_KEY", savedAnthropic);
        if (!savedOpenAi.isEmpty())
            qputenv("OPENAI_API_KEY", savedOpenAi);
    }
    QList<ChatMessage> toolResults() const
    {
        QList<ChatMessage> out;
        for (const ChatMessage &m : assistant.history())
            if (m.role == ChatMessage::Role::Tool)
                out.append(m);
        return out;
    }
};

} // namespace

void McpTest::assistantProtocolBothProviders()
{
    QList<ChatMessage> history;
    ChatMessage user;
    user.text = QStringLiteral("Cut the pauses");
    history.append(user);
    ChatMessage assistant;
    assistant.role = ChatMessage::Role::Assistant;
    assistant.text = QStringLiteral("Looking.");
    assistant.toolCalls = {{QStringLiteral("c1"), QStringLiteral("inspect"), QJsonObject{{"clips", true}}}};
    history.append(assistant);
    ChatMessage tool;
    tool.role = ChatMessage::Role::Tool;
    tool.toolCallId = QStringLiteral("c1");
    tool.toolName = QStringLiteral("inspect");
    tool.text = QStringLiteral("{\"ok\":true}");
    tool.images = {{QStringLiteral("image/jpeg"), QStringLiteral("QUJD")}};
    history.append(tool);
    ChatMessage again;
    again.text = QStringLiteral("Go on");
    history.append(again);
    const QList<ToolSpec> tools{{QStringLiteral("inspect"), QStringLiteral("Read"), QJsonObject{{"type", "object"}}}};

    RequestOptions a;
    a.model = QStringLiteral("claude-test");
    a.apiKey = QStringLiteral("k-1");
    a.system = QStringLiteral("sys");
    LlmRequest r = buildRequest(a, tools, history);
    QCOMPARE(r.url.host(), QStringLiteral("api.anthropic.com"));
    QVERIFY(r.headers.contains(qMakePair(QByteArray("x-api-key"), QByteArray("k-1"))));
    QJsonObject body = QJsonDocument::fromJson(r.body).object();
    QVERIFY(!r.body.contains("k-1"));
    QCOMPARE(body.value("system").toArray().first().toObject().value("cache_control").toObject().value("type").toString(),
             QStringLiteral("ephemeral"));
    QJsonArray msgs = body.value("messages").toArray();
    QCOMPARE(msgs.size(), 3); // user, assistant, user (tool result + "Go on" in one turn)
    QCOMPARE(msgs.at(2).toObject().value("role").toString(), QStringLiteral("user"));
    const QJsonArray last = msgs.at(2).toObject().value("content").toArray();
    QCOMPARE(last.first().toObject().value("type").toString(), QStringLiteral("tool_result"));
    QCOMPARE(last.first().toObject().value("content").toArray().at(1).toObject().value("type").toString(), QStringLiteral("image"));
    QCOMPARE(last.last().toObject().value("text").toString(), QStringLiteral("Go on"));

    RequestOptions o = a;
    o.provider = Provider::OpenAiCompat;
    o.baseUrl = QStringLiteral("http://localhost:11434/v1/");
    o.apiKey.clear();
    r = buildRequest(o, tools, history);
    QCOMPARE(r.url.toString(), QStringLiteral("http://localhost:11434/v1/chat/completions"));
    for (const auto &h : std::as_const(r.headers))
        QVERIFY(h.first != "authorization"); // a local server without a key gets none
    body = QJsonDocument::fromJson(r.body).object();
    msgs = body.value("messages").toArray();
    QCOMPARE(msgs.first().toObject().value("role").toString(), QStringLiteral("system"));
    const QJsonObject call = msgs.at(2).toObject().value("tool_calls").toArray().first().toObject();
    QVERIFY(call.value("function").toObject().value("arguments").isString());
    QCOMPARE(msgs.at(3).toObject().value("role").toString(), QStringLiteral("tool"));
    QVERIFY(msgs.at(4).toObject().value("content").toArray().at(1).toObject().value("image_url").toObject()
                .value("url").toString().startsWith(QStringLiteral("data:image/jpeg;base64,")));
    QCOMPARE(body.value("tools").toArray().first().toObject().value("type").toString(), QStringLiteral("function"));

    // Replies.
    LlmReply reply = parseReply(Provider::Anthropic, 200, anthropicToolUse({{QStringLiteral("inspect"), {}}}, QStringLiteral("hm")));
    QVERIFY(reply.ok);
    QCOMPARE(reply.toolCalls.size(), 1);
    QCOMPARE(reply.usage.cacheRead, qint64(80));
    QCOMPARE(reply.usage.cacheWrite, qint64(-1)); // not reported = unknown, not zero
    const QByteArray openAi = R"({"choices":[{"finish_reason":"tool_calls","message":{"content":null,"tool_calls":[{"id":"t1","type":"function","function":{"name":"inspect","arguments":"{\"clips\":true}"}}]}}],"usage":{"prompt_tokens":10,"completion_tokens":2,"prompt_tokens_details":{"cached_tokens":4}}})";
    reply = parseReply(Provider::OpenAiCompat, 200, openAi);
    QVERIFY(reply.ok);
    QVERIFY(reply.toolCalls.first().args.value("clips").toBool());
    QCOMPARE(reply.usage.input, qint64(10));
    QCOMPARE(reply.usage.cacheRead, qint64(4));
    reply = parseReply(Provider::OpenAiCompat, 200, R"({"choices":[{"message":{"content":"hi"}}]})");
    QCOMPARE(reply.usage.input, qint64(-1));
    reply = parseReply(Provider::Anthropic, 401, R"({"type":"error","error":{"type":"authentication_error","message":"invalid x-api-key"}})");
    QVERIFY(!reply.ok);
    QVERIFY(reply.error.contains(QStringLiteral("401")));
    QVERIFY(reply.error.contains(QStringLiteral("invalid x-api-key")));
}

void McpTest::assistantNoNetworkUntilReady()
{
    AssistantRig rig(false);
    AssistantController &a = rig.assistant;
    a.send(QStringLiteral("hello"));
    QVERIFY(rig.net->requests.isEmpty());
    QVERIFY(!a.ready());
    a.setApiKey(QStringLiteral("sk-test"));
    a.send(QStringLiteral("hello"));
    QVERIFY(rig.net->requests.isEmpty()); // key but no consent yet
    a.setConsent(true);
    QVERIFY(a.ready());
    rig.net->replies = {anthropicText(QStringLiteral("Hi!"))};
    a.send(QStringLiteral("hello"));
    QCOMPARE(rig.net->requests.size(), 1);
    QVERIFY(!a.busy());

    // Consent is per provider; a local OpenAI-compatible server needs no key.
    a.setProvider(QStringLiteral("openai"));
    QVERIFY(!a.ready());
    a.setModel(QStringLiteral("llama3"));
    a.setBaseUrl(QStringLiteral("http://localhost:11434/v1"));
    QVERIFY(!a.ready());
    a.setConsent(true);
    QVERIFY2(a.ready(), qPrintable(a.notReadyReason()));
}

void McpTest::assistantToolLoopRunsAndEnds()
{
    AssistantRig rig;
    rig.net->replies = {anthropicToolUse({{QStringLiteral("catalog"), QJsonObject{{"brief", true}}}}),
                        anthropicToolUse({{QStringLiteral("inspect"), QJsonObject{}}}),
                        anthropicText(QStringLiteral("Nothing to change."))};
    QSignalSpy finished(&rig.assistant, &AssistantController::turnFinished);
    rig.assistant.send(QStringLiteral("What's in my project?"));
    QCOMPARE(finished.size(), 1);
    QCOMPARE(finished.first().first().toString(), QStringLiteral("ok"));
    QCOMPARE(rig.net->requests.size(), 3);
    const QList<ChatMessage> results = rig.toolResults();
    QCOMPARE(results.size(), 2);
    QVERIFY(!results.at(0).isError);
    QVERIFY(results.at(0).text.contains(QStringLiteral("toolboxes")) || results.at(0).text.size() > 20);
    // The second request carries the first tool's result.
    QVERIFY(rig.net->requests.at(1).body.contains("tool_result"));
    QVERIFY(!rig.assistant.busy());
    QVERIFY(rig.assistant.lastUsage().contains(QStringLiteral("440"))); // 120 + 120 + 200 input tokens, as reported

    QFile csv(rig.dir.filePath(QStringLiteral("usage.csv")));
    QVERIFY(csv.open(QIODevice::ReadOnly));
    const QStringList lines = QString::fromUtf8(csv.readAll()).trimmed().split(QLatin1Char('\n'));
    QCOMPARE(lines.size(), 2);
    QVERIFY(lines.first().startsWith(QStringLiteral("time,provider,model")));
    QVERIFY(lines.last().contains(QStringLiteral(",440,75,160,")));
    QVERIFY(lines.last().contains(QStringLiteral(",unknown,"))); // cache writes were never reported
    QVERIFY(lines.last().endsWith(QStringLiteral(",ok")));
}

void McpTest::assistantFramesNotSentWhenOff()
{
    AssistantRig rig;
    QVERIFY(!rig.assistant.allowFrames());
    for (const ToolSpec &t : rig.assistant.toolSpecs())
        QVERIFY(t.name != QLatin1String("frames") && t.name != QLatin1String("capture"));
    rig.net->replies = {anthropicToolUse({{QStringLiteral("capture"), QJsonObject{}}}), anthropicText(QStringLiteral("ok"))};
    rig.assistant.send(QStringLiteral("look at it"));
    QVERIFY(rig.net->requests.at(0).body.contains("\"name\":\"inspect\""));
    QVERIFY(!rig.net->requests.at(0).body.contains("\"name\":\"capture\""));
    QVERIFY(!rig.net->requests.at(0).body.contains("\"name\":\"frames\""));
    const QList<ChatMessage> results = rig.toolResults();
    QCOMPARE(results.size(), 1);
    QVERIFY(results.first().isError);
    QVERIFY(results.first().images.isEmpty());
    QVERIFY(!rig.net->requests.at(1).body.contains("\"type\":\"image\""));

    rig.assistant.setAllowFrames(true);
    bool offered = false;
    for (const ToolSpec &t : rig.assistant.toolSpecs())
        offered = offered || t.name == QLatin1String("capture");
    QVERIFY(offered);
}

void McpTest::assistantQuestionNeedsTheButton()
{
    AssistantRig rig;
    const QJsonObject ask{{"question", "Which caption style?"}, {"options", QJsonArray{"Bold", "Minimal"}}};
    rig.net->replies = {anthropicToolUse({{QStringLiteral("ask_user"), ask}})};
    rig.assistant.send(QStringLiteral("Add captions"));
    const QString id = rig.assistant.question().value(QStringLiteral("id")).toString();
    QVERIFY(!id.isEmpty());
    QVERIFY(rig.assistant.busy());
    QCOMPARE(rig.net->requests.size(), 1);

    // Typed text cannot answer it, and neither can a wrong id.
    rig.assistant.send(QStringLiteral("Bold"));
    rig.assistant.answerQuestion(QStringLiteral("not-the-id"), 0);
    QCOMPARE(rig.net->requests.size(), 1);
    QVERIFY(rig.toolResults().isEmpty());

    // The project changes before the click: the answer is not used.
    rig.state.project()->setProtectedRanges({{QStringLiteral("a"), 0, 1000000, QString()}});
    rig.net->replies = {anthropicText(QStringLiteral("Asking again later."))};
    rig.assistant.answerQuestion(id, 0);
    QCOMPARE(rig.toolResults().size(), 1);
    QVERIFY(rig.toolResults().first().text.contains(QStringLiteral("expired")));
    QVERIFY(!rig.toolResults().first().text.contains(QStringLiteral("Bold")));
    QVERIFY(!rig.assistant.busy());

    // Replaying the old id does nothing.
    rig.assistant.answerQuestion(id, 1);
    QCOMPARE(rig.toolResults().size(), 1);

    // A fresh question answered by its button.
    rig.net->replies = {anthropicToolUse({{QStringLiteral("ask_user"), ask}}), anthropicText(QStringLiteral("Minimal it is."))};
    rig.assistant.send(QStringLiteral("Add captions"));
    rig.assistant.answerQuestion(rig.assistant.question().value(QStringLiteral("id")).toString(), 1);
    QVERIFY(rig.toolResults().last().text.contains(QStringLiteral("The user chose: Minimal")));
    QVERIFY(rig.toolResults().last().text.contains(QStringLiteral("not permission")));
    QVERIFY(!rig.assistant.busy());
}

void McpTest::assistantStopClosesOpenCalls()
{
    AssistantRig rig;
    const QJsonObject ask{{"question", "Which take?"}, {"options", QJsonArray{"First", "Second"}}};
    rig.net->replies = {anthropicToolUse({{QStringLiteral("ask_user"), ask}, {QStringLiteral("inspect"), QJsonObject{}}})};
    rig.assistant.send(QStringLiteral("Pick the best take"));
    QVERIFY(rig.assistant.busy());
    rig.assistant.stop();
    QVERIFY(!rig.assistant.busy());
    QVERIFY(rig.assistant.question().isEmpty());
    const QList<ChatMessage> results = rig.toolResults();
    QCOMPARE(results.size(), 2); // both open calls got a result, so the next request is valid
    QVERIFY(results.at(1).text.contains(QStringLiteral("Stopped")));

    // A request in flight: Stop drops its late answer.
    rig.net->replies.clear();
    rig.assistant.send(QStringLiteral("Try again"));
    QVERIFY(rig.assistant.busy());
    auto late = rig.net->pending;
    rig.assistant.stop();
    const int before = rig.assistant.history().size();
    if (late)
        late(200, anthropicText(QStringLiteral("late")), {});
    QCOMPARE(rig.assistant.history().size(), before);

    // The conversation stays valid for the next request: roles alternate.
    rig.net->replies = {anthropicText(QStringLiteral("ok"))};
    rig.assistant.send(QStringLiteral("Continue"));
    const QJsonArray msgs = rig.net->body(rig.net->requests.size() - 1).value("messages").toArray();
    for (int i = 1; i < msgs.size(); ++i)
        QVERIFY(msgs.at(i).toObject().value("role") != msgs.at(i - 1).toObject().value("role"));
}

void McpTest::assistantIrreversibleNeedsAClick()
{
    AssistantRig rig;
    McpController *mcp = rig.state.mcp();
    const bool wasOn = mcp->confirmIrreversible();
    const auto restore = qScopeGuard([&] { mcp->setConfirmIrreversible(wasOn); });
    mcp->setConfirmIrreversible(true);
    mcp->registerConfirmUi();
    mcp->setConfirmTimeoutMs(50);
    int asked = 0;
    QObject::connect(mcp, &McpController::confirmationRequested, mcp,
                     [&](const QString &, const QString &, const QString &) { ++asked; });
    rig.net->replies = {anthropicToolUse({{QStringLiteral("reset_shortcuts"), QJsonObject{{"confirm", true}}}}),
                        anthropicText(QStringLiteral("I couldn't."))};
    rig.assistant.send(QStringLiteral("Reset my shortcuts"));
    QCOMPARE(asked, 1);
    const QList<ChatMessage> results = rig.toolResults();
    QCOMPARE(results.size(), 1);
    QVERIFY(results.first().isError);
    QVERIFY(results.first().text.contains(QStringLiteral("not_confirmed")));
}

void McpTest::assistantKeyNeverLeaks()
{
    AssistantRig rig;
    const QString key = QStringLiteral("sk-test-SECRET123");
    rig.net->replies = {anthropicToolUse({{QStringLiteral("no_such_op"), QJsonObject{}}}),
                        anthropicText(QStringLiteral("Done."))};
    rig.assistant.send(QStringLiteral("do something"));
    QCOMPARE(rig.net->requests.size(), 2);
    for (const LlmRequest &r : std::as_const(rig.net->requests))
        QVERIFY(!r.body.contains(key.toUtf8()));
    QVERIFY(!QJsonDocument::fromVariant(rig.assistant.messages()).toJson().contains(key.toUtf8()));
    for (const ChatMessage &m : rig.assistant.history())
        QVERIFY(!m.text.contains(key));
    QVERIFY(!rig.assistant.systemPrompt().contains(key));
    QFile csv(rig.dir.filePath(QStringLiteral("usage.csv")));
    QVERIFY(csv.open(QIODevice::ReadOnly));
    QVERIFY(!csv.readAll().contains(key.toUtf8()));
    QFile ini(rig.dir.filePath(QStringLiteral("settings.ini")));
    if (ini.open(QIODevice::ReadOnly))
        QVERIFY(!ini.readAll().contains(key.toUtf8())); // the key lives in the secret store only
    QVERIFY(rig.secrets->values.value(QStringLiteral("assistant-anthropic")) == key.toUtf8());
}

// The editing skill is built into Dafin: with no folder set the prompt carries it, the model can read
// more of it one file at a time, and nothing outside the skill can be read.
void McpTest::assistantBuiltInSkillIsTheDefault()
{
    AssistantRig rig;
    QVERIFY(rig.assistant.knowledgeFolder().isEmpty());
    const QString prompt = rig.assistant.systemPrompt();
    QVERIFY(prompt.contains(QStringLiteral("built into Dafin")));
    QVERIFY(prompt.contains(QStringLiteral("dafin-baseline-editing-skill")));
    QVERIFY(prompt.size() < 40000);

    const QJsonObject good{{"path", "skills/sound-director/SKILL.md"}};
    const QJsonObject bad{{"path", "../../etc/passwd"}};
    const QJsonObject wrongType{{"path", "skills/sound-director/notes.exe"}};
    rig.net->replies = {anthropicToolUse({{QStringLiteral("read_skill_file"), good}}),
                        anthropicToolUse({{QStringLiteral("read_skill_file"), bad}}),
                        anthropicToolUse({{QStringLiteral("read_skill_file"), wrongType}}),
                        anthropicText(QStringLiteral("Done."))};
    rig.assistant.send(QStringLiteral("Fix the hum"));
    const QList<ChatMessage> results = rig.toolResults();
    QCOMPARE(results.size(), 3);
    QVERIFY(!results.at(0).isError);
    QVERIFY(results.at(0).text.contains(QStringLiteral("sound")));
    QVERIFY(results.at(1).isError);
    QVERIFY(results.at(2).isError);

    // The user's own folder (with a SKILL.md) replaces the built-in one; an empty folder does not.
    QTemporaryDir own;
    QFile f(own.filePath(QStringLiteral("SKILL.md")));
    QVERIFY(f.open(QIODevice::WriteOnly));
    f.write("# my own skill marker-XYZ");
    f.close();
    rig.assistant.setKnowledgeFolder(own.path());
    QVERIFY(rig.assistant.systemPrompt().contains(QStringLiteral("marker-XYZ")));
    QVERIFY(!rig.assistant.systemPrompt().contains(QStringLiteral("dafin-baseline-editing-skill")));
    QTemporaryDir empty;
    rig.assistant.setKnowledgeFolder(empty.path());
    QVERIFY(rig.assistant.systemPrompt().contains(QStringLiteral("dafin-baseline-editing-skill")));
}

// A skill file longer than one page (0.9.3's graph and reference index) is read whole by AI Assist:
// the first page says where the next begins and the pages join to the file. A symlink in the
// user's folder cannot lead outside it (same rule as skill_read).
void McpTest::assistantReadsLongSkillFilesInPages()
{
    AssistantRig rig;
    QFile graphFile(QStringLiteral(":/assistant-skill/graph/skill_graph.json"));
    QVERIFY(graphFile.open(QIODevice::ReadOnly));
    const QString graph = QString::fromUtf8(graphFile.readAll());
    QVERIFY2(graph.size() > 12000, "fixture: the graph must span two pages");

    const QJsonObject first{{"path", "graph/skill_graph.json"}};
    const QJsonObject second{{"path", "graph/skill_graph.json"}, {"offset", 12000}};
    rig.net->replies = {anthropicToolUse({{QStringLiteral("read_skill_file"), first}}),
                        anthropicToolUse({{QStringLiteral("read_skill_file"), second}}),
                        anthropicText(QStringLiteral("Done."))};
    rig.assistant.send(QStringLiteral("Make a full motion reel"));
    QList<ChatMessage> results = rig.toolResults();
    QCOMPARE(results.size(), 2);
    QVERIFY(!results.at(0).isError);
    QVERIFY(!results.at(1).isError);
    const QString hint = QStringLiteral("\n[characters 0-12000 of %1; read the rest with read_skill_file({path: "
                                        "\"graph/skill_graph.json\", offset: 12000})]").arg(graph.size());
    QVERIFY(results.at(0).text.endsWith(hint));
    QVERIFY(!results.at(1).text.contains(QStringLiteral("read the rest")));
    QCOMPARE(results.at(0).text.chopped(hint.size()) + results.at(1).text, graph);

#ifndef Q_OS_WIN
    QTemporaryDir own;
    QTemporaryDir outside;
    QFile skill(own.filePath(QStringLiteral("SKILL.md")));
    QVERIFY(skill.open(QIODevice::WriteOnly));
    skill.write("# own");
    skill.close();
    QFile secret(outside.filePath(QStringLiteral("secret.md")));
    QVERIFY(secret.open(QIODevice::WriteOnly));
    secret.write("outside-marker");
    secret.close();
    QVERIFY(QFile::link(secret.fileName(), own.filePath(QStringLiteral("link.md"))));
    rig.assistant.setKnowledgeFolder(own.path());
    rig.net->replies = {anthropicToolUse({{QStringLiteral("read_skill_file"), QJsonObject{{"path", "link.md"}}}}),
                        anthropicText(QStringLiteral("Done."))};
    rig.assistant.send(QStringLiteral("Read it"));
    results = rig.toolResults();
    QVERIFY(results.last().isError);
    QVERIFY(!results.last().text.contains(QStringLiteral("outside-marker")));
#endif
}

// Dafin AI Fill: the animation lands on the marked space, on a graphic track, and every new
// take is a version of the same clip that can be brought back (and undone).
void McpTest::aiFillPlacesExactlyAndKeepsVersions()
{
    AssetLibrary library;
    AppController state(&library);
    if (!state.vectorSupportAvailable())
        QSKIP("built without Skia");
    const QString docA = lottieFixture();
    QVERIFY(!docA.isEmpty());
    QString docB = docA;
    docB.replace(QStringLiteral("\"nm\": \"Slide\""), QStringLiteral("\"nm\": \"Slide B\""));
    QVERIFY(docB != docA);

    QVariantMap region{{QStringLiteral("start"), 2.0}, {QStringLiteral("end"), 4.5}, {QStringLiteral("track"), -1},
                       {QStringLiteral("prompt"), QStringLiteral("a sliding box")}, {QStringLiteral("requestId"), QStringLiteral("r1")},
                       {QStringLiteral("title"), QStringLiteral("Box")}};
    const QVariantMap added = state.commitAiFill(region, docA);
    QVERIFY2(added.value(QStringLiteral("ok")).toBool(), qPrintable(added.value(QStringLiteral("error")).toString()));
    const QString id = added.value(QStringLiteral("id")).toString();
    QCOMPARE(added.value(QStringLiteral("version")).toInt(), 1);
    QVariantList loc = state.locateClip(id);
    QCOMPARE(loc.size(), 2);
    QVariantMap clip = state.clipAt(loc.at(0).toInt(), loc.at(1).toInt());
    QCOMPARE(clip.value(QStringLiteral("kind")).toString(), QStringLiteral("vector"));
    QCOMPARE(clip.value(QStringLiteral("start")).toDouble(), 2.0);   // exactly the marked space,
    QCOMPARE(clip.value(QStringLiteral("duration")).toDouble(), 2.5); // not the animation's own 2 s
    QCOMPARE(clip.value(QStringLiteral("name")).toString(), QStringLiteral("Box"));
    QCOMPARE(clip.value(QStringLiteral("vector")).toMap().value(QStringLiteral("aiVersions")).toInt(), 1);

    // A new request on the same clip adds a version; its place and length stay.
    region.insert(QStringLiteral("clipId"), id);
    region.insert(QStringLiteral("requestId"), QStringLiteral("r2"));
    region.insert(QStringLiteral("prompt"), QStringLiteral("slower"));
    region.insert(QStringLiteral("start"), 9.0); // ignored for a change
    QVERIFY(state.commitAiFill(region, docB).value(QStringLiteral("ok")).toBool());
    // The same request handing over again replaces its own version rather than adding one.
    const QVariantMap again = state.commitAiFill(region, docB);
    QCOMPARE(again.value(QStringLiteral("versions")).toInt(), 2);
    loc = state.locateClip(id);
    clip = state.clipAt(loc.at(0).toInt(), loc.at(1).toInt());
    QCOMPARE(clip.value(QStringLiteral("start")).toDouble(), 2.0);
    QVERIFY(state.vectorSourceText(loc.at(0).toInt(), loc.at(1).toInt()).contains(QStringLiteral("Slide B")));

    QVariantMap info = state.aiFillVersions(id);
    QVERIFY(info.value(QStringLiteral("ok")).toBool());
    QCOMPARE(info.value(QStringLiteral("current")).toInt(), 1);
    QCOMPARE(info.value(QStringLiteral("versions")).toList().size(), 2);
    QCOMPARE(info.value(QStringLiteral("versions")).toList().at(0).toMap().value(QStringLiteral("prompt")).toString(),
             QStringLiteral("a sliding box"));

    // Going back to version 1 is an edit like any other: undo returns to version 2.
    QCOMPARE(state.switchAiFillVersion(id, 0), QString());
    loc = state.locateClip(id);
    QVERIFY(!state.vectorSourceText(loc.at(0).toInt(), loc.at(1).toInt()).contains(QStringLiteral("Slide B")));
    QCOMPARE(state.aiFillVersions(id).value(QStringLiteral("current")).toInt(), 0);
    state.undo();
    QCOMPARE(state.aiFillVersions(id).value(QStringLiteral("current")).toInt(), 1);
    QVERIFY(!state.switchAiFillVersion(id, 7).isEmpty());

    // A broken document or an empty space changes nothing.
    const int before = totalClips(state);
    QVariantMap fresh{{QStringLiteral("start"), 0.0}, {QStringLiteral("end"), 1.0}};
    QVERIFY(!state.commitAiFill(fresh, QStringLiteral("{\"nope\":1}")).value(QStringLiteral("ok")).toBool());
    QVERIFY(!state.commitAiFill({{QStringLiteral("start"), 3.0}, {QStringLiteral("end"), 3.0}}, docA).value(QStringLiteral("ok")).toBool());
    QCOMPARE(totalClips(state), before);

    // A document file is read in, so the version keeps its own copy.
    const QVariantMap fromFile = state.commitAiFill(fresh, QStringLiteral(DRIFT_TEST_DATA_DIR "/vector/slide.json"));
    QVERIFY2(fromFile.value(QStringLiteral("ok")).toBool(), qPrintable(fromFile.value(QStringLiteral("error")).toString()));
    loc = state.locateClip(fromFile.value(QStringLiteral("id")).toString());
    QVERIFY(state.clipAt(loc.at(0).toInt(), loc.at(1).toInt()).value(QStringLiteral("vector")).toMap()
                .value(QStringLiteral("inline")).toBool());

    // A clip AI Fill did not make has no versions to offer or switch.
    const QJsonObject plain = drift::mcp::McpDispatcher(&state).applyOne(
        QStringLiteral("add_lottie"), {{QStringLiteral("json"), docA}, {QStringLiteral("at"), 8.0}});
    QVERIFY(plain.value(QStringLiteral("ok")).toBool());
    QVERIFY(!state.aiFillVersions(plain.value(QStringLiteral("id")).toString()).value(QStringLiteral("ok")).toBool());
}

// Normalisation can insert a row between the moment an edit picks its target (track, clip) and the
// moment it reports it. commitAiFill / setVectorSource / addVectorClip used to keep the indices
// from before the edit: a new AI Fill version read tracks().at(i).clips.at(j) out of range or
// answered with another clip, setVectorSource held a Clip & across the edit. They now keep the id
// and look the clip up again.
void McpTest::vectorEditsFollowTheClipWhenARowIsInserted()
{
    AssetLibrary library;
    AppController state(&library);
    if (!state.vectorSupportAvailable())
        QSKIP("built without Skia");
    const QString docA = lottieFixture();
    QVERIFY(!docA.isEmpty());
    QString docB = docA;
    docB.replace(QStringLiteral("\"nm\": \"Slide\""), QStringLiteral("\"nm\": \"Slide B\""));
    QVERIFY(docB != docA);

    // 1. A new version of an AI Fill clip, with a row inserted by the edit itself.
    MixedTimeline mixed;
    buildMixedTimeline(state, docA, &mixed);
    if (QTest::currentTestFailed())
        return;
    QVariantMap region{{QStringLiteral("clipId"), mixed.generatedId}, {QStringLiteral("requestId"), QStringLiteral("m3")},
                       {QStringLiteral("prompt"), QStringLiteral("again")}, {QStringLiteral("title"), QStringLiteral("Two")}};
    const QVariantMap out = state.commitAiFill(region, docB);
    QVERIFY2(out.value(QStringLiteral("ok")).toBool(), qPrintable(out.value(QStringLiteral("error")).toString()));
    const QVariantList loc = state.locateClip(mixed.generatedId);
    QCOMPARE(loc.size(), 2);
    // Precondition of the whole test: the edit really did move the clip's row.
    QVERIFY2(loc.at(0).toInt() != mixed.generatedTrack, "normalisation was expected to insert a row before the clip");
    QCOMPARE(out.value(QStringLiteral("id")).toString(), mixed.generatedId);
    QCOMPARE(out.value(QStringLiteral("track")).toInt(), loc.at(0).toInt());
    QCOMPARE(out.value(QStringLiteral("index")).toInt(), loc.at(1).toInt());
    QCOMPARE(out.value(QStringLiteral("version")).toInt(), 2);
    QCOMPARE(out.value(QStringLiteral("versions")).toInt(), 2);
    QVERIFY(state.vectorSourceText(loc.at(0).toInt(), loc.at(1).toInt()).contains(QStringLiteral("Slide B")));

    // Undo takes the version back, redo returns it, and the clip is found each time.
    state.undo();
    QCOMPARE(state.aiFillVersions(mixed.generatedId).value(QStringLiteral("versions")).toList().size(), 1);
    state.redo();
    const QVariantMap redone = state.aiFillVersions(mixed.generatedId);
    QVERIFY(redone.value(QStringLiteral("ok")).toBool());
    QCOMPARE(redone.value(QStringLiteral("versions")).toList().size(), 2);
    QCOMPARE(redone.value(QStringLiteral("track")).toInt(), loc.at(0).toInt());
    QCOMPARE(redone.value(QStringLiteral("index")).toInt(), loc.at(1).toInt());

    // Save and reopen: the same clip, with both versions, on the row the editor reported.
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString jsonPath = dir.filePath(QStringLiteral("mixed.json"));
    state.projectFile()->saveProjectJson(QUrl::fromLocalFile(jsonPath));
    QVERIFY(QFileInfo::exists(jsonPath));
    AssetLibrary reopenedLibrary;
    AppController reopened(&reopenedLibrary);
    reopened.projectFile()->loadProjectJson(QUrl::fromLocalFile(jsonPath));
    QTRY_VERIFY(!reopened.projectFile()->projectLoadPending());
    const QVariantMap again = reopened.aiFillVersions(mixed.generatedId);
    QVERIFY(again.value(QStringLiteral("ok")).toBool());
    QCOMPARE(again.value(QStringLiteral("versions")).toList().size(), 2);
    QCOMPARE(again.value(QStringLiteral("track")).toInt(), loc.at(0).toInt());
    QCOMPARE(again.value(QStringLiteral("index")).toInt(), loc.at(1).toInt());

    // 2. setVectorSource on the same layout: the reply names the clip it changed, which is still
    // there afterwards (the Clip & it used to read from was held across the edit).
    AssetLibrary libraryTwo;
    AppController second(&libraryTwo);
    MixedTimeline mixedTwo;
    buildMixedTimeline(second, docA, &mixedTwo);
    if (QTest::currentTestFailed())
        return;
    const QVariantMap replaced = second.setVectorSource(mixedTwo.generatedTrack, 1, docB);
    QVERIFY2(replaced.value(QStringLiteral("ok"), true).toBool(), qPrintable(replaced.value(QStringLiteral("error")).toString()));
    QCOMPARE(replaced.value(QStringLiteral("id")).toString(), mixedTwo.generatedId);
    const QVariantList replacedAt = second.locateClip(mixedTwo.generatedId);
    QCOMPARE(replacedAt.size(), 2);
    QVERIFY(second.vectorSourceText(replacedAt.at(0).toInt(), replacedAt.at(1).toInt()).contains(QStringLiteral("Slide B")));
    second.undo();
    const QVariantList undoneAt = second.locateClip(mixedTwo.generatedId);
    QCOMPARE(undoneAt.size(), 2);
    QVERIFY(!second.vectorSourceText(undoneAt.at(0).toInt(), undoneAt.at(1).toInt()).contains(QStringLiteral("Slide B")));

    // 3. addVectorClip onto the generated row: the reported track/index are where the clip is now.
    AssetLibrary libraryThree;
    AppController third(&libraryThree);
    MixedTimeline mixedThree;
    buildMixedTimeline(third, docA, &mixedThree);
    if (QTest::currentTestFailed())
        return;
    const QVariantMap added = third.addVectorClip(
        QStringLiteral("<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"20\" height=\"20\"><rect width=\"20\" height=\"20\"/></svg>"),
        mixedThree.generatedTrack, 20.0);
    QVERIFY2(added.value(QStringLiteral("ok"), true).toBool(), qPrintable(added.value(QStringLiteral("error")).toString()));
    const QVariantList addedAt = third.locateClip(added.value(QStringLiteral("id")).toString());
    QCOMPARE(addedAt.size(), 2);
    QVERIFY2(addedAt.at(0).toInt() != mixedThree.generatedTrack, "normalisation was expected to insert a row before the clip");
    QCOMPARE(added.value(QStringLiteral("track")).toInt(), addedAt.at(0).toInt());
    QCOMPARE(added.value(QStringLiteral("index")).toInt(), addedAt.at(1).toInt());
}

// The AI Fill conversation can do whatever the chat can (the request may reach beyond the marked
// space) plus fill_region; it asks its questions on the card; the chat history is left as it was.
void McpTest::aiFillAssistantHasEveryTool()
{
    AssistantRig rig;
    if (!rig.state.vectorSupportAvailable())
        QSKIP("built without Skia");
    const QString doc = lottieFixture();
    const QJsonObject ask{{"question", "Which colour?"}, {"options", QJsonArray{"Teal", "Purple"}}};
    rig.net->replies = {
        anthropicToolUse({{QStringLiteral("catalog"), QJsonObject{{"brief", true}}}}),
        anthropicToolUse({{QStringLiteral("ask_user"), ask}}),
        anthropicToolUse({{QStringLiteral("fill_region"), QJsonObject{{"json", doc}, {"title", "Slide"}}},
                          {QStringLiteral("add_lottie"), QJsonObject{}}}),
        anthropicText(QStringLiteral("Added a sliding box.")),
    };
    QSignalSpy finished(&rig.assistant, &AssistantController::turnFinished);
    QVERIFY(rig.assistant.generateFill({{QStringLiteral("prompt"), QStringLiteral("a sliding box, and arrows on the next clip")},
                                        {QStringLiteral("start"), 1.0},
                                        {QStringLiteral("end"), 3.0},
                                        {QStringLiteral("track"), -1}}));
    const QByteArray first = rig.net->requests.at(0).body;
    QVERIFY(first.contains("from AI Fill on the timeline"));
    QVERIFY(first.contains("\"name\":\"fill_region\""));
    QVERIFY(first.contains("\"name\":\"check_fill\""));
    QVERIFY(first.contains("\"name\":\"catalog\""));
    QVERIFY(first.contains("\"name\":\"apply\""));
    QVERIFY(first.contains("\"name\":\"ask_user\""));
    QVERIFY(first.contains("Marked space: 1.00 s to 3.00 s"));
    QVERIFY(first.contains("arrows on the next clip"));

    // The question waits for the card's buttons, like the chat panel's.
    QCOMPARE(finished.size(), 0);
    const QVariantMap question = rig.assistant.question();
    QVERIFY(!question.value(QStringLiteral("id")).toString().isEmpty());
    QCOMPARE(rig.assistant.fill().value(QStringLiteral("state")).toString(), QStringLiteral("working"));
    rig.assistant.answerQuestion(question.value(QStringLiteral("id")).toString(), 0);
    QCOMPARE(finished.size(), 1);

    // catalog ran as in the chat; fill_region placed the box; the bad add_lottie just failed.
    const QList<ChatMessage> results = rig.toolResults(); // history is the chat's again, so read the requests
    QVERIFY(results.isEmpty());
    QVERIFY(!rig.net->requests.at(1).body.contains("Not available"));
    QCOMPARE(rig.net->requests.size(), 4);
    QVERIFY(rig.net->requests.at(3).body.contains("Placed in the marked space"));
    QVERIFY(rig.net->requests.at(3).body.contains("\"is_error\":true"));

    const QVariantMap fill = rig.assistant.fill();
    QCOMPARE(fill.value(QStringLiteral("state")).toString(), QStringLiteral("done"));
    QCOMPARE(fill.value(QStringLiteral("versions")).toInt(), 1);
    QVERIFY(fill.value(QStringLiteral("changed")).toBool());
    QCOMPARE(fill.value(QStringLiteral("text")).toString(), QStringLiteral("Added a sliding box."));
    const QString id = fill.value(QStringLiteral("clipId")).toString();
    QVERIFY(rig.state.aiFillVersions(id).value(QStringLiteral("ok")).toBool());
    QVERIFY(rig.assistant.history().isEmpty());
    QVERIFY(rig.assistant.messages().isEmpty());
    QVERIFY(!rig.assistant.busy());

    // "Change it" sends the current document and the earlier request, and adds version 2.
    QString changed = doc;
    changed.replace(QStringLiteral("\"nm\": \"Slide\""), QStringLiteral("\"nm\": \"Slide B\""));
    rig.net->replies = {anthropicToolUse({{QStringLiteral("fill_region"), QJsonObject{{"json", changed}}}}),
                        anthropicText(QStringLiteral("Slower now."))};
    const int sent = rig.net->requests.size();
    QVERIFY(rig.assistant.generateFill({{QStringLiteral("prompt"), QStringLiteral("slower")},
                                        {QStringLiteral("start"), 1.0},
                                        {QStringLiteral("end"), 3.0},
                                        {QStringLiteral("clipId"), id}}));
    const QByteArray change = rig.net->requests.at(sent).body;
    QVERIFY(change.contains("wants a CHANGE"));
    QVERIFY(change.contains("a sliding box"));
    QCOMPARE(rig.assistant.fill().value(QStringLiteral("versions")).toInt(), 2);
    QCOMPARE(rig.assistant.fill().value(QStringLiteral("clipId")).toString(), id);

    // A request about other places (or just a question) ends done without a clip in the space.
    rig.net->replies = {anthropicText(QStringLiteral("There is no next clip yet."))};
    QVERIFY(rig.assistant.generateFill({{QStringLiteral("prompt"), QStringLiteral("add arrows on the next clip")},
                                        {QStringLiteral("start"), 5.0},
                                        {QStringLiteral("end"), 6.0}}));
    QCOMPARE(rig.assistant.fill().value(QStringLiteral("state")).toString(), QStringLiteral("done"));
    QVERIFY(rig.assistant.fill().value(QStringLiteral("clipId")).toString().isEmpty());
    QVERIFY(!rig.assistant.fill().value(QStringLiteral("changed")).toBool());
    QCOMPARE(rig.assistant.fill().value(QStringLiteral("text")).toString(), QStringLiteral("There is no next clip yet."));
}

void McpTest::aiFillNeedsSetupAndAKnownClip()
{
    AssistantRig rig(false);
    QVERIFY(!rig.assistant.generateFill({{QStringLiteral("prompt"), QStringLiteral("a title")},
                                         {QStringLiteral("start"), 0.0},
                                         {QStringLiteral("end"), 2.0}}));
    QVERIFY(rig.net->requests.isEmpty());
    QCOMPARE(rig.assistant.fill().value(QStringLiteral("state")).toString(), QStringLiteral("error"));
    QVERIFY(rig.assistant.fill().value(QStringLiteral("setup")).toBool());

    AssistantRig ready;
    QVERIFY(!ready.assistant.generateFill({{QStringLiteral("prompt"), QString()}, {QStringLiteral("start"), 0.0}, {QStringLiteral("end"), 2.0}}));
    QVERIFY(!ready.assistant.generateFill({{QStringLiteral("prompt"), QStringLiteral("x")}, {QStringLiteral("start"), 1.0}, {QStringLiteral("end"), 1.0}}));
    if (ready.state.vectorSupportAvailable())
        QVERIFY(!ready.assistant.generateFill({{QStringLiteral("prompt"), QStringLiteral("x")}, {QStringLiteral("start"), 0.0},
                                               {QStringLiteral("end"), 2.0}, {QStringLiteral("clipId"), QStringLiteral("gone")}}));
    QVERIFY(ready.net->requests.isEmpty());
    QVERIFY(!ready.assistant.fill().value(QStringLiteral("setup")).toBool());
}

// AI Fill drawn where there is no clip: on an empty row, below the last row, or in a project with
// no tracks at all. Each time the animation gets a graphic track and lands exactly on the space.
void McpTest::aiFillLandsOnEmptyTimelineSpace()
{
    AssetLibrary library;
    AppController state(&library);
    if (!state.vectorSupportAvailable())
        QSKIP("built without Skia");
    const QString doc = lottieFixture();
    QVERIFY(!doc.isEmpty());
    auto region = [](int track, const QString &request) {
        return QVariantMap{{QStringLiteral("start"), 1.0}, {QStringLiteral("end"), 3.0},
                           {QStringLiteral("track"), track}, {QStringLiteral("prompt"), QStringLiteral("a title")},
                           {QStringLiteral("requestId"), request}};
    };
    auto placedOnGraphicTrack = [&](const QVariantMap &out) {
        if (!out.value(QStringLiteral("ok")).toBool())
            return -1;
        const QVariantList loc = state.locateClip(out.value(QStringLiteral("id")).toString());
        if (loc.size() != 2)
            return -1;
        const drift::Track &track = state.project()->tracks().at(loc.at(0).toInt());
        const drift::Clip &clip = track.clips.at(loc.at(1).toInt());
        if (track.type != drift::TrackType::Shape || clip.type != drift::ClipType::Vector
            || clip.timelineStart != drift::secondsToUs(1.0) || clip.timelineDuration != drift::secondsToUs(2.0))
            return -1;
        return loc.at(0).toInt();
    };

    // 1. A project with no tracks: a graphic track is made for it.
    state.project()->tracks().clear();
    QVariantMap out = state.commitAiFill(region(-1, QStringLiteral("e1")), doc);
    QVERIFY2(out.value(QStringLiteral("ok")).toBool(), qPrintable(out.value(QStringLiteral("error")).toString()));
    QVERIFY(placedOnGraphicTrack(out) >= 0);

    // 2. Drawn on an empty video row: a new graphic track right above that row.
    state.project()->tracks().clear();
    state.project()->tracks().append(drift::Track{.type = drift::TrackType::Video});
    state.project()->tracks().append(drift::Track{.type = drift::TrackType::Audio});
    out = state.commitAiFill(region(0, QStringLiteral("e2")), doc);
    QVERIFY2(out.value(QStringLiteral("ok")).toBool(), qPrintable(out.value(QStringLiteral("error")).toString()));
    QCOMPARE(placedOnGraphicTrack(out), 0);
    QCOMPARE(state.project()->tracks().at(1).type, drift::TrackType::Video);

    // 3. Drawn below the last row (no row under the pointer, or a row index past the end). Here the
    // graphic track from step 2 is busy at that time, so the clip gets a graphic lane of its own.
    const int rows = state.project()->tracks().size();
    out = state.commitAiFill(region(-1, QStringLiteral("e3")), doc);
    QVERIFY2(out.value(QStringLiteral("ok")).toBool(), qPrintable(out.value(QStringLiteral("error")).toString()));
    QVERIFY(placedOnGraphicTrack(out) >= 0);
    QCOMPARE(state.project()->tracks().size(), rows + 1);
    state.project()->tracks().clear();
    state.project()->tracks().append(drift::Track{.type = drift::TrackType::Video});
    out = state.commitAiFill(region(7, QStringLiteral("e4")), doc);
    QVERIFY2(out.value(QStringLiteral("ok")).toBool(), qPrintable(out.value(QStringLiteral("error")).toString()));
    QVERIFY(placedOnGraphicTrack(out) >= 0);

    // 4. Drawn on a free graphic row: that row, no new track.
    state.project()->tracks().clear();
    state.project()->tracks().append(drift::Track{.type = drift::TrackType::Shape});
    state.project()->tracks().append(drift::Track{.type = drift::TrackType::Video});
    out = state.commitAiFill(region(0, QStringLiteral("e5")), doc);
    QCOMPARE(placedOnGraphicTrack(out), 0);
    QCOMPARE(state.project()->tracks().size(), 2);
}

// With nothing that draws under the space, the AI is not told the footage shows through, and may
// fill the frame when asked to; with a picture under it, it is.
void McpTest::aiFillPromptKnowsWhenNothingIsUnder()
{
    AssistantRig rig;
    if (!rig.state.vectorSupportAvailable())
        QSKIP("built without Skia");
    rig.net->replies = {anthropicText(QStringLiteral("Nothing to add."))};
    QVERIFY(rig.assistant.generateFill({{QStringLiteral("prompt"), QStringLiteral("an intro card")},
                                        {QStringLiteral("start"), 1.0},
                                        {QStringLiteral("end"), 3.0},
                                        {QStringLiteral("track"), -1}}));
    const QByteArray empty = rig.net->requests.at(0).body;
    QVERIFY(empty.contains("Nothing is under the marked space"));
    QVERIFY(empty.contains("fill the whole canvas"));
    QVERIFY(!empty.contains("so the footage shows through"));
    QVERIFY(empty.contains("drawn on empty timeline space"));
    QVERIFY(empty.contains("Under the space: nothing."));

    const QJsonObject svg = drift::mcp::McpDispatcher(&rig.state).applyOne(
        QStringLiteral("add_svg"),
        {{QStringLiteral("svg"), QStringLiteral("<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"160\" height=\"90\">"
                                                "<rect width=\"160\" height=\"90\" fill=\"#3366cc\"/></svg>")},
         {QStringLiteral("at"), 0.0}});
    QVERIFY(svg.value(QStringLiteral("ok")).toBool());
    rig.net->replies = {anthropicText(QStringLiteral("Nothing to add."))};
    const int sent = rig.net->requests.size();
    QVERIFY(rig.assistant.generateFill({{QStringLiteral("prompt"), QStringLiteral("a lower third")},
                                        {QStringLiteral("start"), 0.5},
                                        {QStringLiteral("end"), 2.0},
                                        {QStringLiteral("track"), 0}}));
    const QByteArray over = rig.net->requests.at(sent).body;
    QVERIFY(over.contains("so the footage shows through"));
    QVERIFY(!over.contains("Nothing is under the marked space"));
    QVERIFY(over.contains("drawn over track row 0"));
}

// Each version keeps the canvas target it was made for; switching versions, undo and a save and
// reopen keep them; a version without one has none; a project from before targets loads.
void McpTest::aiFillVersionsKeepTheCanvasTarget()
{
    AssetLibrary library;
    AppController state(&library);
    if (!state.vectorSupportAvailable())
        QSKIP("built without Skia");
    const QString doc = lottieFixture();
    QVERIFY(!doc.isEmpty());
    const QVariantMap area{{QStringLiteral("x"), 100}, {QStringLiteral("y"), 200}, {QStringLiteral("w"), 400}, {QStringLiteral("h"), 200}};
    const QVariantMap point{{QStringLiteral("x"), 960.4}, {QStringLiteral("y"), 540}};
    QVariantMap region{{QStringLiteral("start"), 0.0}, {QStringLiteral("end"), 2.0}, {QStringLiteral("track"), -1},
                       {QStringLiteral("prompt"), QStringLiteral("an arrow")}, {QStringLiteral("requestId"), QStringLiteral("t1")},
                       {QStringLiteral("area"), area}, {QStringLiteral("point"), point}};
    const QVariantMap first = state.commitAiFill(region, doc);
    QVERIFY2(first.value(QStringLiteral("ok")).toBool(), qPrintable(first.value(QStringLiteral("error")).toString()));
    const QString id = first.value(QStringLiteral("id")).toString();

    // Version 2 with no target at all, version 3 with a box only (a broken point is dropped).
    region.insert(QStringLiteral("clipId"), id);
    region.insert(QStringLiteral("requestId"), QStringLiteral("t2"));
    region.remove(QStringLiteral("area"));
    region.remove(QStringLiteral("point"));
    QVERIFY(state.commitAiFill(region, doc).value(QStringLiteral("ok")).toBool());
    region.insert(QStringLiteral("requestId"), QStringLiteral("t3"));
    region.insert(QStringLiteral("area"), QVariantMap{{QStringLiteral("x"), 0}, {QStringLiteral("y"), 0},
                                                     {QStringLiteral("w"), 640}, {QStringLiteral("h"), 360}});
    region.insert(QStringLiteral("point"), QVariantMap{{QStringLiteral("x"), QStringLiteral("left")}});
    QVERIFY(state.commitAiFill(region, doc).value(QStringLiteral("ok")).toBool());

    auto check = [](const QVariantMap &info) {
        QVERIFY(info.value(QStringLiteral("ok")).toBool());
        const QVariantList versions = info.value(QStringLiteral("versions")).toList();
        QCOMPARE(versions.size(), 3);
        const QVariantMap v1 = versions.at(0).toMap();
        QCOMPARE(v1.value(QStringLiteral("area")).toMap().value(QStringLiteral("x")).toDouble(), 100.0);
        QCOMPARE(v1.value(QStringLiteral("area")).toMap().value(QStringLiteral("w")).toDouble(), 400.0);
        QCOMPARE(v1.value(QStringLiteral("area")).toMap().value(QStringLiteral("h")).toDouble(), 200.0);
        QCOMPARE(v1.value(QStringLiteral("point")).toMap().value(QStringLiteral("x")).toDouble(), 960.0);
        QCOMPARE(v1.value(QStringLiteral("point")).toMap().value(QStringLiteral("y")).toDouble(), 540.0);
        const QVariantMap v2 = versions.at(1).toMap();
        QVERIFY(!v2.contains(QStringLiteral("area")));
        QVERIFY(!v2.contains(QStringLiteral("point")));
        const QVariantMap v3 = versions.at(2).toMap();
        QCOMPARE(v3.value(QStringLiteral("area")).toMap().value(QStringLiteral("w")).toDouble(), 640.0);
        QVERIFY(!v3.contains(QStringLiteral("point")));
    };
    check(state.aiFillVersions(id));
    if (QTest::currentTestFailed())
        return;

    // Switching to version 1 and back changes which is showing, not what each one holds.
    QCOMPARE(state.switchAiFillVersion(id, 0), QString());
    check(state.aiFillVersions(id));
    state.undo();
    check(state.aiFillVersions(id));
    if (QTest::currentTestFailed())
        return;

    // Saved with the project, and back on reopening.
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString jsonPath = dir.filePath(QStringLiteral("target.json"));
    state.projectFile()->saveProjectJson(QUrl::fromLocalFile(jsonPath));
    QVERIFY(QFileInfo::exists(jsonPath));
    AssetLibrary reopenedLibrary;
    AppController reopened(&reopenedLibrary);
    reopened.projectFile()->loadProjectJson(QUrl::fromLocalFile(jsonPath));
    QTRY_VERIFY(!reopened.projectFile()->projectLoadPending());
    check(reopened.aiFillVersions(id));
    if (QTest::currentTestFailed())
        return;

    // A project saved before targets existed (no area/point keys) still loads, with none.
    QFile file(jsonPath);
    QVERIFY(file.open(QIODevice::ReadOnly));
    QByteArray text = file.readAll();
    file.close();
    QVERIFY(text.contains("\"area\""));
    text.replace("\"area\"", "\"areaOld\"").replace("\"point\"", "\"pointOld\"");
    const QString oldPath = dir.filePath(QStringLiteral("old.json"));
    QFile old(oldPath);
    QVERIFY(old.open(QIODevice::WriteOnly));
    old.write(text);
    old.close();
    AssetLibrary oldLibrary;
    AppController oldState(&oldLibrary);
    oldState.projectFile()->loadProjectJson(QUrl::fromLocalFile(oldPath));
    QTRY_VERIFY(!oldState.projectFile()->projectLoadPending());
    const QVariantMap oldInfo = oldState.aiFillVersions(id);
    QVERIFY(oldInfo.value(QStringLiteral("ok")).toBool());
    QCOMPARE(oldInfo.value(QStringLiteral("versions")).toList().size(), 3);
    for (const QVariant &v : oldInfo.value(QStringLiteral("versions")).toList()) {
        QVERIFY(!v.toMap().contains(QStringLiteral("area")));
        QVERIFY(!v.toMap().contains(QStringLiteral("point")));
    }
}

// The area and point marked on the preview go to the AI with the request, are kept with the
// version fill_region makes, and Change it / Try again reuse them unless the card sends others.
void McpTest::aiFillRequestCarriesTheCanvasTarget()
{
    AssistantRig rig;
    if (!rig.state.vectorSupportAvailable())
        QSKIP("built without Skia");
    const QString doc = lottieFixture();
    const QVariantMap area{{QStringLiteral("x"), 100}, {QStringLiteral("y"), 200}, {QStringLiteral("w"), 400}, {QStringLiteral("h"), 200}};
    const QVariantMap point{{QStringLiteral("x"), 960}, {QStringLiteral("y"), 540}};
    rig.net->replies = {anthropicToolUse({{QStringLiteral("fill_region"), QJsonObject{{"json", doc}, {"title", "Arrow"}}}}),
                        anthropicText(QStringLiteral("Added an arrow."))};
    QVERIFY(rig.assistant.generateFill({{QStringLiteral("prompt"), QStringLiteral("an arrow pointing at the logo")},
                                        {QStringLiteral("start"), 1.0},
                                        {QStringLiteral("end"), 3.0},
                                        {QStringLiteral("track"), -1},
                                        {QStringLiteral("area"), area},
                                        {QStringLiteral("point"), point}}));
    const QByteArray first = rig.net->requests.at(0).body;
    QVERIFY(first.contains("Target area on the canvas: x 100..500, y 200..400 (400x200 px)"));
    QVERIFY(first.contains("Point on the canvas: x 960, y 540"));
    QVERIFY(first.contains("keep the main element inside it"));
    QVERIFY(first.contains("an arrow or callout points at it"));
    const QString id = rig.assistant.fill().value(QStringLiteral("clipId")).toString();
    QVERIFY(!id.isEmpty());
    QVariantList versions = rig.state.aiFillVersions(id).value(QStringLiteral("versions")).toList();
    QCOMPARE(versions.size(), 1);
    QCOMPARE(versions.at(0).toMap().value(QStringLiteral("area")).toMap().value(QStringLiteral("x")).toDouble(), 100.0);
    QCOMPARE(versions.at(0).toMap().value(QStringLiteral("point")).toMap().value(QStringLiteral("y")).toDouble(), 540.0);

    // Try again without saying: the version's target is reused, and kept with the new version.
    rig.net->replies = {anthropicToolUse({{QStringLiteral("fill_region"), QJsonObject{{"json", doc}}}}),
                        anthropicText(QStringLiteral("Another take."))};
    int sent = rig.net->requests.size();
    QVERIFY(rig.assistant.generateFill({{QStringLiteral("prompt"), QStringLiteral("an arrow pointing at the logo")},
                                        {QStringLiteral("start"), 1.0},
                                        {QStringLiteral("end"), 3.0},
                                        {QStringLiteral("clipId"), id},
                                        {QStringLiteral("retry"), true}}));
    QVERIFY(rig.net->requests.at(sent).body.contains("Target area on the canvas: x 100..500, y 200..400 (400x200 px)"));
    versions = rig.state.aiFillVersions(id).value(QStringLiteral("versions")).toList();
    QCOMPARE(versions.size(), 2);
    QCOMPARE(versions.at(1).toMap().value(QStringLiteral("area")).toMap().value(QStringLiteral("w")).toDouble(), 400.0);
    QVERIFY(versions.at(1).toMap().contains(QStringLiteral("point")));

    // Change it with the target cleared on the card (the keys sent, empty, as the card sends them;
    // a null value counts the same): no target this time.
    rig.net->replies = {anthropicToolUse({{QStringLiteral("fill_region"), QJsonObject{{"json", doc}}}}),
                        anthropicText(QStringLiteral("Changed."))};
    sent = rig.net->requests.size();
    QVERIFY(rig.assistant.generateFill({{QStringLiteral("prompt"), QStringLiteral("slower")},
                                        {QStringLiteral("start"), 1.0},
                                        {QStringLiteral("end"), 3.0},
                                        {QStringLiteral("clipId"), id},
                                        {QStringLiteral("area"), QVariantMap()},
                                        {QStringLiteral("point"), QVariant()}}));
    const QByteArray cleared = rig.net->requests.at(sent).body;
    QVERIFY(!cleared.contains("Target area on the canvas"));
    QVERIFY(!cleared.contains("keep the main element inside it"));
    versions = rig.state.aiFillVersions(id).value(QStringLiteral("versions")).toList();
    QCOMPARE(versions.size(), 3);
    QVERIFY(!versions.at(2).toMap().contains(QStringLiteral("area")));
    QVERIFY(!versions.at(2).toMap().contains(QStringLiteral("point")));
}

void McpTest::chatGptParsesTunnelAddress()
{
    using dafin::chatgpt::parseTunnelAddress;
    QCOMPARE(parseTunnelAddress(QStringLiteral(
                 "2026-11-19T12:00:00Z INF |  https://Brave-Fox-12.trycloudflare.com                 |")),
             QStringLiteral("https://brave-fox-12.trycloudflare.com"));
    // cloudflared also names the service it registers with; that is not the tunnel.
    QVERIFY(parseTunnelAddress(QStringLiteral("INF Requesting new quick Tunnel on https://api.trycloudflare.com...")).isEmpty());
    QVERIFY(parseTunnelAddress(QStringLiteral("INF Registered tunnel connection connIndex=0")).isEmpty());
    QVERIFY(parseTunnelAddress(QStringLiteral("see https://example.com/trycloudflare.com")).isEmpty());
}

void McpTest::chatGptPromptHoldsTheAddress()
{
    const QString url = QStringLiteral("https://brave-fox-12.trycloudflare.com/w/abc123/mcp");
    const QString prompt = dafin::chatgpt::chatGptPrompt(url);
    QVERIFY(prompt.contains(url));
    QVERIFY(prompt.contains(QStringLiteral("MCP")));
    QVERIFY(prompt.contains(QStringLiteral("Dafin")));
    QVERIFY(prompt.contains(QStringLiteral("one step at a time")));
}

void McpTest::chatGptPicksAssetPerPlatform()
{
    const QJsonObject release = QJsonDocument::fromJson(R"({"assets":[
        {"name":"cloudflared-linux-amd64","browser_download_url":"https://github.com/x/cloudflared-linux-amd64"},
        {"name":"cloudflared-linux-amd64.deb","browser_download_url":"https://github.com/x/a.deb"},
        {"name":"cloudflared-windows-amd64.exe","browser_download_url":"https://github.com/x/w.exe"},
        {"name":"cloudflared-windows-386.exe","browser_download_url":"http://insecure/w32.exe"},
        {"name":"cloudflared-darwin-arm64.tgz","browser_download_url":"https://github.com/x/m.tgz"}]})").object();
    using dafin::chatgpt::pickReleaseAsset;
    QCOMPARE(pickReleaseAsset(release, QStringLiteral("linux-amd64")).value("name").toString(),
             QStringLiteral("cloudflared-linux-amd64"));
    QCOMPARE(pickReleaseAsset(release, QStringLiteral("windows-amd64")).value("name").toString(),
             QStringLiteral("cloudflared-windows-amd64.exe"));
    QVERIFY(pickReleaseAsset(release, QStringLiteral("windows-386")).isEmpty()); // not https
    QVERIFY(pickReleaseAsset(release, QStringLiteral("linux-arm64")).isEmpty()); // not listed
    QVERIFY(pickReleaseAsset(release, QString()).isEmpty());                     // macOS
}

void McpTest::chatGptChecksumFromRelease()
{
    using dafin::chatgpt::checksumFromRelease;
    const QString hex = QStringLiteral("AB").repeated(32);
    const QJsonObject withDigest{{"name", "cloudflared-linux-amd64"}, {"digest", "sha256:" + hex}};
    QCOMPARE(checksumFromRelease({}, withDigest), hex.toLower().toLatin1());

    const QJsonObject plain{{"name", "cloudflared-linux-amd64"}};
    const QString other = QStringLiteral("cd").repeated(32);
    const QJsonObject release{{"body", QStringLiteral("SHA256 Checksums:\n```\ncloudflared-linux-amd64.deb: %1\n"
                                                      "cloudflared-linux-amd64: %2\n```\n").arg(other, hex)}};
    QCOMPARE(checksumFromRelease(release, plain), hex.toLower().toLatin1());

    QVERIFY(checksumFromRelease(QJsonObject{{"body", "no sums here"}}, plain).isEmpty());
    QVERIFY(checksumFromRelease({}, QJsonObject{{"name", "x"}, {"digest", "sha256:short"}}).isEmpty());
}

void McpTest::chatGptConnectorStartsIdleAndStopIsSafe()
{
    AssetLibrary library;
    AppController state(&library);
    ChatGptConnector *chat = state.mcp()->chatGpt();
    QVERIFY(chat);
    QCOMPARE(chat->state(), QStringLiteral("idle"));
    QVERIFY(chat->prompt().isEmpty());
    QVERIFY(!chat->copyPrompt()); // nothing to copy before it is connected
    chat->confirmDownload();      // ignored unless it asked
    QCOMPARE(chat->state(), QStringLiteral("idle"));
    chat->stop();
    QCOMPARE(chat->state(), QStringLiteral("idle"));
    QVERIFY(!state.mcp()->webAccess());
}

void McpTest::localAiModelCanBeInstalledInAnotherFolder()
{
    namespace direct = drift::addon::direct;
    const direct::Addon *model = direct::find(QStringLiteral("dafin.llm.qwen35-4b"));
    if (!model)
        QSKIP("No llama.cpp build for this platform, so no local AI models");
    const QString id = model->id;
    const QString usual = drift::addon::addonInstallDir(id);
    QCOMPARE(usual, QDir(drift::addon::addonsDir()).filePath(id));
    QCOMPARE(drift::addon::addonDownloadCacheDir(id), drift::addon::addonDownloadCacheDir());

    // On another drive: the install folder and the download cache both move, so the download
    // never touches the full drive; other add-ons are not affected.
    QTemporaryDir other;
    QVERIFY(other.isValid());
    const QString target = QDir(other.path()).filePath(QStringLiteral("Dafin AI models/") + id);
    drift::addon::setAddonInstallDir(id, target);
    QCOMPARE(drift::addon::addonInstallDir(id), QDir::cleanPath(target));
    QCOMPARE(drift::addon::addonDownloadCacheDir(id), QDir(other.path()).filePath(QStringLiteral("Dafin AI models/cache")));
    QVERIFY(direct::cachePath(*model, 0).startsWith(other.path()));
    // Nothing has made that cache folder yet: starting the download must, or it fails with
    // "Cannot write to the download cache".
    QFile partial(direct::cachePath(*model, 0) + QStringLiteral(".part"));
    QVERIFY(!QFileInfo::exists(QFileInfo(partial.fileName()).absolutePath()));
    QVERIFY(direct::openPartial(partial));
    partial.close();
    QCOMPARE(drift::addon::addonInstallDir(QStringLiteral("some.other.addon")),
             QDir(drift::addon::addonsDir()).filePath(QStringLiteral("some.other.addon")));

    // Back to the usual place; a relative path is ignored.
    drift::addon::setAddonInstallDir(id, QString());
    QCOMPARE(drift::addon::addonInstallDir(id), usual);
    drift::addon::setAddonInstallDir(id, QStringLiteral("relative/path"));
    QCOMPARE(drift::addon::addonInstallDir(id), usual);
}

// The "Where should Qwen be installed?" window: free space is read for any folder (even one that
// does not exist yet, from its nearest parent) and an install with nothing to install it is refused
// with a reason instead of changing the saved folder.
void McpTest::localAiInstallLocationWindowHelpers()
{
    dafin::assistant::LocalLlm llm(nullptr);
    QVERIFY(!llm.defaultFolderShown().isEmpty());
    QTemporaryDir other;
    QVERIFY(other.isValid());
    QVERIFY(llm.freeGbIn(other.path()) > 0.0);
    QVERIFY(llm.freeGbIn(QDir(other.path()).filePath(QStringLiteral("not/made/yet"))) > 0.0);
    QVERIFY(llm.freeGbIn(QString()) > 0.0);
    const QString before = llm.modelFolder();
    QVERIFY(!llm.installIn(QStringLiteral("dafin.llm.qwen35-4b"), other.path()).isEmpty());
    QCOMPARE(llm.modelFolder(), before);
}

void McpTest::localAiResolvesAModelFromHuggingFace()
{
    namespace direct = drift::addon::direct;
    const direct::Addon *model = direct::find(QStringLiteral("dafin.llm.qwen35-4b"));
    if (!model)
        QSKIP("No llama.cpp build for this platform, so no local AI models");
    QVERIFY(model->needsResolve());
    QVERIFY(direct::resolveUrl(*model).toString().contains(QStringLiteral("unsloth/Qwen3.5-4B-GGUF/revision/main?blobs=true")));
    const QByteArray sha(64, 'a');
    const QJsonObject answer{
        {QStringLiteral("sha"), QStringLiteral("abc123")},
        {QStringLiteral("siblings"),
         QJsonArray{QJsonObject{{QStringLiteral("rfilename"), QStringLiteral("README.md")}},
                    QJsonObject{{QStringLiteral("rfilename"), QStringLiteral("mmproj-F16.gguf")},
                                {QStringLiteral("lfs"), QJsonObject{{QStringLiteral("sha256"), QString::fromLatin1(sha)}, {QStringLiteral("size"), 900}}}},
                    QJsonObject{{QStringLiteral("rfilename"), QStringLiteral("Qwen3.5-4B-Q8_0.gguf")},
                                {QStringLiteral("lfs"), QJsonObject{{QStringLiteral("sha256"), QString::fromLatin1(sha)}, {QStringLiteral("size"), 5000}}}},
                    QJsonObject{{QStringLiteral("rfilename"), QStringLiteral("Qwen3.5-4B-Q4_K_M.gguf")},
                                {QStringLiteral("lfs"), QJsonObject{{QStringLiteral("sha256"), QString::fromLatin1(sha)}, {QStringLiteral("size"), 2700}}}}}}};
    QString error;
    const QList<direct::File> files = direct::resolveFiles(*model, QJsonDocument(answer).toJson(), &error);
    QCOMPARE(files.size(), 1);
    QCOMPARE(files.first().url, QStringLiteral("https://huggingface.co/unsloth/Qwen3.5-4B-GGUF/resolve/abc123/Qwen3.5-4B-Q4_K_M.gguf"));
    QCOMPARE(files.first().path, QStringLiteral("models/llm/Qwen3.5-4B-Q4_K_M.gguf"));
    QCOMPARE(files.first().size, 2700);
    QCOMPARE(files.first().sha256, sha);

    // A model in parts brings every part; a part without a checksum is refused.
    const QJsonObject split{
        {QStringLiteral("sha"), QStringLiteral("c0")},
        {QStringLiteral("siblings"),
         QJsonArray{QJsonObject{{QStringLiteral("rfilename"), QStringLiteral("Q4_K_M/m-Q4_K_M-00002-of-00002.gguf")},
                                {QStringLiteral("lfs"), QJsonObject{{QStringLiteral("sha256"), QString::fromLatin1(sha)}, {QStringLiteral("size"), 20}}}},
                    QJsonObject{{QStringLiteral("rfilename"), QStringLiteral("Q4_K_M/m-Q4_K_M-00001-of-00002.gguf")},
                                {QStringLiteral("lfs"), QJsonObject{{QStringLiteral("sha256"), QString::fromLatin1(sha)}, {QStringLiteral("size"), 10}}}}}}};
    const QList<direct::File> parts = direct::resolveFiles(*model, QJsonDocument(split).toJson(), &error);
    QCOMPARE(parts.size(), 2);
    QVERIFY(parts.at(0).path.endsWith(QStringLiteral("00001-of-00002.gguf")));
    QVERIFY(parts.at(1).path.endsWith(QStringLiteral("00002-of-00002.gguf")));
    const QJsonObject noHash{
        {QStringLiteral("sha"), QStringLiteral("c1")},
        {QStringLiteral("siblings"),
         QJsonArray{QJsonObject{{QStringLiteral("rfilename"), QStringLiteral("x-Q4_K_M.gguf")},
                                {QStringLiteral("lfs"), QJsonObject{{QStringLiteral("size"), 10}}}}}}};
    QVERIFY(direct::resolveFiles(*model, QJsonDocument(noHash).toJson(), &error).isEmpty());
    QVERIFY(!error.isEmpty());
    // Before the lookup the size is the estimate, so the card can show one.
    QVERIFY(model->downloadSize() > 2ll * 1024 * 1024 * 1024);
}

void McpTest::localAiResolvesTheEngineFromGitHub()
{
    namespace direct = drift::addon::direct;
    const direct::Addon *engine = direct::find(QStringLiteral("dafin.llama-server.cpu"));
    if (!engine)
        QSKIP("No llama.cpp build for this platform");
    QVERIFY(engine->extract);
    QVERIFY(direct::resolveUrl(*engine).toString().endsWith(QStringLiteral("/releases/tags/v1.1.1")));
    QVERIFY(direct::resolveUrl(*engine, true).toString().endsWith(QStringLiteral("/releases/latest")));
    const QString sha(64, QLatin1Char('b'));
    QJsonArray assets;
    for (const QString &name : {QStringLiteral("llama-v1.1.1-bin-win-cpu-x64.zip"),
                                QStringLiteral("llama-v1.1.1-bin-win-vulkan-x64.zip"),
                                QStringLiteral("llama-v1.1.1-bin-ubuntu-x64.tar.gz"),
                                QStringLiteral("llama-v1.1.1-bin-ubuntu-vulkan-x64.tar.gz"),
                                QStringLiteral("llama-v1.1.1-bin-ubuntu-arm64.tar.gz")}) {
        assets.append(QJsonObject{{QStringLiteral("name"), name},
                                  {QStringLiteral("size"), 1234},
                                  {QStringLiteral("browser_download_url"), QStringLiteral("https://github.com/x/") + name},
                                  {QStringLiteral("digest"), QStringLiteral("sha256:") + sha}});
    }
    QString error;
    const QList<direct::File> files =
        direct::resolveFiles(*engine, QJsonDocument(QJsonObject{{QStringLiteral("assets"), assets}}).toJson(), &error);
    QCOMPARE(files.size(), 1);
    QVERIFY(!files.first().url.contains(QStringLiteral("vulkan"))); // the CPU engine
    QCOMPARE(files.first().sha256, sha.toLatin1());
    // An asset without a published checksum is not installed.
    QJsonObject bare = assets.at(0).toObject();
    QJsonArray noDigest;
    for (const QJsonValue &v : assets) {
        QJsonObject a = v.toObject();
        a.remove(QStringLiteral("digest"));
        noDigest.append(a);
    }
    QVERIFY(direct::resolveFiles(*engine, QJsonDocument(QJsonObject{{QStringLiteral("assets"), noDigest}}).toJson(), &error).isEmpty());
    Q_UNUSED(bare)

    // The latest release can be only a marker file: the recent-releases list is then searched,
    // newest first, for one that has a build for this computer.
    QVERIFY(direct::resolveUrl(*engine, false, true).toString().endsWith(QStringLiteral("/releases?per_page=30")));
    const auto release = [&](const QString &tag, const QStringList &names) {
        QJsonArray list;
        for (const QString &name : names)
            list.append(QJsonObject{{QStringLiteral("name"), name},
                                    {QStringLiteral("size"), 1234},
                                    {QStringLiteral("browser_download_url"),
                                     QStringLiteral("https://github.com/x/%1/").arg(tag) + name},
                                    {QStringLiteral("digest"), QStringLiteral("sha256:") + sha}});
        return QJsonObject{{QStringLiteral("tag_name"), tag}, {QStringLiteral("assets"), list}};
    };
    const QJsonArray releases{
        release(QStringLiteral("nightly"), {QStringLiteral("nightly-tag.txt")}),
        release(QStringLiteral("b2"), {QStringLiteral("llama-b2-bin-win-cpu-x64.zip"),
                                       QStringLiteral("llama-b2-bin-win-vulkan-x64.zip"),
                                       QStringLiteral("llama-b2-bin-ubuntu-x64.tar.gz"),
                                       QStringLiteral("llama-b2-bin-ubuntu-arm64.tar.gz"),
                                       QStringLiteral("llama-b2-bin-win-cpu-arm64.zip")}),
        release(QStringLiteral("b1"), {QStringLiteral("llama-b1-bin-win-cpu-x64.zip"),
                                       QStringLiteral("llama-b1-bin-ubuntu-x64.tar.gz"),
                                       QStringLiteral("llama-b1-bin-ubuntu-arm64.tar.gz"),
                                       QStringLiteral("llama-b1-bin-win-cpu-arm64.zip")})};
    const QList<direct::File> fromList = direct::resolveFiles(*engine, QJsonDocument(releases).toJson(), &error);
    QCOMPARE(fromList.size(), 1);
    QVERIFY(fromList.first().url.contains(QStringLiteral("/b2/")));
    // Marker-only releases give "no download", not a crash or an unreadable answer.
    QVERIFY(direct::resolveFiles(*engine, QJsonDocument(QJsonArray{releases.at(0)}).toJson(), &error).isEmpty());
    QCOMPARE(error, QStringLiteral("No download for this computer was found."));
}

// Dafin AI music: YuE2 is six files (weights, VAE, four small configuration files kept in git), all
// found in one Hugging Face answer, each kept at its path in the repository; a missing piece or a
// file without a checksum installs nothing.
void McpTest::aiMusicResolvesEveryPieceOfAModel()
{
    namespace direct = drift::addon::direct;
    const direct::Addon *yue = direct::find(QStringLiteral("dafin.music.yue2"));
    if (!yue)
        QSKIP("No audio.cpp build for this platform, so no AI music models");
    QVERIFY(yue->needsResolve());
    QVERIFY(yue->resolve.everyPattern);
    QVERIFY(!yue->terms.isEmpty()); // non-commercial: accepted before it downloads
    QCOMPARE(yue->license, QStringLiteral("CC-BY-NC-4.0"));
    QVERIFY(direct::resolveUrl(*yue).toString().contains(QStringLiteral("audio-cpp/Yue2-3B-GGUF/revision/main?blobs=true")));
    const QString sha(64, QLatin1Char('c'));
    const QString blob(40, QLatin1Char('d'));
    const auto lfs = [&](const QString &name, int size) {
        return QJsonObject{{QStringLiteral("rfilename"), name},
                           {QStringLiteral("blobId"), QString(40, QLatin1Char('e'))},
                           {QStringLiteral("size"), 130},
                           {QStringLiteral("lfs"), QJsonObject{{QStringLiteral("sha256"), sha}, {QStringLiteral("size"), size}}}};
    };
    const auto git = [&](const QString &name, int size) {
        return QJsonObject{{QStringLiteral("rfilename"), name}, {QStringLiteral("blobId"), blob}, {QStringLiteral("size"), size}};
    };
    QJsonArray siblings{git(QStringLiteral("README.md"), 10),
                        lfs(QStringLiteral("yue2-3b-bf16.gguf"), 9000),
                        lfs(QStringLiteral("yue2-3b-q8_0.gguf"), 4300),
                        lfs(QStringLiteral("yue2-vae-f16.gguf"), 265),
                        lfs(QStringLiteral("examples/demo1.wav"), 77),
                        git(QStringLiteral("sidecars/yue2-model-config.json"), 959),
                        git(QStringLiteral("sidecars/yue2-generation-config.json"), 466),
                        git(QStringLiteral("sidecars/yue2-qwen.tiktoken"), 2600),
                        git(QStringLiteral("sidecars/yue2-vae-config.json"), 1400)};
    QString error;
    const QList<direct::File> files = direct::resolveFiles(
        *yue, QJsonDocument(QJsonObject{{QStringLiteral("sha"), QStringLiteral("abc")}, {QStringLiteral("siblings"), siblings}}).toJson(),
        &error);
    QCOMPARE(files.size(), 6);
    QCOMPARE(files.at(0).path, QStringLiteral("models/yue2-3b/yue2-3b-q8_0.gguf"));
    QCOMPARE(files.at(0).sha256, sha.toLatin1());
    QCOMPARE(files.at(0).url, QStringLiteral("https://huggingface.co/audio-cpp/Yue2-3B-GGUF/resolve/abc/yue2-3b-q8_0.gguf"));
    QCOMPARE(files.at(1).path, QStringLiteral("models/yue2-3b/yue2-vae-f16.gguf"));
    QCOMPARE(files.at(2).path, QStringLiteral("models/yue2-3b/sidecars/yue2-model-config.json"));
    QVERIFY(files.at(2).sha256.isEmpty());
    QCOMPARE(files.at(2).gitBlobSha1, blob.toLatin1());
    QCOMPARE(files.at(2).size, 959);
    QVERIFY(std::none_of(files.cbegin(), files.cend(), [](const direct::File &f) { return f.path.contains(QStringLiteral("bf16")); }));

    // A piece missing on the server: nothing.
    QJsonArray missing = siblings;
    missing.removeAt(8);
    QVERIFY(direct::resolveFiles(*yue, QJsonDocument(QJsonObject{{QStringLiteral("sha"), QStringLiteral("abc")}, {QStringLiteral("siblings"), missing}}).toJson(), &error).isEmpty());
    QVERIFY(!error.isEmpty());
    // A small file without a blob id: nothing.
    QJsonArray unhashed = siblings;
    unhashed.replace(5, QJsonObject{{QStringLiteral("rfilename"), QStringLiteral("sidecars/yue2-model-config.json")}, {QStringLiteral("size"), 959}});
    QVERIFY(direct::resolveFiles(*yue, QJsonDocument(QJsonObject{{QStringLiteral("sha"), QStringLiteral("abc")}, {QStringLiteral("siblings"), unhashed}}).toJson(), &error).isEmpty());

    // ACE-Step and HeartMuLa are one file each, in subfolders of audio.cpp's shared repository.
    const direct::Addon *ace = direct::find(QStringLiteral("dafin.music.acestep15"));
    QVERIFY(ace);
    const QJsonArray shared{lfs(QStringLiteral("ACE-Step1.5-GGUF/turbo/ace-step-1.5-turbo-bf16.gguf"), 10),
                            lfs(QStringLiteral("ACE-Step1.5-GGUF/turbo/ace-step-1.5-turbo-q8_0.gguf"), 6),
                            lfs(QStringLiteral("HeartMuLa-GGUF/heartmula-q8_0.gguf"), 7)};
    const QList<direct::File> aceFiles = direct::resolveFiles(
        *ace, QJsonDocument(QJsonObject{{QStringLiteral("sha"), QStringLiteral("c0")}, {QStringLiteral("siblings"), shared}}).toJson(), &error);
    QCOMPARE(aceFiles.size(), 1);
    QCOMPARE(aceFiles.first().path, QStringLiteral("models/ace-step-1.5/ACE-Step1.5-GGUF/turbo/ace-step-1.5-turbo-q8_0.gguf"));
    const QJsonObject catalog = ace->catalogEntry;
    QCOMPARE(catalog.value(QStringLiteral("requires")).toArray().first().toObject().value(QStringLiteral("kind")).toString(),
             QStringLiteral("audiocpp"));
    QVERIFY(direct::find(QStringLiteral("dafin.music.heartmula")));
}

void McpTest::aiMusicEnginePicksThePortableBuild()
{
    namespace direct = drift::addon::direct;
    const direct::Addon *vulkan = direct::find(QStringLiteral("dafin.audiocpp.vulkan"));
    const direct::Addon *cpu = direct::find(QStringLiteral("dafin.audiocpp.cpu"));
    if (!vulkan)
        QSKIP("No audio.cpp build for this platform");
    QVERIFY(cpu);
    QVERIFY(vulkan->extract);
    QCOMPARE(vulkan->kind, QStringLiteral("audiocpp"));
    QCOMPARE(cpu->kind, QStringLiteral("audiocpp"));
    QVERIFY(direct::resolveUrl(*vulkan).toString().endsWith(QStringLiteral("0xShug0/audio.cpp/releases/tags/v0.9.8")));
    const QString sha(64, QLatin1Char('f'));
    QJsonArray assets;
    for (const QString &flavour : {QStringLiteral("cpu"), QStringLiteral("cpu-portable"), QStringLiteral("vulkan"),
                                   QStringLiteral("vulkan-portable"), QStringLiteral("cuda12.8")}) {
        for (const QString &name : {QStringLiteral("audio-v0.9.8-bin-windows-x64-%1.zip").arg(flavour),
                                    QStringLiteral("audio-v0.9.8-bin-ubuntu-x64-%1.tar.gz").arg(flavour),
                                    QStringLiteral("audio-v0.9.8-lib-windows-x64-%1.zip").arg(flavour)}) {
            assets.append(QJsonObject{{QStringLiteral("name"), name},
                                      {QStringLiteral("size"), 1000},
                                      {QStringLiteral("browser_download_url"), QStringLiteral("https://github.com/a/") + name},
                                      {QStringLiteral("digest"), QStringLiteral("sha256:") + sha}});
        }
    }
    QString error;
    const QByteArray answer = QJsonDocument(QJsonObject{{QStringLiteral("assets"), assets}}).toJson();
    const QList<direct::File> v = direct::resolveFiles(*vulkan, answer, &error);
    QCOMPARE(v.size(), 1);
    QVERIFY(v.first().url.contains(QStringLiteral("-bin-")));
    QVERIFY(v.first().url.contains(QStringLiteral("vulkan-portable")));
    const QList<direct::File> c = direct::resolveFiles(*cpu, answer, &error);
    QCOMPARE(c.size(), 1);
    QVERIFY(c.first().url.contains(QStringLiteral("cpu-portable")));
}

void McpTest::localAiFitSaysWhatThisPcCanRun()
{
    using dafin::assistant::LocalLlm;
    // 8 GB laptop, no graphics card: the 4B model works but slowly; 9B is too big; 2B runs well? no, needs 8.
    const LocalLlm::Hardware weak{8.0, 0.0};
    QCOMPARE(LocalLlm::fit(2.7, 8, 12, 3, weak, true).value(QStringLiteral("fit")).toString(), QStringLiteral("slow"));
    QCOMPARE(LocalLlm::fit(5.7, 12, 16, 4, weak, true).value(QStringLiteral("fit")).toString(), QStringLiteral("tooBig"));
    QCOMPARE(LocalLlm::fit(0.81, 4, 6, 1, weak, true).value(QStringLiteral("fit")).toString(), QStringLiteral("good"));
    // 16 GB with an 8 GB card: the 9B fits on the card.
    const LocalLlm::Hardware gamer{16.0, 8.0};
    const QVariantMap nine = LocalLlm::fit(5.7, 12, 16, 4, gamer, true);
    QCOMPARE(nine.value(QStringLiteral("fit")).toString(), QStringLiteral("good"));
    QVERIFY(nine.value(QStringLiteral("onGpu")).toBool());
    // ...but not without the graphics-card engine.
    QCOMPARE(LocalLlm::fit(5.7, 12, 16, 4, gamer, false).value(QStringLiteral("fit")).toString(), QStringLiteral("slow"));
    QCOMPARE(LocalLlm::fit(21.0, 32, 48, 6, gamer, true).value(QStringLiteral("fit")).toString(), QStringLiteral("tooBig"));

    // Recommended: the largest model that runs well (never past 9B), else the smallest that runs.
    const QVariantList rows{QVariantMap{{"id", "s"}, {"tier", 1}, {"fit", "good"}},
                            QVariantMap{{"id", "m"}, {"tier", 3}, {"fit", "good"}},
                            QVariantMap{{"id", "l"}, {"tier", 4}, {"fit", "slow"}}};
    QCOMPARE(LocalLlm::pickRecommended(rows), QStringLiteral("m"));
    const QVariantList slowOnly{QVariantMap{{"id", "m"}, {"tier", 3}, {"fit", "slow"}},
                                QVariantMap{{"id", "s"}, {"tier", 2}, {"fit", "slow"}},
                                QVariantMap{{"id", "x"}, {"tier", 1}, {"fit", "tooBig"}}};
    QCOMPARE(LocalLlm::pickRecommended(slowOnly), QStringLiteral("s"));
}

void McpTest::localAiProviderNeedsNoKeyAndAsksNoThinking()
{
    AssistantRig rig(false);
    rig.assistant.setProvider(QStringLiteral("local"));
    QCOMPARE(rig.assistant.provider(), QStringLiteral("local"));
    QVERIFY(rig.assistant.isLocal());
    // No local model here: not ready, and it says where to get one (not "add an API key").
    QVERIFY(!rig.assistant.ready());
    QVERIFY(rig.assistant.notReadyReason().contains(QStringLiteral("local AI model")));
    QVERIFY(rig.assistant.consentText().contains(QStringLiteral("this computer")));

    // The request to the local server turns thinking off; other servers do not get the field.
    RequestOptions local;
    local.provider = Provider::OpenAiCompat;
    local.model = QStringLiteral("dafin-local");
    local.baseUrl = QStringLiteral("http://127.0.0.1:5555/v1");
    local.localServer = true;
    QVERIFY(buildRequest(local, {}, {}).body.contains("\"enable_thinking\":false"));
    local.localServer = false;
    QVERIFY(!buildRequest(local, {}, {}).body.contains("enable_thinking"));
    QCOMPARE(providerFromId(QStringLiteral("local")), Provider::OpenAiCompat);

    // The ops asked for most are tools of their own.
    bool transcript = false;
    for (const ToolSpec &t : rig.assistant.toolSpecs())
        transcript = transcript || t.name == QLatin1String("get_transcript");
    QVERIFY(transcript);
}

void McpTest::localAiFindsOllamaAndLmStudioModels()
{
    using dafin::assistant::LocalLlm;
    const QVariantList ollama = LocalLlm::parseOllamaTags(
        R"({"models":[{"name":"qwen3.5:4b"},{"name":"nomic-embed-text:latest"},{"name":"deepseek-r1:8b"}]})");
    QCOMPARE(ollama, (QVariantList{QStringLiteral("qwen3.5:4b"), QStringLiteral("deepseek-r1:8b")}));
    const QVariantList lm = LocalLlm::parseOpenAiModels(R"({"data":[{"id":"mistral-7b"},{"id":"text-embedding-x"}]})");
    QCOMPARE(lm, (QVariantList{QStringLiteral("mistral-7b")}));
}

void McpTest::localAiModelListIsCheckedAndExtends()
{
    namespace direct = drift::addon::direct;
    QFile bundled(QStringLiteral(":/localai/models.json"));
    QVERIFY(bundled.open(QIODevice::ReadOnly));
    QVERIFY(!direct::parseModelList(bundled.readAll()).isEmpty());
    QString error;
    QVERIFY(direct::parseModelList(R"({"schema":2,"revision":"x","models":[{}]})", &error).isEmpty());
    QVERIFY(!error.isEmpty());
    if (!direct::find(QStringLiteral("dafin.llm.qwen35-4b")))
        QSKIP("No llama.cpp build for this platform, so no local AI models");
    // A model the list adds later joins this run; one that points outside Hugging Face's
    // owner/name form, or has a foreign id, is ignored.
    const QJsonObject list{
        {QStringLiteral("schema"), 1},
        {QStringLiteral("revision"), QStringLiteral("2099-01-01")},
        {QStringLiteral("models"),
         QJsonArray{QJsonObject{{QStringLiteral("id"), QStringLiteral("dafin.llm.test-9b")},
                                {QStringLiteral("repo"), QStringLiteral("Qwen/Test-9B-GGUF")},
                                {QStringLiteral("approxGb"), 5.5}, {QStringLiteral("tier"), 4},
                                {QStringLiteral("generation"), 999}},
                    QJsonObject{{QStringLiteral("id"), QStringLiteral("dafin.llm.evil")},
                                {QStringLiteral("repo"), QStringLiteral("https://evil.example/x")},
                                {QStringLiteral("approxGb"), 1.0}, {QStringLiteral("tier"), 1}},
                    QJsonObject{{QStringLiteral("id"), QStringLiteral("other.thing")},
                                {QStringLiteral("repo"), QStringLiteral("a/b")},
                                {QStringLiteral("approxGb"), 1.0}, {QStringLiteral("tier"), 1}}}}};
    QCOMPARE(direct::addModelsFrom(list), QStringList{QStringLiteral("dafin.llm.test-9b")});
    QVERIFY(direct::addModelsFrom(list).isEmpty()); // already known
    const direct::Addon *added = direct::find(QStringLiteral("dafin.llm.test-9b"));
    QVERIFY(added);
    QVERIFY(direct::resolveUrl(*added).toString().startsWith(QStringLiteral("https://huggingface.co/api/models/Qwen/Test-9B-GGUF/")));
    QVERIFY(!direct::find(QStringLiteral("dafin.llm.evil")));
}

void McpTest::localAiUpdatesStayInTheSizeClass()
{
    using dafin::assistant::LocalLlm;
    const QVariantMap current{{"id", "a4"}, {"tier", 3}, {"generation", 350}};
    const QVariantList rows{
        current,
        QVariantMap{{"id", "b4"}, {"tier", 3}, {"generation", 380}, {"fit", "good"}, {"installed", false}},
        QVariantMap{{"id", "c4"}, {"tier", 3}, {"generation", 400}, {"fit", "slow"}, {"installed", false}},
        QVariantMap{{"id", "big"}, {"tier", 5}, {"generation", 500}, {"fit", "good"}, {"installed", false}},
        QVariantMap{{"id", "old"}, {"tier", 3}, {"generation", 300}, {"fit", "good"}, {"installed", false}}};
    // The newest in the same size class that runs here; a bigger class is never offered.
    QCOMPARE(LocalLlm::findUpgrade(current, rows, {}).value("id").toString(), QStringLiteral("c4"));
    // Skipped versions are not offered again; the next newest is.
    QCOMPARE(LocalLlm::findUpgrade(current, rows, {QStringLiteral("c4")}).value("id").toString(), QStringLiteral("b4"));
    // Too big for this PC, or already installed: nothing to offer.
    const QVariantList none{current,
                            QVariantMap{{"id", "x"}, {"tier", 3}, {"generation", 400}, {"fit", "tooBig"}},
                            QVariantMap{{"id", "y"}, {"tier", 3}, {"generation", 401}, {"fit", "good"}, {"installed", true}}};
    QVERIFY(LocalLlm::findUpgrade(current, none, {}).isEmpty());
}

void McpTest::localAiSmallModelsGetTheShortKnowledge()
{
    using dafin::assistant::LocalLlm;
    QCOMPARE(LocalLlm::contextFor(4.0, false), 8192);
    QCOMPARE(LocalLlm::contextFor(8.0, false), 16384);
    QCOMPARE(LocalLlm::contextFor(16.0, false), 32768);
    QCOMPARE(LocalLlm::contextFor(8.0, true), 32768);
    // The short form ships with Dafin and points at the full knowledge.
    QFile lite(QStringLiteral(":/localai/taste-engine-lite.md"));
    QVERIFY(lite.open(QIODevice::ReadOnly));
    const QString text = QString::fromUtf8(lite.readAll());
    QVERIFY(text.contains(QStringLiteral("SKILL.md")));
    QVERIFY(text.size() < 4000); // a few hundred tokens, not thousands
}

void McpTest::modelCatalogParsesAndFilters()
{
    using namespace dafin::assistant;
    const QVariantList claude = parseModelList(Provider::Anthropic, R"({"data":[
        {"id":"claude-opus-5-5","display_name":"Claude Opus 5.5"},
        {"id":"claude-sonnet-5-5","display_name":"Claude Sonnet 5.5"},
        {"id":"claude-haiku-5-5","display_name":"Claude Haiku 5.5"}]})");
    QCOMPARE(claude.size(), 3);
    QCOMPARE(claude[0].toMap().value("label").toString(), QStringLiteral("Claude Opus 5.5"));
    QVERIFY(!claude[0].toMap().value("recommended").toBool());
    QVERIFY(claude[1].toMap().value("recommended").toBool());

    const QVariantList openai = parseModelList(Provider::OpenAiCompat, R"({"data":[
        {"id":"text-embedding-3-small","created":5},{"id":"gpt-old","created":1},
        {"id":"whisper-1","created":9},{"id":"gpt-new-mini","created":7},{"id":"tts-1","created":8},
        {"id":"nomic-embed-text","created":3}]})");
    QCOMPARE(openai.size(), 2);
    QCOMPARE(openai[0].toMap().value("value").toString(), QStringLiteral("gpt-new-mini")); // newest first
    QCOMPARE(openai[1].toMap().value("value").toString(), QStringLiteral("gpt-old"));

    QVERIFY(parseModelList(Provider::OpenAiCompat, "not json").isEmpty());
    QVERIFY(builtInModels(Provider::OpenAiCompat, true).isEmpty()); // a local server's own list only
    QVERIFY(!builtInModels(Provider::Anthropic, false).isEmpty());
}

void McpTest::modelCatalogKeepsCurrent()
{
    using namespace dafin::assistant;
    const QVariantList base = builtInModels(Provider::Anthropic, false);
    QCOMPARE(withCurrent(base, QStringLiteral("claude-sonnet-5-5")).size(), base.size());
    const QVariantList mine = withCurrent(base, QStringLiteral("my-own-model"));
    QCOMPARE(mine.size(), base.size() + 1);
    QCOMPARE(mine[0].toMap().value("value").toString(), QStringLiteral("my-own-model"));
    QCOMPARE(withCurrent(base, QString()).size(), base.size());
    QCOMPARE(codexModels()[0].toMap().value("value").toString(), QString());
}

void McpTest::assistantModelListNeedsConsent()
{
    AssistantRig rig(false);
    dafin::assistant::AssistantController &assistant = rig.assistant;
    assistant.setProvider(QStringLiteral("anthropic"));
    // No consent, no key: the built-in list, and nothing is asked of the network.
    assistant.refreshModels(true);
    QVERIFY(!assistant.modelsLoading());
    QVERIFY(!assistant.modelOptions().isEmpty());
    QCOMPARE(assistant.modelOptions()[0].toMap().value("value").toString(), assistant.model());
}

void McpTest::skillOpsReadTheKnowledgeFolder()
{
    // Catalog: both ops exist, are read-only and live in the project toolbox.
    for (const char *op : {"skill_list", "skill_read"}) {
        QCOMPARE(drift::mcp::toolboxForOp(QLatin1String(op)), QStringLiteral("project"));
        QVERIFY(drift::mcp::isReadOnlyOp(QLatin1String(op)));
    }

    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    auto write = [&](const QString &rel, const QByteArray &data) {
        const QString path = dir.filePath(rel);
        QVERIFY(QDir().mkpath(QFileInfo(path).absolutePath()));
        QFile f(path);
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write(data);
    };
    write(QStringLiteral("SKILL.md"), "# My skill\n");
    write(QStringLiteral("styles/tutorial.json"), "{\"name\":\"tutorial\"}");
    write(QStringLiteral("notes.txt"), "not listed");
    write(QStringLiteral("big.md"), QByteArray(30000, 'a'));

    // A folder with a SKILL.md is the root; the listing has .md/.json files only, sorted.
    QCOMPARE(drift::mcp::skillRootFor(dir.path()), dir.path());
    const QJsonObject list = drift::mcp::skillList(dir.path());
    QVERIFY(list.value(QStringLiteral("ok")).toBool());
    QCOMPARE(list.value(QStringLiteral("source")).toString(), QStringLiteral("user-folder"));
    QStringList paths;
    for (const QJsonValue &v : list.value(QStringLiteral("files")).toArray())
        paths << v.toObject().value(QStringLiteral("path")).toString();
    QCOMPARE(paths, (QStringList{QStringLiteral("SKILL.md"), QStringLiteral("big.md"), QStringLiteral("styles/tutorial.json")}));

    // No path reads SKILL.md.
    const QJsonObject entry = drift::mcp::skillRead(dir.path(), {});
    QVERIFY(entry.value(QStringLiteral("ok")).toBool());
    QCOMPARE(entry.value(QStringLiteral("text")).toString(), QStringLiteral("# My skill\n"));
    QVERIFY(!entry.value(QStringLiteral("truncated")).toBool());

    // A long file comes in pages that add up to the file.
    QJsonObject args{{QStringLiteral("path"), QStringLiteral("big.md")}};
    QString joined;
    int guard = 0;
    for (;;) {
        const QJsonObject page = drift::mcp::skillRead(dir.path(), args);
        QVERIFY(page.value(QStringLiteral("ok")).toBool());
        joined += page.value(QStringLiteral("text")).toString();
        if (!page.value(QStringLiteral("truncated")).toBool())
            break;
        args.insert(QStringLiteral("offset"), page.value(QStringLiteral("next_offset")).toInt());
        QVERIFY(++guard < 10);
    }
    QCOMPARE(joined.size(), 30000);

    // Paths that leave the skill, or are not .md/.json, are refused; a missing file is not_found.
    for (const char *bad : {"../etc/passwd.md", "/abs/SKILL.md", "C:/x.md", "a\\b.md", "notes.txt", "..", ""}) {
        if (QLatin1String(bad).isEmpty())
            continue; // empty means SKILL.md
        const QJsonObject r = drift::mcp::skillRead(dir.path(), {{QStringLiteral("path"), QLatin1String(bad)}});
        QVERIFY2(!r.value(QStringLiteral("ok")).toBool(), bad);
        QCOMPARE(r.value(QStringLiteral("error")).toString(), QStringLiteral("bad_args"));
    }
    QCOMPARE(drift::mcp::skillRead(dir.path(), {{QStringLiteral("path"), QStringLiteral("nope.md")}})
                 .value(QStringLiteral("error")).toString(), QStringLiteral("not_found"));

    // A folder without SKILL.md, or none at all, falls back to the built-in skill.
    QTemporaryDir empty;
    QVERIFY(empty.isValid());
    QCOMPARE(drift::mcp::skillRootFor(empty.path()), QStringLiteral(":/assistant-skill"));
    QCOMPARE(drift::mcp::skillRootFor(QString()), QStringLiteral(":/assistant-skill"));
}

// Taste Engine knowledge 0.9.3 is the skill built into Dafin: the two new directors, the native
// contract and all 22 creator-selected references are there, every file reads back whole through
// the 12000-character pages, the JSON parses, and the 400-file listing cap is not reached (a full
// listing must not be cut silently). Earlier knowledge (12 skills, Creator Style v6, styles) stays.
void McpTest::builtInSkillIsTasteEngine093()
{
    const QJsonObject list = drift::mcp::skillList(QString());
    QVERIFY(list.value(QStringLiteral("ok")).toBool());
    QCOMPARE(list.value(QStringLiteral("source")).toString(), QStringLiteral("built-in"));
    QHash<QString, qint64> bytes;
    for (const QJsonValue &v : list.value(QStringLiteral("files")).toArray())
        bytes.insert(v.toObject().value(QStringLiteral("path")).toString(),
                     static_cast<qint64>(v.toObject().value(QStringLiteral("bytes")).toDouble()));
    QVERIFY2(bytes.size() >= 106, qPrintable(QString::number(bytes.size())));
    QVERIFY2(bytes.size() < 400, "the built-in skill reached skill_list's 400-file cap");

    const QStringList required{
        QStringLiteral("SKILL.md"), QStringLiteral("NATIVE_CONTRACT.md"), QStringLiteral("RESEARCH_PROTOCOL_V1.md"),
        QStringLiteral("CHANGELOG_v0.9.3_INTEGRATION_R1.md"), QStringLiteral("graph/skill_graph.json"),
        QStringLiteral("skills/production-director/SKILL.md"), QStringLiteral("skills/acquisition-director/SKILL.md"),
        QStringLiteral("skills/production-director/templates/production-plan.json"),
        QStringLiteral("skills/acquisition-director/templates/acquisition-sheet.json"),
        QStringLiteral("skills/reference-director/references/creator-selected-index.json"),
        QStringLiteral("creator-style/SKILL_ROUTER_INDEX_V6.json"), QStringLiteral("creator-style/cards/core.json"),
        QStringLiteral("styles/tutorial.json"), QStringLiteral("styles/gaming.json")};
    for (const QString &r : required)
        QVERIFY2(bytes.contains(r), qPrintable(r));
    for (const char *skill : {"art-director", "creative-router", "editorial-director", "motion-director",
                              "reference-director", "sound-director", "story-structure", "taste-critic",
                              "typography-director", "viewer-experience-director", "youtube-retention",
                              "youtube-story-strategist"})
        QVERIFY2(bytes.contains(QStringLiteral("skills/%1/SKILL.md").arg(QLatin1String(skill))), skill);
    // Motion recipes R1: Remotion practice mapped to Dafin ops, and the MIT-licensed recipe pack with its notice.
    for (const char *path : {"skills/remotion-motion/SKILL.md",
                             "skills/remotion-motion/references/timing-and-easing.md",
                             "skills/remotion-motion/references/sequencing-captions-text.md",
                             "skills/remotion-motion/references/effects-audio-media.md",
                             "skills/remotion-motion/references/external-remotion-render.md",
                             "skills/motion-graphics-recipes/SKILL.md",
                             "skills/motion-graphics-recipes/THIRD_PARTY_NOTICES.md",
                             "skills/motion-graphics-recipes/references/effect-recipes.md",
                             "skills/motion-graphics-recipes/references/checks-and-delivery.md"})
        QVERIFY2(bytes.contains(QString::fromLatin1(path)), path);
    for (int ref = 1; ref <= 22; ++ref) {
        const QString id = QStringLiteral("REF%1").arg(ref, 3, 10, QLatin1Char('0'));
        bool found = false;
        for (auto it = bytes.cbegin(); it != bytes.cend() && !found; ++it)
            found = it.key().startsWith(QStringLiteral("skills/reference-director/references/") + id);
        QVERIFY2(found, qPrintable(id));
    }

    // Every file, page by page, adds up to its bytes; JSON files parse.
    for (auto it = bytes.cbegin(); it != bytes.cend(); ++it) {
        QJsonObject args{{QStringLiteral("path"), it.key()}};
        QString joined;
        for (int guard = 0;; ++guard) {
            QVERIFY(guard < 20);
            const QJsonObject page = drift::mcp::skillRead(QString(), args);
            QVERIFY2(page.value(QStringLiteral("ok")).toBool(), qPrintable(it.key()));
            QVERIFY(page.value(QStringLiteral("text")).toString().size() <= 12000);
            joined += page.value(QStringLiteral("text")).toString();
            if (!page.value(QStringLiteral("truncated")).toBool())
                break;
            args.insert(QStringLiteral("offset"), page.value(QStringLiteral("next_offset")).toInt());
        }
        QCOMPARE(static_cast<qint64>(joined.toUtf8().size()), it.value());
        if (it.key().endsWith(QLatin1String(".json"))) {
            QJsonParseError pe{};
            const QJsonDocument doc = QJsonDocument::fromJson(joined.toUtf8(), &pe);
            QVERIFY2(pe.error == QJsonParseError::NoError && !doc.isNull(),
                     qPrintable(it.key() + QStringLiteral(": ") + pe.errorString()));
        }
    }

    // Identity: still Dafin's baseline skill, now the 0.9.3 knowledge release, routing to both new directors.
    const QString entry = drift::mcp::skillRead(QString(), {}).value(QStringLiteral("text")).toString();
    QVERIFY(entry.contains(QStringLiteral("dafin-baseline-editing-skill")));
    QVERIFY(entry.contains(QStringLiteral("v0.9.3")));
    QVERIFY(entry.contains(QStringLiteral("production-director")));
    QVERIFY(entry.contains(QStringLiteral("acquisition-director")));
}

void McpTest::styleProfilesMergeWithinACategory()
{
    using namespace dafin::style;
    // Category names become safe file names and keep letters of any language.
    QCOMPARE(sanitizeCategory(QStringLiteral("  Wedding Day!  ")), QStringLiteral("wedding-day"));
    QCOMPARE(sanitizeCategory(QStringLiteral("../../etc")), QStringLiteral("etc"));
    QCOMPARE(sanitizeCategory(QStringLiteral("Nunt\u0103")), QStringLiteral("nunt\u0103"));
    QCOMPARE(sanitizeCategory(QString()), QStringLiteral("general"));
    QVERIFY(sanitizeCategory(QString(100, QLatin1Char('a'))).size() <= 40);

    // Action labels lose names, paths and numbers.
    QCOMPARE(normalizeActionLabel(QStringLiteral("Move clip 'beach holiday.mp4'")), QStringLiteral("move clip \u2026"));
    QCOMPARE(normalizeActionLabel(QStringLiteral("Import C:/Users/me/a.mp4")), QStringLiteral("import \u2026"));
    QCOMPARE(normalizeActionLabel(QStringLiteral("Set speed 1.5")), QStringLiteral("set speed #"));
    QCOMPARE(normalizeActionLabel(QString()), QStringLiteral("edit"));

    auto session = [](double minutes, int edits, int undos, double avgShot, const char *action) {
        return QJsonObject{{QStringLiteral("category"), QStringLiteral("tutorial")},
                           {QStringLiteral("minutes"), minutes},
                           {QStringLiteral("edits"), edits},
                           {QStringLiteral("undos"), undos},
                           {QStringLiteral("actions"), QJsonObject{{QLatin1String(action), edits}}},
                           {QStringLiteral("markers"), QJsonArray{QJsonObject{}}},
                           {QStringLiteral("timeline"), QJsonObject{{QStringLiteral("shotCount"), 10},
                                                                    {QStringLiteral("avgShotSec"), avgShot}}}};
    };
    QJsonObject p = mergeSession({}, session(10, 20, 5, 4.0, "cut"));
    QCOMPARE(p.value(QStringLiteral("sessions")).toInt(), 1);
    p = mergeSession(p, session(30, 60, 15, 8.0, "cut"));
    QCOMPARE(p.value(QStringLiteral("sessions")).toInt(), 2);
    QCOMPARE(p.value(QStringLiteral("minutes")).toDouble(), 40.0);
    QCOMPARE(p.value(QStringLiteral("timeline")).toObject().value(QStringLiteral("avgShotSec")).toDouble(), 6.0);
    QCOMPARE(p.value(QStringLiteral("actions")).toObject().value(QStringLiteral("cut")).toInt(), 80);
    QCOMPARE(p.value(QStringLiteral("markers")).toInt(), 2);
    QCOMPARE(p.value(QStringLiteral("behaviour")).toObject().value(QStringLiteral("editsPerMinute")).toDouble(), 2.0);

    // Two profiles merge by their session counts; merging with nothing returns the other as it is.
    const QJsonObject merged = mergeProfiles(p, p);
    QCOMPARE(merged.value(QStringLiteral("sessions")).toInt(), 4);
    QCOMPARE(merged.value(QStringLiteral("timeline")).toObject().value(QStringLiteral("avgShotSec")).toDouble(), 6.0);
    QCOMPARE(mergeProfiles({}, p), p);

    const QString text = toMarkdown(p);
    QVERIFY(text.contains(QStringLiteral("Editing style: tutorial")));
    QVERIFY(text.contains(QStringLiteral("average shot length: 6.0 s")));
    QVERIFY(text.contains(QStringLiteral("cut: 80")));
}

void McpTest::styleStoreSavesExportsImportsAndDeletes()
{
    using namespace dafin::style;
    // The list order the user arranged: named styles first, new ones after, gone ones skipped.
    QCOMPARE(orderStyles({QStringLiteral("a"), QStringLiteral("b"), QStringLiteral("c")},
                         {QStringLiteral("c"), QStringLiteral("gone"), QStringLiteral("a")}),
             (QStringList{QStringLiteral("c"), QStringLiteral("a"), QStringLiteral("b")}));

    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString folder = dir.filePath(QStringLiteral("Dafin Style"));
    StyleStore store(folder);
    QVERIFY(!store.hasProfiles());

    const QJsonObject s{{QStringLiteral("minutes"), 5.0}, {QStringLiteral("edits"), 10}, {QStringLiteral("undos"), 0},
                        {QStringLiteral("actions"), QJsonObject{{QStringLiteral("cut"), 10}}},
                        {QStringLiteral("timeline"), QJsonObject{{QStringLiteral("shotCount"), 3}, {QStringLiteral("avgShotSec"), 2.0}}}};
    QString err;
    QVERIFY2(store.saveSession(QStringLiteral("Tutorial"), s, &err), qPrintable(err));
    QVERIFY2(store.saveSession(QStringLiteral("wedding"), s, &err), qPrintable(err));
    QCOMPARE(store.categories(), (QStringList{QStringLiteral("tutorial"), QStringLiteral("wedding")}));
    QCOMPARE(store.profile(QStringLiteral("tutorial")).value(QStringLiteral("sessions")).toInt(), 1);
    QCOMPARE(store.sessions(QStringLiteral("tutorial")).size(), 1);

    // Export: all, then one category; an empty store cannot export.
    const QString all = dir.filePath(QStringLiteral("all.dafinstyle"));
    QVERIFY2(store.exportTo(all, true, {}, &err), qPrintable(err));
    const QString one = dir.filePath(QStringLiteral("one.dafinstyle"));
    QVERIFY2(store.exportTo(one, false, {QStringLiteral("wedding")}, &err), qPrintable(err));
    QFile oneFile(one);
    QVERIFY(oneFile.open(QIODevice::ReadOnly));
    const QJsonObject oneDoc = QJsonDocument::fromJson(oneFile.readAll()).object();
    QCOMPARE(oneDoc.value(QStringLiteral("categories")).toObject().keys(), QStringList{QStringLiteral("wedding")});
    QVERIFY(!oneDoc.value(QStringLiteral("categories")).toObject().value(QStringLiteral("wedding")).toObject().contains(QStringLiteral("sessions")));

    // A file that is not a style file, or comes from a newer Dafin, is refused.
    QFile bad(dir.filePath(QStringLiteral("bad.dafinstyle")));
    QVERIFY(bad.open(QIODevice::WriteOnly));
    bad.write("{\"format\":\"other\"}");
    bad.close();
    QCOMPARE(store.importFrom(bad.fileName(), false, &err), -1);
    QFile newer(dir.filePath(QStringLiteral("newer.dafinstyle")));
    QVERIFY(newer.open(QIODevice::WriteOnly));
    newer.write("{\"format\":\"dafin-style\",\"version\":99,\"categories\":{}}");
    newer.close();
    QCOMPARE(store.importFrom(newer.fileName(), false, &err), -1);

    // New computer: import into an empty folder, then import again in merge mode adds sessions.
    StyleStore fresh(dir.filePath(QStringLiteral("Other PC")));
    QCOMPARE(fresh.importFrom(all, false, &err), 2);
    QCOMPARE(fresh.profile(QStringLiteral("tutorial")).value(QStringLiteral("sessions")).toInt(), 1);
    QCOMPARE(fresh.importFrom(all, false, &err), 2);
    QCOMPARE(fresh.profile(QStringLiteral("tutorial")).value(QStringLiteral("sessions")).toInt(), 2);
    QCOMPARE(fresh.importFrom(all, true, &err), 2); // replace puts it back to the file's own count
    QCOMPARE(fresh.profile(QStringLiteral("tutorial")).value(QStringLiteral("sessions")).toInt(), 1);

    // Delete removes only profiles/ and sessions/: a file the user keeps there survives.
    QFile keep(QDir(folder).filePath(QStringLiteral("my-notes.txt")));
    QVERIFY(keep.open(QIODevice::WriteOnly));
    keep.write("keep");
    keep.close();
    QVERIFY(store.deleteAll(&err));
    QVERIFY(!store.hasProfiles());
    QVERIFY(QFileInfo::exists(keep.fileName()));
    QVERIFY(!store.exportTo(dir.filePath(QStringLiteral("none.dafinstyle")), false, {}, &err));
}

void McpTest::styleOpsReadTheStyleFolder()
{
    using namespace dafin::style;
    // The ops read the folder saved in the settings. Use settings of the test's own, point the folder
    // at a temporary one, and put everything back.
    const QString org = QCoreApplication::organizationName();
    const QString app = QCoreApplication::applicationName();
    QCoreApplication::setOrganizationName(QStringLiteral("DafinStyleTest"));
    QCoreApplication::setApplicationName(QStringLiteral("DafinStyleTest"));
    const auto restoreNames = qScopeGuard([&] {
        QCoreApplication::setOrganizationName(org);
        QCoreApplication::setApplicationName(app);
    });
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    QSettings settings;
    const QVariant previous = settings.value(QStringLiteral("style/folder"));
    settings.setValue(QStringLiteral("style/folder"), dir.path());
    const auto restore = qScopeGuard([&] {
        if (previous.isValid())
            settings.setValue(QStringLiteral("style/folder"), previous);
        else
            settings.remove(QStringLiteral("style/folder"));
    });

    for (const char *op : {"style_list", "style_read"}) {
        QCOMPARE(drift::mcp::toolboxForOp(QLatin1String(op)), QStringLiteral("project"));
        QVERIFY(drift::mcp::isReadOnlyOp(QLatin1String(op)));
    }
    QCOMPARE(drift::mcp::styleRead({}).value(QStringLiteral("error")).toString(), QStringLiteral("not_found"));
    QVERIFY(drift::mcp::styleList().value(QStringLiteral("categories")).toArray().isEmpty());

    StyleStore store(dir.path());
    const QJsonObject s{{QStringLiteral("minutes"), 5.0}, {QStringLiteral("edits"), 10}, {QStringLiteral("undos"), 0},
                        {QStringLiteral("actions"), QJsonObject{{QStringLiteral("cut"), 10}}},
                        {QStringLiteral("timeline"), QJsonObject{{QStringLiteral("shotCount"), 3}, {QStringLiteral("avgShotSec"), 2.0}}}};
    QVERIFY(store.saveSession(QStringLiteral("tutorial"), s));
    QCOMPARE(drift::mcp::styleList().value(QStringLiteral("categories")).toArray().size(), 1);
    // One category: no name needed. Text by default, numbers with format json.
    const QJsonObject text = drift::mcp::styleRead({});
    QVERIFY(text.value(QStringLiteral("ok")).toBool());
    QVERIFY(text.value(QStringLiteral("text")).toString().contains(QStringLiteral("Editing style: tutorial")));
    const QJsonObject json = drift::mcp::styleRead({{QStringLiteral("format"), QStringLiteral("json")}});
    QCOMPARE(json.value(QStringLiteral("profile")).toObject().value(QStringLiteral("sessions")).toInt(), 1);
    // Two categories: a name is needed, and an unknown one is not_found.
    QVERIFY(store.saveSession(QStringLiteral("wedding"), s));
    QCOMPARE(drift::mcp::styleRead({}).value(QStringLiteral("error")).toString(), QStringLiteral("bad_args"));
    QCOMPARE(drift::mcp::styleRead({{QStringLiteral("category"), QStringLiteral("amv")}}).value(QStringLiteral("error")).toString(),
             QStringLiteral("not_found"));

    // Removing one style deletes its profile and sessions and leaves the other alone.
    QVERIFY(store.deleteCategory(QStringLiteral("wedding")));
    QVERIFY(store.profile(QStringLiteral("wedding")).isEmpty());
    QVERIFY(store.sessions(QStringLiteral("wedding")).isEmpty());
    QCOMPARE(store.categories(), QStringList{QStringLiteral("tutorial")});
    QCOMPARE(store.profile(QStringLiteral("tutorial")).value(QStringLiteral("sessions")).toInt(), 1);
    // Nothing there to delete is not an error.
    QVERIFY(store.deleteCategory(QStringLiteral("never-existed")));
}


// ---------------------------------------------------------------------------------------------
// Dafin: apply $ref / atomic, history_diff, edit_report, verify_export, failure log.

namespace {

QJsonObject op(const QString &tool, const QJsonObject &args)
{
    return {{QStringLiteral("tool"), tool}, {QStringLiteral("args"), args}};
}

QJsonObject ref(const QString &path)
{
    return {{QStringLiteral("$ref"), path}};
}

int textClipCount(const AppController &state)
{
    int n = 0;
    for (const drift::Track &t : state.project()->tracks())
        for (const drift::Clip &c : t.clips)
            n += c.type == drift::ClipType::Text;
    return n;
}

QStringList checksOf(const QJsonObject &report)
{
    QStringList checks;
    for (const QJsonValue &v : report.value(QStringLiteral("findings")).toArray())
        checks.append(v.toObject().value(QStringLiteral("check")).toString());
    return checks;
}

drift::Clip makeClip(const QString &id, drift::ClipType type, const QString &asset, double start, double dur,
                     double srcIn = 0.0)
{
    drift::Clip c;
    c.id = id;
    c.type = type;
    c.assetId = asset;
    c.timelineStart = drift::secondsToUs(start);
    c.timelineDuration = drift::secondsToUs(dur);
    c.srcIn = drift::secondsToUs(srcIn);
    c.srcOut = drift::secondsToUs(srcIn + dur);
    return c;
}

// A 16-bit stereo PCM WAV of a sine at `amplitude` (0..1).
bool writeSineWav(const QString &path, double seconds, double amplitude)
{
    const int rate = 48000;
    const int frames = static_cast<int>(seconds * rate);
    QByteArray pcm;
    pcm.resize(frames * 4);
    qint16 *out = reinterpret_cast<qint16 *>(pcm.data());
    for (int i = 0; i < frames; ++i) {
        const qint16 v = static_cast<qint16>(std::lround(amplitude * 32767.0 * std::sin(2.0 * M_PI * 997.0 * i / rate)));
        out[2 * i] = v;
        out[2 * i + 1] = v;
    }
    QFile f(path);
    if (!f.open(QIODevice::WriteOnly))
        return false;
    auto u32 = [&](quint32 v) { f.write(reinterpret_cast<const char *>(&v), 4); };
    auto u16 = [&](quint16 v) { f.write(reinterpret_cast<const char *>(&v), 2); };
    f.write("RIFF");
    u32(36 + pcm.size());
    f.write("WAVEfmt ");
    u32(16);
    u16(1);
    u16(2);
    u32(rate);
    u32(rate * 4);
    u16(4);
    u16(16);
    f.write("data");
    u32(pcm.size());
    f.write(pcm);
    return true;
}

} // namespace

void McpTest::applyRefsReachEarlierResults()
{
    AssetLibrary library;
    AppController state(&library);
    drift::mcp::McpDispatcher dispatcher(&state);

    // The clip add_text makes is styled in the same batch through its id.
    const QJsonObject batch = dispatcher.apply(
        {{QStringLiteral("ops"),
          QJsonArray{op(QStringLiteral("add_text"), {{QStringLiteral("text"), QStringLiteral("Hi")}, {QStringLiteral("at"), 0.0}}),
                     op(QStringLiteral("set_duration"), {{QStringLiteral("clip"), ref(QStringLiteral("0.id"))},
                                                         {QStringLiteral("duration"), 2.5}})}}});
    QVERIFY2(batch.value(QStringLiteral("ok")).toBool(), qPrintable(QJsonDocument(batch).toJson(QJsonDocument::Compact)));
    const QJsonArray done = batch.value(QStringLiteral("done")).toArray();
    const QString id = done.at(0).toObject().value(QStringLiteral("result")).toObject().value(QStringLiteral("id")).toString();
    QCOMPARE(done.at(1).toObject().value(QStringLiteral("result")).toObject().value(QStringLiteral("id")).toString(), id);
    QCOMPARE(done.at(1).toObject().value(QStringLiteral("result")).toObject().value(QStringLiteral("dur")).toDouble(), 2.5);
    // One undo step for the whole batch, as before.
    QCOMPARE(dispatcher.applyOne(QStringLiteral("list_history"), {}).value(QStringLiteral("current")).toInt(), 1);

    // A path that is not there stops the batch with a reason that names what the result holds.
    const QJsonObject bad = dispatcher.apply(
        {{QStringLiteral("ops"),
          QJsonArray{op(QStringLiteral("add_text"), {{QStringLiteral("text"), QStringLiteral("B")}, {QStringLiteral("at"), 3.0}}),
                     op(QStringLiteral("set_duration"), {{QStringLiteral("clip"), ref(QStringLiteral("0.clip_id"))},
                                                         {QStringLiteral("duration"), 1.0}})}}});
    QCOMPARE(bad.value(QStringLiteral("ok")).toBool(), false);
    QCOMPARE(bad.value(QStringLiteral("stopped")).toInt(), 1);
    const QJsonObject failed = bad.value(QStringLiteral("failed")).toObject();
    QCOMPARE(failed.value(QStringLiteral("error")).toString(), QStringLiteral("bad_args"));
    QVERIFY2(failed.value(QStringLiteral("detail")).toString().contains(QStringLiteral("keys:")),
             qPrintable(failed.value(QStringLiteral("detail")).toString()));
    // Forward references and references to the op itself are refused.
    const QJsonObject forward = dispatcher.apply(
        {{QStringLiteral("ops"),
          QJsonArray{op(QStringLiteral("set_duration"), {{QStringLiteral("clip"), ref(QStringLiteral("0.id"))},
                                                         {QStringLiteral("duration"), 1.0}})}}});
    QCOMPARE(forward.value(QStringLiteral("ok")).toBool(), false);
    QVERIFY(forward.value(QStringLiteral("failed")).toObject().value(QStringLiteral("detail")).toString()
                .contains(QStringLiteral("has not run yet")));

    // The resolver walks arrays by index and leaves ordinary values alone.
    QString error;
    const QJsonArray results{QJsonObject{{QStringLiteral("tool"), QStringLiteral("import_media")},
                                         {QStringLiteral("result"),
                                          QJsonObject{{QStringLiteral("assets"),
                                                       QJsonArray{QJsonObject{{QStringLiteral("id"), QStringLiteral("a1")}}}}}}}};
    const QJsonValue resolved = drift::mcp::resolveBatchRefs(
        QJsonObject{{QStringLiteral("asset"), ref(QStringLiteral("0.assets.0.id"))}, {QStringLiteral("text"), QStringLiteral("$5.99")}},
        results, 1, &error);
    QVERIFY2(error.isEmpty(), qPrintable(error));
    QCOMPARE(resolved.toObject().value(QStringLiteral("asset")).toString(), QStringLiteral("a1"));
    QCOMPARE(resolved.toObject().value(QStringLiteral("text")).toString(), QStringLiteral("$5.99"));
}

void McpTest::applyAtomicRollsBackAndRefusesUndoExemptOps()
{
    AssetLibrary library;
    AppController state(&library);
    drift::mcp::McpDispatcher dispatcher(&state);
    QCOMPARE(textClipCount(state), 0);

    const QJsonObject batch = dispatcher.apply(
        {{QStringLiteral("atomic"), true},
         {QStringLiteral("ops"),
          QJsonArray{op(QStringLiteral("add_text"), {{QStringLiteral("text"), QStringLiteral("A")}, {QStringLiteral("at"), 0.0}}),
                     op(QStringLiteral("add_text"), {{QStringLiteral("text"), QStringLiteral("B")}, {QStringLiteral("at"), 2.0}}),
                     op(QStringLiteral("not_real"), {})}}});
    QCOMPARE(batch.value(QStringLiteral("ok")).toBool(), false);
    QCOMPARE(batch.value(QStringLiteral("stopped")).toInt(), 2);
    QVERIFY(batch.value(QStringLiteral("rolled_back")).toBool());
    QCOMPARE(textClipCount(state), 0);

    // Without atomic the two clips stay, as before.
    const QJsonObject loose = dispatcher.apply(
        {{QStringLiteral("ops"),
          QJsonArray{op(QStringLiteral("add_text"), {{QStringLiteral("text"), QStringLiteral("A")}, {QStringLiteral("at"), 0.0}}),
                     op(QStringLiteral("not_real"), {})}}});
    QCOMPARE(loose.value(QStringLiteral("ok")).toBool(), false);
    QVERIFY(!loose.contains(QStringLiteral("rolled_back")));
    QCOMPARE(textClipCount(state), 1);

    // An op undo cannot take back is refused before anything runs.
    const QJsonObject refused = dispatcher.apply(
        {{QStringLiteral("atomic"), true},
         {QStringLiteral("ops"),
          QJsonArray{op(QStringLiteral("add_text"), {{QStringLiteral("text"), QStringLiteral("C")}, {QStringLiteral("at"), 4.0}}),
                     op(QStringLiteral("import_media"), {{QStringLiteral("paths"), QJsonArray{QStringLiteral("/nope.mp4")}}})}}});
    QCOMPARE(refused.value(QStringLiteral("error")).toString(), QStringLiteral("bad_args"));
    QVERIFY(refused.value(QStringLiteral("detail")).toString().contains(QStringLiteral("import_media")));
    QCOMPARE(textClipCount(state), 1);
}

void McpTest::historyDiffShowsTheLastEdit()
{
    AssetLibrary library;
    AppController state(&library);
    drift::mcp::McpDispatcher dispatcher(&state);
    const QJsonObject added = dispatcher.applyOne(QStringLiteral("add_text"),
                                                  {{QStringLiteral("text"), QStringLiteral("Title")}, {QStringLiteral("at"), 1.0}});
    QVERIFY(added.value(QStringLiteral("ok")).toBool());
    const QString id = added.value(QStringLiteral("id")).toString();
    QVERIFY(dispatcher.applyOne(QStringLiteral("set_duration"),
                                {{QStringLiteral("clip"), id}, {QStringLiteral("duration"), 4.0}})
                .value(QStringLiteral("ok")).toBool());

    // Bare call: the last step only, the duration change.
    const QJsonObject last = dispatcher.applyOne(QStringLiteral("history_diff"), {});
    QVERIFY2(last.value(QStringLiteral("ok")).toBool(), qPrintable(QJsonDocument(last).toJson(QJsonDocument::Compact)));
    const QJsonObject clips = last.value(QStringLiteral("clips")).toObject();
    QCOMPARE(clips.value(QStringLiteral("n_added")).toInt(), 0);
    QCOMPARE(clips.value(QStringLiteral("n_changed")).toInt(), 1);
    const QJsonObject row = clips.value(QStringLiteral("changed")).toArray().at(0).toObject();
    QCOMPARE(row.value(QStringLiteral("id")).toString(), id);
    const QJsonArray duration = row.value(QStringLiteral("fields")).toObject().value(QStringLiteral("timelineDuration")).toArray();
    QCOMPARE(duration.size(), 2);
    QCOMPARE(duration.at(1).toDouble(), 4.0);

    // From Origin: the clip is new.
    const QJsonObject all = dispatcher.applyOne(QStringLiteral("history_diff"), {{QStringLiteral("from"), 0}});
    QCOMPARE(all.value(QStringLiteral("clips")).toObject().value(QStringLiteral("n_added")).toInt(), 1);
    QCOMPARE(all.value(QStringLiteral("from")).toObject().value(QStringLiteral("label")).toString(), QStringLiteral("Origin"));
    // Nothing between a version and itself.
    QVERIFY(dispatcher.applyOne(QStringLiteral("history_diff"), {{QStringLiteral("from"), 2}, {QStringLiteral("to"), 2}})
                .value(QStringLiteral("same")).toBool());
    QCOMPARE(dispatcher.applyOne(QStringLiteral("history_diff"), {{QStringLiteral("from"), 9}})
                 .value(QStringLiteral("error")).toString(),
             QStringLiteral("bad_args"));
}

void McpTest::editReportFindsAmateurTells()
{
    using drift::ClipType;
    drift::Project p;
    p.setResolution(1080, 1920);
    p.setFps(30);
    drift::Track overlay;
    overlay.type = drift::TrackType::Video;
    overlay.id = QStringLiteral("t-over");
    drift::Track text;
    text.type = drift::TrackType::Text;
    text.id = QStringLiteral("t-text");
    drift::Track base;
    base.type = drift::TrackType::Video;
    base.id = QStringLiteral("t-base");
    drift::Track music;
    music.type = drift::TrackType::Audio;
    music.id = QStringLiteral("t-audio");

    const double frame = 1.0 / 30.0;
    base.clips.append(makeClip(QStringLiteral("A"), ClipType::Video, QStringLiteral("a"), 0.0, 5.0));
    base.clips.append(makeClip(QStringLiteral("B"), ClipType::Video, QStringLiteral("b"), 5.05, 4.95)); // 1.5-frame gap
    base.clips.append(makeClip(QStringLiteral("C"), ClipType::Video, QStringLiteral("c"), 10.0, frame)); // flash frame
    base.clips.append(makeClip(QStringLiteral("D"), ClipType::Video, QStringLiteral("d"), 10.0 + frame, 5.0 - frame));
    overlay.clips.append(makeClip(QStringLiteral("I"), ClipType::Image, QStringLiteral("i"), 2.0, 2.0));
    drift::Clip caption = makeClip(QStringLiteral("T"), ClipType::Text, QString(), 6.0, 0.5);
    caption.textContent = QStringLiteral("This caption holds far too many characters for its time");
    caption.transformX.setKeyframe(0, 100.0);
    caption.transformY.setKeyframe(0, 1750.0);
    caption.transformW.setKeyframe(0, 880.0);
    caption.transformH.setKeyframe(0, 120.0);
    text.clips.append(caption);
    // A split that keeps the source running is not an audio cut.
    music.clips.append(makeClip(QStringLiteral("M1"), ClipType::Audio, QStringLiteral("m"), 0.0, 3.0, 0.0));
    music.clips.append(makeClip(QStringLiteral("M2"), ClipType::Audio, QStringLiteral("m"), 3.0, 3.0, 3.0));
    p.tracks() = {overlay, text, base, music};

    drift::mcp::EditReportOptions options;
    options.platform = QStringLiteral("shorts");
    const QJsonObject report = drift::mcp::editReport(p, options);
    QVERIFY(report.value(QStringLiteral("ok")).toBool());
    const QString dump = QString::fromUtf8(QJsonDocument(report).toJson(QJsonDocument::Compact));
    QCOMPARE(report.value(QStringLiteral("verdict")).toString(), QStringLiteral("fail"));
    const QJsonObject shots = report.value(QStringLiteral("shots")).toObject();
    QCOMPARE(shots.value(QStringLiteral("track")).toInt(), 2);
    QCOMPARE(shots.value(QStringLiteral("n")).toInt(), 4);
    QCOMPARE(shots.value(QStringLiteral("cuts")).toInt(), 2); // B|C and C|D; A and B do not meet
    QCOMPARE(report.value(QStringLiteral("hard_audio_cuts")).toInt(), 2);
    const QJsonObject inserts = report.value(QStringLiteral("inserts")).toObject();
    QCOMPARE(inserts.value(QStringLiteral("n")).toInt(), 1);
    QCOMPARE(inserts.value(QStringLiteral("full_frame")).toInt(), 1);
    QVERIFY2(qAbs(inserts.value(QStringLiteral("base_visible")).toDouble() - (14.95 - 2.0) / 15.0) < 0.002, qPrintable(dump));
    const QStringList checks = checksOf(report);
    for (const char *c : {"flash_frame", "empty_frame", "hard_audio_cut", "caption_speed", "caption_length", "safe_area"})
        QVERIFY2(checks.contains(QLatin1String(c)), qPrintable(QStringLiteral("%1 missing: %2").arg(QLatin1String(c), dump)));
    // Fails come first.
    QCOMPARE(report.value(QStringLiteral("findings")).toArray().at(0).toObject().value(QStringLiteral("severity")).toString(),
             QStringLiteral("fail"));
    QCOMPARE(report.value(QStringLiteral("empty")).toArray().size(), 1);

    // A clean timeline passes.
    drift::Project clean;
    clean.setResolution(1920, 1080);
    clean.setFps(25);
    drift::Track one;
    one.type = drift::TrackType::Video;
    drift::Clip a = makeClip(QStringLiteral("A"), ClipType::Video, QStringLiteral("a"), 0.0, 4.0);
    drift::Clip b = makeClip(QStringLiteral("B"), ClipType::Video, QStringLiteral("b"), 4.0, 4.0);
    a.audioFadeOutUs = 20000;
    b.audioFadeInUs = 20000;
    one.clips = {a, b};
    clean.tracks() = {one};
    const QJsonObject ok = drift::mcp::editReport(clean, {});
    QCOMPARE(ok.value(QStringLiteral("verdict")).toString(), QStringLiteral("pass"));
    QCOMPARE(ok.value(QStringLiteral("shots")).toObject().value(QStringLiteral("cuts_per_min")).toDouble(), 7.5);
    QCOMPARE(ok.value(QStringLiteral("inserts")).toObject().value(QStringLiteral("base_visible")).toDouble(), 1.0);

    // The same source picked up later at the same framing is a jump cut (a note, not a fault);
    // a split that keeps the source running is not.
    drift::Project jumpy;
    jumpy.setResolution(1920, 1080);
    jumpy.setFps(25);
    drift::Track lane;
    lane.type = drift::TrackType::Video;
    drift::Clip j1 = makeClip(QStringLiteral("J1"), ClipType::Video, QStringLiteral("x"), 0.0, 2.0, 0.0);
    drift::Clip j2 = makeClip(QStringLiteral("J2"), ClipType::Video, QStringLiteral("x"), 2.0, 2.0, 5.0);
    drift::Clip j3 = makeClip(QStringLiteral("J3"), ClipType::Video, QStringLiteral("x"), 4.0, 2.0, 7.0);
    j1.audioFadeOutUs = j2.audioFadeInUs = 20000;
    lane.clips = {j1, j2, j3};
    jumpy.tracks() = {lane};
    const QJsonObject jr = drift::mcp::editReport(jumpy, {});
    QCOMPARE(jr.value(QStringLiteral("shots")).toObject().value(QStringLiteral("jump_cuts")).toInt(), 1);
    QCOMPARE(jr.value(QStringLiteral("shots")).toObject().value(QStringLiteral("jump_cuts_same_framing")).toInt(), 1);
    QVERIFY(checksOf(jr).contains(QStringLiteral("jump_cut")));
    QCOMPARE(jr.value(QStringLiteral("verdict")).toString(), QStringLiteral("pass"));
}

void McpTest::editReportOpMeasuresTheMix()
{
    AssetLibrary library;
    AppController state(&library);
    drift::mcp::McpDispatcher dispatcher(&state);
    QVERIFY(dispatcher.applyOne(QStringLiteral("add_text"),
                                {{QStringLiteral("text"), QStringLiteral("Short")}, {QStringLiteral("at"), 0.0}})
                .value(QStringLiteral("ok")).toBool());
    const QJsonObject report = dispatcher.applyOne(QStringLiteral("edit_report"), {{QStringLiteral("limit"), 5}});
    QVERIFY2(report.value(QStringLiteral("ok")).toBool(), qPrintable(QJsonDocument(report).toJson(QJsonDocument::Compact)));
    QVERIFY(report.contains(QStringLiteral("audio")));
    QVERIFY(report.value(QStringLiteral("findings")).toArray().size() <= 5);
    QCOMPARE(report.value(QStringLiteral("captions")).toObject().value(QStringLiteral("n")).toInt(), 1);
    QCOMPARE(dispatcher.applyOne(QStringLiteral("edit_report"), {{QStringLiteral("platform"), QStringLiteral("myspace")}})
                 .value(QStringLiteral("error")).toString(),
             QStringLiteral("bad_args"));
}

void McpTest::exportReportHoldsAFileToItsPlatform()
{
    MediaInfo info;
    info.ok = true;
    info.path = QStringLiteral("/tmp/out.mp4");
    info.durationUs = drift::secondsToUs(30.0);
    StreamInfo v;
    v.type = StreamInfo::Type::Video;
    v.codecName = QStringLiteral("h264");
    v.width = 1920;
    v.height = 1080;
    v.fps = 30.0;
    v.bitDepth = 8;
    StreamInfo a;
    a.type = StreamInfo::Type::Audio;
    a.codecName = QStringLiteral("aac");
    a.sampleRate = 48000;
    a.channels = 2;
    info.streams = {v, a};
    drift::LoudnessReport loud;
    loud.ok = true;
    loud.hasIntegrated = true;
    loud.integratedLufs = -20.0;
    loud.hasTruePeak = true;
    loud.truePeakDb = -0.2;

    const QJsonObject shorts = drift::mcp::exportReport(info, 10 << 20, &loud, drift::mcp::platformSpec(QStringLiteral("shorts")),
                                                        30.0, 30.0);
    QCOMPARE(shorts.value(QStringLiteral("verdict")).toString(), QStringLiteral("fail"));
    const QStringList checks = checksOf(shorts);
    QVERIFY(checks.contains(QStringLiteral("aspect")));
    QVERIFY(checks.contains(QStringLiteral("true_peak")));
    QVERIFY(checks.contains(QStringLiteral("loudness")));

    loud.integratedLufs = -14.5;
    loud.truePeakDb = -1.5;
    const QJsonObject youtube = drift::mcp::exportReport(info, 10 << 20, &loud, drift::mcp::platformSpec(QStringLiteral("youtube")),
                                                         30.0, 30.0);
    QCOMPARE(youtube.value(QStringLiteral("verdict")).toString(), QStringLiteral("pass"));
    // A different project rate is worth a warning.
    const QJsonObject rate = drift::mcp::exportReport(info, 10 << 20, &loud, drift::mcp::platformSpec(QStringLiteral("youtube")),
                                                      30.0, 25.0);
    QVERIFY(checksOf(rate).contains(QStringLiteral("frame_rate")));
}

void McpTest::verifyExportMeasuresAFileOnDisk()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString wav = dir.filePath(QStringLiteral("tone.wav"));
    QVERIFY(writeSineWav(wav, 4.0, 0.1)); // -20 dBFS peak

    const drift::LoudnessReport direct = drift::analyzeFileLoudness(wav);
    QVERIFY(direct.ok);
    QVERIFY2(qAbs(direct.durationSeconds - 4.0) < 0.05, qPrintable(QString::number(direct.durationSeconds)));
    QVERIFY2(direct.truePeakDb > -20.6 && direct.truePeakDb < -19.4, qPrintable(QString::number(direct.truePeakDb)));
    QVERIFY(direct.hasIntegrated);

    AssetLibrary library;
    AppController state(&library);
    drift::mcp::McpDispatcher dispatcher(&state);
    const QJsonObject report = dispatcher.applyOne(QStringLiteral("verify_export"),
                                                   {{QStringLiteral("path"), wav}, {QStringLiteral("platform"), QStringLiteral("podcast")}});
    QVERIFY2(report.value(QStringLiteral("ok")).toBool(), qPrintable(QJsonDocument(report).toJson(QJsonDocument::Compact)));
    const QJsonObject audio = report.value(QStringLiteral("audio")).toObject();
    QCOMPARE(audio.value(QStringLiteral("channels")).toInt(), 2);
    QVERIFY(qAbs(audio.value(QStringLiteral("true_peak_db")).toDouble() - direct.truePeakDb) < 0.01);
    // Far under podcast loudness: a warning, and no complaint about missing video for audio.
    const QStringList checks = checksOf(report);
    QVERIFY(checks.contains(QStringLiteral("loudness")));
    QVERIFY(!checks.contains(QStringLiteral("no_video")));
    QCOMPARE(dispatcher.applyOne(QStringLiteral("verify_export"), {{QStringLiteral("path"), dir.filePath(QStringLiteral("none.mp4"))}})
                 .value(QStringLiteral("error")).toString(),
             QStringLiteral("not_found"));
}

void McpTest::declickCutsFadesEveryHardCut()
{
    AssetLibrary library;
    AppController state(&library);
    drift::mcp::McpDispatcher dispatcher(&state);
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString a = dir.filePath(QStringLiteral("a.wav"));
    const QString b = dir.filePath(QStringLiteral("b.wav"));
    QVERIFY(writeSineWav(a, 3.0, 0.2));
    QVERIFY(writeSineWav(b, 3.0, 0.2));
    const QJsonObject imported = dispatcher.applyOne(QStringLiteral("import_media"), {{QStringLiteral("paths"), QJsonArray{a, b}}});
    QVERIFY2(imported.value(QStringLiteral("ok")).toBool(), qPrintable(QJsonDocument(imported).toJson(QJsonDocument::Compact)));
    const QJsonArray assets = imported.value(QStringLiteral("assets")).toArray();
    QCOMPARE(assets.size(), 2);
    const QJsonObject placed = dispatcher.apply(
        {{QStringLiteral("ops"),
          QJsonArray{op(QStringLiteral("place_clip"), {{QStringLiteral("asset"), assets.at(0).toObject().value(QStringLiteral("id"))},
                                                       {QStringLiteral("at"), 0.0}}),
                     op(QStringLiteral("place_clip"), {{QStringLiteral("asset"), assets.at(1).toObject().value(QStringLiteral("id"))},
                                                       {QStringLiteral("at"), 3.0},
                                                       {QStringLiteral("track"), ref(QStringLiteral("0.track"))}})}}});
    QVERIFY2(placed.value(QStringLiteral("ok")).toBool(), qPrintable(QJsonDocument(placed).toJson(QJsonDocument::Compact)));

    QCOMPARE(drift::mcp::editReport(*state.project(), {}).value(QStringLiteral("hard_audio_cuts")).toInt(), 1);
    const QJsonObject fixed = dispatcher.applyOne(QStringLiteral("declick_cuts"), {});
    QVERIFY2(fixed.value(QStringLiteral("ok")).toBool(), qPrintable(QJsonDocument(fixed).toJson(QJsonDocument::Compact)));
    QCOMPARE(fixed.value(QStringLiteral("fixed")).toInt(), 1);
    QCOMPARE(drift::mcp::editReport(*state.project(), {}).value(QStringLiteral("hard_audio_cuts")).toInt(), 0);
    // Nothing left to fix, and one undo brings the cut back.
    QCOMPARE(dispatcher.applyOne(QStringLiteral("declick_cuts"), {}).value(QStringLiteral("fixed")).toInt(), 0);
    state.undo();
    QCOMPARE(drift::mcp::editReport(*state.project(), {}).value(QStringLiteral("hard_audio_cuts")).toInt(), 1);
}

void McpTest::failureLogKeepsArgumentNamesOnly()
{
    using drift::mcp::McpFailureLog;
    const QJsonObject applyArgs{{QStringLiteral("ops"),
                                 QJsonArray{op(QStringLiteral("add_text"), {{QStringLiteral("text"), QStringLiteral("secret words")}}),
                                            op(QStringLiteral("set_duration"), {{QStringLiteral("clip"), QStringLiteral("x")},
                                                                                {QStringLiteral("duration"), 2}})}}};
    const QJsonObject payload{{QStringLiteral("ok"), false},
                              {QStringLiteral("error"), QStringLiteral("apply_failed")},
                              {QStringLiteral("stopped"), 1},
                              {QStringLiteral("tool"), QStringLiteral("set_duration")},
                              {QStringLiteral("failed"), QJsonObject{{QStringLiteral("ok"), false},
                                                                     {QStringLiteral("error"), QStringLiteral("not_found")},
                                                                     {QStringLiteral("detail"), QStringLiteral("No clip x")}}}};
    const QJsonObject result = drift::mcp::textResult(payload);
    const QJsonObject entry = McpFailureLog::entryFor(QStringLiteral("apply"), applyArgs, result);
    QCOMPARE(entry.value(QStringLiteral("op")).toString(), QStringLiteral("set_duration"));
    QCOMPARE(entry.value(QStringLiteral("op_error")).toString(), QStringLiteral("not_found"));
    QCOMPARE(entry.value(QStringLiteral("op_args")).toArray(), (QJsonArray{QStringLiteral("clip"), QStringLiteral("duration")}));
    QVERIFY(!QJsonDocument(entry).toJson().contains("secret words"));
    // A success writes nothing.
    QVERIFY(McpFailureLog::entryFor(QStringLiteral("inspect"), {}, drift::mcp::textResult(drift::mcp::ok())).isEmpty());

    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    McpFailureLog::setPathForTesting(dir.filePath(QStringLiteral("failed.jsonl")));
    const bool was = McpFailureLog::enabled();
    McpFailureLog::setEnabled(false);
    McpFailureLog::noteResult(QStringLiteral("apply"), applyArgs, result);
    QVERIFY(!QFile::exists(McpFailureLog::path())); // off by default: nothing written
    McpFailureLog::setEnabled(true);
    McpFailureLog::noteResult(QStringLiteral("apply"), applyArgs, result);
    QFile f(McpFailureLog::path());
    QVERIFY(f.open(QIODevice::ReadOnly));
    QCOMPARE(f.readAll().count('\n'), 1);
    McpFailureLog::setEnabled(was);
    McpFailureLog::setPathForTesting(QString());
}

QTEST_MAIN(McpTest)

#include "tst_mcp.moc"

// ---- Motion Graphics workspace: the MCP tool and the workspace's button run the same core ----------------
namespace {
struct MgParity
{
    AssetLibrary libraryA, libraryB;
    AppController a{&libraryA};
    AppController b{&libraryB};
    drift::mcp::McpDispatcher da{&a};
    MotionGraphicsController *ma = a.motionGraphics();
    MotionGraphicsController *mb = b.motionGraphics();

    QJsonObject call(const QString &tool, const QJsonObject &args = {})
    {
        return da.applyOne(tool, args);
    }
    // The open graphics of A and B, minus the ids each one minted.
    static QJsonObject strip(QJsonObject d)
    {
        d.remove(QStringLiteral("id"));
        QJsonObject m = d.value(QStringLiteral("dafinMg")).toObject();
        m.remove(QStringLiteral("assetId"));
        d.insert(QStringLiteral("dafinMg"), m);
        return d;
    }
    bool sameSession() const { return strip(ma->sessionDocument()) == strip(mb->sessionDocument()); }
    // A motion graphic Scene clip on both main timelines; returns A's clip id.
    QString seedClip(const QJsonObject &clipDoc, const QJsonObject &params = {})
    {
        b.addSceneDocumentClip(clipDoc, params, 0.0);
        return a.addSceneDocumentClip(clipDoc, params, 0.0).value(QStringLiteral("id")).toString();
    }
};

QJsonObject mgClipDoc()
{
    QJsonObject doc = drift::scene::mg::newGraphic(QStringLiteral("title-zoom")).doc;
    doc = drift::scene::mg::pinProperty(doc, QStringLiteral("title.text")).doc;
    return drift::scene::mg::compile(doc).doc;
}
} // namespace

void McpTest::mgParityCreateMotionGraphic()
{
    MgParity p;
    const QJsonObject r = p.call(QStringLiteral("create_motion_graphic"), {{QStringLiteral("preset"), QStringLiteral("badge-wiggle")},
                                                                         {QStringLiteral("duration"), 4.0}});
    QVERIFY2(r.value(QStringLiteral("ok")).toBool(), qPrintable(QJsonDocument(r).toJson()));
    QVERIFY(p.mb->newGraphic(QStringLiteral("badge-wiggle"), 4.0, QStringLiteral("16:9")).value(QStringLiteral("ok")).toBool());
    QVERIFY(p.ma->isOpen() && p.mb->isOpen());
    QVERIFY(p.sameSession());
    QCOMPARE(p.a.undoIndex(), 0); // the graphic is the workspace's starting point, not an undoable edit
    QCOMPARE(p.call(QStringLiteral("create_motion_graphic"), {{QStringLiteral("aspect"), QStringLiteral("3:2")}})
                 .value(QStringLiteral("error")).toString().left(8), QStringLiteral("bad_args"));
}

void McpTest::mgParityOpenInWorkspace()
{
    MgParity p;
    const QString id = p.seedClip(mgClipDoc(), {{QStringLiteral("mg_title_text"), QStringLiteral("Hi")}});
    QVERIFY(p.call(QStringLiteral("open_in_workspace"), {{QStringLiteral("clip"), id}}).value(QStringLiteral("ok")).toBool());
    QVERIFY(p.mb->openClip(p.b.selectedTrack(), p.b.selectedClip()).value(QStringLiteral("ok")).toBool());
    QVERIFY(p.sameSession());
    QVERIFY(p.ma->editsClip());
    QCOMPARE(p.call(QStringLiteral("open_in_workspace"), {{QStringLiteral("clip"), QStringLiteral("nope")}})
                 .value(QStringLiteral("error")).toString().left(9), QStringLiteral("not_found"));
}

void McpTest::mgParityPinProperty()
{
    MgParity p;
    p.ma->newGraphic(QStringLiteral("title-zoom"), 6.0, QStringLiteral("16:9"));
    p.mb->newGraphic(QStringLiteral("title-zoom"), 6.0, QStringLiteral("16:9"));
    QVERIFY(p.call(QStringLiteral("pin_property"), {{QStringLiteral("path"), QStringLiteral("accent.color")},
                                                    {QStringLiteral("label"), QStringLiteral("Accent color")}})
                .value(QStringLiteral("ok")).toBool());
    QVERIFY(p.mb->pin(QStringLiteral("accent.color"), QStringLiteral("Accent color")).value(QStringLiteral("ok")).toBool());
    QVERIFY(p.sameSession());
    QCOMPARE(p.ma->controlsList().size(), 1);
    QCOMPARE(p.a.undoIndex(), 1); // one undo step of the workspace's own history
}

void McpTest::mgParitySaveToMedia()
{
    MgParity p;
    p.ma->newGraphic(QStringLiteral("title-zoom"), 6.0, QStringLiteral("16:9"));
    p.mb->newGraphic(QStringLiteral("title-zoom"), 6.0, QStringLiteral("16:9"));
    const QJsonObject r = p.call(QStringLiteral("save_to_media"), {{QStringLiteral("name"), QStringLiteral("Intro")}});
    QVERIFY2(r.value(QStringLiteral("ok")).toBool(), qPrintable(QJsonDocument(r).toJson()));
    QVERIFY(p.mb->saveToMedia(QStringLiteral("Intro")).value(QStringLiteral("ok")).toBool());
    QVERIFY(p.sameSession());
    QVERIFY(!p.ma->dirty());
    QCOMPARE(p.ma->justSavedId(), r.value(QStringLiteral("assetId")).toString());
}

void McpTest::mgParityInsertMotionGraphic()
{
    MgParity p;
    const auto e = p.ma->library().save(drift::scene::mg::newGraphic().doc, QStringLiteral("I"));
    QVERIFY(e);
    QVERIFY(p.call(QStringLiteral("insert_motion_graphic"), {{QStringLiteral("asset"), e->id}, {QStringLiteral("time"), 1.0}})
                .value(QStringLiteral("ok")).toBool());
    QVERIFY(p.mb->insertAsset(e->id, 1.0).value(QStringLiteral("ok")).toBool());
    QCOMPARE(p.a.clipAt(p.a.selectedTrack(), p.a.selectedClip()).value(QStringLiteral("start")),
             p.b.clipAt(p.b.selectedTrack(), p.b.selectedClip()).value(QStringLiteral("start")));
    QVERIFY(p.ma->isMotionGraphicClip(p.a.selectedTrack(), p.a.selectedClip()));
    QCOMPARE(p.a.undoIndex(), 1);
}

void McpTest::mgParityUpdateAssetInstances()
{
    MgParity p;
    QJsonObject doc = drift::scene::mg::pinProperty(drift::scene::mg::newGraphic().doc, QStringLiteral("title.text")).doc;
    const auto e = p.ma->library().save(doc, QStringLiteral("U"));
    p.seedClip(*p.ma->library().load(e->id), {{QStringLiteral("mg_title_text"), QStringLiteral("Keep")}});
    doc = drift::scene::mg::pinProperty(doc, QStringLiteral("accent.color")).doc;
    p.ma->library().save(doc, QStringLiteral("U"), e->id);
    const QJsonObject r = p.call(QStringLiteral("update_asset_instances"), {{QStringLiteral("asset"), e->id}});
    QCOMPARE(r.value(QStringLiteral("updated")).toInt(), 1);
    const drift::Clip &c = p.a.project()->tracks().at(p.a.selectedTrack()).clips.at(p.a.selectedClip());
    QCOMPARE(c.scene.document, *p.ma->library().load(e->id));
    QCOMPARE(c.scene.params.value(QStringLiteral("mg_title_text")).toString(), QStringLiteral("Keep"));
}

void McpTest::mgUndoInWorkspaceNeverReachesTheMainTimeline()
{
    MgParity p;
    const QString id = p.seedClip(mgClipDoc());
    const QJsonObject original = p.a.project()->tracks().at(p.a.selectedTrack()).clips.at(p.a.selectedClip()).scene.document;
    const int mainUndo = p.a.undoIndex();
    QVERIFY(p.ma->openClip(p.a.selectedTrack(), p.a.selectedClip()).value(QStringLiteral("ok")).toBool());
    QCOMPARE(p.a.undoIndex(), 0);
    QVERIFY(p.ma->pin(QStringLiteral("accent.color")).value(QStringLiteral("ok")).toBool());
    p.a.undo();
    p.a.undo(); // nothing left in the workspace: the graphic stays
    QVERIFY(p.ma->isOpen());
    QVERIFY(p.ma->pin(QStringLiteral("accent.color")).value(QStringLiteral("ok")).toBool());
    QVERIFY(p.ma->close(true).value(QStringLiteral("ok")).toBool());
    // Back on the main timeline: its history is as it was plus one "Motion graphic edited" step.
    QCOMPARE(p.a.undoIndex(), mainUndo + 1);
    const QVariantList where = p.a.locateClip(id);
    QCOMPARE(where.size(), 2);
    QVERIFY(p.a.project()->tracks().at(where.at(0).toInt()).clips.at(where.at(1).toInt()).scene.document != original);
    p.a.undo();
    QCOMPARE(p.a.project()->tracks().at(where.at(0).toInt()).clips.at(where.at(1).toInt()).scene.document, original);
    QVERIFY(!p.ma->isOpen());
}

void McpTest::mgParityAddMotionGraphicLayer()
{
    MgParity p;
    p.ma->newGraphic(QStringLiteral("blank"), 6.0, QStringLiteral("16:9"));
    p.mb->newGraphic(QStringLiteral("blank"), 6.0, QStringLiteral("16:9"));
    QVERIFY(p.call(QStringLiteral("add_motion_graphic_layer"), {{QStringLiteral("kind"), QStringLiteral("text")}, {QStringLiteral("text"), QStringLiteral("Hi")}})
                .value(QStringLiteral("ok")).toBool());
    QVERIFY(p.mb->run(QStringLiteral("add_motion_graphic_layer"), {{QStringLiteral("kind"), QStringLiteral("text")}, {QStringLiteral("text"), QStringLiteral("Hi")}})
                .value(QStringLiteral("ok")).toBool());
    QVERIFY(p.sameSession());
    QCOMPARE(p.a.undoIndex(), 1);
}

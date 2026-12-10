#include <QtTest>

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSettings>
#include <QStandardPaths>

#include "app/editor/WorkspaceStore.h"

class WorkspaceStoreTest : public QObject
{
    Q_OBJECT

private slots:
    void init();
    void cleanup();

    void presetsLoadAndValidate();
    void everyBuiltinPresetValidates();
    void roundTripAndOverride();
    void rejectsDuplicatePanels();
    void acceptsTabPanelTypes();
    void sizesAreNormalizedAndSplitCollapses();
    void setSizesIsQuiet();
    void duplicateAndRemove();
    void migratesOldFractions();
    void colorPresetHasGradingPanels();
    void subtitlesPresetHasSubtitlePanels();
    void migratesCutTrimToSourceLab();
    void migratesSourceLabBinOverride();
    void findsWorkspaceWithPanel();
    void presetSizesReturnsBuiltInSplit();
    void snapSizesSettlesOnUsefulFractions();
    void layoutVariantsAreLeftOutOfTheMenu();
    void layoutsForListsEveryDafinLayoutWithAPicture();
    void aSavedVariantStaysAVariantAndACopyDoesNot();
    void theMenuReopensTheLayoutUsedLast();
    void anOverrideSavedBeforeTheLayoutsExistedIsStillALayout();

private:
    QString m_org;
    QString m_app;
};

namespace {

QVariantMap slot(const QString &type)
{
    return {{"panels", QVariantList{QVariantMap{{"type", type}}}}, {"active", 0}};
}

QVariantMap workspaceWith(const QVariantMap &root, const QString &id = {})
{
    return {{"id", id},
            {"name", "Test"},
            {"windows", QVariantList{QVariantMap{{"id", "main"}, {"root", root}}}}};
}

QVariantMap mainRoot(const QVariantMap &ws)
{
    return ws.value("windows").toList().first().toMap().value("root").toMap();
}

void collectPanelTypes(const QVariantMap &node, QStringList &out)
{
    for (const QVariant &child : node.value("children").toList())
        collectPanelTypes(child.toMap(), out);
    for (const QVariant &panel : node.value("panels").toList())
        out << panel.toMap().value("type").toString();
}

} // namespace

void WorkspaceStoreTest::init()
{
    m_org = QCoreApplication::organizationName();
    m_app = QCoreApplication::applicationName();
    QStandardPaths::setTestModeEnabled(true);
    QCoreApplication::setOrganizationName(QStringLiteral("DriftTest"));
    QCoreApplication::setApplicationName(QStringLiteral("DriftTest"));
    QSettings().remove(QStringLiteral("ui"));
}

void WorkspaceStoreTest::cleanup()
{
    QSettings().remove(QStringLiteral("ui"));
    QCoreApplication::setOrganizationName(m_org);
    QCoreApplication::setApplicationName(m_app);
}

void WorkspaceStoreTest::presetsLoadAndValidate()
{
    WorkspaceStore store;
    const QVariantList list = store.workspaces();
    // 13 workspaces and 7 more Dafin layouts (layout-*.json); the menus list only the first 12.
    QCOMPARE(list.size(), 20);
    QCOMPARE(list.at(0).toMap().value("id").toString(), QStringLiteral("filmora"));
    QCOMPARE(list.at(1).toMap().value("id").toString(), QStringLiteral("filmora-classic"));
    const QVariantList menu = store.menuWorkspaces();
    QCOMPARE(menu.at(0).toMap().value("id").toString(), QStringLiteral("filmora"));
    QCOMPARE(menu.at(1).toMap().value("id").toString(), QStringLiteral("edit"));
    QCOMPARE(menu.at(2).toMap().value("id").toString(), QStringLiteral("edit-portrait"));
    for (const QVariant &v : list)
        QCOMPARE(store.validate(v.toMap()), QString());
    QCOMPARE(store.activeId(), QStringLiteral("filmora"));
}

void WorkspaceStoreTest::everyBuiltinPresetValidates()
{
    WorkspaceStore store;
    int builtins = 0;
    for (const QVariant &v : store.workspaces()) {
        const QVariantMap ws = v.toMap();
        if (!ws.value("builtin").toBool())
            continue;
        ++builtins;
        QCOMPARE(store.validate(ws), QString());
    }
    QCOMPARE(builtins, 20);
}

void WorkspaceStoreTest::roundTripAndOverride()
{
    WorkspaceStore store;
    // "filmora" is the default in this fork; the test edits "edit", so make it the active one.
    store.setActiveId("edit");
    QSignalSpy edited(&store, &WorkspaceStore::activeWorkspaceEdited);
    QVariantMap ws = store.workspace("edit");
    ws["name"] = "Mine";
    QCOMPARE(store.saveWorkspace(ws), QString());
    QCOMPARE(edited.count(), 1);

    WorkspaceStore reloaded;
    const QVariantMap again = reloaded.workspace("edit");
    QCOMPARE(again.value("name").toString(), QStringLiteral("Mine"));
    QVERIFY(again.value("modified").toBool());
    QVERIFY(again.value("builtin").toBool());
    QCOMPARE(reloaded.workspaces().size(), 20);

    reloaded.resetPreset("edit");
    QCOMPARE(reloaded.workspace("edit").value("name").toString(), QStringLiteral("Edit"));
}

void WorkspaceStoreTest::rejectsDuplicatePanels()
{
    WorkspaceStore store;
    const QVariantMap root{{"split", "h"},
                           {"children", QVariantList{slot("preview"), slot("preview")}}};
    QVERIFY(!store.saveWorkspace(workspaceWith(root)).isEmpty());
    QVERIFY(!store.saveWorkspace(workspaceWith(slot("bogus"))).isEmpty());
    QCOMPARE(store.workspaces().size(), 20);
}

void WorkspaceStoreTest::acceptsTabPanelTypes()
{
    WorkspaceStore store;
    const QVariantMap ok{{"split", "h"},
                         {"children", QVariantList{slot("assets.effects"), slot("properties.transform"),
                                                   slot("assets")}}};
    QCOMPARE(store.validate(workspaceWith(ok)), QString());
    const QVariantMap dup{{"split", "h"},
                          {"children", QVariantList{slot("assets.effects"), slot("assets.effects")}}};
    QVERIFY(!store.validate(workspaceWith(dup)).isEmpty());
    QVERIFY(!store.validate(workspaceWith(slot("assets.nope"))).isEmpty());

    int tabTypes = 0;
    for (const QVariant &v : store.panelTypes()) {
        const QVariantMap t = v.toMap();
        if (t.value("group").toString() == "panel")
            continue;
        ++tabTypes;
        QVERIFY(t.value("type").toString().startsWith(t.value("group").toString() + "."));
        QVERIFY(!t.value("tab").toString().isEmpty());
    }
    QCOMPARE(tabTypes, 30);
}

void WorkspaceStoreTest::sizesAreNormalizedAndSplitCollapses()
{
    WorkspaceStore store;
    const QVariantMap root{{"split", "h"},
                           {"children", QVariantList{slot("preview"), slot("timeline")}},
                           {"sizes", QVariantList{1.0}}};
    QCOMPARE(store.saveWorkspace(workspaceWith(root, "custom-x")), QString());
    const QVariantList sizes = mainRoot(store.workspace("custom-x")).value("sizes").toList();
    QCOMPARE(sizes.size(), 2);
    QCOMPARE(sizes.at(0).toDouble(), 0.5);

    const QVariantMap single{{"split", "v"}, {"children", QVariantList{slot("preview")}}};
    QCOMPARE(store.saveWorkspace(workspaceWith(single, "custom-y")), QString());
    QVERIFY(mainRoot(store.workspace("custom-y")).contains("panels"));
}

void WorkspaceStoreTest::setSizesIsQuiet()
{
    WorkspaceStore store;
    QSignalSpy edited(&store, &WorkspaceStore::activeWorkspaceEdited);
    QSignalSpy changed(&store, &WorkspaceStore::workspacesChanged);
    store.setSizes("edit", "main", {0}, {1.0, 2.0, 1.0});
    QCOMPARE(edited.count(), 0);
    QCOMPARE(changed.count(), 0);

    WorkspaceStore reloaded;
    const QVariantMap row = mainRoot(reloaded.workspace("edit")).value("children").toList().first().toMap();
    QCOMPARE(row.value("sizes").toList().at(1).toDouble(), 0.5);
    QVERIFY(reloaded.workspace("edit").value("modified").toBool());
}

void WorkspaceStoreTest::duplicateAndRemove()
{
    WorkspaceStore store;
    const QString id = store.duplicate("edit");
    QVERIFY(!id.isEmpty());
    QVERIFY(!store.workspace(id).value("builtin").toBool());
    QVERIFY(!store.remove("edit"));
    store.setActiveId(id);
    QCOMPARE(store.activeId(), id);
    QVERIFY(store.remove(id));
    QCOMPARE(store.activeId(), QStringLiteral("filmora"));
}

void WorkspaceStoreTest::migratesOldFractions()
{
    QSettings settings;
    settings.setValue("ui/layout/landscape/assets", 0.2);
    settings.setValue("ui/layout/landscape/properties", 0.3);
    settings.setValue("ui/layout/landscape/editorRow", 0.6);
    settings.setValue("ui/layout/portrait/preview", 0.3);

    WorkspaceStore store;
    const QVariantMap root = mainRoot(store.workspace("edit"));
    QCOMPARE(root.value("sizes").toList().at(0).toDouble(), 0.6);
    const QVariantList row = root.value("children").toList().first().toMap().value("sizes").toList();
    QCOMPARE(row.at(0).toDouble(), 0.2);
    QCOMPARE(row.at(2).toDouble(), 0.3);
    QVERIFY(store.workspace("edit").value("modified").toBool());

    const QVariantMap portrait = mainRoot(store.workspace("edit-portrait"));
    QCOMPARE(portrait.value("sizes").toList().at(1).toDouble(), 0.3);
    QVERIFY(settings.contains("ui/workspaces/list"));
    QVERIFY(settings.contains("ui/layout/landscape/assets"));
}

void WorkspaceStoreTest::colorPresetHasGradingPanels()
{
    WorkspaceStore store;
    QStringList types;
    collectPanelTypes(mainRoot(store.workspace("color")), types);
    QVERIFY(types.contains("color"));
    QVERIFY(types.contains("looks"));
    QVERIFY(types.contains("scopes"));
}

void WorkspaceStoreTest::subtitlesPresetHasSubtitlePanels()
{
    WorkspaceStore store;
    QStringList types;
    collectPanelTypes(mainRoot(store.workspace("subtitles")), types);
    for (const char *type : {"subtitles", "subtitleLane", "subtitleText", "subtitleTiming", "timeline"})
        QVERIFY2(types.contains(QLatin1String(type)), type);

    QStringList known;
    for (const QVariant &v : store.panelTypes())
        known << v.toMap().value("type").toString();
    for (const QString &type : types)
        QVERIFY2(known.contains(type), qPrintable(type));
}

void WorkspaceStoreTest::migratesCutTrimToSourceLab()
{
    const QJsonArray list{QJsonObject::fromVariantMap(workspaceWith(slot("preview"), "cut-trim"))};
    QSettings().setValue("ui/workspaces/list",
                         QString::fromUtf8(QJsonDocument(list).toJson(QJsonDocument::Compact)));
    QSettings().setValue("ui/workspaces/active", "cut-trim");

    WorkspaceStore store;
    for (const QVariant &v : store.workspaces())
        QVERIFY(v.toMap().value("id").toString() != QLatin1String("cut-trim"));
    QCOMPARE(store.activeId(), QStringLiteral("source-lab"));
    QCOMPARE(QSettings().value("ui/workspaces/active").toString(), QStringLiteral("source-lab"));
    QVERIFY(QSettings().value("ui/workspaces/migratedSourceLab").toBool());
    QCOMPARE(store.workspaces().size(), 20);

    const QVariantMap preset = store.workspace("source-lab");
    QCOMPARE(preset.value("name").toString(), QStringLiteral("Source Lab"));
    QVERIFY(preset.value("builtin").toBool());
}

void WorkspaceStoreTest::migratesSourceLabBinOverride()
{
    const QJsonArray list{QJsonObject::fromVariantMap(workspaceWith(slot("assets.media"), "source-lab"))};
    QSettings().setValue("ui/workspaces/list",
                         QString::fromUtf8(QJsonDocument(list).toJson(QJsonDocument::Compact)));

    WorkspaceStore store;
    QVERIFY(QSettings().value("ui/workspaces/migratedSourceLabBin").toBool());
    const QVariantMap ws = store.workspace("source-lab");
    QVERIFY(!ws.value("modified").toBool());
    QVERIFY(ws.value("builtin").toBool());
}

void WorkspaceStoreTest::findsWorkspaceWithPanel()
{
    WorkspaceStore store;
    QCOMPARE(store.workspaceWithPanel("preview"), store.activeId());
    QCOMPARE(store.workspaceWithPanel("color"), QStringLiteral("color"));
    QVERIFY(store.workspaceWithPanel("no-such-panel").isEmpty());

    QVERIFY(store.saveWorkspace(workspaceWith(slot("sourceViewer"), "custom-1")).isEmpty());
    QCOMPARE(store.workspaceWithPanel("sourceViewer"), QStringLiteral("custom-1"));
    // The DaVinci Resolve layout has a source viewer too, but a layout variant is not offered.
    QVERIFY(store.workspaceWithPanel("sourceViewer") != QStringLiteral("layout-resolve"));
    store.setActiveId(QStringLiteral("custom-1"));
    QCOMPARE(store.workspaceWithPanel("sourceViewer"), QStringLiteral("custom-1"));
}

void WorkspaceStoreTest::presetSizesReturnsBuiltInSplit()
{
    WorkspaceStore store;
    // The Dafin layout: a full-height preview column at the right, and on the left the
    // library/properties row above the timeline.
    const QVariantList top = store.presetSizes("filmora", "main", {});
    QCOMPARE(top.size(), 2);
    QCOMPARE(top.at(0).toDouble(), 0.59);
    const QVariantList stack = store.presetSizes("filmora", "main", QVariantList{0});
    QCOMPARE(stack.size(), 2);
    QCOMPARE(stack.at(0).toDouble(), 0.57);
    const QVariantList row = store.presetSizes("filmora", "main", QVariantList{0, 0});
    QCOMPARE(row.size(), 2);
    QVERIFY(store.presetSizes("filmora", "main", QVariantList{1}).isEmpty()); // a panel, not a split
    QVERIFY(store.presetSizes("filmora", "nope", {}).isEmpty());
    QVERIFY(store.presetSizes("no-such-workspace", "main", {}).isEmpty());
}

void WorkspaceStoreTest::snapSizesSettlesOnUsefulFractions()
{
    WorkspaceStore store;
    // 1 % off a half snaps; 5 % off stays where it is.
    QVariantList snapped = store.snapSizes({0.51, 0.49});
    QCOMPARE(snapped.size(), 2);
    QVERIFY(qAbs(snapped.at(0).toDouble() - 0.5) < 1e-9);
    QVERIFY(qAbs(snapped.at(1).toDouble() - 0.5) < 1e-9);
    snapped = store.snapSizes({0.55, 0.45});
    QVERIFY(qAbs(snapped.at(0).toDouble() - 0.55) < 1e-9);
    // Three sections: the dividers near 1/4 and 2/3 move.
    snapped = store.snapSizes({0.26, 0.4, 0.34});
    QVERIFY(qAbs(snapped.at(0).toDouble() - 0.25) < 1e-9);
    double sum = 0;
    for (const QVariant &v : snapped)
        sum += v.toDouble();
    QVERIFY(qAbs(sum - 1.0) < 1e-9);
    // A snap that would leave a section under 15 % is refused.
    snapped = store.snapSizes({0.76, 0.24});
    QVERIFY(qAbs(snapped.at(0).toDouble() - 0.75) < 1e-9);
    snapped = store.snapSizes({0.1, 0.9});
    QVERIFY(qAbs(snapped.at(0).toDouble() - 0.1) < 1e-9);
    QCOMPARE(store.snapSizes({1.0}).size(), 1);
}

void WorkspaceStoreTest::layoutVariantsAreLeftOutOfTheMenu()
{
    WorkspaceStore store;
    QStringList menuIds;
    for (const QVariant &v : store.menuWorkspaces())
        menuIds << v.toMap().value("id").toString();
    // Dafin itself stays; its layouts, Dafin Classic included, are picked in Settings instead.
    QVERIFY(menuIds.contains("filmora"));
    QVERIFY(menuIds.contains("edit"));
    QVERIFY(!menuIds.contains("filmora-classic"));
    QCOMPARE(menuIds.size(), 12);
    for (const QString &id : menuIds)
        QVERIFY2(!id.startsWith("layout-"), qPrintable(id));

    // The menu shows Dafin as the current entry whichever of its layouts is on screen.
    QCOMPARE(store.menuIdOf("filmora"), QStringLiteral("filmora"));
    QCOMPARE(store.menuIdOf("filmora-classic"), QStringLiteral("filmora"));
    QCOMPARE(store.menuIdOf("layout-premiere"), QStringLiteral("filmora"));
    QCOMPARE(store.menuIdOf("edit"), QStringLiteral("edit"));
    QCOMPARE(store.menuIdOf("no-such-workspace"), QStringLiteral("no-such-workspace"));
    store.setActiveId("layout-organize");
    QCOMPARE(store.activeMenuId(), QStringLiteral("filmora"));
    store.setActiveId("color");
    QCOMPARE(store.activeMenuId(), QStringLiteral("color"));
}

void WorkspaceStoreTest::layoutsForListsEveryDafinLayoutWithAPicture()
{
    WorkspaceStore store;
    const QVariantList layouts = store.layoutsFor("filmora");
    QStringList ids;
    for (const QVariant &v : layouts)
        ids << v.toMap().value("id").toString();
    // The default first, then Filmora's layouts, Dafin's earlier one and the other editors'.
    const QStringList expected{"filmora",        "layout-default",  "layout-organize", "layout-timeline",
                               "layout-classic", "filmora-classic", "layout-dual",     "layout-premiere",
                               "layout-resolve"};
    QCOMPARE(ids, expected);
    QVERIFY(store.layoutsFor("edit").size() == 1); // a workspace with no variants lists itself
    QVERIFY(store.layoutsFor("no-such-workspace").isEmpty());

    for (const QVariant &v : layouts) {
        const QVariantMap layout = v.toMap();
        const QString id = layout.value("id").toString();
        QVERIFY2(!layout.value("name").toString().isEmpty(), qPrintable(id));
        QVERIFY2(!layout.value("description").toString().isEmpty(), qPrintable(id));
        QVERIFY2(!layout.value("like").toString().isEmpty(), qPrintable(id));
        // The picture covers the window exactly, and has a preview and a timeline in it.
        double area = 0;
        QStringList types;
        for (const QVariant &r : layout.value("thumb").toList()) {
            const QVariantMap rect = r.toMap();
            const double x = rect.value("x").toDouble(), y = rect.value("y").toDouble();
            const double w = rect.value("w").toDouble(), h = rect.value("h").toDouble();
            QVERIFY2(x >= -1e-9 && y >= -1e-9 && x + w <= 1 + 1e-9 && y + h <= 1 + 1e-9, qPrintable(id));
            area += w * h;
            types << rect.value("type").toString();
        }
        QVERIFY2(qAbs(area - 1.0) < 1e-6, qPrintable(id));
        QVERIFY2(types.contains("timeline"), qPrintable(id));
        // Dual puts the preview in a second window, so its picture has none.
        QVERIFY2(types.contains("preview") == (id != "layout-dual"), qPrintable(id));
        QCOMPARE(layout.value("windows").toInt(), id == "layout-dual" ? 2 : 1);
    }

    // The default is the tall preview column at the right: its rectangle is full height.
    const QVariantList thumb = layouts.first().toMap().value("thumb").toList();
    bool tall = false;
    for (const QVariant &r : thumb) {
        const QVariantMap rect = r.toMap();
        if (rect.value("type").toString() == "preview")
            tall = qAbs(rect.value("h").toDouble() - 1.0) < 1e-9 && rect.value("x").toDouble() > 0.5;
    }
    QVERIFY(tall);

    // Classic keeps the library and Properties in one section, as two tabs.
    for (const QVariant &v : layouts) {
        const QVariantMap layout = v.toMap();
        if (layout.value("id").toString() != "layout-classic")
            continue;
        int tabs = 0;
        for (const QVariant &r : layout.value("thumb").toList())
            tabs = qMax(tabs, r.toMap().value("tabs").toInt());
        QCOMPARE(tabs, 2);
    }
}

void WorkspaceStoreTest::aSavedVariantStaysAVariantAndACopyDoesNot()
{
    WorkspaceStore store;
    // Rearranging a layout in the designer saves an override; the input has lost the keys.
    QVariantMap ws = store.workspace("layout-timeline");
    for (const char *key : {"menu", "layoutOf", "layoutName", "layoutOrder", "like", "description"})
        ws.remove(QLatin1String(key));
    ws["name"] = "My timeline layout";
    QCOMPARE(store.saveWorkspace(ws), QString());
    WorkspaceStore reloaded;
    QCOMPARE(reloaded.menuIdOf("layout-timeline"), QStringLiteral("filmora"));
    QVERIFY(!reloaded.workspace("layout-timeline").value("menu").toBool());
    QCOMPARE(reloaded.layoutsFor("filmora").size(), 9);
    reloaded.resetPreset("layout-timeline");
    QCOMPARE(reloaded.workspace("layout-timeline").value("name").toString(), QStringLiteral("Dafin · Timeline"));

    // A copy is the user's own workspace: it is listed in the menu and is no variant.
    const QString copy = reloaded.duplicate("layout-premiere");
    QVERIFY(!copy.isEmpty());
    QCOMPARE(reloaded.menuIdOf(copy), copy);
    bool listed = false;
    for (const QVariant &v : reloaded.menuWorkspaces())
        listed = listed || v.toMap().value("id").toString() == copy;
    QVERIFY(listed);
    QCOMPARE(reloaded.layoutsFor("filmora").size(), 9);
}

void WorkspaceStoreTest::theMenuReopensTheLayoutUsedLast()
{
    WorkspaceStore store;
    QCOMPARE(store.entryFor("filmora"), QStringLiteral("filmora"));
    QCOMPARE(store.entryFor("color"), QStringLiteral("color"));
    // Organize, then a visit to Color: picking Dafin in the menu comes back to Organize.
    store.setActiveId("layout-organize");
    store.setActiveId("color");
    QCOMPARE(store.entryFor("filmora"), QStringLiteral("layout-organize"));
    QCOMPARE(store.entryFor("color"), QStringLiteral("color"));
    store.setActiveId("filmora");
    QCOMPARE(store.entryFor("filmora"), QStringLiteral("filmora"));
    // Kept across runs; a layout that has gone falls back to the entry itself.
    store.setActiveId("layout-dual");
    WorkspaceStore again;
    QCOMPARE(again.entryFor("filmora"), QStringLiteral("layout-dual"));
    QSettings().setValue(QStringLiteral("ui/workspaces/lastLayout/filmora"), QStringLiteral("gone"));
    QCOMPARE(again.entryFor("filmora"), QStringLiteral("filmora"));
    QSettings().setValue(QStringLiteral("ui/workspaces/lastLayout/filmora"), QStringLiteral("color"));
    QCOMPARE(again.entryFor("filmora"), QStringLiteral("filmora"));
}

void WorkspaceStoreTest::anOverrideSavedBeforeTheLayoutsExistedIsStillALayout()
{
    // What an earlier Dafin saved when the user dragged a divider in Dafin Classic and in Dafin:
    // the whole workspace, without any of the keys the layouts use.
    QJsonArray saved;
    {
        WorkspaceStore store;
        for (const QString &id : {QStringLiteral("filmora-classic"), QStringLiteral("filmora")}) {
            QVariantMap ws = store.workspace(id);
            for (const char *key : {"menu", "layoutOf", "layoutName", "layoutOrder", "like", "description"})
                ws.remove(QLatin1String(key));
            ws["modified"] = true;
            saved.append(QJsonObject::fromVariantMap(ws));
        }
    }
    QSettings().setValue(QStringLiteral("ui/workspaces/list"),
                         QString::fromUtf8(QJsonDocument(saved).toJson(QJsonDocument::Compact)));

    WorkspaceStore store;
    QStringList menuIds;
    for (const QVariant &v : store.menuWorkspaces())
        menuIds << v.toMap().value("id").toString();
    QVERIFY(!menuIds.contains("filmora-classic"));
    QCOMPARE(store.menuIdOf("filmora-classic"), QStringLiteral("filmora"));
    const QVariantList layouts = store.layoutsFor("filmora");
    QCOMPARE(layouts.size(), 9);
    QCOMPARE(layouts.at(0).toMap().value("id").toString(), QStringLiteral("filmora"));
    QCOMPARE(layouts.at(0).toMap().value("name").toString(), QStringLiteral("Short Video"));
    QVERIFY(!layouts.at(0).toMap().value("description").toString().isEmpty());
    QVERIFY(store.workspace("filmora-classic").value("modified").toBool());
}

QTEST_MAIN(WorkspaceStoreTest)
#include "tst_workspacestore.moc"

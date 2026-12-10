#pragma once

#include <QMap>
#include <QStringList>
#include <QObject>
#include <QRect>
#include <QString>
#include <QVariantList>
#include <QVariantMap>

#include <functional>

// Panel arrangements the desktop editor can switch between: a split tree per window
// whose leaves hold panel types. Built-in presets ship in qrc and are never edited in
// place — a customised preset is stored as an override sharing its id, so "reset" is
// just deleting the override.
//
// App-wide (QSettings) for the same reason as LayoutStore: a layout belongs to the
// displays the user is at, not to the project.
class WorkspaceStore : public QObject
{
    Q_OBJECT

    Q_PROPERTY(QVariantList workspaces READ workspaces NOTIFY workspacesChanged)
    // Dafin: the workspaces the Workspace menus list. A layout variant of another workspace
    // (Dafin's Organize, Timeline, Classic ... arrangements) is left out, because it is picked on
    // the Layout page of Settings; the menu shows its parent instead (activeMenuId).
    Q_PROPERTY(QVariantList menuWorkspaces READ menuWorkspaces NOTIFY workspacesChanged)
    Q_PROPERTY(QString activeId READ activeId WRITE setActiveId NOTIFY activeIdChanged)
    Q_PROPERTY(QString activeMenuId READ activeMenuId NOTIFY activeIdChanged)
    Q_PROPERTY(QVariantList panelTypes READ panelTypes CONSTANT)

public:
    explicit WorkspaceStore(QObject *parent = nullptr);

    QVariantList workspaces() const;
    QVariantList menuWorkspaces() const;
    QString activeId() const { return m_activeId; }
    QString activeMenuId() const { return menuIdOf(m_activeId); }
    void setActiveId(const QString &id);
    QVariantList panelTypes() const;

    Q_INVOKABLE QVariantMap workspace(const QString &id) const;
    // Dafin: the workspace a menu shows for `id`: the one it is a layout variant of (its
    // "layoutOf"), or `id` itself.
    Q_INVOKABLE QString menuIdOf(const QString &id) const;
    // Dafin: what picking `menuId` in a Workspace menu should open: the layout of that entry the
    // user used last (Organize, say, after a visit to Color), else the entry itself.
    Q_INVOKABLE QString entryFor(const QString &menuId) const;
    // Dafin: the layouts the Layout page offers for the menu entry `menuId`: the entry itself,
    // then each workspace that is a variant of it, in "layoutOrder". Each is {id, name,
    // fullName, description, like, windows, thumb}; `thumb` is the arrangement as rectangles
    // {x, y, w, h, type, tabs} in 0..1 of the main window, for drawing a small picture.
    Q_INVOKABLE QVariantList layoutsFor(const QString &menuId) const;
    Q_INVOKABLE QString workspaceWithPanel(const QString &type) const;
    Q_INVOKABLE QString validate(const QVariantMap &ws) const;
    Q_INVOKABLE QString saveWorkspace(const QVariantMap &ws);
    Q_INVOKABLE QString duplicate(const QString &id);
    Q_INVOKABLE bool remove(const QString &id);
    Q_INVOKABLE void resetPreset(const QString &id);
    Q_INVOKABLE void rename(const QString &id, const QString &name);

    // Live write-backs while a handle is dragged or a window is moved. They persist
    // without notifying, because the layout on screen already matches and rebuilding
    // it would tear the panels down mid-drag.
    Q_INVOKABLE void setSizes(const QString &id, const QString &windowId,
                              const QVariantList &nodePath, const QVariantList &sizes);
    // Dafin: the built-in sizes of one split (empty when the workspace is not a built-in or the
    // path is wrong), used when a divider is double-clicked to put it back.
    Q_INVOKABLE QVariantList presetSizes(const QString &id, const QString &windowId,
                                         const QVariantList &nodePath) const;
    // Dafin: pulls each divider onto the nearest of 1/4, 1/3, 1/2, 2/3 or 3/4 when it is
    // within 2 % of one. Sizes that would leave a section under 15 % come back unchanged.
    Q_INVOKABLE QVariantList snapSizes(const QVariantList &sizes) const;
    Q_INVOKABLE void setWindowGeometry(const QString &id, const QString &windowId,
                                       const QRect &geometry, const QString &screenName);

signals:
    void workspacesChanged();
    void activeIdChanged();
    // The active workspace's structure changed, so the host has to rebuild. Not emitted
    // for size or geometry write-backs.
    void activeWorkspaceEdited();

private:
    bool exists(const QString &id) const;
    int userIndex(const QString &id) const;
    QVariantMap effective(const QString &id) const;
    QString newId() const;
    void store(const QVariantMap &ws);
    void persist() const;
    void loadPresets();
    void loadUser();
    void migrateOldFractions();
    void migrateCutTrim();
    void migrateSourceLabBin();
    void migrateWidePreviewDefault();
    void fixActive();
    bool editQuietly(const QString &id, const std::function<bool(QVariantMap &)> &edit);

    QMap<QString, QVariantMap> m_presets;
    QStringList m_presetOrder;
    QVariantList m_user;
    QString m_activeId;
};

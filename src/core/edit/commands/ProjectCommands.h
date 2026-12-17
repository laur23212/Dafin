#pragma once

#include "core/project/Project.h"

#include <QByteArrayView>
#include <QHash>
#include <QJsonObject>
#include <QList>
#include <QMutex>
#include <QStringList>
#include <QUndoCommand>
#include <QUndoStack>

#include <functional>
#include <memory>
#include <optional>

namespace drift {

// One immutable project state in the undo history. Shared between the command that owns it and
// any save running on a worker, so the derived values (content hash, media paths) are computed
// once, under a lock, by whichever thread asks first.
class HistoryState
{
public:
    explicit HistoryState(Project project) : m_project(std::move(project)) {}
    // Dafin: a new state shares unchanged clip lists with a neighbouring one (see
    // Project::shareUnchangedClipsWith). Only before the state is handed out: it is immutable after.
    HistoryState(Project project, const HistoryState *neighbour) : m_project(std::move(project))
    {
        if (neighbour)
            m_project.shareUnchangedClipsWith(neighbour->m_project);
    }

    const Project &project() const { return m_project; }
    // Serialising a snapshot and running SHA-256 over it is the cost of identifying a state, so it
    // is paid on first ask rather than on every edit.
    QString hash() const;
    // Dafin: the same hash, building the JSON with `clipsCache` when it is not known yet (a history
    // being written hashes its new states one after another, and they share most clips).
    QString hash(ClipsJsonCache *clipsCache) const;
    QStringList mediaPaths(const std::function<QStringList(const Project &)> &compute) const;

private:
    Project m_project;
    mutable QMutex m_mutex;
    mutable QString m_hash;
    mutable std::optional<QStringList> m_media;
};

using HistoryStatePtr = std::shared_ptr<const HistoryState>;

// Restores a full project snapshot on undo/redo.
class ProjectSnapshotCommand : public QUndoCommand
{
public:
    // `previous` is the state the last step led to, when there is one: `before` shares what is
    // unchanged with it, and `after` with `before`.
    ProjectSnapshotCommand(Project *project, Project before, Project after, const QString &text,
                           const HistoryState *previous = nullptr);
    ProjectSnapshotCommand(Project *project, HistoryStatePtr before, HistoryStatePtr after,
                           const QString &text);

    void undo() override;
    void redo() override;

    // Computed on first ask, not in the constructor. Hashing a snapshot means serialising the
    // whole project to JSON and running SHA-256 over it -- twice per edit, once for each side --
    // and the only thing that ever reads the result is history introspection over MCP. Every
    // edit in the app was paying for an answer almost nothing asks for.
    QString beforeHash() const { return m_before->hash(); }
    QString afterHash() const { return m_after->hash(); }
    const Project &before() const { return m_before->project(); }
    const Project &after() const { return m_after->project(); }
    const HistoryStatePtr &beforeState() const { return m_before; }
    const HistoryStatePtr &afterState() const { return m_after; }
    // Dafin: for a tidy-up that belongs to this edit but runs right after it (rows settling): the
    // step now leads to `after`. Only while this is the last step.
    void amendAfter(Project after)
    {
        m_after = std::make_shared<const HistoryState>(std::move(after), m_after.get());
    }

    // Skips the redo() QUndoStack::push runs, for a command whose project is already in its
    // `after` state (history read back from a saved project).
    void adoptApplied() { m_skipRedo = true; }
    // Dafin: skips the next undo(), for a command stepped back over while an undo list is rebuilt
    // (a workspace switch) where the project already holds the state that step leads to. Without
    // it every step past the index restored a whole project only to be thrown away.
    void adoptUndone() { m_skipUndo = true; }

private:
    void restore(const Project &snapshot);

    Project *m_project;
    HistoryStatePtr m_before;
    HistoryStatePtr m_after;
    bool m_skipRedo = false;
    bool m_skipUndo = false;
};

// One undo step as persisted, indexing StoredHistory::states. Macros are flattened into a single
// step: first child's before, last child's after.
struct HistoryStep
{
    int before = 0;
    int after = 0;
    QString text;
};

struct StoredHistory
{
    QList<Project> states;
    QList<HistoryStep> steps;
    int index = 0;
};

// What a save needs from the undo stack, taken on the GUI thread and safe to read anywhere: the
// states are immutable and shared, never the live commands.
struct HistoryCapture
{
    struct Step
    {
        HistoryStatePtr before;
        HistoryStatePtr after;
        QString text;
    };
    QList<Step> steps;
    int index = 0;
};

HistoryCapture captureHistory(const QUndoStack &stack);

// Dafin: at most `maxSteps` steps of `capture`, the newest ones, or from the current position
// on when the user has undone further back than that. The index moves with the window. Every
// distinct state is serialised whole each time a history is written, so a recovery snapshot of
// an unbounded history cost more with every edit of the session.
HistoryCapture recentHistory(const HistoryCapture &capture, int maxSteps);

// Dafin: where the window recentHistory keeps starts, for `count` steps at position `index`
// (0 when everything fits or maxSteps <= 0).
int historyWindowStart(int count, int index, int maxSteps);

struct HistoryDocument
{
    QJsonObject json; // empty when there is no history
    QList<HistoryStatePtr> states; // one per distinct content
};

// Identical states are stored once, as plain JSON. Any thread.
HistoryDocument historyToJson(const HistoryCapture &capture);
// Dafin: the distinct states a capture refers to, in the order historyToJson() stores them.
QList<HistoryStatePtr> historyStates(const HistoryCapture &capture);
// Dafin: the same object as historyToJson() plus a "media" list (every path `mediaOf` names for
// a state), handed to `write` as compact JSON text a piece at a time, so only one state is ever
// serialised at once. `eachObject` sees every state's JSON before it is written (and dropped).
// Returns false as soon as `write` does. Any thread.
bool writeHistoryJson(const HistoryCapture &capture,
                      const std::function<QStringList(const HistoryState &)> &mediaOf,
                      const std::function<bool(QByteArrayView)> &write,
                      const std::function<void(const QJsonObject &)> &eachObject = {});
// Dafin: with maxSteps > 0, only the steps recentHistory would keep are read back (and only the
// states they use are parsed); the index moves with the window.
std::optional<StoredHistory> historyFromJson(const QJsonObject &object, int maxSteps = 0);

} // namespace drift

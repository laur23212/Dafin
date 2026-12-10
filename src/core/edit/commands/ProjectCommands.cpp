#include "core/edit/commands/ProjectCommands.h"

#include <QCryptographicHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QSet>

namespace drift {

QString HistoryState::hash() const
{
    const QMutexLocker lock(&m_mutex);
    if (m_hash.isEmpty())
        m_hash = m_project.contentHash();
    return m_hash;
}

QString HistoryState::hash(ClipsJsonCache *clipsCache) const
{
    const QMutexLocker lock(&m_mutex);
    if (m_hash.isEmpty()) {
        if (!clipsCache) {
            m_hash = m_project.contentHash();
        } else {
            // Byte for byte what Project::contentHash() hashes. A new state for the cache only
            // when one is built: states already hashed must not age the entries out.
            clipsCache->nextState();
            const QByteArray json = QJsonDocument(m_project.toJson(false, clipsCache)).toJson(QJsonDocument::Compact);
            m_hash = QString::fromLatin1(QCryptographicHash::hash(json, QCryptographicHash::Sha256).toHex());
        }
    }
    return m_hash;
}

QStringList HistoryState::mediaPaths(const std::function<QStringList(const Project &)> &compute) const
{
    const QMutexLocker lock(&m_mutex);
    if (!m_media)
        m_media = compute(m_project);
    return *m_media;
}

ProjectSnapshotCommand::ProjectSnapshotCommand(Project *project, Project before, Project after,
                                               const QString &text, const HistoryState *previous)
    : QUndoCommand(text)
    , m_project(project)
{
    auto beforeState = std::make_shared<const HistoryState>(std::move(before), previous);
    m_after = std::make_shared<const HistoryState>(std::move(after), beforeState.get());
    m_before = std::move(beforeState);
}

ProjectSnapshotCommand::ProjectSnapshotCommand(Project *project, HistoryStatePtr before,
                                               HistoryStatePtr after, const QString &text)
    : QUndoCommand(text)
    , m_project(project)
    , m_before(std::move(before))
    , m_after(std::move(after))
{
}

void ProjectSnapshotCommand::undo()
{
    if (m_skipUndo) {
        m_skipUndo = false;
        return;
    }
    restore(m_before->project());
}

void ProjectSnapshotCommand::redo()
{
    if (m_skipRedo) {
        m_skipRedo = false;
        return;
    }
    restore(m_after->project());
}

void ProjectSnapshotCommand::restore(const Project &snapshot)
{
    if (!m_project)
        return;
    // Transcripts are not part of the undoable state (see Project::transcript).
    const QHash<QString, TranscriptPtr> transcripts = m_project->transcripts();
    // Dafin: nor are the other workspaces (Project::keepWorkspacesFrom).
    const Project live = *m_project;
    *m_project = snapshot;
    m_project->setTranscripts(transcripts);
    m_project->keepWorkspacesFrom(live);
}

namespace {

const ProjectSnapshotCommand *snapshotAt(const QUndoCommand *command, bool first)
{
    while (command) {
        if (const auto *snapshot = dynamic_cast<const ProjectSnapshotCommand *>(command))
            return snapshot;
        const int children = command->childCount();
        if (children == 0)
            return nullptr;
        command = command->child(first ? 0 : children - 1);
    }
    return nullptr;
}

} // namespace

HistoryCapture captureHistory(const QUndoStack &stack)
{
    HistoryCapture capture;
    for (int i = 0; i < stack.count(); ++i) {
        const auto *first = snapshotAt(stack.command(i), true);
        const auto *last = snapshotAt(stack.command(i), false);
        if (!first || !last)
            continue;
        capture.steps.append({first->beforeState(), last->afterState(), stack.text(i)});
    }
    capture.index = qMin(stack.index(), static_cast<int>(capture.steps.size()));
    return capture;
}

int historyWindowStart(int count, int index, int maxSteps)
{
    if (maxSteps <= 0 || count <= maxSteps)
        return 0;
    int start = count - maxSteps;
    // Undone past the window's start: keep the redo side instead, from where the user stands.
    if (index < start)
        start = qMax(0, index);
    return start;
}

HistoryCapture recentHistory(const HistoryCapture &capture, int maxSteps)
{
    const int count = static_cast<int>(capture.steps.size());
    if (maxSteps <= 0 || count <= maxSteps)
        return capture;
    const int start = historyWindowStart(count, capture.index, maxSteps);
    HistoryCapture out;
    out.steps = capture.steps.mid(start, maxSteps);
    out.index = qBound(0, capture.index - start, static_cast<int>(out.steps.size()));
    return out;
}

HistoryDocument historyToJson(const HistoryCapture &capture)
{
    HistoryDocument document;
    if (capture.steps.isEmpty())
        return document;

    QJsonArray states;
    QHash<QString, int> stateIndex;
    // Dafin: as in writeHistoryJson; here the arrays are also shared inside the document.
    ClipsJsonCache clipsCache;
    const auto stateFor = [&](const HistoryStatePtr &state) {
        const QString hash = state->hash();
        const auto it = stateIndex.constFind(hash);
        if (it != stateIndex.constEnd())
            return it.value();
        const int index = states.size();
        clipsCache.nextState();
        states.append(state->project().toJson(false, &clipsCache));
        stateIndex.insert(hash, index);
        document.states.append(state);
        return index;
    };

    QJsonArray steps;
    for (const HistoryCapture::Step &step : capture.steps) {
        steps.append(QJsonObject{
            {QStringLiteral("before"), stateFor(step.before)},
            {QStringLiteral("after"), stateFor(step.after)},
            {QStringLiteral("text"), step.text},
        });
    }
    document.json = QJsonObject{
        {QStringLiteral("index"), capture.index},
        {QStringLiteral("states"), states},
        {QStringLiteral("steps"), steps},
    };
    return document;
}

QList<HistoryStatePtr> historyStates(const HistoryCapture &capture)
{
    QList<HistoryStatePtr> states;
    QSet<QString> seen;
    const auto add = [&](const HistoryStatePtr &state) {
        if (!seen.contains(state->hash())) {
            seen.insert(state->hash());
            states.append(state);
        }
    };
    for (const HistoryCapture::Step &step : capture.steps) {
        add(step.before);
        add(step.after);
    }
    return states;
}

bool writeHistoryJson(const HistoryCapture &capture,
                      const std::function<QStringList(const HistoryState &)> &mediaOf,
                      const std::function<bool(QByteArrayView)> &write,
                      const std::function<void(const QJsonObject &)> &eachObject)
{
    // Indexes first, from the states' cached hashes, exactly as historyToJson assigns them.
    QList<HistoryStatePtr> states;
    QHash<QString, int> stateIndex;
    ClipsJsonCache hashCache; // Dafin: for the states not hashed yet
    const auto stateFor = [&](const HistoryStatePtr &state) {
        const QString hash = state->hash(&hashCache);
        const auto it = stateIndex.constFind(hash);
        if (it != stateIndex.constEnd())
            return it.value();
        const int index = states.size();
        states.append(state);
        stateIndex.insert(hash, index);
        return index;
    };
    QJsonArray steps;
    for (const HistoryCapture::Step &step : capture.steps) {
        steps.append(QJsonObject{
            {QStringLiteral("before"), stateFor(step.before)},
            {QStringLiteral("after"), stateFor(step.after)},
            {QStringLiteral("text"), step.text},
        });
    }

    if (!write("{\"index\":" + QByteArray::number(capture.index) + ",\"states\":["))
        return false;
    QSet<QString> media;
    // Dafin: the clip arrays of tracks a state shares with the one before are not built again.
    ClipsJsonCache clipsCache;
    for (int i = 0; i < states.size(); ++i) {
        const HistoryState &state = *states.at(i);
        QByteArray text;
        {
            clipsCache.nextState();
            const QJsonObject json = state.project().toJson(false, &clipsCache);
            if (eachObject)
                eachObject(json);
            text = QJsonDocument(json).toJson(QJsonDocument::Compact);
        }
        if (i > 0)
            text.prepend(',');
        if (!write(text))
            return false;
        if (mediaOf) {
            for (const QString &path : mediaOf(state))
                media.insert(path);
        }
    }
    QByteArray tail = "],\"steps\":" + QJsonDocument(steps).toJson(QJsonDocument::Compact);
    if (mediaOf)
        tail += ",\"media\":" + QJsonDocument(QJsonArray::fromStringList(media.values())).toJson(QJsonDocument::Compact);
    tail += '}';
    return write(tail);
}

std::optional<StoredHistory> historyFromJson(const QJsonObject &object, int maxSteps)
{
    const QJsonArray stored = object.value(QStringLiteral("states")).toArray();
    const QJsonArray steps = object.value(QStringLiteral("steps")).toArray();
    if (steps.isEmpty())
        return std::nullopt;

    // Dafin: the steps are read first and only the states the kept window refers to are parsed.
    // A project saved before the undo limit can hold thousands of states, each a whole project:
    // parsing them all made opening it slow and held every one in memory for the session.
    const int stepCount = static_cast<int>(steps.size());
    const int storedIndex = qBound(0, object.value(QStringLiteral("index")).toInt(stepCount), stepCount);
    const int start = historyWindowStart(stepCount, storedIndex, maxSteps);
    const int end = maxSteps > 0 ? qMin(stepCount, start + maxSteps) : stepCount;

    StoredHistory history;
    QHash<int, int> remap; // index in `stored` -> index in history.states
    const auto stateAt = [&](int storedState) -> int {
        const auto it = remap.constFind(storedState);
        if (it != remap.constEnd())
            return it.value();
        const QJsonValue value = stored.at(storedState);
        if (!value.isObject())
            return -1;
        QString error;
        Project project = Project::fromJson(value.toObject(), &error);
        if (!error.isEmpty())
            return -1;
        const int index = static_cast<int>(history.states.size());
        history.states.append(std::move(project));
        remap.insert(storedState, index);
        return index;
    };

    for (int i = 0; i < stepCount; ++i) {
        const QJsonObject step = steps.at(i).toObject();
        const int before = step.value(QStringLiteral("before")).toInt(-1);
        const int after = step.value(QStringLiteral("after")).toInt(-1);
        if (before < 0 || before >= stored.size() || after < 0 || after >= stored.size())
            return std::nullopt;
        if (i < start || i >= end)
            continue;
        const int keptBefore = stateAt(before);
        const int keptAfter = stateAt(after);
        if (keptBefore < 0 || keptAfter < 0)
            return std::nullopt;
        history.steps.append({keptBefore, keptAfter, step.value(QStringLiteral("text")).toString()});
    }
    history.index = qBound(0, storedIndex - start, static_cast<int>(history.steps.size()));
    return history;
}

} // namespace drift

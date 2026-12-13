#include "app/style/StyleLearner.h"

#include "app/editor/AppController.h"
#include "app/style/StyleProfile.h"
#include "app/style/StyleStore.h"

#include <QCoreApplication>
#include <QFile>
#include <QSettings>
#include <QTimer>

#include <cmath>

#include <algorithm>

namespace dafin::style {
namespace {

QString pathOf(const QUrl &url)
{
    return url.isLocalFile() ? url.toLocalFile() : url.toString();
}

// Settings › Style › "Always run ... in the background". Off unless the user ticks it.
QString alwaysLearnKey()
{
    return QStringLiteral("style/alwaysLearn");
}

} // namespace

StyleLearner::StyleLearner(AppController *app, QObject *parent)
    : QObject(parent), m_app(app)
{
    const QString saved = QSettings().value(QStringLiteral("style/category")).toString();
    m_category = saved.isEmpty() ? QStringLiteral("general") : sanitizeCategory(saved);
    m_alwaysLearn = QSettings().value(alwaysLearnKey(), false).toBool();

    connect(m_app, &AppController::projectReset, this, &StyleLearner::onProjectReset);
    if (QCoreApplication *core = QCoreApplication::instance())
        connect(core, &QCoreApplication::aboutToQuit, this, &StyleLearner::onAboutToQuit);

    // Background learning starts once the event loop runs, after start-up has settled, so the
    // session measures the user's edits and not the editor setting itself up.
    if (m_alwaysLearn) {
        QTimer::singleShot(0, this, [this] {
            if (m_alwaysLearn && !m_learning && start())
                setStatus(tr("Learning your %1 style in the background (Settings › Style). Nothing leaves this computer unless you connect Google Drive there.")
                              .arg(m_category));
        });
    }
}

void StyleLearner::setAlwaysLearn(bool on)
{
    if (on == m_alwaysLearn)
        return;
    m_alwaysLearn = on;
    QSettings().setValue(alwaysLearnKey(), on);
    emit alwaysLearnChanged();
    if (on && !m_learning) {
        if (start())
            setStatus(tr("Learning your %1 style in the background, now and every time Dafin opens.").arg(m_category));
    } else if (!on && m_learning) {
        stop();
    }
}

QStringList StyleLearner::builtInCategories()
{
    return {QStringLiteral("tutorial"),    QStringLiteral("wedding"),     QStringLiteral("event"),
            QStringLiteral("amv"),         QStringLiteral("music-video"), QStringLiteral("documentary"),
            QStringLiteral("cinematic"),   QStringLiteral("commercial"),  QStringLiteral("shorts"),
            QStringLiteral("gaming"),      QStringLiteral("podcast"),     QStringLiteral("vlog"),
            QStringLiteral("youtube-explainer"), QStringLiteral("general")};
}

QStringList StyleLearner::customCategories() const
{
    return QSettings().value(QStringLiteral("style/customCategories")).toStringList();
}

QStringList StyleLearner::hiddenCategories() const
{
    return QSettings().value(QStringLiteral("style/hiddenCategories")).toStringList();
}

QStringList StyleLearner::categories() const
{
    const QStringList hidden = hiddenCategories();
    QStringList all;
    for (const QString &c : builtInCategories())
        if (!hidden.contains(c))
            all << c;
    for (const QString &c : customCategories())
        if (!all.contains(c))
            all << c;
    for (const QString &c : StyleStore(StyleStore::configuredFolder()).categories())
        if (!all.contains(c) && !hidden.contains(c))
            all << c;
    if (!all.contains(m_category))
        all << m_category;
    return orderStyles(all, QSettings().value(QStringLiteral("style/order")).toStringList());
}

bool StyleLearner::moveStyle(const QString &name, int delta)
{
    QStringList all = categories();
    const int from = all.indexOf(sanitizeCategory(name));
    const int to = from + delta;
    if (from < 0 || to < 0 || to >= all.size() || to == from)
        return false;
    all.move(from, to);
    QSettings().setValue(QStringLiteral("style/order"), all);
    emit categoriesChanged();
    return true;
}

bool StyleLearner::hasStyle(const QString &name) const
{
    return categories().contains(sanitizeCategory(name));
}

bool StyleLearner::canRemoveStyle(const QString &name) const
{
    return sanitizeCategory(name) != fallbackCategory();
}

bool StyleLearner::addStyle(const QString &name)
{
    if (name.trimmed().isEmpty())
        return false;
    const QString cat = sanitizeCategory(name);
    const bool existed = categories().contains(cat);

    QSettings settings;
    QStringList hidden = hiddenCategories();
    if (hidden.removeAll(cat) > 0)
        settings.setValue(QStringLiteral("style/hiddenCategories"), hidden);
    QStringList custom = customCategories();
    if (!builtInCategories().contains(cat) && !custom.contains(cat)) {
        custom << cat;
        settings.setValue(QStringLiteral("style/customCategories"), custom);
    }
    // Saved even when it is the current one already: the list must show it from now on.
    emit categoriesChanged();
    setCategory(cat); // moves a running session over and tells the UI
    setStatus(existed ? tr("The %1 style already exists; now using it.").arg(cat)
                      : tr("Created the %1 style.").arg(cat));
    return true;
}

bool StyleLearner::removeStyle(const QString &name)
{
    const QString cat = sanitizeCategory(name);
    if (!canRemoveStyle(cat))
        return false;
    // Learning moves to "general" first, so a session running in this style is saved there and
    // not written back into the style that is being deleted.
    if (cat == m_category)
        setCategory(fallbackCategory());

    QString error;
    const bool ok = StyleStore(StyleStore::configuredFolder()).deleteCategory(cat, &error);

    QSettings settings;
    QStringList custom = customCategories();
    if (custom.removeAll(cat) > 0)
        settings.setValue(QStringLiteral("style/customCategories"), custom);
    // A built-in (or one found in the folder) would come back on its own, so it is hidden.
    QStringList hidden = hiddenCategories();
    if (!hidden.contains(cat)) {
        hidden << cat;
        settings.setValue(QStringLiteral("style/hiddenCategories"), hidden);
    }
    // Forgets its place, so a style made again with this name goes to the end like any new one.
    QStringList order = settings.value(QStringLiteral("style/order")).toStringList();
    if (order.removeAll(cat) > 0)
        settings.setValue(QStringLiteral("style/order"), order);
    emit categoriesChanged();
    setStatus(ok ? tr("Removed the %1 style.").arg(cat) : error);
    return ok;
}

void StyleLearner::setCategory(const QString &category)
{
    const QString cat = sanitizeCategory(category);
    if (cat == m_category)
        return;
    // While learning (always the case with background learning on), what was learned so far stays
    // in the old category and a new session starts in the new one, so categories are never mixed.
    bool saved = false;
    const bool ok = (m_learning && m_sessionOpen) ? closeSession(true, &saved) : true;
    m_category = cat;
    QSettings().setValue(QStringLiteral("style/category"), cat);
    if (m_learning)
        beginSession();
    emit categoryChanged();
    emit categoriesChanged();
    if (!ok)
        setStatus(tr("Could not save the style: %1").arg(m_lastError));
    else if (m_learning)
        setStatus(saved ? tr("Saved what you did so far; now learning your %1 style.").arg(m_category)
                        : tr("Now learning your %1 style.").arg(m_category));
}

QString StyleLearner::folder() const
{
    return StyleStore::configuredFolder();
}

void StyleLearner::setFolder(const QString &folderIn)
{
    QString path = folderIn.trimmed();
    if (path.startsWith(QLatin1String("file:")))
        path = QUrl(path).toLocalFile();
    if (path == QSettings().value(QStringLiteral("style/folder")).toString().trimmed())
        return;
    QSettings().setValue(QStringLiteral("style/folder"), path);
    emit folderChanged();
    emit categoriesChanged(); // the profiles found there are the ones to offer
}

bool StyleLearner::hasProfiles() const
{
    return StyleStore(StyleStore::configuredFolder()).hasProfiles();
}

void StyleLearner::setStatus(const QString &text)
{
    m_status = text;
    emit statusChanged();
}

bool StyleLearner::start(const QString &category)
{
    if (m_learning)
        return true;
    if (!category.trimmed().isEmpty() && sanitizeCategory(category) != m_category) {
        m_category = sanitizeCategory(category);
        QSettings().setValue(QStringLiteral("style/category"), m_category);
        emit categoryChanged();
        emit categoriesChanged();
    }
    beginSession();
    m_learning = true;
    emit learningChanged();
    setStatus(tr("Learning your %1 style. Nothing leaves this computer unless you connect Google Drive in Settings › Style.").arg(m_category));
    return true;
}

void StyleLearner::beginSession()
{
    m_restartPending = false;
    m_edits = 0;
    m_undos = 0;
    m_lastAction.clear();
    m_actions = {};
    m_markers = {};
    // Dafin: a position, not a stack index: once the history is full, an edit leaves the index
    // where it was (the oldest step makes room) and would not have been counted.
    m_lastIndex = m_app->undoPosition();
    m_startedAt = QDateTime::currentDateTimeUtc();
    m_clock.start();
    disconnect(m_historyConnection);
    m_historyConnection = connect(m_app, &AppController::undoHistoryChanged, this, &StyleLearner::onHistoryChanged);
    m_sessionOpen = true;
    emit sessionChanged();
}

bool StyleLearner::closeSession(bool skipEmpty, bool *saved)
{
    disconnect(m_historyConnection);
    *saved = false;
    if (!m_sessionOpen)
        return true;
    m_sessionOpen = false;
    if (skipEmpty && m_edits == 0 && m_markers.isEmpty())
        return true;
    m_lastError.clear();
    StyleStore store(StyleStore::configuredFolder());
    const bool ok = store.saveSession(m_category, sessionSummary(), &m_lastError);
    *saved = ok;
    if (ok)
        emit styleFilesChanged();
    return ok;
}

void StyleLearner::onProjectReset()
{
    if (!m_learning || !m_sessionOpen)
        return;
    // The old document is still in place here, so the summary reads the project that was edited.
    bool saved = false;
    const bool ok = closeSession(true, &saved);
    const int edits = m_edits;
    if (!ok)
        setStatus(tr("Could not save the style: %1").arg(m_lastError));
    else if (saved)
        setStatus(tr("Saved your %1 style from the last project (%2 edits).").arg(m_category).arg(edits));
    if (saved)
        emit categoriesChanged();
    // The new document is loaded (and its undo stack rebuilt) in the same call that emitted
    // projectReset, so the next session starts after it, from the new document's undo position.
    m_restartPending = true;
    QTimer::singleShot(0, this, [this] {
        if (m_learning && m_restartPending)
            beginSession();
    });
}

void StyleLearner::onAboutToQuit()
{
    if (!m_learning)
        return;
    // Closing Dafin while learning keeps what was learned (it used to be lost). The project is
    // still open here. Nothing is emitted: the window is going away.
    m_learning = false;
    m_restartPending = false;
    bool saved = false;
    closeSession(true, &saved);
}

void StyleLearner::onHistoryChanged()
{
    if (!m_learning)
        return;
    const int position = m_app->undoPosition();
    const int delta = position - m_lastIndex;
    m_lastIndex = position;
    if (delta == 0)
        return;
    // The stack index, for reading the step's label.
    const int index = m_app->undoIndex();
    if (delta < 0) {
        // An undo stack cleared by the editor (Collect media, a workspace switch) is not an undo.
        if (index == 0 && m_app->undoHistory().isEmpty())
            return;
        ++m_undos;
        emit sessionChanged();
        return;
    }
    // Index grew: a new edit (or a redo, which is counted the same way).
    const QStringList history = m_app->undoHistory();
    const QString raw = (index - 1 >= 0 && index - 1 < history.size()) ? history.at(index - 1) : QString();
    const QString label = normalizeActionLabel(raw);
    ++m_edits;
    m_lastAction = label;
    m_actions.insert(label, m_actions.value(label).toInt() + 1);
    emit sessionChanged();
}

void StyleLearner::mark()
{
    if (!m_learning || !m_sessionOpen)
        return;
    m_markers.append(QJsonObject{{QStringLiteral("atMinute"), std::round(m_clock.elapsed() / 600.0) / 100.0},
                                 {QStringLiteral("playheadSec"), std::round(m_app->playheadSeconds() * 100.0) / 100.0},
                                 {QStringLiteral("afterAction"), m_lastAction}});
    setStatus(tr("Marked as good (%1 so far).").arg(m_markers.size()));
}

QJsonObject StyleLearner::sessionSummary() const
{
    const AppController *app = m_app; // the const overload leaves the caches alone
    QJsonObject s;
    s.insert(QStringLiteral("category"), m_category);
    s.insert(QStringLiteral("startedAt"), m_startedAt.toString(Qt::ISODate));
    s.insert(QStringLiteral("minutes"), std::round(m_clock.elapsed() / 600.0) / 100.0);
    s.insert(QStringLiteral("edits"), m_edits);
    s.insert(QStringLiteral("undos"), m_undos);
    s.insert(QStringLiteral("actions"), m_actions);
    s.insert(QStringLiteral("markers"), m_markers);
    s.insert(QStringLiteral("timeline"), analyzeProject(*app->project()));
    return s;
}

bool StyleLearner::stop()
{
    if (!m_learning)
        return false;
    m_learning = false;
    m_restartPending = false;
    emit learningChanged();
    // A session that only just started (a project was opened a moment ago) has nothing to save.
    bool saved = false;
    const bool ok = closeSession(false, &saved);
    QString text = !ok   ? tr("Could not save the style: %1").arg(m_lastError)
                 : saved ? tr("Saved your %1 style (%2 edits). It is in the style folder.").arg(m_category).arg(m_edits)
                         : tr("Stopped learning.");
    if (ok && m_alwaysLearn)
        text += QLatin1Char(' ') + tr("Background learning starts again the next time Dafin opens (Settings › Style).");
    setStatus(text);
    emit sessionChanged();
    emit categoriesChanged();
    return ok;
}

void StyleLearner::toggle()
{
    if (m_learning)
        stop();
    else
        start();
}

QString StyleLearner::profileMarkdown(const QString &category) const
{
    return StyleStore(StyleStore::configuredFolder()).markdown(category);
}

int StyleLearner::sessionCount(const QString &category) const
{
    return StyleStore(StyleStore::configuredFolder()).profile(category).value(QStringLiteral("sessions")).toInt();
}

bool StyleLearner::exportStyle(const QUrl &file, bool includeSessions, const QString &category)
{
    QString error;
    const QStringList cats = category.trimmed().isEmpty() ? QStringList() : QStringList{category};
    const bool ok = StyleStore(StyleStore::configuredFolder()).exportTo(pathOf(file), includeSessions, cats, &error);
    setStatus(ok ? tr("Style exported.") : error);
    return ok;
}

bool StyleLearner::exportMarkdown(const QUrl &file, const QString &category)
{
    const QString text = profileMarkdown(category);
    if (text.isEmpty()) {
        setStatus(tr("There is no learned %1 style to export yet.").arg(category));
        return false;
    }
    QFile f(pathOf(file));
    const bool ok = f.open(QIODevice::WriteOnly | QIODevice::Truncate) && f.write(text.toUtf8()) >= 0;
    setStatus(ok ? tr("Style exported as text.") : tr("Could not write the file."));
    return ok;
}

bool StyleLearner::importStyle(const QUrl &file, bool replace)
{
    QString error;
    const int n = StyleStore(StyleStore::configuredFolder()).importFrom(pathOf(file), replace, &error);
    if (n < 0) {
        setStatus(error);
        return false;
    }
    setStatus(tr("Imported %n style category(ies).", nullptr, n));
    emit categoriesChanged();
    emit styleFilesChanged();
    return true;
}

bool StyleLearner::deleteAll()
{
    if (m_learning)
        stop();
    QString error;
    const bool ok = StyleStore(StyleStore::configuredFolder()).deleteAll(&error);
    setStatus(ok ? tr("Learned style deleted.") : error);
    emit categoriesChanged();
    return ok;
}

} // namespace dafin::style

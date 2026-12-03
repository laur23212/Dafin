#include "app/style/StyleLearner.h"

#include "app/editor/AppController.h"
#include "app/style/StyleProfile.h"
#include "app/style/StyleStore.h"

#include <QFile>
#include <QSettings>

#include <cmath>

#include <algorithm>

namespace dafin::style {
namespace {

QString pathOf(const QUrl &url)
{
    return url.isLocalFile() ? url.toLocalFile() : url.toString();
}

} // namespace

StyleLearner::StyleLearner(AppController *app, QObject *parent)
    : QObject(parent), m_app(app)
{
    const QString saved = QSettings().value(QStringLiteral("style/category")).toString();
    m_category = saved.isEmpty() ? QStringLiteral("general") : sanitizeCategory(saved);
}

QStringList StyleLearner::builtInCategories()
{
    return {QStringLiteral("tutorial"),    QStringLiteral("wedding"),     QStringLiteral("event"),
            QStringLiteral("amv"),         QStringLiteral("music-video"), QStringLiteral("documentary"),
            QStringLiteral("cinematic"),   QStringLiteral("commercial"),  QStringLiteral("shorts"),
            QStringLiteral("gaming"),      QStringLiteral("podcast"),     QStringLiteral("vlog"),
            QStringLiteral("youtube-explainer"), QStringLiteral("general")};
}

QStringList StyleLearner::categories() const
{
    QStringList all = builtInCategories();
    for (const QString &c : StyleStore(StyleStore::configuredFolder()).categories())
        if (!all.contains(c))
            all << c;
    if (!all.contains(m_category))
        all << m_category;
    return all;
}

void StyleLearner::setCategory(const QString &category)
{
    const QString cat = sanitizeCategory(category);
    if (cat == m_category)
        return;
    if (m_learning) {
        setStatus(tr("Stop learning first to change the category."));
        return;
    }
    m_category = cat;
    QSettings().setValue(QStringLiteral("style/category"), cat);
    emit categoryChanged();
    emit categoriesChanged();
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
    m_edits = 0;
    m_undos = 0;
    m_lastAction.clear();
    m_actions = {};
    m_markers = {};
    m_lastIndex = m_app->undoIndex();
    m_startedAt = QDateTime::currentDateTimeUtc();
    m_clock.start();
    m_historyConnection = connect(m_app, &AppController::undoHistoryChanged, this, &StyleLearner::onHistoryChanged);
    m_learning = true;
    emit learningChanged();
    emit sessionChanged();
    setStatus(tr("Learning your %1 style. Nothing leaves this computer.").arg(m_category));
    return true;
}

void StyleLearner::onHistoryChanged()
{
    if (!m_learning)
        return;
    const int index = m_app->undoIndex();
    const int delta = index - m_lastIndex;
    m_lastIndex = index;
    if (delta == 0)
        return;
    if (delta < 0) {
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
    if (!m_learning)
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
    disconnect(m_historyConnection);
    m_learning = false;
    emit learningChanged();
    QString error;
    StyleStore store(StyleStore::configuredFolder());
    const bool ok = store.saveSession(m_category, sessionSummary(), &error);
    setStatus(ok ? tr("Saved your %1 style (%2 edits). It is in the style folder.").arg(m_category).arg(m_edits)
                 : tr("Could not save the style: %1").arg(error));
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

#include "app/online/library/providers/FreeMusicArchiveProvider.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QFutureWatcher>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QSaveFile>
#include <QSettings>
#include <QStandardPaths>
#include <QtConcurrent/QtConcurrentRun>

#include <algorithm>
#include <utility>

namespace dafin::assets {

struct FreeMusicArchiveProvider::State
{
    QList<Track> tracks;
    bool loaded = false;
    bool loading = false;
    QList<std::function<void(const ProviderError &)>> waiting;
};

FreeMusicArchiveProvider::FreeMusicArchiveProvider(ProviderContext *context)
    : AssetProvider(context)
    , m_state(std::make_shared<State>())
{
}

FreeMusicArchiveProvider::~FreeMusicArchiveProvider() = default;

ProviderInfo FreeMusicArchiveProvider::info() const
{
    ProviderInfo i;
    i.id = QStringLiteral("fma");
    i.name = QStringLiteral("Free Music Archive");
    i.kinds = {AssetKind::Music};
    i.description = QObject::tr("About 100,000 independent tracks under Creative Commons, searchable by genre, mood and length.");
    i.license = QObject::tr("Creative Commons or public domain (per track)");
    i.homepage = QUrl(QStringLiteral("https://freemusicarchive.org/"));
    i.attributionText = QObject::tr("Music from the Free Music Archive");
    i.attributionUrl = QUrl(QStringLiteral("https://freemusicarchive.org/"));
    i.filterIds = {QStringLiteral("genre"), QStringLiteral("mood"), QStringLiteral("length"), QStringLiteral("commercial")};
    i.responseCacheSeconds = 0; // answered from the local index
    return i;
}

QUrl FreeMusicArchiveProvider::indexUrl()
{
    const QString custom = QSettings().value(QStringLiteral("AssetProviders/fmaIndex")).toString();
    return QUrl(custom.isEmpty()
                    ? QStringLiteral("https://github.com/laur23212/Dafin/releases/download/fma-index/fma-index.tsv.qz")
                    : custom);
}

QString FreeMusicArchiveProvider::localIndexPath()
{
    return QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation) + QStringLiteral("/fma/fma-index.tsv.qz");
}

// ─── the index ───────────────────────────────────────────────────────────────────────────────

QList<FreeMusicArchiveProvider::Track> FreeMusicArchiveProvider::parseIndex(const QByteArray &tsv)
{
    QList<Track> out;
    out.reserve(tsv.count('\n') + 1);
    qsizetype pos = 0;
    while (pos < tsv.size()) {
        qsizetype end = tsv.indexOf('\n', pos);
        if (end < 0)
            end = tsv.size();
        const QByteArray line = tsv.mid(pos, end - pos).trimmed();
        pos = end + 1;
        if (line.isEmpty() || line.startsWith('#'))
            continue;
        const QList<QByteArray> f = line.split('\t');
        if (f.size() < 10)
            continue;
        Track t;
        t.id = QString::fromUtf8(f.at(0));
        t.title = QString::fromUtf8(f.at(1));
        t.artist = QString::fromUtf8(f.at(2));
        t.album = QString::fromUtf8(f.at(3));
        t.genres = QString::fromUtf8(f.at(4)).split(QLatin1Char(','), Qt::SkipEmptyParts);
        t.seconds = f.at(5).toInt();
        t.license = QString::fromUtf8(f.at(6));
        t.commercial = f.at(7) == "1";
        t.moods = QString::fromUtf8(f.at(8)).split(QLatin1Char(','), Qt::SkipEmptyParts);
        t.path = QString::fromUtf8(f.at(9));
        t.listens = f.size() > 10 ? f.at(10).toInt() : 0;
        if (t.id.isEmpty() || t.path.isEmpty())
            continue;
        out.append(t);
    }
    return out;
}

QList<int> FreeMusicArchiveProvider::match(const QList<Track> &tracks, const QString &query, const QVariantMap &filters)
{
    const QString genre = filters.value(QStringLiteral("genre")).toString();
    const QString mood = filters.value(QStringLiteral("mood")).toString();
    const bool commercial = filters.value(QStringLiteral("commercial")).toBool();
    int minS = 0, maxS = 0;
    const bool byLength = lengthRange(filters.value(QStringLiteral("length")).toString(), &minS, &maxS);
    const QStringList words = query.toLower().split(QRegularExpression(QStringLiteral("\\s+")), Qt::SkipEmptyParts);

    struct Hit { int index; int rank; int listens; };
    QList<Hit> hits;
    for (int i = 0; i < tracks.size(); ++i) {
        const Track &t = tracks.at(i);
        if (!genre.isEmpty() && !t.genres.contains(genre))
            continue;
        if (!mood.isEmpty() && !t.moods.contains(mood))
            continue;
        if (commercial && !t.commercial)
            continue;
        if (byLength && (t.seconds < minS || (maxS > 0 && t.seconds >= maxS)))
            continue;
        int rank = 3;
        if (!words.isEmpty()) {
            const QString title = t.title.toLower();
            const QString artist = t.artist.toLower();
            const QString rest = t.album.toLower() + QLatin1Char(' ') + t.genres.join(QLatin1Char(' '));
            bool all = true, inTitle = true, inArtist = true;
            for (const QString &w : words) {
                const bool a = title.contains(w), b = artist.contains(w), c = rest.contains(w);
                all = all && (a || b || c);
                inTitle = inTitle && a;
                inArtist = inArtist && b;
            }
            if (!all)
                continue;
            rank = inTitle ? 0 : inArtist ? 1 : 2;
        }
        hits.append({i, rank, t.listens});
    }
    std::stable_sort(hits.begin(), hits.end(), [](const Hit &a, const Hit &b) {
        return a.rank != b.rank ? a.rank < b.rank : a.listens > b.listens;
    });
    QList<int> out;
    out.reserve(hits.size());
    for (const Hit &h : hits)
        out.append(h.index);
    return out;
}

AssetItem FreeMusicArchiveProvider::toItem(const Track &t)
{
    AssetItem a;
    a.providerId = QStringLiteral("fma");
    a.id = t.id;
    a.kind = AssetKind::Music;
    a.title = t.title;
    a.author = t.artist;
    a.pageUrl = QUrl(QStringLiteral("https://freemusicarchive.org/music/") + t.path);
    a.durationSeconds = t.seconds;
    a.license = t.license;
    const QRegularExpressionMatch m = QRegularExpression(QStringLiteral("^CC ([A-Z-]+) ([0-9.]+)$")).match(t.license);
    if (m.hasMatch())
        a.licenseUrl = QUrl(QStringLiteral("https://creativecommons.org/licenses/%1/%2/")
                                .arg(m.captured(1).toLower(), m.captured(2)));
    else if (t.license.startsWith(QLatin1String("CC0")))
        a.licenseUrl = QUrl(QStringLiteral("https://creativecommons.org/publicdomain/zero/1.0/"));
    a.attribution = QObject::tr("\"%1\" by %2 (Free Music Archive), %3").arg(t.title, t.artist, t.license);
    if (!t.commercial)
        a.attribution += QObject::tr(" — non-commercial use only");
    // No file link in the index: the card asks for it (getAssetDetails) before playing.
    a.extra.insert(QStringLiteral("resolvePreview"), true);
    if (!t.genres.isEmpty())
        a.extra.insert(QStringLiteral("genres"), t.genres);
    if (!t.moods.isEmpty())
        a.extra.insert(QStringLiteral("moods"), t.moods);
    return a;
}

void FreeMusicArchiveProvider::ensureIndex(std::function<void(const ProviderError &)> ready)
{
    const std::shared_ptr<State> state = m_state;
    if (state->loaded) {
        ready(ProviderError::none());
        return;
    }
    state->waiting.append(std::move(ready));
    if (state->loading)
        return;
    state->loading = true;

    // Parsing ~100,000 lines runs off the GUI thread.
    auto parseFile = [state](const QString &path) {
        auto *watcher = new QFutureWatcher<QList<Track>>();
        QObject::connect(watcher, &QFutureWatcher<QList<Track>>::finished, watcher, [state, watcher]() {
            watcher->deleteLater();
            state->tracks = watcher->result();
            state->loading = false;
            state->loaded = !state->tracks.isEmpty();
            const ProviderError error = state->loaded
                ? ProviderError::none()
                : ProviderError::make(ProviderError::Code::BadResponse,
                                      QObject::tr("The Free Music Archive index could not be read."));
            if (!state->loaded)
                QFile::remove(localIndexPath()); // fetched again next time
            const auto waiting = std::exchange(state->waiting, {});
            for (const auto &w : waiting)
                w(error);
        });
        watcher->setFuture(QtConcurrent::run([path]() {
            QFile f(path);
            if (!f.open(QIODevice::ReadOnly))
                return QList<Track>();
            const QByteArray packed = f.readAll();
            // .qz = qCompress: a 4-byte length, then zlib. Plain .tsv is accepted too.
            const QByteArray tsv = path.endsWith(QLatin1String(".qz")) ? qUncompress(packed) : packed;
            return parseIndex(tsv);
        }));
    };

    const QString local = localIndexPath();
    if (QFileInfo::exists(local)) {
        parseFile(local);
        return;
    }
    QNetworkRequest r = makeRequest(indexUrl());
    r.setRawHeader("Accept", "*/*");
    r.setTransferTimeout(60000);
    getBytes(r, [state, local, parseFile](const QByteArray &bytes, const ProviderError &error) {
        ProviderError failure = error;
        if (failure.ok()) {
            QDir().mkpath(QFileInfo(local).absolutePath());
            QSaveFile f(local);
            if (bytes.size() < 64 || !f.open(QIODevice::WriteOnly) || f.write(bytes) != bytes.size() || !f.commit())
                failure = ProviderError::make(ProviderError::Code::Storage,
                                              QObject::tr("The Free Music Archive index could not be saved."));
        }
        if (!failure.ok()) {
            state->loading = false;
            const auto waiting = std::exchange(state->waiting, {});
            for (const auto &w : waiting)
                w(failure);
            return;
        }
        parseFile(local);
    });
}

RequestHandle FreeMusicArchiveProvider::search(const SearchRequest &request, SearchCallback callback)
{
    RequestHandle handle;
    const auto cancelled = handle.flag();
    const std::shared_ptr<State> state = m_state;
    ensureIndex([state, request, callback, cancelled](const ProviderError &error) {
        if (*cancelled)
            return;
        if (!error.ok()) {
            callback({}, error);
            return;
        }
        const QList<int> found = match(state->tracks, request.query.trimmed(), request.filters);
        const int size = qBound(1, request.pageSize, 100);
        const int from = (qMax(1, request.page) - 1) * size;
        SearchPage page;
        for (int i = from; i < found.size() && i < from + size; ++i)
            page.items.append(toItem(state->tracks.at(found.at(i))));
        page.totalResults = int(found.size());
        page.hasMore = from + size < found.size();
        callback(page, ProviderError::none());
    });
    return handle;
}

// ─── the audio, from the track's page ────────────────────────────────────────────────────────

QUrl FreeMusicArchiveProvider::audioFromPage(const QByteArray &html, bool forDownload)
{
    const QString page = QString::fromUtf8(html);
    QUrl stream, file;
    // 1. The player's data: data-track-info="{&quot;fileUrl&quot;:…}".
    const QRegularExpression info(QStringLiteral("data-track-info=(?:\"([^\"]*)\"|'([^']*)')"));
    for (auto it = info.globalMatch(page); it.hasNext();) {
        const QRegularExpressionMatch m = it.next();
        QString json = m.captured(1).isEmpty() ? m.captured(2) : m.captured(1);
        json.replace(QLatin1String("&quot;"), QLatin1String("\"")).replace(QLatin1String("&amp;"), QLatin1String("&"))
            .replace(QLatin1String("&#039;"), QLatin1String("'"));
        const QJsonObject o = QJsonDocument::fromJson(json.toUtf8()).object();
        if (stream.isEmpty())
            stream = QUrl(o.value(QStringLiteral("fileUrl")).toString());
        if (file.isEmpty())
            file = QUrl(o.value(QStringLiteral("downloadUrl")).toString());
        if (!stream.isEmpty())
            break;
    }
    // 2. Any MP3 on FMA's file server.
    if (stream.isEmpty()) {
        const QRegularExpressionMatch m = QRegularExpression(
            QStringLiteral("https?://files\\.freemusicarchive\\.org/[^\"'\\s<>]+?\\.mp3[^\"'\\s<>]*")).match(page);
        if (m.hasMatch())
            stream = QUrl(m.captured(0).replace(QLatin1String("&amp;"), QLatin1String("&")));
    }
    // 3. The page's own download link.
    if (file.isEmpty()) {
        const QRegularExpressionMatch m = QRegularExpression(
            QStringLiteral("href=\"((?:https://freemusicarchive\\.org)?/track/[^\"]+/download/?)\"")).match(page);
        if (m.hasMatch()) {
            QString link = m.captured(1);
            if (link.startsWith(QLatin1Char('/')))
                link.prepend(QStringLiteral("https://freemusicarchive.org"));
            file = QUrl(link);
        }
    }
    for (QUrl *u : {&stream, &file}) {
        if (u->scheme() == QLatin1String("http"))
            u->setScheme(QStringLiteral("https"));
    }
    if (forDownload)
        return file.isValid() && !file.isEmpty() ? file : stream;
    return stream.isValid() && !stream.isEmpty() ? stream : file;
}

RequestHandle FreeMusicArchiveProvider::resolve(const AssetItem &item, bool forDownload,
                                                std::function<void(const QUrl &, const ProviderError &)> done)
{
    QNetworkRequest r = makeRequest(item.pageUrl);
    r.setRawHeader("Accept", "text/html");
    return getBytes(r, [forDownload, done](const QByteArray &html, const ProviderError &error) {
        if (!error.ok()) {
            done({}, error.code == ProviderError::Code::NotFound
                         ? ProviderError::make(ProviderError::Code::NotFound,
                                               QObject::tr("This track is no longer on the Free Music Archive."))
                         : error);
            return;
        }
        const QUrl audio = audioFromPage(html, forDownload);
        if (audio.isEmpty())
            done({}, ProviderError::make(ProviderError::Code::NotFound,
                                         QObject::tr("The Free Music Archive page of this track offers no file to play or download.")));
        else
            done(audio, ProviderError::none());
    });
}

RequestHandle FreeMusicArchiveProvider::getAssetDetails(const AssetItem &item, DetailsCallback callback)
{
    return resolve(item, false, [item, callback](const QUrl &audio, const ProviderError &error) {
        AssetItem detailed = item;
        if (error.ok())
            detailed.previewUrl = audio;
        callback(detailed, error);
    });
}

RequestHandle FreeMusicArchiveProvider::download(const AssetItem &item, DownloadSpecCallback callback)
{
    return resolve(item, true, [this, item, callback](const QUrl &audio, const ProviderError &error) {
        if (!error.ok()) {
            callback({}, error);
            return;
        }
        DownloadSpec spec = fileSpec(item, audio);
        spec.suggestedFileName = util::safeFileName(item.author + QStringLiteral(" - ") + item.title)
                               + QStringLiteral(" [fma ") + item.id + QStringLiteral("].mp3");
        callback(spec, ProviderError::none());
    });
}

} // namespace dafin::assets

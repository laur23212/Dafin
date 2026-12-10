#include "app/online/fonts/GoogleFonts.h"

#include "engine/packages/assets/FontCatalog.h"

#include <QDir>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QSaveFile>
#include <QStandardPaths>
#include <QTemporaryDir>

#include <algorithm>
#include <memory>

namespace dafin::fonts {

namespace {
const QString kApi = QStringLiteral("https://api.fontsource.org/v1/fonts");
constexpr qint64 kMaxFontBytes = 40LL * 1024 * 1024; // the biggest Google families are a few MB

QNetworkRequest request(const QUrl &url)
{
    QNetworkRequest r(url);
    r.setRawHeader("User-Agent", "Dafin (video editor)");
    r.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);
    r.setTransferTimeout(30000);
    return r;
}
} // namespace

GoogleFonts::GoogleFonts(QObject *parent) : QObject(parent), m_network(new QNetworkAccessManager(this)) {}

QList<GoogleFonts::Entry> GoogleFonts::parseList(const QJsonDocument &doc)
{
    QList<Entry> out;
    for (const QJsonValue &v : doc.array()) {
        const QJsonObject o = v.toObject();
        const QString type = o.value(QStringLiteral("type")).toString();
        if (!type.isEmpty() && type != QLatin1String("google"))
            continue; // Fontsource also carries other foundries; only Google's are offered
        Entry e;
        e.id = o.value(QStringLiteral("id")).toString();
        e.family = o.value(QStringLiteral("family")).toString();
        if (e.id.isEmpty() || e.family.isEmpty())
            continue;
        e.category = o.value(QStringLiteral("category")).toString();
        e.defSubset = o.value(QStringLiteral("defSubset")).toString(QStringLiteral("latin"));
        for (const QJsonValue &w : o.value(QStringLiteral("weights")).toArray())
            e.weights.append(w.toInt());
        for (const QJsonValue &s : o.value(QStringLiteral("styles")).toArray())
            e.styles.append(s.toString());
        out.append(e);
    }
    return out;
}

GoogleFonts::Entry GoogleFonts::findMatch(const QList<Entry> &all, const QString &typed)
{
    const QString needle = typed.simplified().toLower();
    Entry best;
    if (needle.isEmpty())
        return best;
    for (const Entry &e : all) {
        const QString name = e.family.toLower();
        if (name == needle)
            return e;
        if (name.startsWith(needle) && (best.id.isEmpty() || e.family.size() < best.family.size()))
            best = e;
    }
    return best;
}

QList<GoogleFonts::File> GoogleFonts::chooseFiles(const QJsonDocument &detail, int maxFiles)
{
    const QJsonObject root = detail.object();
    const QString id = root.value(QStringLiteral("id")).toString();
    QString subset = root.value(QStringLiteral("defSubset")).toString(QStringLiteral("latin"));
    const QJsonObject variants = root.value(QStringLiteral("variants")).toObject();
    struct Face
    {
        int weight;
        bool italic;
        File file;
    };
    QList<Face> faces;
    for (auto w = variants.begin(); w != variants.end(); ++w) {
        bool ok = false;
        const int weight = w.key().toInt(&ok);
        if (!ok)
            continue;
        const QJsonObject styles = w.value().toObject();
        for (auto s = styles.begin(); s != styles.end(); ++s) {
            const QJsonObject subsets = s.value().toObject();
            QJsonObject chosen = subsets.value(subset).toObject();
            if (chosen.isEmpty())
                chosen = subsets.value(QStringLiteral("latin")).toObject();
            const QUrl url(chosen.value(QStringLiteral("url")).toObject().value(QStringLiteral("ttf")).toString());
            if (url.scheme() != QLatin1String("https") || url.host().isEmpty())
                continue; // a family with no .ttf for its subset is skipped, not guessed
            Face f;
            f.weight = weight;
            f.italic = s.key() == QLatin1String("italic");
            f.file.url = url;
            f.file.name = QStringLiteral("%1-%2-%3.ttf").arg(id).arg(weight).arg(s.key());
            faces.append(f);
        }
    }
    // Upright before italic; among those 400 and 700 first so a cap keeps the useful ones.
    const auto rank = [](const Face &f) {
        const int common = (f.weight == 400) ? 0 : (f.weight == 700) ? 1 : 2;
        return (f.italic ? 100 : 0) + common * 10;
    };
    std::sort(faces.begin(), faces.end(), [&](const Face &a, const Face &b) {
        return rank(a) != rank(b) ? rank(a) < rank(b) : a.weight < b.weight;
    });
    QList<File> out;
    for (const Face &f : faces) {
        if (out.size() >= maxFiles)
            break;
        out.append(f.file);
    }
    return out;
}

void GoogleFonts::ensureLoaded()
{
    if (m_loaded || m_loading)
        return;
    m_loading = true;
    QNetworkReply *reply = m_network->get(request(QUrl(kApi + QStringLiteral("?type=google"))));
    connect(reply, &QNetworkReply::finished, this, [this, reply]() {
        reply->deleteLater();
        m_loading = false;
        if (reply->error() != QNetworkReply::NoError)
            return; // tried again the next time the picker opens
        m_entries = parseList(QJsonDocument::fromJson(reply->readAll()));
        m_loaded = !m_entries.isEmpty();
        if (m_loaded)
            emit listLoaded();
    });
}

GoogleFonts::Entry GoogleFonts::match(const QString &typed) const
{
    return findMatch(m_entries, typed);
}

void GoogleFonts::install(const QString &typed)
{
    if (m_busy)
        return;
    const Entry entry = match(typed);
    if (entry.id.isEmpty()) {
        emit failed(m_loaded ? tr("Google Fonts has no family called \"%1\".").arg(typed.simplified())
                             : tr("The Google Fonts list is still loading. Try again in a moment."));
        return;
    }
    m_busy = true;
    // The id is a slug from the API; it only ever goes into a URL path after being percent-encoded.
    QNetworkReply *reply = m_network->get(request(QUrl(kApi + QLatin1Char('/') + QString::fromUtf8(QUrl::toPercentEncoding(entry.id)))));
    connect(reply, &QNetworkReply::finished, this, [this, reply, entry]() {
        reply->deleteLater();
        if (reply->error() != QNetworkReply::NoError) {
            m_busy = false;
            emit failed(tr("Could not reach Google Fonts. Check your connection."));
            return;
        }
        const QList<File> files = chooseFiles(QJsonDocument::fromJson(reply->readAll()));
        if (files.isEmpty()) {
            m_busy = false;
            emit failed(tr("Google Fonts offers no downloadable files for %1.").arg(entry.family));
            return;
        }
        // The files wait in a temporary folder until every one has arrived, then go into the store.
        auto dir = std::make_shared<QTemporaryDir>();
        if (!dir->isValid()) {
            m_busy = false;
            emit failed(tr("Could not save the font. Is the disk full?"));
            return;
        }
        fetchNext(entry.family, files, 0, dir, std::make_shared<QStringList>());
    });
}

void GoogleFonts::fetchNext(const QString &family, const QList<File> &files, int index,
                            const std::shared_ptr<QTemporaryDir> &dir, const std::shared_ptr<QStringList> &done)
{
    if (index >= files.size()) {
        m_busy = false;
        QStringList families;
        for (const QString &path : *done) {
            QString error;
            for (const QString &f : ::importUserFontFile(path, &error)) {
                if (!families.contains(f))
                    families.append(f);
            }
        }
        if (families.isEmpty())
            emit failed(tr("%1 could not be installed.").arg(family));
        else
            emit installed(families);
        return;
    }
    QNetworkReply *reply = m_network->get(request(files.at(index).url));
    connect(reply, &QNetworkReply::finished, this, [this, reply, family, files, index, dir, done]() {
        reply->deleteLater();
        const QByteArray body = reply->error() == QNetworkReply::NoError ? reply->readAll() : QByteArray();
        if (body.isEmpty() || body.size() > kMaxFontBytes) {
            m_busy = false;
            emit failed(tr("Downloading %1 was interrupted. Check your connection.").arg(family));
            return;
        }
        const QString path = dir->path() + QLatin1Char('/') + QFileInfo(files.at(index).name).fileName();
        QSaveFile file(path);
        if (!file.open(QIODevice::WriteOnly) || file.write(body) != body.size() || !file.commit()) {
            m_busy = false;
            emit failed(tr("Could not save the font. Is the disk full?"));
            return;
        }
        done->append(path);
        fetchNext(family, files, index + 1, dir, done);
    });
}

} // namespace dafin::fonts

#include "app/style/StyleDriveClient.h"

#include "app/style/StyleProfile.h"
#include "app/style/StyleStore.h"
#include "app/style/StyleSyncPlan.h"

#include <QCoreApplication>
#include <QCryptographicHash>
#include <QEventLoop>
#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QSet>
#include <QTimer>
#include <QUrl>
#include <QUrlQuery>

#include <algorithm>

namespace dafin::style {
namespace {

constexpr int kTransferTimeoutMs = 30000;
constexpr qint64 kMaxSessionBytes = 1024 * 1024; // a session summary is a few KB; anything bigger is not one

// The real endpoints. A test build can point them at a local fake (see tests/tst_mcp.cpp).
struct Endpoints
{
    QString token = QStringLiteral("https://oauth2.googleapis.com/token");
    QString files = QStringLiteral("https://www.googleapis.com/drive/v3/files");
    QString upload = QStringLiteral("https://www.googleapis.com/upload/drive/v3/files");
};

Endpoints endpoints()
{
    Endpoints e;
#ifdef DAFIN_STYLE_DRIVE_TESTING
    const QString base = qEnvironmentVariable("DAFIN_STYLE_DRIVE_TEST_BASE");
    if (!base.isEmpty()) {
        e.token = base + QStringLiteral("/token");
        e.files = base + QStringLiteral("/drive/v3/files");
        e.upload = base + QStringLiteral("/upload/drive/v3/files");
    }
#endif
    return e;
}

const QString kFolderMime = QStringLiteral("application/vnd.google-apps.folder");

struct Entry
{
    QString id;
    QString name;
    QString mime;
    QString md5;
    qint64 size = 0;
    bool isFolder() const { return mime == kFolderMime; }
};

struct Http
{
    int status = 0;
    QByteArray body;
    QString transportError;
    bool ok() const { return status >= 200 && status < 300; }
};

// What Google says went wrong, from either error shape it uses.
QString googleMessage(const QByteArray &body)
{
    const QJsonObject o = QJsonDocument::fromJson(body).object();
    const QJsonValue err = o.value(QStringLiteral("error"));
    if (err.isObject())
        return err.toObject().value(QStringLiteral("message")).toString();
    const QString desc = o.value(QStringLiteral("error_description")).toString();
    return desc.isEmpty() ? err.toString() : desc;
}

class DriveClient
{
public:
    DriveClient(const DriveSyncJob &job, const std::atomic_bool &cancel)
        : m_job(job), m_cancel(cancel), m_ep(endpoints())
    {
    }

    DriveSyncResult run();

private:
    bool cancelled() const { return m_cancel.load(); }
    bool fail(const QString &text)
    {
        if (m_error.isEmpty())
            m_error = text;
        return false;
    }
    bool failHttp(const Http &h);

    Http request(const QByteArray &verb, const QUrl &url, const QByteArray &contentType = {},
                 const QByteArray &body = {}, qint64 maxBytes = 4 * 1024 * 1024);
    bool refreshAccessToken();
    bool list(const QString &parentId, QList<Entry> *out);
    bool createFolder(const QString &parentId, const QString &name, QString *id);
    bool findOrCreateFolder(const QString &parentId, const QString &name, QList<Entry> *siblings, QString *id,
                            bool settle);
    bool createFile(const QString &parentId, const QString &name, const QByteArray &content);
    bool updateFile(const QString &id, const QByteArray &content);
    bool download(const QString &id, QByteArray *bytes);

    DriveSyncJob m_job;
    const std::atomic_bool &m_cancel;
    Endpoints m_ep;
    QNetworkAccessManager m_nam;
    QByteArray m_token;
    QString m_error;
    bool m_authLost = false;
    DriveSyncResult m_result;
};

bool DriveClient::failHttp(const Http &h)
{
    if (cancelled())
        return fail(QCoreApplication::translate("StyleDriveSync", "Stopped."));
    if (h.status == 0)
        return fail(QCoreApplication::translate("StyleDriveSync", "Could not reach Google (%1).").arg(h.transportError));
    const QString detail = googleMessage(h.body);
    if (h.status == 429 || h.status >= 500)
        return fail(QCoreApplication::translate("StyleDriveSync", "Google Drive is busy (error %1). Dafin will try again later.").arg(h.status));
    if (h.status == 403 && detail.contains(QLatin1String("has not been used"), Qt::CaseInsensitive))
        return fail(QCoreApplication::translate("StyleDriveSync", "The Google Drive API is not turned on for your Google Cloud project. Turn it on in the Google Cloud console, wait a minute, and try again."));
    return fail(QCoreApplication::translate("StyleDriveSync", "Google Drive refused the request (error %1): %2").arg(h.status).arg(detail));
}

Http DriveClient::request(const QByteArray &verb, const QUrl &url, const QByteArray &contentType,
                          const QByteArray &body, qint64 maxBytes)
{
    Http out;
    for (int attempt = 0; attempt < 2; ++attempt) {
        if (cancelled()) {
            out.transportError = QCoreApplication::translate("StyleDriveSync", "Stopped.");
            return out;
        }
        QNetworkRequest req(url);
        req.setTransferTimeout(kTransferTimeoutMs);
        req.setRawHeader("Authorization", "Bearer " + m_token);
        if (!contentType.isEmpty())
            req.setHeader(QNetworkRequest::ContentTypeHeader, contentType);

        QNetworkReply *reply = nullptr;
        if (verb == "GET")
            reply = m_nam.get(req);
        else if (verb == "POST")
            reply = m_nam.post(req, body);
        else
            reply = m_nam.sendCustomRequest(req, verb, body);

        QEventLoop loop;
        QObject::connect(reply, &QNetworkReply::finished, &loop, &QEventLoop::quit);
        QObject::connect(reply, &QNetworkReply::downloadProgress, &loop, [reply, maxBytes](qint64 got, qint64) {
            if (got > maxBytes)
                reply->abort();
        });
        QTimer poll;
        poll.setInterval(200);
        QObject::connect(&poll, &QTimer::timeout, &loop, [&] {
            if (cancelled())
                reply->abort();
        });
        poll.start();
        loop.exec();
        poll.stop();

        out = Http();
        out.status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        out.body = reply->readAll();
        if (out.status == 0)
            out.transportError = reply->errorString();
        delete reply;

        // The access token lasts about an hour; a long sync can outlive it. Refresh once and retry.
        if (out.status == 401 && attempt == 0 && refreshAccessToken())
            continue;
        return out;
    }
    return out;
}

bool DriveClient::refreshAccessToken()
{
    if (cancelled())
        return fail(QCoreApplication::translate("StyleDriveSync", "Stopped."));
    QUrlQuery form;
    form.addQueryItem(QStringLiteral("client_id"), m_job.clientId);
    form.addQueryItem(QStringLiteral("client_secret"), m_job.clientSecret);
    form.addQueryItem(QStringLiteral("refresh_token"), m_job.refreshToken);
    form.addQueryItem(QStringLiteral("grant_type"), QStringLiteral("refresh_token"));

    QNetworkRequest req{QUrl(m_ep.token)};
    req.setTransferTimeout(kTransferTimeoutMs);
    req.setHeader(QNetworkRequest::ContentTypeHeader, QByteArrayLiteral("application/x-www-form-urlencoded"));
    QNetworkReply *reply = m_nam.post(req, form.toString(QUrl::FullyEncoded).toUtf8());
    QEventLoop loop;
    QObject::connect(reply, &QNetworkReply::finished, &loop, &QEventLoop::quit);
    QTimer poll;
    poll.setInterval(200);
    QObject::connect(&poll, &QTimer::timeout, &loop, [&] {
        if (cancelled())
            reply->abort();
    });
    poll.start();
    loop.exec();
    poll.stop();

    Http h;
    h.status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    h.body = reply->readAll();
    if (h.status == 0)
        h.transportError = reply->errorString();
    delete reply;

    if (h.ok()) {
        const QString token = QJsonDocument::fromJson(h.body).object().value(QStringLiteral("access_token")).toString();
        if (!token.isEmpty()) {
            m_token = token.toUtf8();
            return true;
        }
        return fail(QCoreApplication::translate("StyleDriveSync", "Google did not return an access token."));
    }
    const QString code = QJsonDocument::fromJson(h.body).object().value(QStringLiteral("error")).toString();
    if (h.status == 400 && code == QLatin1String("invalid_grant")) {
        m_authLost = true;
        return fail(QCoreApplication::translate("StyleDriveSync", "Google Drive access has ended: it was taken back, or it expired. If your Google Cloud app is still in Testing, Google ends it after 7 days. Connect again in Settings › Style."));
    }
    if (code == QLatin1String("invalid_client")) {
        m_authLost = true;
        return fail(QCoreApplication::translate("StyleDriveSync", "Google does not accept this Client ID and secret. Check them in Settings › Style."));
    }
    return failHttp(h);
}

bool DriveClient::list(const QString &parentId, QList<Entry> *out)
{
    QString pageToken;
    do {
        QUrl url(m_ep.files);
        QUrlQuery q;
        q.addQueryItem(QStringLiteral("q"), QStringLiteral("'%1' in parents and trashed=false")
                                                .arg(sync::escapeQueryValue(parentId)));
        q.addQueryItem(QStringLiteral("fields"),
                       QStringLiteral("nextPageToken,files(id,name,mimeType,md5Checksum,size)"));
        q.addQueryItem(QStringLiteral("pageSize"), QStringLiteral("1000"));
        q.addQueryItem(QStringLiteral("orderBy"), QStringLiteral("createdTime"));
        q.addQueryItem(QStringLiteral("spaces"), QStringLiteral("drive"));
        if (!pageToken.isEmpty())
            q.addQueryItem(QStringLiteral("pageToken"), pageToken);
        url.setQuery(q);
        const Http h = request("GET", url);
        if (!h.ok())
            return failHttp(h);
        const QJsonObject o = QJsonDocument::fromJson(h.body).object();
        for (const QJsonValue &v : o.value(QStringLiteral("files")).toArray()) {
            const QJsonObject f = v.toObject();
            Entry e;
            e.id = f.value(QStringLiteral("id")).toString();
            e.name = f.value(QStringLiteral("name")).toString();
            e.mime = f.value(QStringLiteral("mimeType")).toString();
            e.md5 = f.value(QStringLiteral("md5Checksum")).toString();
            e.size = f.value(QStringLiteral("size")).toString().toLongLong(); // Drive sends sizes as strings
            if (!e.id.isEmpty())
                out->append(e);
        }
        pageToken = o.value(QStringLiteral("nextPageToken")).toString();
    } while (!pageToken.isEmpty() && !cancelled());
    return true;
}

bool DriveClient::createFolder(const QString &parentId, const QString &name, QString *id)
{
    QUrl url(m_ep.files);
    url.setQuery(QStringLiteral("fields=id"));
    const QJsonObject meta{{QStringLiteral("name"), name},
                           {QStringLiteral("mimeType"), kFolderMime},
                           {QStringLiteral("parents"), QJsonArray{parentId}}};
    const Http h = request("POST", url, "application/json; charset=UTF-8", QJsonDocument(meta).toJson(QJsonDocument::Compact));
    if (!h.ok())
        return failHttp(h);
    *id = QJsonDocument::fromJson(h.body).object().value(QStringLiteral("id")).toString();
    return !id->isEmpty() || fail(QCoreApplication::translate("StyleDriveSync", "Google Drive did not return the new folder."));
}

// `siblings` are the entries of the parent, listed by the caller. With `settle`, a folder that had
// to be created is looked for again afterwards and the oldest of that name wins, so two computers
// that connect at the same moment end up in the same folder.
bool DriveClient::findOrCreateFolder(const QString &parentId, const QString &name, QList<Entry> *siblings,
                                     QString *id, bool settle)
{
    auto find = [&](const QList<Entry> &entries) {
        for (const Entry &e : entries)
            if (e.isFolder() && e.name == name)
                return e.id;
        return QString();
    };
    *id = find(*siblings);
    if (!id->isEmpty())
        return true;
    if (!createFolder(parentId, name, id))
        return false;
    if (settle) {
        QList<Entry> again;
        if (!list(parentId, &again))
            return false;
        const QString oldest = find(again);
        if (!oldest.isEmpty())
            *id = oldest;
    }
    return true;
}

bool DriveClient::createFile(const QString &parentId, const QString &name, const QByteArray &content)
{
    QUrl url(m_ep.upload);
    url.setQuery(QStringLiteral("uploadType=multipart&fields=id"));
    const QJsonObject meta{{QStringLiteral("name"), name},
                           {QStringLiteral("mimeType"), QStringLiteral("application/json")},
                           {QStringLiteral("parents"), QJsonArray{parentId}}};
    const QByteArray boundary = sync::makeBoundary();
    const Http h = request("POST", url, "multipart/related; boundary=" + boundary,
                           sync::multipartRelated(QJsonDocument(meta).toJson(QJsonDocument::Compact), content, boundary));
    return h.ok() || failHttp(h);
}

bool DriveClient::updateFile(const QString &id, const QByteArray &content)
{
    QUrl url(m_ep.upload + QLatin1Char('/') + id);
    url.setQuery(QStringLiteral("uploadType=media&fields=id"));
    const Http h = request("PATCH", url, "application/json", content);
    return h.ok() || failHttp(h);
}

bool DriveClient::download(const QString &id, QByteArray *bytes)
{
    QUrl url(m_ep.files + QLatin1Char('/') + id);
    url.setQuery(QStringLiteral("alt=media"));
    const Http h = request("GET", url, {}, {}, kMaxSessionBytes);
    if (!h.ok())
        return failHttp(h);
    *bytes = h.body;
    return true;
}

DriveSyncResult DriveClient::run()
{
    m_result = DriveSyncResult();
    m_result.folder = m_job.folder;

    auto finish = [&](bool ok) {
        m_result.ok = ok;
        m_result.cancelled = cancelled();
        m_result.authLost = m_authLost;
        m_result.error = ok ? QString() : m_error;
        return m_result;
    };

    if (!refreshAccessToken())
        return finish(false);

    // Dafin_my_style/ in the Drive's top level, then profiles/ and sessions/ inside it.
    QList<Entry> top;
    if (!list(QStringLiteral("root"), &top))
        return finish(false);
    QString rootId;
    if (!findOrCreateFolder(QStringLiteral("root"), sync::rootFolderName(), &top, &rootId, true))
        return finish(false);
    QList<Entry> inRoot;
    if (!list(rootId, &inRoot))
        return finish(false);
    QString profilesId, sessionsId;
    if (!findOrCreateFolder(rootId, QStringLiteral("profiles"), &inRoot, &profilesId, false)
        || !findOrCreateFolder(rootId, QStringLiteral("sessions"), &inRoot, &sessionsId, false))
        return finish(false);

    QList<Entry> remoteProfiles, remoteCategoryFolders;
    if (!list(profilesId, &remoteProfiles) || !list(sessionsId, &remoteCategoryFolders))
        return finish(false);
    QHash<QString, QString> categoryFolder; // category -> folder id in Drive
    for (const Entry &e : std::as_const(remoteCategoryFolders))
        if (e.isFolder() && style::sanitizeCategory(e.name) == e.name && !categoryFolder.contains(e.name))
            categoryFolder.insert(e.name, e.id);

    const StyleStore local(m_job.folder);
    QStringList categories = local.categories() + local.sessionCategories() + categoryFolder.keys();
    categories.removeDuplicates();
    std::sort(categories.begin(), categories.end());

    for (const QString &cat : std::as_const(categories)) {
        if (cancelled())
            return finish(false);
        if (style::sanitizeCategory(cat) != cat)
            continue; // a folder in the style folder that is not one of ours

        QHash<QString, Entry> remoteByName;
        if (categoryFolder.contains(cat)) {
            QList<Entry> files;
            if (!list(categoryFolder.value(cat), &files))
                return finish(false);
            for (const Entry &e : std::as_const(files))
                if (!e.isFolder() && sync::isSafeSessionName(e.name))
                    remoteByName.insert(e.name, e);
        }
        const sync::Plan plan = sync::planSessions(local.sessionNames(cat), remoteByName.keys());

        for (const QString &name : plan.upload) {
            if (cancelled())
                return finish(false);
            const QByteArray bytes = local.sessionBytes(cat, name);
            if (bytes.isEmpty())
                continue;
            if (!categoryFolder.contains(cat)) {
                QString id;
                if (!createFolder(sessionsId, cat, &id))
                    return finish(false);
                categoryFolder.insert(cat, id);
            }
            if (!createFile(categoryFolder.value(cat), name, bytes))
                return finish(false);
            ++m_result.uploaded;
        }

        for (const QString &name : plan.download) {
            if (cancelled())
                return finish(false);
            const Entry &e = remoteByName.value(name);
            if (e.size > kMaxSessionBytes)
                continue;
            QByteArray bytes;
            if (!download(e.id, &bytes))
                return finish(false);
            m_result.downloads.append({cat, name, bytes});
        }
    }

    // A readable copy of each profile, rewritten only when it changed (Drive's own checksum says).
    QHash<QString, Entry> profileByName;
    for (const Entry &e : std::as_const(remoteProfiles))
        if (!e.isFolder() && !profileByName.contains(e.name))
            profileByName.insert(e.name, e);
    for (const QString &cat : local.categories()) {
        if (cancelled())
            return finish(false);
        const QByteArray bytes = local.profileBytes(cat);
        if (bytes.isEmpty())
            continue;
        const QString file = cat + QStringLiteral(".json");
        const Entry remote = profileByName.value(file);
        if (!remote.id.isEmpty()) {
            if (remote.md5 == QString::fromLatin1(QCryptographicHash::hash(bytes, QCryptographicHash::Md5).toHex()))
                continue;
            if (!updateFile(remote.id, bytes))
                return finish(false);
        } else if (!createFile(profilesId, file, bytes)) {
            return finish(false);
        }
        ++m_result.uploaded;
    }
    return finish(true);
}

} // namespace

DriveSyncResult runDriveSync(const DriveSyncJob &job, const std::atomic_bool &cancel)
{
    DriveClient client(job, cancel);
    return client.run();
}

} // namespace dafin::style

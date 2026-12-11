// Dafin: the Google Drive style sync. The pure helpers, the style store's "session from another
// computer" path, and the whole sync run against a fake Drive that lives in this test: two style
// folders stand for two laptops, and the real client talks to the fake over HTTP on this machine.
#include "app/style/StyleDriveClient.h"
#include "app/style/StyleProfile.h"
#include "app/style/StyleStore.h"
#include "app/style/StyleSyncPlan.h"

#include <QCryptographicHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMap>
#include <QRegularExpression>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTemporaryDir>
#include <QtTest>

using namespace dafin::style;

namespace {

QByteArray jsonBytes(const QJsonObject &o)
{
    return QJsonDocument(o).toJson(QJsonDocument::Compact);
}

QJsonObject session(int edits)
{
    return QJsonObject{{QStringLiteral("minutes"), 5.0},
                       {QStringLiteral("edits"), edits},
                       {QStringLiteral("undos"), 0},
                       {QStringLiteral("actions"), QJsonObject{{QStringLiteral("cut"), edits}}},
                       {QStringLiteral("timeline"),
                        QJsonObject{{QStringLiteral("shotCount"), 3}, {QStringLiteral("avgShotSec"), 2.0}}}};
}

QList<QByteArray> splitOn(const QByteArray &data, const QByteArray &sep)
{
    QList<QByteArray> out;
    qsizetype from = 0;
    for (;;) {
        const qsizetype i = data.indexOf(sep, from);
        if (i < 0) {
            out << data.mid(from);
            return out;
        }
        out << data.mid(from, i - from);
        from = i + sep.size();
    }
}

// The part of Google Drive's v3 API that the client uses, kept in memory.
class FakeDrive : public QObject
{
public:
    struct Node
    {
        QString id, name, parent, mime;
        QByteArray content;
        bool folder() const { return mime == QLatin1String("application/vnd.google-apps.folder"); }
    };

    QMap<QString, Node> nodes;
    QString goodRefreshToken = QStringLiteral("rt-1");
    int requestCount = 0;
    int tokenRequests = 0;
    int failNextWith = 0; // answer the next Drive call with this status

    bool start()
    {
        connect(&m_server, &QTcpServer::newConnection, this, [this] {
            while (QTcpSocket *s = m_server.nextPendingConnection()) {
                connect(s, &QTcpSocket::readyRead, this, [this, s] { onData(s); });
                connect(s, &QTcpSocket::disconnected, s, &QObject::deleteLater);
            }
        });
        return m_server.listen(QHostAddress::LocalHost, 0);
    }
    QString base() const { return QStringLiteral("http://127.0.0.1:%1").arg(m_server.serverPort()); }

    QList<Node> children(const QString &parent) const
    {
        QList<Node> out;
        for (const Node &n : nodes)
            if (n.parent == parent)
                out << n;
        return out;
    }
    QString find(const QString &parent, const QString &name) const
    {
        for (const Node &n : nodes)
            if (n.parent == parent && n.name == name)
                return n.id;
        return {};
    }
    // Puts a file straight into Drive, as another computer (or a stranger) would have.
    QString put(const QString &parent, const QString &name, const QByteArray &content, bool folder = false)
    {
        Node n;
        n.id = QStringLiteral("id%1").arg(++m_next);
        n.name = name;
        n.parent = parent;
        n.mime = folder ? QStringLiteral("application/vnd.google-apps.folder") : QStringLiteral("application/json");
        n.content = content;
        nodes.insert(n.id, n);
        return n.id;
    }

private:
    void reply(QTcpSocket *s, int status, const QByteArray &body)
    {
        s->write("HTTP/1.1 " + QByteArray::number(status) + " X\r\nContent-Type: application/json\r\nContent-Length: "
                 + QByteArray::number(body.size()) + "\r\nConnection: close\r\n\r\n" + body);
        s->disconnectFromHost();
    }

    void onData(QTcpSocket *s)
    {
        QByteArray buf = s->property("buf").toByteArray() + s->readAll();
        s->setProperty("buf", buf);
        const qsizetype headEnd = buf.indexOf("\r\n\r\n");
        if (headEnd < 0)
            return;
        const QByteArray head = buf.left(headEnd);
        qsizetype length = 0;
        QByteArray contentType;
        for (const QByteArray &line : splitOn(head, "\r\n")) {
            if (line.toLower().startsWith("content-length:"))
                length = line.mid(15).trimmed().toLongLong();
            if (line.toLower().startsWith("content-type:"))
                contentType = line.mid(13).trimmed();
        }
        const QByteArray body = buf.mid(headEnd + 4);
        if (body.size() < length)
            return;
        s->setProperty("buf", QByteArray());
        const QList<QByteArray> first = splitOn(splitOn(head, "\r\n").first(), " ");
        handle(s, first.at(0), QUrl(QStringLiteral("http://x") + QString::fromLatin1(first.at(1))), contentType, body.left(length));
    }

    void handle(QTcpSocket *s, const QByteArray &method, const QUrl &url, const QByteArray &contentType,
                const QByteArray &body)
    {
        ++requestCount;
        const QString path = url.path();
        const QUrlQuery q(url);

        if (path == QLatin1String("/token")) {
            ++tokenRequests;
            const QUrlQuery form(QString::fromUtf8(body));
            if (form.queryItemValue(QStringLiteral("refresh_token")) != goodRefreshToken)
                return reply(s, 400, R"({"error":"invalid_grant","error_description":"Token has been expired or revoked."})");
            return reply(s, 200, R"({"access_token":"access-1","expires_in":3599})");
        }
        if (failNextWith != 0) {
            const int code = std::exchange(failNextWith, 0);
            return reply(s, code, R"({"error":{"message":"fake failure"}})");
        }

        static const QRegularExpression filePath(QStringLiteral("^(?:/upload)?/drive/v3/files(?:/([^/]+))?$"));
        const QRegularExpressionMatch m = filePath.match(path);
        if (!m.hasMatch())
            return reply(s, 404, "{}");
        const QString id = m.captured(1);
        const bool upload = path.startsWith(QLatin1String("/upload"));

        if (method == "GET" && id.isEmpty()) {
            static const QRegularExpression parentRe(QStringLiteral("'([^']*)' in parents"));
            const QString parent = parentRe.match(q.queryItemValue(QStringLiteral("q"), QUrl::FullyDecoded)).captured(1);
            QJsonArray files;
            for (const Node &n : children(parent)) {
                QJsonObject f{{QStringLiteral("id"), n.id}, {QStringLiteral("name"), n.name}, {QStringLiteral("mimeType"), n.mime}};
                if (!n.folder()) {
                    f.insert(QStringLiteral("md5Checksum"),
                             QString::fromLatin1(QCryptographicHash::hash(n.content, QCryptographicHash::Md5).toHex()));
                    f.insert(QStringLiteral("size"), QString::number(n.content.size()));
                }
                files.append(f);
            }
            return reply(s, 200, jsonBytes({{QStringLiteral("files"), files}}));
        }
        if (method == "GET" && !id.isEmpty() && q.queryItemValue(QStringLiteral("alt")) == QLatin1String("media")) {
            if (!nodes.contains(id))
                return reply(s, 404, "{}");
            return reply(s, 200, nodes.value(id).content);
        }
        if (method == "POST" && !upload && id.isEmpty()) { // a folder
            const QJsonObject meta = QJsonDocument::fromJson(body).object();
            const QString made = put(meta.value(QStringLiteral("parents")).toArray().at(0).toString(),
                                     meta.value(QStringLiteral("name")).toString(), {}, true);
            return reply(s, 200, jsonBytes({{QStringLiteral("id"), made}}));
        }
        if (method == "POST" && upload && id.isEmpty()) { // a file: multipart/related
            const QByteArray boundary = contentType.mid(contentType.indexOf("boundary=") + 9);
            const QList<QByteArray> parts = splitOn(body, "--" + boundary);
            auto payload = [](QByteArray p) {
                p = p.mid(p.indexOf("\r\n\r\n") + 4);
                if (p.endsWith("\r\n"))
                    p.chop(2);
                return p;
            };
            if (parts.size() < 3)
                return reply(s, 400, "{}");
            const QJsonObject meta = QJsonDocument::fromJson(payload(parts.at(1))).object();
            const QString made = put(meta.value(QStringLiteral("parents")).toArray().at(0).toString(),
                                     meta.value(QStringLiteral("name")).toString(), payload(parts.at(2)));
            return reply(s, 200, jsonBytes({{QStringLiteral("id"), made}}));
        }
        if (method == "PATCH" && upload && !id.isEmpty()) {
            if (!nodes.contains(id))
                return reply(s, 404, "{}");
            nodes[id].content = body;
            return reply(s, 200, jsonBytes({{QStringLiteral("id"), id}}));
        }
        reply(s, 400, "{}");
    }

    QTcpServer m_server;
    int m_next = 0;
};

// What StyleDriveSync does with a finished run, on the main thread.
int apply(const DriveSyncResult &r, StyleStore &store)
{
    int added = 0;
    for (const DriveDownload &d : r.downloads) {
        const QJsonObject s = QJsonDocument::fromJson(d.bytes).object();
        if (s.isEmpty())
            continue;
        bool isNew = false;
        if (store.addSyncedSession(d.category, d.name, s, &isNew) && isNew)
            ++added;
    }
    return added;
}

} // namespace

class StyleSyncTest : public QObject
{
    Q_OBJECT

private slots:
    void sessionNamesAreChecked();
    void planComparesNames();
    void pkceMatchesTheRfcExample();
    void callbackRequestIsParsed();
    void multipartBodyHasBothParts();
    void storeTakesAForeignSessionOnce();
    void twoComputersShareThroughDrive();
    void folderIsCreatedOnceAndInTheRightPlace();
    void strangersFilesInDriveAreIgnored();
    void lostSignInIsReported();
    void driveErrorsAreReported();
    void cancelStopsTheRun();
};

void StyleSyncTest::sessionNamesAreChecked()
{
    using namespace sync;
    QVERIFY(isSafeSessionName(QStringLiteral("20261212-001500123.json")));
    QVERIFY(isSafeSessionName(QStringLiteral("import-1765500000000-0.json")));
    QVERIFY(!isSafeSessionName(QStringLiteral("../evil.json")));
    QVERIFY(!isSafeSessionName(QStringLiteral("a/b.json")));
    QVERIFY(!isSafeSessionName(QStringLiteral("a\\b.json")));
    QVERIFY(!isSafeSessionName(QStringLiteral("a..b.json")));
    QVERIFY(!isSafeSessionName(QStringLiteral(".hidden.json")));
    QVERIFY(!isSafeSessionName(QStringLiteral("notes.txt")));
    QVERIFY(!isSafeSessionName(QStringLiteral("with space.json")));
    QVERIFY(!isSafeSessionName(QString()));
    QCOMPARE(escapeQueryValue(QStringLiteral("a'b\\c")), QStringLiteral("a\\'b\\\\c"));
}

void StyleSyncTest::planComparesNames()
{
    using namespace sync;
    const Plan p = planSessions({QStringLiteral("b.json"), QStringLiteral("a.json"), QStringLiteral("a.json"), QStringLiteral("../x.json")},
                                {QStringLiteral("c.json"), QStringLiteral("a.json"), QStringLiteral("d e.json")});
    QCOMPARE(p.upload, QStringList{QStringLiteral("b.json")});
    QCOMPARE(p.download, QStringList{QStringLiteral("c.json")});
    const Plan same = planSessions({QStringLiteral("a.json")}, {QStringLiteral("a.json")});
    QVERIFY(same.upload.isEmpty() && same.download.isEmpty());
}

void StyleSyncTest::pkceMatchesTheRfcExample()
{
    // RFC 7636, appendix B.
    QCOMPARE(sync::codeChallenge(QStringLiteral("dBjftJeZ4CVP-mB92K27uhbUJU1p1r_wW1gFWFOEjXk")),
             QStringLiteral("E9Melhoa2OwvFrEMTJguCHaoeK1t8URWbuGJSstw-cM"));
    const QString v = sync::makeCodeVerifier();
    QVERIFY(v.size() >= 43 && v.size() <= 128);
    QVERIFY(QRegularExpression(QStringLiteral("^[A-Za-z0-9_-]+$")).match(v).hasMatch());
    QVERIFY(v != sync::makeCodeVerifier());
    QVERIFY(sync::makeState() != sync::makeState());
}

void StyleSyncTest::callbackRequestIsParsed()
{
    using namespace sync;
    QVERIFY(!parseCallbackRequest("GET /?code=abc&state=").complete); // line not finished yet
    const Callback ok = parseCallbackRequest("GET /?code=4%2F0AbC&state=xyz HTTP/1.1\r\nHost: 127.0.0.1\r\n\r\n");
    QVERIFY(ok.complete);
    QCOMPARE(ok.path, QStringLiteral("/"));
    QCOMPARE(ok.code, QStringLiteral("4/0AbC"));
    QCOMPARE(ok.state, QStringLiteral("xyz"));
    QVERIFY(ok.error.isEmpty());
    const Callback denied = parseCallbackRequest("GET /?error=access_denied&state=xyz HTTP/1.1\r\n\r\n");
    QCOMPARE(denied.error, QStringLiteral("access_denied"));
    QVERIFY(denied.code.isEmpty());
    const Callback icon = parseCallbackRequest("GET /favicon.ico HTTP/1.1\r\n\r\n");
    QCOMPARE(icon.path, QStringLiteral("/favicon.ico"));
    QVERIFY(icon.code.isEmpty());
    QVERIFY(parseCallbackRequest("POST /?code=x HTTP/1.1\r\n\r\n").code.isEmpty());
}

void StyleSyncTest::multipartBodyHasBothParts()
{
    const QByteArray b = sync::makeBoundary();
    const QByteArray body = sync::multipartRelated(R"({"name":"a.json"})", R"({"x":1})", b);
    QVERIFY(body.startsWith("--" + b + "\r\n"));
    QVERIFY(body.endsWith("\r\n--" + b + "--"));
    QCOMPARE(body.count("--" + b), 3);
    QVERIFY(body.contains(R"({"name":"a.json"})"));
    QVERIFY(body.contains(R"({"x":1})"));
}

void StyleSyncTest::storeTakesAForeignSessionOnce()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    StyleStore store(dir.filePath(QStringLiteral("Style")));
    QString err;
    bool added = false;
    const QString name = QStringLiteral("20261212-001500123.json");

    QVERIFY2(store.addSyncedSession(QStringLiteral("Tutorial"), name, session(10), &added, &err), qPrintable(err));
    QVERIFY(added);
    QCOMPARE(store.profile(QStringLiteral("tutorial")).value(QStringLiteral("sessions")).toInt(), 1);
    QCOMPARE(store.sessionNames(QStringLiteral("tutorial")), QStringList{name});
    QCOMPARE(store.sessionCategories(), QStringList{QStringLiteral("tutorial")});

    // The same session again is not counted twice.
    QVERIFY(store.addSyncedSession(QStringLiteral("tutorial"), name, session(10), &added, &err));
    QVERIFY(!added);
    QCOMPARE(store.profile(QStringLiteral("tutorial")).value(QStringLiteral("sessions")).toInt(), 1);

    // A name that could leave the folder is refused, and nothing is written.
    QVERIFY(!store.addSyncedSession(QStringLiteral("tutorial"), QStringLiteral("../../evil.json"), session(1), &added, &err));
    QVERIFY(!added);
    QVERIFY(!QFileInfo::exists(dir.filePath(QStringLiteral("evil.json"))));
    QVERIFY(!store.sessionBytes(QStringLiteral("tutorial"), name).isEmpty());
    QVERIFY(store.sessionBytes(QStringLiteral("tutorial"), QStringLiteral("missing.json")).isEmpty());
}

void StyleSyncTest::twoComputersShareThroughDrive()
{
    FakeDrive drive;
    QVERIFY(drive.start());
    qputenv("DAFIN_STYLE_DRIVE_TEST_BASE", drive.base().toUtf8());
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const std::atomic_bool noCancel{false};
    QString err;

    // The Aorus learns two tutorial sessions and one wedding session, then syncs.
    StyleStore aorus(dir.filePath(QStringLiteral("Aorus")));
    QVERIFY2(aorus.saveSession(QStringLiteral("tutorial"), session(10), &err), qPrintable(err));
    QTest::qSleep(5);
    QVERIFY2(aorus.saveSession(QStringLiteral("tutorial"), session(20), &err), qPrintable(err));
    QVERIFY2(aorus.saveSession(QStringLiteral("wedding"), session(30), &err), qPrintable(err));
    DriveSyncJob jobA{aorus.folder(), QStringLiteral("cid"), QStringLiteral("sec"), QStringLiteral("rt-1")};
    DriveSyncResult r = runDriveSync(jobA, noCancel);
    QVERIFY2(r.ok, qPrintable(r.error));
    QCOMPARE(r.uploaded, 5); // three sessions and two profile copies
    QVERIFY(r.downloads.isEmpty());

    // The ROG has nothing, syncs, and now has the same style.
    StyleStore rog(dir.filePath(QStringLiteral("ROG")));
    DriveSyncJob jobR{rog.folder(), QStringLiteral("cid"), QStringLiteral("sec"), QStringLiteral("rt-1")};
    r = runDriveSync(jobR, noCancel);
    QVERIFY2(r.ok, qPrintable(r.error));
    QCOMPARE(r.downloads.size(), 3);
    QCOMPARE(apply(r, rog), 3);
    QCOMPARE(rog.categories(), (QStringList{QStringLiteral("tutorial"), QStringLiteral("wedding")}));
    QCOMPARE(rog.profile(QStringLiteral("tutorial")).value(QStringLiteral("sessions")).toInt(), 2);
    QCOMPARE(rog.profile(QStringLiteral("wedding")).value(QStringLiteral("sessions")).toInt(), 1);
    QCOMPARE(rog.sessionNames(QStringLiteral("tutorial")), aorus.sessionNames(QStringLiteral("tutorial")));

    // The ROG edits something else, in its own style; the Aorus fetches the lesson.
    QTest::qSleep(5);
    QVERIFY2(rog.saveSession(QStringLiteral("tutorial"), session(40), &err), qPrintable(err));
    QVERIFY2(rog.saveSession(QStringLiteral("amv"), session(50), &err), qPrintable(err));
    r = runDriveSync(jobR, noCancel);
    QVERIFY2(r.ok, qPrintable(r.error));
    QVERIFY(r.downloads.isEmpty());
    QCOMPARE(r.uploaded, 4); // two sessions, the changed tutorial profile and the new amv profile
    r = runDriveSync(jobA, noCancel);
    QVERIFY2(r.ok, qPrintable(r.error));
    QCOMPARE(r.downloads.size(), 2);
    QCOMPARE(apply(r, aorus), 2);
    QCOMPARE(aorus.profile(QStringLiteral("tutorial")).value(QStringLiteral("sessions")).toInt(), 3);
    QCOMPARE(aorus.profile(QStringLiteral("amv")).value(QStringLiteral("sessions")).toInt(), 1);

    // Both are now level: another run moves nothing, and nothing is counted twice.
    r = runDriveSync(jobA, noCancel);
    QVERIFY2(r.ok, qPrintable(r.error));
    QVERIFY(r.downloads.isEmpty());
    QCOMPARE(aorus.profile(QStringLiteral("tutorial")).value(QStringLiteral("sessions")).toInt(), 3);
    QCOMPARE(aorus.sessionNames(QStringLiteral("tutorial")), rog.sessionNames(QStringLiteral("tutorial")));
    // Drive holds each session once.
    const QString root = drive.find(QStringLiteral("root"), QStringLiteral("Dafin_my_style"));
    const QString sessions = drive.find(root, QStringLiteral("sessions"));
    QCOMPARE(drive.children(drive.find(sessions, QStringLiteral("tutorial"))).size(), 3);
    QCOMPARE(drive.children(drive.find(sessions, QStringLiteral("wedding"))).size(), 1);
    QCOMPARE(drive.children(drive.find(sessions, QStringLiteral("amv"))).size(), 1);
    QCOMPARE(drive.children(drive.find(root, QStringLiteral("profiles"))).size(), 3);
}

void StyleSyncTest::folderIsCreatedOnceAndInTheRightPlace()
{
    FakeDrive drive;
    QVERIFY(drive.start());
    qputenv("DAFIN_STYLE_DRIVE_TEST_BASE", drive.base().toUtf8());
    QTemporaryDir dir;
    const std::atomic_bool noCancel{false};
    StyleStore store(dir.filePath(QStringLiteral("S")));
    DriveSyncJob job{store.folder(), QStringLiteral("cid"), QStringLiteral("sec"), QStringLiteral("rt-1")};
    // Even with nothing learned yet the folder layout is made, and running again adds no second folder.
    QVERIFY(runDriveSync(job, noCancel).ok);
    QVERIFY(runDriveSync(job, noCancel).ok);
    int roots = 0;
    for (const FakeDrive::Node &n : drive.children(QStringLiteral("root")))
        roots += n.name == QLatin1String("Dafin_my_style") && n.folder();
    QCOMPARE(roots, 1);
    const QString root = drive.find(QStringLiteral("root"), QStringLiteral("Dafin_my_style"));
    QVERIFY(!drive.find(root, QStringLiteral("profiles")).isEmpty());
    QVERIFY(!drive.find(root, QStringLiteral("sessions")).isEmpty());
}

void StyleSyncTest::strangersFilesInDriveAreIgnored()
{
    FakeDrive drive;
    QVERIFY(drive.start());
    qputenv("DAFIN_STYLE_DRIVE_TEST_BASE", drive.base().toUtf8());
    QTemporaryDir dir;
    const std::atomic_bool noCancel{false};
    // A Drive that already has the layout, with a good session, a name that climbs out of the
    // folder, a name with a space, a non-session file, and a folder that is not a category.
    const QString root = drive.put(QStringLiteral("root"), QStringLiteral("Dafin_my_style"), {}, true);
    drive.put(root, QStringLiteral("profiles"), {}, true);
    const QString sessions = drive.put(root, QStringLiteral("sessions"), {}, true);
    const QString tut = drive.put(sessions, QStringLiteral("tutorial"), {}, true);
    drive.put(tut, QStringLiteral("20261212-000000001.json"), jsonBytes(session(7)));
    drive.put(tut, QStringLiteral("../../evil.json"), jsonBytes(session(7)));
    drive.put(tut, QStringLiteral("two words.json"), jsonBytes(session(7)));
    drive.put(tut, QStringLiteral("notes.txt"), "hello");
    drive.put(tut, QStringLiteral("garbage.json"), "not json at all");
    drive.put(sessions, QStringLiteral("../Escape"), {}, true);

    StyleStore store(dir.filePath(QStringLiteral("S")));
    DriveSyncJob job{store.folder(), QStringLiteral("cid"), QStringLiteral("sec"), QStringLiteral("rt-1")};
    const DriveSyncResult r = runDriveSync(job, noCancel);
    QVERIFY2(r.ok, qPrintable(r.error));
    // The garbage file has a safe name, so it is fetched; applying it adds nothing.
    QCOMPARE(r.downloads.size(), 2);
    QCOMPARE(apply(r, store), 1);
    QCOMPARE(store.sessionNames(QStringLiteral("tutorial")), QStringList{QStringLiteral("20261212-000000001.json")});
    QCOMPARE(store.sessionCategories(), QStringList{QStringLiteral("tutorial")});
    QVERIFY(!QFileInfo::exists(dir.filePath(QStringLiteral("evil.json"))));
}

void StyleSyncTest::lostSignInIsReported()
{
    FakeDrive drive;
    QVERIFY(drive.start());
    qputenv("DAFIN_STYLE_DRIVE_TEST_BASE", drive.base().toUtf8());
    QTemporaryDir dir;
    const std::atomic_bool noCancel{false};
    DriveSyncJob job{dir.filePath(QStringLiteral("S")), QStringLiteral("cid"), QStringLiteral("sec"), QStringLiteral("revoked")};
    const DriveSyncResult r = runDriveSync(job, noCancel);
    QVERIFY(!r.ok);
    QVERIFY(r.authLost);
    QVERIFY(!r.error.isEmpty());
    QCOMPARE(drive.requestCount, 1); // nothing else was tried
}

void StyleSyncTest::driveErrorsAreReported()
{
    FakeDrive drive;
    QVERIFY(drive.start());
    qputenv("DAFIN_STYLE_DRIVE_TEST_BASE", drive.base().toUtf8());
    QTemporaryDir dir;
    const std::atomic_bool noCancel{false};
    DriveSyncJob job{dir.filePath(QStringLiteral("S")), QStringLiteral("cid"), QStringLiteral("sec"), QStringLiteral("rt-1")};

    drive.failNextWith = 503;
    DriveSyncResult r = runDriveSync(job, noCancel);
    QVERIFY(!r.ok);
    QVERIFY(!r.authLost);
    QVERIFY2(r.error.contains(QLatin1String("503")), qPrintable(r.error));

    drive.failNextWith = 403;
    r = runDriveSync(job, noCancel);
    QVERIFY(!r.ok);
    QVERIFY2(r.error.contains(QLatin1String("fake failure")), qPrintable(r.error));

    // Nothing is left half done: the next run works.
    r = runDriveSync(job, noCancel);
    QVERIFY2(r.ok, qPrintable(r.error));

    // No server at all.
    qputenv("DAFIN_STYLE_DRIVE_TEST_BASE", "http://127.0.0.1:1");
    r = runDriveSync(job, noCancel);
    QVERIFY(!r.ok);
    QVERIFY(!r.error.isEmpty());
}

void StyleSyncTest::cancelStopsTheRun()
{
    FakeDrive drive;
    QVERIFY(drive.start());
    qputenv("DAFIN_STYLE_DRIVE_TEST_BASE", drive.base().toUtf8());
    QTemporaryDir dir;
    const std::atomic_bool cancelled{true};
    DriveSyncJob job{dir.filePath(QStringLiteral("S")), QStringLiteral("cid"), QStringLiteral("sec"), QStringLiteral("rt-1")};
    const DriveSyncResult r = runDriveSync(job, cancelled);
    QVERIFY(!r.ok);
    QVERIFY(r.cancelled);
    QCOMPARE(drive.requestCount, 0);
}

QTEST_MAIN(StyleSyncTest)
#include "tst_style_sync.moc"

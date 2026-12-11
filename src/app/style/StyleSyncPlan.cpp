#include "app/style/StyleSyncPlan.h"

#include <QCryptographicHash>
#include <QRandomGenerator>
#include <QRegularExpression>
#include <QSet>
#include <QUrl>
#include <QUrlQuery>

#include <algorithm>

namespace dafin::style::sync {
namespace {

QByteArray randomBase64Url(int bytes)
{
    QByteArray raw(bytes, Qt::Uninitialized);
    QRandomGenerator *rng = QRandomGenerator::system();
    for (int i = 0; i < bytes; ++i)
        raw[i] = static_cast<char>(rng->bounded(256));
    return raw.toBase64(QByteArray::Base64UrlEncoding | QByteArray::OmitTrailingEquals);
}

QStringList sortedSafe(const QStringList &names)
{
    QStringList out;
    for (const QString &n : names)
        if (isSafeSessionName(n))
            out << n;
    out.removeDuplicates();
    std::sort(out.begin(), out.end());
    return out;
}

} // namespace

QString rootFolderName()
{
    return QStringLiteral("Dafin_my_style");
}

bool isSafeSessionName(const QString &name)
{
    static const QRegularExpression re(QStringLiteral("^[A-Za-z0-9][A-Za-z0-9._-]{0,100}\\.json$"));
    return re.match(name).hasMatch() && !name.contains(QLatin1String(".."));
}

Plan planSessions(const QStringList &local, const QStringList &remote)
{
    const QStringList l = sortedSafe(local);
    const QStringList r = sortedSafe(remote);
    const QSet<QString> ls(l.begin(), l.end());
    const QSet<QString> rs(r.begin(), r.end());
    Plan plan;
    for (const QString &n : l)
        if (!rs.contains(n))
            plan.upload << n;
    for (const QString &n : r)
        if (!ls.contains(n))
            plan.download << n;
    return plan;
}

QString escapeQueryValue(const QString &value)
{
    QString out;
    out.reserve(value.size());
    for (const QChar c : value) {
        if (c == QLatin1Char('\\') || c == QLatin1Char('\''))
            out += QLatin1Char('\\');
        out += c;
    }
    return out;
}

QString makeCodeVerifier()
{
    // 64 random bytes give 86 characters, inside the 43 to 128 that RFC 7636 allows.
    return QString::fromLatin1(randomBase64Url(64));
}

QString codeChallenge(const QString &verifier)
{
    const QByteArray hash = QCryptographicHash::hash(verifier.toLatin1(), QCryptographicHash::Sha256);
    return QString::fromLatin1(hash.toBase64(QByteArray::Base64UrlEncoding | QByteArray::OmitTrailingEquals));
}

QString makeState()
{
    return QString::fromLatin1(randomBase64Url(24));
}

Callback parseCallbackRequest(const QByteArray &raw)
{
    Callback cb;
    const qsizetype eol = raw.indexOf("\r\n");
    if (eol < 0)
        return cb;
    cb.complete = true;
    const QList<QByteArray> parts = raw.left(eol).split(' ');
    if (parts.size() < 2 || parts.at(0) != "GET")
        return cb;
    const QUrl url(QStringLiteral("http://127.0.0.1") + QString::fromLatin1(parts.at(1)));
    if (!url.isValid())
        return cb;
    cb.path = url.path();
    const QUrlQuery q(url);
    cb.code = q.queryItemValue(QStringLiteral("code"), QUrl::FullyDecoded);
    cb.state = q.queryItemValue(QStringLiteral("state"), QUrl::FullyDecoded);
    cb.error = q.queryItemValue(QStringLiteral("error"), QUrl::FullyDecoded);
    return cb;
}

QByteArray makeBoundary()
{
    return "dafin" + randomBase64Url(18).replace('-', 'x').replace('_', 'y');
}

QByteArray multipartRelated(const QByteArray &metadataJson, const QByteArray &content, const QByteArray &boundary)
{
    QByteArray body;
    body += "--" + boundary + "\r\nContent-Type: application/json; charset=UTF-8\r\n\r\n";
    body += metadataJson;
    body += "\r\n--" + boundary + "\r\nContent-Type: application/json\r\n\r\n";
    body += content;
    body += "\r\n--" + boundary + "--";
    return body;
}

} // namespace dafin::style::sync

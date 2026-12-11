#pragma once

#include <QByteArray>
#include <QString>
#include <QStringList>

// Dafin: the parts of the Google Drive style sync that need no network, so they can be tested alone.
//
// The Drive folder mirrors the style folder:
//
//   Dafin_my_style/profiles/<category>.json            a readable copy, overwritten when it changes
//   Dafin_my_style/sessions/<category>/<session>.json  one file per learned session, never changed
//
// Session files are the unit that moves between computers. Each one has a name no other session
// shares, so "which computer has which" is a comparison of names, and a session received from
// Drive is folded into the local profile exactly once (it is only folded when its file is new).
namespace dafin::style::sync {

// The folder Dafin creates in the user's Drive.
QString rootFolderName(); // "Dafin_my_style"

// A session file name Dafin is willing to read from, or write into, the style folder: letters,
// digits, dot, dash and underscore, ending in .json. Anything else found in Drive is ignored, so
// a stray or hostile name can never point outside sessions/<category>/.
bool isSafeSessionName(const QString &name);

struct Plan
{
    QStringList upload;   // here, not in Drive
    QStringList download; // in Drive, not here
};
// Compares the session names of one category on this computer and in Drive. Names that are not
// safe are left out on both sides. Both lists come back sorted, without duplicates.
Plan planSessions(const QStringList &local, const QStringList &remote);

// Escapes a value for a Drive `q=` expression written between single quotes.
QString escapeQueryValue(const QString &value);

// OAuth for an installed app: authorization code with PKCE (RFC 7636) and a loopback redirect (RFC 8252).
QString makeCodeVerifier();
QString codeChallenge(const QString &verifier); // BASE64URL(SHA256(verifier)), no padding
QString makeState();

struct Callback
{
    bool complete = false; // the request line has arrived
    QString path;          // "/" for Google's redirect, anything else is noise (a favicon, a probe)
    QString code;
    QString state;
    QString error;
};
// Reads the first line of the browser's request to the loopback listener ("GET /?code=...&state=... HTTP/1.1").
Callback parseCallbackRequest(const QByteArray &raw);

// Body of a Drive multipart upload: JSON metadata, then the JSON content.
QByteArray multipartRelated(const QByteArray &metadataJson, const QByteArray &content, const QByteArray &boundary);
QByteArray makeBoundary();

} // namespace dafin::style::sync

#pragma once

#include <QJsonObject>
#include <QList>
#include <QString>
#include <QStringList>
#include <QUrl>

#include <functional>

class QFile;

// Dafin: add-ons that do not come from Drift's store.
//
// The store (drift-addons.cutwire.org) only serves .driftpkg packs signed with the Drift team's
// key, and Dafin cannot sign one. A model Dafin needs that the store does not carry is therefore
// listed here instead: plain files at a fixed, revision-pinned URL, each with its size and
// SHA-256 compiled in. AddonManager merges these rows into its index, so they download through the
// same queue (progress, Cancel, resume of a .part), and once every file matches its hash they are
// moved into addons/<id>/ and recorded in installed.json like any store add-on: the kind's search
// paths find them, and Settings › Downloaded AI models lists and deletes them.
//
// The pinned hash is what makes this as safe as a signature for these files: a mirror, a changed
// upstream file or a truncated download all fail the check, and nothing is installed.
namespace drift::addon::direct {

struct File
{
    QString url;
    QString path;      // inside the add-on folder, forward slashes
    qint64 size = 0;
    QByteArray sha256; // lower-case hex
    // Dafin: for a small file Hugging Face keeps in git instead of LFS, which it publishes no
    // SHA-256 for: the git blob id (SHA-1 of "blob <size>\0" + the bytes), lower-case hex, used
    // only when sha256 is empty. The size must match as well, and the URL is pinned to a commit.
    QByteArray gitBlobSha1;
};

// Dafin local AI: where an add-on's file is looked up when it is downloaded, for files whose exact
// name and checksum are not compiled in (a model repository that gets new quantisations, a llama.cpp
// release). The lookup is one HTTPS request to the host the file comes from: Hugging Face's model
// API (each LFS file's SHA-256 and size, at the repository's current commit, which the download URL
// is then pinned to) or GitHub's release API (each asset's "digest": "sha256:…"). The file is
// checked against that hash exactly like a compiled-in one, so a truncated or swapped download is
// still refused. Nothing is installed when the lookup finds no file with a checksum.
struct Resolve
{
    enum class Source { None, HuggingFace, GitHubRelease };
    Source source = Source::None;
    QString repo;          // "unsloth/Qwen3.5-4B-GGUF", "ggml-org/llama.cpp"
    QString tag;           // GitHub: the release tried first; the latest release when it has no match
    QStringList patterns;  // regular expressions on the file / asset name, best first
    QString targetDir;     // where the file goes inside the add-on, e.g. "models/llm"
    qint64 approxSize = 0; // shown until the real size is known
    // Dafin AI music: a model in several pieces (weights, a codec, small config files). Every
    // pattern must find its own file, each file keeps its path in the repository under targetDir,
    // and a small file Hugging Face keeps in git rather than LFS (no SHA-256 published) is checked
    // by its git blob id and size instead. Hugging Face only.
    bool everyPattern = false;
};

struct Addon
{
    QString id;
    QString version;
    QString name;
    QString description;
    QString details;
    QString author;
    QString license;   // SPDX id
    QString licenseText;
    // Dafin: use restrictions the licence requires every user to accept (OpenRAIL-M). When set,
    // Extras shows them with the licence and the add-on cannot be installed until they are
    // accepted (acceptTerms below); the text is also written into the installed manifest.
    QString terms;
    QString source;    // where the weights and the conversion come from
    QString kind;      // what it provides, e.g. "separation-model"
    QString root;      // the provided folder, inside the add-on
    QList<File> files;
    // Dafin local AI: files found at download time (see Resolve), and whether the one downloaded
    // file is an archive (.zip or .tar.gz) to unpack into `root` instead of a file to keep.
    Resolve resolve;
    bool extract = false;
    // Store-catalog fields (tagline, requires, …) for AddonCatalog, which plans the AI engine in.
    QJsonObject catalogEntry;

    qint64 downloadSize() const;
    bool needsResolve() const { return resolve.source != Resolve::Source::None; }
};

// A copy of the list (models can be added while Dafin runs, see addModelsFrom). A pointer from
// find() stays valid for the whole run.
QList<Addon> addons();
const Addon *find(const QString &id);

// Dafin local AI model list (resources/localai/models.json, kept up to date on GitHub).
// Where LocalLlm saves the newest copy it fetched; read at startup when it is newer than the one
// built in.
QString modelListCachePath();
// The list, or {} (with `error`) when it is not one this build can read.
QJsonObject parseModelList(const QByteArray &json, QString *error = nullptr);
// Adds the list's models this run does not know yet; returns their ids.
QStringList addModelsFrom(const QJsonObject &list);

// The files to download: the compiled-in list, or what resolveFiles() found for a Resolve add-on
// (empty until then). Thread-safe; the install step reads it on a worker thread.
QList<File> filesOf(const Addon &addon);
void setResolvedFiles(const QString &id, const QList<File> &files);

// The API request that finds a Resolve add-on's files. `latest`: GitHub's latest release instead of
// the pinned tag (used when the tag has no matching asset). `recent`: GitHub's last 30 releases,
// for when even the latest release has no build for this computer (some releases are only a
// marker file); resolveFiles() then takes the newest release that does.
QUrl resolveUrl(const Addon &addon, bool latest = false, bool recent = false);
// Picks the add-on's files from that request's answer: the first pattern with a match wins, mmproj
// (vision) files are skipped, and a model split into parts (-00001-of-00003.gguf) brings all of
// its parts. Empty, with `error`, when nothing matches or a match has no checksum.
QList<File> resolveFiles(const Addon &addon, const QByteArray &json, QString *error);

// The row AddonManager adds to its index: the same fields the store's index rows have, plus
// "direct": true and "source". No "url": downloads go through the file list instead.
QJsonObject indexRow(const Addon &addon);

// Where file `index` lands in the download cache, finished. While it downloads it is this path
// plus ".part".
QString cachePath(const Addon &addon, int index);

// Opens a download's .part for appending, making its folder first: only Dafin's own cache folder
// exists from startup, not the one beside a model folder the user picked.
bool openPartial(QFile &file);

// Dafin: whether the terms of this add-on version were accepted on this computer; recording that
// they were. An add-on without terms counts as accepted.
bool termsAccepted(const Addon &addon);
void acceptTerms(const Addon &addon);

// Checks every downloaded file against its size and SHA-256 and installs them into
// addonInstallDir(id) (staged beside it, then swapped in), with a manifest.json (licence, source,
// files) and the licence text, then records the add-on in installed.json. A file that fails the
// check is deleted so the next attempt downloads it again. keepGoing() returning false cancels.
// Blocking; runs on a worker thread.
bool installDownloaded(const Addon &addon, const std::function<bool()> &keepGoing, QString *error);

} // namespace drift::addon::direct

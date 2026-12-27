#include "app/online/addons/DirectAddons.h"

#include "engine/addons/AddonPackage.h"
#include "engine/addons/AddonRegistry.h"

#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QHash>
#include <QMutex>
#include <QMutexLocker>
#if QT_CONFIG(process)
#include <QProcess>
#endif
#include <QRegularExpression>
#include <QSaveFile>
#include <QSettings>

#include "core/base/ZipArchive.h"

#include <algorithm>
#include <memory>
#include <optional>
#include <vector>

namespace drift::addon::direct {

namespace {

// The ONNX Runtime pack for this platform, exactly as the store's own AI models ask for it.
QJsonObject runtimeRequirement()
{
    QJsonObject prefer;
    for (const char *platform : {"android-arm64", "linux-arm64", "linux-x64", "osx-arm64", "osx-x64",
                                 "win-arm64", "win-x64"}) {
        prefer.insert(QLatin1String(platform),
                      QStringLiteral("onnxruntime.cpu.") + QLatin1String(platform));
    }
    return QJsonObject{{QStringLiteral("kind"), QStringLiteral("onnxruntime")},
                       {QStringLiteral("prefer"), prefer},
                       {QStringLiteral("default"), QJsonValue()},
                       {QStringLiteral("reason"), QStringLiteral("Runs on the AI engine")}};
}

// Demucs' own licence (github.com/facebookresearch/demucs/blob/main/LICENSE). The ONNX conversion
// is MIT as well; it adds no code to Dafin, only the weights in another container.
const char kDemucsLicense[] =
    "MIT License\n"
    "\n"
    "Copyright (c) Meta Platforms, Inc. and affiliates.\n"
    "\n"
    "Permission is hereby granted, free of charge, to any person obtaining a copy\n"
    "of this software and associated documentation files (the \"Software\"), to deal\n"
    "in the Software without restriction, including without limitation the rights\n"
    "to use, copy, modify, merge, publish, distribute, sublicense, and/or sell\n"
    "copies of the Software, and to permit persons to whom the Software is\n"
    "furnished to do so, subject to the following conditions:\n"
    "\n"
    "The above copyright notice and this permission notice shall be included in all\n"
    "copies or substantial portions of the Software.\n"
    "\n"
    "THE SOFTWARE IS PROVIDED \"AS IS\", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR\n"
    "IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,\n"
    "FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE\n"
    "AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER\n"
    "LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,\n"
    "OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE\n"
    "SOFTWARE.\n";


// ---- Dafin local AI: chat models and the llama.cpp engine that runs them -----------------------

// llama.cpp's licence (github.com/ggml-org/llama.cpp/blob/master/LICENSE).
const char kLlamaCppLicense[] =
    "MIT License\n"
    "\n"
    "Copyright (c) 2023-2026 The ggml authors\n"
    "\n"
    "Permission is hereby granted, free of charge, to any person obtaining a copy\n"
    "of this software and associated documentation files (the \"Software\"), to deal\n"
    "in the Software without restriction, including without limitation the rights\n"
    "to use, copy, modify, merge, publish, distribute, sublicense, and/or sell\n"
    "copies of the Software, and to permit persons to whom the Software is\n"
    "furnished to do so, subject to the following conditions:\n"
    "\n"
    "The above copyright notice and this permission notice shall be included in all\n"
    "copies or substantial portions of the Software.\n"
    "\n"
    "THE SOFTWARE IS PROVIDED \"AS IS\", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR\n"
    "IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,\n"
    "FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE\n"
    "AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER\n"
    "LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,\n"
    "OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE\n"
    "SOFTWARE.\n";

// The Qwen3.5 weights are Apache-2.0; the full text is long, so the installed copy points to it.
const char kApacheNotice[] =
    "Qwen3.5 model weights by the Qwen team, Alibaba Cloud.\n"
    "Licensed under the Apache License, Version 2.0 (the \"License\"); you may not use these files\n"
    "except in compliance with the License. You may obtain a copy of the License at\n"
    "\n"
    "    https://www.apache.org/licenses/LICENSE-2.0\n"
    "\n"
    "Unless required by applicable law or agreed to in writing, software distributed under the\n"
    "License is distributed on an \"AS IS\" BASIS, WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND,\n"
    "either express or implied. See the License for the specific language governing permissions\n"
    "and limitations under the License.\n";

// The llama.cpp release Dafin was written against. Its server's flags (-m, --host, --port, -c,
// --jinja, --api-key, --reasoning, --no-webui) are what LocalLlm passes; when the tag has no build
// for this computer, the latest release is used.
constexpr char kLlamaCppTag[] = "v1.1.1";

// The release archive for this computer, best first. Empty: no build for this platform.
QStringList llamaAssetPatterns(bool vulkan)
{
    const QString platform = currentPlatform();
    // llama.cpp has renamed its Windows CPU builds over time (cpu, then avx2/avx/noavx); the first
    // pattern that matches wins, so the newest naming comes first and older ones still work.
    if (platform == QLatin1String("win-x64"))
        return vulkan ? QStringList{QStringLiteral("^llama-.+-bin-win-vulkan-x64\\.zip$")}
                      : QStringList{QStringLiteral("^llama-.+-bin-win-cpu-x64\\.zip$"),
                                    QStringLiteral("^llama-.+-bin-win-avx2-x64\\.zip$"),
                                    QStringLiteral("^llama-.+-bin-win-avx-x64\\.zip$"),
                                    QStringLiteral("^llama-.+-bin-win-noavx-x64\\.zip$")};
    if (platform == QLatin1String("win-arm64"))
        return {vulkan ? QStringLiteral("^llama-.+-bin-win-vulkan-arm64\\.zip$")
                       : QStringLiteral("^llama-.+-bin-win-cpu-arm64\\.zip$")};
    if (platform == QLatin1String("linux-x64"))
        return {vulkan ? QStringLiteral("^llama-.+-bin-ubuntu-vulkan-x64\\.(tar\\.gz|zip)$")
                       : QStringLiteral("^llama-.+-bin-ubuntu-x64\\.(tar\\.gz|zip)$")};
    if (platform == QLatin1String("linux-arm64") && !vulkan)
        return {QStringLiteral("^llama-.+-bin-ubuntu-arm64\\.(tar\\.gz|zip)$")};
    return {};
}

// What every model needs: an engine, the CPU one unless a graphics-card one is installed already.
QJsonObject engineRequirement()
{
    return QJsonObject{{QStringLiteral("kind"), QStringLiteral("llama-server")},
                       {QStringLiteral("prefer"),
                        QJsonObject{{currentPlatform(), QStringLiteral("dafin.llama-server.cpu")}}},
                       {QStringLiteral("default"), QStringLiteral("dafin.llama-server.cpu")},
                       {QStringLiteral("reason"), QStringLiteral("Runs on the local AI engine")}};
}

Addon engineAddon(bool vulkan, const QJsonObject &list)
{
    const QJsonObject engine = list.value(QStringLiteral("engine")).toObject();
    static const QRegularExpression tagRe(QStringLiteral("^[A-Za-z0-9._\\-]{1,32}$"));
    const QString tag = tagRe.match(engine.value(QStringLiteral("tag")).toString()).hasMatch()
                            ? engine.value(QStringLiteral("tag")).toString() : QLatin1String(kLlamaCppTag);
    const QString version = engine.value(QStringLiteral("version")).toString(QStringLiteral("1.1.1")).left(16);
    Addon a;
    a.id = vulkan ? QStringLiteral("dafin.llama-server.vulkan") : QStringLiteral("dafin.llama-server.cpu");
    a.version = version;
    a.name = vulkan ? QStringLiteral("Local AI engine — graphics card (Vulkan)")
                    : QStringLiteral("Local AI engine — processor (CPU)");
    a.description = vulkan
        ? QStringLiteral("Runs the local AI chat models on any graphics card (NVIDIA, AMD or Intel). Much faster than the processor.")
        : QStringLiteral("Runs the local AI chat models on the processor. Works on every computer.");
    a.details = QStringLiteral(
        "llama.cpp's server (llama-server), the program that runs a chat model on this computer. Dafin "
        "starts it only while you use local AI, talks to it on this computer only (127.0.0.1, with a "
        "random password), and stops it after ten minutes without use so the memory is given back.");
    a.author = QStringLiteral("The ggml authors (llama.cpp)");
    a.license = QStringLiteral("MIT");
    a.licenseText = QString::fromLatin1(kLlamaCppLicense);
    a.source = QStringLiteral("Official llama.cpp release build from https://github.com/ggml-org/llama.cpp/releases "
                              "(tag %1 or newer), checked against the SHA-256 GitHub publishes for it.")
                   .arg(tag);
    a.kind = QStringLiteral("llama-server");
    a.root = vulkan ? QStringLiteral("llama/vulkan") : QStringLiteral("llama/cpu");
    a.extract = true;
    a.resolve.source = Resolve::Source::GitHubRelease;
    a.resolve.repo = QStringLiteral("ggml-org/llama.cpp");
    a.resolve.tag = tag;
    a.resolve.patterns = llamaAssetPatterns(vulkan);
    a.resolve.targetDir = QStringLiteral("download");
    a.resolve.approxSize = vulkan ? 60ll * 1024 * 1024 : 35ll * 1024 * 1024;
    a.catalogEntry = QJsonObject{
        {QStringLiteral("id"), a.id},
        {QStringLiteral("tagline"), vulkan ? QStringLiteral("Faster local AI on any graphics card")
                                           : QStringLiteral("The engine that runs local AI chat")},
        {QStringLiteral("summary"), a.description},
        {QStringLiteral("categories"), QJsonArray{QStringLiteral("ai-assistant"), QStringLiteral("engines-runtimes")}},
        {QStringLiteral("keywords"), QJsonArray{QStringLiteral("llama"), QStringLiteral("llm"), QStringLiteral("local ai"),
                                                QStringLiteral("chat"), vulkan ? QStringLiteral("gpu") : QStringLiteral("cpu")}},
        {QStringLiteral("icon"), vulkan ? QStringLiteral("gauge") : QStringLiteral("cpu")},
        {QStringLiteral("unlocks"),
         QJsonArray{QJsonObject{{QStringLiteral("label"), QStringLiteral("Local AI chat")},
                                {QStringLiteral("location"), QStringLiteral("Search bar, AI Fill and AI Assist")}}}},
        {QStringLiteral("order"), vulkan ? 41 : 40},
    };
    return a;
}

// The model list Dafin was built with, or the newer copy LocalLlm saved from GitHub.
QJsonObject modelList()
{
    QJsonObject bundled;
    {
        QFile file(QStringLiteral(":/localai/models.json"));
        if (file.open(QIODevice::ReadOnly))
            bundled = QJsonDocument::fromJson(file.readAll()).object();
    }
    QString error;
    QFile cached(modelListCachePath());
    if (cached.open(QIODevice::ReadOnly)) {
        const QJsonObject fetched = parseModelList(cached.readAll(), &error);
        if (!fetched.isEmpty()
            && fetched.value(QStringLiteral("revision")).toString() >= bundled.value(QStringLiteral("revision")).toString())
            return fetched;
    }
    return bundled;
}

// One chat model from the model list (resources/localai/models.json, or the newer copy fetched
// from GitHub). Only Hugging Face repositories: the download URL is built here, never taken
// from the list, so the list cannot point a download anywhere else.
std::optional<Addon> modelFromJson(const QJsonObject &m)
{
    static const QRegularExpression idRe(QStringLiteral("^dafin\\.llm\\.[a-z0-9.\\-]{1,48}$"));
    static const QRegularExpression repoRe(QStringLiteral("^[A-Za-z0-9_.\\-]{1,64}/[A-Za-z0-9_.\\-]{1,96}$"));
    static const QRegularExpression quantRe(QStringLiteral("^[A-Za-z0-9_]{2,16}$"));
    const QString id = m.value(QStringLiteral("id")).toString();
    const QString repo = m.value(QStringLiteral("repo")).toString();
    const QString quantName = m.value(QStringLiteral("quant")).toString(QStringLiteral("Q4_K_M"));
    const double approxGb = m.value(QStringLiteral("approxGb")).toDouble();
    const int tier = m.value(QStringLiteral("tier")).toInt();
    if (!idRe.match(id).hasMatch() || !repoRe.match(repo).hasMatch() || !quantRe.match(quantName).hasMatch()
        || approxGb <= 0.0 || approxGb > 512.0 || tier < 1 || tier > 20)
        return std::nullopt;
    const QString name = m.value(QStringLiteral("name")).toString(id).left(60);
    const QString params = m.value(QStringLiteral("params")).toString().left(20);
    const QString tagline = m.value(QStringLiteral("tagline")).toString().left(120);
    const QString use = m.value(QStringLiteral("use")).toString().left(120);
    const int minRamGb = std::max(1, m.value(QStringLiteral("minRamGb")).toInt(8));
    const int comfortRamGb = std::max(minRamGb, m.value(QStringLiteral("comfortRamGb")).toInt(minRamGb));

    Addon a;
    a.id = id;
    a.version = QStringLiteral("1.0.0");
    a.name = QStringLiteral("%1 (local AI chat)").arg(name);
    a.description = QStringLiteral("%1. Runs on this computer: nothing is uploaded and no account is needed.").arg(tagline);
    a.details = QStringLiteral(
        "%1 by the Qwen team (Alibaba Cloud), 4-bit GGUF (%2). Lets you chat with Dafin from the search bar and "
        "powers AI Fill and AI Assist without an API key. From %3 GB of RAM it runs comfortably. The smarter the "
        "model, the stronger the computer it needs, and while it answers the computer can feel slower.")
                    .arg(name, quantName)
                    .arg(comfortRamGb);
    a.author = QStringLiteral("Qwen team, Alibaba Cloud · GGUF from %1").arg(repo.section(QLatin1Char('/'), 0, 0));
    a.license = QStringLiteral("Apache-2.0");
    a.licenseText = QString::fromLatin1(kApacheNotice);
    a.source = QStringLiteral("https://huggingface.co/%1 (the repository's current commit, checked against the "
                              "SHA-256 Hugging Face lists for the file).").arg(repo);
    a.kind = QStringLiteral("llm-model");
    a.root = QStringLiteral("models/llm");
    a.resolve.source = Resolve::Source::HuggingFace;
    a.resolve.repo = repo;
    const QString quant = QRegularExpression::escape(quantName);
    a.resolve.patterns = {
        QStringLiteral("(^|/)[^/]*-%1(-\\d{5}-of-\\d{5})?\\.gguf$").arg(quant),
        QStringLiteral("(^|/)[^/]*-Q4_K_M(-\\d{5}-of-\\d{5})?\\.gguf$"),
        QStringLiteral("(^|/)[^/]*-UD-Q4_K_XL(-\\d{5}-of-\\d{5})?\\.gguf$"),
        QStringLiteral("(^|/)[^/]*-Q4_K_S(-\\d{5}-of-\\d{5})?\\.gguf$"),
    };
    a.resolve.targetDir = QStringLiteral("models/llm");
    a.resolve.approxSize = qint64(approxGb * 1024.0 * 1024.0 * 1024.0);
    a.catalogEntry = QJsonObject{
        {QStringLiteral("id"), a.id},
        {QStringLiteral("tagline"), tagline},
        {QStringLiteral("summary"), a.description},
        {QStringLiteral("categories"), QJsonArray{QStringLiteral("ai-assistant")}},
        {QStringLiteral("keywords"), QJsonArray{QStringLiteral("llm"), QStringLiteral("chat"), QStringLiteral("assistant"),
                                                QStringLiteral("local ai"), QStringLiteral("qwen"), QStringLiteral("ai fill")}},
        {QStringLiteral("icon"), QStringLiteral("bot")},
        {QStringLiteral("useCases"),
         QJsonArray{QStringLiteral("Chat with Dafin from the search bar"),
                    QStringLiteral("Let AI Fill and AI Assist edit without an API key"),
                    QStringLiteral("Work offline, nothing leaves this computer")}},
        {QStringLiteral("howTo"),
         QJsonArray{QStringLiteral("Install one model (one is enough)"),
                    QStringLiteral("Type a sentence in the search bar, or use AI Fill on the timeline")}},
        {QStringLiteral("unlocks"),
         QJsonArray{QJsonObject{{QStringLiteral("label"), QStringLiteral("Local AI chat")},
                                {QStringLiteral("location"), QStringLiteral("Search bar, AI Fill and AI Assist")}}}},
        {QStringLiteral("requires"), QJsonArray{engineRequirement()}},
        {QStringLiteral("order"), tier},
        // Read by LocalLlm for the model picker and updates; the store catalog ignores it.
        {QStringLiteral("localAi"),
         QJsonObject{{QStringLiteral("name"), name},
                     {QStringLiteral("params"), params},
                     {QStringLiteral("quant"), quantName},
                     {QStringLiteral("approxGb"), approxGb},
                     {QStringLiteral("minRamGb"), minRamGb},
                     {QStringLiteral("comfortRamGb"), comfortRamGb},
                     {QStringLiteral("tier"), tier},
                     {QStringLiteral("generation"), m.value(QStringLiteral("generation")).toInt()},
                     {QStringLiteral("released"), m.value(QStringLiteral("released")).toString().left(10)},
                     {QStringLiteral("use"), use}}},
    };
    return a;
}

// Dafin: the Speech tab's voices, as a zip on a release of Dafin's own GitHub repository (see
// docs/voice-packs.md). Off until that release exists, so Extras never lists a download that is
// not there: publish the zip under the tag below, then set this to true.
constexpr bool kVoicePackPublished = false;

Addon voicePack()
{
    Addon a;
    a.id = QStringLiteral("tts.voices.dafin");
    a.version = QStringLiteral("1.0.0");
    a.name = QStringLiteral("Voices for Speech");
    a.description = QStringLiteral("More ready-made voices for the Speech tab, each with samples for several tones "
                                   "and reading styles.");
    a.details = QStringLiteral("Recordings of real people who agreed to have their voice copied and shared with "
                               "Dafin. The voice model copies each one on this computer; nothing is uploaded.");
    a.author = QStringLiteral("Dafin");
    a.license = QStringLiteral("CC-BY-4.0");
    a.source = QStringLiteral("https://github.com/laur23212/dafin/releases/tag/voices-v1");
    a.kind = QStringLiteral("tts-voices");
    a.root = QStringLiteral("voices");
    a.extract = true;
    a.resolve.source = Resolve::Source::GitHubRelease;
    a.resolve.repo = QStringLiteral("laur23212/dafin");
    a.resolve.tag = QStringLiteral("voices-v1");
    a.resolve.patterns = {QStringLiteral("^dafin-voices.*\\.zip$")};
    a.resolve.targetDir = QStringLiteral("download");
    a.resolve.approxSize = 40ll * 1024 * 1024;
    QJsonObject prefer;
    for (const char *platform : {"android-arm64", "linux-arm64", "linux-x64", "osx-arm64", "osx-x64",
                                 "win-arm64", "win-x64"})
        prefer.insert(QLatin1String(platform), QStringLiteral("tts.chatterbox-multilingual"));
    a.catalogEntry = QJsonObject{
        {QStringLiteral("id"), a.id},
        {QStringLiteral("tagline"), QStringLiteral("More voices for text to speech")},
        {QStringLiteral("summary"), a.description},
        {QStringLiteral("categories"), QJsonArray{QStringLiteral("captions-speech")}},
        {QStringLiteral("keywords"), QJsonArray{QStringLiteral("voice"), QStringLiteral("tts"), QStringLiteral("speech"),
                                                QStringLiteral("narration"), QStringLiteral("tone")}},
        {QStringLiteral("icon"), QStringLiteral("mic")},
        {QStringLiteral("unlocks"),
         QJsonArray{QJsonObject{{QStringLiteral("label"), QStringLiteral("More voices")},
                                {QStringLiteral("location"), QStringLiteral("Speech tab")}}}},
        {QStringLiteral("requires"),
         QJsonArray{QJsonObject{{QStringLiteral("kind"), QStringLiteral("tts-model")},
                                {QStringLiteral("prefer"), prefer},
                                {QStringLiteral("default"), QStringLiteral("tts.chatterbox-multilingual")},
                                {QStringLiteral("reason"), QStringLiteral("Speaks with the voice model")}}}},
        {QStringLiteral("order"), 51},
    };
    return a;
}

void appendLocalAi(QList<Addon> &out)
{
    // No llama.cpp build for this computer (macOS, Android): no engine, so no models either.
    if (llamaAssetPatterns(false).isEmpty())
        return;
    const QJsonObject list = modelList();
    out.append(engineAddon(false, list));
    if (!llamaAssetPatterns(true).isEmpty())
        out.append(engineAddon(true, list));
    for (const QJsonValue &v : list.value(QStringLiteral("models")).toArray()) {
        if (const std::optional<Addon> model = modelFromJson(v.toObject()))
            out.append(*model);
    }
}

// ---- Dafin speech: Romanian voices (Supertonic 3, MOSS-TTS v1.5) -------------------------------

// Supertone Inc. was dissolved in 2026; its repository lives on in Supertone's own archive
// namespace, pinned here to one commit. The four ONNX files are checked by the SHA-256 Hugging Face
// publishes for them; the small JSON files and the licence, which Hugging Face keeps in git rather
// than LFS, by their git blob ids. Both sets match the independent byte-for-byte mirror
// jiangzhuo9357/supertonic-3 (upstream commit 3cadd1ee6394adea1bd021217a0e650ede09a323).
constexpr char kSupertonicRepo[] = "supertone-oss-archive/supertonic-3";
constexpr char kSupertonicRev[] = "aafc6e32416a594460b32413efc49d7fe4ce6d46";

const char kSupertonicNotice[] =
    "Supertonic 3 by Supertone Inc. Model weights, voice styles and configuration are licensed under\n"
    "the BigScience OpenRAIL-M License (dated August 18, 2022). The complete licence is installed\n"
    "with the model as LICENSE, and it is the binding text; the summary of its use restrictions\n"
    "below is Dafin's and is not a substitute for it.\n"
    "\n"
    "The code that runs the model in Dafin is ported from Supertone's MIT-licensed examples\n"
    "(github.com/supertone-inc/supertonic, archived). \"Supertonic\" and \"Supertone\" are marks of\n"
    "Supertone Inc.; Dafin is not affiliated with or endorsed by them.\n";

// Attachment A of the licence, in plain words. Paragraph 5 of the licence requires every user to
// be bound by these, which is why Extras asks for them to be accepted before installing.
const char kSupertonicTerms[] =
    "By installing Supertonic 3 you agree to its licence (BigScience OpenRAIL-M). You may not use the "
    "voices or the model:\n"
    "1. in any way that breaks a law or regulation;\n"
    "2. to exploit, harm or try to harm minors;\n"
    "3. to make or spread verifiably false information meant to harm others;\n"
    "4. to make or spread personal information that could be used to harm someone;\n"
    "5. to publish what it makes without saying clearly that it was made by a machine;\n"
    "6. to defame, belittle or harass others;\n"
    "7. to impersonate or try to impersonate anyone without their consent;\n"
    "8. for fully automated decisions that harm someone's legal rights or bind them;\n"
    "9. to discriminate against or harm people for their social behaviour or personality;\n"
    "10. to exploit the vulnerabilities of a group (age, disability, social or economic situation) "
    "so as to change their behaviour in a way that harms them or others;\n"
    "11. to discriminate against people for legally protected characteristics;\n"
    "12. to give medical advice or interpret medical results;\n"
    "13. to make or spread information for use in the administration of justice, law enforcement, "
    "immigration or asylum (such as predicting crime).\n"
    "The full licence is installed with the model and is the binding text.";

Addon supertonicAddon()
{
    Addon a;
    a.id = QStringLiteral("dafin.tts.supertonic3");
    a.version = QStringLiteral("3.0.0");
    a.name = QStringLiteral("Supertonic 3 speech (31 languages, Romanian)");
    a.description = QStringLiteral(
        "Small, fast text to speech in 31 languages including Romanian, with ten preset voices. "
        "Runs on the processor; it cannot copy a voice from a recording.");
    a.details = QStringLiteral(
        "Supertonic 3 by Supertone Inc. (about 99 million parameters, four ONNX graphs, 44.1 kHz). "
        "Runs on Dafin's AI engine (ONNX Runtime), no graphics card needed. Five female and five male "
        "preset voices; no voice copying, so tone samples do not apply to it. Supertone has closed and "
        "the model will get no updates; this is the last published version. Its licence restricts how "
        "the speech may be used: among other things, anything you publish with it must say clearly "
        "that it was made by a machine, and it must not impersonate anyone without their consent.");
    a.author = QStringLiteral("Supertone Inc.");
    a.license = QStringLiteral("OpenRAIL-M");
    a.licenseText = QString::fromLatin1(kSupertonicNotice) + QStringLiteral("\n") + QString::fromLatin1(kSupertonicTerms);
    a.terms = QString::fromLatin1(kSupertonicTerms);
    a.source = QStringLiteral("https://huggingface.co/%1 (Supertone's archive), revision %2.")
                   .arg(QLatin1String(kSupertonicRepo), QLatin1String(kSupertonicRev));
    a.kind = QStringLiteral("tts-supertonic");
    a.root = QStringLiteral("models/supertonic-3");
    const auto url = [](const char *path) {
        return QStringLiteral("https://huggingface.co/%1/resolve/%2/%3")
            .arg(QLatin1String(kSupertonicRepo), QLatin1String(kSupertonicRev), QLatin1String(path));
    };
    const auto lfs = [&](const char *path, qint64 size, const char *sha256) {
        a.files.append(File{url(path), QStringLiteral("models/supertonic-3/") + QLatin1String(path), size,
                            QByteArray(sha256), {}});
    };
    const auto blob = [&](const char *path, qint64 size, const char *sha1) {
        a.files.append(File{url(path), QStringLiteral("models/supertonic-3/") + QLatin1String(path), size,
                            {}, QByteArray(sha1)});
    };
    lfs("onnx/duration_predictor.onnx", 3700147, "c3eb91414d5ff8a7a239b7fe9e34e7e2bf8a8140d8375ffb14718b1c639325db");
    lfs("onnx/text_encoder.onnx", 36416150, "c7befd5ea8c3119769e8a6c1486c4edc6a3bc8365c67621c881bbb774b9902ff");
    lfs("onnx/vector_estimator.onnx", 256534781, "883ac868ea0275ef0e991524dc64f16b3c0376efd7c320af6b53f5b780d7c61c");
    lfs("onnx/vocoder.onnx", 101424195, "085de76dd8e8d5836d6ca66826601f615939218f90e519f70ee8a36ed2a4c4ba");
    blob("onnx/tts.json", 8253, "28575b0793c92607a0f0a292550df9bd17709a79");
    blob("onnx/unicode_indexer.json", 277676, "3aaf4d33024aff0be455633c24b3636b3a810150");
    blob("LICENSE", 15007, "1e2cbe6cef94c8cdf3ed1fcebc0f5317ca7ad5a1");
    blob("voice_styles/F1.json", 292046, "421365f307ed1535d8da16845031d0e9fa3e60c5");
    blob("voice_styles/F2.json", 292423, "b09a3a433df8a4856d1d7d64736a56ddf37a4ea3");
    blob("voice_styles/F3.json", 290794, "a366f94c77c4b440404071f1a52bed3ccf83a5ff");
    blob("voice_styles/F4.json", 291808, "39c78a52795320c6101b7eaf984c0e2352fbdc18");
    blob("voice_styles/F5.json", 291479, "06983f8816ad00a8eeb7efd37a33d457587e16f8");
    blob("voice_styles/M1.json", 291748, "bddfff85a7c4c140c11620bd7005d86681dccdac");
    blob("voice_styles/M2.json", 292055, "602ff6c4d6d48cdb71c37461f7c175d71fe8b34b");
    blob("voice_styles/M3.json", 290198, "000b60436b77619b933fdc33628ad737595e6794");
    blob("voice_styles/M4.json", 291522, "aae253ae81185fa06a6469c3f1cdff04ed121ddf");
    blob("voice_styles/M5.json", 291469, "0536b252698830f8536c077edcb94e1ce4768ab6");
    a.catalogEntry = QJsonObject{
        {QStringLiteral("id"), a.id},
        {QStringLiteral("tagline"), QStringLiteral("Romanian and 30 more languages, light enough for any computer")},
        {QStringLiteral("summary"), a.description},
        {QStringLiteral("categories"), QJsonArray{QStringLiteral("audio-cleanup")}},
        {QStringLiteral("keywords"), QJsonArray{QStringLiteral("text to speech"), QStringLiteral("tts"),
                                                QStringLiteral("voice"), QStringLiteral("romanian"),
                                                QStringLiteral("română"), QStringLiteral("supertonic")}},
        {QStringLiteral("icon"), QStringLiteral("audio")},
        {QStringLiteral("unlocks"),
         QJsonArray{QJsonObject{{QStringLiteral("label"), QStringLiteral("Supertonic voices")},
                                {QStringLiteral("location"), QStringLiteral("Speech tab")}}}},
        {QStringLiteral("requires"), QJsonArray{runtimeRequirement()}},
        {QStringLiteral("voiceSamples"), QStringLiteral("supertonic")},
        {QStringLiteral("tryOnline"),
         QJsonObject{{QStringLiteral("url"), QStringLiteral("https://huggingface.co/spaces/Supertone/supertonic-3")},
                     {QStringLiteral("label"), QStringLiteral("Listen to the voices online")},
                     {QStringLiteral("note"),
                      QStringLiteral("Supertone's own demo runs this same model in your browser: pick Romanian, a "
                                     "voice and type your own text. It has no letter ă (it says casă like casa), so "
                                     "try a sentence where that matters.")}}},
        {QStringLiteral("order"), 31},
    };
    return a;
}

// openmoss (github.com/pwilkin/openmoss, Apache-2.0): MOSS-TTS in C++ on llama.cpp. The Vulkan build
// runs on NVIDIA, AMD and Intel graphics cards; there is no macOS or ARM build.
constexpr char kOpenMossTag[] = "v0.3.0";

QStringList openMossAssetPatterns()
{
    const QString platform = currentPlatform();
    if (platform == QLatin1String("win-x64"))
        return {QStringLiteral("^moss-tts-vulkan-windows-x64\\.zip$")};
    if (platform == QLatin1String("linux-x64"))
        return {QStringLiteral("^moss-tts-vulkan-linux-x64\\.tar\\.gz$")};
    return {};
}

const char kMossNotice[] =
    "MOSS-TTS v1.5 (Local Transformer) by the OpenMOSS team, converted to GGUF by ilintar for openmoss;\n"
    "openmoss by Piotr Wilkin and contributors. Both are licensed under the Apache License, Version 2.0\n"
    "(the \"License\"); you may not use these files except in compliance with the License. You may\n"
    "obtain a copy of the License at\n"
    "\n"
    "    https://www.apache.org/licenses/LICENSE-2.0\n"
    "\n"
    "Unless required by applicable law or agreed to in writing, software distributed under the\n"
    "License is distributed on an \"AS IS\" BASIS, WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND,\n"
    "either express or implied. See the License for the specific language governing permissions\n"
    "and limitations under the License.\n";

QJsonObject mossEngineRequirement()
{
    return QJsonObject{{QStringLiteral("kind"), QStringLiteral("moss-tts-server")},
                       {QStringLiteral("prefer"),
                        QJsonObject{{currentPlatform(), QStringLiteral("dafin.moss-tts-server.vulkan")}}},
                       {QStringLiteral("default"), QStringLiteral("dafin.moss-tts-server.vulkan")},
                       {QStringLiteral("reason"), QStringLiteral("Runs on the MOSS speech engine")}};
}

void appendMoss(QList<Addon> &out)
{
    if (openMossAssetPatterns().isEmpty())
        return; // no build of the engine for this computer
    Addon engine;
    engine.id = QStringLiteral("dafin.moss-tts-server.vulkan");
    engine.version = QStringLiteral("0.3.0");
    engine.name = QStringLiteral("MOSS speech engine (graphics card)");
    engine.description = QStringLiteral("The program that runs MOSS-TTS voices on a graphics card (NVIDIA, AMD or Intel).");
    engine.details = QStringLiteral(
        "openmoss's moss-tts-server, a C++ program built on llama.cpp (Vulkan build). Dafin starts it "
        "only while you make speech with MOSS, talks to it on this computer only (127.0.0.1), and stops "
        "it after ten minutes without use so the memory is given back.");
    engine.author = QStringLiteral("Piotr Wilkin and contributors (openmoss)");
    engine.license = QStringLiteral("Apache-2.0");
    engine.licenseText = QString::fromLatin1(kMossNotice);
    engine.source = QStringLiteral("Release build from https://github.com/pwilkin/openmoss/releases (tag %1 or newer), "
                                   "checked against the SHA-256 GitHub publishes for it.")
                        .arg(QLatin1String(kOpenMossTag));
    engine.kind = QStringLiteral("moss-tts-server");
    engine.root = QStringLiteral("moss/vulkan");
    engine.extract = true;
    engine.resolve.source = Resolve::Source::GitHubRelease;
    engine.resolve.repo = QStringLiteral("pwilkin/openmoss");
    engine.resolve.tag = QLatin1String(kOpenMossTag);
    engine.resolve.patterns = openMossAssetPatterns();
    engine.resolve.targetDir = QStringLiteral("download");
    engine.resolve.approxSize = 17ll * 1024 * 1024;
    engine.catalogEntry = QJsonObject{
        {QStringLiteral("id"), engine.id},
        {QStringLiteral("tagline"), QStringLiteral("Runs MOSS-TTS voices on the graphics card")},
        {QStringLiteral("summary"), engine.description},
        {QStringLiteral("categories"), QJsonArray{QStringLiteral("engines-runtimes")}},
        {QStringLiteral("keywords"), QJsonArray{QStringLiteral("moss"), QStringLiteral("tts"), QStringLiteral("gpu")}},
        {QStringLiteral("icon"), QStringLiteral("gauge")},
        {QStringLiteral("order"), 42},
    };
    out.append(engine);

    // MOSS-TTS-Local-Transformer v1.5: a 4-billion-parameter backbone plus the sidecar holding the
    // audio heads and codec, 8-bit. Pinned to one commit, checked by the SHA-256 Hugging Face lists.
    Addon model;
    model.id = QStringLiteral("dafin.tts.moss15.local");
    model.version = QStringLiteral("1.5.0");
    model.name = QStringLiteral("MOSS-TTS v1.5 voices (31 languages, Romanian, voice copying)");
    model.description = QStringLiteral(
        "Expressive text to speech in 31 languages including Romanian that copies a voice from a short "
        "recording, so your own voices and tone samples work. Large (9.1 GB): it needs a graphics card with "
        "at least 6 GB; with less than 12 GB part of it runs on the processor, which is slower.");
    model.details = QStringLiteral(
        "MOSS-TTS-Local-Transformer v1.5 by OpenMOSS (Apache-2.0): a Qwen3 4B backbone with a local "
        "transformer for the audio codes, 48 kHz, as 8-bit GGUF for openmoss. Two files: the backbone "
        "(4.6 GB) and its sidecar with the audio heads and codec (4.5 GB). Copying a voice reads the "
        "recording once per line, which takes a few seconds on a graphics card. On cards with less than 12 GB "
        "Dafin keeps the sidecar on the processor (openmoss's --aux-cpu), so the backbone alone fits: an "
        "8 GB card works, more slowly. It has no speed control, so Dafin applies the pace afterwards. Off "
        "in low-spec mode.");
    model.author = QStringLiteral("OpenMOSS team · GGUF conversion by ilintar");
    model.license = QStringLiteral("Apache-2.0");
    model.licenseText = QString::fromLatin1(kMossNotice);
    model.source = QStringLiteral(
        "Weights: https://huggingface.co/OpenMOSS-Team/MOSS-TTS-Local-Transformer-v1.5 (Apache-2.0). "
        "GGUF: https://huggingface.co/ilintar/moss-tts-local-gguf, revision "
        "9bfc4d52c9b2e8ee61c12384cbe606212bc743f7.");
    model.kind = QStringLiteral("tts-moss");
    model.root = QStringLiteral("models/moss-tts-local-1.5");
    const QString base = QStringLiteral(
        "https://huggingface.co/ilintar/moss-tts-local-gguf/resolve/9bfc4d52c9b2e8ee61c12384cbe606212bc743f7/");
    model.files.append(File{base + QStringLiteral("moss-tts-local-1.5-q8_0.gguf"),
                            QStringLiteral("models/moss-tts-local-1.5/moss-tts-local-1.5-q8_0.gguf"), 4645051104,
                            QByteArrayLiteral("71d19fe18e443749b72cdb1ab0575797676017393d37eaef6898eb791bba4069"), {}});
    model.files.append(File{base + QStringLiteral("moss-tts-local-1.5-q8_0.extras.gguf"),
                            QStringLiteral("models/moss-tts-local-1.5/moss-tts-local-1.5-q8_0.extras.gguf"), 4462667968,
                            QByteArrayLiteral("687fec93e8e3a2bcc4c973444cbec41f88387bd1f297678dde093324e03090e6"), {}});
    model.catalogEntry = QJsonObject{
        {QStringLiteral("id"), model.id},
        {QStringLiteral("tagline"), QStringLiteral("Romanian with your own voice, on a graphics card")},
        {QStringLiteral("summary"), model.description},
        {QStringLiteral("categories"), QJsonArray{QStringLiteral("audio-cleanup")}},
        {QStringLiteral("keywords"), QJsonArray{QStringLiteral("text to speech"), QStringLiteral("tts"),
                                                QStringLiteral("voice cloning"), QStringLiteral("romanian"),
                                                QStringLiteral("română"), QStringLiteral("moss")}},
        {QStringLiteral("icon"), QStringLiteral("audio")},
        {QStringLiteral("unlocks"),
         QJsonArray{QJsonObject{{QStringLiteral("label"), QStringLiteral("MOSS voices")},
                                {QStringLiteral("location"), QStringLiteral("Speech tab")}}}},
        {QStringLiteral("requires"), QJsonArray{mossEngineRequirement()}},
        {QStringLiteral("voiceSamples"), QStringLiteral("moss")},
        {QStringLiteral("tryOnline"),
         QJsonObject{{QStringLiteral("url"), QStringLiteral("https://huggingface.co/spaces/OpenMOSS-Team/MOSS-TTS-v1.5")},
                     {QStringLiteral("label"), QStringLiteral("Try it with your own voice online")},
                     {QStringLiteral("note"),
                      QStringLiteral("OpenMOSS's demo on Hugging Face: upload a short recording of the voice you "
                                     "want, choose Romanian and type a line, before downloading 9.1 GB. It runs the "
                                     "larger 8-billion version of MOSS-TTS v1.5, so the download here sounds close "
                                     "to it but not identical. What you upload goes to Hugging Face, not to Dafin.")}}},
        {QStringLiteral("order"), 32},
    };
    out.append(model);
}

QMutex &resolvedMutex()
{
    static QMutex mutex;
    return mutex;
}

QHash<QString, QList<File>> &resolvedFiles()
{
    static QHash<QString, QList<File>> files;
    return files;
}

// Unpacks a downloaded .zip or .tar.gz into `dir`, dropping a single top folder that holds
// everything (llama.cpp's archives have one). Blocking; runs on the install worker.
bool unpackArchive(const QString &archive, const QString &dir, const std::function<bool()> &cancelled,
                   QString *error)
{
    if (!QDir().mkpath(dir)) {
        *error = QStringLiteral("Cannot create %1").arg(dir);
        return false;
    }
    if (archive.endsWith(QLatin1String(".zip"), Qt::CaseInsensitive)) {
        QFile file(archive);
        if (!file.open(QIODevice::ReadOnly)) {
            *error = QStringLiteral("Could not open the download: %1").arg(file.errorString());
            return false;
        }
        QString readError;
        const QList<drift::zip::Entry> entries = drift::zip::readEntries(file, &readError);
        if (entries.isEmpty()) {
            *error = readError.isEmpty() ? QStringLiteral("The download is an empty archive") : readError;
            return false;
        }
        QString prefix;
        {
            const QString first = entries.first().path;
            const int slash = first.indexOf(QLatin1Char('/'));
            if (slash > 0) {
                prefix = first.left(slash + 1);
                for (const drift::zip::Entry &e : entries) {
                    if (!e.path.startsWith(prefix)) {
                        prefix.clear();
                        break;
                    }
                }
            }
        }
        for (const drift::zip::Entry &entry : entries) {
            if (cancelled()) {
                *error = QStringLiteral("Cancelled");
                return false;
            }
            const QString relative = entry.path.mid(prefix.size());
            if (entry.isDir || relative.isEmpty())
                continue;
            QByteArray data;
            if (!drift::zip::extractEntry(file, entry, data, 1024ll * 1024 * 1024)) {
                *error = QStringLiteral("Could not unpack %1").arg(entry.path);
                return false;
            }
            const QString target = QDir(dir).filePath(relative);
            QDir().mkpath(QFileInfo(target).absolutePath());
            QSaveFile out(target);
            if (!out.open(QIODevice::WriteOnly) || out.write(data) != data.size() || !out.commit()) {
                *error = QStringLiteral("Could not write %1").arg(relative);
                return false;
            }
        }
        return true;
    }

    // .tar.gz: the system's tar (Linux always has one; Windows 10 and newer ship bsdtar).
#if !QT_CONFIG(process)
    *error = QStringLiteral("This device cannot unpack .tar.gz downloads");
    return false;
#else
    QProcess tar;
    tar.start(QStringLiteral("tar"), {QStringLiteral("-xzf"), archive, QStringLiteral("-C"), dir});
    if (!tar.waitForStarted(10000)) {
        *error = QStringLiteral("Could not run tar to unpack the download");
        return false;
    }
    while (!tar.waitForFinished(500)) {
        if (cancelled()) {
            tar.kill();
            tar.waitForFinished(2000);
            *error = QStringLiteral("Cancelled");
            return false;
        }
    }
    if (tar.exitStatus() != QProcess::NormalExit || tar.exitCode() != 0) {
        *error = QStringLiteral("Could not unpack the download: %1")
                     .arg(QString::fromLocal8Bit(tar.readAllStandardError()).trimmed().left(300));
        return false;
    }
    // One top folder holding everything: move its contents up.
    const QStringList top = QDir(dir).entryList(QDir::AllEntries | QDir::NoDotAndDotDot | QDir::Hidden);
    if (top.size() == 1 && QFileInfo(QDir(dir).filePath(top.first())).isDir()) {
        const QString inner = QDir(dir).filePath(top.first());
        const QString moved = dir + QStringLiteral(".inner");
        QDir(moved).removeRecursively();
        if (QDir().rename(inner, moved)) {
            QDir(dir).removeRecursively();
            QDir().rename(moved, dir);
        }
    }
    return true;
#endif
}

// ---- Dafin AI music: ACE-Step 1.5, HeartMuLa, YuE2 on audio.cpp ---------------------------------

// audio.cpp (github.com/0xShug0/audio.cpp, Apache-2.0, ShugoAI LLC): one C++ program on ggml that runs
// all three song models, so nothing needs Python. Its release builds bundle audiocpp_cli with the ggml
// libraries; Dafin runs the CLI once per song (AiMusic.cpp). The Vulkan build runs on NVIDIA, AMD and
// Intel graphics cards and still has the processor backend; the CPU build is for computers without one.
constexpr char kAudioCppTag[] = "v0.9.8";

QStringList audioCppAssetPatterns(bool vulkan)
{
    const QString platform = currentPlatform();
    const QString flavour = vulkan ? QStringLiteral("vulkan") : QStringLiteral("cpu");
    // The "portable" builds leave out instructions an older processor may not have; they come first.
    if (platform == QLatin1String("win-x64"))
        return {QStringLiteral("^audio-v.+-bin-windows-x64-%1-portable\\.zip$").arg(flavour),
                QStringLiteral("^audio-v.+-bin-windows-x64-%1\\.zip$").arg(flavour)};
    if (platform == QLatin1String("linux-x64"))
        return {QStringLiteral("^audio-v.+-bin-ubuntu-x64-%1-portable\\.tar\\.gz$").arg(flavour),
                QStringLiteral("^audio-v.+-bin-ubuntu-x64-%1\\.tar\\.gz$").arg(flavour)};
    return {};
}

const char kAudioCppNotice[] =
    "audio.cpp, Copyright 2026 ShugoAI LLC, and contributors.\n"
    "Licensed under the Apache License, Version 2.0 (the \"License\"); you may not use these files\n"
    "except in compliance with the License. You may obtain a copy of the License at\n"
    "\n"
    "    https://www.apache.org/licenses/LICENSE-2.0\n"
    "\n"
    "Unless required by applicable law or agreed to in writing, software distributed under the\n"
    "License is distributed on an \"AS IS\" BASIS, WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND,\n"
    "either express or implied. See the License for the specific language governing permissions\n"
    "and limitations under the License.\n"
    "\n"
    "The release build bundles ggml (MIT, the ggml authors). The complete licence is installed beside\n"
    "the program as LICENSE.\n";

const char kAceStepNotice[] =
    "ACE-Step 1.5 by ACE Studio and StepFun, MIT License. GGUF conversion by the audio.cpp project.\n"
    "\n"
    "Permission is hereby granted, free of charge, to any person obtaining a copy of this software\n"
    "and associated documentation files (the \"Software\"), to deal in the Software without\n"
    "restriction, including without limitation the rights to use, copy, modify, merge, publish,\n"
    "distribute, sublicense, and/or sell copies of the Software, and to permit persons to whom the\n"
    "Software is furnished to do so, subject to the following conditions:\n"
    "\n"
    "The above copyright notice and this permission notice shall be included in all copies or\n"
    "substantial portions of the Software.\n"
    "\n"
    "THE SOFTWARE IS PROVIDED \"AS IS\", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING\n"
    "BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND\n"
    "NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM,\n"
    "DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,\n"
    "OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.\n";

const char kHeartMuLaNotice[] =
    "HeartMuLa-oss-3B and HeartCodec-oss by the HeartMuLa team. GGUF conversion by the audio.cpp project.\n"
    "Licensed under the Apache License, Version 2.0 (the \"License\"); you may not use these files\n"
    "except in compliance with the License. You may obtain a copy of the License at\n"
    "\n"
    "    https://www.apache.org/licenses/LICENSE-2.0\n"
    "\n"
    "Unless required by applicable law or agreed to in writing, software distributed under the\n"
    "License is distributed on an \"AS IS\" BASIS, WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND,\n"
    "either express or implied. See the License for the specific language governing permissions\n"
    "and limitations under the License.\n";

const char kYue2Notice[] =
    "YuE2-3B and YuE2-Vae by M-A-P (Multimodal Art Projection) and HKUST. GGUF conversion by the\n"
    "audio.cpp project. Licensed under the Creative Commons Attribution-NonCommercial 4.0\n"
    "International License (CC BY-NC 4.0): https://creativecommons.org/licenses/by-nc/4.0/legalcode\n"
    "\n"
    "You may share and adapt the model for non-commercial purposes only, giving appropriate credit\n"
    "(\"YuE2 by M-A-P\"), linking to the licence and saying whether changes were made. The licence\n"
    "comes with no warranties. The legal code at the address above is the binding text.\n";

// Shown in Extras and in the Audio tab with an "I accept" box; installing waits for it.
const char kYue2Terms[] =
    "YuE2 is licensed for non-commercial use only (CC BY-NC 4.0). By installing it you agree that:\n"
    "1. you will not use YuE2, or the songs it makes, for commercial purposes: no monetised videos or "
    "channels, no sponsored content, no paid client work, no selling or licensing the songs, and no "
    "streaming-platform releases that earn money, unless M-A-P gives you permission;\n"
    "2. when you share a song made with it, you credit \"YuE2 by M-A-P\" and say it was made with AI;\n"
    "3. you will not use it to imitate a real singer's voice or to copy an existing song.\n"
    "For monetised videos, use ACE-Step 1.5 (MIT) or HeartMuLa (Apache-2.0) instead. "
    "The full licence is installed with the model and is the binding text.";

const char kVevo2Notice[] =
    "Vevo2 by Xueyao Zhang and others (Amphion). GGUF conversion by the audio.cpp project. Licensed\n"
    "under the Creative Commons Attribution-NonCommercial-NoDerivatives 4.0 International License\n"
    "(CC BY-NC-ND 4.0): https://creativecommons.org/licenses/by-nc-nd/4.0/legalcode\n"
    "\n"
    "The licence comes with no warranties. The legal code at the address above is the binding text.\n";

const char kVevo2Terms[] =
    "Vevo2 is licensed for non-commercial use only (CC BY-NC-ND 4.0). By installing it you agree that:\n"
    "1. you will not use it for commercial purposes: no monetised videos or channels, no sponsored "
    "content and no paid work;\n"
    "2. you will only use it on your own voice, or one you have permission for.\n"
    "For monetised videos use the intonation \"Mine\" instead: it needs no extra model and has no such "
    "limit. The full licence is the binding text.";

QJsonObject audioCppRequirement()
{
    return QJsonObject{{QStringLiteral("kind"), QStringLiteral("audiocpp")},
                       {QStringLiteral("prefer"),
                        QJsonObject{{currentPlatform(), QStringLiteral("dafin.audiocpp.vulkan")}}},
                       {QStringLiteral("default"), QStringLiteral("dafin.audiocpp.vulkan")},
                       {QStringLiteral("reason"), QStringLiteral("Runs on the AI music and voice engine")}};
}

Addon audioCppEngine(bool vulkan)
{
    Addon a;
    a.id = vulkan ? QStringLiteral("dafin.audiocpp.vulkan") : QStringLiteral("dafin.audiocpp.cpu");
    a.version = QStringLiteral("0.9.8");
    a.name = vulkan ? QStringLiteral("AI music and voice engine — graphics card (Vulkan)")
                    : QStringLiteral("AI music and voice engine — processor (CPU)");
    a.description = vulkan
        ? QStringLiteral("Runs the AI music models on any graphics card (NVIDIA, AMD or Intel), and on the processor when a song needs more memory than the card has.")
        : QStringLiteral("Runs the AI music models on the processor, for computers without a graphics card. A song takes many minutes.");
    a.details = QStringLiteral(
        "audio.cpp's command-line program (audiocpp_cli), a C++ program on ggml that runs ACE-Step 1.5, "
        "HeartMuLa, YuE2, Kitten TTS and Audio8-TTS without Python. Dafin starts it for each song or "
        "piece of speech, on this computer only, and it closes when done, so the memory is given back.");
    a.author = QStringLiteral("ShugoAI LLC and contributors (audio.cpp)");
    a.license = QStringLiteral("Apache-2.0");
    a.licenseText = QString::fromLatin1(kAudioCppNotice);
    a.source = QStringLiteral("Release build from https://github.com/0xShug0/audio.cpp/releases (tag %1 or newer), "
                              "checked against the SHA-256 GitHub publishes for it.")
                   .arg(QLatin1String(kAudioCppTag));
    a.kind = QStringLiteral("audiocpp");
    a.root = vulkan ? QStringLiteral("audiocpp/vulkan") : QStringLiteral("audiocpp/cpu");
    a.extract = true;
    a.resolve.source = Resolve::Source::GitHubRelease;
    a.resolve.repo = QStringLiteral("0xShug0/audio.cpp");
    a.resolve.tag = QLatin1String(kAudioCppTag);
    a.resolve.patterns = audioCppAssetPatterns(vulkan);
    a.resolve.targetDir = QStringLiteral("download");
    a.resolve.approxSize = vulkan ? 90ll * 1000 * 1000 : 60ll * 1000 * 1000;
    a.catalogEntry = QJsonObject{
        {QStringLiteral("id"), a.id},
        {QStringLiteral("tagline"), vulkan ? QStringLiteral("Makes AI songs on your graphics card")
                                           : QStringLiteral("Makes AI songs on the processor")},
        {QStringLiteral("summary"), a.description},
        {QStringLiteral("categories"), QJsonArray{QStringLiteral("engines-runtimes")}},
        {QStringLiteral("keywords"), QJsonArray{QStringLiteral("music"), QStringLiteral("audio.cpp"),
                                                vulkan ? QStringLiteral("gpu") : QStringLiteral("cpu")}},
        {QStringLiteral("icon"), vulkan ? QStringLiteral("gauge") : QStringLiteral("cpu")},
        {QStringLiteral("unlocks"),
         QJsonArray{QJsonObject{{QStringLiteral("label"), QStringLiteral("AI music")},
                                {QStringLiteral("location"), QStringLiteral("Audio tab")}}}},
        {QStringLiteral("order"), vulkan ? 44 : 45},
    };
    return a;
}

struct MusicModelSpec
{
    const char *id;
    const char *version;
    const char *name;
    const char *kind;
    const char *root;
    const char *repo;
    QStringList patterns;
    qint64 approxSize;
    const char *description;
    const char *details;
    const char *author;
    const char *license;
    const char *notice;
    const char *terms; // nullptr: none to accept
    const char *source;
    const char *tagline;
    const char *tryUrl;
    int order;
};

Addon musicModel(const MusicModelSpec &spec)
{
    Addon a;
    a.id = QLatin1String(spec.id);
    a.version = QLatin1String(spec.version);
    a.name = QString::fromUtf8(spec.name);
    a.description = QString::fromUtf8(spec.description);
    a.details = QString::fromUtf8(spec.details);
    a.author = QString::fromUtf8(spec.author);
    a.license = QLatin1String(spec.license);
    a.licenseText = QString::fromUtf8(spec.notice);
    if (spec.terms)
        a.terms = QString::fromUtf8(spec.terms);
    a.source = QString::fromUtf8(spec.source);
    a.kind = QLatin1String(spec.kind);
    a.root = QLatin1String(spec.root);
    a.resolve.source = Resolve::Source::HuggingFace;
    a.resolve.repo = QLatin1String(spec.repo);
    a.resolve.patterns = spec.patterns;
    a.resolve.targetDir = QLatin1String(spec.root);
    a.resolve.approxSize = spec.approxSize;
    a.resolve.everyPattern = true;
    a.catalogEntry = QJsonObject{
        {QStringLiteral("id"), a.id},
        {QStringLiteral("tagline"), QString::fromUtf8(spec.tagline)},
        {QStringLiteral("summary"), a.description},
        {QStringLiteral("categories"), QJsonArray{QStringLiteral("ai-music")}},
        {QStringLiteral("keywords"), QJsonArray{QStringLiteral("music"), QStringLiteral("song"),
                                                QStringLiteral("ai music"), QStringLiteral("lyrics"),
                                                QStringLiteral("suno")}},
        {QStringLiteral("icon"), QStringLiteral("audio")},
        {QStringLiteral("unlocks"),
         QJsonArray{QJsonObject{{QStringLiteral("label"), QStringLiteral("AI music")},
                                {QStringLiteral("location"), QStringLiteral("Audio tab › AI music")}}}},
        {QStringLiteral("requires"), QJsonArray{audioCppRequirement()}},
        {QStringLiteral("tryOnline"),
         QJsonObject{{QStringLiteral("url"), QLatin1String(spec.tryUrl)},
                     {QStringLiteral("label"), QStringLiteral("Hear it online first")},
                     {QStringLiteral("note"),
                      QStringLiteral("The makers' demo on Hugging Face, before you download several gigabytes. "
                                     "What you type there goes to Hugging Face, not to Dafin.")}}},
        {QStringLiteral("order"), spec.order},
    };
    return a;
}

// ---- Dafin voices on audio.cpp: Kitten TTS and Audio8-TTS -----------------------------------------

// Kitten TTS Mini and TTS2 Mini turn text into sounds with eSpeak NG, which audio.cpp's release
// builds load but do not carry. The espeakng-loader wheel is a zip with the library and its data.
bool appendEspeak(QList<Addon> &out)
{
    Addon a;
    const QString platform = currentPlatform();
    QString url;
    QByteArray sha;
    qint64 size = 0;
    if (platform == QLatin1String("win-x64")) {
        url = QStringLiteral("https://files.pythonhosted.org/packages/9d/ed/"
                             "a3d872fbad4f3a3f3db0e8c31768ab14e77cd77306de16b8b20b1e1df7ea/"
                             "espeakng_loader-0.2.4-py3-none-win_amd64.whl");
        sha = "41f1e08ac9deda2efd1ea9de0b81dab9f5ae3c4b24284f76533d0a7b1dd7abd7";
        size = 9437292;
    } else if (platform == QLatin1String("linux-x64")) {
        url = QStringLiteral("https://files.pythonhosted.org/packages/de/1e/"
                             "25ec5ab07528c0fbb215a61800a38eca05c8a99445515a02d7fa5debcb32/"
                             "espeakng_loader-0.2.4-py3-none-manylinux_2_17_x86_64.manylinux2014_x86_64.whl");
        sha = "08721baf27d13d461f6be6eed9a65277e70d68234ff484fd8b9897b222cdcb6d";
        size = 10078484;
    } else {
        return false;
    }
    a.id = QStringLiteral("dafin.espeak-ng");
    a.version = QStringLiteral("0.2.4");
    a.name = QStringLiteral("eSpeak NG (pronunciation for Kitten TTS and accents)");
    a.description = QStringLiteral("Turns text into speech sounds for the two small Kitten TTS voices and for Improve accent.");
    a.details = QStringLiteral("The eSpeak NG library and its language data, as packaged by espeakng-loader on PyPI.");
    a.author = QStringLiteral("eSpeak NG contributors");
    a.license = QStringLiteral("GPL-3.0-or-later");
    a.source = QStringLiteral("https://pypi.org/project/espeakng-loader/0.2.4/ (source: "
                              "https://github.com/espeak-ng/espeak-ng)");
    a.kind = QStringLiteral("espeak-ng");
    a.root = QStringLiteral("espeak-ng");
    a.extract = true;
    a.files.append(File{url, QStringLiteral("download/espeak-ng.zip"), size, sha});
    a.catalogEntry = QJsonObject{
        {QStringLiteral("id"), a.id},
        {QStringLiteral("tagline"), QStringLiteral("Pronunciation for Kitten TTS")},
        {QStringLiteral("summary"), a.description},
        {QStringLiteral("categories"), QJsonArray{QStringLiteral("engines-runtimes")}},
        {QStringLiteral("keywords"), QJsonArray{QStringLiteral("tts"), QStringLiteral("espeak")}},
        {QStringLiteral("icon"), QStringLiteral("audio")},
        {QStringLiteral("order"), 46},
    };
    out.append(a);
    return true;
}

struct VoiceModelSpec
{
    const char *id;
    const char *version;
    const char *name;
    const char *kind;
    const char *root;
    const char *repo;
    QString pattern;
    qint64 approxSize;
    const char *description;
    const char *author;
    const char *license;
    const char *terms; // nullptr: none to accept
    const char *source;
    bool espeak;
    int order;
};

Addon voiceModel(const VoiceModelSpec &spec)
{
    Addon a;
    a.id = QLatin1String(spec.id);
    a.version = QLatin1String(spec.version);
    a.name = QString::fromUtf8(spec.name);
    a.description = QString::fromUtf8(spec.description);
    a.details = a.description;
    a.author = QString::fromUtf8(spec.author);
    a.license = QString::fromUtf8(spec.license);
    if (spec.terms)
        a.terms = QString::fromUtf8(spec.terms);
    a.source = QString::fromUtf8(spec.source);
    a.kind = QLatin1String(spec.kind);
    a.root = QLatin1String(spec.root);
    a.resolve.source = Resolve::Source::HuggingFace;
    a.resolve.repo = QLatin1String(spec.repo);
    a.resolve.patterns = {spec.pattern};
    a.resolve.targetDir = QLatin1String(spec.root);
    a.resolve.approxSize = spec.approxSize;
    a.resolve.everyPattern = true;
    QJsonArray needs{audioCppRequirement()};
    if (spec.espeak)
        needs.append(QJsonObject{{QStringLiteral("kind"), QStringLiteral("espeak-ng")},
                                 {QStringLiteral("default"), QStringLiteral("dafin.espeak-ng")},
                                 {QStringLiteral("reason"), QStringLiteral("Pronounces the words")}});
    a.catalogEntry = QJsonObject{
        {QStringLiteral("id"), a.id},
        {QStringLiteral("tagline"), a.name},
        {QStringLiteral("summary"), a.description},
        {QStringLiteral("categories"), QJsonArray{QStringLiteral("audio-cleanup")}},
        {QStringLiteral("keywords"), QJsonArray{QStringLiteral("text to speech"), QStringLiteral("tts"),
                                                QStringLiteral("voice"), QStringLiteral("speech")}},
        {QStringLiteral("icon"), QStringLiteral("audio")},
        {QStringLiteral("unlocks"),
         QJsonArray{QJsonObject{{QStringLiteral("label"), a.name},
                                {QStringLiteral("location"), QStringLiteral("Speech tab")}}}},
        {QStringLiteral("requires"), needs},
        {QStringLiteral("order"), spec.order},
    };
    return a;
}

void appendAudioCppVoices(QList<Addon> &out)
{
    if (audioCppAssetPatterns(true).isEmpty())
        return;
    const bool espeak = appendEspeak(out);
    if (espeak) {
        out.append(voiceModel(VoiceModelSpec{
            "dafin.tts.kitten-mini", "0.8.0", "Kitten TTS Mini (English, 8 voices)", "tts-kitten-mini",
            "models/kitten-mini", "audio-cpp/audio.cpp-gguf",
            QStringLiteral("^KittenTTS-GGUF/kitten-tts-mini-0\\.8-orig\\.gguf$"), 302ll * 1000 * 1000,
            "A small English voice model with eight voices, quick on any computer.",
            "KittenML · GGUF by the audio.cpp project", "Apache-2.0", nullptr,
            "Weights: https://huggingface.co/KittenML (Apache-2.0). GGUF: "
            "https://huggingface.co/audio-cpp/audio.cpp-gguf", true, 32}));
        out.append(voiceModel(VoiceModelSpec{
            "dafin.tts.kitten2-mini", "2.0.0", "Kitten TTS2 Mini (15 languages)", "tts-kitten-mini2",
            "models/kitten2-mini", "audio-cpp/audio.cpp-gguf",
            QStringLiteral("^KittenTTS-GGUF/kitten-tts-2-mini-f32\\.gguf$"), 330ll * 1000 * 1000,
            "A small voice model with preset voices in 15 languages, quick on any computer.",
            "KittenML · GGUF by the audio.cpp project", "Apache-2.0", nullptr,
            "Weights: https://huggingface.co/KittenML/kitten-tts-2-mini (Apache-2.0). GGUF: "
            "https://huggingface.co/audio-cpp/audio.cpp-gguf", true, 33}));
    }
    out.append(voiceModel(VoiceModelSpec{
        "dafin.tts.kitten2", "2.0.0", "Kitten-TTS 2 (100+ voices, voice copying)", "tts-kitten2",
        "models/kitten-tts-2", "audio-cpp/audio.cpp-gguf",
        QStringLiteral("^KittenTTS2-GGUF/kitten-tts2-20261021-q8_0\\.gguf$"), 3340ll * 1000 * 1000,
        "Over 100 prepared voices in 16 languages, voice copying, emotions, laughs and stress.",
        "Stellon Labs (KittenML) · GGUF by the audio.cpp project", "Stellon Labs Community License",
        "Kitten-TTS 2's weights are under the Stellon Labs Community License. In short: research, "
        "non-commercial and limited commercial use are free; the commercial grant ends once you pass "
        "USD 1,000,000 in yearly revenue or total funding, after which you need a licence from Stellon "
        "Labs. Passing on the weights or a product built on them needs attribution. The full text at "
        "https://huggingface.co/KittenML/kitten-tts-2 is binding.",
        "Weights: https://huggingface.co/KittenML/kitten-tts-2. GGUF: "
        "https://huggingface.co/audio-cpp/audio.cpp-gguf", false, 34}));
    out.append(voiceModel(VoiceModelSpec{
        "dafin.tts.audio8", "0.6.0", "Audio8-TTS Realistic 0.6B (voice copying)", "tts-audio8",
        "models/audio8", "audio-cpp/Audio8-TTS-Realistic-0.6b-GGUF",
        QStringLiteral("^audio8-tts-realistic-0\\.6b-q8_0\\.gguf$"), 1430ll * 1000 * 1000,
        "Copies a voice from a short recording, or speaks in its own, in 23 languages.",
        "Edge0 AI (Audio8) · GGUF by the audio.cpp project", "Apache-2.0", nullptr,
        "Weights: https://huggingface.co/Edge0/Audio8-TTS-Realistic-Air (Apache-2.0). GGUF: "
        "https://huggingface.co/audio-cpp/Audio8-TTS-Realistic-0.6b-GGUF", false, 35}));
}

// Dafin: AI › Improve accent (AccentEngine). Both downloads run on the audio.cpp program above.
void appendAccents(QList<Addon> &out)
{
    if (audioCppAssetPatterns(true).isEmpty())
        return;
    const auto catalogEntry = [](const Addon &a, const QString &tagline, const QJsonArray &needs, int order) {
        return QJsonObject{
            {QStringLiteral("id"), a.id},
            {QStringLiteral("tagline"), tagline},
            {QStringLiteral("summary"), a.description},
            {QStringLiteral("categories"), QJsonArray{QStringLiteral("audio-cleanup")}},
            {QStringLiteral("keywords"), QJsonArray{QStringLiteral("accent"), QStringLiteral("pronunciation"),
                                                    QStringLiteral("voice"), QStringLiteral("speech"),
                                                    QStringLiteral("american"), QStringLiteral("british")}},
            {QStringLiteral("icon"), QStringLiteral("audio")},
            {QStringLiteral("unlocks"),
             QJsonArray{QJsonObject{{QStringLiteral("label"), QStringLiteral("Improve accent")},
                                    {QStringLiteral("location"), QStringLiteral("AI tab, Speech tab")}}}},
            {QStringLiteral("requires"), needs},
            {QStringLiteral("order"), order},
        };
    };

    Addon voices;
    voices.id = QStringLiteral("dafin.accent.voices");
    voices.version = QStringLiteral("1.0.0");
    voices.name = QStringLiteral("Accents (American, British and six more)");
    voices.description = QStringLiteral(
        "Gives a voice recording a native accent and keeps the speaker's voice. Eight accents, on any computer.");
    voices.details = QStringLiteral(
        "Two models: Kokoro 82M reads the recording's words in a native voice, and Chatterbox's voice "
        "conversion turns that reading back into the speaker's voice. They run one after the other on "
        "Dafin's audio.cpp engine; the second uses the graphics card when it has 4 GB or more.");
    voices.author = QStringLiteral("hexgrad (Kokoro) · Resemble AI (Chatterbox) · GGUF by the audio.cpp project");
    voices.license = QStringLiteral("Apache-2.0 AND MIT");
    voices.source = QStringLiteral("Weights: https://huggingface.co/hexgrad/Kokoro-82M (Apache-2.0), "
                                   "https://huggingface.co/ResembleAI/chatterbox (MIT). GGUF: "
                                   "https://huggingface.co/audio-cpp/audio.cpp-gguf");
    voices.kind = QStringLiteral("accent-voices");
    voices.root = QStringLiteral("models/accent-voices");
    voices.resolve.source = Resolve::Source::HuggingFace;
    voices.resolve.repo = QStringLiteral("audio-cpp/audio.cpp-gguf");
    voices.resolve.patterns = {QStringLiteral("^Kokoro-82M-GGUF/kokoro-82m-q8_0\\.gguf$"),
                               QStringLiteral("^Chatterbox-GGUF/chatterbox-q8_0\\.gguf$")};
    voices.resolve.targetDir = voices.root;
    voices.resolve.approxSize = 2280ll * 1000 * 1000;
    voices.resolve.everyPattern = true;
    voices.catalogEntry = catalogEntry(
        voices, QStringLiteral("A native accent in your own voice"),
        QJsonArray{audioCppRequirement(),
                   QJsonObject{{QStringLiteral("kind"), QStringLiteral("espeak-ng")},
                               {QStringLiteral("default"), QStringLiteral("dafin.espeak-ng")},
                               {QStringLiteral("reason"), QStringLiteral("Pronounces the words")}}},
        36);
    out.append(voices);

    Addon performer;
    performer.id = QStringLiteral("dafin.accent.performer");
    performer.version = QStringLiteral("1.0.0");
    performer.name = QStringLiteral("Accent intonation by AI (Vevo2, non-commercial only)");
    performer.description = QStringLiteral(
        "For Improve accent in English, French and Chinese: says each phrase again in the new accent, on the "
        "speaker's own melody. NON-COMMERCIAL ONLY (CC BY-NC-ND 4.0): not for monetised videos.");
    performer.details = QStringLiteral(
        "Vevo2, 8-bit GGUF, on Dafin's audio.cpp engine. Runs on a graphics card with 6 GB or more, else on "
        "the processor. Needs the Accents add-on too, whose native voices show it the accent.");
    performer.author = QStringLiteral("Amphion (Vevo2) · GGUF by the audio.cpp project");
    performer.license = QStringLiteral("CC-BY-NC-ND-4.0");
    performer.licenseText = QString::fromLatin1(kVevo2Notice);
    performer.terms = QString::fromLatin1(kVevo2Terms);
    performer.source = QStringLiteral("Weights: https://huggingface.co/RMSnow/Vevo2 (CC BY-NC-ND 4.0). GGUF: "
                                      "https://huggingface.co/audio-cpp/audio.cpp-gguf");
    performer.kind = QStringLiteral("accent-performer");
    performer.root = QStringLiteral("models/vevo2");
    performer.resolve.source = Resolve::Source::HuggingFace;
    performer.resolve.repo = QStringLiteral("audio-cpp/audio.cpp-gguf");
    performer.resolve.patterns = {QStringLiteral("^Vevo2-GGUF/vevo2-q8_0\\.gguf$")};
    performer.resolve.targetDir = performer.root;
    performer.resolve.approxSize = 3240ll * 1000 * 1000;
    performer.resolve.everyPattern = true;
    performer.catalogEntry = catalogEntry(
        performer, QStringLiteral("Your melody in a new accent, for non-commercial projects"),
        QJsonArray{audioCppRequirement(),
                   QJsonObject{{QStringLiteral("kind"), QStringLiteral("accent-voices")},
                               {QStringLiteral("default"), QStringLiteral("dafin.accent.voices")},
                               {QStringLiteral("reason"), QStringLiteral("Shows it the accent")}}},
        38);
    out.append(performer);

    Addon neutral;
    neutral.id = QStringLiteral("dafin.accent.neutral");
    neutral.version = QStringLiteral("1.0.0");
    neutral.name = QStringLiteral("Neutral accent (AuK)");
    neutral.description = QStringLiteral(
        "Softens the accent of an English or Chinese recording and keeps its delivery and timing. Needs a "
        "graphics card with at least 6 GB.");
    neutral.details = QStringLiteral(
        "AuK-Flash by Tencent Hunyuan, a speech editing model that follows written instructions, with its "
        "Qwen2.5-Omni 3B listener. Its makers trained the accent edit on Chinese; English works too, by their "
        "own account less evenly.");
    neutral.author = QStringLiteral("Tencent Hunyuan (AuK) · GGUF by the audio.cpp project");
    neutral.license = QStringLiteral("MIT");
    neutral.source = QStringLiteral("Weights: https://huggingface.co/tencent/AuK-Flash (MIT). GGUF: "
                                    "https://huggingface.co/audio-cpp/AuK-Base-and-Flash-GGUF");
    neutral.kind = QStringLiteral("accent-editor");
    neutral.root = QStringLiteral("models/auk");
    neutral.resolve.source = Resolve::Source::HuggingFace;
    neutral.resolve.repo = QStringLiteral("audio-cpp/AuK-Base-and-Flash-GGUF");
    // AccentEngine's editorComplete() wants every one of these.
    neutral.resolve.patterns = {QStringLiteral("^auk-flash-f16\\.gguf$"),
                                QStringLiteral("^qwen2\\.5-omni-3b-q8_0\\.gguf$"),
                                QStringLiteral("^auk-vae-f32\\.gguf$"),
                                QStringLiteral("^config/auk-base\\.yaml$"),
                                QStringLiteral("^config/auk-flash\\.yaml$"),
                                QStringLiteral("^tokenizer/tokenizer\\.json$"),
                                QStringLiteral("^tokenizer/tokenizer_config\\.json$")};
    neutral.resolve.targetDir = neutral.root;
    neutral.resolve.approxSize = 7960ll * 1000 * 1000;
    neutral.resolve.everyPattern = true;
    neutral.catalogEntry = catalogEntry(neutral, QStringLiteral("A softer accent, the same delivery"),
                                        QJsonArray{audioCppRequirement()}, 37);
    out.append(neutral);
}

void appendAiMusic(QList<Addon> &out)
{
    if (audioCppAssetPatterns(true).isEmpty())
        return; // no build of the engine for this computer
    out.append(audioCppEngine(true));
    out.append(audioCppEngine(false));

    out.append(musicModel(MusicModelSpec{
        "dafin.music.acestep15", "1.5.0", "ACE-Step 1.5 (songs and instrumentals, MIT)", "music-acestep",
        "models/ace-step-1.5", "audio-cpp/audio.cpp-gguf",
        {QStringLiteral("^ACE-Step1\\.5-GGUF/turbo/ace-step-1\\.5-turbo-q8_0\\.gguf$")},
        6200ll * 1000 * 1000,
        "Songs with vocals, or instrumentals, from a style description and optional lyrics, in 50+ "
        "languages. The fastest of the three and the lightest: a graphics card with 8 GB is enough. "
        "MIT licence: you may use the songs in monetised videos.",
        "ACE-Step 1.5 Turbo by ACE Studio and StepFun (MIT): a 1.7B planner that writes the song's "
        "structure, a diffusion model that renders it in 8 steps, and a VAE, as one 8-bit GGUF (6.2 GB) "
        "for audio.cpp. Stereo, 48 kHz, up to about 4 minutes. On a graphics card with less than 12 GB "
        "Dafin turns on audio.cpp's memory saver, which is a little slower.",
        "ACE Studio and StepFun · GGUF by the audio.cpp project", "MIT", kAceStepNotice, nullptr,
        "Weights: https://huggingface.co/ACE-Step/Ace-Step1.5 (MIT). GGUF: "
        "https://huggingface.co/audio-cpp/audio.cpp-gguf, file ACE-Step1.5-GGUF/turbo/ace-step-1.5-turbo-q8_0.gguf, "
        "at the commit current when you install, checked against the SHA-256 Hugging Face publishes.",
        "Fast songs and instrumentals, free for monetised videos",
        "https://huggingface.co/spaces/ACE-Music/Ace-Step-v1.5", 60}));

    out.append(musicModel(MusicModelSpec{
        "dafin.music.heartmula", "1.0.0", "HeartMuLa (songs with lyrics, Apache-2.0)", "music-heartmula",
        "models/heartmula", "audio-cpp/audio.cpp-gguf",
        {QStringLiteral("^HeartMuLa-GGUF/heartmula-q8_0\\.gguf$")},
        7700ll * 1000 * 1000,
        "Full songs from lyrics and a few style tags (pop, piano, female vocal…), strongest at following "
        "the lyrics. English, Chinese, Japanese, Korean and Spanish. Needs a graphics card with about "
        "10 GB. Apache-2.0: you may use the songs in monetised videos.",
        "HeartMuLa-oss-3B with HeartCodec-oss by the HeartMuLa team (Apache-2.0), as one 8-bit GGUF "
        "(7.7 GB) for audio.cpp. It always needs lyrics; for an instrumental use ACE-Step. It makes a song "
        "at about real time on a good graphics card, so a 2-minute song takes a few minutes.",
        "HeartMuLa team · GGUF by the audio.cpp project", "Apache-2.0", kHeartMuLaNotice, nullptr,
        "Weights: https://huggingface.co/HeartMuLa/HeartMuLa-oss-3B and HeartCodec-oss-20260123 (Apache-2.0). "
        "GGUF: https://huggingface.co/audio-cpp/audio.cpp-gguf, file HeartMuLa-GGUF/heartmula-q8_0.gguf, at the "
        "commit current when you install, checked against the SHA-256 Hugging Face publishes.",
        "Songs that follow your lyrics closely",
        "https://huggingface.co/spaces/HeartMuLa/heartmula", 61}));

    out.append(musicModel(MusicModelSpec{
        "dafin.music.yue2", "1.0.0", "YuE2 (best quality, non-commercial only)", "music-yue2",
        "models/yue2-3b", "audio-cpp/Yue2-3B-GGUF",
        {QStringLiteral("^yue2-3b-q8_0\\.gguf$"), QStringLiteral("^yue2-vae-f16\\.gguf$"),
         QStringLiteral("^sidecars/yue2-model-config\\.json$"),
         QStringLiteral("^sidecars/yue2-generation-config\\.json$"),
         QStringLiteral("^sidecars/yue2-qwen\\.tiktoken$"), QStringLiteral("^sidecars/yue2-vae-config\\.json$")},
        4570ll * 1000 * 1000,
        "The most polished songs of the three, from lyrics and a style prompt; it plans the melody and "
        "chords first. Needs a graphics card with about 8 GB. NON-COMMERCIAL ONLY (CC BY-NC 4.0): not for "
        "monetised videos or paid work.",
        "YuE2-3B and YuE2-Vae by M-A-P (CC BY-NC 4.0), 8-bit GGUF (4.3 GB) with its VAE (265 MB) and four "
        "small configuration files, for audio.cpp. It writes a score (melody and chords) before the audio, "
        "which takes longer but holds a song together. Stereo, 48 kHz; the length follows the lyrics.",
        "M-A-P (Multimodal Art Projection) · GGUF by the audio.cpp project", "CC-BY-NC-4.0", kYue2Notice,
        kYue2Terms,
        "Weights: https://huggingface.co/m-a-p/YuE2-3B and m-a-p/YuE2-Vae (CC BY-NC 4.0). GGUF: "
        "https://huggingface.co/audio-cpp/Yue2-3B-GGUF, at the commit current when you install; the GGUF files "
        "are checked against the SHA-256 Hugging Face publishes, the small configuration files by their git blob ids.",
        "Top-quality songs, for non-commercial projects",
        "https://huggingface.co/spaces/mrfakename/yue2-3b", 62}));
}

QList<Addon> buildAddons()
{
    QList<Addon> out;

    // HTDemucs (Demucs v4), the standard 4-source model. Revision-pinned so the hash never goes
    // stale; a newer conversion means a new version here.
    Addon demucs;
    demucs.id = QStringLiteral("htdemucs.v4");
    demucs.version = QStringLiteral("1.0.0");
    demucs.name = QStringLiteral("Vocal remover (HTDemucs)");
    demucs.description = QStringLiteral("Splits music into the voice and the instruments, on this computer.");
    demucs.details = QStringLiteral(
        "Hybrid Transformer Demucs v4 by Meta AI (Rouard, Massa, Défossez, ICASSP 2023), the standard "
        "4-source model, as an ONNX graph with the STFT inside (opset 17). Runs on the AI engine, on the "
        "graphics card when one is set up. About 1.3 GB of memory while it works.");
    demucs.author = QStringLiteral("Meta AI (Demucs) · ONNX conversion by smank");
    demucs.license = QStringLiteral("MIT");
    demucs.licenseText = QString::fromLatin1(kDemucsLicense);
    demucs.source = QStringLiteral(
        "Weights: https://github.com/facebookresearch/demucs (MIT). ONNX conversion: "
        "https://huggingface.co/smank/htdemucs-onnx (MIT), revision "
        "fb1fd25aa6260c253d86bbb4aa26b73aebc79f10, file htdemucs.onnx.");
    demucs.kind = QStringLiteral("separation-model");
    demucs.root = QStringLiteral("models/htdemucs");
    demucs.files.append(File{
        QStringLiteral("https://huggingface.co/smank/htdemucs-onnx/resolve/"
                       "fb1fd25aa6260c253d86bbb4aa26b73aebc79f10/htdemucs.onnx"),
        QStringLiteral("models/htdemucs/htdemucs.onnx"), 304321552,
        QByteArrayLiteral("d2b401f322558cd57d67a752ed7be3fa55178a0626011eda8ac7bb74e17280c0")});
    demucs.catalogEntry = QJsonObject{
        {QStringLiteral("id"), demucs.id},
        {QStringLiteral("tagline"), QStringLiteral("Split a song into the voice and the music")},
        {QStringLiteral("summary"),
         QStringLiteral("Separates the singing or speech from the instruments of any clip, on this computer. "
                        "Keep the voice, the music, or both on their own tracks.")},
        {QStringLiteral("categories"), QJsonArray{QStringLiteral("audio-cleanup")}},
        {QStringLiteral("keywords"), QJsonArray{QStringLiteral("vocals"), QStringLiteral("karaoke"),
                                                QStringLiteral("instrumental"), QStringLiteral("stems"),
                                                QStringLiteral("demucs")}},
        {QStringLiteral("icon"), QStringLiteral("audio")},
        {QStringLiteral("unlocks"),
         QJsonArray{QJsonObject{{QStringLiteral("label"), QStringLiteral("Vocal remover")},
                                {QStringLiteral("location"), QStringLiteral("AI tab")}}}},
        {QStringLiteral("requires"), QJsonArray{runtimeRequirement()}},
        {QStringLiteral("order"), 20},
    };
    out.append(demucs);
    if (kVoicePackPublished)
        out.append(voicePack());
    out.append(supertonicAddon());
    appendMoss(out);
    appendAiMusic(out);
    appendAudioCppVoices(out);
    appendAccents(out);
    appendLocalAi(out);
    return out;
}

} // namespace

qint64 Addon::downloadSize() const
{
    const QList<File> list = filesOf(*this);
    if (list.isEmpty())
        return resolve.approxSize;
    qint64 total = 0;
    for (const File &file : list)
        total += file.size;
    return total;
}

QList<File> filesOf(const Addon &addon)
{
    if (!addon.needsResolve())
        return addon.files;
    QMutexLocker lock(&resolvedMutex());
    return resolvedFiles().value(addon.id);
}

void setResolvedFiles(const QString &id, const QList<File> &files)
{
    QMutexLocker lock(&resolvedMutex());
    resolvedFiles().insert(id, files);
}

QUrl resolveUrl(const Addon &addon, bool latest, bool recent)
{
    switch (addon.resolve.source) {
    case Resolve::Source::HuggingFace:
        // ?blobs=true adds each LFS file's size and SHA-256 to the file list.
        return QUrl(QStringLiteral("https://huggingface.co/api/models/%1/revision/main?blobs=true")
                        .arg(addon.resolve.repo));
    case Resolve::Source::GitHubRelease:
        if (recent)
            return QUrl(QStringLiteral("https://api.github.com/repos/%1/releases?per_page=30").arg(addon.resolve.repo));
        return latest || addon.resolve.tag.isEmpty()
                   ? QUrl(QStringLiteral("https://api.github.com/repos/%1/releases/latest").arg(addon.resolve.repo))
                   : QUrl(QStringLiteral("https://api.github.com/repos/%1/releases/tags/%2")
                              .arg(addon.resolve.repo, addon.resolve.tag));
    case Resolve::Source::None:
        break;
    }
    return {};
}

namespace {

struct Candidate
{
    QString name; // repository path or asset name
    QString url;
    qint64 size = 0;
    QByteArray sha256;
    QByteArray gitBlobSha1; // Hugging Face, a file kept in git: its blob id (everyPattern only)
};

// Dafin AI music: a repository path that stays inside the add-on ("sidecars/x.json", never
// "../x" or "/x"), so a crafted file list cannot write outside it.
bool safeRelativePath(const QString &path)
{
    if (path.isEmpty() || path.startsWith(QLatin1Char('/')) || path.contains(QLatin1Char('\\'))
        || path.contains(QLatin1Char(':')))
        return false;
    const QStringList parts = path.split(QLatin1Char('/'));
    return std::none_of(parts.cbegin(), parts.cend(), [](const QString &part) {
        return part.isEmpty() || part == QLatin1String(".") || part == QLatin1String("..");
    });
}

// Every pattern finds its own file (Resolve::everyPattern): the first candidate it matches, kept
// at its repository path under targetDir. All of them or nothing.
QList<File> pickEveryFile(const Addon &addon, const QList<Candidate> &candidates, QString *error)
{
    const auto fail = [error](const QString &message) {
        if (error)
            *error = message;
        return QList<File>();
    };
    QList<File> files;
    for (const QString &pattern : addon.resolve.patterns) {
        const QRegularExpression re(pattern, QRegularExpression::CaseInsensitiveOption);
        const auto it = std::find_if(candidates.cbegin(), candidates.cend(),
                                     [&](const Candidate &c) { return re.match(c.name).hasMatch(); });
        if (it == candidates.cend())
            return fail(QStringLiteral("A part of this model is missing on the server, so Dafin will not install it."));
        const Candidate &c = *it;
        const bool hashed = c.sha256.size() == 64 || c.gitBlobSha1.size() == 40;
        if (!hashed || c.size <= 0 || !c.url.startsWith(QLatin1String("https://")))
            return fail(QStringLiteral("The server lists %1 without a checksum, so Dafin will not install it.")
                            .arg(c.name));
        if (!safeRelativePath(c.name))
            return fail(QStringLiteral("The server lists a file with an unsafe name (%1), so Dafin will not install it.")
                            .arg(c.name));
        const QString path = addon.resolve.targetDir + QLatin1Char('/') + c.name;
        if (std::any_of(files.cbegin(), files.cend(), [&](const File &f) { return f.path == path; }))
            continue; // two patterns that found the same file
        files.append(File{c.url, path, c.size, c.sha256.size() == 64 ? c.sha256 : QByteArray(),
                          c.sha256.size() == 64 ? QByteArray() : c.gitBlobSha1});
    }
    if (files.isEmpty())
        return fail(QStringLiteral("No download for this computer was found."));
    return files;
}

// The add-on's files among `candidates`: the first pattern with a match wins. `matched` says
// whether any file matched at all (a match can still fail, without a checksum).
QList<File> pickFiles(const Addon &addon, const QList<Candidate> &candidates, QString *error, bool *matched)
{
    const auto fail = [error](const QString &message) {
        if (error)
            *error = message;
        return QList<File>();
    };
    if (matched)
        *matched = false;
    static const QRegularExpression split(QStringLiteral("-(\\d{5})-of-(\\d{5})\\.gguf$"));
    for (const QString &pattern : addon.resolve.patterns) {
        const QRegularExpression re(pattern, QRegularExpression::CaseInsensitiveOption);
        for (const Candidate &candidate : candidates) {
            if (candidate.name.contains(QLatin1String("mmproj"), Qt::CaseInsensitive)
                || !re.match(candidate.name).hasMatch())
                continue;
            if (matched)
                *matched = true;
            // A model in parts: every part, in order.
            QList<Candidate> picked{candidate};
            const QRegularExpressionMatch part = split.match(candidate.name);
            if (part.hasMatch()) {
                const QString stem = candidate.name.left(part.capturedStart());
                const int count = part.captured(2).toInt();
                picked.clear();
                for (int i = 1; i <= count; ++i) {
                    const QString wanted = stem + QStringLiteral("-%1-of-%2.gguf")
                                                      .arg(i, 5, 10, QLatin1Char('0'))
                                                      .arg(part.captured(2));
                    const auto it = std::find_if(candidates.cbegin(), candidates.cend(),
                                                 [&](const Candidate &c) { return c.name == wanted; });
                    if (it == candidates.cend())
                        return fail(QStringLiteral("Part %1 of the model is missing on the server.").arg(i));
                    picked.append(*it);
                }
            }
            QList<File> files;
            for (const Candidate &c : picked) {
                if (c.sha256.size() != 64 || c.size <= 0 || !c.url.startsWith(QLatin1String("https://")))
                    return fail(QStringLiteral("The server lists %1 without a checksum, so Dafin will not install it.")
                                    .arg(c.name));
                files.append(File{c.url, addon.resolve.targetDir + QLatin1Char('/') + QFileInfo(c.name).fileName(),
                                  c.size, c.sha256});
            }
            return files;
        }
    }
    return fail(QStringLiteral("No download for this computer was found."));
}

QList<Candidate> releaseCandidates(const QJsonObject &release)
{
    QList<Candidate> out;
    for (const QJsonValue &value : release.value(QStringLiteral("assets")).toArray()) {
        const QJsonObject asset = value.toObject();
        const QString digest = asset.value(QStringLiteral("digest")).toString();
        out.append({asset.value(QStringLiteral("name")).toString(),
                    asset.value(QStringLiteral("browser_download_url")).toString(),
                    qint64(asset.value(QStringLiteral("size")).toDouble()),
                    digest.startsWith(QLatin1String("sha256:")) ? digest.mid(7).toLatin1().toLower()
                                                                : QByteArray()});
    }
    return out;
}

} // namespace

QList<File> resolveFiles(const Addon &addon, const QByteArray &json, QString *error)
{
    const auto fail = [error](const QString &message) {
        if (error)
            *error = message;
        return QList<File>();
    };
    const QJsonDocument doc = QJsonDocument::fromJson(json);

    // GitHub's list of releases (newest first): the first release that has a build for this
    // computer, with a checksum. Releases that only carry source or a marker file are skipped.
    if (addon.resolve.source == Resolve::Source::GitHubRelease && doc.isArray()) {
        QString lastError = QStringLiteral("No download for this computer was found.");
        for (const QJsonValue &value : doc.array()) {
            const QJsonObject release = value.toObject();
            if (release.value(QStringLiteral("draft")).toBool())
                continue;
            QString releaseError;
            bool matched = false;
            const QList<File> files = pickFiles(addon, releaseCandidates(release), &releaseError, &matched);
            if (!files.isEmpty())
                return files;
            if (matched)
                lastError = releaseError;
        }
        return fail(lastError);
    }

    const QJsonObject root = doc.object();
    if (root.isEmpty())
        return fail(QStringLiteral("The download server gave an answer Dafin could not read. Try again later."));

    QList<Candidate> candidates;
    if (addon.resolve.source == Resolve::Source::HuggingFace) {
        const QString commit = root.value(QStringLiteral("sha")).toString();
        if (commit.isEmpty())
            return fail(QStringLiteral("Hugging Face did not say which version of the model to download."));
        for (const QJsonValue &value : root.value(QStringLiteral("siblings")).toArray()) {
            const QJsonObject sibling = value.toObject();
            const QJsonObject lfs = sibling.value(QStringLiteral("lfs")).toObject();
            const QString name = sibling.value(QStringLiteral("rfilename")).toString();
            if (name.isEmpty())
                continue;
            const QString url = QStringLiteral("https://huggingface.co/%1/resolve/%2/%3")
                                    .arg(addon.resolve.repo, commit, name);
            if (lfs.isEmpty()) {
                // Dafin AI music: a small file kept in git, checked by its blob id and size.
                const QByteArray blob = sibling.value(QStringLiteral("blobId")).toString().toLatin1().toLower();
                if (addon.resolve.everyPattern && blob.size() == 40)
                    candidates.append({name, url, qint64(sibling.value(QStringLiteral("size")).toDouble()), {}, blob});
                continue;
            }
            candidates.append({name, url, qint64(lfs.value(QStringLiteral("size")).toDouble()),
                               lfs.value(QStringLiteral("sha256")).toString().toLatin1().toLower(), {}});
        }
        if (addon.resolve.everyPattern)
            return pickEveryFile(addon, candidates, error);
    } else if (addon.resolve.source == Resolve::Source::GitHubRelease) {
        candidates = releaseCandidates(root);
    }
    return pickFiles(addon, candidates, error, nullptr);
}

namespace {

struct Store
{
    QMutex mutex;
    // Never removed from, so a pointer from find() stays valid while a download runs.
    std::vector<std::unique_ptr<Addon>> list;
    bool built = false;
};

Store &store()
{
    static Store s;
    QMutexLocker lock(&s.mutex);
    if (!s.built) {
        s.built = true;
        for (const Addon &addon : buildAddons())
            s.list.push_back(std::make_unique<Addon>(addon));
    }
    return s;
}

} // namespace

QList<Addon> addons()
{
    Store &s = store();
    QMutexLocker lock(&s.mutex);
    QList<Addon> out;
    out.reserve(int(s.list.size()));
    for (const auto &addon : s.list)
        out.append(*addon);
    return out;
}

const Addon *find(const QString &id)
{
    Store &s = store();
    QMutexLocker lock(&s.mutex);
    for (const auto &addon : s.list) {
        if (addon->id == id)
            return addon.get();
    }
    return nullptr;
}

QString modelListCachePath()
{
    return QDir(addonsDir()).filePath(QStringLiteral("localai-models.json"));
}

QJsonObject parseModelList(const QByteArray &json, QString *error)
{
    const QJsonObject root = QJsonDocument::fromJson(json).object();
    const QJsonArray models = root.value(QStringLiteral("models")).toArray();
    if (root.value(QStringLiteral("schema")).toInt() != 1 || models.isEmpty()
        || root.value(QStringLiteral("revision")).toString().isEmpty()) {
        if (error)
            *error = QStringLiteral("The model list is not one this version of Dafin can read.");
        return {};
    }
    int usable = 0;
    for (const QJsonValue &v : models)
        usable += modelFromJson(v.toObject()).has_value() ? 1 : 0;
    if (usable == 0) {
        if (error)
            *error = QStringLiteral("The model list has no model this version of Dafin can use.");
        return {};
    }
    return root;
}

QStringList addModelsFrom(const QJsonObject &list)
{
    // Engines are not swapped while Dafin runs (a download may be using one); a newer engine
    // from the list is picked up at the next start.
    if (llamaAssetPatterns(false).isEmpty())
        return {};
    QStringList added;
    Store &s = store();
    QMutexLocker lock(&s.mutex);
    for (const QJsonValue &v : list.value(QStringLiteral("models")).toArray()) {
        std::optional<Addon> model = modelFromJson(v.toObject());
        if (!model)
            continue;
        const bool known = std::any_of(s.list.cbegin(), s.list.cend(),
                                       [&](const auto &a) { return a->id == model->id; });
        if (known)
            continue;
        added.append(model->id);
        s.list.push_back(std::make_unique<Addon>(*model));
    }
    return added;
}

QJsonObject indexRow(const Addon &addon)
{
    const double size = double(addon.downloadSize());
    return QJsonObject{
        {QStringLiteral("id"), addon.id},
        {QStringLiteral("version"), addon.version},
        {QStringLiteral("name"), addon.name},
        {QStringLiteral("description"), addon.description},
        {QStringLiteral("details"), addon.details + QStringLiteral("\n\n") + addon.source},
        {QStringLiteral("author"), addon.author},
        {QStringLiteral("license"), addon.license},
        {QStringLiteral("licenseText"), addon.licenseText},
        {QStringLiteral("terms"), addon.terms},
        {QStringLiteral("source"), addon.source},
        {QStringLiteral("kind"), addon.kind},
        {QStringLiteral("provides"),
         QJsonArray{QJsonObject{{QStringLiteral("kind"), addon.kind},
                                {QStringLiteral("root"), addon.root},
                                {QStringLiteral("items"), 1}}}},
        // Plain files: what is downloaded is what is installed.
        {QStringLiteral("downloadSize"), size},
        {QStringLiteral("installedSize"), size},
        {QStringLiteral("direct"), true},
    };
}

QString cachePath(const Addon &addon, int index)
{
    const QList<File> list = filesOf(addon);
    const QString name = index >= 0 && index < list.size() ? QFileInfo(list.at(index).path).fileName()
                                                           : QStringLiteral("file");
    // A looked-up file carries its hash in the name, so a newer upload never resumes an older .part.
    const QString tag = addon.needsResolve() && index >= 0 && index < list.size()
                            ? QString::fromLatin1(list.at(index).sha256.left(8)) + QLatin1Char('-')
                            : QString();
    return QDir(addonDownloadCacheDir(addon.id))
        .filePath(QStringLiteral("%1-%2-%3-%4%5").arg(addon.id, addon.version).arg(index).arg(tag, name));
}

bool openPartial(QFile &file)
{
    QDir().mkpath(QFileInfo(file.fileName()).absolutePath());
    return file.open(QIODevice::WriteOnly | QIODevice::Append);
}

namespace {
QString termsKey(const Addon &addon)
{
    return QStringLiteral("addons/acceptedTerms/%1").arg(addon.id);
}
// A change to the terms asks again; a new version with the same terms does not.
QString termsFingerprint(const Addon &addon)
{
    return QString::fromLatin1(QCryptographicHash::hash(addon.terms.toUtf8(), QCryptographicHash::Sha256).toHex());
}
} // namespace

bool termsAccepted(const Addon &addon)
{
    return addon.terms.isEmpty() || QSettings().value(termsKey(addon)).toString() == termsFingerprint(addon);
}

void acceptTerms(const Addon &addon)
{
    if (!addon.terms.isEmpty())
        QSettings().setValue(termsKey(addon), termsFingerprint(addon));
}

bool installDownloaded(const Addon &addon, const std::function<bool()> &keepGoing, QString *error)
{
    const auto fail = [error](const QString &message) {
        if (error)
            *error = message;
        return false;
    };
    const auto cancelled = [&] { return keepGoing && !keepGoing(); };
    const QList<File> addonFiles = filesOf(addon);
    if (addonFiles.isEmpty())
        return fail(QStringLiteral("Nothing was downloaded. Try again."));

    // Every file first, so a bad one leaves the installed copy (if any) alone.
    for (int i = 0; i < addonFiles.size(); ++i) {
        const File &file = addonFiles.at(i);
        const QString path = cachePath(addon, i);
        QFile in(path);
        if (!in.open(QIODevice::ReadOnly))
            return fail(QStringLiteral("The download is missing. Try again."));
        if (in.size() != file.size) {
            in.close();
            QFile::remove(path);
            return fail(QStringLiteral("The download is incomplete (%1 of %2 bytes). Try again.")
                            .arg(in.size())
                            .arg(file.size));
        }
        QCryptographicHash hash(QCryptographicHash::Sha256);
        // A file published without a SHA-256 is checked against its git blob id instead.
        const bool byBlob = file.sha256.isEmpty() && file.gitBlobSha1.size() == 40;
        QCryptographicHash blob(QCryptographicHash::Sha1);
        if (byBlob)
            blob.addData(QByteArrayLiteral("blob ") + QByteArray::number(file.size) + QByteArray(1, '\0'));
        QByteArray chunk(4 << 20, Qt::Uninitialized);
        for (;;) {
            if (cancelled())
                return fail(QStringLiteral("Cancelled"));
            const qint64 got = in.read(chunk.data(), chunk.size());
            if (got < 0)
                return fail(QStringLiteral("Could not read the download: %1").arg(in.errorString()));
            if (got == 0)
                break;
            hash.addData(QByteArrayView(chunk.constData(), got));
            if (byBlob)
                blob.addData(QByteArrayView(chunk.constData(), got));
        }
        in.close();
        const bool matches = byBlob ? blob.result().toHex() == file.gitBlobSha1.toLower()
                                    : !file.sha256.isEmpty() && hash.result().toHex() == file.sha256.toLower();
        if (!matches) {
            QFile::remove(path);
            return fail(QStringLiteral("The download was damaged (checksum mismatch). Try again."));
        }
    }
    if (cancelled())
        return fail(QStringLiteral("Cancelled"));

    const QString destination = addonInstallDir(addon.id);
    const QString staging = destination + QStringLiteral(".partial");
    QDir(staging).removeRecursively();
    if (!QDir().mkpath(staging))
        return fail(QStringLiteral("Cannot create %1").arg(staging));

    QJsonArray files;
    for (int i = 0; i < addonFiles.size(); ++i) {
        const File &file = addonFiles.at(i);
        if (addon.extract) {
            // An archive: unpacked into the provided folder, then the archive is dropped.
            QString unpackError;
            if (!unpackArchive(cachePath(addon, i), QDir(staging).filePath(addon.root), cancelled, &unpackError)) {
                QDir(staging).removeRecursively();
                return fail(unpackError);
            }
            QFile::remove(cachePath(addon, i));
            files.append(QJsonObject{{QStringLiteral("archive"), QFileInfo(file.url).fileName()},
                                     {QStringLiteral("size"), double(file.size)},
                                     {QStringLiteral("sha256"), QString::fromLatin1(file.sha256)},
                                     {QStringLiteral("url"), file.url}});
            continue;
        }
        const QString target = QDir(staging).filePath(file.path);
        QDir().mkpath(QFileInfo(target).absolutePath());
        // Same volume (the cache sits beside the install folder), so this is a rename, not a copy.
        if (!QFile::rename(cachePath(addon, i), target) && !QFile::copy(cachePath(addon, i), target)) {
            QDir(staging).removeRecursively();
            return fail(QStringLiteral("Could not move the download into place"));
        }
        QFile::remove(cachePath(addon, i));
        QJsonObject entry{{QStringLiteral("path"), file.path},
                          {QStringLiteral("size"), double(file.size)},
                          {QStringLiteral("sha256"), QString::fromLatin1(file.sha256)},
                          {QStringLiteral("url"), file.url}};
        if (!file.gitBlobSha1.isEmpty())
            entry.insert(QStringLiteral("gitBlobSha1"), QString::fromLatin1(file.gitBlobSha1));
        files.append(entry);
    }

    const QJsonObject manifest{
        {QStringLiteral("id"), addon.id},
        {QStringLiteral("version"), addon.version},
        {QStringLiteral("name"), addon.name},
        {QStringLiteral("description"), addon.description},
        {QStringLiteral("author"), addon.author},
        {QStringLiteral("license"), addon.license},
        {QStringLiteral("source"), addon.source},
        {QStringLiteral("provides"),
         QJsonArray{QJsonObject{{QStringLiteral("kind"), addon.kind}, {QStringLiteral("root"), addon.root}}}},
        {QStringLiteral("files"), files},
    };
    QJsonObject manifestOut = manifest;
    if (!addon.terms.isEmpty())
        manifestOut.insert(QStringLiteral("terms"), addon.terms);
    {
        QSaveFile out(QDir(staging).filePath(QStringLiteral("manifest.json")));
        if (!out.open(QIODevice::WriteOnly) || out.write(QJsonDocument(manifestOut).toJson()) < 0 || !out.commit()) {
            QDir(staging).removeRecursively();
            return fail(QStringLiteral("Could not write the add-on's manifest"));
        }
    }
    if (!addon.licenseText.isEmpty()) {
        QSaveFile out(QDir(staging).filePath(QStringLiteral("LICENSE.txt")));
        if (out.open(QIODevice::WriteOnly)) {
            out.write(addon.licenseText.toUtf8());
            out.commit();
        }
    }

    QDir(destination).removeRecursively();
    if (!QDir().rename(staging, destination)) {
        QDir(staging).removeRecursively();
        return fail(QStringLiteral("Could not finish installing %1").arg(addon.name));
    }

    PackageInfo info;
    info.id = addon.id;
    info.version = addon.version;
    info.name = addon.name;
    info.description = addon.description;
    info.details = addon.details;
    info.author = addon.author;
    info.license = addon.license;
    info.installedSize = quint64(addon.downloadSize());
    info.provides.append(PackageProvide{addon.kind, addon.root, 1});
    info.raw = manifest;
    return recordInstalledAddon(info, error);
}

} // namespace drift::addon::direct

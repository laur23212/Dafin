// Dafin: the Romanian voice engines' parts that need no model download. Supertonic's text
// preparation (checked against Supertone's reference behaviour), Romanian diacritics in both
// forms, sentence chunking, the engine picker, the WAV the MOSS server is sent, and the git blob
// check that pins Supertonic's small files.
#include "app/jobs/audio/MossTts.h"
#include "app/jobs/audio/TtsEngine.h"
#include "engine/ml/speech/tts/SupertonicCore.h"
#include "engine/ml/speech/tts/SupertonicTts.h"

#include <QCryptographicHash>
#include <QtTest>

namespace {

std::u32string u32(const QString &s)
{
    const QList<uint> v = s.toUcs4();
    return std::u32string(v.begin(), v.end());
}

QString qs(const std::u32string &s)
{
    return QString::fromUcs4(s.data(), qsizetype(s.size()));
}

// prepareText on what SupertonicTts hands it (its normalisation, then NFKD), shown in NFC.
QString prepared(const QString &text, const QString &lang = QStringLiteral("ro"))
{
    const QString nfkd = drift::SupertonicTts::normalizeForModel(text, true);
    return qs(drift::supertonic::prepareText(u32(nfkd), lang.toStdString())).normalized(QString::NormalizationForm_C);
}

class FakeEngine final : public dafin::speech::TtsEngine
{
public:
    FakeEngine(QString id, QStringList langs, bool installed)
        : m_id(std::move(id)), m_langs(std::move(langs)), m_installed(installed) {}
    QString id() const override { return m_id; }
    QString name() const override { return m_id; }
    QString blurb() const override { return {}; }
    QStringList addonIds() const override { return {m_id}; }
    bool isInstalled() const override { return m_installed; }
    QStringList languages() const override { return m_langs; }
    bool canCopyVoices() const override { return false; }
    bool canUseToneSamples() const override { return false; }
    dafin::speech::SpeakResult speak(const dafin::speech::SpeakRequest &, const std::function<bool(double)> &,
                                     QString *) override { return {}; }
private:
    QString m_id;
    QStringList m_langs;
    bool m_installed;
};

} // namespace

class TestRomanianSpeech : public QObject
{
    Q_OBJECT

private slots:
    // Outputs checked against Supertone's py/helper.py behaviour (same NFKD input, same result).
    void preparesTextLikeTheReference()
    {
        QCOMPARE(prepared(QStringLiteral("Știința și țara noastră: mâine, în pădure, câțiva copii văd o căprioară.")),
                 QStringLiteral("<ro>Știința și țara noastră: mâine, în pădure, câțiva copii văd o căprioară.</ro>"));
        QCOMPARE(prepared(QStringLiteral("  Prețul e 45 lei / bucată #ofertă \U0001F600 → acum  ")),
                 QStringLiteral("<ro>Prețul e 45 lei bucată ofertă acum.</ro>"));
        QCOMPARE(prepared(QStringLiteral("ÎNTÂMPLĂTOR, ȘI ȚARA! Ce faci ?")),
                 QStringLiteral("<ro>ÎNTÂMPLĂTOR, ȘI ȚARA! Ce faci?</ro>"));
        QCOMPARE(prepared(QStringLiteral("He said , \"hi\" ; then `left` [quickly] e.g., now @ home"), QStringLiteral("en")),
                 QStringLiteral("<en>He said, \"hi\"; then'left' quickly for example, now at home.</en>"));
        QCOMPARE(prepared(QStringLiteral("   ")), QString());
    }

    void romanianCedillaBecomesCommaBelow()
    {
        // ş ţ (cedilla, the old encoding) read as ș ț when the model knows the comma below...
        QCOMPARE(prepared(QStringLiteral("Ştiinţa şi ţara")), QStringLiteral("<ro>Știința și țara.</ro>"));
        // ...and the other way round when it only knows the cedilla.
        const QString back = drift::SupertonicTts::normalizeForModel(QStringLiteral("ș ț Ș Ț"), false)
                                 .normalized(QString::NormalizationForm_C);
        QCOMPARE(back, QStringLiteral("ş ţ Ş Ţ"));
        // „Romanian quotes" become plain ones, which the reference keeps.
        QCOMPARE(prepared(QStringLiteral("„Bună ziua”, a spus el")), QStringLiteral("<ro>\"Bună ziua\", a spus el.</ro>"));
        // NFKD splits every Romanian letter into a base letter and a mark, as in training.
        const std::u32string d = u32(drift::SupertonicTts::normalizeForModel(QStringLiteral("ăâîșț"), true));
        QCOMPARE(qs(d), QStringLiteral("ăâîșț"));
    }

    void unknownCharactersAreLeftOutAndReported()
    {
        std::vector<int64_t> indexer(0x400, -1);
        indexer['a'] = 1;
        indexer['b'] = 2;
        std::u32string dropped;
        const std::vector<int64_t> ids = drift::supertonic::textIds(U"ab̦xa", indexer, &dropped);
        QCOMPARE(ids, (std::vector<int64_t>{1, 2, 1}));
        QCOMPARE(qs(dropped), QStringLiteral("̦x"));
        // Supertone's Python and C++ examples pass -1 on; its web demo uses 0.
        QCOMPARE(drift::supertonic::textIds(U"ăb", indexer, nullptr, drift::supertonic::Unknown::LastRow),
                 (std::vector<int64_t>{1, -1, 2}));
        QCOMPARE(drift::supertonic::textIds(U"ăb", indexer, nullptr, drift::supertonic::Unknown::Zero),
                 (std::vector<int64_t>{1, 0, 2}));
    }

    void splitsIntoChunksAtSentences()
    {
        QString longText;
        for (int i = 0; i < 20; ++i)
            longText += QStringLiteral("Aceasta este propoziția numărul %1 din text. ").arg(i);
        const QStringList chunks = drift::SupertonicTts::splitForSynthesis(longText, QStringLiteral("ro"));
        QVERIFY(chunks.size() > 1);
        for (const QString &c : chunks) {
            QVERIFY2(c.size() <= 300, qPrintable(c));
            QVERIFY(c.endsWith(QLatin1Char('.')));
        }
        // "Dr." does not end a sentence; paragraphs always split.
        const QStringList p = drift::SupertonicTts::splitForSynthesis(
            QStringLiteral("Dr. Popescu a venit.\n\nApoi a plecat."), QStringLiteral("ro"));
        QCOMPARE(p, (QStringList{QStringLiteral("Dr. Popescu a venit."), QStringLiteral("Apoi a plecat.")}));
    }

    void languagesIncludeRomanian()
    {
        QVERIFY(drift::SupertonicTts::supportedLanguages().contains(QStringLiteral("ro")));
        QVERIFY(!drift::SupertonicTts::supportedLanguages().contains(QStringLiteral("na")));
        QCOMPARE(drift::SupertonicTts::supportedLanguages().size(), 31);
        QVERIFY(dafin::speech::MossTts::supportedLanguages().contains(QStringLiteral("ro")));
        QCOMPARE(dafin::speech::MossTts::supportedLanguages().size(), 31);
        QCOMPARE(dafin::speech::MossTts::languageName(QStringLiteral("ro")), QStringLiteral("Romanian"));
    }

    void picksAnEngineForTheLanguage()
    {
        FakeEngine chatterbox(QStringLiteral("chatterbox"), {QStringLiteral("en"), QStringLiteral("de")}, true);
        FakeEngine supertonic(QStringLiteral("supertonic"), {QStringLiteral("en"), QStringLiteral("ro")}, true);
        FakeEngine moss(QStringLiteral("moss"), {QStringLiteral("ro"), QStringLiteral("zh")}, false);
        const QList<dafin::speech::TtsEngine *> all{&chatterbox, &supertonic, &moss};
        QCOMPARE(dafin::speech::installedLanguages(all),
                 (QStringList{QStringLiteral("de"), QStringLiteral("en"), QStringLiteral("ro")}));
        QCOMPARE(dafin::speech::pickEngine(all, QStringLiteral("ro"), QString()), &supertonic);
        QCOMPARE(dafin::speech::pickEngine(all, QStringLiteral("en"), QStringLiteral("supertonic")), &supertonic);
        QCOMPARE(dafin::speech::pickEngine(all, QStringLiteral("en"), QStringLiteral("moss")), &chatterbox);
        QCOMPARE(dafin::speech::pickEngine(all, QStringLiteral("zh"), QString()), nullptr); // not installed
    }

    void referenceWavIsPcm16()
    {
        const QByteArray wav = dafin::speech::wavBytes({0.0f, 1.0f, -1.0f, 0.5f}, 24000);
        QCOMPARE(wav.size(), 44 + 8);
        QCOMPARE(wav.left(4), QByteArray("RIFF"));
        QCOMPARE(wav.mid(8, 8), QByteArray("WAVEfmt "));
        const auto le16 = [&](int at) { return qint16(quint8(wav[at]) | (quint8(wav[at + 1]) << 8)); };
        QCOMPARE(le16(44 + 2), qint16(32767));
        QCOMPARE(le16(44 + 4), qint16(-32767));
    }

    // Engines that read plain sentences get pauses and line breaks from speakWithPauses.
    void pausesAreSilence()
    {
        dafin::speech::SpeakRequest r;
        r.text = QStringLiteral("Unu.\nDoi. [pause 1s] Trei.");
        r.delivery.linePauseMs = 250;
        QStringList heard;
        QString err;
        const std::vector<float> pcm = dafin::speech::speakWithPauses(
            r, 1000, true,
            [&](const QString &text, double, double, QString *) {
                heard << text;
                return std::vector<float>(100, 0.5f);
            },
            &err);
        QCOMPARE(heard, (QStringList{QStringLiteral("Unu."), QStringLiteral("Doi."), QStringLiteral("Trei.")}));
        // 3 x 100 samples of speech, 250 ms after the line break, 1 s at the pause (1000 Hz).
        QCOMPARE(pcm.size(), size_t(300 + 250 + 1000));
        QVERIFY(err.isEmpty());
    }

    // The check DirectAddons uses for files Hugging Face publishes no SHA-256 for: git's blob id.
    void gitBlobIdMatchesGit()
    {
        const QByteArray data("hello\n");
        QCryptographicHash h(QCryptographicHash::Sha1);
        h.addData(QByteArrayLiteral("blob ") + QByteArray::number(data.size()) + QByteArray(1, '\0'));
        h.addData(data);
        // `printf 'hello\n' | git hash-object --stdin`
        QCOMPARE(h.result().toHex(), QByteArray("ce013625030ba8dba906f756967f9e9ca394464a"));
    }
};

QTEST_GUILESS_MAIN(TestRomanianSpeech)
#include "tst_romanianspeech.moc"

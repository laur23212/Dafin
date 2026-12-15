// Dafin AI music (Audio › AI music): the pieces that need neither the models nor audio.cpp itself.
// What a request may contain, where a song is made on a given computer, the command line each
// model gets, how an installed model is found, and how the program's log is read back.

#include "app/jobs/audio/AiMusic.h"

#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QTemporaryDir>
#include <QtTest>

using namespace dafin::music;

class AiMusicTest : public QObject
{
    Q_OBJECT

private:
    static const ModelInfo &info(const char *id)
    {
        const ModelInfo *m = model(QLatin1String(id));
        Q_ASSERT(m);
        return *m;
    }
    static void touch(const QString &path, int bytes = 16)
    {
        QDir().mkpath(QFileInfo(path).absolutePath());
        QFile f(path);
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write(QByteArray(bytes, 'x'));
    }

private slots:
    void threeModelsWithTheirLicences()
    {
        QCOMPARE(models().size(), 3);
        QCOMPARE(info("dafin.music.acestep15").family, QStringLiteral("ace_step"));
        QCOMPARE(info("dafin.music.heartmula").family, QStringLiteral("heartmula"));
        QCOMPARE(info("dafin.music.yue2").family, QStringLiteral("yue2"));
        QVERIFY(info("dafin.music.acestep15").commercialUse);
        QVERIFY(info("dafin.music.heartmula").commercialUse);
        QVERIFY(!info("dafin.music.yue2").commercialUse);
        QCOMPARE(info("dafin.music.yue2").license, QStringLiteral("CC-BY-NC-4.0"));
        QVERIFY(info("dafin.music.acestep15").instrumental);
        QVERIFY(!info("dafin.music.heartmula").instrumental);
        QVERIFY(!info("dafin.music.yue2").chooseLength);
        QVERIFY(!model(QStringLiteral("nope")));
    }

    void requestsAreChecked()
    {
        Request r;
        r.style = QStringLiteral("lo-fi hip hop");
        r.seconds = 60;
        QVERIFY(validate(info("dafin.music.acestep15"), r).isEmpty()); // no lyrics: an instrumental
        QVERIFY(!validate(info("dafin.music.heartmula"), r).isEmpty()); // HeartMuLa needs lyrics
        QVERIFY(!validate(info("dafin.music.yue2"), r).isEmpty());
        r.lyrics = QStringLiteral("[Verse]\nla la la");
        QVERIFY(validate(info("dafin.music.heartmula"), r).isEmpty());
        QVERIFY(validate(info("dafin.music.yue2"), r).isEmpty());
        r.instrumental = true;
        QVERIFY(!validate(info("dafin.music.heartmula"), r).isEmpty()); // cannot do instrumentals
        QVERIFY(validate(info("dafin.music.acestep15"), r).isEmpty());
        r.instrumental = false;
        r.seconds = 5;
        QVERIFY(!validate(info("dafin.music.acestep15"), r).isEmpty());
        QVERIFY(validate(info("dafin.music.yue2"), r).isEmpty()); // YuE2 has no length
        r.seconds = 60;
        r.style = QStringLiteral("   ");
        QVERIFY(!validate(info("dafin.music.acestep15"), r).isEmpty());
        r.style = QStringLiteral("pop");
        r.lyrics = QString(7000, QLatin1Char('a'));
        QVERIFY(!validate(info("dafin.music.acestep15"), r).isEmpty());
    }

    void placementFollowsTheHardware()
    {
        const ModelInfo &ace = info("dafin.music.acestep15");
        QCOMPARE(placementFor(ace, 24, 32, true), Placement::GraphicsCard);
        QCOMPARE(placementFor(ace, 8, 32, true), Placement::GraphicsCardSaver);
        QCOMPARE(placementFor(ace, 4, 32, true), Placement::Processor);       // card too small
        QCOMPARE(placementFor(ace, 24, 32, false), Placement::Processor);     // processor build only
        QCOMPARE(placementFor(ace, 24, 32, true, true), Placement::Processor); // the user asked
        QCOMPARE(placementFor(ace, 2, 8, true), Placement::TooBig);
        QCOMPARE(placementFor(ace, 0, 0, true), Placement::GraphicsCardSaver); // unknown card: try it
        QCOMPARE(placementFor(ace, 0, 0, false), Placement::Processor);
        QCOMPARE(placementName(Placement::GraphicsCardSaver), QStringLiteral("gpu-saver"));
        QCOMPARE(placementName(Placement::TooBig), QStringLiteral("too-big"));
    }

    void aceStepCommandLine()
    {
        Request r;
        r.style = QStringLiteral("  synth   pop ");
        r.seconds = 90;
        r.seed = 42;
        r.instrumental = true;
        r.lyrics = QStringLiteral("ignored");
        const QStringList a = arguments(info("dafin.music.acestep15"), r, QStringLiteral("/m/ace.gguf"),
                                        Placement::GraphicsCardSaver, QStringLiteral("/o/song.wav"), 6);
        QCOMPARE(a.at(a.indexOf(QStringLiteral("--family")) + 1), QStringLiteral("ace_step"));
        QCOMPARE(a.at(a.indexOf(QStringLiteral("--backend")) + 1), QStringLiteral("vulkan"));
        QCOMPARE(a.at(a.indexOf(QStringLiteral("--text")) + 1), QStringLiteral("synth pop"));
        QCOMPARE(a.at(a.indexOf(QStringLiteral("--lyrics")) + 1), QStringLiteral("[Instrumental]"));
        QCOMPARE(a.at(a.indexOf(QStringLiteral("--duration-seconds")) + 1), QStringLiteral("90"));
        QCOMPARE(a.at(a.indexOf(QStringLiteral("--seed")) + 1), QStringLiteral("42"));
        QCOMPARE(a.at(a.indexOf(QStringLiteral("--threads")) + 1), QStringLiteral("6"));
        QVERIFY(a.contains(QStringLiteral("ace_step.mem_saver=true")));
        QCOMPARE(QDir::fromNativeSeparators(a.at(a.indexOf(QStringLiteral("--out")) + 1)), QStringLiteral("/o/song.wav"));
        QVERIFY(a.contains(QStringLiteral("--log")));

        r.instrumental = false;
        r.lyrics = QStringLiteral("[Verse]\nhello");
        const QStringList b = arguments(info("dafin.music.acestep15"), r, QStringLiteral("/m/ace.gguf"),
                                        Placement::Processor, QStringLiteral("/o/song.wav"), 0);
        QCOMPARE(b.at(b.indexOf(QStringLiteral("--lyrics")) + 1), QStringLiteral("[Verse]\nhello"));
        QCOMPARE(b.at(b.indexOf(QStringLiteral("--backend")) + 1), QStringLiteral("cpu"));
        QCOMPARE(b.at(b.indexOf(QStringLiteral("--threads")) + 1), QStringLiteral("1"));
        QVERIFY(!b.contains(QStringLiteral("ace_step.mem_saver=true")));
    }

    void heartMuLaAndYue2CommandLines()
    {
        Request r;
        r.style = QStringLiteral("pop, piano, female vocal");
        r.lyrics = QStringLiteral("[Chorus]\nsing");
        r.seconds = 270;
        const QStringList h = arguments(info("dafin.music.heartmula"), r, QStringLiteral("/m/h.gguf"),
                                        Placement::GraphicsCard, QStringLiteral("/o/h.wav"), 4);
        QVERIFY(h.contains(QStringLiteral("tags=pop, piano, female vocal")));
        QVERIFY(h.contains(QStringLiteral("duration_sec=270")));
        QVERIFY(h.contains(QStringLiteral("infinite_mode=true"))); // past four minutes
        QVERIFY(!h.contains(QStringLiteral("--text")));
        QVERIFY(!h.contains(QStringLiteral("heartmula.mem_saver=true")));
        QCOMPARE(h.at(h.indexOf(QStringLiteral("--seed")) + 1), QStringLiteral("-1"));

        const QStringList y = arguments(info("dafin.music.yue2"), r, QStringLiteral("/m/yue2"),
                                        Placement::GraphicsCardSaver, QStringLiteral("/o/y.wav"), 4);
        QVERIFY(y.contains(QStringLiteral("style=pop, piano, female vocal")));
        QVERIFY(y.contains(QStringLiteral("yue2.mem_saver=true")));
        QVERIFY(!y.contains(QStringLiteral("--duration-seconds")));
        QCOMPARE(y.at(y.indexOf(QStringLiteral("--lyrics")) + 1), QStringLiteral("[Chorus]\nsing"));
    }

    void installedModelsAreFound()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString root = dir.path();
        QVERIFY(modelPathIn(info("dafin.music.acestep15"), {root}).isEmpty());
        touch(root + QStringLiteral("/ace/models/ace-step-1.5/ACE-Step1.5-GGUF/turbo/ace-step-1.5-turbo-q8_0.gguf"));
        QVERIFY(modelPathIn(info("dafin.music.acestep15"), {root + QStringLiteral("/ace")})
                    .endsWith(QStringLiteral("ace-step-1.5-turbo-q8_0.gguf")));
        touch(root + QStringLiteral("/heart/HeartMuLa-GGUF/heartmula-q8_0.gguf"));
        QVERIFY(modelPathIn(info("dafin.music.heartmula"), {root + QStringLiteral("/heart")})
                    .endsWith(QStringLiteral("heartmula-q8_0.gguf")));

        // YuE2 is a folder, and only counts when every piece is there.
        const QString y = root + QStringLiteral("/yue/models/yue2-3b");
        touch(y + QStringLiteral("/yue2-3b-q8_0.gguf"));
        touch(y + QStringLiteral("/yue2-vae-f16.gguf"));
        touch(y + QStringLiteral("/sidecars/yue2-model-config.json"));
        touch(y + QStringLiteral("/sidecars/yue2-generation-config.json"));
        touch(y + QStringLiteral("/sidecars/yue2-qwen.tiktoken"));
        QVERIFY(modelPathIn(info("dafin.music.yue2"), {root + QStringLiteral("/yue")}).isEmpty());
        touch(y + QStringLiteral("/sidecars/yue2-vae-config.json"));
        QCOMPARE(QDir::cleanPath(modelPathIn(info("dafin.music.yue2"), {root + QStringLiteral("/yue")})),
                 QDir::cleanPath(QFileInfo(y).absoluteFilePath()));
    }

    void logIsReadForPeople()
    {
        QVERIFY(statusFromLog(QStringLiteral("ggml_vulkan: Found 1 Vulkan devices")).isEmpty());
        QVERIFY(statusFromLog(QStringLiteral("   ")).isEmpty());
        QVERIFY(statusFromLog(QStringLiteral("12.5 3")).isEmpty());
        QCOMPARE(statusFromLog(QStringLiteral("\x1b[32mdenoising step 3/8\x1b[0m")), QStringLiteral("denoising step 3/8"));
        QVERIFY(statusFromLog(QString(300, QLatin1Char('a'))).size() <= 110);

        QVERIFY(errorFromLog(QStringLiteral("x\nggml_vulkan: ErrorOutOfDeviceMemory\n"), 1).contains(QStringLiteral("memory")));
        QVERIFY(errorFromLog(QStringLiteral("Vulkan: no device found\n"), 1).contains(QStringLiteral("graphics card")));
        const QString other = errorFromLog(QStringLiteral("loading model\nerror: model path does not exist\n"), 2);
        QVERIFY(other.contains(QStringLiteral("code 2")));
        QVERIFY(other.contains(QStringLiteral("model path does not exist")));
    }

    void estimatesGrowWithTheWork()
    {
        Request r;
        r.seconds = 60;
        const ModelInfo &ace = info("dafin.music.acestep15");
        const double card = estimateSeconds(ace, r, Placement::GraphicsCard);
        QVERIFY(card > 0);
        QVERIFY(estimateSeconds(ace, r, Placement::GraphicsCardSaver) > card);
        QVERIFY(estimateSeconds(ace, r, Placement::Processor) > card * 5);
        r.seconds = 180;
        QVERIFY(estimateSeconds(ace, r, Placement::GraphicsCard) > card);
        Request y;
        y.lyrics = QStringLiteral("[Verse]\na\nb\nc");
        QVERIFY(estimateSeconds(info("dafin.music.yue2"), y, Placement::GraphicsCard) >= 60);
    }

    // One song is one run of the program: it writes the file, or its log says why it could not.
    // A shell script stands in for audiocpp_cli (Unix only; Windows has no /bin/sh).
    void runWritesTheSongOrSaysWhy()
    {
#if defined(Q_OS_UNIX)
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const auto script = [&](const QString &name, const QByteArray &body) {
            const QString path = dir.filePath(name);
            QFile f(path);
            if (!f.open(QIODevice::WriteOnly))
                return QString();
            f.write("#!/bin/sh\n" + body);
            f.close();
            f.setPermissions(f.permissions() | QFileDevice::ExeOwner);
            return path;
        };
        // Writes 4 KB to the path after --out.
        const QString good = script(QStringLiteral("good.sh"),
                                    "echo 'ggml_vulkan: noise'\necho 'denoising step 8/8'\n"
                                    "while [ \"$1\" != \"--out\" ]; do shift; done\nhead -c 4096 /dev/zero > \"$2\"\n");
        const QString out = dir.filePath(QStringLiteral("songs/a.wav"));
        QList<double> fractions;
        QString lastStatus;
        const QString ok = run(good, {QStringLiteral("--log"), QStringLiteral("--out"), out}, out, 10,
                               [&](double f, const QString &s) { fractions.append(f); lastStatus = s; },
                               [] { return false; });
        QVERIFY2(ok.isEmpty(), qPrintable(ok));
        QCOMPARE(QFileInfo(out).size(), 4096);
        QVERIFY(!fractions.isEmpty());
        QCOMPARE(fractions.last(), 1.0);

        const QString oom = script(QStringLiteral("oom.sh"), "echo 'ggml_vulkan: ErrorOutOfDeviceMemory'\nexit 3\n");
        const QString failed = run(oom, {}, dir.filePath(QStringLiteral("b.wav")), 10, {}, [] { return false; });
        QVERIFY(failed.contains(QStringLiteral("memory")));
        QVERIFY(!QFile::exists(dir.filePath(QStringLiteral("b.wav"))));

        const QString empty = script(QStringLiteral("empty.sh"), "echo done\n");
        QVERIFY(!run(empty, {}, dir.filePath(QStringLiteral("c.wav")), 10, {}, [] { return false; }).isEmpty());

        const QString slow = script(QStringLiteral("slow.sh"), "sleep 30\n");
        QElapsedTimer clock;
        clock.start();
        QCOMPARE(run(slow, {}, dir.filePath(QStringLiteral("d.wav")), 10, {}, [&] { return clock.elapsed() > 300; }),
                 QStringLiteral("cancelled"));
        QVERIFY(clock.elapsed() < 10000);
#else
        QSKIP("Uses a shell script in place of the program");
#endif
    }
};

QTEST_GUILESS_MAIN(AiMusicTest)
#include "tst_aimusic.moc"

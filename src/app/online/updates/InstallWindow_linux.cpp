#include "app/online/updates/InstallWindow_linux.h"

#include "app/online/updates/UpdateSafety.h"

#include <QApplication>
#include <QCloseEvent>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QFontDatabase>
#include <QHash>
#include <QIcon>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLinearGradient>
#include <QList>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPixmap>
#include <QProcess>
#include <QPushButton>
#include <QRadialGradient>
#include <QRandomGenerator>
#include <QScreen>
#include <QStringList>
#include <QTimer>
#include <QWidget>
#include <QWindow>

#include <algorithm>
#include <cmath>
#include <cstring>

namespace drift {

namespace {

// The Windows window's measures (its XAML): a card with an 18 px radius, 16 px inside the
// window so its shadow has room.
constexpr int kWindowWidth = 500;
constexpr int kWindowHeight = 352;
constexpr int kShadow = 16;
constexpr int kPadX = 30;
constexpr int kFrameMs = 16;
constexpr int kPollMs = 100;

struct Spark
{
    double x, y, vx, vy, life, max, size, drag, gravity, grow;
    QColor color;
};

struct Rocket
{
    double at, x, top, bottom;
    QColor color;
    double y = 0;
    double t = 0;
};

const QList<QColor> &fireworkColors()
{
    static const QList<QColor> colors = {QColor(0xF8, 0xB8, 0x1C), QColor(0xE5, 0x48, 0x4D),
                                         QColor(0x3E, 0x9B, 0xFF), QColor(0x30, 0xC4, 0x8D),
                                         QColor(0xB2, 0x6B, 0xFF), QColor(0xFF, 0x7A, 0xC6),
                                         QColor(0xFF, 0xE9, 0xA8)};
    return colors;
}

double random01()
{
    return QRandomGenerator::global()->generateDouble();
}

QFont bundledFont(const char *resource, int pixelSize, QFont::Weight weight)
{
    const int id = QFontDatabase::addApplicationFont(QString::fromLatin1(resource));
    const QStringList families = QFontDatabase::applicationFontFamilies(id);
    QFont font = families.isEmpty() ? QApplication::font() : QFont(families.constFirst());
    font.setPixelSize(pixelSize);
    font.setWeight(weight);
    return font;
}

bool writeFile(const QString &path, const QByteArray &data)
{
    QFile file(path);
    return file.open(QIODevice::WriteOnly | QIODevice::Truncate) && file.write(data) == data.size();
}

class InstallWindow : public QWidget
{
public:
    explicit InstallWindow(const QJsonObject &job) : m_job(job)
    {
        const QJsonObject texts = job.value(QStringLiteral("texts")).toObject();
        for (auto it = texts.begin(); it != texts.end(); ++it)
            m_texts.insert(it.key(), it.value().toString());

        setWindowFlags(Qt::Window | Qt::FramelessWindowHint);
        setAttribute(Qt::WA_TranslucentBackground);
        setFixedSize(kWindowWidth, kWindowHeight);
        setWindowTitle(text("Title"));
        if (const QScreen *screen = QGuiApplication::primaryScreen())
            move(screen->availableGeometry().center() - rect().center());

        const char *regular = ":/qt/qml/Drift/resources/fonts/InterUI-Regular.ttf";
        const char *semiBold = ":/qt/qml/Drift/resources/fonts/InterUI-SemiBold.ttf";
        m_titleFont = bundledFont(semiBold, 21, QFont::DemiBold);
        m_statusFont = bundledFont(regular, 14, QFont::Normal);
        m_percentFont = bundledFont(semiBold, 14, QFont::DemiBold);
        m_smallFont = bundledFont(regular, 12, QFont::Normal);

        m_logo = QPixmap(QStringLiteral(":/app/drift.png"));
        m_title = text("Title");
        m_subtitle = text("Subtitle");

        m_minimize = button(QStringLiteral("–"), "QPushButton{background:transparent;color:#7F8AA3;border:none;"
                                                 "border-radius:7px;font-size:14px}QPushButton:hover{background:#26304A}");
        m_minimize->setToolTip(text("Minimize"));
        m_minimize->setAccessibleName(text("Minimize"));
        m_minimize->setGeometry(kWindowWidth - kShadow - 12 - 30, kShadow + 10, 30, 26);
        connect(m_minimize, &QPushButton::clicked, this, [this] { showMinimized(); });

        const char *pill = "QPushButton{background:%1;color:%2;border:none;border-radius:10px;padding:0 22px}"
                           "QPushButton:hover{background:%3}QPushButton:focus{border:1px solid #9FC4FF}";
        m_open = button(text("Open"),
                        QString::fromLatin1(pill).arg(
                                QStringLiteral("qlineargradient(x1:0,y1:0,x2:1,y2:0,stop:0 #2BB884,stop:1 #3A8DF0)"),
                                QStringLiteral("#FFFFFF"),
                                QStringLiteral("qlineargradient(x1:0,y1:0,x2:1,y2:0,stop:0 #259E72,stop:1 #337BD1)")));
        m_close = button(text("Close"), QString::fromLatin1(pill).arg(QStringLiteral("#252E44"), QStringLiteral("#E8EDF5"),
                                                                      QStringLiteral("#303B57")));
        for (QPushButton *b : {m_open, m_close}) {
            b->setFont(m_percentFont);
            b->hide();
        }
        connect(m_open, &QPushButton::clicked, this, [this] { choose(true); });
        connect(m_close, &QPushButton::clicked, this, [this] { choose(false); });

        setStep(0.0, 0.04, 3, text("Closing"), QString());

        m_clock.start();
        m_frames.setInterval(kFrameMs);
        connect(&m_frames, &QTimer::timeout, this, [this] { stepFrame(); });
        m_frames.start();
        m_poll.setInterval(kPollMs);
        connect(&m_poll, &QTimer::timeout, this, [this] { poll(); });
        m_poll.start();

        connect(&m_script, &QProcess::finished, this, [this] { scriptFinished(); });
    }

    // Starts the script that waits for the old Dafin and swaps the files.
    bool startScript()
    {
        QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
        for (const QString &name : appImageEnvironment())
            env.remove(name);
        m_script.setProcessEnvironment(env);
        m_script.setStandardOutputFile(QProcess::nullDevice());
        m_script.setStandardErrorFile(QProcess::nullDevice());
        m_script.start(QStringLiteral("/bin/sh"), {path("script")});
        return m_script.waitForStarted();
    }

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        p.setRenderHints(QPainter::Antialiasing | QPainter::TextAntialiasing | QPainter::SmoothPixmapTransform);
        const QRectF card = QRectF(rect()).adjusted(kShadow + 0.5, kShadow + 0.5, -kShadow - 0.5, -kShadow - 0.5);

        p.setPen(Qt::NoPen);
        for (int i = kShadow - 3; i > 0; --i) {
            p.setBrush(QColor(0, 0, 0, 9));
            p.drawRoundedRect(card.adjusted(-i, -i + 3, i, i + 3), 18 + i, 18 + i);
        }
        QLinearGradient background(card.topLeft(), QPointF(card.left() + card.width() * 0.4, card.bottom()));
        background.setColorAt(0, QColor(0x1B, 0x23, 0x37));
        background.setColorAt(1, QColor(0x0E, 0x13, 0x1F));
        p.setBrush(background);
        p.setPen(QPen(QColor(0x2C, 0x36, 0x50), 1));
        p.drawRoundedRect(card, 18, 18);

        paintFireworks(p, card);

        const double left = kShadow + kPadX;
        const double right = kWindowWidth - kShadow - kPadX;
        const QRectF tile(left, kShadow + 26, 52, 52);
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(0x1F, 0x29, 0x40));
        p.drawRoundedRect(tile, 14, 14);
        if (!m_logo.isNull())
            p.drawPixmap(tile.adjusted(7, 7, -7, -7), m_logo, QRectF(m_logo.rect()));

        const double textX = tile.right() + 16;
        const bool subtitle = !m_subtitle.isEmpty();
        const QRectF titleRect(textX, subtitle ? tile.top() + 2 : tile.top(), right - textX - 20,
                               subtitle ? 28 : tile.height());
        drawLine(p, m_titleFont, QColor(0xF4, 0xF7, 0xFB), titleRect, m_title);
        if (subtitle)
            drawLine(p, m_smallFont, QColor(0x8C, 0x97, 0xAD), QRectF(textX, tile.top() + 31, right - textX, 18),
                     m_subtitle);

        const QRectF track(left, 196, right - left, 10);
        drawLine(p, m_statusFont, QColor(0xD9, 0xE0, 0xEC), QRectF(left, track.top() - 30, track.width() - 56, 20),
                 m_status);
        if (!m_failed) {
            p.setFont(m_percentFont);
            p.setPen(QColor(0xF4, 0xF7, 0xFB));
            p.drawText(QRectF(right - 56, track.top() - 30, 56, 20), Qt::AlignRight | Qt::AlignVCenter,
                       QStringLiteral("%1%").arg(int(std::floor(m_shown * 100 + 0.0001))));
        }
        paintBar(p, track);

        p.setFont(m_smallFont);
        p.setPen(QColor(0x77, 0x83, 0x9B));
        p.drawText(QRectF(left, track.bottom() + 10, track.width(), 50), Qt::AlignLeft | Qt::TextWordWrap, m_detail);
    }

    void mousePressEvent(QMouseEvent *event) override
    {
        if (event->button() == Qt::LeftButton && windowHandle())
            windowHandle()->startSystemMove();
    }

    // Only once the install is over: Enter opens, Esc closes.
    void keyPressEvent(QKeyEvent *event) override
    {
        if (!m_finished)
            return;
        if (event->key() == Qt::Key_Escape)
            choose(false);
        else if (event->key() == Qt::Key_Return || event->key() == Qt::Key_Enter)
            choose(!m_close->hasFocus());
        else
            QWidget::keyPressEvent(event);
    }

    // Closing it in the middle of the install would leave nobody to report how it went: it is
    // minimized instead. Once the install is over, closing is the same as Close. Never in the
    // way of the session ending, though.
    void closeEvent(QCloseEvent *event) override
    {
        if (m_chosen || qApp->isSavingSession()) {
            event->accept();
            return;
        }
        event->ignore();
        if (m_finished)
            choose(false);
        else
            showMinimized();
    }

private:
    QString path(const char *name) const { return m_job.value(QLatin1String(name)).toString(); }
    QString text(const char *name) const { return m_texts.value(QLatin1String(name)); }

    QPushButton *button(const QString &label, const QString &style)
    {
        auto *b = new QPushButton(label, this);
        b->setStyleSheet(style);
        b->setCursor(Qt::PointingHandCursor);
        return b;
    }

    static void drawLine(QPainter &p, const QFont &font, const QColor &color, const QRectF &rect, const QString &line)
    {
        p.setFont(font);
        p.setPen(color);
        p.drawText(rect, Qt::AlignLeft | Qt::AlignVCenter,
                   QFontMetricsF(font).elidedText(line, Qt::ElideRight, rect.width()));
    }

    void paintBar(QPainter &p, const QRectF &track) const
    {
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(0x23, 0x2C, 0x42));
        p.drawRoundedRect(track, 5, 5);
        const QRectF fill(track.topLeft(), QSizeF(track.width() * m_shown, track.height()));
        if (fill.width() < 1)
            return;
        QPainterPath shape;
        shape.addRoundedRect(track, 5, 5);
        QPainterPath cut;
        cut.addRoundedRect(fill, 5, 5);
        shape = shape.intersected(cut);
        if (m_failed) {
            p.fillPath(shape, QColor(0xC9, 0x47, 0x4C));
            return;
        }
        QLinearGradient colors(fill.topLeft(), fill.topRight());
        colors.setColorAt(0, QColor(0x30, 0xC4, 0x8D));
        colors.setColorAt(1, QColor(0x3E, 0x9B, 0xFF));
        p.fillPath(shape, colors);
        if (m_finished)
            return;
        const double phase = std::fmod(m_clock.elapsed() / 1800.0, 1.0) * 2 - 1;
        const double x = fill.left() + phase * fill.width();
        QLinearGradient shine(QPointF(x, 0), QPointF(x + fill.width(), 0));
        shine.setColorAt(0.25, QColor(255, 255, 255, 0));
        shine.setColorAt(0.5, QColor(255, 255, 255, 102));
        shine.setColorAt(0.75, QColor(255, 255, 255, 0));
        p.fillPath(shape, shine);
    }

    void paintFireworks(QPainter &p, const QRectF &card) const
    {
        if (m_sparks.isEmpty() && m_rockets.isEmpty())
            return;
        p.save();
        QPainterPath clip;
        clip.addRoundedRect(card, 18, 18);
        p.setClipPath(clip);
        p.setPen(Qt::NoPen);
        for (const Rocket &r : m_rockets) {
            if (r.t <= 0)
                continue;
            p.setBrush(r.color);
            p.drawEllipse(QPointF(r.x, r.y), 2, 2);
        }
        for (const Spark &s : m_sparks) {
            const double left = s.life / s.max;
            p.setOpacity(std::min(1.0, left * 1.4));
            const double radius = (s.size + s.grow * (1 - left) * 0.3) / 2;
            if (s.grow > 0) {
                QRadialGradient glow(QPointF(s.x, s.y), radius);
                glow.setColorAt(0, QColor(255, 255, 255, 204));
                glow.setColorAt(1, QColor(255, 255, 255, 0));
                p.setBrush(glow);
            } else {
                p.setBrush(s.color);
            }
            p.drawEllipse(QPointF(s.x, s.y), radius, radius);
        }
        p.restore();
    }

    // One stretch of the bar: from..to, expected to take about `seconds`. The size of the file
    // being copied moves it; otherwise it creeps on its own so it never looks stuck.
    void setStep(double from, double to, double seconds, const QString &status, const QString &detail)
    {
        m_from = from;
        m_to = to;
        m_expect = seconds;
        m_stepClock.start();
        m_target = std::max(m_target, from);
        m_status = status;
        m_detail = detail;
        update();
    }

    void setFraction(double fraction)
    {
        const double creep = 0.92 * (1 - std::exp(-m_stepClock.elapsed() / 1000.0 / m_expect));
        const double p = std::max(std::min(fraction, 0.98), creep);
        m_target = std::max(m_target, m_from + (m_to - m_from) * p);
    }

    // How much of `whole` has arrived in `part`.
    static double copied(const QString &part, const QString &whole)
    {
        const qint64 size = QFileInfo(whole).size();
        return size > 0 ? double(QFileInfo(part).size()) / double(size) : 0;
    }

    void poll()
    {
        // Dafin was opened while this works: show where the update is instead.
        if (!m_chosen && QFile::exists(path("relaunchRequest"))) {
            QFile::remove(path("relaunchRequest"));
            bringForward();
        }
        if (m_finished) {
            // Dafin opened some other way (the menu, a project file) and running: nothing to offer.
            if (!m_chosen && !m_failed && QFile::exists(path("marker")))
                choose(false);
            return;
        }

        QFile file(path("step"));
        const QString step = file.open(QIODevice::ReadOnly) ? QString::fromLatin1(file.readAll()).trimmed() : QString();
        if (step != m_step) {
            m_step = step;
            if (step == QLatin1String("backup"))
                setStep(0.04, 0.30, 4, text("Backup"), text("BackupDetail"));
            else if (step == QLatin1String("install"))
                setStep(0.30, 0.97, 8, text("Installing"), text("InstallingDetail"));
            else if (step == QLatin1String("done"))
                m_target = 1;
        }
        if (step == QLatin1String("backup"))
            setFraction(copied(path("previous"), path("target")));
        else if (step == QLatin1String("install"))
            setFraction(copied(path("temp"), path("staged")));
        else if (step == QLatin1String("failed"))
            showEnd(false);
        else if (step != QLatin1String("done"))
            setFraction(0);
    }

    void stepFrame()
    {
        const double now = m_clock.elapsed() / 1000.0;
        const double dt = std::min(0.05, now - m_last);
        m_last = now;
        if (dt <= 0)
            return;
        if (m_shown < m_target) {
            m_shown += (m_target - m_shown) * std::min(1.0, dt * 5);
            if (m_target - m_shown < 0.005)
                m_shown = m_target;
        }
        // The bar reaches the end before the window says so.
        if (!m_finished && m_step == QLatin1String("done") && m_shown >= 1)
            showEnd(true);
        stepFireworks(now, dt);
        const bool moving = !m_finished || !m_sparks.isEmpty() || !m_rockets.isEmpty();
        update();
        if (!moving)
            m_frames.stop();
    }

    // The end of the install: the bar full (or the reason it is not), and the buttons.
    void showEnd(bool installed)
    {
        m_finished = true;
        m_failed = !installed;
        m_title = text(installed ? "DoneTitle" : "FailedTitle");
        m_status = text(installed ? "Done" : "Failed");
        m_detail = text(installed ? "DoneDetail" : "FailedCopy");
        m_subtitle.clear();
        setWindowTitle(m_title);
        m_minimize->hide();
        int x = kWindowWidth - kShadow - kPadX;
        for (QPushButton *b : {m_open, m_close}) {
            const int width = std::max(96, b->sizeHint().width());
            x -= width;
            b->setGeometry(x, kWindowHeight - kShadow - 24 - 36, width, 36);
            x -= 10;
            b->show();
        }
        bringForward();
        m_open->setFocus();
        if (installed)
            startFireworks();
        update();
    }

    void choose(bool open)
    {
        if (m_chosen)
            return;
        m_chosen = true;
        hide();
        m_frames.stop();
        // The script starts Dafin and watches that it comes up (putting the old version back if
        // it does not), so this process stays, unseen, until the script is done.
        if (m_script.state() != QProcess::NotRunning) {
            m_script.write(open ? "open\n" : "close\n");
            m_script.closeWriteChannel();
            return;
        }
        QCoreApplication::quit();
    }

    void scriptFinished()
    {
        if (m_chosen) {
            QCoreApplication::quit();
            return;
        }
        // It only ends before a choice was made when something stopped it.
        if (!m_finished)
            showEnd(false);
    }

    void bringForward()
    {
        if (isMinimized())
            showNormal();
        raise();
        activateWindow();
    }

    void addSpark(double x, double y, double vx, double vy, double life, double size, const QColor &color,
                  double drag, double gravity, double grow = 0)
    {
        m_sparks.append({x, y, vx, vy, life, life, size, drag, gravity, grow, color});
    }

    void startFireworks()
    {
        const double times[] = {0.0, 0.3, 0.62, 0.95, 1.25, 1.6, 1.95, 2.4};
        constexpr int count = int(std::size(times));
        const double width = kWindowWidth - 2 * kShadow;
        const double height = kWindowHeight - 2 * kShadow;
        const double now = m_clock.elapsed() / 1000.0;
        for (int i = 0; i < count; ++i) {
            // Spread across the width in a shuffled order so neighbours do not burst together.
            const double slot = ((i * 5) % count + random01()) / count;
            Rocket r;
            r.at = now + times[i] + random01() * 0.12;
            r.x = kShadow + width * (0.12 + 0.76 * slot);
            r.top = kShadow + height * (0.12 + random01() * 0.26);
            r.bottom = kShadow + height + 4;
            r.color = fireworkColors().at(QRandomGenerator::global()->bounded(fireworkColors().size()));
            m_rockets.append(r);
        }
    }

    void burst(const Rocket &rocket)
    {
        addSpark(rocket.x, rocket.y, 0, 0, 0.3, 18, Qt::white, 0, 0, 220);
        const int count = 28 + QRandomGenerator::global()->bounded(8);
        const double speed = 95 + QRandomGenerator::global()->bounded(55);
        for (int i = 0; i < count; ++i) {
            const double angle = 2 * M_PI * i / count + (random01() - 0.5) * 0.25;
            const double v = speed * (0.75 + random01() * 0.35);
            const QColor color = QRandomGenerator::global()->bounded(5) == 0
                    ? fireworkColors().at(QRandomGenerator::global()->bounded(fireworkColors().size()))
                    : rocket.color;
            addSpark(rocket.x, rocket.y, std::cos(angle) * v, std::sin(angle) * v, 1.0 + random01() * 0.7,
                     2.6 + random01() * 1.6, color, 1.5, 95);
        }
    }

    void stepFireworks(double now, double dt)
    {
        for (qsizetype i = m_rockets.size() - 1; i >= 0; --i) {
            Rocket &r = m_rockets[i];
            if (now < r.at)
                continue;
            r.t += dt / 0.75;
            const double t = std::min(1.0, r.t);
            r.y = r.bottom + (r.top - r.bottom) * (1 - (1 - t) * (1 - t));
            r.x += std::sin(t * 9) * 0.25;
            if (r.t >= 1) {
                burst(r);
                m_rockets.removeAt(i);
            } else if (QRandomGenerator::global()->bounded(2) == 0) {
                addSpark(r.x, r.y + 3, (random01() - 0.5) * 12, 18, 0.32, 2, r.color, 0, 0);
            }
        }
        for (Spark &s : m_sparks) {
            s.life -= dt;
            const double slow = std::max(0.0, 1 - s.drag * dt);
            s.vx *= slow;
            s.vy = s.vy * slow + s.gravity * dt;
            s.x += s.vx * dt;
            s.y += s.vy * dt;
        }
        m_sparks.removeIf([](const Spark &s) { return s.life <= 0; });
    }

    const QJsonObject m_job;
    QHash<QString, QString> m_texts;
    QProcess m_script;
    QTimer m_frames;
    QTimer m_poll;
    QElapsedTimer m_clock;
    QElapsedTimer m_stepClock;
    double m_last = 0;
    double m_from = 0;
    double m_to = 0;
    double m_expect = 1;
    double m_target = 0;
    double m_shown = 0;
    bool m_finished = false;
    bool m_failed = false;
    bool m_chosen = false;
    QString m_step;
    QString m_title;
    QString m_subtitle;
    QString m_status;
    QString m_detail;
    QFont m_titleFont;
    QFont m_statusFont;
    QFont m_percentFont;
    QFont m_smallFont;
    QPixmap m_logo;
    QPushButton *m_minimize = nullptr;
    QPushButton *m_open = nullptr;
    QPushButton *m_close = nullptr;
    QList<Rocket> m_rockets;
    QList<Spark> m_sparks;
};

} // namespace

int runInstallWindow(int argc, char **argv)
{
    QString jobPath;
    for (int i = 1; i + 1 < argc; ++i) {
        if (std::strcmp(argv[i], "--install-update-window") == 0)
            jobPath = QString::fromLocal8Bit(argv[i + 1]);
    }
    QFile file(jobPath);
    if (!file.open(QIODevice::ReadOnly))
        return 1;
    const QJsonObject job = QJsonDocument::fromJson(file.readAll()).object();
    if (job.isEmpty())
        return 1;

    QApplication app(argc, argv);
    QCoreApplication::setApplicationName(QStringLiteral("Dafin"));
    QGuiApplication::setDesktopFileName(QStringLiteral("org.cutwire.Drift"));
    QApplication::setWindowIcon(QIcon(QStringLiteral(":/app/drift.png")));
    // Hidden after Open Dafin while the script watches the new copy start.
    QApplication::setQuitOnLastWindowClosed(false);

    InstallWindow window(job);
    window.show();
    // From here on the launcher leaves the install to this process (linuxInstallLauncher).
    if (!writeFile(job.value(QStringLiteral("started")).toString(), "1"))
        return 1;
    if (!window.startScript()) {
        QFile::remove(job.value(QStringLiteral("started")).toString());
        return 1;
    }
    const QString windowPath = job.value(QStringLiteral("window")).toString();
    writeFile(windowPath, QByteArray::number(QCoreApplication::applicationPid()));
    const int code = app.exec();
    QFile::remove(windowPath);
    return code;
}

} // namespace drift

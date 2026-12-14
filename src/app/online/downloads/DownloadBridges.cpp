#include "app/online/downloads/DownloadBridges.h"

#include "app/online/addons/AddonManager.h"
#include "app/online/downloads/DownloadCenter.h"
#include "app/online/updates/UpdateChecker.h"

#include <QCoreApplication>
#include <QSet>

#include <memory>

void bridgeUpdates(DownloadCenter *center, UpdateChecker *updates)
{
    const auto sync = [center, updates] {
        const QVariantMap map = updates->downloadJob();
        if (map.isEmpty())
            return;
        const QString status = map.value(QStringLiteral("status")).toString();
        DownloadCenter::Job job;
        job.id = QStringLiteral("update");
        job.kind = QStringLiteral("update");
        job.mediaKind = QStringLiteral("update");
        job.title = map.value(QStringLiteral("title")).toString();
        job.status = status == QLatin1String("preparing") ? QStringLiteral("processing") : status;
        job.progress = map.value(QStringLiteral("progress")).toDouble();
        job.bytesReceived = map.value(QStringLiteral("bytesReceived")).toLongLong();
        job.bytesTotal = map.value(QStringLiteral("bytesTotal")).toLongLong();
        job.error = map.value(QStringLiteral("errorMessage")).toString();
        job.retryable = status == QLatin1String("failed");
        job.cancellable = !DownloadCenter::isFinished(job.status);
        job.pausable = job.status == QLatin1String("downloading");
        job.phase = job.status == QLatin1String("done") ? map.value(QStringLiteral("doneDetail")).toString()
                    : job.status == QLatin1String("failed") ? job.error
                    : job.status == QLatin1String("paused") ? QCoreApplication::translate("DownloadCenter", "Paused")
                                                            : map.value(QStringLiteral("phase")).toString();
        center->upsert(job);
    };
    QObject::connect(updates, &UpdateChecker::downloadJobChanged, center, sync);
    center->registerHandler(
        QStringLiteral("update"), [updates](const QString &) { updates->cancelDownload(); },
        // Dafin: retries the install when only the install failed (the installer is kept).
        [updates](const QString &) { updates->retryUpdate(); });
    center->registerPauseHandler(
        QStringLiteral("update"), [updates](const QString &) { updates->pauseDownload(); },
        [updates](const QString &) { updates->resumeDownload(); });
}

void bridgeAddons(DownloadCenter *center, AddonManager *addons)
{
    const auto idFor = [](const QString &addonId) { return QStringLiteral("addon:") + addonId; };
    const auto base = [=](const QString &addonId) {
        DownloadCenter::Job job = center->job(idFor(addonId));
        job.id = idFor(addonId);
        job.kind = QStringLiteral("addon");
        job.mediaKind = QStringLiteral("addon");
        const QVariantMap row = addons->entry(addonId);
        job.title = row.value(QStringLiteral("name"), addonId).toString();
        // Without a byte total the bell's bar can only sweep. The catalog's size is what
        // AddonManager measures its fraction against.
        job.bytesTotal = qint64(row.value(QStringLiteral("downloadSize")).toDouble());
        job.cancellable = true;
        job.retryable = true;
        return job;
    };

    // AddonManager has no pause of its own: a pause is a cancel (which keeps the .part) that
    // is shown as paused, and resuming installs again from where the file stopped.
    const auto pausing = std::make_shared<QSet<QString>>();

    QObject::connect(addons, &AddonManager::progressChanged, center,
                     [=](const QString &id, double fraction, const QString &phase) {
        DownloadCenter::Job job = base(id);
        const bool installing = phase == QLatin1String("Installing");
        const bool queued = phase == QLatin1String("queued");
        job.status = installing ? QStringLiteral("installing")
                     : queued   ? QStringLiteral("queued")
                                : QStringLiteral("downloading");
        job.phase = installing ? QCoreApplication::translate("DownloadCenter", "Installing…")
                    : queued   ? QCoreApplication::translate("DownloadCenter", "Waiting…")
                               : QCoreApplication::translate("DownloadCenter", "Downloading…");
        // Resuming looks the file up again first: keep what is already there on the bar.
        if (phase != QLatin1String("Finding the download")) {
            job.progress = fraction;
            job.bytesReceived = qint64(fraction * double(job.bytesTotal));
        }
        job.error.clear();
        job.pausable = job.status == QLatin1String("downloading");
        center->upsert(job);
    });
    QObject::connect(addons, &AddonManager::transferSucceeded, center, [=](const QString &id) {
        pausing->remove(id); // finished before the pause took hold
        DownloadCenter::Job job = base(id);
        job.status = QStringLiteral("done");
        job.phase = QCoreApplication::translate("DownloadCenter", "Installed");
        job.progress = 1;
        job.bytesReceived = job.bytesTotal;
        job.result = {{QStringLiteral("addonId"), id}};
        center->upsert(job);
    });
    QObject::connect(addons, &AddonManager::transferFailed, center,
                     [=](const QString &id, const QString &reason) {
        DownloadCenter::Job job = base(id);
        const bool cancelled = reason == QLatin1String("Cancelled");
        if (pausing->remove(id) && cancelled) {
            job.status = QStringLiteral("paused");
            job.phase = QCoreApplication::translate("DownloadCenter", "Paused");
            job.error.clear();
            center->upsert(job);
            return;
        }
        job.status = cancelled ? QStringLiteral("cancelled") : QStringLiteral("failed");
        job.phase = cancelled ? QCoreApplication::translate("DownloadCenter", "Cancelled") : reason;
        job.error = cancelled ? QString() : reason;
        center->upsert(job);
    });

    center->registerHandler(
        QStringLiteral("addon"),
        [addons, center](const QString &id) {
            DownloadCenter::Job job = center->job(id);
            if (job.status != QLatin1String("paused")) {
                addons->cancel(id.mid(int(qstrlen("addon:"))));
                return;
            }
            // Nothing is running for a paused one, so it is ended here.
            job.status = QStringLiteral("cancelled");
            job.phase = QCoreApplication::translate("DownloadCenter", "Cancelled");
            center->upsert(job);
        },
        [addons](const QString &id) { addons->install(id.mid(int(qstrlen("addon:")))); });
    center->registerPauseHandler(
        QStringLiteral("addon"),
        [addons, pausing](const QString &id) {
            const QString addonId = id.mid(int(qstrlen("addon:")));
            pausing->insert(addonId);
            addons->cancel(addonId);
        },
        [addons](const QString &id) { addons->install(id.mid(int(qstrlen("addon:")))); });
}

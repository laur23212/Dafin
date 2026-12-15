#include "engine/packages/effects/EffectPackageLoader.h"

#include "engine/addons/PackageSearchPaths.h"
#include "engine/gpu/effects/GpuEffectDefinition.h"
#include "engine/packages/GpuPackageParse.h"

#include <QDir>
#include <QFileInfo>
#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

#include <algorithm>

namespace {

void setError(QString *errorOut, EffectPresetEntry *entry, const QString &message)
{
    entry->gpu.errorMessage = message;
    if (errorOut)
        *errorOut = message;
}

} // namespace

EffectPresetEntry EffectPackageLoader::loadPackage(const QString &packageDir, QString *errorOut)
{
    EffectPresetEntry entry;
    entry.gpu.packageDir = packageDir;
    if (errorOut)
        errorOut->clear();

    const QString jsonPath = QDir(packageDir).filePath(QStringLiteral("effect.json"));
    QString readError;
    const QString jsonText = GpuPackageParse::readTextFile(jsonPath, &readError);
    if (jsonText.isEmpty()) {
        setError(errorOut, &entry, readError.isEmpty() ? QStringLiteral("empty effect.json") : readError);
        return entry;
    }

    QJsonParseError parseError;
    const QJsonDocument doc = QJsonDocument::fromJson(jsonText.toUtf8(), &parseError);
    if (parseError.error != QJsonParseError::NoError || !doc.isObject()) {
        setError(errorOut, &entry, QStringLiteral("invalid JSON: %1").arg(parseError.errorString()));
        return entry;
    }

    const QJsonObject root = doc.object();
    const QString backend = root.value(QStringLiteral("backend")).toString();
    if (backend != QLatin1String("gpu") && backend != QLatin1String("libav")
        && backend != QLatin1String("compositor") && backend != QLatin1String("model3d")
        && backend != QLatin1String("faceswap")) {
        setError(errorOut, &entry,
                 backend.isEmpty() ? QStringLiteral("effect.json missing backend")
                                   : QStringLiteral("unsupported backend '%1'").arg(backend));
        return entry;
    }

    entry.meta.id = root.value(QStringLiteral("id")).toString();
    entry.meta.displayName = root.value(QStringLiteral("displayName")).toString();
    if (entry.meta.displayName.isEmpty())
        entry.meta.displayName = entry.meta.id;
    // "category" is the main one; "categories" lists others the effect also shows under.
    GpuPackageParse::parseCategories(root, QStringLiteral("dreamy"), &entry.meta.category, &entry.meta.categories);
    entry.meta.tags = GpuPackageParse::parseTags(root);
    entry.catalogOrder = root.value(QStringLiteral("order")).toInt(0);
    // Dafin: the image parameter a brush effect paints into (checked against the parameter list
    // once it is parsed, below).
    entry.brushMatteParam = root.value(QStringLiteral("paints")).toString();
    entry.overridesAddon = root.value(QStringLiteral("overridesAddon")).toBool(false);

    // A single name, or a list when a package needs more than one kind of per-frame data.
    const QJsonValue requiresValue = root.value(QStringLiteral("requires"));
    QStringList requirements;
    if (requiresValue.isArray()) {
        for (const QJsonValue &v : requiresValue.toArray())
            requirements.append(v.toString());
    } else if (!requiresValue.toString().isEmpty()) {
        requirements.append(requiresValue.toString());
    }
    for (const QString &requirement : std::as_const(requirements)) {
        if (requirement == QLatin1String("face")) {
            entry.needsFace = true;
        } else if (requirement == QLatin1String("depth") && backend == QLatin1String("gpu")) {
            entry.needsDepth = true;
        } else if (requirement == QLatin1String("mask") && backend == QLatin1String("gpu")) {
            entry.needsMask = true;
        } else {
            setError(errorOut, &entry, QStringLiteral("unsupported requires '%1'").arg(requirement));
            return entry;
        }
    }

    // Dafin: "optional" names data a package uses when the clip has it and does without
    // otherwise (it reads it through the same prelude, testing u_hasDepth). Such a package is
    // not gated like a "requires" one: it goes on adjustment layers, runs in low-spec mode and
    // shows a hover preview. Only depth can be optional for now.
    const QJsonValue optionalValue = root.value(QStringLiteral("optional"));
    QStringList optionals;
    if (optionalValue.isArray()) {
        for (const QJsonValue &v : optionalValue.toArray())
            optionals.append(v.toString());
    } else if (!optionalValue.toString().isEmpty()) {
        optionals.append(optionalValue.toString());
    }
    const bool requiredDepth = entry.needsDepth;
    for (const QString &optional : std::as_const(optionals)) {
        if (optional == QLatin1String("depth") && backend == QLatin1String("gpu")) {
            // Listed under both, "requires" wins: the author said the package needs it.
            entry.depthOptional = !requiredDepth;
            entry.needsDepth = true;
        } else {
            setError(errorOut, &entry, QStringLiteral("unsupported optional '%1'").arg(optional));
            return entry;
        }
    }

    if (entry.meta.id.isEmpty()) {
        setError(errorOut, &entry, QStringLiteral("effect.json missing id"));
        return entry;
    }

    // Optional thumbnail: explicit relative/absolute path, else thumbnail.webp, then thumbnail.png, in the package.
    QString thumbRel = root.value(QStringLiteral("thumbnail")).toString();
    if (!thumbRel.isEmpty()) {
        entry.thumbnailPath = GpuPackageParse::resolvePackageAsset(packageDir, thumbRel);
    } else {
        entry.thumbnailPath =
            GpuPackageParse::resolvePackageAsset(packageDir, QStringLiteral("thumbnail.webp"));
        if (entry.thumbnailPath.isEmpty()) {
            entry.thumbnailPath =
                GpuPackageParse::resolvePackageAsset(packageDir, QStringLiteral("thumbnail.png"));
        }
    }

    QString error;
    if (!GpuPackageParse::checkNextFeatures(root, &error)) {
        setError(errorOut, &entry, error);
        return entry;
    }
    // model3d is not a GPU fragment pipeline, but its parameters still use the same schema
    // (and may include file defaults resolved against the package dir).
    const bool reservedUniforms = backend == QLatin1String("gpu");
    if (!GpuPackageParse::parseParameters(root.value(QStringLiteral("parameters")).toArray(),
                                          &entry.meta.parameters, reservedUniforms, &error,
                                          packageDir)) {
        setError(errorOut, &entry, error);
        return entry;
    }

    if (root.contains(QStringLiteral("fixedParams")))
        GpuPackageParse::parseFixedParams(root.value(QStringLiteral("fixedParams")).toObject(),
                                          &entry.fixedParams);

    if (backend == QLatin1String("model3d")) {
        entry.isModel3d = true;
        entry.meta.compositorOnly = true;
        entry.gpu.packageDir = packageDir;
        return entry;
    }

    // Like model3d: not a fragment pipeline, but the same parameter schema, and the renderer
    // needs packageDir to find the package's own mesh topology.
    if (backend == QLatin1String("faceswap")) {
        entry.isFaceSwap = true;
        entry.meta.compositorOnly = true;
        entry.gpu.packageDir = packageDir;
        return entry;
    }

    if (backend == QLatin1String("gpu")) {
        entry.isGpu = true;
        entry.filterName = QStringLiteral("gpu");
        // Effects have a single source frame.
        if (!GpuPackageParse::loadGpuPipeline(root, packageDir, /*maxSourceIndex=*/0, &entry.gpu,
                                              &error)) {
            setError(errorOut, &entry, error);
            return entry;
        }
        GpuPackageParse::collectRuntimeParams(entry.meta.parameters, &entry.gpu);
        // The mesh comes from the face track, which only "requires": "face" clips get.
        for (const drift::GpuEffectPass &pass : std::as_const(entry.gpu.passes)) {
            if (pass.geometry == drift::GpuEffectPass::Geometry::Face111 && !entry.needsFace) {
                entry.gpu.valid = false;
                setError(errorOut, &entry,
                         QStringLiteral("face111 geometry needs \"requires\": \"face\""));
                return entry;
            }
        }
        entry.gpu.needsDepth = entry.needsDepth;
        entry.gpu.needsMask = entry.needsMask;
        // Dafin: a brush effect paints into one of its own image parameters, so the key has to
        // name one. A typo would leave the brush painting nothing with no sign of why.
        if (!entry.brushMatteParam.isEmpty()) {
            const auto it = std::find_if(entry.meta.parameters.cbegin(), entry.meta.parameters.cend(),
                                         [&](const drift::EffectParamSpec &spec) {
                                             return spec.key == entry.brushMatteParam
                                                    && spec.type == drift::EffectParamType::Image;
                                         });
            if (it == entry.meta.parameters.cend()) {
                entry.gpu.valid = false;
                setError(errorOut, &entry,
                         QStringLiteral("\"paints\": \"%1\" names no image parameter")
                             .arg(entry.brushMatteParam));
                return entry;
            }
        }
        return entry;
    }

    if (backend == QLatin1String("compositor")) {
        entry.meta.compositorOnly = true;
        entry.filterName.clear();
        // No pipeline, but tools that write into the package (thumbnails) still need to find it.
        entry.gpu.packageDir = packageDir;
        return entry;
    }

    // libav
    entry.filterName = root.value(QStringLiteral("filterName")).toString();
    entry.graphTemplate = root.value(QStringLiteral("graphTemplate")).toString();
    if (entry.filterName.isEmpty() && entry.graphTemplate.isEmpty()) {
        setError(errorOut, &entry, QStringLiteral("libav effect needs filterName or graphTemplate"));
        return entry;
    }
    return entry;
}

QList<EffectPresetEntry> EffectPackageLoader::scanDirectories(const QStringList &rootDirs)
{
    QList<EffectPresetEntry> loaded;
    QHash<QString, int> seenIds; // id -> index in loaded

    for (const QString &root : rootDirs) {
        if (root.isEmpty())
            continue;
        QDir dir(root);
        if (!dir.exists())
            continue;

        const QFileInfoList subdirs =
            dir.entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name);
        for (const QFileInfo &info : subdirs) {
            const QString packageDir = info.absoluteFilePath();
            if (!QFileInfo::exists(QDir(packageDir).filePath(QStringLiteral("effect.json"))))
                continue;

            QString error;
            EffectPresetEntry entry = loadPackage(packageDir, &error);
            if (!error.isEmpty() || entry.meta.id.isEmpty()) {
                qWarning("EffectPackageLoader: skip %s: %s", qPrintable(packageDir),
                         qPrintable(error.isEmpty() ? QStringLiteral("invalid package") : error));
                continue;
            }
            // Installed addons supersede the bundled <appDir> copy — expected, so silent. Dafin:
            // except where the bundled one is marked as Dafin's own version of the effect.
            const auto seen = seenIds.constFind(entry.meta.id);
            if (seen != seenIds.constEnd()) {
                if (entry.overridesAddon && !loaded.at(seen.value()).overridesAddon)
                    loaded[seen.value()] = entry;
                continue;
            }
            seenIds.insert(entry.meta.id, int(loaded.size()));
            loaded.append(entry);
        }
    }

    std::sort(loaded.begin(), loaded.end(), [](const EffectPresetEntry &a, const EffectPresetEntry &b) {
        if (a.catalogOrder != b.catalogOrder)
            return a.catalogOrder < b.catalogOrder;
        return a.meta.id < b.meta.id;
    });
    return loaded;
}

QStringList EffectPackageLoader::defaultSearchPaths()
{
    return PackageSearchPaths::defaultSearchPaths(QStringLiteral("DRIFT_EFFECTS_DIR"),
                                                  QStringLiteral("effects"),
                                                  QStringLiteral("effects"));
}

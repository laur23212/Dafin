#pragma once

#include "engine/gpu/effects/GpuEffectDefinition.h"
#include "core/effects/EffectPreset.h"
#include "core/project/Transition.h"

#include <QList>
#include <QMap>
#include <QPair>
#include <QString>
#include <QStringList>
#include <QVariant>

// A transition package: transition.json + fragment shaders, mirroring the effect packages.
// Unlike effects, transitions are always GPU (with a built-in CPU crossfade fallback).
struct TransitionPresetEntry
{
    drift::EffectPresetMeta meta;        // id, displayName, category, parameters[]
    drift::GpuEffectDefinition gpu;
    QMap<QString, QVariant> fixedParams; // always applied, not exposed as sliders
    QString audioCurve;                  // "crossfade" (default) | "dip" | "hold"
    QString previewStripPath;            // absolute path to the horizontal sprite-sheet (optional)
    int previewFrames = 0;               // number of cells in the strip
    int catalogOrder = 0;
    // Dafin: "overridesAddon": true in transition.json. This package replaces any of the same id
    // without the mark, whichever root it is in: a transition Dafin has changed, which the upstream
    // add-on's copy would otherwise supersede. Same rule as EffectPresetEntry::overridesAddon.
    bool overridesAddon = false;
};

const QList<TransitionPresetEntry> &transitionCatalog();
const TransitionPresetEntry *transitionDefForId(const QString &id);

// Merge fixed + default + instance parameters for one transition.
QMap<QString, QVariant> resolvedTransitionParameters(const drift::Transition &transition,
                                                     const TransitionPresetEntry &def);

// All loaded transition ids, in catalog order.
QStringList transitionPresetIds();

// Browser categories in display order (stable id + user-facing label).
QList<QPair<QString, QString>> transitionCategories();

void reloadTransitionCatalog(const QStringList &packageRoots = {});

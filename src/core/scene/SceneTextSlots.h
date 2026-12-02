#pragma once

// Dafin: the editable text of a Scene Title (docs/scene-titles.md), for the inspector and for editing
// the words in place on the preview. A "slot" is one piece of text the user can change:
//
//   - a text actor bound to a text param ("{title}"): editing writes the param;
//   - a text actor with fixed words ("WINDOWS"): the first edit turns it into a param of the clip's own
//     copy of the scene ("text_<actorId>"), so the scene file's design stays untouched and the value
//     saves, undoes and resets like any other param;
//   - one key of a Smart Keycaps block: editing replaces that key's token in the shortcut text
//     ("Ctrl+Shift+S", the 2nd key edits "Shift"), so the generator lays the keys out again.
//
// No Skia and no pixels here: where each slot is drawn comes from the painter (sceneTextCarets).

#include "core/scene/SceneTitle.h"

#include <QJsonObject>
#include <QList>
#include <QPair>
#include <QString>
#include <QStringList>
#include <QVector>

#include <optional>

namespace drift::scene {

struct TextSlot
{
    QString id;      // stable while editing: "t:<actorId>" (a text actor) or "k:<blockId>:<n>" (a key)
    QString kind;    // "param", "literal" or "key"
    QString label;   // for the inspector
    QString value;   // what the field edits: the param's text, the fixed words, or the key's token
    QString paramId; // the param written; empty for fixed words until their first edit
    QString actorId; // the text actor drawn (a key: the key's group)
    QStringList drawn; // every actor that draws this slot (a key: group, legend texts)
    // A key: where its token sits in the whole shortcut text, and that text.
    int tokenStart = -1, tokenEnd = -1;
    QString shortcut;
    // The drawn words are exactly `value`, so a caret index in one is the same in the other.
    bool direct = false;
};

// Every editable text of a loaded scene, in draw order. `scene.raw` is the document it was loaded from.
QList<TextSlot> textSlots(const Scene &scene);

// The slot with this id, if the scene has it.
std::optional<TextSlot> findTextSlot(const Scene &scene, const QString &slotId);

// Where each key's token is in a shortcut text, in the order Smart Keycaps draws the keys (OR
// alternatives, THEN steps, "+" keys). [start, end) in UTF-16 units, surrounding spaces excluded.
// Empty when the text does not parse (an empty key, for instance).
QList<QPair<int, int>> shortcutTokenSpans(const QString &shortcut);

// The caret index nearest to `x`. `bounds` holds the x of every caret position 0…text.size() (the
// left edge of each UTF-16 unit, then the end), increasing; a position inside a surrogate pair is
// never returned. -1 when bounds does not match the text.
int caretIndexAt(const QVector<double> &bounds, const QString &text, double x);

// Caret positions spread evenly over [left, right], one step per code point: the fallback when the
// painter cannot measure (no Skia).
QVector<double> evenBounds(double left, double right, const QString &text);

// The word around `pos` ([start, end) in UTF-16 units), for a double-click inside the edit.
QPair<int, int> wordAt(const QString &text, int pos);

struct TextSlotEdit
{
    QJsonObject doc;    // the clip's scene document (changed when fixed words became a param)
    QJsonObject params; // the clip's param values
};

// The clip's document and params with `text` written into the slot. Checked by loading the result:
// nullopt with the loader's message when the scene would not load (a key the dictionary does not
// know, for instance), and the clip keeps what it had.
std::optional<TextSlotEdit> applyTextSlot(const QJsonObject &doc, const QJsonObject &params, const QString &slotId,
                                          const QString &text, QString *error = nullptr);

} // namespace drift::scene

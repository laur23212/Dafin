#include "core/scene/SceneTextSlots.h"

#include "core/scene/SceneKeycaps.h"

#include <QJsonArray>
#include <QRegularExpression>
#include <QSet>

#include <cmath>
#include <functional>

namespace drift::scene {
namespace {

// "{name}" or "{name:spec}", as formatText reads a slot.
const QRegularExpression &slotRe()
{
    static const QRegularExpression re(QStringLiteral(R"(\{([A-Za-z_][A-Za-z0-9_]*)(?::([^{}]*))?\})"));
    return re;
}

// The param a template is exactly, "{name}" (no format spec), else empty.
QString wholeParam(const QString &tmpl)
{
    static const QRegularExpression re(QStringLiteral(R"(^\{([A-Za-z_][A-Za-z0-9_]*)\}$)"));
    const QRegularExpressionMatch m = re.match(tmpl);
    return m.hasMatch() ? m.captured(1) : QString();
}

// The names a template reads, in order ("{{" and "}}" are literal braces, not fields).
QStringList referencedNames(const QString &tmpl)
{
    QStringList names;
    int i = 0;
    while (i < tmpl.size()) {
        if (QStringView(tmpl).mid(i).startsWith(QLatin1String("{{"))
            || QStringView(tmpl).mid(i).startsWith(QLatin1String("}}"))) {
            i += 2;
            continue;
        }
        const QRegularExpressionMatch m = slotRe().match(tmpl, i, QRegularExpression::NormalMatch,
                                                         QRegularExpression::AnchorAtOffsetMatchOption);
        if (m.hasMatch()) {
            names << m.captured(1);
            i = int(m.capturedEnd());
            continue;
        }
        ++i;
    }
    return names;
}

// The actor object with this id anywhere in the document (groups' "children" included). Actors made
// by a "repeat" have formatted ids and are not found, on purpose: their words come from params.
const QJsonObject *findRaw(const QJsonArray &actors, const QString &id, QJsonObject *store)
{
    for (const QJsonValue &v : actors) {
        const QJsonObject a = v.toObject();
        if (a.value(QStringLiteral("type")).toString() == QLatin1String("repeat"))
            continue;
        if (a.value(QStringLiteral("id")).toString() == id) {
            *store = a;
            return store;
        }
        if (a.contains(QStringLiteral("children")))
            if (const QJsonObject *found = findRaw(a.value(QStringLiteral("children")).toArray(), id, store))
                return found;
    }
    return nullptr;
}

std::optional<QJsonObject> rawActor(const QJsonObject &doc, const QString &id)
{
    QJsonObject store;
    if (findRaw(doc.value(QStringLiteral("actors")).toArray(), id, &store))
        return store;
    return std::nullopt;
}

// Rewrites the actor with this id in place; false when it is not there.
bool rewriteActor(QJsonArray &actors, const QString &id, const std::function<void(QJsonObject &)> &fn)
{
    for (qsizetype i = 0; i < actors.size(); ++i) {
        QJsonObject a = actors.at(i).toObject();
        if (a.value(QStringLiteral("type")).toString() == QLatin1String("repeat"))
            continue;
        if (a.value(QStringLiteral("id")).toString() == id) {
            fn(a);
            actors.replace(i, a);
            return true;
        }
        if (a.contains(QStringLiteral("children"))) {
            QJsonArray kids = a.value(QStringLiteral("children")).toArray();
            if (rewriteActor(kids, id, fn)) {
                a.insert(QStringLiteral("children"), kids);
                actors.replace(i, a);
                return true;
            }
        }
    }
    return false;
}

// "keysWindowsLabel" -> "Keys windows label", for a label the scene does not give.
QString humanize(const QString &name)
{
    QString out;
    for (int i = 0; i < name.size(); ++i) {
        const QChar c = name.at(i);
        if (c == QLatin1Char('_') || c == QLatin1Char('-')) {
            out += QLatin1Char(' ');
            continue;
        }
        if (c.isUpper() && i > 0 && name.at(i - 1).isLower())
            out += QLatin1Char(' ');
        out += out.isEmpty() ? c.toUpper() : c.toLower();
    }
    return out.simplified();
}

const ParamSpec *paramSpec(const Scene &scene, const QString &id)
{
    for (const ParamSpec &p : scene.params)
        if (p.id == id)
            return &p;
    return nullptr;
}

bool isTextParam(const Scene &scene, const QString &id)
{
    const ParamSpec *p = paramSpec(scene, id);
    return p && p->type == QLatin1String("text");
}

// A param id for fixed words of `actorId`, not taken by the scene yet.
QString promotedParamId(const QJsonObject &doc, const QString &actorId)
{
    QString base = QStringLiteral("text_");
    for (const QChar c : actorId)
        base += (c.isLetterOrNumber() && c.unicode() < 128) ? c : QLatin1Char('_');
    QSet<QString> taken;
    for (const QJsonValue &p : doc.value(QStringLiteral("params")).toArray())
        taken.insert(p.toObject().value(QStringLiteral("id")).toString());
    QString id = base;
    for (int n = 2; taken.contains(id); ++n)
        id = base + QLatin1Char('_') + QString::number(n);
    return id;
}

// Turns a fixed text of an actor ("text", or "shortcut", or "label.text" of a keycaps block) into a
// text param of the document: the actor then reads "{id}" and the param's default is the old words.
std::optional<QJsonObject> promote(const QJsonObject &doc, const QString &actorId, const QString &field,
                                   const QString &label, const QString &current, QString *paramIdOut)
{
    const QString pid = promotedParamId(doc, actorId);
    QJsonArray actors = doc.value(QStringLiteral("actors")).toArray();
    const bool found = rewriteActor(actors, actorId, [&](QJsonObject &a) {
        if (field == QLatin1String("label.text")) {
            QJsonObject l = a.value(QStringLiteral("label")).toObject();
            l.insert(QStringLiteral("text"), QStringLiteral("{%1}").arg(pid));
            a.insert(QStringLiteral("label"), l);
        } else {
            a.insert(field, QStringLiteral("{%1}").arg(pid));
        }
    });
    if (!found)
        return std::nullopt;
    QJsonObject out = doc;
    out.insert(QStringLiteral("actors"), actors);
    QJsonArray params = doc.value(QStringLiteral("params")).toArray();
    params.append(QJsonObject{{QStringLiteral("id"), pid},
                              {QStringLiteral("type"), QStringLiteral("text")},
                              {QStringLiteral("label"), label},
                              {QStringLiteral("default"), current}});
    out.insert(QStringLiteral("params"), params);
    *paramIdOut = pid;
    return out;
}

} // namespace

QList<QPair<int, int>> shortcutTokenSpans(const QString &shortcut)
{
    // keycaps::parseShortcut's grammar, keeping positions: split on " OR ", then " THEN ", then "+".
    static const QRegularExpression orRe(QStringLiteral(R"(\s+OR\s+)"), QRegularExpression::CaseInsensitiveOption
                                                                            | QRegularExpression::UseUnicodePropertiesOption);
    static const QRegularExpression thenRe(QStringLiteral(R"(\s+THEN\s+)"), QRegularExpression::CaseInsensitiveOption
                                                                                | QRegularExpression::UseUnicodePropertiesOption);
    QList<QPair<int, int>> spans;
    if (!keycaps::parseShortcut(shortcut))
        return spans;
    // The parser trims the whole text first.
    int lo = 0, hi = int(shortcut.size());
    while (lo < hi && shortcut.at(lo).isSpace())
        ++lo;
    while (hi > lo && shortcut.at(hi - 1).isSpace())
        --hi;
    const auto pieces = [](const QString &s, int from, int to, const QRegularExpression &re) {
        QList<QPair<int, int>> out;
        int at = from;
        QRegularExpressionMatchIterator it = re.globalMatch(s.left(to), from);
        while (it.hasNext()) {
            const QRegularExpressionMatch m = it.next();
            out << qMakePair(at, int(m.capturedStart()));
            at = int(m.capturedEnd());
        }
        out << qMakePair(at, to);
        return out;
    };
    for (const auto &alt : pieces(shortcut, lo, hi, orRe)) {
        for (const auto &chord : pieces(shortcut, alt.first, alt.second, thenRe)) {
            int start = chord.first;
            for (int i = chord.first; i <= chord.second; ++i) {
                if (i < chord.second && shortcut.at(i) != QLatin1Char('+'))
                    continue;
                int s = start, e = i;
                while (s < e && shortcut.at(s).isSpace())
                    ++s;
                while (e > s && shortcut.at(e - 1).isSpace())
                    --e;
                spans << qMakePair(s, e);
                start = i + 1;
            }
        }
    }
    return spans;
}

int caretIndexAt(const QVector<double> &bounds, const QString &text, double x)
{
    if (bounds.size() != text.size() + 1)
        return -1;
    int best = 0;
    double bestDistance = std::abs(bounds.at(0) - x);
    for (int i = 1; i < bounds.size(); ++i) {
        if (i < text.size() && text.at(i).isLowSurrogate() && text.at(i - 1).isHighSurrogate())
            continue; // inside a pair
        const double d = std::abs(bounds.at(i) - x);
        if (d < bestDistance) {
            best = i;
            bestDistance = d;
        }
    }
    return best;
}

QVector<double> evenBounds(double left, double right, const QString &text)
{
    int points = 0;
    for (int i = 0; i < text.size(); ++i)
        if (!(text.at(i).isLowSurrogate() && i > 0 && text.at(i - 1).isHighSurrogate()))
            ++points;
    QVector<double> bounds;
    bounds.reserve(text.size() + 1);
    const double step = points > 0 ? (right - left) / points : 0.0;
    int n = 0;
    for (int i = 0; i < text.size(); ++i) {
        const bool low = text.at(i).isLowSurrogate() && i > 0 && text.at(i - 1).isHighSurrogate();
        if (!low && i > 0)
            ++n;
        bounds << left + step * n;
    }
    bounds << right;
    return bounds;
}

QPair<int, int> wordAt(const QString &text, int pos)
{
    pos = qBound(0, pos, int(text.size()));
    const auto isWord = [&](int i) { return i >= 0 && i < text.size() && (text.at(i).isLetterOrNumber() || text.at(i) == QLatin1Char('_')); };
    int s = pos, e = pos;
    if (!isWord(pos) && isWord(pos - 1))
        --s, e = pos;
    while (s > 0 && isWord(s - 1))
        --s;
    while (isWord(e))
        ++e;
    if (s == e && pos < text.size())
        e = pos + 1; // on a space or a sign: that one character
    return qMakePair(s, e);
}

QList<TextSlot> textSlots(const Scene &scene)
{
    QList<TextSlot> fields;
    QSet<QString> keyActors;
    if (scene.keycaps)
        for (const KeycapsPlan::Block &b : scene.keycaps->blocks)
            for (const auto &alt : b.alts)
                for (const KeycapsPlan::Chord &c : alt)
                    for (const KeycapsPlan::KeyRef &k : c.keys)
                        keyActors << k.gid << k.plate << k.shine << k.text << k.text2;

    for (const Actor &a : scene.actors) {
        // A keycaps block: one slot per key, in the order the generator laid them.
        if (scene.keycaps && !a.keycapsBlock.isEmpty() && a.type == QLatin1String("group")) {
            for (const KeycapsPlan::Block &b : scene.keycaps->blocks) {
                if (b.id != a.keycapsBlock)
                    continue;
                const QString shortcut = b.a.value(QStringLiteral("shortcut")).toString();
                const QList<QPair<int, int>> spans = shortcutTokenSpans(shortcut);
                int n = 0;
                for (const auto &alt : b.alts)
                    for (const KeycapsPlan::Chord &c : alt)
                        for (const KeycapsPlan::KeyRef &k : c.keys) {
                            const int index = n++;
                            if (k.gid != a.id || index >= spans.size())
                                continue;
                            TextSlot s;
                            s.id = QStringLiteral("k:%1:%2").arg(b.id).arg(index);
                            s.kind = QStringLiteral("key");
                            s.actorId = k.gid;
                            s.drawn = QStringList{k.gid, k.text};
                            if (!k.text2.isEmpty())
                                s.drawn << k.text2;
                            s.tokenStart = spans.at(index).first;
                            s.tokenEnd = spans.at(index).second;
                            s.shortcut = shortcut;
                            s.value = shortcut.mid(s.tokenStart, s.tokenEnd - s.tokenStart);
                            s.label = QStringLiteral("Key %1").arg(index + 1);
                            if (const std::optional<QJsonObject> raw = rawActor(scene.raw, b.id))
                                s.paramId = wholeParam(raw->value(QStringLiteral("shortcut")).toString());
                            s.direct = false; // the key prints a legend ("⌘", "Ctrl"), not the token
                            fields << s;
                        }
            }
            continue;
        }
        if (a.type != QLatin1String("text") || a.hidden || a.text.isEmpty() || a.hasCounter
            || keyActors.contains(a.id))
            continue;
        TextSlot s;
        s.id = QStringLiteral("t:") + a.id;
        s.actorId = a.id;
        s.drawn = QStringList{a.id};
        s.label = humanize(a.role.isEmpty() ? a.id : a.role);
        if (!a.keycapsBlock.isEmpty()) {
            // A keycaps block's own label ("WINDOWS" over the keys), from the generator's label.text.
            // Its "+" signs and OR / THEN words are the generator's, not text to edit.
            bool isLabel = false;
            if (scene.keycaps)
                for (const KeycapsPlan::Block &b : scene.keycaps->blocks)
                    isLabel = isLabel || (b.id == a.keycapsBlock && b.label == a.id);
            if (!isLabel)
                continue;
            const std::optional<QJsonObject> raw = rawActor(scene.raw, a.keycapsBlock);
            if (!raw)
                continue;
            const QString tmpl = raw->value(QStringLiteral("label")).toObject().value(QStringLiteral("text")).toString();
            const QString pid = wholeParam(tmpl);
            if (!pid.isEmpty() && isTextParam(scene, pid)) {
                s.kind = QStringLiteral("param");
                s.paramId = pid;
                s.value = scene.values.value(pid).toString();
                s.direct = true;
            } else if (referencedNames(tmpl).isEmpty()) {
                s.kind = QStringLiteral("literal");
                s.value = a.text;
                s.direct = true;
            } else {
                continue;
            }
            fields << s;
            continue;
        }
        const std::optional<QJsonObject> raw = rawActor(scene.raw, a.id);
        if (!raw)
            continue; // made by a repeat: its words are a param, edited in the inspector
        const QString tmpl = raw->value(QStringLiteral("text")).toString();
        const QString whole = wholeParam(tmpl);
        if (!whole.isEmpty() && isTextParam(scene, whole)) {
            s.kind = QStringLiteral("param");
            s.paramId = whole;
            s.value = scene.values.value(whole).toString();
            s.direct = s.value == a.text;
            if (const ParamSpec *p = paramSpec(scene, whole))
                s.label = p->label;
        } else {
            const QStringList names = referencedNames(tmpl);
            if (names.isEmpty()) {
                s.kind = QStringLiteral("literal");
                s.value = a.text;
                s.direct = true;
            } else {
                // "Step {n} of {total}": the first text param it shows, edited whole.
                QString pid;
                for (const QString &n : names)
                    if (isTextParam(scene, n)) {
                        pid = n;
                        break;
                    }
                if (pid.isEmpty())
                    continue;
                s.kind = QStringLiteral("param");
                s.paramId = pid;
                s.value = scene.values.value(pid).toString();
                if (const ParamSpec *p = paramSpec(scene, pid))
                    s.label = p->label;
            }
        }
        fields << s;
    }
    return fields;
}

std::optional<TextSlot> findTextSlot(const Scene &scene, const QString &slotId)
{
    for (const TextSlot &s : textSlots(scene))
        if (s.id == slotId)
            return s;
    return std::nullopt;
}

std::optional<TextSlotEdit> applyTextSlot(const QJsonObject &doc, const QJsonObject &params, const QString &slotId,
                                          const QString &text, QString *error)
{
    const auto failWith = [error](const QString &message) -> std::optional<TextSlotEdit> {
        if (error)
            *error = message;
        return std::nullopt;
    };
    QString loadError;
    const std::optional<Scene> scene = loadScene(doc, params, &loadError);
    if (!scene)
        return failWith(loadError);
    const std::optional<TextSlot> slot = findTextSlot(*scene, slotId);
    if (!slot)
        return failWith(QStringLiteral("no text '%1' in this scene").arg(slotId));

    TextSlotEdit edit{doc, params};
    if (slot->kind == QLatin1String("key")) {
        const QString whole = slot->shortcut.left(slot->tokenStart) + text + slot->shortcut.mid(slot->tokenEnd);
        if (slot->paramId.isEmpty()) {
            const QString blockId = slotId.section(QLatin1Char(':'), 1, 1);
            QString pid;
            const std::optional<QJsonObject> d = promote(doc, blockId, QStringLiteral("shortcut"),
                                                         QStringLiteral("Shortcut"), slot->shortcut, &pid);
            if (!d)
                return failWith(QStringLiteral("cannot find the keys '%1'").arg(blockId));
            edit.doc = *d;
            edit.params.insert(pid, whole);
        } else {
            edit.params.insert(slot->paramId, whole);
        }
    } else if (slot->kind == QLatin1String("param")) {
        edit.params.insert(slot->paramId, text);
    } else {
        const Actor *a = scene->actor(slot->actorId);
        const bool blockLabel = a && !a->keycapsBlock.isEmpty();
        QString pid;
        const std::optional<QJsonObject> d =
            promote(doc, blockLabel ? a->keycapsBlock : slot->actorId,
                    blockLabel ? QStringLiteral("label.text") : QStringLiteral("text"), slot->label, slot->value, &pid);
        if (!d)
            return failWith(QStringLiteral("cannot find the text '%1'").arg(slot->actorId));
        edit.doc = *d;
        edit.params.insert(pid, text);
    }
    if (!loadScene(edit.doc, edit.params, &loadError))
        return failWith(loadError);
    return edit;
}

} // namespace drift::scene

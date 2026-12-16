.pragma library

// Dafin: what the header search box says about the AI conversation while it is closed: one line
// with what the AI is doing, asking or answered. Plain functions of their arguments (no Qt) so
// tests/qml/chatbrief can run them.

var MIN_CHARS = 24   // a first sentence shorter than this ("Done.") brings the next one along
var MAX_CHARS = 200  // the box elides what does not fit; this only bounds the work

// Markdown to one line of plain text. Code blocks go; the words of links, lists, headings and
// emphasis stay. Underscores and asterisks inside a word (clip_01.mp4) are not emphasis.
function plain(text) {
    return String(text || "")
        .replace(/```[\s\S]*?(```|$)/g, " ")
        .replace(/!?\[([^\]]*)\]\([^)]*\)/g, "$1")
        .replace(/`([^`]*)`/g, "$1")
        .replace(/^[ \t]*(#{1,6}|>|[-*+]|\d+[.)])[ \t]+/gm, "")
        .replace(/\*\*([^*]+)\*\*/g, "$1")
        .replace(/__([^_]+)__/g, "$1")
        .replace(/(^|[\s(])[*_]([^*_\n]+)[*_](?=$|[\s).,;:!?])/gm, "$1$2")
        .replace(/\s+/g, " ")
        .trim()
}

// The opening sentence or two. A full stop inside a number or a file name does not end one.
function opening(text) {
    const line = plain(text)
    const end = /[.!?…]+["'”’)]*(?=\s|$)/g
    let match
    while ((match = end.exec(line)) !== null) {
        const stop = match.index + match[0].length
        if (stop >= MIN_CHARS)
            return line.slice(0, Math.min(stop, MAX_CHARS))
    }
    return line.slice(0, MAX_CHARS)
}

// {state, text}. state: "" (nothing to show) | "question" | "working" | "error" | "reply" | "done".
// Only what came after the user's last message counts, so an old answer never stands in for the
// reply to a newer question. "working" carries the AI's own note when there is one ("Starting the
// local AI…"); "done" is a request that ended with edits and no words.
function brief(messages, busy, question) {
    if (question)
        return { state: "question", text: plain(question).slice(0, MAX_CHARS) }
    const list = messages || []
    let steps = false
    for (let i = list.length - 1; i >= 0; --i) {
        const m = list[i]
        if (m.kind === "user")
            break
        if (m.kind === "step")
            steps = true
        if (busy) {
            // A note is only current while it is the latest thing that happened.
            if (i === list.length - 1 && m.kind === "info")
                return { state: "working", text: opening(m.text) }
            continue
        }
        if (m.kind === "error")
            return { state: "error", text: opening(m.text) }
        if (m.kind === "assistant" || m.kind === "info") {
            const text = opening(m.text)
            if (text.length > 0)
                return { state: "reply", text: text }
        }
    }
    if (busy)
        return { state: "working", text: "" }
    return { state: steps ? "done" : "", text: "" }
}

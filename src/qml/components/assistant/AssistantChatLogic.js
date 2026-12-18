.pragma library

// Dafin: the chat window's pure helpers (no Qt objects), tested in tests/qml/assistantchat.

// The sidebar's rows: the saved chats (newest first, as Assistant.chats gives them) with a
// {header} row before each group: "Today", "Yesterday", "Previous 7 days", "Earlier".
// `labels` overrides the header texts (translations), `now` is a Date.
function groupChats(chats, now, labels) {
    const names = labels || {
        today: "Today",
        yesterday: "Yesterday",
        week: "Previous 7 days",
        earlier: "Earlier"
    }
    const startOfToday = new Date(now.getFullYear(), now.getMonth(), now.getDate()).getTime()
    const day = 24 * 60 * 60 * 1000
    const rows = []
    let lastGroup = ""
    for (let i = 0; i < (chats || []).length; ++i) {
        const chat = chats[i]
        const t = Date.parse(chat.updated || "")
        let group = "earlier"
        if (!isNaN(t)) {
            if (t >= startOfToday)
                group = "today"
            else if (t >= startOfToday - day)
                group = "yesterday"
            else if (t >= startOfToday - 7 * day)
                group = "week"
        }
        if (group !== lastGroup) {
            rows.push({ header: names[group] })
            lastGroup = group
        }
        rows.push(chat)
    }
    return rows
}

// Who the window can show: Dafin's own AI first (always: without a service set up it offers the
// setup), then each connected outside assistant. `agents` is EditorState.mcp.agents.
// [{id, label, kind: "dafin" | "outside", detail}]
function agentOptions(assistantReady, assistantModel, agents, dafinLabel) {
    const options = [{
        id: "dafin",
        label: dafinLabel || "Dafin AI",
        kind: "dafin",
        detail: assistantReady ? (assistantModel || "") : ""
    }]
    for (let i = 0; i < (agents || []).length; ++i) {
        const a = agents[i]
        options.push({ id: a.id, label: a.label, kind: "outside", detail: a.version || "" })
    }
    return options
}

// The header button shows when there is someone to talk to or watch: Dafin's AI set up, or an
// outside assistant connected.
function chatButtonVisible(assistantReady, agents) {
    return assistantReady === true || (agents || []).length > 0
}

// Keeps the chosen assistant if it is still there, else falls back to Dafin's own AI.
function pickAgent(options, wanted) {
    for (let i = 0; i < options.length; ++i) {
        if (options[i].id === wanted)
            return wanted
    }
    return "dafin"
}

// The composer: Enter sends, Shift+Enter starts a new line.
function enterSends(modifiers, shiftModifier) {
    return (modifiers & shiftModifier) === 0
}

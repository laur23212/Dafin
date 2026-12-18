import QtQuick
import QtTest
import "../../../src/qml/components/assistant/AssistantChatLogic.js" as Logic

// The AI chat window's helpers: the sidebar's day groups, who can be chosen at the top, when the
// header button shows, and Enter versus Shift+Enter in the box.
TestCase {
    name: "AssistantChat"

    function chat(id, updated) { return { id: id, title: id, updated: updated } }

    function test_groupsByDay() {
        const now = new Date(2026, 11, 18, 15, 0)
        const today = new Date(2026, 11, 18, 9, 0).toISOString()
        const yesterday = new Date(2026, 11, 17, 22, 0).toISOString()
        const lastWeek = new Date(2026, 11, 14, 12, 0).toISOString()
        const old = new Date(2026, 9, 1, 12, 0).toISOString()
        const rows = Logic.groupChats([chat("a", today), chat("b", today), chat("c", yesterday),
                                       chat("d", lastWeek), chat("e", old), chat("f", "")], now)
        compare(rows.map(r => r.header !== undefined ? "#" + r.header : r.id).join(","),
                "#Today,a,b,#Yesterday,c,#Previous 7 days,d,#Earlier,e,f")
    }

    function test_groupLabelsCanBeTranslated() {
        const rows = Logic.groupChats([chat("a", new Date().toISOString())], new Date(),
                                      { today: "Azi", yesterday: "Ieri", week: "Săpt.", earlier: "Mai demult" })
        compare(rows[0].header, "Azi")
    }

    function test_noChatsNoRows() {
        compare(Logic.groupChats([], new Date()).length, 0)
        compare(Logic.groupChats(undefined, new Date()).length, 0)
    }

    function test_agentOptions() {
        const agents = [{ id: "mcp:claude-code", label: "Claude Code", version: "2.1" },
                        { id: "mcp:codex", label: "Codex" }]
        const options = Logic.agentOptions(true, "qwen3", agents, "Dafin AI")
        compare(options.length, 3)
        compare(options[0].id, "dafin")
        compare(options[0].detail, "qwen3")
        compare(options[1].kind, "outside")
        compare(options[1].detail, "2.1")
        compare(options[2].detail, "")
        compare(Logic.agentOptions(false, "qwen3", [], "")[0].detail, "")
    }

    function test_pickAgentFallsBackToDafin() {
        const options = Logic.agentOptions(true, "", [{ id: "mcp:cursor", label: "Cursor" }])
        compare(Logic.pickAgent(options, "mcp:cursor"), "mcp:cursor")
        compare(Logic.pickAgent(options, "mcp:gone"), "dafin")
    }

    function test_buttonShowsOnlyWithSomeoneToTalkTo() {
        verify(!Logic.chatButtonVisible(false, []))
        verify(!Logic.chatButtonVisible(false, undefined))
        verify(Logic.chatButtonVisible(true, []))
        verify(Logic.chatButtonVisible(false, [{ id: "mcp:codex" }]))
    }

    function test_enterSendsShiftEnterBreaksLine() {
        verify(Logic.enterSends(Qt.NoModifier, Qt.ShiftModifier))
        verify(Logic.enterSends(Qt.ControlModifier, Qt.ShiftModifier))
        verify(!Logic.enterSends(Qt.ShiftModifier, Qt.ShiftModifier))
    }
}

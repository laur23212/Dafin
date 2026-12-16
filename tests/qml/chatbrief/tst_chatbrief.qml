import QtQuick
import QtTest
import "../../../src/qml/components/shell/ChatBrief.js" as ChatBrief

// The search box shows one line of the AI conversation while it is closed. It must never show an
// old answer for a new question, or Markdown, and a file name must not end the sentence.
TestCase {
    name: "ChatBrief"

    function user(text) { return { kind: "user", text: text } }
    function reply(text) { return { kind: "assistant", text: text } }

    function test_nothingToShow() {
        compare(ChatBrief.brief([], false, "").state, "")
        compare(ChatBrief.brief(undefined, false, "").state, "")
    }

    function test_replyShowsItsOpening() {
        const b = ChatBrief.brief([user("cut the silences"),
                                   reply("Done. I cut **3 silences** from `clip_01.mp4` at 1.5 s. Undo with Ctrl+Z.")],
                                  false, "")
        compare(b.state, "reply")
        compare(b.text, "Done. I cut 3 silences from clip_01.mp4 at 1.5 s.")
    }

    function test_oldAnswerIsNotShownForANewQuestion() {
        const list = [user("one"), reply("The first answer is here already."), user("two")]
        compare(ChatBrief.brief(list, true, "").state, "working")
        compare(ChatBrief.brief(list, true, "").text, "")
        compare(ChatBrief.brief(list, false, "").state, "")
    }

    function test_workingShowsOnlyACurrentNote() {
        const note = { kind: "info", text: "Starting the local AI…" }
        compare(ChatBrief.brief([user("hi"), note], true, "").text, "Starting the local AI…")
        compare(ChatBrief.brief([user("hi"), note, { kind: "step", text: "split_clip" }], true, "").text, "")
    }

    function test_editsWithoutWordsAreDone() {
        compare(ChatBrief.brief([user("split it"), { kind: "step", text: "split_clip" }], false, "").state, "done")
    }

    function test_errorAndQuestion() {
        const b = ChatBrief.brief([user("hi"), { kind: "error", text: "The AI did not answer." }], false, "")
        compare(b.state, "error")
        compare(b.text, "The AI did not answer.")
        // A question waits for the user, whatever else is going on.
        compare(ChatBrief.brief([user("hi")], true, "Which **clip**?").state, "question")
        compare(ChatBrief.brief([user("hi")], true, "Which **clip**?").text, "Which clip?")
    }

    function test_longTextIsBounded() {
        verify(ChatBrief.opening("word ".repeat(500)).length <= ChatBrief.MAX_CHARS)
    }
}

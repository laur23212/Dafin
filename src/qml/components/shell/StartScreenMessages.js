.pragma library

// Dafin: the one-line messages the start screen shows under the "Dafin" title, in the spirit of
// Minecraft's title-screen splashes. A message is picked at random when the start screen opens, and
// the shuffle button next to it picks another. The wording is the author's (Dafin_Mesages.docx),
// English only on purpose, like Minecraft's: a joke rarely survives translation.
//
// Three of the document's lines were instructions, not messages, and are logic here instead:
//   - "Works on my machine!" joins the random pool only while low-spec mode is on (`lowSpecOnly`);
//   - "Check for updates" is shown when an update is available (the text lives in
//     StartScreenTitle.qml, so it is translated like every other label);
//   - "Merry Christmas!" / "Christ is born!" open the start screen on 25, 26 and 27 December
//     (`christmasGreeting`), and are not in the pool the rest of the year.
//
// Plain functions of their arguments (no Qt, no globals but the lists) so tests/qml can run them.

var general = [
    "Harness the power of open source",
    "With inspiration from God and Claude you can do amazing things",
    "Free and open source",
    "Forked from Drift",
    "Please don’t use it to create AI slop",
    "Open source restores faith in humanity",
    "Creativity should be stopped by a paywall.",
    "Creativity should be hindered by a paywall.",
    "Made for creators, not shareholders.",
    "Open source. Open possibilities",
    "Freedom is a feature",
    "Creativity belongs to everyone",
    "The source code is yours to explore",
    "Great software doesn't need to be proprietary",
    "Powered by curiosity and open source",
    "The best things are built together (you can try MCP editing)",
    "Open source is a love language",
    "Your imagination doesn't need a subscription",
    "Built to empower, not to exploit",
    "May the source be with you",
    "Free doesn't have to mean mediocre",
    "Glory to God for all things!",
    "Soli Deo Gloria!",
    "God inspires. Humans imagine it. AI builds it.",
    "Faith, patience and a few thousand lines of code.",
    "Create something worthy of your talents.",
    "Even Rome wasn't rendered in a day",
    "Make something that brings light into the world",
    "May your work be a blessing to others",
    "Change the world for the better",
    "Inspiration is a gift. Craftsmanship is a responsibility (Please don’t create AI slop)",
    "Make art, not AI slop",
    "Claude, please fix this.",
    "Claude was here",
    "Somewhere, Claude is debugging something",
    "Powered by humans, assisted by machines",
    "Tokens are temporary. Good art is forever",
    "Even AI needs good taste (yours)",
    "No GPUs were emotionally harmed",
    "With great AI comes great responsibility",
    "Fix it in post! (they said)",
    "Nobody will notice that one frame. Except you.",
    "Your timeline is a reflection of your mind",
    "Silence is also a sound design choice",
    "Cinematic black bars do not make a film cinematic",
    "Please don't put a transition on every cut",
    "A good cut is better than a bad transition",
    "Built by someone who actually edits videos.",
    "Professional tools for ordinary people",
    "Built with more ambition than resources",
    "The timeline belongs to you",
    "Serious tools. Unserious splash messages",
    "Manual when you want it. AI when you need it",
    "Designed for creators, not consumers",
    "Professional doesn't have to mean expensive",
    "Built with a vision, not a business model",
    "Surprisingly editable!",
    "This message is a feature!",
    "Your GPU believes in you!",
    "You found the rare splash message!",
    "Sharing knowledge makes humanity stronger",
    "Humanity works better when it collaborates",
    "Made possible by people who share their knowledge",
    "Not every problem needs a subscription",
    "Beauty is a language of its own",
    "God gave you talents. Don't bury them",
    "Do good, even when nobody is watching",
    "Patience is a virtue. Especially during export",
    "Humility is compatible with ambition",
    "Created to create",
    "Let your talents bear fruit",
    "There is beauty in simplicity.",
    "Two AIs walked into a codebase...",
    "Claude said it should work.",
    "ChatGPT has entered the conversation.",
    "Claude, that’s not what I meant…",
    "Built with AI, directed by a human",
    "Behind every great AI is someone correcting it",
    "AI generated the code. A human generated the problems",
    "Your imagination has no token limit",
    "A billion parameters cannot replace a good idea",
    "Just because AI can doesn't mean AI should",
    "Make something AI couldn't have imagined without you",
    "Every cut should have a reason",
    "Sound is half the experience",
    "Make the audience feel something",
    "The best edit is sometimes invisible",
    "Your audience has a skip button",
    "Respect your viewer's time",
    "Good pacing is an art",
    "Don't confuse complexity with quality",
    "Style without substance is decoration",
    "The best effect is the right effect",
    "The timeline is your canvas",
    "Edit like your audience has somewhere else to be",
    "Your transitions should not be the main character",
    "Create something worth watching twice",
    "A masterpiece begins with an empty timeline",
    "Why is the microphone pointing at the ceiling?",
    "It's not oversaturated. It's artistic.",
    "The footage was definitely in focus yesterday",
    "Your SSD has seen things",
    "The timeline is getting out of hand",
    "The audio peaked. So did my blood pressure",
    "A moment of silence for the deleted footage",
    "It's not procrastination. It's pre-production",
    "Four hours of editing. Twelve seconds of video",
    "A passion project with professional aspirations",
    "The budget said no. The imagination said yes",
    "Started with an idea. Escalated quickly.",
    "Built because someone believed it could be better",
    "Made by a creator, for creators",
    "A little rebellion against expensive software",
    "Built with persistence, not infinite resources",
    "Yesterday's impossible feature is tomorrow's checkbox",
    "Somewhere, a new feature is being imagined",
    "Because good enough wasn't good enough",
    "The result of many questionable sleep schedules",
    "A rather ambitious answer to a simple question",
    "Built one stubborn decision at a time",
    "The project that refused to stay small",
    "Friends don't let friends create AI slop",
    "The internet has enough slop already",
    "Raise the standard, not the upload frequency",
    "Content is everywhere. Creativity is rare",
    "Don't let the algorithm become your director",
    "Be an artist, not a content factory",
    "Make something you would actually watch",
    "Your viewers are humans, not engagement statistics",
    "Create for people, not recommendation engines",
    "Automated does not have to mean soulless",
    "More craftsmanship. Less content farming",
    "Make something worth existing",
    "Your cooling fans are composing a symphony",
    "Technically, it isn't crashing anymore.",
    "Leave something beautiful behind",
    "Art makes time visible",
    "Creativity begins where imitation ends",
    "Make things that outlive trends",
    "A camera captures light. A story captures meaning",
    "Make something your future self will thank you for",
    "Your next idea might be your best one",
    "Contains actual rectangles!",
    "Made on Earth!",
    "Your mouse has a purpose!",
    "Please don't export in the shower!",
    "Hello, person reading the splash messages",
    "Someone spent a considerable amount of time making these messages",
    "If you're reading this, the application successfully started.",
    "May God bless your work today",
    "Go make something incredible.",
    "Software shouldn't hold your creativity hostage",
    "The best innovations inspire further innovations",
    "Open source is proof that strangers can build together",
    "Pray more. Panic less.",
    "Claude and ChatGPT are probably disagreeing somewhere",
    "A human still has to press the buttons",
    "AI-assisted. Human-approved.",
    "Behind the AI is a human who refused to give up",
    "The thumbnail should not be better than the video",
    "Somewhere, a camera operator owes you an apology",
    "Imagine owning the tools you use.",
    "Made from Romania",
    "Not all great software comes from Silicon Valley (this one is from Romania)",
    "Romanian ingenuity meets open source.",
    "Dracula prefers dark mode",
    "A little piece of Romania on your desktop",
    "A little better with every commit",
    "Still becoming what it was imagined to be",
    "Beauty often requires looking twice",
    "Make the difficult thing look simple",
    "Now with adjustable adjustability!",
    "Contains letters from the alphabet!",
    "9 out 10 dentists agree",
    "What are we creating today?",
    "Welcome back, fellow creator.",
    "Your next masterpiece starts here.",
    "Ready to make something beautiful?",
    "The timeline has been expecting you.",
    "You've got the tools. Bring the imagination.",
    "Make something only you could make.",
    "Go make the internet a little better.",
    "Claude was not consulted about this sentence.",
    "If Dafin becomes famous, remember this message.",
    "Nothing happens when you click this. Probably.",
    "The Research Hub would like to know your location. Just kidding",
    "May this little project help you create something greater."
]

// Joins `general` only when low-spec mode is active (the joke is about a weak computer).
var lowSpecOnly = [
    "Works on my machine!"
]

// 25-27 December, the three days of Christmas in Romania.
var christmas = [
    "Merry Christmas!",
    "Christ is born!"
]

// The Christmas greeting for `now` (a Date, local time), or "" on any other day. Which of the two
// is chosen at random; the caller keeps the answer so it does not change while the screen is up.
function christmasGreeting(now) {
    if (now.getMonth() !== 11 || now.getDate() < 25 || now.getDate() > 27)
        return ""
    return christmas[Math.floor(Math.random() * christmas.length)]
}

// A random message that is not `previous`, so the shuffle button always changes the text.
// Returns "" only if there is nothing to pick from.
function pick(previous, lowSpec) {
    var pool = lowSpec ? general.concat(lowSpecOnly) : general
    var candidates = pool.filter(function (message) { return message !== previous })
    if (candidates.length === 0)
        candidates = pool
    if (candidates.length === 0)
        return ""
    return candidates[Math.floor(Math.random() * candidates.length)]
}

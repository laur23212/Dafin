import QtQuick
import QtQuick.Layouts
import Drift

// Dafin: learning mode. Learn my style (also a button on the timeline toolbar; off on every launch
// unless "Always run ... in the background" is ticked), the category a session is filed under, the
// folder the learned style lives in, and export / import.
SettingsPage {
    id: page

    pageId: "style"
    title: qsTr("Style")

    // Two-step choice before an import: replace what is stored, or merge into it.
    property url pendingImport: ""

    SettingsGroupHeader {
        text: qsTr("Learn my style")
        query: page.query
    }

    SettingsRow {
        title: qsTr("Learn my style")
        searchId: "style-learn"
        description: StyleLearner.learning
            ? qsTr("Learning your %1 style: %2 edit(s) so far. Switch off to save it.").arg(StyleLearner.category).arg(StyleLearner.sessionEdits)
            : qsTr("Off. When it is on, Dafin notes how you edit (which actions, how often you undo, how long your shots are) so you or an AI you connect can read your style. Nothing is recorded while it is off, only numbers and action names are kept, and nothing leaves this computer unless you connect Google Drive below.")
        keywords: "learn learning style record teach ai taste editing habits"
        query: page.query

        ThemedSwitch {
            checked: StyleLearner.learning
            onToggled: checked ? StyleLearner.start() : StyleLearner.stop()
        }
    }

    SettingsRow {
        title: qsTr("Always run Personal Taste Engine, Context-Aware Learning in the background")
        searchId: "style-always-learn"
        description: StyleLearner.alwaysLearn
            ? qsTr("On. Learning starts by itself every time Dafin opens, and each project is saved as its own session when you open another one or close Dafin. The Learn my style button still stops it until Dafin is opened again; untick this to stop it for good.")
            : qsTr("Off (the default). Learning only runs after you switch it on with the Learn my style button or the switch above, and it is off again the next time Dafin opens. Tick this to keep it on in the background.")
        keywords: "always background persistent automatic start launch taste engine context aware learning default"
        stacked: true
        query: page.query

        ThemedCheckBox {
            width: parent.width
            text: qsTr("Always run in the background")
            checked: StyleLearner.alwaysLearn
            onToggled: StyleLearner.alwaysLearn = checked
        }
    }

    SettingsRow {
        title: qsTr("Category")
        searchId: "style-category"
        description: qsTr("A tutorial is not a wedding or an AMV, so each category keeps its own style and they are never mixed. Pick one before you start, or type your own below. Changing it while learning saves what was learned so far under the old category and carries on in the new one.")
        keywords: "category tutorial wedding event amv documentary cinematic"
        query: page.query

        ThemedComboBox {
            id: categoryCombo
            width: Theme.c.settingsRow.controlWidth
            model: StyleLearner.categories
            currentIndex: Math.max(0, StyleLearner.categories.indexOf(StyleLearner.category))
            onActivated: StyleLearner.category = model[currentIndex]
        }
    }

    SettingsRow {
        title: qsTr("Your own category")
        searchId: "style-custom-category"
        description: qsTr("For example birthday or product ad. It is added to the list above and kept, even before you have learned anything in it.")
        keywords: "custom category own name"
        stacked: true
        query: page.query

        ThemedTextField {
            width: parent.width
            placeholderText: qsTr("Type a name and press Enter")
            Accessible.name: qsTr("Your own style category")
            onAccepted: {
                // Creates the style (kept in the list from now on) and switches to it.
                if (StyleLearner.addStyle(text))
                    text = ""
            }
        }
    }

    SettingsRow {
        title: qsTr("Remove this style")
        searchId: "style-remove-category"
        description: qsTr("Takes the selected category (%1) out of the list and deletes what was learned in it. Learning moves to general. General itself stays.").arg(StyleLearner.category)
        keywords: "remove delete category style list"
        stacked: true
        query: page.query

        Row {
            spacing: Theme.spacingMd

            ThemedButton {
                variant: "secondary"
                text: qsTr("Remove…")
                visible: !removeConfirmRow.visible
                enabled: StyleLearner.canRemoveStyle(StyleLearner.category)
                onClicked: removeConfirmRow.visible = true
            }

            Row {
                id: removeConfirmRow
                visible: false
                spacing: Theme.spacingMd

                ThemedLabel {
                    anchors.verticalCenter: parent.verticalCenter
                    text: qsTr("Are you sure you want to remove the style?")
                }
                ThemedButton {
                    variant: "destructive"
                    text: qsTr("Yes, remove it")
                    onClicked: { StyleLearner.removeStyle(StyleLearner.category); removeConfirmRow.visible = false }
                }
                ThemedButton {
                    variant: "ghost"
                    text: qsTr("Keep it")
                    onClicked: removeConfirmRow.visible = false
                }
            }
        }
    }

    SettingsRow {
        title: qsTr("Mark a good moment")
        searchId: "style-mark"
        description: qsTr("While learning, flag a moment you are happy with. The edits alone show what you did, this shows what you liked.")
        keywords: "mark good moment flag like"
        available: StyleLearner.learning
        query: page.query

        ThemedButton {
            variant: "secondary"
            text: qsTr("This is good")
            onClicked: StyleLearner.mark()
        }
    }

    SettingsGroupHeader {
        text: qsTr("Where it is kept")
        query: page.query
    }

    SettingsRow {
        title: qsTr("Style folder")
        searchId: "style-folder"
        description: StyleLearner.hasProfiles
            ? qsTr("Found a learned style in this folder, so Dafin uses it. It stays here if you reinstall Dafin or change computers. Put the folder inside Google Drive, OneDrive or Dropbox to carry it to every computer.")
            : qsTr("Your learned style is kept here, outside Dafin, so it survives a reinstall or a new computer. Put the folder inside Google Drive, OneDrive or Dropbox to carry it to every computer.")
        keywords: "folder where saved location backup cloud sync reinstall new computer"
        stacked: true
        query: page.query

        Row {
            width: parent.width
            spacing: Theme.spacingMd

            ThemedTextField {
                width: parent.width - chooseButton.width - parent.spacing
                text: StyleLearner.folder
                Accessible.name: qsTr("Style folder")
                onEditingFinished: StyleLearner.folder = text
            }

            ThemedButton {
                id: chooseButton
                variant: "secondary"
                text: qsTr("Choose…")
                onClicked: {
                    const url = FileDialogs.openDirectory(qsTr("Style folder"))
                    if (url.toString().length > 0)
                        StyleLearner.folder = url.toString()
                }
            }
        }
    }

    SettingsGroupHeader {
        text: qsTr("Google Drive")
        available: StyleSync.available
        query: page.query
    }

    SettingsRow {
        title: qsTr("Use my style on every computer")
        searchId: "style-drive"
        description: StyleSync.connected
            ? (StyleSync.account.length > 0 ? qsTr("Connected to Google Drive as %1.").arg(StyleSync.account) : qsTr("Connected to Google Drive."))
              + " " + qsTr("Dafin keeps a Dafin_my_style folder in your Drive. What you learn here is uploaded to it, and what you learn on your other computers is brought here.")
              + (StyleSync.lastSync.length > 0 ? " " + qsTr("Last sync: %1.").arg(StyleSync.lastSync) : "")
            : qsTr("Connect your Google Drive and your learned style follows you from one computer to the next: edit on one laptop, carry on on another. Dafin can only see the Dafin_my_style folder it creates, never the rest of your Drive. Without this, your style stays in the style folder above, as before.")
        keywords: "google drive cloud sync computers laptops share upload download connect account"
        available: StyleSync.available
        stacked: true
        query: page.query

        Row {
            spacing: Theme.spacingMd

            ThemedButton {
                variant: "primary"
                text: qsTr("Connect Google Drive")
                visible: !StyleSync.connected && !StyleSync.waitingForBrowser
                enabled: StyleSync.credentialsReady && !StyleSync.busy
                onClicked: StyleSync.connectAccount()
            }

            ThemedButton {
                variant: "ghost"
                text: qsTr("Cancel")
                visible: StyleSync.waitingForBrowser
                onClicked: StyleSync.cancelConnect()
            }

            ThemedButton {
                variant: "secondary"
                text: StyleSync.busy ? qsTr("Syncing…") : qsTr("Sync now")
                visible: StyleSync.connected
                enabled: !StyleSync.busy
                onClicked: StyleSync.syncNow()
            }

            ThemedButton {
                variant: "ghost"
                text: qsTr("Disconnect")
                visible: StyleSync.connected
                onClicked: StyleSync.disconnectAccount()
            }
        }
    }

    SettingsRow {
        title: qsTr("Sync automatically")
        searchId: "style-drive-auto"
        description: qsTr("Syncs a few seconds after a session is saved, when Dafin opens, and every ten minutes while it is open, so another computer picks up what you learned. Off: sync only when you press Sync now.")
        keywords: "google drive automatic auto sync background"
        available: StyleSync.available && StyleSync.connected
        query: page.query

        ThemedSwitch {
            checked: StyleSync.autoSync
            onToggled: StyleSync.autoSync = checked
        }
    }

    SettingsRow {
        title: qsTr("Google sign-in details")
        searchId: "style-drive-client"
        description: qsTr("Google needs an app of your own for this (free, one time, about five minutes). 1) In console.cloud.google.com create a project and turn on the Google Drive API. 2) Under OAuth consent screen choose External, add yourself as a test user, then press Publish app: an app left in Testing makes Google end the sign-in every 7 days. 3) Under Credentials create an OAuth client ID of type Desktop app. 4) Paste its Client ID and Client secret here, the same on every computer, and press Connect. Google may warn that the app is not verified; it is your own, so you can continue.")
        keywords: "google client id secret oauth cloud console desktop app credentials api key"
        available: StyleSync.available && !StyleSync.connected && !StyleSync.builtInClient
        stacked: true
        query: page.query

        Column {
            width: parent.width
            spacing: Theme.spacingMd

            ThemedTextField {
                width: parent.width
                text: StyleSync.clientId
                placeholderText: qsTr("Client ID (ends in .apps.googleusercontent.com)")
                Accessible.name: qsTr("Google Client ID")
                onEditingFinished: StyleSync.clientId = text
            }

            ThemedTextField {
                width: parent.width
                echoMode: TextInput.Password
                placeholderText: StyleSync.hasClientSecret ? qsTr("Client secret saved. Type to replace it.") : qsTr("Client secret")
                Accessible.name: qsTr("Google Client secret")
                onEditingFinished: {
                    if (text.length > 0)
                        StyleSync.setClientSecret(text)
                    text = ""
                }
            }
        }
    }

    ThemedLabel {
        width: parent ? parent.width : implicitWidth
        visible: StyleSync.available && StyleSync.status.length > 0
        wrapMode: Text.WordWrap
        text: StyleSync.status
    }

    SettingsGroupHeader {
        text: qsTr("Export and import")
        query: page.query
    }

    SettingsRow {
        title: qsTr("Export my style")
        searchId: "style-export"
        description: qsTr("Saves everything learned (or one category) as one .dafinstyle file you can copy to another computer or keep as a backup.")
        keywords: "export backup save style file dafinstyle"
        stacked: true
        query: page.query

        Row {
            spacing: Theme.spacingMd

            ThemedButton {
                variant: "secondary"
                text: qsTr("Export all…")
                enabled: StyleLearner.hasProfiles
                onClicked: {
                    const url = FileDialogs.saveFile(qsTr("Export my style"), [qsTr("Dafin style (*.dafinstyle)")],
                                                     "my-style", "dafinstyle")
                    if (url.toString().length > 0)
                        StyleLearner.exportStyle(url, includeSessionsSwitch.checked)
                }
            }

            ThemedButton {
                variant: "ghost"
                text: qsTr("Export this category…")
                enabled: (StyleLearner.categories, StyleLearner.sessionCount(StyleLearner.category)) > 0
                onClicked: {
                    const url = FileDialogs.saveFile(qsTr("Export my style"), [qsTr("Dafin style (*.dafinstyle)")],
                                                     StyleLearner.category, "dafinstyle")
                    if (url.toString().length > 0)
                        StyleLearner.exportStyle(url, includeSessionsSwitch.checked, StyleLearner.category)
                }
            }

            ThemedButton {
                variant: "ghost"
                text: qsTr("As text for an AI…")
                tooltip: qsTr("A readable summary of this category you can paste into ChatGPT, Claude or any AI")
                enabled: (StyleLearner.categories, StyleLearner.sessionCount(StyleLearner.category)) > 0
                onClicked: {
                    const url = FileDialogs.saveFile(qsTr("Export style as text"), [qsTr("Text (*.md)")],
                                                     StyleLearner.category + "-style", "md")
                    if (url.toString().length > 0)
                        StyleLearner.exportMarkdown(url, StyleLearner.category)
                }
            }
        }
    }

    SettingsRow {
        title: qsTr("Include the session summaries")
        searchId: "style-export-sessions"
        description: qsTr("Off exports only the merged profile. On also exports the summary of every session.")
        keywords: "export sessions summaries"
        query: page.query

        ThemedSwitch {
            id: includeSessionsSwitch
            checked: false
        }
    }

    SettingsRow {
        title: qsTr("Import a style")
        searchId: "style-import"
        description: qsTr("Reads a .dafinstyle file. You choose whether it replaces the style you have or is merged into it, so a new computer never silently overwrites anything.")
        keywords: "import restore style file dafinstyle new computer"
        stacked: true
        query: page.query

        Column {
            spacing: Theme.spacingMd

            ThemedButton {
                variant: "secondary"
                text: qsTr("Import…")
                visible: page.pendingImport.toString().length === 0
                onClicked: page.pendingImport = FileDialogs.openFile(qsTr("Import a style"), [qsTr("Dafin style (*.dafinstyle)")])
            }

            Row {
                spacing: Theme.spacingMd
                visible: page.pendingImport.toString().length > 0

                ThemedButton {
                    variant: "primary"
                    text: qsTr("Merge into my style")
                    onClicked: { StyleLearner.importStyle(page.pendingImport, false); page.pendingImport = "" }
                }
                ThemedButton {
                    variant: "secondary"
                    text: qsTr("Replace what I have")
                    onClicked: { StyleLearner.importStyle(page.pendingImport, true); page.pendingImport = "" }
                }
                ThemedButton {
                    variant: "ghost"
                    text: qsTr("Cancel")
                    onClicked: page.pendingImport = ""
                }
            }
        }
    }

    SettingsRow {
        title: qsTr("Delete everything learned")
        searchId: "style-delete"
        description: qsTr("Removes the profiles and session summaries from the style folder. Other files in that folder are not touched. This cannot be undone, so export first if you want a copy.")
            + (StyleSync.connected ? " " + qsTr("Google Drive is connected: the copy in your Drive is not deleted, and the next sync brings it back here. Disconnect Google Drive first if you want it to stay deleted.") : "")
        keywords: "delete remove erase forget style privacy"
        stacked: true
        query: page.query

        Row {
            spacing: Theme.spacingMd

            ThemedButton {
                id: deleteButton
                variant: "secondary"
                text: qsTr("Delete…")
                visible: !confirmRow.visible
                enabled: StyleLearner.hasProfiles
                onClicked: confirmRow.visible = true
            }

            Row {
                id: confirmRow
                visible: false
                spacing: Theme.spacingMd

                ThemedButton {
                    variant: "destructive"
                    text: qsTr("Yes, delete it all")
                    onClicked: { StyleLearner.deleteAll(); confirmRow.visible = false }
                }
                ThemedButton {
                    variant: "ghost"
                    text: qsTr("Keep it")
                    onClicked: confirmRow.visible = false
                }
            }
        }
    }

    ThemedLabel {
        width: parent ? parent.width : implicitWidth
        visible: StyleLearner.status.length > 0
        wrapMode: Text.WordWrap
        text: StyleLearner.status
    }
}

import QtQuick 2.0
import Sailfish.Silica 1.0

Page {
    id: page
    allowedOrientations: Orientation.All

    property string secretFile: nest.findClientSecretFile()
    property string fileError

    function signIn() {
        nest.setCredentials(projectField.text, clientField.text, secretField.text)
        secretField.text = ""
        var url = nest.beginLogin()
        if (url !== "")
            Qt.openUrlExternally(url)
    }

    SilicaFlickable {
        anchors.fill: parent
        contentHeight: column.height + Theme.paddingLarge

        Column {
            id: column
            width: parent.width
            spacing: Theme.paddingMedium

            PageHeader {
                title: qsTr("Set up")
            }

            Label {
                x: Theme.horizontalPageMargin
                width: parent.width - 2 * x
                visible: nest.configured && !nest.signedIn && !nest.loginPending
                wrapMode: Text.Wrap
                color: Theme.highlightColor
                font.pixelSize: Theme.fontSizeSmall
                text: qsTr("Your sign-in expired. Your project details are still saved below — "
                           + "sign in once more to continue.")
            }

            Label {
                x: Theme.horizontalPageMargin
                width: parent.width - 2 * x
                wrapMode: Text.Wrap
                color: Theme.highlightColor
                font.pixelSize: Theme.fontSizeSmall
                textFormat: Text.StyledText
                linkColor: Theme.primaryColor
                onLinkActivated: Qt.openUrlExternally(link)
                text: qsTr("Nest Control talks to your thermostat through Google's Smart Device "
                           + "Management API. That needs your own "
                           + "<a href=\"https://console.nest.google.com/device-access\">Device Access</a> "
                           + "project, and an OAuth client of type Web application in Google Cloud "
                           + "with this redirect URI:")
            }
            Label {
                x: Theme.horizontalPageMargin
                width: parent.width - 2 * x
                text: nest.redirectUri
                font.family: "monospace"
                font.pixelSize: Theme.fontSizeSmall
                color: Theme.primaryColor
            }

            TextField {
                id: projectField
                width: parent.width
                label: qsTr("Device Access project ID")
                placeholderText: label
                text: nest.projectId
                inputMethodHints: Qt.ImhNoPredictiveText | Qt.ImhNoAutoUppercase
                EnterKey.iconSource: "image://theme/icon-m-enter-next"
                EnterKey.onClicked: clientField.focus = true
            }
            TextField {
                id: clientField
                width: parent.width
                label: qsTr("OAuth client ID")
                placeholderText: label
                text: nest.clientId
                inputMethodHints: Qt.ImhNoPredictiveText | Qt.ImhNoAutoUppercase | Qt.ImhUrlCharactersOnly
                EnterKey.iconSource: "image://theme/icon-m-enter-next"
                EnterKey.onClicked: secretField.focus = true
            }
            PasswordField {
                id: secretField
                width: parent.width
                label: qsTr("OAuth client secret")
                placeholderText: nest.hasClientSecret ? qsTr("Saved, leave empty to keep it") : label
                EnterKey.iconSource: "image://theme/icon-m-enter-accept"
                EnterKey.onClicked: focus = false
            }

            ButtonLayout {
                Button {
                    visible: page.secretFile !== ""
                    text: qsTr("Use downloaded client file")
                    onClicked: {
                        var read = nest.readClientSecretFile(page.secretFile)
                        page.fileError = read.error || ""
                        if (read.error)
                            return
                        clientField.text = read.clientId
                        secretField.text = read.clientSecret
                    }
                }
                Button {
                    text: nest.loginPending ? qsTr("Open browser again")
                        : nest.hasClientSecret ? qsTr("Sign in with Google again")
                                               : qsTr("Sign in with Google")
                    enabled: projectField.text.trim() !== "" && clientField.text.trim() !== ""
                             && (secretField.text !== "" || nest.hasClientSecret)
                    onClicked: page.signIn()
                }
            }

            Label {
                x: Theme.horizontalPageMargin
                width: parent.width - 2 * x
                visible: page.secretFile !== ""
                wrapMode: Text.Wrap
                font.pixelSize: Theme.fontSizeExtraSmall
                color: Theme.secondaryHighlightColor
                text: page.secretFile
            }

            Label {
                id: errorLabel
                x: Theme.horizontalPageMargin
                width: parent.width - 2 * x
                visible: text !== ""
                wrapMode: Text.Wrap
                color: Theme.errorColor
                font.pixelSize: Theme.fontSizeSmall
                text: page.fileError !== "" ? page.fileError : nest.error
            }

            Column {
                width: parent.width
                visible: nest.loginPending
                spacing: Theme.paddingMedium

                SectionHeader {
                    text: qsTr("Waiting for Google")
                }
                Label {
                    x: Theme.horizontalPageMargin
                    width: parent.width - 2 * x
                    wrapMode: Text.Wrap
                    font.pixelSize: Theme.fontSizeSmall
                    color: Theme.highlightColor
                    text: qsTr("Sign in in the browser and allow access to the thermostat. If the "
                               + "browser ends on a page it can't open, copy its address here.")
                }
                TextField {
                    id: addressField
                    width: parent.width
                    label: qsTr("Address the browser ended on")
                    placeholderText: label
                    inputMethodHints: Qt.ImhNoPredictiveText | Qt.ImhNoAutoUppercase | Qt.ImhUrlCharactersOnly
                    EnterKey.enabled: text !== ""
                    EnterKey.iconSource: "image://theme/icon-m-enter-accept"
                    EnterKey.onClicked: nest.finishLogin(text)
                }
                ButtonLayout {
                    Button {
                        text: qsTr("Use address")
                        enabled: addressField.text !== ""
                        onClicked: nest.finishLogin(addressField.text)
                    }
                    Button {
                        text: qsTr("Cancel")
                        onClicked: nest.cancelLogin()
                    }
                }
            }
        }
    }
}

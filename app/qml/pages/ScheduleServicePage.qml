import QtQuick 2.0
import Sailfish.Silica 1.0

// Connection to the nest-schedules daemon on the router: base URL and the
// bearer token from its config. Defaults to the container's LAN address.
Page {
    id: page
    allowedOrientations: Orientation.All

    property string certificateFile: sched.findCertificateFile()
    property string certificateError

    RemorsePopup {
        id: remorse
    }

    SilicaFlickable {
        anchors.fill: parent
        contentHeight: column.height + Theme.paddingLarge

        Column {
            id: column
            width: parent.width
            spacing: Theme.paddingMedium

            PageHeader {
                title: qsTr("Schedule service")
            }
            TextField {
                id: urlField
                width: parent.width
                label: qsTr("Service URL")
                text: sched.baseUrl
                placeholderText: "https://nest.xs4some.nl"
                inputMethodHints: Qt.ImhUrlCharactersOnly | Qt.ImhNoPredictiveText
                EnterKey.iconSource: "image://theme/icon-m-enter-next"
                EnterKey.onClicked: tokenField.focus = true
            }
            TextField {
                id: tokenField
                width: parent.width
                label: qsTr("API token")
                text: sched.apiToken
                echoMode: TextInput.Password
                inputMethodHints: Qt.ImhNoPredictiveText
            }
            Button {
                anchors.horizontalCenter: parent.horizontalCenter
                text: qsTr("Save and test")
                onClicked: {
                    sched.baseUrl = urlField.text.trim()
                    sched.apiToken = tokenField.text.trim()
                    sched.refresh()
                    pageStack.pop()
                }
            }
            Label {
                x: Theme.horizontalPageMargin
                width: parent.width - 2 * x
                wrapMode: Text.Wrap
                font.pixelSize: Theme.fontSizeExtraSmall
                color: Theme.secondaryHighlightColor
                text: qsTr("The daemon runs as a container on the router and executes the " +
                           "schedules against the thermostat through Google's API.")
            }

            SectionHeader {
                text: qsTr("Client certificate")
            }
            Label {
                x: Theme.horizontalPageMargin
                width: parent.width - 2 * x
                wrapMode: Text.Wrap
                font.pixelSize: Theme.fontSizeExtraSmall
                color: Theme.secondaryHighlightColor
                text: qsTr("Lets the app in away from home, without a VPN. Put the .p12 file in " +
                           "Downloads; it can be deleted after importing.")
            }
            DetailItem {
                visible: sched.certificateName !== ""
                label: qsTr("Certificate")
                value: sched.certificateName
            }
            DetailItem {
                visible: sched.certificateName !== ""
                label: qsTr("Valid until")
                value: Qt.formatDate(sched.certificateExpiry, Qt.DefaultLocaleLongDate)
            }
            DetailItem {
                visible: page.certificateFile !== ""
                label: qsTr("Found")
                value: page.certificateFile.split("/").pop()
            }
            PasswordField {
                id: passwordField
                visible: page.certificateFile !== ""
                width: parent.width
                label: qsTr("Password of the file")
                placeholderText: label
                onTextChanged: page.certificateError = ""
            }
            Label {
                x: Theme.horizontalPageMargin
                width: parent.width - 2 * x
                visible: text !== ""
                wrapMode: Text.Wrap
                color: Theme.errorColor
                font.pixelSize: Theme.fontSizeSmall
                text: page.certificateError
            }
            ButtonLayout {
                Button {
                    visible: page.certificateFile !== ""
                    enabled: passwordField.text !== ""
                    text: qsTr("Import")
                    onClicked: {
                        var error = sched.importCertificate(page.certificateFile, passwordField.text)
                        passwordField.text = ""
                        page.certificateError = error
                        if (error === "")
                            sched.refresh()
                    }
                }
                Button {
                    visible: sched.certificateName !== ""
                    text: qsTr("Remove")
                    onClicked: remorse.execute(qsTr("Removing certificate"),
                                               function() { sched.removeCertificate() })
                }
                Button {
                    visible: page.certificateFile === ""
                    text: qsTr("Look again")
                    onClicked: page.certificateFile = sched.findCertificateFile()
                }
            }
        }
    }
}

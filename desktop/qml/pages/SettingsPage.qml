import QtCore
import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Dialogs
import QtQuick.Layouts
import org.kde.kirigami as Kirigami

// The connection to the nest-schedules service: address, API token and client certificate. Also the
// first page while there is no token yet.
Kirigami.ScrollablePage {
    id: page

    property bool first: false
    property string certificateFile
    property string certificateError
    property bool certificateImported

    title: first ? qsTr("Set up") : qsTr("Settings")

    function save() {
        service.setConnection(urlField.text, tokenField.text)
        service.check()
    }

    function importCertificate() {
        certificateError = service.importCertificate(certificateFile, passwordField.text)
        certificateImported = certificateError === ""
        passwordField.text = ""
        if (certificateImported) {
            certificateFile = ""
            if (service.configured)
                service.check()
        }
    }

    Component.onCompleted: service.clearCheck()

    actions: [
        Kirigami.Action {
            text: qsTr("Close")
            icon.name: "dialog-close"
            shortcut: "Escape"
            visible: !page.first
            enabled: visible
            onTriggered: applicationWindow().start()
        }
    ]

    // Goes through the desktop's file chooser, so the app needs no access to files itself.
    FileDialog {
        id: fileDialog
        title: qsTr("Client certificate")
        currentFolder: StandardPaths.writableLocation(StandardPaths.DownloadLocation)
        nameFilters: [qsTr("Certificates (*.p12 *.pfx)")]
        onAccepted: {
            page.certificateFile = decodeURIComponent(selectedFile.toString().replace(/^file:\/\//, ""))
            page.certificateError = ""
            page.certificateImported = false
            passwordField.forceActiveFocus()
        }
    }

    Kirigami.PromptDialog {
        id: confirmRemove
        title: qsTr("Remove certificate")
        subtitle: service.certificateName
        standardButtons: QQC2.Dialog.Ok | QQC2.Dialog.Cancel
        onAccepted: {
            page.certificateImported = false
            service.removeCertificate()
        }
    }

    Kirigami.FormLayout {
        Kirigami.Separator {
            Kirigami.FormData.isSection: true
            Kirigami.FormData.label: qsTr("Service")
        }
        QQC2.Label {
            Layout.maximumWidth: Kirigami.Units.gridUnit * 20
            wrapMode: Text.Wrap
            color: Kirigami.Theme.disabledTextColor
            text: qsTr("Your nest-schedules service at home talks to the thermostat for this app.")
        }
        QQC2.TextField {
            id: urlField
            Kirigami.FormData.label: qsTr("Address")
            Layout.preferredWidth: Kirigami.Units.gridUnit * 16
            text: service.baseUrl
        }
        Kirigami.PasswordField {
            id: tokenField
            Kirigami.FormData.label: qsTr("API token")
            Layout.preferredWidth: Kirigami.Units.gridUnit * 16
            placeholderText: ""
            text: service.apiToken
            focus: page.first
            onAccepted: if (testButton.enabled) page.save()
        }
        RowLayout {
            QQC2.Button {
                id: testButton
                text: qsTr("Save and test")
                icon.name: "network-connect"
                enabled: !service.checking && urlField.text.trim() !== "" && tokenField.text.trim() !== ""
                onClicked: page.save()
            }
            QQC2.Button {
                visible: page.first && service.checkOk
                text: qsTr("Continue")
                icon.name: "go-next"
                onClicked: applicationWindow().start()
            }
        }
        QQC2.Label {
            Layout.maximumWidth: Kirigami.Units.gridUnit * 20
            visible: text !== ""
            wrapMode: Text.Wrap
            color: service.checking ? Kirigami.Theme.disabledTextColor
                 : service.checkOk ? Kirigami.Theme.positiveTextColor : Kirigami.Theme.negativeTextColor
            text: service.checking ? qsTr("Testing the connection…")
                : service.checkOk ? "✓ " + service.checkMessage : service.checkMessage
        }

        Kirigami.Separator {
            Kirigami.FormData.isSection: true
            Kirigami.FormData.label: qsTr("Client certificate")
        }
        QQC2.Label {
            Layout.maximumWidth: Kirigami.Units.gridUnit * 20
            wrapMode: Text.Wrap
            color: Kirigami.Theme.disabledTextColor
            text: qsTr("Lets the app in away from home, without a VPN. The .p12 file can be deleted after importing.")
        }
        QQC2.Label {
            Kirigami.FormData.label: qsTr("Certificate")
            visible: service.certificateName !== ""
            text: service.certificateName
        }
        QQC2.Label {
            Kirigami.FormData.label: qsTr("Valid until")
            visible: service.certificateName !== ""
            text: service.certificateExpiry.toLocaleDateString(Qt.locale(), Locale.LongFormat)
        }
        QQC2.Label {
            visible: page.certificateImported
            color: Kirigami.Theme.positiveTextColor
            text: "✓ " + qsTr("Password correct, certificate imported")
        }
        QQC2.Label {
            Kirigami.FormData.label: qsTr("File")
            visible: page.certificateFile !== ""
            text: page.certificateFile.split("/").pop()
        }
        Kirigami.PasswordField {
            id: passwordField
            Kirigami.FormData.label: qsTr("Password of the file")
            placeholderText: ""
            visible: page.certificateFile !== ""
            onAccepted: page.importCertificate()
        }
        QQC2.Label {
            Layout.maximumWidth: Kirigami.Units.gridUnit * 20
            visible: page.certificateError !== ""
            wrapMode: Text.Wrap
            color: Kirigami.Theme.negativeTextColor
            text: page.certificateError
        }
        RowLayout {
            QQC2.Button {
                visible: page.certificateFile !== ""
                text: qsTr("Import")
                icon.name: "document-import"
                onClicked: page.importCertificate()
            }
            QQC2.Button {
                text: qsTr("Choose a file…")
                icon.name: "document-open"
                onClicked: fileDialog.open()
            }
            QQC2.Button {
                visible: service.certificateName !== ""
                text: qsTr("Remove")
                icon.name: "edit-delete"
                onClicked: confirmRemove.open()
            }
        }

        Kirigami.Separator {
            Kirigami.FormData.isSection: true
            Kirigami.FormData.label: qsTr("About")
        }
        QQC2.Label {
            Kirigami.FormData.label: qsTr("Version")
            text: Qt.application.version
        }
        QQC2.Label {
            Kirigami.FormData.label: qsTr("License")
            Layout.maximumWidth: Kirigami.Units.gridUnit * 20
            wrapMode: Text.Wrap
            text: qsTr("Free software under the GNU Affero General Public License, version 3 or later.")
        }
        Kirigami.UrlButton {
            Kirigami.FormData.label: qsTr("Source code")
            url: "https://github.com/readefries/sfos-control-nest"
        }
    }
}

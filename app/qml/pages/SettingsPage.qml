import QtQuick 2.0
import Sailfish.Silica 1.0

// The connection to the nest-schedules service: address, API token and client certificate. Also the
// first page while there is no token yet.
Page {
    id: page
    allowedOrientations: Orientation.All

    readonly property bool first: pageStack.depth === 1
    property string certificateFile: service.findCertificateFile()
    property string certificateError
    property bool certificateImported

    function save() {
        service.setConnection(urlField.text, tokenField.text)
        service.check()
    }

    Component.onCompleted: service.clearCheck()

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
                title: page.first ? qsTr("Set up") : qsTr("Settings")
            }

            SectionHeader {
                text: qsTr("Service")
            }
            Label {
                x: Theme.horizontalPageMargin
                width: parent.width - 2 * x
                wrapMode: Text.Wrap
                font.pixelSize: Theme.fontSizeExtraSmall
                color: Theme.secondaryHighlightColor
                text: qsTr("Your nest-schedules service at home talks to the thermostat for this app.")
            }
            TextField {
                id: urlField
                width: parent.width
                label: qsTr("Address")
                placeholderText: label
                text: service.baseUrl
                inputMethodHints: Qt.ImhUrlCharactersOnly | Qt.ImhNoPredictiveText
                EnterKey.iconSource: "image://theme/icon-m-enter-next"
                EnterKey.onClicked: tokenField.focus = true
            }
            PasswordField {
                id: tokenField
                width: parent.width
                label: qsTr("API token")
                placeholderText: label
                text: service.apiToken
                EnterKey.iconSource: "image://theme/icon-m-enter-accept"
                EnterKey.onClicked: {
                    focus = false
                    page.save()
                }
            }
            Button {
                anchors.horizontalCenter: parent.horizontalCenter
                text: qsTr("Save and test")
                enabled: !service.checking && urlField.text.trim() !== "" && tokenField.text.trim() !== ""
                onClicked: page.save()
            }
            BusyIndicator {
                anchors.horizontalCenter: parent.horizontalCenter
                size: BusyIndicatorSize.Small
                visible: running
                running: service.checking
            }
            Label {
                x: Theme.horizontalPageMargin
                width: parent.width - 2 * x
                visible: text !== ""
                wrapMode: Text.Wrap
                horizontalAlignment: Text.AlignHCenter
                font.pixelSize: Theme.fontSizeSmall
                color: service.checkOk ? Theme.highlightColor : Theme.errorColor
                text: service.checkOk ? "✓ " + service.checkMessage : service.checkMessage
            }
            Button {
                anchors.horizontalCenter: parent.horizontalCenter
                visible: page.first && service.checkOk
                text: qsTr("Continue")
                onClicked: pageStack.replace(Qt.resolvedUrl("ThermostatPage.qml"))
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
                visible: service.certificateName !== ""
                label: qsTr("Certificate")
                value: service.certificateName
            }
            DetailItem {
                visible: service.certificateName !== ""
                label: qsTr("Valid until")
                value: Qt.formatDate(service.certificateExpiry, Qt.DefaultLocaleLongDate)
            }
            Label {
                x: Theme.horizontalPageMargin
                width: parent.width - 2 * x
                visible: page.certificateImported
                wrapMode: Text.Wrap
                horizontalAlignment: Text.AlignHCenter
                font.pixelSize: Theme.fontSizeSmall
                color: Theme.highlightColor
                text: "✓ " + qsTr("Password correct, certificate imported")
            }
            Label {
                x: Theme.horizontalPageMargin
                width: parent.width - 2 * x
                visible: page.certificateImported && text !== ""
                wrapMode: Text.Wrap
                horizontalAlignment: Text.AlignHCenter
                font.pixelSize: Theme.fontSizeSmall
                color: service.checking || service.checkOk ? Theme.highlightColor : Theme.errorColor
                text: service.checking ? qsTr("Testing the connection…")
                    : service.checkOk ? "✓ " + service.checkMessage : service.checkMessage
            }
            DetailItem {
                visible: passwordField.visible
                label: qsTr("Found")
                value: page.certificateFile.split("/").pop()
            }
            PasswordField {
                id: passwordField
                visible: page.certificateFile !== "" && !page.certificateImported
                width: parent.width
                label: page.certificateError !== "" ? page.certificateError : qsTr("Password of the file")
                placeholderText: label
                errorHighlight: page.certificateError !== ""
                onTextChanged: if (text !== "") page.certificateError = ""
                EnterKey.enabled: text !== ""
                EnterKey.iconSource: "image://theme/icon-m-enter-accept"
                EnterKey.onClicked: importButton.importFile()
            }
            ButtonLayout {
                Button {
                    id: importButton

                    function importFile() {
                        var error = service.importCertificate(page.certificateFile, passwordField.text)
                        passwordField.text = ""
                        passwordField.focus = false
                        page.certificateError = error
                        page.certificateImported = error === ""
                        if (error === "" && service.configured)
                            service.check()
                    }

                    visible: passwordField.visible
                    enabled: passwordField.text !== ""
                    text: qsTr("Import")
                    onClicked: importFile()
                }
                Button {
                    visible: service.certificateName !== ""
                    text: qsTr("Remove")
                    onClicked: remorse.execute(qsTr("Removing certificate"), function() {
                        page.certificateImported = false
                        service.removeCertificate()
                    })
                }
                Button {
                    visible: page.certificateFile === ""
                    text: qsTr("Look for a file")
                    onClicked: page.certificateFile = service.findCertificateFile()
                }
            }

            SectionHeader {
                text: qsTr("About")
            }
            Label {
                x: Theme.horizontalPageMargin
                width: parent.width - 2 * x
                wrapMode: Text.Wrap
                font.pixelSize: Theme.fontSizeSmall
                color: Theme.secondaryHighlightColor
                text: "Nest Control " + Qt.application.version + "\n"
                      + qsTr("Free software under the GNU Affero General Public License, version 3 or later.")
            }
            Label {
                x: Theme.horizontalPageMargin
                width: parent.width - 2 * x
                wrapMode: Text.WrapAnywhere
                font.pixelSize: Theme.fontSizeExtraSmall
                color: Theme.secondaryColor
                text: sourceButton.url
            }
            Button {
                id: sourceButton
                readonly property string url: "https://github.com/readefries/sfos-control-nest"
                anchors.horizontalCenter: parent.horizontalCenter
                text: qsTr("Source code")
                onClicked: Qt.openUrlExternally(url)
            }
        }
    }
}

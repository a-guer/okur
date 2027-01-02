import QtQuick

// Arama/süzgeç alanı. Düz (tuvaldeki `alan`: yuzey, kalin cizgi kenar, yaricap; height 40, iç boşluk 0 14, 14 px
// yazı) ya da `vurgulu` (Arama ekranındaki `aramaKutusu`: kenar kalin+1 px vurgu; height 52, iç boşluk 0 16, 20 px
// büyüteç + 10 px aralık, 18 px yazı). Tuvalde alan bir <label>'dır (content-box): kenar yüksekliğe eklenir
// (40 + 2 = 42, 52 + 4 = 56) ve `flex: 0 1 320px` genişliği 320 + 28 + 2 = 350 px yapar (ölçüldü; varsayılan).
// Yer tutucu rengi Tema.yerTutucu: tarayıcının varsayılanı #757575 (iki temada da; tuvalden ölçüldü). Enter → kabul(metin).
FocusScope {
    id: alan

    property alias metin: girdi.text
    property string yerTutucu
    property bool vurgulu: false
    property bool simgeli: vurgulu
    property real yatayBosluk: vurgulu ? 16 : 14   // iç boşluk (İçindekiler'in `Bölüm ara` alanında 12)
    property string ad: yerTutucu
    property real sagPay: 0                         // sağda üstüne konan düğmenin yeri
    property alias enUzun: girdi.maximumLength
    signal kabul(string metin)

    readonly property real kenar: vurgulu ? Tema.kalin + 1 : Tema.kalin
    implicitHeight: (vurgulu ? 52 : 40) + 2 * kenar
    implicitWidth: 350
    Accessible.role: Accessible.EditableText
    Accessible.name: ad

    Rectangle {
        anchors.fill: parent
        radius: Tema.yaricap
        color: Tema.yuzey
        border.width: alan.kenar
        border.color: alan.vurgulu ? Tema.vurgu : Tema.cizgi
        antialiasing: true
    }

    Row {
        id: satir
        x: alan.yatayBosluk + alan.kenar
        width: alan.width - 2 * x
        height: alan.height
        spacing: 10

        Simge {
            anchors.verticalCenter: parent.verticalCenter
            visible: alan.simgeli
            ad: "ara"
            boyut: 20
        }

        Item {
            width: satir.width - (alan.simgeli ? 20 + satir.spacing : 0) - alan.sagPay
            height: parent.height

            TextInput {
                id: girdi
                anchors.verticalCenter: parent.verticalCenter
                width: parent.width
                focus: true
                clip: true
                color: Tema.murekkep
                selectionColor: Tema.boya
                selectedTextColor: Tema.murekkep
                font.family: Tema.arayuzAilesi
                font.pixelSize: alan.vurgulu ? 18 : 14
                font.variableAxes: { "wght": 400 }
                selectByMouse: true
                onAccepted: alan.kabul(text)
            }
            Yazi {
                anchors.verticalCenter: parent.verticalCenter
                width: parent.width
                visible: girdi.text.length === 0 && !girdi.preeditText
                text: alan.yerTutucu
                color: Tema.yerTutucu
                punto: girdi.font.pixelSize
                elide: Text.ElideRight
            }
        }
    }

    MouseArea {
        anchors.fill: parent
        cursorShape: Qt.IBeamCursor
        acceptedButtons: Qt.NoButton
    }
}

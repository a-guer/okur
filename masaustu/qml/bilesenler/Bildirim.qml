pragma Singleton
import QtQuick
import QtQuick.Controls.Basic

// Kısa bildirim: alt ortada cam hap, 2000 ms görünür (son 150 ms'de solar). Main.qml bildirim katmanına
// yerleştirir (Bildirim.parent); yerleşmeden de goster() durumu günceller.
// İsteğe bağlı tek düğme (ör. "Geri al"): goster(metin, sureMs, eylemMetni, islev). Basınca bildirim kapanır, işlev çağrılır.
// İşlevin sahibi giderken eylemiKapat()'ı çağırır.
Item {
    id: bildirim

    property string metin
    property bool acik: false
    property bool soluyor: false
    property int sure: 2000   // goster(metin, sureMs) ile uzun metinler için uzatılır
    readonly property int solma: 150
    property string eylemMetni
    property var eylem: null

    function goster(yeniMetin, sureMs, eylemMetni, islev) {
        bildirim.eylemMetni = islev ? eylemMetni : ""
        eylem = islev || null
        sure = sureMs > 0 ? sureMs : 2000
        metin = yeniMetin
        soluyor = false
        acik = true
        kapanis.restart()
        solmaBasi.restart()
    }

    function eylemiKapat() {
        if (eylem) {
            acik = false
            eylem = null
        }
    }
    function eylemiCalistir() {
        const islev = eylem
        eylemiKapat()
        if (islev)
            islev()
    }

    visible: acik
    width: Math.ceil(yazi.implicitWidth) + 44 + (eylemDugmesi.visible ? eylemDugmesi.width + 4 : 0)
    height: 44
    x: parent ? Math.round((parent.width - width) / 2) : 0
    y: parent ? parent.height - height - 32 : 0
    opacity: acik && !soluyor ? 1 : 0
    Behavior on opacity { NumberAnimation { duration: bildirim.solma; easing.type: Easing.OutCubic } }

    Accessible.role: Accessible.AlertMessage
    Accessible.name: metin

    Timer { id: solmaBasi; interval: bildirim.sure - bildirim.solma; onTriggered: bildirim.soluyor = true }
    Timer { id: kapanis; interval: bildirim.sure; onTriggered: bildirim.acik = false }

    CamPanel {
        anchors.fill: parent
        yaricap: height / 2
        Yazi {
            id: yazi
            x: 22
            anchors.verticalCenter: parent.verticalCenter
            text: bildirim.metin
            punto: 14
            agirlik: 500
        }
        AbstractButton {
            id: eylemDugmesi
            objectName: "bildirimEylemi"
            visible: bildirim.eylemMetni.length > 0
            anchors.right: parent.right
            anchors.rightMargin: 6
            anchors.verticalCenter: parent.verticalCenter
            height: 34
            leftPadding: 16
            rightPadding: 16
            text: bildirim.eylemMetni
            focusPolicy: Qt.NoFocus   // kısa ömürlü: odağı alıp yitirmez; klavyede Ctrl+Z
            hoverEnabled: true
            Accessible.name: text
            contentItem: Yazi {
                verticalAlignment: Text.AlignVCenter
                text: eylemDugmesi.text
                punto: 14
                agirlik: 700
                color: Tema.vurgu
            }
            background: Rectangle {
                radius: height / 2
                color: Tema.vurgu
                opacity: eylemDugmesi.down ? 0.18 : eylemDugmesi.hovered ? 0.1 : 0
                antialiasing: true
            }
            HoverHandler { cursorShape: Qt.PointingHandCursor }
            onClicked: bildirim.eylemiCalistir()
        }
    }
}

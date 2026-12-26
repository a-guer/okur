import QtQuick
import QtQuick.Effects

// Kaydırılan içeriğin kesilen kenarları yumuşak solar (okuma kâğıdının solma maskesiyle aynı yol, Okuma.qml): üstte
// kaydırılmışsa (`bosluk` px tam saydam şeritten sonra), altta sonda değilse `pay` px'te 0'dan 1'e. Kenarda yarım kalan satır sert kesilmez.
// Kullanım: Flickable/ListView'un kardeşi olarak `KenarSolmasi { hedef: liste }`. Maske hedefin üstüyle aynı yere
// oturur; hedefin katmanı yalnız içerik görünümden uzunken açılır (her karede bir doku çizimi) ve etkisi bu maskeyle
// MultiEffect'tir. Fare ve tekerlek etkilenmez.
Item {
    id: maske
    objectName: "kenarSolmasi"

    required property Flickable hedef
    property real pay: 28
    // Üst kenarda solmadan önce tam saydam şerit (px): kaydırılan yazı bir çizginin hemen altında yarım kalmasın
    // (Defter listesi: üst payı). Varsayılan 0: solma kenardan başlar.
    property real bosluk: 0

    // Yalnız içerik görünümden uzunsa.
    readonly property bool etkin: hedef.visible && hedef.contentHeight + hedef.topMargin + hedef.bottomMargin
                                                   > hedef.height + 1
    readonly property bool ustSolar: hedef.contentY > hedef.originY - hedef.topMargin + 0.5
    readonly property bool altSolar: !hedef.atYEnd

    parent: hedef.parent
    x: hedef.x
    y: hedef.y
    width: hedef.width
    height: hedef.height
    visible: false
    layer.enabled: etkin

    readonly property real oran: Math.min(0.2, pay / Math.max(1, height))
    readonly property real ustBosluk: ustSolar ? Math.min(0.3, bosluk / Math.max(1, height)) : 0
    Rectangle {
        objectName: "kenarSolmasiYolu"
        anchors.fill: parent
        gradient: Gradient {
            GradientStop { position: 0; color: maske.ustSolar ? "transparent" : "black" }
            GradientStop { position: maske.ustBosluk; color: maske.ustSolar ? "transparent" : "black" }
            GradientStop { position: maske.ustBosluk + maske.oran; color: "black" }
            GradientStop { position: 1 - maske.oran; color: "black" }
            GradientStop { position: 1; color: maske.altSolar ? "transparent" : "black" }
        }
    }

    Component {
        id: etki
        MultiEffect {
            maskEnabled: true
            maskSource: maske
            // Eşik 0.5 + yayılma 1: maske alfası çıktıya yumuşak geçer (Okuma.qml'deki gibi).
            maskThresholdMin: 0.5
            maskSpreadAtMin: 1.0
        }
    }

    Component.onCompleted: {
        hedef.layer.effect = etki
        hedef.layer.enabled = Qt.binding(() => maske.etkin)
    }
}

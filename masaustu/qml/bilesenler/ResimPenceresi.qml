import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Window
import KelamOkur

// Eklenen kitabın resmi tam ekranda (Görev 9; R12): pencereyi kaplayan opak koyu katman (temadan bağımsız, resim
// kendi renginde okunur), resim ortada pencereye sığar (küçük resim en çok 2 katına büyür), ekranın en çok 2 katı boyda
// (8192 px kenar ve önbellek sınırının yarısıyla kısılarak) çözülür (KitapResmi, ResimOnbellegi'nin iş parçacığında).
// Resmin dışına tek dokunuş kapatır; izleme dörtgeninin iki parmağı kaydırır. Yakınlaştırma 1×–6×: tekerlek ve kıstırma imlecin/parmakların
// altında, çift tık 2,5× ile sığdır arasında (Android'le aynı), + / − / 0 tuşları. Yakınken sürükleyerek ve ok tuşlarıyla
// kaydırılır; resim kenarı ortadan içeri kaçmaz. Sağ üstte RESMI_KAPAT; Esc de kapatır. `alt` altta, ortalı.
// Erişilebilirlik: resmin adı alt (yoksa RESIM), kapatma düğmesinin adı RESMI_KAPAT.
Popup {
    id: pencere
    objectName: "resimPenceresi"

    readonly property var metinler: KitapVekili.metinler
    property string yol
    property string alt
    property real olcek: 1
    property real kaymaX: 0
    property real kaymaY: 0
    readonly property real enCokOlcek: 6

    function ac(yeniYol, yeniAlt) {
        if (yeniYol.length === 0)
            return
        yol = yeniYol
        alt = yeniAlt || ""
        olcek = 1
        kaymaX = 0
        kaymaY = 0
        open()
    }
    // (px, py) sahne noktası yerinde kalarak yeni ölçek.
    function yakinlastir(yeni, px, py) {
        const o = Math.max(1, Math.min(enCokOlcek, yeni))
        if (o === olcek)
            return
        const cx = sahne.width / 2 + kaymaX, cy = sahne.height / 2 + kaymaY
        const k = o / olcek
        olcek = o
        kaymaX = (px - (px - cx) * k) - sahne.width / 2
        kaymaY = (py - (py - cy) * k) - sahne.height / 2
        sinirla()
    }
    function sinirla() {
        const mx = Math.max(0, (resim.width - sahne.width) / 2)
        const my = Math.max(0, (resim.height - sahne.height) / 2)
        kaymaX = Math.max(-mx, Math.min(mx, kaymaX))
        kaymaY = Math.max(-my, Math.min(my, kaymaY))
    }

    parent: Overlay.overlay
    x: 0
    y: 0
    width: parent ? parent.width : 0
    height: parent ? parent.height : 0
    padding: 0
    modal: true
    focus: true
    closePolicy: Popup.CloseOnEscape
    enter: Transition { NumberAnimation { property: "opacity"; from: 0; to: 1; duration: 140; easing.type: Easing.OutCubic } }
    exit: Transition { NumberAnimation { property: "opacity"; from: 1; to: 0; duration: 110 } }
    Overlay.modal: Item {}
    background: Rectangle {
        objectName: "resimKatmani"
        color: Qt.rgba(0.035, 0.043, 0.06, 1)   // opak: alttaki sayfa sızmaz
    }

    contentItem: FocusScope {
        id: icerik
        focus: true
        Accessible.role: Accessible.Dialog
        Accessible.name: pencere.alt.trim().length > 0 ? pencere.alt : pencere.metinler.RESIM
        Keys.onPressed: (olay) => {
            const adim = 48
            const k = olay.key
            if (k === Qt.Key_Plus || k === Qt.Key_Equal) pencere.yakinlastir(pencere.olcek * 1.25, sahne.width / 2, sahne.height / 2)
            else if (k === Qt.Key_Minus) pencere.yakinlastir(pencere.olcek / 1.25, sahne.width / 2, sahne.height / 2)
            else if (k === Qt.Key_0) { pencere.olcek = 1; pencere.kaymaX = 0; pencere.kaymaY = 0 }
            else if (k === Qt.Key_Left) { pencere.kaymaX += adim; pencere.sinirla() }
            else if (k === Qt.Key_Right) { pencere.kaymaX -= adim; pencere.sinirla() }
            else if (k === Qt.Key_Up) { pencere.kaymaY += adim; pencere.sinirla() }
            else if (k === Qt.Key_Down) { pencere.kaymaY -= adim; pencere.sinirla() }
            else return
            olay.accepted = true
        }

        // Resmin alanı: üstte kapatma düğmesinin şeridi, altta alt yazısı.
        Item {
            id: sahne
            objectName: "resimSahnesi"
            x: 32
            y: 72
            width: parent.width - 64
            height: parent.height - y - altSerit.height - 44   // alt yazısıyla arasında 24 px
            clip: true
            onWidthChanged: pencere.sinirla()
            onHeightChanged: pencere.sinirla()

            // Sığdırma ölçeği: çözülen resim mantıksal piksel sayılır (ekranın 2 katına dek çözülür); küçük resim en
            // çok 2 katına büyür (daha büyüğü lekeli; kullanıcı 3×'i aşınca küçük resim keskin piksel: KitapResmi.keskinMi).
            readonly property size dogal: Qt.size(resim.resimBoyutu.width, resim.resimBoyutu.height)
            readonly property real sigdir: dogal.width > 0 && dogal.height > 0
                                           ? Math.min(width / dogal.width, height / dogal.height, 2) : 1

            KitapResmi {
                id: resim
                objectName: "tamEkranResim"
                yol: pencere.yol
                olcek: pencere.olcek
                istenen: Qt.size(Math.round(Screen.width * 2), Math.round(Screen.height * 2))
                width: Math.round(sahne.dogal.width * sahne.sigdir * pencere.olcek)
                height: Math.round(sahne.dogal.height * sahne.sigdir * pencere.olcek)
                x: Math.round((sahne.width - width) / 2 + pencere.kaymaX)
                y: Math.round((sahne.height - height) / 2 + pencere.kaymaY)
                Accessible.role: Accessible.Graphic
                Accessible.name: pencere.alt.trim().length > 0 ? pencere.alt : pencere.metinler.RESIM
            }

            // Çözülemeyen resim (bozuk dosya): ortada soluk yazı.
            Text {
                objectName: "tamEkranHata"
                anchors.centerIn: parent
                visible: resim.durum === KitapResmi.Hata
                text: pencere.metinler.RESIM_GOSTERILEMIYOR
                color: Qt.rgba(1, 1, 1, 0.7)
                font.family: Tema.govdeAilesi
                font.pixelSize: 15
            }

            WheelHandler {
                objectName: "resimTekerlegi"
                acceptedDevices: PointerDevice.Mouse | PointerDevice.TouchPad
                onWheel: (olay) => {
                    // İzleme dörtgeninin iki parmağı (piksel adımlı, Ctrl'siz) kaydırır (Önizleme gibi); fare tekerleği
                    // ve Ctrl/kıstırma yakınlaştırır.
                    const piksel = olay.pixelDelta.x !== 0 || olay.pixelDelta.y !== 0
                    if (piksel && !(olay.modifiers & Qt.ControlModifier)) {
                        pencere.kaymaX += olay.pixelDelta.x
                        pencere.kaymaY += olay.pixelDelta.y
                        pencere.sinirla()
                        return
                    }
                    const d = olay.angleDelta.y !== 0 ? olay.angleDelta.y : olay.pixelDelta.y * 4
                    pencere.yakinlastir(pencere.olcek * Math.pow(1.0018, d), point.position.x, point.position.y)
                }
            }
            PinchHandler {
                id: kistirma
                target: null
                property real baslangic: 1
                onActiveChanged: if (active) baslangic = pencere.olcek
                onActiveScaleChanged: pencere.yakinlastir(baslangic * activeScale, centroid.position.x, centroid.position.y)
            }
            DragHandler {
                id: surukleme
                target: null
                enabled: pencere.olcek > 1
                property real x0: 0
                property real y0: 0
                cursorShape: active ? Qt.ClosedHandCursor : Qt.OpenHandCursor
                onActiveChanged: if (active) { x0 = pencere.kaymaX; y0 = pencere.kaymaY }
                onTranslationChanged: {
                    pencere.kaymaX = x0 + translation.x
                    pencere.kaymaY = y0 + translation.y
                    pencere.sinirla()
                }
            }
            TapHandler {
                // Resmin dışındaki koyu zemine tek dokunuş kapatır (çift dokunuşla karışmasın diye bekleyerek).
                onSingleTapped: (nokta) => {
                    const p = nokta.position
                    if (p.x < resim.x || p.x > resim.x + resim.width || p.y < resim.y || p.y > resim.y + resim.height)
                        pencere.close()
                }
                onDoubleTapped: (nokta) => {
                    if (pencere.olcek > 1.01) {
                        pencere.olcek = 1
                        pencere.kaymaX = 0
                        pencere.kaymaY = 0
                    } else {
                        pencere.yakinlastir(2.5, nokta.position.x, nokta.position.y)
                    }
                }
            }
        }

        // Sağ üst: kapat. Koyu katmanda temadan bağımsız koyu cam hap (beyaz yazı); odakta 2 px halka.
        AbstractButton {
            id: kapatDugmesi
            objectName: "resmiKapatDugmesi"
            anchors.right: parent.right
            anchors.rightMargin: 24
            y: 18
            height: 40
            leftPadding: 14
            rightPadding: 16
            text: pencere.metinler.RESMI_KAPAT
            focusPolicy: Qt.StrongFocus
            hoverEnabled: true
            Accessible.role: Accessible.Button
            Accessible.name: pencere.metinler.RESMI_KAPAT
            Keys.onReturnPressed: pencere.close()
            Keys.onEnterPressed: pencere.close()
            onClicked: pencere.close()
            contentItem: Row {
                spacing: 8
                Simge {
                    anchors.verticalCenter: parent.verticalCenter
                    ad: "kapat"
                    boyut: 16
                    renk: "white"
                }
                Text {
                    anchors.verticalCenter: parent.verticalCenter
                    text: kapatDugmesi.text
                    color: "white"
                    font.family: Tema.arayuzAilesi
                    font.pixelSize: 14
                }
            }
            background: Rectangle {
                radius: height / 2
                color: Qt.rgba(1, 1, 1, kapatDugmesi.down ? 0.24 : kapatDugmesi.hovered ? 0.18 : 0.12)
                border.width: kapatDugmesi.visualFocus ? 2 : 1
                border.color: kapatDugmesi.visualFocus ? Qt.rgba(1, 1, 1, 0.85) : Qt.rgba(1, 1, 1, 0.16)
                Behavior on color { ColorAnimation { duration: 100 } }
            }
        }
        // Yakınlık (1× değilken).
        Text {
            objectName: "resimOlcegi"
            anchors.verticalCenter: kapatDugmesi.verticalCenter
            anchors.right: kapatDugmesi.left
            anchors.rightMargin: 16
            opacity: pencere.olcek > 1.01 ? 0.75 : 0
            Behavior on opacity { NumberAnimation { duration: 120 } }
            text: Math.round(pencere.olcek * 100) + "%"
            color: "white"
            font.family: Tema.govdeAilesi
            font.pixelSize: 13
            font.features: { "tnum": 1 }
        }

        Item {
            id: altSerit
            anchors.bottom: parent.bottom
            anchors.bottomMargin: 20
            width: parent.width
            height: altYazi.visible ? altYazi.implicitHeight + 8 : 0
            Text {
                id: altYazi
                objectName: "resimAltYazisi"
                anchors.horizontalCenter: parent.horizontalCenter
                width: Math.min(720, parent.width - 64)
                visible: pencere.alt.trim().length > 0
                text: pencere.alt
                textFormat: Text.PlainText
                horizontalAlignment: Text.AlignHCenter
                wrapMode: Text.Wrap
                maximumLineCount: 4
                elide: Text.ElideRight
                color: Qt.rgba(0.93, 0.94, 0.96, 0.92)
                font.family: Tema.govdeAilesi
                font.pixelSize: 15
                lineHeight: 1.45
            }
        }
    }
}

import QtQuick
import QtQuick.Controls.Basic
import KelamOkur

// Tek cihazda açık (tasarım §5.5): Okur aynı Anytype hesabıyla başka bir cihazda açıkken bu oturum kaydetmeyen kipte
// çalışır; okuma ekranının üst çubuğunun hemen altında ince bir şerit bunu söyler ve o cihazın kapatılmasını önerir.
//   durum "kaydetmiyor": "Bu oturum kaydedilmiyor — Okur <ad> cihazında açık." + `O cihazı kapat`
//   durum "bekleniyor":  "<ad> kapatılıyor…" (üç nokta nabız atar; düğme yok)
//   durum "yanitYok":    "<ad> yanıt vermiyor (uykuda ya da çevrimdışı olabilir)." + `Yine de burada kaydet`
// Şerit 28 px: okuma ekranında üst çubuk ile kâğıt arasındaki boşluğa oturur (yerleşim kaymaz). Renk: vurgu rengi %13
// üstüne zemin; altta ince çizgi. Düğmeler odak almaz değildir: Tab ile erişilir.
Item {
    id: serit
    objectName: "kaydetmeyenKipSeridi"

    property string durum: "kaydetmiyor"
    property string cihazAdi: ""
    readonly property string metin: AnytypeVekili.kaydetmiyorMetni(durum, cihazAdi)
    readonly property string dugmeMetni: durum === "kaydetmiyor" ? "O cihazı kapat"
                                       : durum === "yanitYok" ? "Yine de burada kaydet" : ""

    signal kapatIstendi()
    signal yineDeKaydetIstendi()

    height: 28
    Accessible.role: Accessible.AlertMessage
    Accessible.name: metin

    Rectangle {
        anchors.fill: parent
        color: Tema.zemin
    }
    Rectangle {
        anchors.fill: parent
        color: Qt.rgba(Tema.vurgu.r, Tema.vurgu.g, Tema.vurgu.b, Tema.koyu ? 0.2 : 0.13)
    }
    Rectangle {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        height: Tema.kalin
        color: Qt.rgba(Tema.vurgu.r, Tema.vurgu.g, Tema.vurgu.b, 0.35)
    }

    Row {
        anchors.centerIn: parent
        spacing: 12
        height: parent.height

        Rectangle {   // durum noktası; bekleniyor'da nabız atar
            id: nokta
            objectName: "seritNoktasi"
            anchors.verticalCenter: parent.verticalCenter
            width: 8
            height: 8
            radius: 4
            color: Tema.vurgu
            antialiasing: true
            SequentialAnimation on opacity {
                running: serit.durum === "bekleniyor" && serit.visible
                loops: Animation.Infinite
                NumberAnimation { from: 1; to: 0.3; duration: 700; easing.type: Easing.InOutSine }
                NumberAnimation { from: 0.3; to: 1; duration: 700; easing.type: Easing.InOutSine }
                onStopped: nokta.opacity = 1
            }
        }
        Yazi {
            id: yazi
            objectName: "seritYazisi"
            anchors.verticalCenter: parent.verticalCenter
            text: serit.metin
            punto: 13
            agirlik: 500
            color: Tema.murekkep
        }
        Button {
            id: dugme
            objectName: "seritDugmesi"
            anchors.verticalCenter: parent.verticalCenter
            visible: serit.dugmeMetni.length > 0
            text: serit.dugmeMetni
            height: 22
            implicitHeight: 22
            implicitWidth: implicitContentWidth + leftPadding + rightPadding
            leftPadding: 10
            rightPadding: 10
            topPadding: 0
            bottomPadding: 0
            focusPolicy: Qt.TabFocus
            hoverEnabled: true
            Accessible.name: text
            onClicked: serit.durum === "yanitYok" ? serit.yineDeKaydetIstendi() : serit.kapatIstendi()
            contentItem: Yazi {
                text: dugme.text
                punto: 12
                agirlik: 700
                color: Tema.vurguYazi
                horizontalAlignment: Text.AlignHCenter
                verticalAlignment: Text.AlignVCenter
            }
            background: Item {
                Rectangle {
                    anchors.fill: parent
                    radius: Tema.yaricap / 2
                    color: Tema.vurgu
                    antialiasing: true
                }
                Rectangle {
                    anchors.fill: parent
                    radius: Tema.yaricap / 2
                    color: Tema.vurguYazi
                    opacity: dugme.down ? 0.2 : dugme.hovered ? 0.1 : 0
                    antialiasing: true
                }
                Rectangle {   // klavye odağı
                    anchors.fill: parent
                    anchors.margins: -2
                    radius: Tema.yaricap / 2 + 2
                    color: "transparent"
                    border.width: 2
                    border.color: Tema.murekkep
                    visible: dugme.visualFocus
                    antialiasing: true
                }
            }
        }
    }
}

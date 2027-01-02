import QtQuick
import KelamOkur

// Boş raf ipucu (M12, karar R22; Android'deki KitaplarimIpucu eşi): Kütüphane'de "Rafım" satırının altında, ekleme
// şeridiyle aynı cam yüzeyde sade bir satır: vurgu renginde + simgesi, ikincil renkte KITAPLARIM_BOS. Satıra basmak
// (fare, Enter/Boşluk ya da erişilebilirlik eylemi) `ekle`yi yayar ("Kitap ekle"); sağdaki × (IPUCU_KAPAT) ayrı bir
// odaktır ve ipucunu kalıcı kapatır (KitapVekili.ipucuKapat). Görünüp görünmeyeceğine Kütüphane karar verir (`acik`).
// Kapalıyken yer kaplamaz; açılıp kapanırken üst boşluğuyla birlikte yükseklik canlanır (altındaki raf onunla kayar).
// Dar alanda metin sarılır (kesilmez; Android gibi), satır metinle uzar. Odak ipucundayken kapanırsa (× ya da ilk kitap)
// `odakBirakilmali` yayılır: Kütüphane odağı "Kitap ekle"ye verir (pencere köküne düşmez).
Item {
    id: ipucu
    objectName: "kitaplarimIpucu"

    property bool acik: false
    readonly property real ustBosluk: 18
    readonly property real satirYuksekligi: Math.max(52, ipucuMetni.implicitHeight + 28)
    readonly property real acikYukseklik: ustBosluk + satirYuksekligi
    signal ekle()
    signal odakBirakilmali()

    onAcikChanged: {
        if (!acik && (satir.activeFocus || kapat.activeFocus))
            odakBirakilmali()
    }

    height: acik ? acikYukseklik : 0
    visible: height > 0
    clip: height < acikYukseklik
    opacity: acik ? 1 : 0
    Behavior on height { NumberAnimation { duration: 160; easing.type: Easing.OutCubic } }
    Behavior on opacity { NumberAnimation { duration: 160 } }

    CamPanel {
        y: ipucu.ustBosluk
        width: ipucu.width
        height: ipucu.satirYuksekligi
        yaricap: Math.min(Tema.yaricap, 14)

        Item {
            id: satir
            objectName: "kitaplarimIpucuSatiri"
            anchors.left: parent.left
            anchors.top: parent.top
            anchors.bottom: parent.bottom
            anchors.right: kapat.left
            anchors.rightMargin: 4
            activeFocusOnTab: ipucu.acik
            Accessible.role: Accessible.Button
            Accessible.name: KitapVekili.metinler.KITAPLARIM_BOS
            Accessible.description: KitapVekili.metinler.KITAP_EKLE
            Accessible.onPressAction: ipucu.ekle()
            Keys.onReturnPressed: ipucu.ekle()
            Keys.onEnterPressed: ipucu.ekle()
            Keys.onSpacePressed: ipucu.ekle()

            MouseArea {
                id: satirFare
                anchors.fill: parent
                hoverEnabled: true
                cursorShape: Qt.PointingHandCursor
                onClicked: ipucu.ekle()
            }
            Row {
                x: 18
                anchors.verticalCenter: parent.verticalCenter
                width: satir.width - 18 - 18
                spacing: 12
                Simge {
                    anchors.verticalCenter: parent.verticalCenter
                    ad: "ekle"
                    boyut: 18
                    renk: Tema.vurgu
                }
                Yazi {
                    id: ipucuMetni
                    objectName: "kitaplarimIpucuMetni"
                    anchors.verticalCenter: parent.verticalCenter
                    width: satir.width - 18 - 18 - 18 - 12   // simge 18, aralık 12
                    text: KitapVekili.metinler.KITAPLARIM_BOS
                    textFormat: Text.PlainText
                    punto: 14
                    color: satirFare.containsMouse ? Tema.murekkep : Tema.soluk
                    wrapMode: Text.Wrap
                    Behavior on color { ColorAnimation { duration: 120 } }
                }
            }
            Rectangle {   // klavye odağı
                anchors.fill: parent
                anchors.margins: 4
                radius: Math.min(Tema.yaricap, 14) - 4
                color: "transparent"
                border.width: 2
                border.color: Tema.vurgu
                visible: satir.activeFocus
                antialiasing: true
            }
        }

        Item {
            id: kapat
            objectName: "ipucuKapatDugmesi"
            anchors.right: parent.right
            anchors.rightMargin: 10
            anchors.verticalCenter: parent.verticalCenter
            width: 32
            height: 32
            activeFocusOnTab: ipucu.acik
            Accessible.role: Accessible.Button
            Accessible.name: KitapVekili.metinler.IPUCU_KAPAT
            Accessible.onPressAction: KitapVekili.ipucuKapat()
            Keys.onReturnPressed: KitapVekili.ipucuKapat()
            Keys.onEnterPressed: KitapVekili.ipucuKapat()
            Keys.onSpacePressed: KitapVekili.ipucuKapat()

            Rectangle {   // üstüne gelme / basma geri bildirimi
                anchors.fill: parent
                radius: width / 2
                color: Tema.murekkep
                opacity: kapatFare.pressed ? 0.12 : kapatFare.containsMouse ? 0.06 : 0
                antialiasing: true
            }
            Simge {
                anchors.centerIn: parent
                ad: "kapat"
                boyut: 14
                renk: kapatFare.containsMouse ? Tema.murekkep : Tema.soluk
            }
            MouseArea {
                id: kapatFare
                anchors.fill: parent
                hoverEnabled: true
                cursorShape: Qt.PointingHandCursor
                onClicked: KitapVekili.ipucuKapat()
            }
            Rectangle {   // klavye odağı
                anchors.fill: parent
                anchors.margins: -2
                radius: width / 2
                color: "transparent"
                border.width: 2
                border.color: Tema.vurgu
                visible: kapat.activeFocus
                antialiasing: true
            }
        }
    }
}

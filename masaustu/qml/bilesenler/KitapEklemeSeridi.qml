import QtQuick
import KelamOkur

// Kitap ekleme şeridi (kitap ekleme Task 9): üst çubuğun altında cam panel; "Ekleniyor: <ad> · %<oran>" (aslını
// indirirken "İndiriliyor: …"), ilerleme çubuğu ve İptal. KitapVekili.ekleme doluyken açılır, kuyruk boşalınca
// kapanır. Kapalıyken yer kaplamaz; açılıp kapanırken altındaki liste onunla kayar (yükseklik canlanır).
Item {
    id: serit
    objectName: "kitapEklemeSeridi"

    property real yanBosluk: 40
    readonly property var ekleme: KitapVekili.ekleme
    readonly property bool acik: ekleme.ad !== undefined
    readonly property real acikYukseklik: 16 + 56
    // Kapanırken son metin durur (boş şerit görünmez).
    property string ad
    property real oran: 0
    property bool indirme: false
    onEklemeChanged: {
        if (ekleme.ad === undefined)
            return
        ad = ekleme.ad
        oran = ekleme.oran
        indirme = ekleme.tur === "indirme"
    }

    height: acik ? acikYukseklik : 0
    visible: height > 0
    clip: height < acikYukseklik
    opacity: acik ? 1 : 0
    Behavior on height { NumberAnimation { duration: 160; easing.type: Easing.OutCubic } }
    Behavior on opacity { NumberAnimation { duration: 160 } }

    CamPanel {
        x: serit.yanBosluk
        y: 16
        width: serit.width - 2 * serit.yanBosluk
        height: 56
        yaricap: Math.min(Tema.yaricap, 14)

        Simge {
            id: simge
            x: 18
            anchors.verticalCenter: parent.verticalCenter
            ad: "dosya"
            boyut: 20
            renk: Tema.vurgu
        }
        Column {
            x: simge.x + simge.width + 14
            width: iptalDugmesi.x - 18 - x
            anchors.verticalCenter: parent.verticalCenter
            spacing: 7
            Yazi {
                objectName: "eklemeMetni"
                width: parent.width
                // %2 önce: dosya adındaki "%1" yer tutucu sanılmasın.
                text: {
                    const m = KitapVekili.metinler
                    const p = (serit.indirme ? m.ASIL_INDIRILIYOR : m.EKLENIYOR).split("%1")
                    return p[0] + serit.ad + p[1].replace("%2", String(Math.floor(serit.oran * 100 + 1e-9)))
                }
                punto: 14
                agirlik: 500
                elide: Text.ElideMiddle
                font.features: { "tnum": 1 }
                Accessible.role: Accessible.StatusBar
            }
            IlerlemeCubugu {
                objectName: "eklemeCubugu"
                width: parent.width
                kalinlik: 4
                deger: serit.oran
                ad: serit.indirme ? KitapVekili.metinler.ASLINI_INDIR : KitapVekili.metinler.KITAP_EKLE
            }
        }
        IkinciDugme {
            id: iptalDugmesi
            objectName: "eklemeIptalDugmesi"
            anchors.right: parent.right
            anchors.rightMargin: 10
            anchors.verticalCenter: parent.verticalCenter
            yukseklik: 36
            punto: 14
            text: KitapVekili.metinler.IPTAL
            onClicked: KitapVekili.iptal()
        }
    }
}

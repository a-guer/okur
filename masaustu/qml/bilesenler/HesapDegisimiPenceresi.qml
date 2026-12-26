import QtQuick
import QtQuick.Controls.Basic
import KelamOkur

// Hesap değişimi sorusu (Bağlan; K25, K26): girilen kod başka bir hesabın ve değişim, sunucuda olduğu bilinmeyen notları
// silecek. Henüz hiçbir şey yazılmamıştır. `metin` dolunca açılır, boşalınca yanıt üretmeden kapanır. Geri dönülemez
// olduğundan dışarı basmak yanıt sayılmaz; Esc ve Vazgeç (açılışta odakta) hesabı değiştirmez.
IletiPenceresi {
    id: pencere
    objectName: "hesapDegisimiPenceresi"

    property string metin
    property var metinler: ({})
    property bool bekliyor: false
    property string gosterilen   // kapanırken yazı kaybolmasın
    signal yanitlandi(bool degistir)

    function yanitla(degistir) {
        if (!bekliyor)
            return
        bekliyor = false
        yanitlandi(degistir)
    }

    onMetinChanged: {
        if (metin.length > 0) {
            gosterilen = metin
            bekliyor = true
            open()
        } else {
            bekliyor = false
            close()
        }
    }
    onOpened: vazgecDugmesi.forceActiveFocus()
    onAboutToHide: yanitla(false)

    closePolicy: Popup.CloseOnEscape
    baslik: metinler.hesapDegisimiBaslik || ""

    Yazi {
        objectName: "hesapDegisimiMetni"
        width: parent.width
        text: pencere.gosterilen
        textFormat: Text.PlainText
        punto: 14
        satirAraligi: 1.5
        wrapMode: Text.Wrap
    }

    dugmeler: [
        IkinciDugme {
            id: vazgecDugmesi
            objectName: "hesapDegisimiVazgecDugmesi"
            text: pencere.metinler.hesapDegisimiVazgec || ""
            punto: 14
            onClicked: {
                pencere.yanitla(false)
                pencere.close()
            }
        },
        Dugme {
            objectName: "hesapDegisimiOnayDugmesi"
            text: pencere.metinler.hesapDegisimiDegistir || ""
            renk: Tema.hata
            punto: 14
            onClicked: {
                pencere.yanitla(true)
                pencere.close()
            }
        }
    ]
}

import QtQuick
import KelamOkur

// Görünecek adın yazıldığı alan (grupla paylaşma ve Sunum pencereleri). Sınır sunucunun saydığı gibidir (kitaplik.paylasim_adi:
// en çok 40 karakter; sığdırma C++'ta, KitapVekili.paylasimAdiSigdir). objectName'ler `onEk`ten: <onEk>AdAlani, <onEk>AdGirdisi.
Rectangle {
    id: alan
    objectName: onEk + "AdAlani"

    property string onEk
    property string etiket       // ekran okuyucuya: alanın adı
    property string aciklama
    property string yerTutucu
    property bool mesgul: false
    readonly property alias metin: girdi.text
    signal duzenlendi()          // kişi yazdı (kur() yaymaz)
    signal kabul()               // Enter

    function kur(ad) {
        girdi.oncekiMetin = ""
        girdi.text = ad
    }
    function odaklan() { girdi.forceActiveFocus() }

    height: 42
    radius: Tema.yaricap
    color: Tema.yuzey
    border.width: girdi.activeFocus ? Tema.kalin + 1 : Tema.kalin
    border.color: girdi.activeFocus ? Tema.vurgu : Tema.cizgi
    opacity: mesgul ? 0.6 : 1
    antialiasing: true

    TextInput {
        id: girdi
        objectName: alan.onEk + "AdGirdisi"
        anchors.verticalCenter: parent.verticalCenter
        x: 14
        width: parent.width - 2 * x
        clip: true
        readOnly: alan.mesgul
        color: Tema.murekkep
        selectionColor: Tema.boya
        selectedTextColor: Tema.murekkep
        font.family: Tema.arayuzAilesi
        font.pixelSize: 15
        font.variableAxes: { "wght": 400 }
        selectByMouse: true
        // Ekran okuyucu odaktaki öğeyi okur: ad ve ipucu girdinin kendisinde.
        Accessible.role: Accessible.EditableText
        Accessible.name: alan.etiket
        Accessible.description: alan.aciklama
        // Sınır sunucunun saydığı gibi (maximumLength UTF-16 birimi sayardı): sığmayan düzenlemenin yalnız sığan başı
        // girer, sınırdayken yazılan reddedilir (sondaki silinmez), karakter bölünmez. NFD ad NFC'ye çevrilir.
        property string oncekiMetin: ""
        onTextChanged: {
            if (text === oncekiMetin)
                return
            const s = KitapVekili.paylasimAdiSigdir(oncekiMetin, text)
            oncekiMetin = s.metin
            if (s.metin !== text) {
                text = s.metin
                if (s.imlec >= 0)
                    cursorPosition = s.imlec
            }
        }
        onTextEdited: alan.duzenlendi()
        onAccepted: alan.kabul()
    }
    Yazi {
        anchors.verticalCenter: parent.verticalCenter
        x: girdi.x
        width: girdi.width
        visible: girdi.text.length === 0 && !girdi.preeditText
        text: alan.yerTutucu
        color: Tema.yerTutucu
        punto: 15
        elide: Text.ElideRight
    }
    MouseArea {
        anchors.fill: parent
        cursorShape: Qt.IBeamCursor
        acceptedButtons: Qt.NoButton
    }
}

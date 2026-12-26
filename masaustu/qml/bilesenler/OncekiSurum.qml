import QtQuick
import KelamOkur

// Notun saklanan eski hâli (§7.9, P25), NotBilgisi balonunda: "Önceki sürüm · <cihaz> · <tarih>" başlığı, metni ve "Kopyala".
// `metin` düzenleme metnidir, biçimiyle çizilir (işareti görünmez); seçilip ya da "Kopyala" ile (düz metin ve HTML) kopyalanır.
Column {
    id: surum
    objectName: "oncekiSurum"
    property string baslik
    property string metin
    property var palet: Tema.okuyucu
    spacing: 6

    Yazi {
        objectName: "oncekiSurumBasligi"
        width: parent.width
        wrapMode: Text.Wrap
        text: surum.baslik
        punto: 12
        agirlik: 600
        color: surum.palet.soluk
    }
    TextEdit {
        objectName: "oncekiSurumMetni"
        width: parent.width
        readOnly: true
        selectByMouse: true
        textFormat: TextEdit.RichText
        wrapMode: TextEdit.Wrap
        text: Yardimci.notHtml(surum.metin, surum.palet.soluk)
        color: surum.palet.govde
        selectionColor: surum.palet.vurguCizgisi
        selectedTextColor: surum.palet.murekkep
        font.family: Tema.arayuzAilesi
        font.pixelSize: 14
        Accessible.role: Accessible.StaticText
        Accessible.name: surum.baslik
        Accessible.description: Yardimci.notMetni(surum.metin)
    }
    GosterBaglantisi {
        objectName: "oncekiSurumKopyala"
        palet: surum.palet
        text: "Kopyala"
        Accessible.role: Accessible.Button
        Accessible.name: "Önceki sürümü kopyala"
        onClicked: {
            Yardimci.notuKopyala(surum.metin)
            Bildirim.goster("Önceki sürüm kopyalandı")
        }
    }
}

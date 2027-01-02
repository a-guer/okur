import QtQuick
import QtQuick.Controls.Basic
import KelamOkur

// Başlığı/yazarı düzenleme penceresi (S20, S39; Aşama 3 Görev 13): EPUB/TXT kitabının kendi görünümündeki başlığı ve
// yazarı. Alanlar kaydın adıyla dolu; her biri en çok 200 karakter (sunucunun saydığı gibi; sığdırma C++'ta, karakter
// bölünmeden). Boş bırakılan alan kitabın dosyadaki bilgisine döner (BILGI_IPUCU). Değişmeyen bilgi sunucuya gitmez.
// Kaydet, KitapVekili.bilgiBitti gelene dek meşguldür (meşgul durumu vekilde: pencere kapanıp açılsa da görünür; çift
// istek yok, Esc ve dışarı basmak kapatmaz). Başarıda kapanır; hata pencerenin içinde söylenir, yazılanlar durur.
// Klavye: açılınca başlık alanı; sekme sırası başlık → yazar → Vazgeç → Kaydet; alanda Enter kaydeder, Esc vazgeçer;
// odaktaki düğmede Enter düğmenin işini yapar. Görünüm öbür soru pencereleri gibi (IletiPenceresi, cam).
IletiPenceresi {
    id: pencere
    objectName: "bilgiPenceresi"

    readonly property var metinler: KitapVekili.metinler
    property var kitap: ({})       // kart menüsündeki kitap: {kimlik, baslik, yazar, ...}
    property string hata: ""
    property string ilkBaslik: ""
    property string ilkYazar: ""
    readonly property bool mesgul: kitap.kimlik !== undefined && KitapVekili.bilgiYazilanlar.indexOf(kitap.kimlik) >= 0

    // Kaydın kendi adı (kart başlığı aynıdır; kayıt yoksa kartınki).
    function kaydi(kimlik) {
        for (const k of KitapVekili.kitaplar)
            if (k.kimlik === kimlik)
                return k
        return null
    }
    function ac(yeniKitap) {
        kitap = yeniKitap
        hata = ""
        const k = kaydi(yeniKitap.kimlik)
        ilkBaslik = k ? k.baslik || "" : yeniKitap.baslik || ""
        ilkYazar = k ? k.yazar || "" : yeniKitap.yazar || ""
        baslikGirdisi.oncekiMetin = ""
        baslikGirdisi.text = ilkBaslik
        yazarGirdisi.oncekiMetin = ""
        yazarGirdisi.text = ilkYazar
        open()
    }
    function kaydet() {
        if (mesgul || !opened)
            return
        if (baslikGirdisi.text === ilkBaslik && yazarGirdisi.text === ilkYazar) {
            close()   // değişen bir şey yok: istek gönderilmez
            return
        }
        hata = ""
        KitapVekili.bilgiYaz(kitap.kimlik, baslikGirdisi.text, yazarGirdisi.text)
    }

    kapatilabilir: !mesgul
    baslik: metinler.BILGI_DUZENLE
    onOpened: {
        baslikGirdisi.forceActiveFocus()
        baslikGirdisi.selectAll()
    }

    Connections {
        target: KitapVekili
        function onBilgiBitti(kimlik, hataMetni) {
            if (!pencere.opened || kimlik !== pencere.kitap.kimlik)
                return
            if (hataMetni.length === 0)
                pencere.close()
            else
                pencere.hata = hataMetni
        }
    }

    Alan {
        id: baslikAlani
        etiketAdi: "bilgiBaslikEtiketi"
        etiket: pencere.metinler.BASLIK_ALANI
        girdi: baslikGirdisi
        Girdi {
            id: baslikGirdisi
            objectName: "bilgiBaslikGirdisi"
            ad: pencere.metinler.BASLIK_ALANI
            KeyNavigation.tab: yazarGirdisi
            KeyNavigation.backtab: kaydetDugmesi
        }
    }
    Alan {
        id: yazarAlani
        etiketAdi: "bilgiYazarEtiketi"
        etiket: pencere.metinler.YAZAR_ALANI
        girdi: yazarGirdisi
        Girdi {
            id: yazarGirdisi
            objectName: "bilgiYazarGirdisi"
            ad: pencere.metinler.YAZAR_ALANI
            KeyNavigation.tab: vazgecDugmesi
            KeyNavigation.backtab: baslikGirdisi
        }
    }
    Yazi {
        objectName: "bilgiIpucu"
        width: parent.width
        text: pencere.metinler.BILGI_IPUCU
        punto: 12
        satirAraligi: 1.4
        color: Tema.soluk
        wrapMode: Text.Wrap
    }
    Yazi {
        id: hataMetni
        objectName: "bilgiHataMetni"
        width: parent.width
        visible: pencere.hata.length > 0
        text: pencere.hata
        textFormat: Text.PlainText
        punto: 13
        satirAraligi: 1.4
        color: Tema.hata
        wrapMode: Text.Wrap
        Accessible.role: Accessible.AlertMessage
        Accessible.name: text
    }

    dugmeler: [
        IkinciDugme {
            id: vazgecDugmesi
            objectName: "bilgiVazgecDugmesi"
            text: pencere.metinler.VAZGEC
            punto: 14
            kapali: pencere.mesgul
            KeyNavigation.tab: kaydetDugmesi
            KeyNavigation.backtab: yazarGirdisi
            Keys.onReturnPressed: pencere.close()
            Keys.onEnterPressed: pencere.close()
            onClicked: pencere.close()
        },
        Dugme {
            id: kaydetDugmesi
            objectName: "bilgiKaydetDugmesi"
            text: pencere.metinler.KAYDET
            simge: pencere.mesgul ? "esitle" : "tamam"
            simgeBoyu: 16
            simgeDonuyor: pencere.mesgul
            mesgul: pencere.mesgul
            punto: 14
            kapali: pencere.mesgul
            KeyNavigation.tab: baslikGirdisi
            KeyNavigation.backtab: vazgecDugmesi
            Keys.onReturnPressed: pencere.kaydet()
            Keys.onEnterPressed: pencere.kaydet()
            onClicked: pencere.kaydet()
        }
    ]

    // Etiket ve 42 px alan (PaylasPenceresi'nin ad alanı gibi): odakta vurgu renginde kalın kenar.
    component Alan: Column {
        id: alan
        property string etiket
        property string etiketAdi
        property Item girdi
        default property alias icerik: kutu.data
        width: parent.width
        spacing: 6
        Yazi {
            objectName: alan.etiketAdi
            width: parent.width
            text: alan.etiket
            punto: 13
            agirlik: 600
            wrapMode: Text.Wrap
            Accessible.ignored: true   // ad girdinin kendisinde
        }
        Rectangle {
            id: kutu
            readonly property bool odakta: alan.girdi !== null && alan.girdi.activeFocus
            width: parent.width
            height: 42
            radius: Tema.yaricap
            color: Tema.yuzey
            border.width: odakta ? Tema.kalin + 1 : Tema.kalin
            border.color: odakta ? Tema.vurgu : Tema.cizgi
            opacity: pencere.mesgul ? 0.6 : 1
            antialiasing: true
            MouseArea {
                anchors.fill: parent
                cursorShape: Qt.IBeamCursor
                acceptedButtons: Qt.NoButton
            }
        }
    }

    // Sınır sunucunun saydığı gibi (maximumLength UTF-16 birimi sayardı): sığmayan düzenlemenin yalnız sığan başı
    // girer, sınırdayken yazılan reddedilir, karakter bölünmez; NFD yazı NFC'ye çevrilir. Yön içerikten (Arapça/Farsça
    // başlık sağa dayanır).
    component Girdi: TextInput {
        id: girdi
        property string ad
        property string oncekiMetin: ""
        anchors.verticalCenter: parent.verticalCenter
        x: 14
        width: parent.width - 2 * x
        clip: true
        readOnly: pencere.mesgul
        activeFocusOnTab: true
        color: Tema.murekkep
        selectionColor: Tema.boya
        selectedTextColor: Tema.murekkep
        font.family: Tema.arayuzAilesi
        font.pixelSize: 15
        font.variableAxes: { "wght": 400 }
        selectByMouse: true
        // Ekran okuyucu odaktaki öğeyi okur: ad ve ipucu girdinin kendisinde.
        Accessible.role: Accessible.EditableText
        Accessible.name: ad
        Accessible.description: pencere.metinler.BILGI_IPUCU
        onTextChanged: {
            if (text === oncekiMetin)
                return
            const s = KitapVekili.bilgiAlaniSigdir(oncekiMetin, text)
            oncekiMetin = s.metin
            if (s.metin !== text) {
                text = s.metin
                if (s.imlec >= 0)
                    cursorPosition = s.imlec
            }
        }
        onTextEdited: pencere.hata = ""
        onAccepted: pencere.kaydet()
    }
}

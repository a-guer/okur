import QtQuick
import QtQuick.Controls.Basic
import KelamOkur

// Eklenen kitabın dış bağlantısı için onay (plan R8, R16; Görev 9). Öbür soru pencereleri gibi (IletiPenceresi: cam panel,
// koyulaşan arka, Esc ve dışarı basmak kapatır). Başlık BAGLANTI_BASLIK, metin BAGLANTI_METNI (mailto'da
// BAGLANTI_METNI_EPOSTA: e-posta uygulaması açılır); altında gidilecek ana
// makine ayrı satırda, kalın (kullanıcı bilgisi ve kapı atılmış, ACE: "https://iyi.com@kotu.com/" → "kotu.com"; mailto'da
// alıcılar), sonra tam adres gömük bir kutuda: kısaltılmaz, satır sonunda her yerden bölünür, seçilip kopyalanabilir
// (uzunsa kutu kayar). [Vazgeç] [Aç]. Enter Aç'tır (Vazgeç odaktaysa Vazgeç), Tab düğmeler arasında gezer.
// Adresin ana makinesinde IDNA sürümlerinin farklı okuduğu harf varsa (ß, ς, ZWNJ…; Android'le aynı kural) Aç yoktur,
// nedeni BAGLANTI_ACILMAZ söyler. Tarayıcı açılamazsa pencere açık kalır, BAGLANTI_ACILAMADI görünür.
// ac(adres): kural geçmeyen adreste pencere açılmaz, false döner (bağlantı düz metin gibi davranır).
IletiPenceresi {
    id: pencere
    objectName: "disBaglantiPenceresi"

    readonly property var metinler: KitapVekili.metinler
    property string adres
    property string anaMakine
    property bool acilabilir: false
    property bool acilamadi: false

    function ac(yeniAdres) {
        const b = KitapVekili.baglantiBilgisi(yeniAdres)
        if (!b.guvenli)
            return false
        adres = yeniAdres
        anaMakine = b.anaMakine
        acilabilir = b.acilabilir
        acilamadi = false
        adresKaydirma.contentY = 0
        open()
        return true
    }
    function tarayicidaAc() {
        if (!acilabilir)
            return
        if (KitapVekili.disBaglantiAc(adres))
            close()
        else
            acilamadi = true
    }

    baslik: metinler.BAGLANTI_BASLIK
    width: Math.min(520, parent ? parent.width - 32 : 520)
    // Enter'ın yeri odaktır; odak halkası yalnız Tab'la görünür (öbür pencereler gibi).
    onOpened: (acilabilir ? acDugmesi : vazgecDugmesi).forceActiveFocus()

    Yazi {
        objectName: "baglantiMetni"
        width: parent.width
        text: /^mailto:/i.test(pencere.adres) ? pencere.metinler.BAGLANTI_METNI_EPOSTA : pencere.metinler.BAGLANTI_METNI
        punto: 14
        satirAraligi: 1.5
        wrapMode: Text.Wrap
    }

    Row {
        objectName: "baglantiAnaMakinesiSatiri"
        width: parent.width
        spacing: 8
        Simge {
            id: anaMakineSimgesi
            anchors.verticalCenter: parent.verticalCenter
            ad: "kalkan"
            boyut: 16
            renk: pencere.acilabilir ? Tema.vurgu : Tema.hata
        }
        Yazi {
            objectName: "baglantiAnaMakinesi"
            anchors.verticalCenter: parent.verticalCenter
            width: parent.width - anaMakineSimgesi.width - parent.spacing
            text: pencere.anaMakine
            textFormat: Text.PlainText
            punto: 15
            agirlik: 600
            color: Tema.murekkep
            wrapMode: Text.WrapAnywhere
            Accessible.role: Accessible.StaticText
            Accessible.name: text
        }
    }

    Rectangle {
        id: adresKutusu
        objectName: "baglantiAdresKutusu"
        width: parent.width
        height: Math.min(adresYazisi.implicitHeight, 132) + 20
        radius: 8
        color: Tema.icYuzey
        border.width: Tema.kalin
        border.color: Tema.yumusakCizgi
        Flickable {
            id: adresKaydirma
            anchors.fill: parent
            anchors.margins: 10
            contentWidth: width
            contentHeight: adresYazisi.implicitHeight
            clip: contentHeight > height
            interactive: contentHeight > height
            boundsBehavior: Flickable.StopAtBounds
            TextEdit {
                id: adresYazisi
                objectName: "baglantiAdresi"
                width: adresKaydirma.width
                text: pencere.adres
                textFormat: TextEdit.PlainText
                readOnly: true
                selectByMouse: true
                selectByKeyboard: true
                activeFocusOnPress: true
                wrapMode: TextEdit.WrapAnywhere
                color: Tema.murekkep
                selectionColor: Tema.vurgu
                selectedTextColor: Tema.vurguYazi
                font.family: Tema.arayuzAilesi
                font.pixelSize: 13
                Accessible.role: Accessible.EditableText
                Accessible.name: pencere.adres
                Accessible.readOnly: true
                // Adresi seçerken de Enter Aç'tır (açılabiliyorsa).
                Keys.onReturnPressed: pencere.tarayicidaAc()
                Keys.onEnterPressed: pencere.tarayicidaAc()
            }
            ScrollIndicator.vertical: ScrollIndicator { visible: adresKaydirma.interactive }
        }
    }

    Yazi {
        objectName: "baglantiAcilmazMetni"
        visible: !pencere.acilabilir && text.length > 0
        width: parent.width
        text: pencere.metinler.BAGLANTI_ACILMAZ || ""
        punto: 13
        satirAraligi: 1.45
        color: Tema.hata
        wrapMode: Text.Wrap
    }
    Yazi {
        objectName: "baglantiAcilamadiMetni"
        visible: pencere.acilamadi
        width: parent.width
        text: pencere.metinler.BAGLANTI_ACILAMADI || ""
        punto: 13
        satirAraligi: 1.45
        color: Tema.hata
        wrapMode: Text.Wrap
    }

    dugmeler: [
        IkinciDugme {
            id: vazgecDugmesi
            objectName: "baglantiVazgecDugmesi"
            text: pencere.metinler.VAZGEC
            punto: 14
            onClicked: pencere.close()
            Keys.onReturnPressed: pencere.close()
            Keys.onEnterPressed: pencere.close()
        },
        Dugme {
            id: acDugmesi
            objectName: "baglantiAcDugmesi"
            visible: pencere.acilabilir
            text: pencere.metinler.BAGLANTI_AC
            punto: 14
            onClicked: pencere.tarayicidaAc()
            Keys.onReturnPressed: pencere.tarayicidaAc()
            Keys.onEnterPressed: pencere.tarayicidaAc()
        }
    ]
}

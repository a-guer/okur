import QtQuick
import QtQuick.Controls.Basic
import KelamOkur

// "Okuma sürelerimi paylaş" ve "Hata özetlerini gönder" izni (Main.qml; kayıt tasarımı §5, telefonun KayitOnayPenceresi). İki
// anahtar da kapalı başlar. Yalnız "Tamam" yanıttır: anahtarların o anki hâli seçim olur ve pencere bu hesaba bir daha gelmez.
// Esc ve dışarı basmak yanıt değildir (oynatılmış anahtar sayılmaz): sonraki açılışta yeniden sorulur, en çok üç kez. Raporlar
// yanıtı beklemez. Başka bir pencere açıkken açılmaz, o kapanınca açılır. "Tamam" hep görünür; sığmayan metin kayar.
IletiPenceresi {
    id: pencere
    objectName: "kayitOnayPenceresi"

    // Main.qml: kapı "uygulama", okuma ekranı açık değil ve öbür bildirimler beklemiyor.
    property bool etkin: true
    // Sorulacak hesap (yoksa boş).
    property string soran: KayitPaylasimi.soran
    readonly property bool gerekli: etkin && soran !== ""
    readonly property var metinler: KayitPaylasimi.metinler
    // Overlay, herhangi bir pencere açıkken görünür.
    readonly property bool yerBos: parent !== null && !parent.visible

    property string hesap       // pencerenin açıldığı hesap: yanıt onundur
    property bool sure: false
    property bool hata: false
    property bool sonuclandi: false   // yanıtlandı, kapatıldı ya da kendiliğinden kapandı

    function uygula() {
        if (visible) {   // açılış geçişi sürerken de
            if (!sonuclandi && (!gerekli || soran !== hesap)) {
                sonuclandi = true
                // Geçişsiz: geçişin sonunda Popup odağı pencerenin köküne verir, bu arada açılan okuma ekranı tuşlarını yitirirdi.
                const cikis = exit
                exit = null
                close()
                exit = cikis
            }
        } else if (gerekli && yerBos) {
            hesap = soran
            sure = false
            hata = false
            sonuclandi = false
            govdeKaydirici.contentY = 0
            open()
        }
    }
    onGerekliChanged: uygula()
    onSoranChanged: uygula()
    onYerBosChanged: uygula()
    Component.onCompleted: uygula()
    onAboutToHide: {
        if (!sonuclandi) {
            sonuclandi = true
            KayitPaylasimi.kapatildi(hesap)
        }
    }
    onClosed: uygula()   // bu arada başka hesap bağlandıysa ona kendi penceresi

    baslik: metinler.baslik
    kapatilabilir: true

    Flickable {
        id: govdeKaydirici
        objectName: "kayitOnayGovdeKaydirici"
        readonly property real enCok: pencere.parent
            ? pencere.parent.height - 32 - pencere.cerceveYuksekligi : govde.implicitHeight
        readonly property bool kayar: govde.implicitHeight > height + 0.5
        width: parent.width + 22   // çubuk sağ iç boşlukta
        height: Math.min(govde.implicitHeight, Math.max(48, enCok))
        contentWidth: width
        contentHeight: govde.implicitHeight
        clip: kayar
        interactive: kayar
        boundsBehavior: Flickable.StopAtBounds
        ScrollBar.vertical: ScrollBar {
            policy: govdeKaydirici.kayar ? ScrollBar.AlwaysOn : ScrollBar.AlwaysOff
        }

        Column {
            id: govde
            width: govdeKaydirici.width - 22
            spacing: 18

            Metin { objectName: "kayitOnayGirisi"; text: pencere.metinler.giris }
            Satir {
                ad: "kayitOnaySure"
                baslik: pencere.metinler.sure
                aciklama: pencere.metinler.sureMetni
                acik: pencere.sure
                onIstendi: (ac) => pencere.sure = ac
            }
            Satir {
                ad: "kayitOnayHata"
                baslik: pencere.metinler.hata
                aciklama: pencere.metinler.hataMetni
                acik: pencere.hata
                onIstendi: (ac) => pencere.hata = ac
            }
            Metin { objectName: "kayitOnaySonra"; text: pencere.metinler.sonra }
        }
    }
    KenarSolmasi {
        hedef: govdeKaydirici
        pay: 48
    }

    dugmeler: Dugme {
        objectName: "kayitOnayTamamDugmesi"
        text: pencere.metinler.tamam
        punto: 14
        onClicked: {
            pencere.sonuclandi = true
            KayitPaylasimi.yanitla(pencere.hesap, pencere.sure, pencere.hata)
            pencere.close()
            if (KayitPaylasimi.sureKaydedilemedi || KayitPaylasimi.hataKaydedilemedi)
                Bildirim.goster(KayitPaylasimi.metinler.kaydedilemedi, 4000)
        }
    }

    component Metin: Yazi {
        width: parent.width
        punto: 14
        satirAraligi: 1.5
        wrapMode: Text.Wrap
        color: Tema.murekkep
    }

    component Satir: Item {
        id: satir
        property string ad
        property string baslik
        property string aciklama
        property bool acik: false
        signal istendi(bool ac)

        width: parent.width
        height: Math.max(anahtar.height, sutun.height)
        Column {
            id: sutun
            width: parent.width - anahtar.width - 16
            spacing: 6
            Yazi {
                objectName: satir.ad + "Adi"
                width: parent.width
                text: satir.baslik
                punto: 15
                agirlik: 600
                wrapMode: Text.Wrap
            }
            Yazi {
                objectName: satir.ad + "Metni"
                width: parent.width
                text: satir.aciklama
                punto: 13
                satirAraligi: 1.45
                color: Tema.soluk
                wrapMode: Text.Wrap
            }
        }
        Anahtar {
            id: anahtar
            objectName: satir.ad + "Anahtari"
            anchors.right: parent.right
            acik: satir.acik
            Accessible.name: satir.baslik
            Accessible.description: satir.aciklama
            onIstendi: (ac) => satir.istendi(ac)
            // Sekmeyle gelinen anahtar görünür alana kayar.
            onActiveFocusChanged: {
                if (activeFocus && govdeKaydirici.kayar)
                    govdeKaydirici.contentY = Math.max(0, Math.min(satir.y, govdeKaydirici.contentHeight - govdeKaydirici.height))
            }
        }
    }
}

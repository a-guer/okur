import QtQuick
import QtQuick.Controls.Basic
import KelamOkur

// Bir kerelik hesap bildirimi (Main.qml): güncel onay metninden önce bağlanmış kurulumda (BaglanDenetleyici
// .hesapBildirimiBekliyor) metnin özeti gösterilir: bu bilgisayar da Takip'e rapor gönderir (orman, plan durumu, okuma
// süreleri, not paylaşımı açıksa şifreli notlar; yalnız eşitleme açıkken). Plan bildirimini de görmemiş kuruluma
// (Ayarlar.hesapOnaySurumu 0) plan sorgusu da anlatılır. Altında "Notlarımı da sorumlumla paylaş" anahtarı (kapalı
// başlar: güncelleyen kurulum notlarını telefonda kapatmış olabilir; final inceleme I2) ve canlı paylaşım sorusu: "Aç"
// canlı paylaşımı açar, "Şimdi değil", Esc ve dışarı basmak kapalı bırakır; hepsi anahtarın hâlini ve sürümü yazar
// (hesapBildirimiYanitla), bildirim bir daha gelmez. Takip'e raporlar (notlar, canlı durum dahil) yanıta kadar bekler
// (OrmanRaporcu). Kapı değişip gereksiz kalınca kendiliğinden kapanırsa ya da uygulama bildirim açıkken kapanırsa
// (pencere ve Popup yıkılır) yanıtlanmış sayılmaz: hiçbir şey yazılmaz, bildirim sonraki açılışta yeniden gelir.
// Görünüm öbür soru pencereleri gibi (IletiPenceresi: cam panel, iki temada).
IletiPenceresi {
    id: pencere
    objectName: "hesapOnayPenceresi"

    property BaglanDenetleyici denetleyici
    // Main.qml: kapı "uygulama" iken ve sözlük bildirimi beklemiyorken (iki pencere üst üste açılmasın).
    property bool etkin: true
    // Sınamalar bağlı hesap kurmadan açabilsin diye ayrı özellik; varsayılan denetleyiciden.
    property bool bekliyor: denetleyici ? denetleyici.hesapBildirimiBekliyor : false
    readonly property bool gerekli: etkin && bekliyor
    readonly property var metinler: denetleyici ? denetleyici.metinler : ({})
    // Açılırken belirlenir: yanıt sürümü yazınca paragraf kapanma sırasında kaybolmasın.
    property bool planMetniGerekli: false
    property bool kendiligindenKapandi: false
    property bool yanitlandi: false
    // Not paylaşımı anahtarı: yalnız yanıtla yazılır.
    property bool notlariPaylas: false

    function uygula() {
        if (gerekli && !opened) {
            planMetniGerekli = Ayarlar.hesapOnaySurumu < 1
            yanitlandi = false
            notlariPaylas = false
            open()
        } else if (!gerekli && opened) {
            kendiligindenKapandi = true
            close()
        }
    }
    function yanitla(canliAc) {
        yanitlandi = true
        if (denetleyici)
            denetleyici.hesapBildirimiYanitla(canliAc, notlariPaylas)
        close()
    }
    onGerekliChanged: uygula()
    Component.onCompleted: uygula()
    onClosed: {
        // Esc ve dışarı basmak "Şimdi değil" sayılır.
        if (!kendiligindenKapandi && !yanitlandi && denetleyici)
            denetleyici.hesapBildirimiYanitla(false, notlariPaylas)
        kendiligindenKapandi = false
    }

    baslik: metinler.hesapBildirimiBaslik || ""
    kapatilabilir: true

    // Gövde (açıklama, plan paragrafı, not anahtarı) pencereye sığmazsa yalnız o kayar; karar sorusu ("Şu an okuduğun
    // kitabı da paylaşmak ister misin?") ve açıklaması kaymaz, hep düğmelerin hemen üstünde durur: "Aç" neyi açtığını
    // söyleyen soruyla birlikte görünür. Sığarsa kaydırma, çubuk ve solma yok; görünüm öncekiyle aynı. Kayarken alt
    // kenar KenarSolmasi ile yumuşak solar (içerik panele, iki temada da panelin kendi rengine karışır).
    Flickable {
        id: govdeKaydirici
        objectName: "hesapOnayGovdeKaydirici"
        // Gövdeye kalan: pencere (16 px kenar payıyla) − panelin çerçevesi − karar bölümü ve aralar (12 + 12).
        readonly property real enCok: pencere.parent
            ? pencere.parent.height - 32 - pencere.cerceveYuksekligi - 24 - kararAyiraci.height - kararBolumu.height
            : govde.implicitHeight
        readonly property bool kayar: govde.implicitHeight > height + 0.5
        width: parent.width + 22   // çubuk sağ iç boşlukta
        height: Math.min(govde.implicitHeight, Math.max(96, enCok))
        contentWidth: width
        contentHeight: govde.implicitHeight
        clip: kayar
        interactive: kayar
        boundsBehavior: Flickable.StopAtBounds
        ScrollBar.vertical: ScrollBar {
            objectName: "hesapOnayKaydirmaCubugu"
            policy: govdeKaydirici.kayar ? ScrollBar.AlwaysOn : ScrollBar.AlwaysOff
        }

        Column {
            id: govde
            width: govdeKaydirici.width - 22
            spacing: 12

            Yazi {
                objectName: "hesapOnayMetni"
                width: parent.width
                text: pencere.metinler.hesapBildirimiMetni || ""
                punto: 14
                satirAraligi: 1.5
                wrapMode: Text.Wrap
                color: Tema.murekkep
            }

            Yazi {
                objectName: "hesapOnayPlanMetni"
                width: parent.width
                visible: pencere.planMetniGerekli
                text: pencere.metinler.hesapBildirimiPlanMetni || ""
                punto: 14
                satirAraligi: 1.5
                wrapMode: Text.Wrap
                color: Tema.murekkep
            }

            // Not paylaşımı anahtarı ve canlı paylaşım sorusu: metinden ve birbirinden ince çizgilerle ayrılır
            // (anahtar satırı Ayarlar › Eşitleme'deki paylaşım satırları gibi).
            Ayirac {}

            Item {
                width: parent.width
                height: Math.max(notAnahtari.height, notSutunu.height)
                Column {
                    id: notSutunu
                    width: parent.width - notAnahtari.width - 16
                    spacing: 6   // canlı paylaşım sorusuyla aynı
                    Yazi {
                        objectName: "hesapOnayNotAdi"
                        width: parent.width
                        text: pencere.metinler.hesapBildirimiNotAnahtari || ""
                        punto: 15
                        agirlik: 600
                        wrapMode: Text.Wrap
                    }
                    Yazi {
                        objectName: "hesapOnayNotMetni"
                        width: parent.width
                        text: pencere.metinler.hesapBildirimiNotMetni || ""
                        punto: 13
                        satirAraligi: 1.45
                        color: Tema.soluk
                        wrapMode: Text.Wrap
                    }
                }
                Anahtar {
                    id: notAnahtari
                    objectName: "hesapOnayNotAnahtari"
                    anchors.right: parent.right
                    acik: pencere.notlariPaylas
                    Accessible.name: pencere.metinler.hesapBildirimiNotAnahtari || ""
                    onIstendi: (ac) => pencere.notlariPaylas = ac
                }
            }
        }
    }
    // 48 px: kesim paragraf arasındaki boşluğa düşse de üstteki satır solar, "aşağıda devamı var" okunur.
    KenarSolmasi {
        hedef: govdeKaydirici
        pay: 48
    }

    Ayirac { id: kararAyiraci }

    Column {
        id: kararBolumu
        objectName: "hesapOnayKararBolumu"
        width: parent.width
        spacing: 6
        Yazi {
            objectName: "hesapOnayCanliSorusu"
            width: parent.width
            text: pencere.metinler.hesapBildirimiCanliSoru || ""
            punto: 15
            agirlik: 600
            wrapMode: Text.Wrap
        }
        Yazi {
            objectName: "hesapOnayCanliMetni"
            width: parent.width
            text: pencere.metinler.hesapBildirimiCanliMetni || ""
            punto: 13
            satirAraligi: 1.45
            color: Tema.soluk
            wrapMode: Text.Wrap
        }
    }

    dugmeler: [
        IkinciDugme {
            objectName: "hesapOnaySimdiDegilDugmesi"
            text: pencere.metinler.hesapBildirimiSimdiDegil || ""
            punto: 14
            onClicked: pencere.yanitla(false)
        },
        Dugme {
            objectName: "hesapOnayAcDugmesi"
            text: pencere.metinler.hesapBildirimiAc || ""
            punto: 14
            onClicked: pencere.yanitla(true)
        }
    ]

    // İçerik sütununun 12 px aralığıyla çizginin iki yanında 26 px (önceki görünüm).
    component Ayirac: Column {
        width: parent.width
        topPadding: 14
        bottomPadding: 14
        Rectangle {
            width: parent.width
            height: Tema.kalin
            color: Tema.cizgi
        }
    }
}

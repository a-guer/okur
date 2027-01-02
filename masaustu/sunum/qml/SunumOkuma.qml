import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Effects
import QtQuick.Layouts
import KelamOkur
import OkurSunum

// Sunum'un okuma ekranı: Okur'un tek sayfalık okuma ekranının (KelamOkur Okuma.qml) aynı ölçü ve renklerle sade hâli.
// Kitap açılır, sayfa çevrilir, kelimeye basınca (ya da bir söz sürükleyip seçince) mana paneli, oradan büyük pencere açılır.
// Not, vurgu, yer imi, Defter, Anytype, süre ve "kaldığın yer" yok: hiçbiri burada kurulmaz (SunumTurleri.h).
//
// Seçili kişilerin izleri kâğıttadır: renkleri metnin arkasında (KisiKatmani), @isim etiketleri sol boşlukta
// (KisiEtiketleri). Etiketten açılan not SunumNotPaneli'nde, kelime mana panelindedir; ikisi aynı yerde durur. Metindeki
// kelimeye basmak her zaman manasını açar, o yerdeki notlar panelin üstünden açılır. Kişi görünmez olunca izinin paneli
// kapanır.
//
// Klavye: ← PgUp önceki; → PgDn sonraki; Boşluk / Üst+Boşluk görünüm kadar (sonda sayfa çevrilir); ↑ ↓ satır; Home End
// kitap başı/sonu; Ctrl+F bu kitapta ara. Esc: önce panel, sonra kitaplığa dönüş.
FocusScope {
    id: ekran
    objectName: "okumaEkrani"          // Gezgin.okumaUstte: sözlük nabzı ve zeminin okuma teması buna bakar

    property string kitap
    property var hedef: null           // {bolum, ham, uzunluk, iz}: burada aç (arama sonucu, kişinin izi)
    readonly property bool okumaCercevesi: true
    readonly property alias okuyucu: oku
    readonly property alias lugat: lugat
    readonly property alias buyukPencere: buyukPencereOgesi
    readonly property var palet: oku.risale ? Tema.okuyucuRisale : Tema.okuyucu
    readonly property bool panelAcik: lugat.acik || notPaneli.acik
    readonly property bool kisilerVar: SunumVerisi.kisiler.seciliSayisi > 0
    property var kelimeIzi: null       // mana paneli bu izden açıldı {kimlik, kitap, anahtar}; iz kalkınca panel kapanır
    property var bekleyenIz: null      // gidilen yer dizilince açılacak iz {kimlik, anahtar, bolum}
    readonly property real lugatGenislik: Math.max(360, Math.min(440, Math.round(width * 0.25)))
    readonly property real lugatX: width - 28 - lugatGenislik
    readonly property rect kagitAlani: {
        const sag = panelAcik ? Math.min(kagit.x + kagit.width, lugatPaneli.x - 8) : kagit.x + kagit.width
        return Qt.rect(kagit.x, kagit.y, Math.max(0, sag - kagit.x), kagit.height)
    }

    focus: true

    function geri() { Gezgin.geri() }
    function ekranda(oge, r) { return oge.mapToItem(ekran, r.x, r.y, r.width, r.height) }
    function kelimeAc(dokunus) {
        oku.secimTemizle()
        ekran.forceActiveFocus()
        manaAc(dokunus, null)
    }
    // Mana paneli. Not paneli açıksa yerini alır (önce açılır: kâğıt yerinden oynamaz).
    function manaAc(dokunus, iz) {
        kelimeIzi = iz ? { kimlik: iz.kimlik, kitap: oku.kitap, anahtar: iz.anahtar } : null
        manaYeri = { bolum: dokunus.bolum, bas: dokunus.bas, son: dokunus.son }
        lugatPaneli.izler = []
        manaIzleriniBul()
        lugat.ac(oku, dokunus)
        notPaneli.kapat()
    }
    property var manaYeri: null
    // Yer görünen sayfada değilse (sayfa çevrildi) bilinen izler durur, yalnız düşenler çıkar.
    function manaIzleriniBul() {
        const l = manaYeri ? yerdekiler(manaYeri) : []
        lugatPaneli.izler = l.length > 0 ? l : duranlar(lugatPaneli.izler)
    }
    // Görünen sayfada bölüm aralığına değen izler. Ofset bölüme özgüdür: başka bölümün izleri karışmaz.
    function yerdekiler(yer) {
        return yer.son > yer.bas && yer.bolum === oku.bolum ? katman.aralikIzleri(yer.bas, yer.son) : []
    }
    function duranlar(izler) { return izler.filter(i => SunumVerisi.iz(i.kimlik, oku.kitap, i.anahtar).anahtar !== undefined) }
    // Kişinin izi: notu not panelinde; baktığı kelime seçilir ve manası açılır.
    function izAc(iz) {
        if (iz.tur === "kelime") {
            oku.secimAyarla(iz.bolum, iz.bas, iz.son, false)
            const d = oku.secimDokunusu()
            if (d.kelime !== undefined)
                manaAc(d, iz)
            else
                oku.secimTemizle()
        } else if (notPaneli.ac(iz.kimlik, oku.kitap, iz.anahtar)) {
            notPaneli.digerleri = yerdekiler(iz).filter(i => i.kimlik !== iz.kimlik || i.anahtar !== iz.anahtar)
            lugat.kapat()
            oku.secimTemizle()
        }
        ekran.forceActiveFocus()
    }
    // Kişinin sayfasındaki satır.
    function izeGit(kimlik, hedef) {
        bekleyenIz = Object.assign({ bolum: hedef.bolum }, hedef.iz)
        git(kimlik, hedef.bolum, hedef.ham, hedef.uzunluk)
        bekleyeniAc()
    }
    function bekleyeniAc() {
        if (!bekleyenIz || !oku.hazir || oku.bolum !== bekleyenIz.bolum)
            return
        const iz = katman.iz(bekleyenIz.kimlik, bekleyenIz.anahtar)
        if (iz.anahtar === undefined)
            return
        bekleyenIz = null
        izAc(iz)
    }
    // Kişiler değişti: kalkan izin paneli kapanır, kalanlarınki yenilenir.
    function izleriDenetle() {
        if (kelimeIzi && SunumVerisi.iz(kelimeIzi.kimlik, kelimeIzi.kitap, kelimeIzi.anahtar).anahtar === undefined)
            lugatPaneli.kapat()
        if (bekleyenIz && SunumVerisi.kisi(bekleyenIz.kimlik).secili !== true)
            bekleyenIz = null
        notPaneli.digerleri = duranlar(notPaneli.digerleri)
        manaIzleriniBul()
    }
    function kisiAc(kimlik) {
        Gezgin.ac(Qt.resolvedUrl("SunumKisi.qml"), { kimlik: kimlik, kitap: oku.kitap, kitapBasligi: oku.kitapBasligi,
                                                     okuyucuEkrani: ekran })
    }
    // Sürükleyerek seçilen söz: çubuk açılmaz, doğrudan manasına bakılır; seçim panel kapanana kadar görünür.
    function secimeBak() {
        const d = oku.secimDokunusu()
        if (d.kelime !== undefined)
            manaAc(d, null)
        else
            oku.secimTemizle()
        ekran.forceActiveFocus()
    }
    function baglantiAc(hedef) {
        if (hedef.startsWith("#"))
            oku.icBaglantiyaGit(hedef)
        else
            disBaglantiPenceresi.ac(hedef)
    }
    function icindekileriAc() { Gezgin.ac(Qt.resolvedUrl("SunumIcindekiler.qml"), { denetleyici: oku, okuyucuEkrani: ekran }) }
    function ara() { Gezgin.ac("Arama", { kitap: oku.kitap, okuyucuEkrani: ekran, notSuzgeci: false }) }
    // Arama sonucuna git (arama bu okuyucudan açıldıysa): aynı kitapsa konuma, değilse kitabı burada aç.
    function git(kimlik, bolum, ham, uzunluk) {
        if (kimlik === oku.kitap) {
            oku.konumaGit(bolum, ham, uzunluk)
        } else {
            lugat.kapat()
            notPaneli.kapat()
            ekran.kitap = kimlik
            oku.ac(kimlik, bolum, ham, uzunluk)
        }
    }

    SunumOkuyucusu { id: oku }
    SunumLugati {
        id: lugat
        onKonumaGitIstendi: (kitap, bolum, ham, uzunluk) => ekran.git(kitap, bolum, ham, uzunluk)
    }

    Connections {
        target: SunumVerisi
        function onGorunenlerDegisti() { ekran.izleriDenetle() }
        // Grubun kitabı yenilendi ya da paylaşımı kalktı.
        function onKitapPaketiDegisti(kitap) {
            if (kitap === oku.kitap)
                ekran.paketiDenetle()
        }
    }
    function paketiDenetle() {
        const k = SunumVerisi.grupRafi.find(k => k.kimlik === oku.kitap)
        if (k && k.hazir) {
            oku.ac(oku.kitap, Math.max(0, oku.bolum), 0, 0)
        } else if (StackView.status === StackView.Active) {
            Bildirim.goster("Bu kitap artık paylaşılmıyor")
            ekran.geri()
        } else {
            kitapKalkti = true
        }
    }
    property bool kitapKalkti: false

    // Panel açılıp kapanırken ya da etiketlere yer açılırken kâğıt canlandırılarak kayar (pencere boyutu değişirken değil).
    property bool kagitKayiyor: false
    function kay() {
        kagitKayiyor = !Yardimci.hareketAzalt
        kaymaSaati.restart()
    }
    onKisilerVarChanged: kay()
    readonly property real etiketEni: etiketler.gereken
    onEtiketEniChanged: if (oku.hazir) kay()
    onPanelAcikChanged: {
        if (!panelAcik) {
            oku.secimTemizle()
            kelimeIzi = null
        }
        kay()
    }
    Timer {
        id: kaymaSaati
        interval: 220
        onTriggered: ekran.kagitKayiyor = false
    }

    function kutulariBildir() { oku.kutuAyarla(Qt.size(tekKutu.width, tekKutu.height), Qt.size(0, 0)) }
    Component.onCompleted: {
        kutulariBildir()
        if (hedef && hedef.iz)
            bekleyenIz = Object.assign({ bolum: hedef.bolum }, hedef.iz)
        if (hedef)
            oku.ac(kitap, hedef.bolum, hedef.ham, hedef.uzunluk)
        else
            oku.ac(kitap)
    }
    Component.onDestruction: {
        lugat.kapat()
        oku.kapat()
    }
    Connections {
        target: Qt.application
        function onStateChanged() { oku.uygulamaEtkin(Qt.application.state === Qt.ApplicationActive) }
    }
    StackView.onDeactivating: oku.ustteAyarla(false)
    StackView.onActivating: oku.ustteAyarla(true)
    StackView.onActivated: {
        ekran.forceActiveFocus()
        if (kitapKalkti) {
            kitapKalkti = false
            paketiDenetle()
        }
    }

    // Metin kutusu (kural Okuma.qml'in başında).
    QtObject {
        id: tekKutu
        readonly property real olcu: Ayarlar.metinOlcusu
        // Kişiler seçiliyken sol iç boşluk etiketlere yer açar (metin sütununun eni değişmez, yeniden dizilmez).
        // Boşluk en uzun etiketi alacak kadardır; önce sağ iç boşluk daralır, metin ancak çok dar pencerede.
        readonly property real yanlaraKalan: ekran.width - 56 - olcu
        readonly property real etiketBoslugu: Math.min(etiketler.gereken + etiketler.kenar, Math.max(yanlaraKalan - 28, ekran.width * 0.2))
        readonly property real etiketPayi: !ekran.kisilerVar ? 0
            : Math.round(Math.max(Math.min(72, Ayarlar.punto * 3.4),
                                  etiketBoslugu - Math.max(28, Math.min(84, yanlaraKalan - etiketBoslugu))))
        readonly property real kagitGenislik: Math.min(ekran.width - 56, olcu + 168 + etiketPayi)
        readonly property real yanBosluk: Math.max(28, Math.min(84, Math.floor((kagitGenislik - etiketPayi - olcu) / 2)))
        readonly property real solTam: yanBosluk + etiketPayi
        readonly property real solBosluk: !panelIcinDar || !ekran.kisilerVar ? solTam
            : Math.min(solTam, Math.max(112, Math.min(etiketler.gerekenDar + etiketler.kenar, Math.round(panelliKalan * 0.3))))
        readonly property real ustBosluk: Math.round(Math.max(40, Math.min(76, 0.085 * ekran.height)))
        readonly property real altBosluk: Math.round(Math.max(56, Math.min(92, 0.10 * ekran.height)))
        readonly property real kagitYukseklik: Math.max(200, ekran.height - tekUst.height - tekAlt.height - 72)
        readonly property real tamMetin: Math.max(100, Math.min(olcu, kagitGenislik - solTam - yanBosluk))
        readonly property real panelliKalan: ekran.lugatX - 24 - 28
        readonly property bool panelIcinDar: ekran.panelAcik && panelliKalan < solTam + tamMetin + 20
        readonly property real width: panelIcinDar ? Math.max(100, panelliKalan - solBosluk - 20) : tamMetin
        readonly property real height: Math.max(100, kagitYukseklik - ustBosluk - altBosluk)
        onWidthChanged: ekran.kutulariBildir()
        onHeightChanged: ekran.kutulariBildir()
    }

    component SayfaNumarasi: Yazi {
        font.family: "Lora"
        punto: 14
        color: ekran.palet.cokSoluk
    }

    Keys.onPressed: (olay) => {
        const k = olay.key
        if (olay.modifiers & (Qt.ControlModifier | Qt.AltModifier | Qt.MetaModifier)) {
            if (k === Qt.Key_F && (olay.modifiers & Qt.ControlModifier)) {
                ekran.ara()
                olay.accepted = true
            } else if (k === Qt.Key_K && (olay.modifiers & Qt.ControlModifier)) {
                sozlukAramaKutusu.ac()
                olay.accepted = true
            }
            return
        }
        if (k === Qt.Key_Left || k === Qt.Key_PageUp) oku.onceki()
        else if (k === Qt.Key_Right || k === Qt.Key_PageDown) oku.sonraki()
        else if (k === Qt.Key_Space) oku.ekranKaydir((olay.modifiers & Qt.ShiftModifier) ? -1 : 1)
        else if (k === Qt.Key_Down) oku.satirKaydir(1)
        else if (k === Qt.Key_Up) oku.satirKaydir(-1)
        else if (k === Qt.Key_Home) oku.ilk()
        else if (k === Qt.Key_End) oku.son()
        else if (k === Qt.Key_Escape) {
            if (lugat.acik)
                lugatPaneli.kapat()
            else if (notPaneli.acik)
                notPaneli.kapat()
            else
                ekran.geri()
        }
        else return
        olay.accepted = true
    }

    // ---- Üst çubuk ----
    UstCubuk {
        id: tekUst
        objectName: "sunumUstCubugu"
        z: 2
        width: parent.width
        ustBosluk: 10
        yanBosluk: 28
        RowLayout {
            width: parent.width
            spacing: 12
            IkinciDugme {
                objectName: "geriDugmesi"
                focusPolicy: Qt.TabFocus
                simge: "geri"
                Accessible.name: "Kitaplığa dön"
                onClicked: ekran.geri()
            }
            Column {
                Layout.fillWidth: true
                Yazi {
                    objectName: "ustKitapBasligi"
                    width: parent.width
                    text: oku.kitapBasligi
                    punto: 14
                    agirlik: 700
                    color: Tema.ustYazi
                    elide: Text.ElideRight
                    Accessible.role: Accessible.Heading
                }
                Yazi {
                    objectName: "ustBaslik"
                    width: parent.width
                    text: oku.ustBaslik
                    punto: 12
                    color: Tema.soluk
                    elide: Text.ElideRight
                }
            }
            BaglantiNoktasi {
                Layout.alignment: Qt.AlignVCenter
                // Sunucu ayakta ama kayıtsız bakışı bilmiyor: anlam gelmez, "bağlı" denmez.
                baglanti: !SunumKurulumu.baglantiVar ? 0 : SozlukVekili.kayitsizDestek === 2 ? 2 : SozlukVekili.baglanti
                aciklama: SozlukVekili.kayitsizDestek === 2 ? "Sözlük sunucusu kayıt tutmadan bakmayı henüz bilmiyor; anlam sorulmuyor."
                          : bagli ? "Bir kelimeye basınca anlamı açılır."
                                  : "Sözlüğe şu an ulaşılamıyor; bağlanınca kendiliğinden düzelir."
                yaziGorunur: ekran.width >= 1100
            }
            Row {
                spacing: 8
                SozlukteAraDugmesi { objectName: "sozlukteAraDugmesi"; onClicked: sozlukAramaKutusu.ac() }
                IkinciDugme {
                    objectName: "icindekilerDugmesi"
                    focusPolicy: Qt.TabFocus
                    text: "İçindekiler"
                    onClicked: ekran.icindekileriAc()
                }
                IkinciDugme {
                    id: aaDugmesi
                    objectName: "aaDugmesi"
                    focusPolicy: Qt.TabFocus
                    text: "Aa"
                    down: pressed || aaPaneli.acik
                    Accessible.name: "Yazı ayarları"
                    onPressed: aaPaneli.dugmeBasildi()
                    onClicked: aaPaneli.dugmeTiklandi(aaDugmesi)
                }
                KisilerDugmesi {
                    kitap: oku.kitap
                    onKapandi: ekran.forceActiveFocus()
                    onKisiAc: (kimlik) => ekran.kisiAc(kimlik)
                }
            }
        }
    }

    // ---- Kâğıt ----
    OkumaKagidi {
        id: kagit
        objectName: "kagit"
        palet: ekran.palet
        readonly property real tamGenislik: tekKutu.kagitGenislik
        readonly property real ortaX: Math.round((ekran.width - tamGenislik) / 2)
        // Panel açıkken kâğıda kalan alan: 28 … lugatX − 24.
        readonly property real kalan: tekKutu.panelliKalan
        // Kâğıt kalan alana sığmıyorsa yalnız sağ iç boşluğu (en az 20'ye; kaydırma tutamağı orada) daralır: metin kutusu
        // ve dizgi değişmez. O da yetmezse metin kutusu daralır (tekKutu.panelIcinDar): kâğıt yine kalan alanı doldurur.
        readonly property bool daralir: ekran.panelAcik && kalan < tamGenislik
                                        && kalan >= tekKutu.solBosluk + tekKutu.width + 20
        // Panel açıkken kalan alanın ortasında; sığmazsa sola (28) dayanır.
        readonly property real panelliX: Math.max(28, Math.min(Math.round((ekran.lugatX - tamGenislik) / 2),
                                                               28 + kalan - tamGenislik))
        readonly property real yerlesikX: ekran.panelAcik ? panelliX : ortaX
        // Sayfa düğmelerine iki yanda da yer (44 + 28 px) var mı: düğmeler birlikte görünür ya da birlikte gizlenir.
        readonly property bool dugmeyeYer: Math.min(yerlesikX, (ekran.panelAcik ? ekran.lugatX : ekran.width) - yerlesikX
                                                               - (daralir ? kalan : tamGenislik)) >= 44 + 28
        x: yerlesikX
        Behavior on x {
            enabled: ekran.kagitKayiyor
            NumberAnimation { duration: 180; easing.type: Easing.OutCubic }
        }
        y: tekUst.height + 36
        width: daralir ? kalan : tamGenislik
        Behavior on width {
            enabled: ekran.kagitKayiyor
            NumberAnimation { duration: 180; easing.type: Easing.OutCubic }
        }
        height: tekKutu.kagitYukseklik
        property real sol: tekKutu.solBosluk   // metin sütununun x'i
        Behavior on sol {
            enabled: ekran.kagitKayiyor
            NumberAnimation { duration: 180; easing.type: Easing.OutCubic }
        }

        Yazi {
            id: tekEtiket
            objectName: "tekEtiket"
            x: kagit.sol
            y: Math.round((tekKutu.ustBosluk - height) / 2)   // üst iç boşluğun ortasında
            width: tekKutu.width   // kâğıdın sağ iç boşluğu daralsa da metnin üstünde ortalı kalır
            horizontalAlignment: Text.AlignHCenter
            elide: Text.ElideRight
            text: Yardimci.buyukHarf(tekSayfa.kisimBasligi || tekSayfa.bolumBasligi)
            // Sayfa bölüm başlığıyla ya da aynı başlıkla başlıyorsa tekrar edilmez (yer korunur: metin kaymaz).
            opacity: tekSayfa.bolumBasi || oku.katliAnahtar(tekSayfa.ilkBlok) === oku.katliAnahtar(text) ? 0 : 1
            punto: 12
            harfAraligi: 0.12
            color: ekran.palet.soluk
        }
        // Görünüm: metin sütununun yeri ve kaydırması. Basılı sayfanın tamamı (içerik yüksekliğinde) tekPencere'de
        // kaydırılır. Kaydırma denetleyicide (konum ve oturum orada); öğe yalnız yer değiştirir: kaydırmada düğüm
        // kurulmaz, isabet öğe koordinatında doğru kalır.
        Item {
            id: tekGorunum
            objectName: "tekGorunum"
            x: Math.round(kagit.sol)
            y: tekKutu.ustBosluk   // tam piksel: katmandaki yazı keskin kalır
            width: tekKutu.width
            height: tekKutu.height
            // Kaydırılabilir sayfada görünümün kesilen kenarları yumuşak solar (üstte kaydırılmışsa, altta sonda değilse):
            // kenarda yarım kalan satır sert kesilmez. Yalnız uzun sayfada katman (her karede bir doku çizimi).
            readonly property bool solar: oku.icerikYuksekligi > height + 1
            // Adımlı kaydırma (tekerlek çentiği, ↑/↓, Boşluk) canlandırılır; piksel (izleme dörtgeni) ve sayfa değişimi değil.
            property real kaydirma: oku.kaydirma
            Behavior on kaydirma {
                enabled: oku.kaydirmaYumusak
                NumberAnimation { duration: 140; easing.type: Easing.OutCubic }
            }
        }
        // Kırpan pencere: dikeyde görünüm kadar, yanlarda metin sütunundan yanPay kadar geniş (satır ucundaki seçili
        // kelimenin çerçevesi kâğıdın iç boşluğuna taşar, kesilmez).
        Item {
            id: tekPencere
            objectName: "tekPencere"
            readonly property int yanPay: 4
            x: tekGorunum.x - yanPay
            y: tekGorunum.y
            width: tekGorunum.width + 2 * yanPay
            height: tekGorunum.height
            clip: true
            layer.enabled: tekGorunum.solar
            layer.effect: MultiEffect {
                maskEnabled: true
                maskSource: solmaMaskesi
                // Eşik 0.5 + yayılma 1: maske alfası çıktıya yumuşak geçer (smoothstep(0, 1, alfa)); varsayılanlar
                // (0, 0) maskeyi basamak yapar (alfa > 0 → tam görünür).
                maskThresholdMin: 0.5
                maskSpreadAtMin: 1.0
            }
            KisiKatmani {
                id: katman
                objectName: "kisiKatmani"
                anchors.fill: tekSayfa
                denetleyici: oku
                sira: oku.sira
                onEtiketlerDegisti: {
                    ekran.manaIzleriniBul()
                    Qt.callLater(ekran.bekleyeniAc)
                }
            }
            OkumaSayfasi {
                id: tekSayfa
                denetleyici: oku
                palet: ekran.palet
                ipucuKabi: ekran
                ipucuAlani: ekran.kagitAlani
                onDipnot: (html, yer, numara) => dipnotPenceresi.goster(html, ekran.ekranda(tekSayfa, yer), ekran.kagitAlani, numara)
                onKelime: (dokunus) => ekran.kelimeAc(dokunus)
                onBaglanti: (hedef) => ekran.baglantiAc(hedef)
                onResim: (yol, alt) => resimPenceresi.ac(yol, alt)
                onOdakBirakildi: ekran.forceActiveFocus()
                onSecimBitti: ekran.secimeBak()
                objectName: "tekSayfa"
                // Görünüm (kaydırma) resim penceresi için: bir ekran üstü/altı dışındaki resimler bırakılır.
                gorunurAralik: Qt.point(Math.round(tekGorunum.kaydirma), Math.round(tekGorunum.kaydirma) + tekGorunum.height)
                x: tekPencere.yanPay
                y: -Math.round(tekGorunum.kaydirma)
                width: tekKutu.width
                height: Math.max(tekKutu.height, icerikYuksekligi)
                sira: oku.sira
            }
            // "Not al" imleçleri basılır.
            Repeater {
                model: [].concat(...katman.etiketler.map(e => e.izler.filter(i => i.tur === "not")))
                MouseArea {
                    required property var modelData
                    objectName: "notImleci"
                    x: tekSayfa.x + modelData.kutu.x - 3
                    y: tekSayfa.y + modelData.kutu.y - 4
                    width: modelData.kutu.width + 6
                    height: modelData.kutu.height + 4
                    cursorShape: Qt.PointingHandCursor
                    onClicked: ekran.izAc(modelData)
                }
            }
        }

        KisiEtiketleri {
            id: etiketler
            katman: katman
            palet: ekran.palet
            kaydirma: tekGorunum.kaydirma
            readonly property real kenar: x + 14   // kâğıdın kenarıyla ve metinle arası
            dar: tekKutu.panelIcinDar
            x: 10
            y: tekGorunum.y
            width: Math.max(0, tekGorunum.x - kenar)
            height: tekGorunum.height
            acikIzler: notPaneli.acik ? [notPaneli.kimlik + "/" + notPaneli.anahtar]
                       : ekran.kelimeIzi ? [ekran.kelimeIzi.kimlik + "/" + ekran.kelimeIzi.anahtar] : []
            onIzSecildi: (iz) => ekran.izAc(iz)
            onBirakildi: ekran.forceActiveFocus()
        }

        // Solma maskesi (alfa): üst ve alt 28 px'te (oku.solmaPayi) 0'dan 1'e.
        Item {
            id: solmaMaskesi
            x: tekPencere.x
            y: tekPencere.y
            width: tekPencere.width
            height: tekPencere.height
            visible: false
            layer.enabled: tekGorunum.solar
            readonly property real pay: Math.min(0.2, oku.solmaPayi / Math.max(1, height))
            Rectangle {
                anchors.fill: parent
                gradient: Gradient {
                    GradientStop { position: 0; color: tekGorunum.kaydirma > 0.5 ? "transparent" : "black" }
                    GradientStop { position: solmaMaskesi.pay; color: "black" }
                    GradientStop { position: 1 - solmaMaskesi.pay; color: "black" }
                    GradientStop { position: 1; color: oku.sonda ? "black" : "transparent" }
                }
            }
        }

        // İnce kaydırma göstergesi (sağ iç boşlukta; yalnız sayfa görünümden uzunsa). Dinlenirken görünmez (kâğıt düz
        // kalır): kaydırınca belirir, hareket bitince söner; üstüne gelince görünür, tutamak sürüklenir.
        Item {
            id: kaydirmaGostergesi
            objectName: "kaydirmaGostergesi"
            readonly property real oran: oku.icerikYuksekligi > 0 ? tekGorunum.height / oku.icerikYuksekligi : 1
            readonly property real tutamakBoyu: Math.max(32, height * Math.min(1, oran))
            readonly property real enCok: Math.max(1, oku.icerikYuksekligi - tekGorunum.height)
            readonly property real tutamakY: (height - tutamakBoyu) * Math.min(1, tekGorunum.kaydirma / enCok)
            visible: oku.icerikYuksekligi > tekGorunum.height + 1
            property bool hareketli: false
            Connections {
                target: oku
                function onKaydirildi() {
                    kaydirmaGostergesi.hareketli = true
                    hareketSaati.restart()
                }
            }
            Timer {
                id: hareketSaati
                interval: 900
                onTriggered: kaydirmaGostergesi.hareketli = false
            }
            // Sağ iç boşlukta: metinden en çok 24 içeride; daralmış boşlukta ortada.
            x: kagit.sol + tekKutu.width
               + Math.min(24, Math.max(0, (kagit.width - kagit.sol - tekKutu.width - width) / 2))
            y: tekGorunum.y
            width: 14
            height: tekGorunum.height
            Rectangle {
                objectName: "kaydirmaTutamagi"
                x: 5
                y: kaydirmaGostergesi.tutamakY
                width: 4
                height: kaydirmaGostergesi.tutamakBoyu
                radius: 2
                color: ekran.palet.soluk
                opacity: surukle.pressed || surukle.containsMouse ? 0.6 : kaydirmaGostergesi.hareketli ? 0.35 : 0
                Behavior on opacity { NumberAnimation { duration: 180 } }
            }
            MouseArea {
                id: surukle
                anchors.fill: parent
                hoverEnabled: true
                property real tutulan: 0
                onPressed: (m) => {
                    const t = kaydirmaGostergesi
                    // Tutamağın dışına basılırsa tutamak oraya ortalanır.
                    tutulan = (m.y >= t.tutamakY && m.y <= t.tutamakY + t.tutamakBoyu) ? m.y - t.tutamakY
                                                                                    : t.tutamakBoyu / 2
                    kaydir(m.y)
                }
                onPositionChanged: (m) => { if (pressed) kaydir(m.y) }
                function kaydir(y) {
                    const t = kaydirmaGostergesi
                    const bos = Math.max(1, t.height - t.tutamakBoyu)
                    oku.kaydirmaAyarla((y - tutulan) / bos * t.enCok)
                }
            }
        }

        // Sayfa numarası: alt iç boşluğun ortasında, metnin altında ortalı (sağ iç boşluk daralsa da). Basılı no; kitapta
        // yoksa bölüm içi sıra.
        SayfaNumarasi {
            id: yaprakSayfaNo
            objectName: "yaprakSayfaNo"
            x: Math.round(tekGorunum.x + (tekGorunum.width - width) / 2)
            y: Math.round(tekGorunum.y + tekGorunum.height + (tekKutu.altBosluk - height) / 2)
            text: oku.basiliNo > 0 ? oku.basiliNo : oku.bolumIciSira > 0 ? oku.bolumIciSira : ""
        }

        // Sayfa sonunda soluk "sonraki sayfa →": dikey tekerlek sayfa çevirmez, yanı gösterir (tıklanınca çevirir).
        // Uzun sayfanın sonuna gelince görünür; kısa sayfada (ya da sonda) aşağı kaydırma denenince 2.5 sn belirir.
        Yazi {
            id: sonrakiIpucu
            objectName: "sonrakiIpucu"
            readonly property bool sonrakiVar: oku.sira < oku.sayfaSayisi - 1
            property bool denendi: false
            x: tekGorunum.x + tekGorunum.width - width
            y: Math.round(yaprakSayfaNo.y + (yaprakSayfaNo.height - height) / 2)   // numarayla aynı hizada
            text: "sonraki sayfa →"
            punto: 12
            harfAraligi: 0.04
            color: ekran.palet.soluk
            opacity: sonrakiVar
                     && ((oku.sonda && oku.icerikYuksekligi > tekGorunum.height + 1) || denendi) ? 1 : 0
            visible: opacity > 0
            Behavior on opacity { NumberAnimation { duration: 180 } }
            Accessible.role: Accessible.Button
            Accessible.name: "Sonraki sayfa"
            Timer {
                id: ipucuSaati
                interval: 2500
                onTriggered: sonrakiIpucu.denendi = false
            }
            Connections {
                target: oku
                function onSonaDayandi() { sonrakiIpucu.denendi = true; ipucuSaati.restart() }
                function onSayfaDegisti() { if (sonrakiIpucu.denendi && !oku.sonda) sonrakiIpucu.denendi = false }
            }
            MouseArea {
                anchors.fill: parent
                anchors.margins: -8
                cursorShape: Qt.PointingHandCursor
                onClicked: oku.sonraki()
            }
        }
    }

    // Ekrandaki oklar: kâğıdın iki yanında, dikey ortada (iki yanda da 44 + 28 px yer varsa; ikisi birlikte).
    IkinciDugme {
        objectName: "tekOncekiDugmesi"
        visible: kagit.dugmeyeYer
        focusPolicy: Qt.TabFocus
        simge: "geri"
        Accessible.name: "Önceki sayfa"
        x: kagit.x - width - Math.min(28, (kagit.x - width) / 2)
        y: kagit.y + (kagit.height - height) / 2
        onClicked: oku.onceki()
    }
    IkinciDugme {
        objectName: "tekSonrakiDugmesi"
        visible: kagit.dugmeyeYer
        focusPolicy: Qt.TabFocus
        simge: "ileri"
        Accessible.name: "Sonraki sayfa"
        x: kagit.x + kagit.width + Math.min(28, (kagit.x - width) / 2)
        y: kagit.y + (kagit.height - height) / 2
        onClicked: oku.sonraki()
    }

    // Alt satır (font-size 13; iç boşluk 12 28 18; aralık 16)
    Item {
        id: tekAlt
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        height: 12 + bolumEtiketi.height + 18
        RowLayout {
            x: 28
            y: 12
            width: parent.width - 56
            spacing: 16
            Yazi { id: bolumEtiketi; objectName: "bolumEtiketi"; text: oku.bolumEtiketi; punto: 13; agirlik: 600 }
            // Kitap geneli; basılı numarası olmayan kitapta yalnız bölümü yinelerdi.
            Yazi {
                objectName: "sayfaEtiketi"
                visible: oku.basiliNo > 0 && oku.sonBasiliNo > 0
                text: oku.sayfaEtiketi
                punto: 13
                color: ekran.palet.soluk
            }
            IlerlemeCubugu {
                objectName: "tekIlerleme"
                Layout.fillWidth: true
                Layout.alignment: Qt.AlignVCenter
                kalinlik: 4
                deger: oku.ilerleme
                ad: "Kitap ilerlemesi"
            }
            Yazi { objectName: "bolumSonu"; text: oku.bolumSonu; punto: 13; color: ekran.palet.soluk }
        }
    }

    Yazi {
        objectName: "okumaHatasi"
        anchors.centerIn: parent
        visible: oku.hata.length > 0
        width: Math.min(560, parent.width - 80)
        wrapMode: Text.Wrap
        horizontalAlignment: Text.AlignHCenter
        text: "Kitap açılamadı: " + oku.hata
        punto: 15
        color: Tema.soluk
    }

    WheelHandler {
        acceptedDevices: PointerDevice.Mouse | PointerDevice.TouchPad
        onWheel: (olay) => {
            oku.tekerlek(Qt.point(olay.angleDelta.x, olay.angleDelta.y),
                         Qt.point(olay.pixelDelta.x, olay.pixelDelta.y), olay.phase)
            olay.accepted = true
        }
    }

    SunumLugatPaneli {
        id: lugatPaneli
        z: 3
        lugat: lugat
        x: ekran.lugatX
        y: kagit.y
        width: ekran.lugatGenislik
        height: kagit.height
        onMaddeAc: (site, maddeId) => buyukPencereOgesi.ac(site, maddeId, false)   // sayılmaz
        onKapandi: ekran.forceActiveFocus()
        onIzAc: (iz) => ekran.izAc(iz)
    }
    SunumNotPaneli {
        id: notPaneli
        z: 3
        x: ekran.lugatX
        y: kagit.y
        width: ekran.lugatGenislik
        height: kagit.height
        onKapatIstendi: {
            kapat()
            ekran.forceActiveFocus()
        }
        onIzAc: (iz) => ekran.izAc(iz)
        onKisiAc: (kimlik) => ekran.kisiAc(kimlik)
    }

    // Açılır pencereler kapanınca odak okuyucuya döner.
    BuyukPencere {
        id: buyukPencereOgesi
        sayar: false
        // Kutudaki sorunun açtığı madde kapanınca kutu (ve tuşlar) yerindedir.
        onClosed: if (sozlukAramaKutusu.visible) sozlukAramaKutusu.odaklan(); else ekran.forceActiveFocus()
    }
    SozlukAramaKutusu {
        id: sozlukAramaKutusu
        onSecildi: (site, maddeId) => buyukPencereOgesi.ac(site, maddeId, false)   // sayılmaz
        onYerSecildi: (yer) => buyukPencereOgesi.ac("tdv", yer.slug, false, yer)
        // Madde açıldıysa tuşlar onundur: Qt 6.12 kapanan pencerenin odağını okumaya verir (Esc kitaptan çıkarırdı).
        onClosed: if (buyukPencereOgesi.visible) buyukPencereOgesi.forceActiveFocus(); else ekran.forceActiveFocus()
    }
    DipnotPenceresi { id: dipnotPenceresi; palet: ekran.palet; onClosed: ekran.forceActiveFocus() }
    DisBaglantiPenceresi { id: disBaglantiPenceresi; onClosed: ekran.forceActiveFocus() }
    ResimPenceresi { id: resimPenceresi; onClosed: ekran.forceActiveFocus() }
    AaPaneli { id: aaPaneli; duzenSecilir: false; onClosed: ekran.forceActiveFocus() }
}

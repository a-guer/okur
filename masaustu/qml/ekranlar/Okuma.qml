import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Effects
import QtQuick.Layouts
import QtQuick.Shapes
import KelamOkur

// Okuma ekranı: tek sayfa (tuvaldeki EkranOkuma) ya da çift sayfa (EkranCiftSayfa; Ayarlar.ciftSayfa ve pencere
// ≥ 1200 px). Sayfa metnini SayfaOgesi çizer; dizgi, gezinme, konum ve oturum OkuyucuDenetleyici'de.
//
// Renkler: kâğıt ve üstündeki her şey okuyucu paletinden (`palet`: Tema.okuyucu, Risale'de Tema.okuyucuRisale; sekiz okuma
// teması: Tema.okumaTemalari), kâğıdın dışı çerçeve paletinden (Tema.*). Çerçeve bu ekranda uygulamanın değil okuma
// temasınındır (okumaCercevesi): Karanlık'ta koyu, Aydınlık ve Sepya'da açık; öbür beşinde kâğıdın kendi paletinden.
// Alt satırın soluk yazıları doğrudan sayfa zeminindedir: okuyucu paletinin soluğu (çerçeveninki Sepya'da 4,5'in altında).
//
// Tek sayfa: üst çubuk (geri, kitap + üst başlık, İçindekiler, Aa, Yer imi, Notlar; iç boşluk 10/28), ortada opak kâğıt
// (OkumaKagidi; ana alan iç boşluğu 36/28), alt satır ("Bölüm N · Sayfa x / y", soluk "s. …", 4 px ilerleme, bölüm sonu;
// iç boşluk 12 28 18).
// Satır ölçüsü Ayarlar.metinGenisligi'nden (OkumaOlculeri): Otomatik 660, geniş pencerede 800 / 900 (yazı boyuyla orantılı);
// Dar / Normal / Geniş 560 / 660 / 780; Tam pencereye sığan en geniş; ya da okurun kendi ölçüsü. Kâğıdın (çift sayfada kitabın)
// iki kenarından sürüklenir (GenislikTutamagi; sürerken yalnız kılavuz, bırakınca bir kez yazılır ve dizilir), Aa panelinden ve
// klavyeyle değişir.
//   kâğıt = min(pencere − 56, ölçü + 168); yan iç boşluk = sınırla((kâğıt − ölçü) / 2, 28, 84); metin = min(ölçü, kâğıt − 56).
// Üst iç boşluk sınırla(0.085 × pencere yüksekliği, 40, 76) (ortasında kısım etiketi, 12 px .12em büyük harf), alt iç
// boşluk sınırla(0.10 × yükseklik, 56, 92) (ortasında sayfa numarası, Lora 14: basılı no, yoksa bölüm içi sıra). Bir basılı
// sayfa = bir görünüm: sayfa bölünmez, kâğıdın metin alanı (görünüm) içinde dikey kaydırılır (tekerlek, izleme dörtgeni
// dikey, ↑/↓ satır, Boşluk / Üst+Boşluk görünüm eksi bir satır); sağ iç boşlukta yalnız kaydırırken ya da üstüne
// gelince görünen ince kaydırma tutamağı (sürüklenir).
// Sayfa sonunda dikey tekerlek çevirmez; alt iç boşlukta soluk "sonraki sayfa →" ipucu belirir (tıklanır). Sonraki
// basılı sayfa yana çevrilir: ← → PgUp PgDn, yatay izleme dörtgeni, kâğıdın iki yanındaki oklar (yer varsa), sonda
// Boşluk. Yeni sayfa (geri dönüşte de) en üstte açılır.
// Çift sayfa: üst çubuk (geri, kitap + başlık; İçindekiler, Aa, Tek sayfa / Çift sayfa; düğmeler 38 px), kitap
// paneli (en çok 2 × (ölçü + 105) + 2 px, iki bölme, iç boşluk 52/52/32, üstte etiket 11 px .14em, altta sayfa no, sağda vurgu
// kurdele), alt satır (önceki, Sayfa kaydırıcısı, "248–249 / 512", sonraki; iç boşluk 10 28 18).
// Tuvalden sapmalar (raporda): çift sayfada geri/İçindekiler/Aa düğmeleri; kitap paneli ana alanın yüksekliğini
// doldurur (tuvalde içerik kadar, en az 640).
//
// Lügat (Task 8, tuval EkranLugat): kelimeye basınca (dipnot önce) Lügat paneli sağda, üst çubuğun altında, kâğıtla
// aynı yükseklikte açılır (genişlik clamp(360, 440) = pencerenin %25'i; sağda 28). Tek sayfada kâğıt panelin
// solundaki alanda ortalanır (P28, P31: iki sayfa düğmesine de yer kalsın; panele en az 24 px); sığmıyorsa sola (28) dayanır
// ve yalnız sağ iç boşluğu (en az 20'ye) daralır: metin kutusu değişmez, yeniden dizgi olmaz. O da yetmezse (dar
// pencere, Normal ölçüde < 1204 px) panel metni örtmesin diye metin kutusu panel açıkken kalan alana daralır (kâğıt = kalan alan, iki iç boşluk eşit) ve
// yeniden dizilir; okurun yeri (görünümün üst satırı, denetleyicinin ustCapa_'sı) korunur, panel kapanınca eski
// genişliğe aynı yerle dönülür. Çift sayfada Lügat sağ sayfanın üstünde yüzer (Defter yüzmez, aşağıda). Açılış/kapanış 180 ms.
// Panel açıkken sayfa çevirmek paneli kapatmaz. Panelin TDV/Kubbealtı kartı ve ilgili TDV satırı büyük pencereyi
// açar (sayar); "Geçtiği yerler" satırı aynı kitapta konuma gider, başka kitabı yığına açar. Üst çubukta sözlük
// bağlantı noktası; nabız yalnız yığının üstünde Okuma ekranı varken çalışır (Gezgin.okumaUstte).
//
// Defter (Anytype Aşama 1 Task 8, DefterPaneli): üst çubuktaki defter düğmesi Lügat panelinin yerinde, aynı yerleşim
// kuralıyla açar (`panelAcik`: Lügat, Aslını göster ya da Defter). Lügat ve Aslını göster onun üstünde açılır, kapanınca Defter
// geri döner; onlar açıkken düğme onları kapatıp Defter'i gösterir. "Sayfa notu" (kalem; N) aynı paneli gösterilen sayfanın
// notunda, imleçle açar; çift sayfada panel yüzer, not son basılan sayfanındır; aynı düğme, Esc ve kapat düğmesi kapatır.
// Defter düğmesiyle açılan panelde Esc ve panelin dışına basmak Defter'i kapatmaz, odağı okumaya verir;
// okumada Esc Defter'i kapatır. Çift sayfa Defter açıkken yalnız panelin solundaki alana sığarsa sürer (`genis`); sığmazsa tek sayfa.
//
// Okuma araçları (okuma araçları Task 6): sayfada sürükleyerek seçim → seçim çubuğu (SecimCubugu: Vurgula → renk
// noktaları, Not al, Lügat, Kopyala); çizilen işarete basınca vurgu menüsü (renk, Not al | Notu düzenle, Lügat, Kopyala, Sil).
// Not al (Görev 9, §5.2): Defter açılır, imleç yeni notun alanında (aynı kitap sayfasında not varsa o notun sonunda);
// seçim boyanmaz, not noktasının cümle sonunda 📓 belirir (yazılmadan bırakılırsa kalkar). Metindeki 📓'e basmak Defter'i
// o notta, imleç sonunda açar. Vurgunun notu da Defter'de yazılır. Sayfa çevirme, kaydırma ve yeniden dizgi (kaydirmaDegisti; denetleyici yeniden
// dizgide seçimi temizler) seçimi ve çubuğu kapatır. Üst çubukta Yer imi düğmesi (yer imi varken simge Tema.vurgu,
// dolu; çift sayfada kurdele yalnız o zaman). Notlar ekranı Defter panelinin "Bütün notlar"ında. İşaret bildirimleri Bildirim'de.
//
// Eklenen kitap (Görev 9): bağlantıya basınca iç bağlantı hedef bloğa gider (OkuyucuDenetleyici.icBaglantiyaGit), dış
// bağlantı onay penceresini (DisBaglantiPenceresi) açar; resme basınca tam ekran (ResimPenceresi). Açık kitabın paketi
// değişirse (KitapVekili.kitapGuncellendi, R14) KITAP_GUNCELLENDI denir ve kütüphaneye dönülür (silinme yolu).
//
// PDF (kitap ekleme Aşama 3 Görev 14): sayfa denetim işaretine basınca ya da üst çubuktaki "Aslını göster"le (masaüstünde
// bölüm menüsü yok: düğme onun yerinde; yalnız PDF'te) AslinaBakPaneli Lügat'ın yerinde açılır (görünen yerin PDF sayfası;
// ikisi hiç birlikte açık olmaz, kâğıt ikisinde de aynı kayar; Defter açıksa onun üstünde açılır, kapanınca Defter döner). Bekleyen bölüm (paket v3): sayfanın ortasında
// BOLUM_BEKLIYOR; gezinme olağan, konum ve süre yazılmaz (denetleyici), yer imi eklenmez (A3-40: düğme soluk, basınca
// nedeni). Paket büyüyünce (KitapVekili.paketBuyudu) kitap açık kalır (denetleyici). Taranmış PDF'te PDF_TARANMIS bandı bu
// cihazda kitap başına bir kez (Ayarlar.taranmisGosterildi), kâğıdın üstünde; RESMI_KAPAT ile kapanır.
//
// Klavye: ← PgUp önceki; → PgDn sonraki; Boşluk tek sayfada görünüm kadar aşağı (sonda sonraki), Üst+Boşluk yukarı
// (başta önceki), çift sayfada sonraki; ↑/↓ tek sayfada bir satır; Home/End kitap başı/sonu; Ctrl+F arama (bu kitap);
// Ctrl+→ / Ctrl+← metni 40 px genişletir / daraltır, Ctrl+0 Otomatik; T / Üst+T sıradaki koyu / açık arka plan (yazı alanındayken
// bunlar alanındır; sonucu tusBalonu söyler); sürüklerken Esc vazgeçer;
// N seçime not (Not al), seçim yokken sayfaya not; Ctrl+C seçimi kopyalar; Ctrl+D yer imini değiştirir. Esc sırası: seçim çubuğu/menü (seçim de temizlenir) → büyük pencere (kendisi) → Lügat paneli → Aslını göster paneli (odaktaysa kendisi) → Defter → geri.
// Üst çubuk ve alt satır denetimleri tıklamayla odak almaz (focusPolicy TabFocus; Tab ile erişilir): tıklamadan sonra
// da ok tuşları ve Boşluk sayfayı çevirir.
// Tekerlek/izleme dörtgeni denetleyicide (OkuyucuDenetleyici::tekerlek).
FocusScope {
    id: ekran
    objectName: "okumaEkrani"

    property string kitap
    readonly property bool okumaCercevesi: true   // çubuklar ve paneller okuma temasının açık/koyu paletinde (Gezgin)
    // Anytype kapısı bu ekranın üstüne kurulum açarsa (Main.qml) bitince buraya dönülür: aynı kitap, kayıtlı konum.
    readonly property var anytypeHedefi: ({ ekran: "Okuma", ozellikler: { kitap: ekran.kitap } })
    property var hedef: null           // {bolum, ham, uzunluk}: kayıtlı konum yerine burada aç (arama sonucu)
    property var icindekilerEkrani: "Icindekiler"
    property var aramaEkrani: "Arama"
    property var ayarlarEkrani: "AyarlarEkrani"
    // Üst çubuktaki Anytype göstergesine basınca (§7.11): Ayarlar › Anytype.
    function anytypeAyarlariniAc() { Gezgin.ac(ayarlarEkrani, { sekme: "anytype" }) }
    // Göstergelerin yazısı ancak kitap başlığı kısalmadan sığarsa görünür (§7.11: yer daralınca önce göstergelerin yazısı
    // gizlenir, başlık kısalmaz). Yazısız genişlikte kalan alana göre karar verilir (yaziGorunur'a bağlı değil).
    function etiketlerSigar(satir, geri, baslik, sozluk, anytype, dugmeler) {
        const sozlukVar = sozluk.visible
        const dar = anytype.darGenislik + (sozlukVar ? sozluk.darGenislik + 8 : 0)
        const ek = anytype.etiketliGenislik - anytype.darGenislik
                   + (sozlukVar ? sozluk.etiketliGenislik - sozluk.darGenislik : 0)
        const kalan = satir.width - geri.width - dar - dugmeler.width - 3 * satir.spacing
        return baslik.implicitWidth + ek <= kalan
    }
    readonly property bool tekEtiketli: etiketlerSigar(tekSatir, tekGeri, tekKitapBasligi, tekSozluk, tekAnytype, tekDugmeler)
    readonly property bool ciftEtiketli: etiketlerSigar(ciftSatir, ciftGeri, ciftKitapBasligi, ciftSozluk, ciftAnytype, ciftDugmeler)
    readonly property alias okuyucu: oku
    readonly property alias lugat: lugat
    readonly property alias aslinaBak: aslinaBakPaneli
    readonly property alias taranmisBandi: taranmisBandi
    readonly property alias buyukPencere: buyukPencereOgesi
    // Lügat paneli: tuvalde flex 1 1 360px, en çok 440 (1440'ta 360).
    readonly property real lugatGenislik: Math.max(360, Math.min(440, Math.round(width * 0.25)))
    readonly property real lugatX: width - 28 - lugatGenislik
    // Sağdaki panel: Lügat, Aslını göster ya da Defter (aynı yer, aynı ölçü). Lügat ve Aslını göster Defter'in üstünde açılır,
    // kapanınca Defter geri döner.
    property bool defterAcik: false
    readonly property bool defterGorunur: defterAcik && !lugat.acik && !aslinaBakPaneli.acik
    readonly property bool panelAcik: lugat.acik || aslinaBakPaneli.acik || defterAcik
    readonly property alias defter: defterPaneli
    function okumayaOdaklan() {
        defterPaneli.odagiBirak()
        ekran.forceActiveFocus()
        SureIzleyici.sayfayaDonuldu()
    }
    function defteriDegistir() {
        if (defterGorunur) {
            defteriKapat()
            return
        }
        if (lugat.acik)
            lugatPaneli.kapat()
        if (aslinaBakPaneli.acik)
            aslinaBakPaneli.kapat()
        defterAcik = true
        ekran.okumayaOdaklan()
    }
    // Yazısı bütünüyle silinmiş not varsa panel önce silmeyi sorar; yanıt kapanışı bitirir (onKapanisSurer).
    function defteriKapat() {
        if (defterPaneli.silmeyiSor())
            return
        defterPaneli.bosalt()
        defterAcik = false
        notIcinAcik = false
        notSayfasi = ""
        ekran.okumayaOdaklan()
    }
    // Panel bir not için mi açıldı (Sayfa notu, Not al, 📓; Defter düğmesi değil): Esc doğrudan kapatır, çift sayfa yerinde
    // kalır (panel üstte yüzer).
    property bool notIcinAcik: false
    property string notSayfasi: ""       // panelde notu açılan kitap sayfası (isaretci.sayfaNotu().sayfa)
    property bool notSagSayfada: false   // çift sayfada not sağ sayfanın: kitap sola kayar, sayfa panelin altında kalmaz
    property int sonBasilanSira: -1      // çift sayfada son basılan ekran sayfası (Sayfa notu onun notunu açar)
    // Paneli kapatan Esc hızla iki kez basılırsa ikincisi kitaptan çıkarmaz.
    Timer { id: escKorumasi; interval: 400 }
    function paneldeEsc() {
        if (notIcinAcik) {
            defteriKapat()
            escKorumasi.restart()
        } else {
            okumayaOdaklan()
        }
    }
    // Sayfayı örten pencere ya da panel: renk solmasının sayfa süresi durur (yan panelin yanında bütünüyle görünen sayfa
    // okunmaya devam eder; çift sayfada Lügat sağ sayfanın üstüne gelir).
    readonly property bool sayfaOrtulu: buyukPencereOgesi.visible || sozlukAramaKutusu.visible || resimPenceresi.visible || aaPaneli.visible
        || (cift && panelAcik && kitapPaneli.x + kitapPaneli.width > lugatX)
    onSayfaOrtuluChanged: oku.sayfaOrtuluAyarla(sayfaOrtulu)
    readonly property bool cift: oku.ciftSayfa
    // Ekranda görünen metin ölçüsü (yan panel kapalıyken).
    readonly property int gorunenOlcu: OkumaOlculeri.gorunen(Ayarlar.metinGenisligi, width, Ayarlar.punto, cift)
    // Kenar tutamakları: kâğıda yer varken ve üstünde bir şey açık değilken. Koşul bozulunca süren sürükleme vazgeçer.
    readonly property bool tutamakVar: width >= (cift ? 1468 : 1092) && !panelAcik && !secimCubugu.acik && !sayfaOrtulu
        && !dipnotPenceresi.visible && !disBaglantiPenceresi.visible
    readonly property var palet: oku.risale ? Tema.okuyucuRisale : Tema.okuyucu
    // Çift sayfa yalnız geniş pencerede (tuvaldeki iki 420 px bölme + kenarlar). Defter açıkken kitap panelin solunda kalan
    // alana sığmalı (P25: panel sayfayı örtmez); sığmazsa Defter açık kaldıkça tek sayfa, konum korunur.
    // Not için açılan panel çift sayfayı bozmaz: üstünde yüzer (Lügat gibi).
    readonly property bool defterYer: defterAcik && !notIcinAcik
    readonly property real ciftAlani: defterYer ? lugatX - 24 - 28 : width - 56
    readonly property bool genis: width >= 1200 && ciftAlani >= 1200 - 56

    // Tek cihazda açık (§5.5): başka cihazda canlı oturum varken bu oturum kaydetmeyen kiptedir (şerit, soluk düğmeler).
    readonly property bool kaydetmiyor: !AnytypeVekili.kaydediyor
    readonly property alias kaydetmeyenSerit: kaydetmeyenKipSeridi
    // Soluk düğmeye/kısayola basılınca şeritle aynı açıklama.
    function kaydetmiyorAciklamasi() {
        if (ekran.guncellendi)
            Bildirim.goster(KitapVekili.metinler.KITAP_GUNCELLENDI)
        else
            Bildirim.goster(AnytypeVekili.kaydetmiyorMetni(), 4000)
    }
    // Yer imi (düğme ve Ctrl+D): kaydetmeyen kipte yalnız açıklama.
    function yerImiDegistir() {
        if (ekran.kaydetmiyor || ekran.guncellendi)
            ekran.kaydetmiyorAciklamasi()
        else if (ekran.yerImiEklenemez)
            Bildirim.goster(KitapVekili.metinler.BOLUM_BEKLIYOR)   // A3-40: bekleyen bölümde yeni yer imi yok
        else
            isaretci.yerImiDegistir()
    }
    // A3-40: bekleyen bölümde yer imi eklenemez (var olanı kaldırmak serbest).
    readonly property bool yerImiEklenemez: oku.bekliyor && oku.yerImi.length === 0
    // "Aslını göster" (Görev 14): sayfa 0 → görünen yerin PDF sayfası. Lügat açıksa yerini alır (önce panel açılır: kâğıt
    // yerinde kalır).
    function asliniGoster(sayfa) {
        if (!oku.pdf)
            return
        secimCubugu.kapat()
        aslinaBakPaneli.ac(sayfa > 0 ? sayfa : Math.max(1, oku.gorunenKaynakSayfa()))
        if (lugat.acik)
            lugatPaneli.kapat()
    }
    function asliniGosterDegistir() {
        if (aslinaBakPaneli.acik) {
            aslinaBakPaneli.kapat()
        } else {
            asliniGoster(0)
        }
    }

    focus: true

    function geri() {
        ekran.notlariYaz()
        Gezgin.geri()
    }
    // "Geçtiği yerler": aynı kitapta konuma gider, başka kitabı yığına açar.
    function konumaGit(kitap, bolum, ham, uzunluk) {
        if (kitap === oku.kitap)
            oku.konumaGit(bolum, ham, uzunluk)
        else
            Gezgin.ac("Okuma", { kitap: kitap, hedef: { bolum: bolum, ham: ham, uzunluk: uzunluk } })
    }
    // Kelimeye basıldı: not alanındaki yazı önce yazılır (odak kaybı), sonra panel yeni kelimeye geçer.
    function kelimeAc(dokunus) {
        lugatPaneli.odagiBirak()
        ekran.okumayaOdaklan()
        lugat.ac(oku, dokunus)
    }

    function icindekileriAc() { Gezgin.ac(icindekilerEkrani, { denetleyici: oku }) }
    function ara() { Gezgin.ac(aramaEkrani, { kitap: ekran.kitap, okuyucuEkrani: ekran }) }
    function sozlukteAra() { sozlukAramaKutusu.ac() }
    // Arama sonucuna git (arama ekranı bu okuyucudan açıldıysa): aynı kitapsa konuma, değilse kitabı orada aç.
    function git(kimlik, bolum, ham, uzunluk) {
        if (kimlik === oku.kitap) {
            oku.konumaGit(bolum, ham, uzunluk)
        } else {
            ekran.kitap = kimlik
            oku.ac(kimlik, bolum, ham, uzunluk)
        }
    }

    OkuyucuDenetleyici {
        id: oku
    }

    LugatDenetleyici {
        id: lugat
        onKonumaGitIstendi: (kitap, bolum, ham, uzunluk) => ekran.konumaGit(kitap, bolum, ham, uzunluk)
    }

    IsaretDenetleyici {
        id: isaretci
        okuyucu: oku
        onBildirim: (metin) => Bildirim.goster(metin)
    }
    readonly property bool secimVar: oku.secim.bas !== undefined
    // Seçim çubuğunun kırpıldığı kâğıt (ekran koordinatı): tek sayfada kâğıt, çiftte kitap paneli; Lügat paneli açıkken
    // panelin solunda kalan kısmı (çubuk panelin üstüne çıkmaz).
    readonly property rect kagitAlani: {
        const r = cift ? Qt.rect(kitapPaneli.x, kitapPaneli.y, kitapPaneli.width, kitapPaneli.height)
                       : Qt.rect(kagit.x, kagit.y, kagit.width, kagit.height)
        const sag = panelAcik ? Math.min(r.x + r.width, lugatPaneli.x - 8) : r.x + r.width
        return Qt.rect(r.x, r.y, Math.max(0, sag - r.x), r.height)
    }
    // Sayfa öğesinin sınırı (rect) ekran koordinatına.
    function ekranda(oge, r) { return oge.mapToItem(ekran, r.x, r.y, r.width, r.height) }
    // Seçimin çizildiği sayfa öğesi (yerinde yeniden dizgide çubuk seçimin yeni yerine taşınır).
    property Item secimOgesi: null
    function secimBitti(oge, sinir) {
        secimOgesi = oge
        secimCubugu.ac("secim", ekranda(oge, sinir), "")
    }
    // Seçimin gösterildiği sayfa öğesi: tek sayfada tek öğe, çiftte seçimin ekran sayfası solda mı sağda mı (R3-m1: 📓 satırı
    // uzatınca seçim öbür sayfaya kayabilir).
    function seciminOgesi(sira) {
        if (!cift)
            return tekSayfa
        const b = ciftBolmeler.itemAt(sira === oku.sira ? 0 : 1)
        return b ? b.sayfa : null
    }
    // `bolum` yerinde yeniden dizildi (📓). Seçim çubuğu seçimin yeni yerine taşınır; vurgu menüsü yalnız işaretinin bölümü
    // dizildiyse kapanır (işaret yer değiştirmiş olabilir; komşu bölüme gelen not menüyü kapatmaz, R3-m1).
    function cubuguYerlestir(bolum) {
        if (!secimCubugu.acik)
            return
        if (secimCubugu.kip !== "secim") {
            if (bolum === undefined || bolum === secimCubugu.bilgi.bolum)
                cubuguKapat()
            return
        }
        const s = oku.secim
        const oge = s.sira !== undefined ? seciminOgesi(s.sira) : null
        if (!oge || s.sinir === undefined) {
            cubuguKapat()
            return
        }
        secimOgesi = oge
        secimCubugu.hedef = ekranda(oge, s.sinir)
    }
    function isaretTiklandi(oge, anahtar, sinir) { secimCubugu.ac("isaret", ekranda(oge, sinir), anahtar) }
    // Klavyeyle vurgu menüsü (m6): V gösterilen sayfaların (çiftte iki) vurgularında metin sırasıyla bir sonrakine geçer,
    // sonda başa döner; menüyü açar ve vurguyu rengi ve sözüyle ekran okuyucuya duyurur.
    function sonrakiVurgu() {
        const l = []
        const ogeler = cift ? [ciftBolmeler.itemAt(0), ciftBolmeler.itemAt(1)].map(b => b ? b.sayfa : null) : [tekSayfa]
        for (const o of ogeler)
            if (o)
                for (const v of oku.sayfaVurgulari(o.sira))
                    l.push({ oge: o, v: v })
        if (l.length === 0)
            return
        const simdiki = secimCubugu.acik && secimCubugu.kip === "isaret" ? secimCubugu.isaretAnahtari : ""
        let i = l.findIndex(x => x.v.anahtar === simdiki)
        const s = l[(i + 1) % l.length]
        isaretTiklandi(s.oge, s.v.anahtar, s.v.sinir)
        const b = secimCubugu.bilgi
        secimCubugu.duyur((b.yuva >= 0 ? secimCubugu.renkAdlari[b.yuva] + " vurgu" : "Vurgu")
                          + (b.not && b.not.trim().length > 0 ? ", notlu" : "") + ": " + (b.secili || ""))
    }
    function lugatIstendi() {
        const d = oku.secimDokunusu()
        secimCubugu.kapat()
        if (d.kelime !== undefined)
            ekran.kelimeAc(d)
    }
    // Not al (Görev 9): taslak IsaretDenetleyici'den (kayıt yazmaz), Defter onu ilk yazıyla kaydeder. Vurgunun notu
    // (`anahtar`) aynı yoldan: kaydın kendisi. Defter açılır (Lügat'in yerine), imleç notun alanında.
    function notAl(anahtar) {
        const t = isaretci.notAl(anahtar || "")
        secimCubugu.kapat()
        if (t.anahtar === undefined)
            return
        taslagiAc(t)
    }
    function taslagiAc(t) {
        if (t.yeni && !t.notlu)
            oku.notTaslagiGoster(t.bolum, t.nokta, t.anahtar)
        notIcinPaneliAc(t.sira !== undefined ? t.sira : sonBasilanSira)
        notSayfasi = t.sayfa || ""
        defterPaneli.notAl(t.isaret, t.anahtar)
    }
    // sira: notun ekran sayfası (çift sayfada hangi yanda olduğu). Açık defter (Defter düğmesi) yerleşimini korur.
    function notIcinPaneliAc(sira) {
        if (!defterAcik)
            notIcinAcik = true
        notSagSayfada = cift && sira === oku.sira + 1
        defteriAc()
    }
    // Sayfaya not (tasarım 2026-12-24 N9; çubuktaki kalem, seçim yokken N): seçmeden, ekrandaki son cümleye "Not al".
    // Sayfada not varsa Defter onu açar. Panel o sayfanın notundayken düğme (`kapatir`) paneli kapatır; N imleci nota koyar.
    // Düğmeye çift basmak kapatmaz: ikinci basış odağı nota geri verir (basış onu okumaya almıştı).
    Timer { id: ciftBasisSaati; interval: Qt.styleHints.mouseDoubleClickInterval }
    function sayfayaNot(kapatir) {
        if (kapatir && ekran.sayfaNotuAcik && !ciftBasisSaati.running) {
            defteriKapat()
            return
        }
        if (kapatir && ekran.sayfaNotuAcik && defterPaneli.bekliyor) {
            defterPaneli.tutucuyaOdaklan()
            return
        }
        if (kapatir)
            ciftBasisSaati.restart()
        if (ekran.kaydetmiyor || ekran.guncellendi) {
            ekran.kaydetmiyorAciklamasi()
            return
        }
        if (oku.bekliyor) {
            Bildirim.goster(KitapVekili.metinler.BOLUM_BEKLIYOR)
            return
        }
        if (!oku.hazir)
            return
        const t = isaretci.sayfaNotu(sonBasilanSira)
        secimCubugu.kapat()
        if (t.anahtar === undefined)
            Bildirim.goster("Bu sayfada not alınacak yazı yok")
        else
            taslagiAc(t)
    }
    // Panel, düğmenin açacağı sayfanın notunda mı (düğmenin basılı hâli). Çift sayfada son basılan sayfa, basılmadıysa sol; onda
    // yazı yoksa öbürü (IsaretDenetleyici::sayfaNotu gibi): öbür sayfaya basınca düğme onun notunu açar.
    readonly property bool sayfaNotuAcik: {
        if (!defterGorunur || notSayfasi.length === 0)
            return false
        const s = oku.sira, y = oku.sayfaEtiketi   // sayfa çevrilince yeniden değerlenir
        const ilk = cift && sonBasilanSira === s + 1 ? s + 1 : s
        return (isaretci.sayfaKimligi(ilk) || (cift ? isaretci.sayfaKimligi(2 * s + 1 - ilk) : "")) === notSayfasi
    }
    // Odak bir yazı alanında mı (salt okunur da olsa): harf ve imleç tuşları alanındır.
    function yaziAlaninda() {
        const odak = ekran.Window.activeFocusItem
        return odak !== null && odak.cursorPosition !== undefined
    }
    // Ctrl+→ (yon 1) / Ctrl+← (−1).
    function genislikTusu(yon) {
        const g = Ayarlar.metinGenisligi
        const yeni = OkumaOlculeri.adim(g, yon, width, Ayarlar.punto, cift)
        Ayarlar.metinGenisligi = yeni
        if (yeni !== g)
            tusBalonu.goster(aaPaneli.olcuYazisi(gorunenOlcu))
        else if (cift && OkumaOlculeri.enCok(width, true) < 600)
            tusBalonu.goster("Çift sayfada metin pencereye sığdığı kadar geniştir.")
        else
            tusBalonu.goster(gorunenOlcu + " px · " + (yon < 0 ? "en dar genişlik" : gorunenOlcu >= 1600 ? "en geniş hâli"
                                                                                       : "pencereye sığan en geniş hâli"))
    }
    function otomatikGenislik() {
        Ayarlar.metinGenisligi = 0
        tusBalonu.goster(aaPaneli.olcuYazisi(gorunenOlcu))
    }
    // T (yon 1: koyuya) / Üst+T (−1: açığa). Uçta ayar değişmez (uygulamayı izliyorsa izlemeye devam eder).
    function temaTusu(yon) {
        const yeni = Tema.komsuOkumaTemasi(Tema.okumaTemasi, yon)
        if (yeni !== Tema.okumaTemasi)
            Ayarlar.okumaTemasi = yeni
        tusBalonu.goster(Tema.okumaTemalari.find(t => t.tema === yeni).ad)
    }
    // Sürüklenen kenar bırakıldı.
    function genislikSec(px) {
        Ayarlar.metinGenisligi = OkumaOlculeri.yakala(Math.round(px), width, Ayarlar.punto, cift)
    }
    // N: seçim varken "Not al", yokken "Sayfaya not". Yazı alanındaki N ile silme sorusundaki N değil.
    function notTusu() {
        if (yaziAlaninda() || (secimCubugu.acik && secimCubugu.kip === "silSorusu"))
            return
        if (!ekran.secimVar)
            ekran.sayfayaNot()
        else if (ekran.kaydetmiyor || ekran.guncellendi)
            ekran.kaydetmiyorAciklamasi()
        else
            ekran.notAl()
    }
    // Metindeki 📓: Defter o notta açılır, imleç notun sonunda.
    function notaGit(anahtar) {
        secimCubugu.kapat()
        notIcinPaneliAc(sonBasilanSira)
        notSayfasi = ""
        defterPaneli.notaGitBekle(anahtar)
    }
    function defteriAc() {
        if (lugat.acik)
            lugatPaneli.kapat()
        if (aslinaBakPaneli.acik)
            aslinaBakPaneli.kapat()
        defterAcik = true
    }
    // Açık kitap silindi ya da paketi değişti (Kitaplarım; başka cihazdan da olabilir; R14 KITAP_GUNCELLENDI): söylenir
    // ve geri dönülür (notlar ve vurgular kalır). Üstte başka ekran açıksa o kapanınca.
    property string silinenKitap
    property string kapanisMetni
    // Açık kitabın paketi değişti (kapanış bekliyor: üstte düzenleyici ya da başka ekran): not, vurgu ve yer imi yazılmaz.
    property bool guncellendi: false
    function silineniKapat() {
        if (silinenKitap === "" || silinenKitap !== kitap || StackView.status !== StackView.Active)
            return
        silinenKitap = ""
        resimPenceresi.close()
        disBaglantiPenceresi.close()
        Bildirim.goster(kapanisMetni.length > 0 ? kapanisMetni : KitapVekili.metinler.KITAP_SILINDI)
        if (StackView.index > 0)
            geri()
        else
            Gezgin.kok("Kutuphane")
    }
    Connections {
        target: KitapVekili
        function onKitapSilindi(kimlik) {
            if (kimlik === ekran.kitap) {
                ekran.kapanisMetni = KitapVekili.metinler.KITAP_SILINDI
                ekran.silinenKitap = kimlik
                ekran.silineniKapat()
            }
        }
        function onKitapGuncellendi(kimlik) {
            if (kimlik === ekran.kitap && ekran.silinenKitap === "") {
                ekran.guncellendi = true
                ekran.kapanisMetni = KitapVekili.metinler.KITAP_GUNCELLENDI
                ekran.silinenKitap = kimlik
                ekran.silineniKapat()
            }
        }
    }
    // Eklenen kitabın bağlantısı (OkumaSayfasi.baglanti): iç bağlantı hedef bloğa gider (bölüm başka olabilir), dış adres
    // onay penceresini açar (güvensizse açılmaz; SayfaOgesi zaten yalnız güvenlileri bağlantı sayar).
    function baglantiAc(hedef) {
        secimCubugu.kapat()
        if (hedef.startsWith("#"))
            oku.icBaglantiyaGit(hedef)
        else
            disBaglantiPenceresi.ac(hedef)
    }
    // Kitap açılınca, bir kez: önceki sürümün (kitap ekleme k5) kaydedilmemiş not taslağı varsa yeri söylenir. Birleşmeden
    // (kitap-k5 → anytype) beri yeni not Defter'de yazılır; eski taslak yerel depoya taşınıp Defter'in başında durur
    // (DefterBekleyenleri.eskiTaslak; birleşme k5 I-1).
    property bool taslakSoylendi: false
    Connections {
        target: oku
        function onSayfaDegisti() {
            if (ekran.taslakSoylendi || !oku.hazir)
                return
            ekran.taslakSoylendi = true
            if (DefterBekleyenleri.eskiTaslak(ekran.kitap).length > 0)
                Bildirim.goster(KitapVekili.metinler.KAYDEDILMEMIS_NOT, 6000)
        }
    }
    // Notlar ekranı bu okuyucudan açılır: "Okumaya git" buraya döner (Arama'daki gibi).
    function notlariAc() { Gezgin.ac("Notlar", { kitap: oku.kitap, okuyucuEkrani: ekran }) }
    // Sayfa çevirme, kaydırma ve yeniden dizgi çubuğu kapatır; seçim çubuğundaki seçim (vurgula/not al) bitince de.
    function cubuguKapat() {
        if (secimCubugu.acik)
            secimCubugu.kapat()
    }
    Connections {
        target: oku
        // 📓 için yerinde yeniden dizgi okurun kaydırması değildir: çubuk kalır, seçimin yeni yerine taşınır.
        function onKaydirmaDegisti() {
            if (!oku.yerindeDiziliyor())
                ekran.cubuguKapat()
        }
        function onYerindeDizildi(bolum) { ekran.cubuguYerlestir(bolum) }
        function onSecimDegisti() {
            if (secimCubugu.kip !== "isaret" && !ekran.secimVar)
                ekran.cubuguKapat()
        }
    }
    // Panel açılıp kapanırken kâğıt canlandırılarak kayar (pencere boyutu değişirken değil). Lügat ve Aslını göster
    // aynı yerdedir: biri açılınca öteki kapanır, kâğıt yerinde kalır.
    property bool kagitKayiyor: false
    // Lügat açılınca Aslını göster kapanır (ikisi hiç birlikte açık olmaz).
    readonly property bool lugatAcik: lugat.acik
    onLugatAcikChanged: if (lugatAcik) aslinaBakPaneli.kapat()
    onPanelAcikChanged: kagidiKaydir()
    onNotSagSayfadaChanged: kagidiKaydir()
    function kagidiKaydir() {
        kagitKayiyor = true
        kaymaSaati.restart()
    }
    Timer {
        id: kaymaSaati
        interval: 220
        onTriggered: ekran.kagitKayiyor = false
    }

    Component.onCompleted: {
        SureIzleyici.bolgeAyarla(lugatPaneli, SureIzleyici.Sozluk)
        SureIzleyici.bolgeAyarla(defterPaneli, SureIzleyici.Not)
        kutulariBildir()
        if (hedef)
            oku.ac(kitap, hedef.bolum, hedef.ham, hedef.uzunluk)
        else
            oku.ac(kitap)
    }
    Component.onDestruction: {
        lugat.kapat()
        oku.kapat()
    }

    // Pencere kapanırken son konum ve oturum burada yazılır (aboutToQuit'ten sonra motor yok edilir). Kapanış
    // durdurulduysa (bekleyen metin uyarısı, "Vazgeç") kitap açık kalır: karar pencerenin kapanisSerbest()'inde.
    function notlariYaz() {
        lugatPaneli.notuYaz()
        defterPaneli.bosalt()
    }
    Connections {
        target: ekran.Window.window
        function onClosing(kapanis) {
            ekran.notlariYaz()
            const pencere = ekran.Window.window
            if (!kapanis.accepted
                    || (pencere && typeof pencere.kapanisSerbest === "function" && !pencere.kapanisSerbest()))
                return
            oku.kapat()
        }
    }
    Connections {
        target: Qt.application
        function onStateChanged() { oku.uygulamaEtkin(Qt.application.state === Qt.ApplicationActive) }
    }
    // Üstüne başka ekran açılınca (İçindekiler, arama, başka kitap) bu kitap okunmuyor: süre yazılmaz; dönünce sürer.
    StackView.onDeactivating: oku.ustteAyarla(false)
    StackView.onActivating: oku.ustteAyarla(true)
    // Yığında başka ekran açılınca (İçindekiler) odak geri gelince alınır.
    StackView.onActivated: {
        ekran.forceActiveFocus()
        Qt.callLater(ekran.silineniKapat)
    }

    // Metin kutuları: yerleşim değişince denetleyiciye bildirilir (denetleyici 150 ms erteleyip yeniden dizer).
    function kutulariBildir() {
        oku.kutuAyarla(Qt.size(tekKutu.width, tekKutu.height),
                               genis ? Qt.size(ciftKutu.width, ciftKutu.height) : Qt.size(0, 0))
    }
    QtObject {
        id: tekKutu
        // Ana alan: üst çubuktan alt satıra, iç boşluk 36/28. Ölçüler dosya başında.
        readonly property real olcu: OkumaOlculeri.olcu(Ayarlar.metinGenisligi, ekran.width, Ayarlar.punto, false)
        readonly property real kagitGenislik: Math.min(ekran.width - 56, olcu + 168)
        readonly property real yanBosluk: Math.max(28, Math.min(84, Math.floor((kagitGenislik - olcu) / 2)))
        readonly property real ustBosluk: Math.round(Math.max(40, Math.min(76, 0.085 * ekran.height)))
        readonly property real altBosluk: Math.round(Math.max(56, Math.min(92, 0.10 * ekran.height)))
        readonly property real kagitYukseklik: Math.max(200, ekran.height - tekUst.height - tekAlt.height - 72)
        readonly property real tamMetin: Math.max(100, Math.min(olcu, kagitGenislik - 2 * yanBosluk))
        // Panel açıkken kâğıda kalan alan: 28 … lugatX − 24. Sağ iç boşluk en aza (20) inse de metin
        // kutusu sığmıyorsa metin o alana göre dizilir (dosya başındaki kural).
        readonly property real panelliKalan: ekran.lugatX - 24 - 28
        readonly property bool panelIcinDar: ekran.panelAcik && !ekran.cift && panelliKalan < yanBosluk + tamMetin + 20
        readonly property real width: panelIcinDar ? Math.max(100, panelliKalan - yanBosluk - 20) : tamMetin
        // Daralan metin zaten yeniden dizilir: kalan boşluk iki yana eşit bölünür.
        readonly property real solBosluk: panelIcinDar ? Math.round((panelliKalan - width) / 2) : yanBosluk
        readonly property real height: Math.max(100, kagitYukseklik - ustBosluk - altBosluk)
        onWidthChanged: ekran.kutulariBildir()
        onHeightChanged: ekran.kutulariBildir()
    }
    QtObject {
        id: ciftKutu
        // Ana alan iç boşluğu 28; kitap en çok iki tam ölçü; bölme (kitap − 2 kenar) / 2, iç boşluk 52 52 32, sol bölmenin
        // sağ kenarı 1 px; etiket + 24, altta sayfa numarası + 12.
        readonly property real olcu: OkumaOlculeri.olcu(Ayarlar.metinGenisligi, ekran.width, Ayarlar.punto, true)
        readonly property real kitapGenislik: Math.min(ekran.ciftAlani, 2 * (olcu + 105) + 2)
        readonly property real kitapYukseklik: Math.max(300, ekran.height - ciftUst.height - ciftAlt.height - 56)
        readonly property real bolme: (kitapGenislik - 2 * Tema.kalin) / 2
        readonly property real width: Math.max(100, bolme - 104 - Tema.kalin)
        readonly property real height: Math.max(100, kitapYukseklik - 2 * Tema.kalin - 84 - ciftEtiketOlcu.height - 24
                                                     - sayfaNoOlcu.height - 12)
        onWidthChanged: ekran.kutulariBildir()
        onHeightChanged: ekran.kutulariBildir()
    }
    onGenisChanged: kutulariBildir()
    Yazi { id: ciftEtiketOlcu; visible: false; text: "Ö"; punto: 11 }
    SayfaNumarasi { id: sayfaNoOlcu; visible: false; text: "0" }

    // Yapraktaki sayfa numarası (tek ve çift sayfa): kitap yazısı ne olursa olsun Lora, sitedeki gibi.
    component SayfaNumarasi: Yazi {
        font.family: "Lora"
        punto: 14
        color: ekran.palet.cokSoluk
    }

    Keys.onPressed: (olay) => {
        const k = olay.key
        // Vurgu menüsü ve silme sorusu açıkken kendi tuşları (N not, 1–6 renk, Delete sil; soruda Enter/E, Esc/H).
        if (!(olay.modifiers & (Qt.ControlModifier | Qt.AltModifier | Qt.MetaModifier)) && secimCubugu.tus(k)) {
            olay.accepted = true
            return
        }
        if (k === Qt.Key_V && !(olay.modifiers & (Qt.ControlModifier | Qt.AltModifier | Qt.MetaModifier))) {
            ekran.sonrakiVurgu()
            olay.accepted = true
            return
        }
        if (k === Qt.Key_N && !(olay.modifiers & (Qt.ControlModifier | Qt.AltModifier | Qt.MetaModifier))) {
            if (!olay.isAutoRepeat)
                ekran.notTusu()
            olay.accepted = true
            return
        }
        if (k === Qt.Key_T && !(olay.modifiers & (Qt.ControlModifier | Qt.AltModifier | Qt.MetaModifier))) {
            if (!olay.isAutoRepeat && !ekran.yaziAlaninda())
                ekran.temaTusu(olay.modifiers & Qt.ShiftModifier ? -1 : 1)
            olay.accepted = true
            return
        }
        if ((olay.modifiers & Qt.ControlModifier) && !(olay.modifiers & (Qt.AltModifier | Qt.MetaModifier))
                && (k === Qt.Key_Left || k === Qt.Key_Right || k === Qt.Key_0)) {
            if (!ekran.yaziAlaninda())
                k === Qt.Key_0 ? ekran.otomatikGenislik() : ekran.genislikTusu(k === Qt.Key_Right ? 1 : -1)
            olay.accepted = true
            return
        }
        if (olay.modifiers & Qt.ControlModifier) {
            if (k === Qt.Key_F) { ekran.ara(); olay.accepted = true }
            else if (k === Qt.Key_C && ekran.secimVar) { isaretci.kopyala(); olay.accepted = true }
            else if (k === Qt.Key_D) { ekran.yerImiDegistir(); olay.accepted = true }
            return
        }
        if (k === Qt.Key_Left || k === Qt.Key_PageUp) oku.onceki()
        else if (k === Qt.Key_Right || k === Qt.Key_PageDown) oku.sonraki()
        else if (k === Qt.Key_Space)
            ekran.cift ? oku.sonraki() : oku.ekranKaydir((olay.modifiers & Qt.ShiftModifier) ? -1 : 1)
        else if (!ekran.cift && k === Qt.Key_Down) oku.satirKaydir(1)
        else if (!ekran.cift && k === Qt.Key_Up) oku.satirKaydir(-1)
        else if (k === Qt.Key_Home) oku.ilk()
        else if (k === Qt.Key_End) oku.son()
        else if (k === Qt.Key_Escape) {
            if (solTutamak.suruyor || sagTutamak.suruyor) {   // olağanı tutamağın kendi kısayoludur
                solTutamak.vazgec()
                sagTutamak.vazgec()
            } else if (secimCubugu.acik || ekran.secimVar) {
                secimCubugu.kapat()
            } else if (lugat.acik) {
                lugatPaneli.kapat()
                ekran.forceActiveFocus()
            } else if (aslinaBakPaneli.acik) {
                aslinaBakPaneli.kapat()
            } else if (ekran.defterAcik) {
                ekran.defteriKapat()
            } else if (!escKorumasi.running) {
                ekran.geri()
            }
        }
        else return
        olay.accepted = true
    }

    // ---- Tek sayfa üst çubuğu ----
    UstCubuk {
        id: tekUst
        objectName: "tekUstCubuk"
        z: 2
        visible: !ekran.cift
        width: parent.width
        ustBosluk: 10
        yanBosluk: 28
        RowLayout {
            id: tekSatir
            width: parent.width
            spacing: 12
            IkinciDugme {
                id: tekGeri
                objectName: "geriDugmesi"
                focusPolicy: Qt.TabFocus
                simge: "geri"
                Accessible.name: "Kütüphaneye dön"
                onClicked: ekran.geri()
            }
            Column {
                Layout.fillWidth: true
                Yazi {
                    id: tekKitapBasligi
                    width: parent.width
                    objectName: "ustKitapBasligi"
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
            // Sözlük ve Anytype durumu (§7.11, P32): düğmelerden sessiz iki hap; yer daralınca yalnız simgeler.
            Row {
                Layout.alignment: Qt.AlignVCenter
                spacing: 8
                BaglantiNoktasi {
                    id: tekSozluk
                    // Bağlantı dosyası yokken gizli (kırmızı "Sözlük bağlı değil" değil; panel kartı açıklar).
                    baglanti: VeriVekili.baglantiVar ? SozlukVekili.baglanti : 0
                    yaziGorunur: ekran.tekEtiketli
                }
                DurumGostergesi {
                    id: tekAnytype
                    objectName: "anytypeGostergesi"
                    etiket: "Anytype"
                    durum: AnytypeVekili.gosterge
                    baslik: AnytypeVekili.gostergeBasligi
                    aciklama: AnytypeVekili.gostergeAciklamasi
                    sayi: AnytypeVekili.gostergeSayisi
                    tiklanabilir: true
                    yaziGorunur: ekran.tekEtiketli
                    onClicked: ekran.anytypeAyarlariniAc()
                }
            }
            Row {
                id: tekDugmeler
                spacing: 8
                SozlukteAraDugmesi { objectName: "sozlukteAraDugmesi"; onClicked: ekran.sozlukteAra() }
                IkinciDugme {
                    objectName: "icindekilerDugmesi"
                    focusPolicy: Qt.TabFocus
                    text: "İçindekiler"
                    onClicked: ekran.icindekileriAc()
                }
                IkinciDugme {
                    objectName: "asliniGosterDugmesi"
                    visible: oku.pdf
                    focusPolicy: Qt.TabFocus
                    text: KitapVekili.metinler.ASLINI_GOSTER
                    down: pressed || aslinaBakPaneli.acik
                    onClicked: ekran.asliniGosterDegistir()
                }
                AaDugmesi { id: tekAaDugmesi; objectName: "aaDugmesi"; panel: aaPaneli }
                IkinciDugme {
                    objectName: "yerImiDugmesi"
                    opacity: ekran.kaydetmiyor || ekran.yerImiEklenemez ? 0.45 : 1
                    focusPolicy: Qt.TabFocus
                    simge: "yerimi"
                    simgeBoyu: 16
                    simgeRengi: oku.yerImi.length > 0 ? Tema.vurgu : yaziRengi
                    simgeDolgusu: oku.yerImi.length > 0 ? Tema.vurgu : "transparent"
                    Accessible.name: "Yer imi"
                    onClicked: ekran.yerImiDegistir()
                }
                IkinciDugme {
                    objectName: "defterDugmesi"
                    focusPolicy: Qt.TabFocus
                    simge: "defter"
                    simgeRengi: ekran.defterGorunur ? Tema.vurgu : yaziRengi
                    Accessible.name: "Defter"
                    Accessible.checkable: true
                    Accessible.checked: ekran.defterGorunur
                    onClicked: ekran.defteriDegistir()
                }
                // Tek basışla sağda bu sayfanın notu, imleç hazır; aynı düğme kapatır. Notlar listesi panelin içinde.
                IkinciDugme {
                    objectName: "sayfaNotuDugmesi"
                    opacity: ekran.kaydetmiyor || ekran.guncellendi ? 0.45 : 1
                    focusPolicy: Qt.TabFocus
                    simge: "kalem"
                    simgeBoyu: 16
                    simgeRengi: ekran.sayfaNotuAcik ? Tema.vurgu : yaziRengi
                    text: "Sayfa notu"
                    Accessible.checkable: true
                    Accessible.checked: ekran.sayfaNotuAcik
                    onClicked: ekran.sayfayaNot(true)
                }
            }
        }
    }

    // ---- Çift sayfa üst çubuğu ----
    UstCubuk {
        id: ciftUst
        objectName: "ciftUstCubuk"
        z: 2
        visible: ekran.cift
        width: parent.width
        ustBosluk: 10
        yanBosluk: 28
        RowLayout {
            id: ciftSatir
            width: parent.width
            spacing: 12
            IkinciDugme {
                id: ciftGeri
                objectName: "ciftGeriDugmesi"
                focusPolicy: Qt.TabFocus
                simge: "geri"
                yukseklik: 38
                Accessible.name: "Kütüphaneye dön"
                onClicked: ekran.geri()
            }
            Column {
                Layout.fillWidth: true
                Yazi {
                    id: ciftKitapBasligi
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
            Row {
                Layout.alignment: Qt.AlignVCenter
                spacing: 6
                BaglantiNoktasi {
                    id: ciftSozluk
                    objectName: "ciftBaglantiNoktasi"
                    baglanti: VeriVekili.baglantiVar ? SozlukVekili.baglanti : 0
                    yukseklik: 38
                    yaziGorunur: ekran.ciftEtiketli
                }
                DurumGostergesi {
                    id: ciftAnytype
                    objectName: "ciftAnytypeGostergesi"
                    etiket: "Anytype"
                    durum: AnytypeVekili.gosterge
                    baslik: AnytypeVekili.gostergeBasligi
                    aciklama: AnytypeVekili.gostergeAciklamasi
                    sayi: AnytypeVekili.gostergeSayisi
                    tiklanabilir: true
                    yukseklik: 38
                    yaziGorunur: ekran.ciftEtiketli
                    onClicked: ekran.anytypeAyarlariniAc()
                }
            }
            Row {
                id: ciftDugmeler
                spacing: 6
                SozlukteAraDugmesi { objectName: "ciftSozlukteAraDugmesi"; yukseklik: 38; onClicked: ekran.sozlukteAra() }
                IkinciDugme { text: "İçindekiler"; yukseklik: 38; focusPolicy: Qt.TabFocus; onClicked: ekran.icindekileriAc() }
                IkinciDugme {
                    objectName: "ciftAsliniGosterDugmesi"
                    visible: oku.pdf
                    focusPolicy: Qt.TabFocus
                    text: KitapVekili.metinler.ASLINI_GOSTER
                    yukseklik: 38
                    down: pressed || aslinaBakPaneli.acik
                    onClicked: ekran.asliniGosterDegistir()
                }
                AaDugmesi { id: ciftAaDugmesi; objectName: "ciftAaDugmesi"; yukseklik: 38; panel: aaPaneli }
                IkinciDugme {
                    objectName: "ciftYerImiDugmesi"
                    opacity: ekran.kaydetmiyor || ekran.yerImiEklenemez ? 0.45 : 1
                    focusPolicy: Qt.TabFocus
                    simge: "yerimi"
                    simgeBoyu: 16
                    yukseklik: 38
                    simgeRengi: oku.yerImi.length > 0 ? Tema.vurgu : yaziRengi
                    simgeDolgusu: oku.yerImi.length > 0 ? Tema.vurgu : "transparent"
                    Accessible.name: "Yer imi"
                    onClicked: ekran.yerImiDegistir()
                }
                IkinciDugme {
                    objectName: "ciftDefterDugmesi"
                    focusPolicy: Qt.TabFocus
                    simge: "defter"
                    yukseklik: 38
                    simgeRengi: ekran.defterGorunur ? Tema.vurgu : yaziRengi
                    Accessible.name: "Defter"
                    Accessible.checkable: true
                    Accessible.checked: ekran.defterGorunur
                    onClicked: ekran.defteriDegistir()
                }
                // Tek basışla sağda bu sayfanın notu, imleç hazır; aynı düğme kapatır. Notlar listesi panelin içinde.
                IkinciDugme {
                    objectName: "ciftSayfaNotuDugmesi"
                    opacity: ekran.kaydetmiyor || ekran.guncellendi ? 0.45 : 1
                    focusPolicy: Qt.TabFocus
                    simge: "kalem"
                    simgeBoyu: 16
                    simgeRengi: ekran.sayfaNotuAcik ? Tema.vurgu : yaziRengi
                    text: "Sayfa notu"
                    yukseklik: 38
                    Accessible.checkable: true
                    Accessible.checked: ekran.sayfaNotuAcik
                    onClicked: ekran.sayfayaNot(true)
                }
                Item { width: 10; height: 1 }
                DugmeTemeli {
                    objectName: "tekSayfaDugmesi"
                    focusPolicy: Qt.TabFocus
                    birincil: false
                    text: "Tek sayfa"
                    yukseklik: 38
                    onClicked: Ayarlar.ciftSayfa = false
                }
                DugmeTemeli {
                    objectName: "ciftSayfaDugmesi"
                    focusPolicy: Qt.TabFocus
                    birincil: true
                    text: "Çift sayfa"
                    yukseklik: 38
                    onClicked: Ayarlar.ciftSayfa = true
                }
            }
        }
    }

    // ---- Kaydetmeyen kip şeridi (üst çubuğun hemen altı; kâğıtla üst çubuk arasındaki boşluğa oturur) ----
    KaydetmeyenKipSeridi {
        id: kaydetmeyenKipSeridi
        z: 2
        y: ekran.cift ? ciftUst.height : tekUst.height
        width: parent.width
        visible: AnytypeVekili.oturumDurumu === "kaydetmiyor" || AnytypeVekili.oturumDurumu === "bekleniyor"
                 || AnytypeVekili.oturumDurumu === "yanitYok"
        durum: AnytypeVekili.oturumDurumu
        cihazAdi: AnytypeVekili.baskaCihazAdi
        onKapatIstendi: AnytypeVekili.kapatmaIste()
        onYineDeKaydetIstendi: AnytypeVekili.yineDeKaydet()
    }

    // ---- Tek sayfa ----
    OkumaKagidi {
        id: kagit
        objectName: "kagit"
        palet: ekran.palet
        visible: !ekran.cift
        readonly property real tamGenislik: tekKutu.kagitGenislik
        readonly property real ortaX: Math.round((ekran.width - tamGenislik) / 2)
        // Panel açıkken kâğıda kalan alan: 28 … lugatX − 24.
        readonly property real kalan: tekKutu.panelliKalan
        // Kâğıt kalan alana sığmıyorsa yalnız sağ iç boşluğu (en az 20'ye; kaydırma tutamağı orada) daralır: metin kutusu
        // ve dizgi değişmez. O da yetmezse metin kutusu daralır (tekKutu.panelIcinDar): kâğıt yine kalan alanı doldurur.
        readonly property bool daralir: ekran.panelAcik && kalan < tamGenislik
                                        && kalan >= tekKutu.yanBosluk + tekKutu.width + 20
        // Panel (Defter, Lügat) açıkken kalan alanın ortasında (P28, P31); sığmazsa sola (28) dayanır.
        readonly property real panelliX: Math.max(28, Math.min(Math.round((ekran.lugatX - tamGenislik) / 2),
                                                               28 + kalan - tamGenislik))
        readonly property real yerlesikX: ekran.panelAcik ? panelliX : ortaX
        // Sayfa düğmelerine iki yanda da yer (44 + 28 px) var mı: düğmeler birlikte görünür ya da birlikte gizlenir (P28).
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

        Yazi {
            id: tekEtiket
            objectName: "tekEtiket"
            x: tekKutu.solBosluk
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
            x: tekKutu.solBosluk
            y: tekKutu.ustBosluk   // tam piksel: katmandaki yazı keskin kalır
            width: tekKutu.width
            height: tekKutu.height
            // Kaydırılabilir sayfada görünümün kesilen kenarları yumuşak solar (üstte kaydırılmışsa, altta sonda değilse):
            // kenarda yarım kalan satır sert kesilmez. Yalnız uzun sayfada katman (her karede bir doku çizimi).
            readonly property bool solar: !ekran.cift && oku.icerikYuksekligi > height + 1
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
                onAsil: (kaynakSayfa) => ekran.asliniGoster(kaynakSayfa)
                onOdakBirakildi: ekran.forceActiveFocus()
                // sira: büyümede (sayfaDegisti) yeniden değerlenir
                bekliyor: oku.sira >= -1 && tekSayfa.bolum >= 0 && oku.bolumBekliyor(tekSayfa.bolum)
                bekleyenBaslik: tekSayfa.bolumBasligi
                aracAcik: secimCubugu.acik
                onAraciKapat: secimCubugu.kapat()
                onSecimBitti: (sinir) => ekran.secimBitti(tekSayfa, sinir)
                onIsaretTiklandi: (anahtar, sinir) => ekran.isaretTiklandi(tekSayfa, anahtar, sinir)
                onNotIsaretiTiklandi: (anahtar) => ekran.notaGit(anahtar)
                objectName: "tekSayfa"
                // Görünüm (kaydırma) resim penceresi için: bir ekran üstü/altı dışındaki resimler bırakılır.
                gorunurAralik: Qt.point(Math.round(tekGorunum.kaydirma), Math.round(tekGorunum.kaydirma) + tekGorunum.height)
                x: tekPencere.yanPay
                y: -Math.round(tekGorunum.kaydirma)
                width: tekKutu.width
                height: Math.max(tekKutu.height, icerikYuksekligi)
                sira: oku.sira
            }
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
            visible: !ekran.cift && oku.icerikYuksekligi > tekGorunum.height + 1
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
            x: tekKutu.solBosluk + tekKutu.width
               + Math.min(24, Math.max(0, (kagit.width - tekKutu.solBosluk - tekKutu.width - width) / 2))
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
            opacity: !ekran.cift && sonrakiVar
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

    // Tek sayfada ekrandaki oklar: kâğıdın iki yanında, dikey ortada (iki yanda da 44 + 28 px yer varsa; ikisi birlikte).
    IkinciDugme {
        objectName: "tekOncekiDugmesi"
        visible: !ekran.cift && kagit.dugmeyeYer
        focusPolicy: Qt.TabFocus
        simge: "geri"
        Accessible.name: "Önceki sayfa"
        x: kagit.x - width - Math.min(28, (kagit.x - width) / 2)
        y: kagit.y + (kagit.height - height) / 2
        onClicked: oku.onceki()
    }
    IkinciDugme {
        objectName: "tekSonrakiDugmesi"
        visible: !ekran.cift && kagit.dugmeyeYer
        focusPolicy: Qt.TabFocus
        simge: "ileri"
        Accessible.name: "Sonraki sayfa"
        x: kagit.x + kagit.width + Math.min(28, (kagit.x - width) / 2)
        y: kagit.y + (kagit.height - height) / 2
        onClicked: oku.sonraki()
    }

    // Tek sayfa alt satırı (font-size 13; iç boşluk 12 28 18; aralık 16)
    Item {
        id: tekAlt
        visible: !ekran.cift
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

    // ---- Çift sayfa ----
    OkumaKagidi {
        id: kitapPaneli
        objectName: "kitapPaneli"
        palet: ekran.palet
        visible: ekran.cift
        // Defter açıkken panelin solundaki alanın ortası.
        // Sağ sayfanın notunda kitap sola kayar: sağ sayfa panelin solunda bütünüyle görünür.
        readonly property real ortaX: Math.round((ekran.width - width) / 2)
        x: ekran.defterYer ? Math.round(28 + (ekran.ciftAlani - width) / 2)
           : ekran.notIcinAcik && ekran.notSagSayfada ? Math.min(ortaX, Math.round(ekran.lugatX - 24 - width)) : ortaX
        Behavior on x {
            enabled: ekran.kagitKayiyor
            NumberAnimation { duration: 180; easing.type: Easing.OutCubic }
        }
        y: ciftUst.height + 28
        width: ciftKutu.kitapGenislik
        height: ciftKutu.kitapYukseklik

        Rectangle {   // sol bölmenin sağ kenarı
            x: Tema.kalin + ciftKutu.bolme - Tema.kalin
            y: Tema.kalin
            width: Tema.kalin
            height: parent.height - 2 * Tema.kalin
            color: ekran.palet.cizgi
        }
        Repeater {
            id: ciftBolmeler
            model: 2
            Item {
                id: bolme
                required property int index
                property alias sayfa: ciftSayfa
                x: Tema.kalin + index * ciftKutu.bolme
                y: Tema.kalin
                width: ciftKutu.bolme
                height: kitapPaneli.height - 2 * Tema.kalin
                Yazi {
                    id: ciftEtiket
                    x: 52
                    y: 52
                    width: parent.width - 104 - Tema.kalin
                    horizontalAlignment: Text.AlignHCenter
                    elide: Text.ElideRight
                    // Sol bölme bölümü, sağ bölme kısmı gösterir (tuvalde "Yirminci Mektup" / "İkinci Makam").
                    text: Yardimci.buyukHarf(bolme.index === 0 ? ciftSayfa.bolumBasligi
                                                              : (ciftSayfa.kisimBasligi || ciftSayfa.bolumBasligi))
                    opacity: ciftSayfa.bolumBasi || oku.katliAnahtar(ciftSayfa.ilkBlok) === oku.katliAnahtar(text) ? 0 : 1
                    punto: 11
                    harfAraligi: 0.14
                    color: ekran.palet.soluk
                }
                OkumaSayfasi {
                    id: ciftSayfa
                    denetleyici: oku
                    palet: ekran.palet
                    ipucuKabi: ekran
                    ipucuAlani: ekran.kagitAlani
                    onDipnot: (html, yer, numara) => dipnotPenceresi.goster(html, ekran.ekranda(ciftSayfa, yer), ekran.kagitAlani, numara)
                    onKelime: (dokunus) => ekran.kelimeAc(dokunus)
                    onBaglanti: (hedef) => ekran.baglantiAc(hedef)
                    onResim: (yol, alt) => resimPenceresi.ac(yol, alt)
                    onAsil: (kaynakSayfa) => ekran.asliniGoster(kaynakSayfa)
                    onOdakBirakildi: ekran.forceActiveFocus()
                    bekliyor: oku.sira >= -1 && ciftSayfa.dolu && ciftSayfa.bolum >= 0
                              && oku.bolumBekliyor(ciftSayfa.bolum)
                    bekleyenBaslik: ciftSayfa.bolumBasligi
                    aracAcik: secimCubugu.acik
                    onAraciKapat: secimCubugu.kapat()
                    onSecimBitti: (sinir) => ekran.secimBitti(ciftSayfa, sinir)
                    onIsaretTiklandi: (anahtar, sinir) => ekran.isaretTiklandi(ciftSayfa, anahtar, sinir)
                    onNotIsaretiTiklandi: (anahtar) => ekran.notaGit(anahtar)
                    objectName: "ciftSayfa" + bolme.index
                    x: 52
                    y: ciftEtiket.y + ciftEtiket.height + 24
                    width: ciftKutu.width
                    height: ciftKutu.height
                    sira: oku.sira + bolme.index
                }
                MouseArea {   // hangi sayfaya basıldığı (yalnız gözlenir; basış alttakine geçer)
                    z: 1
                    anchors.fill: parent
                    acceptedButtons: Qt.AllButtons
                    onPressed: (olay) => {
                        ekran.sonBasilanSira = ciftSayfa.sira
                        olay.accepted = false
                    }
                }
                SayfaNumarasi {
                    objectName: "ciftSayfaNo" + bolme.index
                    anchors.horizontalCenter: parent.horizontalCenter
                    anchors.horizontalCenterOffset: -Tema.kalin / 2
                    anchors.bottom: parent.bottom
                    anchors.bottomMargin: 32
                    text: !ciftSayfa.dolu ? "" : ciftSayfa.basiliNo.length > 0 ? ciftSayfa.basiliNo
                                                                                : oku.bolumIciSira + bolme.index
                }
            }
        }
        // Kurdele: sağ bölmenin üstünde, sağdan 56 px, 18 × 70, vurgu; alt ucu V oyuklu. Yalnız gösterilen iki sayfada
        // yer imi varken (Karar 5).
        Shape {
            objectName: "kurdele"
            visible: oku.yerImi.length > 0
            x: kitapPaneli.width - Tema.kalin - 56 - 18
            y: Tema.kalin
            width: 18
            height: 70
            preferredRendererType: Shape.CurveRenderer
            ShapePath {
                strokeWidth: -1
                fillColor: ekran.palet.vurgu
                startX: 0; startY: 0
                PathLine { x: 18; y: 0 }
                PathLine { x: 18; y: 70 }
                PathLine { x: 9; y: 56 }
                PathLine { x: 0; y: 70 }
                PathLine { x: 0; y: 0 }
            }
        }
    }

    // ---- Okuma alanının kenarları ----
    // Kâğıdın kardeşi, üst çubuk ile panellerin altında (z 1).
    KenarTutamagi { id: solTutamak; objectName: "genislikTutamagiSol"; solda: true }
    KenarTutamagi { id: sagTutamak; objectName: "genislikTutamagiSag" }
    component KenarTutamagi: GenislikTutamagi {
        readonly property Item alan: ekran.cift ? kitapPaneli : kagit
        z: 1
        x: solda ? alan.x - 8 : alan.x + alan.width - 4
        y: alan.y
        height: alan.height
        baslangic: ekran.gorunenOlcu
        carpan: ekran.cift ? 1 : 2
        enCok: OkumaOlculeri.enCok(ekran.width, ekran.cift)
        acik: ekran.tutamakVar
        onBirakildi: (px) => ekran.genislikSec(px)
        onOtomatikIstendi: Ayarlar.metinGenisligi = 0
        // Sürüklemeyi bırakan Esc'in hemen ardından gelen ikincisi kitaptan çıkarmaz.
        onSuruyorChanged: if (!suruyor) escKorumasi.restart()
    }
    GenislikOnizleme {
        objectName: "genislikOnizleme"
        z: 1
        anchors.fill: parent
        // Süren tutamağın (yakalanmış) ölçüsü, yoksa Aa kaydırıcısınınki. Yan panel açıkken kâğıt ortada değildir: gösterilmez.
        px: {
            const ham = Math.max(solTutamak.px, sagTutamak.px)
            if (ham < 0)
                return ekran.panelAcik ? -1 : aaPaneli.olcuOnizleme
            return OkumaOlculeri.gorunen(OkumaOlculeri.yakala(Math.round(ham), ekran.width, Ayarlar.punto, ekran.cift), ekran.width,
                                         Ayarlar.punto, ekran.cift)
        }
        ortaX: ekran.cift ? kitapPaneli.x + kitapPaneli.width / 2 : kagit.x + kagit.width / 2
        carpan: ekran.cift ? 1 : 2
        disPay: ekran.cift ? 106 : Math.min(84, (ekran.width - 56 - px) / 2)
        metin: aaPaneli.olcuYazisi(px)
    }
    // Kısayolun sonucu: kâğıdın altında 1,2 sn.
    OkumaBalonu {
        id: tusBalonu
        objectName: "tusBalonu"
        readonly property Item alan: ekran.cift ? kitapPaneli : kagit
        function goster(yazi) {
            metin = yazi
            acik = true
            balonSaati.restart()
            Accessible.announce(yazi)
        }
        property bool acik: false
        z: 4
        x: Math.round(ekran.kagitAlani.x + (ekran.kagitAlani.width - width) / 2)
        y: Math.round(alan.y + alan.height + (ekran.cift ? 28 : 36) / 2 - height / 2)
        opacity: acik ? 1 : 0
        visible: acik || opacity > 0
        Behavior on opacity { NumberAnimation { duration: Yardimci.hareketAzalt ? 0 : 120 } }
        Accessible.role: Accessible.StaticText
        Accessible.name: metin
        Timer { id: balonSaati; interval: 1200; onTriggered: tusBalonu.acik = false }
    }

    // Çift sayfa alt satırı (iç boşluk 10 28 18; aralık 16; Sayfa etiketi ile kaydırıcı arası 12)
    Item {
        id: ciftAlt
        visible: ekran.cift
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        height: 10 + 40 + 18
        RowLayout {
            x: 28
            y: 10
            width: parent.width - 56
            height: 40
            spacing: 16
            IkinciDugme {
                objectName: "oncekiDugmesi"
                focusPolicy: Qt.TabFocus
                simge: "geri"
                Accessible.name: "Önceki sayfa"
                onClicked: oku.onceki()
            }
            RowLayout {
                Layout.fillWidth: true
                spacing: 12
                Yazi { text: oku.sonBasiliNo > 0 ? "Sayfa" : "Bölüm"; punto: 13 }
                SayfaKaydirici {
                    id: kaydirici
                    objectName: "sayfaKaydirici"
                    focusPolicy: Qt.TabFocus
                    Layout.fillWidth: true
                    basili: oku.sonBasiliNo > 0
                    from: 1
                    to: Math.max(1, basili ? oku.sonBasiliNo : oku.bolumSayisi)
                    deger: basili ? oku.basiliNo : oku.bolum + 1
                    onSecildi: (d) => basili ? oku.basiliSayfayaGit(d) : oku.konumaGit(d - 1, 0)
                }
            }
            Yazi {
                objectName: "ciftEtiketi"
                text: kaydirici.pressed ? (kaydirici.basili ? kaydirici.secili + " / " + oku.sonBasiliNo
                                                            : "Bölüm " + kaydirici.secili + " / " + oku.bolumSayisi)
                                        : oku.ciftEtiketi
                punto: 13
                color: ekran.palet.soluk
            }
            IkinciDugme {
                objectName: "sonrakiDugmesi"
                focusPolicy: Qt.TabFocus
                simge: "ileri"
                Accessible.name: "Sonraki sayfa"
                onClicked: oku.sonraki()
            }
        }
    }

    Yazi {
        anchors.centerIn: parent
        visible: oku.hata.length > 0
        width: Math.min(560, parent.width - 80)
        wrapMode: Text.Wrap
        horizontalAlignment: Text.AlignHCenter
        text: "Kitap açılamadı: " + oku.hata
        punto: 15
        color: Tema.soluk
    }

    // Tekerlek ve izleme dörtgeni (ekranın her yerinde; düğmeler tıklamayı kendileri alır).
    WheelHandler {
        acceptedDevices: PointerDevice.Mouse | PointerDevice.TouchPad
        onWheel: (olay) => {
            oku.tekerlek(Qt.point(olay.angleDelta.x, olay.angleDelta.y),
                         Qt.point(olay.pixelDelta.x, olay.pixelDelta.y), olay.phase)
            olay.accepted = true
        }
    }

    // Lügat paneli (tek sayfada kâğıtla, çift sayfada kitap paneliyle aynı dikey aralıkta).
    LugatPaneli {
        id: lugatPaneli
        z: 3
        lugat: lugat
        x: ekran.lugatX
        y: ekran.cift ? kitapPaneli.y : kagit.y
        width: ekran.lugatGenislik
        height: ekran.cift ? kitapPaneli.height : kagit.height
        kipSeridiGorunur: kaydetmeyenKipSeridi.visible
        onMaddeAc: (site, maddeId) => buyukPencereOgesi.ac(site, maddeId, true)
    }
    // Aslını göster paneli (Görev 14): Lügat'ın yerinde, aynı boyda.
    AslinaBakPaneli {
        id: aslinaBakPaneli
        z: 3
        kitap: oku.kitap
        toplam: oku.pdfSayfaSayisi
        x: ekran.lugatX
        y: lugatPaneli.y
        width: ekran.lugatGenislik
        height: lugatPaneli.height
        onKapandi: ekran.forceActiveFocus()
    }

    // PDF_TARANMIS (S12): taranmış PDF'in bu cihazdaki ilk açılışında bir kez; kâğıdın üst kenarında, okuma temasının
    // kart renkleriyle. Kendiliğinden kaybolmaz; RESMI_KAPAT ile kapanır. Ekrana çıkınca "gösterildi" yazılır.
    readonly property bool taranmisSorulur: oku.taranmis && oku.hazir && StackView.status === StackView.Active
    onTaranmisSorulurChanged: {
        if (taranmisSorulur && !Ayarlar.taranmisGosterildi(oku.kitap)) {
            taranmisBandi.acik = true
            Ayarlar.taranmisGosterildiYaz(oku.kitap)
            taranmisYazisi.Accessible.announce(KitapVekili.metinler.PDF_TARANMIS)
        }
    }
    Rectangle {
        id: taranmisBandi
        objectName: "taranmisBandi"
        property bool acik: false
        z: 3
        readonly property Item alan: ekran.cift ? kitapPaneli : kagit
        width: Math.min(alan.width - 32, 620)
        height: Math.max(48, taranmisYazisi.implicitHeight + 16)
        x: Math.round(alan.x + (alan.width - width) / 2)
        y: alan.y + 12
        radius: 16
        color: ekran.palet.yuzey
        border.width: Tema.kalin
        border.color: ekran.palet.cizgi
        antialiasing: true
        opacity: acik ? 1 : 0
        visible: opacity > 0
        Behavior on opacity { NumberAnimation { duration: 180; easing.type: Easing.OutCubic } }
        Accessible.role: Accessible.AlertMessage
        Accessible.name: KitapVekili.metinler.PDF_TARANMIS
        KartGolgesi { anchors.fill: parent; yaricap: 16; z: -1 }
        Rectangle {   // vurgunun yumuşak tonu (okunurluk: yazı govde, zemin açık)
            anchors.fill: parent
            anchors.margins: Tema.kalin
            radius: parent.radius - Tema.kalin
            color: ekran.palet.vurgu
            opacity: 0.08
        }
        MouseArea { anchors.fill: parent }   // alttaki sayfaya geçmez
        Simge {
            id: taranmisSimgesi
            x: 16
            anchors.verticalCenter: parent.verticalCenter
            ad: "taranmis"
            boyut: 20
            renk: ekran.palet.vurgu
        }
        Text {
            id: taranmisYazisi
            objectName: "taranmisYazisi"
            x: taranmisSimgesi.x + taranmisSimgesi.width + 12
            anchors.verticalCenter: parent.verticalCenter
            width: taranmisKapat.x - 8 - x
            wrapMode: Text.Wrap
            text: KitapVekili.metinler.PDF_TARANMIS
            color: ekran.palet.govde
            font.family: Tema.govdeAilesi
            font.pixelSize: 14
            lineHeight: 20
            lineHeightMode: Text.FixedHeight
        }
        AbstractButton {
            id: taranmisKapat
            objectName: "taranmisKapat"
            anchors.right: parent.right
            anchors.rightMargin: 4
            anchors.verticalCenter: parent.verticalCenter
            width: 40
            height: 40
            hoverEnabled: true
            focusPolicy: Qt.TabFocus
            Accessible.name: KitapVekili.metinler.RESMI_KAPAT
            onClicked: {
                taranmisBandi.acik = false
                ekran.forceActiveFocus()
            }
            background: Rectangle {
                radius: 20
                color: ekran.palet.govde
                opacity: taranmisKapat.down ? 0.12 : taranmisKapat.hovered ? 0.06 : 0
            }
            contentItem: Item {
                Simge {
                    anchors.centerIn: parent
                    ad: "kapat"
                    boyut: 16
                    renk: ekran.palet.soluk
                }
            }
        }
    }

    // Defter paneli (Lügat'in yerinde).
    DefterPaneli {
        id: defterPaneli
        z: 3
        acik: ekran.defterGorunur
        palet: ekran.palet
        kitap: ekran.defterAcik ? oku.kitap : ""
        x: lugatPaneli.x
        y: lugatPaneli.y
        width: lugatPaneli.width
        height: lugatPaneli.height
        onKapatIstendi: ekran.defteriKapat()
        onOdakBirakildi: ekran.okumayaOdaklan()
        onEscIstendi: ekran.paneldeEsc()
        onKapanisSurer: {
            ekran.defteriKapat()
            escKorumasi.restart()
        }
        onNotlarIstendi: ekran.notlariAc()
        onTaslakBitti: (anahtar, kaydedildi) => oku.notTaslagiKaldir(anahtar, kaydedildi)
        onKitaptaGoster: (bolum, ham, uzunluk) => ekran.konumaGit(oku.kitap, bolum, ham, uzunluk)
        onKelime: (dokunus) => ekran.kelimeAc(dokunus)
        onDipnot: (html, yer, numara) => dipnotPenceresi.goster(html, ekran.mapFromItem(null, yer.x, yer.y, yer.width, yer.height),
                                                                 Qt.rect(x, y, width, height), numara)
    }
    // Defter'de yazarken panelin dışına basmak odağı okumaya verir; basış alttakine geçer (yalnız gözlenir).
    MouseArea {
        objectName: "defterOdakGozcusu"
        z: 5
        anchors.fill: parent
        enabled: defterPaneli.odakta
        acceptedButtons: Qt.AllButtons
        onPressed: (olay) => {
            if (!defterPaneli.contains(mapToItem(defterPaneli, olay.x, olay.y)))
                ekran.okumayaOdaklan()
            olay.accepted = false
        }
    }

    // Çubuk açıkken üst çubuğa ya da Lügat paneline basmak çubuğu kapatır; basış alttakine geçer (yalnız gözlenir).
    MouseArea {
        objectName: "ustCubukGozcusu"
        z: 5
        enabled: secimCubugu.acik
        width: ekran.width
        height: ekran.cift ? ciftUst.height : tekUst.height
        onPressed: (olay) => {
            ekran.cubuguKapat()
            olay.accepted = false
        }
    }
    MouseArea {
        objectName: "lugatPaneliGozcusu"
        z: 5
        enabled: secimCubugu.acik && ekran.panelAcik
        x: lugatPaneli.x
        y: lugatPaneli.y
        width: lugatPaneli.width
        height: lugatPaneli.height
        onPressed: (olay) => {
            ekran.cubuguKapat()
            olay.accepted = false
        }
    }

    // Seçim çubuğu ve vurgu menüsü (Lügat panelinin üstünde).
    SecimCubugu {
        id: secimCubugu
        z: 4
        isaretci: isaretci
        alan: ekran.kagitAlani
        kaydetmiyor: ekran.kaydetmiyor || ekran.guncellendi
        onKaydetmiyorIstendi: ekran.kaydetmiyorAciklamasi()
        onLugatIstendi: ekran.lugatIstendi()
        onNotIstendi: (anahtar) => ekran.notAl(anahtar)
    }

    // Kısayol (tuş işleyicisi değil): kelime ve defter notu yazılırken de kutuyu açar. X11'de Ctrl+K yazı alanının "satırın sonunu sil"
    // tuşudur, notu silerdi. Açık pencere varken (büyük pencere, not düzenleyici…) işlemez.
    Shortcut {
        sequence: "Ctrl+K"
        enabled: ekran.visible && (ekran.StackView.view === null || ekran.StackView.status === StackView.Active)
        onActivated: ekran.sozlukteAra()
    }
    // Açılır pencereler kapanınca odak okuyucuya döner (Qt 6.8 önceki odağı her zaman geri vermiyor).
    BuyukPencere {
        id: buyukPencereOgesi
        // Kutudaki sorunun açtığı madde kapanınca kutu (ve tuşlar) yerindedir.
        onClosed: if (sozlukAramaKutusu.visible) sozlukAramaKutusu.odaklan(); else ekran.forceActiveFocus()
    }
    SozlukAramaKutusu {
        id: sozlukAramaKutusu
        onSecildi: (site, maddeId) => buyukPencereOgesi.ac(site, maddeId, true)
        onYerSecildi: (yer) => buyukPencereOgesi.ac("tdv", yer.slug, false, yer)   // okur açmadı: sayılmaz
        // Madde açıldıysa tuşlar onundur: Qt 6.12 kapanan pencerenin odağını okumaya verir (Esc kitaptan çıkarırdı).
        onClosed: if (buyukPencereOgesi.visible) buyukPencereOgesi.forceActiveFocus(); else ekran.forceActiveFocus()
        onVisibleChanged: SureIzleyici.ortu(sozlukAramaKutusu, visible)
    }
    DipnotPenceresi { id: dipnotPenceresi; palet: ekran.palet; onClosed: ekran.forceActiveFocus() }
    DisBaglantiPenceresi { id: disBaglantiPenceresi; onClosed: ekran.forceActiveFocus() }
    ResimPenceresi { id: resimPenceresi; onClosed: ekran.forceActiveFocus() }
    AaPaneli {
        id: aaPaneli
        genisSecenekler: true
        alanGenisligi: ekran.width
        ciftGorunum: ekran.cift
        onClosed: ekran.forceActiveFocus()
        onVisibleChanged: SureIzleyici.ortu(aaPaneli, visible)
    }
    // Panel açıkken Tek / Çift değişince açan düğme gizlenebilir; panel yerinde kalır. Pencere boyu değişirse gizli
    // çubuğun yerleşimi yenilenmez: panel görünen Aa düğmesine geçer.
    function aaDugmesiniTazele() {
        if (aaPaneli.opened && aaPaneli.dugme && !aaPaneli.dugme.visible)
            aaPaneli.dugme = ekran.cift ? ciftAaDugmesi : tekAaDugmesi
    }
    onWidthChanged: aaDugmesiniTazele()
    onHeightChanged: aaDugmesiniTazele()

    // Aa panelini açar/kapatır; panel açıkken basılı görünür.
    component AaDugmesi: IkinciDugme {
        id: aaDugmesi
        property AaPaneli panel
        focusPolicy: Qt.TabFocus
        text: "Aa"
        down: pressed || panel.acik   // açılış canlandırmasında da basılı; kapanış başlayınca söner
        Accessible.name: "Yazı ayarları"
        onPressed: panel.dugmeBasildi()
        onClicked: panel.dugmeTiklandi(aaDugmesi)
    }
}

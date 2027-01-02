import QtQuick
import QtQuick.Controls.Basic
import KelamOkur

// Lügat paneli (tuval EkranLugat `aside`: `panel` camı, iç boşluk 20, aralık 14; box-sizing border-box). Okuma ekranı
// yerleştirir (sağda; genişlik clamp(360, 440)); içerik uzunsa panel içinde kayar.
//   - başlık: tıklanan kelime 28 px baslikFont, yanında "→ kök" 13 px soluk (taban çizgisinde, aralık 10); sağda
//     kapat düğmesi (tuvalde yok: Esc'nin yanında fareyle kapatma);
//   - satırlar (SozlukSatiri): TDV kartı, Herkul anlamı, Kubbealtı kartı, "(emin değil)", ilgili TDV satırı ya da
//     ileti ("Aranıyor…", "Bulunamadı", "Sunucuya ulaşılamadı"); sözlük kapalı tutuluyorsa ("kapali") onun yerine
//     "Sözlük kapalı…" satırı ve "Sözlüğü aç" düğmesi; bağlantı dosyası yokken (masaüstü 6, VeriVekili.baglantiVar
//     false) sonuç gelmediyse (ulaşılamadı ya da kapalı) ileti satırı ve "Sözlük kapalı" bölümü yerine BaglantiKarti
//     (önbellekteki sonuçlar ve yerel Herkul anlamı yine görünür); içe aktarınca kelimeye yeniden bakılır;
//   - söz öbeği (birden çok kelime; tasarım 2026-12-24 §5): başlık 22 px, en çok 3 satır; aranırken ve cümleye uyan maddesi
//     yokken "Kelimeleri tek tek" parça kartları (basınca o parçanın maddesi), anlamı başka olan maddesi onların altında yalnız
//     adıyla; not alanı yalnız öbeğin maddesi bulununca;
//   - tamlamanın (kişi adı, deyim) içindeki kelime: üstte bütünün manası, başlık onun adı (bütünün maddesi yoksa basılan kelime);
//     altında her kelime için ince ayraç, adı (19 px) ve kendi manası; basılan kart kendi maddesini açar. Not ve renk basılan
//     kelimenindir, kayda üstteki girer;
//   - "Geçtiği yerler" (12 px 700 .06em büyük harf soluk) ve satırları (14 px, iç boşluk 8/0, alt kenar);
//   - "Kelime notu" (13 px) + alan (14 px, 3 satır, iç boşluk 10, `alan` biçimi). Aranırken (taslak) ve sonuçta
//     görünür; Ulaşılamadı/Bulunamadı'da yalnız bekleyen (kaydedilmemiş) not varken görünür (düzeltme 2).
//   - en altta, kayan içeriğin dışında (hep görünür): sayfada boyalı kelimede "Rengi kaldır", kaldırılmışta "Renklendir"
//     (tasarım 2026-12-24 §4). Ağ beklemez; kaydetmeyen kipte soluk, basınca kipin açıklaması.
// Açılış/kapanış 180 ms opaklık + 24 px kayma.
//
// Anytype (Aşama 2 Görev 9; tasarım §5.4, §7.11, Android Karar 5–6): sözcüğün kaydı varsa ve Anytype kuruluysa başlıkta
// kelimenin yanında küçük durum noktası (EsitlemeNoktasi'nın simgesi; AnytypeVekili.kelimeDurumu): dönen oklar "Anytype'a
// yazılıyor", yeşil tik "Anytype'ta", saat "Bekliyor: Anytype'a henüz gitmedi" (iş sırada ama yazılamıyor: oturum yok, kaydetmeyen
// kip; A2-36: yazılmamış iş yeşil görünmez; A2A-43: kaydetmeyen kipte ve taslak beklerken de saat, taslakta
// kelimenin sayfası henüz yokken bile), kırmızı ünlem "Anytype'a yazılamadı"; ipucu üzerine gelince ve klavye odağında, ad
// ekran okuyucuya. Simge kutusu sabittir: durum değişince başlık kaymaz. Panel bir sözcükle açılınca Kelime sayfasının
// notları çekilir (AnytypeVekili.kelimeCek, açılış başına bir kez; kaydetmeyen kipte değil). Anytype'ta düz metinle
// gösterilemeyen not (kelimeNotuSaltOkunur) salt okunurdur, altında "Bu not Anytype'ta düzenlenmiş; orada düzenle".
// Kaydetmeyen kipte (§5.5) not alanı soluk ve düzenlenemez; basınca şeridin açıklaması; bakış yine yapılır (kayıtsız).
// Lügat Anytype'ta arşivdeyse (A2-15) içeriğin başında bunu söyleyen satır.
//
// Yazılmamış not (Görev 9 düzeltme 1, I1): alan yazarken düzenlenemez olursa yazılan metin yitmez. Kaydetmeyen kipe düşüşte
// metin kip değişmeden yazılır (AnytypeVekili.kaydetmeBitiyor; veri kapısı sırayla ondan sonra kapanır), salt okunura
// dönüşte hemen yazılır (Görev 7: Anytype'ta notun altına ayrı sürüm); ikisinde de bildirim söyler. Odaktaki alan edilgin
// olmaz: salt okunur kalır, metni yerinde. Düzeltme 2: kaydedilemeyen metin KelimeTaslaklari'nda (Okur'un yerel deposunda
// kalıcı, eşitlenmez) tutulur: aranırken yazılan metin her tuşta oraya da konur (bakışın taslağı; sonuç kaydedilemezse orada
// kalır: kaydı olan sözcüğün yeni not taslağı ya da kelimenin arama notu), panel kapansa, uygulama kapansa da yitmez; panel o
// kelimeyle yeniden açılınca alanda görünür, kaydetmeye dönünce (panel kapalı da olsa) bir kez yazılır. Bekleyen metin tam
// kontrastla, "Bekliyor" etiketiyle ve altındaki açıklamayla gösterilir; bakılamayan (ulaşılamadı, bulunamadı) kelimede de
// alan görünür kalır.
// Odaktan beri değişmeyen metin yazılmaz; odak bırakılınca alan güncel notu gösterir (odaktayken gelen uzak değişiklik).
// Kaydetmeyen kipte edilgin alanın açıklamasına klavyeyle de ulaşılır (alanın üstündeki katman Tab sırasında).
//
// Not alanı denetleyiciye bağlanmaz (bağ yazarken kopardı ve imleç sıfırlanırdı): kelime ya da açıklık değişince alan
// açıkça notMetni'ne ayarlanır; notDegisti yalnız alan odakta değilken uygulanır. Yazılan metin odak kaybında ve panel
// kapanırken notYaz ile yazılır; aranırken her değişiklik taslağa gider (sonuç gelince yeni not olarak yazılsın).
// Gösterilen içerik (`gorunen`) yalnız panel açıkken denetleyiciden alınır: kapanırken (denetleyici hemen boşalır)
// 180 ms'lik solma boyunca son içerik donmuş kalır.
CamPanel {
    id: panel
    objectName: "lugatPaneli"

    required property LugatDenetleyici lugat
    signal maddeAc(string site, string maddeId)

    readonly property bool acik: lugat.acik
    // Bağlantı dosyası var mı (sınamalar verebilir); yokken sonuç gelmediyse içe aktarma kartı.
    property bool baglantiVar: VeriVekili.baglantiVar
    readonly property bool baglantiKartiGorunur: !baglantiVar
                                                 && (gorunen.durum === "ulasilamadi" || gorunen.durum === "kapali")
    readonly property real ic: 20 + Tema.kalin

    // ---- Anytype (Görev 9). Değerler yalnız panel açıkken yenilenir (kapanırken solma boyunca son hâl kalır). ----
    readonly property bool kaydetmiyor: !AnytypeVekili.kaydediyor
    property string kelimeAnahtari    // sözcüğün katlı anahtarı (Kelime sayfasının anahtarı); kayıt yoksa boş
    property string notAnahtari       // not alanındaki (en yeni) notun anahtarı
    property string anytypeDurumu     // AnytypeVekili.kelimeDurumu: "esitleniyor" | "esitli" | "bekliyor" | "bagliDegil" | ""
    // Gösterilen durum (A2A-43): bu cihaz kaydetmiyorken ya da kelimenin notu kaydedilmeden beklerken "Anytype'ta" / "yazılıyor"
    // denmez, saat ve neyin beklediği (kaydetmeyen kipte göstergenin sözü). Yazılamadı aynen kalır. Sayfası henüz olmayan (durumsuz)
    // kelimede simge yalnız gönderilecek bir not beklerken görünür (m-4; sözlükte bulunamayan kelimenin notu hiç gönderilmez).
    readonly property string gorunenDurum: anytypeDurumu === "bagliDegil" ? anytypeDurumu
                                           : anytypeDurumu.length > 0 ? (kaydetmiyor || bekleyen !== null ? "bekliyor" : anytypeDurumu)
                                           : bekleyen !== null && !bekleyenBulunamadi ? "bekliyor" : ""
    readonly property string bekliyorMetni: kaydetmiyor && !bekleyenBulunamadi
        ? (bekleyen !== null || anytypeDurumu !== "esitli"
           ? "1 değişiklik bekliyor; Okur " + AnytypeVekili.acikCihazAdi + " cihazında kapanınca gönderilecek."
           : "Okur şu an " + AnytypeVekili.acikCihazAdi + " cihazında açık; bu cihaz kaydetmiyor.")
        : bekleyen !== null ? "Kaydedilmemiş notun var; kaydedince Anytype'a gönderilecek." : "Bekliyor: Anytype'a henüz gitmedi"
    property bool saltOkunur: false
    property string cekilen           // bu açılışta notları çekilen sözcük (kelimeCek bir kez)
    readonly property string saltOkunurMetni: "Bu not Anytype'ta düzenlenmiş; orada düzenle"
    readonly property string anytypeBilgisi: !AnytypeVekili.kurulu ? ""
        : AnytypeVekili.lugatArsivde ? "Lügat Anytype'ta arşivde: kelime sayfaları yazılıyor ama Lügat'a eklenmiyor."
        : AnytypeVekili.kelimeBeklemesi ? AnytypeVekili.kelimeBeklemesiMetni : ""
    function anytypeYenile() {
        if (!lugat.acik) {
            cekilen = ""
            return
        }
        const k = lugat.sozcuk.length > 0 ? SozlukVekili.sozcukKimlikleri(lugat.sozcuk) : ({})
        kelimeAnahtari = k.katliAnahtar || ""
        notAnahtari = k.notAnahtari || ""
        anytypeDurumu = kelimeAnahtari.length > 0 ? AnytypeVekili.kelimeDurumu(kelimeAnahtari) : ""
        saltOkunur = notAnahtari.length > 0 && AnytypeVekili.kelimeNotuSaltOkunur(notAnahtari)
        if (kelimeAnahtari.length > 0 && kelimeAnahtari !== cekilen && AnytypeVekili.kaydediyor) {
            cekilen = kelimeAnahtari
            AnytypeVekili.kelimeCek(kelimeAnahtari)
        }
    }
    Connections {
        target: AnytypeVekili
        function onKelimeDurumlariDegisti() { panel.anytypeYenile() }
        function onKelimeNotlariDegisti() { panel.anytypeYenile() }
        function onKuruluDegisti() { panel.anytypeYenile() }
        function onKaydediyorDegisti() { panel.anytypeYenile() }
    }
    Connections {
        target: SozlukVekili
        function onOzetDegisti() { panel.anytypeYenile() }
    }

    // ---- Yazılmamış not (düzeltme 1–2, I1) ----
    // Panelin kimliği: bakışlarına bağlanan bekleyen arama notları (KelimeTaslaklari.bagli) panel yok edilince çözülür.
    readonly property string sahipKimligi: "lugat-" + Math.random().toString(36).slice(2)
    property string odakMetni            // alanın odak alındığındaki (ya da son konan/kurtarılan) metni: farklıysa kullanıcı yazdı
    property string odakKaydi            // odak alındığında notun kayıtlı metni (bekleyen düzenleme yazılırken arada değişti mi)
    property var odakBekleyeni: null     // odak alındığında alanın gösterdiği bekleyen metin ({tur, anahtar, metin}) ya da null
    readonly property string bekletmeMetni: "Kaydedilmemiş notun bu bilgisayarda saklanıyor; kaydetmeye dönünce yazılır."
    readonly property string bakilamadiMetni: "Kelimeye bakılamadığı için notun yazılamadı; bu bilgisayarda saklanıyor, kelimeye yeniden bakılınca yazılır."
    // N2 (Görev 9): sözlük "kapalı tut"la kapalıyken yeniden bakış da yazmaz; not sözlük açılınca yazılır.
    readonly property string sozlukKapaliMetni: "Sözlük kapalı olduğu için notun yazılamadı; bu bilgisayarda saklanıyor, sözlüğü açınca yazılır."
    readonly property string bulunamadiMetni: "Bu kelime sözlükte bulunamadı; not ona yazılamaz. Metnin bu bilgisayarda saklanıyor: Kelimeler'deki Yazılamayan notlar'dan kopyalayabilir ya da silebilirsin."
    readonly property string saltOkunurYazildiMetni: "Bu not Anytype'ta düzenlenmiş. Yazdığın metin kaydedildi; Anytype'ta notun altında ayrı bir sürüm olarak durur."
    // Bu kelimenin kaydedilmemiş metni (KelimeTaslaklari; kalıcı): alanda o gösterilir.
    readonly property var bekleyen: lugat.acik ? KelimeTaslaklari.lugattaki(lugat.kelime, lugat.sozcuk, notAnahtari) : null
    // Parçalarına ayrılan öbeğin eski notu varsa sözcüğü bilinir: not olağan yoldan düzenlenir.
    readonly property bool bakilamadi: lugat.sozcuk.length === 0
                                       && (lugat.durum === "bulunamadi" || lugat.durum === "ulasilamadi" || lugat.durum === "kapali")
    // Bekleyen metin "bekliyor" diye gösterilir (etiket ve açıklama): kaydetmeyen kipte ya da kelimeye bakılamadıysa. Kaydederken
    // aranırken yazılan metin bakışın taslağıdır, sonuç gelince yazılır (bekliyor denmez).
    readonly property bool notBekliyor: bekleyen !== null && (kaydetmiyor || bakilamadi)
    // Bekleyen metin hiç yazılamaz (kelime sözlükte yok; Görev 9 düzeltme 3, Y1): kaydetmeyen kipte de "kaydetmeye dönünce
    // yazılır" denmez.
    readonly property bool bekleyenBulunamadi: bekleyen !== null && (bekleyen.bulunamadi === true || (bakilamadi && lugat.durum === "bulunamadi"))
    readonly property string bekleyenAciklamasi: !notBekliyor ? ""
        : bekleyenBulunamadi ? bulunamadiMetni
        : kaydetmiyor ? bekletmeMetni : lugat.durum === "kapali" || SozlukVekili.agKapali ? sozlukKapaliMetni : bakilamadiMetni
    // Arama notu konurken "bulunamadı" işareti (Y1): sonuç bulunamadı ise konur, değilse (aranırken, ulaşılamadı) dokunulmaz.
    function bulunamadiIsareti() { return lugat.durum === "bulunamadi" ? true : undefined }
    onBekleyenChanged: if (lugat.acik && !notAlani.activeFocus) notuGoster()
    // Alanda gösterilecek: bekleyen metin varsa o, yoksa sözcüğün notu.
    function gosterilecekNot() {
        return bekleyen !== null ? bekleyen.metin : lugat.notMetni
    }
    // Aynı kelimenin notu (odaksız) alana yeniden konurken imleç bırakıldığı yere döner: sözlük kutusundan dönen okur yazmayı oradan
    // sürdürür. Yeni not yazılırken alan bir an boşalıp dolar: yer alandan değil odak kaybından bilinir.
    property int imlecYeri: 0
    function notuGoster() {
        const metin = gosterilecekNot()
        if (notAlani.text === metin)
            return
        notAlani.text = metin
        notAlani.cursorPosition = Math.min(imlecYeri, notAlani.length)
    }
    // Alanın metni yerel depoya mı konur (aranırken, sözcüğü bilinmeyen kelimede): sonuç gelince bakışın taslağı yazılır.
    function aranirken() { return lugat.durum === "araniyor" || lugat.sozcuk.length === 0 }
    // Alanın metni kaydedilemiyor ya da bekleyen bir metnin düzenlemesi: yerel depoya konur (yeri odaktaki bekleyenin yeri;
    // yoksa aranırken kelimenin arama notu, sözcük biliniyorsa en yeni notun düzenlemesi ya da yeni not taslağı).
    function depoyaKoy(metin) {
        const b = odakBekleyeni
        let birlesti = false
        if (b && b.tur === "duzenleme")
            birlesti = KelimeTaslaklari.duzenlemeKoy(b.anahtar, metin, lugat.sozcuk, odakMetni, odakKaydi)
        else if (b && b.tur === "taslak")
            birlesti = KelimeTaslaklari.taslakKoy(b.anahtar, metin, odakMetni)
        else if (b && b.tur === "arama")
            birlesti = KelimeTaslaklari.aramaKoy(b.anahtar, metin, lugat.aramaBilgisi(), odakMetni, bulunamadiIsareti())
        else if (aranirken() || bakilamadi)
            birlesti = KelimeTaslaklari.aramaKoy(lugat.kelime, metin, lugat.aramaBilgisi(), odakMetni, bulunamadiIsareti())
        else if (notAnahtari.length > 0)
            birlesti = KelimeTaslaklari.duzenlemeKoy(notAnahtari, metin, lugat.sozcuk, odakMetni, odakKaydi)
        else
            birlesti = KelimeTaslaklari.taslakKoy(lugat.sozcuk, metin, odakMetni)
        odakMetni = metin
        if (b === null)
            odakBekleyeni = KelimeTaslaklari.lugattaki(lugat.kelime, lugat.sozcuk, notAnahtari)
        if (birlesti)
            Bildirim.goster(KelimeTaslaklari.birlestiMetni, 4000)
    }
    // EkranAl (lugat-not-bekliyor) ve kurtarma: metin bu sözcüğün bekleyen notu olur.
    function notuBeklet(metin, sozcuk, anahtar) {
        if (anahtar.length > 0)
            KelimeTaslaklari.duzenlemeKoy(anahtar, metin, sozcuk, undefined, lugat.notMetni)
        else
            KelimeTaslaklari.taslakKoy(sozcuk, metin)
        if (lugat.acik && !notAlani.activeFocus)
            notuGoster()
    }
    // Yalnız EkranAl: bekleyen kelime notları silinir, alan sözcüğün notunu gösterir.
    function bekleyenleriTemizle() {
        KelimeTaslaklari.temizle()
        if (lugat.acik && !notAlani.activeFocus)
            notuGoster()
    }
    // Okuma ekranının kip şeridi görünüyor mu (M-3): görünürken bildirim şeridin cümlesini yinelemez.
    property bool kipSeridiGorunur: false
    // Kip değişirken çağrılabilir (kaydetmeBitiyor): metin kip değiştikten sonra kurulur (başka cihazın adı o zaman bilinir).
    function kaydetmiyorBildirimi(ek) {
        Qt.callLater(() => Bildirim.goster(panel.kipSeridiGorunur ? ek.trim() : AnytypeVekili.kaydetmiyorMetni() + ek, 4000))
    }
    function bekletmeBildirimi() {
        kaydetmiyorBildirimi(" Notun bu bilgisayarda saklanıyor; kaydetmeye dönünce yazılır.")
    }
    // Alan düzenlenemez olmak üzere (kaydetmeyen kipe düşüş, salt okunura dönüş): odaktaki yazılmamış metin hemen yazılır.
    // Aranırken ya da bekleyen metin düzenleniyorsa yerel depoya konur (kaydediyorsa bekleyen hemen yazılır).
    function yazilmamisiKurtar(kaydetmiyorOlacak) {
        if (!lugat.acik || !notAlani.activeFocus)
            return
        const metin = notAlani.text
        if (aranirken() || bakilamadi || odakBekleyeni !== null) {
            if (metin !== odakMetni) {
                depoyaKoy(metin)
                if (lugat.durum === "araniyor") {
                    lugat.notYaz(metin)
                    KelimeTaslaklari.bagla(lugat.kelime, sahipKimligi)
                }
                if (!aranirken() && !bakilamadi)
                    KelimeTaslaklari.hepsiniYaz(false)   // kip henüz değişmedi: bekleyen düzenleme şimdi yazılır
            }
            // Aranırken yazılan metin her tuşta yerel depoya da konmuştu: yine söylenir (sonuç kaydedilemeyecek). Hiç
            // yazılamayacak not (bulunamadı) "kaydetmeye dönünce yazılır" diye söylenmez.
            if (kaydetmiyorOlacak && bekleyen !== null && !bekleyenBulunamadi)
                bekletmeBildirimi()
            return
        }
        if (metin === odakMetni)
            return
        odakMetni = metin
        lugat.notYaz(metin)
        lugat.notDuzenlemeBasladi()   // sonraki yazım hedefi: az önce yazılan not
        if (kaydetmiyorOlacak)
            kaydetmiyorBildirimi(" Yazdığın not kaydedildi.")
        else
            Bildirim.goster(saltOkunurYazildiMetni, 4000)
    }
    onSaltOkunurChanged: if (saltOkunur) yazilmamisiKurtar(false)
    Connections {
        target: AnytypeVekili
        function onKaydetmeBitiyor() { panel.yazilmamisiKurtar(true) }
    }
    // Alanda (odaktayken) yazılan her değişiklik: aranırken bakışın taslağı ve yerel depo; bakılamadıysa ya da bekleyen metin
    // düzenleniyorsa yerel depo.
    function metinDegisti() {
        if (!lugat.acik || notAlani.readOnly || notAlani.text === odakMetni)
            return
        if (lugat.durum === "araniyor") {
            lugat.notYaz(notAlani.text)
            depoyaKoy(notAlani.text)
            KelimeTaslaklari.bagla(lugat.kelime, sahipKimligi)
        } else if (bakilamadi || (odakBekleyeni !== null && odakBekleyeni.tur === "arama")) {
            depoyaKoy(notAlani.text)
        }
    }
    // Odak alındı: yazım hedefi ve tabanlar yakalanır (düzenleme sürerken eşitlemeyle gelen not ezilmez).
    function odakAlindi() {
        odakMetni = notAlani.text
        odakKaydi = lugat.notMetni
        odakBekleyeni = bekleyen
        if (lugat.acik)
            lugat.notDuzenlemeBasladi()
    }

    // Not alanındaki metni yazar (panel açıkken; odak kaybı ve kapanış). Odaktan beri değişmeyen metin yazılmaz ve alan güncel
    // notu gösterir (odaktayken gelen uzak değişiklik bayat kalmaz). Kaydedilemeyen metin yerel depoya konur.
    function notuYaz() {
        if (!lugat.acik)
            return
        const metin = notAlani.text
        const degisti = metin !== odakMetni
        if (odakBekleyeni !== null || aranirken() || bakilamadi || panel.kaydetmiyor) {
            if (degisti) {
                depoyaKoy(metin)
                if (lugat.durum === "araniyor" && !panel.kaydetmiyor) {
                    lugat.notYaz(metin)
                    KelimeTaslaklari.bagla(lugat.kelime, sahipKimligi)
                }
                if (panel.kaydetmiyor && !panel.bekleyenBulunamadi)
                    bekletmeBildirimi()   // kaydetmeBitiyor kaçtıysa (yalnız uygulama kapanırken)
                else if (!aranirken() && !bakilamadi)
                    KelimeTaslaklari.hepsiniYaz(false)   // bekleyen metnin düzenlemesi: şimdi yazılır
            }
            odakBekleyeni = null
            if (!notAlani.activeFocus)
                notuGoster()
            return
        }
        lugat.notYaz(metin)
        if (!degisti && !notAlani.activeFocus && lugat.durum !== "araniyor")
            notuGoster()
    }
    // Not alanı odaktaysa odağı bırakır (odak kaybı notu yazar).
    function odagiBirak() {
        if (notAlani.activeFocus)
            notAlani.focus = false
    }
    function kapat() {
        odagiBirak()
        notuYaz()
        lugat.kapat()
    }
    // Panel yok edilince bakışlarının sonucu gelmez: bağlı arama notları çözülür (kaydediyorsa panelsiz yeniden bakılır).
    Component.onDestruction: KelimeTaslaklari.baglariCoz(sahipKimligi)
    Connections {
        target: panel.lugat
        function onAramaTaslagiBitti(kelime, sozcuk, metin, yazildi, bulunamadi) {
            KelimeTaslaklari.aramaBitti(kelime, sozcuk, metin, yazildi, bulunamadi)
            // Alan bu bakışın arama notunu düzenliyordu: yazıldıysa artık notun kendisi, değilse yeni yerindeki bekleyen.
            if (kelime === panel.lugat.kelime && panel.odakBekleyeni !== null && panel.odakBekleyeni.tur === "arama") {
                panel.odakBekleyeni = yazildi ? null : KelimeTaslaklari.lugattaki(kelime, sozcuk, "")
                if (panel.odakBekleyeni !== null)
                    panel.odakMetni = panel.odakBekleyeni.metin
            }
        }
    }

    opacity: acik ? 1 : 0
    visible: opacity > 0
    Behavior on opacity { NumberAnimation { duration: 180; easing.type: Easing.OutCubic } }
    transform: Translate {
        x: panel.acik ? 0 : 24
        Behavior on x { NumberAnimation { duration: 180; easing.type: Easing.OutCubic } }
    }

    Accessible.role: Accessible.Pane
    Accessible.name: "Lügat"

    QtObject {
        id: gorunen
        property string kelime
        property string baslik
        property string kok
        property string durum
        property string renk
        property bool obek: false
        property var satirlar: []
        property var yerler: []
        property bool acik: false
    }
    function gorunenleriAl() {
        if (!lugat.acik) {
            gorunen.acik = false
            return
        }
        const yeni = lugat.kelime !== gorunen.kelime || !gorunen.acik
        gorunen.kelime = lugat.kelime
        gorunen.baslik = lugat.baslik
        gorunen.kok = lugat.kok
        gorunen.durum = lugat.durum
        gorunen.renk = lugat.renkDurumu
        gorunen.obek = lugat.obek
        gorunen.satirlar = lugat.satirlar
        gorunen.yerler = lugat.yerler
        gorunen.acik = true
        obekDurumunuDuyur()
        aramaNotunuUyarla()
        if (yeni) {
            imlecYeri = 0
            notAlani.text = gosterilecekNot()
            odakMetni = notAlani.text
            kaydirma.contentY = 0
        }
    }
    // Söz öbeğinin aranması ve sonucu ekran okuyucuya bir kez söylenir (satırlar her parçada yeniden kurulur).
    property string sonDuyuru: ""
    function obekDurumunuDuyur() {
        const s = gorunen.satirlar.find(s => s.tur === "obekDurumu" || s.tur === "baskaAnlam")
        const metin = s ? s.metin : ""
        if (metin === sonDuyuru)
            return
        sonDuyuru = metin
        if (metin.length > 0)
            panel.Accessible.announce(metin)
    }
    // Kelimenin bekleyen arama notu (önceki bakıştan kalan): aranırken bu bakışın taslağı olur; sonuç geldiyse (sözcük biliniyor)
    // sözcüğün yeni not taslağına geçer (kaydediyorsa hemen yazılır).
    function aramaNotunuUyarla() {
        if (!(lugat.kelime in KelimeTaslaklari.aramalar) || lugat.kelime in KelimeTaslaklari.bagli)
            return
        if (lugat.durum === "araniyor") {
            const m = KelimeTaslaklari.aramayaBagla(lugat.kelime, sahipKimligi)
            if (m !== null)
                lugat.notYaz(m)
        } else if (lugat.durum === "sonuc" && lugat.sozcuk.length > 0 && !notAlani.activeFocus) {
            KelimeTaslaklari.aramaBitti(lugat.kelime, lugat.sozcuk, "", false)
        }
    }
    Component.onCompleted: {
        SureIzleyici.bolgeAyarla(notAlani, SureIzleyici.Not)   // okuma süreleri: not yazmak maddeye bakmak değildir
        gorunenleriAl()
        anytypeYenile()
    }
    Connections {
        target: panel.lugat
        function onDegisti() {
            panel.gorunenleriAl()
            panel.anytypeYenile()
        }
        function onYerlerDegisti() {
            if (panel.lugat.acik)
                gorunen.yerler = panel.lugat.yerler
        }
        function onNotDegisti() {
            if (!notAlani.activeFocus)
                panel.notuGoster()
            panel.anytypeYenile()
        }
        function onMaddeAcIstendi(site, maddeId) { panel.maddeAc(site, maddeId) }
    }
    // Bağlantı dosyası içe aktarıldı (kartın düğmesi ya da Ayarlar): ulaşılamayan kelimeye yeniden bakılır.
    Connections {
        target: VeriVekili
        function onBaglantiDegisti() {
            if (VeriVekili.baglantiVar && panel.lugat.acik
                    && (panel.lugat.durum === "ulasilamadi" || panel.lugat.durum === "kapali"))
                panel.lugat.yenidenBak()
        }
    }

    // Panelin boş yerine basmak ve tekerlek alttaki sayfaya geçmez.
    MouseArea {
        anchors.fill: parent
        acceptedButtons: Qt.AllButtons
        onWheel: (olay) => olay.accepted = true
    }

    // Başlık (kaymaz): kelime (28 px baslikFont) → kök (13 px soluk); kapat düğmesi.
    Item {
        id: ust
        objectName: "lugatUst"
        x: panel.ic
        y: panel.ic
        width: panel.width - 2 * panel.ic
        height: baslik.height
        // Nokta kutusu (Anytype kuruluyken, gizliyken de) yer ayrılır: durum gelince başlık ve kök yeniden kesilmez, kaymaz.
        // Anytype kurulmamışsa nokta hiç olmaz: uzun kelime erken kesilmez (düzeltme 1, m5).
        readonly property real noktaPayi: AnytypeVekili.kurulu ? anytypeNoktasi.width + 6 : 0
        Yazi {
            id: baslik
            objectName: "lugatKelime"
            width: Math.min(implicitWidth, parent.width - kapatDugmesi.width - 8 - ust.noktaPayi
                            - (kok.visible ? kok.implicitWidth + 10 : 0))
            elide: Text.ElideRight
            // Söz öbeği kesilmeden okunur; tek kelime tek satırda kalır.
            readonly property bool cokKelime: gorunen.baslik.trim().indexOf(" ") > 0
            wrapMode: cokKelime ? Text.Wrap : Text.NoWrap
            maximumLineCount: cokKelime ? 3 : 1
            text: gorunen.baslik
            baslik: true
            punto: cokKelime ? 22 : 28
        }
        Yazi {
            id: kok
            objectName: "lugatKok"
            x: baslik.width + 10
            anchors.baseline: baslik.baseline
            width: Math.min(implicitWidth, parent.width - x - kapatDugmesi.width - 8 - ust.noktaPayi)
            elide: Text.ElideRight
            visible: gorunen.kok.length > 0
            text: "→ " + gorunen.kok
            punto: 13
            color: Tema.soluk
        }
        // Kelime sayfasının Anytype durumu (Görev 9): yalnız simge (16 px), 28 px dokunma/odak kutusu; ipucu metni.
        AbstractButton {
            id: anytypeNoktasi
            objectName: "lugatAnytypeNoktasi"
            readonly property string durum: panel.gorunenDurum
            readonly property string metin: durum === "esitleniyor" ? "Anytype'a yazılıyor"
                                          : durum === "esitli" ? "Anytype'ta"
                                          : durum === "bekliyor" ? panel.bekliyorMetni
                                          : durum === "bagliDegil" ? "Anytype'a yazılamadı" : ""
            readonly property bool ipucuAcik: noktaIpucu.visible
            x: (kok.visible ? kok.x + kok.width : baslik.width) + 4
            anchors.verticalCenter: baslik.verticalCenter
            width: 28
            height: 28
            visible: metin.length > 0 && AnytypeVekili.kurulu
            hoverEnabled: true
            focusPolicy: Qt.TabFocus
            Accessible.role: Accessible.StaticText
            Accessible.name: metin
            Accessible.description: "Bu kelimenin Anytype sayfası"
            background: Rectangle {
                radius: 14
                color: "transparent"
                border.width: 2
                border.color: Tema.vurgu
                visible: anytypeNoktasi.visualFocus
                antialiasing: true
            }
            contentItem: Item {
                EsitlemeNoktasi {
                    anchors.centerIn: parent
                    durum: anytypeNoktasi.durum.length > 0 ? anytypeNoktasi.durum : "kurulmadi"
                }
            }
            ToolTip {
                id: noktaIpucu
                objectName: "lugatAnytypeIpucu"
                visible: anytypeNoktasi.visible && anytypeNoktasi.metin.length > 0
                         && (anytypeNoktasi.hovered || anytypeNoktasi.visualFocus || anytypeNoktasi.pressed)
                delay: anytypeNoktasi.visualFocus || anytypeNoktasi.pressed ? 0 : 400
                y: anytypeNoktasi.height + 8
                x: Math.round((anytypeNoktasi.width - width) / 2)
                margins: 12
                leftPadding: 12
                rightPadding: 12
                topPadding: 7
                bottomPadding: 8
                enter: Transition { NumberAnimation { property: "opacity"; from: 0; to: 1; duration: Yardimci.hareketAzalt ? 0 : 120 } }
                exit: Transition { NumberAnimation { property: "opacity"; from: 1; to: 0; duration: Yardimci.hareketAzalt ? 0 : 90 } }
                contentItem: Yazi {
                    objectName: "lugatAnytypeIpucuMetni"
                    text: anytypeNoktasi.metin
                    punto: 13
                    agirlik: 600
                    color: Tema.zemin
                }
                background: Rectangle {
                    radius: Math.min(Tema.yaricap, 10)
                    color: Tema.murekkep
                }
            }
        }
        AbstractButton {
            id: kapatDugmesi
            objectName: "lugatKapat"
            anchors.right: parent.right
            anchors.verticalCenter: baslik.verticalCenter
            width: 28
            height: 28
            hoverEnabled: true
            focusPolicy: Qt.TabFocus
            Accessible.name: "Kapat"
            onClicked: panel.kapat()
            background: Rectangle {
                radius: 14
                color: Tema.murekkep
                opacity: kapatDugmesi.down ? 0.12 : kapatDugmesi.hovered ? 0.06 : 0
            }
            contentItem: Item {
                Simge {
                    anchors.centerIn: parent
                    ad: "kapat"
                    boyut: 16
                    renk: kapatDugmesi.hovered ? Tema.murekkep : Tema.soluk
                }
            }
        }
    }

    KenarSolmasi { hedef: kaydirma }

    // Kelimenin rengi (panelin son satırı).
    AbstractButton {
        id: renkSatiri
        objectName: "lugatRenkSatiri"
        x: panel.ic
        width: panel.width - 2 * panel.ic
        height: 44
        y: panel.height - height - Math.round(panel.ic / 2)
        visible: gorunen.renk.length > 0
        text: gorunen.renk === "kaldirilmis" ? "Renklendir" : "Rengi kaldır"
        opacity: panel.kaydetmiyor ? 0.45 : 1
        hoverEnabled: true
        focusPolicy: Qt.TabFocus
        Accessible.role: Accessible.Button
        Accessible.name: text
        Accessible.description: panel.kaydetmiyor ? AnytypeVekili.kaydetmiyorMetni()
                                : gorunen.renk === "kaldirilmis" ? "Bu kelime sayfalarda yeniden renklenir"
                                                                 : "Bu kelime sayfalarda renklenmez; kaydı ve notların kalır"
        onClicked: panel.kaydetmiyor ? Bildirim.goster(AnytypeVekili.kaydetmiyorMetni(), 4000) : panel.lugat.rengiDegistir()
        Keys.onReturnPressed: click()
        Keys.onEnterPressed: click()
        background: Item {
            Rectangle {   // üst ayraç
                width: parent.width
                height: Tema.kalin
                color: Tema.cizgi
            }
            Rectangle {
                anchors.fill: parent
                anchors.topMargin: 5
                anchors.bottomMargin: 1
                anchors.leftMargin: -8
                anchors.rightMargin: -8
                radius: 10
                color: Tema.murekkep
                opacity: renkSatiri.down ? 0.10 : renkSatiri.hovered ? 0.05 : 0
            }
            Rectangle {
                anchors.fill: parent
                anchors.topMargin: 5
                anchors.bottomMargin: 1
                anchors.leftMargin: -8
                anchors.rightMargin: -8
                radius: 10
                color: "transparent"
                border.width: 2
                border.color: Tema.vurgu
                visible: renkSatiri.visualFocus
            }
        }
        contentItem: Item {
            // Sayfadaki boyanın örneği: boyalıyken dolu, kaldırılmışta yalnız çerçeve.
            Rectangle {
                id: renkOrnegi
                y: Math.round((parent.height - height) / 2) + 2
                width: 16
                height: 16
                radius: 4
                color: gorunen.renk === "kaldirilmis" ? "transparent" : Tema.boya
                border.width: Tema.kalin
                border.color: Tema.cizgi
                antialiasing: true
            }
            Yazi {
                x: renkOrnegi.width + 10
                anchors.verticalCenter: renkOrnegi.verticalCenter
                text: renkSatiri.text
                punto: 14
                color: renkSatiri.hovered ? Tema.vurgu : Tema.murekkep
            }
        }
    }

    // Başlığın altı (aralık 14) panel içinde kayar.
    Flickable {
        id: kaydirma
        objectName: "lugatKaydirma"
        x: panel.ic
        y: ust.y + ust.height + 14
        width: panel.width - 2 * panel.ic
        height: panel.height - panel.ic - y - (renkSatiri.visible ? renkSatiri.height + 1 : 0)
        contentWidth: width
        contentHeight: sutun.height
        clip: true
        interactive: contentHeight > height
        boundsBehavior: Flickable.StopAtBounds
        ScrollIndicator.vertical: ScrollIndicator {
            parent: kaydirma.parent
            x: kaydirma.x + kaydirma.width + 6
            y: kaydirma.y
            height: kaydirma.height
            visible: size < 1   // içerik sığıyorsa çubuk yok
            contentItem: Rectangle {
                implicitWidth: 4
                radius: 2
                color: Tema.soluk
                opacity: 0.35
            }
        }

        Column {
            id: sutun
            width: kaydirma.width
            spacing: 14

            // Lügat Anytype'ta arşivde (A2-15) ya da kelime sayfaları alanın eşitlenmesini bekliyor (Görev 4 I-1): bilgi.
            Yazi {
                objectName: "lugatAnytypeBilgisi"
                visible: text.length > 0
                width: sutun.width
                text: panel.anytypeBilgisi
                wrapMode: Text.Wrap
                punto: 13
                satirAraligi: 1.4
                color: Tema.murekkep
                Accessible.role: Accessible.StaticText
                Accessible.name: text
            }

            Repeater {
                model: gorunen.satirlar
                SozlukSatiri {
                    required property var modelData
                    visible: !(panel.baglantiKartiGorunur && modelData.tur === "ileti")
                    width: sutun.width
                    veri: modelData
                    tiklanir: true
                    onTiklandi: modelData.tur === "parca" ? panel.lugat.parcaAc(modelData.sira)
                                         : modelData.tur === "kok" ? panel.lugat.kokMaddesiAc(modelData.maddeId)
                                         : modelData.maddeId ? panel.lugat.digerMaddeAc(modelData.site, modelData.maddeId) : panel.lugat.maddeAc(modelData.tur)
                }
            }

            // "Sözlüğü kapalı tut" seçilmiş (durum "kapali"): genel "ulaşılamadı" yerine bunu söyleyen satır ve geri
            // açma düğmesi (BuyukPencere'nin "Yeniden dene"si gibi birincil düğme). Açınca kelimeye hemen yeniden bakılır.
            BaglantiKarti {
                visible: panel.baglantiKartiGorunur
                width: sutun.width
            }

            Column {
                objectName: "sozlukKapaliBolumu"
                visible: gorunen.durum === "kapali" && !panel.baglantiKartiGorunur
                width: sutun.width
                spacing: 12
                Yazi {
                    objectName: "sozlukKapaliIletisi"
                    width: parent.width
                    text: "Sözlük kapalı: baktığın kelimeler sözlük sunucusuna gönderilmiyor."
                    wrapMode: Text.Wrap
                    punto: 15
                    satirAraligi: 1.4
                }
                Dugme {
                    objectName: "sozluguAcDugmesi"
                    focusPolicy: Qt.TabFocus
                    text: "Sözlüğü aç"
                    onClicked: panel.lugat.sozluguAc()
                }
            }

            Yazi {
                objectName: "gectigiYerlerBasligi"
                visible: gorunen.yerler.length > 0
                text: Yardimci.buyukHarf("Geçtiği yerler")
                punto: 12
                agirlik: 700
                harfAraligi: 0.06
                color: Tema.soluk
            }
            Repeater {
                model: gorunen.yerler
                AbstractButton {
                    id: yer
                    required property var modelData
                    required property int index
                    objectName: "gecisYeri" + index
                    text: modelData.etiket + (modelData.alinti ? " — " + modelData.alinti : "")
                    width: sutun.width
                    topPadding: 8
                    bottomPadding: 8 + Tema.kalin
                    // Kitap bu bilgisayarda yoksa (telefondan eşitlenen bakış) satır soluk ve edilgin.
                    enabled: modelData.acilir === true
                    hoverEnabled: enabled
                    focusPolicy: enabled ? Qt.TabFocus : Qt.NoFocus
                    Accessible.name: text
                    onClicked: panel.lugat.yereGit(index)
                    contentItem: Yazi {
                        text: yer.text
                        wrapMode: Text.Wrap
                        punto: 14
                        color: !yer.enabled ? Tema.soluk : yer.hovered ? Tema.vurgu : Tema.murekkep
                    }
                    background: Item {
                        Rectangle {
                            anchors.left: parent.left
                            anchors.right: parent.right
                            anchors.bottom: parent.bottom
                            height: Tema.kalin
                            color: Tema.cizgi
                        }
                    }
                }
            }

            Column {
                width: parent.width
                spacing: 6
                visible: (gorunen.durum === "araniyor" && !gorunen.obek) || gorunen.durum === "sonuc" || panel.bekleyen !== null
                         || (gorunen.obek && panel.lugat.sozcuk.length > 0)
                // "Kelime notu" ve bekleyen notun etiketi (saat simgesi + "Bekliyor"; renk tek başına anlam taşımaz).
                Item {
                    visible: parent.visible
                    width: parent.width
                    height: Math.max(notEtiketi.height, bekliyorEtiketi.visible ? bekliyorEtiketi.height : 0)
                    Yazi {
                        id: notEtiketi
                        objectName: "notEtiketi"
                        anchors.verticalCenter: parent.verticalCenter
                        text: "Kelime notu"
                        punto: 13
                    }
                    Rectangle {
                        id: bekliyorEtiketi
                        objectName: "notBekliyorEtiketi"
                        visible: panel.notBekliyor
                        anchors.right: parent.right
                        anchors.verticalCenter: parent.verticalCenter
                        width: bekliyorSatiri.implicitWidth + 16
                        height: 22
                        radius: 11
                        color: Tema.yuzey2
                        border.width: Tema.kalin
                        border.color: Tema.cizgi
                        antialiasing: true
                        Accessible.role: Accessible.StaticText
                        Accessible.name: "Bekliyor: not kaydedilmedi"
                        Row {
                            id: bekliyorSatiri
                            anchors.centerIn: parent
                            spacing: 5
                            Simge {
                                anchors.verticalCenter: parent.verticalCenter
                                ad: "durumSaat"
                                boyut: 13
                                renk: Tema.murekkep
                            }
                            Yazi {
                                objectName: "notBekliyorEtiketiMetni"
                                anchors.verticalCenter: parent.verticalCenter
                                text: "Bekliyor"
                                punto: 12
                                agirlik: 600
                                color: Tema.murekkep
                            }
                        }
                    }
                }
                // Kap: kaydetmeyen kipte edilgin alanın üstünde basışı yakalayan katman (edilgin öğenin çocuğu olay almaz).
                Item {
                    visible: parent.visible
                    width: parent.width
                    height: notAlani.height
                    TextArea {
                        id: notAlani
                        objectName: "notAlani"
                        visible: parent.visible
                        // Salt okunur (Anytype'ta biçimli) not okunur ama yazılmaz; kaydetmeyen kipte alan soluk ve edilgin.
                        // Odaktaki alan kaydetmeyen kipe düşünce edilgin olmaz (odak ve metin yerinde), yalnız salt okunur olur.
                        readOnly: panel.saltOkunur || panel.kaydetmiyor
                        enabled: !panel.kaydetmiyor || activeFocus
                        // Kaydetmeyen kipte edilgin alan soluk; bekleyen (kaydedilmemiş) not ise tam kontrastla okunur (AAA), bekleme
                        // durumu etiket ve açıklamayla belirtilir (düzeltme 2).
                        opacity: panel.kaydetmiyor && !panel.notBekliyor ? 0.55 : 1
                        width: parent.width
                        readonly property real ucSatir: 3 * notOlcu.height + topPadding + bottomPadding
                        height: Math.max(ucSatir, implicitHeight)
                        padding: 10 + Tema.kalin
                        wrapMode: TextEdit.Wrap
                        textFormat: TextEdit.PlainText   // eşitlenen not: etiket yorumlanmaz
                        placeholderText: "Bu kelime için bir not yaz"
                        placeholderTextColor: Tema.yerTutucu
                        color: Tema.murekkep
                        selectionColor: Tema.boya
                        selectedTextColor: Tema.murekkep
                        font.family: Tema.arayuzAilesi
                        font.pixelSize: 14
                        font.variableAxes: { "wght": 400 }
                        selectByMouse: true
                        selectByKeyboard: true   // salt okunurken de klavyeyle seçilip kopyalanır
                        // Salt okunur alanın işlemediği tuşlar (End, harfler) arkadaki ekrana sızmaz: okumada End kitabın sonuna
                        // atlardı. Esc ve Tab geçer (panel kapanır, odak ilerler).
                        Keys.priority: Keys.AfterItem
                        Keys.onPressed: (olay) => {
                            if (readOnly && olay.key !== Qt.Key_Escape && olay.key !== Qt.Key_Tab && olay.key !== Qt.Key_Backtab)
                                olay.accepted = true
                        }
                        Accessible.name: "Kelime notu"
                        Accessible.description: panel.saltOkunur ? panel.saltOkunurMetni
                                                : panel.kaydetmiyor ? AnytypeVekili.kaydetmiyorMetni()
                                                                      + (panel.notBekliyor ? " " + panel.bekleyenAciklamasi : "")
                                                : panel.bekleyenAciklamasi
                        background: Rectangle {
                            radius: Tema.yaricap
                            // Salt okunur alan yazılır gibi görünmez: dolgu ikinci yüzey, odakta soluk çerçeve.
                            color: notAlani.readOnly ? Tema.yuzey2 : Tema.yuzey
                            border.width: notAlani.activeFocus ? Tema.kalin + 1 : Tema.kalin
                            border.color: notAlani.activeFocus ? (notAlani.readOnly ? Tema.soluk : Tema.vurgu) : Tema.cizgi
                            antialiasing: true
                        }
                        // Odak alınınca yazım hedefi yakalanır (düzenleme sürerken eşitlemeyle gelen not ezilmez).
                        onActiveFocusChanged: {
                            if (activeFocus)
                                panel.odakAlindi()
                            else {
                                panel.imlecYeri = cursorPosition
                                panel.notuYaz()
                            }
                        }
                        onTextChanged: if (activeFocus) panel.metinDegisti()
                        FontMetrics {
                            id: notOlcu
                            font: notAlani.font
                        }
                    }
                    // Kaydetmeyen kipte edilgin alana basınca neden yazılamadığı (şeritteki metin). Klavyeyle de: Tab sırasında,
                    // odak halkası; odaklanınca ve Boşluk/Enter'da açıklama (m6). İşlemediği tuşlar okumaya sızmaz.
                    MouseArea {
                        id: kaydetmiyorKatmani
                        objectName: "notAlaniKaydetmiyor"
                        anchors.fill: parent
                        visible: panel.kaydetmiyor
                        activeFocusOnTab: true   // gizliyken Tab sırasına girmez
                        cursorShape: Qt.ForbiddenCursor
                        // Kaydetmeye dönülünce klavye odağı yazılabilir alana geçer.
                        onVisibleChanged: if (!visible && activeFocus) notAlani.forceActiveFocus(Qt.TabFocusReason)
                        readonly property string aciklama: AnytypeVekili.kaydetmiyorMetni()
                                                           + (panel.notBekliyor ? " " + panel.bekleyenAciklamasi : "")
                        function aciklamaGoster() { Bildirim.goster(aciklama, 4000) }
                        onClicked: aciklamaGoster()
                        onActiveFocusChanged: if (activeFocus) aciklamaGoster()
                        Keys.onPressed: (olay) => {
                            if (olay.key === Qt.Key_Space || olay.key === Qt.Key_Return || olay.key === Qt.Key_Enter)
                                aciklamaGoster()
                            if (olay.key !== Qt.Key_Escape && olay.key !== Qt.Key_Tab && olay.key !== Qt.Key_Backtab)
                                olay.accepted = true
                        }
                        Accessible.role: Accessible.StaticText
                        Accessible.name: panel.notBekliyor ? "Kelime notu, bekliyor" : "Kelime notu"
                        Accessible.description: aciklama
                        Rectangle {
                            objectName: "notAlaniKaydetmiyorHalkasi"
                            anchors.fill: parent
                            radius: Tema.yaricap
                            color: "transparent"
                            border.width: Tema.kalin + 1
                            border.color: Tema.vurgu
                            visible: kaydetmiyorKatmani.activeFocus
                            antialiasing: true
                        }
                    }
                }
                Yazi {
                    objectName: "saltOkunurAciklamasi"
                    visible: parent.visible && panel.saltOkunur
                    width: parent.width
                    text: panel.saltOkunurMetni
                    wrapMode: Text.Wrap
                    punto: 13
                    satirAraligi: 1.4
                    color: Tema.murekkep
                }
                // Bekleyen (kaydedilmemiş) not: alanda görünür, yitmeyeceği ve ne zaman yazılacağı söylenir.
                Yazi {
                    objectName: "notBekliyorAciklamasi"
                    visible: parent.visible && panel.notBekliyor
                    width: parent.width
                    text: panel.bekleyenAciklamasi
                    wrapMode: Text.Wrap
                    punto: 13
                    satirAraligi: 1.4
                    color: Tema.murekkep
                    Accessible.role: Accessible.StaticText
                    Accessible.name: text
                }
            }
        }
    }
}

pragma Singleton
import QtQuick
import KelamOkur

// Kaydedilmemiş kelime notları (tek cihazda açık §5.5; Görev 9 düzeltme 2, I1). Kelime notu alanına yazılıp henüz kaydedilemeyen
// metin hiçbir yolda sessizce yitmez: burada tutulur ve Okur'un kendi yerel deposunda kalıcıdır (VeriVekili.kelimeTaslaklariYaz
// → `durum` "taslak.kelime"; yalnız bu cihazda, eşitlenmez, Anytype'a gitmez; kaydetmeyen kipte de yazılır). Uygulama kapanıp
// açılınca geri gelir; Okur hesabı değişince sahibinin kasasına
// gider, dönünce gelir (A3-29). Kaydetme mümkün olunca (kaydetmeye dönüş,
// açılışta yükleme, sözlük özeti gelince) bir kez yazılır ve yazıldığı işlemde silinir.
//   - duzenlemeler: not anahtarı → metin (var olan notun yazılamayan düzenlemesi; boş metin: not silinecek). Yazılırken not
//     arada başka yerde değişmişse (düzenleme başındaki kayıtlı metin `kayit` artık değilse) üstüne yazılmaz: metin yeni not
//     olur, silme yapılmaz.
//   - taslaklar: sözcük → metin (yeni not).
//   - aramalar: tıklanan kelime → {metin, bilgi}: Lügat'ta sözcüğü henüz bilinmeyen kelimenin notu (aranırken yazılan, kaydı
//     olmayan ya da sonucu gelmeyen). Bir bakışın taslağıyken (bagli) o bakışın sonucunu bekler (aramaBitti); değilse
//     kaydetmeye dönünce kelimeye panelsiz yeniden bakılır (LugatDenetleyici.taslakIcinBak): bakış kaydedilir, not yazılır.
// Aynı yere ikinci kurtarma öncekini ezmez: koyan, alanın düzenleme başında gösterdiği metni (taban) verir; depodaki metin ondan
// farklıysa (başka bir yoldan kurtarılmış) ikisi birleştirilir ve koyan bunu söyler.
// Defter'de yazılıp kaydedilemeyen not metinleri (DefterBekleyenleri, P25) bu bilgisayarda saklanır (birleşme k5 Ö-1); yalnız
// yerel depoya gidemeyenler kapanınca yitirilir: yitecekSayi.
// Düzeltme 3:
//   - Y1: hiç yazılamayacak bekleyenler (yazilamayanlar): sözlükte bulunamayan kelimenin arama notu (bakış "bulunamadı"
//     dedi; yerel depoda işaretli, kelime değişmeden yeniden bakılmaz) ve kaydı silinmiş sözcüğün taslağı/düzenlemesi
//     (sözlük özeti gelmişken sözcük yok). Ayrı sayılır (kapanışta "kaydetmeye dönünce yazılır" denmez), Kelimeler'de
//     listelenir (kopyala, sil). bekleyenSayisi: yazılabilecek olanlar.
//   - m1: bekleyen, yazımı GERÇEKTEN başarılı olunca silinir. Yazılırken `gidenler`e (yerel depoda da) geçer; veri iş parçacığı
//     not yazılınca onu aynı işlemde yerel depodan düşürür (SozlukVekili.taslakNotuYaz); reddedilir ya da veritabanı hatası
//     olursa sonuç (taslakNotuBitti) false gelir ve bekleyen geri konur (ertelenir: özet değişiminde yeniden denenmez,
//     kaydetmeye dönüşte, açılışta ve panel yok edilince denenir).
//   - m3: hesap değişip önceki hesabın verisi silinince bellek, giden yazımlar ve süren panelsiz bakışlar bırakılır;
//     silmeden önce kuyruğa girmiş yazımları veri iş parçacığı hesap nesliyle düşürür (VeriVekili.hesapNesli).
QtObject {
    id: depo

    property var duzenlemeler: ({})
    property var duzenlemeBilgileri: ({})   // anahtar → {sozcuk, kayit}: notun sözcüğü, düzenleme başındaki kayıtlı metni (ya da null)
    property var taslaklar: ({})
    property var aramalar: ({})             // kelime → {metin, bilgi, bulunamadi}
    property var gidenler: ({})             // taslak kimliği → {tur: "taslak" | "duzenleme", anahtar, sozcuk, metin, kayit}: yazımı süren
    property var ertelenenler: ({})         // "tur:anahtar" → true: yazımı başarısız oldu; özet değişiminde yeniden denenmez (kalıcı değil)
    property var bagli: ({})                // kelime → sahip kimliği: bir bakışın taslağı olarak sonucu bekleniyor (kalıcı değil)
    property bool yuklendi: false           // yerel depodaki taslaklar bu oturumda okundu (okunmadan yazılmaz: eskileri ezilmesin)
    property bool yaziyor: false

    readonly property int kelimeSayisi: Object.keys(duzenlemeler).length + Object.keys(taslaklar).length
                                        + Object.keys(aramalar).length
    // Y1: hiç yazılamayacak bekleyenler (yazilamayanlar) ve yazılabilecek olanlar.
    readonly property int yazilamayanSayisi: yazilamayanlar().length
    readonly property int bekleyenSayisi: kelimeSayisi - yazilamayanSayisi
    readonly property int yitecekSayi: DefterBekleyenleri.yitecek   // birleşme k5 Ö-1: yalnız yerel depoya gidemeyen Defter metni
    readonly property int sayi: kelimeSayisi + DefterBekleyenleri.sayi
    readonly property string birlestiMetni: "Bu kelimenin kaydedilmemiş başka bir notu da vardı; ikisi birleştirildi."

    // Yazılan yeni not taslaklarının sözcükleri (Kelimeler açık taslağını kapatır).
    signal taslaklarYazildi(var sozcukler)

    // ---- koyma, silme ----
    function birlestir(eski, yeni) {
        const a = eski.trim()
        const b = yeni.trim()
        if (a.length === 0)
            return yeni
        if (b.length === 0 || a.indexOf(b) >= 0)
            return eski
        if (b.indexOf(a) >= 0)
            return yeni
        return a + "\n\n" + b
    }
    // Depoda `eski` varken alanın tabanı `taban` olan `metin` konunca kalacak metin: eski yoksa, tabana eşitse ya da aynıysa yeni
    // metin; değilse ikisinin birleşimi.
    function koyulacak(eski, metin, taban) {
        if (eski === undefined || taban === undefined || eski === taban || eski === metin)
            return { metin: metin, birlesti: false }
        const m = birlestir(eski, metin)
        return { metin: m, birlesti: m !== metin }
    }
    function kopya(o) { return Object.assign({}, o) }
    // Sözcüğün kaydı (Kelime sayfası) görünen özette var mı: not ancak kaydı olan sözcüğe yazılır (SozlukYazici).
    function kayitVar(sozcuk) {
        return !!sozcuk && "katliAnahtar" in SozlukVekili.sozcukKimlikleri(sozcuk)
    }
    // Sözcüğün kaydı kesin yok (özet geldi, sözcük orada değil): not ona hiç yazılamaz (başka cihazda silinmiş).
    function kayitYok(sozcuk) {
        return SozlukVekili.ozetHazir && SozlukVekili.surum >= 0 && !kayitVar(sozcuk)
    }
    function duzenlemeSozcugu(anahtar) {
        return SozlukVekili.notBilgisi(anahtar).sozcuk || (duzenlemeBilgileri[anahtar] || {}).sozcuk || ""
    }
    function sozcukAdi(sozcuk) {
        const k = String(sozcuk || "").split("|")[0]
        return k.length > 0 ? k : "Bilinmeyen kelime"
    }
    // Hiç yazılamayacak bekleyenler: [{tur, anahtar, baslik, neden, metin}] (Kelimeler listeler; kapanış ayrı söyler).
    function yazilamayanlar() {
        const l = []
        for (const k of Object.keys(aramalar))
            if (aramalar[k].bulunamadi)
                l.push({ tur: "arama", anahtar: k, baslik: k, neden: "Sözlükte bulunamadı", metin: aramalar[k].metin })
        for (const s of Object.keys(taslaklar))
            if (kayitYok(s))
                l.push({ tur: "taslak", anahtar: s, baslik: sozcukAdi(s), neden: "Kelimenin kaydı silinmiş",
                         metin: taslaklar[s] })
        for (const a of Object.keys(duzenlemeler)) {
            const s = duzenlemeSozcugu(a)
            if (kayitYok(s))
                l.push({ tur: "duzenleme", anahtar: a, baslik: sozcukAdi(s), neden: "Kelimenin kaydı silinmiş",
                         metin: duzenlemeler[a] })
        }
        return l
    }
    function yazilamayaniSil(tur, anahtar) {
        if (tur === "arama")
            aramaSil(anahtar)
        else if (tur === "taslak")
            taslakSil(anahtar)
        else
            duzenlemeSil(anahtar)
    }
    // Kapanış penceresi ve 10 sn uyarısı: yazılamayan n not.
    function yazilamayanMetni(n) {
        return n + " kelime notu yazılamıyor (kelimesi sözlükte yok ya da kaydı silinmiş); bu bilgisayarda saklanıyor."
               + " Kelimeler'deki Yazılamayan notlar'dan kopyalayabilir ya da silebilirsin."
    }
    function ertelemeKaldir(tur, anahtar) {
        const k = tur + ":" + anahtar
        if (!(k in ertelenenler))
            return
        const e = kopya(ertelenenler)
        delete e[k]
        ertelenenler = e
    }

    // Var olan notun düzenlemesi. sozcuk: notun sözcüğü; kayit: düzenleme başında notun kayıtlı metni (verilmezse yazarken
    // denetlenmez). Birleştirildiyse true.
    function duzenlemeKoy(anahtar, metin, sozcuk, taban, kayit) {
        const k = koyulacak(duzenlemeler[anahtar], metin, taban)
        const onceki = duzenlemeBilgileri[anahtar]
        const d = kopya(duzenlemeler)
        d[anahtar] = k.metin
        const b = kopya(duzenlemeBilgileri)
        b[anahtar] = { sozcuk: sozcuk || (onceki ? onceki.sozcuk : ""),
                       kayit: onceki ? onceki.kayit : (kayit === undefined ? null : kayit) }
        duzenlemeBilgileri = b
        duzenlemeler = d
        ertelemeKaldir("duzenleme", anahtar)
        kaydet()
        return k.birlesti
    }
    function duzenlemeSil(anahtar) {
        if (!(anahtar in duzenlemeler))
            return
        const d = kopya(duzenlemeler)
        delete d[anahtar]
        const b = kopya(duzenlemeBilgileri)
        delete b[anahtar]
        duzenlemeBilgileri = b
        duzenlemeler = d
        kaydet()
    }
    // Yeni not taslağı (boş metin taslağı siler; tabanı tutmayan boş metin başka yoldan kurtarılmışı silmez).
    function taslakKoy(sozcuk, metin, taban) {
        const k = koyulacak(taslaklar[sozcuk], metin, taban)
        const t = kopya(taslaklar)
        if (k.metin.trim().length === 0)
            delete t[sozcuk]
        else
            t[sozcuk] = k.metin
        taslaklar = t
        ertelemeKaldir("taslak", sozcuk)
        kaydet()
        return k.birlesti
    }
    function taslakSil(sozcuk) {
        if (!(sozcuk in taslaklar))
            return
        const t = kopya(taslaklar)
        delete t[sozcuk]
        taslaklar = t
        kaydet()
    }
    // Sözcüğü bilinmeyen kelimenin notu; bilgi: LugatDenetleyici.aramaBilgisi() (verilmezse öncekisi kalır). bulunamadi:
    // kelime sözlükte yok (Y1; verilmezse öncekisi kalır).
    function aramaKoy(kelime, metin, bilgi, taban, bulunamadi) {
        const eski = aramalar[kelime]
        const k = koyulacak(eski ? eski.metin : undefined, metin, taban)
        const a = kopya(aramalar)
        if (k.metin.trim().length === 0) {
            delete a[kelime]
            bagiCoz(kelime)   // G9 m2: boşaltılan not bakışa bağlı kalmaz
        } else {
            const b = bilgi && bilgi.kelime ? bilgi : eski ? eski.bilgi : { kelime: kelime }
            const n = bulunamadi === undefined ? !!(eski && eski.bulunamadi) : !!bulunamadi
            a[kelime] = { metin: k.metin, bilgi: b, bulunamadi: n }
        }
        aramalar = a
        kaydet()
        return k.birlesti
    }
    function aramaSil(kelime) {
        if (!(kelime in aramalar))
            return
        const a = kopya(aramalar)
        delete a[kelime]
        aramalar = a
        kaydet()
    }
    function temizle() {
        bellegiBosalt()
        kaydet()
    }
    function bellegiBosalt() {
        duzenlemeler = {}
        duzenlemeBilgileri = {}
        taslaklar = {}
        aramalar = {}
        bagli = {}
        gidenler = {}
        ertelenenler = {}
    }

    // Lügat panelinin gösterdiği bekleyen metin: {tur: "taslak" | "duzenleme" | "arama", anahtar, metin} ya da null.
    function lugattaki(kelime, sozcuk, notAnahtari) {
        if (sozcuk && sozcuk in taslaklar)
            return { tur: "taslak", anahtar: sozcuk, metin: taslaklar[sozcuk] }
        if (sozcuk && notAnahtari && notAnahtari in duzenlemeler)
            return { tur: "duzenleme", anahtar: notAnahtari, metin: duzenlemeler[notAnahtari] }
        if (kelime && kelime in aramalar)
            return { tur: "arama", anahtar: kelime, metin: aramalar[kelime].metin, bulunamadi: !!aramalar[kelime].bulunamadi }
        return null
    }

    // ---- bakış taslağı (Lügat) ----
    // Bekleyen arama notu bir bakışın taslağı olur (sahip: panelin kimliği): metni döner; yoksa ya da zaten bağlıysa null.
    function aramayaBagla(kelime, sahip) {
        if (!(kelime in aramalar) || kelime in bagli)
            return null
        bagla(kelime, sahip)
        return aramalar[kelime].metin
    }
    // G9 m2 (dal sonu): yalnız bekleyen arama notu bağlanır; aranırken boşaltılan notun bağı kalırsa sonradan aynı kelimeye
    // yazılan not "bağlı" sayılır, panelsiz yeniden bakılmaz.
    function bagla(kelime, sahip) {
        if (!(kelime in aramalar)) {
            bagiCoz(kelime)
            return
        }
        const b = kopya(bagli)
        b[kelime] = sahip
        bagli = b
    }
    function bagiCoz(kelime) {
        if (!(kelime in bagli))
            return
        const b = kopya(bagli)
        delete b[kelime]
        bagli = b
    }
    // Sahibin bakışları artık sonuçlanmayacak (panel yok edildi): bağları çözülür, kaydediyorsa panelsiz yeniden bakılır.
    function baglariCoz(sahip) {
        const b = kopya(bagli)
        for (const k in b)
            if (b[k] === sahip)
                delete b[k]
        bagli = b
        Qt.callLater(hepsiniYaz, true)
    }
    // Taslaklı bakış bitti (LugatDenetleyici.aramaTaslagiBitti). Yazıldıysa bekleyen silinir; değilse bekleyen kalır: sözcüğün
    // kaydı varsa yeni not taslağı olur (aynı sözcüğün bekleyen taslağıyla birleşir), yoksa kelimenin arama notu kalır
    // ("bulunamadı" işaretiyle ya da işaretsiz: yeniden bakılacak). Aranırken yazılan metin her tuşta buraya da konduğundan
    // bekleyenin metni bakışın taslağıyla aynıdır (metin yalnız bilgi için).
    function aramaBitti(kelime, sozcuk, metin, yazildi, bulunamadi) {
        bagiCoz(kelime)
        const e = aramalar[kelime]
        // Bekleyen yoksa (boşaltıldı, temizlendi, hesap değişip silindi) geri getirilmez.
        if (!e)
            return
        if (yazildi) {
            aramaSil(kelime)
            return
        }
        const m = e.metin
        if (m.trim().length === 0) {
            aramaSil(kelime)
            return
        }
        if (kayitVar(sozcuk)) {
            const eski = taslaklar[sozcuk]
            const yeni = eski === undefined ? m : birlestir(eski, m)
            const t = kopya(taslaklar)
            t[sozcuk] = yeni
            const a = kopya(aramalar)
            delete a[kelime]
            taslaklar = t
            aramalar = a
            kaydet()
            if (eski !== undefined && yeni !== eski && yeni !== m)
                Bildirim.goster(birlestiMetni, 4000)
            Qt.callLater(hepsiniYaz, false)
        } else if (!!e.bulunamadi !== !!bulunamadi) {
            const a = kopya(aramalar)
            a[kelime] = { metin: e.metin, bilgi: e.bilgi, bulunamadi: !!bulunamadi }
            aramalar = a
            kaydet()
        }
    }

    // ---- yazma ----
    // Kaydetme mümkünse (yüklendi, kaydediyor, veri hazır) bekleyenler bir kez yazılır. Sözcüğü özette olmayan (sözlük özeti
    // henüz gelmedi ya da kaydı silinmiş) bekler. Yazılan bekleyen `gidenler`e geçer ve yerel depoya öyle yazılır; not gerçekten
    // yazılınca veri iş parçacığı onu aynı işlemde düşürür, olmazsa geri konur (taslakSonucu). aramalarIle: bağlı olmayan ve
    // "bulunamadı" denmemiş arama notlarına panelsiz yeniden bakılır, başarısız olmuş (ertelenen) yazımlar yeniden denenir
    // (kaydetmeye dönüşte, yüklemede ve panel yok edilince; her özet değişiminde değil).
    // Soğuk açılışta oturum kararından önce yazılmaz (Defter taslakları gibi, A2-43): oturumun varsayılanı ("serbest") karar
    // değildir; oturum başka cihazdaysa kaydetmeyen kipin metni yazılmasın. Karar gelince (kaydediyorsa) yazılır (kipBagi).
    function hepsiniYaz(aramalarIle) {
        if (yaziyor || !yuklendi || !AnytypeVekili.kaydediyor || !AnytypeVekili.oturumKarari || !VeriVekili.hazir)
            return
        yaziyor = true
        const yazilanlar = []
        try {
            if (aramalarIle && Object.keys(ertelenenler).length > 0)
                ertelenenler = {}
            const d = kopya(duzenlemeler)
            const db = kopya(duzenlemeBilgileri)
            const t = kopya(taslaklar)
            const g = kopya(gidenler)
            const yazilacak = []
            let degisti = false
            for (const a of Object.keys(d)) {
                const bilgi = db[a] || {}
                const simdiki = SozlukVekili.notBilgisi(a)
                const sozcuk = simdiki.sozcuk || bilgi.sozcuk || ""
                if (!kayitVar(sozcuk)) {
                    if (kayitYok(sozcuk) && d[a].trim().length === 0) {   // sözcüğü silinmiş notun silinmesi: not zaten yok
                        delete d[a]
                        delete db[a]
                        degisti = true
                    }
                    continue
                }
                if (("duzenleme:" + a) in ertelenenler)
                    continue
                const metin = d[a]
                const kayit = bilgi.kayit === undefined ? null : bilgi.kayit
                delete d[a]
                delete db[a]
                degisti = true
                const varOlan = simdiki.metin !== undefined
                const arada = varOlan && kayit !== null && simdiki.metin !== kayit
                let y = null
                if (metin.trim().length === 0) {
                    if (varOlan && !arada)
                        y = { sil: true, anahtar: a }   // arada değişen not silinmez
                } else if (arada) {
                    if (metin.trim() !== simdiki.metin)
                        y = { anahtar: "" }             // arada değişen notun üstüne yazılmaz: yeni not
                } else {
                    y = { anahtar: varOlan ? a : "" }   // m-g: not arada silinmişse silinen anahtar diriltilmez, yeni not
                }
                if (y !== null) {
                    y.kimlik = yeniKimlik()
                    y.sozcuk = sozcuk
                    y.metin = metin
                    g[y.kimlik] = { tur: "duzenleme", anahtar: a, sozcuk: sozcuk, metin: metin, kayit: kayit }
                    yazilacak.push(y)
                }
            }
            for (const s of Object.keys(t)) {
                if (!kayitVar(s) || ("taslak:" + s) in ertelenenler)
                    continue
                const metin = t[s]
                delete t[s]
                degisti = true
                if (metin.trim().length === 0)
                    continue
                const y = { kimlik: yeniKimlik(), anahtar: "", sozcuk: s, metin: metin, taslak: true }
                g[y.kimlik] = { tur: "taslak", anahtar: s, sozcuk: s, metin: metin, kayit: null }
                yazilacak.push(y)
            }
            if (degisti) {
                // Önce yerel depoya (giden olarak; panel yazılan notu göstersin), sonra yazılır: yazım reddedilse, veritabanı
                // hatası olsa ya da uygulama arada kapansa da metin kalır.
                duzenlemeBilgileri = db
                duzenlemeler = d
                taslaklar = t
                gidenler = g
                kaydet()
            }
            for (const y of yazilacak) {
                const kuyrukta = y.sil ? SozlukVekili.taslakNotuSil(y.anahtar, y.kimlik)
                                       : SozlukVekili.taslakNotuYaz(y.sozcuk, y.anahtar, y.metin, y.kimlik).length > 0
                if (!kuyrukta)
                    geriKoy(y.kimlik)   // kuyruğa girmedi: bekleyen kalır
                else if (y.taslak)
                    yazilanlar.push(y.sozcuk)
            }
            if (aramalarIle) {
                for (const k of Object.keys(aramalar)) {
                    const e = aramalar[k]
                    if (k in bagli || e.bulunamadi)
                        continue
                    bagla(k, "arayici")
                    arayici().taslakIcinBak(e.bilgi && e.bilgi.kelime ? e.bilgi : { kelime: k }, e.metin)
                }
            }
        } finally {
            yaziyor = false
        }
        if (yazilanlar.length > 0)
            taslaklarYazildi(yazilanlar)
    }
    function yeniKimlik() {
        return Date.now().toString(36) + "-" + Math.random().toString(36).slice(2, 12)
    }
    // Giden bir yazım başarısız oldu ya da kuyruğa girmedi: bekleyen yerine geri konur (o arada aynı yere yenisi konduysa
    // birleşir) ve ertelenir.
    function geriKoy(kimlik) {
        const e = gidenler[kimlik]
        if (!e)
            return
        const g = kopya(gidenler)
        delete g[kimlik]
        const er = kopya(ertelenenler)
        if (e.tur === "taslak") {
            const t = kopya(taslaklar)
            t[e.anahtar] = e.anahtar in t ? birlestir(e.metin, t[e.anahtar]) : e.metin
            taslaklar = t
            er["taslak:" + e.anahtar] = true
        } else {
            const d = kopya(duzenlemeler)
            const b = kopya(duzenlemeBilgileri)
            if (e.anahtar in d) {
                d[e.anahtar] = birlestir(e.metin, d[e.anahtar])
            } else {
                d[e.anahtar] = e.metin
                b[e.anahtar] = { sozcuk: e.sozcuk, kayit: e.kayit }
            }
            duzenlemeBilgileri = b
            duzenlemeler = d
            er["duzenleme:" + e.anahtar] = true
        }
        ertelenenler = er
        gidenler = g
        kaydet()
    }
    // Veri iş parçacığının sonucu (SozlukVekili.taslakNotuBitti): yazıldıysa giden düşer (yerel depodan zaten düştü),
    // değilse bekleyen geri konur. Bilinmeyen kimlik (panelin bakış taslağı, hesap değişince bırakılan) yok sayılır.
    function taslakSonucu(kimlik, yazildi) {
        if (!(kimlik in gidenler))
            return
        if (!yazildi) {
            geriKoy(kimlik)
            return
        }
        const g = kopya(gidenler)
        delete g[kimlik]
        gidenler = g
        kaydet()
    }

    // Panelsiz bakışların denetleyicisi (ilk gerektiğinde kurulur).
    property Component arayiciBileseni: Component {
        LugatDenetleyici {
            onAramaTaslagiBitti: (kelime, sozcuk, metin, yazildi, bulunamadi) =>
                                 depo.aramaBitti(kelime, sozcuk, metin, yazildi, bulunamadi)
        }
    }
    property var arayiciNesnesi: null
    function arayici() {
        if (!arayiciNesnesi)
            arayiciNesnesi = arayiciBileseni.createObject(depo)
        return arayiciNesnesi
    }

    // ---- kalıcılık ----
    function json() {
        const d = {}
        for (const a in duzenlemeler) {
            const b = duzenlemeBilgileri[a] || {}
            d[a] = { m: duzenlemeler[a], s: b.sozcuk || "", k: b.kayit === undefined ? null : b.kayit }
        }
        const a = {}
        for (const k in aramalar) {
            a[k] = { m: aramalar[k].metin, b: aramalar[k].bilgi || { kelime: k } }
            if (aramalar[k].bulunamadi)
                a[k].n = true   // Y1: sözlükte bulunamadı
        }
        // m1: yazımı süren (sonucu gelmemiş) bekleyenler; veri iş parçacığı yazılanı aynı işlemde buradan düşürür.
        const g = {}
        for (const k in gidenler) {
            const e = gidenler[k]
            g[k] = e.tur === "taslak" ? { y: "t", s: e.sozcuk, m: e.metin } : { y: "d", a: e.anahtar, s: e.sozcuk, m: e.metin, k: e.kayit }
        }
        if (Object.keys(d).length + Object.keys(taslaklar).length + Object.keys(a).length + Object.keys(g).length === 0)
            return ""
        const o = { s: 1, d: d, t: taslaklar, a: a }
        if (Object.keys(g).length > 0)
            o.g = g
        return JSON.stringify(o)
    }
    function kaydet() {
        if (yuklendi && VeriVekili.hazir)
            VeriVekili.kelimeTaslaklariYaz(json())
    }
    // Yerel depodan gelen taslaklar. silindi: hesap değişti, öncekininkiler kasasına kalktı. İlk yüklemede bellektekilerle birleştirilir (aynı
    // yerde ikisi de varsa birleşir), sonra yazılır; sonraki yüklemeler (bellek doğrudur) yok sayılır.
    function yukle(metin, silindi) {
        if (silindi) {
            // m3: önceki hesabın bekleyenleri, giden yazımları ve süren panelsiz bakışları bırakılır (yazımları, silmeden önce
            // kuyruğa girdiyse veri iş parçacığı hesap nesliyle düşürür).
            bellegiBosalt()
            if (arayiciNesnesi) {
                arayiciNesnesi.destroy()
                arayiciNesnesi = null
            }
            yuklendi = false   // yeni hesabınkiler ardından gelir
            return
        }
        if (yuklendi)
            return
        let o = {}
        try {
            o = metin.length > 0 ? JSON.parse(metin) : {}
        } catch (e) {
            console.warn("Kelime notu taslakları okunamadı; bozuk kayıt yok sayıldı.")
            o = {}
        }
        const d = kopya(duzenlemeler)
        const db = kopya(duzenlemeBilgileri)
        for (const a in (o.d || {})) {
            const g = o.d[a] || {}
            const m = String(g.m === undefined ? "" : g.m)
            if (a in d) {
                d[a] = birlestir(m, d[a])
            } else {
                d[a] = m
                db[a] = { sozcuk: String(g.s || ""), kayit: g.k === undefined || g.k === null ? null : String(g.k) }
            }
        }
        const t = kopya(taslaklar)
        for (const s in (o.t || {})) {
            const m = String(o.t[s])
            t[s] = s in t ? birlestir(m, t[s]) : m
        }
        const ar = kopya(aramalar)
        for (const k in (o.a || {})) {
            const g = o.a[k] || {}
            const m = String(g.m === undefined ? "" : g.m)
            ar[k] = k in ar ? { metin: birlestir(m, ar[k].metin), bilgi: ar[k].bilgi, bulunamadi: !!ar[k].bulunamadi || !!g.n }
                            : { metin: m, bilgi: g.b || { kelime: k }, bulunamadi: !!g.n }
        }
        // m1: yerel depoda giden olarak kalmışlar (yazılıp yazılmadığı bilinmeden uygulama kapandı ya da yazım başarısız):
        // yazılanları veri iş parçacığı zaten düşürmüştü; kalanlar bekleyene döner.
        for (const k in (o.g || {})) {
            const g = o.g[k] || {}
            const m = String(g.m === undefined ? "" : g.m)
            const s = String(g.s || "")
            if (g.y === "t") {
                t[s] = s in t ? birlestir(m, t[s]) : m
            } else if (g.y === "d" && g.a) {
                if (g.a in d) {
                    d[g.a] = birlestir(m, d[g.a])
                } else {
                    d[g.a] = m
                    db[g.a] = { sozcuk: s, kayit: g.k === undefined || g.k === null ? null : String(g.k) }
                }
            }
        }
        duzenlemeBilgileri = db
        duzenlemeler = d
        taslaklar = t
        aramalar = ar
        yuklendi = true
        kaydet()
        Qt.callLater(hepsiniYaz, true)
    }
    // Yalnız sınamalar: uygulamanın yeniden açılışı gibi bellek boşaltılır, taslaklar yerel depodan yeniden okunur.
    function sinamaYenidenAc() {
        bellegiBosalt()
        yuklendi = false
        if (VeriVekili.hazir)
            VeriVekili.kelimeTaslaklariniIste()
    }

    property Connections veriBagi: Connections {
        target: VeriVekili
        function onHazirDegisti() {
            if (VeriVekili.hazir) {
                VeriVekili.kelimeTaslaklariniIste()
            } else {
                depo.yuklendi = false
                depo.gidenler = {}   // sonucu gelmeyecek: yerel depodaki hâli (yazılmadıysa `g`de) yeniden yüklenir
            }
        }
        function onKelimeTaslaklariGeldi(metin, silindi) { depo.yukle(metin, silindi) }
    }
    property Connections kipBagi: Connections {
        target: AnytypeVekili
        function onKaydediyorDegisti() {
            if (AnytypeVekili.kaydediyor)
                depo.hepsiniYaz(true)
        }
        function onOturumKarariDegisti() {
            if (AnytypeVekili.kaydediyor)
                depo.hepsiniYaz(true)
        }
    }
    property Connections sonucBagi: Connections {
        target: SozlukVekili
        function onTaslakNotuBitti(taslak, yazildi) { depo.taslakSonucu(taslak, yazildi) }
    }
    property Connections ozetBagi: Connections {
        target: SozlukVekili
        function onOzetDegisti() {
            if (depo.kelimeSayisi > Object.keys(depo.aramalar).length)
                depo.hepsiniYaz(false)
        }
    }
    Component.onCompleted: {
        if (VeriVekili.hazir)
            VeriVekili.kelimeTaslaklariniIste()
    }
}

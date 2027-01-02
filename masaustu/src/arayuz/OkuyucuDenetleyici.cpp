#include "arayuz/OkuyucuDenetleyici.h"

#include "arayuz/AnytypeVekili.h"
#include "arayuz/Ayarlar.h"
#include "arayuz/IsaretVekili.h"
#include "arayuz/KitapVekili.h"
#include "arayuz/KutuphaneModeli.h"
#include "arayuz/SozlukVekili.h"
#include "arayuz/SureIzleyici.h"
#include "arayuz/Tema.h"
#include "arayuz/VeriVekili.h"
#include "cekirdek/HataGunlugu.h"
#include "cekirdek/anytype/KitapSayfasiPlani.h"
#include "cekirdek/kitaplarim/CizimKurallari.h"
#include "cekirdek/kitaplarim/KitapMetinleri.h"
#include "cekirdek/arama/Katlama.h"
#include "cekirdek/isaret/IsaretRenkleri.h"
#include "cekirdek/konum/CapaCozucu.h"
#include "cekirdek/konum/Konum.h"
#include "cekirdek/kulliyat/SecimGosterimi.h"
#include "cekirdek/sozluk/KelimeSolmasi.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QFuture>
#include <QLoggingCategory>
#include <QTextLayout>
#include <QThreadPool>
#include <QtConcurrent>

#include <algorithm>
#include <atomic>
#include <climits>
#include <limits>
#include <cmath>

Q_LOGGING_CATEGORY(lcOkuyucu, "kelam.okuyucu")

namespace kelam {

namespace {

// Ön plan (açılış ve bölüm dizgisi), sayım ve çapalama havuzları. Çapalama ayrı tek iş parçacığındadır: işaret
// değişikliği bölüm dizgisinin arkasında beklemez. Uygulama kapanırken bütün işler beklenir (yazı tipi veritabanı
// uygulama nesnesiyle yok olur); `kapaniyor` bayrağıyla sıradakiler hemen, sürenler basılı sayfanın sonunda biter.
// Sıradaki iş havuzdan atılmaz (QThreadPool::clear): QFuture'ı hiç bitmez, onu bekleyen yıkıcı asılırdı. aboutToQuit
// yalnız exec()'ten dönüşte gelir: her denetleyici ayrıca kendi işlerini yıkıcısında iptal edip bekler (isler_).
enum class Havuz { OnPlan, Sayim, Capa };

std::atomic_bool kapaniyor{false};

QThreadPool* havuz(Havuz tur)
{
    static QThreadPool* onPlan = nullptr;
    static QThreadPool* arka = nullptr;
    static QThreadPool* capa = nullptr;
    if (!onPlan) {
        onPlan = new QThreadPool(QCoreApplication::instance());
        onPlan->setObjectName(QStringLiteral("kelam-okuyucu"));
        onPlan->setMaxThreadCount(2);
        arka = new QThreadPool(QCoreApplication::instance());
        arka->setObjectName(QStringLiteral("kelam-okuyucu-sayim"));
        arka->setMaxThreadCount(1);
        arka->setThreadPriority(QThread::LowPriority);
        capa = new QThreadPool(QCoreApplication::instance());
        capa->setObjectName(QStringLiteral("kelam-okuyucu-capa"));
        capa->setMaxThreadCount(1);
        QObject::connect(QCoreApplication::instance(), &QCoreApplication::aboutToQuit, [] {
            kapaniyor.store(true);
            for (QThreadPool* h : {onPlan, arka, capa})
                h->waitForDone();
        });
    }
    return tur == Havuz::Sayim ? arka : tur == Havuz::Capa ? capa : onPlan;
}

// Havuzlarda süren işler (sınama: yıkıcıdan sonra denetleyicinin hiçbir işi sürmez). İş başında artar, sonunda azalır.
std::atomic<int> surenIsler{0};
struct SurenIs {
    SurenIs() { surenIsler.fetch_add(1, std::memory_order_relaxed); }
    ~SurenIs() { surenIsler.fetch_sub(1, std::memory_order_relaxed); }
    SurenIs(const SurenIs&) = delete;
    SurenIs& operator=(const SurenIs&) = delete;
};

// İşlerin baktığı iptal: denetleyici yıkılıyor ya da uygulama kapanıyor.
using Iptal = std::shared_ptr<const std::atomic_bool>;
bool iptalMi(const Iptal& iptal)
{
    return kapaniyor.load(std::memory_order_relaxed) || iptal->load(std::memory_order_relaxed);
}

// Android resolveReaderNote: kayıtlı aralık + alıntı/bağlam (locator v2) → bölüm metnindeki aralık. Çözülemeyen atlanır.
QList<CozulmusIsaret> capala(const QString& metin, const QList<Isaret>& isaretler)
{
    QList<CozulmusIsaret> sonuc;
    sonuc.reserve(isaretler.size());
    for (const Isaret& i : isaretler) {
        const auto referans =
            CapaCozucu::referans(i.basKonum.value_or(QString()), i.sonKonum.value_or(QString()), i.secili);
        const auto aralik = CapaCozucu::coz(metin, i.bas, i.son, i.secili, referans);
        if (!aralik || aralik->son <= aralik->bas)
            continue;
        sonuc.append(CozulmusIsaret{i.anahtar, aralik->bas, aralik->son, i.renk, i.tur, i.notlu()});
    }
    return sonuc;
}

// Altı çizilecek sözler: sayfadaki anlamlı sözler (baş ve sondaki boşluk hariç) ve bakılmış kelimeler. Kesişen ve
// bitişik olanlar birleşir: aynı söze iki çizgi çizilmez.
QList<QLineF> lugatCizgileri(const EkranSayfasi& s, const QString& metin, QList<std::pair<int, int>> araliklar)
{
    for (const EtkinAralik& e : s.etkinler) {
        if (e.tur != EtkinAralik::Anlam)
            continue;
        int bas = e.bas, son = e.son;
        while (bas < son && metin[bas].isSpace())
            ++bas;
        while (bas < son && metin[son - 1].isSpace())
            --son;
        if (bas < son)
            araliklar.append({bas, son});
    }
    std::sort(araliklar.begin(), araliklar.end());
    QList<QLineF> sonuc;
    for (qsizetype i = 0; i < araliklar.size();) {
        auto [bas, son] = araliklar[i];
        for (++i; i < araliklar.size() && araliklar[i].first <= son; ++i)
            son = std::max(son, araliklar[i].second);
        sonuc << s.altCizgiler(bas, son);
    }
    return sonuc;
}

// Bakılmış kelimeler ve lügat çizgileri: kelimeler parçanın sınırında bölünmesin diye parça aralığı iki yandan 40 karakter genişletilerek
// aranır, sayfayla kesişen aralıklar alınır.
void boyala(OkunanBolum& v, const QSet<QString>& kume)
{
    v.lugatCizgileri.resize(v.sayfalar.size());
    v.anlamCizgileri.resize(v.sayfalar.size());
    v.boyaAraliklari.resize(v.sayfalar.size());
    v.boyaYazilislari.resize(v.sayfalar.size());
    const QString& metin = v.bolum->metin;
    for (qsizetype i = 0; i < v.sayfalar.size(); ++i) {
        const EkranSayfasi& s = v.sayfalar[i];
        QList<std::pair<int, int>> araliklar;
        for (const SatirParcasi& p : s.parcalar) {
            if (kume.isEmpty())
                break;
            const int bas = p.hamBas(), son = p.hamSon();
            if (son <= bas)
                continue;
            const int pb = std::max(0, bas - 40), ps = std::min(int(metin.size()), son + 40);
            for (const auto& [a, b] : boyamaAraliklari(metin.mid(pb, ps - pb), kume)) {
                const std::pair<int, int> r{a + pb, b + pb};
                if (r.second > bas && r.first < son && !araliklar.contains(r))
                    araliklar.append(r);
            }
        }
        std::sort(araliklar.begin(), araliklar.end());
        v.lugatCizgileri[i] = lugatCizgileri(s, metin, araliklar);
        v.anlamCizgileri[i] = araliklar.isEmpty() ? v.lugatCizgileri[i] : lugatCizgileri(s, metin, {});
        v.boyaAraliklari[i] = araliklar;
        for (const auto& [bas, son] : std::as_const(araliklar))   // yumuşak tire kelimeyi bölmez (boyamaAraliklari)
            v.boyaYazilislari[i].append(kelam::katliAnahtar(metin.mid(bas, son - bas).remove(QChar(0x00AD))));
    }
}

// Kitabın dizgi ayarı: eklenen kitapta resim varlıklarının yolu dizgi işinde çözülür (R13; bağ izlenmez). Sayım ve
// bölüm dizgisi aynı ayarla dizer (yer tutucu ile resim farklı yükseklikte: sayfa sayısı tutmalı).
DizgiAyarlari kitabaGore(const Kulliyat& k, const KitapBilgisi& kitap, DizgiAyarlari a)
{
    if (kitap.bicim == Bicim::Kitaplarim)
        a.varlikYolu = [&k, kimlik = kitap.kimlik](const QString& varlik) { return k.kitaplarimVarligi(kimlik, varlik); };
    return a;
}

// İptal edilirse boş döner.
// Bölümün 📓 noktaları: notlu her işaretin noktası (bölüm notunda başlık, Dizgici::BASLIK_NOTU (P42); çözülmüşte metni
// boyamayanın cümle sonu, renkli vurgunun sonu) ve taslakların noktaları; noktalar ve anahtarlar (aynı noktada en yeni),
// sıralı. girdi bölüm notlarını da içerebilir (çapalanmazlar).
struct NotNoktasi {
    QString anahtar;
    int ofset = 0;
    qint64 olusturma = 0;
    QString metin;
};
QList<NotNoktasi> notNoktaListesi(const Bolum& bolum, const QList<Isaret>& girdi, const QList<CozulmusIsaret>& cozulmus,
                                  const QList<std::pair<QString, int>>& taslaklar)
{
    const int uzunluk = int(bolum.metin.size());
    QHash<QString, const CozulmusIsaret*> cozulen;
    for (const CozulmusIsaret& c : cozulmus)
        cozulen.insert(c.anahtar, &c);
    QList<NotNoktasi> l;
    QSet<QString> kayitli;   // çözülmüş kayıtlar: aynı anahtarlı taslak (kaydı yolda) yerini kayda bırakır (R2-m2)
    for (const Isaret& i : girdi) {
        if (!i.notlu())
            continue;
        int ofset = 0;
        if (i.tur == TUR_BOLUM)
            ofset = Dizgici::BASLIK_NOTU;
        else if (const CozulmusIsaret* c = cozulen.value(i.anahtar))
            ofset = metinBoyanmaz(c->tur, c->renk) ? anytype::cumleSonu(bolum, c->son) : c->son;
        else
            continue;   // çözülemedi
        const QString ilk = i.notMetni.trimmed().section(u'\n', 0, 0).simplified();
        l.append({i.anahtar, ofset, i.olusturma, ilk.size() > 120 ? ilk.left(119) + QChar(0x2026) : ilk});
        kayitli.insert(i.anahtar);
    }
    for (const auto& [anahtar, ofset] : taslaklar)
        if (!kayitli.contains(anahtar))
            l.append({anahtar, std::clamp(ofset, 0, uzunluk), std::numeric_limits<qint64>::max(), {}});
    std::stable_sort(l.begin(), l.end(), [](const NotNoktasi& a, const NotNoktasi& z) {
        return a.ofset != z.ofset ? a.ofset < z.ofset : a.olusturma > z.olusturma;
    });
    l.erase(std::unique(l.begin(), l.end(), [](const NotNoktasi& a, const NotNoktasi& z) { return a.ofset == z.ofset; }),
            l.end());
    return l;
}
QList<int> noktalar(const QList<NotNoktasi>& l)
{
    QList<int> n;
    for (const NotNoktasi& x : l)
        n << x.ofset;
    return n;
}

// Bölümün 📓 noktaları işaretlerinden (çapalanarak) ve taslaklardan; notlu işaret ve taslak yoksa çapalanmaz.
QList<int> notNoktalariniBul(const Bolum& bolum, const QList<Isaret>& girdi, const QList<std::pair<QString, int>>& taslaklar)
{
    const bool notlu = !taslaklar.isEmpty()
                       || std::any_of(girdi.cbegin(), girdi.cend(), [](const Isaret& i) { return i.notlu(); });
    if (!notlu)
        return {};
    QList<Isaret> capalanacak;   // bölüm notu çapalanmaz
    for (const Isaret& i : girdi)
        if (i.tur != TUR_BOLUM)
            capalanacak << i;
    return noktalar(notNoktaListesi(bolum, girdi, capala(bolum.metin, capalanacak), taslaklar));
}

// Okunan bölüm, not noktaları belli (metni okunmuş bölüm yeniden dizilirken de).
OkunanBolumP bolumuNoktalarlaDiz(const Kulliyat& k, const KitapBilgisi& kitap, std::shared_ptr<const Bolum> bolum,
                                 const DizgiAyarlari& a, const QSet<QString>& kume, const Iptal& iptal,
                                 const QList<int>& notNoktalari)
{
    auto v = std::make_shared<OkunanBolum>();
    v->sira = bolum->sira;
    v->bolum = std::move(bolum);
    v->notNoktalari = notNoktalari;
    v->sayfalar = Dizgici(kitabaGore(k, kitap, a)).diz(*v->bolum, kitap.bicim, [&iptal] { return iptalMi(iptal); },
                                                     v->notNoktalari);
    if (v->sayfalar.isEmpty())
        return nullptr;
    v->kutu = a.kutu;
    boyala(*v, kume);
    return v;
}

OkunanBolumP bolumuDiz(const Kulliyat& k, const KitapBilgisi& kitap, int sira, const DizgiAyarlari& a,
                       const QSet<QString>& kume, const Iptal& iptal, const QList<Isaret>& girdi = {},
                       const QList<std::pair<QString, int>>& taslaklar = {})
{
    auto bolum = std::make_shared<const Bolum>(k.bolum(kitap, sira));
    const QList<int> n = notNoktalariniBul(*bolum, girdi, taslaklar);
    return bolumuNoktalarlaDiz(k, kitap, std::move(bolum), a, kume, iptal, n);
}

// Sayımın yeniden sayması gereken değişiklik: notlu işaretlerin 📓 noktasını belirleyen alanları (not yazısı ve
// damgalar değil).
QList<Isaret> notImzasi(const QList<Isaret>& l)
{
    QList<Isaret> sonuc;
    for (Isaret i : l) {
        if (!i.notlu())
            continue;
        i.notMetni = QStringLiteral("1");
        i.olusturma = i.guncelleme = 0;
        sonuc << i;
    }
    return sonuc;
}

struct BasiliSayfa {
    int no = 0, bolum = 0, sira = 0;
};

// Kitabın basılı sayfaları numara sırasıyla; numaraya en yakın (eşitse küçüğü).
std::optional<BasiliSayfa> enYakinBasili(const QList<BasiliSayfa>& l, int no)
{
    if (l.isEmpty())
        return std::nullopt;
    auto it = std::lower_bound(l.cbegin(), l.cend(), no, [](const BasiliSayfa& b, int n) { return b.no < n; });
    if (it == l.cend())
        return l.last();
    if (it->no == no || it == l.cbegin())
        return *it;
    const auto onceki = std::prev(it);
    return (no - onceki->no) <= (it->no - no) ? *onceki : *it;
}

struct Yapi : KitapYapisi {
    QList<BasiliSayfa> basililar;
    // bölüm → içindekilerdeki alt başlıklar (basılı sayfa sırası, başlık), okuma sırasıyla
    QHash<int, QList<std::pair<int, QString>>> kisimlar;
};

void duzlestir(const QList<IcindekilerDugumu>& dugumler, int derinlik, QList<const IcindekilerDugumu*>& l,
               QList<int>& derinlikler)
{
    for (const IcindekilerDugumu& d : dugumler) {
        l << &d;
        derinlikler << derinlik;
        duzlestir(d.cocuklar, derinlik + 1, l, derinlikler);
    }
}

std::shared_ptr<Yapi> yapiKur(const Kulliyat& k, const KitapBilgisi& kitap)
{
    auto y = std::make_shared<Yapi>();
    y->kitap = kitap;
    y->bolumler = k.bolumler(kitap);
    if (y->bolumler.isEmpty())
        throw KulliyatHatasi(QStringLiteral("%1: bölüm yok").arg(kitap.kimlik));
    if (kitap.bicim == Bicim::Kitaplarim) {
        y->pdf = k.pdfBilgisi(kitap.kimlik);
        if (y->pdf.bekleyen.size() != y->bolumler.size())   // bölüm listesiyle tutmayan bilgi kullanılmaz
            y->pdf = {};
    }
    for (int b = 0; b < y->bolumler.size(); ++b)
        for (int s = 0; s < y->bolumler[b].sayfaNolari.size(); ++s)
            y->basililar.append({y->bolumler[b].sayfaNolari[s], b, s});
    std::stable_sort(y->basililar.begin(), y->basililar.end(),
                     [](const BasiliSayfa& a, const BasiliSayfa& b) { return a.no < b.no; });
    if (!y->basililar.isEmpty())
        y->sonBasiliNo = y->basililar.last().no;

    const QList<IcindekilerDugumu> agac = k.icindekiler(kitap);
    QList<const IcindekilerDugumu*> l;
    QList<int> derinlikler;
    duzlestir(agac, 0, l, derinlikler);
    int ust = -1;
    for (int i = 0; i < l.size(); ++i) {
        IcindekilerSatiri s;
        s.baslik = l[i]->baslik;
        s.derinlik = derinlikler[i];
        s.basiliNo = l[i]->sayfaNo;
        s.katli = katliAnahtar(s.baslik);
        if (kitap.bicim != Bicim::Risale) {
            // Risale dışında içindekiler bölüm listesidir (Kulliyat::icindekiler).
            if (s.derinlik == 0)
                ++ust;
            s.bolum = std::clamp(ust, 0, int(y->bolumler.size()) - 1);
        } else if (s.basiliNo) {
            if (const auto b = enYakinBasili(y->basililar, *s.basiliNo)) {
                s.bolum = b->bolum;
                s.basiliSira = b->sira;
            }
        }
        if (s.bolum >= 0 && s.derinlik > 0 && s.basiliSira >= 0)
            y->kisimlar[s.bolum].append({s.basiliSira, s.baslik});
        y->icindekiler << s;
    }
    return y;
}

struct AcilisSonucu {
    std::shared_ptr<const Yapi> yapi;
    OkunanBolumP bolum;
    int ham = 0;
    QString hata;
    bool capalandi = false;              // açılış bölümünün işaretleri çapalandı (girdi: capaGirdisi)
    QList<Isaret> capaGirdisi;
    QList<CozulmusIsaret> cozulmus;
};

// Bölüm işinin sonucu (dizgi ve gerekiyorsa çapalama).
struct BolumSonucu {
    OkunanBolumP bolum;
    QString hata;
    bool capalandi = false;
    QList<Isaret> capaGirdisi;
    QList<CozulmusIsaret> cozulmus;
};

constexpr int DIZGI_BEKLEMESI_MS = 150;   // boyut ve punto art arda değişirken (pencere sürüklenirken) tek dizgi

bool ayniAyar(const DizgiAyarlari& a, const DizgiAyarlari& b)
{
    return a.yazi == b.yazi && a.punto == b.punto && a.satir == b.satir && a.ikiYana == b.ikiYana
           && a.ciftSayfa == b.ciftSayfa && a.heceleme == b.heceleme && a.kutu == b.kutu && a.renk == b.renk
           && a.resimSiniri == b.resimSiniri && a.taranmis == b.taranmis;
}

const Yapi& yapiOf(const std::shared_ptr<const KitapYapisi>& y)
{
    return static_cast<const Yapi&>(*y);
}

} // namespace

OkuyucuBaglantilari OkuyucuBaglantilari::varsayilan()
{
    OkuyucuBaglantilari b;
    b.saat = [] { return QDateTime::currentMSecsSinceEpoch(); };
    b.durum = [](const QString& kitap) {
        KitapDurumu d = VeriVekili::ornek()->kitapDurumlari().value(kitap);
        d.kimlik = kitap;
        return d;
    };
    // Veri iş parçacığı yoksa (sınama ya da araç ana dosyası) yazım sessizce düşer; VeriVekili'nin kendisi uyarırdı.
    b.konumYaz = [](const QString& kitap, const QString& konum, double ilerleme) {
        if (VeriVekili::ornek()->servis())
            VeriVekili::ornek()->konumYaz(kitap, konum, ilerleme);
        else
            qCDebug(lcOkuyucu) << "Veri iş parçacığı yok; konum yazılmadı";
    };
    b.sonOkumaYaz = [](const QString& kitap, const QString& konum, double ilerleme) {
        if (VeriVekili::ornek()->servis())
            VeriVekili::ornek()->sonOkumaYaz(kitap, konum, ilerleme);
        else
            qCDebug(lcOkuyucu) << "Veri iş parçacığı yok; son okuma yazılmadı";
    };
    b.bolumOkundu = [](const QString& kitap, int bolum, qint64 simdi) {
        if (VeriVekili::ornek()->servis())
            VeriVekili::ornek()->bolumOkundu(kitap, bolum, simdi);
        else
            qCDebug(lcOkuyucu) << "Veri iş parçacığı yok; okunan bölüm yazılmadı";
    };
    b.oturumYaz = [](const QString& kitap, qint64 bas, qint64 son, int basBolum, int sonBolum) {
        if (VeriVekili::ornek()->servis())
            VeriVekili::ornek()->oturumYaz(kitap, bas, son, basBolum, sonBolum);
        else
            qCDebug(lcOkuyucu) << "Veri iş parçacığı yok; oturum yazılmadı";
    };
    b.sayfaOkundu = [](const QStringList& yazilislar, qint64 gun) {
        if (VeriVekili::ornek()->servis())
            SozlukVekili::ornek()->sayfaOkundu(yazilislar, gun);
        else
            qCDebug(lcOkuyucu) << "Veri iş parçacığı yok; okunan sayfa yazılmadı";
    };
    b.tekduze = [saat = [] { QElapsedTimer t; t.start(); return t; }()] { return saat.elapsed(); };
    b.sure = SureIzleyici::ornek();
    return b;
}

OkuyucuDenetleyici::OkuyucuDenetleyici(QObject* ebeveyn)
    : OkuyucuDenetleyici(ortakKulliyat(), OkuyucuBaglantilari::varsayilan(), Ayarlar::ornek(), Tema::ornek(), ebeveyn)
{
    VeriVekili* vekil = VeriVekili::ornek();
    boyaKumesi_ = vekil->boyamaKumesi();
    solmaAdimlari_ = vekil->solmaAdimlari();
    connect(vekil, &VeriVekili::solmaAdimlariDegisti, this, [this, vekil] { solmaAdimlariAyarla(vekil->solmaAdimlari()); });
    connect(vekil, &VeriVekili::boyamaKumesiDegisti, this, [this, vekil] { boyamaKumesiAyarla(vekil->boyamaKumesi()); });
    // Kitap kapanınca eşitleme zamanlayıcısı bir döngü ister (son konum yazımından sonra kuyruğa girer).
    connect(this, &OkuyucuDenetleyici::kitapKapandi, vekil, &VeriVekili::kitapKapandi);
    // Kitap kapanınca ve pencere pasifleşince son okuma Anytype'a kısmayı beklemeden gider (Aşama 3 Ek §6).
    connect(this, &OkuyucuDenetleyici::kitapKapandi, AnytypeVekili::ornek(), &AnytypeVekili::kitapKapandi);
    connect(this, &OkuyucuDenetleyici::okumaPasiflesti, AnytypeVekili::ornek(), &AnytypeVekili::kitapKapandi);
    // Kitap açılınca Takip raporu (OrmanRaporcu; açılış oturumu yazımından sonra kuyruğa girer).
    connect(this, &OkuyucuDenetleyici::kitapAcildi, vekil, &VeriVekili::kitapAcildi);
    // Canlı okuma (Task 14): kitap açan okuyucu canlı okumanın kaynağıdır (acHedefle); durum değişimleri raporcuya.
    canliVekil_ = vekil;
    connect(this, &OkuyucuDenetleyici::okumaDurumuDegisti, vekil, &VeriVekili::okumaDegisti);
    // Tek cihazda açık (§5.5): kaydetmeyen kipten kaydetmeye geçilince o andaki okuma konumu hemen yazılır (kapı, vekilde
    // sinyalden önce açıldı). Kaydetmeyen kipte biriken konum değişimi böylece yitmez.
    kaydetmeDegisti(AnytypeVekili::ornek()->kaydediyor());
    connect(AnytypeVekili::ornek(), &AnytypeVekili::kaydediyorDegisti, this, [this] {
        kaydetmeDegisti(AnytypeVekili::ornek()->kaydediyor());
        if (AnytypeVekili::ornek()->kaydediyor() && gorunen_ && !kimlik_.isEmpty()) {
            konumDegisti_ = true;
            konumuYaz(false);
        }
    });
    // Büyüyen PDF (Görev 14): açık kitap kapanmaz, yeni bölümler yerine gelir.
    connect(KitapVekili::ornek(), &KitapVekili::paketBuyudu, this, &OkuyucuDenetleyici::paketBuyudu);
    // İşaretler ve yer imleri: vekil her anlık görüntüde (değişmese de) yayar; aynı liste hiçbir iş başlatmaz.
    isaretVekili_ = IsaretVekili::ornek();
    connect(isaretVekili_, &IsaretVekili::ozetDegisti, this, [this] {
        if (kimlik_.isEmpty() || !isaretVekili_)
            return;
        isaretlerAyarla(isaretVekili_->kitapIsaretleri(kimlik_));
        yerImleriAyarla(isaretVekili_->kitapYerImleri(kimlik_));
    });
}

OkuyucuDenetleyici::OkuyucuDenetleyici(std::shared_ptr<const Kulliyat> kulliyat, OkuyucuBaglantilari baglantilar,
                                       Ayarlar* ayarlar, Tema* tema, QObject* ebeveyn)
    : QObject(ebeveyn), kulliyat_(std::move(kulliyat)), bag_(std::move(baglantilar)), ayarlar_(ayarlar), tema_(tema),
      oturum_(bag_.saat, [this] { return bolum_; })
{
    connect(this, &OkuyucuDenetleyici::kitapDegisti, this, &OkuyucuDenetleyici::bolumSayisiDegisti);
    diziciSaati_.setSingleShot(true);
    connect(&diziciSaati_, &QTimer::timeout, this, &OkuyucuDenetleyici::yenidenDiz);
    konumSaati_.setSingleShot(true);
    konumSaati_.setInterval(400);
    connect(&konumSaati_, &QTimer::timeout, this, [this] { konumuYaz(false); });
    // Not noktaları değişince (📓 dizgide yer tutar) yüklü bölümler bir kez yeniden dizilir; art arda değişimler birleşir.
    notDizgiSaati_.setSingleShot(true);
    notDizgiSaati_.setInterval(30);
    connect(&notDizgiSaati_, &QTimer::timeout, this, &OkuyucuDenetleyici::notlarIcinYenidenDiz);
    bosaltmaSaati_.setInterval(int(OkumaOturumu::BOSALTMA_MS));
    connect(&bosaltmaSaati_, &QTimer::timeout, this,
            [this] { okumaDurumunuIzle([this] { oturumYaz(oturum_.bosalt()); }); });
    okunanSaati_.setInterval(1000);
    connect(&okunanSaati_, &QTimer::timeout, this, [this] {
        bolumGorunumunuGuncelle();
        okunanBolumuKontrolEt();
        sayfaSuresiniGuncelle();
    });
    sonCiftSayfa_ = ciftSayfa();
    solmaAcik_ = ayarlar_->solma();
    connect(ayarlar_, &Ayarlar::degisti, this, &OkuyucuDenetleyici::ayarlarDegisti);
    connect(tema_, &Tema::okumaTemasiDegisti, this, &OkuyucuDenetleyici::ayarlarDegisti);   // renk dizgidedir
    connect(tema_, &Tema::kitapYazisiDegisti, this, &OkuyucuDenetleyici::ayarlarDegisti);
}

OkuyucuDenetleyici::~OkuyucuDenetleyici()
{
    kapat();
    if (canliVekil_)
        canliVekil_->canliKaynakBirak(this);
    // Havuzlar uygulamanındır ve yalnız aboutToQuit'te boşalır (exec()'siz süreçte hiç): kendi işlerimiz burada biter.
    // Kuyruktaki iş bayrağı görüp hemen döner (waitForFinished onu bu iş parçacığında da çalıştırabilir); süren dizgi
    // basılı sayfanın sonunda durur. Yarım sonuç kullanılmaz: kapat() nesli artırdı, sonucun devamı (then) eski nesilde
    // hemen döner.
    iptal_->store(true);
    for (QFuture<void>& is : isler_)
        is.waitForFinished();
}

void OkuyucuDenetleyici::isEkle(const QFuture<void>& is)
{
    isler_.removeIf([](const QFuture<void>& f) { return f.isFinished(); });
    isler_.append(is);
}

// ---- Ayarlar ve dizgi ----

QSizeF OkuyucuDenetleyici::etkinKutu() const
{
    return ciftSayfa() ? ciftKutu_ : tekKutu_;
}

bool OkuyucuDenetleyici::ciftSayfa() const
{
    return ayarlar_->ciftSayfa() && ciftKutu_.width() > 0 && ciftKutu_.height() > 0;
}

DizgiAyarlari OkuyucuDenetleyici::dizgiAyarlari() const
{
    DizgiAyarlari a;
    a.yazi = tema_->govdeYazisi();
    a.punto = ayarlar_->punto();
    a.satir = ayarlar_->satir();
    a.ikiYana = ayarlar_->ikiYana();
    a.ciftSayfa = ciftSayfa();
    a.kaydirmali = !a.ciftSayfa;
    a.kutu = etkinKutu();
    if (a.kaydirmali)
        a.kutu.setHeight(0);   // tek sayfada görünüm yüksekliği dizgiye girmez: yalnız kaydırma sınırı değişir
    a.renk = tema_->sayfaRenkleri(risale());
    // Eklenen kitapta resmin en büyük yüksekliği (R11 `sinir`): sayfalı kipte kutu, tek sayfada görünümün %80'i (tam
    // piksel). Külliyatta 0: görünüm yüksekliği onların dizgisine girmez.
    if (kitaplarimKimligi(kimlik_))
        a.resimSiniri = a.kaydirmali ? std::floor(0.8 * tekKutu_.height()) : a.kutu.height();
    a.taranmis = taranmis();   // açılış işi yapıyı kurunca kendisi verir (aktifAyar_ sonra eşitlenir)
    return a;
}

void OkuyucuDenetleyici::kutuAyarla(QSizeF tekSayfaKutusu, QSizeF ciftSayfaKutusu)
{
    const bool gorunumDegisti = tekSayfaKutusu.height() != tekKutu_.height();
    tekKutu_ = tekSayfaKutusu;
    ciftKutu_ = ciftSayfaKutusu;
    ayarlarDegisti();
    if (gorunumDegisti) {
        // Görünüm yüksekliği yalnız kaydırma sınırını değiştirir (yeniden dizgi yok); kaydırma sınıra çekilir.
        if (kaydirmali() && gorunen_)
            kaydirma_ = std::clamp(kaydirma_, 0.0, enCokKaydirma());
        emit kaydirmaDegisti();
    }
}

QSet<QString> OkuyucuDenetleyici::etkinKume() const
{
    // Ayarlar › Bakılan kelimelerin altını çiz kapalıysa küme boş sayılır (değişince yeniden dizilir, konum korunur).
    return ayarlar_->boyama() ? boyaKumesi_ : QSet<QString>();
}

void OkuyucuDenetleyici::boyamaKumesiAyarla(const QSet<QString>& kume)
{
    if (kume == boyaKumesi_)
        return;
    boyaKumesi_ = kume;
    ayarlarDegisti();
}

void OkuyucuDenetleyici::solmaAdimlariAyarla(const QHash<QString, int>& adimlar)
{
    if (adimlar == solmaAdimlari_)
        return;
    solmaAdimlari_ = adimlar;
    solmaOnbellegi_.clear();
    if (solmaAcik_)
        emit solmaDegisti();
}

void OkuyucuDenetleyici::ayarlarDegisti()
{
    if (ayarlar_->solma() != solmaAcik_) {
        solmaAcik_ = ayarlar_->solma();
        emit solmaDegisti();   // yalnız süsler: yeniden dizgi yok
    }
    sayfaSuresiniGuncelle();
    if (ciftSayfa() != sonCiftSayfa_) {
        sonCiftSayfa_ = ciftSayfa();
        emit ciftSayfaDegisti();
        emit sayfaDegisti();   // etiketler ve bölüm sonu çift sayfaya göre
    }
    if (kimlik_.isEmpty())
        return;
    const QSizeF k = etkinKutu();
    if (k.width() <= 0 || k.height() <= 0)
        return;
    if (!yapi_) {
        if (!acilisSurdu_ && hata_.isEmpty())
            acilisiBaslat();   // kutu şimdi geldi
        return;   // açılış sürüyorsa bitince karşılaştırılır
    }
    const DizgiAyarlari yeni = dizgiAyarlari();
    DizgiAyarlari renksiz = aktifAyar_;
    renksiz.renk = yeni.renk;
    if (aktifKume_ != etkinKume() || !ayniAyar(renksiz, yeni))
        diziciSaati_.start(DIZGI_BEKLEMESI_MS);
    else if (aktifAyar_.renk != yeni.renk)
        diziciSaati_.start(0);   // yalnız tema: eski renkli başlık yeni kâğıtta beklemesin
    else
        diziciSaati_.stop();
}

void OkuyucuDenetleyici::yenidenDiz()
{
    if (!yapi_)
        return;
    const DizgiAyarlari a = dizgiAyarlari();
    if (etkinKutu().width() <= 0 || etkinKutu().height() <= 0)
        return;
    if (ayniAyar(aktifAyar_, a) && aktifKume_ == etkinKume())
        return;
    seciliKorunur_ = seciliGorunur();   // eski dizgide
    ++nesil_;
    aktifAyar_ = a;
    aktifKume_ = etkinKume();
    // Plan: yeniden dizgi seçimi (ve seçim çubuğunu) kapatır; çubuk eski dizginin konumunda kalmaz.
    secimTemizle();
    bolumler_.clear();
    yukleniyor_.clear();
    notDiziliyor_.clear();
    sayilar_.fill(-1);
    yenidenSayilacak_.clear();
    sayimSuruyor_ = false;
    // Okurun yeri yalnız hedefi yeniden dizgi kurduysa korunur; bekleyen gidişin (bölüm yüklenirken) yeri kendi hedefidir.
    if (!bekleyen_) {
        bekleyen_ = Hedef{Hedef::Ham, bolum_, capa_};
        yenidenDiziliyor_ = true;
    }
    hedefiUygula();
}

// ---- Açılış ve kapanış ----

void OkuyucuDenetleyici::ac(const QString& kitap)
{
    acHedefle(kitap, std::nullopt);
}

void OkuyucuDenetleyici::ac(const QString& kitap, int bolum, int ham, int isaretUzunlugu)
{
    acHedefle(kitap, Hedef{Hedef::Ham, std::max(0, bolum), std::max(0, ham), std::max(0, isaretUzunlugu)});
}

void OkuyucuDenetleyici::acHedefle(const QString& kitap, std::optional<Hedef> hedef)
{
    kapat();
    kimlik_ = kitap;
    ertelenen_ = hedef;
    if (isaretVekili_) {
        isaretler_ = isaretVekili_->kitapIsaretleri(kitap);
        yerImleri_ = isaretVekili_->kitapYerImleri(kitap);
    }
    isaretleriBol();
    oturumYaz(oturum_.ac(kitap));
    sureyiBildir();
    if (!ustte_)
        oturumYaz(oturum_.duraklat());   // örtülü ekranda açılan kitap (arama sonucu): ekran üste gelince sayar
    if (canliVekil_)
        canliVekil_->canliKaynakAyarla(this, [this] { return canliOkuma(); });
    emit kitapAcildi(kitap);
    bosaltmaSaati_.start();
    okunanSaati_.start();
    acilisSuresi_.start();
    emit kitapDegisti();
    emit sayfaDegisti();
    const QSizeF k = etkinKutu();
    if (k.width() > 0 && k.height() > 0)
        acilisiBaslat();
}

void OkuyucuDenetleyici::acilisiBaslat()
{
    ++nesil_;
    acilisSurdu_ = 1;
    aktifAyar_ = dizgiAyarlari();
    aktifKume_ = etkinKume();
    const quint64 nesil = nesil_;
    const KitapDurumu durum = bag_.durum ? bag_.durum(kimlik_) : KitapDurumu{};
    // Kayıtlı konum taban olur: okur sayfa değiştirmeden kapatırsa ya da pencere pasifleşirse aynen yinelenir.
    tabanKonum_ = durum.konumJson;
    tabanIlerleme_ = std::isfinite(durum.ilerleme) ? durum.ilerleme : 0.0;
    const auto kulliyat = kulliyat_;
    const QString kimlik = kimlik_;
    const DizgiAyarlari a = aktifAyar_;
    const SayfaRenkleri risaleRengi = tema_->sayfaRenkleri(true);   // kitabın biçimi ancak işte belli olur
    const QSet<QString> kume = aktifKume_;
    // Açılış konumu verildiyse (arama sonucu) kayıtlı konumun bölümü yerine o bölüm dizilir.
    const int hedefBolum = ertelenen_ ? ertelenen_->bolum : -1;
    const QHash<int, QList<Isaret>> girdiler = bolumIsaretleri_;
    QHash<int, QList<Isaret>> notGirdileri = bolumIsaretleri_;
    for (auto it = bolumNotlari_.cbegin(); it != bolumNotlari_.cend(); ++it)
        notGirdileri[it.key()] += it.value();
    QHash<int, QList<std::pair<QString, int>>> taslaklar;
    for (auto t = notTaslaklari_.cbegin(); t != notTaslaklari_.cend(); ++t)
        taslaklar[t->bolum].append({t.key(), t->ofset});
    const Iptal iptal = iptal_;
    auto is = QtConcurrent::run(havuz(Havuz::OnPlan), [kulliyat, kimlik, durum, a, risaleRengi, kume, hedefBolum, girdiler,
                                                       notGirdileri, taslaklar, iptal] {
        const SurenIs suren;
        AcilisSonucu s;
        if (iptalMi(iptal))
            return s;
        try {
            const std::optional<KitapBilgisi> kitap = kulliyat->kitap(kimlik);
            if (!kitap)
                throw KulliyatHatasi(kitaplarimKimligi(kimlik) ? KitapMetinleri::HENUZ_HAZIR_DEGIL
                                                               : QStringLiteral("Kitap bulunamadı: %1").arg(kimlik));
            auto yapi = yapiKur(*kulliyat, *kitap);
            const int n = int(yapi->bolumler.size());
            const konum::Baslangic bas = konum::geriYukle(durum.konumJson, durum.ilerleme, n);
            const int b = std::clamp(hedefBolum >= 0 ? hedefBolum : bas.bolum, 0, n - 1);
            DizgiAyarlari ayar = a;
            if (kitap->bicim == Bicim::Risale)
                ayar.renk = risaleRengi;
            ayar.taranmis = yapi->pdf.taranmis;
            s.bolum = bolumuDiz(*kulliyat, *kitap, b, ayar, kume, iptal, notGirdileri.value(b), taslaklar.value(b));
            if (!s.bolum)
                return s;
            s.ham = hedefBolum >= 0 ? 0 : konum::coz(s.bolum->bolum->metin, bas.konumJson).value_or(0);
            s.capaGirdisi = girdiler.value(b);
            if (!s.capaGirdisi.isEmpty()) {
                s.cozulmus = capala(s.bolum->bolum->metin, s.capaGirdisi);
                s.capalandi = true;
            }
            s.yapi = std::move(yapi);
        } catch (const std::exception& h) {
            HataKaydi::yaz(HataKodu::Okuyucu, h);
            s.hata = QString::fromStdString(h.what());
        }
        return s;
    });
    isEkle(QFuture<void>(is));
    is.then(this, [this, nesil, risaleRengi](const AcilisSonucu& s) {
        if (nesil != nesil_ || kapaniyor)
            return;
        acilisSurdu_ = 0;
        if (!s.hata.isEmpty()) {
            hata_ = s.hata;
            qCWarning(lcOkuyucu).noquote() << "Kitap açılamadı:" << s.hata;
            emit kitapDegisti();
            return;
        }
        yapi_ = s.yapi;
        if (risale())
            aktifAyar_.renk = risaleRengi;   // açılış bununla dizildi: yeniden dizgi gerekmez
        aktifAyar_.taranmis = taranmis();
        sayilar_ = QList<int>(yapiOf(yapi_).bolumler.size(), -1);
        bolumler_.insert(s.bolum->sira, s.bolum);
        sayilar_[s.bolum->sira] = int(s.bolum->sayfalar.size());
        capalamaSayisi_ += s.capalandi ? 1 : 0;
        if (s.capalandi && s.capaGirdisi == bolumIsaretleri_.value(s.bolum->sira))
            capaKoy(s.bolum->sira, std::make_shared<const Capa>(Capa{s.capaGirdisi, s.cozulmus}));
        else if (!capaGuncel(s.bolum->sira))
            capalaBaslat(s.bolum->sira);
        emit kitapDegisti();
        emit yerImiDegisti();   // yer imi listesinin bölüm başlıkları
        if (ertelenen_) {
            // Verilen konum (arama sonucu): okurun gitmesi sayılır; kayıtlı konum taban olarak kalır.
            const Hedef h = *ertelenen_;
            ertelenen_.reset();
            git(h);
        } else {
            git(Hedef{Hedef::Ham, s.bolum->sira, s.ham}, true);   // bölüm hazırdı: iniş yapıldı
        }
        // Günlüğe kitabın kimliği yazılmaz (eklenen kitapta dosya özetinin öneki; A3 genel denetim M7).
        qCInfo(lcOkuyucu).noquote() << QStringLiteral("Kitap açıldı: %1 ms (bölüm %2, %3 ekran sayfası)")
                                           .arg(acilisSuresi_.elapsed()).arg(s.bolum->sira)
                                           .arg(s.bolum->sayfalar.size());
        ayarlarDegisti();   // açılış sürerken ayar değiştiyse yeniden dizilir
        if (buyumeBekliyor_) {   // açılış eski paketi okumuş olabilir
            buyumeBekliyor_ = false;
            paketBuyudu(kimlik_);
        }
    });
}

void OkuyucuDenetleyici::kapat()
{
    if (kimlik_.isEmpty())
        return;
    konumSaati_.stop();
    konumuYaz(ustte_);   // örtülü ekranın konumu örtülürken yazıldı; son okuma tarihi kapanışla ilerlemez
    okunanBolumuKontrolEt();
    izleyici_.birak();
    sayfaSuresiniGuncelle();
    okunanSayfalariYaz(sayac_.birak(tekduzeSaat()));
    sayacBolumu_.reset();
    okunanSaati_.stop();
    oturumYaz(oturum_.kapat());
    bosaltmaSaati_.stop();
    const QString k = kimlik_;
    tumunuBirak();
    if (bag_.sure)
        bag_.sure->kitapKapandi(this);
    emit kitapDegisti();
    emit sayfaDegisti();
    emit icindekilerDegisti();
    emit secimDegisti();
    emit yerImiDegisti();
    emit kitapKapandi(k);
}

void OkuyucuDenetleyici::tumunuBirak()
{
    ++nesil_;
    kimlik_.clear();
    hata_.clear();
    yapi_.reset();
    bolumler_.clear();
    yukleniyor_.clear();
    notDiziliyor_.clear();
    acilisSurdu_ = 0;
    sayilar_.clear();
    yenidenSayilacak_.clear();
    sayimSuruyor_ = false;
    bekleyen_.reset();
    ertelenen_.reset();
    gorunen_.reset();
    bolum_ = -1;
    alt_ = 0;
    capa_ = 0;
    isaret_ = {};
    secili_ = {};
    secim_ = {};
    yerImi_.clear();
    bolumIsaretleri_.clear();
    bolumNotlari_.clear();
    notTaslaklari_.clear();
    capalar_.clear();
    capalaniyor_.clear();
    ++capaNesli_;
    vurguOnbellegi_.clear();
    solmaOnbellegi_.clear();
    sira_ = sayfaSayisi_ = 0;
    simdikiIcindekiler_ = -1;
    icindekilerOnbellegi_.clear();
    diziciSaati_.stop();
    yenidenDiziliyor_ = false;
    seciliKorunur_ = false;
    acilisInisi_ = false;
    konumDegisti_ = false;
    momentumEngeli_ = false;
    kaydirma_ = 0;
    yumusak_ = false;
    ustSatir_ = -1;
    ustCapa_ = 0;
    tabanKonum_.clear();
    tabanIlerleme_ = 0;
    bolumSurumu_.clear();
    buyumeBekliyor_ = false;
    bekleyenDuraklatti_ = false;
    gorunenBayat_ = false;
}

int OkuyucuDenetleyici::surenIsSayisi()
{
    return surenIsler.load(std::memory_order_relaxed);
}

bool OkuyucuDenetleyici::bosta(bool sayimDahil) const
{
    if (kimlik_.isEmpty() || !hata_.isEmpty())
        return true;
    const bool sayim = !sayimDahil || (!sayimSuruyor_ && sayimBitti() && yenidenSayilacak_.isEmpty());
    return yapi_ && !acilisSurdu_ && yukleniyor_.isEmpty() && notDiziliyor_.isEmpty() && !diziciSaati_.isActive()
           && !notDizgiSaati_.isActive()
           && !bekleyen_ && sayim && capalaniyor_.isEmpty();
}

// ---- Bölüm yükleme ve sayım ----

void OkuyucuDenetleyici::bolumYukle(int bolum)
{
    if (!yapi_ || bolum < 0 || bolum >= bolumSayisi() || bolumler_.contains(bolum) || yukleniyor_.contains(bolum))
        return;
    yukleniyor_.insert(bolum);
    const quint64 nesil = nesil_;
    const auto kulliyat = kulliyat_;
    const KitapBilgisi kitap = yapi_->kitap;
    const DizgiAyarlari a = aktifAyar_;
    const QSet<QString> kume = aktifKume_;
    // Çapa bu girdiyle zaten varsa (yeniden dizgi: metin aynı) yeniden çapalanmaz.
    const QList<Isaret> girdi = capaGuncel(bolum) ? QList<Isaret>() : bolumIsaretleri_.value(bolum);
    const QList<Isaret> notGirdisi = notGirdisiOf(bolum);
    QList<std::pair<QString, int>> taslaklar;
    for (auto t = notTaslaklari_.cbegin(); t != notTaslaklari_.cend(); ++t)
        if (t->bolum == bolum)
            taslaklar.append({t.key(), t->ofset});
    const Iptal iptal = iptal_;
    const int surum = bolumSurumu_.value(bolum);
    auto is = QtConcurrent::run(havuz(Havuz::OnPlan), [kulliyat, kitap, bolum, a, kume, girdi, notGirdisi, taslaklar, iptal] {
        const SurenIs suren;
        BolumSonucu s;
        if (iptalMi(iptal))
            return s;
        try {
            s.bolum = bolumuDiz(*kulliyat, kitap, bolum, a, kume, iptal, notGirdisi, taslaklar);
            if (s.bolum && !girdi.isEmpty()) {
                s.capaGirdisi = girdi;
                s.cozulmus = capala(s.bolum->bolum->metin, girdi);
                s.capalandi = true;
            }
        } catch (const std::exception& h) {
            HataKaydi::yaz(HataKodu::Okuyucu, h);
            s.bolum.reset();
            s.hata = QString::fromStdString(h.what());
        }
        return s;
    });
    isEkle(QFuture<void>(is));
    is.then(this, [this, nesil, bolum, surum](const BolumSonucu& s) {
        if (nesil != nesil_ || kapaniyor)
            return;
        yukleniyor_.remove(bolum);
        if (surum != bolumSurumu_.value(bolum)) {   // paket büyüdü: eski paketin dizgisi (bekleyen bölüm) atılır
            if (std::abs(bolum - bolum_) <= 1 || (bekleyen_ && bekleyen_->bolum == bolum))
                bolumYukle(bolum);
            return;
        }
        if (!s.bolum) {
            qCWarning(lcOkuyucu).noquote() << "Bölüm okunamadı:" << s.hata;
            if (bekleyen_ && bekleyen_->bolum == bolum) {
                bekleyen_.reset();
                yenidenDiziliyor_ = false;
                hata_ = s.hata;
                emit kitapDegisti();
            }
            return;
        }
        bolumler_.insert(bolum, s.bolum);
        capalamaSayisi_ += s.capalandi ? 1 : 0;
        if (s.capalandi && s.capaGirdisi == bolumIsaretleri_.value(bolum))
            capaKoy(bolum, std::make_shared<const Capa>(Capa{s.capaGirdisi, s.cozulmus}));
        else if (!capaGuncel(bolum))
            capalaBaslat(bolum);
        if (sayilar_.value(bolum, -1) != s.bolum->sayfalar.size()) {
            sayilar_[bolum] = int(s.bolum->sayfalar.size());
            sayilariGuncelle();
        }
        hedefiUygula();
        sayimiSurdur();
    });
}

void OkuyucuDenetleyici::sayimiSurdur()
{
    if (!yapi_ || sayimSuruyor_ || !gorunen_ || bekleyen_)
        return;
    int i = int(sayilar_.indexOf(-1));
    bool yeniden = false;   // sayılmıştı, yüklü değilken 📓'leri değişti (P41c)
    while (i < 0 && !yenidenSayilacak_.isEmpty()) {
        const int b = *yenidenSayilacak_.cbegin();
        yenidenSayilacak_.erase(yenidenSayilacak_.cbegin());
        if (b < sayilar_.size() && !bolumler_.contains(b) && !yukleniyor_.contains(b)) {
            i = b;
            yeniden = true;
        }
    }
    if (i < 0)
        return;
    sayimSuruyor_ = true;
    const quint64 nesil = nesil_;
    const auto kulliyat = kulliyat_;
    const KitapBilgisi kitap = yapi_->kitap;
    const DizgiAyarlari a = aktifAyar_;
    const Iptal iptal = iptal_;
    // 📓 dizgide yer tutar (P41c): sayım da bölümün not noktalarıyla dizer (bölüm işiyle aynı girdi), bölüm yüklenince
    // sayı kıpırdamaz.
    const QList<Isaret> girdi = notGirdisiOf(i);
    QList<std::pair<QString, int>> taslaklar;
    for (auto t = notTaslaklari_.cbegin(); t != notTaslaklari_.cend(); ++t)
        if (t->bolum == i)
            taslaklar.append({t.key(), t->ofset});
    const int surum = bolumSurumu_.value(i);
    auto is = QtConcurrent::run(havuz(Havuz::Sayim), [kulliyat, kitap, i, a, iptal, girdi, taslaklar] {
        const SurenIs suren;
        if (iptalMi(iptal))
            return 1;
        try {
            const Bolum bolum = kulliyat->bolum(kitap, i);
            return int(Dizgici(kitabaGore(*kulliyat, kitap, a))
                           .diz(bolum, kitap.bicim, [&iptal] { return iptalMi(iptal); },
                                notNoktalariniBul(bolum, girdi, taslaklar))
                           .size());
        } catch (const std::exception& h) {
            qCWarning(lcOkuyucu).noquote() << "Bölüm sayılamadı:" << h.what();
            return 1;
        }
    });
    isEkle(QFuture<void>(is));
    is.then(this, [this, nesil, i, yeniden, surum](int n) {
        if (nesil != nesil_ || kapaniyor)
            return;
        sayimSuruyor_ = false;
        // Paket büyüdüyse (bölüm sürümü değişti) eski paketin sayısı atılır.
        if ((sayilar_.value(i, 0) < 0 || (yeniden && !bolumler_.contains(i) && sayilar_.value(i) != n))
            && surum == bolumSurumu_.value(i)) {
            sayilar_[i] = n;
            sayilariGuncelle();
        }
        sayimiSurdur();
    });
}

int OkuyucuDenetleyici::bolumSayfaSayisi(int b) const
{
    if (b < 0 || b >= sayilar_.size())
        return 0;
    if (sayilar_[b] >= 0)
        return sayilar_[b];
    // Tahmin: bilinen bölümlerin basılı sayfa başına ekran sayfası oranıyla.
    const auto basili = [this](int i) { return std::max(1, int(yapiOf(yapi_).bolumler[i].sayfaNolari.size())); };
    qint64 ekran = 0, kagit = 0;
    for (int i = 0; i < sayilar_.size(); ++i)
        if (sayilar_[i] >= 0) {
            ekran += sayilar_[i];
            kagit += basili(i);
        }
    const double oran = kagit > 0 ? double(ekran) / double(kagit) : 2.0;
    return std::max(1, int(std::lround(oran * basili(b))));
}

void OkuyucuDenetleyici::sayilariGuncelle()
{
    if (!gorunen_)
        return;
    int once = 0, toplam = 0;
    for (int b = 0; b < sayilar_.size(); ++b) {
        const int n = bolumSayfaSayisi(b);
        if (b < bolum_)
            once += n;
        toplam += n;
    }
    const int sira = once + alt_;
    if (sira != sira_ || toplam != sayfaSayisi_) {
        sira_ = sira;
        sayfaSayisi_ = toplam;
        emit sayfaDegisti();
    }
}

bool OkuyucuDenetleyici::sayimBitti() const
{
    return !sayilar_.isEmpty() && !sayilar_.contains(-1);
}

// ---- Gezinme ----

void OkuyucuDenetleyici::git(const Hedef& h, bool acilisHedefi)
{
    if (!yapi_)
        return;
    Hedef hedef = h;
    hedef.bolum = std::clamp(hedef.bolum, 0, bolumSayisi() - 1);
    isaret_ = hedef.isaretUzunlugu > 0 ? BolumAraligi{hedef.bolum, hedef.deger, hedef.deger + hedef.isaretUzunlugu}
                                       : BolumAraligi{};
    bekleyen_ = hedef;
    yenidenDiziliyor_ = false;
    acilisInisi_ = acilisHedefi;
    hedefiUygula();
}

void OkuyucuDenetleyici::hedefiUygula()
{
    if (!bekleyen_)
        return;
    Hedef h = *bekleyen_;
    const OkunanBolumP v = bolumler_.value(h.bolum);
    if (!v) {
        bolumYukle(h.bolum);
        return;
    }
    if (h.tur == Hedef::Konum) {
        // Yer iminin konumu (karakter ofseti yoksa): yüklü bölüm metninde çözülür (bellek; külliyat okunmaz).
        h = Hedef{Hedef::Ham, h.bolum, konum::coz(v->bolum->metin, hedefKonumu_).value_or(0), 0};
    } else if (h.tur == Hedef::Blok) {
        // İç bağlantının hedef bloğu (resim ve sayfa işaretinde `yer`, tabloda ilk hücre); yoksa bölümün başı.
        std::optional<int> ofset;
        for (const Sayfa& sayfa : v->bolum->sayfalar) {
            for (const Blok& b : sayfa.bloklar)
                if (b.kimlik == hedefBlok_) {
                    ofset = b.bas();
                    break;
                }
            if (ofset)
                break;
        }
        h = ofset ? Hedef{Hedef::Ham, h.bolum, *ofset, 0} : Hedef{Hedef::Bas, h.bolum};
    }
    const int n = int(v->sayfalar.size());
    int alt = 0;
    switch (h.tur) {
    case Hedef::Bas:
        alt = 0;
        break;
    case Hedef::Son:
        alt = n - 1;
        break;
    case Hedef::Ham:
    case Hedef::Konum:
    case Hedef::Blok:
        alt = std::max(0, sayfaBul(v->sayfalar, h.deger));
        break;
    case Hedef::Basili: {
        alt = n - 1;
        for (int i = 0; i < n; ++i)
            if (v->sayfalar[i].basiliSira >= h.deger) {
                alt = i;
                break;
            }
        break;
    }
    }
    if (ciftSayfa())
        alt &= ~1;
    bekleyen_.reset();
    // Yeniden dizgi ve açılış inişi okurun çevirmesi değildir: konum yazılmaz (açılışta kayıtlı konum zaten odur;
    // sayfa başını yazmak telefonun sayfa ortasındaki konumunu geri çekerdi).
    const bool kullanici = !yenidenDiziliyor_ && !acilisInisi_;
    // Tek sayfada en üste gelecek ofset: yeniden dizgide korunan üst satır (ustCapa_), konuma gidişte istenen ofset.
    // Arama isabeti (işaretli) en üst kenara yapışmaz: telefondaki gibi üstünde pay kalır (en çok 160 px, görünümün
    // üçte biri).
    std::optional<int> ust;
    qreal pay = 0;
    if (h.tur == Hedef::Ham) {
        ust = yenidenDiziliyor_ ? ustCapa_ : h.deger;
        if (!yenidenDiziliyor_ && h.isaretUzunlugu > 0)
            pay = std::min<qreal>(160, tekKutu_.height() / 3);
    }
    const qreal eskiKaydirma = yenidenDiziliyor_ ? kaydirma_ : 0;
    seciliKorunur_ = seciliKorunur_ && yenidenDiziliyor_;
    yenidenDiziliyor_ = false;
    acilisInisi_ = false;
    indir(h.bolum, alt, h.tur == Hedef::Ham ? std::optional<int>(h.deger) : std::nullopt, kullanici, ust, pay, eskiKaydirma);
}

void OkuyucuDenetleyici::indir(int bolum, int alt, std::optional<int> capa, bool kullanici, std::optional<int> ust,
                               qreal pay, qreal eskiKaydirma)
{
    const OkunanBolumP v = bolum == bolum_ && gorunen_ && !bolumler_.contains(bolum) ? gorunen_ : bolumler_.value(bolum);
    if (!v)
        return;
    gorunenBayat_ = false;   // gösterilen görünüm bu bölümün güncel dizgisi oluyor
    const bool bekleyen = yapiBekliyor(bolum);
    if (bekleyen && konumSaati_.isActive()) {   // bekleyen bölümde konum yazılmaz: önceki sayfanınki şimdi yazılır
        konumSaati_.stop();
        konumuYaz(false);
    }
    gorunen_ = v;
    bolum_ = bolum;
    // Her inişte (K1): yalnız henüz bilinmeyen başlangıç ve son etkinlik bölümünü doldurur. Hedefli açılışın inişi
    // `kullanici` gelir; koşul konsaydı başlangıç sonraki çevirmenin bölümü olurdu.
    oturum_.bolumBilindi();
    alt_ = std::clamp(alt, 0, int(v->sayfalar.size()) - 1);
    capa_ = capa.value_or(v->sayfalar[alt_].hamBas);
    // Tek sayfa: yeni sayfa en üstte açılır (önceki sayfaya dönüş de, telefondaki gibi); konuma gidişte o satır en üstte.
    yumusak_ = false;
    if (kaydirmali()) {
        const EkranSayfasi& s = v->sayfalar[alt_];
        qreal y = ust ? s.hamUstu(*ust) - pay : 0;
        // İlk satıra gidiş bölüm başlığını da gösterir (hamUstu 0); ama yeniden dizgide okur başlığı geçmişse başa dönülmez.
        if (y <= 0 && !s.satirYerleri.isEmpty())
            y = std::min(eskiKaydirma, s.satirYerleri.first().ust);
        kaydirma_ = std::clamp(y, 0.0, enCokKaydirma());
        if (seciliKorunur_)
            kaydirma_ = seciliyeKaydir(kaydirma_);
        ustSatir_ = s.ustSatirHami(kaydirma_);
        ustCapa_ = ust && pay == 0 ? *ust : ustSatir_;
    } else {
        kaydirma_ = 0;
        ustSatir_ = ustCapa_ = capa_;
    }
    seciliKorunur_ = false;
    // Bellekte gösterilen bölüm ve komşuları kalır (SayfaOgesi'lerin tuttuğu veri kendi işaretçileriyle yaşar).
    for (auto it = bolumler_.begin(); it != bolumler_.end();) {
        if (std::abs(it.key() - bolum_) > 1)
            it = bolumler_.erase(it);
        else
            ++it;
    }
    bolumYukle(bolum_ - 1);
    bolumYukle(bolum_ + 1);
    sira_ = -1;   // sayilariGuncelle her durumda yayar (sayfa değişti)
    sayilariGuncelle();
    icindekilerDurumunuGuncelle();
    if (bekleyen) {
        // Bekleyen bölüm (Görev 14): okuma süresi ve konum yazılmaz.
        okumaDurumunuIzle([this] { oturumYaz(oturum_.duraklat()); });
        bekleyenDuraklatti_ = true;
    } else if (kullanici) {
        okumaDurumunuIzle([this] {
            if (ustte_)
                oturum_.devam();   // pencere pasifken (ör. odaksız pencerede tekerlek) çevirme oturumu sürdürür
            oturumYaz(oturum_.etkinlik());
        });
        bekleyenDuraklatti_ = false;
        konumDegisti_ = true;
        konumSaati_.start();
    } else if (bekleyenDuraklatti_) {
        // Bekleyen bölümün metni geldi (büyüme): pencere etkin ve ekran üstteyse okuma sürer.
        bekleyenDuraklatti_ = false;
        if (pencereEtkin_ && ustte_)
            okumaDurumunuIzle([this] { oturum_.devam(); });
    }
    // Önbellekte yalnız bellekteki bölümlerin sayfaları kalır.
    for (auto it = vurguOnbellegi_.begin(); it != vurguOnbellegi_.end();) {
        if (it.value().bolum != bolumler_.value(it.key().first) && it.value().bolum != gorunen_)
            it = vurguOnbellegi_.erase(it);
        else
            ++it;
    }
    solmaOnbellegi_.removeIf([this](const auto& o) {
        return o.value().first != bolumler_.value(o.key().first) && o.value().first != gorunen_;
    });
    sayfaSuresiniGuncelle();
    if (kullanici)
        secimTemizle();   // okur sayfa değiştirdi (seçim çubuğu kapanır)
    yerIminiGuncelle(false);
    sayimiSurdur();
    bolumGorunumunuGuncelle();   // yeni sayfa görünür oldu (sayfa değiştiyse süre sıfırlanır)
    if (kullanici && bag_.sure)
        bag_.sure->sayfayaDonuldu();
    sureyiBildir();
    emit kaydirmaDegisti();
}

void OkuyucuDenetleyici::sonraki()
{
    if (!gorunen_ || bekleyen_)
        return;
    isaret_ = {};
    const int n = int(gorunen_->sayfalar.size());
    if (alt_ + adim() < n)
        indir(bolum_, alt_ + adim(), std::nullopt, true);
    else if (bolum_ + 1 < bolumSayisi())
        git(Hedef{Hedef::Bas, bolum_ + 1});
}

void OkuyucuDenetleyici::onceki()
{
    if (!gorunen_ || bekleyen_)
        return;
    isaret_ = {};
    if (alt_ - adim() >= 0)
        indir(bolum_, alt_ - adim(), std::nullopt, true);
    else if (alt_ > 0)
        indir(bolum_, 0, std::nullopt, true);
    else if (bolum_ > 0)
        git(Hedef{Hedef::Son, bolum_ - 1});
}

void OkuyucuDenetleyici::ilk()
{
    git(Hedef{Hedef::Bas, 0});
}

void OkuyucuDenetleyici::son()
{
    git(Hedef{Hedef::Son, bolumSayisi() - 1});
}

void OkuyucuDenetleyici::bolumBasinaGit()
{
    if (bolum_ >= 0)
        git(Hedef{Hedef::Bas, bolum_});
}

void OkuyucuDenetleyici::basiliSayfayaGit(int no)
{
    if (!yapi_)
        return;
    if (const auto b = enYakinBasili(yapiOf(yapi_).basililar, no))
        git(Hedef{Hedef::Basili, b->bolum, b->sira});
}

void OkuyucuDenetleyici::icindekilerdenGit(int satir)
{
    if (!yapi_ || satir < 0 || satir >= yapi_->icindekiler.size())
        return;
    const IcindekilerSatiri& s = yapi_->icindekiler[satir];
    if (s.bolum < 0)
        return;
    git(s.basiliSira >= 0 ? Hedef{Hedef::Basili, s.bolum, s.basiliSira} : Hedef{Hedef::Bas, s.bolum});
}

void OkuyucuDenetleyici::konumaGit(int bolum, int ham, int isaretUzunlugu)
{
    if (!yapi_ && !kimlik_.isEmpty() && hata_.isEmpty()) {   // açılış sürüyor
        ertelenen_ = Hedef{Hedef::Ham, std::max(0, bolum), std::max(0, ham), std::max(0, isaretUzunlugu)};
        return;
    }
    git(Hedef{Hedef::Ham, bolum, std::max(0, ham), std::max(0, isaretUzunlugu)});
}

bool OkuyucuDenetleyici::icBaglantiyaGit(const QString& hedef)
{
    const auto ic = cizim::icBaglanti(hedef);
    if (!ic || !yapi_ || ic->first < 0 || ic->first >= bolumSayisi())
        return false;
    hedefBlok_ = ic->second;
    git(Hedef{Hedef::Blok, ic->first});
    return true;
}

void OkuyucuDenetleyici::tekerlek(QPointF aci, QPointF piksel, int faz)
{
    const qint64 t = bag_.saat();
    if (kaydirmali()) {
        // Tek sayfa (Task 8b): dikey hareket sayfanın içinde kaydırır, sayfa çevirmez (sonda yalnız sonaDayandi);
        // yatay hareket (baskın eksen yatay) basılı sayfa çevirir. Eylemsizlik koruması çift sayfadaki gibi: hareket
        // çevirdiyse eylemsizliği (iki eksende) sonraki ScrollBegin'e dek, evresiz aygıtta çevirmeden sonraki 250 ms
        // yatay olaylar yok sayılır. Fare tekerleği çentiği üç satır kaydırır (yumuşak).
        if (faz == Qt::ScrollBegin) {
            momentumEngeli_ = false;
            biriken_ = {};
            birikenAci_ = {};
        }
        if (faz == Qt::ScrollMomentum && momentumEngeli_)
            return;
        const auto dikey = [this](qreal dy, bool yumusak) {
            if (dy > 0 && sonda())
                emit sonaDayandi();
            kaydir(kaydirma_ + dy, yumusak, true);
        };
        if (!piksel.isNull()) {
            if (std::abs(piksel.x()) <= std::abs(piksel.y())) {
                biriken_ = {};
                dikey(-piksel.y(), false);
                return;
            }
            if (faz != Qt::ScrollMomentum && t - sonCevirme_ < 250) {
                biriken_ = {};
                return;
            }
            biriken_.rx() += piksel.x();
            if (std::abs(biriken_.x()) >= 80) {
                const qreal d = biriken_.x();
                biriken_ = {};
                sonCevirme_ = t;
                momentumEngeli_ = true;
                d < 0 ? sonraki() : onceki();
            }
            return;
        }
        if (aci.isNull())
            return;
        if (std::abs(aci.x()) <= std::abs(aci.y())) {
            birikenAci_ = {};
            dikey(-aci.y() / 120.0 * 3 * satirYuksekligi(), true);
            return;
        }
        if ((aci.x() < 0) != (birikenAci_.x() < 0))
            birikenAci_ = {};
        birikenAci_.rx() += aci.x();
        if (std::abs(birikenAci_.x()) >= 120) {
            const qreal d = birikenAci_.x();
            birikenAci_ = {};
            d < 0 ? sonraki() : onceki();
        }
        return;
    }
    const auto baskin = [](QPointF p) { return std::abs(p.y()) >= std::abs(p.x()) ? p.y() : p.x(); };
    // macOS: yeni hareket ScrollBegin ile başlar; parmak kalkınca 0.5–1.5 sn ScrollMomentum gelir. Bu hareket
    // sayfa çevirdiyse eylemsizliği sonraki ScrollBegin'e dek yok sayılır. Evresiz aygıtlarda (X11/Wayland
    // tekerlek ve izleme dörtgeni) çevirmeden sonraki 250 ms yok sayılır.
    if (faz == Qt::ScrollBegin) {
        momentumEngeli_ = false;
        biriken_ = {};
    }
    if (faz == Qt::ScrollMomentum && momentumEngeli_)
        return;
    if (!piksel.isNull()) {
        if (faz != Qt::ScrollMomentum && t - sonCevirme_ < 250) {   // çevirmeden sonraki eylemsizlik
            biriken_ = {};
            return;
        }
        biriken_ += piksel;
        const qreal d = baskin(biriken_);
        if (std::abs(d) >= 80) {
            biriken_ = {};
            sonCevirme_ = t;
            momentumEngeli_ = true;
            d < 0 ? sonraki() : onceki();
        }
        return;
    }
    if (aci.isNull())
        return;
    // Yön değişince yarım kalan birikim atılır.
    if ((baskin(aci) < 0) != (baskin(birikenAci_) < 0))
        birikenAci_ = {};
    birikenAci_ += aci;
    const qreal d = baskin(birikenAci_);
    if (std::abs(d) >= 120) {
        birikenAci_ = {};
        d < 0 ? sonraki() : onceki();
    }
}

QString OkuyucuDenetleyici::katliAnahtar(const QString& metin) const
{
    return kelam::katliAnahtar(metin);
}

// ---- Oturum ve konum ----

void OkuyucuDenetleyici::seciliAyarla(int bolum, int bas, int son)
{
    const BolumAraligi yeni = bolum >= 0 && son > bas ? BolumAraligi{bolum, bas, son} : BolumAraligi{};
    if (yeni.bolum == secili_.bolum && yeni.bas == secili_.bas && yeni.son == secili_.son)
        return;
    secili_ = yeni;
    emit seciliDegisti();
}

void OkuyucuDenetleyici::seciliTemizle()
{
    seciliAyarla(-1, 0, 0);
}

QString OkuyucuDenetleyici::konumJsonu(int bolum, int ham) const
{
    OkunanBolumP v = bolumler_.value(bolum);
    if (!v && gorunen_ && bolum_ == bolum)
        v = gorunen_;
    if (!v)
        return {};
    const Bolum& b = *v->bolum;
    return konum::olustur(b, ham, konum::sayfaSirasi(b, ham), int(b.sayfalar.size()));
}

QString OkuyucuDenetleyici::koleksiyon() const
{
    return yapi_ ? yapi_->kitap.koleksiyon : QString();
}

void OkuyucuDenetleyici::etkinlik()
{
    if (!kimlik_.isEmpty() && !bekliyor())
        okumaDurumunuIzle([this] { oturumYaz(oturum_.etkinlik()); });
}

void OkuyucuDenetleyici::uygulamaEtkin(bool etkin)
{
    pencereEtkin_ = etkin;
    if (kimlik_.isEmpty())
        return;
    if (ustte_)   // örtülü ekran örtülürken yazıldı ve durdu; dönüş yalnız üstteki ekranı sürdürür
        okumayiSurdur(etkin);
    if (!etkin)
        emit okumaPasiflesti(kimlik_);
}

void OkuyucuDenetleyici::ustteAyarla(bool ustte)
{
    if (ustte_ == ustte)
        return;
    ustte_ = ustte;
    sureyiBildir();
    if (kimlik_.isEmpty())
        return;
    // Üstte açılıp kapanan kitap canlı okumanın kaynağını almıştı: yeniden bu okuyucu.
    if (ustte && canliVekil_)
        canliVekil_->canliKaynakAyarla(this, [this] { return canliOkuma(); });
    if (!ustte || pencereEtkin_)
        okumayiSurdur(ustte);
}

void OkuyucuDenetleyici::sayfaOrtuluAyarla(bool ortulu)
{
    if (ortulu_ == ortulu)
        return;
    sayfaSuresiniGuncelle();   // örtülene dek geçen süre
    ortulu_ = ortulu;
    sayfaSuresiniGuncelle();
}

void OkuyucuDenetleyici::okumayiSurdur(bool sursun)
{
    if (!sursun) {
        okunanBolumuKontrolEt();
        izleyici_.birak();
    } else {
        bolumGorunumunuGuncelle();
    }
    okumaDurumunuIzle([this, sursun] {
        if (sursun) {
            if (!bekliyor())
                oturum_.devam();
        } else {
            // Android saveAndPause: pasifleşince konum (değişmediyse kayıtlı olan) ve son okuma yazılır.
            konumSaati_.stop();
            konumuYaz(true);
            oturumYaz(oturum_.duraklat());
        }
    });
    sayfaSuresiniGuncelle();
}

void OkuyucuDenetleyici::okumaDurumunuIzle(const std::function<void()>& is)
{
    // okuyor() saate bakar: 10 dakikadır etkinliksiz okuma, hiçbir çağrı fark etmeden önce de okunmuyor sayılır;
    // etkinlikle dönüş böylece bir değişimdir.
    const bool once = oturum_.okuyor();
    is();
    if (oturum_.okuyor() != once)
        emit okumaDurumuDegisti();
}

std::optional<CanliOkuma> OkuyucuDenetleyici::canliOkuma() const
{
    if (kimlik_.isEmpty() || !oturum_.okuyor())
        return std::nullopt;
    QString baslik = kitapBasligi();
    if (baslik.isEmpty() && kulliyat_) {
        // Kitap yapısı henüz yüklenmedi (açılışın ilk anı): başlık külliyattan.
        try {
            if (const std::optional<KitapBilgisi> k = kulliyat_->kitap(kimlik_))
                baslik = k->baslik;
        } catch (const std::exception& h) {
            qCDebug(lcOkuyucu) << "Canlı okuma için kitap adı okunamadı:" << h.what();
        }
    }
    return CanliOkuma{kimlik_, baslik, oturum_.acilis(), oturum_.etkinSure()};
}

void OkuyucuDenetleyici::bolumGorunumunuGuncelle()
{
    // Boşta (oturum_: son etkinlikten BOSTA_MS geçti) görünüm okuma sayılmaz: başında kimse olmayan pencere bölümü
    // okunmuş yapmaz.
    if (kimlik_.isEmpty() || !gorunen_ || !kaydetme_ || !pencereEtkin_ || !bag_.bolumOkundu || !oturum_.okuyor()
        || bekliyor()) {
        izleyici_.birak();
        return;
    }
    izleyici_.gorundu(kimlik_, bolum_, alt_, bag_.saat());
}

void OkuyucuDenetleyici::sayfaSuresiniGuncelle()
{
    if (!bag_.sayfaOkundu || kimlik_.isEmpty())
        return;
    if (!ayarlar_->solma() || !ayarlar_->boyama()) {   // kelimeler boyanmıyor: solacak renk yok
        sayac_.unut();
        sayacBolumu_.reset();
        return;
    }
    if (!gorunen_)
        return;
    const qint64 simdi = tekduzeSaat();
    // Çift sayfada iki sayfa birlikte okunur.
    const int son = std::min(alt_ + adim(), int(gorunen_->sayfalar.size()));
    const SayfaSayaci::Sayfa s{kimlik_, bolum_, alt_, gorunen_->sayfalar.at(alt_).hamBas};
    if (sayac_.sayfa() && *sayac_.sayfa() != s)
        okunanSayfalariYaz(sayac_.birak(simdi));
    if (!kaydetme_ || !pencereEtkin_ || !ustte_ || ortulu_ || bekliyor() || !oturum_.okuyor()) {
        sayac_.dur(simdi);
        return;
    }
    const auto harf = [&] {
        const EkranSayfasi &ilk = gorunen_->sayfalar.at(alt_), &sonSayfa = gorunen_->sayfalar.at(son - 1);
        return harfSayisi(QStringView(gorunen_->bolum->metin).mid(ilk.hamBas, sonSayfa.hamSon - ilk.hamBas));
    };
    sayac_.gorundu(s, harf, simdi, kelime_solma::gun(bag_.saat()));
    sayacBolumu_ = gorunen_;
    sayacAdimi_ = son - alt_;
    for (int i = alt_; i < son; ++i) {
        const EkranSayfasi& e = gorunen_->sayfalar.at(i);
        const auto [bas, bit] = kaydirmali() ? e.gorunenAralik(kaydirma_, tekKutu_.height()) : std::pair{e.hamBas, e.hamSon};
        sayac_.goruldu(bas, bit);
    }
}

void OkuyucuDenetleyici::okunanSayfalariYaz(const QList<SayfaSayaci::Okunan>& okunan)
{
    if (!sayacBolumu_ || !kaydetme_)
        return;
    for (const SayfaSayaci::Okunan& o : okunan) {
        QStringList yazilislar;
        for (int i = o.sayfa.sira; i < std::min(o.sayfa.sira + sayacAdimi_, int(sayacBolumu_->sayfalar.size())); ++i) {
            const auto& araliklar = sayacBolumu_->boyaAraliklari.at(i);
            for (qsizetype k = 0; k < araliklar.size(); ++k)
                if (std::ranges::any_of(o.gorulen, [&](const auto& g) {
                        return g.first < araliklar[k].second && araliklar[k].first < g.second;
                    }))
                    yazilislar.append(sayacBolumu_->boyaYazilislari.at(i).at(k));
        }
        yazilislar.removeDuplicates();
        if (!yazilislar.isEmpty())
            bag_.sayfaOkundu(yazilislar, o.gun);
    }
}

void OkuyucuDenetleyici::sozlukMaddeleriAyarla(const QList<TdvMaddesi>& maddeler)
{
    sozlukMaddeleri_ = maddeler;
    sureyiBildir();
}

void OkuyucuDenetleyici::sozlugeBakildi()
{
    if (bag_.sure)
        bag_.sure->sozlugeBakildi();
}

void OkuyucuDenetleyici::sureyiBildir()
{
    if (!bag_.sure)
        return;
    if (kimlik_.isEmpty() || !ustte_) {
        bag_.sure->yuzeyKalkti(this);
        return;
    }
    SureIzleyici::Yuzey y;
    y.maddeler = sozlukMaddeleri_;
    // Okurun eklediği kitabın sayfası gitmez; numarasız ve bekleyen sayfa sayılmaz.
    if (gorunen_ && !bekliyor() && kimlik_.startsWith(u"herkul:")) {
        for (int i = alt_; i < std::min(alt_ + adim(), int(gorunen_->sayfalar.size())); ++i)
            if (const int no = gorunen_->sayfalar.at(i).basiliNo.value_or(0); no > 0)
                y.sayfalar << SayfaYeri{kimlik_, bolum_, no};
    }
    bag_.sure->yuzey(this, y);
}

void OkuyucuDenetleyici::okunanBolumuKontrolEt()
{
    if (!bag_.bolumOkundu || !kaydetme_)
        return;
    if (!oturum_.okuyor()) {
        izleyici_.birak();
        return;
    }
    const qint64 simdi = bag_.saat();
    if (const auto o = izleyici_.kontrol(simdi))
        bag_.bolumOkundu(o->kitap, o->bolum, simdi);
}

void OkuyucuDenetleyici::kaydetmeDegisti(bool kaydediyor)
{
    if (kaydetme_ == kaydediyor)
        return;
    sayfaSuresiniGuncelle();   // geçişe dek
    kaydetme_ = kaydediyor;
    sayfaSuresiniGuncelle();
    if (!kaydediyor)
        izleyici_.birak();   // kaydetmeyen dönemde görünen sayfa sayılmaz; geçişte süre yeniden başlar
    if (kaydediyor)
        oturum_.atla();   // kaydetmeyen dönemde başlayan aralık kayda girmez
}

void OkuyucuDenetleyici::oturumYaz(const std::optional<Oturum>& o)
{
    if (o && bag_.oturumYaz && kaydetme_)
        bag_.oturumYaz(o->kitap, o->bas, o->son, o->basBolum, o->sonBolum);
}

std::pair<QString, double> OkuyucuDenetleyici::gosterilenKonum() const
{
    // Çapa (konumaGit'in ham'ı ya da sayfa başı) gösterilen sayfadaysa (çift sayfada sağ sayfa da) o, değilse sol
    // sayfanın başı; ilerleme konumun sayfasından.
    const auto sayfaIcin = [this](const EkranSayfasi& s, int ham) {
        return std::pair{konum::olustur(*gorunen_->bolum, ham, s.basiliSira, s.basiliSayisi),
                         konum::ilerleme(bolum_, bolumSayisi(), s.basiliSira, s.basiliSayisi)};
    };
    const int son = ciftSayfa() ? std::min(alt_ + 1, int(gorunen_->sayfalar.size()) - 1) : alt_;
    for (int i = alt_; i <= son; ++i) {
        const EkranSayfasi& s = gorunen_->sayfalar.at(i);
        if (capa_ >= s.hamBas && capa_ < s.hamSon)
            return sayfaIcin(s, capa_);
    }
    // Yalnız taşan not listesi olan metinsiz yaprağın hamBas'ı sonraki basılı sayfanın başı olabilir (ilerleme ise bu
    // basılı sayfadan): önceki metinli yaprağın konumu yazılır; açılış oraya, notların başına döner.
    int i = alt_;
    while (i > 0 && gorunen_->sayfalar.at(i).satirYerleri.isEmpty())
        --i;
    const EkranSayfasi& s = gorunen_->sayfalar.at(i);
    return sayfaIcin(s, s.hamBas);
}

void OkuyucuDenetleyici::konumuYaz(bool zorla)
{
    if (!gorunen_ || kimlik_.isEmpty() || !bag_.konumYaz || bekliyor())   // bekleyen bölümün konumu yazılmaz
        return;
    std::pair<QString, double> k;
    bool yalnizSonOkuma = false;
    if (konumDegisti_) {
        k = gosterilenKonum();
    } else if (!zorla) {
        return;
    } else {
        // Sayfa değişmedi: kayıtlı konum aynen, yalnız lastReadTime ilerler. Kayıtlı konumu olmayan kitapta yedek
        // açılış sayfasıdır. Ruling 8a: taban açılıştaki kayıttır; arada eşitlemeyle daha yeni bir uzak konum gelmiş
        // olabilir, bu yüzden yazım veri iş parçacığında depodaki güncel belgeye yapılır (sonOkumaYaz).
        k = !tabanKonum_.isEmpty() ? std::pair{tabanKonum_, tabanIlerleme_} : gosterilenKonum();
        yalnizSonOkuma = bool(bag_.sonOkumaYaz);
    }
    konumDegisti_ = false;
    tabanKonum_ = k.first;
    tabanIlerleme_ = k.second;
    if (yalnizSonOkuma)
        bag_.sonOkumaYaz(kimlik_, k.first, k.second);
    else
        bag_.konumYaz(kimlik_, k.first, k.second);
    emit konumYazildi(k.first);
}

// ---- Sayfalar ve gösterim ----

OkuyucuDenetleyici::SayfaVerisi OkuyucuDenetleyici::sayfaVerisi(int sira) const
{
    SayfaVerisi v;
    if (!gorunen_)
        return v;
    int b = bolum_;
    int alt = alt_ + (sira - sira_);
    OkunanBolumP bolum = gorunen_;
    // Çift sayfada sağ sayfa yalnız aynı bölümden (bölümün tek kalan son sayfasının sağı boş).
    if (ciftSayfa() && sira == sira_ + 1 && alt >= int(gorunen_->sayfalar.size()))
        return v;
    // Başka bölümlere yalnız aynı nesilden (yeniden dizgi sürmüyorken) geçilir.
    const bool ayniNesil = bolumler_.value(bolum_) == gorunen_;
    while (bolum && alt >= int(bolum->sayfalar.size())) {
        alt -= int(bolum->sayfalar.size());
        bolum = ayniNesil ? bolumler_.value(++b) : nullptr;
    }
    while (bolum && alt < 0) {
        bolum = ayniNesil ? bolumler_.value(--b) : nullptr;
        if (bolum)
            alt += int(bolum->sayfalar.size());
    }
    if (!bolum)
        return v;
    v.bolum = bolum;
    v.alt = alt;
    if (isaret_.bolum == b && isaret_.son > isaret_.bas)
        v.isaret = v.sayfa().araliginDikdortgenleri(isaret_.bas, isaret_.son);
    if (secili_.bolum == b && secili_.son > secili_.bas)
        v.secili = v.sayfa().araliginDikdortgenleri(secili_.bas, secili_.son);
    if (secim_.bolum == b && secim_.son > secim_.bas)
        v.secim = v.sayfa().araliginDikdortgenleri(secim_.bas, secim_.son);
    v.vurgular = vurgular(bolum, alt);
    v.notlar = notIsaretleri(bolum, alt);
    v.solmali = solmaAcik_;
    if (v.solmali)
        v.solma = solmaCizimleri(bolum, alt);
    return v;
}

QList<SolmaCizimi> OkuyucuDenetleyici::solmaCizimleri(const OkunanBolumP& v, int alt) const
{
    const std::pair<int, int> anahtar{v->sira, alt};
    if (const auto it = solmaOnbellegi_.constFind(anahtar); it != solmaOnbellegi_.cend() && it->first == v)
        return it->second;
    const EkranSayfasi& s = v->sayfalar.at(alt);
    // Kelimenin yazı rengi (dolgunun koyuluğu ona göre): düzenin o harfteki biçimi, yoksa gövde.
    const auto yaziRengi = [&s](int bas) {
        for (const SatirParcasi& p : s.parcalar) {
            if (p.hamSon() <= bas)
                continue;
            const int i = p.bilgi->gorunen(bas);
            for (const QTextLayout::FormatRange& f : p.duzen->formats())
                if (f.start <= i && i < f.start + f.length && f.format.hasProperty(QTextFormat::ForegroundBrush))
                    return f.format.foreground().color();
            break;
        }
        return QColor();
    };
    QList<SolmaCizimi> sonuc;
    const auto& araliklar = v->boyaAraliklari.at(alt);
    for (qsizetype i = 0; i < araliklar.size(); ++i) {
        const auto [bas, son] = araliklar[i];
        const int adim = solmaAdimlari_.value(v->boyaYazilislari.at(alt).at(i), 0);
        const QList<QLineF> cizgiler = s.altCizgiler(bas, son);
        if (adim < kelime_solma::YALNIZ_ISARET) {
            const QColor yazi = yaziRengi(bas);
            for (QRectF r : s.araliginDikdortgenleri(bas, son)) {
                // Satır kutusu değil yazının boyu: alt alta iki satırın dolguları birbirine ve kelimenin altındaki çizgiye değmez.
                for (const QLineF& c : cizgiler)
                    if (r.top() < c.y1() && c.y1() <= r.bottom() + 1 && c.x1() < r.right() && r.left() < c.x2()) {
                        const qreal pay = std::max(0.0, r.bottom() - (c.y1() - 1));
                        r.adjust(0, std::max(0.0, pay - 1), 0, -pay);
                        break;
                    }
                sonuc.append({r, adim, yazi});
            }
            continue;
        }
        // Kelime başına tek işaret: satır sonunda bölünmüş kelimede uzun parçanın altında, ortada.
        const auto uzun = std::ranges::max_element(cizgiler, {}, [](const QLineF& c) { return c.length(); });
        if (uzun != cizgiler.end()) {
            const qreal en = std::min<qreal>(SOLMA_ISARETI.width(), uzun->length());
            sonuc.append({QRectF(QPointF(std::round(uzun->center().x() - en / 2), uzun->y1()), QSizeF(en, SOLMA_ISARETI.height())),
                          adim, {}});
        }
    }
    solmaOnbellegi_.insert(anahtar, {v, sonuc});
    return sonuc;
}

QList<NotIsaretiCizimi> OkuyucuDenetleyici::notIsaretleri(const OkunanBolumP& v, int alt) const
{
    const EkranSayfasi& s = v->sayfalar.at(alt);
    if (s.notYerleri.isEmpty())
        return {};
    const int b = v->sira;
    const Bolum& bolum = *v->bolum;
    QList<std::pair<QString, int>> taslaklar;
    for (auto t = notTaslaklari_.cbegin(); t != notTaslaklari_.cend(); ++t)
        if (t->bolum == b)
            taslaklar.append({t.key(), t->ofset});
    const CapaP capa = capalar_.value(b);
    const QList<NotNoktasi> liste = notNoktaListesi(bolum, (capa ? capa->girdi : QList<Isaret>()) + bolumNotlari_.value(b),
                                                    capa ? capa->cozulmus : QList<CozulmusIsaret>(), taslaklar);
    QHash<QString, int> yuvalar;   // vurgu notunun 📓'ü vurgunun renginde (Görev 9b, m9)
    if (capa)
        for (const Isaret& i : capa->girdi)
            if (!vurgusuz(i))
                yuvalar.insert(i.anahtar, renkYuvasi(i.renk).value_or(-1));
    QList<NotIsaretiCizimi> sonuc;
    for (const NotYeri& y : s.notYerleri) {
        const auto n = std::find_if(liste.cbegin(), liste.cend(), [&](const NotNoktasi& x) { return x.ofset == y.ofset; });
        if (n == liste.cend())
            continue;   // yeniden dizgi yolda (not o arada kalktı)
        // Satırın kutusu: noktadan önceki son yazılı harfin dikdörtgeni (satır yüksekliğinde); bölüm notunda başlığın
        // satırı (metindeki başlık ya da ofsetsiz başlık yazısı).
        QRectF satir = y.kutu;
        const qreal orta = y.kutu.center().y();
        const auto satirla = [&](qreal ust, qreal alt) { satir = QRectF(y.kutu.left(), ust, y.kutu.width(), alt - ust); };
        if (y.ofset == Dizgici::BASLIK_NOTU) {
            const auto l = std::find_if(s.satirYerleri.cbegin(), s.satirYerleri.cend(),
                                        [&](const SatirYeri& x) { return x.ust <= orta && orta <= x.alt; });
            const auto m = std::find_if(s.ekMetinler.cbegin(), s.ekMetinler.cend(),
                                        [&](const EkMetin& x) { return x.ust <= orta && orta <= x.alt; });
            if (l != s.satirYerleri.cend())
                satirla(l->ust, l->alt);
            else if (m != s.ekMetinler.cend())
                satirla(m->ust, m->alt);
        } else {
            int son = y.ofset;
            while (son > 0 && bolum.metin.at(son - 1).isSpace())
                --son;
            const QList<QRectF> r = son > 0 ? s.araliginDikdortgenleri(son - 1, son) : QList<QRectF>();
            if (!r.isEmpty())
                satirla(r.last().top(), r.last().bottom());
        }
        sonuc.append({n->anahtar, y.kutu, satir, n->metin, y.sagdanSola, yuvalar.value(n->anahtar, -1)});
    }
    return sonuc;
}

QList<Isaret> OkuyucuDenetleyici::notGirdisiOf(int bolum) const
{
    return bolumIsaretleri_.value(bolum) + bolumNotlari_.value(bolum);
}

std::optional<QList<int>> OkuyucuDenetleyici::notNoktalari(int bolum) const
{
    const OkunanBolumP v = bolumler_.value(bolum);
    if (!v || !capaGuncel(bolum))
        return std::nullopt;
    QList<std::pair<QString, int>> taslaklar;
    for (auto t = notTaslaklari_.cbegin(); t != notTaslaklari_.cend(); ++t)
        if (t->bolum == bolum)
            taslaklar.append({t.key(), t->ofset});
    const CapaP capa = capalar_.value(bolum);
    return noktalar(notNoktaListesi(*v->bolum, (capa ? capa->girdi : QList<Isaret>()) + bolumNotlari_.value(bolum),
                                    capa ? capa->cozulmus : QList<CozulmusIsaret>(), taslaklar));
}

void OkuyucuDenetleyici::notlarDegistiMi()
{
    for (auto it = bolumler_.cbegin(); it != bolumler_.cend(); ++it) {
        const std::optional<QList<int>> n = notNoktalari(it.key());
        if (n && *n != it.value()->notNoktalari) {
            notDizgiSaati_.start();
            return;
        }
    }
}

// Not noktaları değişti: 📓 dizgide yer tuttuğundan yalnız noktası değişen yüklü bölümler yeniden dizilir (R-I1).
void OkuyucuDenetleyici::notlarIcinYenidenDiz()
{
    if (!yapi_)
        return;
    for (const int b : bolumler_.keys())
        notIcinDiz(b);
}

// Bölümün metni aynı, yalnız 📓 noktaları değişti: eski dizgi yenisi gelene dek görünür. Yeni dizgi bölümün yerine konur;
// gösterilen bölümse okurun yeri (ham çapa, tek sayfada üst satır) korunur. Seçim (ham ofsetler) ve seçim çubuğu kalır,
// kitabın sayımı baştan başlamaz: yalnız bu bölümün sayısı yeni dizgiden.
void OkuyucuDenetleyici::notIcinDiz(int b)
{
    if (notDiziliyor_.contains(b))
        return;   // bitince yeniden bakılır
    const OkunanBolumP eski = bolumler_.value(b);
    const std::optional<QList<int>> n = notNoktalari(b);
    if (!eski || !n || *n == eski->notNoktalari)
        return;
    notDiziliyor_.insert(b);
    const quint64 nesil = nesil_;
    const auto kulliyat = kulliyat_;
    const KitapBilgisi kitap = yapi_->kitap;
    const DizgiAyarlari a = aktifAyar_;
    const QSet<QString> kume = aktifKume_;
    const std::shared_ptr<const Bolum> metin = eski->bolum;
    const QList<int> noktalar = *n;
    const Iptal iptal = iptal_;
    auto is = QtConcurrent::run(havuz(Havuz::OnPlan), [kulliyat, kitap, metin, a, kume, iptal, noktalar] {
        const SurenIs suren;
        if (iptalMi(iptal))
            return OkunanBolumP();
        try {
            return bolumuNoktalarlaDiz(*kulliyat, kitap, metin, a, kume, iptal, noktalar);
        } catch (const std::exception& h) {
            qCWarning(lcOkuyucu).noquote() << "Bölüm yeniden dizilemedi:" << h.what();
            return OkunanBolumP();
        }
    });
    isEkle(QFuture<void>(is));
    is.then(this, [this, nesil, b, eski](const OkunanBolumP& yeni) {
        if (nesil != nesil_ || kapaniyor)
            return;
        notDiziliyor_.remove(b);
        // Bu arada bölüm bırakıldıysa (yüklenince güncel noktalarla dizilir) ya da dizilemediyse eskisi kalır.
        if (yeni && bolumler_.value(b) == eski) {
            bolumler_.insert(b, yeni);
            if (b < sayilar_.size())
                sayilar_[b] = int(yeni->sayfalar.size());
            // Okuma ekranı bu sırada yayılan kaydırma bildirimini okurun kaydırması saymaz (seçim çubuğu kalır).
            yerindeDiziliyor_ = true;
            if (b == bolum_ && gorunen_ == eski && !bekleyen_) {
                seciliKorunur_ = seciliGorunur();
                bekleyen_ = Hedef{Hedef::Ham, bolum_, capa_};
                yenidenDiziliyor_ = true;
                hedefiUygula();   // yeni dizgide aynı yer; sayılar ve sayfa yayımı indir'de
            } else {
                sayilariGuncelle();
                emit sayfaDegisti();   // komşu bölüm (çift sayfanın sağı) yeni dizgiden çizilir
            }
            yerindeDiziliyor_ = false;
            emit yerindeDizildi(b);   // seçim çubuğu seçimin yeni yerine
        }
        notIcinDiz(b);   // iş sürerken noktalar yine değiştiyse
    });
}

void OkuyucuDenetleyici::notTaslagiGoster(int bolum, int ofset, const QString& anahtar)
{
    if (anahtar.isEmpty())
        return;
    notTaslaklari_.insert(anahtar, {bolum, ofset});
    emit isaretlerDegisti();
    notlarDegistiMi();
}

void OkuyucuDenetleyici::notTaslagiKaldir(const QString& anahtar, bool kaydedildi)
{
    const auto it = notTaslaklari_.find(anahtar);
    if (it == notTaslaklari_.end())
        return;
    // Kaydolan taslağın noktası kayıt bu okuyucuda çapalanana dek kalır (R2-m2): 📓 bir an bile kalkmaz, bölüm iki kez
    // dizilmez. Kayıt gelmezse (silindi, başka kitap) üst sınırda bırakılır.
    if (kaydedildi && !kayitCapada(it->bolum, anahtar)) {
        it->kayitBekleniyor = true;
        QTimer::singleShot(KAYIT_BEKLEME_MS, this, [this, anahtar] {
            const auto t = notTaslaklari_.find(anahtar);
            if (t != notTaslaklari_.end() && t->kayitBekleniyor)
                notTaslagiKaldir(anahtar);
        });
        return;
    }
    notTaslaklari_.erase(it);
    emit isaretlerDegisti();
    notlarDegistiMi();
}

bool OkuyucuDenetleyici::kayitCapada(int bolum, const QString& anahtar) const
{
    const CapaP c = capalar_.value(bolum);
    return c && !c->gecici
           && std::any_of(c->girdi.cbegin(), c->girdi.cend(), [&](const Isaret& i) { return i.anahtar == anahtar && i.notlu(); });
}

const EkranSayfasi* OkuyucuDenetleyici::sayfa(int sira) const
{
    const SayfaVerisi v = sayfaVerisi(sira);
    return v ? &v.sayfa() : nullptr;   // veri gorunen_ ya da bolumler_ içinde yaşar
}

std::pair<QString, QString> OkuyucuDenetleyici::basliklar(const SayfaVerisi& v) const
{
    if (!v || !yapi_)
        return {};
    const Yapi& y = yapiOf(yapi_);
    const int b = v.bolum->sira;
    const QString bolum = b < y.bolumler.size() ? y.bolumler[b].baslik : v.bolum->bolum->baslik;
    const EkranSayfasi& s = v.sayfa();
    QString kisim;
    if (y.kisimlar.contains(b)) {
        // İçindekilerdeki "okunuyor" satırıyla aynı kural (simdikiSatir): alt başlıksa kısım odur.
        const int i = simdikiSatir(b, s.basiliSira);
        if (i >= 0 && y.icindekiler[i].bolum == b && y.icindekiler[i].derinlik > 0)
            kisim = y.icindekiler[i].baslik;
    } else if (s.ustBaslik != bolum) {
        kisim = s.ustBaslik;   // içindekilerde alt başlığı olmayan bölüm: dizgideki başlık bloğu
    }
    return {bolum, kisim == bolum ? QString() : kisim};
}

QString OkuyucuDenetleyici::kitapBasligi() const
{
    return yapi_ ? yapi_->kitap.baslik : QString();
}

QString OkuyucuDenetleyici::ustBaslik() const
{
    const auto [bolum, kisim] = basliklar(sayfaVerisi(sira_));
    return kisim.isEmpty() ? bolum : bolum + QStringLiteral(" · ") + kisim;
}

int OkuyucuDenetleyici::bolumSayisi() const
{
    return yapi_ ? int(yapi_->bolumler.size()) : 0;
}

int OkuyucuDenetleyici::basiliNo() const
{
    return gorunen_ ? gorunen_->sayfalar.at(alt_).basiliNo.value_or(0) : 0;
}

int OkuyucuDenetleyici::sonBasiliNo() const
{
    return yapi_ ? yapi_->sonBasiliNo.value_or(0) : 0;
}

QString OkuyucuDenetleyici::sayfaEtiketi() const
{
    if (!gorunen_)
        return {};
    if (basiliNo() > 0 && sonBasiliNo() > 0)
        return QStringLiteral("s. %1 / %2").arg(basiliNo()).arg(sonBasiliNo());
    return QStringLiteral("Bölüm %1 / %2").arg(bolum_ + 1).arg(bolumSayisi());
}

QString OkuyucuDenetleyici::bolumEtiketi() const
{
    if (!gorunen_)
        return {};
    return QStringLiteral("Bölüm %1 · Sayfa %2 / %3").arg(bolum_ + 1).arg(bolumIciSira()).arg(gorunen_->sayfalar.size());
}

QString OkuyucuDenetleyici::ciftEtiketi() const
{
    if (!gorunen_)
        return {};
    if (basiliNo() <= 0 || sonBasiliNo() <= 0)
        return QStringLiteral("Bölüm %1 / %2").arg(bolum_ + 1).arg(bolumSayisi());
    int sag = 0;
    if (ciftSayfa() && alt_ + 1 < gorunen_->sayfalar.size())
        sag = gorunen_->sayfalar.at(alt_ + 1).basiliNo.value_or(0);
    if (sag > 0 && sag != basiliNo())
        return QStringLiteral("%1–%2 / %3").arg(basiliNo()).arg(sag).arg(sonBasiliNo());
    return QStringLiteral("%1 / %2").arg(basiliNo()).arg(sonBasiliNo());
}

double OkuyucuDenetleyici::ilerleme() const
{
    if (!gorunen_)
        return 0;
    const EkranSayfasi& s = gorunen_->sayfalar.at(alt_);
    return konum::ilerleme(bolum_, bolumSayisi(), s.basiliSira, s.basiliSayisi);
}

QString OkuyucuDenetleyici::bolumSonu() const
{
    if (!gorunen_)
        return {};
    const int kalan = int(gorunen_->sayfalar.size()) - alt_ - adim();
    return kalan <= 0 ? QStringLiteral("Bölümün son sayfası") : QStringLiteral("Bölümün sonuna %1 sayfa").arg(kalan);
}

QString OkuyucuDenetleyici::alinti() const
{
    if (!gorunen_)
        return {};
    return sayfaAlintisi(gorunen_->sayfalar.at(alt_), *gorunen_->bolum);
}

int OkuyucuDenetleyici::simdikiSatir(int bolum, int basiliSira) const
{
    // Anahtarı (bölüm, basılı sayfa sırası; bölüm başı 0) ≤ sayfanınki olan en büyük anahtarlı satırların sonuncusu
    // (aynı basılı sayfada başlayan üst ve alt başlıktan alt başlık: sayfanın içeriği odur).
    if (!yapi_)
        return -1;
    const QList<IcindekilerSatiri>& l = yapi_->icindekiler;
    const std::pair<int, int> simdi{bolum, basiliSira};
    int secili = -1;
    std::pair<int, int> enBuyuk{-1, -1};
    for (int i = 0; i < l.size(); ++i) {
        if (l[i].bolum < 0)
            continue;
        const std::pair<int, int> a{l[i].bolum, std::max(0, l[i].basiliSira)};
        if (a <= simdi && a >= enBuyuk) {
            enBuyuk = a;
            secili = i;
        }
    }
    return secili;
}

void OkuyucuDenetleyici::icindekilerDurumunuGuncelle()
{
    if (!yapi_ || !gorunen_)
        return;
    const EkranSayfasi& s = gorunen_->sayfalar.at(alt_);
    const QList<IcindekilerSatiri>& l = yapi_->icindekiler;
    const int secili = simdikiSatir(bolum_, s.basiliSira);
    if (secili == simdikiIcindekiler_ && !icindekilerOnbellegi_.isEmpty())
        return;
    simdikiIcindekiler_ = secili;
    QVariantList liste;
    liste.reserve(l.size());
    for (int i = 0; i < l.size(); ++i) {
        const IcindekilerSatiri& x = l[i];
        QString durum;
        if (x.bolum >= 0 && secili >= 0)
            durum = i < secili ? QStringLiteral("okundu") : i == secili ? QStringLiteral("okunuyor") : QString();
        liste << QVariantMap{{QStringLiteral("baslik"), x.baslik},
                             {QStringLiteral("derinlik"), x.derinlik},
                             {QStringLiteral("sayfa"), x.basiliNo ? QString::number(*x.basiliNo) : QString()},
                             {QStringLiteral("durum"), durum},
                             {QStringLiteral("bolum"), x.bolum},
                             {QStringLiteral("ham"), x.basiliSira >= 0 ? -1 : 0},
                             {QStringLiteral("katli"), x.katli},
                             {QStringLiteral("bekliyor"), yapiBekliyor(x.bolum)}};
    }
    icindekilerOnbellegi_ = liste;
    emit icindekilerDegisti();
}

QVariantList OkuyucuDenetleyici::icindekiler() const
{
    return icindekilerOnbellegi_;
}

// ---- PDF (Görev 14) ----

bool OkuyucuDenetleyici::yapiBekliyor(int bolum) const
{
    return yapi_ && bolum >= 0 && bolum < yapi_->pdf.bekleyen.size() && yapi_->pdf.bekleyen[bolum];
}

bool OkuyucuDenetleyici::bolumBekliyor(int bolum) const
{
    return yapiBekliyor(bolum) || (gorunenBayat_ && gorunen_ && bolum == bolum_);
}

bool OkuyucuDenetleyici::bekliyor() const
{
    return gorunen_ && bolumBekliyor(bolum_);
}

int OkuyucuDenetleyici::gorunenKaynakSayfa() const
{
    if (!pdf() || !gorunen_)
        return 0;
    const int ham = ustSatirHami();
    int sayfa = bolum_ < yapi_->pdf.ilkSayfalar.size() ? yapi_->pdf.ilkSayfalar[bolum_] : 0;
    for (const Sayfa& s : gorunen_->bolum->sayfalar)
        for (const Blok& b : s.bloklar) {
            if (b.tur != BlokTuru::SayfaIsareti || b.kaynakSayfa == 0)
                continue;
            if (b.bas() > ham)
                return std::clamp(sayfa, 0, pdfSayfaSayisi());
            sayfa = b.kaynakSayfa;
        }
    return std::clamp(sayfa, 0, pdfSayfaSayisi());
}

void OkuyucuDenetleyici::paketBuyudu(const QString& kitap)
{
    if (kitap.isEmpty() || kitap != kimlik_ || !hata_.isEmpty())
        return;
    if (!yapi_) {
        buyumeBekliyor_ = true;   // açılış bitince
        return;
    }
    // Yeni paketin bilgisi işte okunur (GUI külliyata dokunmaz); kitap bu arada değişirse sonuç atılır.
    const quint64 kitapNesli = capaNesli_;
    const auto kulliyat = kulliyat_;
    const Iptal iptal = iptal_;
    const qsizetype eskiSayi = yapi_->bolumler.size();
    struct Buyume {
        PdfBilgisi pdf;
        std::shared_ptr<const KitapYapisi> yapi;   // bölüm sayısı değiştiyse yeniden kurulan yapı
    };
    auto is = QtConcurrent::run(havuz(Havuz::OnPlan), [kulliyat, kitap, iptal, eskiSayi] {
        const SurenIs suren;
        Buyume s;
        if (iptalMi(iptal))
            return s;
        s.pdf = kulliyat->pdfBilgisi(kitap);
        if (s.pdf.sayfaSayisi > 0 && s.pdf.bekleyen.size() != eskiSayi) {
            try {
                if (const std::optional<KitapBilgisi> k = kulliyat->kitap(kitap)) {
                    auto y = yapiKur(*kulliyat, *k);
                    if (y->pdf.sayfaSayisi > 0)   // bölüm listesiyle tutan bilgi
                        s.yapi = std::move(y);
                }
            } catch (const std::exception& h) {
                qCWarning(lcOkuyucu).noquote() << "Büyüyen paketin yapısı kurulamadı:" << h.what();
            }
        }
        return s;
    });
    isEkle(QFuture<void>(is));
    is.then(this, [this, kitapNesli, kitap](const Buyume& s) {
        if (kapaniyor || kitapNesli != capaNesli_ || kitap != kimlik_ || !yapi_)
            return;
        buyumeyiUygula(s.pdf, s.yapi);
    });
}

void OkuyucuDenetleyici::buyumeyiUygula(const PdfBilgisi& gelen, std::shared_ptr<const KitapYapisi> yeniYapi)
{
    const PdfBilgisi eski = yapi_->pdf;
    PdfBilgisi yeni = yeniYapi ? yeniYapi->pdf : gelen;
    yeni.taranmis = eski.taranmis;   // A3-44: oturum boyunca sabit (dizgi ayarı da QML'deki bant da açılıştakini izler)
    const bool gosterilenBekliyordu = bekliyor();
    if (yeniYapi) {
        // Bölüm sayısı değişti (biçim toc'un bütün bölümleri taşımasını ister; yine de servis büyüme saydıysa yok
        // sayılmaz): yapı yenilenir, bütün bölümler yeniden dizilir, okur yeniden dizgideki gibi aynı satırda kalır.
        // Hazır bölümlerin metni ve sırası değişmedi (büyüme kuralı): işaret çapaları geçerli.
        qCWarning(lcOkuyucu).noquote() << QStringLiteral("Kitap büyüdü, bölüm sayısı %1 → %2: yapı yeniden kuruldu")
                                              .arg(yapi_->bolumler.size()).arg(yeniYapi->bolumler.size());
        auto y = std::make_shared<Yapi>(yapiOf(yeniYapi));
        y->pdf = yeni;
        yapi_ = y;
        ++nesil_;   // yoldaki bölüm ve sayım işleri eski yapınındır
        secimTemizle();
        bolumler_.clear();
        yukleniyor_.clear();
        vurguOnbellegi_.clear();
        sayilar_ = QList<int>(y->bolumler.size(), -1);
        sayimSuruyor_ = false;
        icindekilerOnbellegi_.clear();
        gorunenBayat_ = gosterilenBekliyordu && !yapiBekliyor(bolum_);
        if (!bekleyen_) {
            bekleyen_ = Hedef{Hedef::Ham, std::min(bolum_, int(y->bolumler.size()) - 1), capa_};
            yenidenDiziliyor_ = true;
        }
        hedefiUygula();
        icindekilerDurumunuGuncelle();
        emit bolumSayisiDegisti();   // çift sayfa kaydırıcısı "Bölüm x / n" (kitapDegisti'nin QML yan etkileri yok)
        emit yerImiDegisti();   // yer imi listesinin bölüm başlıkları
        emit sayfaDegisti();
        return;
    }
    if (yeni.bekleyen.size() != yapi_->bolumler.size()) {
        // Okunamayan ya da bölüm listesiyle tutmayan bilgi: okur eldeki yapıyla sürer (sessiz değil: günlükte).
        qCWarning(lcOkuyucu).noquote() << "Kitap büyüdü ama yeni paket bilgisi okunamadı; okuyucu eski yapıyla sürüyor";
        return;
    }
    if (yeni == eski)
        return;
    auto y = std::make_shared<Yapi>(yapiOf(yapi_));
    y->pdf = yeni;
    QList<int> gelenler;
    for (int b = 0; b < yeni.bekleyen.size(); ++b)
        if (b < eski.bekleyen.size() && eski.bekleyen[b] && !yeni.bekleyen[b])
            gelenler << b;
    yapi_ = y;
    for (const int b : gelenler) {
        bolumSurumu_[b] = bolumSurumu_.value(b) + 1;
        bolumler_.remove(b);
        vurguOnbellegi_.removeIf([b](decltype(vurguOnbellegi_)::iterator it) { return it.key().first == b; });
        if (b < sayilar_.size())
            sayilar_[b] = -1;
    }
    qCInfo(lcOkuyucu).noquote() << QStringLiteral("Kitap büyüdü: %1 bölüm geldi").arg(gelenler.size());
    const bool gosterilenGeldi = gosterilenBekliyordu && gelenler.contains(bolum_);
    // Yeni metin inene dek ekrandaki bekleyen görünümü kalır (boş kâğıt aralığı ve o aralıkta konum yazımı yok).
    gorunenBayat_ = gorunenBayat_ || gosterilenGeldi;
    if (bekleyen_) {
        // Okur bir yere gidiyor (bölüm yükleniyor): gidişi bozulmaz. Hedef bölüm de geldiyse yeni sürümü yüklenir
        // (eski sürümün sonucu bolumYukle'de atılıp yenisi istenir).
        if (gelenler.contains(bekleyen_->bolum))
            bolumYukle(bekleyen_->bolum);
        for (const int b : gelenler)
            if (std::abs(b - bolum_) <= 1)
                bolumYukle(b);
        sayilariGuncelle();
    } else if (gosterilenGeldi) {
        // Bekleyen sayfadaydı: metni yüklenir, başına inilir (okurun gidişi değil: konum yazılmaz).
        git(Hedef{Hedef::Bas, bolum_}, true);
    } else {
        for (const int b : gelenler)
            if (std::abs(b - bolum_) <= 1)
                bolumYukle(b);   // komşu: çevirince hazır olsun
        sayilariGuncelle();
    }
    icindekilerOnbellegi_.clear();   // içindekiler listesi yeniden kurulsun (bekliyor alanı)
    icindekilerDurumunuGuncelle();
    sayimiSurdur();
    emit sayfaDegisti();   // bekliyor
}

// ---- Tek sayfa kaydırması (Task 8b) ----

qreal OkuyucuDenetleyici::icerikYuksekligi() const
{
    return gorunen_ ? gorunen_->sayfalar.at(alt_).yukseklik : 0;
}

qreal OkuyucuDenetleyici::enCokKaydirma() const
{
    return std::max<qreal>(0, icerikYuksekligi() - tekKutu_.height());
}

bool OkuyucuDenetleyici::seciliGorunur() const
{
    if (!gorunen_ || aktifAyar_.ciftSayfa || secili_.bolum != bolum_ || secili_.son <= secili_.bas)
        return false;
    const QList<QRectF> kutular = gorunen_->sayfalar.at(alt_).araliginDikdortgenleri(secili_.bas, secili_.son);
    return std::any_of(kutular.begin(), kutular.end(), [this](const QRectF& k) {
        return k.bottom() > kaydirma_ && k.top() < kaydirma_ + tekKutu_.height();
    });
}

qreal OkuyucuDenetleyici::seciliyeKaydir(qreal y) const
{
    if (secili_.bolum != bolum_)
        return y;
    QRectF kutu;
    for (const QRectF& k : gorunen_->sayfalar.at(alt_).araliginDikdortgenleri(secili_.bas, secili_.son))
        kutu |= k;
    if (kutu.isEmpty())
        return y;
    if (kutu.bottom() > y + tekKutu_.height() - SOLMA_PAYI)
        y = kutu.bottom() - tekKutu_.height() + SOLMA_PAYI;
    else if (kutu.top() < y)
        y = kutu.top() - SOLMA_PAYI;
    return std::clamp(y, 0.0, enCokKaydirma());
}

bool OkuyucuDenetleyici::sonda() const
{
    return kaydirmali() && gorunen_ && kaydirma_ >= enCokKaydirma() - 0.5;
}

qreal OkuyucuDenetleyici::satirYuksekligi() const
{
    return ayarlar_->punto() * ayarlar_->satir();
}

std::pair<int, int> OkuyucuDenetleyici::gorunenAralik(int sira) const
{
    const EkranSayfasi* s = sayfa(sira);
    if (!s)
        return {0, 0};
    return kaydirmali() ? s->gorunenAralik(kaydirma_, tekKutu_.height()) : std::pair{s->hamBas, s->hamSon};
}

int OkuyucuDenetleyici::ustSatirHami() const
{
    if (!gorunen_)
        return 0;
    const EkranSayfasi& s = gorunen_->sayfalar.at(alt_);
    return kaydirmali() ? s.ustSatirHami(kaydirma_) : s.hamBas;
}

void OkuyucuDenetleyici::kaydirmaAyarla(qreal y)
{
    kaydir(y, false, true);
}

void OkuyucuDenetleyici::satirKaydir(int satir)
{
    kaydir(kaydirma_ + satir * satirYuksekligi(), true, true);
}

void OkuyucuDenetleyici::ekranKaydir(int yon)
{
    if (!gorunen_ || yon == 0)
        return;
    if (!kaydirmali()) {
        yon > 0 ? sonraki() : onceki();
        return;
    }
    const qreal adim = std::max<qreal>(satirYuksekligi(), tekKutu_.height() - satirYuksekligi());
    if (yon > 0)
        sonda() ? sonraki() : kaydir(kaydirma_ + adim, true, true);
    else
        kaydirma_ <= 0.5 ? onceki() : kaydir(kaydirma_ - adim, true, true);
}

void OkuyucuDenetleyici::kaydir(qreal y, bool yumusak, bool kullanici)
{
    if (!kaydirmali() || !gorunen_ || bekleyen_)
        return;
    if (kullanici && bag_.sure)
        bag_.sure->sayfayaDonuldu();
    if (kullanici && !bekliyor()) {
        // Karar 5a: kaydırma okuma etkinliğidir (pencere pasifken de oturumu sürdürür, çevirme gibi).
        okumaDurumunuIzle([this] {
            if (ustte_)
                oturum_.devam();
            oturumYaz(oturum_.etkinlik());
        });
    }
    const qreal yeni = std::clamp(y, 0.0, enCokKaydirma());
    if (yeni == kaydirma_)
        return;
    kaydirma_ = yeni;
    yumusak_ = yumusak;
    const int ust = gorunen_->sayfalar.at(alt_).ustSatirHami(kaydirma_);
    if (kullanici && ust != ustSatir_) {
        // Kaldığın yer = görünümün üstündeki satır; yalnız değişince ve 400 ms sabit kalınca yazılır.
        ustSatir_ = ustCapa_ = capa_ = ust;
        konumDegisti_ = true;
        konumSaati_.start();
    }
    sayfaSuresiniGuncelle();
    emit kaydirmaDegisti();
    emit kaydirildi();
}

// ---- Okuma araçları (Task 5): işaretler, seçim, yer imi ----

OkunanBolumP OkuyucuDenetleyici::okunanBolum(int bolum) const
{
    if (const OkunanBolumP v = bolumler_.value(bolum))
        return v;
    return gorunen_ && bolum_ == bolum ? gorunen_ : nullptr;
}

void OkuyucuDenetleyici::isaretlerAyarla(const QList<Isaret>& isaretler)
{
    if (isaretler == isaretler_)
        return;   // vekil her anlık görüntüde yayar: değişmeyen listeye iş yok
    isaretler_ = isaretler;
    isaretleriBol();
}

bool OkuyucuDenetleyici::capaGuncel(int bolum) const
{
    const CapaP c = capalar_.value(bolum);
    const QList<Isaret> girdi = bolumIsaretleri_.value(bolum);
    return c ? !c->gecici && c->girdi == girdi : girdi.isEmpty();
}

void OkuyucuDenetleyici::isaretleriBol()
{
    QHash<int, QList<Isaret>> yeni, yeniBolumNotlari;
    if (!kimlik_.isEmpty())
        for (const Isaret& i : std::as_const(isaretler_))
            if (i.kitap == kimlik_ && i.bolum >= 0 && (i.tur != TUR_BOLUM || i.notlu()))
                (i.tur == TUR_BOLUM ? yeniBolumNotlari : yeni)[i.bolum].append(i);
    // Sayılmış ama yüklü olmayan bölümün 📓'leri değişti: yeniden sayılır (P41c; yüklü bölüm yeniden dizilir).
    bool sayilacak = false;
    QSet<int> degisen(bolumIsaretleri_.keyBegin(), bolumIsaretleri_.keyEnd());
    for (auto it = yeni.cbegin(); it != yeni.cend(); ++it)
        degisen.insert(it.key());
    for (auto it = bolumNotlari_.cbegin(); it != bolumNotlari_.cend(); ++it)
        degisen.insert(it.key());
    for (auto it = yeniBolumNotlari.cbegin(); it != yeniBolumNotlari.cend(); ++it)
        degisen.insert(it.key());
    for (const int b : std::as_const(degisen))
        if (!bolumler_.contains(b) && sayilar_.value(b, -1) >= 0
            && (notImzasi(bolumIsaretleri_.value(b)) != notImzasi(yeni.value(b))
                || bolumNotlari_.contains(b) != yeniBolumNotlari.contains(b))) {
            yenidenSayilacak_.insert(b);
            sayilacak = true;
        }
    bolumIsaretleri_ = yeni;
    // Bölüm notları (notlu olanlar) çapalanmaz, çizilmez: yalnız başlıktaki 📓 (P42).
    const bool bolumNotuDegisti = bolumNotlari_ != yeniBolumNotlari;
    bolumNotlari_ = yeniBolumNotlari;

    QSet<int> bolumler(capalar_.keyBegin(), capalar_.keyEnd());
    for (auto it = yeni.cbegin(); it != yeni.cend(); ++it)
        bolumler.insert(it.key());
    for (const int b : std::as_const(bolumler)) {
        if (capaGuncel(b))
            continue;
        const QList<Isaret> girdi = yeni.value(b);
        const CapaP eski = capalar_.value(b);
        if (!okunanBolum(b) || girdi.isEmpty()) {
            capaKoy(b, nullptr);   // yüklü değil (yüklenince çapalanır) ya da işaret kalmadı
            continue;
        }
        if (eski) {
            // İş sürerken değişmeyen işaretlerin çözümü kalır (titreme yok); silinen ya da değişen hemen kalkar. Yalnız
            // güncelleme zamanı değişen işaret değişmiş sayılmaz: kendi yazımın onayı (iyimserde GUI saati, kayıtta HLC
            // damgası) vurguyu bir an silmez (Görev 9, A2-17).
            QHash<QString, Isaret> eskiGirdi;
            for (const Isaret& i : eski->girdi)
                eskiGirdi.insert(i.anahtar, i);
            QSet<QString> ayni;
            for (const Isaret& i : girdi) {
                const auto e = eskiGirdi.constFind(i.anahtar);
                if (e == eskiGirdi.cend())
                    continue;
                Isaret zamansiz = *e;
                zamansiz.guncelleme = i.guncelleme;
                if (zamansiz == i)
                    ayni.insert(i.anahtar);
            }
            auto gecici = std::make_shared<Capa>();
            gecici->girdi = eski->girdi;
            gecici->gecici = true;
            for (const CozulmusIsaret& c : eski->cozulmus)
                if (ayni.contains(c.anahtar))
                    gecici->cozulmus.append(c);
            capaKoy(b, gecici);
        }
        capalaBaslat(b);
    }
    if (bolumNotuDegisti) {
        emit isaretlerDegisti();   // 📓'ün adı (notun ilk satırı)
        notlarDegistiMi();
    }
    if (sayilacak)
        sayimiSurdur();
}

void OkuyucuDenetleyici::capaKoy(int bolum, CapaP capa)
{
    const CapaP eski = capalar_.value(bolum);
    const QList<CozulmusIsaret> once = eski ? eski->cozulmus : QList<CozulmusIsaret>();
    if (capa)
        capalar_.insert(bolum, capa);
    else
        capalar_.remove(bolum);
    // Kaydı beklenen taslaklar kaydın çapası gelince kalkar (aynı nokta: dizgi yok).
    bool taslakKalkti = false;
    for (auto t = notTaslaklari_.begin(); t != notTaslaklari_.end();) {
        if (t->kayitBekleniyor && t->bolum == bolum && kayitCapada(bolum, t.key())) {
            t = notTaslaklari_.erase(t);
            taslakKalkti = true;
        } else {
            ++t;
        }
    }
    // Not yazısı ya da bölüm notu değişince de (📓'ün varlığı ve adı; çözülmüş aralıklar aynı kalsa da).
    if (taslakKalkti || once != (capa ? capa->cozulmus : QList<CozulmusIsaret>())
        || (eski ? eski->girdi : QList<Isaret>()) != (capa ? capa->girdi : QList<Isaret>()))
        emit isaretlerDegisti();
    notlarDegistiMi();
}

void OkuyucuDenetleyici::capalaBaslat(int bolum)
{
    if (capalaniyor_.contains(bolum))
        return;   // bitince girdi karşılaştırılır, değiştiyse yeniden başlar
    const OkunanBolumP v = okunanBolum(bolum);
    const QList<Isaret> girdi = bolumIsaretleri_.value(bolum);
    if (!v || girdi.isEmpty())
        return;
    capalaniyor_.insert(bolum);
    ++capalamaSayisi_;
    const quint64 nesil = capaNesli_;
    const std::shared_ptr<const Bolum> metin = v->bolum;
    const Iptal iptal = iptal_;
    auto is = QtConcurrent::run(havuz(Havuz::Capa), [metin, girdi, iptal] {
        const SurenIs suren;
        return iptalMi(iptal) ? QList<CozulmusIsaret>() : capala(metin->metin, girdi);
    });
    isEkle(QFuture<void>(is));
    is.then(this, [this, nesil, bolum, girdi](const QList<CozulmusIsaret>& cozulmus) {
        if (nesil != capaNesli_ || kapaniyor)
            return;   // kitap kapandı ya da değişti; kapanışta sonuç iptal edilmiş olabilir
        capalaniyor_.remove(bolum);
        if (girdi == bolumIsaretleri_.value(bolum)) {
            capaKoy(bolum, std::make_shared<const Capa>(Capa{girdi, cozulmus}));
        } else if (!okunanBolum(bolum)) {
            capaKoy(bolum, nullptr);
        } else {
            capalaBaslat(bolum);   // iş sürerken işaretler yine değişti
        }
    });
}

QList<Isaret> OkuyucuDenetleyici::capalananlar(int bolum) const
{
    const CapaP c = capalar_.value(bolum);
    return c ? c->girdi : QList<Isaret>();
}

QList<CozulmusIsaret> OkuyucuDenetleyici::cozulmusIsaretler(int bolum) const
{
    const CapaP c = capalar_.value(bolum);
    return c ? c->cozulmus : QList<CozulmusIsaret>();
}

QList<VurguCizimi> OkuyucuDenetleyici::vurgular(const OkunanBolumP& v, int alt) const
{
    const int b = v->sira;
    const CapaP capa = capalar_.value(b);
    if (!capa || capa->cozulmus.isEmpty())
        return {};
    const bool koyu = tema_->okumaKoyu();
    const std::pair<int, int> anahtar{b, alt};
    const auto it = vurguOnbellegi_.constFind(anahtar);
    if (it != vurguOnbellegi_.cend() && it->bolum == v && it->capa == capa && it->koyu == koyu)
        return it->vurgular;
    const EkranSayfasi& s = v->sayfalar.at(alt);
    QList<VurguCizimi> sonuc;
    for (const CozulmusIsaret& c : capa->cozulmus) {
        if (metinBoyanmaz(c.tur, c.renk))
            continue;   // "Not al" metni boyamaz (§7.1): yalnız 📓
        const bool altCizgi = c.tur == TUR_ALT_CIZGI;
        QList<qreal> tabanlar;
        const QList<QRectF> r = s.araliginDikdortgenleri(c.bas, c.son, altCizgi ? &tabanlar : nullptr);
        if (r.isEmpty())
            continue;
        const QColor renk = renkCoz(c.renk, koyu);
        for (qsizetype i = 0; i < r.size(); ++i) {
            VurguCizimi z;
            z.renk = renk;
            z.altCizgi = altCizgi;
            // Android drawRange: alt çizgi taban çizgisinin 3 px altında, 2 px kalınlığında (çizginin ortası).
            z.kutu = altCizgi ? QRectF(r[i].left(), tabanlar[i] + 3 - 1, r[i].width(), 2) : r[i];
            z.satir = r[i];
            sonuc.append(z);
        }
    }
    vurguOnbellegi_.insert(anahtar, VurguOnbellegi{v, capa, koyu, sonuc});
    return sonuc;
}

// ---- Seçim ----

void OkuyucuDenetleyici::secimAyarla(int bolum, int bas, int son, bool genislet)
{
    const OkunanBolumP v = okunanBolum(bolum);
    if (!v || !gorunen_) {
        secimTemizle();
        return;
    }
    if (bas > son)
        std::swap(bas, son);
    const Bolum& b = *v->bolum;
    const QString& metin = b.metin;
    bas = std::clamp(bas, 0, int(metin.size()));
    son = std::clamp(son, bas, int(metin.size()));
    if (son <= bas) {
        secimTemizle();
        return;
    }
    // Uçlar kelime içindeyse kelimenin sınırına (yumuşak tireli ve satır sonunda bölünmüş kelime bütün).
    if (genislet) {
        if (const auto k = kelimeDokunusu(b, {}, bas))
            bas = std::min(bas, k->bas);
        if (const auto k = kelimeDokunusu(b, {}, son - 1))
            son = std::max(son, k->son);
    }
    // Gösterilen sayfaların (aynı bölümde) dışı kırpılır.
    int alt = INT_MAX, ust = INT_MIN;
    for (int sira : {sira_, sira_ + 1}) {
        if (sira == sira_ + 1 && !ciftSayfa())
            break;
        const SayfaVerisi sv = sayfaVerisi(sira);
        if (!sv || sv.bolum->sira != bolum)
            continue;
        alt = std::min(alt, sv.sayfa().hamBas);
        ust = std::max(ust, sv.sayfa().hamSon);
    }
    bas = std::max(bas, alt);
    son = std::min(son, ust);
    const auto bosluk = [&](int i) { return metin.at(i).isSpace() || metin.at(i).unicode() == 0x00AD; };
    while (bas < son && bosluk(bas))
        ++bas;
    while (son > bas && bosluk(son - 1))
        --son;
    if (son <= bas) {
        secimTemizle();
        return;
    }
    if (secim_.bolum == bolum && secim_.bas == bas && secim_.son == son)
        return;
    secim_ = BolumAraligi{bolum, bas, son};
    emit secimDegisti();
}

void OkuyucuDenetleyici::secimTemizle()
{
    if (secim_.bolum < 0)
        return;
    secim_ = {};
    emit secimDegisti();
}

std::optional<int> OkuyucuDenetleyici::secimSirasi() const
{
    if (secim_.bolum < 0 || !gorunen_)
        return std::nullopt;
    for (int sira : {sira_, sira_ + 1}) {
        if (sira == sira_ + 1 && !ciftSayfa())
            break;
        const SayfaVerisi sv = sayfaVerisi(sira);
        if (sv && sv.bolum->sira == secim_.bolum && !sv.secim.isEmpty())
            return sira;
    }
    return std::nullopt;
}

QVariantMap OkuyucuDenetleyici::secim() const
{
    const std::optional<int> sira = secimSirasi();
    const OkunanBolumP v = okunanBolum(secim_.bolum);
    if (!sira || !v)
        return {};
    QRectF sinir;
    for (const QRectF& r : sayfaVerisi(*sira).secim)
        sinir = sinir.isNull() ? r : sinir.united(r);
    const QString metin = v->bolum->metin.mid(secim_.bas, secim_.son - secim_.bas).remove(QChar(0x00AD));
    // Kopya (A2 I1, Android `kopyaMetni`): eklenen kitapta blok ve hücre sınırlarına ayraç; öbür kitaplarda metnin aynısı.
    const bool eklenen = yapi_ && yapi_->kitap.bicim == Bicim::Kitaplarim;
    const QString kopya = eklenen ? secimGosterimi(*v->bolum, secim_.bas, secim_.son).remove(QChar(0x00AD)) : metin;
    return QVariantMap{{QStringLiteral("bolum"), secim_.bolum}, {QStringLiteral("bas"), secim_.bas},
                       {QStringLiteral("son"), secim_.son},     {QStringLiteral("metin"), metin},
                       {QStringLiteral("kopya"), kopya},
                       {QStringLiteral("sira"), *sira},        {QStringLiteral("sinir"), sinir}};
}

QVariantMap OkuyucuDenetleyici::dokunusHaritasi(const KelimeDokunusu& d, int bolum, const QRectF& sinir) const
{
    // Herkul anlamı yalnız Risale'de gösterilir (Android HerkulBookReader).
    const bool risale = koleksiyon() == QLatin1String("risale");
    return QVariantMap{{QStringLiteral("kelime"), d.kelime},
                       {QStringLiteral("bolum"), bolum},
                       {QStringLiteral("bas"), d.bas},
                       {QStringLiteral("son"), d.son},
                       {QStringLiteral("baglam"), d.baglam},
                       {QStringLiteral("baglamOfseti"), d.baglamOfseti},
                       {QStringLiteral("anlam"), risale ? d.anlam : QString()},
                       {QStringLiteral("konumJson"), konumJsonu(bolum, d.bas)},
                       {QStringLiteral("sinir"), sinir}};
}

QVariantMap OkuyucuDenetleyici::secimDokunusu() const
{
    const std::optional<int> sira = secimSirasi();
    const OkunanBolumP v = okunanBolum(secim_.bolum);
    if (!sira || !v)
        return {};
    const SayfaVerisi sv = sayfaVerisi(*sira);
    const std::optional<KelimeDokunusu> d =
        kelam::secimDokunusu(*v->bolum, sv.sayfa().etkinler, secim_.bas, secim_.son);
    if (!d)
        return {};
    QRectF sinir;
    for (const QRectF& r : sv.secim)
        sinir = sinir.isNull() ? r : sinir.united(r);
    return dokunusHaritasi(*d, secim_.bolum, sinir);
}

// ---- Yer imleri ----

void OkuyucuDenetleyici::yerImleriAyarla(const QList<YerImi>& yerImleri)
{
    if (yerImleri == yerImleri_)
        return;
    yerImleri_ = yerImleri;
    yerIminiGuncelle(true);
}

void OkuyucuDenetleyici::yerIminiGuncelle(bool listeDegisti)
{
    QString yeni;
    if (gorunen_ && !kimlik_.isEmpty()) {
        // Karar 5: gösterilen ekran sayfasında (çiftte iki sayfada) [hamBas, hamSon) içinde karakteri olan, aynı
        // bölümdeki ilk yer imi.
        const int son = ciftSayfa() ? std::min(alt_ + 1, int(gorunen_->sayfalar.size()) - 1) : alt_;
        for (const YerImi& y : std::as_const(yerImleri_)) {
            const std::optional<int> k = y.karakter();
            if (y.kitap != kimlik_ || y.bolum != bolum_ || !k)
                continue;
            for (int i = alt_; i <= son && yeni.isEmpty(); ++i) {
                const EkranSayfasi& s = gorunen_->sayfalar.at(i);
                if (*k >= s.hamBas && *k < s.hamSon)
                    yeni = y.anahtar;
            }
            if (!yeni.isEmpty())
                break;
        }
    }
    if (yeni == yerImi_ && !listeDegisti)
        return;
    yerImi_ = yeni;
    emit yerImiDegisti();
}

QVariantList OkuyucuDenetleyici::yerImleriListesi() const
{
    QList<const YerImi*> l;
    for (const YerImi& y : yerImleri_)
        if (y.kitap == kimlik_)
            l.append(&y);
    std::stable_sort(l.begin(), l.end(), [](const YerImi* a, const YerImi* b) {
        return std::pair(a->bolum, a->karakter().value_or(0)) < std::pair(b->bolum, b->karakter().value_or(0));
    });
    QVariantList sonuc;
    for (const YerImi* y : std::as_const(l)) {
        const QString bolumBasligi =
            yapi_ && y->bolum >= 0 && y->bolum < yapi_->bolumler.size() ? yapi_->bolumler[y->bolum].baslik : QString();
        sonuc << QVariantMap{{QStringLiteral("anahtar"), y->anahtar},
                             {QStringLiteral("baslik"), y->baslik},
                             {QStringLiteral("bolumBasligi"), bolumBasligi},
                             {QStringLiteral("tarih"), QDateTime::fromMSecsSinceEpoch(y->olusturma)}};
    }
    return sonuc;
}

void OkuyucuDenetleyici::yerImineGit(const QString& anahtar)
{
    for (const YerImi& y : std::as_const(yerImleri_)) {
        if (y.anahtar != anahtar || y.kitap != kimlik_)
            continue;
        if (const std::optional<int> k = y.karakter()) {
            konumaGit(y.bolum, *k);
        } else if (yapi_) {
            hedefKonumu_ = y.konumJson.value_or(QString());
            git(Hedef{Hedef::Konum, y.bolum, 0, 0});
        }
        return;
    }
}

QVariantList OkuyucuDenetleyici::sayfaVurgulari(int sira) const
{
    const SayfaVerisi v = sayfaVerisi(sira);
    if (!v)
        return {};
    const CapaP capa = capalar_.value(v.bolum->sira);
    if (!capa)
        return {};
    QList<CozulmusIsaret> l = capa->cozulmus;
    std::stable_sort(l.begin(), l.end(), [](const CozulmusIsaret& a, const CozulmusIsaret& b) {
        return std::pair(a.bas, a.son) < std::pair(b.bas, b.son);
    });
    QVariantList sonuc;
    for (const CozulmusIsaret& c : std::as_const(l)) {
        if (metinBoyanmaz(c.tur, c.renk))
            continue;
        const QList<QRectF> r = v.sayfa().araliginDikdortgenleri(c.bas, c.son);
        if (!r.isEmpty())
            sonuc << QVariantMap{{QStringLiteral("anahtar"), c.anahtar}, {QStringLiteral("sinir"), r.first()}};
    }
    return sonuc;
}

} // namespace kelam

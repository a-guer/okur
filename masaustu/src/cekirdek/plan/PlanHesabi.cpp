#include "cekirdek/plan/PlanHesabi.h"

#include "cekirdek/konum/CapaCozucu.h"
#include "cekirdek/konum/JsonAlani.h"
#include "cekirdek/konum/Konum.h"
#include "cekirdek/kulliyat/Kulliyat.h"

#include <QCollator>
#include <QJsonDocument>
#include <QLocale>
#include <QLoggingCategory>
#include <QMutex>
#include <QTime>

#include <algorithm>
#include <atomic>
#include <cmath>

Q_LOGGING_CATEGORY(lcPlanHesabi, "kelam.plan.hesap")

namespace kelam {

namespace {

// ReadingPlanEvaluator.MAX_IN_PROGRESS_FRACTION
constexpr double EN_COK_SURUYOR = 0.99;

thread_local quint64 buIsParcacigi = 0;
std::atomic<quint64> toplam{0};

OkumaYeri hedef(const PlanGunu& g) { return {g.bolum, g.hedefOfset()}; }

QList<PlanGunu> siraliGunler(QList<PlanGunu> gunler)
{
    std::stable_sort(gunler.begin(), gunler.end(), [](const PlanGunu& a, const PlanGunu& b) { return a.gun < b.gun; });
    return gunler;
}

// fractionBetween'in bölüm uzunlukları: kitabın gerçek uzunluğu (verildiyse ve > 0), yoksa textLength > 0 olan
// günlerden (aynı bölümde sonuncusu, Kotlin toMap), yoksa onların ortalaması.
struct BolumUzunluklari {
    QHash<int, double> bilinen;
    double yedek = 1;
    GercekBolumUzunlugu gercek;

    explicit BolumUzunluklari(const QList<PlanGunu>& gunler, GercekBolumUzunlugu gercekUzunluk = {})
        : gercek(std::move(gercekUzunluk))
    {
        for (const PlanGunu& g : gunler)
            if (const int u = g.bolumUzunlugu(); u > 0)
                bilinen.insert(g.bolum, u);
        if (!bilinen.isEmpty()) {
            double t = 0;
            for (const double u : std::as_const(bilinen))
                t += u;
            yedek = t / double(bilinen.size());
        }
    }
    double uzunluk(int bolum) const
    {
        if (gercek)
            if (const auto u = gercek(bolum); u && *u > 0)
                return *u;
        return bilinen.value(bolum, yedek);
    }
    // bas.bolum'ün başından y'ye (y.bolum ≥ bas.bolum): kitap başından uzaklıkların farkı aynıdır, ama bas'tan önceki
    // bölümlerin (gerçek uzunlukta külliyattan okunan) uzunluğu gerekmez.
    double mesafe(const OkumaYeri& y, int ilkBolum = 0) const
    {
        double once = 0;
        for (int i = ilkBolum; i < y.bolum; ++i)
            once += uzunluk(i);
        return once + std::min(double(y.ofset), uzunluk(y.bolum));
    }
};

double kesirArasi(const QList<PlanGunu>& gunler, const OkumaYeri& from, const OkumaYeri& to, const OkumaYeri& gercek,
                  const GercekBolumUzunlugu& gercekUzunluk)
{
    if (to <= from)
        return 1;
    if (gercek <= from)
        return 0;
    const BolumUzunluklari u(gunler, gercekUzunluk);
    const int ilk = from.bolum;   // to > from ve gercek > from: ikisi de from.bolum'de ya da sonra
    const double aralik = u.mesafe(to, ilk) - u.mesafe(from, ilk);
    if (aralik <= 0)
        return 1;
    return std::clamp((u.mesafe(gercek, ilk) - u.mesafe(from, ilk)) / aralik, 0.0, EN_COK_SURUYOR);
}

QLocale turkce() { return QLocale(QLocale::Turkish, QLocale::Turkey); }

QCollator turkceSiralayici()
{
    QCollator c(turkce());
    c.setCaseSensitivity(Qt::CaseInsensitive);
    c.setNumericMode(true);   // PlanAlici::planlar ile aynı sıra
    return c;
}

int yuvarla(double d) { return int(std::lround(d)); }

const QStringList GUN_ADLARI = {QStringLiteral("Pzt"), QStringLiteral("Sal"), QStringLiteral("Çar"),
                                QStringLiteral("Per"), QStringLiteral("Cum"), QStringLiteral("Cmt"),
                                QStringLiteral("Paz")};

double halkaKesri(const PlanDurumu& d)
{
    switch (d.tur) {
    case PlanDurumTuru::Tamam:
        return 1;
    case PlanDurumTuru::Suruyor:
        return std::clamp(d.kesir, 0.0, 1.0);
    case PlanDurumTuru::Geride:
    case PlanDurumTuru::Baslamadi:
        return 0;
    }
    return 0;
}

// Bir planın okuma günündeki hâli ve ekran sayıları.
struct PlanHali {
    const OkumaPlani* plan = nullptr;
    const SayfaBilgisi* sayfa = nullptr;   // külliyatta yoksa boş
    QList<PlanGunu> gunler;                 // gun sırasıyla, ulaşılabilir
    std::optional<OkumaYeri> gercek;
    std::optional<PlanGunu> bugunku;
    PlanDurumu durum;
    // Aralık: bugünkü gün (plan bittiyse son gün) ve bir öncekinin hedefi (ilk günde kitap başı).
    OkumaYeri onceki, referans, son;
    bool sayfali = false;   // gereken her yerin basılı sayfa numarası var
    int bas = 0, bitis = 0, hedefSayfa = 0, okunan = 0;   // sayfalıysa s(); değilse kitap yüzdesi (bas/bitis)

    std::optional<int> s(const OkumaYeri& y) const
    {
        if (!sayfa || !sayfa->basiliNo)
            return std::nullopt;
        return sayfa->basiliNo(y.bolum, y.ofset);
    }
    int yuzde(const OkumaYeri& y) const
    {
        const double tum = mesafe(gunler, son);
        return tum > 0 ? std::clamp(yuvarla(100 * mesafe(gunler, y) / tum), 0, 100) : 0;
    }
    bool atamaVar() const { return bugunku.has_value(); }
};

PlanHali planHali(const OkumaPlani& p, const QHash<QString, KitapDurumu>& kitaplar,
                  const QHash<QString, SayfaBilgisi>& sayfalar, const QDate& gun)
{
    PlanHali h;
    h.plan = &p;
    const auto sb = sayfalar.constFind(p.kitap);
    h.sayfa = sb != sayfalar.cend() ? &sb.value() : nullptr;
    h.gunler = siraliGunler(p.gunler);
    if (h.sayfa && h.sayfa->sonSayfaBasi)
        h.gunler = ulasilabilir(h.gunler, h.sayfa->sonSayfaBasi);
    if (const auto k = kitaplar.constFind(p.kitap); k != kitaplar.cend())
        h.gercek = gercekYer(k->konumJson);
    h.bugunku = bugununGunu(h.gunler, gun);
    h.durum = degerlendir(h.gunler, gun, h.gercek, h.sayfa ? h.sayfa->bolumUzunlugu : GercekBolumUzunlugu{});
    if (h.gunler.isEmpty())
        return h;

    int i = int(h.gunler.size()) - 1;
    if (h.bugunku)
        for (int j = 0; j < h.gunler.size(); ++j)
            if (h.gunler.at(j).gun == h.bugunku->gun) {
                i = j;
                break;
            }
    h.referans = hedef(h.gunler.at(i));
    h.onceki = i > 0 ? hedef(h.gunler.at(i - 1)) : OkumaYeri{};
    h.son = hedef(h.gunler.last());

    const auto sBas = h.s(h.onceki), sRef = h.s(h.referans), sSon = h.s(h.son), sKitap = h.s(OkumaYeri{});
    const std::optional<int> sGercek = h.gercek ? h.s(*h.gercek) : std::optional<int>(0);
    h.sayfali = sBas && sRef && sSon && sKitap && sGercek;
    if (h.sayfali) {
        h.bas = *sBas;
        h.bitis = *sRef;
        h.hedefSayfa = std::max(1, h.bitis - h.bas);
        // Geride: halka boş (kesir 0), sayaç da 0 — bitmiş plan son günün aralığını gösterirken gerçek o aralığın
        // içinde olsa bile "18/30" yazılmaz (denetleyici, Task 10 düzeltme 4).
        h.okunan = h.durum.tur == PlanDurumTuru::Tamam ? h.hedefSayfa
                   : h.durum.tur == PlanDurumTuru::Geride || !h.gercek
                       ? 0
                       : std::clamp(*sGercek - h.bas, 0, h.hedefSayfa);
    } else {
        h.bas = h.yuzde(h.onceki);
        h.bitis = h.yuzde(h.referans);
    }
    return h;
}

QString tempo(const PlanHali& h)
{
    if (h.durum.tur == PlanDurumTuru::Geride)
        return QStringLiteral("%1 gün geride").arg(h.durum.gerideGun);
    const int n = int(h.gunler.size());
    if (!h.sayfali || n == 0)
        return QStringLiteral("%1 günlük plan").arg(n);
    QList<QDate> tarihler;
    for (const PlanGunu& g : h.gunler)
        tarihler << g.tarih;
    std::sort(tarihler.begin(), tarihler.end());
    bool ardisik = true;
    for (int i = 1; i < tarihler.size() && ardisik; ++i)
        ardisik = tarihler.at(i - 1).daysTo(tarihler.at(i)) == 1;
    if (ardisik) {
        const int sayfa = *h.s(h.son) - *h.s(OkumaYeri{});
        return QStringLiteral("günde %1 s.").arg(yuvarla(double(sayfa) / n));
    }
    const qint64 takvim = tarihler.first().daysTo(tarihler.last()) + 1;
    return QStringLiteral("haftada %1 gün").arg(yuvarla(7.0 * n / double(takvim)));
}

} // namespace

QDate okumaGunu(const QDateTime& simdi)
{
    return simdi.time() >= QTime(DEVIR_SAATI, 0) ? simdi.date().addDays(1) : simdi.date();
}

std::optional<OkumaYeri> gercekYer(const QString& konumJson)
{
    if (CapaCozucu::bos(konumJson))
        return std::nullopt;
    const QJsonDocument d = QJsonDocument::fromJson(konumJson.toUtf8());
    if (!d.isObject())
        return std::nullopt;
    const QJsonObject o = d.object();
    if (json::optString(o, QStringLiteral("type")) == QLatin1String("lumi_reader_position")) {
        const int bolum = json::optInt(o, QStringLiteral("chapterIndex"), -1);
        if (bolum < 0)
            return std::nullopt;
        return OkumaYeri{bolum, std::max(0, json::optInt(o, QStringLiteral("characterOffset"), -1))};
    }
    if (!o.contains(QStringLiteral("exact")))
        return std::nullopt;
    const QString href = json::optString(o, QStringLiteral("href"));
    if (CapaCozucu::bos(href))
        return std::nullopt;
    const auto bolum = konum::hreftenBolum(href);
    if (!bolum)
        return std::nullopt;
    const int ofset = json::optInt(o, QStringLiteral("textPosition"), -1);
    if (ofset < 0)
        return std::nullopt;
    return OkumaYeri{*bolum, ofset};
}

int sayfasizBolumSonu(const QList<int>& blokBaslari, int uzunluk)
{
    int hedef = 0;
    for (const int bas : blokBaslari)
        if (bas <= uzunluk - EKRAN_PAYI)
            hedef = std::max(hedef, bas);
    return hedef;
}

QList<PlanGunu> ulasilabilir(const QList<PlanGunu>& gunler,
                             const std::function<std::optional<int>(int bolum)>& sonSayfaBasi)
{
    QList<PlanGunu> sonuc;
    sonuc.reserve(gunler.size());
    for (const PlanGunu& g : gunler) {
        const int uzunluk = g.bolumUzunlugu();
        if (uzunluk <= 0 || g.hedefOfset() < uzunluk || !sonSayfaBasi) {
            sonuc << g;
            continue;
        }
        const auto bas = sonSayfaBasi(g.bolum);
        if (!bas) {
            sonuc << g;
            continue;
        }
        PlanGunu yeni = g;
        yeni.konum.insert(QStringLiteral("textPosition"), *bas);
        sonuc << yeni;
    }
    return sonuc;
}

std::optional<PlanGunu> bugununGunu(const QList<PlanGunu>& gunler, const QDate& gun)
{
    const QList<PlanGunu> sirali = siraliGunler(gunler);
    if (sirali.isEmpty())
        return std::nullopt;
    if (gun < sirali.first().tarih)
        return sirali.first();
    for (const PlanGunu& g : sirali)
        if (g.tarih == gun)
            return g;
    return std::nullopt;
}

PlanDurumu degerlendir(const QList<PlanGunu>& gunler, const QDate& gun, const std::optional<OkumaYeri>& gercek,
                       const GercekBolumUzunlugu& gercekUzunluk)
{
    if (gunler.isEmpty() || !gercek)
        return {PlanDurumTuru::Baslamadi, 0, 0};
    const QList<PlanGunu> sirali = siraliGunler(gunler);
    std::optional<OkumaYeri> gecikmis;   // geçmiş günlerin sonuncusunun hedefi
    int geride = 0;
    for (const PlanGunu& g : sirali)
        if (g.tarih < gun) {
            gecikmis = hedef(g);
            if (hedef(g) > *gercek)
                ++geride;
        }
    if (geride > 0)
        return {PlanDurumTuru::Geride, 0, geride};
    const auto bugun = bugununGunu(sirali, gun);
    if (!bugun)
        return {PlanDurumTuru::Tamam, 1, 0};
    const OkumaYeri bugunHedef = hedef(*bugun);
    if (*gercek >= bugunHedef)
        return {PlanDurumTuru::Tamam, 1, 0};
    return {PlanDurumTuru::Suruyor,
            kesirArasi(sirali, gecikmis.value_or(OkumaYeri{}), bugunHedef, *gercek, gercekUzunluk), 0};
}

double mesafe(const QList<PlanGunu>& gunler, const OkumaYeri& y)
{
    return BolumUzunluklari(gunler).mesafe(y);
}

bool bugunTamam(const QList<PlanGunDurumu>& planlar)
{
    bool bugunAtanan = false, hepsi = true;
    for (const PlanGunDurumu& p : planlar)
        if (p.atamaVar) {
            bugunAtanan = bugunAtanan || p.bugunAtanmis;
            hepsi = hepsi && p.durum.tur == PlanDurumTuru::Tamam;
        }
    return bugunAtanan && hepsi;
}

double bugunBuyume(const QList<PlanGunDurumu>& planlar)
{
    double toplamBuyume = 0;
    int sayi = 0;
    for (const PlanGunDurumu& p : planlar)
        if (p.atamaVar) {
            toplamBuyume += halkaKesri(p.durum);
            ++sayi;
        }
    return sayi > 0 ? toplamBuyume / sayi : 0;
}

QString sayiEki(qint64 sayi, bool ayrilma)
{
    // Son sözcük → (yönelme, ayrılma).
    struct Ek {
        const char16_t* yonelme;
        const char16_t* ayrilma;
    };
    static constexpr Ek BIRLER[] = {{u"a", u"dan"},  {u"e", u"den"},  {u"ye", u"den"}, {u"e", u"ten"},
                                    {u"e", u"ten"},  {u"e", u"ten"},  {u"ya", u"dan"}, {u"ye", u"den"},
                                    {u"e", u"den"},  {u"a", u"dan"}};   // sıfır, bir … dokuz
    static constexpr Ek ONLAR[] = {{u"", u""},      {u"a", u"dan"},  {u"ye", u"den"}, {u"a", u"dan"},
                                   {u"a", u"tan"},  {u"ye", u"den"}, {u"a", u"tan"},  {u"e", u"ten"},
                                   {u"e", u"den"},  {u"a", u"dan"}};   // —, on, yirmi … doksan
    static constexpr Ek YUZ{u"e", u"den"}, BIN{u"e", u"den"}, MILYON{u"a", u"dan"};

    const quint64 n = sayi < 0 ? quint64(-(sayi + 1)) + 1 : quint64(sayi);
    Ek ek = BIRLER[0];
    if (n % 10 != 0)
        ek = BIRLER[n % 10];
    else if (n % 100 != 0)
        ek = ONLAR[(n / 10) % 10];
    else if (n % 1000 != 0)
        ek = YUZ;
    else if (n != 0 && (n / 1000) % 1000 != 0)
        ek = BIN;
    else if (n != 0)
        ek = MILYON;
    return QStringLiteral("'") + QString::fromUtf16(ayrilma ? ek.ayrilma : ek.yonelme);
}

std::optional<SayfaBilgisi> kulliyatSayfaBilgisi(std::shared_ptr<const Kulliyat> kulliyat, const QString& kitap)
{
    if (!kulliyat)
        return std::nullopt;
    struct Onbellek {
        std::shared_ptr<const Kulliyat> kulliyat;
        KitapBilgisi kitap;
        QList<BolumBilgisi> bolumler;
        QMutex kilit;
        QHash<int, std::shared_ptr<const Bolum>> yuklu;   // okunamayan bölüm boş göstericiyle

        std::shared_ptr<const Bolum> bolum(int sira)
        {
            if (sira < 0 || sira >= bolumler.size())
                return nullptr;
            QMutexLocker l(&kilit);
            if (const auto it = yuklu.constFind(sira); it != yuklu.cend())
                return *it;
            std::shared_ptr<const Bolum> b;
            try {
                b = std::make_shared<const Bolum>(kulliyat->bolum(kitap, sira));
            } catch (const std::exception& e) {
                qCWarning(lcPlanHesabi) << "Bölüm okunamadı:" << kitap.kimlik << sira << e.what();
            }
            yuklu.insert(sira, b);
            return b;
        }
    };
    auto o = std::make_shared<Onbellek>();
    o->kulliyat = std::move(kulliyat);
    try {
        const auto k = o->kulliyat->kitap(kitap);
        if (!k)
            return std::nullopt;
        o->kitap = *k;
        o->bolumler = o->kulliyat->bolumler(*k);
    } catch (const std::exception& e) {
        qCWarning(lcPlanHesabi) << "Kitap okunamadı:" << kitap << e.what();
        return std::nullopt;
    }

    SayfaBilgisi s;
    s.basiliNo = [o](int bolum, int ofset) -> std::optional<int> {
        const auto b = o->bolum(bolum);
        if (!b || b->sayfalar.isEmpty())
            return std::nullopt;
        return b->sayfalar.at(std::clamp(konum::sayfaSirasi(*b, ofset), 0, int(b->sayfalar.size()) - 1)).no;
    };
    s.sonSayfaBasi = [o](int bolum) -> std::optional<int> {
        const auto b = o->bolum(bolum);
        if (!b)
            return std::nullopt;
        // Basılı sayfası olmayan sayfa (sayfasız kitapta bölümün tek sayfası): sayfa başı bölüm başıdır;
        // sayfasizBolumSonu.
        for (auto sayfa = b->sayfalar.crbegin(); sayfa != b->sayfalar.crend(); ++sayfa) {
            QList<int> baslar;
            for (const QList<Blok>* bloklar : {&sayfa->bloklar, &sayfa->dipnotlar})
                for (const Blok& x : *bloklar)
                    baslar << x.bas();
            if (baslar.isEmpty())
                continue;
            if (!sayfa->no)
                return sayfasizBolumSonu(baslar, int(b->metin.size()));
            return *std::min_element(baslar.cbegin(), baslar.cend());
        }
        return std::nullopt;
    };
    s.bolumUzunlugu = [u = kulliyatBolumUzunlugu(o->kulliyat), kimlik = kitap](int bolum) { return u(kimlik, bolum); };
    s.bolumBasligi = [o](int bolum) {
        return bolum >= 0 && bolum < o->bolumler.size() ? o->bolumler.at(bolum).baslik.trimmed() : QString();
    };
    return s;
}

QList<PlanGunHali> planGunHalleri(const QList<OkumaPlani>& planlar, const QHash<QString, KitapDurumu>& kitaplar,
                                  const QHash<QString, SayfaBilgisi>& sayfalar, const QDate& gun)
{
    QList<PlanGunHali> sonuc;
    for (const OkumaPlani& p : planlar) {
        const PlanHali h = planHali(p, kitaplar, sayfalar, gun);
        PlanGunHali g;
        g.kitap = p.kitap;
        g.baslik = p.baslik;
        g.gun = PlanGunDurumu{h.atamaVar(), h.bugunku && h.bugunku->tarih == gun, h.durum};
        if (h.bugunku)
            g.gunNo = h.bugunku->gun;
        g.gunSayisi = int(h.gunler.size());
        g.baslangic = g.bitis = p.baslangic;
        if (!h.gunler.isEmpty()) {
            // Kotlin minByOrNull / maxByOrNull: eşitlerin ilki. h.gunler gun sırasıyla (kararlı).
            g.baslangic = h.gunler.first().tarih;
            const PlanGunu* son = &h.gunler.first();
            for (const PlanGunu& x : h.gunler)
                if (x.gun > son->gun)
                    son = &x;
            g.bitis = son->tarih;
        }
        sonuc << g;
    }
    return sonuc;
}

PlanGorunumu planGorunumu(const PlanVerisi& v, const QHash<QString, KitapDurumu>& kitaplar,
                          const QHash<QString, SayfaBilgisi>& sayfalar, const QDateTime& simdi)
{
    ++buIsParcacigi;
    ++toplam;

    QList<OkumaPlani> planlar = v.planlar;
    {
        const QCollator c = turkceSiralayici();
        std::stable_sort(planlar.begin(), planlar.end(), [&c](const OkumaPlani& a, const OkumaPlani& b) {
            const int k = c.compare(a.baslik, b.baslik);
            return k != 0 ? k < 0 : a.kitap < b.kitap;
        });
    }
    const QDate gun = okumaGunu(simdi);
    QList<PlanHali> haller;
    QList<PlanGunDurumu> gunDurumlari;
    for (const OkumaPlani& p : std::as_const(planlar)) {
        haller << planHali(p, kitaplar, sayfalar, gun);
        const PlanHali& h = haller.last();
        gunDurumlari << PlanGunDurumu{h.atamaVar(), h.bugunku && h.bugunku->tarih == gun, h.durum};
    }

    PlanGorunumu g;
    g.planVar = !haller.isEmpty();
    g.okumaGunu = gun;
    g.bugunAtama = std::any_of(gunDurumlari.cbegin(), gunDurumlari.cend(),
                               [](const PlanGunDurumu& d) { return d.atamaVar; });
    g.bugunBuyume = double(float(bugunBuyume(gunDurumlari)));
    g.bugunTamam = bugunTamam(gunDurumlari);

    // Etkin plan: bugün ataması olup bitmemiş ilki, yoksa ataması olan ilki, yoksa ilki.
    const auto atamali = [](const PlanHali& h) { return h.atamaVar(); };
    const auto bitmemis = [](const PlanHali& h) { return h.atamaVar() && h.durum.tur != PlanDurumTuru::Tamam; };
    auto etkin = std::find_if(haller.cbegin(), haller.cend(), bitmemis);
    if (etkin == haller.cend())
        etkin = std::find_if(haller.cbegin(), haller.cend(), atamali);
    if (etkin == haller.cend())
        etkin = haller.cbegin();

    // Başlık. Karar (denetleyici, Task 10 düzeltme 1): "hepsi tamam" yalnız bugün ataması olan planlar üzerinden
    // (bugunTamam'ın süzgeci; bitmiş ya da hiç açılmamış atamasız plan bozmaz). Değilse sayfalı, ataması olan
    // planların kalan sayfa toplamı > 0 ise "Bugün <Σ> sayfa daha"; toplam 0 ise (bitmemiş plan basılı sayfasız ya
    // da kalan sayfa içinde) etkin planın — artık ilk bitmemiş plan — kesriyle "Bugün %<max(1, round(100×(1−kesir)))>
    // daha". Sahte "Bugün 1 sayfa daha" yazılmaz.
    if (haller.isEmpty()) {
        g.baslik = QStringLiteral("Okuma planı yok");
    } else if (std::none_of(haller.cbegin(), haller.cend(), atamali)) {
        g.baslik = QStringLiteral("Bugün hedef yok");
    } else if (std::any_of(haller.cbegin(), haller.cend(),
                           [](const PlanHali& h) { return h.durum.tur == PlanDurumTuru::Geride; })) {
        int enCok = 0;
        for (const PlanHali& h : std::as_const(haller))
            if (h.durum.tur == PlanDurumTuru::Geride)
                enCok = std::max(enCok, h.durum.gerideGun);
        g.baslik = QStringLiteral("%1 gün geride").arg(enCok);
    } else if (std::none_of(haller.cbegin(), haller.cend(), bitmemis)) {
        g.baslik = QStringLiteral("Bugünkü okuma tamam");
    } else {
        int kalan = 0;
        for (const PlanHali& h : std::as_const(haller))
            if (bitmemis(h) && h.sayfali)
                kalan += h.hedefSayfa - h.okunan;
        if (kalan > 0)
            g.baslik = QStringLiteral("Bugün %1 sayfa daha").arg(kalan);
        else
            g.baslik = QStringLiteral("Bugün %") + QString::number(std::max(1, yuvarla(100 * (1 - halkaKesri(etkin->durum)))))
                       + QStringLiteral(" daha");
    }

    // Bugünkü hedef (etkin plan).
    if (!haller.isEmpty()) {
        const PlanHali& h = *etkin;
        g.baslaKitap = h.plan->kitap;
        g.basla = h.sayfa != nullptr;
        const QString bolumBasligi = h.sayfa && h.sayfa->bolumBasligi && !h.gunler.isEmpty()
                                         ? h.sayfa->bolumBasligi(h.referans.bolum)
                                         : QString();
        g.hedef.kitapSatiri = bolumBasligi.isEmpty() ? h.plan->baslik
                                                     : h.plan->baslik + QStringLiteral(" · ") + bolumBasligi;
        g.hedef.halka = halkaKesri(h.durum);
        if (!h.gunler.isEmpty()) {
            const QString onEk = h.sayfali ? QStringLiteral("s. ") : QStringLiteral("%");
            g.hedef.aralikSatiri = onEk + QString::number(h.bas) + sayiEki(h.bas, true) + u' ' + onEk
                                   + QString::number(h.bitis) + sayiEki(h.bitis, false);
        }
        g.hedef.halkaYazisi = h.sayfali ? QStringLiteral("%1/%2").arg(h.okunan).arg(h.hedefSayfa)
                                        : QStringLiteral("%") + QString::number(yuvarla(100 * g.hedef.halka));
        // Gün numarasına göre son günün tarihi (Android endDate: maxBy dayNumber); dosya sırası değil.
        const QDate bitis = h.gunler.isEmpty() ? h.plan->bitis() : h.gunler.last().tarih;
        g.hedef.bitisSatiri = QStringLiteral("Plan bitişi: ") + turkce().toString(bitis, QStringLiteral("d MMMM"));
    }

    // Hafta (okuma gününün haftası, Pzt–Paz).
    const bool bugunBitti = bugunTamam(gunDurumlari) || v.gunOzetleri.value(gun).tamam;
    const QDate pazartesi = gun.addDays(1 - gun.dayOfWeek());
    for (int i = 0; i < 7; ++i) {
        const QDate d = pazartesi.addDays(i);
        double buyume = 0;
        if (d == gun) {
            buyume = bugunBitti ? 1 : bugunBuyume(gunDurumlari);
        } else if (d < gun) {
            const auto oz = v.gunOzetleri.constFind(d);
            if (oz != v.gunOzetleri.cend())
                buyume = oz->tamam ? 1 : oz->buyume;
        }
        buyume = std::clamp(buyume, 0.0, 1.0);
        PlanGorunumu::Gun c;
        c.ad = GUN_ADLARI.at(i);
        c.dolu = buyume > 0;
        c.yukseklik = c.dolu ? yuvarla(6 + 90 * buyume) : 6;
        c.opaklik = d == gun && !bugunBitti ? 0.55 : 1;
        g.hafta << c;
    }

    // Seri (takvim günleri).
    const QDate bugun = simdi.date();
    const auto okundu = [&v](const QDate& d) { return v.okumaSureleri.value(d) > 0; };
    const bool bugunOkundu = okundu(bugun);
    for (QDate d = bugunOkundu ? bugun : bugun.addDays(-1); okundu(d); d = d.addDays(-1))
        ++g.seri;
    if (bugunOkundu)
        g.seriSatiri = QStringLiteral("Yarın da okursan %1 gün olur.").arg(g.seri + 1);
    else if (g.seri > 0)
        g.seriSatiri = QStringLiteral("Bugün de okursan %1 gün olur.").arg(g.seri + 1);
    else
        g.seriSatiri = QStringLiteral("Bugün okursan seri başlar.");

    // Plandaki kitaplar.
    for (const PlanHali& h : std::as_const(haller)) {
        PlanGorunumu::Kitap k;
        k.ad = h.plan->baslik;
        k.yuzde = h.gercek && !h.gunler.isEmpty() ? h.yuzde(*h.gercek) : 0;
        k.geride = h.durum.tur == PlanDurumTuru::Geride;
        k.tempo = tempo(h);
        g.kitaplar << k;
    }
    return g;
}

quint64 planHesabiSayaci() { return buIsParcacigi; }
quint64 toplamPlanHesabiSayaci() { return toplam.load(); }

} // namespace kelam

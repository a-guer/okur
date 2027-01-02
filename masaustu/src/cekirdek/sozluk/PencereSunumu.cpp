#include "cekirdek/sozluk/PencereSunumu.h"

#include "cekirdek/kitaplarim/KitapMetinleri.h"
#include "cekirdek/arama/Katlama.h"
#include "cekirdek/konum/Konum.h"
#include "cekirdek/kulliyat/Kulliyat.h"
#include "cekirdek/sozluk/Baglam.h"
#include "cekirdek/sozluk/Dokunus.h"
#include "cekirdek/sozluk/Ifade.h"

#include <QRegularExpression>
#include <QSet>

#include <algorithm>
#include <cstdlib>
#include <limits>
#include <tuple>

namespace kelam {

namespace {

const QString SITE_TDV = QStringLiteral("tdv");
const QString SITE_KUBBEALTI = QStringLiteral("kubbealti");
constexpr int KUBBEALTI_ANLAM_SAYISI = 3;
constexpr int ALINTI_ONCE = 3;    // kelimeden önceki en çok
constexpr int ALINTI_SONRA = 2;   // önünde kelime yoksa kelimeden sonraki en çok
constexpr int KART_YAN = 4;       // tekrar kartı alıntısı: bakılan kelimenin iki yanında en çok

bool bosluk(const QString& s)
{
    return s.trimmed().isEmpty();
}

// `uyan`ların yalnız ilki başa geçer (numaralar madde içindeki deyimde yeniden başlar); ötekilerin sırası değişmez.
template <typename L, typename U>
void ilkiOne(L& l, U uyan)
{
    if (const auto a = std::find_if(l.begin(), l.end(), uyan); a != l.end())
        std::rotate(l.begin(), a, a + 1);
}

// Tanımın örnekten önceki kısmı (ilk ":"e kadar).
QString kisaAnlam(const QString& metin)
{
    const qsizetype i = metin.indexOf(u':');
    return (i > 0 ? metin.left(i) : metin).trimmed();
}

// Sözlükte numarası olmayan anlam yerinin numarasını alır.
QString numarali(const KubbealtiAnlam& a, qsizetype yer)
{
    return QString::number(a.sira > 0 ? a.sira : int(yer) + 1) + QStringLiteral(". ") + a.metin;
}

PencereSatiri ileti(const QString& metin)
{
    PencereSatiri s;
    s.tur = PencereSatiri::Tur::Ileti;
    s.metin = metin;
    return s;
}

struct Kelime {
    int bas = 0, son = 0;
    QString metin;
};

QList<Kelime> kelimeler(const QString& metin)
{
    QList<Kelime> l;
    auto it = kelimeDeseni().globalMatch(metin);
    while (it.hasNext()) {
        const QRegularExpressionMatch m = it.next();
        l << Kelime{int(m.capturedStart()), int(m.capturedEnd()), m.captured()};
    }
    return l;
}

QString yonlendirmeMetni(const QString& yonlendiren)
{
    return yonlendiren.isEmpty() ? QString() : QStringLiteral("“") + yonlendiren + QStringLiteral("” başlığı bu maddeye gönderiyor.");
}

// Ayırt eden metin, zaten altındaki anlamda duruyorsa yazılmaz (telefonun altindaYoksa'sı).
QString altindaYoksa(const QString& ayirt, const QString& anlam)
{
    QStringView v(ayirt);
    while (v.endsWith(u'…') || v.endsWith(u' '))
        v.chop(1);
    return anlam.contains(v) ? QString() : ayirt;
}

// Cümledeki anlamı başka olan maddeler.
QList<PencereSatiri> baskaSatirlari(const BakSonucu& b)
{
    QList<PencereSatiri> l;
    const auto ekle = [&](const auto& madde, const QString& site) {
        if (!madde)
            return;
        PencereSatiri s;
        s.tur = PencereSatiri::Tur::BaskaAnlam;
        s.baslik = madde->baslik;
        s.site = site;
        s.maddeId = madde->id;
        s.ayirt = madde->ayirt;
        s.yonlendirme = yonlendirmeMetni(madde->yonlendiren);
        if (l.isEmpty())
            s.metin = ANLAMI_BASKA;
        l << s;
    };
    ekle(b.baskaTdv, SITE_TDV);
    ekle(b.baskaKubbealti, SITE_KUBBEALTI);
    return l;
}

// Öbekle aynı adlı öteki maddeler; gösterilen birincidir, adları aynı olduğundan sıra sayısıyla ayrılırlar.
QList<PencereSatiri> digerSatirlari(const BakSonucu& b)
{
    const auto kimlik = [](const auto& madde, const auto& baska) {
        return madde ? madde->id : baska ? baska->id : QString();
    };
    const QString tdv = kimlik(b.tdv, b.baskaTdv), kub = kimlik(b.kubbealti, b.baskaKubbealti);
    int tdvSirasi = tdv.isEmpty() ? 0 : 1, kubSirasi = kub.isEmpty() ? 0 : 1;
    QList<PencereSatiri> l;
    for (const DigerMadde& o : b.digerleri) {
        const bool tdvMi = o.site == SITE_TDV;
        if (o.id == (tdvMi ? tdv : kub)
            || std::any_of(l.cbegin(), l.cend(), [&](const PencereSatiri& s) { return s.site == o.site && s.maddeId == o.id; }))
            continue;   // aynı kayıt (site + id) bir kez
        PencereSatiri s;
        s.ayirt = o.ayirt;
        s.tur = PencereSatiri::Tur::DigerMadde;
        s.baslik = o.baslik;
        s.site = o.site;
        s.maddeId = o.id;
        s.adSirasi = tdvMi ? ++tdvSirasi : ++kubSirasi;
        l << s;
    }
    return l;
}

PencereSatiri kelimeBasligi(const QString& ad)
{
    PencereSatiri s;
    s.tur = PencereSatiri::Tur::KelimeBasligi;
    s.baslik = ad;
    return s;
}

BakSonucu kelimeSonucu(const KelimeMaddesi& m)
{
    BakSonucu s;
    s.kelime = m.soz;
    s.tdv = m.tdv;
    s.kubbealti = m.kubbealti;
    return s;
}

QString alinti(const QList<Kelime>& l, qsizetype bas, qsizetype son)
{
    QStringList parca;
    for (qsizetype i = bas; i < son; ++i)
        parca << l.at(i).metin;
    return QStringLiteral("“") + parca.join(u' ') + QStringLiteral("…”");
}

} // namespace

QString bicimSatiri(const KubbealtiBicim& b, std::optional<int> sira)
{
    QString metin = b.metin;
    if (sira) {
        static const QRegularExpression ANLAM(QStringLiteral("(?:^|(?<=[;.]) )(?=\\d\\. )"));
        QStringList anlamlar = metin.split(ANLAM, Qt::SkipEmptyParts);
        ilkiOne(anlamlar, [bas = QString::number(*sira) + QStringLiteral(". ")](const QString& a) { return a.startsWith(bas); });
        metin = anlamlar.join(u' ');
    }
    return b.baslik + QStringLiteral(": ") + metin;
}

QList<PencereSatiri> pencereSatirlari(const PencereDurumu& d, const QString& herkulAnlami, bool yalnizKubbealti,
                                      int tdvAcilis, int kubbealtiAcilis, bool obek,
                                      const QList<std::pair<int, int>>& kelimeAcilislari)
{
    if (d.tur == PencereDurumu::Tur::Sonuc && !d.sonuc.kelimeMaddeleri.isEmpty()) {
        PencereDurumu ust = d;
        if (d.sonuc.butun())
            ust.sonuc.ifade = ustBaslik(d.sonuc);
        ust.sonuc.kelimeMaddeleri.clear();
        if (!ust.sonuc.ustteMaddeVar())
            ust.tur = PencereDurumu::Tur::Bulunamadi;
        const QList<PencereSatiri> ustSatirlar = pencereSatirlari(ust, herkulAnlami, yalnizKubbealti, tdvAcilis, kubbealtiAcilis, obek);
        QList<PencereSatiri> altta;
        int kelimeSayisi = 0;
        bool basilanAltta = false;
        for (qsizetype i = 0; i < d.sonuc.kelimeMaddeleri.size(); ++i) {
            const KelimeMaddesi& m = d.sonuc.kelimeMaddeleri.at(i);
            if (yalnizKubbealti && !m.kubbealti)
                continue;
            ++kelimeSayisi;
            basilanAltta |= m.soz == d.sonuc.kelime.trimmed();
            altta << kelimeBasligi(m.soz);
            PencereDurumu kelime = d;
            kelime.sonuc = kelimeSonucu(m);
            const auto [tdvSayisi, kubSayisi] = kelimeAcilislari.value(i);
            for (PencereSatiri s : pencereSatirlari(kelime, {}, yalnizKubbealti, tdvSayisi, kubSayisi)) {
                if (s.tur == PencereSatiri::Tur::Kubbealti) {
                    s.site = SITE_KUBBEALTI;
                    s.maddeId = m.kubbealti->id;
                } else if (s.tur == PencereSatiri::Tur::Tdv || s.tur == PencereSatiri::Tur::IlgiliTdv) {
                    s.site = SITE_TDV;
                    s.maddeId = m.tdv->id;
                }
                altta << s;
            }
        }
        if (!yalnizKubbealti)
            return ustSatirlar + altta;
        if (altta.isEmpty())
            return ustSatirlar;
        if (d.sonuc.kubbealti)
            return QList<PencereSatiri>{kelimeBasligi(ustBaslik(d.sonuc))} + ustSatirlar + altta;
        return kelimeSayisi == 1 && basilanAltta ? altta.mid(1) : altta;
    }
    std::optional<PencereSatiri> herkul;
    if (!yalnizKubbealti && !bosluk(herkulAnlami)) {
        PencereSatiri s;
        s.tur = PencereSatiri::Tur::HerkulAnlami;
        s.metin = herkulAnlami;
        herkul = s;
    }
    const auto iletiyle = [&](const QString& metin) {
        QList<PencereSatiri> l;
        if (herkul)
            l << *herkul;
        l << ileti(metin);
        return l;
    };
    switch (d.tur) {
    case PencereDurumu::Tur::Yukleniyor:
        return iletiyle(ARANIYOR);
    case PencereDurumu::Tur::Bulunamadi:
        return iletiyle(BULUNAMADI);
    case PencereDurumu::Tur::Ulasilamadi:
        return iletiyle(ULASILAMADI);
    case PencereDurumu::Tur::Sonuc:
        break;
    }

    const std::optional<TdvOzet>& tdv = d.sonuc.tdv;
    const std::optional<KubbealtiOzet>& kub = d.sonuc.kubbealti;
    std::optional<PencereSatiri> kubSatiri;
    if (kub) {
        PencereSatiri s;
        s.tur = PencereSatiri::Tur::Kubbealti;
        s.baslik = kub->baslik;
        s.sayi = kubbealtiAcilis;
        s.buyukBaslik = obek;
        if (d.karsilastirilmadi || (obek && kub->uyum == AnlamUyumu::Bilinmiyor))
            s.dipnot = KARSILASTIRILAMADI;
        s.yonlendirme = yonlendirmeMetni(kub->yonlendiren);
        // Tek anlamlı maddelerde anlam "anlamlar"da değil girişte durur (MUKNİ, İBÂDET…).
        if (kub->anlamlar.isEmpty()) {
            if (kub->giris && !bosluk(*kub->giris))
                s.anlamlar << kub->giris->trimmed();
        } else {
            QList<KubbealtiAnlam> anlamlar = kub->anlamlar;
            for (int i = 0; i < anlamlar.size(); ++i)
                anlamlar[i].sira = kub->anlamNumarasi(i);
            if (const qsizetype uyan = kub->uyanAnlam(); uyan > 0)   // cümledeki anlam önce, numarası kendisinin
                anlamlar.move(uyan, 0);
            for (const KubbealtiAnlam& a : anlamlar.first(std::min<qsizetype>(KUBBEALTI_ANLAM_SAYISI, anlamlar.size())))
                s.anlamlar << QString::number(a.sira) + QStringLiteral(". ") + a.metin;
        }
        if (kub->bicim && (obek || d.sonuc.butun()))   // maddenin öbür anlamları bütünün değildir
            s.anlamlar = {bicimSatiri(*kub->bicim, kub->anlamSira)};
        else if (kub->bicim)
            s.anlamlar.prepend(bicimSatiri(*kub->bicim, kub->anlamSira));
        s.ayirt = altindaYoksa(kub->ayirt, s.anlamlar.value(0));
        kubSatiri = s;
    }
    PencereSatiri eminDegil;
    eminDegil.tur = PencereSatiri::Tur::EminDegil;

    QList<PencereSatiri> l;
    if (yalnizKubbealti) {
        if (!kubSatiri)
            return {ileti(BULUNAMADI)};
        l << *kubSatiri;
        if (!kub->emin)
            l << eminDegil;
        return l;
    }
    // Cümleye uyduğu bilinen madde, karşılaştırılamayandan önce.
    const bool kubOnce = obek && kub && kub->uyum == AnlamUyumu::Uygun && tdv && tdv->uyum == AnlamUyumu::Bilinmiyor;
    if (kubOnce)
        l << *kubSatiri;
    if (tdv && tdv->tur == TdvTur::Dogrudan) {
        PencereSatiri s;
        s.tur = PencereSatiri::Tur::Tdv;
        s.baslik = tdv->baslik;
        s.metin = bosluk(tdv->ozet) ? tdv->tanim : tdv->ozet;
        s.sayi = tdvAcilis;
        s.buyukBaslik = obek;
        if (d.karsilastirilmadi || (obek && tdv->uyum == AnlamUyumu::Bilinmiyor))
            s.dipnot = KARSILASTIRILAMADI;
        s.ayirt = altindaYoksa(tdv->ayirt, s.metin);
        s.yonlendirme = yonlendirmeMetni(tdv->yonlendiren);
        l << s;
        if (tdv->yonlendirdigi) {
            PencereSatiri ayrinti;
            ayrinti.tur = PencereSatiri::Tur::Ayrinti;
            ayrinti.baslik = tdv->yonlendirdigi->baslik;
            ayrinti.site = SITE_TDV;
            ayrinti.maddeId = tdv->yonlendirdigi->id;
            l << ayrinti;
        }
    }
    if (herkul)
        l << *herkul;
    if (kubSatiri && !kubOnce)
        l << *kubSatiri;
    if (!obek && ((tdv && !tdv->emin) || (kub && !kub->emin)))
        l << eminDegil;
    if (tdv && tdv->tur == TdvTur::Ilgili) {
        PencereSatiri s;
        s.tur = PencereSatiri::Tur::IlgiliTdv;
        s.baslik = tdv->baslik;
        s.sayi = tdvAcilis;
        s.ayirt = tdv->ayirt;
        l << s;
    }
    if (obek) {
        l << baskaSatirlari(d.sonuc);
        for (const auto& [var, site, metin] : {std::tuple{tdv || d.sonuc.baskaTdv, SITE_TDV, TDV_YOK},
                                               {kub || d.sonuc.baskaKubbealti, SITE_KUBBEALTI, KUBBEALTI_YOK}})
            if (!var && std::none_of(d.sonuc.digerleri.cbegin(), d.sonuc.digerleri.cend(),
                                     [&](const DigerMadde& m) { return m.site == site; })) {
                PencereSatiri s;
                s.tur = PencereSatiri::Tur::SozlukteYok;
                s.metin = metin;
                l << s;
            }
    }
    l << digerSatirlari(d.sonuc);
    return l;
}

std::optional<QString> kokuSorulan(const BakSonucu& s)
{
    const std::optional<KelimeMaddesi> basilan = s.basilan();
    const std::optional<KubbealtiOzet>& kub = basilan ? basilan->kubbealti : s.kubbealti;
    if (!kub || kub->id.isEmpty() || (!basilan && s.butun()))
        return std::nullopt;
    return kub->id;
}

QList<KokGosterimi> kokGosterimleri(const QList<KokMaddesi>& kokler)
{
    QList<KokGosterimi> l;
    for (const KokMaddesi& k : kokler) {
        KokGosterimi g{k.id, k.baslik, {}};
        if (k.acik && k.anlamlar.isEmpty() && k.giris && !bosluk(*k.giris))
            g.anlamlar << k.giris->trimmed();
        for (qsizetype i = 0; k.acik && i < std::min<qsizetype>(k.anlamlar.size(), l.isEmpty() ? KUBBEALTI_ANLAM_SAYISI : 1); ++i)
            g.anlamlar << numarali(k.anlamlar.at(i), i);
        l << g;
    }
    return l;
}

QList<PencereSatiri> kokSatirlari(const QList<KokMaddesi>& kokler, const BakSonucu& sonuc, const QList<PencereSatiri>& ustundekiler)
{
    QList<KokMaddesi> yeni = kokler;
    yeni.removeIf([&](const KokMaddesi& k) {
        const auto ayni = [&](const auto& m) { return m.kubbealti && m.kubbealti->id == k.id; };
        return ayni(sonuc) || std::any_of(sonuc.kelimeMaddeleri.cbegin(), sonuc.kelimeMaddeleri.cend(), ayni);
    });
    QList<PencereSatiri> l;
    for (const KokGosterimi& g : kokGosterimleri(yeni)) {
        PencereSatiri s;
        s.tur = PencereSatiri::Tur::Kok;
        s.baslik = g.baslik;
        s.anlamlar = g.anlamlar;
        s.site = SITE_KUBBEALTI;
        s.maddeId = g.maddeId;
        s.ikinci = !l.isEmpty();
        l << s;
    }
    const auto ad = std::find_if(ustundekiler.crbegin(), ustundekiler.crend(),
                                 [](const PencereSatiri& s) { return s.tur == PencereSatiri::Tur::KelimeBasligi; });
    const QString kelime = sonuc.kelime.trimmed();
    if (!l.isEmpty() && ad != ustundekiler.crend() && ad->baslik != kelime)
        l.prepend(kelimeBasligi(kelime));
    return l;
}

QString ustBaslik(const BakSonucu& s)
{
    if (s.kelimeMaddeleri.isEmpty())
        return {};
    if (s.ifade && !bosluk(*s.ifade))
        return *s.ifade;
    if (s.basilan() && s.ustteMaddeVar())
        return s.kubbealti ? s.kubbealti->baslik : s.tdv->baslik;
    return s.kelime;
}

QList<PencereSatiri> obekSatirlari(const QList<ObekParcasi>& parcalar, const QString& herkulAnlami, ObekAramasi arama,
                                   const QString& iletiMetni, const BakSonucu& baska, const QString& eskiObek)
{
    QList<PencereSatiri> l;
    if (!bosluk(herkulAnlami)) {
        PencereSatiri s;
        s.tur = PencereSatiri::Tur::HerkulAnlami;
        s.metin = herkulAnlami;
        l << s;
    }
    QList<PencereSatiri> parcaSatirlari;
    bool gosterilecek = false;
    for (qsizetype i = 0; i < parcalar.size(); ++i) {
        const PencereDurumu& d = parcalar.at(i).durum;
        PencereSatiri s;
        s.tur = PencereSatiri::Tur::Parca;
        s.sira = int(i);
        s.baslik = parcalar.at(i).kelime;
        switch (d.tur) {
        case PencereDurumu::Tur::Yukleniyor:
            s.metin = ARANIYOR;
            gosterilecek = true;
            break;
        case PencereDurumu::Tur::Bulunamadi:
            s.metin = BULUNAMADI;
            break;
        case PencereDurumu::Tur::Ulasilamadi:
            s.metin = ULASILAMADI;
            break;
        case PencereDurumu::Tur::Sonuc: {
            // Kelimenin kendi maddesi, parçası olduğu bütününki değil.
            const std::optional<KelimeMaddesi> basilan = d.sonuc.basilan();
            const BakSonucu kendi = basilan ? kelimeSonucu(*basilan) : d.sonuc;
            if (!kendi.ustteMaddeVar()) {   // yalnız içinde geçtiği tamlamanın öbür kelimesi bulundu
                s.metin = BULUNAMADI;
                break;
            }
            gosterilecek = true;
            if (const auto& kub = kendi.kubbealti) {
                s.site = QStringLiteral("kubbealti");
                s.maddeId = kub->id;
                s.baslik = kub->baslik;
                s.emin = kub->emin && !d.karsilastirilmadi;
                s.metin = kub->bicim                 ? bicimSatiri(*kub->bicim, kub->anlamSira)
                          : !kub->anlamlar.isEmpty() ? kisaAnlam(kub->anlamlar.at(std::max<qsizetype>(kub->uyanAnlam(), 0)).metin)
                                                     : kisaAnlam(kub->giris.value_or(QString()));
            } else if (const auto& tdv = kendi.tdv) {
                s.site = QStringLiteral("tdv");
                s.maddeId = tdv->id;
                s.baslik = tdv->baslik;
                s.emin = tdv->emin && !d.karsilastirilmadi;
                s.metin = bosluk(tdv->tanim) ? tdv->ozet : tdv->tanim;
            }
            break;
        }
        }
        const bool yinelenen = !s.maddeId.isEmpty()
                               && std::any_of(parcaSatirlari.cbegin(), parcaSatirlari.cend(), [&](const PencereSatiri& o) {
                                      return o.site == s.site && o.maddeId == s.maddeId;
                                  });
        if (!yinelenen)
            parcaSatirlari << s;
    }
    PencereSatiri durum;
    durum.tur = PencereSatiri::Tur::ObekDurumu;
    durum.araniyor = arama == ObekAramasi::Araniyor;
    durum.metin = durum.araniyor                     ? OBEK_ARANIYOR
                  : arama == ObekAramasi::Bulunamadi ? OBEK_BULUNAMADI
                                                     : QString();
    const QList<PencereSatiri> altta = arama == ObekAramasi::AnlamiBaska ? baskaSatirlari(baska) + digerSatirlari(baska)
                                                                         : QList<PencereSatiri>();
    if (!gosterilecek) {
        if (altta.isEmpty())
            l << (durum.araniyor ? durum : ileti(durum.metin.isEmpty() ? iletiMetni : durum.metin));
        return l + altta;
    }
    const bool ortakMadde = parcalar.size() > 1 && parcaSatirlari.size() == 1 && !eskiObek.isEmpty()
                            && baslikObeginMi(parcaSatirlari.first().baslik, eskiObek);
    if (!altta.isEmpty() || (!durum.metin.isEmpty() && !(ortakMadde && arama == ObekAramasi::Bulunamadi))) {
        if (altta.isEmpty())
            l << durum;
        PencereSatiri baslik;
        baslik.tur = PencereSatiri::Tur::ParcalarBasligi;
        baslik.metin = PARCALAR_BASLIGI;
        l << baslik;
    }
    return l + parcaSatirlari + altta;
}

QList<TdvMaddesi> gorunenTdvMaddeleri(const PencereDurumu& d, const QList<PencereSatiri>& satirlar)
{
    QList<TdvMaddesi> l;
    for (const PencereSatiri& s : satirlar) {
        TdvMaddesi m;
        if (s.tur == PencereSatiri::Tur::Tdv && (!s.maddeId.isEmpty() || d.sonuc.tdv) && !bosluk(s.metin))
            m = {s.maddeId.isEmpty() ? d.sonuc.tdv->id : s.maddeId, s.baslik};
        else if (s.site == QLatin1String("tdv")
                 && ((s.tur == PencereSatiri::Tur::Parca && !bosluk(s.metin))
                     || (s.tur == PencereSatiri::Tur::DigerMadde && !bosluk(s.ayirt))))
            m = {s.maddeId, s.baslik};
        if (!m.kimlik.isEmpty()
            && std::none_of(l.cbegin(), l.cend(), [&](const TdvMaddesi& o) { return o.kimlik == m.kimlik; }))
            l << m;
    }
    return l;
}

QString sayili(const QString& etiket, int sayi)
{
    return sayi > 0 ? etiket + u' ' + QString::number(sayi) : etiket;
}

QString satirEtiketi(const PencereSatiri& s)
{
    const QString baslik = s.buyukBaslik ? QString() : QStringLiteral(" · ") + turkceBuyuk(s.baslik);
    switch (s.tur) {
    case PencereSatiri::Tur::Tdv:
        return QStringLiteral("TDV") + baslik;
    case PencereSatiri::Tur::Kubbealti:
        return QStringLiteral("KUBBEALTI") + baslik;
    case PencereSatiri::Tur::IlgiliTdv:
        return QStringLiteral("İlgili TDV maddesi: ") + turkceBuyuk(s.baslik);
    case PencereSatiri::Tur::Ayrinti:
        return QStringLiteral("Ayrıntısı: ") + s.baslik;
    case PencereSatiri::Tur::Kok:
        return (s.ikinci ? QStringLiteral("Onun kökü: ") : QStringLiteral("Kökü: ")) + turkceBuyuk(s.baslik);
    case PencereSatiri::Tur::HerkulAnlami:
        return HERKUL_ETIKETI;
    case PencereSatiri::Tur::EminDegil:
        return EMIN_DEGIL;
    case PencereSatiri::Tur::Parca:
    case PencereSatiri::Tur::BaskaAnlam:
        return s.site.isEmpty() ? s.baslik
                                : (s.site == SITE_TDV ? QStringLiteral("TDV") : QStringLiteral("KUBBEALTI")) + baslik;
    case PencereSatiri::Tur::DigerMadde:
        return (s.site == QLatin1String("tdv") ? QStringLiteral("TDV’de aynı adlı ") : QStringLiteral("Kubbealtı’nda aynı adlı "))
               + QString::number(s.adSirasi) + QStringLiteral(". madde: ") + turkceBuyuk(s.baslik);
    case PencereSatiri::Tur::Ileti:
    case PencereSatiri::Tur::ObekDurumu:
    case PencereSatiri::Tur::ParcalarBasligi:
    case PencereSatiri::Tur::SozlukteYok:
    case PencereSatiri::Tur::KelimeBasligi:
        break;
    }
    return {};
}

QString turkceKucuk(const QString& s)
{
    QString t = s;
    t.replace(QChar(0x0130), QChar(u'i')).replace(QChar(u'I'), QChar(0x0131));
    return t.toLower();
}

QString turkceBuyuk(const QString& s)
{
    QString t = s;
    t.replace(QChar(u'i'), QChar(0x0130)).replace(QChar(0x0131), QChar(u'I'));
    return t.toUpper();
}

QString kokYazisi(const QString& gorunen, const QString& kelime)
{
    if (bosluk(gorunen))
        return {};
    const QString kok = turkceKucuk(gorunen.trimmed());
    return katliAnahtar(kok) == katliAnahtar(kelime) ? QString() : kok;
}

GecisYeri gecisYeri(const Kulliyat& k, const Bakis& b, const QHash<QString, QString>& adlar)
{
    GecisYeri y;
    y.alinti = gecisAlintisi(b);
    y.uzunluk = int(b.katliYazilis.size());
    std::optional<KitapBilgisi> kitap;
    try {
        kitap = k.kitap(b.kitapId);
    } catch (const KulliyatHatasi&) {
    }
    if (!kitap) {
        y.etiket = kitaplarimKimligi(b.kitapId) ? adlar.value(b.kitapId, KitapMetinleri::SILINMIS_KITAP) : b.kitapId;
        return y;
    }
    y.acilir = true;
    y.etiket = kitap->baslik + QStringLiteral(" · Bölüm ") + QString::number(b.bolum + 1);
    try {
        const Bolum bolum = k.bolum(*kitap, b.bolum);
        const int sira = konum::sayfaSirasi(bolum, b.konum);
        if (sira < bolum.sayfalar.size() && bolum.sayfalar.at(sira).no)
            y.etiket = kitap->baslik + QStringLiteral(" · s. ") + QString::number(*bolum.sayfalar.at(sira).no);
        // İşaret uzunluğu: konumdaki kelime (kaynaktaki yumuşak tire kelimeyi bölmez).
        if (const auto d = kelimeDokunusu(bolum, {}, b.konum); d && d->bas == b.konum)
            y.uzunluk = d->son - d->bas;
    } catch (const KulliyatHatasi&) {
    }
    return y;
}

QString gecisEtiketi(const Kulliyat& k, const Bakis& b, const QHash<QString, QString>& adlar)
{
    return gecisYeri(k, b, adlar).etiket;
}

// [bas, son) aralığı basılan yere ne kadar uzak: çevre basılanın iki yanından en çok BAGLAM_KARAKTERI harftir, paragraf ucunda bir yanı
// kısa kalır (telefonda KartCumlesi.kt bakilanYer).
static int basilanaUzaklik(const QString& cevre, int bas, int son)
{
    return std::min(std::abs(bas - BAGLAM_KARAKTERI), std::abs(int(cevre.size()) - son - BAGLAM_KARAKTERI));
}

// cevreMetin'deki bakılan kelimenin sırası: katlısı katliYazilis olan; birden çoksa basılana en yakın olan. Bulunamazsa -1.
static qsizetype bakilanKelime(const QList<Kelime>& l, const Bakis& b)
{
    qsizetype bulunan = -1;
    int enIyi = std::numeric_limits<int>::max();
    if (!bosluk(b.katliYazilis)) {
        for (qsizetype i = 0; i < l.size(); ++i) {
            if (katliAnahtar(l.at(i).metin) != b.katliYazilis)
                continue;
            const int uzaklik = basilanaUzaklik(b.cevreMetin, l.at(i).bas, l.at(i).son);
            if (uzaklik < enIyi) {
                enIyi = uzaklik;
                bulunan = i;
            }
        }
    }
    return bulunan;
}

QString gecisAlintisi(const Bakis& b)
{
    const QList<Kelime> l = kelimeler(b.cevreMetin);
    if (l.isEmpty())
        return {};
    const qsizetype bulunan = bakilanKelime(l, b);
    if (bulunan < 0)
        return alinti(l, 0, std::min<qsizetype>(ALINTI_ONCE, l.size()));
    if (bulunan > 0)
        return alinti(l, std::max<qsizetype>(0, bulunan - ALINTI_ONCE), bulunan);
    return alinti(l, 0, std::min<qsizetype>(1 + ALINTI_SONRA, l.size()));
}

QString kartAlintisi(const Bakis& b)
{
    const QList<Kelime> l = kelimeler(b.cevreMetin);
    if (l.isEmpty())
        return {};
    const qsizetype orta = std::max<qsizetype>(0, bakilanKelime(l, b));
    const qsizetype ilk = std::max<qsizetype>(0, orta - KART_YAN);
    const qsizetype son = std::min<qsizetype>(l.size() - 1, orta + KART_YAN);
    const bool sonda = son == l.size() - 1;
    // Metnin sonuna varınca sondaki noktalama kalır (boşluklar hariç).
    int bitis = l.at(son).son;
    if (sonda) {
        bitis = int(b.cevreMetin.size());
        while (bitis > 0 && b.cevreMetin.at(bitis - 1).isSpace())
            --bitis;
    }
    const QString parca = b.cevreMetin.mid(l.at(ilk).bas, bitis - l.at(ilk).bas).simplified();
    return QStringLiteral("“") + (ilk > 0 ? QStringLiteral("…") : QString()) + parca
           + (sonda ? QString() : QStringLiteral("…")) + QStringLiteral("”");
}

// Bakılan yazılışın cevreMetin'deki kelime aralığı [ilk, son); birden çoksa basılana en yakını. Bulunamazsa {-1, -1}.
static std::pair<qsizetype, qsizetype> bakilanAralik(const QList<Kelime>& l, const Bakis& b)
{
    const QString& m = b.cevreMetin;
    const qsizetype n = std::max<qsizetype>(1, b.katliYazilis.split(u' ', Qt::SkipEmptyParts).size());
    qsizetype ilk = -1, son = -1;
    int enIyi = std::numeric_limits<int>::max();
    if (!bosluk(b.katliYazilis))
        for (qsizetype i = 0; i < l.size(); ++i) {
            // Tireli yazılış katlanınca birkaç kelimedir: aralık en çok n kelime, kısası da denenir.
            for (qsizetype j = i + 1; j <= std::min(l.size(), i + n); ++j)
                if (const int bas = l.at(i).bas, bitis = l.at(j - 1).son; katliAnahtar(m.mid(bas, bitis - bas)) == b.katliYazilis) {
                    if (const int uzaklik = basilanaUzaklik(m, bas, bitis); uzaklik < enIyi) {
                        ilk = i;
                        son = j;
                        enIyi = uzaklik;
                    }
                    break;
                }
        }
    return {ilk, son};
}

KartCumlesi kartCumlesi(const Bakis& b)
{
    const QString& m = b.cevreMetin;
    const QList<Kelime> l = kelimeler(m);
    if (l.isEmpty())
        return {};
    const auto [ilk, son] = bakilanAralik(l, b);
    int bas = 0, bitis = int(m.size());
    bool soldaKesik = false, sagdaKesik = false;
    if (ilk >= 0) {
        soldaKesik = ilk > 0 && l.at(ilk).bas >= BAGLAM_KARAKTERI;
        sagdaKesik = son < l.size() && m.size() - l.at(son - 1).son >= BAGLAM_KARAKTERI;
        if (soldaKesik)
            bas = l.at(1).bas;   // ilk == 1 ise önünde yalnız "…" kalır
        if (sagdaKesik)
            bitis = l.at(l.size() - 2).son;
    }
    // Kenar boşlukları atılır, içtekiler teke iner; parçaların birleştiği boşluklar kalır.
    const auto duz = [&](int a, int z) {
        static const QRegularExpression BOSLUK(QStringLiteral("\\s+"));
        return m.mid(a, z - a).replace(BOSLUK, QStringLiteral(" "));
    };
    const auto solKirp = [](QString s) {
        while (s.startsWith(u' '))
            s.remove(0, 1);
        return s;
    };
    const auto sagKirp = [](QString s) {
        while (s.endsWith(u' '))
            s.chop(1);
        return s;
    };
    if (ilk < 0)
        return {solKirp(sagKirp(duz(bas, bitis))), {}, {}};
    KartCumlesi c;
    c.once = (soldaKesik ? QStringLiteral("…") : QString()) + solKirp(duz(bas, l.at(ilk).bas));
    c.kelime = duz(l.at(ilk).bas, l.at(son - 1).son);
    c.sonra = sagKirp(duz(l.at(son - 1).son, bitis)) + (sagdaKesik ? QStringLiteral("…") : QString());
    return c;
}

KartSozu kartSozu(const Bakis& b, const QString& baslik)
{
    static const QRegularExpression PARANTEZ(QStringLiteral("\\s*\\([^)]*\\)")), AYRAC(QStringLiteral("\\s*[–—]\\s*")), BOSLUK(QStringLiteral("\\s+"));
    static const QSet<QString> TAMLAMA_EKI{QStringLiteral("i"), QStringLiteral("ı"), QStringLiteral("u"), QStringLiteral("ü"),
                                           QStringLiteral("yi"), QStringLiteral("yı"), QStringLiteral("yu"), QStringLiteral("yü")};
    const auto parcalar = [](const QString& m) { return m.split(BOSLUK, Qt::SkipEmptyParts); };
    KartSozu s;
    s.katliYazilis = b.katliYazilis;
    QString yazilis = b.katliYazilis;
    const QList<Kelime> l = kelimeler(b.cevreMetin);
    if (const auto [ilk, son] = bakilanAralik(l, b); ilk >= 0) {
        yazilis = b.cevreMetin.mid(l.at(ilk).bas, l.at(son - 1).son - l.at(ilk).bas);
        s.istek = bakIstegi(b.cevreMetin, l.at(ilk).bas, yazilis);
        s.cokKelimeli = parcalar(yazilis).size() > 1;
    } else {   // "Ravza-i mutahhara’nın"dan ekiyle seçilmemiş söz: katlı yazılışta tire de boşluktur
        const QStringList p = parcalar(yazilis);
        s.cokKelimeli = std::count_if(p.cbegin(), p.cend(), [](const QString& k) { return !TAMLAMA_EKI.contains(k); }) > 1;
    }
    const QStringList basliklar = QString(baslik).remove(PARANTEZ).split(AYRAC);
    s.deyimOlabilir = s.cokKelimeli && !baslikObeginMi(baslik, yazilis)
                      && std::all_of(basliklar.cbegin(), basliklar.cend(), [&](const QString& y) { return parcalar(y).size() <= 1; });
    return s;
}

} // namespace kelam

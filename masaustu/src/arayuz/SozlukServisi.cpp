#include "arayuz/SozlukServisi.h"

#include "cekirdek/HataGunlugu.h"
#include "cekirdek/sozluk/Baglam.h"
#include "cekirdek/sozluk/Ifade.h"
#include "cekirdek/sozluk/OnbellekMaddeleri.h"
#include "cekirdek/sozluk/SozlukJson.h"
#include "cekirdek/sozluk/SozlukOnbellegi.h"

#include <QDir>
#include <QLoggingCategory>
#include <QPointer>
#include <utility>

Q_LOGGING_CATEGORY(lcSozlukServisi, "kelam.sozluk.servis")

namespace kelam {
namespace {

// Ayrıştırma hatası (alan kayması, bozuk önbellek satırı) dışarı sızmaz: nullopt, çağıran ıska / ulaşılamadı sayar.
template <typename F>
auto ayristir(F&& f) -> std::optional<decltype(f())>
{
    try {
        return f();
    } catch (const SozlukJsonHatasi& h) {
        HataKaydi::yaz(HataKodu::Sozluk, h);
        return std::nullopt;
    }
}

bool bos(const BakSonucu& s)
{
    return !s.ustteMaddeVar() && s.kelimeMaddeleri.isEmpty();
}

// Sonuç iki sözlükte de emin mi (yoksa "zayıf": önbellektekinde önce ağ denenir, ağdan gelen emin kaydın yerine geçmez). Alttaki
// kelimelerin maddeleri de sayılır. "Bulunamadı" ancak aranınca emindir, yapay zekâ cevap vermeyince değil.
bool eminMi(const BakSonucu& s)
{
    if (bos(s))
        return s.yontem != QLatin1String("kural") && s.yontem != QLatin1String("aranamadi");
    const auto emin = [](const auto& m) { return (!m.tdv || m.tdv->emin) && (!m.kubbealti || m.kubbealti->emin); };
    return emin(s) && std::all_of(s.kelimeMaddeleri.cbegin(), s.kelimeMaddeleri.cend(), emin);
}

// Cevabı yapay zekâ verdi (kural seçimi değil). "onbellek": sunucunun sakladığı cevap; emin olmayanlardan yalnız yapay zekânınkini saklar.
bool yapayZekaCevabi(const BakSonucu& s)
{
    return s.yontem == QLatin1String("yz") || s.yontem == QLatin1String("onbellek");
}

PencereDurumu durumYap(PencereDurumu::Tur tur, BakSonucu sonuc = {}, bool onbellekten = false)
{
    PencereDurumu d;
    d.tur = tur;
    d.sonuc = std::move(sonuc);
    d.onbellekten = onbellekten;
    return d;
}

PencereDurumu sonucDurumu(BakSonucu s, bool onbellekten)
{
    if (bos(s))
        return durumYap(PencereDurumu::Tur::Bulunamadi);
    return durumYap(PencereDurumu::Tur::Sonuc, std::move(s), onbellekten);
}

// Bu cümlede bakıldığı bilinmeyen kayıt: hangi anlamın uyduğu da bilinmez.
PencereDurumu karsilastirilmamis(BakSonucu s)
{
    const auto uyanAnlamsiz = [](std::optional<KubbealtiOzet>& k) {
        if (k) {
            k->anlamSira.reset();
            k->anlamYeri.reset();
        }
    };
    uyanAnlamsiz(s.kubbealti);
    for (KelimeMaddesi& m : s.kelimeMaddeleri)
        uyanAnlamsiz(m.kubbealti);
    PencereDurumu d = sonucDurumu(std::move(s), true);
    d.karsilastirilmadi = true;
    return d;
}

// Madde JSON'u → model; başlığı boşsa ayrıştırılamamış sayılır (Android "baslik yok").
std::optional<TdvMadde> tdvCoz(const QByteArray& json)
{
    auto m = ayristir([&] { return sozluk_json::tdvMadde(json); });
    if (m && m->baslik.trimmed().isEmpty())
        return std::nullopt;
    return m;
}

std::optional<KubbealtiMadde> kubbealtiCoz(const QByteArray& json)
{
    auto m = ayristir([&] { return sozluk_json::kubbealtiMadde(json); });
    if (m && m->baslik.trimmed().isEmpty())
        return std::nullopt;
    return m;
}

// Öbeğin saklanacak cevabı: "yok" ya da her maddesinin anlamı cümleyle karşılaştırılmış.
bool kesinMi(const IfadeSonucu& s)
{
    const auto bilinmiyor = [](const auto& m) { return m && m->uyum == AnlamUyumu::Bilinmiyor; };
    return s.durum == IfadeSonucu::Durum::Yok
           || (s.durum == IfadeSonucu::Durum::Madde && !bilinmiyor(s.madde.tdv) && !bilinmiyor(s.madde.kubbealti));
}

} // namespace

SozlukServisi::SozlukServisi(std::function<QUrl()> adres, std::function<qint64()> saat, SozlukSureleri sureler,
                             QObject* ebeveyn)
    : QObject(ebeveyn), adres_(std::move(adres)), saat_(std::move(saat)), sureler_(sureler)
{
}

SozlukServisi::~SozlukServisi() = default;

void SozlukServisi::istemciKur()
{
    if (istemci_)
        return;
    istemci_ = new SozlukIstemci(adres_, sureler_, this);
    istemci_->tdvSorIzle([this](bool var, bool genel) { emit tdvSorBilindi(var, genel); });
}

void SozlukServisi::baslat(const QString& veriDizini)
{
    // İstemci (ve QNetworkAccessManager'ı) ile önbellek bağlantısı bu iş parçacığında kurulur ve kullanılır.
    istemciKur();
    onbellek_ = std::make_unique<SozlukOnbellegi>(QDir(veriDizini).filePath(ONBELLEK_DOSYASI));
    onbellek_->ac();
}

void SozlukServisi::kayitsizBaslat()
{
    istemciKur();
    istemci_->kayitsizAc([this](SozlukIstemci::KayitsizDestek d) { emit kayitsizDestekDegisti(int(d)); });
    onbellek_ = std::make_unique<SozlukOnbellegi>(QStringLiteral(":memory:"));
    onbellek_->ac();
}

void SozlukServisi::kapat()
{
    if (istemci_)
        istemci_->hepsiniKes();
}

std::optional<BakSonucu> SozlukServisi::sakliBak(const QString& anahtar)
{
    const std::optional<QByteArray> json = onbellek_ ? onbellek_->oku(anahtar, saat_()) : std::nullopt;
    return json ? ayristir([&] { return sozluk_json::bak(*json); }) : std::nullopt;
}

PencereDurumu SozlukServisi::cevrimdisiBak(const BakIstegi& b)
{
    if (const std::optional<BakSonucu> s = sakliBak(bakAnahtari(b)))
        return sonucDurumu(*s, true);
    if (onbellek_)
        for (const QByteArray& json : onbellek_->onekliler(darBakAnahtari(b, BAKIS_SURUMU)))
            if (std::optional<BakSonucu> s = ayristir([&] { return sozluk_json::bak(json); }))
                return karsilastirilmamis(std::move(*s));
    if (std::optional<BakSonucu> s = sakliBak(darBakAnahtari(b, ESKI_BAKIS_SURUMU)))
        return karsilastirilmamis(std::move(*s));
    return durumYap(PencereDurumu::Tur::Ulasilamadi);
}

std::optional<PencereDurumu> SozlukServisi::sakliEminBak(const BakIstegi& b, bool eskiSurum)
{
    if (const std::optional<BakSonucu> s = sakliBak(bakAnahtari(b)); s && eminMi(*s))
        return sonucDurumu(*s, true);
    if (!eskiSurum)
        return std::nullopt;
    if (std::optional<BakSonucu> s = sakliBak(darBakAnahtari(b, ESKI_BAKIS_SURUMU)); s && eminMi(*s))
        return karsilastirilmamis(std::move(*s));
    return std::nullopt;
}

std::optional<IfadeSonucu> SozlukServisi::sakliIfade(const QString& anahtar)
{
    const std::optional<QByteArray> json = onbellek_ ? onbellek_->oku(anahtar, saat_()) : std::nullopt;
    std::optional<IfadeSonucu> s = json ? ayristir([&] { return sozluk_json::ifade(*json); }) : std::nullopt;
    return s && kesinMi(*s) ? s : std::nullopt;
}

void SozlukServisi::yenile(const QString& anahtar, const QString& eskiAnahtar, const QByteArray& govde)
{
    if (!onbellek_)
        return;
    onbellek_->sil(eskiAnahtar);   // önce silinir ki budama başka kayıt düşürmesin
    onbellek_->yaz(anahtar, govde, saat_(), false);
}

void SozlukServisi::bak(quint64 istek, const BakIstegi& b, bool kayitsiz, bool ag)
{
    if (!istemci_) {   // baslat'tan önce
        emit bakildi(istek, durumYap(PencereDurumu::Tur::Ulasilamadi));
        return;
    }
    qCDebug(lcSozlukServisi) << "bakış" << istek << (kayitsiz ? "(kayıtsız)" : "");
    const QString anahtar = bakAnahtari(b), eskiAnahtar = darBakAnahtari(b, ESKI_BAKIS_SURUMU);
    const std::optional<BakSonucu> onbellekli = sakliBak(anahtar);
    if (onbellekli && eminMi(*onbellekli)) {
        emit bakildi(istek, sonucDurumu(*onbellekli, true));
        return;
    }
    QPointer<SozlukServisi> ben(this);
    const auto ulasilamadi = [ben, istek, b] { emit ben->bakildi(istek, ben->cevrimdisiBak(b)); };
    if (!ag) {
        ulasilamadi();
        return;
    }
    istemci_->bak(b, [ben, istek, b, anahtar, eskiAnahtar, onbellekli, ulasilamadi](CevapTuru tur, const QByteArray& govde) {
        if (!ben)
            return;
        SozlukServisi* s = ben;
        switch (tur) {
        case CevapTuru::Tamam: {
            std::optional<BakSonucu> sonuc = ayristir([&] { return sozluk_json::bak(govde); });
            if (!sonuc) {
                ulasilamadi();
                return;
            }
            // Saklı emin kayıt emin olmayan cevabın önündedir (istek yoldayken de saklanmış olabilir). Yapay zekânın cevabı yine de
            // önceki sürümün kaydından ("Hz." → HERTZ) iyidir.
            if (!eminMi(*sonuc))
                if (const std::optional<PencereDurumu> sakli = s->sakliEminBak(b, !yapayZekaCevabi(*sonuc))) {
                    emit s->bakildi(istek, *sakli);
                    return;
                }
            if (bos(*sonuc)) {
                if (s->onbellek_) {   // sunucu artık bulamıyor: eski sonuç gider
                    s->onbellek_->sil(eskiAnahtar);
                    if (onbellekli)
                        s->onbellek_->sil(anahtar);
                }
                emit s->bakildi(istek, durumYap(PencereDurumu::Tur::Bulunamadi));
                return;
            }
            s->yenile(anahtar, eskiAnahtar, govde);
            emit s->bakildi(istek, sonucDurumu(std::move(*sonuc), false));
            return;
        }
        case CevapTuru::Yok:
            if (s->onbellek_)
                s->onbellek_->sil(eskiAnahtar);
            emit s->bakildi(istek, durumYap(PencereDurumu::Tur::Bulunamadi));
            return;
        case CevapTuru::Ulasilamadi:
            ulasilamadi();
            return;
        }
    });
}

void SozlukServisi::ifade(quint64 istek, const BakIstegi& b, bool ag)
{
    if (!istemci_) {   // baslat'tan önce
        emit ifadeGeldi(istek, CevapTuru::Ulasilamadi, {});
        return;
    }
    const QString anahtar = ifadeAnahtari(b);
    if (const std::optional<IfadeSonucu> s = sakliIfade(anahtar)) {
        emit ifadeGeldi(istek, CevapTuru::Tamam, *s);
        return;
    }
    if (!ag) {
        cevrimdisiIfade(istek, b);
        return;
    }
    QPointer<SozlukServisi> ben(this);
    istemci_->ifade(b, [ben, istek, anahtar, b](CevapTuru tur, const QByteArray& govde) {
        if (!ben)
            return;
        std::optional<IfadeSonucu> s;
        if (tur == CevapTuru::Tamam)
            s = ayristir([&] { return sozluk_json::ifade(govde); });
        if (tur == CevapTuru::Yok) {
            emit ben->ifadeGeldi(istek, tur, {});
        } else if (!s) {
            ben->cevrimdisiIfade(istek, b);
        } else {
            const QString eskiAnahtar = ifadeAnahtari(b, ESKI_BAKIS_SURUMU);
            if (kesinMi(*s))
                ben->yenile(anahtar, eskiAnahtar, govde);
            else if (ben->onbellek_ && s->durum != IfadeSonucu::Durum::Aranamadi)
                ben->onbellek_->sil(eskiAnahtar);
            emit ben->ifadeGeldi(istek, tur, *s);
        }
    });
}

void SozlukServisi::cevrimdisiIfade(quint64 istek, const BakIstegi& b)
{
    if (const std::optional<IfadeSonucu> s = sakliIfade(ifadeAnahtari(b, ESKI_BAKIS_SURUMU))) {
        emit ifadeGeldi(istek, CevapTuru::Tamam, *s);
        return;
    }
    // Başka cümlelerde: önceki sürümün kayıtlarına yalnız yenisi yoksa bakılır.
    std::optional<IfadeSonucu> bulunan;
    for (const QStringView surum : {BAKIS_SURUMU, ESKI_BAKIS_SURUMU}) {
        if (bulunan || !onbellek_)
            break;
        for (const QByteArray& json : onbellek_->onekliler(ifadeOneki(b.kelime, surum))) {
            std::optional<IfadeSonucu> s = ayristir([&] { return sozluk_json::ifade(json); });
            const bool maddeli = s && s->durum == IfadeSonucu::Durum::Madde;
            if (s && (maddeli || !bulunan))
                bulunan = std::move(s);
            if (maddeli)
                break;
        }
    }
    if (!bulunan) {
        emit ifadeGeldi(istek, CevapTuru::Ulasilamadi, {});
        return;
    }
    BakSonucu& m = bulunan->madde;
    if (m.baskaTdv)
        m.tdv = std::exchange(m.baskaTdv, std::nullopt);
    if (m.baskaKubbealti)
        m.kubbealti = std::exchange(m.baskaKubbealti, std::nullopt);
    if (m.tdv)
        m.tdv->uyum = AnlamUyumu::Bilinmiyor;
    const auto uyanAnlamsiz = [](std::optional<KubbealtiOzet>& k) {
        if (!k)
            return;
        k->uyum = AnlamUyumu::Bilinmiyor;
        k->anlamSira.reset();
        k->anlamYeri.reset();
    };
    uyanAnlamsiz(m.kubbealti);
    for (KelimeMaddesi& kelime : m.kelimeMaddeleri)
        uyanAnlamsiz(kelime.kubbealti);
    emit ifadeGeldi(istek, CevapTuru::Tamam, *bulunan);
}

void SozlukServisi::tdvMadde(quint64 istek, const QString& slug, bool sabit, bool ag)
{
    if (!istemci_) {
        emit tdvGeldi(istek, CevapTuru::Ulasilamadi, TdvGorunumu{});
        return;
    }
    const QString anahtar = QStringLiteral("tdv|") + slug;
    emit maddeIstendi(anahtar, sabit);
    if (onbellek_) {
        if (const std::optional<QByteArray> json = onbellek_->oku(anahtar, saat_())) {
            if (const std::optional<TdvMadde> m = tdvCoz(*json)) {
                // Paragraf bölme ve düz metin (200 KB'a varan madde) burada, sözlük iş parçacığında.
                emit tdvGeldi(istek, CevapTuru::Tamam, tdvGorunumu(*m));
                return;
            }
        }
    }
    if (!ag) {
        emit tdvGeldi(istek, CevapTuru::Ulasilamadi, TdvGorunumu{});
        return;
    }
    QPointer<SozlukServisi> ben(this);
    ucusaCikti(anahtar);
    istemci_->tdvMadde(slug, [ben, istek, anahtar, sabit](CevapTuru tur, const QByteArray& govde) {
        if (!ben)
            return;
        const bool yazilacak = ben->ucusBitti(anahtar, sabit);
        if (tur != CevapTuru::Tamam) {
            emit ben->tdvGeldi(istek, tur, TdvGorunumu{});
            return;
        }
        const std::optional<TdvMadde> m = tdvCoz(govde);
        if (!m) {
            emit ben->tdvGeldi(istek, CevapTuru::Ulasilamadi, TdvGorunumu{});
            return;
        }
        if (ben->onbellek_)
            ben->onbellek_->yaz(anahtar, govde, ben->saat_(), yazilacak);
        emit ben->tdvGeldi(istek, CevapTuru::Tamam, tdvGorunumu(*m));
    });
}

void SozlukServisi::kubbealtiMadde(quint64 istek, const QString& id, bool ag)
{
    if (!istemci_) {
        emit kubbealtiGeldi(istek, CevapTuru::Ulasilamadi, KubbealtiMadde{});
        return;
    }
    const QString anahtar = QStringLiteral("kub|") + id;
    emit maddeIstendi(anahtar, false);
    if (onbellek_) {
        if (const std::optional<QByteArray> json = onbellek_->oku(anahtar, saat_())) {
            if (const std::optional<KubbealtiMadde> m = kubbealtiCoz(*json)) {
                emit kubbealtiGeldi(istek, CevapTuru::Tamam, *m);
                return;
            }
        }
    }
    if (!ag) {
        emit kubbealtiGeldi(istek, CevapTuru::Ulasilamadi, KubbealtiMadde{});
        return;
    }
    QPointer<SozlukServisi> ben(this);
    ucusaCikti(anahtar);
    istemci_->kubbealtiMadde(id, [ben, istek, anahtar](CevapTuru tur, const QByteArray& govde) {
        if (!ben)
            return;
        const bool yazilacak = ben->ucusBitti(anahtar, false);
        if (tur != CevapTuru::Tamam) {
            emit ben->kubbealtiGeldi(istek, tur, KubbealtiMadde{});
            return;
        }
        const std::optional<KubbealtiMadde> m = kubbealtiCoz(govde);
        if (!m) {
            emit ben->kubbealtiGeldi(istek, CevapTuru::Ulasilamadi, KubbealtiMadde{});
            return;
        }
        if (ben->onbellek_)
            ben->onbellek_->yaz(anahtar, govde, ben->saat_(), yazilacak);
        emit ben->kubbealtiGeldi(istek, CevapTuru::Tamam, *m);
    });
}

void SozlukServisi::kokler(quint64 istek, const QString& id, bool ag)
{
    const QString anahtar = QStringLiteral("kok1|") + id;
    const auto coz = [](const QByteArray& json) {
        return ayristir([&] { return sozluk_json::kokler(json); }).value_or(QList<KokMaddesi>());
    };
    if (onbellek_)
        if (const std::optional<QByteArray> json = onbellek_->oku(anahtar, saat_()))
            if (const QList<KokMaddesi> l = coz(*json); !l.isEmpty()) {
                emit koklerGeldi(istek, l);
                return;
            }
    if (!ag || !istemci_) {
        emit koklerGeldi(istek, {});
        return;
    }
    QPointer<SozlukServisi> ben(this);
    istemci_->kok(id, [ben, istek, anahtar, coz](CevapTuru tur, const QByteArray& govde) {
        if (!ben)
            return;
        const QList<KokMaddesi> l = tur == CevapTuru::Tamam ? coz(govde) : QList<KokMaddesi>();
        if (!l.isEmpty() && ben->onbellek_)
            ben->onbellek_->yaz(anahtar, govde, ben->saat_(), false);
        emit ben->koklerGeldi(istek, l);
    });
}

void SozlukServisi::oneri(quint64 istek, const QString& q, bool ag)
{
    if (!ag || !istemci_) {
        emit onerilerGeldi(istek, CevapTuru::Ulasilamadi, {});
        return;
    }
    QPointer<SozlukServisi> ben(this);
    istemci_->oneri(q, [ben, istek](CevapTuru tur, const QByteArray& govde) {
        if (!ben)
            return;
        const auto l = tur == CevapTuru::Tamam ? ayristir([&] { return sozluk_json::oneriler(govde); }) : std::nullopt;
        emit ben->onerilerGeldi(istek, l ? CevapTuru::Tamam : CevapTuru::Ulasilamadi, l.value_or(QList<Oneri>()));
    });
}

void SozlukServisi::tdvSor(quint64 istek, const QString& soru, const QString& slug, bool kayitsiz, bool ag)
{
    if (!ag || !istemci_) {
        emit soruGeldi(istek, CevapTuru::Ulasilamadi, {});
        return;
    }
    QPointer<SozlukServisi> ben(this);
    istemci_->tdvSor(soru, slug, [ben, istek](CevapTuru tur, const QByteArray& govde) {
        if (!ben)
            return;
        const auto c = tur == CevapTuru::Tamam ? ayristir([&] { return sozluk_json::soruCevabi(govde); }) : std::nullopt;
        emit ben->soruGeldi(istek, c || tur == CevapTuru::Yok ? tur : CevapTuru::Ulasilamadi, c.value_or(SoruCevabi()));
    }, kayitsiz);
}

void SozlukServisi::kubbealtiMana(quint64 istek, const QString& id, const KartSozu& soz, bool ag)
{
    const auto sozun = [&](const QByteArray& json) {
        return ayristir([&] { return onbellekSozu(json, id, soz.katliYazilis); }).value_or(std::nullopt);
    };
    const QList<BakisCevabi> cevaplar = onbellek_ ? onbellek_->bakisCevaplari(id) : QList<BakisCevabi>();
    // Kartın cümlesinin cevabı. O yoksa çok kelimeli sözün saklı cevapları, hepsi aynı deyimi veriyorsa; vermiyorsa yalnız içinde geçtiği.
    std::optional<SozunMaddesi> bulunan;
    if (soz.istek)
        for (const BakisCevabi& c : cevaplar)
            if (!bulunan && ayniCumledeMi(c.anahtar, *soz.istek))
                if (const std::optional<SozunMaddesi> s = sozun(c.json); s && s->bulundu)
                    bulunan = s;
    bool icinde = false;
    if (!bulunan && soz.cokKelimeli) {
        QList<std::optional<KubbealtiBicim>> deyimler;
        for (const BakisCevabi& c : cevaplar)
            if (const std::optional<SozunMaddesi> s = sozun(c.json); s && !deyimler.contains(s->deyim))
                deyimler << s->deyim;
        if (deyimler.size() == 1 && deyimler.first())
            bulunan = SozunMaddesi{true, deyimler.first()};
        else
            icinde = soz.deyimOlabilir;
    }
    if (icinde || (bulunan && bulunan->deyim)) {
        KubbealtiMadde m;
        m.id = id;
        m.bicim = icinde ? std::nullopt : bulunan->deyim;
        m.icinde = icinde;
        emit kubbealtiGeldi(istek, CevapTuru::Tamam, m);
        return;
    }
    if (onbellek_ && !onbellek_->var(QStringLiteral("kub|") + id))
        for (const BakisCevabi& c : cevaplar)
            if (const auto m = ayristir([&] { return onbellekKubbealti(c.json, id); }).value_or(std::nullopt)) {
                emit kubbealtiGeldi(istek, CevapTuru::Tamam, *m);
                return;
            }
    kubbealtiMadde(istek, id, ag);
}

void SozlukServisi::tdvMana(quint64 istek, const QString& slug, bool ag)
{
    if (onbellek_)
        for (const BakisCevabi& c : onbellek_->bakisCevaplari(slug))
            if (const auto ozet = ayristir([&] { return onbellekTdvOzeti(c.json, slug); }).value_or(std::nullopt)) {
                TdvGorunumu g;
                g.kisa = *ozet;
                g.tam = false;
                emit tdvGeldi(istek, CevapTuru::Tamam, g);
                return;
            }
    tdvMadde(istek, slug, false, ag);
}

void SozlukServisi::sabitle(const QString& anahtar, bool sabit)
{
    if (onbellek_)
        onbellek_->sabitle(anahtar, sabit);
    // Uçuştaki madde: henüz önbellekte yok (ya da eski satır); yanıt yazılırken uygulanır.
    if (ucustaki_.contains(anahtar))
        bekleyenSabit_.insert(anahtar, sabit);
}

bool SozlukServisi::ucusBitti(const QString& anahtar, bool sabit)
{
    const bool sonuc = bekleyenSabit_.value(anahtar, sabit);
    const auto it = ucustaki_.find(anahtar);
    if (it != ucustaki_.end() && --it.value() <= 0) {
        ucustaki_.erase(it);
        bekleyenSabit_.remove(anahtar);
    }
    return sonuc;
}

void SozlukServisi::saglikYokla()
{
    if (!istemci_) {
        emit saglikSonucu(false);
        return;
    }
    QPointer<SozlukServisi> ben(this);
    istemci_->saglik([ben](bool saglikli) {
        if (ben)
            emit ben->saglikSonucu(saglikli);
    });
}

} // namespace kelam

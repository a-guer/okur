#include "cekirdek/kitaplarim/KitapSunucusu.h"

#include "cekirdek/baglanti/Onizleme.h"
#include "cekirdek/kitaplarim/KitapMetinleri.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QRegularExpression>
#include <QUrl>

#include <algorithm>
#include <cmath>

using namespace Qt::StringLiterals;

namespace kelam {

KitapHatasi::KitapHatasi(QString kod_, QString kullaniciMetni_, int durum_)
    : std::runtime_error("Kitap hatası " + kod_.toStdString()),
      kullaniciMetni(std::move(kullaniciMetni_)), kod(std::move(kod_)), durum(durum_)
{
}

QString kitapHataMetni(const QString& kod)
{
    namespace M = KitapMetinleri;
    if (kod == u"kota_doldu")
        return M::KOTA_DOLDU;
    if (kod == u"dosya_cok_buyuk")
        return M::DOSYA_COK_BUYUK;
    if (kod == u"bicim_desteklenmiyor")
        return M::BICIM_DESTEKLENMIYOR;
    if (kod == u"sha_uyusmuyor" || kod == u"boyut_asildi" || kod == u"bos_parca" || kod == u"parca_cok_buyuk")
        return M::YUKLEME_BOZULDU;
    if (kod == u"hazir_degil")
        return M::HENUZ_HAZIR_DEGIL;
    if (kod == u"not_found")
        return M::KITAP_SILINDI;
    if (kod == u"kitap_onayi_gerekli" || kod == u"sync_consent_required")
        return M::ESITLEME_KAPALI;
    if (kod == u"cok_fazla_yukleme")
        return M::COK_FAZLA_YUKLEME;
    if (kod == u"paylasim_yalniz_ekleyen")
        return M::PAYLASIM_YALNIZ_EKLEYEN;
    if (kod == u"paylasim_yalniz_sahip")   // bayat menüden PDF paylaşma (403; A4 m3)
        return M::PDF_PAYLASIM_YALNIZ_SAHIP;
    if (kod == u"pdf_yalniz_sahip")   // S37: PDF'i yalnız sunucu sahibi ekler (403)
        return M::PDF_YALNIZ_SAHIP;
    if (kod == u"disk_dolu")   // S29: sunucunun diski dolu (507)
        return M::SUNUCU_DOLU;
    if (kod == u"sayfa_yok")   // PDF sayfasının görüntüsü yok (404)
        return M::SAYFA_GORUNTUSU_YOK;
    return M::SUNUCU_HATASI;
}

QString kotaDolduMetni(qint64 kota)
{
    if (kota <= 0)
        return KitapMetinleri::KOTA_DOLDU;
    constexpr qint64 gib = qint64(1) << 30;
    QString boyut;
    if (kota >= gib) {
        const qint64 onda = std::llround(double(kota) * 10 / gib);
        boyut = onda % 10 == 0 ? u"%1 GB"_s.arg(onda / 10) : u"%1,%2 GB"_s.arg(onda / 10).arg(onda % 10);
    } else {
        boyut = u"%1 MB"_s.arg(std::max<qint64>(1, std::llround(double(kota) / (1 << 20))));
    }
    return KitapMetinleri::KOTA_DOLDU_SINIRLI.arg(boyut);
}

namespace {

// 2xx ama beklenen biçimde olmayan yanıt.
[[noreturn]] void gecersiz()
{
    throw KitapHatasi(u"yanit"_s, KitapMetinleri::SUNUCU_HATASI);
}

QByteArray jsonGovde(const QJsonObject& o)
{
    return QJsonDocument(o).toJson(QJsonDocument::Compact);
}

QJsonObject jsonNesne(const QByteArray& ham)
{
    const QJsonDocument belge = QJsonDocument::fromJson(ham);
    if (!belge.isObject())
        gecersiz();
    return belge.object();
}

QString kitapYolu(const QString& kitap)
{
    return QStringLiteral("v1/kitap/") + QString::fromLatin1(QUrl::toPercentEncoding(kitap));
}

// Aşama 4 uçlarının yanıt sınırları: hatalı sunucu belleği doldurmasın.
constexpr qint64 KUCUK_YANIT_AZAMI = 64 * 1024;
constexpr qint64 PARCA_YANITI_AZAMI = 4 * 1024 * 1024;   // sunucunun dilimi (KITAP_PARCA_MAX)
constexpr int KANIT_ARALIK_SAYISI_AZAMI = 1024;          // sunucu 32 sorar
constexpr qint64 SAYFA_GORUNTUSU_AZAMI = 32 * 1024 * 1024;   // sunucunun SAYFA_GORUNTUSU_MAX

// Biçimi bozuk kanıt yok sayılır: dosya yüklenir.
std::optional<Kanit> kanitCoz(const QJsonObject& o)
{
    static const QRegularExpression tuzDeseni(QRegularExpression::anchoredPattern(u"[0-9a-f]{32}"_s));
    const QString tuz = o.value(u"tuz").toString();
    const QJsonArray araliklar = o.value(u"araliklar").toArray();
    if (!tuzDeseni.match(tuz).hasMatch() || araliklar.isEmpty() || araliklar.size() > KANIT_ARALIK_SAYISI_AZAMI)
        return std::nullopt;
    Kanit k{QByteArray::fromHex(tuz.toLatin1()), {}};
    for (const QJsonValue& v : araliklar) {
        const QJsonArray a = v.toArray();
        const qint64 ofset = a.at(0).toInteger(-1), uzunluk = a.at(1).toInteger(-1);
        if (a.size() != 2 || ofset < 0 || uzunluk < 1)
            return std::nullopt;
        k.araliklar.append({ofset, uzunluk});
    }
    return k;
}

} // namespace

HttpKitapSunucusu::HttpKitapSunucusu(QUrl sunucu, QString token, int zamanAsimiMs, AgIptali iptal)
    // Yönlendirme izlenmez (JsonIstemcisi; Android istemcisi gibi): belirteç yalnız ayarlanan sunucuya gider.
    : istemci_(std::move(sunucu), zamanAsimiMs, std::move(iptal)), token_(std::move(token))
{
}

HttpKitapSunucusu::~HttpKitapSunucusu() = default;

// Ağ ve sunucu hatalarını KitapHatasi'na çevirir; ileti metinleri token/yol içermez. `kota_doldu` yanıtı kotayı
// taşımaz: metindeki sayı için kota onay ucundan bir kez sorulur (A1 m6; sorulamazsa sayısız metin).
template <class F>
auto HttpKitapSunucusu::cevir(F&& is) -> decltype(is())
{
    try {
        return is();
    } catch (const SunucuHatasi& h) {
        throw KitapHatasi(h.kod, h.kod == u"kota_doldu" ? kotaDolduMetni(bilinenKota()) : kitapHataMetni(h.kod),
                          h.durum);
    } catch (const AgHatasi&) {
        throw KitapHatasi(u"ag"_s, KitapMetinleri::SUNUCUYA_ULASILAMADI);
    }
}

qint64 HttpKitapSunucusu::bilinenKota()
{
    try {   // cevir'den geçmez: kötü sunucunun onay ucundaki kota_doldu'su döngü kurmaz
        return istemci_.cagir("GET", QStringLiteral("v1/kitap/onay"), token_).value(u"kota").toInteger(0);
    } catch (const std::exception&) {
        return 0;
    }
}

OnayDurumu HttpKitapSunucusu::onayDurumu()
{
    return cevir([&] {
        const QJsonObject y = istemci_.cagir("GET", QStringLiteral("v1/kitap/onay"), token_);
        OnayDurumu o;
        o.surum = y.value(u"version").toInt(0);
        o.kabul = y.value(u"accepted").toBool(false);
        o.kullanim = y.value(u"kullanim").toInteger(0);
        o.kota = y.value(u"kota").toInteger(0);
        return o;
    });
}

void HttpKitapSunucusu::onay(bool kabul)
{
    cevir([&] {
        istemci_.cagir("POST", QStringLiteral("v1/kitap/onay"), token_,
                       jsonGovde({{u"version"_s, ONAY_SURUMU}, {u"accepted"_s, kabul}}));
        return 0;
    });
}

YuklemeBaslangici HttpKitapSunucusu::yuklemeBaslat(QString sha256, qint64 boyut, QString ad, QString bicim)
{
    return cevir([&] {
        const QJsonObject y = istemci_.cagir(
            "POST", QStringLiteral("v1/kitap/yukleme"), token_,
            jsonGovde({{u"sha256"_s, sha256}, {u"boyut"_s, boyut}, {u"ad"_s, ad}, {u"bicim"_s, bicim}}));
        YuklemeBaslangici b;
        const QString durum = y.value(u"durum").toString();
        if (durum == u"var") {
            b.var = true;
            b.kitap = y.value(u"bookId").toString();
            if (b.kitap.isEmpty())
                gecersiz();
        } else if (durum == u"yukle") {
            b.yuklemeId = y.value(u"yuklemeId").toString();
            b.alinan = y.value(u"alinan").toInteger(0);
            if (b.yuklemeId.isEmpty())
                gecersiz();
            b.kanit = kanitCoz(y.value(u"kanit").toObject());
        } else {
            gecersiz();
        }
        return b;
    });
}

ParcaSonucu HttpKitapSunucusu::parcaGonder(QString yuklemeId, qint64 ofset, QByteArray parca)
{
    return cevir([&] {
        ParcaSonucu s;
        try {
            const QByteArray ham = istemci_.hamCagir(
                "PUT", QStringLiteral("v1/kitap/yukleme/%1?ofset=%2").arg(QString::fromLatin1(QUrl::toPercentEncoding(yuklemeId))).arg(ofset),
                token_, parca, "application/octet-stream");
            const QJsonObject y = jsonNesne(ham);
            if (y.value(u"durum").toString() == u"tamam") {
                s.kitap = y.value(u"bookId").toString();
                if (s.kitap.isEmpty())
                    gecersiz();
                s.alinan = ofset + parca.size();
            } else {
                if (!y.value(u"alinan").isDouble())
                    gecersiz();
                s.alinan = y.value(u"alinan").toInteger();
            }
        } catch (const SunucuHatasi& h) {
            if (h.durum == 409 && h.kod == u"ofset_uyusmuyor" && h.alinan) {
                s.alinan = *h.alinan;
                s.uyusmazlik = true;
                return s;
            }
            throw;
        }
        return s;
    });
}

void HttpKitapSunucusu::yuklemeIptal(QString yuklemeId)
{
    cevir([&] {
        const QString kimlik = QString::fromLatin1(QUrl::toPercentEncoding(yuklemeId));
        istemci_.cagir("DELETE", QStringLiteral("v1/kitap/yukleme/") + kimlik, token_);
        return 0;
    });
}

KitapDurumuYaniti HttpKitapSunucusu::durum(QString kitap)
{
    return cevir([&] {
        const QJsonObject y = istemci_.cagir("GET", kitapYolu(kitap) + QStringLiteral("/durum"), token_);
        KitapDurumuYaniti d;
        d.durum = y.value(u"durum").toString();
        if (d.durum.isEmpty())
            gecersiz();
        d.hata = y.value(u"hata").toString();
        const QJsonObject asil = y.value(u"asil").toObject();
        d.asilAdi = asil.value(u"ad").toString();
        d.asilBoyutu = asil.value(u"boyut").toInteger(0);
        return d;
    });
}

PaketManifesti HttpKitapSunucusu::paket(QString kitap)
{
    return cevir([&] {
        const QJsonObject y = istemci_.cagir("GET", kitapYolu(kitap) + QStringLiteral("/paket"), token_);
        PaketManifesti p;
        p.paketOzeti = y.value(u"paketOzeti").toString();
        p.bicimSurumu = y.value(u"bicimSurumu").toInt(0);
        if (p.paketOzeti.isEmpty() || !y.value(u"dosyalar").isArray())
            gecersiz();
        for (const QJsonValue& v : y.value(u"dosyalar").toArray()) {
            const QJsonObject o = v.toObject();
            PaketDosyasi d{o.value(u"yol").toString(), o.value(u"sha256").toString(), o.value(u"boyut").toInteger(-1)};
            if (d.yol.isEmpty() || d.sha256.isEmpty() || d.boyut < 0)
                gecersiz();
            p.dosyalar.append(d);
        }
        return p;
    });
}

QByteArray HttpKitapSunucusu::dosyaParcasi(QString kitap, QString yol, qint64 ofset)
{
    return cevir([&] {
        QStringList parcalar;
        for (const QString& p : yol.split(u'/'))
            parcalar << QString::fromLatin1(QUrl::toPercentEncoding(p));
        return istemci_.hamCagir("GET",
                                 kitapYolu(kitap) + QStringLiteral("/dosya/") + parcalar.join(u'/') +
                                     QStringLiteral("?ofset=%1").arg(ofset),
                                 token_);
    });
}

QByteArray HttpKitapSunucusu::asilParcasi(QString kitap, qint64 ofset)
{
    return cevir([&] {
        return istemci_.hamCagir("GET", kitapYolu(kitap) + QStringLiteral("/asil?ofset=%1").arg(ofset), token_);
    });
}

void HttpKitapSunucusu::sil(QString kitap)
{
    cevir([&] {
        istemci_.cagir("DELETE", kitapYolu(kitap), token_);
        return 0;
    });
}

// ---- PDF ----

QByteArray HttpKitapSunucusu::sayfaGoruntusu(const QString& kitap, int sayfa)
{
    if (sayfa < 1 || sayfa > SAYFA_NUMARASI_AZAMI)   // sunucunun deseni dışındaki numara hiç sorulmaz
        throw KitapHatasi(u"yerel"_s, KitapMetinleri::SAYFA_GORUNTUSU_YOK);
    return cevir([&] {
        const QByteArray veri =
            istemci_.hamCagir("GET", kitapYolu(kitap) + QStringLiteral("/sayfa/%1.webp").arg(sayfa), token_,
                              std::nullopt, "application/octet-stream", SAYFA_GORUNTUSU_AZAMI);
        if (veri.isEmpty())
            gecersiz();
        return veri;
    });
}

void HttpKitapSunucusu::bilgiYaz(const QString& kitap, const QString& baslik, const QString& yazar)
{
    cevir([&] {
        istemci_.cagir("POST", kitapYolu(kitap) + QStringLiteral("/bilgi"), token_,
                       jsonGovde({{u"baslik"_s, baslik}, {u"yazar"_s, yazar}}), KUCUK_YANIT_AZAMI);
        return 0;
    });
}

// ---- grupla paylaşma ----

QString HttpKitapSunucusu::kanitGonder(QString yuklemeId, QString ozet)
{
    return cevir([&] {
        const QString kimlik = QString::fromLatin1(QUrl::toPercentEncoding(yuklemeId));
        const QJsonObject y = istemci_.cagir("POST", QStringLiteral("v1/kitap/yukleme/%1/kanit").arg(kimlik), token_,
                                             jsonGovde({{u"ozet"_s, ozet}}), KUCUK_YANIT_AZAMI);
        const QString kitap = y.value(u"bookId").toString();
        if (y.value(u"durum").toString() != u"tamam" || kitap.isEmpty())
            gecersiz();
        return kitap;
    });
}

void HttpKitapSunucusu::paylas(QString kitap, QString ad)
{
    cevir([&] {
        const QJsonObject y = istemci_.cagir("POST", kitapYolu(kitap) + QStringLiteral("/paylas"), token_,
                                             jsonGovde({{u"ad"_s, ad}}), KUCUK_YANIT_AZAMI);
        if (!y.value(u"paylasildi").toBool(false))
            gecersiz();
        return 0;
    });
}

bool HttpKitapSunucusu::birak(QString kitap)
{
    return cevir([&] {
        const QJsonObject y = istemci_.cagir("POST", kitapYolu(kitap) + QStringLiteral("/birak"), token_,
                                             jsonGovde({}), KUCUK_YANIT_AZAMI);
        if (!y.value(u"grupta").isBool())
            gecersiz();
        return y.value(u"grupta").toBool();
    });
}

QString HttpKitapSunucusu::ekle(QString kitap)
{
    return cevir([&] {
        try {
            const QJsonObject y = istemci_.cagir("POST", kitapYolu(kitap) + QStringLiteral("/ekle"), token_,
                                                 jsonGovde({}), KUCUK_YANIT_AZAMI);
            if (y.value(u"durum").toString() != u"tamam" || y.value(u"bookId").toString() != kitap)
                gecersiz();
            return kitap;
        } catch (const SunucuHatasi& h) {
            if (h.durum == 404)   // raftaki liste bayat: paylaşan bırakmış ya da kitap silinmiş
                throw KitapHatasi(h.kod, KitapMetinleri::GRUPTAN_KALKMIS, h.durum);
            throw;
        }
    });
}

std::optional<GrupListesi> HttpKitapSunucusu::grupKitaplari(QString surum)
{
    return cevir([&]() -> std::optional<GrupListesi> {
        QString yol = QStringLiteral("v1/grup/kitaplar");
        const bool surumlu = grupSurumuGecerli(surum);
        if (surumlu)
            yol += QStringLiteral("?surum=") + surum;
        const QJsonObject y = istemci_.cagir("GET", yol, token_, std::nullopt, GrupOnbellegi::LISTE_AZAMI);
        if (surumlu && y.value(u"degismedi").toBool(false))
            return std::nullopt;
        if (!y.value(u"kitaplar").isArray())
            gecersiz();
        GrupListesi l;
        l.surum = y.value(u"surum").toString();
        if (!grupSurumuGecerli(l.surum))
            l.surum.clear();
        l.kitaplar = grupKitaplariCoz(y.value(u"kitaplar").toArray());
        return l;
    });
}

QByteArray HttpKitapSunucusu::grupKapagi(QString kitap, qint64 ofset)
{
    return cevir([&] {
        const QString kimlik = QString::fromLatin1(QUrl::toPercentEncoding(kitap));
        return istemci_.hamCagir("GET", QStringLiteral("v1/grup/kitaplar/%1/kapak?ofset=%2").arg(kimlik).arg(ofset),
                                 token_, std::nullopt, "application/octet-stream", PARCA_YANITI_AZAMI);
    });
}

// ---- Bağlantıdan ekle önizlemesi ----

namespace {

const QByteArray ONIZLEME_BASLIGI = QByteArrayLiteral("X-Onizleme-Kimlik");

// 202 → bekliyor (gövdede kimlik); 200 → ham sonuç ve başlıktaki kimlik. Sonuç JSON değilse ONIZLEME_HAZIRLANAMADI.
OnizlemeYaniti onizlemeYaniti(const JsonIstemcisi::Yanit& y)
{
    OnizlemeYaniti o;
    if (y.durum == 202) {
        const QString kimlik = jsonNesne(y.govde).value(u"kimlik").toString();
        if (!baglanti::onizlemeKimligiGecerli(kimlik))
            gecersiz();
        o.kimlik = kimlik;
        return o;
    }
    const QJsonDocument belge = QJsonDocument::fromJson(y.govde);
    if (!belge.isObject())
        throw KitapHatasi(u"onizleme_hazirlanamadi"_s, KitapMetinleri::ONIZLEME_HAZIRLANAMADI, y.durum);
    o.hazir = true;
    o.sonuc = belge.object();
    const QString kimlik = QString::fromLatin1(y.baslik);
    if (baglanti::onizlemeKimligiGecerli(kimlik))
        o.kimlik = kimlik;
    return o;
}

} // namespace

OnizlemeYaniti HttpKitapSunucusu::onizlemeBaslat(const QByteArray& html, const QString& kodlama)
{
    return cevir([&] {
        QString yol = QStringLiteral("v1/kitap/onizleme");
        if (!kodlama.isEmpty())
            yol += QStringLiteral("?kodlama=") + QString::fromLatin1(QUrl::toPercentEncoding(kodlama));
        return onizlemeYaniti(istemci_.yanitliCagir("POST", yol, token_, html, "text/html", ONIZLEME_YANITI_AZAMI,
                                                    ONIZLEME_BASLIGI));
    });
}

OnizlemeYaniti HttpKitapSunucusu::onizlemeAl(const QString& kimlik)
{
    if (!baglanti::onizlemeKimligiGecerli(kimlik))   // böyle bir iş olamaz: sunucuya sorulmaz
        throw KitapHatasi(u"not_found"_s, KitapMetinleri::ONIZLEME_HAZIRLANAMADI, 404);
    return cevir([&] {
        return onizlemeYaniti(istemci_.yanitliCagir("GET", QStringLiteral("v1/kitap/onizleme/") + kimlik, token_,
                                                    std::nullopt, "application/octet-stream", ONIZLEME_YANITI_AZAMI,
                                                    ONIZLEME_BASLIGI));
    });
}

OnizlemeYaniti HttpKitapSunucusu::onizlemeMd(const QJsonArray& parcalar)
{
    return cevir([&] {
        const QByteArray govde = jsonGovde({{u"surum"_s, 1}, {u"parcalar"_s, parcalar}});
        return onizlemeYaniti(istemci_.yanitliCagir("POST", QStringLiteral("v1/kitap/onizleme/md"), token_, govde,
                                                    "application/json", ONIZLEME_YANITI_AZAMI, ONIZLEME_BASLIGI));
    });
}

void HttpKitapSunucusu::onizlemeSil(const QString& kimlik)
{
    if (!baglanti::onizlemeKimligiGecerli(kimlik))
        return;
    cevir([&] {
        try {
            istemci_.cagir("DELETE", QStringLiteral("v1/kitap/onizleme/") + kimlik, token_, std::nullopt,
                           KUCUK_YANIT_AZAMI);
        } catch (const SunucuHatasi& h) {
            if (h.durum != 404)
                throw;
        }
        return 0;
    });
}

} // namespace kelam

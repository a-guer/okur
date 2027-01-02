#include "yardimci/SahteKitapSunucusu.h"

#include "cekirdek/kitaplarim/KitapMetinleri.h"

#include <QCryptographicHash>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

namespace kelam::sinama {

namespace {
constexpr qint64 PARCA = 4 * 1024 * 1024;
}

OnayDurumu SahteKitapSunucusu::onayDurumu()
{
    ++cagriSayisi;
    return {1, true, 0, qint64(5) << 30};
}

void SahteKitapSunucusu::onay(bool)
{
    ++cagriSayisi;
}

YuklemeBaslangici SahteKitapSunucusu::yuklemeBaslat(QString sha256, qint64 boyut, QString, QString)
{
    ++cagriSayisi;
    ++yuklemeBaslatSayisi;
    sha_ = sha256;
    boyut_ = boyut;
    alinan_ = baslangicAlinan;
    const QString kitap = QStringLiteral("u-") + sha256.left(32);
    if (var)
        return {true, kitap, QString(), 0};
    const QString oturum = QStringLiteral("y-") + sha256.left(12);   // aynı içerik aynı oturumu sürdürür
    if (!acikOturumlar.contains(oturum)) {
        if (oturumAzami > 0 && acikOturumlar.size() >= oturumAzami) {
            const QString kod = QStringLiteral("cok_fazla_yukleme");
            throw KitapHatasi(kod, kitapHataMetni(kod), 429);
        }
        acikOturumlar.append(oturum);
    }
    return {false, QString(), oturum, alinan_, kanit};
}

ParcaSonucu SahteKitapSunucusu::parcaGonder(QString yuklemeId, qint64 ofset, QByteArray parca)
{
    ++cagriSayisi;
    ofsetler.append(ofset);
    boylar.append(parca.size());
    if (!uyusmazlikAlinanlari.isEmpty()) {
        alinan_ = uyusmazlikAlinanlari.takeFirst();
        return {alinan_, QString(), true};
    }
    if (ofset != alinan_)
        return {alinan_, QString(), true};
    alinan_ += parca.size();
    if (alinan_ >= boyut_) {
        acikOturumlar.removeAll(yuklemeId);
        return {alinan_, QStringLiteral("u-") + sha_.left(32), false};
    }
    return {alinan_, QString(), false};
}

void SahteKitapSunucusu::yuklemeIptal(QString yuklemeId)
{
    ++cagriSayisi;
    iptalIstekleri.append(yuklemeId);
    if (iptaleUlasilamaz)
        throw KitapHatasi(QStringLiteral("ag"), KitapMetinleri::SUNUCUYA_ULASILAMADI);
    if (acikOturumlar.removeAll(yuklemeId) == 0)
        throw KitapHatasi(QStringLiteral("not_found"), kitapHataMetni(QStringLiteral("not_found")), 404);
}

KitapDurumuYaniti SahteKitapSunucusu::durum(QString)
{
    ++cagriSayisi;
    return {durumDegeri, QString(), asilAdi, asilBildirilenBoyut >= 0 ? asilBildirilenBoyut : qint64(asil.size())};
}

PaketManifesti SahteKitapSunucusu::paket(QString)
{
    ++cagriSayisi;
    QFile f(fiksturKlasoru + QStringLiteral("/manifestler/") + paketKimligi + QStringLiteral(".json"));
    if (!f.open(QIODevice::ReadOnly))
        throw KitapHatasi(QStringLiteral("yerel"), QStringLiteral("fikstür yok"));
    const QJsonObject m = QJsonDocument::fromJson(f.readAll()).object();
    PaketManifesti p;
    p.paketOzeti = m.value(u"paketOzeti").toString();
    p.bicimSurumu = m.value(u"bicimSurumu").toInt();
    for (const QJsonValue& v : m.value(u"dosyalar").toArray()) {
        const QJsonObject o = v.toObject();
        p.dosyalar.append({o.value(u"yol").toString(), o.value(u"sha256").toString(), o.value(u"boyut").toInteger()});
    }
    return p;
}

QByteArray SahteKitapSunucusu::dosyaParcasi(QString, QString yol, qint64 ofset)
{
    ++cagriSayisi;
    istenenDosyalar.append(yol);
    QFile f(fiksturKlasoru + u'/' + paketKimligi + u'/' + yol);
    if (!f.open(QIODevice::ReadOnly))
        throw KitapHatasi(QStringLiteral("not_found"), QStringLiteral("dosya yok"), 404);
    f.seek(ofset);
    QByteArray veri = f.read(PARCA);
    if (yol == bozukYol && ofset == 0 && !veri.isEmpty())
        veri[0] = char(veri[0] ^ 0x55);
    return veri;
}

QByteArray SahteKitapSunucusu::asilParcasi(QString, qint64 ofset)
{
    ++cagriSayisi;
    ++asilParcaSayisi;
    return asil.mid(int(ofset), int(PARCA));
}

void SahteKitapSunucusu::sil(QString)
{
    ++cagriSayisi;
}

QByteArray SahteKitapSunucusu::sayfaGoruntusu(const QString& kitap, int sayfa)
{
    ++cagriSayisi;
    sayfaIstekleri.append(kitap + u'/' + QString::number(sayfa));
    if (sayfaUlasilamaz)
        throw KitapHatasi(QStringLiteral("ag"), KitapMetinleri::SUNUCUYA_ULASILAMADI);
    if (!sayfalar.contains(sayfa))
        throw KitapHatasi(QStringLiteral("sayfa_yok"), kitapHataMetni(QStringLiteral("sayfa_yok")), 404);
    return sayfalar.value(sayfa);
}

void SahteKitapSunucusu::bilgiYaz(const QString& kitap, const QString& baslik, const QString& yazar)
{
    ++cagriSayisi;
    bilgiler.append({kitap, baslik, yazar});
    if (bilgiUlasilamaz)
        throw KitapHatasi(QStringLiteral("ag"), KitapMetinleri::SUNUCUYA_ULASILAMADI);
}

QString SahteKitapSunucusu::kanitGonder(QString yuklemeId, QString ozet)
{
    ++cagriSayisi;
    kanitYanitlari.append(ozet);
    if (!kanitHatasi.isEmpty()) {
        if (kanitHataDurumu > 0)
            kanit.reset();   // sunucu kanıtı harcadı
        throw KitapHatasi(kanitHatasi, kitapHataMetni(kanitHatasi), kanitHataDurumu);
    }
    kanit.reset();
    if (ozet != kanitOzeti) {
        const QString kod = QStringLiteral("kanit_uyusmuyor");
        throw KitapHatasi(kod, kitapHataMetni(kod), 400);
    }
    acikOturumlar.removeAll(yuklemeId);
    return QStringLiteral("u-") + sha_.left(32);
}

// ---- grupla paylaşma ----

void SahteKitapSunucusu::grupDenetle() const
{
    if (cevrimdisi)
        throw KitapHatasi(QStringLiteral("ag"), KitapMetinleri::SUNUCUYA_ULASILAMADI);
    if (!grupHatasi.isEmpty())
        throw KitapHatasi(grupHatasi, kitapHataMetni(grupHatasi), grupHataDurumu);
}

void SahteKitapSunucusu::paylas(QString kitap, QString ad)
{
    ++cagriSayisi;
    paylasilanlar.append({kitap, ad});
    grupDenetle();
}

bool SahteKitapSunucusu::birak(QString kitap)
{
    ++cagriSayisi;
    birakilanlar.append(kitap);
    grupDenetle();
    return grupta;
}

QString SahteKitapSunucusu::ekle(QString kitap)
{
    ++cagriSayisi;
    eklenenler.append(kitap);
    grupDenetle();
    for (GrupKitabi& k : grup)
        if (k.kimlik == kitap) {
            k.bende = true;
            return kitap;
        }
    throw KitapHatasi(QStringLiteral("not_found"), KitapMetinleri::GRUPTAN_KALKMIS, 404);
}

std::optional<GrupListesi> SahteKitapSunucusu::grupKitaplari(QString surum)
{
    ++cagriSayisi;
    listeIstekleri.append(surum);
    grupDenetle();
    if (grupUcuYok)
        throw KitapHatasi(QStringLiteral("not_found"), kitapHataMetni(QStringLiteral("not_found")), 404);
    QJsonArray liste;
    for (const GrupKitabi& k : std::as_const(grup))
        liste.append(k.json());
    const QByteArray ozet = QCryptographicHash::hash(QJsonDocument(liste).toJson(), QCryptographicHash::Sha256);
    const QString simdiki = QString::fromLatin1(ozet.toHex().left(16));
    if (surum == simdiki)
        return std::nullopt;
    return GrupListesi{simdiki, grup};
}

QByteArray SahteKitapSunucusu::grupKapagi(QString kitap, qint64 ofset)
{
    ++cagriSayisi;
    kapakIstekleri.append(kitap);
    grupDenetle();
    if (!kapaklar.contains(kitap))
        throw KitapHatasi(QStringLiteral("not_found"), kitapHataMetni(QStringLiteral("not_found")), 404);
    return kapaklar.value(kitap).mid(qsizetype(ofset), qsizetype(PARCA));
}

namespace {
[[noreturn]] void onizlemeYok()
{
    throw KitapHatasi(QStringLiteral("not_found"), kitapHataMetni(QStringLiteral("not_found")), 404);
}
} // namespace

OnizlemeYaniti SahteKitapSunucusu::onizlemeBaslat(const QByteArray& html, const QString& kodlama)
{
    if (!onizlemeBaslatKancasi)
        onizlemeYok();
    return onizlemeBaslatKancasi(html, kodlama);
}

OnizlemeYaniti SahteKitapSunucusu::onizlemeAl(const QString& kimlik)
{
    if (!onizlemeAlKancasi)
        onizlemeYok();
    return onizlemeAlKancasi(kimlik);
}

OnizlemeYaniti SahteKitapSunucusu::onizlemeMd(const QJsonArray& parcalar)
{
    if (!onizlemeMdKancasi)
        onizlemeYok();
    return onizlemeMdKancasi(parcalar);
}

void SahteKitapSunucusu::onizlemeSil(const QString& kimlik)
{
    if (onizlemeSilKancasi)
        onizlemeSilKancasi(kimlik);
}

} // namespace kelam::sinama

#include "cekirdek/kulliyat/KitaplarimPaketi.h"

#include "cekirdek/kulliyat/Kulliyat.h"

#include <QCryptographicHash>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

#include <cmath>
#include <optional>

namespace kelam {

namespace {
PaketDenetimi sonuc(PaketDenetimi d, QString* ayrinti, const QString& ileti)
{
    if (ayrinti)
        *ayrinti = ileti;
    return d;
}
} // namespace

PaketDenetimi kitaplarimPaketiniDenetle(const Kulliyat& kulliyat, const QString& kimlik, QString* ayrinti)
{
    if (ayrinti)
        ayrinti->clear();
    try {
        kulliyat.kitaplarimUnut(kimlik);   // denetim diskteki gerçek dosyaları görmeli
        const auto kitap = kulliyat.kitap(kimlik);
        if (!kitap)
            return sonuc(PaketDenetimi::Eksik, ayrinti, QStringLiteral("Kitap paketi bulunamadı."));

        QFile dosya(kitap->kaynak);
        if (!dosya.open(QIODevice::ReadOnly))
            return sonuc(PaketDenetimi::Eksik, ayrinti, QStringLiteral("book.json açılamadı."));
        const QJsonObject meta = QJsonDocument::fromJson(dosya.readAll()).object().value(u"meta").toObject();
        // Sunucu hep pozitif tamsayı yazar; dizgi, kesirli, eksik ya da < 1 değer okunamamış pakettir.
        const QJsonValue surum = meta.value(u"bicimSurumu");
        if (!surum.isDouble() || surum.toDouble() < 1 || surum.toDouble() != std::floor(surum.toDouble()))
            return sonuc(PaketDenetimi::Eksik, ayrinti, QStringLiteral("Paket biçim sürümü okunamadı."));
        if (surum.toDouble() > DESTEKLENEN_BICIM_SURUMU)
            return sonuc(PaketDenetimi::YeniSurumGerekli, ayrinti,
                         QStringLiteral("Bu kitap daha yeni bir paket biçimiyle hazırlanmış; uygulamayı güncelleyin."));

        if (!meta.value(u"metinOzetleri").isArray())
            return sonuc(PaketDenetimi::MetinUyusmuyor, ayrinti, QStringLiteral("Pakette metin özetleri yok."));
        const QJsonArray ozetler = meta.value(u"metinOzetleri").toArray();
        const int bolumSayisi = int(kulliyat.bolumler(*kitap).size());
        if (bolumSayisi == 0)
            return sonuc(PaketDenetimi::MetinUyusmuyor, ayrinti, QStringLiteral("Pakette bölüm yok."));
        if (ozetler.size() != bolumSayisi)
            return sonuc(PaketDenetimi::MetinUyusmuyor, ayrinti,
                         QStringLiteral("Bölüm sayısı özet sayısıyla uyuşmuyor (%1 / %2).").arg(bolumSayisi).arg(ozetler.size()));
        // v3: her bölümün durumu (biçim ≥ 3 ve dizi; Kulliyat'ın okuduğu koşul); yoksa (v1, v2) hepsi hazır.
        std::optional<QJsonArray> durumlar;
        if (surum.toDouble() >= 3 && meta.value(u"bolumDurumu").isArray())
            durumlar = meta.value(u"bolumDurumu").toArray();
        if (durumlar && durumlar->size() != bolumSayisi)
            return sonuc(PaketDenetimi::MetinUyusmuyor, ayrinti,
                         QStringLiteral("Bölüm sayısı bölüm durumu sayısıyla uyuşmuyor (%1 / %2).")
                             .arg(bolumSayisi)
                             .arg(durumlar->size()));
        const auto hazir = [&](int i) { return !durumlar || durumlar->at(i).toString() == u"hazir"; };
        for (int i = 0; i < bolumSayisi; ++i) {
            if (!hazir(i) && !ozetler[i].isNull())
                return sonuc(PaketDenetimi::MetinUyusmuyor, ayrinti,
                             QStringLiteral("%1. bölüm bekliyor ama özet taşıyor.").arg(i + 1));
            if (hazir(i) && !ozetler[i].isString())
                return sonuc(PaketDenetimi::MetinUyusmuyor, ayrinti,
                             QStringLiteral("%1. bölümün metin özeti yok.").arg(i + 1));
        }
        int uyusmayan = -1;
        kulliyat.kitaplarimTara(*kitap, [&](const Bolum& b) {
            if (!hazir(b.sira))
                return true;   // bekleyen bölüm: metni yok
            const QString ozet =
                QString::fromLatin1(QCryptographicHash::hash(b.metin.toUtf8(), QCryptographicHash::Sha256).toHex());
            if (ozet != ozetler[b.sira].toString())
                uyusmayan = b.sira;
            return uyusmayan < 0;
        });
        if (uyusmayan >= 0)
            return sonuc(PaketDenetimi::MetinUyusmuyor, ayrinti,
                         QStringLiteral("%1. bölümün metni sunucudakiyle aynı değil.").arg(uyusmayan + 1));
        return PaketDenetimi::Tamam;
    } catch (const KulliyatHatasi& h) {
        return sonuc(PaketDenetimi::Eksik, ayrinti, QString::fromStdString(h.what()));
    }
}

bool paketBuyudu(const QJsonObject& eskiMeta, const QJsonObject& yeniMeta)
{
    if (!eskiMeta.value(u"bolumDurumu").isArray() || !yeniMeta.value(u"bolumDurumu").isArray())
        return false;
    if (!eskiMeta.value(u"metinOzetleri").isArray() || !yeniMeta.value(u"metinOzetleri").isArray())
        return false;
    const QJsonArray eski = eskiMeta.value(u"metinOzetleri").toArray();
    const QJsonArray yeni = yeniMeta.value(u"metinOzetleri").toArray();
    if (yeni.size() < eski.size())
        return false;
    for (qsizetype i = 0; i < eski.size(); ++i) {
        if (!eski.at(i).isString())   // eskide bekleyen bölüm
            continue;
        if (!yeni.at(i).isString() || yeni.at(i).toString() != eski.at(i).toString())
            return false;
    }
    return true;
}

QJsonObject kuruluPaketMetasi(const QString& kok, const QString& kimlik)
{
    static constexpr qint64 META_DOSYA_AZAMI = 8 * 1024 * 1024;   // book.json bölüm metnini taşımaz: küçüktür
    if (kimlik.isEmpty() || kimlik.startsWith(u'.') || kimlik.contains(u'/') || kimlik.contains(u'\\'))
        return {};
    const QString klasor = kok + u'/' + kimlik;
    const QString yol = klasor + QStringLiteral("/book.json");
    const QFileInfo bilgi(yol);
    if (QFileInfo(klasor).isSymLink() || bilgi.isSymLink() || !bilgi.isFile() || bilgi.size() > META_DOSYA_AZAMI)
        return {};
    QFile dosya(yol);
    if (!dosya.open(QIODevice::ReadOnly))
        return {};
    return QJsonDocument::fromJson(dosya.readAll()).object().value(u"meta").toObject();
}

QPair<QString, QString> kitaplarimKunyesi(const QString& kok, const QString& kimlik, const QString& kayitBasligi,
                                          const QString& kayitYazari)
{
    if (!kayitBasligi.isEmpty())
        return {kayitBasligi, kayitYazari};
    if (!kitaplarimKimligi(kimlik))
        return {};
    const QJsonObject meta = kuruluPaketMetasi(kok, kimlik);
    const QJsonValue baslik = meta.value(u"title"), yazar = meta.value(u"author");
    return {baslik.isString() ? baslik.toString() : QString(), yazar.isString() ? yazar.toString() : QString()};
}

} // namespace kelam

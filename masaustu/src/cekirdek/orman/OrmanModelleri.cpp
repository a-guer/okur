#include "cekirdek/orman/OrmanModelleri.h"

#include "cekirdek/orman/Java.h"

#include <QFile>
#include <QtEndian>
#include <QtLogging>

#include <bit>
#include <cstring>

using namespace Qt::StringLiterals;

namespace kelam::orman {

namespace {

// Paket başlığı (ad hariç): u32 köşe sayısı, u32 indeks sayısı, 6 f32 sınır, 16 f32 renk kaydırması.
constexpr qsizetype BASLIK_BAYTI = 2 * 4 + 6 * 4 + 16 * 4;

quint32 u32(const QByteArray& b, qsizetype yer) { return qFromLittleEndian<quint32>(b.constData() + yer); }
float f32(const QByteArray& b, qsizetype yer) { return std::bit_cast<float>(u32(b, yer)); }

// Bir modelin paketteki yeri; köşeleri ve indeksleri tablonun hepsi okunduktan sonra birleşik tamponlara kopyalanır.
struct HamModel {
    qsizetype paket;
    qsizetype koseBasi;     // paketteki ilk köşenin bayt yeri
    qsizetype indeksBasi;   // paketteki ilk u16 indeksin bayt yeri
};

QByteArray kaynakOku(const QString& yol, QString* hata)
{
    QFile f(yol);
    if (!f.open(QIODevice::ReadOnly)) {
        *hata = u"%1 açılamadı: %2"_s.arg(yol, f.errorString());
        return {};
    }
    return f.readAll();
}

} // namespace

std::shared_ptr<const OrmanModelleri> OrmanModelleri::oku(const QList<QByteArray>& paketler, QString* hata)
{
    const auto hataVer = [hata](const QString& ileti) {
        if (hata)
            *hata = ileti;
        return std::shared_ptr<const OrmanModelleri>();
    };
    std::shared_ptr<OrmanModelleri> sonuc(new OrmanModelleri);
    QList<HamModel> hamlar;
    quint32 koseToplami = 0;
    quint32 indeksToplami = 0;
    for (qsizetype p = 0; p < paketler.size(); ++p) {
        const QByteArray& b = paketler[p];
        if (b.size() < 8 || !b.startsWith("KKF1"))
            return hataVer(u"Orman model paketi %1 KKF1 paketi değil"_s.arg(p + 1));
        const quint32 modelSayisi = u32(b, 4);
        qsizetype yer = 8;
        for (quint32 m = 0; m < modelSayisi; ++m) {
            const QString eksik = u"Orman model paketi %1 kısa: %2. model eksik"_s.arg(p + 1).arg(m + 1);
            if (b.size() - yer < 1)
                return hataVer(eksik);
            const qsizetype adBoyu = quint8(b[yer]);
            ++yer;
            if (b.size() - yer < adBoyu + BASLIK_BAYTI)
                return hataVer(eksik);
            OrmanModeli model;
            model.ad = QString::fromUtf8(b.constData() + yer, adBoyu);
            yer += adBoyu;
            model.koseSayisi = u32(b, yer);
            model.indeksSayisi = u32(b, yer + 4);
            yer += 8;
            model.minX = f32(b, yer);
            model.minY = f32(b, yer + 4);
            model.minZ = f32(b, yer + 8);
            model.maxX = f32(b, yer + 12);
            model.maxY = f32(b, yer + 16);
            model.maxZ = f32(b, yer + 20);
            yer += 24;
            // Kotlin maxOf(-minX, maxX, -minZ, maxZ): soldan Math.max (-0 < +0).
            model.yaricap = maxF(maxF(maxF(-model.minX, model.maxX), -model.minZ), model.maxZ);
            for (int renk = 0; renk < 8; ++renk, yer += 8)
                model.renkKaydirma[renk] = QVector2D(f32(b, yer), f32(b, yer + 4));
            // Köşeler, u16 indeksler, sonra paketin başından 4 bayta dolgu.
            const qint64 koseBaytlari = qint64(model.koseSayisi) * KOSE_BAYTI;
            const qint64 indeksBaytlari = qint64(model.indeksSayisi) * 2;
            const qint64 son = yer + koseBaytlari + indeksBaytlari;
            const qint64 dolgu = (4 - son % 4) % 4;
            if (qint64(b.size()) < son + dolgu)
                return hataVer(eksik);
            model.ilkKose = koseToplami;
            model.ilkIndeks = indeksToplami;
            hamlar.append({p, yer, qsizetype(yer + koseBaytlari)});
            sonuc->modeller_.append(model);
            koseToplami += model.koseSayisi;
            indeksToplami += model.indeksSayisi;
            yer = qsizetype(son + dolgu);
        }
    }
    for (qsizetype i = 0; i < sonuc->modeller_.size(); ++i) {
        const QString& ad = sonuc->modeller_[i].ad;
        if (sonuc->adlar_.contains(ad))
            return hataVer(u"Orman modeli birden çok pakette var: %1"_s.arg(ad));
        sonuc->adlar_.insert(ad, i);
    }

    // Kotlin gibi makinenin bayt sırasına çevrilir; normalin dolgu baytı 0 yazılır.
    sonuc->koseler_ = QByteArray(qsizetype(koseToplami) * KOSE_BAYTI, Qt::Uninitialized);
    sonuc->indeksler_.reserve(indeksToplami);
    char* kose = sonuc->koseler_.data();
    for (qsizetype i = 0; i < hamlar.size(); ++i) {
        const HamModel& ham = hamlar[i];
        const OrmanModeli& model = sonuc->modeller_[i];
        const QByteArray& b = paketler[ham.paket];
        for (quint32 k = 0; k < model.koseSayisi; ++k, kose += KOSE_BAYTI) {
            const qsizetype yer = ham.koseBasi + qsizetype(k) * KOSE_BAYTI;
            const float konum[3] = {f32(b, yer), f32(b, yer + 4), f32(b, yer + 8)};
            std::memcpy(kose, konum, sizeof konum);
            kose[12] = b[yer + 12];
            kose[13] = b[yer + 13];
            kose[14] = b[yer + 14];
            kose[15] = 0;
            const quint16 uv[2] = {qFromLittleEndian<quint16>(b.constData() + yer + 16),
                                   qFromLittleEndian<quint16>(b.constData() + yer + 18)};
            std::memcpy(kose + 16, uv, sizeof uv);
        }
        // Paketin indeksleri modelin kendi ilk köşesinden sayar; birleşik tamponun başından sayınca her model aynı
        // köşe dizisinden çizilir.
        for (quint32 k = 0; k < model.indeksSayisi; ++k)
            sonuc->indeksler_.append(model.ilkKose
                                     + qFromLittleEndian<quint16>(b.constData() + ham.indeksBasi + qsizetype(k) * 2));
    }
    return sonuc;
}

std::shared_ptr<const OrmanModelleri> OrmanModelleri::yukle()
{
    static const std::shared_ptr<const OrmanModelleri> yuklenen = [] {
        QString hata;
        QList<QByteArray> paketler;
        for (const QString& yol : {u":/orman/models.bin"_s, u":/orman/hills.bin"_s}) {
            paketler.append(kaynakOku(yol, &hata));
            if (!hata.isEmpty())
                break;
        }
        std::shared_ptr<const OrmanModelleri> m = hata.isEmpty() ? oku(paketler, &hata) : nullptr;
        if (!m)
            qWarning("Orman modelleri okunamadı: %s", qPrintable(hata));
        return m;
    }();
    return yuklenen;
}

const OrmanModeli* OrmanModelleri::bul(const QString& ad) const
{
    const auto o = adlar_.constFind(ad);
    return o == adlar_.cend() ? nullptr : &modeller_[*o];
}

QImage ormanDokusu()
{
    static const QImage doku = [] {
        const QImage okunan(u":/orman/forest_texture.png"_s);
        if (okunan.isNull())
            qWarning("Orman dokusu okunamadı: :/orman/forest_texture.png");
        return okunan.convertToFormat(QImage::Format_RGBA8888);
    }();
    return doku;
}

} // namespace kelam::orman

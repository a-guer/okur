#include "cekirdek/anytype/HerkulAnlamlari.h"

#include "cekirdek/arama/Katlama.h"
#include "cekirdek/kulliyat/Kulliyat.h"

#include <QCryptographicHash>
#include <QDataStream>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QLoggingCategory>
#include <QMap>
#include <QSaveFile>
#include <QSet>

#include <algorithm>
#include <new>

Q_LOGGING_CATEGORY(lcHerkulAnlam, "kelam.anytype.herkul")

namespace kelam {

namespace {

constexpr quint32 IM = 0x4F4B4841;   // "OKHA"
// Bit kaymasında dev ayırma olmasın: her sayı okunmadan önce sınırına bakılır.
constexpr quint32 EN_COK_KITAP = 1u << 12;     // yerlerin kitap alanı 12 bit
constexpr quint32 EN_COK_KELIME = 5'000'000;
constexpr quint32 EN_COK_ANLAM = 1'000'000;
constexpr quint32 EN_COK_YER = 10'000'000;
constexpr qint64 EN_COK_DOSYA = 512LL * 1024 * 1024;
constexpr int SHA1_BOYU = 20;

// Kelime başına QHash yerine küçük liste: kelimelerin çoğunun 1–3 anlamı var, boş olmayan her QHash ~1,7 KB ayırıyordu
// (36,5 bin kelimede ~60 MB; denetim M1).
struct Toplanan {
    QList<AnlamSayisi> anlamlar;    // anlam → kez (doğrusal arama)
    QList<quint32> yerler;          // geçici kitap sırasıyla; aynı bölüm art arda gelir
};

void anlamEkle(QList<AnlamSayisi>& l, const QString& anlam)
{
    for (AnlamSayisi& a : l)
        if (a.anlam == anlam) {
            ++a.sayi;
            return;
        }
    l.append({anlam, 1});
}

bool anlamOnce(const AnlamSayisi& x, const AnlamSayisi& y)
{
    return x.sayi != y.sayi ? x.sayi > y.sayi : x.anlam < y.anlam;
}

} // namespace

std::optional<HerkulAnlamlari> HerkulAnlamlari::kur(const Kulliyat& kulliyat, const QList<KitapBolumu>* yalniz,
                                                    const std::atomic_bool* dur)
{
    const auto durdu = [dur] { return dur && dur->load(); };
    if (durdu())
        return std::nullopt;

    // Taranacak kitaplar ve bölümler (yalniz verilmişse kitapların ilk görüldüğü sırayla, bölümler sıralı).
    QList<std::pair<KitapBilgisi, QList<int>>> plan;
    int atlanan = 0;   // okunamayan bölüm (bölüm listesi okunamayan kitap bir sayılır): dizin eksik
    if (yalniz) {
        QStringList sira;
        QHash<QString, QSet<int>> istenen;
        for (const KitapBolumu& kb : *yalniz) {
            if (!istenen.contains(kb.kitap))
                sira << kb.kitap;
            istenen[kb.kitap].insert(kb.bolum);
        }
        for (const QString& kimlik : std::as_const(sira)) {
            try {
                const std::optional<KitapBilgisi> kitap = kulliyat.kitap(kimlik);
                if (!kitap)
                    continue;
                const int n = int(kulliyat.bolumler(*kitap).size());
                QList<int> bolumler;
                for (int b : istenen.value(kimlik))
                    if (b >= 0 && b < n)
                        bolumler << b;
                std::sort(bolumler.begin(), bolumler.end());
                if (!bolumler.isEmpty())
                    plan.append({*kitap, bolumler});
            } catch (const std::exception& h) {
                qCWarning(lcHerkulAnlam).noquote() << "Kitap anlam dizinine alınamadı:" << kimlik << h.what();
                ++atlanan;
            }
        }
    } else {
        for (const KitapBilgisi& kitap : kulliyat.kitaplar()) {   // fırlatabilir: külliyat yok
            plan.append({kitap, {}});
        }
    }

    QStringList kitaplar;   // geçici sıra
    QHash<QString, Toplanan> toplanan;
    int parca = 0;
    for (auto& [kitap, bolumler] : plan) {
        if (durdu())
            return std::nullopt;
        if (kitaplar.size() >= qsizetype(EN_COK_KITAP)) {
            qCWarning(lcHerkulAnlam) << "Anlam dizininde kitap sınırı aşıldı:" << kitap.kimlik;
            ++atlanan;
            break;
        }
        try {
            if (!yalniz) {
                const int n = int(kulliyat.bolumler(kitap).size());
                for (int b = 0; b < n; ++b)
                    bolumler << b;
            }
        } catch (const std::exception& h) {
            qCWarning(lcHerkulAnlam).noquote() << "Kitap anlam dizinine alınamadı:" << kitap.kimlik << h.what();
            ++atlanan;
            continue;
        }
        const quint32 kitapSirasi = quint32(kitaplar.size());
        bool kullanildi = false;
        for (const int b : std::as_const(bolumler)) {
            if (durdu())
                return std::nullopt;
            if (quint32(b) > BOLUM_MASKESI) {
                ++atlanan;
                continue;
            }
            Bolum bolum;
            try {
                bolum = kulliyat.bolum(kitap, b);
            } catch (const std::exception& h) {
                qCWarning(lcHerkulAnlam).noquote() << "Bölüm anlam dizinine alınamadı:" << kitap.kimlik << b << h.what();
                ++atlanan;
                continue;
            }
            const quint32 yer = (kitapSirasi << BOLUM_BITI) | quint32(b);
            for (const Sayfa& sayfa : std::as_const(bolum.sayfalar))
                for (const QList<Blok>* liste : {&sayfa.bloklar, &sayfa.dipnotlar})
                    for (const Blok& blok : *liste)
                        for (const Parca& p : blok.parcalar) {
                            if (p.anlam.isEmpty() || p.metin.trimmed().isEmpty())
                                continue;
                            const QString anahtar = katliAnahtar(p.metin);
                            if (anahtar.isEmpty())
                                continue;
                            ++parca;
                            Toplanan& t = toplanan[anahtar];
                            anlamEkle(t.anlamlar, p.anlam.trimmed());
                            if (t.yerler.isEmpty() || t.yerler.last() != yer)
                                t.yerler << yer;
                            kullanildi = true;
                        }
        }
        if (kullanildi)
            kitaplar << kitap.kimlik;
    }
    if (durdu())
        return std::nullopt;

    // Kitap tablosu sıralanır; yerler yeni sıraya çevrilir.
    HerkulAnlamlari h;
    h.parca_ = parca;
    h.atlanan_ = atlanan;
    h.kitaplar_ = kitaplar;
    std::sort(h.kitaplar_.begin(), h.kitaplar_.end());
    QList<quint32> yeniSira(kitaplar.size());
    for (int i = 0; i < kitaplar.size(); ++i)
        yeniSira[i] = quint32(std::lower_bound(h.kitaplar_.cbegin(), h.kitaplar_.cend(), kitaplar[i]) - h.kitaplar_.cbegin());
    h.kelimeler_.reserve(toplanan.size());
    // Dönüştürülen girdi hemen silinir: geçici ve kalıcı yapı aynı anda bütünüyle yaşamasın (M1).
    for (auto it = toplanan.begin(); it != toplanan.end(); it = toplanan.erase(it)) {
        Kelime k;
        k.anlamlar = std::move(it->anlamlar);
        std::sort(k.anlamlar.begin(), k.anlamlar.end(), anlamOnce);
        k.anlamlar.squeeze();
        k.yerler = std::move(it->yerler);
        for (quint32& y : k.yerler)
            y = (yeniSira[y >> BOLUM_BITI] << BOLUM_BITI) | (y & BOLUM_MASKESI);
        std::sort(k.yerler.begin(), k.yerler.end());
        k.yerler.erase(std::unique(k.yerler.begin(), k.yerler.end()), k.yerler.end());
        k.yerler.squeeze();
        h.kelimeler_.insert(it.key(), std::move(k));
    }
    return h;
}

QList<AnlamSayisi> HerkulAnlamlari::anlamlar(const QString& katli) const
{
    const auto it = kelimeler_.constFind(katli);
    return it == kelimeler_.cend() ? QList<AnlamSayisi>() : it->anlamlar;
}

QList<KitapBolumu> HerkulAnlamlari::gectigiBolumler(const QString& katli) const
{
    QList<KitapBolumu> l;
    const auto it = kelimeler_.constFind(katli);
    if (it == kelimeler_.cend())
        return l;
    l.reserve(it->yerler.size());
    for (const quint32 y : it->yerler)
        l.append({kitaplar_.at(y >> BOLUM_BITI), int(y & BOLUM_MASKESI)});
    return l;
}

QStringList HerkulAnlamlari::anahtarlar() const
{
    QStringList l = kelimeler_.keys();
    std::sort(l.begin(), l.end());
    return l;
}

bool HerkulAnlamlari::kaydet(const QString& dosya, const QByteArray& parmakIzi) const
{
    if (eksik()) {   // eksik dizin tam parmak iziyle kalıcılaşmasın (I1)
        qCWarning(lcHerkulAnlam) << "Eksik anlam dizini kaydedilmez:" << atlanan_ << "bölüm okunamadı";
        return false;
    }
    try {
        QByteArray govde;
        {
            QDataStream g(&govde, QIODevice::WriteOnly);
            g.setVersion(QDataStream::Qt_6_5);
            g << quint32(kitaplar_.size());
            for (const QString& k : kitaplar_)
                g << k;
            g << qint32(parca_) << quint32(kelimeler_.size());
            for (const QString& anahtar : anahtarlar()) {   // sıralı: aynı dizin aynı dosya
                const Kelime& k = *kelimeler_.constFind(anahtar);
                g << anahtar << quint32(k.anlamlar.size());
                for (const AnlamSayisi& a : k.anlamlar)
                    g << a.anlam << qint32(a.sayi);
                g << quint32(k.yerler.size());
                for (const quint32 y : k.yerler)
                    g << y;
            }
            if (g.status() != QDataStream::Ok)
                return false;
        }
        if (!QDir().mkpath(QFileInfo(dosya).absolutePath()))
            return false;
        QSaveFile f(dosya);
        if (!f.open(QIODevice::WriteOnly))
            return false;
        QDataStream g(&f);
        g.setVersion(QDataStream::Qt_6_5);
        g << IM << BICIM_SURUMU << parmakIzi << govde;
        g.writeRawData(QCryptographicHash::hash(govde, QCryptographicHash::Sha1).constData(), SHA1_BOYU);
        if (g.status() != QDataStream::Ok) {
            f.cancelWriting();
            return false;
        }
        return f.commit();
    } catch (const std::exception& h) {
        qCWarning(lcHerkulAnlam).noquote() << "Anlam dizini yazılamadı:" << h.what();
        return false;
    }
}

std::optional<HerkulAnlamlari> HerkulAnlamlari::yukle(const QString& dosya, const QByteArray& parmakIzi)
{
    try {
        QFile f(dosya);
        if (!f.open(QIODevice::ReadOnly) || f.size() > EN_COK_DOSYA)
            return std::nullopt;
        QDataStream g(&f);
        g.setVersion(QDataStream::Qt_6_5);
        quint32 im = 0, bicim = 0;
        g >> im >> bicim;
        if (g.status() != QDataStream::Ok || im != IM || bicim != BICIM_SURUMU)
            return std::nullopt;
        // Parmak izi ve gövde QByteArray biçimindedir (quint32 boy + bayt); boylar dosyanın kalanıyla sınanır.
        const auto bayt = [&](QByteArray& b) {
            quint32 n = 0;
            g >> n;
            if (g.status() != QDataStream::Ok)
                return false;
            if (n == 0xFFFFFFFFu) {   // boş (null) QByteArray
                b.clear();
                return true;
            }
            if (qint64(n) > f.size() - f.pos())
                return false;
            b.resize(qsizetype(n));
            return g.readRawData(b.data(), int(n)) == int(n);
        };
        QByteArray iz, govde;
        if (!bayt(iz) || iz != parmakIzi || !bayt(govde))
            return std::nullopt;
        QByteArray ozet(SHA1_BOYU, Qt::Uninitialized);
        if (g.readRawData(ozet.data(), SHA1_BOYU) != SHA1_BOYU || !f.atEnd()
            || ozet != QCryptographicHash::hash(govde, QCryptographicHash::Sha1))
            return std::nullopt;

        QDataStream d(govde);
        d.setVersion(QDataStream::Qt_6_5);
        HerkulAnlamlari h;
        quint32 kitapSayisi = 0;
        d >> kitapSayisi;
        if (d.status() != QDataStream::Ok || kitapSayisi > EN_COK_KITAP)
            return std::nullopt;
        for (quint32 i = 0; i < kitapSayisi; ++i) {
            QString k;
            d >> k;
            h.kitaplar_ << k;
        }
        qint32 parca = 0;
        quint32 kelimeSayisi = 0;
        d >> parca >> kelimeSayisi;
        // Kitap tablosu katı sıralı (tekil) olmalı.
        if (d.status() != QDataStream::Ok || parca < 0 || kelimeSayisi > EN_COK_KELIME
            || std::adjacent_find(h.kitaplar_.cbegin(), h.kitaplar_.cend(), [](const QString& a, const QString& b) {
                   return !(a < b);
               }) != h.kitaplar_.cend())
            return std::nullopt;
        h.parca_ = parca;
        h.kelimeler_.reserve(kelimeSayisi);
        for (quint32 i = 0; i < kelimeSayisi; ++i) {
            QString anahtar;
            quint32 anlamSayisi = 0;
            d >> anahtar >> anlamSayisi;
            if (d.status() != QDataStream::Ok || anlamSayisi > EN_COK_ANLAM)
                return std::nullopt;
            Kelime k;
            k.anlamlar.reserve(anlamSayisi);
            for (quint32 j = 0; j < anlamSayisi; ++j) {
                AnlamSayisi a;
                qint32 sayi = 0;
                d >> a.anlam >> sayi;
                a.sayi = sayi;
                // sayı > 0, anlamlar kurmanın sırasıyla katı sıralı (tekil)
                if (sayi <= 0 || (!k.anlamlar.isEmpty() && !anlamOnce(k.anlamlar.constLast(), a)))
                    return std::nullopt;
                k.anlamlar << a;
            }
            quint32 yerSayisi = 0;
            d >> yerSayisi;
            if (d.status() != QDataStream::Ok || yerSayisi > EN_COK_YER)
                return std::nullopt;
            k.yerler.reserve(yerSayisi);
            for (quint32 j = 0; j < yerSayisi; ++j) {
                quint32 y = 0;
                d >> y;
                if ((y >> BOLUM_BITI) >= kitapSayisi || (!k.yerler.isEmpty() && k.yerler.constLast() >= y))
                    return std::nullopt;   // yerler katı artan (sıralı, tekil)
                k.yerler << y;
            }
            if (d.status() != QDataStream::Ok)
                return std::nullopt;
            h.kelimeler_.insert(anahtar, std::move(k));
        }
        if (d.status() != QDataStream::Ok || !d.atEnd() || h.kelimeler_.size() != qsizetype(kelimeSayisi))
            return std::nullopt;
        return h;
    } catch (const std::bad_alloc&) {
        qCWarning(lcHerkulAnlam) << "Anlam dizini dosyası okunamadı (bellek); yeniden kurulacak";
        return std::nullopt;
    } catch (const std::exception& h) {
        qCWarning(lcHerkulAnlam).noquote() << "Anlam dizini dosyası okunamadı, yeniden kurulacak:" << h.what();
        return std::nullopt;
    }
}

} // namespace kelam

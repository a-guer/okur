#include "cekirdek/kitaplarim/KitapAktarimi.h"

#include "cekirdek/kitaplarim/KitapMetinleri.h"
#include "cekirdek/kulliyat/Kulliyat.h"

#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QSaveFile>
#include <QStorageInfo>
#include <QRegularExpression>
#include <QSet>

#include <algorithm>

using namespace Qt::StringLiterals;

namespace kelam {

namespace {

namespace M = KitapMetinleri;

[[noreturn]] void bozuldu()
{
    throw KitapHatasi(u"yerel"_s, M::YUKLEME_BOZULDU);
}

// Manifest PAKET_DOSYA_AZAMI/PAKET_BOYUT_AZAMI'yı aşıyor: hatalı sunucu cihazı doldurmasın.
[[noreturn]] void cokBuyuk()
{
    throw KitapHatasi(u"paket_cok_buyuk"_s, M::SUNUCU_HATASI);
}

// Biçim denetimi tam eşleşmeyle: "$" sondaki satır sonunu da kabul ederdi.
bool shaBicimi(const QString& s)
{
    static const QRegularExpression desen(QRegularExpression::anchoredPattern(u"[0-9a-f]{64}"_s));
    return desen.match(s).hasMatch();
}

QString hex(const QByteArray& ozet)
{
    return QString::fromLatin1(ozet.toHex());
}

QString dosyaOzeti(const QString& yol)
{
    QFile f(yol);
    if (!f.open(QIODevice::ReadOnly))
        return {};
    QCryptographicHash h(QCryptographicHash::Sha256);
    while (!f.atEnd())
        h.addData(f.read(1 << 20));
    return hex(h.result());
}

// Sunucudaki paket_ozeti ile aynı hesap: yola göre sıralı "yol\tsha256\tboyut\n" satırlarının SHA-256'sı.
QString ozetHesapla(QList<PaketDosyasi> dosyalar)
{
    std::sort(dosyalar.begin(), dosyalar.end(),
              [](const PaketDosyasi& a, const PaketDosyasi& b) { return a.yol.toUtf8() < b.yol.toUtf8(); });
    QByteArray satirlar;
    for (const PaketDosyasi& d : dosyalar)
        satirlar += (d.yol + u'\t' + d.sha256 + u'\t' + QString::number(d.boyut) + u'\n').toUtf8();
    return hex(QCryptographicHash::hash(satirlar, QCryptographicHash::Sha256));
}

bool guvenliYol(const QString& yol)
{
    if (yol.isEmpty() || yol.startsWith(u'/') || yol.contains(u'\\') || yol.contains(QChar(0)))
        return false;
    for (const QString& parca : yol.split(u'/')) {
        if (parca.isEmpty() || parca == u"." || parca == u".." || parca.contains(u':'))
            return false;
    }
    return true;
}

bool guvenliKimlik(const QString& kimlik)
{
    return !kimlik.isEmpty() && !kimlik.startsWith(u'.') && !kimlik.contains(u'/') && !kimlik.contains(u'\\');
}

// PDF'in ilk baytları (başka biçim adıyla gelen PDF, S37).
const QByteArray PDF_IMZASI = QByteArrayLiteral("%PDF-");

// Paket değiştirilirken kenara alınan eski kopya: kok/.eski-<kitap>.
const QString ESKI_ONEKI = QStringLiteral(".eski-");

void ilerlet(const Ilerleme& ilerleme, qint64 bitti, qint64 toplam)
{
    if (ilerleme && !ilerleme(bitti, toplam))
        throw AktarimIptali();
}

} // namespace

namespace {

// Adın son noktasından sonrası, küçük harfle ("ad.md.txt" → "txt", ".md" → "md", "ad" → boş). Yalnız dosya adına
// bakılır: klasör adındaki nokta uzantı sayılmaz.
QString uzanti(const QString& dosyaYolu)
{
    const QString ad = dosyaYolu.mid(dosyaYolu.lastIndexOf(u'/') + 1);
    const qsizetype nokta = ad.lastIndexOf(u'.');
    return nokta < 0 ? QString() : ad.mid(nokta + 1).toLower();
}

} // namespace

QString kitapBicimi(const QString& dosyaYolu)
{
    const QString u = uzanti(dosyaYolu);
    if (u == u"epub" || u == u"txt")
        return u;
    if (u == u"textpack" || u == u"zip")
        return u"textpack"_s;
    return u == u"md" || u == u"markdown" ? u"md"_s : QString();
}

namespace {

// Markdown paketinin başı (MD6): ZIP imzası yoksa okunamaz; ZIP'in sıkıştırılmamış ilk girdisi `mimetype` ve içeriğinin
// ilk 64 baytında (harf duyarsız) EPUB'un türü geçiyorsa adı .zip/.textpack yapılmış EPUB'tur (Android
// `kitapIcerigiUygunMu` ile aynı kural: baştaki boşluk ya da BOM sonucu değiştirmez).
void paketBasiniDenetle(const QByteArray& bas)
{
    static const QByteArray imza("PK\x03\x04", 4);
    static const QByteArray tur("application/epub+zip");
    constexpr int baslik = 30;   // yerel dosya başlığının sabit kısmı
    if (!bas.startsWith(imza))
        throw KitapHatasi(u"yerel"_s, M::DOSYA_OKUNAMADI);
    if (bas.size() < baslik)
        return;
    const auto ikili = [&bas](int i) { return int(uchar(bas[i])) | (int(uchar(bas[i + 1])) << 8); };
    const int adBoyu = ikili(26), ekBoyu = ikili(28);
    if (ikili(8) == 0 && bas.mid(baslik, adBoyu) == "mimetype"
        && bas.mid(baslik + adBoyu + ekBoyu, 64).toLower().contains(tur))
        throw KitapHatasi(u"bicim_desteklenmiyor"_s, M::BICIM_DESTEKLENMIYOR);
}

} // namespace

void kitapDosyasiniDenetle(const QString& dosyaYolu)
{
    const QFileInfo bilgi(dosyaYolu);
    if (uzanti(dosyaYolu) == u"pdf")
        throw KitapHatasi(u"pdf_yalniz_sahip"_s, M::PDF_YALNIZ_SAHIP);
    if (kitapBicimi(dosyaYolu).isEmpty() || bilgi.isDir())
        throw KitapHatasi(u"bicim_desteklenmiyor"_s, M::BICIM_DESTEKLENMIYOR);
    // İmza boyuttan önce: büyük PDF de "çok büyük" değil PDF reddi alır (S37; sunucu da son parçada aynı imzaya bakar).
    if (bilgi.isFile() && bilgi.isReadable()) {
        QFile f(dosyaYolu);
        if (!f.open(QIODevice::ReadOnly))
            throw KitapHatasi(u"yerel"_s, M::DOSYA_OKUNAMADI);
        const QByteArray bas = f.read(64 * 1024);
        if (bas.startsWith(PDF_IMZASI))
            throw KitapHatasi(u"pdf_yalniz_sahip"_s, M::PDF_YALNIZ_SAHIP);
        if (kitapBicimi(dosyaYolu) == u"textpack" && !bas.isEmpty())
            paketBasiniDenetle(bas);
    }
    if (bilgi.size() > KITAP_DOSYA_AZAMI)
        throw KitapHatasi(u"dosya_cok_buyuk"_s, M::DOSYA_COK_BUYUK);
    if (!bilgi.isFile() || !bilgi.isReadable() || bilgi.size() < 1)
        throw KitapHatasi(u"yerel"_s, M::DOSYA_OKUNAMADI);
}

QString kanitOzeti(QFileDevice& dosya, const Kanit& kanit)
{
    const qint64 boyut = dosya.size();
    qint64 toplam = 0;
    for (const auto& [ofset, uzunluk] : kanit.araliklar) {
        if (ofset < 0 || uzunluk < 1 || uzunluk > boyut || ofset > boyut - uzunluk || uzunluk > boyut - toplam)
            return {};
        toplam += uzunluk;
    }
    if (kanit.tuz.isEmpty() || toplam == 0)
        return {};
    QCryptographicHash ozet(QCryptographicHash::Sha256);
    ozet.addData(kanit.tuz);
    for (const auto& [ofset, uzunluk] : kanit.araliklar) {
        if (!dosya.seek(ofset))
            return {};
        for (qint64 kalan = uzunluk; kalan > 0;) {
            const QByteArray parca = dosya.read(std::min<qint64>(kalan, 256 * 1024));
            if (parca.isEmpty())
                return {};
            ozet.addData(parca);
            kalan -= parca.size();
        }
    }
    return hex(ozet.result());
}

QString kitapYukle(KitapSunucusu& sunucu, const QString& dosyaYolu, const QString& gorunenAd, const Ilerleme& ilerleme,
                   QString* acikOturum)
{
    kitapDosyasiniDenetle(dosyaYolu);
    const QString bicim = kitapBicimi(dosyaYolu);
    QFile dosya(dosyaYolu);
    if (!dosya.open(QIODevice::ReadOnly))
        bozuldu();
    const QFileInfo ilkHali(dosyaYolu);
    const qint64 boyut = dosya.size();
    const QDateTime ilkZaman = ilkHali.lastModified();
    QCryptographicHash ozet(QCryptographicHash::Sha256);
    while (!dosya.atEnd())
        ozet.addData(dosya.read(1 << 20));
    const QString sha = hex(ozet.result());
    const auto dosyaDegisti = [&] {
        const QFileInfo simdi(dosyaYolu);
        return !simdi.isFile() || simdi.size() != boyut || simdi.lastModified() != ilkZaman;
    };

    const auto oturumBildir = [&](const QString& kimlik) {
        if (acikOturum)
            *acikOturum = kimlik;
    };
    // Kitap sunucuda oluştu: iptal geç kaldı, dönüşü sayılmaz.
    const auto bitti = [&](const QString& kitap) {
        oturumBildir({});
        if (ilerleme)
            ilerleme(boyut, boyut);
        return kitap;
    };
    auto sonParcaOfseti = [&] { return ((boyut - 1) / KITAP_PARCA_BAYT) * KITAP_PARCA_BAYT; };

    QString yukleme;
    qint64 ofset = 0;
    // Oturumu açar ve sunucu sorarsa dosyayı kanıtlar. Döner: yüklemesiz biten kitap; boşsa `yukleme`ye `ofset`ten
    // parça gönderilir. Reddedilen kanıt yeniden denenmez.
    constexpr int KANIT_YENIDEN_AZAMI = 2;
    const auto oturumAc = [&]() -> QString {
        for (int deneme = 0;; ++deneme) {
            const YuklemeBaslangici b = sunucu.yuklemeBaslat(sha, boyut, gorunenAd, bicim);
            if (b.var)
                return b.kitap;
            oturumBildir(b.yuklemeId);
            yukleme = b.yuklemeId;
            ofset = b.alinan >= boyut ? sonParcaOfseti() : std::max<qint64>(b.alinan, 0);
            if (!b.kanit || deneme > KANIT_YENIDEN_AZAMI)
                return {};
            const QString yanit = kanitOzeti(dosya, *b.kanit);
            if (yanit.isEmpty() || dosyaDegisti())
                return {};
            ilerlet(ilerleme, ofset, boyut);
            try {
                return sunucu.kanitGonder(yukleme, yanit);
            } catch (const KitapHatasi& h) {
                if (h.durum == 404 || h.kod == u"ag" || h.kod == u"yanit") {
                    // Yanıt yolda kaldı ya da oturum kapandı: kanıt işlenmiş olabilir, yeniden başlatınca "var" döner.
                    if (h.durum == 404)
                        oturumBildir({});
                    ilerlet(ilerleme, ofset, boyut);   // iptal edildiyse yeniden başlamaz
                    continue;
                }
                // kanit_uyusmuyor, kanit_gecersiz; 5xx: kanıt ucu bozuk olsa da dosya aynı oturuma yüklenebilir (G30).
                if (h.durum == 400 || h.durum == 409 || h.durum >= 500)
                    return {};
                throw;
            }
        }
    };

    oturumBildir({});
    if (const QString kitap = oturumAc(); !kitap.isEmpty())
        return bitti(kitap);
    int yenidenBaslatma = 0, uyusmazlik = 0;
    for (;;) {
        if (!dosya.seek(ofset))
            bozuldu();
        const QByteArray parca = dosya.read(std::min(KITAP_PARCA_BAYT, boyut - ofset));
        if (parca.isEmpty())
            bozuldu();
        ParcaSonucu r;
        try {
            r = sunucu.parcaGonder(yukleme, ofset, parca);
        } catch (const KitapHatasi& h) {
            // Oturum yok (sunucu yeniden başladı ya da süre doldu): yeniden başlat; aynı içerik varsa "var" döner.
            if (h.durum == 404 && yenidenBaslatma++ < 2) {
                oturumBildir({});
                ilerlet(ilerleme, ofset, boyut);   // bu arada iptal edildiyse yeniden başlamaz: hiçbir istek çıkmaz
                if (const QString kitap = oturumAc(); !kitap.isEmpty())
                    return bitti(kitap);
                continue;
            }
            if (h.durum == 404)   // yeniden başlatmalar tükendi: "kitap silindi" demek yanıltıcı olur
                throw KitapHatasi(u"yerel"_s, M::SUNUCU_HATASI);
            if (h.kod == u"kota_doldu")   // sunucu bu yüklemenin oturumunu ve yarım dosyasını sildi
                oturumBildir({});
            throw;
        }
        if (r.uyusmazlik) {
            if (++uyusmazlik > 8)
                bozuldu();
            ofset = r.alinan >= boyut ? sonParcaOfseti() : std::max<qint64>(r.alinan, 0);
            continue;
        }
        uyusmazlik = 0;
        ofset += parca.size();
        if (!r.kitap.isEmpty())
            return bitti(r.kitap);
        ilerlet(ilerleme, std::min(ofset, boyut), boyut);
        if (ofset >= boyut)
            bozuldu();   // bütün parçalar gitti ama sunucu kitabı bildirmedi
    }
}

namespace {

// Klasör altındaki dosyaların paket özeti; gizliDahil değilse "." ile başlayan dosya ve klasörler sayılmaz.
QString agacOzeti(const QString& yol, bool gizliDahil)
{
    const QDir klasor(yol);
    QList<PaketDosyasi> dosyalar;
    QDirIterator it(klasor.path(), gizliDahil ? QDir::Files | QDir::Hidden | QDir::System : QDir::Files,
                    QDirIterator::Subdirectories);
    while (it.hasNext()) {
        const QString d = it.next();
        dosyalar.append({klasor.relativeFilePath(d), dosyaOzeti(d), QFileInfo(d).size()});
    }
    return ozetHesapla(dosyalar);
}

} // namespace

namespace {

// Bir dosya manifestle tutmadı (SHA ya da boy): paket indirilirken değişmiş olabilir. Dosya silindi.
struct DosyaTutmadi {};

// Manifest doğrulaması: yollar paket klasöründen çıkamaz; özet kendi dosya listesiyle tutmalı. Nokta ile başlayan
// parça yerel özete girmez (her eşitlemede yeniden inerdi); "a" ile "a/b" aynı ağaçta olamaz. Döner: toplam boyut.
qint64 manifestiDenetle(const PaketManifesti& manifest)
{
    if (manifest.dosyalar.size() > PAKET_DOSYA_AZAMI)
        cokBuyuk();
    QSet<QString> gorulen;
    qint64 toplam = 0;
    for (const PaketDosyasi& d : manifest.dosyalar) {
        if (!guvenliYol(d.yol) || d.yol.startsWith(u'.') || d.yol.contains(u"/."_s) || !shaBicimi(d.sha256)
            || d.boyut < 0 || gorulen.contains(d.yol))
            bozuldu();
        if (d.boyut > PAKET_BOYUT_AZAMI - toplam)
            cokBuyuk();
        gorulen.insert(d.yol);
        toplam += d.boyut;
    }
    for (const QString& yol : std::as_const(gorulen))
        for (qsizetype i = yol.indexOf(u'/'); i >= 0; i = yol.indexOf(u'/', i + 1))
            if (gorulen.contains(yol.left(i)))
                bozuldu();
    if (manifest.dosyalar.isEmpty() || manifest.paketOzeti != ozetHesapla(manifest.dosyalar))
        bozuldu();
    return toplam;
}

// Boş yer: kök henüz yoksa (ilk indirme) var olan ilk üst klasörün diski ölçülür.
void yerDenetle(const QString& kok, qint64 toplam, const BosYer& bosYer)
{
    QString olcu = QFileInfo(kok).absoluteFilePath();
    while (!QFileInfo::exists(olcu) && QFileInfo(olcu).absolutePath() != olcu)
        olcu = QFileInfo(olcu).absolutePath();
    const qint64 bos = bosYer ? bosYer(olcu) : QStorageInfo(olcu).bytesAvailable();
    if (bos < toplam + YER_PAYI)
        throw KitapHatasi(u"yer_yok"_s, M::YER_KALMADI);
}

// Kurulu paketteki (kurulu) aynı yollu dosyanın boyu ve SHA'sı d'yle tutarsa hedef'e kopyalar. Kurulu kopyaya
// dokunulmaz; yolun hiçbir parçasında sembolik bağ izlenmez. Kopyalanamazsa false (iner). Sert bağ kullanılmaz:
// `.indirme`'deki dosyaya sonraki denemede ekleme yapılabilir, bağ kurulu kopyayı da değiştirirdi.
bool kuruludanAl(const QString& kurulu, const PaketDosyasi& d, const QString& hedef)
{
    QString parca = kurulu + u'/' + d.yol;
    const QString kaynak = parca;
    for (;;) {
        if (QFileInfo(parca).isSymLink())
            return false;
        if (parca == kurulu)
            break;
        parca = QFileInfo(parca).path();
    }
    const QFileInfo bilgi(kaynak);
    if (!bilgi.isFile() || bilgi.size() != d.boyut || dosyaOzeti(kaynak) != d.sha256)
        return false;
    QFile::remove(hedef);
    if (QFile::copy(kaynak, hedef) && QFileInfo(hedef).size() == d.boyut)
        return true;
    QFile::remove(hedef);
    return false;
}

// manifest'in dosyalarını gecici'ye getirir: orada SHA'sı tutan kalır, kurulu paketteki tutan kopyalanır, gerisi
// indirilir (yarım dosya boyundan sürer). Tutmayan dosya silinir ve DosyaTutmadi.
void dosyalariIndir(KitapSunucusu& sunucu, const QString& kitap, const PaketManifesti& manifest, qint64 toplam,
                    const QString& gecici, const QString& kurulu, const Ilerleme& ilerleme)
{
    QSet<QString> yollar;
    for (const PaketDosyasi& d : manifest.dosyalar)
        yollar.insert(d.yol);
    // Önceki denemeden kalan, manifestte olmayan dosyalar paketi kirletmesin.
    {
        QDirIterator it(gecici, QDir::Files | QDir::Hidden | QDir::System, QDirIterator::Subdirectories);
        while (it.hasNext()) {
            const QString yol = it.next();
            if (!yollar.contains(QDir(gecici).relativeFilePath(yol))) {
                QFile::remove(yol);
                // Boşalan alt klasörler de kalkar (gecici'nin kendisine ve üstüne dokunulmaz; boş değilse rmdir başarısız).
                QDir ust = QFileInfo(yol).absoluteDir();
                while (ust.absolutePath() != QDir(gecici).absolutePath() && QDir().rmdir(ust.absolutePath()))
                    ust.cdUp();
            }
        }
    }

    qint64 bitti = 0;
    for (const PaketDosyasi& d : manifest.dosyalar) {
        const QString yol = gecici + u'/' + d.yol;
        if (QFileInfo(yol).isDir())
            QDir(yol).removeRecursively();
        QDir().mkpath(QFileInfo(yol).absolutePath());
        qint64 var = QFileInfo(yol).isFile() ? QFileInfo(yol).size() : 0;
        if (var == d.boyut && QFileInfo(yol).isFile()) {
            if (dosyaOzeti(yol) == d.sha256) {
                bitti += d.boyut;
                ilerlet(ilerleme, bitti, toplam);
                continue;
            }
            QFile::remove(yol);
            var = 0;
        } else if (var > d.boyut) {
            QFile::remove(yol);
            var = 0;
        }
        if (var == 0 && kuruludanAl(kurulu, d, yol)) {
            bitti += d.boyut;
            ilerlet(ilerleme, bitti, toplam);
            continue;
        }
        QFile f(yol);
        if (!f.open(var > 0 ? QIODevice::WriteOnly | QIODevice::Append : QIODevice::WriteOnly | QIODevice::Truncate))
            bozuldu();
        const auto birak = [&] {
            f.close();
            QFile::remove(yol);
            throw DosyaTutmadi{};
        };
        const auto dogrula = [&] {
            f.close();
            if (dosyaOzeti(yol) != d.sha256)
                birak();
        };
        bitti += var;
        while (var < d.boyut) {
            const QByteArray parca = sunucu.dosyaParcasi(kitap, d.yol, var);
            if (parca.isEmpty() || var + parca.size() > d.boyut)
                birak();
            if (f.write(parca) != parca.size()) {   // disk dolu ya da yazılamıyor
                f.close();
                QFile::remove(yol);
                bozuldu();
            }
            var += parca.size();
            bitti += parca.size();
            if (var == d.boyut)
                dogrula();
            else
                f.flush();
            ilerlet(ilerleme, bitti, toplam);
        }
        if (d.boyut == 0) {
            dogrula();
            ilerlet(ilerleme, bitti, toplam);
        }
    }
}

} // namespace

QString yerelPaketOzeti(const QString& kok, const QString& kitap)
{
    const QString klasor = kok + u'/' + kitap;
    if (!QDir(klasor).exists())
        return {};
    return agacOzeti(klasor, false);
}

namespace {

const QString KURULU_ISARETI = QStringLiteral(".paket-ozeti");   // Android ISARET ile aynı ad

} // namespace

QString kuruluPaketOzeti(const QString& kok, const QString& kitap)
{
    if (!guvenliKimlik(kitap))
        return {};
    const QString klasor = kok + u'/' + kitap;
    const QString yol = klasor + u'/' + KURULU_ISARETI;
    const QFileInfo bilgi(yol);
    if (QFileInfo(klasor).isSymLink() || bilgi.isSymLink() || !bilgi.isFile() || bilgi.size() > 128)
        return {};
    QFile f(yol);
    if (!f.open(QIODevice::ReadOnly))
        return {};
    const QString ozet = QString::fromLatin1(f.read(128)).trimmed();
    return shaBicimi(ozet) ? ozet : QString();
}

void kuruluOlarakIsaretle(const QString& kok, const QString& kitap, const QString& ozet)
{
    if (!guvenliKimlik(kitap) || !shaBicimi(ozet))
        return;
    const QString klasor = kok + u'/' + kitap;
    const QFileInfo bilgi(klasor);
    if (bilgi.isSymLink() || !bilgi.isDir())
        return;
    QSaveFile f(klasor + u'/' + KURULU_ISARETI);   // yarım işaret kalmaz; yazılamazsa eski işaret de kalmaz
    if (!f.open(QIODevice::WriteOnly) || f.write(ozet.toLatin1()) != ozet.size() || !f.commit())
        QFile::remove(klasor + u'/' + KURULU_ISARETI);
}

QString paketIndir(KitapSunucusu& sunucu, const QString& kok, const QString& kitap, const QString& beklenenOzet,
                   const Ilerleme& ilerleme, const BosYer& bosYer, int enBuyukBicim)
{
    if (!guvenliKimlik(kitap))
        throw KitapHatasi(u"yerel"_s, M::KITAP_SILINDI);
    // Yarıda kalmış yer değiştirmeden (çökme) artan eski kopyalar. Yeni kopya yerindeyse eskisi silinir. Süreç iki ad
    // değişikliği arasında öldüyse (<id> yok) eski kopya geri konur (M1, Android'le aynı): silinmez, sonraki başarılı
    // indirme onu kurala göre değiştirir. (Masaüstünde geri konan kopyanın özeti kayıttakinden farklıdır: denetim onu
    // "hazır" saymaz, indirme yerine koyar; kazanç yalnız veri kaybının ve gereksiz silmenin önlenmesi.) Bu adda sembolik bağ izlenmez (removeRecursively kökteki bağın
    // gösterdiği klasörü boşaltırdı): yalnız bağ kalkar; bağ ve dosya geri konmaz.
    for (const QString& ad : QDir(kok).entryList({ESKI_ONEKI + u'*'}, QDir::AllEntries | QDir::Hidden | QDir::System |
                                                                          QDir::NoDotAndDotDot)) {
        const QString yol = kok + u'/' + ad;
        const QFileInfo bilgi(yol);
        if (bilgi.isSymLink() || !bilgi.isDir()) {
            QFile::remove(yol);
            continue;
        }
        const QString sahibi = ad.mid(ESKI_ONEKI.size());
        const QString yeri = kok + u'/' + sahibi;
        if (guvenliKimlik(sahibi) && !QFileInfo(yeri).isSymLink() && !QFileInfo::exists(yeri) && QDir().rename(yol, yeri))
            continue;
        QDir(yol).removeRecursively();
    }
    PaketManifesti manifest = sunucu.paket(kitap);
    qint64 toplam = manifestiDenetle(manifest);
    if (manifest.paketOzeti != beklenenOzet)   // kayıttan önde (büyüyen paket) ya da başka: hiçbir dosya istenmez
        throw KitapHatasi(PAKET_OZETI_DEGISTI, M::YUKLEME_BOZULDU);
    if (manifest.bicimSurumu > enBuyukBicim)   // okunamayacak paket inip silinmez (T11 m5): hiçbir dosya istenmez
        throw KitapHatasi(YENI_BICIM_GEREKLI, M::GUNCELLE);
    yerDenetle(kok, toplam, bosYer);

    const QString indirme = kok + u"/.indirme"_s;
    const QString gecici = indirme + u'/' + kitap;
    const QString hedef = kok + u'/' + kitap;
    QDir().mkpath(gecici);

    for (bool yenidenSoruldu = false;;) {
        try {
            dosyalariIndir(sunucu, kitap, manifest, toplam, gecici, hedef, ilerleme);
            break;
        } catch (const DosyaTutmadi&) {
            // Paket bu arada büyümüş olabilir (yayımlanan bölümler donmuştur, book.json değişir): bir kez yeniden sor.
            if (yenidenSoruldu)
                bozuldu();
            yenidenSoruldu = true;
            const PaketManifesti yeni = sunucu.paket(kitap);
            const qint64 yeniToplam = manifestiDenetle(yeni);
            if (yeni.paketOzeti == manifest.paketOzeti)   // paket aynı: dosya gerçekten bozuk
                bozuldu();
            if (yeni.bicimSurumu > enBuyukBicim)
                throw KitapHatasi(YENI_BICIM_GEREKLI, M::GUNCELLE);
            yerDenetle(kok, yeniToplam, bosYer);
            manifest = yeni;
            toplam = yeniToplam;
        }
    }

    // Her dosya kendi özetiyle doğrulandı; bütün ağaç da (gizliler dahil) manifestle aynı olmalı: sızan dosya yayımlanmaz.
    if (agacOzeti(gecici, true) != manifest.paketOzeti)
        bozuldu();

    // Hepsi doğrulandı: paket klasörünü tek adımda yerine koy (eski sürüm varsa önce kenara alınır).
    const QString eski = kok + u'/' + ESKI_ONEKI + kitap;
    QDir(eski).removeRecursively();
    const bool eskiVar = QFileInfo::exists(hedef);
    if (eskiVar && !QDir().rename(hedef, eski))
        bozuldu();
    if (!QDir().rename(gecici, hedef)) {
        if (eskiVar)
            QDir().rename(eski, hedef);
        bozuldu();
    }
    QDir(eski).removeRecursively();
    QDir().rmdir(indirme);   // boşsa kalkar
    return manifest.paketOzeti;
}

bool asilKimlikleTutar(const QString& kitap, const QByteArray& sha)
{
    if (!kitaplarimKimligi(kitap))
        return false;
    const QByteArray beklenen = kitap.mid(2).toLatin1();
    const QByteArray hex = sha.toHex();
    const auto turet = [&](const char* bicim) {
        return QCryptographicHash::hash("okur-" + QByteArray(bicim) + ':' + hex, QCryptographicHash::Sha256).toHex();
    };
    return hex.startsWith(beklenen) || turet("md").startsWith(beklenen) || turet("textpack").startsWith(beklenen);
}

void asilIndir(KitapSunucusu& sunucu, const QString& kitap, const QString& hedefYol, const Ilerleme& ilerleme)
{
    const KitapDurumuYaniti d = sunucu.durum(kitap);
    if (d.asilBoyutu <= 0)
        throw KitapHatasi(u"hazir_degil"_s, M::HENUZ_HAZIR_DEGIL);
    QDir().mkpath(QFileInfo(hedefYol).absolutePath());
    // QSaveFile: geçici dosyaya yazar; yalnız commit() başarılıysa (flush + atomik rename) hedefin yerine geçer.
    // Hata/iptal/istisnada hedefteki eski dosya olduğu gibi kalır, geçici dosya silinir.
    QSaveFile f(hedefYol);
    if (!f.open(QIODevice::WriteOnly))
        bozuldu();
    qint64 ofset = 0;
    // A1 m7: boyutla yetinilmez, içerik kimliğe göre özetiyle doğrulanır (sunucu asıl için ayrı özet yollamaz; kimlik
    // içeriğin özetinden türer). Tutmazsa dosya hedefe geçmez.
    QCryptographicHash ozet(QCryptographicHash::Sha256);
    try {
        while (ofset < d.asilBoyutu) {
            const QByteArray parca = sunucu.asilParcasi(kitap, ofset);
            if (parca.isEmpty() || ofset + parca.size() > d.asilBoyutu || f.write(parca) != parca.size())
                bozuldu();
            ozet.addData(parca);
            ofset += parca.size();
            ilerlet(ilerleme, ofset, d.asilBoyutu);
        }
        if (!asilKimlikleTutar(kitap, ozet.result()))
            bozuldu();
    } catch (...) {
        f.cancelWriting();
        throw;
    }
    if (ofset != d.asilBoyutu || !f.flush() || f.size() != d.asilBoyutu || !f.commit())
        bozuldu();   // kesik/yazılamayan dosya (disk dolu vb.) hedefe geçmez; QSaveFile commit başarısızsa temizler
}

} // namespace kelam

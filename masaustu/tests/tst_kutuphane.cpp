// Kütüphane modeli: raflar, görünürlük, süzgeçler, "Okumaya devam et", göreli zaman ve durum metni; kapak ve gölge
// görüntüleri. Gerçek külliyat; kitap durumları elle verilir (uzak değişiklik sınaması gerçek VeriVekili ile).
#include <QtTest>
#include <QBuffer>

#include <QAbstractItemModel>
#include <QAbstractItemModelTester>
#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QImage>
#include <QImageReader>
#include <QPainter>
#include <QRegularExpression>
#include <QTemporaryDir>

#include <cmath>
#include <limits>
#include <memory>

#include "arayuz/Goruntuler.h"
#include "arayuz/KitapVekili.h"
#include "arayuz/KutuphaneModeli.h"
#include "arayuz/VeriVekili.h"
#include "cekirdek/Kaynaklar.h"
#include "cekirdek/kitaplarim/KitapMetinleri.h"
#include "cekirdek/kitaplarim/KitaplarimKaydi.h"
#include "cekirdek/konum/Konum.h"
#include "cekirdek/kulliyat/Kulliyat.h"
#include "yardimci/Varlik.h"

using namespace kelam;
using namespace Qt::StringLiterals;

namespace {

const QString SOZLER = u"herkul:risale:sozler"_s;
const QString MEKTUBAT = u"herkul:risale:mektubat"_s;
const QString LEMALAR = u"herkul:risale:lemalar"_s;
const QString CEVSEN = u"herkul:dua:cevsen"_s;
// Ortak v1 fikstürü (app/src/test/resources/kitaplarim/v1).
const QString EPUB_KITABI = u"u-b830f1d3c6061c7bceef78e4cd036205"_s;
const QString METIN_KITABI = u"u-435a4425b1fe4c9fa0a42dd99a1a8b20"_s;

std::shared_ptr<const Kulliyat> kulliyat()
{
    sinama::kulliyatGerek();
    static const auto k = std::make_shared<const Kulliyat>(Kaynaklar::herkulKoku());
    return k;
}

qint64 yerel(int y, int a, int g, int s, int d)
{
    return QDateTime(QDate(y, a, g), QTime(s, d)).toMSecsSinceEpoch();
}

const qint64 SIMDI = yerel(2026, 12, 2, 15, 0);

KitapDurumu durum(const QString& kimlik, double ilerleme, qint64 sonOkuma, const QString& konum = {})
{
    KitapDurumu d;
    d.kimlik = kimlik;
    d.ilerleme = ilerleme;
    d.sonOkuma = sonOkuma;
    d.konumJson = konum;
    return d;
}

// Kitaplarım kaydı + bu cihazdaki durumu (KitapVekili::ogeler() gibi).
KitaplarimOgesi kitabim(const QString& kimlik, const QString& baslik, qint64 eklenme, const QString& durum = u"hazir"_s,
                        const QString& yerelDurum = u"hazir"_s, double oran = 0)
{
    KitaplarimOgesi o;
    o.kayit.kimlik = kimlik;
    o.kayit.baslik = baslik;
    o.kayit.yazar = u"Örnek Yazar"_s;
    o.kayit.kaynakBicimi = u"epub"_s;
    o.kayit.durum = durum;
    o.kayit.eklenme = eklenme;
    o.yerelDurum = yerelDurum;
    o.oran = oran;
    return o;
}

QString sahteKimlik(int n) { return u"u-"_s + QString::number(n).rightJustified(32, u'0'); }

// Gruptan rafının öğesi (sunucunun listesindeki gibi).
GrupKitabi grupKitabi(const QString& kimlik, const QString& baslik, const QString& paylasan = {}, qint64 paylasma = 0)
{
    GrupKitabi g;
    g.kimlik = kimlik;
    g.baslik = baslik;
    g.yazar = u"Grup Yazarı"_s;
    g.bicim = u"epub"_s;
    g.paylasan = paylasan;
    g.paylasanMetni = KitapVekili::paylasanMetni(paylasan);   // vekilin dolduracağı gibi
    g.paylasma = paylasma;
    return g;
}

// Vekilin sabit (servissiz) durumu: eşitleme açık, Gruptan listesi bu.
void vekilGrubu(const QList<GrupKitabi>& grup)
{
    KitapVekili::SinamaDurumu d;
    d.eklenebilir = true;
    d.grup = grup;
    KitapVekili::ornek()->sinamaDurumu(d);
}

// Satır modelindeki bir kitabın haritası (yoksa boş).
QVariantMap satirdaki(const QAbstractItemModel* s, const QString& kimlik)
{
    const int kitaplar = s->roleNames().key("kitaplar");
    for (int i = 0; i < s->rowCount(); ++i)
        for (const QVariant& v : s->data(s->index(i, 0), kitaplar).toList())
            if (v.toMap().value(u"kimlik"_s).toString() == kimlik)
                return v.toMap();
    return {};
}

bool klasorKopyala(const QString& kaynak, const QString& hedef)
{
    QDir().mkpath(hedef);
    for (const QFileInfo& f : QDir(kaynak).entryInfoList(QDir::Files | QDir::Dirs | QDir::NoDotAndDotDot)) {
        const QString h = hedef + u'/' + f.fileName();
        if (f.isDir() ? !klasorKopyala(f.filePath(), h) : !QFile::copy(f.filePath(), h))
            return false;
    }
    return true;
}

// Model yüklenene dek bekler (külliyat iş parçacığında okunur).
std::unique_ptr<KutuphaneModeli> model(VeriVekili* vekil = nullptr)
{
    auto m = std::make_unique<KutuphaneModeli>(kulliyat(), vekil);
    m->simdiAyarla([] { return SIMDI; });
    if (!m->yuklendi()) {
        QSignalSpy yuklendi(m.get(), &KutuphaneModeli::yuklendiDegisti);
        yuklendi.wait(10000);
    }
    return m;
}

QVariant veri(const QAbstractItemModel& m, int satir, int rol) { return m.data(m.index(satir, 0), rol); }

QStringList kimlikler(const QAbstractItemModel& m)
{
    QStringList l;
    for (int i = 0; i < m.rowCount(); ++i)
        l << veri(m, i, KutuphaneModeli::KimlikRol).toString();
    return l;
}

int toplamKitap()
{
    int n = 0;
    for (const Raf& r : kulliyat()->raflar())
        n += int(r.kitaplar.size());
    return n;
}

// Sözler'de basılı sayfa no'nun başındaki konum (Task 5 konum::olustur).
QString sozlerSayfaKonumu(int no)
{
    const KitapBilgisi kitap = *kulliyat()->kitap(SOZLER);
    const QList<BolumBilgisi> bolumler = kulliyat()->bolumler(kitap);
    for (int b = 0; b < bolumler.size(); ++b) {
        if (!bolumler[b].sayfaNolari.contains(no))
            continue;
        const Bolum bolum = kulliyat()->bolum(kitap, b);
        for (int s = 0; s < bolum.sayfalar.size(); ++s) {
            if (bolum.sayfalar[s].no != no)
                continue;
            int ham = INT_MAX;
            for (const Blok& blok : bolum.sayfalar[s].bloklar)
                ham = std::min(ham, blok.bas());
            return konum::olustur(bolum, ham, s, int(bolum.sayfalar.size()));
        }
    }
    return {};
}

// Satır modelinin içeriği: "raf:<etiket>" ya da "<kimlik>=<durum>|…" satırları.
QStringList satirOzeti(const QAbstractItemModel* s)
{
    const QHash<int, QByteArray> adlar = s->roleNames();
    const int tur = adlar.key("tur"), etiket = adlar.key("etiket"), kitaplar = adlar.key("kitaplar");
    QStringList l;
    for (int i = 0; i < s->rowCount(); ++i) {
        if (s->data(s->index(i, 0), tur).toString() == u"raf"_s) {
            l << u"raf:"_s + s->data(s->index(i, 0), etiket).toString();
            continue;
        }
        QStringList k;
        for (const QVariant& v : s->data(s->index(i, 0), kitaplar).toList())
            k << v.toMap().value(u"kimlik"_s).toString() + u'=' + v.toMap().value(u"durumMetni"_s).toString();
        l << k.join(u'|');
    }
    return l;
}

// Aynı durumlarla baştan kurulan modelin satırları (artımlı güncellemenin hakemi).
QStringList bastanKurulan(const QHash<QString, KitapDurumu>& durumlar, int sutun, const QString& suzgec = u"tumu"_s,
                          const QList<KitaplarimOgesi>& kitaplarim = {})
{
    auto m = std::make_unique<KutuphaneModeli>(kulliyat(), nullptr);
    QSignalSpy yuklendi(m.get(), &KutuphaneModeli::yuklendiDegisti);
    if (!m->yuklendi())
        yuklendi.wait(10000);
    m->suzgecAyarla(suzgec);
    m->sutunAyarla(sutun);
    m->durumlariAyarla(durumlar);
    m->kitaplarimAyarla(kitaplarim);
    return satirOzeti(m->satirlar());
}

} // namespace

class TstKutuphane : public QObject {
    Q_OBJECT

private slots:
    void cleanup()
    {
        KitapVekili::ornek()->sinamaDurumu(std::nullopt);
        VeriVekili::ornek()->durdur();
    }

    void raflar_ve_sira()
    {
        auto m = model();
        QVERIFY(m->yuklendi());
        QVERIFY(m->hata().isEmpty());
        QCOMPARE(m->rowCount(), toplamKitap());
        QCOMPARE(veri(*m, 0, KutuphaneModeli::RafRol).toString(), u"Risale-i Nur"_s);
        QCOMPARE(veri(*m, 0, KutuphaneModeli::KimlikRol).toString(), u"herkul:risale:asa-yi-musa"_s);
        QCOMPARE(veri(*m, 0, KutuphaneModeli::SiraRol).toInt(), 0);
        QCOMPARE(veri(*m, 0, KutuphaneModeli::DurumMetniRol).toString(), u"Başlanmadı"_s);
        // Raf sırası Kulliyat::raflar ile aynı; sira genel sıradır.
        QStringList beklenen;
        for (const Raf& r : kulliyat()->raflar())
            for (const KitapBilgisi& k : r.kitaplar)
                beklenen << k.kimlik;
        QCOMPARE(kimlikler(*m), beklenen);
        QCOMPARE(veri(*m, 20, KutuphaneModeli::SiraRol).toInt(), 20);
        // Kapak: covers/'ta varsa dosya adresi, yoksa boş.
        const int sozler = int(beklenen.indexOf(SOZLER));
        const QUrl kapak = veri(*m, sozler, KutuphaneModeli::KapakRol).toUrl();
        QVERIFY(kapak.isLocalFile());
        QVERIFY(kapak.toLocalFile().endsWith(u"/covers/sozler.jpeg"_s));
        QVERIFY(veri(*m, int(beklenen.indexOf(CEVSEN)), KutuphaneModeli::KapakRol).toUrl().isEmpty());
        // covers/'ta adı .jpeg olan bir WebP var: Qt'nin WebP eklentisi yoksa kapak boş (renkli blok), istek
        // yapılıp her seferinde "Failed to get image" uyarısı çıkmaz.
        const int webp = int(beklenen.indexOf(u"herkul:pirlanta:kirik-testi11-yasatma-ideali-174"_s));
        QVERIFY(webp >= 0);
        QCOMPARE(veri(*m, webp, KutuphaneModeli::KapakRol).toUrl().isEmpty(),
                 !QImageReader::supportedImageFormats().contains("webp"));
        const QHash<int, QByteArray> roller = m->roleNames();
        for (const char* ad : {"kimlik", "baslik", "yazar", "kapak", "raf", "durumMetni", "ilerleme", "sira"})
            QVERIFY2(roller.values().contains(ad), ad);
    }

    void gizli_ve_silinen_gorunmez()
    {
        auto m = model();
        KitapDurumu gizli = durum(SOZLER, 0.3, SIMDI - 1000);
        gizli.rafta = false;
        KitapDurumu silinen = durum(MEKTUBAT, 0, 0);
        silinen.silindi = true;
        m->durumlariAyarla({{SOZLER, gizli}, {MEKTUBAT, silinen}});
        QCOMPARE(m->rowCount(), toplamKitap() - 2);
        QVERIFY(!kimlikler(*m).contains(SOZLER));
        QVERIFY(!kimlikler(*m).contains(MEKTUBAT));
        // Gizli kitap "devam" da olamaz.
        QVERIFY(m->devam().isEmpty());
        // Rafa geri gelince görünür.
        gizli.rafta = true;
        m->durumGuncelle(gizli);
        QVERIFY(kimlikler(*m).contains(SOZLER));
        QCOMPARE(m->rowCount(), toplamKitap() - 1);
    }

    void suzgecler()
    {
        auto m = model();
        KitapDurumu silinen = durum(CEVSEN, 0.2, SIMDI - 3000);
        silinen.silindi = true;
        m->durumlariAyarla({{SOZLER, durum(SOZLER, 0.41, SIMDI - 1000)},
                            {LEMALAR, durum(LEMALAR, 0.995, SIMDI - 2000)},
                            {CEVSEN, silinen}});
        QSignalSpy degisti(m.get(), &KutuphaneModeli::degisti);
        m->suzgecAyarla(u"okunuyor"_s);
        QCOMPARE(degisti.size(), 1);
        QCOMPARE(m->suzgec(), u"okunuyor"_s);
        QCOMPARE(kimlikler(*m), QStringList{SOZLER});
        QCOMPARE(veri(*m, 0, KutuphaneModeli::DurumMetniRol).toString(), u"%41 okundu"_s);
        QCOMPARE(veri(*m, 0, KutuphaneModeli::IlerlemeRol).toDouble(), 0.41);
        m->suzgecAyarla(u"bitenler"_s);
        QCOMPARE(kimlikler(*m), QStringList{LEMALAR});
        QCOMPARE(veri(*m, 0, KutuphaneModeli::DurumMetniRol).toString(), u"Bitti"_s);
        m->suzgecAyarla(u"gecersiz"_s);   // yok sayılır
        QCOMPARE(m->suzgec(), u"bitenler"_s);
        m->suzgecAyarla(u"tumu"_s);
        QCOMPARE(m->rowCount(), toplamKitap() - 1);
        QCOMPARE(degisti.size(), 3);
    }

    void devam_en_son_okunan()
    {
        auto m = model();
        QVERIFY(m->devam().isEmpty());
        KitapDurumu gizli = durum(MEKTUBAT, 0.5, SIMDI - 10);   // en yeni ama raftan gizli
        gizli.rafta = false;
        QSignalSpy devamDegisti(m.get(), &KutuphaneModeli::devamDegisti);
        m->durumlariAyarla({{SOZLER, durum(SOZLER, 0.41, SIMDI - 60 * 60 * 1000)},
                            {LEMALAR, durum(LEMALAR, 0.2, SIMDI - 5 * 60 * 1000)},
                            {CEVSEN, durum(CEVSEN, 0, 0)},
                            {MEKTUBAT, gizli}});
        QVERIFY(devamDegisti.size() >= 1);
        QCOMPARE(m->devam().value(u"kimlik"_s).toString(), LEMALAR);
        QCOMPARE(m->devam().value(u"baslik"_s).toString(), u"Lem'alar"_s);
        QCOMPARE(m->devam().value(u"ilerleme"_s).toDouble(), 0.2);
        QTRY_VERIFY(m->devam().value(u"satir2"_s).toString().endsWith(u" · 5 dk önce"_s));
        // Daha yeni okunan gelince devam o olur.
        m->durumGuncelle(durum(SOZLER, 0.42, SIMDI - 1000));
        QCOMPARE(m->devam().value(u"kimlik"_s).toString(), SOZLER);
    }

    void devam_sayfa_metni()
    {
        auto m = model();
        const QString konum = sozlerSayfaKonumu(312);
        QVERIFY(!konum.isEmpty());
        m->durumlariAyarla({{SOZLER, durum(SOZLER, 0.41, yerel(2026, 12, 1, 19, 30), konum)}});
        const QRegularExpression desen(u"^Sayfa 312 / (\\d+) · dün akşam$"_s);
        QTRY_VERIFY2(desen.match(m->devam().value(u"satir2"_s).toString()).hasMatch(),
                     qPrintable(m->devam().value(u"satir2"_s).toString()));
        int son = 0;
        for (const BolumBilgisi& b : kulliyat()->bolumler(*kulliyat()->kitap(SOZLER)))
            for (int no : b.sayfaNolari)
                son = std::max(son, no);
        QCOMPARE(desen.match(m->devam().value(u"satir2"_s).toString()).captured(1).toInt(), son);
        QCOMPARE(m->devam().value(u"satir1"_s).toString(), u"Sözler · On Yedinci Söz"_s);

        const KaldigiYer y = kaldigiYer(*kulliyat(), *kulliyat()->kitap(SOZLER), durum(SOZLER, 0.41, 1, konum));
        QCOMPARE(y.bolum, 16);
        QCOMPARE(y.bolumSayisi, 36);
        QCOMPARE(y.basiliNo, std::optional<int>(312));
        QCOMPARE(y.sonBasiliNo, std::optional<int>(son));
    }

    void basilisiz_kitapta_bolum()
    {
        auto m = model();
        const KitapBilgisi kitap = *kulliyat()->kitap(CEVSEN);
        const Bolum bolum = kulliyat()->bolum(kitap, 2);
        const QString konum = konum::olustur(bolum, 0, 0, 1);
        m->durumlariAyarla({{CEVSEN, durum(CEVSEN, 0.03, yerel(2026, 12, 2, 9, 0), konum)}});
        QTRY_VERIFY2(QRegularExpression(u"^Bölüm 3 / \\d+ · bugün sabah$"_s)
                         .match(m->devam().value(u"satir2"_s).toString())
                         .hasMatch(),
                     qPrintable(m->devam().value(u"satir2"_s).toString()));
        QCOMPARE(m->devam().value(u"satir1"_s).toString(), kitap.baslik + u" · "_s + bolum.baslik);
        const KaldigiYer y = kaldigiYer(*kulliyat(), kitap, durum(CEVSEN, 0.03, 1, konum));
        QCOMPARE(y.bolum, 2);
        QVERIFY(!y.basiliNo && !y.sonBasiliNo);
        QCOMPARE(m->devam().value(u"satir2"_s).toString().section(u' ', 3, 3).toInt(), y.bolumSayisi);
    }

    void gorece_zaman()
    {
        QCOMPARE(goreceZaman(SIMDI - 30 * 1000, SIMDI), u"az önce"_s);
        QCOMPARE(goreceZaman(SIMDI - 5 * 60 * 1000, SIMDI), u"5 dk önce"_s);
        QCOMPARE(goreceZaman(yerel(2026, 12, 1, 19, 30), SIMDI), u"dün akşam"_s);
        QCOMPARE(goreceZaman(yerel(2026, 12, 2, 9, 0), SIMDI), u"bugün sabah"_s);
        QCOMPARE(goreceZaman(yerel(2026, 11, 22, 10, 0), SIMDI), u"22 Kas"_s);
        // Dilim sınırları: 05–12 sabah, 12–17 öğleden sonra, 17–21 akşam, 21–05 gece.
        QCOMPARE(goreceZaman(yerel(2026, 12, 2, 4, 59), SIMDI), u"bugün gece"_s);
        QCOMPARE(goreceZaman(yerel(2026, 12, 2, 5, 0), SIMDI), u"bugün sabah"_s);
        QCOMPARE(goreceZaman(yerel(2026, 12, 2, 12, 0), SIMDI), u"bugün öğleden sonra"_s);
        QCOMPARE(goreceZaman(yerel(2026, 12, 1, 17, 0), SIMDI), u"dün akşam"_s);
        QCOMPARE(goreceZaman(yerel(2026, 12, 1, 21, 0), SIMDI), u"dün gece"_s);
        QCOMPARE(goreceZaman(yerel(2026, 12, 1, 23, 59), SIMDI), u"dün gece"_s);
        QCOMPARE(goreceZaman(yerel(2026, 11, 30, 23, 0), SIMDI), u"30 Kas"_s);
        QCOMPARE(goreceZaman(yerel(2025, 12, 1, 10, 0), SIMDI), u"1 Ara 2025"_s);   // başka yıl
        QCOMPARE(goreceZaman(SIMDI + 20 * 1000, SIMDI), u"az önce"_s);            // saat kayması
    }

    void durum_metni()
    {
        QCOMPARE(durumMetni(durum(SOZLER, 0.41, 1)), u"%41 okundu"_s);
        QCOMPARE(durumMetni(durum(SOZLER, 0.995, 1)), u"Bitti"_s);
        QCOMPARE(durumMetni(durum(SOZLER, 0.99, 1)), u"Bitti"_s);
        QCOMPARE(durumMetni(KitapDurumu{}), u"Başlanmadı"_s);
        QCOMPARE(durumMetni(durum(SOZLER, 0.001, 1)), u"%1 okundu"_s);   // başlanmış kitap %0 görünmez
        QCOMPARE(durumMetni(durum(SOZLER, 0.989, 1)), u"%98 okundu"_s);
        // Bozuk sayı (eşitlemeden NaN/sonsuz gelebilir) başlanmamış/başlanmış gibi okunur, "Bitti" ya da %-2147… değil.
        QCOMPARE(durumMetni(durum(SOZLER, std::nan(""), 0)), u"Başlanmadı"_s);
        QCOMPARE(durumMetni(durum(SOZLER, std::numeric_limits<double>::infinity(), 1)), u"%1 okundu"_s);
        QCOMPARE(durumMetni(durum(SOZLER, -std::numeric_limits<double>::infinity(), 1)), u"%1 okundu"_s);
    }

    // Satır modeli: raf başlığı satırı + sutun'luk kitap satırları; sutun değişince yeniden kurulur.
    void satirlar_raf_basliklari()
    {
        auto m = model();
        m->sutunAyarla(7);
        const QAbstractItemModel* s = m->satirlar();
        const QHash<int, QByteArray> adlar = s->roleNames();
        const int tur = adlar.key("tur"), etiket = adlar.key("etiket"), kitaplar = adlar.key("kitaplar");
        QCOMPARE(s->data(s->index(0, 0), tur).toString(), u"raf"_s);
        QCOMPARE(s->data(s->index(0, 0), etiket).toString(), u"RİSALE-İ NUR"_s);
        const QVariantList ilk = s->data(s->index(1, 0), kitaplar).toList();
        QCOMPARE(ilk.size(), 7);
        QCOMPARE(ilk.first().toMap().value(u"kimlik"_s).toString(), u"herkul:risale:asa-yi-musa"_s);
        QCOMPARE(s->data(s->index(3, 0), kitaplar).toList().size(), 1);   // 15 = 7 + 7 + 1
        QCOMPARE(s->data(s->index(4, 0), etiket).toString(), u"PIRLANTA"_s);
        int raf = 0, kitap = 0;
        for (int i = 0; i < s->rowCount(); ++i) {
            if (s->data(s->index(i, 0), tur).toString() == u"raf"_s)
                ++raf;
            else
                kitap += int(s->data(s->index(i, 0), kitaplar).toList().size());
        }
        QCOMPARE(raf, 5);
        QCOMPARE(kitap, toplamKitap());
        QSignalSpy sifirlandi(s, &QAbstractItemModel::modelReset);
        m->sutunAyarla(5);
        QCOMPARE(sifirlandi.size(), 0);   // artımlı (kaydırma konumu korunur)
        QCOMPARE(s->data(s->index(1, 0), kitaplar).toList().size(), 5);
        // Süzgeçte boş kalan raf başlığı gösterilmez.
        m->durumlariAyarla({{SOZLER, durum(SOZLER, 0.41, SIMDI - 1000)}});
        m->suzgecAyarla(u"okunuyor"_s);
        QCOMPARE(s->rowCount(), 2);
        QCOMPARE(s->data(s->index(0, 0), etiket).toString(), u"RİSALE-İ NUR"_s);
    }

    // Sütun, raf üyeliği ve durum değişikliği satır ekle/çıkar/değiştir ile gelir (sıfırlama yok: liste kaydırma
    // konumunu korur); yalnız kullanıcının süzgeç değişikliği sıfırlar. Sonuç her adımda baştan kurulanla aynı.
    void satirlar_artimli_guncellenir()
    {
        auto m = model();
        m->sutunAyarla(7);
        QAbstractItemModelTester duz(m.get(), QAbstractItemModelTester::FailureReportingMode::QtTest);
        QAbstractItemModelTester satir(m->satirlar(), QAbstractItemModelTester::FailureReportingMode::QtTest);
        QSignalSpy duzSifir(m.get(), &QAbstractItemModel::modelReset);
        QSignalSpy satirSifir(m->satirlar(), &QAbstractItemModel::modelReset);
        QSignalSpy once(m.get(), &KutuphaneModeli::satirlarDegisecek);
        QSignalSpy sonra(m.get(), &KutuphaneModeli::satirlarDegisti);
        QHash<QString, KitapDurumu> d{{SOZLER, durum(SOZLER, 0.41, SIMDI - 1000)}};

        m->durumlariAyarla(d);   // üyelik aynı, bir durum değişti
        QCOMPARE(satirOzeti(m->satirlar()), bastanKurulan(d, 7));
        m->sutunAyarla(5);
        QCOMPARE(satirOzeti(m->satirlar()), bastanKurulan(d, 5));
        KitapDurumu gizli = durum(u"herkul:risale:asa-yi-musa"_s, 0, 0);
        gizli.rafta = false;
        m->durumGuncelle(gizli);   // telefondan raftan kaldırma
        d.insert(gizli.kimlik, gizli);
        QCOMPARE(satirOzeti(m->satirlar()), bastanKurulan(d, 5));
        QCOMPARE(m->rowCount(), toplamKitap() - 1);
        d.insert(LEMALAR, durum(LEMALAR, 0.5, SIMDI - 2000));
        KitapDurumu silinen = durum(CEVSEN, 0, 0);
        silinen.silindi = true;
        d.insert(CEVSEN, silinen);
        gizli.rafta = true;
        d.insert(gizli.kimlik, gizli);
        m->durumlariAyarla(d);   // eşitleme turu: üyelik ve durum birlikte
        QCOMPARE(satirOzeti(m->satirlar()), bastanKurulan(d, 5));
        QCOMPARE(m->rowCount(), toplamKitap() - 1);
        m->sutunAyarla(1);
        QCOMPARE(satirOzeti(m->satirlar()), bastanKurulan(d, 1));
        m->sutunAyarla(9);
        QCOMPARE(satirOzeti(m->satirlar()), bastanKurulan(d, 9));
        QCOMPARE(duzSifir.size(), 0);
        QCOMPARE(satirSifir.size(), 0);
        QCOMPARE(once.size(), sonra.size());
        QVERIFY(sonra.size() >= 5);   // ilk durumlariAyarla yalnız veri: çapa sinyali yok

        // Okunuyor süzgecinde üyelik değişimi de artımlı; süzgeç değişikliğinin kendisi sıfırlar.
        m->suzgecAyarla(u"okunuyor"_s);
        QCOMPARE(satirSifir.size(), 1);
        d.insert(MEKTUBAT, durum(MEKTUBAT, 0.1, SIMDI - 500));
        m->durumGuncelle(d.value(MEKTUBAT));   // okunuyor süzgecine girer
        QCOMPARE(satirOzeti(m->satirlar()), bastanKurulan(d, 9, u"okunuyor"_s));
        QCOMPARE(satirSifir.size(), 1);

        // Kaydırma çapası: kitabın satırı ve satırın (başlıksa sonraki satırın) ilk kitabı.
        QCOMPARE(m->satirKitabi(0), LEMALAR);   // okunuyor: RİSALE-İ NUR başlığı → sonraki satırın ilk kitabı
        QCOMPARE(m->kitapSatiri(SOZLER), 1);
        QCOMPARE(m->kitapSatiri(u"yok"_s), -1);
    }

    // Yalnız durum (veri) değişince çapa sinyalleri yayılmaz (ekran kaydırmayı durdurmasın); NaN ilerleme her turda
    // "değişti" sayılmaz; satirKitaplari çapanın yedek adaylarını verir.
    void yalniz_veri_degisince_capa_sinyali_yok()
    {
        auto m = model();
        m->sutunAyarla(7);
        QSignalSpy once(m.get(), &KutuphaneModeli::satirlarDegisecek);
        QSignalSpy veri(m.get(), &QAbstractItemModel::dataChanged);
        QHash<QString, KitapDurumu> d{{SOZLER, durum(SOZLER, 0.41, SIMDI - 1000)}};
        m->durumlariAyarla(d);   // üyelik aynı
        QCOMPARE(once.size(), 0);
        QCOMPARE(veri.size(), 1);

        KitapDurumu bozuk = durum(MEKTUBAT, std::nan(""), SIMDI - 2000);
        m->durumGuncelle(bozuk);
        const qsizetype sonra = veri.size();
        m->durumGuncelle(bozuk);   // aynı (NaN) durum yeniden gelir: değişiklik yok
        QCOMPARE(veri.size(), sonra);
        QCOMPARE(once.size(), 0);

        KitapDurumu gizli = durum(u"herkul:risale:asa-yi-musa"_s, 0, 0);
        gizli.rafta = false;
        m->durumGuncelle(gizli);   // üyelik değişti
        QCOMPARE(once.size(), 1);

        const QStringList ilkSatir = m->satirKitaplari(1, 1);
        QCOMPARE(ilkSatir.size(), 7);
        QCOMPARE(ilkSatir.first(), m->satirKitabi(1));
        const QStringList ikiSatir = m->satirKitaplari(0, 3);   // başlık satırı kitap vermez
        QCOMPARE(ikiSatir.size(), 14);
        QCOMPARE(ikiSatir.mid(0, 7), ilkSatir);
    }

    // Kitaplarım rafı yalnız eklenen kitap varken, rafların sonunda; öğeler eklenme azalan (en yeni başta).
    void kitaplarim_rafi_yalniz_kitap_varsa()
    {
        auto m = model();
        m->sutunAyarla(7);
        const QStringList once = satirOzeti(m->satirlar());
        const QHash<int, QByteArray> roller = m->roleNames();
        for (const char* ad : {"bicim", "hazirlik", "acilabilir", "eklenen", "hata"})
            QVERIFY2(roller.values().contains(ad), ad);
        m->kitaplarimAyarla({});
        QCOMPARE(satirOzeti(m->satirlar()), once);
        QCOMPARE(m->rowCount(), toplamKitap());
        // Külliyat kitabında yeni roller boş/açılabilir.
        QCOMPARE(veri(*m, 0, KutuphaneModeli::BicimRol).toString(), QString());
        QCOMPARE(veri(*m, 0, KutuphaneModeli::HazirlikRol).toString(), QString());
        QCOMPARE(veri(*m, 0, KutuphaneModeli::AcilabilirRol).toBool(), true);
        QCOMPARE(veri(*m, 0, KutuphaneModeli::EklenenRol).toBool(), false);

        QSignalSpy sifirlandi(m->satirlar(), &QAbstractItemModel::modelReset);
        QSignalSpy degisecek(m.get(), &KutuphaneModeli::satirlarDegisecek);
        QSignalSpy degisti(m.get(), &KutuphaneModeli::satirlarDegisti);
        m->kitaplarimAyarla({kitabim(EPUB_KITABI, u"Örnek Kitap"_s, 1000)});
        QCOMPARE(sifirlandi.size(), 0);   // artımlı
        QCOMPARE(degisecek.size(), 1);
        QCOMPARE(degisti.size(), 1);
        QStringList sonra = satirOzeti(m->satirlar());
        QCOMPARE(sonra.size(), once.size() + 2);
        QCOMPARE(sonra.at(once.size()), u"raf:KİTAPLARIM"_s);
        QCOMPARE(sonra.last(), EPUB_KITABI + u"=Başlanmadı"_s);
        const int son = m->rowCount() - 1;
        QCOMPARE(veri(*m, son, KutuphaneModeli::RafRol).toString(), KitapMetinleri::RAF_BASLIGI);
        QCOMPARE(veri(*m, son, KutuphaneModeli::BaslikRol).toString(), u"Örnek Kitap"_s);
        QCOMPARE(veri(*m, son, KutuphaneModeli::YazarRol).toString(), u"Örnek Yazar"_s);
        QCOMPARE(veri(*m, son, KutuphaneModeli::BicimRol).toString(), u"EPUB"_s);
        QCOMPARE(veri(*m, son, KutuphaneModeli::EklenenRol).toBool(), true);

        KitaplarimOgesi txt = kitabim(METIN_KITABI, u"Ders notları"_s, 2000);
        txt.kayit.kaynakBicimi = u"txt"_s;
        txt.kapakYolu = u"/tmp/cover.jpg"_s;
        m->kitaplarimAyarla({kitabim(EPUB_KITABI, u"Örnek Kitap"_s, 1000), txt});   // sırasız gelse de
        sonra = satirOzeti(m->satirlar());
        QCOMPARE(sonra.last(), METIN_KITABI + u"=Başlanmadı|"_s + EPUB_KITABI + u"=Başlanmadı"_s);
        QCOMPARE(veri(*m, son, KutuphaneModeli::BicimRol).toString(), u"TXT"_s);
        QCOMPARE(veri(*m, son, KutuphaneModeli::KapakRol).toUrl(), QUrl::fromLocalFile(u"/tmp/cover.jpg"_s));

        // Gruptan eklenen PDF çevirisi bitmeden gelebilir (Görev 13: duraklamada DURAKLADI).
        for (const QString& durum : {u"donusturuluyor"_s, u"duraklatildi"_s}) {
            KitaplarimOgesi pdf = kitabim(METIN_KITABI, u"Taranmış"_s, 2000, durum, u"yok"_s);
            pdf.kayit.kaynakBicimi = u"pdf"_s;
            pdf.kayit.gruptan = true;
            m->kitaplarimAyarla({pdf});
            QCOMPARE(veri(*m, son, KutuphaneModeli::BicimRol).toString(), u"PDF"_s);
            QCOMPARE(veri(*m, son, KutuphaneModeli::HazirlikRol).toString(),
                     durum == u"duraklatildi" ? KitapMetinleri::DURAKLADI : KitapMetinleri::DONUSTURULUYOR);
            QCOMPARE(veri(*m, son, KutuphaneModeli::AcilabilirRol).toBool(), false);
        }

        m->kitaplarimAyarla({});
        QCOMPARE(satirOzeti(m->satirlar()), once);
        QCOMPARE(sifirlandi.size(), 0);
        QCOMPARE(m->kitapSatiri(EPUB_KITABI), -1);
    }

    // Denetim I-2: eklenen kitabın rafta olması yalnız `kitaplarim` kaydındandır; eski telefonun silerken bıraktığı
    // rafta=false (ya da silinmiş) `kitap` kaydı yeniden eklenen kitabı gizlemez.
    void eklenen_kitabi_kitap_kaydi_gizlemez()
    {
        auto m = model();
        m->kitaplarimAyarla({kitabim(EPUB_KITABI, u"Ad"_s, 1000)});
        KitapDurumu d = durum(EPUB_KITABI, 0.3, SIMDI - 1000);
        d.rafta = false;
        m->durumGuncelle(d);
        QVERIFY(m->kitapSatiri(EPUB_KITABI) >= 0);
        d.silindi = true;
        m->durumlariAyarla({{EPUB_KITABI, d}});
        QVERIFY(m->kitapSatiri(EPUB_KITABI) >= 0);
        m->kitaplarimAyarla({});   // kaydı kalkınca gider
        QCOMPARE(m->kitapSatiri(EPUB_KITABI), -1);
    }

    // S20 başlık üstünlüğü: rafta (ve aramanın aldığı kitap bilgisinde) eklenen kitabın adı eşitleme kaydından (kişinin
    // düzenlediği ad); kaydın başlığı boşalınca inmiş paketinki (başlık ve yazar birlikte).
    void baslik_ustunlugu()
    {
        QTemporaryDir kok;
        QVERIFY(klasorKopyala(QStringLiteral(KELAM_DEPO_KOKU "/app/src/test/resources/kitaplarim/v1/") + EPUB_KITABI,
                              kok.filePath(u"kitaplarim/"_s + EPUB_KITABI)));
        qputenv("KELAM_VERI_DIZINI", kok.path().toUtf8());
        const auto geriAl = qScopeGuard([] { qunsetenv("KELAM_VERI_DIZINI"); });
        auto m = model();
        KitaplarimOgesi o = kitabim(EPUB_KITABI, u"Düzenlenen Ad"_s, 1000);
        o.kayit.yazar = u"Başka Yazar"_s;
        o.kayit.duzenlendi = true;
        m->kitaplarimAyarla({o});
        const int son = m->rowCount() - 1;
        QCOMPARE(veri(*m, son, KutuphaneModeli::KimlikRol).toString(), EPUB_KITABI);
        QCOMPARE(veri(*m, son, KutuphaneModeli::BaslikRol).toString(), u"Düzenlenen Ad"_s);
        QCOMPARE(veri(*m, son, KutuphaneModeli::YazarRol).toString(), u"Başka Yazar"_s);
        QCOMPARE(kitaplarimBilgisi(o.kayit).baslik, u"Düzenlenen Ad"_s);   // aramanın kitap bilgisi

        o.kayit.baslik.clear();
        o.kayit.duzenlendi = false;
        m->kitaplarimAyarla({o});
        QCOMPARE(veri(*m, son, KutuphaneModeli::BaslikRol).toString(), u"Örnek Kitap"_s);
        QCOMPARE(veri(*m, son, KutuphaneModeli::YazarRol).toString(), u"Örnek Yazar"_s);
        QCOMPARE(kitaplarimBilgisi(o.kayit).baslik, u"Örnek Kitap"_s);
        QCOMPARE(kitaplarimBilgisi(o.kayit).yazar, u"Örnek Yazar"_s);

        // Paketi inmemiş, başlıksız kayıt: boş kalır (çökmez).
        KitaplarimOgesi yok = kitabim(METIN_KITABI, QString(), 2000, u"hazir"_s, u"yok"_s);
        QCOMPARE(kitaplarimBilgisi(yok.kayit).baslik, QString());
        m->kitaplarimAyarla({o, yok});
        QCOMPARE(m->kitapSatiri(METIN_KITABI) >= 0, true);
    }

    void kitaplarim_hazirlik_metinleri()
    {
        namespace M = KitapMetinleri;
        auto m = model();
        struct Hal {
            QString durum, yerel;
            double oran;
            QString hazirlik;
            bool acilabilir;
        };
        const QList<Hal> haller{
            {u"donusturuluyor"_s, u"yok"_s, 0, M::DONUSTURULUYOR, false},
            {u"hata"_s, u"yok"_s, 0, M::DONUSTURULEMEDI, false},
            {u"hazir"_s, u"indiriliyor"_s, 0.428, M::INDIRILIYOR_ONEK + u"42"_s, false},
            {u"hazir"_s, u"yok"_s, 0, M::INDIRILECEK, false},
            {u"hazir"_s, u"hata"_s, 0, M::INDIRILECEK, false},   // indirme yeniden denenecek
            {u"hazir"_s, u"guncelle"_s, 0, M::GUNCELLE, false},
            {u"hazir"_s, u"hazir"_s, 1, QString(), true},
            {u"donusturuluyor"_s, u"hazir"_s, 1, M::DONUSTURULUYOR, false},
            {u"hazir"_s, u"denetleniyor"_s, 0, QString(), false},   // inmiş, açılış denetimi sürüyor: nötr
        };
        QList<KitaplarimOgesi> l;
        for (int i = 0; i < haller.size(); ++i) {
            KitaplarimOgesi o = kitabim(sahteKimlik(i), u"Kitap"_s, 1000 - i, haller[i].durum, haller[i].yerel, haller[i].oran);
            if (haller[i].durum == u"hata")
                o.kayit.hata = u"Bu EPUB kopya korumalı; açılamaz."_s;
            l << o;
        }
        m->kitaplarimAyarla(l);
        QCOMPARE(m->rowCount(), toplamKitap() + haller.size());
        for (int i = 0; i < haller.size(); ++i) {
            const int s = toplamKitap() + i;
            QCOMPARE(veri(*m, s, KutuphaneModeli::HazirlikRol).toString(), haller[i].hazirlik);
            QCOMPARE(veri(*m, s, KutuphaneModeli::AcilabilirRol).toBool(), haller[i].acilabilir);
        }
        // Karta basınca gösterilen neden: sunucunun hatası, güncelleme isteği; öbürlerinde boş (ekran "henüz hazır değil").
        QCOMPARE(veri(*m, toplamKitap(), KutuphaneModeli::HataRol).toString(), QString());
        QCOMPARE(veri(*m, toplamKitap() + 1, KutuphaneModeli::HataRol).toString(), u"Bu EPUB kopya korumalı; açılamaz."_s);
        QCOMPARE(veri(*m, toplamKitap() + 5, KutuphaneModeli::HataRol).toString(), M::GUNCELLE);

        // Yalnız ilerleme değişti: çapa sinyali yok, yalnız o satır dataChanged.
        QSignalSpy degisecek(m.get(), &KutuphaneModeli::satirlarDegisecek);
        QSignalSpy duz(m.get(), &QAbstractItemModel::dataChanged);
        QSignalSpy satir(m->satirlar(), &QAbstractItemModel::dataChanged);
        l[2].oran = 0.57;
        m->kitaplarimAyarla(l);
        QCOMPARE(degisecek.size(), 0);
        QCOMPARE(duz.size(), 1);
        QCOMPARE(duz.first().at(0).toModelIndex().row(), toplamKitap() + 2);
        QCOMPARE(satir.size(), 1);
        QCOMPARE(veri(*m, toplamKitap() + 2, KutuphaneModeli::HazirlikRol).toString(), M::INDIRILIYOR_ONEK + u"57"_s);
        m->kitaplarimAyarla(l);   // aynı liste: hiçbir şey
        QCOMPARE(duz.size(), 1);
    }

    // PDF kartı (Aşama 3, Görev 13): durum satırı kartMetni'nden (ortak fikstür ayrıca tst_kitap_kart_metni'de), hata
    // rengi (hazirlikHatasi) ve açılabilirlik. Biten bölümleri inmiş PDF çeviri sürerken de açılır ve kart ilerlemeyi
    // göstermeyi sürdürür; kalıcı indirme hatasında ve "güncelle"de (A3-42) diskteki kopya açık kalır.
    void kitaplarim_pdf_kartlari()
    {
        namespace M = KitapMetinleri;
        auto m = model();
        QVERIFY(m->roleNames().values().contains("hazirlikHatasi"));
        struct Hal {
            QString durum, yerel, yerelHata;
            bool kopya;
            QString hazirlik;
            bool hatali, acilabilir;
            QString hata;   // açılamayan kartta basınca söylenen
        };
        const QList<Hal> haller{
            {u"donusturuluyor"_s, u"hazir"_s, {}, false, M::DONUSTURULUYOR_SAYFA.arg(u"140"_s, u"312"_s), false, true, {}},
            {u"donusturuluyor"_s, u"yok"_s, {}, false, M::DONUSTURULUYOR_SAYFA.arg(u"140"_s, u"312"_s), false, false, {}},
            {u"duraklatildi"_s, u"hazir"_s, {}, false, M::DURAKLADI, false, true, {}},
            {u"hazir"_s, u"hazir"_s, {}, false, M::KONTROL_SAYISI.arg(2), false, true, {}},
            {u"hata"_s, u"yok"_s, {}, false, u"Çeviri yarıda kaldı."_s, true, false, u"Çeviri yarıda kaldı."_s},
            {u"hazir"_s, u"hata"_s, u"not_found"_s, true, M::INDIRILEMEDI, true, true, {}},
            {u"hazir"_s, u"hata"_s, u"yer_yok"_s, false, M::YER_KALMADI, true, false, M::YER_KALMADI},
            {u"hazir"_s, u"guncelle"_s, {}, true, M::GUNCELLE, false, true, {}},
            {u"hazir"_s, u"guncelle"_s, {}, false, M::GUNCELLE, false, false, M::GUNCELLE},
        };
        QList<KitaplarimOgesi> l;
        for (int i = 0; i < haller.size(); ++i) {
            KitaplarimOgesi o = kitabim(sahteKimlik(i), u"PDF Kitap"_s, 1000 - i, haller[i].durum, haller[i].yerel);
            o.kayit.kaynakBicimi = u"pdf"_s;
            o.kayit.paketOzeti = QString(64, u'0');
            o.kayit.pdf = PdfDurumu{312, 140, 600, {}, 0};
            o.kayit.denetim.kontrol = 2;
            if (haller[i].durum == u"hata")
                o.kayit.hata = u"Çeviri yarıda kaldı."_s;
            o.yerelHata = haller[i].yerelHata;
            o.kopyaVar = haller[i].kopya;
            l << o;
        }
        m->kitaplarimAyarla(l);
        for (int i = 0; i < haller.size(); ++i) {
            const int s = toplamKitap() + i;
            const QByteArray ad = QByteArray::number(i);
            QVERIFY2(veri(*m, s, KutuphaneModeli::HazirlikRol).toString() == haller[i].hazirlik, ad);
            QVERIFY2(veri(*m, s, KutuphaneModeli::HazirlikHatasiRol).toBool() == haller[i].hatali, ad);
            QVERIFY2(veri(*m, s, KutuphaneModeli::AcilabilirRol).toBool() == haller[i].acilabilir, ad);
            QVERIFY2(veri(*m, s, KutuphaneModeli::HataRol).toString() == haller[i].hata, ad);
        }
        // Yalnız ayrıntı (kopya) değişti: kart yeniden çizilir.
        QSignalSpy duz(m.get(), &QAbstractItemModel::dataChanged);
        l[8].kopyaVar = true;
        m->kitaplarimAyarla(l);
        QCOMPARE(duz.size(), 1);
        QCOMPARE(veri(*m, toplamKitap() + 8, KutuphaneModeli::AcilabilirRol).toBool(), true);
        // A3-45: taranmış hazır PDF'te kartta kısa metin, ipucu ve erişilebilir açıklama için tam metin; öteki
        // kartlarda açıklama kartın metniyle aynı.
        QVERIFY(m->roleNames().values().contains("hazirlikAciklamasi"));
        l[3].kayit.denetim.taranmis = true;
        m->kitaplarimAyarla(l);
        QCOMPARE(veri(*m, toplamKitap() + 3, KutuphaneModeli::HazirlikRol).toString(), M::PDF_TARANMIS_KART);
        QCOMPARE(veri(*m, toplamKitap() + 3, KutuphaneModeli::HazirlikAciklamasiRol).toString(), M::PDF_TARANMIS);
        QCOMPARE(veri(*m, toplamKitap() + 2, KutuphaneModeli::HazirlikAciklamasiRol).toString(), M::DURAKLADI);
        // Açılabilir PDF "devam" adayıdır: okunan ve çevirisi süren kitap "Okumaya devam et"te görünür.
        m->durumAyarla(sahteKimlik(0), 0.3, 1000, true);
        QCOMPARE(m->devam().value(u"kimlik"_s).toString(), sahteKimlik(0));
    }

    // Düz kapağın rengi kitabın kimliğinden: ekleme sırası, silinen ve yeniden eklenen kitaplar onu değiştirmez.
    void kitaplarim_kapak_rengi_kimlikten()
    {
        auto m = model();
        const auto renk = [&](const QString& kimlik) {
            const int i = int(kimlikler(*m).indexOf(kimlik));
            return i < 0 ? -1 : veri(*m, i, KutuphaneModeli::SiraRol).toInt();
        };
        const auto kimlik = [](int n) {   // gerçek kimlikler gibi (SHA-256'nın ilk 32 hanesi)
            return u"u-"_s + QString::fromLatin1(QCryptographicHash::hash(QByteArray::number(n), QCryptographicHash::Sha256).toHex().left(32));
        };
        QList<KitaplarimOgesi> l;
        for (int i = 0; i < 40; ++i)
            l << kitabim(kimlik(i), u"Kitap"_s, 1000 + i);
        m->kitaplarimAyarla(l);
        QHash<QString, int> once;
        QSet<int> renkler;
        for (int i = 0; i < 40; ++i) {
            once.insert(kimlik(i), renk(kimlik(i)));
            QVERIFY(once.value(kimlik(i)) >= 0);
            renkler.insert(once.value(kimlik(i)) % 7);
        }
        QCOMPARE(renkler.size(), 7);   // bütün kapak renkleri kullanılır
        l.removeFirst();   // en eski silindi
        l.removeAt(5);
        l[3].kayit.eklenme = 9000;   // yeniden eklendi
        QSignalSpy duz(m.get(), &QAbstractItemModel::dataChanged);
        m->kitaplarimAyarla(l);
        QCOMPARE(duz.size(), 0);   // kalan kartlar değişmedi
        for (const KitaplarimOgesi& o : std::as_const(l))
            QCOMPARE(renk(o.kayit.kimlik), once.value(o.kayit.kimlik));
        QCOMPARE(veri(*m, 20, KutuphaneModeli::SiraRol).toInt(), 20);   // külliyatınki sıradan
    }

    // Ekleme, silme, yeniden ekleme (yeni eklenme) ve durum değişiklikleri artımlı; sonuç baştan kurulanla aynı.
    void kitaplarim_artimli()
    {
        auto m = model();
        m->sutunAyarla(3);
        QAbstractItemModelTester duz(m.get(), QAbstractItemModelTester::FailureReportingMode::QtTest);
        QAbstractItemModelTester satir(m->satirlar(), QAbstractItemModelTester::FailureReportingMode::QtTest);
        QSignalSpy duzSifir(m.get(), &QAbstractItemModel::modelReset);
        QSignalSpy satirSifir(m->satirlar(), &QAbstractItemModel::modelReset);
        QHash<QString, KitapDurumu> d;
        QList<KitaplarimOgesi> l;
        const auto denetle = [&](const QString& suzgec = u"tumu"_s) {
            m->kitaplarimAyarla(l);
            QCOMPARE(satirOzeti(m->satirlar()), bastanKurulan(d, 3, suzgec, l));
        };
        for (int i = 0; i < 7; ++i) {
            l << kitabim(sahteKimlik(i), u"Kitap %1"_s.arg(i), 1000 + i);
            denetle();
        }
        l.removeAt(3);
        denetle();
        l.removeFirst();
        l << kitabim(sahteKimlik(20), u"Kitap 20"_s, 1500) << kitabim(sahteKimlik(21), u"Kitap 21"_s, 1);
        denetle();
        l[1].kayit.eklenme = 5000;   // silinip yeniden eklendi: başa geçer
        denetle();
        QCOMPARE(m->kitapSatiri(l[1].kayit.kimlik), m->satirlar()->rowCount() - 3);
        // Kitap durumu eklenen kitapta da külliyattaki gibi (rafta dışında: onu yalnız `kitaplarim` kaydı belirler, denetim
        // I-2); süzgeçler onu da kapsar.
        d.insert(sahteKimlik(20), durum(sahteKimlik(20), 0.3, SIMDI - 1000));
        KitapDurumu gizli = durum(sahteKimlik(21), 0, 0);
        gizli.rafta = false;
        d.insert(gizli.kimlik, gizli);
        m->durumlariAyarla(d);
        denetle();
        QVERIFY(satirOzeti(m->satirlar()).join(u'|').contains(sahteKimlik(20) + u"=%30 okundu"_s));
        QVERIFY(m->kitapSatiri(sahteKimlik(21)) >= 0);
        QCOMPARE(duzSifir.size(), 0);
        QCOMPARE(satirSifir.size(), 0);
        m->suzgecAyarla(u"okunuyor"_s);
        denetle(u"okunuyor"_s);
        QCOMPARE(kimlikler(*m), QStringList{sahteKimlik(20)});
        l.removeIf([](const KitaplarimOgesi& o) { return o.kayit.kimlik == sahteKimlik(20); });
        denetle(u"okunuyor"_s);
        QCOMPARE(m->rowCount(), 0);
    }

    // Külliyat kitabının okuma durumu değişince yalnız durum ve ilerleme rolleri bildirilir (kapak yeniden istenmez);
    // eklenen kitapta her şey değişebilir.
    void durum_degisiminde_roller()
    {
        sinama::kulliyatGerek();
        auto m = std::make_unique<KutuphaneModeli>(ortakKulliyat(), nullptr);
        m->simdiAyarla([] { return SIMDI; });
        QTRY_VERIFY_WITH_TIMEOUT(m->yuklendi(), 10000);
        m->kitaplarimAyarla({kitabim(EPUB_KITABI, u"Örnek Kitap"_s, 1000, u"hazir"_s, u"yok"_s)});
        QSignalSpy degisti(m.get(), &QAbstractItemModel::dataChanged);
        m->durumGuncelle(durum(CEVSEN, 0.2, SIMDI));
        QCOMPARE(degisti.size(), 1);
        QCOMPARE(degisti.last().at(2).value<QList<int>>(),
                 (QList<int>{KutuphaneModeli::DurumMetniRol, KutuphaneModeli::IlerlemeRol}));
        m->kitaplarimAyarla({kitabim(EPUB_KITABI, u"Örnek Kitap"_s, 1000)});
        QCOMPARE(degisti.size(), 2);
        QVERIFY(degisti.last().at(2).value<QList<int>>().isEmpty());
    }

    // Eklenen kitapta "Okumaya devam et": bölüm başlığı var, basılı sayfa numarası yok. Yalnız bu cihazda açılabilen
    // kitap aday olur.
    void devam_eklenen_kitap()
    {
        sinama::kulliyatGerek();
        QTemporaryDir kok;
        QVERIFY(klasorKopyala(QStringLiteral(KELAM_DEPO_KOKU "/app/src/test/resources/kitaplarim/v1/") + EPUB_KITABI,
                              kok.filePath(u"kitaplarim/"_s + EPUB_KITABI)));
        qputenv("KELAM_VERI_DIZINI", kok.path().toUtf8());
        const auto geriAl = qScopeGuard([] { qunsetenv("KELAM_VERI_DIZINI"); });
        const auto k = std::make_shared<const Kulliyat>(Kaynaklar::herkulKoku(), Kaynaklar::kitaplarimKoku());
        auto m = std::make_unique<KutuphaneModeli>(k, nullptr);
        m->simdiAyarla([] { return SIMDI; });
        const QString konum = konum::olustur(k->bolum(*k->kitap(EPUB_KITABI), 1), 0, 0, 1);
        // Kayıtlar külliyattan önce de gelebilir.
        m->kitaplarimAyarla({kitabim(EPUB_KITABI, u"Örnek Kitap"_s, 1000, u"hazir"_s, u"yok"_s)});
        m->durumlariAyarla({{EPUB_KITABI, durum(EPUB_KITABI, 0.4, SIMDI - 5 * 60 * 1000, konum)},
                            {CEVSEN, durum(CEVSEN, 0.2, SIMDI - 60 * 60 * 1000)}});
        QTRY_VERIFY_WITH_TIMEOUT(m->yuklendi(), 10000);
        QCOMPARE(kimlikler(*m).last(), EPUB_KITABI);
        QCOMPARE(m->devam().value(u"kimlik"_s).toString(), CEVSEN);   // daha inmedi
        // Açılış denetimi sürerken de son okunan kitap odur (kart başka kitaba atlayıp geri dönmez).
        m->kitaplarimAyarla({kitabim(EPUB_KITABI, u"Örnek Kitap"_s, 1000, u"hazir"_s, u"denetleniyor"_s)});
        QCOMPARE(m->devam().value(u"kimlik"_s).toString(), EPUB_KITABI);
        m->kitaplarimAyarla({kitabim(EPUB_KITABI, u"Örnek Kitap"_s, 1000)});
        QCOMPARE(m->devam().value(u"kimlik"_s).toString(), EPUB_KITABI);
        QTRY_COMPARE(m->devam().value(u"satir1"_s).toString(), u"Örnek Kitap · Duâ ve Liste"_s);
        QCOMPARE(m->devam().value(u"satir2"_s).toString(), u"Bölüm 2 / 3 · 5 dk önce"_s);
        m->kitaplarimAyarla({});   // silindi
        QCOMPARE(m->devam().value(u"kimlik"_s).toString(), CEVSEN);
    }

    void uzak_degisiklik_modeli_gunceller()
    {
        QTemporaryDir dizin;
        VeriVekili* vekil = VeriVekili::ornek();
        QSignalSpy yenilendi(vekil, &VeriVekili::kitapDurumlariYenilendi);
        vekil->baslat(dizin.path());
        QTRY_COMPARE_WITH_TIMEOUT(yenilendi.count(), 1, 5000);

        auto m = model(vekil);
        m->sutunAyarla(7);
        const int sozler = int(kimlikler(*m).indexOf(SOZLER));
        QVERIFY(sozler >= 0);
        QSignalSpy veriDegisti(m.get(), &QAbstractItemModel::dataChanged);
        QSignalSpy satirDegisti(m->satirlar(), &QAbstractItemModel::dataChanged);
        QSignalSpy sifirlandi(m.get(), &QAbstractItemModel::modelReset);
        vekil->konumYaz(SOZLER, sozlerSayfaKonumu(312), 0.25);
        QTRY_VERIFY_WITH_TIMEOUT(!veriDegisti.isEmpty(), 5000);
        QCOMPARE(sifirlandi.size(), 0);   // yalnız o satır
        QCOMPARE(veriDegisti.first().at(0).toModelIndex().row(), sozler);
        QCOMPARE(veri(*m, sozler, KutuphaneModeli::DurumMetniRol).toString(), u"%25 okundu"_s);
        QVERIFY(!satirDegisti.isEmpty());
        QCOMPARE(m->devam().value(u"kimlik"_s).toString(), SOZLER);
        QTRY_VERIFY(m->devam().value(u"satir2"_s).toString().startsWith(u"Sayfa 312 / "_s));
    }

    // ---- Gruptan rafı (Aşama 4) ----

    // Boş listede satırlar ve roller eskisi gibi; kitap gelince "Gruptan" rafı Kitaplarım'dan sonra (Kitaplarım boşsa
    // külliyattan sonra), artımlı ve çapa sinyalleriyle. Düz model (sayılar) grup kitabını içermez.
    void grup_rafi_yalniz_kitap_varsa()
    {
        namespace M = KitapMetinleri;
        auto m = model();
        m->sutunAyarla(7);
        QAbstractItemModelTester satirSinama(m->satirlar(), QAbstractItemModelTester::FailureReportingMode::QtTest);
        const QStringList once = satirOzeti(m->satirlar());
        const QHash<int, QByteArray> roller = m->roleNames();
        for (const char* ad : {"gruptan", "paylasan", "ekleniyor", "paylasildi"})
            QVERIFY2(roller.values().contains(ad), ad);
        QSignalSpy sifirlandi(m->satirlar(), &QAbstractItemModel::modelReset);
        QSignalSpy degisecek(m.get(), &KutuphaneModeli::satirlarDegisecek);
        QSignalSpy degisti(m.get(), &KutuphaneModeli::satirlarDegisti);
        m->grupAyarla({});
        QCOMPARE(satirOzeti(m->satirlar()), once);
        QCOMPARE(m->rowCount(), toplamKitap());
        QCOMPARE(degisecek.size(), 0);
        QCOMPARE(veri(*m, 0, KutuphaneModeli::GruptanRol).toBool(), false);
        QCOMPARE(veri(*m, 0, KutuphaneModeli::PaylasanRol).toString(), QString());
        QCOMPARE(veri(*m, 0, KutuphaneModeli::EkleniyorRol).toBool(), false);
        QCOMPARE(veri(*m, 0, KutuphaneModeli::PaylasildiRol).toBool(), false);

        const QString a = sahteKimlik(101), b = sahteKimlik(102);
        m->grupAyarla({grupKitabi(a, u"Paylaşılan A"_s, u"Ahmet"_s, 20), grupKitabi(b, u"Paylaşılan B"_s, {}, 10)});
        QCOMPARE(sifirlandi.size(), 0);
        QCOMPARE(degisecek.size(), 1);
        QCOMPARE(degisti.size(), 1);
        QCOMPARE(m->rowCount(), toplamKitap());   // sayılara girmez
        QStringList sonra = satirOzeti(m->satirlar());
        QCOMPARE(sonra.mid(0, once.size()), once);
        QCOMPARE(sonra.mid(once.size()), (QStringList{u"raf:GRUPTAN"_s, a + u"="_s + u'|' + b + u"="_s}));
        const QVariantMap ka = satirdaki(m->satirlar(), a);
        QCOMPARE(ka.value(u"gruptan"_s).toBool(), true);
        QCOMPARE(ka.value(u"eklenen"_s).toBool(), false);
        QCOMPARE(ka.value(u"acilabilir"_s).toBool(), false);
        QCOMPARE(ka.value(u"baslik"_s).toString(), u"Paylaşılan A"_s);
        QCOMPARE(ka.value(u"yazar"_s).toString(), u"Grup Yazarı"_s);
        QCOMPARE(ka.value(u"bicim"_s).toString(), u"EPUB"_s);
        QCOMPARE(ka.value(u"raf"_s).toString(), M::GRUP_RAF_BASLIGI);
        QVERIFY(ka.value(u"kapak"_s).toUrl().isEmpty());   // kapaksız: düz kapak
        QCOMPARE(m->kitapSatiri(a), m->satirlar()->rowCount() - 1);

        // Kitaplarım gelince Gruptan ondan sonra kalır; paylaşılan kart PaylasildiRol taşır.
        KitaplarimOgesi benim = kitabim(EPUB_KITABI, u"Örnek Kitap"_s, 1000);
        benim.kayit.paylasildi = true;
        m->kitaplarimAyarla({benim});
        sonra = satirOzeti(m->satirlar());
        QCOMPARE(sonra.mid(once.size()), (QStringList{u"raf:KİTAPLARIM"_s, EPUB_KITABI + u"=Başlanmadı"_s,
                                                      u"raf:GRUPTAN"_s, a + u"="_s + u'|' + b + u"="_s}));
        QCOMPARE(satirdaki(m->satirlar(), EPUB_KITABI).value(u"paylasildi"_s).toBool(), true);
        QCOMPARE(veri(*m, m->rowCount() - 1, KutuphaneModeli::PaylasildiRol).toBool(), true);

        // "Ekleniyor": yalnız veri değişir (çapa sinyali yok).
        const qsizetype onceDegisecek = degisecek.size();
        QSignalSpy satirVeri(m->satirlar(), &QAbstractItemModel::dataChanged);
        m->ekleniyorAyarla({b});
        QCOMPARE(degisecek.size(), onceDegisecek);
        QCOMPARE(satirVeri.size(), 1);
        QCOMPARE(satirdaki(m->satirlar(), b).value(u"ekleniyor"_s).toBool(), true);
        QCOMPARE(satirdaki(m->satirlar(), a).value(u"ekleniyor"_s).toBool(), false);
        m->ekleniyorAyarla({b});
        QCOMPARE(satirVeri.size(), 1);

        // Sıra değişir, biri kalkar, yeni gelir: sonuç baştan kurulanla aynı, sıfırlama yok.
        const QString c = sahteKimlik(103);
        m->grupAyarla({grupKitabi(c, u"Yeni C"_s), grupKitabi(b, u"Paylaşılan B"_s)});
        QCOMPARE(satirOzeti(m->satirlar()).mid(once.size() + 2), (QStringList{u"raf:GRUPTAN"_s, c + u"=|"_s + b + u"="_s}));
        QCOMPARE(m->kitapSatiri(a), -1);
        m->sutunAyarla(1);
        const QStringList tekSutun = satirOzeti(m->satirlar());
        QCOMPARE(tekSutun.mid(tekSutun.size() - 3), (QStringList{u"raf:GRUPTAN"_s, c + u"="_s, b + u"="_s}));

        // Raf gidince Kitaplarım'la birlikte eski hâl.
        m->sutunAyarla(7);
        m->grupAyarla({});
        m->kitaplarimAyarla({});
        QCOMPARE(satirOzeti(m->satirlar()), once);
        QCOMPARE(sifirlandi.size(), 0);
        QCOMPARE(degisecek.size(), degisti.size());
    }

    // G18: zaten bende olan ve benim paylaştığım kitap rafta yok (süzgeç tek yerde, KitapVekili'nde; model onun listesini
    // alır).
    void bende_ve_benim_gosterilmez()
    {
        GrupKitabi bende = grupKitabi(sahteKimlik(201), u"Bende"_s, u"Ali"_s, 30);
        bende.bende = true;
        GrupKitabi benim = grupKitabi(sahteKimlik(202), u"Benim"_s, u"Ben"_s, 20);
        benim.benim = true;
        const GrupKitabi baskasi = grupKitabi(sahteKimlik(203), u"Başkası"_s, u"Veli"_s, 10);
        vekilGrubu({bende, benim, baskasi});
        KutuphaneModeli m;
        QTRY_VERIFY_WITH_TIMEOUT(m.yuklendi(), 10000);
        m.sutunAyarla(7);
        QCOMPARE(KitapVekili::ornek()->grupKitaplari().size(), 1);
        QVERIFY(satirdaki(m.satirlar(), bende.kimlik).isEmpty());
        QVERIFY(satirdaki(m.satirlar(), benim.kimlik).isEmpty());
        QCOMPARE(satirdaki(m.satirlar(), baskasi.kimlik).value(u"baslik"_s).toString(), u"Başkası"_s);
        // Liste değişince model kendiliğinden izler; en yeni paylaşım başta.
        vekilGrubu({baskasi, grupKitabi(sahteKimlik(204), u"Daha yeni"_s, {}, 50)});
        QCOMPARE(m.satirKitaplari(m.kitapSatiri(baskasi.kimlik), 1),
                 (QStringList{sahteKimlik(204), baskasi.kimlik}));
        vekilGrubu({});
        QCOMPARE(m.kitapSatiri(baskasi.kimlik), -1);
    }

    // "X paylaştı" metni vekilde kurulur (ekran ile model aynı metni gösterir); ad düz metindir.
    void paylasan_metni()
    {
        namespace M = KitapMetinleri;
        const QList<GrupKitabi> liste{grupKitabi(sahteKimlik(301), u"Adlı"_s, u"Ahmet"_s, 40),
                                      grupKitabi(sahteKimlik(302), u"Adsız"_s, {}, 30),
                                      grupKitabi(sahteKimlik(303), u"Biçimli"_s, u"<b>A</b>"_s, 20),
                                      grupKitabi(sahteKimlik(304), u"Yüzdeli"_s, u"Ali %1"_s, 10)};
        vekilGrubu(liste);
        KutuphaneModeli m;
        QTRY_VERIFY_WITH_TIMEOUT(m.yuklendi(), 10000);
        const QStringList beklenen{u"Ahmet paylaştı"_s, M::PAYLASAN_ADSIZ, u"<b>A</b> paylaştı"_s, u"Ali %1 paylaştı"_s};
        const QVariantList vekilde = KitapVekili::ornek()->grupKitaplari();
        QCOMPARE(vekilde.size(), 4);
        for (int i = 0; i < liste.size(); ++i) {
            QCOMPARE(satirdaki(m.satirlar(), liste[i].kimlik).value(u"paylasan"_s).toString(), beklenen[i]);
            QCOMPARE(vekilde[i].toMap().value(u"paylasanMetni"_s).toString(), beklenen[i]);
            QCOMPARE(KitapVekili::paylasanMetni(liste[i].paylasan), beklenen[i]);
        }
    }

    // Grup kitabı (henüz kitaplığımda değil) aramaya, "Okumaya devam et"e, süzgeçlere ve düz modele (sayılar) girmez;
    // eski bir okuma durumu olsa bile.
    void grup_kitabi_aramaya_girmez()
    {
        const QString g = sahteKimlik(401);
        // Aramanın kendisi qml/tst_kutuphane_ekrani'nda (test_grup_kitabi_aramada_yok: gerçek AramaModeli).
        auto m = model();
        m->sutunAyarla(7);
        m->grupAyarla({grupKitabi(g, u"Gruptaki"_s, u"Ahmet"_s)});
        m->durumlariAyarla({{g, durum(g, 0.5, SIMDI - 1000)}, {CEVSEN, durum(CEVSEN, 0.2, SIMDI - 60 * 60 * 1000)}});
        QCOMPARE(m->devam().value(u"kimlik"_s).toString(), CEVSEN);
        QVERIFY(!kimlikler(*m).contains(g));
        QCOMPARE(m->rowCount(), toplamKitap());
        QVERIFY(m->kitapSatiri(g) >= 0);
        m->suzgecAyarla(u"okunuyor"_s);
        QCOMPARE(m->kitapSatiri(g), -1);
        QVERIFY(!satirOzeti(m->satirlar()).contains(u"raf:GRUPTAN"_s));
        m->durumlariAyarla({{g, durum(g, 1.0, SIMDI - 1000)}});
        m->suzgecAyarla(u"bitenler"_s);
        QCOMPARE(m->kitapSatiri(g), -1);
        QCOMPARE(m->rowCount(), 0);
        m->suzgecAyarla(u"tumu"_s);
        QVERIFY(m->kitapSatiri(g) >= 0);
        QCOMPARE(satirdaki(m->satirlar(), g).value(u"durumMetni"_s).toString(), QString());   // okuma durumu gösterilmez
    }

    // Kapak görüntüsü: istenen boyutta, 2:3'e ortadan kırpılmış, köşeleri yuvarlatılmış (saydam).
    void kapak_goruntusu_yuvarlak()
    {
        const QString yol = kulliyat()->kapakYolu(*kulliyat()->kitap(SOZLER));
        const QImage r = kapakGoruntusu(yol, QSize(348, 522), 18.0 / 174);
        QCOMPARE(r.size(), QSize(348, 522));
        QCOMPARE(qAlpha(r.pixel(0, 0)), 0);
        QCOMPARE(qAlpha(r.pixel(347, 521)), 0);
        QCOMPARE(qAlpha(r.pixel(174, 261)), 255);
        QCOMPARE(qAlpha(r.pixel(174, 0)), 255);   // kenarın ortası köşe değil
        QCOMPARE(qAlpha(r.pixel(36, 36)), 255);   // yarıçap 36 px
        QVERIFY(kapakGoruntusu(u"/yok/yok.jpeg"_s, QSize(100, 150), 0.1).isNull());
    }

    // A4 m5: başkasının kapağı (Gruptan rafı) içerik resimleriyle aynı R2 sınırlarıyla çözülür: kenarı 16384'ü ya da
    // 40 milyon pikseli aşan başlık okunmadan reddedilir (1 bitlik PNG: dosya küçük, çözüm iri olurdu).
    void kapak_piksel_siniri()
    {
        QTemporaryDir d;
        const auto yaz = [&](const QString& ad, QSize boyut) {
            QImage r(boyut, QImage::Format_Mono);
            r.fill(1);
            const QString yol = d.filePath(ad);
            return r.save(yol, "PNG") ? yol : QString();
        };
        const QString cokPiksel = yaz(u"cok-piksel.png"_s, {6400, 6400});   // 40,96 MP
        const QString uzunKenar = yaz(u"uzun-kenar.png"_s, {16385, 8});
        const QString sinirda = yaz(u"sinirda.png"_s, {6000, 6000});        // 36 MP
        QVERIFY(!cokPiksel.isEmpty() && !uzunKenar.isEmpty() && !sinirda.isEmpty());
        QVERIFY(kapakGoruntusu(cokPiksel, QSize(120, 180), 0.1).isNull());
        QVERIFY(kapakGoruntusu(uzunKenar, QSize(120, 180), 0.1).isNull());
        QCOMPARE(kapakGoruntusu(sinirda, QSize(120, 180), 0.1).size(), QSize(120, 180));
    }

    // İstemci dalgası m3: başkasının kapağı (Gruptan rafı; uzantısız dosya) da içerik resimleri gibi yalnız beyaz
    // listedeki biçimlerle (PNG, JPEG, GIF, WebP; imzadan) çözülür: SVG ya da BMP içerikli "kapak" boş kalır.
    void kapak_bicimi_beyaz_listede()
    {
        QTemporaryDir d;
        const auto yaz = [&](const QString& ad, const QByteArray& veri) {
            QFile f(d.filePath(ad));
            return f.open(QIODevice::WriteOnly) && f.write(veri) == veri.size() ? f.fileName() : QString();
        };
        const QString svg = yaz(u"kapak-svg"_s,
                                "<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"200\" height=\"300\">"
                                "<rect width=\"200\" height=\"300\" fill=\"red\"/></svg>");
        QImage r(200, 300, QImage::Format_RGB32);
        r.fill(Qt::blue);
        QByteArray bmp, png;
        QBuffer b1(&bmp), b2(&png);
        QVERIFY(b1.open(QIODevice::WriteOnly) && r.save(&b1, "BMP"));
        QVERIFY(b2.open(QIODevice::WriteOnly) && r.save(&b2, "PNG"));
        const QString bmpYol = yaz(u"kapak-bmp"_s, bmp), pngYol = yaz(u"kapak-png"_s, png);
        QVERIFY(!svg.isEmpty() && !bmpYol.isEmpty() && !pngYol.isEmpty());
        QVERIFY(kapakGoruntusu(svg, QSize(120, 180), 0.1).isNull());
        QVERIFY(kapakGoruntusu(bmpYol, QSize(120, 180), 0.1).isNull());
        QCOMPARE(kapakGoruntusu(pngYol, QSize(120, 180), 0.1).size(), QSize(120, 180));
    }

    // Gölge (9 parçalı): CSS box-shadow 0 oy bulanik renk; kutunun içi saydam, düz kenarda profil
    // a·Φ(−d/σ) (σ = bulanik/2), kenar boyunca sabit (germe kayıpsız).
    void golge_dokuz_parca()
    {
        const GolgeOlcusu o = GolgeOlcusu::hesapla(18, 32, 12);
        const QColor renk(20, 32, 43);
        const QImage g = golgeGoruntusu(o, renk, 0.45);
        QCOMPARE(g.size(), QSize(int(o.kutu + 2 * o.pay), int(o.kutu + 2 * o.pay)));
        const int x0 = int(o.pay), y0 = int(o.pay), k = int(o.kutu);
        QCOMPARE(qAlpha(g.pixel(x0 + k / 2, y0 + k / 2)), 0);   // kutunun içi
        const double sigma = 16;
        // Sol kenarın ortası (köşelerden uzak): d = kenara uzaklık (piksel merkezi).
        const int y = y0 + int(o.ust) + 1;   // üst dilimin hemen altı: gerilen bölge
        for (int d : {1, 8, 16, 32}) {
            const double beklenen = 0.45 * 0.5 * std::erfc((d - 0.5) / sigma / std::sqrt(2.0)) * 255;
            const int a = qAlpha(g.pixel(x0 - d, y));
            QVERIFY2(std::abs(a - beklenen) <= 1.5, qPrintable(u"d=%1 a=%2 beklenen=%3"_s.arg(d).arg(a).arg(beklenen)));
        }
        // Kenar boyunca sabit: gerilen dilimin iki ucunda aynı.
        for (int d : {4, 20})
            QVERIFY(std::abs(qAlpha(g.pixel(x0 - d, y0 + int(o.ust))) - qAlpha(g.pixel(x0 - d, y0 + k - int(o.alt)))) <= 1);
        // Gölge aşağı kaymış: altta üsttekinden koyu.
        QVERIFY(qAlpha(g.pixel(x0 + k / 2, y0 + k + 8)) > qAlpha(g.pixel(x0 + k / 2, y0 - 8)));
        // Renk: öncül çarpımsız karşılığı tema rengi.
        const QColor c = QColor::fromRgba(g.convertToFormat(QImage::Format_ARGB32).pixel(x0 - 1, y));
        QVERIFY(std::abs(c.red() - 20) <= 2 && std::abs(c.green() - 32) <= 2 && std::abs(c.blue() - 43) <= 2);
    }
};

QTEST_MAIN(TstKutuphane)
#include "tst_kutuphane.moc"

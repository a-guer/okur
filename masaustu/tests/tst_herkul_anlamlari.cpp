// Herkul anlam dizini (Okur × Anytype Aşama 2, Görev 2): külliyat parmak izi, HerkulAnlamlari kur/yükle/kaydet,
// arka planda kuran depo (C5) ve servis iş parçacığının kurma sırasında bloklanmaması.

#include "arayuz/AnytypeServisi.h"
#include "arayuz/HerkulAnlamDeposu.h"
#include "cekirdek/Kaynaklar.h"
#include "cekirdek/anytype/HerkulAnlamlari.h"
#include "cekirdek/arama/Katlama.h"
#include "cekirdek/kulliyat/Kulliyat.h"
#include "cekirdek/kulliyat/KulliyatParmakIzi.h"
#include "yardimci/OrtakSenaryo.h"
#include "yardimci/Varlik.h"
#include "yardimci/Yavas.h"

#include <QCryptographicHash>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QThread>
#include <QtTest>

#include <atomic>
#include <map>
#include <memory>
#include <set>

using namespace Qt::StringLiterals;
using namespace kelam;

namespace {

const QString SOZLER = u"herkul:risale:sozler"_s;
// ozet() değerleri (2026-12-20 külliyatı): Sözler 36 bölüm ve bütün külliyat.
constexpr const char* SOZLER_OZETI = "2cd961cb68fda69f25c14f9fab040e824afc10c86201df99101abf6e8822b17a";
constexpr const char* TUM_OZET = "96a5280e9433f12b7f9ad0036d5d67b8e0e90c843a47b0118a616e5b9e490239";

void dosyaYaz(const QString& yol, const QByteArray& icerik)
{
    QDir().mkpath(QFileInfo(yol).absolutePath());
    QFile f(yol);
    QVERIFY(f.open(QIODevice::WriteOnly | QIODevice::Truncate));
    f.write(icerik);
}

QByteArray dosyaOku(const QString& yol)
{
    QFile f(yol);
    return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
}

// /proc/self/status'tan bir satır (kB); yoksa -1.
qint64 surecBellegi(const char* alan)
{
    QFile f(u"/proc/self/status"_s);
    if (!f.open(QIODevice::ReadOnly))
        return -1;
    for (const QByteArray& satir : f.readAll().split('\n'))
        if (satir.startsWith(alan))
            return satir.mid(qstrlen(alan)).trimmed().split(' ').value(0).toLongLong();
    return -1;
}

// Dizinin tamamının özeti: yardimci/OrtakSenaryo.h herkulOzeti (herkul_anlam.json da onunla üretilir).
QByteArray ozet(const HerkulAnlamlari& h) { return kelam::anytype::ortak::herkulOzeti(h); }

// Sınamanın kendi taraması (Aşama 0 aracının tara() kuralı): anahtar → (anlam → kez) ve anahtar → bölümler.
struct Beklenen {
    std::map<QString, std::map<QString, int>> anlamlar;
    std::map<QString, std::set<int>> bolumler;
    int parca = 0;
};

Beklenen sozleriTara(const Kulliyat& k)
{
    Beklenen r;
    const KitapBilgisi kitap = *k.kitap(SOZLER);
    const int n = int(k.bolumler(kitap).size());
    for (int b = 0; b < n; ++b) {
        const Bolum bolum = k.bolum(kitap, b);
        for (const Sayfa& sayfa : bolum.sayfalar)
            for (const QList<Blok>* liste : {&sayfa.bloklar, &sayfa.dipnotlar})
                for (const Blok& bl : *liste)
                    for (const Parca& p : bl.parcalar) {
                        if (p.anlam.isEmpty() || p.metin.trimmed().isEmpty())
                            continue;
                        const QString anahtar = katliAnahtar(p.metin);
                        if (anahtar.isEmpty())
                            continue;
                        ++r.parca;
                        ++r.anlamlar[anahtar][p.anlam.trimmed()];
                        r.bolumler[anahtar].insert(b);
                    }
    }
    return r;
}

QList<KitapBolumu> sozlerBolumleri(const Kulliyat& k)
{
    QList<KitapBolumu> l;
    const int n = int(k.bolumler(*k.kitap(SOZLER)).size());
    for (int b = 0; b < n; ++b)
        l << KitapBolumu{SOZLER, b};
    return l;
}

// Yalnız Sözler'i taşıyan küçük külliyat (gerçek Sözler dizinine bağ): depo sınamalarında kurma kısa sürsün.
bool kucukKulliyatKur(const QString& kok)
{
    if (!QDir().mkpath(kok + u"/corpus/risale"_s))
        return false;
    QFile b(kok + u"/corpus/books.json"_s);
    if (!b.open(QIODevice::WriteOnly) || b.write("[]") != 2)
        return false;
    b.close();
    return QFile::link(Kaynaklar::herkulKoku() + u"/corpus/risale/sozler"_s, kok + u"/corpus/risale/sozler"_s);
}

// İki sentetik Risale kitabı: "saglam" (anlamlı iki parça) ve "bozuk" (tek bölümünün 2. sayfası parçalarda yok:
// Kulliyat::bolum fırlatır). onar: eksik sayfa eklenir.
const char* SAGLAM_KITAP = R"({"meta":{"title":"Sağlam","author":"Y"},"toc":[{"title":"Bir","pageNumber":1}],
    "pagesIndex":[{"pageNumber":1}],"chunksIndex":[{"firstPage":1,"lastPage":1,"path":"chunks/0001.json"}]})";
const char* SAGLAM_PARCA = R"([{"pageNumber":1,"blocks":[{"id":"b1","type":"paragraph","content":[
    {"type":"text","text":"Hem "},{"type":"text","text":"ünsiyet","anlam":"dostluk"},{"type":"text","text":" ve "},
    {"type":"text","text":"Ünsiyet","anlam":" dostluk "}]}]}])";
const char* BOZUK_KITAP = R"({"meta":{"title":"Bozuk","author":"Y"},"toc":[{"title":"Bir","pageNumber":1}],
    "pagesIndex":[{"pageNumber":1},{"pageNumber":2}],"chunksIndex":[{"firstPage":1,"lastPage":2,"path":"chunks/0001.json"}]})";
const char* BOZUK_PARCA = R"([{"pageNumber":1,"blocks":[{"id":"b1","type":"paragraph","content":[
    {"type":"text","text":"tefekkür","anlam":"düşünme"}]}]}])";
const char* ONARILMIS_PARCA = R"([{"pageNumber":1,"blocks":[{"id":"b1","type":"paragraph","content":[
    {"type":"text","text":"tefekkür","anlam":"düşünme"}]}]},
    {"pageNumber":2,"blocks":[{"id":"b2","type":"paragraph","content":[{"type":"text","text":"iki"}]}]}])";

void eksikKulliyatKur(const QString& kok)
{
    dosyaYaz(kok + u"/corpus/books.json"_s, "[]");
    dosyaYaz(kok + u"/corpus/risale/saglam/book.json"_s, SAGLAM_KITAP);
    dosyaYaz(kok + u"/corpus/risale/saglam/chunks/0001.json"_s, SAGLAM_PARCA);
    dosyaYaz(kok + u"/corpus/risale/bozuk/book.json"_s, BOZUK_KITAP);
    dosyaYaz(kok + u"/corpus/risale/bozuk/chunks/0001.json"_s, BOZUK_PARCA);
}

struct Calisan {
    QThread is;
    std::unique_ptr<AnytypeServisi> servis;

    explicit Calisan(AnytypeServisi::Ayar ayar)
    {
        is.setObjectName(u"kelam-anytype-test"_s);
        servis = std::make_unique<AnytypeServisi>(std::move(ayar));
        servis->moveToThread(&is);
        is.start();
        QMetaObject::invokeMethod(servis.get(), &AnytypeServisi::baslat, Qt::BlockingQueuedConnection);
    }
    ~Calisan()
    {
        AnytypeServisi* s = servis.release();
        QMetaObject::invokeMethod(s, [s] { s->deleteLater(); }, Qt::QueuedConnection);
        is.quit();
        is.wait();
    }
    template <typename F> void yurut(F&& f)
    {
        QMetaObject::invokeMethod(servis.get(), std::forward<F>(f), Qt::BlockingQueuedConnection);
    }
};

} // namespace

class HerkulAnlamlariSinamasi : public QObject {
    Q_OBJECT

    std::unique_ptr<Kulliyat> kulliyat_;
    std::optional<HerkulAnlamlari> sozler_;

    // Sözler'in 36 bölümünden kurulan dizin; ilk gerektiğinde bir kez (yavaş girdiler kurmaz).
    const HerkulAnlamlari& sozler()
    {
        if (!sozler_) {
            const QList<KitapBolumu> yalniz = sozlerBolumleri(*kulliyat_);
            QElapsedTimer t;
            t.start();
            sozler_ = HerkulAnlamlari::kur(*kulliyat_, &yalniz);
            qInfo().noquote() << u"Sözler (%1 bölüm) kurma: %2 ms"_s.arg(yalniz.size()).arg(t.elapsed());
            if (!sozler_)
                qFatal("Sözler dizini kurulamadı");
        }
        return *sozler_;
    }

private slots:
    void initTestCase()
    {
        sinama::kulliyatGerek();
        kulliyat_ = std::make_unique<Kulliyat>(Kaynaklar::herkulKoku());
        QVERIFY(kulliyat_->kitap(SOZLER));
    }

    // ---- külliyat parmak izi ----

    void test_parmak_izi()
    {
        QTemporaryDir d;
        QVERIFY(d.isValid());
        dosyaYaz(d.filePath(u"corpus/books.json"_s), "[]");
        dosyaYaz(d.filePath(u"corpus/risale/a/book.json"_s), "{}");
        const QByteArray ilk = kulliyatParmakIzi(d.path());
        QVERIFY(ilk.endsWith("|" KELAM_SURUM));
        QCOMPARE(ilk.split('|').value(1), QByteArray("2"));   // dosya sayısı
        QCOMPARE(kulliyatParmakIzi(d.path()), ilk);           // belirlenimci
        dosyaYaz(d.filePath(u"corpus/risale/a/book.json"_s), "{ }");   // boy değişti
        QVERIFY(kulliyatParmakIzi(d.path()) != ilk);
        const QByteArray ikinci = kulliyatParmakIzi(d.path());
        dosyaYaz(d.filePath(u"disarida.txt"_s), "x");          // corpus/ dışı sayılmaz
        QCOMPARE(kulliyatParmakIzi(d.path()), ikinci);
    }

    // ---- kurma ----

    void test_sozler_sayilari()
    {
        // Aşama 0 ve Görev 2 Step 0 (kelam-anytype-deneme yerel-basarim, 2026-12-20): 36 bölüm, 56 505 parça, 11 718 kelime.
        QCOMPARE(kulliyat_->bolumler(*kulliyat_->kitap(SOZLER)).size(), 36);
        QCOMPARE(sozler().kelimeSayisi(), 11718);
        QCOMPARE(sozler().parcaSayisi(), 56505);
        QCOMPARE(sozler().anahtarlar().size(), 11718);
        QVERIFY(!sozler().eksik());
        // Sözler dizininin tam özeti (biçim: ozet()); kural ya da sıra kayarsa Android fikstürü yeniden üretilmeden düşer.
        QCOMPARE(ozet(sozler()), QByteArray(SOZLER_OZETI));
    }

    void test_anlam_sirasi()
    {
        const Beklenen b = sozleriTara(*kulliyat_);
        QCOMPARE(b.parca, sozler().parcaSayisi());
        int cok = 0, esit = 0;
        qint64 toplam = 0;
        for (const auto& [anahtar, beklenen] : b.anlamlar) {
            const QList<AnlamSayisi> l = sozler().anlamlar(anahtar);
            QCOMPARE(l.size(), qsizetype(beklenen.size()));
            for (int i = 0; i < l.size(); ++i) {
                QCOMPARE(l[i].sayi, beklenen.at(l[i].anlam));
                QCOMPARE(l[i].anlam, l[i].anlam.trimmed());
                QVERIFY(!l[i].anlam.isEmpty());
                toplam += l[i].sayi;
                if (i > 0) {
                    // sayı azalan; eşitlikte UTF-16 birim sırası (Collator'sız, Android eşiyle aynı)
                    QVERIFY2(l[i - 1].sayi > l[i].sayi || (l[i - 1].sayi == l[i].sayi && l[i - 1].anlam < l[i].anlam),
                             qPrintable(anahtar));
                    if (l[i - 1].sayi == l[i].sayi)
                        ++esit;
                }
            }
            if (l.size() > 1)
                ++cok;
        }
        QCOMPARE(toplam, qint64(sozler().parcaSayisi()));
        QVERIFY(cok > 100);   // birden çok yazılışlı kelimeler var
        QVERIFY(esit > 0);    // eşit sayılı anlamlar da (eşitlik kuralı sınandı)
        QVERIFY(sozler().anlamlar(u"yok-boyle-bir-kelime"_s).isEmpty());
        QVERIFY(sozler().gectigiBolumler(u"yok-boyle-bir-kelime"_s).isEmpty());
        const QStringList a = sozler().anahtarlar();
        QVERIFY(std::is_sorted(a.begin(), a.end()));
    }

    void test_gectigi_bolumler()
    {
        const Beklenen b = sozleriTara(*kulliyat_);
        QCOMPARE(qsizetype(b.bolumler.size()), qsizetype(sozler().kelimeSayisi()));
        int cokBolumlu = 0;
        for (const auto& [anahtar, beklenen] : b.bolumler) {
            const QList<KitapBolumu> l = sozler().gectigiBolumler(anahtar);
            QCOMPARE(l.size(), qsizetype(beklenen.size()));   // tekil
            auto it = beklenen.begin();
            for (int i = 0; i < l.size(); ++i, ++it) {
                QCOMPARE(l[i].kitap, SOZLER);   // Okur bookId'si (okunan_bolum ile aynı)
                QCOMPARE(l[i].bolum, *it);      // sıralı ve her girdinin bölümü anahtarı içeriyor
            }
            if (l.size() > 1)
                ++cokBolumlu;
        }
        QVERIFY(cokBolumlu > 1000);
    }

    void test_yalniz_bolumler()
    {
        const QList<KitapBolumu> yalniz{{SOZLER, 2}, {SOZLER, 0}, {SOZLER, 0}, {u"yok:boyle:kitap"_s, 1}, {SOZLER, 999}};
        const auto h = HerkulAnlamlari::kur(*kulliyat_, &yalniz);
        QVERIFY(h);
        QVERIFY(h->kelimeSayisi() > 0);
        QVERIFY(h->kelimeSayisi() < sozler().kelimeSayisi());
        for (const QString& a : h->anahtarlar())
            for (const KitapBolumu& kb : h->gectigiBolumler(a))
                QVERIFY(kb.kitap == SOZLER && (kb.bolum == 0 || kb.bolum == 2));
        const QList<KitapBolumu> bos;
        const auto hic = HerkulAnlamlari::kur(*kulliyat_, &bos);
        QVERIFY(hic);
        QCOMPARE(hic->kelimeSayisi(), 0);
        QCOMPARE(hic->parcaSayisi(), 0);
    }

    // ---- önbellek ----

    void test_onbellek_gidis_donus()
    {
        QTemporaryDir d;
        QVERIFY(d.isValid());
        const QString dosya = d.filePath(u"alt/herkul-anlamlari-v1.bin"_s);   // dizin yoksa açılır
        QVERIFY(sozler().kaydet(dosya, "parmak-izi-1"));
        const auto y = HerkulAnlamlari::yukle(dosya, "parmak-izi-1");
        QVERIFY(y);
        QCOMPARE(y->kelimeSayisi(), sozler().kelimeSayisi());
        QCOMPARE(y->parcaSayisi(), sozler().parcaSayisi());
        QCOMPARE(y->anahtarlar(), sozler().anahtarlar());
        QCOMPARE(ozet(*y), ozet(sozler()));
        const QString k = sozler().anahtarlar().value(100);
        QCOMPARE(y->anlamlar(k), sozler().anlamlar(k));
        QCOMPARE(y->gectigiBolumler(k), sozler().gectigiBolumler(k));
        // QSaveFile'ın geçici dosyası kalmadı: dizinde yalnız asıl dosya.
        QCOMPARE(QDir(d.filePath(u"alt"_s)).entryList(QDir::Files | QDir::Hidden | QDir::NoDotAndDotDot),
                 QStringList{u"herkul-anlamlari-v1.bin"_s});
    }

    void test_parmak_izi_degisirse_yok_sayilir()
    {
        QTemporaryDir d;
        QVERIFY(d.isValid());
        const QString dosya = d.filePath(u"h.bin"_s);
        QVERIFY(sozler().kaydet(dosya, "parmak-izi-1"));
        QVERIFY(!HerkulAnlamlari::yukle(dosya, "parmak-izi-2"));
        QVERIFY(!HerkulAnlamlari::yukle(dosya, {}));
        QVERIFY(HerkulAnlamlari::yukle(dosya, "parmak-izi-1"));
    }

    void test_bozuk_dosya()
    {
        QTemporaryDir d;
        QVERIFY(d.isValid());
        const QString dosya = d.filePath(u"h.bin"_s);
        QVERIFY(!HerkulAnlamlari::yukle(dosya, "p"));   // dosya yok
        QVERIFY(sozler().kaydet(dosya, "p"));
        const QByteArray tam = dosyaOku(dosya);
        QVERIFY(tam.size() > 1000);
        // Kesik dosyalar: çökme yok, nullopt.
        for (const qsizetype boy : {qsizetype(0), qsizetype(3), qsizetype(10), qsizetype(40), tam.size() / 2,
                                    tam.size() - 100, tam.size() - 1}) {
            dosyaYaz(dosya, tam.left(boy));
            QVERIFY2(!HerkulAnlamlari::yukle(dosya, "p"), qPrintable(QString::number(boy)));
        }
        // Gövdede tek bayt değişti; sona çöp eklendi; başlık bozuk.
        for (const qsizetype konum : {tam.size() / 3, tam.size() - 30}) {
            QByteArray b = tam;
            b[konum] = char(b[konum] ^ 0x5A);
            dosyaYaz(dosya, b);
            QVERIFY2(!HerkulAnlamlari::yukle(dosya, "p"), qPrintable(QString::number(konum)));
        }
        dosyaYaz(dosya, tam + "fazla");
        QVERIFY(!HerkulAnlamlari::yukle(dosya, "p"));
        QByteArray im = tam;
        im[0] = 'X';
        dosyaYaz(dosya, im);
        QVERIFY(!HerkulAnlamlari::yukle(dosya, "p"));
        // Dev boy bildiren başlık (bit kayması): boy dosyanın kalanından büyük, bellek ayırmadan reddedilir. Önce iz boyu,
        // sonra geçerli izden sonra gövde boyu.
        dosyaYaz(dosya, QByteArray::fromHex("4f4b4841000000017fffffff70"));
        QVERIFY(!HerkulAnlamlari::yukle(dosya, "p"));
        dosyaYaz(dosya, QByteArray::fromHex("4f4b48410000000100000001707fffffff00"));
        QVERIFY(!HerkulAnlamlari::yukle(dosya, "p"));
        dosyaYaz(dosya, tam);
        QVERIFY(HerkulAnlamlari::yukle(dosya, "p"));   // sağlamı yine okunur
    }

    void test_durdurulan_kurma_nullopt()
    {
        const std::atomic_bool dur{true};
        QVERIFY(!HerkulAnlamlari::kur(*kulliyat_, nullptr, &dur));
        const QList<KitapBolumu> yalniz = sozlerBolumleri(*kulliyat_);
        QVERIFY(!HerkulAnlamlari::kur(*kulliyat_, &yalniz, &dur));
        // Kurma sürerken gelen dur da keser (bölüm arasında).
        std::atomic_bool sonra{false};
        std::unique_ptr<QThread> durdurucu(QThread::create([&sonra] {
            QThread::msleep(30);
            sonra = true;
        }));
        durdurucu->start();
        QElapsedTimer t;
        t.start();
        QVERIFY(!HerkulAnlamlari::kur(*kulliyat_, nullptr, &sonra));
        durdurucu->wait();
        QVERIFY2(t.elapsed() < 5000, qPrintable(QString::number(t.elapsed())));
    }

    // ---- depo (C5) ----

    // I1: okunamayan bölüm atlanır ama dizin eksik sayılır ve kaydedilemez.
    void test_eksik_kurma()
    {
        QTemporaryDir d;
        QVERIFY(d.isValid());
        eksikKulliyatKur(d.path());
        const Kulliyat k(d.path());
        const auto h = HerkulAnlamlari::kur(k);
        QVERIFY(h);
        QVERIFY(h->eksik());
        QCOMPARE(h->atlananBolum(), 1);
        QCOMPARE(h->anlamlar(u"ünsiyet"_s), (QList<AnlamSayisi>{{u"dostluk"_s, 2}}));   // sağlam kitap okundu
        QVERIFY(h->anlamlar(u"tefekkür"_s).isEmpty());
        QVERIFY(!h->kaydet(d.filePath(u"h.bin"_s), "p"));
        QVERIFY(!QFile::exists(d.filePath(u"h.bin"_s)));
        dosyaYaz(d.filePath(u"corpus/risale/bozuk/chunks/0001.json"_s), ONARILMIS_PARCA);
        const Kulliyat onarilmis(d.path());
        const auto tam = HerkulAnlamlari::kur(onarilmis);
        QVERIFY(tam && !tam->eksik());
        QCOMPARE(tam->atlananBolum(), 0);
        QCOMPARE(tam->gectigiBolumler(u"tefekkür"_s), (QList<KitapBolumu>{{u"herkul:risale:bozuk"_s, 0}}));
        QVERIFY(tam->kaydet(d.filePath(u"h.bin"_s), "p"));
    }

    // I1 + M2: depo eksik dizini vermez (kelime_sayfasi ertelenir) ve kaydetmez; başarısız kurma beklemeyle yeniden denenir.
    void test_depo_eksik_dizini_kaydetmez()
    {
        QTemporaryDir d;
        QVERIFY(d.isValid());
        const QString kok = d.filePath(u"herkul"_s);
        eksikKulliyatKur(kok);
        const QString dosya = d.filePath(u"onbellek/h.bin"_s);
        HerkulAnlamDeposu depo([kok] { return std::make_shared<const Kulliyat>(kok); }, dosya);
        depo.sinamaYenidenDeneme(60'000, 60'000);
        QVERIFY(!depo.al());
        QTRY_VERIFY_WITH_TIMEOUT(!depo.sinamaCalisiyor(), 30000);
        QVERIFY(!depo.al());   // eksik: hazır sayılmaz; bekleme dolmadan yeni kurma da yok
        QCOMPARE(depo.sinamaIsSayisi(), 1);
        QCOMPARE(depo.sinamaKurmaSayisi(), 1);
        QVERIFY(!QFile::exists(dosya));
        // Külliyat onarıldı, bekleme kısa: sonraki al() yeniden kurar, bu kez tamam ve kaydedilir.
        dosyaYaz(kok + u"/corpus/risale/bozuk/chunks/0001.json"_s, ONARILMIS_PARCA);
        depo.sinamaYenidenDeneme(0, 0);
        QTRY_VERIFY_WITH_TIMEOUT(depo.al() != nullptr, 30000);
        QCOMPARE(depo.sinamaIsSayisi(), 2);
        QVERIFY(!depo.al()->eksik());
        QVERIFY(QFile::exists(dosya));
    }

    // M2/M8/M10: külliyat okunamıyor (ya da fabrika boş döndü): başarısız, beklemeyle yeniden denenir.
    void test_depo_basarisiz_kurma_yeniden_dener()
    {
        QTemporaryDir d;
        QVERIFY(d.isValid());
        const QString kok = d.filePath(u"herkul"_s);   // önce yok
        auto bos = std::make_shared<std::atomic_bool>(true);
        HerkulAnlamDeposu depo([kok, bos] {
            return *bos ? std::shared_ptr<const Kulliyat>() : std::make_shared<const Kulliyat>(kok);
        }, d.filePath(u"h.bin"_s));
        depo.sinamaYenidenDeneme(60'000, 60'000);
        QVERIFY(!depo.al());   // fabrika boş: çökmez
        QTRY_VERIFY_WITH_TIMEOUT(!depo.sinamaCalisiyor(), 30000);
        QVERIFY(!depo.al());
        QCOMPARE(depo.sinamaIsSayisi(), 1);   // bekleme sürüyor
        *bos = false;                          // kök hâlâ yok: kitaplar() fırlatır
        depo.sinamaYenidenDeneme(0, 0);
        QVERIFY(!depo.al());
        QTRY_VERIFY_WITH_TIMEOUT(!depo.sinamaCalisiyor(), 30000);
        QCOMPARE(depo.sinamaIsSayisi(), 2);
        eksikKulliyatKur(kok);
        dosyaYaz(kok + u"/corpus/risale/bozuk/chunks/0001.json"_s, ONARILMIS_PARCA);
        QTRY_VERIFY_WITH_TIMEOUT(depo.al() != nullptr, 30000);
        QCOMPARE(depo.sinamaIsSayisi(), 3);
    }

    void test_depo_hazir_degilken_null()
    {
        QTemporaryDir d;
        QVERIFY(d.isValid());
        const QString kok = d.filePath(u"herkul"_s);
        QVERIFY(kucukKulliyatKur(kok));
        const QString dosya = d.filePath(u"onbellek/herkul-anlamlari-v1.bin"_s);
        auto fabrika = std::make_shared<std::atomic<int>>(0);
        auto kulliyat = [kok, fabrika] {
            ++*fabrika;
            return std::make_shared<const Kulliyat>(kok);
        };
        std::shared_ptr<const HerkulAnlamlari> ilk;
        {
            HerkulAnlamDeposu depo(kulliyat, dosya);
            QVERIFY(!depo.al());   // ilk çağrı: hazır değil, kurma başlar
            QVERIFY(!depo.al());   // kurma sürerken ikinci kurma başlamaz
            QTRY_VERIFY_WITH_TIMEOUT(depo.al() != nullptr, 60000);
            ilk = depo.al();
            QCOMPARE(depo.al(), ilk);   // hazır: aynı dizin, yeni kurma yok
            QCOMPARE(depo.sinamaKurmaSayisi(), 1);
            QCOMPARE(depo.sinamaIsSayisi(), 1);
            QVERIFY(!depo.sinamaOnbellektenYuklendi());
            QCOMPARE(fabrika->load(), 1);
            QCOMPARE(ilk->kelimeSayisi(), sozler().kelimeSayisi());
            QCOMPARE(ozet(*ilk), ozet(sozler()));
            QVERIFY(QFile::exists(dosya));   // kaydedildi
        }
        {
            HerkulAnlamDeposu depo(kulliyat, dosya);   // ikinci açılış: önbellekten, kurmasız
            QVERIFY(!depo.al());
            QTRY_VERIFY_WITH_TIMEOUT(depo.al() != nullptr, 60000);
            QVERIFY(depo.sinamaOnbellektenYuklendi());
            QCOMPARE(depo.sinamaKurmaSayisi(), 0);
            QCOMPARE(ozet(*depo.al()), ozet(*ilk));
        }
        {
            // Külliyat değişti (parmak izi): önbellek yok sayılır, yeniden kurulur.
            dosyaYaz(kok + u"/corpus/books.json"_s, "[ ]");
            HerkulAnlamDeposu depo(kulliyat, dosya);
            QVERIFY(!depo.al());
            QTRY_VERIFY_WITH_TIMEOUT(depo.al() != nullptr, 60000);
            QVERIFY(!depo.sinamaOnbellektenYuklendi());
            QCOMPARE(depo.sinamaKurmaSayisi(), 1);
        }
        {
            // Durdurulan depo yeni kurma başlatmaz.
            HerkulAnlamDeposu depo(kulliyat, d.filePath(u"baska.bin"_s));
            depo.durdur();
            QVERIFY(!depo.al());
            QTest::qWait(100);
            QCOMPARE(depo.sinamaIsSayisi(), 0);
        }
    }

    // ---- yavaş ----

    void test_tum_kulliyat()
    {
        KELAM_YAVAS();
        const Kulliyat k(Kaynaklar::herkulKoku());
        const qint64 rssOnce = surecBellegi("VmRSS:");
        QElapsedTimer t;
        t.start();
        const auto h = HerkulAnlamlari::kur(k);
        const qint64 kurmaMs = t.restart();
        QVERIFY(h);
        const qint64 rssSonra = surecBellegi("VmRSS:"), tepe = surecBellegi("VmHWM:");
        QTemporaryDir d;
        QVERIFY(d.isValid());
        const QString dosya = d.filePath(u"herkul-anlamlari-v1.bin"_s);
        QVERIFY(h->kaydet(dosya, "p"));
        const qint64 kaydetMs = t.restart();
        const auto y = HerkulAnlamlari::yukle(dosya, "p");
        const qint64 yukleMs = t.restart();
        QVERIFY(y);
        const QByteArray o = ozet(*h);
        QVERIFY(!h->eksik());
        QCOMPARE(ozet(*y), o);
        qInfo().noquote() << u"Tüm külliyat: %1 kitap, kelime %2, parça %3; kurma %4 ms, kaydet %5 ms, yükle %6 ms, "
                             "dosya %7 KB; RSS %8 → %9 MB, tepe %10 MB; özet %11"_s
                                 .arg(k.kitaplar().size()).arg(h->kelimeSayisi()).arg(h->parcaSayisi())
                                 .arg(kurmaMs).arg(kaydetMs).arg(yukleMs).arg(QFileInfo(dosya).size() / 1024)
                                 .arg(rssOnce / 1024).arg(rssSonra / 1024).arg(tepe / 1024)
                                 .arg(QString::fromLatin1(o));
        // Ham JSON'un bağımsız taraması (2026-12-20): `anlam`'lı ve yazısı boş olmayan 404 634 parça. Ayrı kelime: katlanmış
        // anahtarla 36 502 (ölçüldü). Tasarım §6.3'teki 42.300 şapkayı koruyan anahtarın sayısıdır (küçük harfli yazılış
        // ≈ 41 900): bu dizinin anahtarı katliAnahtar olduğundan aralık ona göre.
        QCOMPARE(h->parcaSayisi(), 404634);
        QCOMPARE(o, QByteArray(TUM_OZET));
        QVERIFY2(h->kelimeSayisi() >= 35000 && h->kelimeSayisi() <= 38000, qPrintable(QString::number(h->kelimeSayisi())));
    }

    // Kurma sürerken servis iş parçacığı bloklanmaz: bir kitap_sayfasi işi biter, kapat() 10 sn içinde döner ve
    // durdurulan kurma önbellek yazmaz.
    void test_kurulum_servisi_bloklamaz()
    {
        KELAM_YAVAS();
        QTemporaryDir d;
        QVERIFY(d.isValid());
        AnytypeServisi::Ayar a;
        a.veriDizini = d.filePath(u"veri"_s);
        a.ag = anytype::AgKipi::YalnizYerel;
        a.otomatikBaslat = false;
        a.kendiliginden = false;
        a.oturumAcik = false;
        a.sirFabrikasi = [](const QString& vd) -> std::unique_ptr<SirDeposu> {
            return std::make_unique<DosyaSirDeposu>(QDir(vd).filePath(u"sirlar.json"_s));
        };
        const QString onbellek = d.filePath(u"onbellek/herkul-anlamlari-v1.bin"_s);
        a.herkulOnbellegi = onbellek;
        Calisan c(std::move(a));
        auto sayac = std::make_shared<std::atomic<int>>(0);
        c.servis->isleyiciEkle(KITAP_SAYFASI_ISI, [sayac](anytype::AnytypeIstemcisi&, const AnytypeIsi&, QString*) {
            ++*sayac;
            return true;
        });
        bool ilkBos = false;
        c.yurut([&] {
            c.servis->sinamaHazirYap();
            ilkBos = c.servis->herkulAnlamDeposu().al() == nullptr;   // kurma başlar
        });
        QVERIFY(ilkBos);
        QElapsedTimer t;
        t.start();
        AnytypeServisi* s = c.servis.get();
        QMetaObject::invokeMethod(s, [s] { s->isEkle(AnytypeIsi{KITAP_SAYFASI_ISI, SOZLER, {}}); }, Qt::QueuedConnection);
        QTRY_COMPARE_WITH_TIMEOUT(sayac->load(), 1, 5000);
        const qint64 isMs = t.elapsed();
        bool hala = false;
        c.yurut([&] { hala = c.servis->herkulAnlamDeposu().al() == nullptr && c.servis->herkulAnlamDeposu().sinamaCalisiyor(); });
        QVERIFY2(hala, "kurma iş bitmeden tamamlandı: sınama bir şey kanıtlamaz");
        QSignalSpy kapandi(s, &AnytypeServisi::kapatildi);
        t.restart();
        QMetaObject::invokeMethod(s, &AnytypeServisi::kapat, Qt::QueuedConnection);
        QVERIFY(kapandi.wait(10000));
        const qint64 kapatMs = t.elapsed();
        qInfo().noquote() << u"kurma sürerken iş %1 ms'de bitti; kapat() %2 ms"_s.arg(isMs).arg(kapatMs);
        QVERIFY(kapatMs < 10000);
        bool calisiyor = true;
        c.yurut([&] { calisiyor = c.servis->herkulAnlamDeposu().sinamaCalisiyor(); });
        QVERIFY(!calisiyor);
        QVERIFY(!QFile::exists(onbellek));   // yarım dizin kaydedilmedi
    }
};

QTEST_MAIN(HerkulAnlamlariSinamasi)
#include "tst_herkul_anlamlari.moc"

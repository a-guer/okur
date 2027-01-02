#include <QCryptographicHash>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QTemporaryDir>
#include <QtTest>

#include <algorithm>
#include <atomic>
#include <climits>
#include <functional>
#include <thread>

#include "cekirdek/Kaynaklar.h"
#include "cekirdek/kulliyat/Kulliyat.h"
#include "cekirdek/kulliyat/KitaplarimPaketi.h"
#include "cekirdek/kulliyat/SecimGosterimi.h"

using namespace kelam;
using namespace Qt::StringLiterals;

namespace {
const QString epubKimligi = QStringLiteral("u-b830f1d3c6061c7bceef78e4cd036205");
const QString metinKimligi = QStringLiteral("u-435a4425b1fe4c9fa0a42dd99a1a8b20");   // v1 ve v2'de aynı kimlik
const QString v2Kimligi = QStringLiteral("u-e3a00a1b3009423802bf8cd3c5057077");
// Ortak PDF fikstürü (paket v3; sunucunun `ornek.py`'si üretir): `kismi` (4 bölümün 1. ve 3.'sü hazır), `tam`, `taranmis`.
const QString pdfKimligi = QStringLiteral("u-2d011e5ceabbfd3e957e505227f3a535");
const QString taranmisKimligi = QStringLiteral("u-2dae48907107d6bc4d2ee0614e7de53e");

QString v2Fikstur()
{
    return qEnvironmentVariable("KELAM_DEPO_KOKU") + QStringLiteral("/app/src/test/resources/kitaplarim");
}

QString fikstur()
{
    return v2Fikstur() + QStringLiteral("/v1");
}

QString sha256(const QString& metin)
{
    return QString::fromLatin1(QCryptographicHash::hash(metin.toUtf8(), QCryptographicHash::Sha256).toHex());
}

QByteArray oku(const QString& yol)
{
    QFile d(yol);
    return d.open(QIODevice::ReadOnly) ? d.readAll() : QByteArray();
}

void yaz(const QString& yol, const QByteArray& veri)
{
    QFile d(yol);
    QVERIFY2(d.open(QIODevice::WriteOnly | QIODevice::Truncate), qPrintable(yol));
    d.write(veri);
}

bool klasorKopyala(const QString& kaynak, const QString& hedef)
{
    QDir().mkpath(hedef);
    const QDir k(kaynak);
    for (const QFileInfo& f : k.entryInfoList(QDir::Files | QDir::Dirs | QDir::NoDotAndDotDot)) {
        const QString h = hedef + u'/' + f.fileName();
        if (f.isDir() ? !klasorKopyala(f.filePath(), h) : !QFile::copy(f.filePath(), h))
            return false;
    }
    return true;
}

// Bölümdeki bloğun paketteki kimliğiyle kendisi.
const Blok* blokBul(const Bolum& b, const QString& kimlik)
{
    for (const Sayfa& s : b.sayfalar)
        for (const Blok& blok : s.bloklar)
            if (blok.kimlik == kimlik)
                return &blok;
    return nullptr;
}

QJsonObject metaOku(const QString& yol)
{
    return QJsonDocument::fromJson(oku(yol)).object();
}

QString pdfAgaci(const QString& agac)
{
    return v2Fikstur() + QStringLiteral("/pdf/") + agac;
}

QString pdfAgacKimligi(const QString& agac)
{
    return agac == u"taranmis" ? taranmisKimligi : pdfKimligi;
}

// Bölümün sayfa işaretleri, okuma sırasıyla.
QList<const Blok*> sayfaIsaretleri(const Bolum& b)
{
    QList<const Blok*> l;
    for (const Sayfa& s : b.sayfalar)
        for (const Blok& blok : s.bloklar)
            if (blok.tur == BlokTuru::SayfaIsareti)
                l << &blok;
    return l;
}
} // namespace

class TstKitaplarimKulliyat : public QObject {
    Q_OBJECT
    QTemporaryDir m_kok;   // her sınama için temiz kopya (init)
    QString kitaplarim() const { return m_kok.path() + QStringLiteral("/kitaplarim"); }
    Kulliyat nesne() const { return Kulliyat(Kaynaklar::herkulKoku(), kitaplarim()); }
    Bolum v2Bolumu(int sira) const
    {
        const Kulliyat k = nesne();
        return k.bolum(*k.kitap(v2Kimligi), sira);
    }
    void v2Degistir(const QString& goreli, const QByteArray& aranan, const QByteArray& yeni) const
    {
        const QString yol = kitaplarim() + u'/' + v2Kimligi + u'/' + goreli;
        const QByteArray j = oku(yol);
        QVERIFY2(j.contains(aranan), aranan.constData());
        yaz(yol, QByteArray(j).replace(aranan, yeni));
    }
    // PDF fikstürünün `agac` ağacındaki paketi köke kopyalar (önceki kopyanın yerine).
    bool pdfKopyala(const QString& agac) const
    {
        const QString kimlik = pdfAgacKimligi(agac);
        QDir(kitaplarim() + u'/' + kimlik).removeRecursively();
        return klasorKopyala(pdfAgaci(agac) + u'/' + kimlik, kitaplarim() + u'/' + kimlik);
    }
    // Kurulu paketin book.json meta'sını değiştirir.
    void metaDegistir(const QString& kimlik, const std::function<void(QJsonObject&)>& degistir) const
    {
        const QString yol = kitaplarim() + u'/' + kimlik + u"/book.json"_s;
        QJsonObject belge = metaOku(yol);
        QJsonObject meta = belge.value(u"meta").toObject();
        degistir(meta);
        belge.insert(u"meta"_s, meta);
        yaz(yol, QJsonDocument(belge).toJson(QJsonDocument::Compact));
    }

private slots:
    void init()
    {
        QVERIFY(m_kok.isValid());
        QDir(kitaplarim()).removeRecursively();
        for (const QString& k : {epubKimligi, metinKimligi})
            QVERIFY(klasorKopyala(fikstur() + u'/' + k, kitaplarim() + u'/' + k));
        QVERIFY(klasorKopyala(v2Fikstur() + u'/' + v2Kimligi, kitaplarim() + u'/' + v2Kimligi));
    }

    void kitap_kimligi_cozulur();
    void bolum_metni_sunucu_ozetiyle_ayni();
    void egik_ve_satir_sonu();
    void sayfa_numarasi_yok();
    void paket_denetimi();
    void unut_sonrasi_yeniden_okur();
    void okunurken_tasinan_kitap_yok_sayilir();
    void baslik_kayittan_gelir();
    void parca_yolu_paketten_cikamaz();
    void ozetsiz_ya_da_bolumsuz_paket_tamam_degil();
    void goreli_kok_calisir();
    void arapca_agirlikli_kitap();
    void v2_bolum_metni_sunucu_ozetiyle_ayni();
    void v1_paketi_de_acilir();
    void resim_blogu();
    void tablo_blogu();
    void liste_alinti_altyazi();
    void baglanti_ve_sayfa_isareti();
    void bicim_4_guncelle();
    void bicim_2_acilir();
    void v3_bolum_metni_sunucu_ozetiyle_ayni();
    void bekleyen_bolum();
    void sayfa_isareti_alanlari();
    void kaynak_sayfa_bulunur();
    void pdf_bilgisi();
    void buyume_kurali();
    void baslik_ustunlugu();
    void bilinmeyen_alanlar_yok_sayilir();
    void bozuk_degerler_izgaradan_tasmaz();
    void sinir_disi_degerler_kirpilir();
    void bilinmeyen_hiza_varsayilana_duser();
    void bmp_disi_karakter_ofsetleri_bozmaz();
    void bilinmeyen_turlu_blok_metne_girer();
    void bicim_surumu_okunamazsa_eksik();
    void varlik_yolu_dogrulanir();
    void varlik_bagi_izlenmez();
    void varlik_klasor_oneki();
    void risale_v2_alanlarini_okumaz();
    void buyuk_parca_suresi();
    void secim_gosterimi_hucre_ve_blok_ayraci();
    void secim_gosterimi_bosluk_ve_sinirlar();
    void secim_ortusur_unicode_boslugu_yok_sayar();
};

void TstKitaplarimKulliyat::kitap_kimligi_cozulur()
{
    const Kulliyat k = nesne();
    const int once = k.kitaplar().size();
    const auto kitap = k.kitap(epubKimligi);
    QVERIFY(kitap.has_value());
    QCOMPARE(kitap->kimlik, epubKimligi);
    QCOMPARE(kitap->koleksiyon, QStringLiteral("kitaplarim"));
    QCOMPARE(kitap->slug, epubKimligi);
    QCOMPARE(kitap->baslik, QStringLiteral("Örnek Kitap"));
    QCOMPARE(kitap->yazar, QStringLiteral("Örnek Yazar"));
    QCOMPARE(kitap->kaynak, kitaplarim() + u'/' + epubKimligi + QStringLiteral("/book.json"));
    QVERIFY(kitap->bicim == Bicim::Kitaplarim);

    const QString yok = QStringLiteral("u-") + QString(32, u'0');
    QVERIFY(!k.kitap(yok).has_value());
    QVERIFY(klasorKopyala(kitaplarim() + u'/' + epubKimligi, kitaplarim() + u'/' + yok));
    QVERIFY(k.kitap(yok).has_value());   // olumsuz sonuç saklanmadı
    QVERIFY(!k.kitap(QStringLiteral("u-../../etc")).has_value());
    QVERIFY(!k.kitap(QStringLiteral("u-ABCDEF0123456789abcdef0123456789")).has_value());
    QVERIFY(klasorKopyala(kitaplarim() + u'/' + epubKimligi, kitaplarim() + u'/' + yok + u'\n'));
    QVERIFY(!k.kitap(yok + u'\n').has_value());   // sondaki satır sonu kabul edilmez
    QCOMPARE(k.kitaplar().size(), once);
    for (const Raf& r : k.raflar())
        for (const KitapBilgisi& b : r.kitaplar)
            QVERIFY(b.bicim != Bicim::Kitaplarim);
}

void TstKitaplarimKulliyat::bolum_metni_sunucu_ozetiyle_ayni()
{
    const Kulliyat k = nesne();
    for (const QString& kimlik : {epubKimligi, metinKimligi}) {
        const auto kitap = k.kitap(kimlik);
        QVERIFY(kitap.has_value());
        const QJsonArray ozetler = metaOku(kitap->kaynak).value(u"meta").toObject().value(u"metinOzetleri").toArray();
        const auto bolumler = k.bolumler(*kitap);
        QVERIFY(!ozetler.isEmpty());
        QCOMPARE(bolumler.size(), ozetler.size());
        for (int i = 0; i < bolumler.size(); ++i)
            QCOMPARE(sha256(k.bolum(*kitap, i).metin), ozetler[i].toString());
    }
}

void TstKitaplarimKulliyat::egik_ve_satir_sonu()
{
    const Kulliyat k = nesne();
    const auto kitap = *k.kitap(epubKimligi);
    const Bolum b0 = k.bolum(kitap, 0);
    bool egik = false, satirSonu = false;
    for (const Sayfa& s : b0.sayfalar)
        for (const Blok& blok : s.bloklar)
            for (const Parca& p : blok.parcalar) {
                if (p.egik) {
                    egik = true;
                    QCOMPARE(p.metin, QStringLiteral("eğik söz"));
                }
                if (p.tur == ParcaTuru::SatirSonu) {
                    satirSonu = true;
                    QVERIFY(p.metin.isEmpty());
                }
                if (p.tur != ParcaTuru::SatirSonu)
                    QCOMPARE(b0.metin.mid(p.bas, p.metin.size()), p.metin);
            }
    QVERIFY(egik);
    QVERIFY(satirSonu);
    QVERIFY(!b0.metin.contains(u'\n'));

    bool arapca = false;
    for (const Sayfa& s : k.bolum(kitap, 1).sayfalar)
        for (const Blok& blok : s.bloklar)
            arapca = arapca || blok.tur == BlokTuru::Arapca;
    QVERIFY(arapca);
}

void TstKitaplarimKulliyat::sayfa_numarasi_yok()
{
    const Kulliyat k = nesne();
    for (const QString& kimlik : {epubKimligi, metinKimligi}) {
        const auto kitap = *k.kitap(kimlik);
        const auto bolumler = k.bolumler(kitap);
        const auto icindekiler = k.icindekiler(kitap);
        QCOMPARE(icindekiler.size(), bolumler.size());
        for (int i = 0; i < bolumler.size(); ++i) {
            QVERIFY(bolumler[i].sayfaNolari.isEmpty());
            QVERIFY(!icindekiler[i].sayfaNo.has_value());
            QCOMPARE(icindekiler[i].baslik, bolumler[i].baslik);
            const Bolum b = k.bolum(kitap, i);
            QVERIFY(!b.sayfalar.isEmpty());
            for (const Sayfa& s : b.sayfalar)
                QVERIFY(!s.no.has_value());
        }
    }
    QCOMPARE(k.kapakYolu(*k.kitap(epubKimligi)), QString());
}

void TstKitaplarimKulliyat::paket_denetimi()
{
    const Kulliyat k = nesne();
    QString ayrinti;
    QVERIFY(kitaplarimPaketiniDenetle(k, epubKimligi, &ayrinti) == PaketDenetimi::Tamam);
    QVERIFY(kitaplarimPaketiniDenetle(k, metinKimligi) == PaketDenetimi::Tamam);
    QVERIFY(kitaplarimPaketiniDenetle(k, QStringLiteral("u-") + QString(32, u'0')) == PaketDenetimi::Eksik);

    const QString kitapJson = kitaplarim() + u'/' + epubKimligi + QStringLiteral("/book.json");
    const QString yeniSurum = kitaplarim() + QStringLiteral("/u-") + QString(32, u'1');
    const QString bozuk = kitaplarim() + QStringLiteral("/u-") + QString(32, u'2');
    const QString eksik = kitaplarim() + QStringLiteral("/u-") + QString(32, u'3');
    for (const QString& h : {yeniSurum, bozuk, eksik})
        QVERIFY(klasorKopyala(kitaplarim() + u'/' + epubKimligi, h));

    QByteArray j = oku(kitapJson);
    QVERIFY(j.contains("\"bicimSurumu\":1"));
    yaz(yeniSurum + QStringLiteral("/book.json"), QByteArray(j).replace("\"bicimSurumu\":1", "\"bicimSurumu\":4"));
    QVERIFY(kitaplarimPaketiniDenetle(k, QFileInfo(yeniSurum).fileName()) == PaketDenetimi::YeniSurumGerekli);

    QByteArray c = oku(bozuk + QStringLiteral("/chunks/1-3.json"));
    QVERIFY(c.contains("Tablodan"));
    yaz(bozuk + QStringLiteral("/chunks/1-3.json"), QByteArray(c).replace("Tablodan", "Tabloden"));
    QVERIFY(kitaplarimPaketiniDenetle(k, QFileInfo(bozuk).fileName(), &ayrinti) == PaketDenetimi::MetinUyusmuyor);
    QVERIFY(!ayrinti.isEmpty());

    QVERIFY(QFile::remove(eksik + QStringLiteral("/chunks/1-3.json")));
    QVERIFY(kitaplarimPaketiniDenetle(k, QFileInfo(eksik).fileName(), &ayrinti) == PaketDenetimi::Eksik);
    QVERIFY(!ayrinti.isEmpty());
}

void TstKitaplarimKulliyat::unut_sonrasi_yeniden_okur()
{
    const Kulliyat k = nesne();
    QCOMPARE(k.kitap(epubKimligi)->baslik, QStringLiteral("Örnek Kitap"));
    const QString yol = kitaplarim() + u'/' + epubKimligi + QStringLiteral("/book.json");
    yaz(yol, oku(yol).replace("Örnek Kitap", "Yeni Başlık"));
    QCOMPARE(k.kitap(epubKimligi)->baslik, QStringLiteral("Örnek Kitap"));   // önbellekten
    k.kitaplarimUnut(epubKimligi);
    QCOMPARE(k.kitap(epubKimligi)->baslik, QStringLiteral("Yeni Başlık"));
}

// Hesap değişince paket kenara taşınır (KitapServisi, kendi iş parçacığı); o anda sorulan kitap ya vardır ya yoktur, fırlatmaz.
void TstKitaplarimKulliyat::okunurken_tasinan_kitap_yok_sayilir()
{
    QTemporaryDir gecici;
    const QString klasor = gecici.filePath(epubKimligi), kenar = gecici.filePath(u"kenar"_s);
    QVERIFY(klasorKopyala(fikstur() + u'/' + epubKimligi, klasor));
    const Kulliyat k(Kaynaklar::herkulKoku(), gecici.path());
    for (int tur = 0; tur < 300; ++tur) {
        QVERIFY(k.kitap(epubKimligi));
        std::atomic<bool> basla{false};
        std::thread tasiyan([&] {
            while (!basla) { }
            QDir().rename(klasor, kenar);
        });
        QString hata;
        try {
            do {
                k.kitaplarimUnut(epubKimligi);   // her soru dosyayı açar
                basla = true;
            } while (k.kitap(epubKimligi));
        } catch (const KulliyatHatasi& h) {
            hata = QString::fromUtf8(h.what());
        }
        basla = true;
        tasiyan.join();
        QCOMPARE(hata, QString());
        QVERIFY(QDir().rename(kenar, klasor));
    }
}

// Paket aynı dosyayı ekleyen herkesle ortaktır: görünen ad kullanıcının kendi kaydınınkidir.
void TstKitaplarimKulliyat::baslik_kayittan_gelir()
{
    const Kulliyat k = nesne();
    const QString paketYazari = k.kitap(epubKimligi)->yazar;
    k.kitaplarimBasliklariAyarla({{epubKimligi, {u"Benim Adım"_s, u"Yazarım"_s}}, {metinKimligi, {QString(), u"Y"_s}}});
    QCOMPARE(k.kitap(epubKimligi)->baslik, u"Benim Adım"_s);   // paket önbellekteyken de
    QCOMPARE(k.kitap(epubKimligi)->yazar, u"Yazarım"_s);
    QCOMPARE(k.kitap(v2Kimligi)->baslik, nesne().kitap(v2Kimligi)->baslik);           // listede yok
    QCOMPARE(k.kitap(metinKimligi)->baslik, nesne().kitap(metinKimligi)->baslik);     // kaydın başlığı boş
    k.kitaplarimBasliklariAyarla({});
    QCOMPARE(k.kitap(epubKimligi)->baslik, u"Örnek Kitap"_s);
    QCOMPARE(k.kitap(epubKimligi)->yazar, paketYazari);
}

void TstKitaplarimKulliyat::parca_yolu_paketten_cikamaz()
{
    const QString yol = kitaplarim() + u'/' + epubKimligi + QStringLiteral("/book.json");
    QVERIFY(oku(yol).contains("\"path\":\"chunks/1-3.json\""));
    // Paket dışında geçerli bir parça dosyası.
    QVERIFY(QFile::copy(kitaplarim() + u'/' + epubKimligi + QStringLiteral("/chunks/1-3.json"),
                        m_kok.path() + QStringLiteral("/disarda.json")));
    for (const char* kotu : {"../../disarda.json", "/etc/passwd", "chunks\\\\1-3.json", "chunks/../chunks/1-3.json"}) {
        yaz(yol, oku(yol).replace("\"path\":\"chunks/1-3.json\"", QByteArray("\"path\":\"") + kotu + "\""));
        const Kulliyat k = nesne();
        const auto kitap = k.kitap(epubKimligi);
        QVERIFY(kitap);
        QVERIFY2(PaketDenetimi::Tamam != kitaplarimPaketiniDenetle(k, epubKimligi), kotu);
        yaz(yol, oku(yol).replace(QByteArray("\"path\":\"") + kotu + "\"", "\"path\":\"chunks/1-3.json\""));
    }
}

void TstKitaplarimKulliyat::ozetsiz_ya_da_bolumsuz_paket_tamam_degil()
{
    const QString yol = kitaplarim() + u'/' + epubKimligi + QStringLiteral("/book.json");
    QByteArray j = oku(yol);
    QJsonObject kok = QJsonDocument::fromJson(j).object();
    QJsonObject meta = kok.value(u"meta").toObject();
    meta.remove(u"metinOzetleri");
    kok.insert(u"meta"_s, meta);
    yaz(yol, QJsonDocument(kok).toJson(QJsonDocument::Compact));
    QString ayrinti;
    QVERIFY(kitaplarimPaketiniDenetle(nesne(), epubKimligi, &ayrinti) != PaketDenetimi::Tamam);
    QVERIFY(!ayrinti.isEmpty());
}

void TstKitaplarimKulliyat::goreli_kok_calisir()
{
    const QString eski = QDir::currentPath();
    QVERIFY(QDir::setCurrent(m_kok.path()));
    const Kulliyat k(Kaynaklar::herkulKoku(), QStringLiteral("kitaplarim"));
    const auto kitap = k.kitap(epubKimligi);
    QVERIFY(kitap);
    QVERIFY(!k.bolumler(*kitap).isEmpty());
    QVERIFY(QDir::setCurrent(eski));
}

// K17: harflerinin en az %60'ı Arap harfi olan kitapta Arapça gövdedir (kırmızı değil). Ölçü kitabın tamamınındır:
// bölümden bölüme değişmez; paket denetimi ölçtüğünden kitap açılırken ek dosya okunmaz.
void TstKitaplarimKulliyat::arapca_agirlikli_kitap()
{
    // Bölüm başına tek paragraf, parça dosyası başına bir bölüm.
    const auto paketYaz = [&](const QString& kimlik, const QStringList& bolumler) {
        const QString klasor = kitaplarim() + u'/' + kimlik;
        QVERIFY(QDir().mkpath(klasor + u"/chunks"_s));
        QJsonArray toc, sayfalar, parcalar, ozetler;
        for (int i = 0; i < bolumler.size(); ++i) {
            const QString yol = u"chunks/%1-%1.json"_s.arg(i + 1);
            toc.append(QJsonObject{{u"id"_s, u"t%1"_s.arg(i + 1)}, {u"title"_s, u"Bölüm %1"_s.arg(i + 1)},
                                   {u"pageNumber"_s, i + 1}, {u"depth"_s, 1}, {u"children"_s, QJsonArray()}});
            sayfalar.append(QJsonObject{{u"pageNumber"_s, i + 1}, {u"path"_s, yol}});
            parcalar.append(QJsonObject{{u"firstPage"_s, i + 1}, {u"lastPage"_s, i + 1}, {u"pageCount"_s, 1}, {u"path"_s, yol}});
            ozetler.append(sha256(bolumler[i]));
            const QJsonObject blok{{u"id"_s, u"b_%1_1"_s.arg(i + 1)}, {u"type"_s, u"paragraph"_s}, {u"depth"_s, 1},
                                   {u"alignment"_s, u"justify"_s},
                                   {u"content"_s, QJsonArray{QJsonObject{{u"type"_s, u"text"_s}, {u"text"_s, bolumler[i]}}}}};
            yaz(klasor + u'/' + yol, QJsonDocument(QJsonArray{QJsonObject{{u"pageNumber"_s, i + 1}, {u"blocks"_s, QJsonArray{blok}},
                                                                          {u"footnotes"_s, QJsonArray()}}}).toJson());
        }
        const QJsonObject meta{{u"title"_s, kimlik}, {u"author"_s, QString()}, {u"bicimSurumu"_s, 1}, {u"metinOzetleri"_s, ozetler}};
        yaz(klasor + u"/book.json"_s, QJsonDocument(QJsonObject{{u"meta"_s, meta}, {u"toc"_s, toc}, {u"pagesIndex"_s, sayfalar},
                                                                {u"chunksIndex"_s, parcalar}}).toJson());
    };
    const auto kimlik = [](QChar c) { return u"u-"_s + QString(32, c); };
    // Harf dışı karakterler (hareke, rakam, noktalama, boşluk) sayılmaz.
    const QString ar6 = u"كُتُبٌ ١٢٣ كتب، "_s, la4 = u"abcd 1234567890 ... "_s;   // 6 Arap, 4 Latin harfi
    QStringList uzun{la4};   // ilk bölüm tümüyle Türkçe (önsöz), kalanı Arapça; önbellekten (6 dosya) çok parça
    for (int i = 0; i < 11; ++i)
        uzun << ar6;
    paketYaz(kimlik(u'1'), uzun);
    paketYaz(kimlik(u'2'), {ar6, la4});               // tam %60
    paketYaz(kimlik(u'3'), {ar6, la4 + u"e"_s});      // altında (6/11)
    paketYaz(kimlik(u'4'), {u"123 ... "_s});          // harf yok

    const Kulliyat k = nesne();
    const auto hepsi = [&](const QString& id) {
        const auto kitap = k.kitap(id);
        QSet<bool> sonuc;
        for (int i = 0; i < int(k.bolumler(*kitap).size()); ++i)
            sonuc.insert(k.bolum(*kitap, i).arapcaAgirlikli);
        return sonuc;
    };
    QCOMPARE(hepsi(kimlik(u'1')), QSet<bool>{true});   // Türkçe önsözde de: kitap içinde değişmez
    QCOMPARE(hepsi(kimlik(u'2')), QSet<bool>{true});
    QCOMPARE(hepsi(kimlik(u'3')), QSet<bool>{false});
    QCOMPARE(hepsi(kimlik(u'4')), QSet<bool>{false});
    QCOMPARE(hepsi(epubKimligi), QSet<bool>{false});

    // Denetimi geçen kitap açılırken yalnız kendi parçası okunur.
    const Kulliyat t = nesne();
    QVERIFY(kitaplarimPaketiniDenetle(t, kimlik(u'1')) == PaketDenetimi::Tamam);
    QCOMPARE(t.dosyaOkumaSayaci(), quint64(13));   // book.json + 12 parça: denetim paketi bir kez okur
    const KitapBilgisi bilgi = *t.kitap(kimlik(u'1'));
    QVERIFY(t.bolum(bilgi, 0).arapcaAgirlikli);    // önbellekten düşmüş ilk parça yeniden okunur
    QCOMPARE(t.dosyaOkumaSayaci(), quint64(14));

    // Başka bir parçası okunamayan pakette bölüm yine açılır; ölçü bilinmez (karışık sayılır), sonuç saklanmaz.
    const QString parca = kitaplarim() + u'/' + kimlik(u'2') + u"/chunks/2-2.json"_s;
    QVERIFY(QFile::rename(parca, parca + u".yok"_s));
    t.kitaplarimUnut(kimlik(u'2'));
    const KitapBilgisi iki = *t.kitap(kimlik(u'2'));
    QVERIFY(!t.bolum(iki, 0).arapcaAgirlikli);
    QVERIFY(QFile::rename(parca + u".yok"_s, parca));
    QVERIFY(t.bolum(iki, 0).arapcaAgirlikli);
    // Paket değişince (unut) yeniden ölçülür.
    paketYaz(kimlik(u'2'), {la4});
    t.kitaplarimUnut(kimlik(u'2'));
    QVERIFY(!t.bolum(iki, 0).arapcaAgirlikli);
}

void TstKitaplarimKulliyat::v2_bolum_metni_sunucu_ozetiyle_ayni()
{
    // Düz metnin v2 paketi v1'iyle aynı kimliktedir.
    QVERIFY(QDir(kitaplarim() + u'/' + metinKimligi).removeRecursively());
    QVERIFY(klasorKopyala(v2Fikstur() + u'/' + metinKimligi, kitaplarim() + u'/' + metinKimligi));
    const Kulliyat k = nesne();
    for (const QString& kimlik : {v2Kimligi, metinKimligi}) {
        const auto kitap = k.kitap(kimlik);
        QVERIFY(kitap.has_value());
        const QJsonObject meta = metaOku(kitap->kaynak).value(u"meta").toObject();
        QCOMPARE(meta.value(u"bicimSurumu").toInt(), 2);
        const QJsonArray ozetler = meta.value(u"metinOzetleri").toArray();
        QVERIFY(!ozetler.isEmpty());
        QCOMPARE(k.bolumler(*kitap).size(), ozetler.size());
        for (int i = 0; i < int(ozetler.size()); ++i)
            QCOMPARE(sha256(k.bolum(*kitap, i).metin), ozetler[i].toString());
        QString ayrinti;
        QVERIFY2(kitaplarimPaketiniDenetle(k, kimlik, &ayrinti) == PaketDenetimi::Tamam, qPrintable(ayrinti));
    }
}

void TstKitaplarimKulliyat::v1_paketi_de_acilir()
{
    const Kulliyat k = nesne();
    for (const QString& kimlik : {epubKimligi, metinKimligi}) {
        const KitapBilgisi kitap = *k.kitap(kimlik);
        QCOMPARE(metaOku(kitap.kaynak).value(u"meta").toObject().value(u"bicimSurumu").toInt(), 1);
        QVERIFY(kitaplarimPaketiniDenetle(k, kimlik) == PaketDenetimi::Tamam);
    }
}

void TstKitaplarimKulliyat::resim_blogu()
{
    const Bolum b = v2Bolumu(0);
    const Blok* resim = blokBul(b, u"b_1_2"_s);
    const Blok* onceki = blokBul(b, u"b_1_1"_s);
    QVERIFY(resim && onceki);
    QCOMPARE(resim->tur, BlokTuru::Resim);
    QVERIFY(resim->resim);
    static const QRegularExpression ad(u"^[0-9a-f]{64}\\.png$"_s);
    QVERIFY2(ad.match(resim->resim->varlik).hasMatch(), qPrintable(resim->resim->varlik));
    QCOMPARE(resim->resim->genislik, 40);
    QCOMPARE(resim->resim->yukseklik, 30);
    QCOMPARE(resim->resim->alt, u"Renk geçişi"_s);
    QVERIFY(resim->parcalar.isEmpty());
    QCOMPARE(resim->yer, onceki->son());
    QCOMPARE(resim->bas(), resim->yer);
    QCOMPARE(resim->son(), resim->yer);
    QCOMPARE(blokBul(b, u"b_1_3"_s)->bas(), resim->yer);   // metne katkısı yok

    // Yer tutucu: varlık yok, açıklama var.
    const Bolum iki = v2Bolumu(1);
    const Blok* bos = blokBul(iki, u"b_2_21"_s);
    QVERIFY(bos && bos->resim);
    QCOMPARE(bos->tur, BlokTuru::Resim);
    QCOMPARE(bos->resim->varlik, QString());
    QCOMPARE(bos->resim->alt, u"Çözülemeyen harita"_s);
    QCOMPARE(bos->yer, int(iki.metin.size()));   // bölümün sonunda
}

void TstKitaplarimKulliyat::tablo_blogu()
{
    const Bolum b = v2Bolumu(2);
    const Blok* blok = blokBul(b, u"b_3_3"_s);
    QVERIFY(blok);
    QCOMPARE(blok->tur, BlokTuru::Tablo);
    QVERIFY(blok->tablo);
    QVERIFY(blok->parcalar.isEmpty());
    const Tablo& t = *blok->tablo;
    QCOMPARE(t.sutunSayisi, 3);
    QCOMPARE(t.satirlar.size(), 5);

    // "sutun+sutunAyir×satirAyir[*]" : fikstürün ızgarası.
    QStringList izgara;
    int sonBas = -1;
    QString metin;
    for (const TabloSatiri& s : t.satirlar) {
        QStringList satir;
        for (const TabloHucresi& h : s.hucreler) {
            satir << u"%1+%2x%3%4"_s.arg(h.sutun).arg(h.sutunAyir).arg(h.satirAyir).arg(h.baslik ? u"*"_s : QString());
            for (const Parca& p : h.parcalar) {
                QCOMPARE(b.metin.mid(p.bas, p.metin.size()), p.metin);
                if (p.tur == ParcaTuru::SatirSonu)
                    continue;
                QVERIFY(p.bas > sonBas);
                sonBas = p.bas;
                metin += p.metin;
            }
        }
        izgara << satir.join(u' ');
    }
    QCOMPARE(izgara, (QStringList{u"0+1x1* 1+2x1*"_s, u"0+1x2 1+1x1 2+1x1"_s, u"1+1x1 2+1x1"_s, u"0+1x1 1+1x1 2+1x1"_s,
                                  u"0+1x1 1+1x1"_s}));   // son satır: boş hücre ve eksik sütun
    QCOMPARE(metin, u"addeğergüneşışık12ısı (gündüz)7ayنور ışığı[2]3boş ve eksik hücreli, başa dön"_s);
    QVERIFY(t.satirlar[4].hucreler[0].parcalar.isEmpty());
    QCOMPARE(t.satirlar[0].hucreler[0].hiza, Hiza::Orta);
    QCOMPARE(t.satirlar[1].hucreler[0].hiza, Hiza::Sol);
    QCOMPARE(t.satirlar[1].hucreler[2].hiza, Hiza::Sag);
    QCOMPARE(t.satirlar[2].hucreler[0].parcalar[1].tur, ParcaTuru::SatirSonu);
    // Hücredeki dipnot işareti sayfanın dipnotuna bağlanır.
    const Parca& isaret = t.satirlar[3].hucreler[1].parcalar[2];
    QCOMPARE(isaret.tur, ParcaTuru::DipnotIsareti);
    QCOMPARE(dipnotMetni(b, 0, isaret.hedef), u"Tablodaki dipnot."_s);

    QCOMPARE(blok->bas(), blokBul(b, u"b_3_2"_s)->son());
    QCOMPARE(blok->bas(), blok->yer);
    QCOMPARE(blok->son(), blok->bas() + int(metin.size()));
    QCOMPARE(blokBul(b, u"b_3_4"_s)->yer, blok->son());
}

void TstKitaplarimKulliyat::liste_alinti_altyazi()
{
    const Bolum iki = v2Bolumu(1), uc = v2Bolumu(2);
    const auto liste = [&](const char* kimlik) {
        const Blok* b = blokBul(iki, QString::fromLatin1(kimlik));
        return b && b->tur == BlokTuru::Paragraf ? b->liste : std::nullopt;
    };
    QCOMPARE(liste("b_2_2"), (ListeOgesi{false, 0, 1, {}, false}));
    QCOMPARE(liste("b_2_3"), (ListeOgesi{false, 0, 2, {}, false}));
    QCOMPARE(liste("b_2_6"), (ListeOgesi{false, 0, 1, {}, true}));
    QCOMPARE(liste("b_2_7"), (ListeOgesi{true, 3, 1, {}, false}));
    QCOMPARE(liste("b_2_9"), (ListeOgesi{true, 1, 1, u"a"_s, false}));
    QCOMPARE(liste("b_2_11"), (ListeOgesi{true, 1, 1, u"A"_s, false}));
    QCOMPARE(liste("b_2_12"), (ListeOgesi{true, 4, 1, u"i"_s, false}));
    QCOMPARE(liste("b_2_13"), (ListeOgesi{true, 9, 1, u"I"_s, false}));
    QVERIFY(!liste("b_2_15"));
    QCOMPARE(iki.metin.mid(blokBul(iki, u"b_2_7"_s)->bas(), 2), u"üç"_s);   // işaret metinde değil

    QVERIFY(blokBul(uc, u"b_3_8"_s)->alinti);
    QVERIFY(blokBul(uc, u"b_3_10"_s)->alinti);
    QCOMPARE(blokBul(uc, u"b_3_10"_s)->liste, (ListeOgesi{true, 1, 1, {}, false}));
    QVERIFY(!blokBul(uc, u"b_3_7"_s)->alinti);
    QVERIFY(blokBul(uc, u"b_3_2"_s)->altyazi);
    QCOMPARE(blokBul(uc, u"b_3_2"_s)->hiza, Hiza::Orta);
    QVERIFY(!blokBul(uc, u"b_3_1"_s)->altyazi);
}

void TstKitaplarimKulliyat::baglanti_ve_sayfa_isareti()
{
    const Bolum bir = v2Bolumu(0), iki = v2Bolumu(1);
    QHash<QString, QString> baglantilar;   // parça metni → bağlantı
    for (const Sayfa& s : bir.sayfalar)
        for (const QList<Blok>* bloklar : {&s.bloklar, &s.dipnotlar})
            for (const Blok& b : *bloklar)
                for (const Parca& p : b.parcalar)
                    if (!p.baglanti.isEmpty())
                        baglantilar.insert(p.metin, p.baglanti);
    QCOMPARE(baglantilar, (QHash<QString, QString>{{u"ölçümler tablosunda"_s, u"#b_3_3"_s},
                                                   {u"örnek sitede"_s, u"https://ornek.org/kitap?a=1"_s},
                                                   {u"kaynağıyla"_s, u"https://ornek.org/dipnot"_s}}));
    const Parca& arapca = blokBul(iki, u"b_2_15"_s)->parcalar[1];
    QCOMPARE(arapca.tur, ParcaTuru::Arapca);
    QCOMPARE(arapca.baglanti, u"https://ornek.org/dua"_s);

    const Blok* isaret = blokBul(bir, u"b_1_4"_s);
    QCOMPARE(isaret->tur, BlokTuru::SayfaIsareti);
    QCOMPARE(isaret->etiket, u"12"_s);
    QVERIFY(isaret->parcalar.isEmpty());
    QCOMPARE(isaret->bas(), blokBul(bir, u"b_1_3"_s)->son());
    QCOMPARE(isaret->son(), isaret->bas());
    QVERIFY(!bir.sayfalar[0].no);   // işaret basılı sayfa numarası değildir

    // Hücre içindeki bağlantı da okunur; pakette hiçbir yerde javascript: yok (sunucu R8 dışını atar).
    const Kulliyat k = nesne();
    const KitapBilgisi kitap = *k.kitap(v2Kimligi);
    QHash<QString, QString> hucreBaglantilari;
    for (int i = 0; i < int(k.bolumler(kitap).size()); ++i)
        for (const Sayfa& s : k.bolum(kitap, i).sayfalar)
            for (const QList<Blok>* bloklar : {&s.bloklar, &s.dipnotlar})
                for (const Blok& b : *bloklar)
                    b.herAkis([&](const QList<Parca>& akis) {
                        for (const Parca& p : akis) {
                            QVERIFY2(!p.baglanti.trimmed().startsWith(u"javascript:"_s, Qt::CaseInsensitive),
                                     qPrintable(p.baglanti));
                            if (b.tablo && !p.baglanti.isEmpty())
                                hucreBaglantilari.insert(p.metin, p.baglanti);
                        }
                    });
    QCOMPARE(hucreBaglantilari, (QHash<QString, QString>{{u"başa dön"_s, u"#b_1_0"_s}}));
}

// Biçim 2 (resim, tablo; Aşama 2) ve 3 (PDF, Aşama 3) açılır; biçim 4 bu sürümde açılmaz: "uygulamayı güncelleyin"
// (Android `bicim_4_guncelle`).
void TstKitaplarimKulliyat::bicim_4_guncelle()
{
    QCOMPARE(DESTEKLENEN_BICIM_SURUMU, 3);
    QString ayrinti;
    QVERIFY(pdfKopyala(u"tam"_s));
    QVERIFY2(kitaplarimPaketiniDenetle(nesne(), pdfKimligi, &ayrinti) == PaketDenetimi::Tamam, qPrintable(ayrinti));
    const QString pdfKitabi = kitaplarim() + u'/' + pdfKimligi + u"/book.json"_s;
    QVERIFY(oku(pdfKitabi).contains("\"bicimSurumu\":3"));
    yaz(pdfKitabi, oku(pdfKitabi).replace("\"bicimSurumu\":3", "\"bicimSurumu\":4"));
    QVERIFY(kitaplarimPaketiniDenetle(nesne(), pdfKimligi, &ayrinti) == PaketDenetimi::YeniSurumGerekli);
    QVERIFY(!ayrinti.isEmpty());

    v2Degistir(u"book.json"_s, "\"bicimSurumu\":2", "\"bicimSurumu\":4");
    QVERIFY(kitaplarimPaketiniDenetle(nesne(), v2Kimligi, &ayrinti) == PaketDenetimi::YeniSurumGerekli);
    QVERIFY(!ayrinti.isEmpty());
}

// Aşama 2'nin paketi (biçim 2) ve Aşama 1'inki (biçim 1) biçim 3'ü okuyan sürümde de açılır; v2 paketinde
// `bolumDurumu` olsa da yok sayılır (yalnız biçim ≥ 3'te okunur), her bölüm hazırdır.
void TstKitaplarimKulliyat::bicim_2_acilir()
{
    QString ayrinti;
    QCOMPARE(metaOku(kitaplarim() + u'/' + v2Kimligi + u"/book.json"_s).value(u"meta").toObject().value(u"bicimSurumu").toInt(),
             2);
    QVERIFY2(kitaplarimPaketiniDenetle(nesne(), v2Kimligi, &ayrinti) == PaketDenetimi::Tamam, qPrintable(ayrinti));
    for (const QString& kimlik : {epubKimligi, metinKimligi})
        QVERIFY(kitaplarimPaketiniDenetle(nesne(), kimlik) == PaketDenetimi::Tamam);

    const Kulliyat k = nesne();
    const KitapBilgisi kitap = *k.kitap(v2Kimligi);
    const int n = int(k.bolumler(kitap).size());
    QVERIFY(n > 1);
    for (int i = 0; i < n; ++i) {
        QVERIFY(k.bolumHazir(v2Kimligi, i));
        QCOMPARE(k.kaynakSayfa(v2Kimligi, i, 0), 0);   // kaynak sayfası olmayan kitap
    }
    QJsonArray bekliyor;
    for (int i = 0; i < n; ++i)
        bekliyor.append(u"bekliyor"_s);
    metaDegistir(v2Kimligi, [&](QJsonObject& m) { m.insert(u"bolumDurumu"_s, bekliyor); });
    const Kulliyat taze = nesne();
    QCOMPARE(int(taze.bolumler(*taze.kitap(v2Kimligi)).size()), n);
    for (int i = 0; i < n; ++i)
        QVERIFY(taze.bolumHazir(v2Kimligi, i));
    QVERIFY2(kitaplarimPaketiniDenetle(taze, v2Kimligi, &ayrinti) == PaketDenetimi::Tamam, qPrintable(ayrinti));
}

// Hazır her bölümün metni sunucunun `metinOzetleri`'yle aynı (v2 kuralı; sayfa işaretinin metne katkısı yok). Fikstürü
// sunucu üretir (`python3 -m donusturucu.ornek`); Android `v3_bolum_metni_sunucu_ozetiyle_ayni`'nin eşi.
void TstKitaplarimKulliyat::v3_bolum_metni_sunucu_ozetiyle_ayni()
{
    for (const QString& agac : {u"kismi"_s, u"tam"_s, u"taranmis"_s}) {
        QVERIFY(pdfKopyala(agac));
        const QString kimlik = pdfAgacKimligi(agac);
        const Kulliyat k = nesne();
        const KitapBilgisi kitap = *k.kitap(kimlik);
        const QJsonObject meta = metaOku(kitap.kaynak).value(u"meta").toObject();
        QCOMPARE(meta.value(u"bicimSurumu").toInt(), 3);
        const QJsonArray ozetler = meta.value(u"metinOzetleri").toArray();
        QCOMPARE(int(k.bolumler(kitap).size()), int(ozetler.size()));
        int hazir = 0;
        for (int i = 0; i < int(ozetler.size()); ++i) {
            if (!ozetler[i].isString())
                continue;
            QCOMPARE(sha256(k.bolum(kitap, i).metin), ozetler[i].toString());
            ++hazir;
        }
        QCOMPARE(hazir, agac == u"kismi" ? 2 : int(ozetler.size()));
        QString ayrinti;
        QVERIFY2(kitaplarimPaketiniDenetle(k, kimlik, &ayrinti) == PaketDenetimi::Tamam,
                 qPrintable(agac + u": "_s + ayrinti));
    }
    // Sayfa işareti metne bir şey katmaz: başı ve sonu aynı yer.
    QVERIFY(pdfKopyala(u"tam"_s));
    const Kulliyat t = nesne();
    const KitapBilgisi tam = *t.kitap(pdfKimligi);
    for (int i = 0; i < int(t.bolumler(tam).size()); ++i) {
        const Bolum b = t.bolum(tam, i);
        const auto isaretler = sayfaIsaretleri(b);
        QVERIFY(!isaretler.isEmpty());
        for (const Blok* m : isaretler) {
            QVERIFY(m->parcalar.isEmpty());
            QCOMPARE(m->bas(), m->son());
        }
    }
}

// Bekleyen bölüm (paket v3, `bolumDurumu "bekliyor"`, özeti null): içindekilerde başlığıyla durur, metni boş, yükleme
// hatası değil; paket denetimi onu atlar. `kismi`te 2. ve 4. bölüm (sıra 1 ve 3) hazır değil.
void TstKitaplarimKulliyat::bekleyen_bolum()
{
    QVERIFY(pdfKopyala(u"kismi"_s));
    {
        const Kulliyat k = nesne();
        const KitapBilgisi kitap = *k.kitap(pdfKimligi);
        const QStringList beklenen{u"Yola Çıkış"_s, u"Ölçüler ve Listeler"_s, u"Eski Yazı"_s, u"Son Söz"_s};
        QStringList bolumler, icindekiler;
        for (const BolumBilgisi& b : k.bolumler(kitap))
            bolumler << b.baslik;
        for (const IcindekilerDugumu& d : k.icindekiler(kitap))
            icindekiler << d.baslik;
        QCOMPARE(bolumler, beklenen);
        QCOMPARE(icindekiler, beklenen);
        QList<bool> hazir;
        for (int i = 0; i < 4; ++i)
            hazir << k.bolumHazir(pdfKimligi, i);
        QCOMPARE(hazir, (QList<bool>{true, false, true, false}));
        for (const int i : {1, 3}) {
            const Bolum b = k.bolum(kitap, i);   // fırlatmaz
            QCOMPARE(b.sira, i);
            QCOMPARE(b.baslik, beklenen[i]);
            QCOMPARE(b.metin, QString());
            QVERIFY(!b.sayfalar.isEmpty());
            for (const Sayfa& s : b.sayfalar)
                QVERIFY(s.bloklar.isEmpty() && s.dipnotlar.isEmpty() && !s.no);
        }
        QVERIFY(!k.bolum(kitap, 0).metin.isEmpty());
        QVERIFY(!k.bolum(kitap, 2).metin.isEmpty());
        // Sınır dışı sıra, bilinmeyen kitap: hazır değil (çökmez); v1/v2 kitabında her bölüm hazır.
        QVERIFY(!k.bolumHazir(pdfKimligi, 4));
        QVERIFY(!k.bolumHazir(pdfKimligi, -1));
        QVERIFY(!k.bolumHazir(u"u-"_s + QString(32, u'0'), 0));
        QVERIFY(k.bolumHazir(u"herkul:risale:sozler"_s, 0));   // külliyatın bekleyen bölümü yok
        QVERIFY(k.bolumHazir(epubKimligi, 0));
        QString ayrinti;
        QVERIFY2(kitaplarimPaketiniDenetle(k, pdfKimligi, &ayrinti) == PaketDenetimi::Tamam, qPrintable(ayrinti));
    }
    for (const QString& agac : {u"tam"_s, u"taranmis"_s}) {
        QVERIFY(pdfKopyala(agac));
        const Kulliyat k = nesne();
        const QString kimlik = pdfAgacKimligi(agac);
        QVERIFY(kitaplarimPaketiniDenetle(k, kimlik) == PaketDenetimi::Tamam);
        for (int i = 0; i < int(k.bolumler(*k.kitap(kimlik)).size()); ++i)
            QVERIFY(k.bolumHazir(kimlik, i));
    }

    // Meta tutarsızsa paket açılmaz.
    const auto denetle = [&](const std::function<void(QJsonObject&)>& degistir) {
        if (!pdfKopyala(u"kismi"_s))
            return PaketDenetimi::Eksik;
        metaDegistir(pdfKimligi, degistir);
        QString ayrinti;
        const PaketDenetimi d = kitaplarimPaketiniDenetle(nesne(), pdfKimligi, &ayrinti);
        if (d != PaketDenetimi::Tamam && ayrinti.isEmpty())
            qWarning("ayrıntı boş");
        return d;
    };
    const auto dizideDegistir = [](QJsonObject& m, const QString& alan, int i, const QJsonValue& deger) {
        QJsonArray d = m.value(alan).toArray();
        d.replace(i, deger);
        m.insert(alan, d);
    };
    // Hazır bölümün özeti bozuk.
    QVERIFY(denetle([&](QJsonObject& m) { dizideDegistir(m, u"metinOzetleri"_s, 2, QString(64, u'0')); })
            == PaketDenetimi::MetinUyusmuyor);
    // Bekleyen bölüm özet taşıyor (metni yok, özet tutamaz).
    QVERIFY(denetle([&](QJsonObject& m) { dizideDegistir(m, u"metinOzetleri"_s, 1, QString(64, u'0')); })
            == PaketDenetimi::MetinUyusmuyor);
    // Hazır denen bölümün özeti yok (parça dosyası da yok: özet önce denetlenir).
    QVERIFY(denetle([&](QJsonObject& m) { dizideDegistir(m, u"bolumDurumu"_s, 1, u"hazir"_s); })
            == PaketDenetimi::MetinUyusmuyor);
    // bolumDurumu bölüm sayısını tutmuyor.
    QVERIFY(denetle([&](QJsonObject& m) {
                QJsonArray d = m.value(u"bolumDurumu").toArray();
                d.removeLast();
                m.insert(u"bolumDurumu"_s, d);
            }) == PaketDenetimi::MetinUyusmuyor);
    // Hazır bölümün parça dosyası kayıp.
    QVERIFY(pdfKopyala(u"kismi"_s));
    QVERIFY(QFile::remove(kitaplarim() + u'/' + pdfKimligi + u"/chunks/3-3.json"_s));
    QVERIFY(kitaplarimPaketiniDenetle(nesne(), pdfKimligi) == PaketDenetimi::Eksik);
}

// `pageMarker`'ın v3 alanları (`kaynakSayfa`, `denetim`) bloğa geçer; öteki bloklarda ve v2 işaretinde varsayılanlar.
void TstKitaplarimKulliyat::sayfa_isareti_alanlari()
{
    QVERIFY(pdfKopyala(u"tam"_s));
    {
        const Kulliyat k = nesne();
        const KitapBilgisi kitap = *k.kitap(pdfKimligi);
        QList<int> sayfalar;
        QStringList etiketler;
        QHash<int, SayfaDenetimi> denetimler;
        for (int i = 0; i < int(k.bolumler(kitap).size()); ++i) {
            const Bolum b = k.bolum(kitap, i);
            for (const Blok* m : sayfaIsaretleri(b)) {
                sayfalar << m->kaynakSayfa;
                etiketler << m->etiket;
                denetimler.insert(m->kaynakSayfa, m->denetim);
            }
            for (const Sayfa& s : b.sayfalar)
                for (const Blok& blok : s.bloklar)
                    if (blok.tur != BlokTuru::SayfaIsareti)
                        QVERIFY(blok.kaynakSayfa == 0 && blok.denetim == SayfaDenetimi::Tamam);
        }
        QCOMPARE(sayfalar, (QList<int>{1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12}));
        QCOMPARE(etiketler.mid(0, 4), (QStringList{u"i"_s, u"2"_s, u"1"_s, QString()}));
        const QHash<int, SayfaDenetimi> beklenen{{2, SayfaDenetimi::Kontrol},       {6, SayfaDenetimi::Denetlenemedi},
                                                 {7, SayfaDenetimi::Denetlenemedi}, {8, SayfaDenetimi::Kontrol},
                                                 {9, SayfaDenetimi::Kontrol},       {10, SayfaDenetimi::Denetlenemedi},
                                                 {11, SayfaDenetimi::Kontrol},      {12, SayfaDenetimi::Kontrol}};
        for (int s = 1; s <= 12; ++s)
            QVERIFY2(denetimler.value(s) == beklenen.value(s, SayfaDenetimi::Tamam), qPrintable(QString::number(s)));
    }
    // v2 sayfa işareti (EPUB page-list): kaynak sayfa yok, denetim tamam.
    const Blok* v2Isaret = blokBul(v2Bolumu(0), u"b_1_4"_s);
    QVERIFY(v2Isaret);
    QCOMPARE(v2Isaret->kaynakSayfa, 0);
    QVERIFY(v2Isaret->denetim == SayfaDenetimi::Tamam);
    // Bilinmeyen denetim değeri ve bozuk sayfa numarası çökertmez: varsayılan.
    const QString parca = kitaplarim() + u'/' + pdfKimligi + u"/chunks/1-1.json"_s;
    QByteArray j = oku(parca);
    QVERIFY(j.contains("\"denetim\":\"kontrol\"") && j.contains("\"kaynakSayfa\":3"));
    yaz(parca, j.replace("\"denetim\":\"kontrol\"", "\"denetim\":\"yeni\"")
                   .replace("\"kaynakSayfa\":3", "\"kaynakSayfa\":\"üç\"")
                   .replace("\"kaynakSayfa\":4", "\"kaynakSayfa\":4.5"));
    const Kulliyat k = nesne();
    QList<int> ilk;
    for (const Blok* m : sayfaIsaretleri(k.bolum(*k.kitap(pdfKimligi), 0))) {
        ilk << m->kaynakSayfa;
        QVERIFY(m->denetim == SayfaDenetimi::Tamam);
    }
    QCOMPARE(ilk, (QList<int>{1, 2, 0, 0}));
}

// kaynakSayfa(kimlik, bölüm, ham): ham konumdan önceki (ya da konumdaki) son sayfa işaretinin PDF sayfası; yoksa
// bölümün ilk sayfası (`toc[i].kaynakSayfa`). Bölüm başı, orta, birleşen paragraf (işaret paragraftan sonra gelir:
// paragraf başladığı sayfadadır) ve son. Android `kaynak_sayfa_bulunur`.
// Görev 14: okuyucunun PDF bilgisi (Android `pdfBilgisi`): kaynak sayfa sayısı, taranmış, bölüm başlarının PDF sayfası ve
// bekleyen bölümler. Yalnız v3 PDF'te dolu; v1/v2, bilinmeyen kitap ve külliyat boş (sayfaSayisi 0). Yalnız book.json okunur.
void TstKitaplarimKulliyat::pdf_bilgisi()
{
    QVERIFY(pdfKopyala(u"kismi"_s));
    QVERIFY(pdfKopyala(u"taranmis"_s));
    const Kulliyat k = nesne();
    const PdfBilgisi kismi = k.pdfBilgisi(pdfKimligi);
    QCOMPARE(kismi.sayfaSayisi, 12);
    QCOMPARE(kismi.taranmis, false);
    QCOMPARE(kismi.ilkSayfalar, (QList<int>{1, 5, 7, 10}));
    QCOMPARE(kismi.bekleyen, (QList<bool>{false, true, false, true}));
    const PdfBilgisi taranmis = k.pdfBilgisi(taranmisKimligi);
    QCOMPARE(taranmis.sayfaSayisi, 3);
    QCOMPARE(taranmis.taranmis, true);
    QCOMPARE(taranmis.ilkSayfalar, QList<int>{1});
    QCOMPARE(taranmis.bekleyen, QList<bool>{false});
    for (const QString& yok : {v2Kimligi, epubKimligi, u"u-00000000000000000000000000000000"_s,
                               u"herkul:risale:sozler"_s}) {
        const PdfBilgisi b = k.pdfBilgisi(yok);
        QCOMPARE(b.sayfaSayisi, 0);
        QVERIFY(b.ilkSayfalar.isEmpty());
        QVERIFY(b.bekleyen.isEmpty());
    }
    // Büyüme: paket yerinde değişip unutulunca yenisi okunur.
    QVERIFY(pdfKopyala(u"tam"_s));
    k.kitaplarimUnut(pdfKimligi);
    QCOMPARE(k.pdfBilgisi(pdfKimligi).bekleyen, (QList<bool>{false, false, false, false}));
}

void TstKitaplarimKulliyat::kaynak_sayfa_bulunur()
{
    QVERIFY(pdfKopyala(u"tam"_s));
    {
        const Kulliyat k = nesne();
        const KitapBilgisi kitap = *k.kitap(pdfKimligi);
        const Bolum bir = k.bolum(kitap, 0);
        const auto isaretler = sayfaIsaretleri(bir);
        QCOMPARE(k.kaynakSayfa(pdfKimligi, 0, 0), 1);   // bölüm başı
        for (qsizetype i = 0; i < isaretler.size(); ++i) {
            const Blok* m = isaretler[i];
            QCOMPARE(k.kaynakSayfa(pdfKimligi, 0, m->bas()), m->kaynakSayfa);
            if (i > 0 && m->bas() > isaretler[i - 1]->bas())
                QCOMPARE(k.kaynakSayfa(pdfKimligi, 0, m->bas() - 1), isaretler[i - 1]->kaynakSayfa);
        }
        // Birleşen paragraf: 2. sayfanın işaretinden önceki paragraf 1. sayfada başlar; ortası da 1. sayfa sayılır.
        const Blok* ikinci = *std::find_if(isaretler.cbegin(), isaretler.cend(), [](const Blok* m) { return m->kaynakSayfa == 2; });
        const Blok* onceki = nullptr;
        for (const Sayfa& s : bir.sayfalar)
            for (const Blok& b : s.bloklar)
                if (b.tur == BlokTuru::Paragraf && b.son() <= ikinci->bas())
                    onceki = &b;
        QVERIFY(onceki);
        QCOMPARE(k.kaynakSayfa(pdfKimligi, 0, (onceki->bas() + onceki->son()) / 2), 1);
        // Son: metnin sonu son işaretin sayfası (boş son sayfa dahil).
        QCOMPARE(k.kaynakSayfa(pdfKimligi, 0, int(bir.metin.size())), 4);
        QCOMPARE(k.kaynakSayfa(pdfKimligi, 0, INT_MAX), 4);
        // Öteki bölümler: başı kendi ilk sayfası.
        QList<int> baslar;
        for (int i = 0; i < 4; ++i)
            baslar << k.kaynakSayfa(pdfKimligi, i, 0);
        QCOMPARE(baslar, (QList<int>{1, 5, 7, 10}));
    }
    // Bekleyen bölüm (işaret yok): içindekilerdeki ilk sayfası.
    QVERIFY(pdfKopyala(u"kismi"_s));
    const Kulliyat k = nesne();
    QCOMPARE(k.kaynakSayfa(pdfKimligi, 1, 0), 5);
    QCOMPARE(k.kaynakSayfa(pdfKimligi, 3, 40), 10);
    // Sınır dışı bölüm, v2 kitabı, bilinmeyen kitap, külliyat: 0.
    QCOMPARE(k.kaynakSayfa(pdfKimligi, 9, 0), 0);
    QCOMPARE(k.kaynakSayfa(pdfKimligi, -1, 0), 0);
    QCOMPARE(k.kaynakSayfa(v2Kimligi, 0, 0), 0);
    QCOMPARE(k.kaynakSayfa(u"u-"_s + QString(32, u'0'), 0, 0), 0);
    QCOMPARE(k.kaynakSayfa(u"herkul:risale:sozler"_s, 0, 0), 0);
}

// Büyüme kuralı (Görev 11'in paketBuyudu'su; Android `buyume_kurali`): yeni pakette, eskide hazır olan her bölümün özeti
// aynıysa paket büyümüştür (R14 uygulanmaz).
void TstKitaplarimKulliyat::buyume_kurali()
{
    const auto fiksturMetasi = [](const QString& agac) {
        return metaOku(pdfAgaci(agac) + u'/' + pdfKimligi + u"/book.json"_s).value(u"meta").toObject();
    };
    const QJsonObject kismi = fiksturMetasi(u"kismi"_s), tam = fiksturMetasi(u"tam"_s);
    QVERIFY(!kismi.isEmpty() && !tam.isEmpty());
    QVERIFY(paketBuyudu(kismi, tam));
    QVERIFY(paketBuyudu(tam, tam));        // aynı paket
    QVERIFY(paketBuyudu(kismi, kismi));    // bekleyen bölüm bekleyen kalabilir
    QVERIFY(!paketBuyudu(tam, kismi));     // küçülme (hazır bölüm null oldu) büyüme değildir

    const auto ozetDegisti = [&](int i, const QJsonValue& deger) {
        QJsonObject m = tam;
        QJsonArray d = m.value(u"metinOzetleri").toArray();
        d.replace(i, deger);
        m.insert(u"metinOzetleri"_s, d);
        return m;
    };
    QVERIFY(!paketBuyudu(kismi, ozetDegisti(0, QString(64, u'0'))));   // hazır bölümün özeti değişti
    QVERIFY(!paketBuyudu(kismi, ozetDegisti(2, QJsonValue::Null)));    // hazır bölüm null oldu
    QVERIFY(paketBuyudu(kismi, ozetDegisti(1, QString(64, u'1'))));    // bekleyen bölümün özeti ne olursa olsun
    const auto kirp = [](QJsonObject m, int n) {
        for (const QString& alan : {u"metinOzetleri"_s, u"bolumDurumu"_s}) {
            QJsonArray d = m.value(alan).toArray();
            while (d.size() > n)
                d.removeLast();
            m.insert(alan, d);
        }
        return m;
    };
    QVERIFY(!paketBuyudu(tam, kirp(tam, 3)));     // bölüm sayısı azaldı
    QVERIFY(!paketBuyudu(kismi, kirp(tam, 2)));   // bölüm sayısı azaldı (eskinin sonu bekliyordu)
    // Özetsiz ya da bozuk meta büyüme sayılmaz (kitap R14 ile kapanır).
    QVERIFY(!paketBuyudu(QJsonObject(), tam));
    QVERIFY(!paketBuyudu(kismi, QJsonObject()));
    QJsonObject bozuk = tam;
    bozuk.insert(u"metinOzetleri"_s, u"x"_s);
    QVERIFY(!paketBuyudu(kismi, bozuk));
    // Büyüyen paket yalnız v3'tür (`bolumDurumu`): EPUB/TXT'nin yeni dönüştürmesi metni aynı olsa da büyüme sayılmaz.
    const QJsonObject v2 = metaOku(kitaplarim() + u'/' + v2Kimligi + u"/book.json"_s).value(u"meta").toObject();
    QVERIFY(!paketBuyudu(v2, v2));
    QVERIFY(!paketBuyudu(v2, tam));
    QJsonObject durumsuz = tam;
    durumsuz.remove(u"bolumDurumu"_s);
    QVERIFY(!paketBuyudu(kismi, durumsuz));
    // Kurulu paketin metası: diskteki book.json'ınki (büyüme kararının eski yarısı).
    QVERIFY(pdfKopyala(u"kismi"_s));
    QCOMPARE(kuruluPaketMetasi(kitaplarim(), pdfKimligi), kismi);
}

// S20 başlık üstünlüğü: eklenen kitabın adı her yerde eşitleme kaydından (kişinin düzenlediği ya da kitabın kendi bilgisi);
// kaydın başlığı boşsa paketinki. Okuma üst çubuğu Kulliyat::kitap'ı, raf, arama ve Notlar kitaplarimKunyesi'ni kullanır.
void TstKitaplarimKulliyat::baslik_ustunlugu()
{
    QVERIFY(pdfKopyala(u"tam"_s));
    const Kulliyat k = nesne();
    QCOMPARE(k.kitap(pdfKimligi)->baslik, u"Fener Defteri"_s);
    k.kitaplarimBasliklariAyarla({{pdfKimligi, {u"Düzenlenen Ad"_s, u"Başka Yazar"_s}}});
    QCOMPARE(k.kitap(pdfKimligi)->baslik, u"Düzenlenen Ad"_s);
    QCOMPARE(k.kitap(pdfKimligi)->yazar, u"Başka Yazar"_s);
    QCOMPARE(kitaplarimKunyesi(kitaplarim(), pdfKimligi, u"Düzenlenen Ad"_s, u"Başka Yazar"_s),
             (QPair<QString, QString>{u"Düzenlenen Ad"_s, u"Başka Yazar"_s}));
    // Kaydın başlığı boşaldı: paketinki (başlık ve yazar birlikte).
    k.kitaplarimBasliklariAyarla({{pdfKimligi, {QString(), u"Başka Yazar"_s}}});
    QCOMPARE(k.kitap(pdfKimligi)->baslik, u"Fener Defteri"_s);
    QCOMPARE(k.kitap(pdfKimligi)->yazar, u"Örnek Yazar"_s);
    QCOMPARE(kitaplarimKunyesi(kitaplarim(), pdfKimligi, QString(), u"Başka Yazar"_s),
             (QPair<QString, QString>{u"Fener Defteri"_s, u"Örnek Yazar"_s}));
    // Paket inmemişse boş (çağıran kendi yedeğini kullanır); geçersiz kimlik diske gitmez.
    QCOMPARE(kitaplarimKunyesi(kitaplarim(), u"u-"_s + QString(32, u'0'), QString(), u"Y"_s), (QPair<QString, QString>{}));
    QCOMPARE(kitaplarimKunyesi(kitaplarim(), u"../"_s + pdfKimligi, QString(), QString()), (QPair<QString, QString>{}));
}

// Sonraki biçimler her düzeye alan ekler (ör. toc[].kaynakSayfa): tanınmayan alan ne ayrıştırmayı ne metni değiştirir.
void TstKitaplarimKulliyat::bilinmeyen_alanlar_yok_sayilir()
{
    const QString parca = u"chunks/1-3.json"_s;
    v2Degistir(u"book.json"_s, "\"depth\":1", "\"kaynakSayfa\":[1,2],\"depth\":1");
    v2Degistir(u"book.json"_s, "\"bicimSurumu\":2", "\"yeni\":{\"a\":[null]},\"bicimSurumu\":2");
    v2Degistir(parca, "\"blocks\":", "\"durum\":{\"bekliyor\":true},\"blocks\":");
    v2Degistir(parca, "\"type\":\"image\"", "\"yeni\":[1],\"type\":\"image\"");
    v2Degistir(parca, "\"type\":\"table\"", "\"yeni\":null,\"type\":\"table\"");
    v2Degistir(parca, "\"colspan\":", "\"yeni\":\"x\",\"colspan\":");
    v2Degistir(parca, "\"ordered\":", "\"yeni\":{},\"ordered\":");
    v2Degistir(parca, "\"type\":\"text\"", "\"yeni\":2.5,\"type\":\"text\"");
    QString ayrinti;
    QVERIFY2(kitaplarimPaketiniDenetle(nesne(), v2Kimligi, &ayrinti) == PaketDenetimi::Tamam, qPrintable(ayrinti));
    QCOMPARE(blokBul(v2Bolumu(2), u"b_3_3"_s)->tablo->satirlar.size(), 5);
}

// Sunucu ızgarayı normalleştirir; yine de bozuk sayılar dizgiye taşmaz ve metin değişmez.
void TstKitaplarimKulliyat::bozuk_degerler_izgaradan_tasmaz()
{
    const QString parca = u"chunks/1-3.json"_s;
    const QString once = v2Bolumu(2).metin;
    v2Degistir(parca, "\"cols\":3", "\"cols\":2000000000");
    v2Degistir(parca, "\"rowspan\":2", "\"rowspan\":-7");
    v2Degistir(parca, "\"colspan\":2", "\"colspan\":1e300");
    v2Degistir(parca, "\"col\":2", "\"col\":-5");
    v2Degistir(parca, "\"width\":48,\"height\":32", "\"width\":0,\"height\":32");
    v2Degistir(parca, "\"asset\":\"028d", "\"asset\":\"../../028d");
    v2Degistir(parca, "\"number\":3,\"depth\":1", "\"number\":3,\"depth\":99");
    const Bolum b = v2Bolumu(2);
    QCOMPARE(b.metin, once);
    const Tablo& t = *blokBul(b, u"b_3_3"_s)->tablo;
    QVERIFY(t.sutunSayisi >= 1 && t.sutunSayisi <= 64);
    for (qsizetype s = 0; s < t.satirlar.size(); ++s)
        for (const TabloHucresi& h : t.satirlar[s].hucreler) {
            QVERIFY(h.sutun >= 0 && h.sutunAyir >= 1 && h.sutun + h.sutunAyir <= t.sutunSayisi);
            QVERIFY(h.satirAyir >= 1 && s + h.satirAyir <= t.satirlar.size());
        }
    // Ölçüsü ya da adı geçersiz resim yer tutucudur.
    for (const char* kimlik : {"b_3_4", "b_3_6"})
        QCOMPARE(blokBul(b, QString::fromLatin1(kimlik))->resim->varlik, QString());
    QCOMPARE(blokBul(v2Bolumu(1), u"b_2_7"_s)->liste->derinlik, 4);
}

// Sunucunun sınırları (R2: kenar ≤ 16384, ≤ 40 Mpx; liste numarası ±999 999 999; alt ≤ 1000, etiket ≤ 16 kod noktası):
// aşan ölçü yer tutucu olur, sayı ve metin kırpılır; bölüm metni değişmez.
void TstKitaplarimKulliyat::sinir_disi_degerler_kirpilir()
{
    const QString parca = u"chunks/1-3.json"_s;
    const QString once = v2Bolumu(2).metin;
    v2Degistir(parca, "\"width\":48,\"height\":32,\"alt\":\"Ay ışığında dağ\"",
               "\"width\":16385,\"height\":32,\"alt\":\"Ay ışığında dağ\"");
    v2Degistir(parca, "\"width\":40,\"height\":30,\"alt\":\"Çerçeve içinde renk geçişi\"",
               "\"width\":10000,\"height\":4001,\"alt\":\"Çerçeve içinde renk geçişi\"");
    v2Degistir(parca, "\"width\":48,\"height\":32,\"alt\":\"Dağ\"",
               "\"width\":16384,\"height\":2441,\"alt\":\"" + QByteArray("ğ").repeated(1500) + "\"");
    v2Degistir(parca, "\"label\":\"12\"", "\"label\":\"" + QString(u"𝔸"_s).repeated(20).toUtf8() + "\"");
    v2Degistir(parca, "\"number\":3,", "\"number\":-2000000000,");
    v2Degistir(parca, "\"number\":9,", "\"number\":5e20,");
    const Bolum iki = v2Bolumu(1), uc = v2Bolumu(2);
    QCOMPARE(uc.metin, once);
    QCOMPARE(blokBul(uc, u"b_3_4"_s)->resim->varlik, QString());   // kenar > 16384
    QCOMPARE(blokBul(uc, u"b_3_6"_s)->resim->varlik, QString());   // 40 010 000 piksel
    const ResimVerisi& dag = *blokBul(iki, u"b_2_18"_s)->resim;    // sınırda: 39 993 344 piksel
    QVERIFY(!dag.varlik.isEmpty());
    QCOMPARE(dag.genislik, 16384);
    QCOMPARE(dag.alt, QString(1000, u'ğ'));
    QCOMPARE(blokBul(v2Bolumu(0), u"b_1_4"_s)->etiket, QString(u"𝔸"_s).repeated(16));   // vekil çifti bölünmez
    QCOMPARE(blokBul(iki, u"b_2_7"_s)->liste->numara, -999999999);
    QCOMPARE(blokBul(iki, u"b_2_13"_s)->liste->numara, 999999999);
}

// Sunucu yalnız dört hiza yazar; bilinmeyen değer bölümü düşürmez, eksik değer gibi varsayılana düşer.
void TstKitaplarimKulliyat::bilinmeyen_hiza_varsayilana_duser()
{
    const QString parca = u"chunks/1-3.json"_s;
    v2Degistir(parca, "\"header\":true,\"alignment\":\"center\",\"content\":[{\"type\":\"text\",\"text\":\"ad\"}",
               "\"header\":true,\"alignment\":\"yana\",\"content\":[{\"type\":\"text\",\"text\":\"ad\"}");
    v2Degistir(parca, "\"id\":\"b_3_2\",\"type\":\"paragraph\",\"alignment\":\"center\"",
               "\"id\":\"b_3_2\",\"type\":\"paragraph\",\"alignment\":\"Center\"");
    QString ayrinti;
    QVERIFY2(kitaplarimPaketiniDenetle(nesne(), v2Kimligi, &ayrinti) == PaketDenetimi::Tamam, qPrintable(ayrinti));
    const Bolum b = v2Bolumu(2);
    QCOMPARE(blokBul(b, u"b_3_3"_s)->tablo->satirlar[0].hucreler[0].hiza, Hiza::Sol);
    QCOMPARE(blokBul(b, u"b_3_3"_s)->tablo->satirlar[0].hucreler[1].hiza, Hiza::Orta);
    QCOMPARE(blokBul(b, u"b_3_2"_s)->hiza, Hiza::IkiYana);
}

// UTF-16 ofsetleri: BMP dışı karakter (vekil çifti) iki birimdir; hücre ve blok sınırları kaymaz.
void TstKitaplarimKulliyat::bmp_disi_karakter_ofsetleri_bozmaz()
{
    const QString parca = u"chunks/1-3.json"_s;
    v2Degistir(parca, "\"text\":\"güneş\"", "\"text\":\"güneş𝔸\"");
    v2Degistir(parca, "\"text\":\"Tablo 1. Ölçümler\"", "\"text\":\"Tablo 1. 😀 Ölçümler\"");
    const Bolum b = v2Bolumu(2);
    QVERIFY(b.metin.contains(u"Tablo 1. 😀 Ölçümler"_s));
    int sonSon = 0;
    for (const Sayfa& s : b.sayfalar)
        for (const Blok& blok : s.bloklar)
            blok.herAkis([&](const QList<Parca>& akis) {
                for (const Parca& p : akis) {
                    QCOMPARE(b.metin.mid(p.bas, p.metin.size()), p.metin);
                    QVERIFY(p.bas >= sonSon);
                    sonSon = p.son();
                }
            });
    const Blok* tablo = blokBul(b, u"b_3_3"_s);
    QCOMPARE(tablo->tablo->satirlar[1].hucreler[0].parcalar[0].metin, u"güneş𝔸"_s);
    QCOMPARE(tablo->bas(), blokBul(b, u"b_3_2"_s)->son());
    QCOMPARE(blokBul(b, u"b_3_4"_s)->yer, tablo->son());
    QCOMPARE(b.metin.mid(tablo->bas(), tablo->son() - tablo->bas()).size(),
             u"addeğergüneş𝔸ışık12ısı (gündüz)7ayنور ışığı[2]3boş ve eksik hücreli, başa dön"_s.size());
}

// content'i olan bilinmeyen blok türü (sonraki biçim) paragraf gibi metne girer: sunucunun bölüm metni de onu katar.
void TstKitaplarimKulliyat::bilinmeyen_turlu_blok_metne_girer()
{
    const QString once = v2Bolumu(2).metin;
    v2Degistir(u"chunks/1-3.json"_s, "\"id\":\"b_3_5\",\"type\":\"paragraph\"", "\"id\":\"b_3_5\",\"type\":\"yeniTur\"");
    const Bolum b = v2Bolumu(2);
    QCOMPARE(b.metin, once);
    const Blok* blok = blokBul(b, u"b_3_5"_s);
    QCOMPARE(blok->tur, BlokTuru::Paragraf);
    QCOMPARE(b.metin.mid(blok->bas(), blok->son() - blok->bas()), u"Çerçeveli resim"_s);
}

// Sunucu bicimSurumu'nu hep pozitif tamsayı yazar; okunamayan değerli paket Tamam sayılmaz.
void TstKitaplarimKulliyat::bicim_surumu_okunamazsa_eksik()
{
    QByteArray simdiki = "\"bicimSurumu\":2";
    for (const QByteArray& kotu : {QByteArray("\"bicimSurumu\":\"2\""), QByteArray("\"bicimSurumu\":2.5"),
                                   QByteArray("\"bicimSurumu\":0"), QByteArray("\"bicimSurumu\":null"),
                                   QByteArray("\"bicimSurumuYok\":2")}) {
        v2Degistir(u"book.json"_s, simdiki, kotu);
        simdiki = kotu;
        QString ayrinti;
        QVERIFY2(kitaplarimPaketiniDenetle(nesne(), v2Kimligi, &ayrinti) == PaketDenetimi::Eksik, kotu.constData());
        QVERIFY(!ayrinti.isEmpty());
    }
}

void TstKitaplarimKulliyat::varlik_yolu_dogrulanir()
{
    const Kulliyat k = nesne();
    const QString ad = blokBul(v2Bolumu(0), u"b_1_2"_s)->resim->varlik;
    const QString yol = kitaplarim() + u'/' + v2Kimligi + u"/assets/"_s + ad;
    QCOMPARE(k.kitaplarimVarligi(v2Kimligi, ad), yol);
    const quint64 erisim = Kulliyat::buIsParcacigindakiErisim();
    k.kitaplarimVarligi(v2Kimligi, ad);
    QVERIFY(Kulliyat::buIsParcacigindakiErisim() > erisim);   // diske dokunur: iş parçacığı denetimine görünür
    QVERIFY(QFile::exists(yol));

    // Geçersiz adlar, o adda dosya bulunsa da.
    const QString onalti = ad.left(64);
    const QString varliklar = kitaplarim() + u'/' + v2Kimligi + u"/assets/"_s;
    for (const QString& kotu : {u"abc.png"_s, onalti + u".svg"_s, onalti.toUpper() + u".png"_s, ad + u'\n'})
        QVERIFY(QFile::copy(yol, varliklar + kotu));
    QVERIFY(QFile::copy(yol, kitaplarim() + u'/' + v2Kimligi + u"/x.png"_s));
    for (const QString& kotu : {u"../x.png"_s, u"abc.png"_s, onalti + u".svg"_s, onalti.toUpper() + u".png"_s, ad + u'\n',
                                onalti, u"../assets/"_s + ad, yol, QString()})
        QCOMPARE(k.kitaplarimVarligi(v2Kimligi, kotu), QString());
    QCOMPARE(k.kitaplarimVarligi(v2Kimligi, QString(64, u'0') + u".png"_s), QString());   // dosya yok
    QVERIFY(QDir().mkpath(varliklar + QString(64, u'1') + u".png"_s));
    QCOMPARE(k.kitaplarimVarligi(v2Kimligi, QString(64, u'1') + u".png"_s), QString());   // klasör

    QCOMPARE(k.kitaplarimVarligi(epubKimligi, ad), QString());   // başka kitabın varlığı
    QCOMPARE(k.kitaplarimVarligi(u"../kitaplarim/"_s + v2Kimligi, ad), QString());
    QCOMPARE(k.kitaplarimVarligi(u"herkul:risale:sozler"_s, ad), QString());
    QCOMPARE(Kulliyat(Kaynaklar::herkulKoku()).kitaplarimVarligi(v2Kimligi, ad), QString());   // Kitaplarım kökü yok
}

// R13 + R18 (Android `varlik_bagi_izlenmez` eşi): kitap klasörü, `assets` ya da dosyanın kendisi sembolik bağsa yol
// verilmez (paket klasörünün dışına çıkılamaz). Ad hileleri (NUL, tam genişlik rakam, noktasız ı, büyük harf uzantı,
// baştaki boşluk, sondaki "/", yüzde kodlu "..") de reddedilir.
void TstKitaplarimKulliyat::varlik_bagi_izlenmez()
{
    const Kulliyat k = nesne();
    const QString ad = blokBul(v2Bolumu(0), u"b_1_2"_s)->resim->varlik;
    const QString kitap = kitaplarim() + u'/' + v2Kimligi;
    const QString yol = kitap + u"/assets/"_s + ad;
    QCOMPARE(k.kitaplarimVarligi(v2Kimligi, ad), yol);
    const QString onalti = ad.left(64);

    // Ad hileleri (aynı adda dosya bulunsa bile).
    QString genis = ad;
    const QChar ilk = genis.at(0);   // tam genişlik karşılığı (U+FF10 '０', U+FF41 'ａ')
    genis[0] = ilk.isDigit() ? QChar(0xFF10 + ilk.digitValue()) : QChar(0xFF41 + (ilk.unicode() - u'a'));
    for (const QString& kotu : {onalti + QChar(0) + u".png"_s, ad + QChar(0), QChar(0) + ad, genis, onalti + u".gıf"_s,
                                onalti + u".PNG"_s, onalti + u".GIF"_s, u' ' + ad, ad + u' ', ad + u'/', u"%2e%2e/"_s + ad,
                                u"%2e%2e%2f"_s + ad, ad.toUpper()}) {
        QFile::copy(yol, kitap + u"/assets/"_s + QString(kotu).remove(QChar(0)).remove(u'/'));
        QCOMPARE(k.kitaplarimVarligi(v2Kimligi, kotu), QString());
    }

    // 1. Dosyanın kendisi kök dışındaki bir dosyaya bağ.
    const QString disari = m_kok.path() + u"/disari.png"_s;
    QVERIFY(QFile::copy(yol, disari));
    const QString bagAdi = QString(64, u'b') + u".png"_s;
    QVERIFY(QFile::link(disari, kitap + u"/assets/"_s + bagAdi));
    QVERIFY(QFileInfo(kitap + u"/assets/"_s + bagAdi).isFile());   // bağ izlenirse dosya görünür
    QCOMPARE(k.kitaplarimVarligi(v2Kimligi, bagAdi), QString());
    // Göreli bağ da.
    const QString goreli = QString(64, u'c') + u".png"_s;
    QVERIFY(QFile::link(u"../../../disari.png"_s, kitap + u"/assets/"_s + goreli));
    QVERIFY(QFileInfo(kitap + u"/assets/"_s + goreli).isFile());
    QCOMPARE(k.kitaplarimVarligi(v2Kimligi, goreli), QString());

    // 2. `assets` başka klasöre bağ.
    QVERIFY(QDir().rename(kitap + u"/assets"_s, m_kok.path() + u"/assets-disari"_s));
    QVERIFY(QFile::link(m_kok.path() + u"/assets-disari"_s, kitap + u"/assets"_s));
    QVERIFY(QFileInfo(yol).isFile());
    QCOMPARE(k.kitaplarimVarligi(v2Kimligi, ad), QString());
    QVERIFY(QFile::remove(kitap + u"/assets"_s));
    QVERIFY(QDir().rename(m_kok.path() + u"/assets-disari"_s, kitap + u"/assets"_s));
    QCOMPARE(k.kitaplarimVarligi(v2Kimligi, ad), yol);

    // 3. Kitap klasörü başka klasöre bağ.
    QVERIFY(QDir().rename(kitap, m_kok.path() + u"/kitap-disari"_s));
    QVERIFY(QFile::link(m_kok.path() + u"/kitap-disari"_s, kitap));
    QVERIFY(QFileInfo(yol).isFile());
    QCOMPARE(k.kitaplarimVarligi(v2Kimligi, ad), QString());
    QVERIFY(QFile::remove(kitap));
    QVERIFY(QDir().rename(m_kok.path() + u"/kitap-disari"_s, kitap));
    QCOMPARE(k.kitaplarimVarligi(v2Kimligi, ad), yol);
}

// n3: önbelleği unutturan klasör öneki (kitaplarimKlasoru) çözme yoluyla aynı biçimde: kök "..", sondaki "/" ya da
// göreli verilse de varlık yolu onunla başlar.
void TstKitaplarimKulliyat::varlik_klasor_oneki()
{
    const QString ad = blokBul(v2Bolumu(0), u"b_1_2"_s)->resim->varlik;
    for (const QString& kok : {kitaplarim(), kitaplarim() + u'/', m_kok.path() + u"/yok/../kitaplarim"_s,
                               QDir::current().relativeFilePath(kitaplarim()) + u'/'}) {
        const Kulliyat k(Kaynaklar::herkulKoku(), kok);
        const QString yol = k.kitaplarimVarligi(v2Kimligi, ad);
        QVERIFY2(!yol.isEmpty(), qPrintable(kok));
        QVERIFY2(yol.startsWith(k.kitaplarimKlasoru(v2Kimligi)), qPrintable(yol + u" / "_s + k.kitaplarimKlasoru(v2Kimligi)));
        QVERIFY(k.kitaplarimKlasoru(v2Kimligi).endsWith(v2Kimligi + u'/'));
    }
    QCOMPARE(nesne().kitaplarimKlasoru(u"../x"_s), QString());
}

// Yeni alanlar yalnız Kitaplarım biçiminde okunur: aynı dosya Risale olarak okununca model eskisi gibidir.
void TstKitaplarimKulliyat::risale_v2_alanlarini_okumaz()
{
    const Kulliyat k = nesne();
    KitapBilgisi kitap = *k.kitap(v2Kimligi);
    kitap.bicim = Bicim::Risale;
    for (int i = 0; i < int(k.bolumler(kitap).size()); ++i)
        for (const Sayfa& s : k.bolum(kitap, i).sayfalar)
            for (const Blok& b : s.bloklar) {
                QVERIFY(b.tur == BlokTuru::Paragraf || b.tur == BlokTuru::Baslik || b.tur == BlokTuru::Arapca);
                QVERIFY(!b.liste && !b.resim && !b.tablo && !b.alinti && !b.altyazi && b.etiket.isEmpty() && b.yer == 0);
                for (const Parca& p : b.parcalar)
                    QVERIFY(p.baglanti.isEmpty());
            }
}

// Tek parça dosyası 8 MB'a varabilir: denetim (ayrıştırma + özet) ve tek bölümün açılışı ölçülür. Sınırlar yüklü
// makinede Debug içindir; ölçülen süre çıktıdadır (ctest -V).
void TstKitaplarimKulliyat::buyuk_parca_suresi()
{
    const QString kimlik = u"u-"_s + QString(32, u'8');
    const QString klasor = kitaplarim() + u'/' + kimlik;
    QVERIFY(QDir().mkpath(klasor + u"/chunks"_s));
    const auto metinOgesi = [](const QString& m) { return QJsonObject{{u"type"_s, u"text"_s}, {u"text"_s, m}}; };
    const QString cumle = u"Işığın dağıldığı bu vadide söz sürer, yol uzar; kuşlar susar. "_s;
    constexpr int bolumSayisi = 20;
    QJsonArray toc, sayfaDizini, ozetler, sayfalar;
    for (int s = 1; s <= bolumSayisi; ++s) {
        QString metin;
        QJsonArray bloklar;
        for (int i = 0; i < 600; ++i) {   // paragraflar: bağlantılı, listeli
            QJsonObject bag = metinOgesi(u"bağlantı"_s);
            bag.insert(u"link"_s, u"#b_1_1"_s);
            QJsonObject blok{{u"id"_s, u"b_%1_%2"_s.arg(s).arg(i)}, {u"type"_s, u"paragraph"_s}, {u"alignment"_s, u"justify"_s},
                             {u"content"_s, QJsonArray{metinOgesi(cumle.repeated(4)), bag}}};
            if (i % 3 == 0)
                blok.insert(u"listItem"_s, QJsonObject{{u"ordered"_s, true}, {u"number"_s, i}, {u"depth"_s, 2}});
            metin += cumle.repeated(4) + u"bağlantı"_s;
            bloklar.append(blok);
        }
        QJsonArray satirlar;
        for (int r = 0; r < 160; ++r) {
            QJsonArray hucreler;
            for (int c = 0; c < 8; ++c) {
                hucreler.append(QJsonObject{{u"col"_s, c}, {u"colspan"_s, 1}, {u"rowspan"_s, 1}, {u"header"_s, r == 0},
                                            {u"alignment"_s, u"left"_s}, {u"content"_s, QJsonArray{metinOgesi(u"değer"_s)}}});
                metin += u"değer"_s;
            }
            satirlar.append(QJsonObject{{u"cells"_s, hucreler}});
        }
        bloklar.append(QJsonObject{{u"id"_s, u"b_%1_t"_s.arg(s)}, {u"type"_s, u"table"_s}, {u"cols"_s, 8}, {u"rows"_s, satirlar}});
        toc.append(QJsonObject{{u"id"_s, u"t%1"_s.arg(s)}, {u"title"_s, u"Bölüm %1"_s.arg(s)}, {u"pageNumber"_s, s}});
        sayfaDizini.append(QJsonObject{{u"pageNumber"_s, s}, {u"path"_s, u"chunks/b.json"_s}});
        sayfalar.append(QJsonObject{{u"pageNumber"_s, s}, {u"blocks"_s, bloklar}, {u"footnotes"_s, QJsonArray()}});
        ozetler.append(sha256(metin));
    }
    const QByteArray parca = QJsonDocument(sayfalar).toJson(QJsonDocument::Compact);
    QVERIFY2(parca.size() > 7'500'000 && parca.size() < 10'000'000, QByteArray::number(parca.size()));
    yaz(klasor + u"/chunks/b.json"_s, parca);
    const QJsonObject meta{{u"title"_s, u"Büyük"_s}, {u"bicimSurumu"_s, 2}, {u"metinOzetleri"_s, ozetler}};
    yaz(klasor + u"/book.json"_s,
        QJsonDocument(QJsonObject{{u"meta"_s, meta}, {u"toc"_s, toc}, {u"pagesIndex"_s, sayfaDizini},
                                  {u"chunksIndex"_s, QJsonArray{QJsonObject{{u"firstPage"_s, 1}, {u"lastPage"_s, bolumSayisi},
                                                                            {u"path"_s, u"chunks/b.json"_s}}}}})
            .toJson(QJsonDocument::Compact));

    const Kulliyat k = nesne();
    QElapsedTimer t;
    t.start();
    QVERIFY(kitaplarimPaketiniDenetle(k, kimlik) == PaketDenetimi::Tamam);
    const qint64 denetim = t.restart();
    const KitapBilgisi kitap = *k.kitap(kimlik);
    QCOMPARE(k.bolum(kitap, 7).sayfalar[0].bloklar.size(), 601);
    const qint64 sicak = t.restart();
    k.kitaplarimUnut(kimlik);
    const KitapBilgisi yeniden = *k.kitap(kimlik);
    QVERIFY(k.bolum(yeniden, 7).metin.size() > 0);   // ölçü de yeniden: en kötü açılış
    const qint64 soguk = t.elapsed();
    qInfo("%.1f MB parça: denetim %lld ms, önbellekten bölüm %lld ms, soğuk bölüm %lld ms", double(parca.size()) / 1e6,
          static_cast<long long>(denetim), static_cast<long long>(sicak), static_cast<long long>(soguk));
    QVERIFY(denetim < 10000);
    QVERIFY(sicak < 1000);
}

// A2 I1: seçimin gösterim metni (kopya) Android `HerkulSecimMetniTest` ile aynı fikstür ve aynı örnekler.
namespace {
std::pair<int, int> aralik(const Bolum& b, const QString& bas, const QString& son, int sonundan = 0)
{
    const int a = int(b.metin.indexOf(bas, sonundan));
    return {a, int(b.metin.indexOf(son, a) + son.size())};
}
} // namespace

void TstKitaplarimKulliyat::secim_gosterimi_hucre_ve_blok_ayraci()
{
    const Bolum uc = v2Bolumu(2);
    const Blok* tablo = blokBul(uc, u"b_3_3"_s);
    QVERIFY(tablo && tablo->tablo);
    const auto goster = [&](const QString& bas, const QString& son) {
        const auto [a, b] = aralik(uc, bas, son, tablo->bas());
        return secimGosterimi(uc, a, b);
    };
    // Aynı satırın hücreleri " | ", satır değişimi satır sonu.
    QCOMPARE(goster(u"ad"_s, u"değer"_s), u"ad | değer"_s);
    QCOMPARE(goster(u"değer"_s, u"güneş"_s), u"değer\ngüneş"_s);
    QCOMPARE(goster(u"ışık"_s, u"12"_s), u"ışık | 12"_s);
    QCOMPARE(goster(u"ğer"_s, u"ışı"_s), u"ğer\ngüneş | ışı"_s);
    // Tek hücrenin içi olduğu gibi.
    QCOMPARE(goster(u"ısı"_s, u"(gündüz)"_s), u"ısı (gündüz)"_s);
    // Bloklar arasında satır sonu: başlık sonraki paragrafa yapışmaz.
    const auto [a, b] = aralik(uc, u"Son Bölüm"_s, u"Tablodan"_s);
    QCOMPARE(secimGosterimi(uc, a, b), u"Son Bölüm\nTablodan"_s);
    // Tablonun sonundan sonraki blok da ayrılır.
    const auto [c, d] = aralik(uc, u"başa dön"_s, u"Çerçeveli"_s);
    QCOMPARE(secimGosterimi(uc, c, d), u"başa dön\nÇerçeveli"_s);
}

void TstKitaplarimKulliyat::secim_gosterimi_bosluk_ve_sinirlar()
{
    const Bolum bir = v2Bolumu(0), iki = v2Bolumu(1);
    // "Dağın önündeki yol uzundu. " boşlukla biter; sayfa işareti ve resimden sonraki paragraftan önce ayraç konmaz.
    const auto [a, b] = aralik(iki, u"uzundu."_s, u"Resimden"_s);
    QCOMPARE(secimGosterimi(iki, a, b), u"uzundu. Resimden"_s);
    const auto [e, f] = aralik(bir, u"etti."_s, u"Şekil"_s);
    QCOMPARE(secimGosterimi(bir, e, f), u"etti.\nŞekil"_s);
    QCOMPARE(secimGosterimi(bir, -5, int(bir.metin.size()) + 5).remove(u'\n'), bir.metin);
    QCOMPARE(secimGosterimi(bir, 10, 4), QString());
}

// Örnekler Android HerkulSecimMetniTest.secim_ortusur_unicode_boslugu_yok_sayar ile aynı: iki istemcide tek kural.
void TstKitaplarimKulliyat::secim_ortusur_unicode_boslugu_yok_sayar()
{
    const Bolum uc = v2Bolumu(2);
    const int bas = int(uc.metin.indexOf(u"güneş"_s)), son = int(uc.metin.indexOf(u"12ısı"_s)) + 2;
    QCOMPARE(uc.metin.mid(bas, son - bas), u"güneşışık12"_s);
    // Boşluk, satır sonu, sekme, NBSP, dar NBSP, em boşluğu, ideografik boşluk, satır/paragraf ayırıcı, U+001F.
    for (const char16_t c : {u' ', u'\n', u'\t', u'\u00A0', u'\u202F', u'\u2003', u'\u3000', u'\u2028', u'\u2029', char16_t(0x1F)})
        QVERIFY2(secimOrtusur(uc, bas, son, u"güneş"_s + QChar(c) + u"ışık"_s + QChar(c) + u"12"_s),
                 qPrintable(u"U+%1"_s.arg(int(c), 4, 16, QChar(u'0'))));
    // Boşluk sayılmayanlar: sıfır genişlikli boşluk, NEL; başka harf.
    for (const char16_t c : {u'\u200B', char16_t(0x85), u'x'})
        QVERIFY2(!secimOrtusur(uc, bas, son, u"güneş"_s + QChar(c) + u"ışık12"_s),
                 qPrintable(u"U+%1"_s.arg(int(c), 4, 16, QChar(u'0'))));
    QVERIFY(!secimOrtusur(uc, bas, bas, QString()));
}

QTEST_GUILESS_MAIN(TstKitaplarimKulliyat)
#include "tst_kitaplarim_kulliyat.moc"

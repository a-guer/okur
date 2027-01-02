// Task 13: ekran görüntüsü kipi. Fikstür (geçici veri dizini) süreç içinde, `kelam-okur --ekran-al` ise ayrı süreç
// olarak sınanır (gerçek pencere, gerçek QML). Yazılım çizicisine düşen ortamda uygulama 3 ile çıkar; sınama
// önce offscreen, sonra (varsa) xvfb-run + xcb dener, ikisi de olmazsa atlar.
// Sözlük II Task 10: Lügat ve Kelimeler ekranları; fikstürün sözlük kayıtları sözleşmede (telefon onları olduğu gibi
// uygular), sözlük önbelleği Lügat panelini ağsız doldurur.

#include "arayuz/EkranAl.h"
#include "arayuz/KutuphaneModeli.h"
#include "cekirdek/Kaynaklar.h"
#include "cekirdek/arama/Katlama.h"
#include "cekirdek/depo/Depo.h"
#include "cekirdek/depo/Hlc.h"
#include "cekirdek/hesap/HesapDeposu.h"
#include "arayuz/IsaretlerModeli.h"
#include "cekirdek/hesap/SirDeposu.h"
#include "cekirdek/isaret/IsaretBelgeleri.h"
#include "cekirdek/konum/Konum.h"
#include "cekirdek/kulliyat/Kulliyat.h"
#include "cekirdek/okuma/KitapDurumu.h"
#include "cekirdek/orman/OrmanGunleri.h"
#include "cekirdek/plan/PlanAlici.h"
#include "cekirdek/plan/PlanDosyasi.h"
#include "cekirdek/plan/PlanHesabi.h"
#include "cekirdek/sozluk/Baglam.h"
#include "cekirdek/sozluk/SozlukAdAlanlari.h"
#include "cekirdek/sozluk/SozlukBelgeleri.h"
#include "cekirdek/sozluk/SozlukJson.h"
#include "cekirdek/sozluk/SozlukOnbellegi.h"
#include "cekirdek/sozluk/SozlukOzeti.h"

#include "yardimci/Varlik.h"
#include "yardimci/Yavas.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QImage>
#include <QProcess>
#include <QQmlApplicationEngine>
#include <QRegularExpression>
#include <QSet>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QtTest>

using namespace kelam;
using namespace Qt::StringLiterals;

namespace {

KitapDurumu durum(Depo& depo, const QString& kimlik)
{
    const std::optional<Kayit> k = depo.kayit(u"kitap"_s, kimlik);
    if (!k)
        return {};
    return KitapDurumu::belgeden(kimlik, k->doc, k->silindi);
}

struct Kosu {
    int kod = -1;
    QString cikti;
};

Kosu kos(const QStringList& onEk, const QStringList& argumanlar, const QString& platform)
{
    QProcess p;
    QProcessEnvironment ortam = QProcessEnvironment::systemEnvironment();
    ortam.insert(u"QT_QPA_PLATFORM"_s, platform);
    ortam.insert(u"QT_SCALE_FACTOR"_s, u"2"_s);
    p.setProcessEnvironment(ortam);
    p.setProcessChannelMode(QProcess::MergedChannels);
    QStringList hepsi = onEk;
    hepsi << QStringLiteral(KELAM_OKUR_YOLU) << argumanlar;
    p.start(hepsi.takeFirst(), hepsi);
    if (!p.waitForFinished(240000)) {
        p.kill();
        p.waitForFinished();
        return {-1, QString::fromLocal8Bit(p.readAll())};
    }
    return {p.exitStatus() == QProcess::NormalExit ? p.exitCode() : -1, QString::fromLocal8Bit(p.readAll())};
}

// --ekran-al'ı önce offscreen'de, yazılım çizicisine düşerse (3: RHI yok) xvfb-run + xcb ile çalıştırır. Hiçbiri
// RHI vermezse atla dolar.
Kosu goruntuKos(const QStringList& arg, QString* atla)
{
    Kosu k = kos({}, arg, u"offscreen"_s);
    if (k.kod != 3)
        return k;
    if (!k.cikti.contains(u"RHI yok"_s))
        return k;
    const QString xvfb = QStandardPaths::findExecutable(u"xvfb-run"_s);
    if (xvfb.isEmpty()) {
        *atla = u"offscreen yazılım çizicisinde (RHI yok) ve xvfb-run yok"_s;
        return k;
    }
    k = kos({xvfb, u"-a"_s, u"-s"_s, u"-screen 0 3000x2000x24"_s}, arg, u"xcb"_s);
    if (k.kod == 3)
        *atla = u"xvfb'de de RHI yok"_s;
    return k;
}

// Basılı sayfanın gövde bloklarındaki kelimeler: katlı biçim → özgün yazılış.
QHash<QString, QString> sayfaKelimeleri(const Kulliyat& kulliyat, const QString& kimlik, int no)
{
    QHash<QString, QString> sonuc;
    const KitapBilgisi kitap = *kulliyat.kitap(kimlik);
    const QList<BolumBilgisi> bolumler = kulliyat.bolumler(kitap);
    static const QRegularExpression kelime(uR"([\p{L}\p{M}\p{N}]+(?:['’\-][\p{L}\p{M}\p{N}]+)*)"_s,
                                          QRegularExpression::UseUnicodePropertiesOption);
    for (int b = 0; b < bolumler.size(); ++b) {
        if (!bolumler[b].sayfaNolari.contains(no))
            continue;
        const Bolum bolum = kulliyat.bolum(kitap, b);
        for (const Sayfa& s : bolum.sayfalar) {
            if (s.no != no)
                continue;
            for (const Blok& blok : s.bloklar) {
                const QString metin = bolum.metin.mid(blok.bas(), blok.son() - blok.bas());
                for (auto it = kelime.globalMatch(metin); it.hasNext();) {
                    const QString w = it.next().captured();
                    sonuc.insert(katliAnahtar(w), w);
                }
            }
        }
    }
    return sonuc;
}

// Seçili kelime halkası: kutunun (1×) 1 px dışındaki 2 px'lik bantta vurgu rengine yakın piksel sayısı (2×).
int halkaPikseli(const QImage& g, const QRectF& kutu, QColor vurgu)
{
    int n = 0;
    const QRect ic = QRectF(kutu.x() * 2, kutu.y() * 2, kutu.width() * 2, kutu.height() * 2).toAlignedRect();
    const QRect dis = ic.adjusted(-8, -8, 8, 8);
    for (int y = dis.top(); y <= dis.bottom(); ++y)
        for (int x = dis.left(); x <= dis.right(); ++x) {
            if (ic.adjusted(1, 1, -1, -1).contains(x, y) || !g.rect().contains(x, y))
                continue;
            const QColor c = g.pixelColor(x, y);
            if (std::abs(c.red() - vurgu.red()) + std::abs(c.green() - vurgu.green())
                    + std::abs(c.blue() - vurgu.blue()) < 60)
                ++n;
        }
    return n;
}

// Görüntüde (seyrek ızgarada) kaç ayrı renk var.
int renkSayisi(const QImage& g)
{
    QSet<QRgb> renkler;
    for (int y = 0; y < g.height(); y += 37)
        for (int x = 0; x < g.width(); x += 41)
            renkler.insert(g.pixel(x, y));
    return int(renkler.size());
}

} // namespace

class TstEkranAl : public QObject {
    Q_OBJECT

private slots:
    // 15 ekran × 2 tema = 30 görüntü (Sözlük II: lugat, kelimeler; okuma araçları: notlar, plan; masaüstü Orman:
    // orman-ada, orman-harita, orman-bos, orman-esitleme-kapali); ek ekranlar yalnız adıyla.
    void ekran_listesi()
    {
        QCOMPARE(EkranAl::ekranlar(), (QStringList{u"kutuphane"_s, u"okuma"_s, u"cift-sayfa"_s, u"icindekiler"_s,
                                                   u"arama"_s, u"ayarlar"_s, u"lugat"_s, u"kelimeler"_s,
                                                   u"notlar"_s, u"plan"_s, u"orman-ada"_s, u"orman-harita"_s,
                                                   u"orman-bos"_s, u"orman-esitleme-kapali"_s, u"baglan"_s}));
        QCOMPARE(EkranAl::ekEkranlar(), (QStringList{u"okuma-kaydirilmis"_s, u"buyuk-pencere"_s, u"kelimelerim"_s,
                                                     u"ayarlar-esitleme"_s, u"hesap-bildirimi"_s,
                                                     u"hesap-bildirimi-surum1"_s, u"kayit-onayi"_s,
                                                     u"ayarlar-kayitlar"_s, u"ayarlar-kayit-silme"_s, u"cikis-sorusu"_s,
                                                     u"ayarlar-baglanti-yok"_s, u"ayarlar-baglanti-var"_s,
                                                     u"baglan-baglanti-yok"_s, u"lugat-baglanti-yok"_s,
                                                     u"ayarlar-sunucu-farkli"_s, u"anytype-secim"_s,
                                                     u"anytype-giris"_s, u"anytype-yeni-hesap"_s,
                                                     u"anytype-hazirlaniyor"_s, u"anytype-kurulum-hatasi"_s,
                                                     u"ayarlar-anytype"_s, u"ayarlar-anytype-hata"_s,
                                                     // dal düzeltmesi: P46, I1, I3
                                                     u"ayarlar-anytype-ifade-kaydedilmiyor"_s, u"ayarlar-anytype-cikis"_s,
                                                     u"ayarlar-anytype-guncelle"_s, u"anytype-ifade-yeniden"_s,
                                                     u"ayarlar-anytype-cikis-yuklenmemis"_s,
                                                     u"okuma-kaydetmiyor"_s, u"okuma-bekleniyor"_s,
                                                     u"okuma-yanit-yok"_s, u"okuma-kapatiliyor"_s,
                                                     // Görev 8: okuma düzeninin eşleri ve metin türleri
                                                     u"okuma-sepya"_s, u"okuma-literata"_s, u"okuma-souven"_s,
                                                     u"okuma-dar"_s, u"okuma-genis"_s, u"okuma-aa"_s,
                                                     u"okuma-tutamak"_s, u"okuma-surukle"_s,
                                                     u"cift-sayfa-sepya"_s, u"cift-sayfa-literata"_s,
                                                     u"cift-sayfa-souven"_s, u"lugat-vurgu"_s,
                                                     // Aşama 2 Görev 9: Lügat'ta Anytype noktası, salt okunur not
                                                     u"lugat-anytype"_s, u"lugat-kaydetmiyor"_s,
                                                     u"kelimeler-anytype"_s, u"lugat-not-bekliyor"_s,
                                                     // Görev 9 düzeltme 3: yazılamayan notlar (şerit, pencere)
                                                     u"kelimeler-yazilamayan"_s,
                                                     // Kelime kartları
                                                     u"tekrar"_s, u"tekrar-mana"_s, u"tekrar-bitti"_s, u"tekrar-bos"_s,
                                                     // Okur istekleri (2026-12-24)
                                                     u"lugat-rengi-kaldirilmis"_s, u"lugat-obek"_s,
                                                     u"lugat-obek-madde"_s, u"lugat-obek-baska"_s, u"lugat-tamlama"_s, u"lugat-ayrinti"_s,
                                                     // Okur istekleri (2027-01-01)
                                                     u"lugat-kok"_s,
                                                     u"lugat-kok-zincir"_s,
                                                     u"lugat-kok-kapali"_s,
                                                     u"buyuk-pencere-kok"_s,
                                                     u"sozlukte-ara"_s,
                                                     u"cift-sayfa-sozlukte-ara"_s,
                                                     u"kelimeler-sozlukte"_s,
                                                     u"tdv-bul"_s,
                                                     u"tdv-soruluyor"_s,
                                                     u"tdv-cevap"_s,
                                                     u"cift-sayfa-tdv-cevap"_s,
                                                     u"tdv-cevap-baska"_s,
                                                     u"tdv-cevap-kelimeyle"_s,
                                                     u"tdv-cevap-yok"_s,
                                                     u"sozluk-bildirimi"_s,
                                                     // Soru kutusu (2027-01-02)
                                                     u"soru-kutusu"_s, u"soru-kutusu-soruluyor"_s, u"soru-kutusu-acilan"_s,
                                                     u"soru-kutusu-kelimeyle"_s, u"kutuphane-soru"_s,
                                                     u"sayfa-notu"_s,
                                                     u"cift-sayfa-notu"_s, u"cift-sayfa-notu-sag"_s, u"alti-renk"_s,
                                                     u"solma"_s, u"ayarlar-solma"_s,
                                                     u"dipnot-penceresi"_s,
                                                     u"dipnot-penceresi-risale"_s, u"dipnot-penceresi-uzun"_s,
                                                     // Görev 8d: üst çubukta Anytype durumu, "Kitaplar" alanı yok
                                                     u"okuma-anytype-esitli"_s, u"okuma-anytype-esitleniyor"_s,
                                                     u"okuma-anytype-cevrimdisi"_s, u"okuma-anytype-bagli-degil"_s,
                                                     u"okuma-anytype-kurulmadi"_s, u"okuma-anytype-ipucu"_s,
                                                     u"okuma-anytype-uzun"_s, u"ayarlar-anytype-alan-yok"_s,
                                                     // Görev 8b: yazma kapısı ve çıkış beklemesi
                                                     u"okuma-anytype-bekliyor"_s, u"okuma-anytype-ilk-esitleme"_s,
                                                     u"ayarlar-anytype-cikis-bekle"_s, u"ayarlar-anytype-cikis-bekleniyor"_s,
                                                     u"ayarlar-anytype-yine-de-cik"_s, u"ayarlar-anytype-cikis-acilamiyor"_s,
                                                     u"ayarlar-anytype-cikis-alan-yok"_s, u"ayarlar-anytype-cikis-okur-kapali"_s,
                                                     u"okuma-anytype-sunucu-yok"_s,
                                                     u"ayarlar-anytype-sunucu-yok"_s,
                                                     // Genel denetim (m2): Anytype eşitleme hatası (kapı 5)
                                                     u"okuma-anytype-esitlenemiyor"_s, u"ayarlar-anytype-esitlenemiyor"_s,
                                                     u"ayarlar-anytype-okur-kapali"_s, u"ayarlar-anytype-acilamiyor"_s,
                                                     u"ayarlar-anytype-kelime-aktarimi"_s, u"ayarlar-anytype-kaydetmiyor"_s,
                                                     // Aşama 3 Görev 7b: Arapça yazı tipi seçeneği
                                                     u"ayarlar-anytype-arapca"_s, u"ayarlar-anytype-arapca-yok"_s,
                                                     u"ayarlar-anytype-arapca-hata"_s, u"ayarlar-anytype-arapca-kaldirilmis"_s,
                                                     // kitap ekleme
                                                     u"kitaplarim"_s, u"kitaplarim-okuma"_s,
                                                     u"kitap-onay"_s, u"kitap-ekleme"_s,
                                                     // Markdown M11: Kitap ekle penceresi ve Kopyalandı anı
                                                     u"kitap-ekle"_s, u"kitap-ekle-kopyalandi"_s,
                                                     u"kitap-indirme"_s,
                                                     u"kitap-birakma"_s,
                                                     u"kitap-menu"_s, u"kitap-silme"_s, u"kitap-uzerine-yazma"_s,
                                                     u"ayarlar-kitaplarim"_s,
                                                     u"ayarlar-kitap-onayi"_s,
                                                     u"ayarlar-sunum-kapali"_s, u"ayarlar-sunum-acik"_s,
                                                     u"ayarlar-sunum-bekliyor"_s, u"ayarlar-sunum-pasif"_s,
                                                     u"ayarlar-sunum-izni"_s,
                                                     u"gruptan"_s, u"kitap-paylas"_s,
                                                     u"kitap-paylas-hata"_s, u"kitap-birakma-onayi"_s,
                                                     u"kitap-menu-paylasilan"_s, u"kitap-silme-paylasilan"_s,
                                                     // Görev 9: tam ekran resim ve bağlantı onayı
                                                     u"kitap-resim"_s, u"kitap-baglanti"_s,
                                                     u"cift-sayfa-kitap-resim"_s, u"cift-sayfa-kitap-baglanti"_s,
                                                     // A1 kapanışı: boş raf ipucu (M12), "eklendi" iletisi (M13)
                                                     u"kitap-bos-raf"_s, u"kitap-eklendi"_s,
                                                     // Eşlik dalgası: mailto onayı ve not taslağı
                                                     u"kitap-baglanti-eposta"_s, u"kitap-baglanti-eposta-acilmaz"_s,
                                                     u"kitap-not-taslagi"_s, u"kitap-not-taslagi-atildi"_s,
                                                     u"kitap-pdf-kartlari"_s, u"kitap-menu-pdf"_s,
                                                     u"kitap-bilgi-duzenle"_s, u"kitap-bilgi-duzenle-hata"_s,
                                                     // Görev 14: PDF sayfa denetim işareti, Aslını göster, bekleyen
                                                     // bölüm, taranmış uyarısı
                                                     u"kitap-pdf-isaret"_s, u"kitap-pdf-asil"_s, u"kitap-pdf-bekleyen"_s,
                                                     u"kitap-pdf-taranmis"_s, u"cift-sayfa-kitap-pdf-isaret"_s,
                                                     u"cift-sayfa-kitap-pdf-asil"_s, u"cift-sayfa-kitap-pdf-bekleyen"_s,
                                                     u"cift-sayfa-kitap-pdf-taranmis"_s,
                                                     // T14 düzeltme 1: İçindekiler'de bekleyen satır, panelin hata
                                                     // hâli, klavye odağındaki denetim işareti
                                                     u"kitap-pdf-icindekiler"_s, u"kitap-pdf-asil-hata"_s,
                                                     u"kitap-pdf-isaret-odak"_s,
                                                     // Bağlantıdan ekle paneli (Görev 7)
                                                     u"baglanti-paneli"_s, u"baglanti-paneli-sepya"_s,
                                                     u"baglanti-paneli-duzenleme"_s, u"baglanti-paneli-cikarildi"_s,
                                                     u"baglanti-paneli-yukleniyor"_s, u"baglanti-paneli-hata"_s,
                                                     u"baglanti-paneli-resim"_s,
                                                     // Görev 11 Ruling B33: yeniden çizim önce gösterilir
                                                     u"baglanti-paneli-guncellendi"_s,
                                                     u"metin-baslik"_s,
                                                     u"metin-onsoz"_s, u"metin-dipnot"_s, u"metin-siir"_s,
                                                     u"metin-arapca"_s, u"metin-farsca"_s, u"metin-kaynakca"_s,
                                                     u"metin-imza"_s,
                                                     u"defter"_s, u"defter-acik"_s, u"defter-cift"_s, u"defter-salt-okunur"_s,
                                                     u"defter-bos"_s, u"defter-onceki"_s, u"defter-onceki-acik"_s,
                                                     u"defter-cihazlar"_s, u"defter-cihazlar-acik"_s, u"defter-cihazlar-cift"_s,
                                                     u"defter-cihazlar-ipucu"_s, u"defter-cihazlar-devam"_s,
                                                     // birleşme (okuma-duzeni → anytype): Defter'den açılan dipnot,
                                                     // Defter'in metninde vurgular
                                                     u"defter-dipnot"_s, u"defter-vurgu"_s, u"defter-not"_s,
                                                     u"defter-menu"_s,
                                                     // Görev 9: Not al, 📓, silme onayı, Notlar'da düzenleme
                                                     u"not-al-cubuk"_s, u"not-al-defter"_s, u"not-isaretli-sayfa"_s,
                                                     u"not-isaretli-sayfa-ipucu"_s, u"not-silme-onayi"_s,
                                                     u"notlar-not-duzenleme"_s, u"notlar-silme-onayi"_s,
                                                     u"notlar-silme-onayi-vurgu"_s, u"not-arapca"_s, u"not-bolum-notu"_s,
                                                     // Görev 9b: kendiliğinden renkli vurgu ve vurgu notları
                                                     u"vurgu-cubuk"_s, u"vurgu-sayfa"_s, u"vurgu-menu"_s,
                                                     u"vurgu-menu-notlu"_s, u"vurgu-sil-sorusu"_s, u"vurgu-defter"_s}));
        for (const QString& ad : EkranAl::metinEkranlari())
            QVERIFY(EkranAl::ekEkranlar().contains(ad));
    }

    // Metin türü ekranlarının hedefleri aranarak bulunur ve istenen türdedir (herkul.org eşleriyle karşılaştırılacak
    // yerler: Sözler s. 27 başlığı, Kırık Testi 1 Önsöz'ün 3. sayfası, ilk dipnotlu bölüm başı, "Bir bîçare âşığım",
    // ilk Arapça blok; Kalbin Zümrüt Tepeleri 1'in ilk Farsça bloğu ve kaynakçası; Asrın Getirdiği Tereddütler 1'de
    // "Safvet Senih" imzası).
    void metin_hedefleri()
    {
        sinama::kulliyatGerek();
        const auto kulliyat = std::make_shared<const Kulliyat>(Kaynaklar::herkulKoku());
        struct Beklenen { QString ekran, kitap; BlokTuru tur; QString metin; };
        const QString kt1 = u"herkul:pirlanta:kirik-testi1-kirik-testi-182"_s;
        const QString kzt1 = u"herkul:pirlanta:kalbin-zumrut-tepeleri1-187"_s;
        const QList<Beklenen> beklenen{
            {u"metin-baslik"_s, u"herkul:risale:sozler"_s, BlokTuru::Baslik, {}},
            {u"metin-onsoz"_s, kt1, BlokTuru::Paragraf, {}},
            {u"metin-dipnot"_s, kt1, BlokTuru::Paragraf, {}},
            {u"metin-siir"_s, kt1, BlokTuru::Siir, u"Bir bîçare âşığım"_s},
            {u"metin-arapca"_s, kt1, BlokTuru::Arapca, {}},
            {u"metin-farsca"_s, kzt1, BlokTuru::Farsca, {}},
            {u"metin-kaynakca"_s, kzt1, BlokTuru::Kaynakca, {}},
            {u"metin-imza"_s, u"herkul:pirlanta:asrin-getirdigi-tereddutler1-144"_s, BlokTuru::Imza, u"Safvet Senih"_s}};
        QCOMPARE(beklenen.size(), EkranAl::metinEkranlari().size());
        for (const Beklenen& b : beklenen) {
            const auto h = EkranAl::metinHedefi(*kulliyat, b.ekran);
            QVERIFY2(h, qPrintable(b.ekran));
            QCOMPARE(h->kitap, b.kitap);
            const KitapBilgisi kitap = *kulliyat->kitap(h->kitap);
            const Bolum bolum = kulliyat->bolum(kitap, h->bolum);
            QVERIFY(h->git <= h->bas && h->bas < h->son && h->son <= bolum.metin.size());
            const QString metin = bolum.metin.mid(h->bas, h->son - h->bas);
            if (b.ekran != u"metin-onsoz"_s && b.ekran != u"metin-dipnot"_s && b.ekran != u"metin-baslik"_s)
                QCOMPARE(int(h->tur), int(b.tur));
            if (!b.metin.isEmpty())
                QVERIFY2(metin.contains(b.metin), qPrintable(b.ekran + u": "_s + metin.left(80)));
            // Gidilen yer hedefin basılı sayfasının (dipnotta bölümün) başı.
            int sayfa = -1;
            for (int i = 0; i < bolum.sayfalar.size() && sayfa < 0; ++i)
                for (const Blok& blok : bolum.sayfalar[i].bloklar)
                    if (blok.bas() <= h->bas && h->bas < blok.son())
                        sayfa = i;
            QVERIFY2(sayfa >= 0, qPrintable(b.ekran));
            if (b.ekran == u"metin-dipnot"_s) {
                QCOMPARE(h->git, 0);
                QCOMPARE(sayfa, 0);
                QVERIFY(h->isaret);
                // Bu, Kırık Testi 1'de ilk sayfasında işaret olan ilk bölüm.
                for (int i = 0; i < h->bolum; ++i) {
                    const Bolum onceki = kulliyat->bolum(kitap, i);
                    for (const Blok& blok : onceki.sayfalar.value(0).bloklar)
                        for (const Parca& p : blok.parcalar)
                            QVERIFY(p.tur != ParcaTuru::DipnotIsareti || p.numara || p.hedef.isEmpty());
                }
            } else {
                QVERIFY(!h->isaret);
            }
            if (b.ekran == u"metin-onsoz"_s) {
                QCOMPARE(kulliyat->bolumler(kitap)[h->bolum].baslik.trimmed(), u"Önsöz"_s);
                QCOMPARE(sayfa, 2);
            }
            if (b.ekran == u"metin-baslik"_s) {
                // Sayfanın başından (bölüm başlığından sonraki ilk blok görünür); sayfada ara başlık var.
                QCOMPARE(bolum.sayfalar[sayfa].no, std::optional<int>(27));
                const auto ilk = std::find_if(bolum.sayfalar[sayfa].bloklar.cbegin(), bolum.sayfalar[sayfa].bloklar.cend(),
                                              [](const Blok& x) { return x.tur != BlokTuru::Baslik; });
                QCOMPARE(h->bas, ilk->bas());
                QCOMPARE(h->git, 0);
                QVERIFY(std::any_of(bolum.sayfalar[sayfa].bloklar.cbegin(), bolum.sayfalar[sayfa].bloklar.cend(),
                                    [](const Blok& x) { return x.tur == BlokTuru::Baslik; }));
            }
        }
    }

    // Risale'nin dipnot pencereleri: Sözler'in ilk işareti ve külliyatın en uzun notunun (Mesnevî s. 175) işareti.
    void dipnot_penceresi_hedefleri()
    {
        sinama::kulliyatGerek();
        const Kulliyat kulliyat(Kaynaklar::herkulKoku());
        for (const auto& [ekran, kitap, enAz] : {std::tuple{u"dipnot-penceresi-risale"_s, u"herkul:risale:sozler"_s, 1},
                                                 std::tuple{u"dipnot-penceresi-uzun"_s, u"herkul:risale:mesnevi-i-nuriye"_s, 6000}}) {
            const auto h = EkranAl::metinHedefi(kulliyat, ekran);
            QVERIFY2(h, qPrintable(ekran));
            QCOMPARE(h->kitap, kitap);
            QVERIFY(h->isaret && h->git <= h->bas);
            const Bolum b = kulliyat.bolum(*kulliyat.kitap(kitap), h->bolum);
            qsizetype uzunluk = 0;
            for (int si = 0; si < b.sayfalar.size(); ++si)
                for (const Blok& x : b.sayfalar[si].bloklar)
                    for (const Parca& p : x.parcalar)
                        if (p.tur == ParcaTuru::DipnotIsareti && p.bas == h->bas)
                            uzunluk = dipnotMetni(b, si, p.hedef).size();
            QVERIFY2(uzunluk >= enAz, qPrintable(u"%1: %2"_s.arg(ekran).arg(uzunluk)));
        }
    }

    // Görev 9: KELAM_EKRAN_KITAP/BOLUM/SAYFA verilince "dipnot-penceresi" o sayfanın ilk notlu hapına basar (InDesign,
    // Word ve başka bölümdeki notların penceresini görmek için).
    void dipnot_penceresi_secilen_sayfada()
    {
        sinama::kulliyatGerek();
        const Kulliyat kulliyat(Kaynaklar::herkulKoku());
        const QString kt14 = u"herkul:pirlanta:buhranli-gunler-ve-umit-atlasimiz-kirik-testi-14-170"_s;
        qputenv("KELAM_EKRAN_KITAP", kt14.toUtf8());
        qputenv("KELAM_EKRAN_BOLUM", "2");
        qputenv("KELAM_EKRAN_SAYFA", "3");
        const auto h = EkranAl::metinHedefi(kulliyat, u"dipnot-penceresi"_s);
        qunsetenv("KELAM_EKRAN_KITAP");
        qunsetenv("KELAM_EKRAN_BOLUM");
        qunsetenv("KELAM_EKRAN_SAYFA");
        QVERIFY(h);
        QCOMPARE(h->kitap, kt14);
        QCOMPARE(h->bolum, 1);
        QVERIFY(h->isaret);
        const Bolum b = kulliyat.bolum(*kulliyat.kitap(kt14), 1);
        QCOMPARE(h->git, b.sayfalar[2].bloklar.first().bas());
        QCOMPARE(b.metin.mid(h->bas, h->son - h->bas), u"7"_s);   // s. 3'ün ilk işareti; notu son bölümde
        QCOMPARE(dipnotMetni(b, 2, u"footnote-159"_s).left(1), u"7"_s);
    }

    // Her metin türü ekranı hedefini gösterirken alınır: uygulama hedefin görünür olduğunu "hedef <png> … gorunur" diye
    // yazar (görünmezse 4 ile biter). Görev 8'in ayar sıfırlaması: Literata'lı ekrandan sonra Lora'ya döner.
    void metin_turleri_gorunur()
    {
        sinama::kulliyatGerek();
        KELAM_YAVAS();
        QTemporaryDir dizin;
        QString atla;
        QStringList arg{u"--ekran-al"_s, dizin.path()};
        for (const QString& ad : EkranAl::metinEkranlari())
            arg << u"--ekran"_s << ad;
        const Kosu k = goruntuKos(arg, &atla);
        if (!atla.isEmpty())
            QSKIP(qPrintable(atla));
        QVERIFY2(k.kod == 0, qPrintable(k.cikti));
        for (const QString& ad : EkranAl::metinEkranlari())
            for (const QString& tema : {u"acik"_s, u"koyu"_s}) {
                const QString png = QDir(dizin.path()).filePath(ad + u'-' + tema + u".png"_s);
                QVERIFY2(QFileInfo::exists(png), qPrintable(png));
                QVERIFY2(QRegularExpression(u"^hedef "_s + QRegularExpression::escape(png) + u" \\S+ \\d+ \\d+ gorunur$"_s,
                                            QRegularExpression::MultilineOption).match(k.cikti).hasMatch(),
                         qPrintable(ad + u'-' + tema + u": hedef görünür değil\n"_s + k.cikti.right(2000)));
            }
    }

    // --ekran tekrarlanabilir (ek ekranlar tek koşuda: büyük pencere ve Kelimelerim sekmesi).
    void birden_cok_ekran_ayristirilir()
    {
        QString hata;
        const auto s = EkranAl::ayristir({u"--ekran-al"_s, u"d"_s, u"--ekran"_s, u"buyuk-pencere"_s, u"--ekran"_s,
                                          u"kelimelerim"_s}, &hata);
        QVERIFY2(s, qPrintable(hata));
        QCOMPARE(s->ekranlar, (QStringList{u"buyuk-pencere"_s, u"kelimelerim"_s}));
        QVERIFY(!EkranAl::ayristir({u"--ekran-al"_s, u"d"_s, u"--ekran"_s, u"lugat"_s, u"--ekran"_s, u"yok"_s},
                                   &hata));
        QVERIFY(hata.contains(u"yok"_s));
    }

    // Fikstür: sahte bağlı kimlik (eşitleme kapalı), Sözler %41 + s. 417, Mektubat %18 + s. 328, Lem'alar s. 40,
    // iki kitap Bitti; Sözler en son okunan (Okumaya devam et).
    void fikstur_kurulur()
    {
        sinama::kulliyatGerek();
        QTemporaryDir dizin;
        QString hata;
        QVERIFY2(EkranAl::fiksturKur(dizin.path(), &hata), qPrintable(hata));

        Depo depo(QDir(dizin.path()).filePath(u"kelam.sqlite"_s));
        QVERIFY(depo.ac());
        const Kulliyat kulliyat(Kaynaklar::herkulKoku());
        const auto basili = [&](const KitapDurumu& d) {
            return kaldigiYer(kulliyat, *kulliyat.kitap(d.kimlik), d).basiliNo.value_or(-1);
        };
        const KitapDurumu sozler = durum(depo, u"herkul:risale:sozler"_s);
        QCOMPARE(sozler.ilerleme, 0.41);
        QCOMPARE(basili(sozler), 417);   // Yirmi Üçüncü Söz · Birinci Mebhas (tuvalin kurgusal "312"si)
        const KitapDurumu mektubat = durum(depo, u"herkul:risale:mektubat"_s);
        QCOMPARE(mektubat.ilerleme, 0.18);
        QCOMPARE(basili(mektubat), 328);   // Yirminci Mektup · İkinci Makam, yayılım 327–328 (tuvalin "248–249"u)
        const KitapDurumu lemalar = durum(depo, u"herkul:risale:lemalar"_s);
        QCOMPARE(basili(lemalar), 40);   // tuvalin "s. 23"ü kurgusal; Üçüncü Lem'a · Birinci Nükte
        QVERIFY(lemalar.ilerleme > 0 && lemalar.ilerleme < 0.99);
        int biten = 0;
        for (const Kayit& k : depo.kayitlar(u"kitap"_s))
            biten += durumMetni(KitapDurumu::belgeden(k.key, k.doc, k.silindi)) == u"Bitti"_s;
        QCOMPARE(biten, 2);
        QVERIFY(sozler.sonOkuma > mektubat.sonOkuma);
        QVERIFY(sozler.sonOkuma > lemalar.sonOkuma);
        QVERIFY(sozler.sonOkuma < QDateTime::currentMSecsSinceEpoch());

        // Okuma sayfasında soluk sözlük boyası (tuvaldeki gibi üç sözcük): s. 417'de boyanan kelimeler yalnız bunlar
        // (Kelimeler fikstürünün açılmış maddeleri okuma çerçevesini değiştirmez).
        const QSet<QString> boya = SozlukOzeti::kur(depo).boyamaKumesi();
        QStringList boyali;
        for (const auto [katli, yazilis] : sayfaKelimeleri(kulliyat, u"herkul:risale:sozler"_s, 417).asKeyValueRange())
            if (boya.contains(katli))
                boyali << yazilis;
        boyali.sort();
        QCOMPARE(boyali, (QStringList{u"Cennete"_s, u"beşini"_s, u"vaziyete"_s}));

        DosyaSirDeposu sirlar(QDir(dizin.path()).filePath(u"sirlar.json"_s));
        HesapDeposu hesap(depo, &sirlar);
        const auto [bilgi, kimlik] = hesap.yukle();
        QVERIFY(bilgi.bagli);
        QVERIFY(kimlik.has_value());
        // Eşitleme kapalı: onay verilmemiş; sunucu canlı adres değil.
        QVERIFY(depo.durum(u"esitleme.onay"_s).value_or(u"0"_s) != u"1"_s);
        QCOMPARE(kimlik->sunucu.host(), u"127.0.0.1"_s);
    }

    // Fikstürün her sözlük kaydı sözleşmede: telefon (başka kurulum) onları sırayla (açılış/gizli, sözcük,
    // bakış/not) uyguladığında hepsi Uygulandi; ondan kurulan özet tuvalin altı TDV satırını verir, CENNET gizli,
    // Cennet'in Mektubat bakışı ve notu var. Açılış payları yalnız bu cihazın anahtarıyla.
    void fikstur_sozluk_kayitlari_sozlesmede()
    {
        sinama::kulliyatGerek();
        QTemporaryDir dizin;
        QString hata;
        QVERIFY2(EkranAl::fiksturKur(dizin.path(), &hata), qPrintable(hata));
        Depo depo(QDir(dizin.path()).filePath(u"kelam.sqlite"_s));
        QVERIFY(depo.ac());
        const QString kurulum = depo.durum(u"cihaz.kurulum"_s).value_or(QString());
        QCOMPARE(kurulum.size(), 32);

        QTemporaryDir telefonDizini;
        Depo telefon(QDir(telefonDizini.path()).filePath(u"kelam.sqlite"_s));
        QVERIFY(telefon.ac());
        SozlukAdAlanlari kurallar(telefon, u"0123456789abcdef0123456789abcdef"_s);
        int sayi = 0;
        for (const QString& ns : {sozluk_ns::ACILIS, sozluk_ns::GIZLI, sozluk_ns::SOZCUK, sozluk_ns::BAKIS,
                                  sozluk_ns::NOT}) {
            for (const Kayit& k : depo.kayitlar(ns)) {
                QVERIFY2(!k.silindi && k.doc, qPrintable(ns + u' ' + k.key));
                if (ns == sozluk_ns::SOZCUK) {
                    QVERIFY2(sozcukCifti(k.key), qPrintable(k.key));
                    QCOMPARE(k.doc->size(), 9);
                }
                if (ns == sozluk_ns::ACILIS)
                    QCOMPARE(acilisAnahtari(k.key)->cihaz, kurulum);
                SozlukSonucu sonuc = SozlukSonucu::Yoksay;
                QVERIFY(telefon.islem([&] {
                    sonuc = kurallar.uygula(UzakKayit{k.ns, k.key, k.doc, k.hlc, false, ++sayi}, false);
                }));
                QVERIFY2(sonuc == SozlukSonucu::Uygulandi, qPrintable(ns + u' ' + k.key));
            }
        }

        const SozlukOzeti ozet = SozlukOzeti::kur(telefon);
        const QList<TdvSatiri> tdv = tdvSuz(ozet.tdvListesi(), {}, Siralama::Eklenme);
        QStringList basliklar, alt;
        const QLocale tr(QLocale::Turkish, QLocale::Turkey);
        for (const TdvSatiri& t : tdv) {
            basliklar << t.baslik;
            alt << u"%1 %2 %3"_s.arg(tr.toString(QDateTime::fromMSecsSinceEpoch(t.eklenme).date(), u"d MMMM yyyy"_s))
                       .arg(t.acilis).arg(t.notSayisi);
            QVERIFY2(!t.tanim.isEmpty(), qPrintable(t.baslik));
        }
        QCOMPARE(basliklar, (QStringList{u"TEFEKKÜR"_s, u"İHLÂS"_s, u"HİKMET"_s, u"SEBAT"_s, u"SÜKÛT"_s, u"İSTİĞNÂ"_s}));
        QCOMPARE(alt, (QStringList{u"1 Aralık 2026 3 1"_s, u"30 Kasım 2026 5 0"_s, u"29 Kasım 2026 1 2"_s,
                                   u"28 Kasım 2026 0 0"_s, u"27 Kasım 2026 2 0"_s, u"26 Kasım 2026 0 0"_s}));

        // CENNET: Lügat panelinin kelimesi; listeden çıkarılmış (gizli), TDV 3 / Kubbealtı 1 kez açılmış, bir not,
        // bir bakış (Mektubat; Sözler s. 417'deki bakışı Lügat ekranı kendisi yazar).
        const QString cennet = sozcukAnahtari(u"cennet"_s, u"611802"_s);
        QVERIFY(ozet.sozcukler.contains(cennet));
        QVERIFY(ozet.gizliler.contains(u"cennet"_s));
        QCOMPARE(ozet.acilis(u"tdv"_s, u"cennet"_s), 3);
        QCOMPARE(ozet.acilis(u"kubbealti"_s, u"611802"_s), 1);
        QCOMPARE(ozet.notlar.value(cennet).size(), 1);
        QCOMPARE(ozet.bakislar.value(cennet).size(), 1);
        QCOMPARE(ozet.bakislar.value(cennet).first().kitapId, u"herkul:risale:mektubat"_s);
        QCOMPARE(ozet.kelimelerim().size(), 9);   // 6 TDV + CENNET + s. 417'nin iki eski sözcüğü

        // Boyama: eski üç sözcük (s. 417) telefonda da.
        const QSet<QString> boya = ozet.boyamaKumesi();
        for (const QString& w : {u"beşini"_s, u"Cennete"_s, u"vaziyete"_s})
            QVERIFY2(boya.contains(katliAnahtar(w)), qPrintable(w));
    }

    // Sözlük önbelleği: Sözler s. 417'deki "Cennete" dokunuşunun bak anahtarı (iki sözlükte emin: ağa gidilmez),
    // tdv|cennet ve kub|611802. Sabit değiller: CENNET listeden çıkarılmış (sözleşme: gizli madde sabit değil); dört
    // satır 2000'lik LRU sınırından düşmez.
    void fikstur_sozluk_onbellegi()
    {
        sinama::kulliyatGerek();
        QTemporaryDir dizin;
        QString hata;
        QVERIFY2(EkranAl::fiksturKur(dizin.path(), &hata), qPrintable(hata));
        SozlukOnbellegi onbellek(QDir(dizin.path()).filePath(u"sozluk-onbellek.sqlite"_s));
        QVERIFY(onbellek.ac());
        const Kulliyat kulliyat(Kaynaklar::herkulKoku());
        const std::optional<KelimeDokunusu> d =
            EkranAl::sayfadakiKelime(kulliyat, u"herkul:risale:sozler"_s, 417, u"Cennete"_s);
        QVERIFY(d);
        QCOMPARE(d->kelime, u"Cennete"_s);
        QVERIFY(d->baglam.contains(u"Cennete lâyık"_s));
        const qint64 simdi = QDateTime::currentMSecsSinceEpoch();
        const std::optional<QByteArray> bak = onbellek.oku(bakAnahtari(bakIstegi(d->baglam, d->baglamOfseti,
                                                                                  d->kelime)), simdi);
        QVERIFY(bak);
        const BakSonucu s = sozluk_json::bak(*bak);
        QVERIFY(s.tdv && s.tdv->emin && s.tdv->tur == TdvTur::Dogrudan);
        QCOMPARE(s.tdv->id, u"cennet"_s);
        QVERIFY(s.kubbealti && s.kubbealti->emin);
        QCOMPARE(s.kubbealti->id, u"611802"_s);
        QCOMPARE(s.kubbealti->anlamlar.size(), 3);
        QVERIFY(onbellek.var(u"tdv|cennet"_s) && !onbellek.sabitMi(u"tdv|cennet"_s));
        QVERIFY(onbellek.var(u"kub|611802"_s));
        QVERIFY(!sozluk_json::tdvMadde(*onbellek.oku(u"tdv|cennet"_s, simdi)).bolumler.isEmpty());
        QCOMPARE(sozluk_json::kubbealtiMadde(*onbellek.oku(u"kub|611802"_s, simdi)).anlamlar.size(), 3);
    }

    // Notlar fikstürü (Sözler): 9 vurgu + 5 not + 2 yer imi; her kayıt sözleşmede (belgeden → belge gidiş-dönüşü
    // aynı belge), alıntılar bölüm metniyle aynı. İlk dört satır (oluşturma azalan) tuvaldeki yerler ve notlar;
    // okuma ve Lügat ekranlarının s. 417'sinde işaret yok.
    void fikstur_isaretleri_sozlesmede()
    {
        sinama::kulliyatGerek();
        QTemporaryDir dizin;
        QString hata;
        QVERIFY2(EkranAl::fiksturKur(dizin.path(), &hata), qPrintable(hata));
        Depo depo(QDir(dizin.path()).filePath(u"kelam.sqlite"_s));
        QVERIFY(depo.ac());
        const Kulliyat kulliyat(Kaynaklar::herkulKoku());
        const KitapBilgisi sozler = *kulliyat.kitap(u"herkul:risale:sozler"_s);
        const auto basiliNo = [&](int bolum, int ofset) {
            const Bolum b = kulliyat.bolum(sozler, bolum);
            return b.sayfalar.at(konum::sayfaSirasi(b, ofset)).no;
        };

        QList<Isaret> isaretler;
        for (const Kayit& k : depo.kayitlar(isaret_ns::NOT)) {
            QVERIFY(!k.silindi && k.doc);
            const Isaret i = Isaret::belgeden(k.key, *k.doc, Hlc::ms(k.hlc));
            QCOMPARE(i.belge(), *k.doc);
            QCOMPARE(k.doc->size(), 11);
            QCOMPARE(i.kitap, u"herkul:risale:sozler"_s);
            QCOMPARE(i.secili, kulliyat.bolum(sozler, i.bolum).metin.mid(i.bas, i.son - i.bas));
            QVERIFY(i.basKonum && i.sonKonum);
            QVERIFY(basiliNo(i.bolum, i.bas) != 417);
            isaretler << i;
        }
        int vurgu = 0, notlu = 0;
        for (const Isaret& i : std::as_const(isaretler))
            (i.notlu() ? notlu : vurgu) += 1;
        QCOMPARE(vurgu, 9);
        QCOMPARE(notlu, 6);   // biri telefonun (P27)
        QCOMPARE(vurgu + notlu, 15);

        int yerImi = 0;
        for (const Kayit& k : depo.kayitlar(isaret_ns::YER_IMI)) {
            QVERIFY(!k.silindi && k.doc);
            const YerImi y = YerImi::belgeden(k.key, *k.doc, Hlc::ms(k.hlc));
            QCOMPARE(y.belge(), *k.doc);
            QCOMPARE(k.doc->size(), 6);
            QVERIFY(y.karakter());
            QCOMPARE(y.baslik, u"s. %1"_s.arg(*basiliNo(y.bolum, *y.karakter())));
            ++yerImi;
        }
        QCOMPARE(yerImi, 2);

        std::sort(isaretler.begin(), isaretler.end(),
                  [](const Isaret& a, const Isaret& b) { return a.olusturma > b.olusturma; });
        // Tarihler duvar saatinden bağımsız: Notlar ekranı da planSaati()'ni "şimdi" sayar (notlar_saati_sabit).
        QCOMPARE(isaretler.at(0).olusturma, QDateTime(QDate(2026, 12, 4), QTime(13, 45)).toMSecsSinceEpoch());
        QCOMPARE(isaretler.at(1).olusturma, QDateTime(QDate(2026, 12, 3), QTime(20, 30)).toMSecsSinceEpoch());
        const qint64 simdi = EkranAl::planSaati().toMSecsSinceEpoch();
        const QStringList yerler{u"s. 312 · bugün"_s, u"s. 309 · dün"_s, u"s. 301 · 28 Kasım"_s,
                                 u"s. 296 · 27 Kasım"_s};
        const QStringList notlar{QString(), u"Notum: Hafta sonu yeniden oku, ders halkasında sor."_s, QString(),
                                 u"Yirminci Mektup ile birlikte okunmalı."_s};
        for (int i = 0; i < 4; ++i) {
            const Isaret& x = isaretler.at(i);
            QCOMPARE(yerEtiketi(basiliNo(x.bolum, x.bas), x.bolum, x.olusturma, simdi), yerler.at(i));
            QCOMPARE(x.notMetni, notlar.at(i));
            QVERIFY2(x.secili.size() >= 20 && x.secili.size() <= 80, qPrintable(x.secili));
        }
    }

    // Ekran alma kipinde varsayılan kurucuyla kurulan IsaretlerModeli (Notlar.qml) duvar saatini değil planSaati()'ni
    // okur: "bugün" / "dün" ve "28 Kasım" hangi gün çalışılırsa çalışılsın aynı (2027'de "28 Kasım 2026" olmaz).
    void notlar_saati_sabit()
    {
        const qint64 sabit = EkranAl::planSaati().toMSecsSinceEpoch();
        QVERIFY(qAbs(IsaretlerModeli::varsayilanSimdi() - QDateTime::currentMSecsSinceEpoch()) < 60'000);
        {
            QQmlApplicationEngine motor;
            EkranAl al(motor, {});
            QCOMPARE(IsaretlerModeli::varsayilanSimdi(), sabit);
            // 2027'deki bir duvar saatinde bile: etiketler bu saate göre.
            QCOMPARE(yerEtiketi(312, 16, sabit - 15 * 60'000, IsaretlerModeli::varsayilanSimdi()), u"s. 312 · bugün"_s);
            QCOMPARE(yerEtiketi(301, 16, QDateTime(QDate(2026, 11, 28), QTime(9, 0)).toMSecsSinceEpoch(),
                                IsaretlerModeli::varsayilanSimdi()),
                     u"s. 301 · 28 Kasım"_s);
            QCOMPARE(yerEtiketi(301, 16, QDateTime(QDate(2026, 11, 28), QTime(9, 0)).toMSecsSinceEpoch(),
                                QDateTime(QDate(2027, 1, 2), QTime(9, 0)).toMSecsSinceEpoch()),
                     u"s. 301 · 28 Kasım 2026"_s);   // sabitlenmeseydi
        }
        QVERIFY(qAbs(IsaretlerModeli::varsayilanSimdi() - QDateTime::currentMSecsSinceEpoch()) < 60'000);
    }

    // Plan fikstürü: Sözler, Mektubat, Lem'alar planları (mühürsüz, `durum`'da) geçerli; Plan ekranının sabit
    // saatinde (2026-12-04 14:00, Cuma) ve Plan ekranının Sözler konumunda (s. 312) tuvaldeki metinler.
    void fikstur_planlari_gecerli()
    {
        sinama::kulliyatGerek();
        QTemporaryDir dizin;
        QString hata;
        QVERIFY2(EkranAl::fiksturKur(dizin.path(), &hata), qPrintable(hata));
        Depo depo(QDir(dizin.path()).filePath(u"kelam.sqlite"_s));
        QVERIFY(depo.ac());
        const auto kulliyat = std::make_shared<const Kulliyat>(Kaynaklar::herkulKoku());

        const QDateTime saat = EkranAl::planSaati();
        QCOMPARE(saat, QDateTime(QDate(2026, 12, 4), QTime(14, 0)));
        QCOMPARE(saat.date().dayOfWeek(), 5);

        const QList<OkumaPlani> planlar = PlanAlici::planlar(depo);
        QStringList basliklar;
        const auto uzunluk = kulliyatBolumUzunlugu(kulliyat);
        QHash<QString, SayfaBilgisi> sayfalar;
        for (const OkumaPlani& p : planlar) {
            basliklar << p.baslik;
            QString neden;
            QVERIFY2(planDogrula(p, [&](int bolum) { return uzunluk(p.kitap, bolum); }, &neden),
                     qPrintable(p.baslik + u": "_s + neden));
            sayfalar.insert(p.kitap, *kulliyatSayfaBilgisi(kulliyat, p.kitap));
        }
        QCOMPARE(basliklar, (QStringList{u"Lem'alar"_s, u"Mektubat"_s, u"Sözler"_s}));

        QHash<QString, KitapDurumu> kitaplar;
        for (const Kayit& k : depo.kayitlar(u"kitap"_s))
            kitaplar.insert(k.key, KitapDurumu::belgeden(k.key, k.doc, k.silindi));
        // Kütüphane ve okuma ekranları Sözler'i s. 417'de görür; Plan ekranı onu s. 312'ye alır.
        const auto planKonumlari = EkranAl::planKonumlari(*kulliyat);
        QCOMPARE(planKonumlari.keys(), QStringList{u"herkul:risale:sozler"_s});
        for (const auto& [kitap, konum] : planKonumlari.asKeyValueRange()) {
            kitaplar[kitap].konumJson = konum.first;
            kitaplar[kitap].ilerleme = konum.second;
        }

        const PlanGorunumu g = planGorunumu(planVerisiKur(depo), kitaplar, sayfalar, saat);
        QCOMPARE(g.baslik, u"Bugün 12 sayfa daha"_s);
        QCOMPARE(g.hedef.halkaYazisi, u"18/30"_s);
        QCOMPARE(g.hedef.aralikSatiri, u"s. 294'ten s. 324'e"_s);
        QCOMPARE(g.hedef.bitisSatiri, u"Plan bitişi: 24 Aralık"_s);
        QVERIFY2(g.hedef.kitapSatiri.startsWith(u"Sözler · "_s), qPrintable(g.hedef.kitapSatiri));
        // Halka karakter ağırlıklı kesir, bölüm uzunlukları kitaptan: s. 313–318 (On Sekizinci Söz) planın hiçbir
        // gününde yok ama gerçek uzunluğuyla sayılır; halka yazısıyla (18/30) uyumlu.
        QVERIFY2(g.hedef.halka > 0.5 && g.hedef.halka < 0.7, qPrintable(QString::number(g.hedef.halka)));
        QCOMPARE(g.baslaKitap, u"herkul:risale:sozler"_s);
        QCOMPARE(g.seri, 9);
        QCOMPARE(g.seriSatiri, u"Yarın da okursan 10 gün olur."_s);
        QCOMPARE(g.hafta.size(), 7);
        const QList<int> yukseklik{70, 88, 40, 96};
        for (int i = 0; i < 4; ++i) {
            QCOMPARE(g.hafta.at(i).yukseklik, yukseklik.at(i));
            QCOMPARE(g.hafta.at(i).opaklik, 1.0);
        }
        QVERIFY(g.hafta.at(4).dolu);
        QCOMPARE(g.hafta.at(4).opaklik, 0.55);
        QCOMPARE(g.hafta.at(5).yukseklik, 6);
        QCOMPARE(g.hafta.at(6).yukseklik, 6);
        QStringList tempolar, adlar;
        for (const PlanGorunumu::Kitap& k : g.kitaplar) {
            adlar << k.ad;
            tempolar << k.tempo;
            QVERIFY(!k.geride);
            QVERIFY2(k.yuzde > 0 && k.yuzde < 100, qPrintable(k.ad));
        }
        QCOMPARE(adlar, (QStringList{u"Lem'alar"_s, u"Mektubat"_s, u"Sözler"_s}));
        QCOMPARE(tempolar, (QStringList{u"haftada 3 gün"_s, u"günde 10 s."_s, u"günde 30 s."_s}));
    }

    // Orman (masaüstü Orman Task 12): uzun-260 geçmişi `orman_gunu` olarak (189 ağaç, 71 kuru, 260 gün; tuvalin
    // sayıları), Android'in yazdığı belge biçiminde; tarihler fikstürünkiler (ada tuvaldekiyle aynı büyür).
    void fikstur_orman_gunleri()
    {
        sinama::kulliyatGerek();
        QTemporaryDir dizin;
        QString hata;
        QVERIFY2(EkranAl::fiksturKur(dizin.path(), &hata), qPrintable(hata));
        Depo depo(QDir(dizin.path()).filePath(u"kelam.sqlite"_s));
        QVERIFY(depo.ac());
        const QHash<QDate, bool> gunler = ormanGunleriOku(depo);
        QCOMPARE(gunler.size(), 260);
        QCOMPARE(std::count(gunler.cbegin(), gunler.cend(), true), 189);
        QCOMPARE(gunler.value(QDate(2023, 6, 30), false), true);
        QVERIFY(gunler.contains(QDate(2024, 3, 15)));
        const QList<orman::OrmanAgaci> agaclar = ormanAgaclari(gunler, EkranAl::planSaati().date());
        QCOMPARE(agaclar.size(), 260);
        for (const Kayit& k : depo.kayitlar(orman_ns::ORMAN_GUNU)) {
            QVERIFY(k.doc && k.doc->contains(u"completed"_s));
            QVERIFY(k.doc->value(u"recordedAt"_s).isDouble());
        }
    }

    // Task 8b: --boyut (varsayılan 1440×900) ve yalnız adıyla istenen ek ekran (kaydırılmış uzun tek sayfa).
    void boyut_ve_ek_ekran_ayristirilir()
    {
        QString hata;
        auto s = EkranAl::ayristir({u"--ekran-al"_s, u"d"_s}, &hata);
        QVERIFY(s);
        QCOMPARE(s->boyut, QSize(1440, 900));
        QVERIFY(!s->ekranlar.contains(u"okuma-kaydirilmis"_s));   // varsayılan listede değil (tuval eşi yok)
        s = EkranAl::ayristir({u"--ekran-al"_s, u"d"_s, u"--ekran"_s, u"okuma-kaydirilmis"_s, u"--boyut"_s,
                               u"1920x1080"_s}, &hata);
        QVERIFY2(s, qPrintable(hata));
        QCOMPARE(s->ekranlar, QStringList{u"okuma-kaydirilmis"_s});
        QCOMPARE(s->boyut, QSize(1920, 1080));
        QVERIFY(!EkranAl::ayristir({u"--ekran-al"_s, u"d"_s, u"--boyut"_s, u"1920"_s}, &hata));
        QVERIFY(hata.contains(u"--boyut"_s));
        QVERIFY(!EkranAl::ayristir({u"--ekran-al"_s, u"d"_s, u"--boyut"_s, u"100x50"_s}, &hata));
    }

    void bilinmeyen_ekran_reddedilir()
    {
        QTemporaryDir dizin;
        const Kosu k = kos({}, {u"--ekran-al"_s, dizin.path(), u"--ekran"_s, u"yok"_s}, u"offscreen"_s);
        QCOMPARE(k.kod, 2);
        QVERIFY2(k.cikti.contains(u"kutuphane"_s), qPrintable(k.cikti));   // geçerli adları sayar
    }

    // Kapalı sözlük sunucusuyla (ortamKur) lugat evresi önbellekten "sonuc"a varır; çerçevede seçili kelimenin 2 px
    // okuyucu vurgusu (Sözler: Risale'nin sıcak tonu) halkası görünür (gerçek RHI çizimi; uygulama halkanın kutusunu "secili <png> x y g y" diye yazar).
    void lugat_on_bellekten_aga_cikmaz()
    {
        sinama::kulliyatGerek();
        QTemporaryDir dizin;
        QString atla;
        const Kosu k = goruntuKos({u"--ekran-al"_s, dizin.path(), u"--ekran"_s, u"lugat"_s}, &atla);
        if (!atla.isEmpty())
            QSKIP(qPrintable(atla));
        QVERIFY2(k.kod == 0, qPrintable(k.cikti));
        QCOMPARE(QDir(dizin.path()).entryList({u"*.png"_s}, QDir::Files).size(), 2);
        int bulunan = 0;
        static const QRegularExpression satir(uR"(^secili (\S+) ([\d.]+) ([\d.]+) ([\d.]+) ([\d.]+)$)"_s,
                                              QRegularExpression::MultilineOption);
        for (auto it = satir.globalMatch(k.cikti); it.hasNext();) {
            const QRegularExpressionMatch m = it.next();
            const QImage g(m.captured(1));
            QCOMPARE(g.size(), QSize(2880, 1800));
            const QRectF kutu(m.captured(2).toDouble(), m.captured(3).toDouble(), m.captured(4).toDouble(),
                              m.captured(5).toDouble());
            QVERIFY2(kutu.width() > 40 && kutu.height() > 15, qPrintable(m.captured(0)));
            const QColor vurgu = m.captured(1).endsWith(u"-acik.png"_s) ? QColor(u"#AD5414"_s) : QColor(u"#E8A567"_s);
            const int halka = halkaPikseli(g, kutu, vurgu);
            QVERIFY2(halka > int(kutu.width() + kutu.height()) * 4, qPrintable(u"%1: %2 piksel"_s.arg(m.captured(0)).arg(halka)));
            ++bulunan;
        }
        QCOMPARE(bulunan, 2);
        // Okuma kâğıdının gölgesi gerçekten çizilir (yayılmalı Golge'de maske kaynağın payını kapsamazsa gölge yitiyordu):
        // kâğıdın (panel açıkken x 112..940, alt kenar 818) hemen altı, 50 px aşağısından belirgin koyu.
        const QImage acik(QDir(dizin.path()).filePath(u"lugat-acik.png"_s));
        QCOMPARE(acik.pixelColor(1228, 1620), QColor(Qt::white));
        const int yakin = qGray(acik.pixel(1228, 1644)), uzak = qGray(acik.pixel(1228, 1736));
        QVERIFY2(uzak - yakin > 10, qPrintable(u"gölge: yakın %1, uzak %2"_s.arg(yakin).arg(uzak)));
    }

    // Odak Defter'in bir notundayken uygulama kapanır: yıkılan listeden bir şey istenmez (TypeError uyarısı yok).
    void defter_kapanirken_uyari_yok()
    {
        sinama::kulliyatGerek();
        QTemporaryDir dizin;
        QString atla;
        const Kosu k = goruntuKos({u"--ekran-al"_s, dizin.path(), u"--ekran"_s, u"defter-salt-okunur"_s}, &atla);
        if (!atla.isEmpty())
            QSKIP(qPrintable(atla));
        QVERIFY2(k.kod == 0, qPrintable(k.cikti));
        QVERIFY2(!k.cikti.contains(u"TypeError"_s), qPrintable(k.cikti));
    }

    // Görev 9'un ekranları hazırlanır ve alınır (uyarısız): Not al çubuğu ve Defter, 📓'li sayfa ve ipucu, silme onayı,
    // Notlar'da düzenleme.
    void not_al_ekranlari_alinir()
    {
        sinama::kulliyatGerek();
        QTemporaryDir dizin;
        QString atla;
        QStringList arg{u"--ekran-al"_s, dizin.path()};
        const QStringList adlar{u"not-al-cubuk"_s, u"not-al-defter"_s, u"not-isaretli-sayfa"_s, u"not-isaretli-sayfa-ipucu"_s,
                                u"not-silme-onayi"_s, u"notlar-not-duzenleme"_s, u"not-arapca"_s, u"not-bolum-notu"_s};
        for (const QString& a : adlar)
            arg << u"--ekran"_s << a;
        const Kosu k = goruntuKos(arg, &atla);
        if (!atla.isEmpty())
            QSKIP(qPrintable(atla));
        QVERIFY2(k.kod == 0, qPrintable(k.cikti));
        QVERIFY2(!k.cikti.contains(u"TypeError"_s) && !k.cikti.contains(u"ReferenceError"_s), qPrintable(k.cikti));
        for (const QString& a : adlar)
            for (const QString& tema : {u"acik"_s, u"koyu"_s})
                QVERIFY2(QFile::exists(QDir(dizin.path()).filePath(a + u'-' + tema + u".png"_s)), qPrintable(a));
    }

    // Görev 9b: vurgu ekranları alınır (gerçek yoldan altı vurgu, menüler, silme sorusu, Defter'de renkli notlar).
    void vurgu_ekranlari_alinir()
    {
        sinama::kulliyatGerek();
        QTemporaryDir dizin;
        QString atla;
        QStringList arg{u"--ekran-al"_s, dizin.path()};
        const QStringList adlar{u"vurgu-cubuk"_s, u"vurgu-sayfa"_s, u"vurgu-menu"_s, u"vurgu-menu-notlu"_s,
                                u"vurgu-sil-sorusu"_s, u"vurgu-defter"_s};
        for (const QString& a : adlar)
            arg << u"--ekran"_s << a;
        const Kosu k = goruntuKos(arg, &atla);
        if (!atla.isEmpty())
            QSKIP(qPrintable(atla));
        QVERIFY2(k.kod == 0, qPrintable(k.cikti));
        QVERIFY2(!k.cikti.contains(u"TypeError"_s) && !k.cikti.contains(u"ReferenceError"_s), qPrintable(k.cikti));
        for (const QString& a : adlar)
            for (const QString& tema : {u"acik"_s, u"koyu"_s})
                QVERIFY2(QFile::exists(QDir(dizin.path()).filePath(a + u'-' + tema + u".png"_s)), qPrintable(a));
    }

    void tek_ekran_png_uretir()
    {
        sinama::kulliyatGerek();
        QTemporaryDir dizin;
        const QStringList arg{u"--ekran-al"_s, dizin.path(), u"--ekran"_s, u"kutuphane"_s};
        Kosu k = kos({}, arg, u"offscreen"_s);
        if (k.kod == 3) {
            QVERIFY2(k.cikti.contains(u"RHI yok"_s), qPrintable(k.cikti));
            const QString xvfb = QStandardPaths::findExecutable(u"xvfb-run"_s);
            if (xvfb.isEmpty())
                QSKIP("offscreen yazılım çizicisinde (RHI yok) ve xvfb-run yok");
            k = kos({xvfb, u"-a"_s, u"-s"_s, u"-screen 0 3000x2000x24"_s}, arg, u"xcb"_s);
            if (k.kod == 3)
                QSKIP("xvfb'de de RHI yok");
        }
        QVERIFY2(k.kod == 0, qPrintable(k.cikti));
        const QImage acik(QDir(dizin.path()).filePath(u"kutuphane-acik.png"_s));
        const QImage koyu(QDir(dizin.path()).filePath(u"kutuphane-koyu.png"_s));
        QCOMPARE(acik.size(), QSize(2880, 1800));
        QCOMPARE(koyu.size(), QSize(2880, 1800));
        QVERIFY2(renkSayisi(acik) > 50, "açık görüntü tek düze");
        QVERIFY2(renkSayisi(koyu) > 50, "koyu görüntü tek düze");
        // Açık zemin aydınlık, koyu zemin karanlık (sol kenarın ortası, kartların dışında).
        QVERIFY(qGray(acik.pixel(30, 1500)) > 150);
        QVERIFY(qGray(koyu.pixel(30, 1500)) < 100);
        // Yalnız istenen ekran.
        QCOMPARE(QDir(dizin.path()).entryList({u"*.png"_s}, QDir::Files).size(), 2);
    }

    // Kitaplarım rafının sonundan başlayan ekranlar (kitaplarim, gruptan) fikstüre eklenen kitapla bozulmasın: raf
    // evresi hazır kitap sayısını fikstürden bilir (Görev 9: Görev 8'in iki v2 paketi "hazır 2" beklentisini
    // bozmuş, "Ekran hazır olmadı" ile çıkıyordu). Bekleme sınırı kısa tutulur: raf birkaç saniyede oturur.
    void kitaplarim_rafi_ekranlari_hazir_olur()
    {
        sinama::kulliyatGerek();
        QTemporaryDir dizin;
        QString atla;
        const Kosu k = goruntuKos({u"--ekran-al"_s, dizin.path(), u"--ekran"_s, u"kitaplarim"_s, u"--ekran"_s, u"gruptan"_s},
                                  &atla);
        if (!atla.isEmpty())
            QSKIP(qPrintable(atla));
        QVERIFY2(k.kod == 0, qPrintable(k.cikti.right(2000)));
        for (const QString& ad : {u"kitaplarim-acik.png"_s, u"kitaplarim-koyu.png"_s, u"gruptan-acik.png"_s,
                                  u"gruptan-koyu.png"_s})
            QVERIFY2(QFileInfo::exists(QDir(dizin.path()).filePath(ad)), qPrintable(ad));
    }

    // Kök, elle arama, TDV'de bulma ve soru: cevaplar uydurma (yerel sunucu ve önbellek); ağa çıkılmaz.
    void sozluk_arama_ekranlari_hazir_olur()
    {
        sinama::kulliyatGerek();
        QTemporaryDir dizin;
        QString atla;
        const QStringList ekranlar{u"lugat-kok"_s, u"lugat-kok-zincir"_s, u"lugat-kok-kapali"_s, u"buyuk-pencere-kok"_s, u"sozlukte-ara"_s, u"cift-sayfa-sozlukte-ara"_s, u"kelimeler-sozlukte"_s, u"tdv-bul"_s, u"tdv-soruluyor"_s, u"tdv-cevap"_s, u"cift-sayfa-tdv-cevap"_s, u"tdv-cevap-baska"_s, u"tdv-cevap-kelimeyle"_s, u"tdv-cevap-yok"_s, u"sozluk-bildirimi"_s, u"soru-kutusu"_s, u"soru-kutusu-soruluyor"_s, u"soru-kutusu-acilan"_s, u"soru-kutusu-kelimeyle"_s, u"kutuphane-soru"_s};
        QStringList arg{u"--ekran-al"_s, dizin.path()};
        for (const QString& e : ekranlar)
            arg << u"--ekran"_s << e;
        const Kosu k = goruntuKos(arg, &atla);
        if (!atla.isEmpty())
            QSKIP(qPrintable(atla));
        QVERIFY2(k.kod == 0, qPrintable(k.cikti.right(2000)));
        QVERIFY2(!k.cikti.contains(u"TypeError"_s) && !k.cikti.contains(u"ReferenceError"_s), qPrintable(k.cikti));
        for (const QString& e : ekranlar)
            for (const QString& tema : {u"-acik.png"_s, u"-koyu.png"_s})
                QVERIFY2(QFileInfo::exists(QDir(dizin.path()).filePath(e + tema)), qPrintable(e + tema));
    }

    // Kelime kartları; ardından gelen Kelimeler ekranı "tekrar-bos"un boş özetinde takılmaz.
    void kelime_karti_ekranlari_hazir_olur()
    {
        sinama::kulliyatGerek();
        QTemporaryDir dizin;
        QString atla;
        const QStringList ekranlar{u"tekrar"_s, u"tekrar-mana"_s, u"tekrar-bitti"_s, u"tekrar-bos"_s, u"kelimeler"_s};
        QStringList arg{u"--ekran-al"_s, dizin.path()};
        for (const QString& e : ekranlar)
            arg << u"--ekran"_s << e;
        const Kosu k = goruntuKos(arg, &atla);
        if (!atla.isEmpty())
            QSKIP(qPrintable(atla));
        QVERIFY2(k.kod == 0, qPrintable(k.cikti.right(2000)));
        for (const QString& e : ekranlar)
            for (const QString& tema : {u"-acik.png"_s, u"-koyu.png"_s})
                QVERIFY2(QFileInfo::exists(QDir(dizin.path()).filePath(e + tema)), qPrintable(e + tema));
    }
};

QTEST_GUILESS_MAIN(TstEkranAl)
#include "tst_ekran_al.moc"

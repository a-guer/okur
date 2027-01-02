#include "arayuz/EkranAl.h"

#include "arayuz/AnytypeVekili.h"
#include "arayuz/Ayarlar.h"
#include "arayuz/BaglantiVekili.h"
#include "arayuz/BaglanDenetleyici.h"
#include "arayuz/DefterModeli.h"
#include "arayuz/IsaretDenetleyici.h"
#include "arayuz/IsaretlerModeli.h"
#include "arayuz/KayitPaylasimi.h"
#include "arayuz/KitapVekili.h"
#include "arayuz/KutuphaneModeli.h"
#include "arayuz/OkuyucuDenetleyici.h"
#include "arayuz/IsaretVekili.h"
#include "arayuz/OrmanDenetleyici.h"
#include "arayuz/PlanDenetleyici.h"
#include "arayuz/SozlukNabzi.h"
#include "arayuz/SozlukVekili.h"
#include "arayuz/TekrarDenetleyici.h"
#include "arayuz/VeriVekili.h"
#include "cekirdek/AyarDosyasi.h"
#include "cekirdek/Kaynaklar.h"
#include "cekirdek/anytype/DefterKaydi.h"
#include "cekirdek/arama/Katlama.h"
#include "cekirdek/depo/Depo.h"
#include "cekirdek/dizgi/Dizgici.h"
#include "cekirdek/depo/Hlc.h"
#include "cekirdek/hesap/BaglantiDosyasi.h"
#include "cekirdek/hesap/HesapDeposu.h"
#include "cekirdek/hesap/OnayMetinleri.h"
#include "cekirdek/hesap/OkuyucuAnahtari.h"
#include "cekirdek/hesap/SirDeposu.h"
#include "cekirdek/isaret/IsaretBelgeleri.h"
#include "cekirdek/anytype/KitapSayfasiPlani.h"
#include "cekirdek/isaret/IsaretPlani.h"
#include "cekirdek/isaret/IsaretRenkleri.h"
#include "cekirdek/kitaplarim/KitapMetinleri.h"
#include "cekirdek/kitaplarim/KitapSunucusu.h"
#include "cekirdek/baglanti/GuvenliIndirici.h"
#include "cekirdek/konum/Konum.h"
#include "cekirdek/kulliyat/Kulliyat.h"
#include "cekirdek/okuma/Yazicilar.h"
#include "cekirdek/orman/OrmanGunleri.h"
#include "cekirdek/plan/PlanAlici.h"
#include "cekirdek/sozluk/Baglam.h"
#include "cekirdek/sozluk/Ifade.h"
#include "cekirdek/sozluk/PencereSunumu.h"
#include "cekirdek/sozluk/SozlukBelgeleri.h"
#include "cekirdek/sozluk/SozlukOnbellegi.h"

#include <atomic>
#include <QMimeData>
#include <QDragEnterEvent>
#include <QCoreApplication>
#include <QDateTime>
#include <QDate>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QBuffer>
#include <QImage>
#include <QThread>
#include <QLinearGradient>
#include <QPainter>
#include <QPainterPath>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMouseEvent>
#include <QQmlApplicationEngine>
#include <QQmlEngine>
#include <QQuickItem>
#include <QQuickTextDocument>
#include <QQuickWindow>
#include <QTextLayout>
#include <QTextDocument>
#include <QTextBlock>
#include <QRegularExpression>
#include <QSGRendererInterface>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTemporaryDir>
#include <QTime>
#include <QTimer>
#include <QUrlQuery>
#include <QUuid>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <exception>

namespace kelam {

namespace {

const QString SOZLER = QStringLiteral("herkul:risale:sozler");
const QString MEKTUBAT = QStringLiteral("herkul:risale:mektubat");
const QString LEMALAR = QStringLiteral("herkul:risale:lemalar");
// Üst çubuğu uzun kitap adıyla göstermek için (okuma-anytype-uzun): külliyatın en uzun adlı kitaplarından.
const QString UZUN_ADLI = QStringLiteral("herkul:pirlanta:kitap-ve-sunnet-perspektifinde-kader-167");
// Sayfalar: tuvalin gösterdiği bölümlerin gerçek külliyattaki basılı sayfaları. Tuvaldeki sayfa numaraları
// kurgusaldır (Sözler "312 / 760", Mektubat "248–249", Lem'alar "23"; Lem'alar'ın basılı sayfaları 27'den başlar,
// Sözler'in 312. sayfası manzum Yıldızname'dir): karşılaştırma aynı türden sayfayla yapılsın diye tuvalin başlıkta
// adını verdiği bölüm açılır. Çift sayfada yayılım çift hizalıdır (sol sayfa çift sıralı ekran sayfası): s. 327
// yayılımı (326–327) basılı s. 326'nın son iki satırıyla neredeyse boş bir sol sayfa veriyordu; 328 → 327–328.
constexpr int SOZLER_SAYFASI = 417;     // Yirmi Üçüncü Söz · Birinci Mebhas
constexpr int NOT_SAYFASI = 309;        // fikstürde "Not al"la düşülmüş not ("Herşey çok cihetlerle…"; Görev 9 ekranları)
constexpr int MEKTUBAT_SAYFASI = 328;   // Yirminci Mektup · İkinci Makam: yayılım 327–328, iki sayfa dolu
constexpr int LEMALAR_SAYFASI = 40;     // Üçüncü Lem'a · Birinci Nükte
const QStringList BITENLER{QStringLiteral("herkul:risale:asa-yi-musa"), QStringLiteral("herkul:risale:muhakemat")};
// Sabit kurulum kimliği (32 küçük onaltılık): fikstür yazımlarının HLC'si ile veri iş parçacığınınki aynı cihaz.
const QString KURULUM = QStringLiteral("5eca5eca5eca5eca5eca5eca5eca5eca");
const QString TELEFON = QStringLiteral("7e1e7e1e7e1e7e1e7e1e7e1e7e1e7e1e");   // notlardan birini yazan öteki cihaz
// Kapalı yerel kapı: fikstürün sahte kimliği hiçbir zaman gerçek sunucuya gitmez.
const QString KAPALI_SUNUCU = QStringLiteral("http://127.0.0.1:9/");

// Lügat ekranı: Sözler s. 417'de bakılan kelime ve sözlük fikstürünün kimlikleri (tests/veri/ekran-al/*.json).
const QString LUGAT_KELIMESI = QStringLiteral("Cennete");
const QString CENNET_TDV = QStringLiteral("cennet");
const QString CENNET_KUB = QStringLiteral("611802");
// lugat-obek: s. 417'nin sözlüklerde bulunmayan söz öbeği; -madde: bulunan (yalnız Kubbealtı'nda, ikinci anlamı uyan);
// -baska: anlamı cümledekinden başka olan. Madde metinleri uydurmadır.
const QString LUGAT_OBEGI = QStringLiteral("binler mehâsininden");
const QString LUGAT_OBEGI_MADDELI = QStringLiteral("âlâ-yı illiyyîne");
const QString LUGAT_OBEGI_BASKA = QStringLiteral("nur-u iman");
// lugat-tamlama: s. 417'de bir tamlamanın içindeki kelime; üstte tamlamanın, altında kelimenin kendi manası.
const QString TAMLAMA_KELIMESI = QStringLiteral("illiyyîne");
// lugat-ayrinti: s. 417'de, yazısı başka maddede olan TDV başlığı (tanımı kendisinin) gösterilen kelime.
const QString AYRINTILI_KELIME = QStringLiteral("kıymet");
// lugat-baglanti-yok: s. 417'de önbellekte olmayan, 960×640 pencerede de görünen kelime (bağlantısızken
// "ulaşılamadı").
const QString BAGLANTISIZ_KELIME = QStringLiteral("Mebhası");

// Basılı sayfada geçen söz öbeğinin bakış isteği (panelin seçimden kurduğu).
std::optional<BakIstegi> sayfadakiObek(const Kulliyat& kulliyat, const QString& kimlik, int no, const QString& obek)
{
    const std::optional<KitapBilgisi> kitap = kulliyat.kitap(kimlik);
    if (!kitap)
        return std::nullopt;
    const QList<BolumBilgisi> bolumler = kulliyat.bolumler(*kitap);
    for (int b = 0; b < bolumler.size(); ++b) {
        if (!bolumler[b].sayfaNolari.contains(no))
            continue;
        const Bolum bolum = kulliyat.bolum(*kitap, b);
        for (const Sayfa& s : bolum.sayfalar)
            for (const Blok& blok : s.bloklar)
                if (const qsizetype i = bolum.metin.indexOf(obek, blok.bas());
                    s.no == no && i >= 0 && i + obek.size() <= blok.son())
                    if (const auto d = secimDokunusu(bolum, {}, int(i), int(i + obek.size())))
                        return bakIstegi(d->baglam, d->baglamOfseti, d->kelime);
    }
    return std::nullopt;
}

// Kitaplarım fikstürünün okunan EPUB'ı ("Bahçe Defteri", dört bölüm).
const QString EKLENEN_KITAP = QStringLiteral("u-f6ea8920b7032d786a8a02ed2ad17e96");
// Kitaplarım fikstüründe grupla paylaşılan kitap ("İstasyon Hatıraları", düz metin, inmiş).
const QString PAYLASILAN_KITAP = QStringLiteral("u-3a99241aba1965e9ca851b957a792426");
// Resimli, tablolu ve bağlantılı v2 fikstür kitabı (Görev 9: tam ekran resim ve bağlantı onayı ekranları).
const QString RESIMLI_KITAP = QStringLiteral("u-e3a00a1b3009423802bf8cd3c5057077");
// PDF fikstürü (Görev 14; ortak pdf/kismi ve pdf/taranmis paketleri, kayıtsız: rafta görünmez, okuyucu açar). Kısmi:
// 1. ve 3. bölüm hazır, 2. ve 4. bekliyor; 2. PDF sayfasında "kontrol" işareti. Taranmış: üç sayfa, denetlenemedi.
const QString PDF_KISMI = QStringLiteral("u-2d011e5ceabbfd3e957e505227f3a535");
const QString PDF_TARANMIS_KITAP = QStringLiteral("u-2dae48907107d6bc4d2ee0614e7de53e");

// "Aslını göster" önbelleğine taranmış sayfa görünümünde bir görüntü (PNG içerik; çözücü biçimi içerikten anlar):
// krem kâğıt, kenarlarda hafif gölge, PDF sayfasının metni ve altta sayfa numarası.
bool asilSayfaGoruntusuYaz(const QString& kitap, int sayfa, const QStringList& satirlar)
{
    const QString klasor = Kaynaklar::sayfaGoruntusuKoku() + u'/' + kitap;
    if (!QDir().mkpath(klasor))
        return false;
    QImage r(1240, 1754, QImage::Format_RGB32);
    r.fill(QColor(0xF3EFE4));
    QPainter p(&r);
    p.setRenderHint(QPainter::Antialiasing);
    p.setRenderHint(QPainter::TextAntialiasing);
    QLinearGradient sol(0, 0, 60, 0);
    sol.setColorAt(0, QColor(0, 0, 0, 38));
    sol.setColorAt(1, QColor(0, 0, 0, 0));
    p.fillRect(QRect(0, 0, 60, r.height()), sol);
    QFont baslik(QStringLiteral("Lora"));
    baslik.setPixelSize(54);
    baslik.setBold(true);
    QFont govde(QStringLiteral("Lora"));
    govde.setPixelSize(38);
    p.setPen(QColor(0x2B2620));
    int y = 190;
    for (int i = 0; i < satirlar.size(); ++i) {
        const bool ilk = i == 0;
        p.setFont(ilk ? baslik : govde);
        const QRect kutu(150, y, r.width() - 300, 1200);
        QRect sinir;
        p.drawText(kutu, int(Qt::TextWordWrap) | int(ilk ? Qt::AlignHCenter : Qt::AlignJustify), satirlar[i], &sinir);
        y = sinir.bottom() + (ilk ? 70 : 34);
    }
    p.setFont(govde);
    p.setPen(QColor(0x6B6255));
    p.drawText(QRect(0, r.height() - 150, r.width(), 60), Qt::AlignCenter, QString::number(sayfa));
    p.end();
    return r.save(klasor + QStringLiteral("/%1.webp").arg(sayfa), "PNG");
}

// PDF kartının sekiz durumu (Aşama 3, Görev 13; T14 düzeltme 1; A3 genel denetim M9): sahibin eklediği kurgusal
// PDF'ler, sabit vekil durumuyla rafa eklenir (paketleri yok; açılmazlar). Sırasıyla: çeviri sürüyor (inmiş bölümler
// okunur), duraklamış, bitti ama 2 sayfa kontrol edilmeli, dönüştürülemedi (sunucunun metni), taranmış (A3-43, kısa
// metin A3-45), kalıcı indirme hatası ve cihazda yer yok (A3-38, kırmızı), bu sürüm okuyamıyor (A3-42, kopya açık).
const QString PDF_DONUSEN = QStringLiteral("u-1c8e4b70000000000000000000000ad1");
QList<KitaplarimOgesi> pdfKartlari()
{
    struct Pdf {
        const char *kimlik, *baslik, *yazar, *durum, *yerel;
        int sayfa, biten, kontrol;
        const char* hata;
        bool taranmis = false;
        const char* yerelHata = "";   // kalıcı indirme hatasının kodu (A3-38)
        bool kopya = false;           // yerel "hata"/"guncelle"de denetlenmiş kopya var
    };
    static const Pdf liste[] = {
        {"u-1c8e4b70000000000000000000000ad1", "Tarla Günlüğü", "H. Yılmaz", "donusturuluyor", "hazir", 312, 140, 0, ""},
        {"u-5b2f9e10000000000000000000000ad2", "Kervan Yolu", "", "duraklatildi", "hazir", 188, 96, 0, ""},
        {"u-9e4a7c30000000000000000000000ad3", "Dağ Evi Mektupları", "S. Arslan", "hazir", "hazir", 64, 64, 2, ""},
        {"u-d36b2f50000000000000000000000ad4", "Eski Fotoğraflar", "", "hata", "yok", 40, 0, 0,
         "Bu PDF parolalı; dönüştürülemedi."},
        // A3-43, A3-45: taranmış hazır PDF, kartta kısa PDF_TARANMIS_KART (tek satır).
        {"u-7a51c3e0000000000000000000000ad5", "Köy Defteri", "Ö. Demir", "hazir", "hazir", 24, 24, 0, "", true},
        // A3-38: kalıcı indirme hatası (inmiş bölümler okunur) ve cihazda yer yok (kopya yok).
        {"u-3f8d1a60000000000000000000000ad6", "Değirmen Hesapları", "", "hazir", "hata", 96, 96, 0, "", false,
         "not_found", true},
        {"u-a2c6e490000000000000000000000ad7", "Yayla Notları", "K. Şahin", "donusturuluyor", "hata", 220, 80, 0, "",
         false, "yer_yok", false},
        // A3-42: sunucu kitabı daha yeni biçime çıkardı; eldeki kopya açık, kartta "Okur'u güncelle".
        {"u-6e19b7d0000000000000000000000ad8", "Pınar Başı", "M. Kaya", "hazir", "guncelle", 48, 48, 0, "", false, "",
         true},
    };
    QList<KitaplarimOgesi> l;
    qint64 eklenme = 1000;
    for (const Pdf& p : liste) {
        KitaplarimOgesi o;
        o.kayit.kimlik = QString::fromLatin1(p.kimlik);
        o.kayit.baslik = QString::fromUtf8(p.baslik);
        o.kayit.yazar = QString::fromUtf8(p.yazar);
        o.kayit.kaynakBicimi = QStringLiteral("pdf");
        o.kayit.durum = QString::fromLatin1(p.durum);
        o.kayit.hata = QString::fromUtf8(p.hata);
        o.kayit.paketOzeti = o.kayit.durum == u"hata" ? QString() : QString(64, u'a');
        o.kayit.pdf = PdfDurumu{p.sayfa, p.biten, 0, {}, 0};
        o.kayit.denetim.kontrol = p.kontrol;
        o.kayit.denetim.taranmis = p.taranmis;
        o.kayit.eklenme = eklenme--;
        o.yerelDurum = QString::fromLatin1(p.yerel);
        o.yerelHata = QString::fromLatin1(p.yerelHata);
        o.kopyaVar = p.kopya;
        l << o;
    }
    return l;
}

// Gruptan rafı fikstürü (Aşama 4): kapaklı ve adlı, kapaklı ve adsız, kapaksız ve adlı, eklenmekte olan. Kapaklar
// çizilir (gerçek bir kitabın kapağı değil). Adlar ve başlıklar kurgusaldır.
struct GrupFiksturu {
    const char *kimlik, *baslik, *yazar, *bicim, *paylasan;
    const char *renk1, *renk2;   // kapak; boşsa kapaksız (düz renkli blok)
};
const GrupFiksturu GRUP_KITAPLARI[] = {
    {"u-6a1e0c2d9b8f47e5a3c1d0b2e4f6a8c0", "Kuşların Dili", "Selma Aydın", "epub", "Ahmet", "#1F4E46", "#0E2A26"},
    {"u-7b2f1d3e0c9058f6b4d2e1c3f5a7b9d1", "Sessiz Kasaba", "R. Kılıç", "epub", "", "#7A2E2A", "#3B1513"},
    {"u-8c3a2e4f1d0169a7c5e3f2d4a6b8c0e2", "Deniz Notları", "", "txt", "Zeynep Hanım", "", ""},
    {"u-9d4b3f5a2e127ab8d6f4a3e5b7c9d1f3", "Uzun Bir Yolculuğun Hikâyesi", "M. Er", "epub", "Mehmet", "", ""},
};
const QString GRUPTA_EKLENIYOR = QStringLiteral("u-9d4b3f5a2e127ab8d6f4a3e5b7c9d1f3");

// Gruptan kartı için çizilmiş kapak (2:3, 600×900): koyu iki renkli geçiş, ince çerçeve, ortada başlık, altta yazar.
bool grupKapagiCiz(const QString& yol, const GrupFiksturu& k)
{
    QImage resim(600, 900, QImage::Format_RGB32);
    QPainter p(&resim);
    p.setRenderHint(QPainter::Antialiasing);
    QLinearGradient gecis(0, 0, 0, 900);
    gecis.setColorAt(0, QColor(QString::fromLatin1(k.renk1)));
    gecis.setColorAt(1, QColor(QString::fromLatin1(k.renk2)));
    p.fillRect(resim.rect(), gecis);
    const QColor acik(0xF3, 0xEC, 0xDC);
    p.setPen(QPen(QColor(acik.red(), acik.green(), acik.blue(), 120), 3));
    p.drawRect(QRectF(34, 34, 532, 832));
    p.setPen(acik);
    QFont baslik(QStringLiteral("Lora"));
    baslik.setPixelSize(64);
    baslik.setWeight(QFont::DemiBold);
    p.setFont(baslik);
    p.drawText(QRectF(70, 250, 460, 320), Qt::AlignHCenter | Qt::AlignVCenter | Qt::TextWordWrap,
               QString::fromUtf8(k.baslik));
    p.drawLine(QPointF(260, 600), QPointF(340, 600));
    QFont yazar(QStringLiteral("Plus Jakarta Sans"));
    yazar.setPixelSize(30);
    yazar.setLetterSpacing(QFont::PercentageSpacing, 108);
    p.setFont(yazar);
    p.drawText(QRectF(70, 720, 460, 60), Qt::AlignHCenter | Qt::AlignVCenter,
               QString::fromUtf8(k.yazar).toUpper());
    p.end();
    return QDir().mkpath(QFileInfo(yol).path()) && resim.save(yol, "PNG");
}

// Vekilin sabit durumu: eşitleme açık, Gruptan listesi (en yeni paylaşım önce) ve çizilmiş kapaklar.
KitapVekili::SinamaDurumu grupDurumu()
{
    KitapVekili::SinamaDurumu d;
    d.eklenebilir = true;
    const QString dizin = QDir(qEnvironmentVariable("KELAM_VERI_DIZINI")).filePath(QStringLiteral("ekran-grup-kapaklari"));
    qint64 paylasma = 1796400000000;
    for (const GrupFiksturu& k : GRUP_KITAPLARI) {
        GrupKitabi g;
        g.kimlik = QString::fromLatin1(k.kimlik);
        g.baslik = QString::fromUtf8(k.baslik);
        g.yazar = QString::fromUtf8(k.yazar);
        g.bicim = QString::fromLatin1(k.bicim);
        g.paylasan = QString::fromUtf8(k.paylasan);
        g.paylasma = paylasma--;
        g.boyut = 120000;
        if (*k.renk1) {
            g.kapak = g.kimlik.mid(2);   // özet yerine (yalnız eşleme anahtarı)
            const QString yol = QDir(dizin).filePath(g.kapak + QStringLiteral(".png"));
            if (QFileInfo::exists(yol) || grupKapagiCiz(yol, k))
                d.grupKapaklari.insert(g.kapak, yol);
        }
        d.grup.append(g);
    }
    d.grupEkleniyor.insert(GRUPTA_EKLENIYOR);
    return d;
}

// Liste satırları QObject ağacında değil, yalnız görsel ağaçtadır.
QQuickItem* gorselOge(QQuickItem* kok, const QString& ad)
{
    if (!kok || kok->objectName() == ad)
        return kok;
    for (QQuickItem* c : kok->childItems())
        if (QQuickItem* b = gorselOge(c, ad))
            return b;
    return nullptr;
}

// Plan ekranı: Sözler'in Plan ekranındaki konumu (bugünkü aralık s. 294 → 324'ün 18. sayfası).
constexpr int PLAN_SOZLER_SAYFASI = 312;

// Metin türü ekranlarının kitapları (Görev 8; herkul.org eşleri ~/ortak/okur-okuma-duzeni/herkul).
const QString MESNEVI = QStringLiteral("herkul:risale:mesnevi-i-nuriye");
const QString KIRIK_TESTI_1 = QStringLiteral("herkul:pirlanta:kirik-testi1-kirik-testi-182");
const QString KZT_1 = QStringLiteral("herkul:pirlanta:kalbin-zumrut-tepeleri1-187");
const QString AGT_1 = QStringLiteral("herkul:pirlanta:asrin-getirdigi-tereddutler1-144");
constexpr int BASLIK_SAYFASI = 27;   // Sözler s. 27: Birinci Söz'ün başı

constexpr int YOKLAMA_MS = 100;
constexpr int DURULMA_MS = 900;          // hazır koşulu bu kadar kesintisiz sürünce (geçişler 140 ms) alınır
constexpr int EVRE_SINIRI_MS = 180000;   // arama dizini önbelleksizse ilk kurulum uzun sürebilir

constexpr qint64 GUN_MS = 24LL * 3600 * 1000;

// Basılı sayfa `no`: bölümü, sayfanın başındaki ham ofset (blok + dipnot başlarının en küçüğü), bölümdeki basılı
// sayfa sırası ve sayısı.
struct FiksturYeri {
    Bolum bolum;
    int bolumSirasi = 0, bolumSayisi = 0, ham = 0, sira = 0, sayisi = 0;
    const Sayfa& sayfa() const { return bolum.sayfalar.at(sira); }
};

std::optional<FiksturYeri> sayfaYeri(const Kulliyat& kulliyat, const QString& kimlik, int no)
{
    const std::optional<KitapBilgisi> kitap = kulliyat.kitap(kimlik);
    if (!kitap)
        return std::nullopt;
    const QList<BolumBilgisi> bolumler = kulliyat.bolumler(*kitap);
    for (int b = 0; b < bolumler.size(); ++b) {
        if (!bolumler[b].sayfaNolari.contains(no))
            continue;
        FiksturYeri y;
        y.bolum = kulliyat.bolum(*kitap, b);
        y.bolumSirasi = b;
        y.bolumSayisi = int(bolumler.size());
        int sira = 0, bulunan = -1;
        for (const Sayfa& s : y.bolum.sayfalar) {
            if (!s.no)
                continue;
            if (*s.no == no && bulunan < 0) {
                bulunan = sira;
                std::optional<int> bas;
                for (const QList<Blok>* bloklar : {&s.bloklar, &s.dipnotlar})
                    for (const Blok& blok : *bloklar)
                        bas = std::min(bas.value_or(blok.bas()), blok.bas());
                y.ham = bas.value_or(0);
            }
            ++sira;
        }
        if (bulunan < 0)
            return std::nullopt;
        y.sira = bulunan;
        y.sayisi = sira;
        return y;
    }
    return std::nullopt;
}

FiksturYeri sayfaYeriKesin(const Kulliyat& kulliyat, const QString& kimlik, int no)
{
    std::optional<FiksturYeri> y = sayfaYeri(kulliyat, kimlik, no);
    if (!y)
        throw std::runtime_error(QStringLiteral("%1 kitabında basılı sayfa %2 yok").arg(kimlik).arg(no).toStdString());
    return std::move(*y);
}

// Basılı sayfa `no`nun başındaki konum ve okuyucunun o sayfa için yazacağı ilerleme.
std::optional<std::pair<QString, double>> basiliKonum(const Kulliyat& kulliyat, const QString& kimlik, int no)
{
    const std::optional<FiksturYeri> y = sayfaYeri(kulliyat, kimlik, no);
    if (!y)
        return std::nullopt;
    return std::pair{konum::olustur(y->bolum, y->ham, y->sira, y->sayisi),
                     konum::ilerleme(y->bolumSirasi, y->bolumSayisi, y->sira, y->sayisi)};
}

void yaz(const QString& metin)
{
    std::fputs(qPrintable(metin + u'\n'), stdout);
    std::fflush(stdout);
}

void hataYaz(const QString& metin)
{
    std::fputs(qPrintable(metin + u'\n'), stderr);
    std::fflush(stderr);
}

QByteArray gomulu(const QString& ad)
{
    QFile f(QStringLiteral(":/ekran-al/") + ad);
    if (!f.open(QIODevice::ReadOnly))
        throw std::runtime_error(QStringLiteral("Gömülü fikstür yok: %1").arg(ad).toStdString());
    return f.readAll();
}

// Kök, elle arama ve TDV'de soru ekranlarının (tasarım 2027-01-01) uydurma sözlük cevapları.
const QJsonObject& aramaFiksturu()
{
    static const QJsonObject kok = QJsonDocument::fromJson(gomulu(QStringLiteral("sozluk-arama.json"))).object();
    return kok;
}

// Yerel saatle öğlen (tuvalin tarihleri; saat dilimi kaymasında da aynı gün).
qint64 gun(int yil, int ay, int g)
{
    return QDateTime(QDate(yil, ay, g), QTime(12, 0)).toMSecsSinceEpoch();
}

// Sözlük kayıtlarını (bu cihazın yerel yazımları olarak) depoya yazan küçük yardımcı.
struct SozlukFiksturu {
    Depo& depo;
    Hlc& hlc;
    const Kulliyat& kulliyat;

    Sozcuk sozcuk(const QString& tdvId, const QString& kubId, const QString& gorunen, const QString& baslik,
                  const QString& tanim, qint64 zaman)
    {
        Sozcuk s;
        s.gorunen = gorunen;
        s.katliAnahtar = katliAnahtar(gorunen);
        s.tdvId = tdvId;
        s.kubbealtiId = kubId;
        s.tdvBaslik = baslik;
        s.tdvTanim = tanim;
        s.tdvTur = tdvId.isEmpty() ? QString() : TUR_DOGRUDAN;
        s.ilkBakis = s.sonBakis = zaman;
        depo.yerelYaz(sozluk_ns::SOZCUK, s.anahtar(), s.belge(), hlc.damga(zaman));
        return s;
    }
    void acilis(const QString& site, const QString& maddeId, int sayi, qint64 zaman)
    {
        if (sayi > 0)
            depo.yerelYaz(sozluk_ns::ACILIS, acilisAnahtariKur(site, maddeId, KURULUM), Acilis{sayi, zaman}.belge(),
                          hlc.damga(zaman));
    }
    void notYaz(const Sozcuk& s, const QString& metin, qint64 zaman)
    {
        SozcukNotu n;
        n.anahtar = QUuid::createUuid().toString(QUuid::WithoutBraces);
        n.sozcuk = s.anahtar();
        n.metin = metin;
        n.olusturma = n.guncelleme = zaman;
        depo.yerelYaz(sozluk_ns::NOT, n.anahtar, n.belge(), hlc.damga(zaman));
    }
    // Kitabın basılı sayfasındaki kelimeye bakış (Lügat'ın yazacağı gibi: konum kelimenin başı, çevre metin dokunuş
    // bağlamı, katlı yazılış).
    void bakis(const Sozcuk& s, const QString& kitap, int sayfa, const QString& kelime, qint64 zaman)
    {
        int bolum = 0;
        const std::optional<KelimeDokunusu> d = EkranAl::sayfadakiKelime(kulliyat, kitap, sayfa, kelime, &bolum);
        if (!d)
            throw std::runtime_error(QStringLiteral("%1 s. %2'de \"%3\" yok").arg(kitap).arg(sayfa).arg(kelime)
                                         .toStdString());
        Bakis b;
        b.anahtar = QUuid::createUuid().toString(QUuid::WithoutBraces);
        b.sozcuk = s.anahtar();
        b.kitapId = kitap;
        b.bolum = bolum;
        b.konum = d->bas;
        b.cevreMetin = d->baglam;
        b.tarih = zaman;
        b.katliYazilis = katliAnahtar(d->kelime);
        depo.yerelYaz(sozluk_ns::BAKIS, b.anahtar, b.belge(), hlc.damga(zaman));
    }
};

// Notlar fikstürü: Sözler'in basılı sayfalarındaki cümlelere işaretler ve yer imleri (Android'in yazacağı kayıtlar:
// vurgu planlayıcı yolu, not seçim yolu, yer imi sayfa başında).
struct IsaretFiksturu {
    Depo& depo;
    Hlc& hlc;
    const Kulliyat& kulliyat;
    QString kitap;

    // Sayfanın gövde bloklarında alıntının ilk geçişi: (sayfa yeri, baş).
    std::pair<FiksturYeri, int> bul(int no, const QString& alinti) const
    {
        FiksturYeri y = sayfaYeriKesin(kulliyat, kitap, no);
        for (const Blok& blok : y.sayfa().bloklar) {
            const qsizetype i = y.bolum.metin.indexOf(alinti, blok.bas());
            if (i >= 0 && i + alinti.size() <= blok.son())
                return {std::move(y), int(i)};
        }
        throw std::runtime_error(QStringLiteral("%1 s. %2'de \"%3\" yok").arg(kitap).arg(no).arg(alinti).toStdString());
    }
    // Sayfanın ilk Arapçasız paragrafının ilk cümlesi (en az 25, en çok ~120 karakter).
    QString ilkCumle(int no) const
    {
        const FiksturYeri y = sayfaYeriKesin(kulliyat, kitap, no);
        for (const Blok& blok : y.sayfa().bloklar) {
            if (blok.tur != BlokTuru::Paragraf)
                continue;
            const QString metin = y.bolum.metin.mid(blok.bas(), blok.son() - blok.bas());
            if (metin.size() < 40
                || std::any_of(metin.cbegin(), metin.cend(), [](QChar c) { return c.script() == QChar::Script_Arabic; }))
                continue;
            qsizetype son = -1;
            for (qsizetype i = 25; i < metin.size() && i < 140 && son < 0; ++i)
                if (metin.at(i) == u'.' || metin.at(i) == u'!' || metin.at(i) == u'?')
                    son = i + 1;
            if (son < 0)
                son = metin.lastIndexOf(u' ', 120);
            return metin.left(son).trimmed();
        }
        throw std::runtime_error(QStringLiteral("%1 s. %2'de düz paragraf yok").arg(kitap).arg(no).toStdString());
    }
    void vurgu(int no, const QString& alinti, qint64 zaman, const QString& tur = TUR_VURGU, int yuva = 0)
    {
        const auto [y, bas] = bul(no, alinti);
        Isaret i;
        i.anahtar = yeniAnahtar();
        i.kitap = kitap;
        i.bolum = y.bolumSirasi;
        i.bas = bas;
        i.son = bas + int(alinti.size());
        i.secili = alinti;
        const auto [bk, sk] = vurguKonumlari(y.bolum.metin, i.bas, i.son, i.secili, konum::href(i.bolum));
        i.basKonum = bk;
        i.sonKonum = sk;
        i.renk = renkBasvurusu(yuva, tur);
        i.tur = tur;
        i.olusturma = i.guncelleme = zaman;
        depo.yerelYaz(isaret_ns::NOT, i.anahtar, i.belge(), hlc.damga(zaman));
    }
    QString notYaz(int no, const QString& alinti, const QString& metin, qint64 zaman, const QString& cihaz = KURULUM)
    {
        const auto [y, bas] = bul(no, alinti);
        const Isaret i = yeniNot(y.bolum, kitap, bas, bas + int(alinti.size()), y.sira, int(y.bolum.sayfalar.size()),
                                 metin, zaman);
        depo.yerelYaz(isaret_ns::NOT, i.anahtar, i.belge(), Hlc::bicim(zaman, 0, cihaz));
        return i.anahtar;
    }
    void yerImi(int no, qint64 zaman)
    {
        const FiksturYeri y = sayfaYeriKesin(kulliyat, kitap, no);
        const YerImi i = yeniYerImi(y.bolum, kitap, y.ham, y.sira, int(y.bolum.sayfalar.size()), zaman);
        depo.yerelYaz(isaret_ns::YER_IMI, i.anahtar, i.belge(), hlc.damga(zaman));
    }
};

// Plan dosyası (tools/herkul/build_plan.py biçimi): her gün (tarih, basılı sayfa) → o sayfanın başındaki locator.
QString planDosyasi(const Kulliyat& kulliyat, const QString& kitap, const QString& baslik,
                    const QList<std::pair<QDate, int>>& gunler)
{
    QJsonArray dizi;
    for (qsizetype g = 0; g < gunler.size(); ++g) {
        const FiksturYeri y = sayfaYeriKesin(kulliyat, kitap, gunler.at(g).second);
        const QString& t = y.bolum.metin;
        const int uzunluk = int(t.size()), ofset = y.ham, son = std::min(uzunluk, ofset + 96);
        const int once = std::max(0, ofset - 32);
        const QString href = konum::href(y.bolumSirasi);
        const QJsonObject locator{{QStringLiteral("version"), 2},
                                  {QStringLiteral("href"), href},
                                  {QStringLiteral("textPosition"), ofset},
                                  {QStringLiteral("textLength"), uzunluk},
                                  {QStringLiteral("exact"), t.mid(ofset, son - ofset)},
                                  {QStringLiteral("prefix"), t.mid(once, ofset - once)},
                                  {QStringLiteral("suffix"), t.mid(son, 32)},
                                  {QStringLiteral("progression"),
                                   std::round(double(ofset) / std::max(1, uzunluk) * 1e6) / 1e6}};
        dizi.append(QJsonObject{{QStringLiteral("gun"), int(g + 1)},
                                {QStringLiteral("tarih"), gunler.at(g).first.toString(Qt::ISODate)},
                                {QStringLiteral("kelime_hedefi_kumulatif"), 0},
                                {QStringLiteral("hedef"), QJsonObject{{QStringLiteral("chapterIndex"), y.bolumSirasi},
                                                                      {QStringLiteral("href"), href},
                                                                      {QStringLiteral("sayfa"), gunler.at(g).second},
                                                                      {QStringLiteral("locator"), locator}}}});
    }
    const QJsonObject dosya{{QStringLiteral("kitap_id"), kitap},
                            {QStringLiteral("kitap"), baslik},
                            {QStringLiteral("gunluk_kelime_hedefi"), 0},
                            {QStringLiteral("baslangic_tarihi"), gunler.first().first.toString(Qt::ISODate)},
                            {QStringLiteral("gunler"), dizi}};
    return QString::fromUtf8(QJsonDocument(dosya).toJson(QJsonDocument::Compact));
}

// Ardışık günler: ilk tarihten başlayarak adim günde bir; sayfa ilkSayfa + (gün − 1) × artis.
QList<std::pair<QDate, int>> gunluk(QDate ilk, int gunSayisi, int adim, int ilkSayfa, int artis)
{
    QList<std::pair<QDate, int>> l;
    for (int i = 0; i < gunSayisi; ++i)
        l.append({ilk.addDays(qint64(i) * adim), ilkSayfa + i * artis});
    return l;
}

} // namespace

// Elle arama ve soru ekranlarının yerel sözlük sunucusu (sozluk-arama.json). Dosyada `sor` adlı cevap yoksa soru cevapsız kalır
// ("Cevap aranıyor…").
class EkranSozlukSunucusu : public QTcpServer {
public:
    explicit EkranSozlukSunucusu(QObject* ebeveyn) : QTcpServer(ebeveyn)
    {
        listen(QHostAddress::LocalHost);
        connect(this, &QTcpServer::newConnection, this, [this] {
            while (QTcpSocket* s = nextPendingConnection()) {
                connect(s, &QTcpSocket::disconnected, s, &QObject::deleteLater);
                connect(s, &QTcpSocket::readyRead, s, [this, s] {
                    const QByteArray istek = s->property("istek").toByteArray() + s->readAll();
                    s->setProperty("istek", istek);
                    if (!istek.contains("\r\n\r\n"))
                        return;
                    const QUrl yol(QString::fromLatin1(istek.split(' ').value(1)));
                    QByteArray govde = R"({"durum":"tamam","kayitsiz":true,"tdv_sor":true,"tdv_sor_genel":true})";
                    if (yol.path() == QLatin1String("/v1/oneri")) {
                        const QString q = QUrlQuery(yol).queryItemValue(QStringLiteral("q"), QUrl::FullyDecoded);
                        govde = QJsonDocument(aramaFiksturu().value(QLatin1String("oneri")).toObject().value(q).toArray())
                                    .toJson(QJsonDocument::Compact);
                    } else if (yol.path() == QLatin1String("/v1/tdv-sor")) {
                        const QJsonValue cevap = aramaFiksturu().value(QLatin1String("sor")).toObject().value(sor);
                        if (cevap.isUndefined())
                            return;
                        govde = QJsonDocument(cevap.toObject()).toJson(QJsonDocument::Compact);
                    }
                    s->write("HTTP/1.1 200 OK\r\nContent-Type: application/json\r\nConnection: close\r\nContent-Length: "
                             + QByteArray::number(govde.size()) + "\r\n\r\n" + govde);
                    s->disconnectFromHost();
                });
            }
        });
    }
    QString sor;   // sozluk-arama.json › sor'daki cevap
};

const QStringList& EkranAl::ekranlar()
{
    static const QStringList adlar{QStringLiteral("kutuphane"), QStringLiteral("okuma"),
                                   QStringLiteral("cift-sayfa"), QStringLiteral("icindekiler"),
                                   QStringLiteral("arama"),      QStringLiteral("ayarlar"),
                                   QStringLiteral("lugat"),      QStringLiteral("kelimeler"),
                                   QStringLiteral("notlar"),     QStringLiteral("plan"),
                                   QStringLiteral("orman-ada"),  QStringLiteral("orman-harita"),
                                   QStringLiteral("orman-bos"),  QStringLiteral("orman-esitleme-kapali"),
                                   QStringLiteral("baglan")};
    return adlar;
}

QDateTime EkranAl::planSaati()
{
    return QDateTime(QDate(2026, 12, 4), QTime(14, 0));
}

QHash<QString, std::pair<QString, double>> EkranAl::planKonumlari(const Kulliyat& kulliyat)
{
    const auto k = basiliKonum(kulliyat, SOZLER, PLAN_SOZLER_SAYFASI);
    if (!k)
        return {};
    return {{SOZLER, *k}};
}

// ---- Bağlantıdan ekle paneli (Görev 7) ----
namespace {

namespace B = baglanti;

QJsonObject yaziOgesi(const QString& metin, const QJsonObject& ek = {})
{
    QJsonObject o{{QStringLiteral("type"), QStringLiteral("text")}, {QStringLiteral("text"), metin}};
    for (auto it = ek.begin(); it != ek.end(); ++it)
        o.insert(it.key(), it.value());
    return o;
}
QJsonObject paragrafBlogu(const QString& id, const QJsonArray& icerik, const QJsonObject& ek = {})
{
    QJsonObject b{{QStringLiteral("id"), id}, {QStringLiteral("type"), QStringLiteral("paragraph")},
                  {QStringLiteral("alignment"), QStringLiteral("justify")}, {QStringLiteral("content"), icerik}};
    for (auto it = ek.begin(); it != ek.end(); ++it)
        b.insert(it.key(), it.value());
    return b;
}
QJsonObject onizlemeParcasi(const QString& kimlik, const QString& tur, const QString& md, const QJsonArray& bloklar)
{
    return {{QStringLiteral("kimlik"), kimlik}, {QStringLiteral("tur"), tur}, {QStringLiteral("md"), md},
            {QStringLiteral("bloklar"), bloklar}, {QStringLiteral("liste_bas"), false},
            {QStringLiteral("liste_son"), false}};
}

// Örnek web yazısı: başlık, paragraflar (kalın, eğik, bağlantı), liste, resim ve altyazısı, alıntı, tablo, alınamayan
// resim. Ad ve site uydurmadır.
QJsonObject ornekOnizleme()
{
    const auto madde = [](int n) {
        return QJsonObject{{QStringLiteral("listItem"),
                            QJsonObject{{QStringLiteral("ordered"), false}, {QStringLiteral("number"), n},
                                        {QStringLiteral("depth"), 1}}}};
    };
    const auto hucre = [](int sutun, const QString& metin, bool baslik = false) {
        QJsonObject h{{QStringLiteral("col"), sutun}, {QStringLiteral("content"), QJsonArray{yaziOgesi(metin)}}};
        if (baslik)
            h.insert(QStringLiteral("header"), true);
        return h;
    };
    const auto sira = [&](const QStringList& l, bool baslik = false) {
        QJsonArray hucreler;
        for (int i = 0; i < l.size(); ++i)
            hucreler.append(hucre(i, l.at(i), baslik));
        return QJsonObject{{QStringLiteral("cells"), hucreler}};
    };
    QJsonArray parcalar{
        onizlemeParcasi(QStringLiteral("p1"), QStringLiteral("paragraf"), QStringLiteral("…"),
                        {paragrafBlogu(QStringLiteral("p1_0"),
                                       {yaziOgesi(QStringLiteral("Her sonbahar ")),
                                        yaziOgesi(QStringLiteral("milyonlarca kuş"), {{QStringLiteral("bold"), true}}),
                                        yaziOgesi(QStringLiteral(" binlerce kilometre öteye doğru yola çıkar. Kimi "
                                                                 "gece uçar, kimi gündüz; kimi tek başına, kimi "
                                                                 "büyük sürüler hâlinde. Hepsi her yıl aynı "
                                                                 "yolu bulur."))})}),
        onizlemeParcasi(QStringLiteral("p2"), QStringLiteral("baslik"), QStringLiteral("## Yol nasıl bulunur?"),
                        {QJsonObject{{QStringLiteral("id"), QStringLiteral("p2_0")},
                                     {QStringLiteral("type"), QStringLiteral("heading")},
                                     {QStringLiteral("depth"), 2},
                                     {QStringLiteral("alignment"), QStringLiteral("justify")},
                                     {QStringLiteral("content"), QJsonArray{yaziOgesi(QStringLiteral("Yol nasıl bulunur?"))}}}}),
        onizlemeParcasi(QStringLiteral("p3"), QStringLiteral("paragraf"),
                        QStringLiteral("Araştırmalar kuşların birkaç pusulayı birlikte kullandığını gösteriyor: "
                                       "*güneşin konumu*, gece gökyüzündeki yıldızlar ve yerin manyetik alanı. "
                                       "Ayrıntılar [göç atlası](https://ornek.test/atlas) sayfasında."),
                        {paragrafBlogu(QStringLiteral("p3_0"),
                                       {yaziOgesi(QStringLiteral("Araştırmalar kuşların birkaç pusulayı birlikte "
                                                                 "kullandığını gösteriyor: ")),
                                        yaziOgesi(QStringLiteral("güneşin konumu"), {{QStringLiteral("italic"), true}}),
                                        yaziOgesi(QStringLiteral(", gece gökyüzündeki yıldızlar ve yerin manyetik "
                                                                 "alanı. Ayrıntılar ")),
                                        yaziOgesi(QStringLiteral("göç atlası"),
                                                  {{QStringLiteral("link"), QStringLiteral("https://ornek.test/atlas")}}),
                                        yaziOgesi(QStringLiteral(" sayfasında."))})}),
        onizlemeParcasi(QStringLiteral("p4"), QStringLiteral("liste"), QStringLiteral("- …"),
                        {paragrafBlogu(QStringLiteral("p4_0"), {yaziOgesi(QStringLiteral("Güneş pusulası: gündüz uçanlar için"))}, madde(1)),
                         paragrafBlogu(QStringLiteral("p4_1"), {yaziOgesi(QStringLiteral("Yıldız pusulası: gece göçmenleri için"))}, madde(2)),
                         paragrafBlogu(QStringLiteral("p4_2"), {yaziOgesi(QStringLiteral("Manyetik pusula: bulutlu havada"))}, madde(3))}),
        onizlemeParcasi(QStringLiteral("p5"), QStringLiteral("resim"), QStringLiteral("![Leyleklerin göç yolu](assets/r1)"),
                        {QJsonObject{{QStringLiteral("id"), QStringLiteral("p5_0")},
                                     {QStringLiteral("type"), QStringLiteral("image")},
                                     {QStringLiteral("asset"), QStringLiteral("r1")},
                                     {QStringLiteral("width"), 0}, {QStringLiteral("height"), 0},
                                     {QStringLiteral("alt"), QStringLiteral("Leyleklerin göç yolu")}},
                         paragrafBlogu(QStringLiteral("p5_1"), {yaziOgesi(QStringLiteral("Leyleklerin Avrupa'dan Afrika'ya göç yolu."))},
                                       {{QStringLiteral("caption"), true}})}),
        onizlemeParcasi(QStringLiteral("p6"), QStringLiteral("alinti"), QStringLiteral("> …"),
                        {paragrafBlogu(QStringLiteral("p6_0"),
                                       {yaziOgesi(QStringLiteral("Gökyüzünde iz bırakmayan bu yolculuk, nesilden "
                                                                 "nesile aktarılan bir bilgidir."))},
                                       {{QStringLiteral("quote"), true}})}),
        onizlemeParcasi(QStringLiteral("p7"), QStringLiteral("tablo"), QStringLiteral("| … |"),
                        {QJsonObject{{QStringLiteral("id"), QStringLiteral("p7_0")},
                                     {QStringLiteral("type"), QStringLiteral("table")},
                                     {QStringLiteral("cols"), 3},
                                     {QStringLiteral("rows"),
                                      QJsonArray{sira({QStringLiteral("Tür"), QStringLiteral("Yol"), QStringLiteral("Süre")}, true),
                                                 sira({QStringLiteral("Leylek"), QStringLiteral("10.000 km"), QStringLiteral("7 hafta")}),
                                                 sira({QStringLiteral("Kırlangıç"), QStringLiteral("9.000 km"), QStringLiteral("6 hafta")}),
                                                 sira({QStringLiteral("Turna"), QStringLiteral("4.000 km"), QStringLiteral("3 hafta")})}}}}),
        onizlemeParcasi(QStringLiteral("p8"), QStringLiteral("resim"), QStringLiteral("![Kırlangıç sürüsü](assets/r2)"),
                        {QJsonObject{{QStringLiteral("id"), QStringLiteral("p8_0")},
                                     {QStringLiteral("type"), QStringLiteral("image")},
                                     {QStringLiteral("asset"), QStringLiteral("r2")},
                                     {QStringLiteral("width"), 0}, {QStringLiteral("height"), 0},
                                     {QStringLiteral("alt"), QStringLiteral("Kırlangıç sürüsü")}}}),
        onizlemeParcasi(QStringLiteral("p9"), QStringLiteral("paragraf"), QStringLiteral("…"),
                        {paragrafBlogu(QStringLiteral("p9_0"),
                                       {yaziOgesi(QStringLiteral("Göç, kuşlar için hem bir zorunluluk hem de büyük bir "
                                                                 "risk. Yolda fırtınalar, açlık ve yorgunluk onları "
                                                                 "bekler; yine de her bahar aynı yuvaya dönerler."))})}),
    };
    return {{QStringLiteral("surum"), 1}, {QStringLiteral("baslik"), QStringLiteral("Kuşların Göç Yolları")},
            {QStringLiteral("yazar"), QStringLiteral("Deniz Aydın")}, {QStringLiteral("taban"), QString()},
            {QStringLiteral("parcalar"), parcalar},
            {QStringLiteral("resimler"),
             QJsonArray{QJsonObject{{QStringLiteral("kimlik"), QStringLiteral("r1")},
                                    {QStringLiteral("kaynak"), QStringLiteral("https://ornek.test/r/harita.png")},
                                    {QStringLiteral("alt"), QStringLiteral("Leyleklerin göç yolu")}},
                        QJsonObject{{QStringLiteral("kimlik"), QStringLiteral("r2")},
                                    {QStringLiteral("kaynak"), QStringLiteral("https://ornek.test/r/surü.png")},
                                    {QStringLiteral("alt"), QStringLiteral("Kırlangıç sürüsü")}}}}};
}

// Göç yolu haritası (çizim): açık gökyüzü geçişi, kıyı lekeleri, kesik çizgili yol ve duraklar.
QByteArray haritaResmi()
{
    QImage resim(960, 540, QImage::Format_RGB32);
    QPainter p(&resim);
    p.setRenderHint(QPainter::Antialiasing);
    QLinearGradient gok(0, 0, 0, 540);
    gok.setColorAt(0, QColor(0xDCE8F2));
    gok.setColorAt(1, QColor(0xF4EEDD));
    p.fillRect(resim.rect(), gok);
    p.setPen(Qt::NoPen);
    p.setBrush(QColor(0xC9D8B6));
    QPainterPath kara;
    kara.moveTo(80, 40);
    kara.cubicTo(260, 20, 420, 90, 470, 170);
    kara.cubicTo(520, 250, 430, 300, 520, 380);
    kara.cubicTo(610, 460, 560, 520, 470, 540);
    kara.lineTo(260, 540);
    kara.cubicTo(300, 430, 180, 330, 230, 240);
    kara.cubicTo(270, 160, 120, 140, 80, 40);
    p.drawPath(kara);
    p.setBrush(QColor(0xB9CDA2));
    p.drawEllipse(QPointF(700, 140), 150, 90);
    p.drawEllipse(QPointF(780, 400), 120, 110);
    QPen yol(QColor(0x2D458E), 5, Qt::DashLine, Qt::RoundCap);
    p.setPen(yol);
    p.setBrush(Qt::NoBrush);
    QPainterPath iz;
    iz.moveTo(180, 90);
    iz.cubicTo(420, 120, 560, 230, 640, 300);
    iz.cubicTo(720, 370, 760, 420, 790, 470);
    p.drawPath(iz);
    p.setPen(QPen(QColor(0xFFFFFF), 4));
    p.setBrush(QColor(0xB91C1C));
    for (const QPointF& d : {QPointF(180, 90), QPointF(470, 170), QPointF(640, 300), QPointF(790, 470)})
        p.drawEllipse(d, 11, 11);
    p.end();
    QByteArray b;
    QBuffer tampon(&b);
    tampon.open(QIODevice::WriteOnly);
    resim.save(&tampon, "PNG");
    return b;
}

class EkranIndiricisi : public B::SayfaIndirici {
public:
    B::IndirilenSayfa sayfaIndir(const QUrl& adres, const B::Iptal& iptal) override
    {
        if (adres.path().endsWith(QLatin1String("/yavas"))) {   // "Sayfa indiriliyor…" anı: vazgeçilene dek
            for (int i = 0; i < 1200 && !iptal(); ++i)
                QThread::msleep(50);
            throw B::IndirmeHatasi(B::Hata::Iptal);
        }
        const QByteArray govde = adres.path().endsWith(QLatin1String("/bos"))
                                     ? QByteArrayLiteral("<html><body data-bos></body></html>")
                                     : QByteArrayLiteral("<html><body><article>Kuşlar</article></body></html>");
        return {govde, adres, QStringLiteral("utf-8")};
    }
    QList<B::ResimSonucu> resimleriIndir(const QList<QUrl>& adresler, const QUrl&,
                                         const std::function<void(int, int)>& ilerleme, const B::Iptal&) override
    {
        QList<B::ResimSonucu> l;
        for (const QUrl& a : adresler) {
            B::ResimSonucu r;
            r.adres = a;
            if (a.path().endsWith(QLatin1String("harita.png"))) {
                r.bayt = haritaResmi();
                r.tur = QStringLiteral("png");
            } else {
                r.hata = B::Hata::ResimGecersiz;
            }
            l << r;
            ilerleme(int(l.size()), int(adresler.size()));
        }
        return l;
    }
};

// Önizleme uçları yerel; başka her uç "yok" (ekran görüntüsünde kitap eklenmez).
class EkranOnizlemeSunucusu : public KitapSunucusu {
public:
    [[noreturn]] static void yok()
    {
        throw KitapHatasi(QStringLiteral("not_found"), kitapHataMetni(QStringLiteral("not_found")), 404);
    }
    OnayDurumu onayDurumu() override { yok(); }
    void onay(bool) override { yok(); }
    YuklemeBaslangici yuklemeBaslat(QString, qint64, QString, QString) override { yok(); }
    ParcaSonucu parcaGonder(QString, qint64, QByteArray) override { yok(); }
    void yuklemeIptal(QString) override {}
    KitapDurumuYaniti durum(QString) override { yok(); }
    PaketManifesti paket(QString) override { yok(); }
    QByteArray dosyaParcasi(QString, QString, qint64) override { yok(); }
    QByteArray asilParcasi(QString, qint64) override { yok(); }
    void sil(QString) override { yok(); }
    QByteArray sayfaGoruntusu(const QString&, int) override { yok(); }
    void bilgiYaz(const QString&, const QString&, const QString&) override { yok(); }
    QString kanitGonder(QString, QString) override { yok(); }
    void paylas(QString, QString) override { yok(); }
    bool birak(QString) override { yok(); }
    QString ekle(QString) override { yok(); }
    std::optional<GrupListesi> grupKitaplari(QString) override { yok(); }
    QByteArray grupKapagi(QString, qint64) override { yok(); }
    OnizlemeYaniti onizlemeBaslat(const QByteArray& html, const QString&) override
    {
        if (html.contains("data-bos"))
            throw KitapHatasi(QStringLiteral("onizleme_bos"), KitapMetinleri::ONIZLEME_BOS, 422);
        return {true, QStringLiteral("ekran-onizleme"), ornekOnizleme()};
    }
    OnizlemeYaniti onizlemeAl(const QString& kimlik) override { return {true, kimlik, ornekOnizleme()}; }
    // Düzeltme: tek sayılı istek düşer, çift sayılı yazılanı tek paragraf olarak döner (B33 ekranı: düzeltme
    // "güncellenemedi" olur, Ekle'nin yeniden çizimi başarılı).
    OnizlemeYaniti onizlemeMd(const QJsonArray& parcalar) override
    {
        static std::atomic<int> sayac{0};
        if (sayac++ % 2 == 0)
            throw KitapHatasi(QStringLiteral("onizleme_hazirlanamadi"), KitapMetinleri::ONIZLEME_HAZIRLANAMADI, 503);
        QJsonArray donen;
        for (const QJsonValue& v : parcalar) {
            const QString kimlik = v[QLatin1String("kimlik")].toString(), md = v[QLatin1String("md")].toString();
            const QJsonObject yazi{{QStringLiteral("type"), QStringLiteral("text")}, {QStringLiteral("text"), md}};
            const QJsonObject blok{{QStringLiteral("id"), kimlik + QStringLiteral("_0")},
                                   {QStringLiteral("type"), QStringLiteral("paragraph")},
                                   {QStringLiteral("alignment"), QStringLiteral("justify")},
                                   {QStringLiteral("content"), QJsonArray{yazi}}};
            donen.append(QJsonObject{{QStringLiteral("kimlik"), kimlik}, {QStringLiteral("md"), md},
                                     {QStringLiteral("bloklar"), QJsonArray{blok}},
                                     {QStringLiteral("liste_bas"), false}, {QStringLiteral("liste_son"), false}});
        }
        return {true, QStringLiteral("ekran-md"),
                QJsonObject{{QStringLiteral("surum"), 1}, {QStringLiteral("parcalar"), donen}}};
    }
    void onizlemeSil(const QString&) override {}
};

} // namespace

void EkranAl::baglantiVekiliKur(QObject* ebeveyn)
{
    auto* v = new BaglantiVekili([] { return std::unique_ptr<B::SayfaIndirici>(std::make_unique<EkranIndiricisi>()); },
                                 [](const std::function<bool()>&) {
                                     return std::shared_ptr<KitapSunucusu>(std::make_shared<EkranOnizlemeSunucusu>());
                                 },
                                 ebeveyn);
    v->ekleyiciAyarla([](const QString& yol, const QString&) { QFile::remove(yol); });
    BaglantiVekili::ornekAyarla(v);
}

const QStringList& EkranAl::ekEkranlar()
{
    static const QStringList adlar{QStringLiteral("okuma-kaydirilmis"), QStringLiteral("buyuk-pencere"),
                                   QStringLiteral("kelimelerim"),       QStringLiteral("ayarlar-esitleme"),
                                   QStringLiteral("hesap-bildirimi"),   QStringLiteral("hesap-bildirimi-surum1"),
                                   // Okuma süreleri ve hata özetleri: izin penceresi, Ayarlar'daki anahtarları
                                   QStringLiteral("kayit-onayi"),       QStringLiteral("ayarlar-kayitlar"),
                                   QStringLiteral("ayarlar-kayit-silme"),
                                   QStringLiteral("cikis-sorusu"),      QStringLiteral("ayarlar-baglanti-yok"),
                                   QStringLiteral("ayarlar-baglanti-var"), QStringLiteral("baglan-baglanti-yok"),
                                   QStringLiteral("lugat-baglanti-yok"), QStringLiteral("ayarlar-sunucu-farkli"),
                                   QStringLiteral("anytype-secim"),     QStringLiteral("anytype-giris"),
                                   QStringLiteral("anytype-yeni-hesap"), QStringLiteral("anytype-hazirlaniyor"),
                                   QStringLiteral("anytype-kurulum-hatasi"), QStringLiteral("ayarlar-anytype"),
                                   QStringLiteral("ayarlar-anytype-hata"),
                                   // dal düzeltmesi: anahtar zinciri yok (P46), çıkış penceresi (I1), güncelleme ve son hata (I3)
                                   QStringLiteral("ayarlar-anytype-ifade-kaydedilmiyor"), QStringLiteral("ayarlar-anytype-cikis"),
                                   QStringLiteral("ayarlar-anytype-guncelle"), QStringLiteral("anytype-ifade-yeniden"),
                                   // Aşama 2 Görev 1: çevrimiçi çıkışta yüklenmemiş nesne (K41)
                                   QStringLiteral("ayarlar-anytype-cikis-yuklenmemis"),
                                   QStringLiteral("okuma-kaydetmiyor"), QStringLiteral("okuma-bekleniyor"),
                                   QStringLiteral("okuma-yanit-yok"),   QStringLiteral("okuma-kapatiliyor"),
                                   QStringLiteral("okuma-sepya"),       QStringLiteral("okuma-literata"),
                                   QStringLiteral("okuma-souven"),      QStringLiteral("okuma-dar"),
                                   QStringLiteral("okuma-genis"),       QStringLiteral("okuma-aa"),
                                   QStringLiteral("okuma-tutamak"),     QStringLiteral("okuma-surukle"),
                                   QStringLiteral("cift-sayfa-sepya"),  QStringLiteral("cift-sayfa-literata"),
                                   QStringLiteral("cift-sayfa-souven"), QStringLiteral("lugat-vurgu"),
                                   // Aşama 2 Görev 9: Lügat panelinde Anytype noktası + salt okunur not, kaydetmeyen kipte
                                   // soluk not alanı; Kelimeler'de salt okunur not
                                   QStringLiteral("lugat-anytype"),     QStringLiteral("lugat-kaydetmiyor"),
                                   QStringLiteral("kelimeler-anytype"),
                                   // Görev 9 düzeltme 1: kaydetmeyen kipte bekleyen not (alanda, altında açıklama) ve edilgin
                                   // alanın klavye odağı (halka, açıklama bildirimi)
                                   QStringLiteral("lugat-not-bekliyor"),
                                   // Görev 9 düzeltme 3: yazılamayan kelime notları (Kelimeler'de şerit, açık pencere)
                                   QStringLiteral("kelimeler-yazilamayan"),
                                   // Kelime kartları (Tekrar sekmesi): soru, mana, bitti, hiç kart yok
                                   QStringLiteral("tekrar"),            QStringLiteral("tekrar-mana"),
                                   QStringLiteral("tekrar-bitti"),      QStringLiteral("tekrar-bos"),
                                   // Okur istekleri (2026-12-24): rengi kaldırılmış kelime, söz öbeği, sayfaya not
                                   QStringLiteral("lugat-rengi-kaldirilmis"), QStringLiteral("lugat-obek"),
                                   QStringLiteral("lugat-obek-madde"), QStringLiteral("lugat-obek-baska"),
                                   QStringLiteral("lugat-tamlama"), QStringLiteral("lugat-ayrinti"),
                                   // Okur istekleri (2027-01-01): kelimenin kökü, elle arama, TDV'de bulma ve soru, bildirim
                                   QStringLiteral("lugat-kok"),
                                   QStringLiteral("lugat-kok-zincir"),
                                   QStringLiteral("lugat-kok-kapali"),
                                   QStringLiteral("buyuk-pencere-kok"),
                                   QStringLiteral("sozlukte-ara"),
                                   QStringLiteral("cift-sayfa-sozlukte-ara"),
                                   QStringLiteral("kelimeler-sozlukte"),
                                   QStringLiteral("tdv-bul"),
                                   QStringLiteral("tdv-soruluyor"),
                                   QStringLiteral("tdv-cevap"),
                                   QStringLiteral("cift-sayfa-tdv-cevap"),
                                   QStringLiteral("tdv-cevap-baska"),
                                   QStringLiteral("tdv-cevap-kelimeyle"),
                                   QStringLiteral("tdv-cevap-yok"),
                                   QStringLiteral("sozluk-bildirimi"),
                                   // Soru kutusu (2027-01-02): okurken ve Kütüphane'de maddesiz soru
                                   QStringLiteral("soru-kutusu"),
                                   QStringLiteral("soru-kutusu-soruluyor"),
                                   QStringLiteral("soru-kutusu-acilan"),
                                   QStringLiteral("soru-kutusu-kelimeyle"),
                                   QStringLiteral("kutuphane-soru"),
                                   QStringLiteral("sayfa-notu"),        QStringLiteral("cift-sayfa-notu"),
                                   QStringLiteral("cift-sayfa-notu-sag"),
                                   QStringLiteral("alti-renk"),
                                   QStringLiteral("solma"), QStringLiteral("ayarlar-solma"),
                                   QStringLiteral("dipnot-penceresi"),
                                   QStringLiteral("dipnot-penceresi-risale"), QStringLiteral("dipnot-penceresi-uzun"),
                                   // Görev 8d: üst çubukta Anytype durumu (beş durum, ipucu, uzun ad) ve "Kitaplar" alanı yok
                                   QStringLiteral("okuma-anytype-esitli"), QStringLiteral("okuma-anytype-esitleniyor"),
                                   QStringLiteral("okuma-anytype-cevrimdisi"), QStringLiteral("okuma-anytype-bagli-degil"),
                                   QStringLiteral("okuma-anytype-kurulmadi"), QStringLiteral("okuma-anytype-ipucu"),
                                   QStringLiteral("okuma-anytype-uzun"), QStringLiteral("ayarlar-anytype-alan-yok"),
                                   // Görev 8b: yazma kapısı (simgede bekleyen sayı, ipucu nedeni) ve çıkış beklemesi (P48)
                                   QStringLiteral("okuma-anytype-bekliyor"), QStringLiteral("okuma-anytype-ilk-esitleme"),
                                   QStringLiteral("ayarlar-anytype-cikis-bekle"), QStringLiteral("ayarlar-anytype-cikis-bekleniyor"),
                                   QStringLiteral("ayarlar-anytype-yine-de-cik"),
                                   // A2A-38: çıkış penceresinde hesap ya da "Kitaplar" alanı açılamıyor
                                   QStringLiteral("ayarlar-anytype-cikis-acilamiyor"), QStringLiteral("ayarlar-anytype-cikis-alan-yok"),
                                   // C-I1: çıkış penceresinde Okur eşitlemesi kapalı
                                   QStringLiteral("ayarlar-anytype-cikis-okur-kapali"),
                                   // Görev 8b düzeltme 1: Okur sunucusuna ulaşılamıyor (kapı 4)
                                   QStringLiteral("okuma-anytype-sunucu-yok"),
                                   // Görev 8b düzeltme 2 (Y-m6): Ayarlar kartı, Okur sunucusuna ulaşılamıyor (kapı 4)
                                   QStringLiteral("ayarlar-anytype-sunucu-yok"),
                                   // Genel denetim (m2): Anytype eşitleme hatası veriyor (kapı 5); ipucu ve Ayarlar kartı
                                   QStringLiteral("okuma-anytype-esitlenemiyor"), QStringLiteral("ayarlar-anytype-esitlenemiyor"),
                                   // Hesap bağı: dönen hesabın Okur eşitlemesi kapalı (kapı 6); kurulum açılamıyor
                                   QStringLiteral("ayarlar-anytype-okur-kapali"), QStringLiteral("ayarlar-anytype-acilamiyor"),
                                   // Aşama 2 Görev 8: kelime ilk aktarımı (Ayarlar kartının ilerleme satırı)
                                   QStringLiteral("ayarlar-anytype-kelime-aktarimi"),
                                   // A2A-37: kaydetmeyen kip (Okur öbür cihazda açık), 2 değişiklik ve yarım aktarım duruyor
                                   QStringLiteral("ayarlar-anytype-kaydetmiyor"),
                                   // Aşama 3 Görev 7b: Arapça yazı tipi seçeneği açık; Anytype yok (anahtar soluk); "Apply
                                   // custom CSS" kapalı ve yazım hatası (bütün satırlar)
                                   QStringLiteral("ayarlar-anytype-arapca"), QStringLiteral("ayarlar-anytype-arapca-yok"),
                                   QStringLiteral("ayarlar-anytype-arapca-hata"),
                                   // A3-22: seçenek açıkken Anytype kaldırılmış (anahtar canlı)
                                   QStringLiteral("ayarlar-anytype-arapca-kaldirilmis"),
                                   // kitap ekleme; Görev 9: tam ekran resim ve bağlantı onayı
                                   QStringLiteral("kitaplarim"),        QStringLiteral("kitaplarim-okuma"),
                                   QStringLiteral("kitap-onay"),        QStringLiteral("kitap-ekleme"),
                                   QStringLiteral("kitap-ekle"),        QStringLiteral("kitap-ekle-kopyalandi"),
                                   QStringLiteral("kitap-indirme"),
                                   QStringLiteral("kitap-birakma"),     QStringLiteral("kitap-menu"),
                                   QStringLiteral("kitap-silme"),       QStringLiteral("kitap-uzerine-yazma"),
                                   QStringLiteral("ayarlar-kitaplarim"), QStringLiteral("ayarlar-kitap-onayi"),
                                   // Sunum izni: panelin dört hâli (açıkken Kitaplarım'ın altında) ve izin penceresi
                                   QStringLiteral("ayarlar-sunum-kapali"), QStringLiteral("ayarlar-sunum-acik"),
                                   QStringLiteral("ayarlar-sunum-bekliyor"), QStringLiteral("ayarlar-sunum-pasif"),
                                   QStringLiteral("ayarlar-sunum-izni"),
                                   QStringLiteral("gruptan"),           QStringLiteral("kitap-paylas"),
                                   QStringLiteral("kitap-paylas-hata"), QStringLiteral("kitap-birakma-onayi"),
                                   QStringLiteral("kitap-menu-paylasilan"), QStringLiteral("kitap-silme-paylasilan"),
                                   QStringLiteral("kitap-resim"),       QStringLiteral("kitap-baglanti"),
                                   QStringLiteral("cift-sayfa-kitap-resim"), QStringLiteral("cift-sayfa-kitap-baglanti"),
                                   QStringLiteral("kitap-bos-raf"),     QStringLiteral("kitap-eklendi"),
                                   QStringLiteral("kitap-baglanti-eposta"), QStringLiteral("kitap-baglanti-eposta-acilmaz"),
                                   QStringLiteral("kitap-not-taslagi"), QStringLiteral("kitap-not-taslagi-atildi"),
                                   QStringLiteral("kitap-pdf-kartlari"), QStringLiteral("kitap-menu-pdf"),
                                   QStringLiteral("kitap-bilgi-duzenle"), QStringLiteral("kitap-bilgi-duzenle-hata"),
                                   QStringLiteral("kitap-pdf-isaret"),  QStringLiteral("kitap-pdf-asil"),
                                   QStringLiteral("kitap-pdf-bekleyen"), QStringLiteral("kitap-pdf-taranmis"),
                                   QStringLiteral("cift-sayfa-kitap-pdf-isaret"), QStringLiteral("cift-sayfa-kitap-pdf-asil"),
                                   QStringLiteral("cift-sayfa-kitap-pdf-bekleyen"),
                                   QStringLiteral("cift-sayfa-kitap-pdf-taranmis"),
                                   QStringLiteral("kitap-pdf-icindekiler"), QStringLiteral("kitap-pdf-asil-hata"),
                                   QStringLiteral("kitap-pdf-isaret-odak"),
                                   QStringLiteral("baglanti-paneli"),   QStringLiteral("baglanti-paneli-sepya"),
                                   QStringLiteral("baglanti-paneli-duzenleme"), QStringLiteral("baglanti-paneli-cikarildi"),
                                   QStringLiteral("baglanti-paneli-yukleniyor"), QStringLiteral("baglanti-paneli-hata"),
                                   QStringLiteral("baglanti-paneli-resim"), QStringLiteral("baglanti-paneli-guncellendi")};
    // Defter ekranları sonda (metin ekranlarından da sonra); notu değiştiren ikisi en sonda: öncekiler fikstürün
    // metnini gösterir.
    static const QStringList defter{QStringLiteral("defter"),               QStringLiteral("defter-acik"),
                                    QStringLiteral("defter-cift"),          QStringLiteral("defter-salt-okunur"),
                                    QStringLiteral("defter-bos"),           QStringLiteral("defter-onceki"),
                                    QStringLiteral("defter-onceki-acik"),   QStringLiteral("defter-cihazlar"),
                                    QStringLiteral("defter-cihazlar-acik"), QStringLiteral("defter-cihazlar-cift"),
                                    QStringLiteral("defter-cihazlar-ipucu"), QStringLiteral("defter-cihazlar-devam"),
                                    QStringLiteral("defter-dipnot"),        QStringLiteral("defter-vurgu"),
                                    QStringLiteral("defter-not"),           QStringLiteral("defter-menu")};
    // Görev 9: Not al, 📓 işaretleri, silme onayı, Notlar'da düzenleme (kaydı değiştirmezler: taslak yazılmaz, silme sorulur).
    static const QStringList notAl{QStringLiteral("not-al-cubuk"),       QStringLiteral("not-al-defter"),
                                   QStringLiteral("not-isaretli-sayfa"), QStringLiteral("not-isaretli-sayfa-ipucu"),
                                   QStringLiteral("not-silme-onayi"),    QStringLiteral("notlar-not-duzenleme"),
                                   QStringLiteral("notlar-silme-onayi"), QStringLiteral("notlar-silme-onayi-vurgu"),
                                   QStringLiteral("not-arapca"),         QStringLiteral("not-bolum-notu")};
    // Görev 9b: kendiliğinden renkli vurgu ve vurgu notları (vurgu-cubuk dışındakiler kaydı değiştirir: en sonda).
    static const QStringList vurgu{QStringLiteral("vurgu-cubuk"),      QStringLiteral("vurgu-sayfa"),
                                   QStringLiteral("vurgu-menu"),       QStringLiteral("vurgu-menu-notlu"),
                                   QStringLiteral("vurgu-sil-sorusu"), QStringLiteral("vurgu-defter")};
    static const QStringList hepsi = adlar + metinEkranlari() + defter + notAl + vurgu;
    return hepsi;
}

const QStringList& EkranAl::metinEkranlari()
{
    static const QStringList adlar{QStringLiteral("metin-baslik"),   QStringLiteral("metin-onsoz"),
                                   QStringLiteral("metin-dipnot"),   QStringLiteral("metin-siir"),
                                   QStringLiteral("metin-arapca"),   QStringLiteral("metin-farsca"),
                                   QStringLiteral("metin-kaynakca"), QStringLiteral("metin-imza")};
    return adlar;
}

namespace {

// Sayfanın başındaki ofset: blok ve dipnot başlarının en küçüğü.
int sayfaBasi(const Sayfa& s)
{
    std::optional<int> bas;
    for (const QList<Blok>* bloklar : {&s.bloklar, &s.dipnotlar})
        for (const Blok& blok : *bloklar)
            bas = std::min(bas.value_or(blok.bas()), blok.bas());
    return bas.value_or(0);
}

// Kitabın bölümlerinde, basılı sayfa sırasıyla uyan ilk gövde bloğu; gidilen yer bloğun basılı sayfasının başı.
std::optional<EkranAl::MetinHedefi> blokAra(const Kulliyat& kulliyat, const QString& kimlik,
                                            const std::function<bool(const Bolum&, const Blok&)>& uyar)
{
    const std::optional<KitapBilgisi> kitap = kulliyat.kitap(kimlik);
    if (!kitap)
        return std::nullopt;
    const int sayi = int(kulliyat.bolumler(*kitap).size());
    for (int b = 0; b < sayi; ++b) {
        const Bolum bolum = kulliyat.bolum(*kitap, b);
        for (const Sayfa& s : bolum.sayfalar)
            for (const Blok& blok : s.bloklar)
                if (uyar(bolum, blok))
                    return EkranAl::MetinHedefi{kimlik, b, sayfaBasi(s), blok.bas(), blok.son(), blok.tur};
    }
    return std::nullopt;
}

// Kitabın, notu en az `enAz` karakter olan ilk dipnot işareti; gidilen yer işaretin kendisidir.
std::optional<EkranAl::MetinHedefi> isaretAra(const Kulliyat& kulliyat, const QString& kimlik, int enAz)
{
    const std::optional<KitapBilgisi> kitap = kulliyat.kitap(kimlik);
    if (!kitap)
        return std::nullopt;
    const int sayi = int(kulliyat.bolumler(*kitap).size());
    for (int b = 0; b < sayi; ++b) {
        const Bolum bolum = kulliyat.bolum(*kitap, b);
        for (int si = 0; si < bolum.sayfalar.size(); ++si)
            for (const Blok& blok : bolum.sayfalar[si].bloklar)
                for (const Parca& p : blok.parcalar)
                    if (p.tur == ParcaTuru::DipnotIsareti && !p.numara && dipnotMetni(bolum, si, p.hedef).size() >= enAz) {
                        EkranAl::MetinHedefi h{kimlik, b, p.bas, p.bas, p.son(), blok.tur};
                        h.isaret = true;
                        return h;
                    }
    }
    return std::nullopt;
}

bool blokIcerir(const Bolum& bolum, const Blok& blok, const QString& metin)
{
    return bolum.metin.mid(blok.bas(), blok.son() - blok.bas()).contains(metin);
}

} // namespace

std::optional<EkranAl::MetinHedefi> EkranAl::metinHedefi(const Kulliyat& kulliyat, const QString& ekran)
{
    const auto turu = [](BlokTuru tur) { return [tur](const Bolum&, const Blok& b) { return b.tur == tur; }; };
    if (ekran == QLatin1String("metin-baslik")) {
        // Sözler s. 27 (sitede risale-sozler-s27): bölüm başlığı ve sayfanın başı; sayfada bir ara başlık da var.
        const std::optional<FiksturYeri> y = sayfaYeri(kulliyat, SOZLER, BASLIK_SAYFASI);
        if (!y || y->sayfa().bloklar.isEmpty()
            || std::none_of(y->sayfa().bloklar.cbegin(), y->sayfa().bloklar.cend(),
                            [](const Blok& b) { return b.tur == BlokTuru::Baslik; }))
            return std::nullopt;
        // Görünmesi beklenen: başlıktan sonraki ilk blok (bölüm başlığı satır olarak dizilmez, yaprağın ofsetlerinde yok).
        const auto ilk = std::find_if(y->sayfa().bloklar.cbegin(), y->sayfa().bloklar.cend(),
                                      [](const Blok& b) { return b.tur != BlokTuru::Baslik; });
        if (ilk == y->sayfa().bloklar.cend())
            return std::nullopt;
        return MetinHedefi{SOZLER, y->bolumSirasi, y->ham, ilk->bas(), ilk->son(), ilk->tur};
    }
    if (ekran == QLatin1String("metin-onsoz")) {
        // Kırık Testi 1, "Önsöz" bölümünün 3. basılı sayfası (sitede 4. sayfa: site başlığı ayrı sayfada sayar, §1.4).
        const std::optional<KitapBilgisi> kitap = kulliyat.kitap(KIRIK_TESTI_1);
        if (!kitap)
            return std::nullopt;
        const QList<BolumBilgisi> bolumler = kulliyat.bolumler(*kitap);
        for (int b = 0; b < bolumler.size(); ++b) {
            if (bolumler[b].baslik.trimmed() != QStringLiteral("Önsöz"))
                continue;
            const Bolum bolum = kulliyat.bolum(*kitap, b);
            if (bolum.sayfalar.size() < 3 || bolum.sayfalar[2].bloklar.isEmpty())
                return std::nullopt;
            const Blok& ilk = bolum.sayfalar[2].bloklar.first();
            return MetinHedefi{KIRIK_TESTI_1, b, sayfaBasi(bolum.sayfalar[2]), ilk.bas(), ilk.son(), ilk.tur};
        }
        return std::nullopt;
    }
    if (ekran == QLatin1String("dipnot-penceresi-risale"))
        return isaretAra(kulliyat, SOZLER, 1);
    if (ekran == QLatin1String("dipnot-penceresi-uzun"))
        return isaretAra(kulliyat, MESNEVI, 6000);
    // Görev 9: KELAM_EKRAN_KITAP, KELAM_EKRAN_BOLUM ve KELAM_EKRAN_SAYFA (1'den) verilince dipnot penceresi o basılı
    // sayfanın notu bulunan ilk hapına basar.
    if (const QString kitapKimligi = qEnvironmentVariable("KELAM_EKRAN_KITAP");
        ekran == QLatin1String("dipnot-penceresi") && !kitapKimligi.isEmpty()) {
        const std::optional<KitapBilgisi> kitap = kulliyat.kitap(kitapKimligi);
        const int b = std::max(1, qEnvironmentVariable("KELAM_EKRAN_BOLUM").toInt()) - 1;
        const int si = std::max(1, qEnvironmentVariable("KELAM_EKRAN_SAYFA").toInt()) - 1;
        if (!kitap || b >= kulliyat.bolumler(*kitap).size())
            return std::nullopt;
        const Bolum bolum = kulliyat.bolum(*kitap, b);
        if (si >= bolum.sayfalar.size())
            return std::nullopt;
        for (const Blok& blok : bolum.sayfalar[si].bloklar)
            for (const Parca& p : blok.parcalar)
                if (p.tur == ParcaTuru::DipnotIsareti && !p.numara && !hapMetni(p.metin).isEmpty()
                    && !notBul(bolum, si, p.hedef).isEmpty()) {
                    MetinHedefi h{kitapKimligi, b, sayfaBasi(bolum.sayfalar[si]), p.bas, p.son(), blok.tur};
                    h.isaret = true;
                    return h;
                }
        return std::nullopt;
    }
    if (ekran == QLatin1String("metin-dipnot") || ekran == QLatin1String("dipnot-penceresi")) {
        // Kırık Testi 1'de ilk basılı sayfasında dipnot işareti olan ilk bölüm; bölümün başından, işaret görünür.
        const std::optional<KitapBilgisi> kitap = kulliyat.kitap(KIRIK_TESTI_1);
        if (!kitap)
            return std::nullopt;
        const int sayi = int(kulliyat.bolumler(*kitap).size());
        for (int b = 0; b < sayi; ++b) {
            const Bolum bolum = kulliyat.bolum(*kitap, b);
            if (bolum.sayfalar.isEmpty())
                continue;
            for (const Blok& blok : bolum.sayfalar.first().bloklar)
                for (const Parca& p : blok.parcalar)
                    if (p.tur == ParcaTuru::DipnotIsareti && !p.numara && !p.hedef.isEmpty()) {
                        MetinHedefi h{KIRIK_TESTI_1, b, 0, p.bas, p.bas + int(p.metin.size()), blok.tur};
                        h.isaret = true;
                        return h;
                    }
        }
        return std::nullopt;
    }
    if (ekran == QLatin1String("metin-siir"))
        return blokAra(kulliyat, KIRIK_TESTI_1, [](const Bolum& bolum, const Blok& b) {
            return b.tur == BlokTuru::Siir && blokIcerir(bolum, b, QStringLiteral("Bir bîçare âşığım"));
        });
    if (ekran == QLatin1String("metin-arapca"))
        return blokAra(kulliyat, KIRIK_TESTI_1, turu(BlokTuru::Arapca));
    if (ekran == QLatin1String("metin-farsca"))
        return blokAra(kulliyat, KZT_1, turu(BlokTuru::Farsca));
    if (ekran == QLatin1String("metin-kaynakca"))
        return blokAra(kulliyat, KZT_1, turu(BlokTuru::Kaynakca));
    if (ekran == QLatin1String("metin-imza"))
        return blokAra(kulliyat, AGT_1, [](const Bolum& bolum, const Blok& b) {
            return b.tur == BlokTuru::Imza && blokIcerir(bolum, b, QStringLiteral("Safvet Senih"));
        });
    return std::nullopt;
}

std::optional<KelimeDokunusu> EkranAl::sayfadakiKelime(const Kulliyat& kulliyat, const QString& kimlik, int no,
                                                       const QString& kelime, int* bolumSirasi)
{
    const std::optional<KitapBilgisi> kitap = kulliyat.kitap(kimlik);
    if (!kitap || kelime.isEmpty())
        return std::nullopt;
    const QList<BolumBilgisi> bolumler = kulliyat.bolumler(*kitap);
    for (int b = 0; b < bolumler.size(); ++b) {
        if (!bolumler[b].sayfaNolari.contains(no))
            continue;
        const Bolum bolum = kulliyat.bolum(*kitap, b);
        for (const Sayfa& s : bolum.sayfalar) {
            if (s.no != no)
                continue;
            for (const Blok& blok : s.bloklar) {
                const int bas = blok.bas(), son = blok.son();
                for (qsizetype i = bolum.metin.indexOf(kelime, bas); i >= 0 && i + kelime.size() <= son;
                     i = bolum.metin.indexOf(kelime, i + 1)) {
                    const std::optional<KelimeDokunusu> d = kelimeDokunusu(bolum, {}, int(i));
                    if (d && d->bas == i && d->kelime == kelime) {
                        if (bolumSirasi)
                            *bolumSirasi = b;
                        return d;
                    }
                }
            }
        }
    }
    return std::nullopt;
}

std::optional<EkranAl::Secenekler> EkranAl::ayristir(const QStringList& argumanlar, QString* hata)
{
    const qsizetype i = argumanlar.indexOf(QStringLiteral("--ekran-al"));
    if (i < 0)
        return std::nullopt;
    const auto kullanim = [&](const QString& neden) {
        if (hata)
            *hata = neden
                    + QStringLiteral("\nKullanım: kelam-okur --ekran-al <dizin> [--ekran <ad>]... [--boyut <G>x<Y>]\nEkranlar: ")
                    + (ekranlar() + ekEkranlar()).join(QStringLiteral(", "));
        return std::nullopt;
    };
    if (i + 1 >= argumanlar.size() || argumanlar[i + 1].startsWith(QStringLiteral("--")))
        return kullanim(QStringLiteral("--ekran-al bir dizin ister."));
    Secenekler s;
    s.dizin = argumanlar[i + 1];
    s.ekranlar = ekranlar();
    QStringList istenen;
    for (qsizetype e = argumanlar.indexOf(QStringLiteral("--ekran")); e >= 0;
         e = argumanlar.indexOf(QStringLiteral("--ekran"), e + 1)) {
        if (e + 1 >= argumanlar.size())
            return kullanim(QStringLiteral("--ekran bir ad ister."));
        const QString ad = argumanlar[e + 1];
        if (!ekranlar().contains(ad) && !ekEkranlar().contains(ad))
            return kullanim(QStringLiteral("Bilinmeyen ekran: %1").arg(ad));
        istenen << ad;
    }
    if (!istenen.isEmpty())
        s.ekranlar = istenen;
    const qsizetype b = argumanlar.indexOf(QStringLiteral("--boyut"));
    if (b >= 0) {
        const QStringList p = argumanlar.value(b + 1).split(u'x');
        bool g = false, y = false;
        const QSize boyut(p.value(0).toInt(&g), p.value(1).toInt(&y));
        if (p.size() != 2 || !g || !y || boyut.width() < 640 || boyut.height() < 480)
            return kullanim(QStringLiteral("--boyut <genişlik>x<yükseklik> ister (en az 640x480)."));
        s.boyut = boyut;
    }
    return s;
}

QString EkranAl::ortamKur(const QStringList& ekranlar)
{
    static QTemporaryDir gecici(QDir::temp().filePath(QStringLiteral("kelam-ekran-al-XXXXXX")));
    const QString veri = gecici.filePath(QStringLiteral("veri"));
    if (std::any_of(ekranlar.cbegin(), ekranlar.cend(), [](const QString& e) { return e.contains(u"kitap-pdf"); }))
        qputenv("KELAM_ONBELLEK_DIZINI", gecici.filePath(QStringLiteral("onbellek")).toUtf8());
    qputenv("KELAM_AYAR_DOSYASI", gecici.filePath(QStringLiteral("ayarlar.ini")).toUtf8());
    qputenv("KELAM_VERI_DIZINI", veri.toUtf8());
    qputenv("KELAM_SUNUCU", KAPALI_SUNUCU.toUtf8());
    qputenv("KELAM_SOZLUK_SUNUCU", KAPALI_SUNUCU.toUtf8());   // ekran görüntüsü canlı sözlüğe gitmez
    // Anytype kurulum kapısı kapalı (motor yok); kurulum ekranları anytype-* ekranlarında doğrudan açılır.
    qputenv("KELAM_ANYTYPE_KAPI", "0");
    return veri;
}

bool EkranAl::fiksturKur(const QString& veriDizini, QString* hata)
{
    const auto basarisiz = [&](const QString& neden) {
        if (hata)
            *hata = neden;
        return false;
    };
    try {
        if (!QDir().mkpath(veriDizini))
            return basarisiz(QStringLiteral("Veri dizini kurulamadı: %1").arg(veriDizini));
        Depo depo(QDir(veriDizini).filePath(QStringLiteral("kelam.sqlite")));
        if (!depo.ac())
            return basarisiz(QStringLiteral("Depo açılamadı"));
        depo.durumYaz(QStringLiteral("cihaz.kurulum"), KURULUM);

        const QDateTime simdi = QDateTime::currentDateTime();
        // Tuvaldeki "dün akşam": dün 20:30 (yerel saat).
        const qint64 dun = QDateTime(simdi.date().addDays(-1), QTime(20, 30)).toMSecsSinceEpoch();
        Hlc hlc(KURULUM, [] { return QDateTime::currentMSecsSinceEpoch(); });
        KitapYazici yazici(depo, hlc);
        const Kulliyat kulliyat(Kaynaklar::herkulKoku());
        const auto konum = [&](const QString& kimlik, int no) {
            const auto k = basiliKonum(kulliyat, kimlik, no);
            if (!k)
                throw std::runtime_error(QStringLiteral("%1 kitabında basılı sayfa %2 yok").arg(kimlik).arg(no)
                                             .toStdString());
            return *k;
        };
        yazici.konumYaz(SOZLER, konum(SOZLER, SOZLER_SAYFASI).first, 0.41, dun);
        yazici.konumYaz(MEKTUBAT, konum(MEKTUBAT, MEKTUBAT_SAYFASI).first, 0.18, dun - 2 * GUN_MS);
        const auto lemalar = konum(LEMALAR, LEMALAR_SAYFASI);
        yazici.konumYaz(LEMALAR, lemalar.first, lemalar.second, dun - 3 * GUN_MS);
        for (int i = 0; i < BITENLER.size(); ++i)
            yazici.konumYaz(BITENLER[i], {}, 1.0, dun - (10 + 10 * i) * GUN_MS);
        // Sözlük: tuvalin altı TDV satırı, Lügat panelinin CENNET'i, s. 417'nin bakılmış kelimeleri, önbellek.
        SozlukFiksturu f{depo, hlc, kulliyat};
        struct TdvSatiri {
            const char16_t *tdv, *kub, *gorunen, *baslik, *tanim;
            int gun, ay, acilis;
            QStringList notlar;
        };
        const TdvSatiri satirlar[] = {
            {u"tefekkur", u"700001", u"tefekkür", u"TEFEKKÜR",
             u"Bir konu üzerinde derinlemesine düşünme, zihni bir şeyin anlamına yöneltme.", 1, 12, 3,
             {QStringLiteral("Düşünmek kalbin ibadetidir.")}},
            {u"ihlas", u"694355", u"ihlâs", u"İHLÂS", u"Bir işi yalnız rıza için, gösterişsiz yapma.", 30, 11, 5, {}},
            {u"hikmet", u"700002", u"hikmet", u"HİKMET", u"Görünenin ardındaki sebep ve gaye.", 29, 11, 1,
             {QStringLiteral("Her şeyde bir gaye ara."), QStringLiteral("Mektubat'taki geçişlere bak.")}},
            {u"sebat", u"700003", u"sebat", u"SEBAT", u"Bir işte kararlılıkla durma.", 28, 11, 0, {}},
            {u"sukut", u"700004", u"sükût", u"SÜKÛT", u"Susma, sessizlik.", 27, 11, 2, {}},
            {u"istigna", u"700005", u"istiğnâ", u"İSTİĞNÂ", u"Kimseye muhtaç olmama hâli.", 26, 11, 0, {}},
        };
        for (const TdvSatiri& t : satirlar) {
            const qint64 zaman = gun(2026, t.ay, t.gun);
            const Sozcuk s = f.sozcuk(QString::fromUtf16(t.tdv), QString::fromUtf16(t.kub),
                                      QString::fromUtf16(t.gorunen), QString::fromUtf16(t.baslik),
                                      QString::fromUtf16(t.tanim), zaman);
            f.acilis(QStringLiteral("tdv"), s.tdvId, t.acilis, zaman);
            for (qsizetype i = 0; i < t.notlar.size(); ++i)
                f.notYaz(s, t.notlar.at(i), zaman - i * 60'000);   // ilk verilen en yeni
            // Tekrar kartının alıntısı (tuvaldeki "…tefekkürün zamanıdır."ın külliyattaki karşılığı).
            if (s.tdvId == QLatin1String("tefekkur"))
                f.bakis(s, SOZLER, 833, QStringLiteral("tefekkürün"), zaman);
        }
        // CENNET: bakış Mektubat'ta (s. 326 "…ebedîsi olan Cennete çağırılıyorsunuz"; s. 328'de "Cennet" geçmez);
        // listeden çıkarılmış: TDV listesi tuvaldeki altı satırda kalır, Lügat paneli sayıları gösterir.
        const QString tanim = QStringLiteral("Ahirette iman edip salih amel işleyenlerin ebedî olarak kalacakları, "
                                             "nimetlerle dolu saadet yurdu.");
        const Sozcuk cennet = f.sozcuk(CENNET_TDV, CENNET_KUB, QStringLiteral("CENNET"), QStringLiteral("CENNET"),
                                       tanim, dun - 2 * GUN_MS);
        f.bakis(cennet, MEKTUBAT, 326, LUGAT_KELIMESI, dun - 2 * GUN_MS);
        f.acilis(QStringLiteral("tdv"), CENNET_TDV, 3, dun - 2 * GUN_MS);
        f.acilis(QStringLiteral("kubbealti"), CENNET_KUB, 1, dun - 2 * GUN_MS);
        f.notYaz(cennet, QStringLiteral("Mektubat'taki “ziyafetgâh-ı ebedî” benzetmesiyle birlikte oku."),
                 dun - 2 * GUN_MS);
        depo.yerelYaz(sozluk_ns::GIZLI, CENNET_TDV, gizliBelgesi(dun - GUN_MS), hlc.damga(dun - GUN_MS));
        // s. 417'nin öteki iki boyası (Task 13 fikstürü): yalnız Kubbealtı'lı, açılmış sözcükler (TDV listesine
        // girmez, boyanır).
        for (const auto& [yazilis, kub] : {std::pair{QStringLiteral("beşini"), QStringLiteral("900101")},
                                          std::pair{QStringLiteral("vaziyete"), QStringLiteral("900102")}}) {
            f.sozcuk({}, kub, yazilis, {}, {}, dun);
            f.acilis(QStringLiteral("kubbealti"), kub, 1, dun);
        }

        // Sözlük önbelleği: Lügat'ın s. 417'deki "Cennete" bakışı ve büyük pencere maddeleri ağsız (sözlük iş
        // parçacığı henüz yok; dosyayı o açacak).
        {
            const std::optional<KelimeDokunusu> d = sayfadakiKelime(kulliyat, SOZLER, SOZLER_SAYFASI, LUGAT_KELIMESI);
            if (!d)
                throw std::runtime_error("Sözler s. 417'de \"Cennete\" yok");
            SozlukOnbellegi onbellek(QDir(veriDizini).filePath(QStringLiteral("sozluk-onbellek.sqlite")));
            if (!onbellek.ac())
                return basarisiz(QStringLiteral("Sözlük önbelleği açılamadı"));
            const qint64 ms = simdi.toMSecsSinceEpoch();
            onbellek.yaz(bakAnahtari(bakIstegi(d->baglam, d->baglamOfseti, d->kelime)),
                         gomulu(QStringLiteral("bak-cennet.json")), ms, false);
            const auto obekIstegi = [&](const QString& obek) {
                const std::optional<BakIstegi> i = sayfadakiObek(kulliyat, SOZLER, SOZLER_SAYFASI, obek);
                if (!i)
                    throw std::runtime_error(QStringLiteral("Sözler s. 417'de \"%1\" yok").arg(obek).toStdString());
                return *i;
            };
            const std::optional<KelimeDokunusu> tamlama = sayfadakiKelime(kulliyat, SOZLER, SOZLER_SAYFASI, TAMLAMA_KELIMESI);
            if (!tamlama)
                throw std::runtime_error("Sözler s. 417'de \"illiyyîne\" yok");
            onbellek.yaz(bakAnahtari(bakIstegi(tamlama->baglam, tamlama->baglamOfseti, tamlama->kelime)), R"({"kelime":"illiyyîne","ifade":"âlâ-yı illiyyîne","tdv":null,"kubbealti":{"id":"900205","baslik":"ÂLÂ-YI İLLİYYÎN","giris":null,"anlamlar":[{"sira":1,"metin":"Göğün en yüksek katı."},{"sira":2,"metin":"mec. Varılabilecek en yüksek derece, en şerefli makam."}],"emin":true},"kelime_maddeleri":[{"soz":"illiyyîne","tdv":{"id":"cennet","baslik":"İLLİYYÎN","ozet":"Uydurma özet: iyilerin amel defterlerinin bulunduğu yüce makam; bu makamın yeri, kimlerin orada olacağı ve adın hangi kökten geldiği üzerine uzunca bir açıklama.","emin":true,"tur":"dogrudan"},"kubbealti":{"id":"900207","baslik":"İLLİYYÎN","giris":null,"anlamlar":[{"sira":1,"metin":"Uydurma anlam: yüksek yerler, yüce makamlar."},{"sira":2,"metin":"Uydurma anlam: göğün yedinci katında olduğu söylenen yer."}],"emin":true}}]})", ms, false);
            const std::optional<KelimeDokunusu> ayrintili = sayfadakiKelime(kulliyat, SOZLER, SOZLER_SAYFASI, AYRINTILI_KELIME);
            if (!ayrintili)
                throw std::runtime_error("Sözler s. 417'de \"kıymet\" yok");
            onbellek.yaz(bakAnahtari(bakIstegi(ayrintili->baglam, ayrintili->baglamOfseti, ayrintili->kelime)), R"({"kelime":"kıymet","ifade":"Fethu’l-Kadîr","tdv":{"id":"fethul-kadir","baslik":"FETHU’l-KADÎR","ozet":"Uydurma özet: bir fıkıh kitabının şerhi; kendi tanımı kısadır, yazısı şerhettiği kitabın maddesindedir.","emin":true,"tur":"dogrudan","yonlendirdigi":{"id":"el-hidaye","baslik":"el-HİDÂYE"}},"kubbealti":null,"kelime_maddeleri":[{"soz":"Kadîr","tdv":null,"kubbealti":{"id":"900208","baslik":"KADÎR","giris":null,"anlamlar":[{"sira":1,"metin":"Uydurma anlam: gücü yeten."},{"sira":2,"metin":"Uydurma anlam: kudret sâhibi."}],"emin":true,"anlam_sira":2,"anlam_yeri":1}}]})", ms, false);
            const QList<BakIstegi> parcalar = parcaIstekleri(obekIstegi(LUGAT_OBEGI));
            onbellek.yaz(bakAnahtari(parcalar.at(0)), R"({"kelime":"binler","tdv":null,"kubbealti":{"id":"900201","baslik":"BİN","giris":null,"anlamlar":[{"sira":1,"metin":"Dokuz yüz doksan dokuzdan sonra gelen sayı; çokluk anlatır: “Binlerce yıldız.”"}],"emin":true}})", ms, false);
            onbellek.yaz(bakAnahtari(parcalar.at(1)), R"({"kelime":"mehâsininden","tdv":null,"kubbealti":{"id":"900202","baslik":"MEHÂSİN","giris":null,"anlamlar":[{"sira":1,"metin":"Güzellikler, iyi ve beğenilen taraflar"}],"emin":true}})", ms, false);
            const QList<BakIstegi> baskaParcalar = parcaIstekleri(obekIstegi(LUGAT_OBEGI_BASKA));
            onbellek.yaz(bakAnahtari(baskaParcalar.at(0)), R"({"kelime":"nur-u","tdv":null,"kubbealti":{"id":"900203","baslik":"NÛR","giris":null,"anlamlar":[{"sira":1,"metin":"Işık, aydınlık, parlaklık"}],"emin":true}})", ms, false);
            onbellek.yaz(bakAnahtari(baskaParcalar.at(1)), R"({"kelime":"iman","tdv":null,"kubbealti":{"id":"900204","baslik":"ÎMAN","giris":null,"anlamlar":[{"sira":1,"metin":"İnanma, tasdik etme"}],"emin":true}})", ms, false);
            for (const auto& [obek, json] : {
                     std::pair{LUGAT_OBEGI, R"({"durum":"yok"})"},
                     std::pair{LUGAT_OBEGI_MADDELI, R"({"durum":"madde","tdv":{"id":"cennet","baslik":"CENNET","ozet":"Müminlerin ölümden sonra ebedî hayatı yaşayacakları nimet yurdu; en yüksek dereceleri de bu adla anılır.","emin":true,"tur":"dogrudan","uyum":"uygun","yonlendiren":"Âlâ-yı İlliyyîn"},"kubbealti":{"id":"900205","baslik":"ÂLÂ-YI İLLİYYÎN","giris":null,"anlamlar":[{"sira":1,"metin":"Göğün en yüksek katı."},{"sira":2,"metin":"mec. Varılabilecek en yüksek derece, en şerefli makam."}],"emin":true,"uyum":"uygun","anlam_sira":2},"kelime_maddeleri":[{"soz":"âlâ","tdv":null,"kubbealti":{"id":"900206","baslik":"ÂLÂ","giris":null,"anlamlar":[{"sira":1,"metin":"Uydurma anlam: çok iyi, pek güzel."},{"sira":2,"metin":"Uydurma anlam: yüksek, yüce."}],"emin":true,"anlam_sira":2,"anlam_yeri":1}},{"soz":"illiyyîne","tdv":null,"kubbealti":{"id":"900207","baslik":"İLLİYYÎN","giris":null,"anlamlar":[{"sira":1,"metin":"Uydurma anlam: yüksek yerler, yüce makamlar."}],"emin":true}}]})"},
                     std::pair{LUGAT_OBEGI_BASKA, R"({"durum":"madde","tdv":null,"kubbealti":{"id":"900206","baslik":"NÛR-I ÎMAN","giris":null,"anlamlar":[{"sira":1,"metin":"Uydurma başka anlam."}],"emin":true,"uyum":"baska"}})"}}) {
                onbellek.yaz(ifadeAnahtari(obekIstegi(obek)), json, ms, false);
            }
            onbellek.yaz(QStringLiteral("tdv|") + CENNET_TDV, gomulu(QStringLiteral("tdv-cennet.json")), ms, false);
            onbellek.yaz(QStringLiteral("kub|") + CENNET_KUB, gomulu(QStringLiteral("kubbealti-cennet.json")), ms,
                         false);
            // Kök, elle arama ve TDV'de soru ekranları.
            const QJsonObject arama = aramaFiksturu(), baklar = arama.value(QLatin1String("bak")).toObject();
            for (const QString& kelime : baklar.keys()) {
                const std::optional<KelimeDokunusu> k = sayfadakiKelime(kulliyat, SOZLER, SOZLER_SAYFASI, kelime);
                if (!k)
                    throw std::runtime_error(QStringLiteral("Sözler s. 417'de \"%1\" yok").arg(kelime).toStdString());
                onbellek.yaz(bakAnahtari(bakIstegi(k->baglam, k->baglamOfseti, k->kelime)),
                             QJsonDocument(baklar.value(kelime).toObject()).toJson(QJsonDocument::Compact), ms, false);
            }
            for (const QString& tur : {QStringLiteral("kok1"), QStringLiteral("kub"), QStringLiteral("tdv")}) {
                const QJsonObject maddeler = arama.value(tur).toObject();
                for (const QString& id : maddeler.keys())
                    onbellek.yaz(tur + u'|' + id, QJsonDocument(maddeler.value(id).toObject()).toJson(QJsonDocument::Compact), ms, false);
            }
            // Tekrar kartının manası (TEFEKKÜR); metin fikstürün kendisinindir.
            onbellek.yaz(QStringLiteral("kub|700001"), R"({"id":"700001","baslik":"TEFEKKÜR","arapca":null,"gramer":"i.","giris":null,"anlamlar":[{"sira":1,"metin":"Bir şeyi enine boyuna, derin derin düşünme, zihni bir konuya verme: “Bahçedeki çınarın altında saatlerce tefekküre dalardı.”"},{"sira":2,"metin":"Yaratılmışlara bakıp yaratanı düşünme: “Yıldızlı gecelerde tefekkür ederdi.”"}],"url":"u"})", ms, false);
        }
        // Notlar (Sözler): tuvalin dört satırı, sonra daha eski yedi işaret (iki not, bir alt çizgi) ve iki yer imi.
        {
            // Tarihler sabit: Notlar ekranı da planSaati()'ni (2026-12-04 14:00) "şimdi" sayar (EkranAl kurucusu).
            IsaretFiksturu n{depo, hlc, kulliyat, SOZLER};
            const QDateTime notSaati = planSaati();
            const qint64 bugun = notSaati.addSecs(-15 * 60).toMSecsSinceEpoch();
            const qint64 notDunu = QDateTime(notSaati.date().addDays(-1), QTime(20, 30)).toMSecsSinceEpoch();
            // s. 312 bütünüyle Yıldızname manzumesi: en dolu bağlam veren nesir cümlesi (bloğu ve komşuları en uzun
            // satırlar).
            n.vurgu(312, QStringLiteral("Sikkemiz bir, turramız bir, Rabbimize musahharız."), bugun);
            n.notYaz(309, QStringLiteral("Herşey çok cihetlerle Sâni-i Zülcelâli tesbih ettiğini anlıyor."),
                     QStringLiteral("Notum: Hafta sonu yeniden oku, ders halkasında sor."), notDunu);
            n.vurgu(301, QStringLiteral("Sabahleyin kalbime bu iki levha hutur etti."), gun(2026, 11, 28), TUR_VURGU, 2);
            const QString bicimli = n.notYaz(296, QStringLiteral("Güzel değil batmakla kaybolan bir mahbup."),
                                             QStringLiteral("Yirminci Mektup ile birlikte okunmalı."), gun(2026, 11, 27));
            // Defter (Anytype Aşama 1 Task 8): biçimli bir not ve kitap sayfasında metni olan bölümler.
            anytype::defter_kaydi::notYaz(depo, bicimli,
                                          {QStringLiteral("**Yirminci Mektup** ile birlikte *okunmalı*."), false, false});
            anytype::defter_kaydi::sayfadakileriYaz(depo, SOZLER, {0, 1, 2, 6});
            struct Eski {
                int sayfa, gun;
                const char16_t* not_;
                bool altCizgi;
            };
            const Eski eskiler[] = {
                {290, 26, nullptr, false}, {285, 24, u"Ders halkasında bu kısmı birlikte okuyalım.", false},
                {276, 22, nullptr, true},  {262, 20, nullptr, false},
                {240, 18, u"Dördüncü Söz'deki temsille karşılaştır.", false}, {214, 16, nullptr, false},
                {195, 14, nullptr, false}, {186, 12, u"Bu temsili ezberle.", false},
                {160, 10, nullptr, false}, {98, 8, nullptr, false},
            };
            int yuva = 0;
            for (const Eski& e : eskiler) {
                const QString cumle = n.ilkCumle(e.sayfa);
                if (e.not_) {
                    const QString a = n.notYaz(e.sayfa, cumle, QString::fromUtf16(e.not_), gun(2026, 11, e.gun));
                    if (e.sayfa == 240)
                        anytype::defter_kaydi::notYaz(depo, a, {QString(), true, false});
                    if (e.sayfa == 186)   // P25: notun altında duran sürümler
                        anytype::defter_kaydi::surumlerYaz(depo, a,
                            {{QStringLiteral("Önceki sürüm · Ofis Mac · 10 Kas 2026 21:40"),
                              QStringLiteral("Bu temsili **ezberle**; Dördüncü Söz'le karşılaştır.\n- Nefis, talimsiz asker\n"
                                             "- Kalp, vazifesini bilen asker")},
                             {QStringLiteral("Okur'daki sürüm · Telefon · 11 Kas 2026 08:15"),
                              QStringLiteral("Bu temsili ezberle.")}});
                } else
                    n.vurgu(e.sayfa, cumle, gun(2026, 11, e.gun), e.altCizgi ? TUR_ALT_CIZGI : TUR_VURGU, ++yuva % 6);
            }
            // Aynı sayfaya telefonda yazılmış devam (P27): Defter'de tek not gibi akar.
            n.notYaz(285, n.ilkCumle(285), QStringLiteral("Halkada soruldu: bu hâl bugün neye karşılık geliyor? "
                                                          "Birinci Söz'deki misalle birlikte anlatılabilir."),
                     gun(2026, 11, 25), TELEFON);
            anytype::defter_kaydi::cihazlariYaz(depo, {{KURULUM, QStringLiteral("Ofis Mac")}, {TELEFON, QStringLiteral("Telefon")}});
            n.yerImi(312, gun(2026, 11, 20));
            n.yerImi(290, gun(2026, 11, 15));
        }

        // Plan (Task 12): üç plan `durum`'a (mühürsüz), okuma kayıtları ve gün özetleri.
        {
            const auto planYaz = [&](const QString& kitap, const QString& baslik, int no,
                                     const QList<std::pair<QDate, int>>& gunler) {
                depo.durumYaz(plan_durum::KITAP_ONEKI + kitap,
                              QString::fromUtf8(QJsonDocument(QJsonObject{
                                                    {QStringLiteral("planId"), QStringLiteral("ekran-al-%1").arg(no)},
                                                    {QStringLiteral("revision"), 1},
                                                    {QStringLiteral("json"), planDosyasi(kulliyat, kitap, baslik, gunler)}})
                                                    .toJson(QJsonDocument::Compact)));
            };
            // Sözler: kitap başından (s. 27) günde 30 s.; 4 Aralık (10. gün) s. 294 → 324, son gün 24 Aralık s. 924.
            planYaz(SOZLER, QStringLiteral("Sözler"), 1, gunluk(QDate(2026, 11, 25), 30, 1, 54, 30));
            // Mektubat: kitap başından (s. 25) günde 10 s.; 4 Aralık (30. gün) s. 325: s. 328'deki okur geçmiş.
            planYaz(MEKTUBAT, QStringLiteral("Mektubat"), 2, gunluk(QDate(2026, 11, 5), 48, 1, 35, 10));
            // Lem'alar: 3 Aralık'tan üç günde bir (haftada 3 gün); ilk hedef s. 39 (okur s. 40'ta), 4 Aralık atamasız.
            planYaz(LEMALAR, QStringLiteral("Lem'alar"), 3, gunluk(QDate(2026, 12, 3), 6, 3, 39, 13));

            OkumaKaydiYazici kayit(depo, hlc, KURULUM);
            for (QDate d(2026, 11, 26); d <= planSaati().date(); d = d.addDays(1)) {
                const qint64 bas = QDateTime(d, QTime(8, 0)).toMSecsSinceEpoch();
                kayit.oturumYaz(SOZLER, bas, bas + 25 * 60'000);
            }
            const std::pair<QDate, double> ozetler[] = {{QDate(2026, 11, 30), 0.71}, {QDate(2026, 12, 1), 0.91},
                                                        {QDate(2026, 12, 2), 0.38}, {QDate(2026, 12, 3), 1.0}};
            for (const auto& [tarih, buyume] : ozetler)
                depo.yerelYaz(QStringLiteral("plan_gunu_ozeti"), tarih.toString(Qt::ISODate),
                              QJsonObject{{QStringLiteral("growth"), buyume},
                                          {QStringLiteral("complete"), buyume >= 1.0},
                                          {QStringLiteral("hasAssignment"), true},
                                          {QStringLiteral("booksJson"), QStringLiteral("[]")}},
                              hlc.damga(QDateTime(tarih, QTime(21, 0)).toMSecsSinceEpoch()));
        }
        // Orman (masaüstü Orman Task 12): uzun-260 geçmişi (189 ağaç, 71 kuru, 260 gün; tuvalin sayıları ve adası)
        // `orman_gunu` olarak, Android'in belgesiyle (tests/veri/ekran-al/orman-uzun-260.json, fikstürden).
        {
            const QJsonObject gunler = QJsonDocument::fromJson(gomulu(QStringLiteral("orman-uzun-260.json"))).object();
            if (gunler.size() != 260)
                throw std::runtime_error("orman-uzun-260.json 260 gün değil");
            const qint64 kayitMs = QDateTime(planSaati().date(), QTime(9, 0)).toMSecsSinceEpoch();
            for (auto it = gunler.constBegin(); it != gunler.constEnd(); ++it)
                depo.yerelYaz(orman_ns::ORMAN_GUNU, it.key(),
                              QJsonObject{{QStringLiteral("completed"), it.value().toBool()},
                                          {QStringLiteral("recordedAt"), kayitMs}},
                              hlc.damga(kayitMs));
        }
        // Kitaplarım: kayıtlar ve bu cihaza inmiş iki paket (özetleri kayıttakiyle aynı: servis "hazir" sayar).
        {
            const QJsonObject kok = QJsonDocument::fromJson(gomulu(QStringLiteral("kitaplarim.json"))).object();
            for (const QJsonValue& v : kok.value(QStringLiteral("kayitlar")).toArray())
                depo.yerelYaz(QStringLiteral("kitaplarim"), v[QStringLiteral("kimlik")].toString(),
                              v[QStringLiteral("doc")].toObject(), hlc.damga(dun));
            const QJsonObject paketler = kok.value(QStringLiteral("paketler")).toObject();
            for (auto p = paketler.constBegin(); p != paketler.constEnd(); ++p) {
                const QJsonObject dosyalar = p.value().toObject();
                for (auto d = dosyalar.constBegin(); d != dosyalar.constEnd(); ++d) {
                    const QString yol = QDir(veriDizini).filePath(QStringLiteral("kitaplarim/") + p.key() + u'/' + d.key());
                    QFile dosya(yol);
                    const QByteArray icerik = QByteArray::fromBase64(d.value().toString().toLatin1());
                    if (!QDir().mkpath(QFileInfo(yol).path()) || !dosya.open(QIODevice::WriteOnly)
                        || dosya.write(icerik) != icerik.size())
                        throw std::runtime_error("Kitaplarım paketi yazılamadı");
                }
            }
            yazici.konumYaz(EKLENEN_KITAP, {}, 0.32, dun - 4 * GUN_MS);
        }
        depo.durumYaz(QStringLiteral("hlc.son"), hlc.son());

        // Sahte bağlı kimlik: sırlar geçici dizinde 0600 dosyada; eşitleme onayı yok (kapalı).
        DosyaSirDeposu sirlar(QDir(veriDizini).filePath(QStringLiteral("sirlar.json")));
        HesapDeposu hesap(depo, &sirlar);
        Kimlik kimlik;
        kimlik.sunucu = QUrl(KAPALI_SUNUCU);
        kimlik.kullaniciKimligi = QStringLiteral("KK-0007");
        kimlik.token = QStringLiteral("ekran-al-sahte-token");
        kimlik.sunucuCihazKimligi = QStringLiteral("c5eca5eca");
        kimlik.hesapAdi = QStringLiteral("KK-0007");
        kimlik.cihazAdi = QStringLiteral("Bu bilgisayar");
        if (!hesap.kaydet(kimlik, simdi.toMSecsSinceEpoch(), OkuyucuAnahtari::uret()))
            return basarisiz(QStringLiteral("Sahte kimlik yazılamadı"));
        return true;
    } catch (const std::exception& e) {
        return basarisiz(QString::fromStdString(e.what()));
    }
}

EkranAl::EkranAl(QQmlApplicationEngine& motor, Secenekler secenekler, QObject* ebeveyn)
    : QObject(ebeveyn), motor_(motor), secenekler_(std::move(secenekler))
{
    // Notlar'ın "bugün / dün / 28 Kasım"ı fikstürle aynı sabit saate göre (duvar saati hangi gün olursa olsun).
    IsaretlerModeli::varsayilanSaatAyarla([ms = planSaati().toMSecsSinceEpoch()] { return ms; });
}

EkranAl::~EkranAl() { IsaretlerModeli::varsayilanSaatAyarla({}); }

void EkranAl::baslat()
{
    pencere_ = qobject_cast<QQuickWindow*>(motor_.rootObjects().value(0));
    if (!pencere_)
        return bitir(4, QStringLiteral("Ana pencere kurulamadı"));
    if (!QDir().mkpath(secenekler_.dizin))
        return bitir(4, QStringLiteral("Çıktı dizini kurulamadı: %1").arg(secenekler_.dizin));
    pencere_->resize(secenekler_.boyut);
    // "Sözlük bağlı" deterministik: sahte sunucu yok, nabız (kapalı kapıya) bunu değiştirmez.
    SozlukVekili::ornek()->baglantiSabitle(SozlukNabzi::Var);
    for (const QString& ekran : secenekler_.ekranlar)
        for (int kip : {0, 1})
            adimlar_.append({ekran, kip});
    saat_ = new QTimer(this);
    saat_->setInterval(YOKLAMA_MS);
    connect(saat_, &QTimer::timeout, this, &EkranAl::denetle);
    sonrakiAdim();
}

void EkranAl::sonrakiAdim()
{
    ++adim_;
    if (adim_ >= adimlar_.size())
        return bitir(0);
    const auto [ekran, kip] = adimlar_[adim_];
    evreler_.clear();
    if (fareBasili_)
        fare(QEvent::MouseButtonRelease, {4, 4});   // önceki ekran süren sürüklemeydi; seçtiği ölçüyü aşağıdaki ayarlar siler
    // Ortak ilk evre: tema ve çift sayfa ayarı; uygulamanın kapısı (sahte kimlik okundu) açık.
    evreler_.append({[this, kip, ekran] {
                         baglantiKur(ekran.endsWith(QLatin1String("-baglanti-yok")) ? BaglantiKipi::Yok
                                     : ekran == QLatin1String("ayarlar-baglanti-var") ? BaglantiKipi::Dosya
                                     : ekran == QLatin1String("ayarlar-sunucu-farkli") ? BaglantiKipi::DosyaFarkli
                                                                                       : BaglantiKipi::Ortam);
                         // Görünüm ayarları her ekranda baştan: önceki ekranın yazısı, teması ya da genişliği kalmaz.
                         KitapVekili::ornek()->sinamaDurumu(std::nullopt);
                         Ayarlar* a = Ayarlar::ornek();
                         a->temaKipiAyarla(kip);
                         a->ciftSayfaAyarla(ekran == QLatin1String("cift-sayfa") || ekran.startsWith(QLatin1String("cift-sayfa-"))
                                            || (ekran.startsWith(QLatin1String("defter")) && ekran.endsWith(QLatin1String("-cift"))));
                         a->okumaTemasiAyarla(ekran.endsWith(QLatin1String("-sepya")) ? 1 : -1);
                         a->kitapYazisiAyarla(ekran.endsWith(QLatin1String("-literata")) ? 0
                                              : ekran.endsWith(QLatin1String("-souven")) ? 1
                                                                                          : 2);
                         a->sayfaGenisligiAyarla(ekran == QLatin1String("okuma-dar")     ? 0
                                                 : ekran == QLatin1String("okuma-genis") ? 2
                                                                                          : 1);
                         a->puntoAyarla(19);
                         a->solmaAyarla(ekran == QLatin1String("solma") || ekran == QLatin1String("ayarlar-solma"));
                         // KELAM_EKRAN_YAZISI=0/1/2: kitap yazısı (Literata / Herkul Souven / Lora) görüntüleri için.
                         bool yaziTamam = false;
                         const int yazi = qEnvironmentVariable("KELAM_EKRAN_YAZISI").toInt(&yaziTamam);
                         if (yaziTamam)
                             Ayarlar::ornek()->kitapYazisiAyarla(yazi);
                         // KELAM_EKRAN_OKUMA_TEMASI=0..7: okuma teması (Ayarlar.okumaTemasi); yoksa uygulamayı izler.
                         bool okumaTamam = false;
                         const int okumaTemasi = qEnvironmentVariable("KELAM_EKRAN_OKUMA_TEMASI").toInt(&okumaTamam);
                         if (okumaTamam)
                             Ayarlar::ornek()->okumaTemasiAyarla(okumaTemasi);
                         // KELAM_EKRAN_PUNTO=15..27: yazı boyu (Aa ile yeniden dizilmeyi görmek için).
                         bool puntoTamam = false;
                         const int punto = qEnvironmentVariable("KELAM_EKRAN_PUNTO").toInt(&puntoTamam);
                         if (puntoTamam)
                             Ayarlar::ornek()->puntoAyarla(punto);
                         // KELAM_EKRAN_GENISLIK: Ayarlar.metinGenisligi (0 Otomatik, -1 Tam, 560..1600 px); yoksa ekranın basamağı.
                         bool genislikTamam = false;
                         const int genislik = qEnvironmentVariable("KELAM_EKRAN_GENISLIK").toInt(&genislikTamam);
                         if (genislikTamam)
                             Ayarlar::ornek()->metinGenisligiAyarla(genislik);
                         // KELAM_EKRAN_DOKU=1: kâğıt dokusu.
                         Ayarlar::ornek()->kagitDokusuAyarla(qEnvironmentVariableIntValue("KELAM_EKRAN_DOKU") == 1);
                         // Anytype göstergesi her ekranda baştan (kapı kapalı: kurulmadı); Anytype ekranları kendi durumunu verir.
                         AnytypeVekili* v = AnytypeVekili::ornek();
                         v->sinamaGostergeHemen(true);
                         v->sinamaAg(false);
                         v->sinamaYazmaKapisi(0);
                         v->sinamaCikisBeklemesi(false, -1);
                         v->sinamaAlan(0, false);
                         v->sinamaBekleyen(0, 0);
                         v->sinamaAktarim(0, 0);
                         v->sinamaKelimeAktarim(0, 0);
                         v->sinamaAktarimBeklemesi(0);
                         // Sahte kimlik güncel kurulumdur: bir kerelik sözlük ve plan bildirimleri ekranı örtmez.
                         Ayarlar::ornek()->sozlukOnaySurumuAyarla(SozlukOnayiMetinleri::SURUM);
                         Ayarlar::ornek()->hesapOnaySurumuAyarla(HesapOnayiMetinleri::SURUM);
                         KayitPaylasimi::ornek()->durumAyarla({}, {}, false);
                     },
                     [this] {
                         const QObject* kapi = pencere_->property("baglanti").value<QObject*>();
                         return VeriVekili::ornek()->hazir() && kapi
                                && kapi->property("kapi").toString() == QLatin1String("uygulama");
                     },
                     QStringLiteral("kapı")});
    // Plan ekranı Sözler'in konumunu değiştirdiyse başka ekrandan önce özgünü geri yazılır.
    if (ekran != QLatin1String("plan") && !asilKonumlar_.isEmpty()) {
        evreler_.append(konumEvresi(asilKonumlar_, QStringLiteral("özgün konumlar")));
        evreler_.last().yap = [this, yap = evreler_.last().yap] {
            yap();
            asilKonumlar_.clear();
        };
    }
    // "lugat-not-bekliyor"un bekleyen kelime notu (KelimeTaslaklari, yerel depoda kalıcı) başka ekrana taşınmaz; sonraki bir
    // ekran kaydetmeye dönünce fikstüre de yazılmaz (Görev 9 düzeltme 2).
    if (ekran != QLatin1String("lugat-not-bekliyor"))
        if (QObject* t = motor_.singletonInstance<QObject*>("KelamOkur", "KelimeTaslaklari"))
            QMetaObject::invokeMethod(t, "temizle");
    // Önceki ekranın bildirimi (4 sn) sonraki ekranın görüntüsüne taşınmaz (ör. "lugat-not-bekliyor"un açıklaması).
    if (QObject* b = motor_.singletonInstance<QObject*>("KelamOkur", "Bildirim"))
        b->setProperty("acik", false);
    // "tekrar-bos"un boş özeti sonraki ekrana kalmaz: gerçeği yeniden istenir.
    if (adim_ > 0 && adimlar_[adim_ - 1].first == QLatin1String("tekrar-bos") && ekran != QLatin1String("tekrar-bos"))
        VeriVekili::ornek()->sozlukOzetiIste();
    // Elle arama ve soru ekranları yerel örnek sunucuyla; öbürlerinde sözlük sunucusu yine kapalı kapıdır (baglantiKur).
    if (ekran.contains(QLatin1String("sozlukte")) || ekran.contains(QLatin1String("tdv-")) || ekran.startsWith(QLatin1String("soru-"))
        || ekran == QLatin1String("kutuphane-soru"))
        evreler_.last().yap = [this, yap = evreler_.last().yap] {
            if (yap)
                yap();
            qputenv("KELAM_SOZLUK_SUNUCU", "http://127.0.0.1:" + QByteArray::number(sozlukSunucusu()->serverPort()));
        };
    else if (sozlukSunucusu_)
        qputenv("KELAM_SOZLUK_SUNUCU", KAPALI_SUNUCU.toUtf8());
    evreler_.append(evreler(ekran));
    evre_ = 0;
    evreyiBaslat();
}

void EkranAl::evreyiBaslat()
{
    evreBasi_ = QDateTime::currentMSecsSinceEpoch();
    hazirSaati_ = 0;
    if (evreler_[evre_].yap)
        evreler_[evre_].yap();
    if (!bitti_)
        saat_->start();
}

void EkranAl::fare(QEvent::Type tur, const QPointF& yer)
{
    if (tur != QEvent::MouseMove)
        fareBasili_ = tur == QEvent::MouseButtonPress;
    QMouseEvent olay(tur, yer, pencere_->mapToGlobal(yer), tur == QEvent::MouseMove ? Qt::NoButton : Qt::LeftButton,
                     fareBasili_ ? Qt::LeftButton : Qt::NoButton, Qt::NoModifier);
    QCoreApplication::sendEvent(pencere_, &olay);
}

void EkranAl::denetle()
{
    const qint64 simdi = QDateTime::currentMSecsSinceEpoch();
    const Evre& e = evreler_[evre_];
    if (e.hata) {
        if (const QString neden = e.hata(); !neden.isEmpty())
            return bitir(4, QStringLiteral("Ekran hazır olmayacak: %1 (%2): %3").arg(adimlar_[adim_].first, e.ad, neden));
    }
    QObject* yigin = pencere_->findChild<QObject*>(QStringLiteral("yigin"));
    const bool hazir = e.hazir() && (!yigin || !yigin->property("busy").toBool())
                       && resimlerYuklendi(pencere_->contentItem());
    if (!hazir) {
        hazirSaati_ = 0;
        if (simdi - evreBasi_ > EVRE_SINIRI_MS)
            bitir(4, QStringLiteral("Ekran hazır olmadı: %1 (%2)").arg(adimlar_[adim_].first, e.ad));
        return;
    }
    if (hazirSaati_ == 0)
        hazirSaati_ = simdi;
    // Ara evreler (ör. okuyucu açıldı → içindekiler) durulma beklemez; son evre bekler.
    const bool son = evre_ == evreler_.size() - 1;
    if (son && simdi - hazirSaati_ < DURULMA_MS)
        return;
    saat_->stop();
    if (!son) {
        ++evre_;
        evreyiBaslat();
        return;
    }
    kaydet();
}

void EkranAl::kaydet()
{
    const QSGRendererInterface* ri = pencere_->rendererInterface();
    const QSGRendererInterface::GraphicsApi api = ri ? ri->graphicsApi() : QSGRendererInterface::Unknown;
    if (api == QSGRendererInterface::Software || api == QSGRendererInterface::Null
        || api == QSGRendererInterface::Unknown)
        return bitir(3, QStringLiteral("RHI yok: Qt Quick yazılım çizicisinde (cam bulanıklığı ve gölgeler "
                                       "çizilmez); xvfb-run ile QT_QPA_PLATFORM=xcb deneyin."));
    const QSize boyut = secenekler_.boyut;
    if (pencere_->size() != boyut)
        return bitir(4, QStringLiteral("Pencere %1×%2 değil: %3×%4")
                            .arg(boyut.width()).arg(boyut.height()).arg(pencere_->width()).arg(pencere_->height()));
    const QImage goruntu = pencere_->grabWindow();
    const QSize beklenen = (QSizeF(boyut) * pencere_->effectiveDevicePixelRatio()).toSize();
    if (goruntu.size() != beklenen)
        return bitir(4, QStringLiteral("Görüntü %1×%2, beklenen %3×%4")
                            .arg(goruntu.width()).arg(goruntu.height()).arg(beklenen.width()).arg(beklenen.height()));
    const auto [ekran, kip] = adimlar_[adim_];
    const QString yol = QDir(secenekler_.dizin)
                            .filePath(QStringLiteral("%1-%2.png").arg(ekran, kip == 0 ? QStringLiteral("acik")
                                                                                      : QStringLiteral("koyu")));
    if (!goruntu.save(yol, "PNG"))
        return bitir(4, QStringLiteral("Yazılamadı: %1").arg(yol));
    yaz(yol);
    if (ekran.startsWith(QLatin1String("metin-"))) {
        const std::optional<MetinHedefi> h = metinHedefi(*ortakKulliyat(), ekran);
        if (h && hedefGorunur(*h))
            yaz(QStringLiteral("hedef %1 %2 %3 %4 gorunur").arg(yol, h->kitap).arg(h->bolum).arg(h->bas));
    }
    if (ekran == QLatin1String("lugat") || ekran == QLatin1String("buyuk-pencere") || ekran == QLatin1String("lugat-vurgu")) {
        if (const auto bulunan = sayfadaBul(LUGAT_KELIMESI)) {
            const QRectF& k = bulunan->second;
            yaz(QStringLiteral("secili %1 %2 %3 %4 %5").arg(yol).arg(k.x()).arg(k.y()).arg(k.width()).arg(k.height()));
        }
    }
    sonrakiAdim();
}

void EkranAl::bitir(int kod, const QString& ileti)
{
    bitti_ = true;
    if (saat_)
        saat_->stop();
    if (!ileti.isEmpty())
        hataYaz(ileti);
    QCoreApplication::exit(kod);
}

QQuickItem* EkranAl::gecerliEkran() const
{
    const QObject* yigin = pencere_->findChild<QObject*>(QStringLiteral("yigin"));
    return yigin ? yigin->property("currentItem").value<QQuickItem*>() : nullptr;
}

QObject* EkranAl::okuyucu() const
{
    QQuickItem* ekran = gecerliEkran();
    return ekran && ekran->objectName() == QLatin1String("okumaEkrani")
               ? ekran->property("okuyucu").value<QObject*>()
               : nullptr;
}

bool EkranAl::resimlerYuklendi(QQuickItem* kok) const
{
    if (!kok || !kok->isVisible())
        return true;
    const QMetaObject* mo = kok->metaObject();
    if (mo->inherits(&QQuickItem::staticMetaObject)) {
        for (const QMetaObject* m = mo; m; m = m->superClass()) {
            const QByteArray ad = m->className();
            if (ad == "QQuickImageBase" || ad == "QQuickLoader") {
                if (kok->property("status").toInt() == 2)   // Image.Loading / Loader.Loading
                    return false;
                break;
            }
        }
    }
    const QList<QQuickItem*> cocuklar = kok->childItems();
    for (QQuickItem* c : cocuklar)
        if (!resimlerYuklendi(c))
            return false;
    return true;
}

QVariant EkranAl::gezgin(const char* islev, const QString& ekran, const QVariantMap& ozellikler)
{
    QObject* g = motor_.singletonInstance<QObject*>("KelamOkur", "Gezgin");
    QVariant sonuc;
    if (g)
        QMetaObject::invokeMethod(g, islev, Q_RETURN_ARG(QVariant, sonuc), Q_ARG(QVariant, ekran),
                                  Q_ARG(QVariant, QVariant(ozellikler)));
    return sonuc;
}

EkranSozlukSunucusu* EkranAl::sozlukSunucusu()
{
    if (!sozlukSunucusu_)
        sozlukSunucusu_ = new EkranSozlukSunucusu(this);
    return sozlukSunucusu_;
}

QObject* EkranAl::lugat() const
{
    QQuickItem* e = gecerliEkran();
    return e && e->objectName() == QLatin1String("okumaEkrani") ? e->property("lugat").value<QObject*>() : nullptr;
}

// Panel "Cennete" için önbellekteki sonucu gösteriyor; "Geçtiği yerler" (fikstürün Mektubat bakışı + aramanın
// kendi s. 417 bakışı; aynı koşuda daha önce bakıldıysa onlar da, en çok 5) ve not dolu, panel açılışı ve kâğıt
// kayması bitti, sözlük "bağlı".
bool EkranAl::lugatHazir() const
{
    QQuickItem* e = gecerliEkran();
    const QObject* l = lugat();
    const qsizetype bakis =
        SozlukVekili::ornek()->ozet().bakislar.value(sozcukAnahtari(CENNET_TDV, CENNET_KUB)).size();
    if (!l || !l->property("acik").toBool() || l->property("durum").toString() != QLatin1String("sonuc")
        || l->property("kelime").toString() != LUGAT_KELIMESI || bakis < 2
        || l->property("yerler").toList().size() != std::min<qsizetype>(bakis, 5)
        || l->property("notMetni").toString().isEmpty() || e->property("kagitKayiyor").toBool())
        return false;
    const QObject* panel = e->findChild<QObject*>(QStringLiteral("lugatPaneli"));
    return panel && panel->property("opacity").toReal() >= 1.0
           && SozlukVekili::ornek()->baglanti() == SozlukNabzi::Var;
}

bool EkranAl::lugatKartiHazir() const
{
    QQuickItem* e = gecerliEkran();
    const QObject* l = lugat();
    if (!l || !l->property("acik").toBool() || l->property("kelime").toString() != BAGLANTISIZ_KELIME
        || l->property("durum").toString() != QLatin1String("ulasilamadi") || e->property("kagitKayiyor").toBool())
        return false;
    const QObject* panel = e->findChild<QObject*>(QStringLiteral("lugatPaneli"));
    const QQuickItem* kart = panel ? panel->findChild<QQuickItem*>(QStringLiteral("baglantiKarti")) : nullptr;
    return panel && panel->property("opacity").toReal() >= 1.0 && kart && kart->isVisible();
}

void EkranAl::baglantiKur(BaglantiKipi kip)
{
    if (kip == baglantiKipi_)
        return;
    baglantiKipi_ = kip;
    const bool dosyali = kip == BaglantiKipi::Dosya || kip == BaglantiKipi::DosyaFarkli;
    if (kip == BaglantiKipi::Yok) {
        qunsetenv("KELAM_SUNUCU");
        qunsetenv("KELAM_SOZLUK_SUNUCU");
    } else {
        // Dosyalı kiplerde kayıt sunucusu dosyadan (durum satırı "(ortam değişkeni)" demesin); sözlük yine kapalı kapı.
        if (dosyali)
            qunsetenv("KELAM_SUNUCU");
        else
            qputenv("KELAM_SUNUCU", KAPALI_SUNUCU.toUtf8());
        qputenv("KELAM_SOZLUK_SUNUCU", KAPALI_SUNUCU.toUtf8());
    }
    {
        const std::unique_ptr<QSettings> ayarlar = ayarDosyasi();
        if (dosyali) {
            // Dosya: fikstür hesabının sunucusu (kapalı yerel kapı; ipucu yok). DosyaFarkli: belgeleme adresi
            // (100.64.0.1; hesabınkinden farklı → "Hesabın başka bir sunucuya bağlı" ipucu). Eşitleme hesabın
            // sunucusuna (kapalı kapı) gider; ağa çıkılmaz. Anahtar bu koşuda üretilir.
            const QUrl kayit = kip == BaglantiKipi::Dosya ? QUrl(KAPALI_SUNUCU)
                                                          : QUrl(QStringLiteral("http://100.64.0.1:8787/"));
            baglantiDosyasi::kaydet(*ayarlar, {kayit, QUrl(QStringLiteral("http://100.64.0.1:8790")),
                                               OkuyucuAnahtari::acikBase64(OkuyucuAnahtari::uret().acikNokta)});
        } else {
            ayarlar->remove(QStringLiteral("baglanti"));
        }
    }
    VeriVekili::ornek()->baglantiYenile();
}

bool EkranAl::buyukPencereHazir() const
{
    QQuickItem* e = gecerliEkran();
    const QObject* bp = e && e->objectName() == QLatin1String("okumaEkrani")
                            ? e->property("buyukPencere").value<QObject*>()
                            : nullptr;
    const QObject* madde = bp ? bp->property("madde").value<QObject*>() : nullptr;
    return lugatHazir() && madde && bp->property("opened").toBool() && bp->property("opacity").toReal() >= 1.0
           && madde->property("durum").toString() == QLatin1String("hazir")
           && madde->property("maddeId").toString() == CENNET_TDV;
}

// Okuma ekranının tek sayfasında kelimeyi kelimeAt'la (tıklamanın yolu) arar: dokunuş ve pencere koordinatında kutu.
// Yalnız pencerede görünen noktalar.
std::optional<std::pair<QVariantMap, QRectF>> EkranAl::sayfadaBul(const QString& kelime) const
{
    QQuickItem* e = gecerliEkran();
    QQuickItem* sayfa = e && e->objectName() == QLatin1String("okumaEkrani")
                            ? e->findChild<QQuickItem*>(QStringLiteral("tekSayfa"))
                            : nullptr;
    if (!sayfa)
        return std::nullopt;
    const QRectF pencere(QPointF(0, 0), QSizeF(pencere_->size()));
    for (qreal y = 4; y < sayfa->height(); y += 8) {
        for (qreal x = 4; x < sayfa->width(); x += 8) {
            if (!pencere.contains(sayfa->mapToScene(QPointF(x, y))))
                continue;
            QVariantMap d;
            QMetaObject::invokeMethod(sayfa, "kelimeAt", Q_RETURN_ARG(QVariantMap, d), Q_ARG(QPointF, QPointF(x, y)));
            if (d.value(QStringLiteral("kelime")).toString() == kelime)
                return std::pair{d, sayfa->mapRectToScene(d.value(QStringLiteral("sinir")).toRectF())};
        }
    }
    return std::nullopt;
}

bool EkranAl::hedefGorunur(const MetinHedefi& h) const
{
    const auto* o = qobject_cast<const OkuyucuDenetleyici*>(okuyucu());
    if (!o || !o->property("hazir").toBool() || o->bolum() != h.bolum)
        return false;
    for (int i = o->sira(); i <= o->sira() + (o->ciftSayfa() ? 1 : 0); ++i) {
        const EkranSayfasi* s = o->sayfa(i);
        // Hedefin başı yaprakta (blok başındaki görünmez karakter yaprağın ofsetlerinde olmayabilir: kesişim yeter).
        const int bas = std::max(h.bas, s ? s->hamBas : 0);
        if (!s || bas >= std::min(h.son, s->hamSon))
            continue;
        if (o->ciftSayfa())
            return true;
        // Tek sayfa kaydırılır: hedefin satırı görünümün içinde, kenarların solan bandının (solmaPayi) dışında ve altında
        // en az iki satırlık payla (blok kenarda yarım görünmesin).
        const qreal y = s->hamUstu(bas);
        const qreal pay = o->property("solmaPayi").toReal();
        const qreal alt = o->kaydirma() + o->gorunumYuksekligi();
        const bool sonda = o->property("icerikYuksekligi").toReal() <= alt + 1;   // altta solma yok
        const qreal ust = o->kaydirma() > 0 ? o->kaydirma() + pay : 0;
        return y >= ust - 0.5 && y + (sonda ? 40 : pay + 80) <= alt;
    }
    return false;
}

// Kitap konumlarını VeriVekili'yle yazar (iyimser önbellek hemen günceller); önbellek hepsini gösterince hazır.
EkranAl::Evre EkranAl::konumEvresi(const QHash<QString, std::pair<QString, double>>& konumlar, const QString& ad)
{
    return Evre{[konumlar] {
                    for (const auto& [kitap, konum] : konumlar.asKeyValueRange())
                        VeriVekili::ornek()->konumYaz(kitap, konum.first, konum.second);
                },
                [konumlar] {
                    const QHash<QString, KitapDurumu> durumlar = VeriVekili::ornek()->kitapDurumlari();
                    for (const auto& [kitap, konum] : konumlar.asKeyValueRange())
                        if (durumlar.value(kitap).konumJson != konum.first)
                            return false;
                    return true;
                },
                ad};
}

QList<EkranAl::Evre> EkranAl::evreler(const QString& ekran)
{
    const auto ekranAdi = [this](const char* ad) {
        return [this, ad] {
            const QQuickItem* e = gecerliEkran();
            return e && e->objectName() == QLatin1String(ad);
        };
    };
    const Evre kutuphane{[this] { gezgin("kok", QStringLiteral("Kutuphane")); }, ekranAdi("kutuphaneEkrani"),
                         QStringLiteral("kütüphane")};
    const auto okuma = [this](const QString& kitap, std::function<bool(QObject*)> konumda) {
        return Evre{[this, kitap] { gezgin("ac", QStringLiteral("Okuma"), {{QStringLiteral("kitap"), kitap}}); },
                    [this, konumda] {
                        QObject* o = okuyucu();
                        return o && o->property("hazir").toBool() && konumda(o);
                    },
                    QStringLiteral("okuyucu")};
    };

    if (ekran == QLatin1String("kutuphane")) {
        Evre e = kutuphane;
        e.hazir = [this, adOk = ekranAdi("kutuphaneEkrani")] {
            if (!adOk())
                return false;
            const auto* model = gecerliEkran()->findChild<KutuphaneModeli*>();
            if (!model)
                return false;
            const QVariantMap devam = model->devam();
            return model->yuklendi() && devam.value(QStringLiteral("kimlik")) == SOZLER
                   && devam.value(QStringLiteral("satir2")).toString().contains(QStringLiteral("Sayfa %1 ").arg(SOZLER_SAYFASI));
        };
        return {e};
    }
    // Kitaplarım rafı: kartların hepsi son hâlinde (paket denetlendi, kapalı sunucudan indirme denemesi bitti), liste sonda.
    Evre kitaplarimSonu = kutuphane;
    kitaplarimSonu.hazir = [this, adOk = ekranAdi("kutuphaneEkrani")] {
            if (!adOk())
                return false;
            const auto* model = gecerliEkran()->findChild<KutuphaneModeli*>();
            if (!model || !model->yuklendi())
                return false;
            int hazir = 0, indirilecek = 0;
            for (int i = 0; i < model->rowCount(); ++i) {
                const QModelIndex s = model->index(i);
                if (!model->data(s, KutuphaneModeli::EklenenRol).toBool())
                    continue;
                hazir += model->data(s, KutuphaneModeli::AcilabilirRol).toBool();
                indirilecek += model->data(s, KutuphaneModeli::HazirlikRol).toString() == KitapMetinleri::INDIRILECEK;
            }
            // Beklenen sayılar fikstürden: paketi gömülü "hazir" kayıt açılabilir, paketsiz olan "İndirilecek" (sabit
            // sayı fikstüre kitap eklenince bütün raf ekranlarını "hazır olmadı"ya düşürüyordu).
            static const std::pair<int, int> beklenen = [] {
                const QJsonObject kok = QJsonDocument::fromJson(gomulu(QStringLiteral("kitaplarim.json"))).object();
                const QJsonObject paketler = kok.value(QStringLiteral("paketler")).toObject();
                int h = 0, i = 0;
                for (const QJsonValue& v : kok.value(QStringLiteral("kayitlar")).toArray())
                    if (v[QStringLiteral("doc")][QStringLiteral("durum")].toString() == QLatin1String("hazir"))
                        ++(paketler.contains(v[QStringLiteral("kimlik")].toString()) ? h : i);
                return std::pair{h, i};
            }();
            if (hazir != beklenen.first || indirilecek != beklenen.second)
                return false;
            auto* liste = gecerliEkran()->findChild<QQuickItem*>(QStringLiteral("kitapListesi"));
            return liste && QMetaObject::invokeMethod(liste, "positionViewAtEnd");
        };
    // Ekranın bir penceresi (özellik adı) açık ve görünür (açılış canlandırması bitti).
    const auto acik = [this](const char* ozellik) {
        const QQuickItem* k = gecerliEkran();
        const auto* p = k ? k->property(ozellik).value<QObject*>() : nullptr;
        return p && p->property("opened").toBool() && p->property("opacity").toReal() >= 1.0;
    };
    // Kütüphane modelindeki bir kitabın kart haritası (menünün ve pencerelerin aldığı).
    const auto kartHaritasi = [this](const QString& kimlik) {
        QVariantMap m;
        const auto* model = gecerliEkran()->findChild<KutuphaneModeli*>();
        for (int i = 0; model && i < model->rowCount(); ++i) {
            const QModelIndex s = model->index(i);
            if (model->data(s, KutuphaneModeli::KimlikRol).toString() != kimlik)
                continue;
            const QHash<int, QByteArray> adlar = model->roleNames();
            for (auto it = adlar.cbegin(); it != adlar.cend(); ++it)
                m.insert(QString::fromLatin1(it.value()), model->data(s, it.key()));
        }
        return m;
    };

    // Grupla paylaşma (Aşama 4): Kütüphane'nin sonu (Kitaplarım + Gruptan); vekil sabit durumda (grupDurumu). Kitaplarım'da
    // "İstasyon Hatıraları" fikstürde paylaşılıyor (rozet). Paylaşma penceresi Bahçe Defteri için (ad yazılmış; "-hata"
    // sürümünde ağ hatası pencerede), bırakma sorusu İstasyon Hatıraları için.
    if (ekran == QLatin1String("gruptan") || ekran == QLatin1String("kitap-paylas")
        || ekran == QLatin1String("kitap-paylas-hata") || ekran == QLatin1String("kitap-birakma-onayi")) {
        Evre grup{[] { KitapVekili::ornek()->sinamaDurumu(grupDurumu()); },
                  [this] {
                      const auto* model = gecerliEkran()->findChild<KutuphaneModeli*>();
                      auto* liste = gecerliEkran()->findChild<QQuickItem*>(QStringLiteral("kitapListesi"));
                      if (!model || !liste || model->kitapSatiri(QString::fromLatin1(GRUP_KITAPLARI[0].kimlik)) < 0)
                          return false;
                      // Sona kaydırılır (satır boyları her yoklamada kesinleşir). Sonda Kitaplarım başlığı liste kenarında
                      // yarı kesik kalabiliyor (1440×900): başlığın satırı bütünüyle görünür kılınır, son satırın
                      // düğmeleri dipteki boşlukla yine görünürse. Görünmezse (dar pencere) sonda kalınır: üstte
                      // kapaklar kesilir, başlık görünmez.
                      QMetaObject::invokeMethod(liste, "positionViewAtEnd");
                      QQuickItem* kart = gorselOge(liste, QStringLiteral("grupKarti_")
                                                              + QString::fromLatin1(GRUP_KITAPLARI[0].kimlik));
                      QQuickItem* sonDugme = kart ? gorselOge(kart, QStringLiteral("kitapligimaEkleDugmesi")) : nullptr;
                      if (!sonDugme)
                          return false;
                      const QAbstractItemModel* satirlar = model->satirlar();
                      const int etiket = int(satirlar->roleNames().key("etiket"));
                      for (int i = 0; i < satirlar->rowCount(); ++i) {
                          if (satirlar->data(satirlar->index(i, 0), etiket).toString() != QStringLiteral("KİTAPLARIM"))
                              continue;
                          QMetaObject::invokeMethod(liste, "positionViewAtIndex", Q_ARG(int, i), Q_ARG(int, 4));   // Contain
                          if (sonDugme->mapToItem(liste, QPointF(0, sonDugme->height())).y() > liste->height())
                              QMetaObject::invokeMethod(liste, "positionViewAtEnd");
                      }
                      return true;
                  },
                  QStringLiteral("Gruptan rafı")};
        if (ekran == QLatin1String("gruptan"))
            return {kitaplarimSonu, grup};
        if (ekran == QLatin1String("kitap-birakma-onayi"))
            return {kitaplarimSonu, grup,
                    Evre{[this, kartHaritasi] {
                             auto* p = gecerliEkran()->property("birakPenceresi").value<QObject*>();
                             QMetaObject::invokeMethod(p, "ac", Q_ARG(QVariant, QVariant(kartHaritasi(PAYLASILAN_KITAP))));
                         },
                         [acik] { return acik("birakPenceresi"); }, QStringLiteral("bırakma sorusu")}};
        const bool hatali = ekran == QLatin1String("kitap-paylas-hata");
        return {kitaplarimSonu, grup,
                Evre{[this, kartHaritasi, hatali] {
                         auto* p = gecerliEkran()->property("paylasPenceresi").value<QObject*>();
                         QMetaObject::invokeMethod(p, "ac", Q_ARG(QVariant, QVariant(kartHaritasi(EKLENEN_KITAP))));
                         auto* icerik = p->property("contentItem").value<QQuickItem*>();
                         if (QQuickItem* girdi = gorselOge(icerik, QStringLiteral("paylasAdGirdisi")))
                             girdi->setProperty("text", QStringLiteral("Ayşe K."));
                         if (hatali)
                             p->setProperty("hata", KitapMetinleri::SUNUCUYA_ULASILAMADI);
                     },
                     [acik] { return acik("paylasPenceresi"); }, QStringLiteral("paylaşma penceresi")}};
    }

    // PDF kartları (Görev 13): Kitaplarım rafının sonu, sekiz PDF durumu sabit vekil durumuyla eklenmiş; "-menu-pdf"
    // çeviri süren PDF'in menüsü (yalnız "Aslını indir…" ve "Kitabı sil"). Başlık düzenleme penceresi Bahçe Defteri
    // için ("-hata": ağ hatası pencerede, yazılan durur).
    if (ekran == QLatin1String("kitap-pdf-kartlari") || ekran == QLatin1String("kitap-menu-pdf")
        || ekran == QLatin1String("kitap-bilgi-duzenle") || ekran == QLatin1String("kitap-bilgi-duzenle-hata")) {
        Evre pdf{[] {
                     KitapVekili::SinamaDurumu d;
                     d.eklenebilir = true;
                     d.ogeler = pdfKartlari();
                     KitapVekili::ornek()->sinamaDurumu(d);
                 },
                 [this] {
                     const auto* model = gecerliEkran()->findChild<KutuphaneModeli*>();
                     auto* liste = gecerliEkran()->findChild<QQuickItem*>(QStringLiteral("kitapListesi"));
                     if (!model || !liste || model->kitapSatiri(PDF_DONUSEN) < 0)
                         return false;
                     QMetaObject::invokeMethod(liste, "positionViewAtEnd");
                     return gorselOge(liste, QStringLiteral("kart_") + PDF_DONUSEN) != nullptr;
                 },
                 QStringLiteral("PDF kartları")};
        if (ekran == QLatin1String("kitap-pdf-kartlari"))
            return {kitaplarimSonu, pdf};
        if (ekran == QLatin1String("kitap-menu-pdf"))
            return {kitaplarimSonu, pdf,
                    Evre{[this] {
                             auto* liste = gecerliEkran()->findChild<QQuickItem*>(QStringLiteral("kitapListesi"));
                             QMetaObject::invokeMethod(liste, "positionViewAtEnd");
                             auto* kart = gorselOge(liste, QStringLiteral("kart_") + PDF_DONUSEN);
                             if (auto* dugme = kart ? gorselOge(kart, QStringLiteral("kartMenusuDugmesi")) : nullptr)
                                 QMetaObject::invokeMethod(dugme, "clicked");
                         },
                         [acik] { return acik("kitapMenusu"); }, QStringLiteral("PDF kart menüsü")}};
        const bool hatali = ekran == QLatin1String("kitap-bilgi-duzenle-hata");
        return {kitaplarimSonu, pdf,
                Evre{[this, kartHaritasi, hatali] {
                         auto* p = gecerliEkran()->property("bilgiPenceresi").value<QObject*>();
                         QMetaObject::invokeMethod(p, "ac", Q_ARG(QVariant, QVariant(kartHaritasi(EKLENEN_KITAP))));
                         auto* icerik = p->property("contentItem").value<QQuickItem*>();
                         if (QQuickItem* girdi = gorselOge(icerik, QStringLiteral("bilgiBaslikGirdisi")))
                             girdi->setProperty("text", QStringLiteral("Bahçe Defteri — Bahar"));
                         if (hatali)
                             p->setProperty("hata", KitapMetinleri::SUNUCUYA_ULASILAMADI);
                     },
                     [acik] { return acik("bilgiPenceresi"); }, QStringLiteral("başlık düzenleme penceresi")}};
    }

    if (ekran == QLatin1String("kitaplarim") || ekran == QLatin1String("kitap-menu")
        || ekran == QLatin1String("kitap-silme") || ekran == QLatin1String("kitap-uzerine-yazma")
        || ekran == QLatin1String("kitap-menu-paylasilan") || ekran == QLatin1String("kitap-silme-paylasilan")) {
        const Evre e = kitaplarimSonu;
        if (ekran == QLatin1String("kitaplarim"))
            return {e};
        // Kart menüsü kapaktaki düğmesinden açılır; silme sorusu menüden. Kütüphaneye dönüş ekranı ve pencereleri kapatır.
        // "-paylasilan": grupla paylaşılan İstasyon Hatıraları (menüde "Paylaşmayı bırak", silmede ek uyarı).
        const QString menuKitabi = ekran.endsWith(QLatin1String("-paylasilan")) ? PAYLASILAN_KITAP : EKLENEN_KITAP;
        Evre menu{[this, menuKitabi] {
                      auto* liste = gecerliEkran()->findChild<QQuickItem*>(QStringLiteral("kitapListesi"));
                      QMetaObject::invokeMethod(liste, "positionViewAtEnd");   // satır boyları artık kesin
                      auto* kart = gorselOge(liste, QStringLiteral("kart_") + menuKitabi);
                      auto* dugme = gorselOge(kart, QStringLiteral("kartMenusuDugmesi"));
                      if (dugme)
                          QMetaObject::invokeMethod(dugme, "clicked");
                  },
                  [acik] { return acik("kitapMenusu"); }, QStringLiteral("kart menüsü")};
        if (ekran == QLatin1String("kitap-menu") || ekran == QLatin1String("kitap-menu-paylasilan"))
            return {e, menu};
        if (ekran == QLatin1String("kitap-uzerine-yazma"))
            return {e, menu,
                    Evre{[this] {
                             auto* k = gecerliEkran();
                             auto* p = k->property("uzerineYazPenceresi").value<QObject*>();
                             p->setProperty("dosyaAdi", QStringLiteral("Bahçe Defteri.epub"));
                             QMetaObject::invokeMethod(p, "open");
                             QMetaObject::invokeMethod(k->property("kitapMenusu").value<QObject*>(), "close");
                         },
                         [acik] { return acik("uzerineYazPenceresi"); }, QStringLiteral("üzerine yazma sorusu")}};
        return {e, menu,
                Evre{[this] {
                         KitapVekili::ornek()->sinamaDurumu(KitapVekili::SinamaDurumu{true, {}, {}, {}, {}, {}});   // eşitleme açık
                         auto* m = gecerliEkran()->property("kitapMenusu").value<QObject*>();
                         QMetaObject::invokeMethod(m, "silIstendi", Q_ARG(QVariant, m->property("kitap")));
                         QMetaObject::invokeMethod(m, "close");
                     },
                     [acik] { return acik("kitapSilPenceresi"); }, QStringLiteral("silme sorusu")}};
    }
    // Ekleme onayı, ekleme şeridi ve dosya bırakma: kütüphanenin başında, sabit vekil durumuyla (sunucu yok).
    if (ekran == QLatin1String("kitap-onay"))
        return {kutuphane, Evre{[] { emit KitapVekili::ornek()->onaySoruldu(); },
                                [this] {
                                    const QQuickItem* e = gecerliEkran();
                                    const auto* p = e ? e->property("kitapOnayPenceresi").value<QObject*>() : nullptr;
                                    return p && p->property("opened").toBool() && p->property("opacity").toReal() >= 1.0;
                                },
                                QStringLiteral("kitap onayı")}};
    // Bağlantıdan ekle paneli (Görev 7): ağsız vekil (baglantiVekiliKur). Hazır (bir resim alınamadı), düzenleme anı,
    // çıkarılmış şerit, alınamayan resim, "Sayfa indiriliyor…" ve hata; "-sepya" okuma teması Sepya.
    if (ekran.startsWith(QLatin1String("baglanti-paneli"))) {
        const bool hata = ekran == QLatin1String("baglanti-paneli-hata");
        const bool yukleniyor = ekran == QLatin1String("baglanti-paneli-yukleniyor");
        const QString adres = hata         ? QStringLiteral("https://ornek.test/bos")
                              : yukleniyor ? QStringLiteral("https://ornek.test/yavas")
                                           : QStringLiteral("https://ornek.test/kuslar");
        const auto panel = [this]() -> QObject* {
            const QQuickItem* e = gecerliEkran();
            return e ? e->property("baglantiPaneli").value<QObject*>() : nullptr;
        };
        const auto parca = [panel](int i) -> QQuickItem* {
            QObject* p = panel();
            auto* liste = p ? p->findChild<QQuickItem*>(QStringLiteral("parcaListesi")) : nullptr;
            QQuickItem* o = nullptr;
            if (liste)
                QMetaObject::invokeMethod(liste, "itemAtIndex", Q_RETURN_ARG(QQuickItem*, o), Q_ARG(int, i));
            return o;
        };
        QList<Evre> l{kutuphane,
                      Evre{[this, adres] {
                               KitapVekili::ornek()->sinamaDurumu(KitapVekili::SinamaDurumu{true, {}, {}, {}, {}, {}});
                               BaglantiVekili::ornek()->vazgec();
                               QMetaObject::invokeMethod(gecerliEkran(), "baglantiAc", Q_ARG(QVariant, adres));
                           },
                           [panel, hata, yukleniyor] {
                               const QObject* p = panel();
                               if (!p || !p->property("opened").toBool() || p->property("opacity").toReal() < 1.0)
                                   return false;
                               const QString d = BaglantiVekili::ornek()->property("durum").toString();
                               if (hata)
                                   return d == QLatin1String("hata");
                               if (yukleniyor)
                                   return d == QLatin1String("indiriliyor");
                               return d == QLatin1String("hazir")
                                      && BaglantiVekili::ornek()->property("asamaMetni").toString().isEmpty();
                           },
                           QStringLiteral("bağlantı paneli")}};
        if (ekran == QLatin1String("baglanti-paneli-duzenleme")) {
            l << Evre{[parca] {
                          if (QQuickItem* o = parca(2))
                              QMetaObject::invokeMethod(o, "duzenlemeyiAc");
                      },
                      [parca] {
                          QQuickItem* o = parca(2);
                          auto* k = o ? o->findChild<QQuickItem*>(QStringLiteral("duzenlemeKutusu")) : nullptr;
                          return k && k->isVisible() && k->hasActiveFocus();
                      },
                      QStringLiteral("düzenleyici")};
            l << Evre{[parca] {
                          auto* k = parca(2)->findChild<QQuickItem*>(QStringLiteral("duzenlemeKutusu"));
                          const QString md = k->property("text").toString();
                          k->setProperty("text", md + QStringLiteral(" Göç yolları her yıl biraz değişir."));
                          k->setProperty("cursorPosition", k->property("length"));
                      },
                      [] { return true; }, QStringLiteral("düzeltme")};
        } else if (ekran == QLatin1String("baglanti-paneli-resim")) {   // alınamayan resmin rozeti ortada
            l << Evre{[panel] {
                          auto* liste = panel()->findChild<QQuickItem*>(QStringLiteral("parcaListesi"));
                          QMetaObject::invokeMethod(liste, "positionViewAtIndex", Q_ARG(int, 7), Q_ARG(int, 1));
                      },
                      [parca] { return parca(7) != nullptr; }, QStringLiteral("alınamayan resim")};
        } else if (ekran == QLatin1String("baglanti-paneli-guncellendi")) {   // B33: Ekle'nin yeniden çizimi gösterilir
            l << Evre{[parca] {
                          const QString md = parca(2)->property("md").toString();
                          BaglantiVekili::ornek()->parcaDuzenle(2, md + QStringLiteral(" Göç yolları her yıl biraz değişir."));
                      },
                      [parca] {
                          const QQuickItem* o = parca(2);
                          return o && o->property("durum").toString() == QLatin1String("guncellenemedi");
                      },
                      QStringLiteral("güncellenemedi")};
            l << Evre{[] { BaglantiVekili::ornek()->ekle(); },
                      [parca] {
                          const QQuickItem* o = parca(2);
                          return BaglantiVekili::ornek()->property("hataMetni").toString()
                                     == KitapMetinleri::ONIZLEME_GUNCELLENDI
                                 && o && o->property("guncellendi").toBool();
                      },
                      QStringLiteral("güncellendi")};
        } else if (ekran == QLatin1String("baglanti-paneli-cikarildi")) {
            l << Evre{[panel] { QMetaObject::invokeMethod(panel(), "cikar", Q_ARG(QVariant, 0)); },
                      [parca] {
                          const QQuickItem* o = parca(0);
                          return o && o->property("durum").toString() == QLatin1String("cikarildi")
                                 && !o->property("daralmaAcik").toBool();
                      },
                      QStringLiteral("çıkarılmış şerit")};
        }
        return l;
    }
    // Markdown M11: Kitap ekle penceresi (Dosya seç… + yapay zekâ yönergesi); ikincisinde Kopyala'ya basılmış an (pano
    // yazılmaz: düğme hâli ve bildirim doğrudan verilir).
    if (ekran == QLatin1String("kitap-ekle") || ekran == QLatin1String("kitap-ekle-kopyalandi")) {
        const auto acik = [this] {
            const QQuickItem* e = gecerliEkran();
            const auto* p = e ? e->property("kitapEklePenceresi").value<QObject*>() : nullptr;
            return p && p->property("opened").toBool() && p->property("opacity").toReal() >= 1.0;
        };
        QList<Evre> l{kutuphane, Evre{[this] {
                                          KitapVekili::ornek()->sinamaDurumu(KitapVekili::SinamaDurumu{true, {}, {}, {}, {}, {}});
                                          QMetaObject::invokeMethod(gecerliEkran(), "kitapSec");
                                      },
                                      acik, QStringLiteral("kitap ekle penceresi")}};
        if (ekran == QLatin1String("kitap-ekle-kopyalandi"))
            l << Evre{[this] {
                          gecerliEkran()->property("kitapEklePenceresi").value<QObject*>()->setProperty("kopyalandi", true);
                          emit KitapVekili::ornek()->bildirim(KitapMetinleri::YONERGE_KOPYALANDI);
                      },
                      [this, acik] {
                          const QObject* b = motor_.singletonInstance<QObject*>("KelamOkur", "Bildirim");
                          return acik() && b && b->property("acik").toBool() && b->property("opacity").toReal() >= 1.0;
                      },
                      QStringLiteral("kopyalandı anı")};
        return l;
    }
    if (ekran == QLatin1String("kitap-ekleme") || ekran == QLatin1String("kitap-indirme"))
        return {kutuphane, Evre{[indirme = ekran == QLatin1String("kitap-indirme")] {
                                    QVariantMap ekleme{{QStringLiteral("ad"), QStringLiteral("Bahçe Defteri.epub")},
                                                       {QStringLiteral("oran"), 0.42}};
                                    if (indirme)
                                        ekleme.insert(QStringLiteral("tur"), QStringLiteral("indirme"));
                                    KitapVekili::ornek()->sinamaDurumu(KitapVekili::SinamaDurumu{true, ekleme, {}, {}, {}, {}});
                                },
                                [this] {
                                    const auto* s = gecerliEkran()->findChild<QQuickItem*>(QStringLiteral("kitapEklemeSeridi"));
                                    return s && s->opacity() >= 1.0 && s->height() >= s->property("acikYukseklik").toReal();
                                },
                                QStringLiteral("ekleme şeridi")}};
    // A1 kapanışı: boş raf ipucu (M12; fikstürde Kitaplarım dolu olduğundan ipucu sabit vekil durumuyla açılır) ve
    // "Kitaplarım'a eklendi" iletisi (M13).
    if (ekran == QLatin1String("kitap-bos-raf"))
        return {kutuphane, Evre{[] {
                                    KitapVekili::SinamaDurumu d;
                                    d.eklenebilir = true;
                                    d.rafIpucu = true;
                                    KitapVekili::ornek()->sinamaDurumu(d);
                                },
                                [this] {
                                    const auto* i = gecerliEkran()->findChild<QQuickItem*>(QStringLiteral("kitaplarimIpucu"));
                                    return i && i->opacity() >= 1.0 && i->height() >= i->property("acikYukseklik").toReal();
                                },
                                QStringLiteral("boş raf ipucu")}};
    if (ekran == QLatin1String("kitap-eklendi"))
        return {kutuphane, Evre{[] {
                                    emit KitapVekili::ornek()->bildirim(
                                        KitapMetinleri::KITAP_EKLENDI.arg(QStringLiteral("Bahçe Defteri.epub")));
                                },
                                [this] {
                                    const QObject* b = motor_.singletonInstance<QObject*>("KelamOkur", "Bildirim");
                                    return b && b->property("acik").toBool() && b->property("opacity").toReal() >= 1.0;
                                },
                                QStringLiteral("eklendi iletisi")}};
    if (ekran == QLatin1String("kitap-birakma"))
        return {kutuphane, Evre{[this] {
                                    KitapVekili::ornek()->sinamaDurumu(KitapVekili::SinamaDurumu{true, {}, {}, {}, {}, {}});
                                    QMimeData mime;
                                    mime.setUrls({QUrl(QStringLiteral("file:///bahce.epub"))});
                                    const QPoint orta(pencere_->width() / 2, pencere_->height() / 2);
#if QT_VERSION >= QT_VERSION_CHECK(6, 12, 0)   // QPoint'li kurucu 6.12'de kullanımdan kalktı, QPointF'li 6.12'de geldi
                                    QDragEnterEvent gir(QPointF(orta), Qt::CopyAction, &mime, Qt::LeftButton,
                                                        Qt::NoModifier);
#else
                                    QDragEnterEvent gir(orta, Qt::CopyAction, &mime, Qt::LeftButton, Qt::NoModifier);
#endif
                                    QCoreApplication::sendEvent(pencere_, &gir);
                                },
                                [this] {
                                    const auto* p = gecerliEkran()->findChild<QQuickItem*>(QStringLiteral("birakmaPerdesi"));
                                    return p && p->opacity() >= 1.0;
                                },
                                QStringLiteral("bırakma")}};
    if (ekran == QLatin1String("kitaplarim-okuma"))
        return {kutuphane, okuma(EKLENEN_KITAP, [](QObject*) { return true; }),
                Evre{[this] {
                         if (QObject* o = okuyucu())
                             QMetaObject::invokeMethod(o, "konumaGit", Q_ARG(int, 1), Q_ARG(int, 0));
                     },
                     [this] {
                         const QObject* o = okuyucu();
                         return o && o->property("hazir").toBool() && o->property("bolum").toInt() == 1;
                     },
                     QStringLiteral("eklenen kitap")}};
    // Onay penceresinde e-posta alıcısı yüzde kodu çözülmüş (m6): "%2E" ile gizlenmiş alan açıkça görünür; "%23"lü
    // alıcı açılmaz (BAGLANTI_ACILMAZ). Pencere resimli kitabın okuyucusunda doğrudan açılır.
    if (ekran == QLatin1String("kitap-baglanti-eposta") || ekran == QLatin1String("kitap-baglanti-eposta-acilmaz")) {
        const QString adres = ekran.endsWith(QLatin1String("acilmaz"))
                                  ? QStringLiteral("mailto:destek@kotu.com%23@banka.com.tr")
                                  : QStringLiteral("mailto:ali@banka.com.tr%2Ekotu.com");
        return {kutuphane, okuma(RESIMLI_KITAP, [](QObject*) { return true; }),
                Evre{[this, adres] {
                         if (QQuickItem* e = gecerliEkran())
                             if (QObject* p = e->findChild<QObject*>(QStringLiteral("disBaglantiPenceresi")))
                                 QMetaObject::invokeMethod(p, "ac", Q_ARG(QVariant, adres));
                     },
                     [this] {
                         QQuickItem* e = gecerliEkran();
                         const QObject* p = e ? e->findChild<QObject*>(QStringLiteral("disBaglantiPenceresi")) : nullptr;
                         return p && p->property("opened").toBool() && p->property("opacity").toReal() >= 1.0;
                     },
                     QStringLiteral("e-posta onayı")}};
    }
    // Önceki sürümün (kitap ekleme k5) kaydedilmemiş not taslağı (birleşme k5 I-1): yerel depoya taşınmış taslak, eklenen
    // kitabın Defter'inin başındaki kartta (başlık, açıklama, metin, "Kopyala", "Taslağı at"); "-atildi": "Taslağı at"tan
    // sonra ("Taslak atıldı." + "Geri al").
    if (ekran == QLatin1String("kitap-not-taslagi") || ekran == QLatin1String("kitap-not-taslagi-atildi")) {
        const bool atildi = ekran.endsWith(QLatin1String("atildi"));
        const auto kart = [this]() -> QQuickItem* {
            QQuickItem* e = gecerliEkran();
            return e ? e->findChild<QQuickItem*>(QStringLiteral("eskiTaslakKarti")) : nullptr;
        };
        return {kutuphane,
                Evre{[] {
                         DefterBekleyenleri::ornek()->eskiTaslagiGeriKoy(
                             RESIMLI_KITAP, QStringLiteral("Bu bölümde geçen benzetmeye dönüp bakmalı; tablodaki ışık "
                                                           "örneğiyle birlikte düşünülürse daha açık."));
                     },
                     [] { return !DefterBekleyenleri::ornek()->eskiTaslak(RESIMLI_KITAP).isEmpty(); },
                     QStringLiteral("eski taslak")},
                okuma(RESIMLI_KITAP, [](QObject*) { return true; }),
                Evre{[this] {
                         if (QQuickItem* e = gecerliEkran())
                             QMetaObject::invokeMethod(e, "defteriAc");
                     },
                     [this, kart] {
                         QQuickItem* e = gecerliEkran();
                         const QQuickItem* p = e ? e->findChild<QQuickItem*>(QStringLiteral("defterPaneli")) : nullptr;
                         const DefterModeli* m = p ? p->property("model").value<DefterModeli*>() : nullptr;
                         const QQuickItem* k = kart();
                         return m && m->hazir() && p->opacity() >= 1 && k && k->isVisible()
                                && !e->property("kagitKayiyor").toBool();
                     },
                     QStringLiteral("defter")},
                Evre{[kart, atildi] {
                         if (QQuickItem* k = kart(); k && atildi)
                             if (QObject* at = k->findChild<QObject*>(QStringLiteral("eskiTaslagiAt")))
                                 QMetaObject::invokeMethod(at, "click");
                     },
                     [kart, atildi] {
                         const QQuickItem* k = kart();
                         const QQuickItem* a = k ? k->findChild<QQuickItem*>(QStringLiteral("eskiTaslakAtildi")) : nullptr;
                         return a && a->isVisible() == atildi;
                     },
                     QStringLiteral("eski taslak kartı")}};
    }
    // PDF (Görev 14): kısmi PDF'in 1. bölümündeki "kontrol" işareti (görünür değilse görünüme kaydırılır), aynı yerden
    // Aslını göster paneli (PDF sayfa 2; görüntü önbellekte), 2. (bekleyen) bölüm ve taranmış PDF'in ilk açılış bandı.
    // Düzeltme turu 1: İçindekiler'de bekleyen satırlar, panelin hata hâli (görüntüsü olmayan sayfa 4, ağ hatası) ve
    // klavye odağındaki denetim işareti.
    if (ekran.contains(QLatin1String("kitap-pdf-"))) {
        const bool cift = ekran.startsWith(QLatin1String("cift-sayfa-"));
        const bool taranmis = ekran.endsWith(QLatin1String("-taranmis"));
        const bool bekleyen = ekran.endsWith(QLatin1String("-bekleyen"));
        const bool asil = ekran.endsWith(QLatin1String("-asil"));
        const bool asilHata = ekran.endsWith(QLatin1String("-asil-hata"));
        const bool icindekiler = ekran.endsWith(QLatin1String("-icindekiler"));
        const bool odak = ekran.endsWith(QLatin1String("-isaret-odak"));
        if (!asilSayfaGoruntusuYaz(PDF_KISMI, 2,
                                   {QStringLiteral("Yola Çıkış"),
                                    QStringLiteral("İlk yaprakta بِسْمِ اللّٰهِ yazılıydı*; altında 1931 tarihi vardı."),
                                    QStringLiteral("Rüzgâr kesilince kıyıdan bir ses geldi ve bekçi merdivenleri ağır "
                                                   "ağır indi.¹"),
                                    QStringLiteral("* Kapağın iç yüzünde, mürekkebi solmuş.")}))
            return {Evre{nullptr, [] { return false; }, QStringLiteral("sayfa görüntüsü"),
                         [] { return QStringLiteral("Aslını göster görüntüsü yazılamadı"); }}};
        const QString kitap = taranmis ? PDF_TARANMIS_KITAP : PDF_KISMI;
        if (taranmis)   // uyarı cihazda bir kez: her temanın görüntüsünde ilk açılış
            Ayarlar::ornek()->taranmisGosterildiSil(PDF_TARANMIS_KITAP);
        QList<Evre> l{kutuphane, okuma(kitap, [cift](QObject* o) { return o->property("ciftSayfa").toBool() == cift; })};
        if (taranmis) {
            l.append(Evre{nullptr,
                          [this] {
                              const QQuickItem* e = gecerliEkran();
                              const auto* bant = e ? e->property("taranmisBandi").value<QObject*>() : nullptr;
                              return bant && bant->property("acik").toBool() && bant->property("opacity").toReal() >= 1.0;
                          },
                          QStringLiteral("taranmış bandı")});
            return l;
        }
        if (icindekiler) {
            l.append(Evre{[this] {
                              gezgin("ac", QStringLiteral("Icindekiler"),
                                     {{QStringLiteral("denetleyici"), QVariant::fromValue(okuyucu())}});
                          },
                          ekranAdi("icindekilerEkrani"), QStringLiteral("içindekiler (bekleyen bölümler)")});
            return l;
        }
        if (asilHata) {
            // Görüntüsü önbellekte olmayan sayfa: ekran almada eşitleme yok (ESITLEME_GEREKLI); gösterilen neden çevrimdışı
            // hâlinki (servisin ağ hatası yanıtı) olsun.
            l.append(Evre{[this] {
                              if (QQuickItem* e = gecerliEkran())
                                  QMetaObject::invokeMethod(e, "asliniGoster", Q_ARG(QVariant, 4));
                          },
                          [this] {
                              const QQuickItem* e = gecerliEkran();
                              const auto* panel = e ? e->property("aslinaBak").value<QObject*>() : nullptr;
                              if (!panel || !panel->property("acik").toBool()
                                  || panel->property("durum").toString() != QLatin1String("hata"))
                                  return false;
                              if (panel->property("hataMetni").toString() != KitapMetinleri::SUNUCUYA_ULASILAMADI) {
                                  emit KitapVekili::ornek()->sayfaGoruntusu(PDF_KISMI, 4, QString(),
                                                                            KitapMetinleri::SUNUCUYA_ULASILAMADI, true);
                                  return false;
                              }
                              return panel->property("opacity").toReal() >= 1.0;
                          },
                          QStringLiteral("Aslını göster hata hâli")});
            return l;
        }
        if (bekleyen) {
            l.append(Evre{[this] {
                              if (QObject* o = okuyucu())
                                  QMetaObject::invokeMethod(o, "konumaGit", Q_ARG(int, 1), Q_ARG(int, 0));
                          },
                          [this] {
                              const QObject* o = okuyucu();
                              return o && o->property("hazir").toBool() && o->property("bekliyor").toBool();
                          },
                          QStringLiteral("bekleyen bölüm")});
            return l;
        }
        // İşaret görünümde: tek sayfada işaretin satırı görünümün üçte birine (yalnız görünmüyorsa).
        l.append(Evre{nullptr,
                      [this, kaydirildi = std::make_shared<bool>(false)] {
                          QQuickItem* e = gecerliEkran();
                          QObject* o = okuyucu();
                          if (!e || !o)
                              return false;
                          for (const QString& ad : {QStringLiteral("tekSayfa"), QStringLiteral("ciftSayfa0"), QStringLiteral("ciftSayfa1")}) {
                              QQuickItem* sayfa = gorselOge(e, ad);
                              if (!sayfa || !sayfa->isVisible() || !sayfa->property("uyumlu").toBool())
                                  continue;
                              for (qreal y = 2; y < sayfa->height(); y += 4)
                                  for (qreal x = 2; x < sayfa->width(); x += 8) {
                                      QVariantMap n;
                                      QMetaObject::invokeMethod(sayfa, "noktadaki", Q_RETURN_ARG(QVariantMap, n),
                                                                Q_ARG(QPointF, QPointF(x, y)));
                                      if (n.value(QStringLiteral("tur")).toString() != QLatin1String("asil"))
                                          continue;
                                      if (ad != QLatin1String("tekSayfa") || *kaydirildi)
                                          return true;
                                      const qreal ust = o->property("kaydirma").toReal();
                                      const QQuickItem* gorunum = gorselOge(e, QStringLiteral("tekGorunum"));
                                      const qreal yukseklik = gorunum ? gorunum->height() : 600;
                                      *kaydirildi = true;
                                      if (y > ust + 40 && y < ust + yukseklik - 120)
                                          return true;
                                      QMetaObject::invokeMethod(o, "kaydirmaAyarla",
                                                                Q_ARG(qreal, std::max<qreal>(0, y - yukseklik / 3)));
                                      return false;
                                  }
                          }
                          return false;
                      },
                      QStringLiteral("denetim işareti")});
        if (odak)   // klavyeyle (Tab) gelinmiş gibi: odak halkası görünür
            l.append(Evre{[this] {
                              if (QQuickItem* e = gecerliEkran())
                                  if (QQuickItem* i = gorselOge(e, QStringLiteral("asilIsareti")))
                                      i->forceActiveFocus(Qt::TabFocusReason);
                          },
                          [this] {
                              QQuickItem* e = gecerliEkran();
                              const QQuickItem* i = e ? gorselOge(e, QStringLiteral("asilIsareti")) : nullptr;
                              return i && i->hasActiveFocus();
                          },
                          QStringLiteral("odaktaki denetim işareti")});
        if (asil)
            l.append(Evre{[this] {
                              if (QQuickItem* e = gecerliEkran())
                                  QMetaObject::invokeMethod(e, "asliniGoster", Q_ARG(QVariant, 2));
                          },
                          [this] {
                              const QQuickItem* e = gecerliEkran();
                              const auto* panel = e ? e->property("aslinaBak").value<QObject*>() : nullptr;
                              return panel && panel->property("acik").toBool()
                                     && panel->property("durum").toString() == QLatin1String("hazir")
                                     && panel->property("opacity").toReal() >= 1.0;
                          },
                          QStringLiteral("Aslını göster paneli")});
        return l;
    }
    // Eklenen kitabın tam ekran resmi ve dış bağlantı onayı (Görev 9): resimli fikstür kitabının (KELAM_EKRAN_KITAP ile
    // başkası) KELAM_EKRAN_BOLUM'ündeki (varsayılan 1) ilk resmine ya da ilk dış bağlantısına tıklanır (OkumaSayfasi.basildi).
    if (ekran.endsWith(QLatin1String("kitap-resim")) || ekran.endsWith(QLatin1String("kitap-baglanti"))) {
        const QString kitap = qEnvironmentVariable("KELAM_EKRAN_KITAP", RESIMLI_KITAP);
        const int bolum = std::max(1, qEnvironmentVariable("KELAM_EKRAN_BOLUM").toInt());
        const bool cift = ekran.startsWith(QLatin1String("cift-sayfa-"));
        const bool resim = ekran.endsWith(QLatin1String("kitap-resim"));
        const QString pencereAdi = resim ? QStringLiteral("resimPenceresi") : QStringLiteral("disBaglantiPenceresi");
        return {kutuphane, okuma(kitap, [](QObject*) { return true; }),
                Evre{[this, bolum] {
                         if (QObject* o = okuyucu())
                             QMetaObject::invokeMethod(o, "konumaGit", Q_ARG(int, bolum - 1), Q_ARG(int, 0));
                     },
                     [this, bolum, cift] {
                         const QObject* o = okuyucu();
                         return o && o->property("hazir").toBool() && o->property("ciftSayfa").toBool() == cift
                                && o->property("bolum").toInt() == bolum - 1;
                     },
                     QStringLiteral("bölüm %1").arg(bolum)},
                // Yeniden dizgi (çift sayfaya geçiş) bitmeden sayfa eski olabilir: bulunana dek her denetimde yeniden
                // taranır; tıklanınca pencerenin açılması (resimde çözülmesi) beklenir.
                Evre{nullptr,
                     [this, resim, pencereAdi, tiklandi = std::make_shared<bool>(false)] {
                         QQuickItem* e = gecerliEkran();
                         if (!e)
                             return false;
                         // KELAM_EKRAN_RESIM: sayfadaki resim yerine bu dosya tam ekranda (gerçek fotoğrafla süzgeç ve ölçek
                         // denetimi; KELAM_EKRAN_RESIM_ALT altyazısı).
                         const QString dosya = qEnvironmentVariable("KELAM_EKRAN_RESIM");
                         if (!*tiklandi && resim && !dosya.isEmpty()) {
                             if (QObject* p = e->findChild<QObject*>(pencereAdi)) {
                                 QMetaObject::invokeMethod(p, "ac", Q_ARG(QVariant, dosya),
                                                           Q_ARG(QVariant, qEnvironmentVariable("KELAM_EKRAN_RESIM_ALT")));
                                 *tiklandi = true;
                             }
                             return false;
                         }
                         if (!*tiklandi) {
                             for (const QString& ad : {QStringLiteral("tekSayfa"), QStringLiteral("ciftSayfa0"), QStringLiteral("ciftSayfa1")}) {
                                 QQuickItem* sayfa = gorselOge(e, ad);   // çift sayfanın bölmeleri Repeater'da
                                 if (!sayfa || !sayfa->isVisible() || !sayfa->property("uyumlu").toBool())
                                     continue;
                                 for (qreal y = 2; y < sayfa->height() && !*tiklandi; y += 4)
                                     for (qreal x = 2; x < sayfa->width() && !*tiklandi; x += 4) {
                                         QVariantMap n;
                                         QMetaObject::invokeMethod(sayfa, "noktadaki", Q_RETURN_ARG(QVariantMap, n),
                                                                   Q_ARG(QPointF, QPointF(x, y)));
                                         const QString tur = n.value(QStringLiteral("tur")).toString();
                                         if (resim ? tur == QLatin1String("resim")
                                                   : tur == QLatin1String("baglanti")
                                                         && !n.value(QStringLiteral("hedef")).toString().startsWith(u'#')) {
                                             QMetaObject::invokeMethod(sayfa, "basildi", Q_ARG(QVariant, x), Q_ARG(QVariant, y));
                                             *tiklandi = true;
                                         }
                                     }
                                 if (*tiklandi)
                                     break;
                             }
                             return false;
                         }
                         const QObject* p = e->findChild<QObject*>(pencereAdi);
                         if (!p || !p->property("opened").toBool() || p->property("opacity").toReal() < 1.0)
                             return false;
                         const QObject* r = resim ? p->findChild<QObject*>(QStringLiteral("tamEkranResim")) : nullptr;
                         return !resim || (r && r->property("durum").toInt() == 2);   // KitapResmi::Hazir
                     },
                     pencereAdi}};
    }
    // KELAM_EKRAN_KITAP, KELAM_EKRAN_BOLUM ve KELAM_EKRAN_SAYFA (1'den): "okuma" ve "cift-sayfa" o kitabın o
    // bölümündeki sayfayı gösterir (metin türlerini gözle denetlemek için); KELAM_EKRAN_KAYDIRMA uzun sayfayı yüzde
    // kadar kaydırır. Hazırlık denetimi sayfaya kadar çevirir, sonra bir kez kaydırır.
    const QString ozelKitap = qEnvironmentVariable("KELAM_EKRAN_KITAP");
    if (!ozelKitap.isEmpty() && (ekran == QLatin1String("okuma") || ekran == QLatin1String("cift-sayfa"))) {
        const int bolum = std::max(1, qEnvironmentVariable("KELAM_EKRAN_BOLUM").toInt());
        const int sayfa = std::max(1, qEnvironmentVariable("KELAM_EKRAN_SAYFA").toInt());
        const int yuzde = qEnvironmentVariable("KELAM_EKRAN_KAYDIRMA").toInt();
        const bool cift = ekran == QLatin1String("cift-sayfa");
        return {kutuphane, okuma(ozelKitap, [](QObject*) { return true; }),
                Evre{[this, bolum] {
                         if (QObject* o = okuyucu())
                             QMetaObject::invokeMethod(o, "konumaGit", Q_ARG(int, bolum - 1), Q_ARG(int, 0));
                     },
                     [this, bolum, sayfa, cift, yuzde] {
                         QObject* o = okuyucu();
                         if (!o || !o->property("hazir").toBool() || o->property("ciftSayfa").toBool() != cift
                             || o->property("bolum").toInt() != bolum - 1)
                             return false;
                         if (o->property("bolumIciSira").toInt() + (cift ? 1 : 0) < sayfa) {
                             QMetaObject::invokeMethod(o, "sonraki");
                             return false;
                         }
                         const qreal fazla = o->property("icerikYuksekligi").toReal() - o->property("gorunumYuksekligi").toReal();
                         if (yuzde <= 0 || fazla < 1 || o->property("kaydirma").toReal() > 0)
                             return true;
                         QMetaObject::invokeMethod(o, "kaydirmaAyarla", Q_ARG(qreal, fazla * yuzde / 100));
                         return false;
                     },
                     QStringLiteral("%1, bölüm %2, sayfa %3").arg(ozelKitap).arg(bolum).arg(sayfa)}};
    }
    const auto tekS417 = [](QObject* o) {
        return !o->property("ciftSayfa").toBool() && o->property("basiliNo").toInt() == SOZLER_SAYFASI;
    };
    const auto ciftM328 = [](QObject* o) {
        return o->property("ciftSayfa").toBool()
               && o->property("ciftEtiketi")
                      .toString()
                      .section(QStringLiteral(" / "), 0, 0)   // "326–327 / 736" → "326–327"
                      .split(QChar(0x2013))
                      .contains(QString::number(MEKTUBAT_SAYFASI));
    };
    // s. 417'nin başı: önceki ekran (Lügat, kaydırılmış sayfa) kayıtlı konumu sayfanın içine almış olabilir; eşler
    // karşılaştırılabilsin diye hepsi sayfanın en üstünden.
    const Evre s417Basi{[this] {
                            if (QObject* o = okuyucu())
                                QMetaObject::invokeMethod(o, "basiliSayfayaGit", Q_ARG(int, SOZLER_SAYFASI));
                        },
                        [this, tekS417] {
                            QObject* o = okuyucu();
                            return o && o->property("hazir").toBool() && tekS417(o) && o->property("kaydirma").toReal() == 0;
                        },
                        QStringLiteral("s. %1'in başı").arg(SOZLER_SAYFASI)};
    if (ekran == QLatin1String("okuma") || ekran == QLatin1String("okuma-sepya") || ekran == QLatin1String("okuma-literata")
        || ekran == QLatin1String("okuma-souven") || ekran == QLatin1String("okuma-dar")
        || ekran == QLatin1String("okuma-genis"))
        return {kutuphane, okuma(SOZLER, tekS417), s417Basi};
    // Sayfa notu: üst çubuktaki düğmeye basılmış; Defter açık, sayfanın notu odakta. Çift sayfada panel yüzer (sol sayfa; "-sag":
    // son basılan sağ sayfa, kitap sola kaymış ve uydurma bir not yazılmış; not geçici veri dizinine gider).
    if (ekran == QLatin1String("sayfa-notu") || ekran.startsWith(QLatin1String("cift-sayfa-notu"))) {
        const bool cift = ekran != QLatin1String("sayfa-notu"), sag = ekran.endsWith(QLatin1String("-sag"));
        return {kutuphane, cift ? okuma(MEKTUBAT, ciftM328) : okuma(SOZLER, tekS417),
                Evre{[this, sag] {
                         QQuickItem* e = gecerliEkran();
                         if (sag)
                             e->setProperty("sonBasilanSira", e->property("okuyucu").value<QObject*>()->property("sira").toInt() + 1);
                         QMetaObject::invokeMethod(e, "notTusu");
                     },
                     [this] {
                         QQuickItem* e = gecerliEkran();
                         const QQuickItem* p = e->findChild<QQuickItem*>(QStringLiteral("defterPaneli"));
                         const QQuickItem* odak = e->window()->activeFocusItem();
                         return p && p->opacity() >= 1 && !e->property("kagitKayiyor").toBool() && odak
                                && odak->objectName() == QLatin1String("defterNotAlani");
                     },
                     QStringLiteral("sayfaya not")},
                Evre{[this, sag] {
                         QQuickItem* odak = gecerliEkran()->window()->activeFocusItem();
                         if (!sag || !odak)
                             return;
                         const QString metin = QStringLiteral("Bu bölümü akşam dersinde yeniden oku.");
                         odak->setProperty("text", metin);
                         odak->setProperty("cursorPosition", int(metin.size()));
                     },
                     [this] { return gecerliEkran()->window()->activeFocusItem() != nullptr; }, QStringLiteral("not yazıldı")}};
    }
    if (ekran.startsWith(QLatin1String("cift-sayfa-")) && !ekran.endsWith(QLatin1String("sozlukte-ara"))
        && !ekran.contains(QLatin1String("-tdv-")))
        return {kutuphane, okuma(MEKTUBAT, ciftM328)};
    // Okuma alanının sağ kenarı: fare üstünde (tutamak görünür) ya da basılı, 80 px dışarı sürüklenmiş (kılavuz ve balon).
    if (ekran == QLatin1String("okuma-tutamak") || ekran == QLatin1String("okuma-surukle")) {
        const bool surer = ekran == QLatin1String("okuma-surukle");
        const auto tutamak = [this] { return gecerliEkran()->findChild<QQuickItem*>(QStringLiteral("genislikTutamagiSag")); };
        const auto yer = std::make_shared<QPointF>();
        return {kutuphane, okuma(SOZLER, tekS417), s417Basi,
                Evre{[this, tutamak, yer, surer] {
                         const QQuickItem* t = tutamak();
                         if (!t || !t->isVisible())
                             return bitir(4, QStringLiteral("Kenar tutamağı yok (pencere dar mı?)"));
                         *yer = t->mapToScene(QPointF(t->width() / 2, t->height() / 3));
                         fare(QEvent::MouseMove, *yer);
                         if (!surer)
                             return;
                         fare(QEvent::MouseButtonPress, *yer);
                         fare(QEvent::MouseMove, *yer + QPointF(40, 0));
                         fare(QEvent::MouseMove, *yer + QPointF(80, 0));
                     },
                     [this, tutamak, surer] {
                         const QObject* o = surer ? gecerliEkran()->findChild<QObject*>(QStringLiteral("genislikOnizleme"))
                                                  : tutamak()->findChild<QObject*>(QStringLiteral("tutamakPulu"));
                         return o && (surer ? o->property("visible").toBool() : o->property("opacity").toReal() >= 1.0);
                     },
                     QStringLiteral("kenar tutamağı")}};
    }
    // Aa paneli s. 417'de, tek sayfanın Aa düğmesinden açık.
    if (ekran == QLatin1String("okuma-aa"))
        return {kutuphane, okuma(SOZLER, tekS417), s417Basi,
                Evre{[this] {
                         QQuickItem* e = gecerliEkran();
                         QObject* panel = e ? e->findChild<QObject*>(QStringLiteral("aaPaneli")) : nullptr;
                         QQuickItem* dugme = e ? e->findChild<QQuickItem*>(QStringLiteral("aaDugmesi")) : nullptr;
                         if (!panel || !dugme)
                             return bitir(4, QStringLiteral("Aa paneli ya da düğmesi yok"));
                         QMetaObject::invokeMethod(panel, "ac", Q_ARG(QVariant, QVariant::fromValue(dugme)));
                     },
                     [this] {
                         QQuickItem* e = gecerliEkran();
                         const QObject* panel = e ? e->findChild<QObject*>(QStringLiteral("aaPaneli")) : nullptr;
                         return panel && panel->property("opened").toBool() && panel->property("opacity").toReal() >= 1.0;
                     },
                     QStringLiteral("Aa paneli")}};
    // Metin türleri: hedefin bölümüne, basılı sayfanın başına gidilir; tek sayfada hedef görünmüyorsa (sayfa uzun)
    // satırı görünümün üst dörtte birine gelecek kadar bir kez kaydırılır. Hedef görünmeden alınmaz; okuyucu doğru
    // bölümde 20 sn bekleyip hedefi göstermezse ekran 4 ile biter (yanlış sayfa sessizce alınmaz).
    if (ekran.startsWith(QLatin1String("metin-")) || ekran.startsWith(QLatin1String("dipnot-penceresi"))) {
        const bool pencereli = ekran.startsWith(QLatin1String("dipnot-penceresi"));
        const std::optional<MetinHedefi> bulunan = metinHedefi(*ortakKulliyat(), ekran);
        if (!bulunan)
            return {Evre{nullptr, [] { return false; }, QStringLiteral("hedef"),
                         [ekran] { return QStringLiteral("%1: hedef külliyatta bulunamadı").arg(ekran); }}};
        auto kaydirildi = std::make_shared<bool>(false);
        auto bekleyis = std::make_shared<qint64>(0);
        // Dipnot penceresi: hedefin sayfasında onun hapına basılır (OkumaSayfasi.basildi, tıklamanın yolu).
        const Evre pencereEvresi{[this, h = *bulunan] {
                                     QQuickItem* e = gecerliEkran();
                                     QQuickItem* sayfa = e ? e->findChild<QQuickItem*>(QStringLiteral("tekSayfa")) : nullptr;
                                     for (qreal y = 2; sayfa && y < sayfa->height(); y += 4)
                                         for (qreal x = 2; x < sayfa->width(); x += 4) {
                                             QVariantMap n;
                                             QMetaObject::invokeMethod(sayfa, "noktadaki", Q_RETURN_ARG(QVariantMap, n),
                                                                       Q_ARG(QPointF, QPointF(x, y)));
                                             if (n.value(QStringLiteral("tur")).toString() == QLatin1String("dipnot")
                                                 && n.value(QStringLiteral("hap")).toInt() == h.bas) {
                                                 QMetaObject::invokeMethod(sayfa, "basildi", Q_ARG(QVariant, x), Q_ARG(QVariant, y));
                                                 return;
                                             }
                                         }
                                     bitir(4, QStringLiteral("Sayfada dipnot hapı yok (ofset %1)").arg(h.bas));
                                 },
                                 [this] {
                                     QQuickItem* e = gecerliEkran();
                                     const QObject* p = e ? e->findChild<QObject*>(QStringLiteral("dipnotPenceresi")) : nullptr;
                                     if (!p || !p->property("opened").toBool() || p->property("opacity").toReal() < 1.0)
                                         return false;
                                     const int yuzde = qEnvironmentVariable("KELAM_EKRAN_KAYDIRMA").toInt();
                                     QObject* k = p->findChild<QObject*>(QStringLiteral("dipnotKaydirma"));
                                     if (k && yuzde > 0)
                                         k->setProperty("contentY", yuzde / 100.0 * (k->property("contentHeight").toReal()
                                                                                     - k->property("height").toReal()));
                                     return true;
                                 },
                                 QStringLiteral("dipnot penceresi")};
        QList<Evre> l{kutuphane, okuma(bulunan->kitap, [](QObject*) { return true; }),
                Evre{[this, h = *bulunan] {
                         if (QObject* o = okuyucu())
                             QMetaObject::invokeMethod(o, "konumaGit", Q_ARG(int, h.bolum), Q_ARG(int, h.git));
                     },
                     [this, h = *bulunan, kaydirildi] {
                         auto* o = qobject_cast<OkuyucuDenetleyici*>(okuyucu());
                         if (!o || !o->property("hazir").toBool() || o->bolum() != h.bolum)
                             return false;
                         if (hedefGorunur(h))
                             return true;
                         const EkranSayfasi* s = o->sayfa(o->sira());
                         const int bas = std::max(h.bas, s ? s->hamBas : 0);
                         if (!*kaydirildi && !o->ciftSayfa() && s && bas < std::min(h.son, s->hamSon)) {
                             *kaydirildi = true;
                             o->kaydirmaAyarla(std::max<qreal>(0, s->hamUstu(bas) - o->gorunumYuksekligi() / 4));
                         }
                         return false;
                     },
                     QStringLiteral("%1 (%2, bölüm %3)").arg(ekran, bulunan->kitap).arg(bulunan->bolum + 1),
                     [this, h = *bulunan, ekran, bekleyis] {
                         auto* o = qobject_cast<OkuyucuDenetleyici*>(okuyucu());
                         if (!o || !o->property("hazir").toBool() || o->bolum() != h.bolum || hedefGorunur(h)) {
                             *bekleyis = 0;
                             return QString();
                         }
                         const qint64 simdi = QDateTime::currentMSecsSinceEpoch();
                         if (*bekleyis == 0)
                             *bekleyis = simdi;
                         if (simdi - *bekleyis <= 20000)
                             return QString();
                         const EkranSayfasi* s = o->sayfa(o->sira());
                         return QStringLiteral("%1: hedef (ofset %2) gösterilen sayfada görünmüyor (yaprak %3–%4, satır y %5, "
                                               "kaydırma %6, görünüm %7)")
                             .arg(ekran)
                             .arg(h.bas)
                             .arg(s ? s->hamBas : -1)
                             .arg(s ? s->hamSon : -1)
                             .arg(s ? s->hamUstu(h.bas) : -1)
                             .arg(o->kaydirma())
                             .arg(o->gorunumYuksekligi());
                     }}};
        if (pencereli)
            l << pencereEvresi;
        return l;
    }
    // Tek cihazda açık (Aşama 1 Task 11, §5.5): okuma ekranında kaydetmeyen kip şeridi (üç durum) ve "kapatılıyor"
    // uyarısı. Oturum durumu AnytypeVekili::sinamaOturum ile sürülür (motorsuz; çağrılar kancada yutulur).
    if (ekran == QLatin1String("okuma-kaydetmiyor") || ekran == QLatin1String("okuma-bekleniyor")
        || ekran == QLatin1String("okuma-yanit-yok") || ekran == QLatin1String("okuma-kapatiliyor")) {
        const QString durum = ekran == QLatin1String("okuma-kaydetmiyor")  ? QStringLiteral("kaydetmiyor")
                              : ekran == QLatin1String("okuma-bekleniyor") ? QStringLiteral("bekleniyor")
                              : ekran == QLatin1String("okuma-yanit-yok")  ? QStringLiteral("yanitYok")
                                                                           : QStringLiteral("kapatiliyor");
        return {kutuphane,
                okuma(SOZLER,
                      [](QObject* o) {
                          return !o->property("ciftSayfa").toBool() && o->property("basiliNo").toInt() == SOZLER_SAYFASI;
                      }),
                Evre{[durum] {
                         AnytypeVekili* v = AnytypeVekili::ornek();
                         v->sinamaKancasi([](const QString&, const QString&) {});
                         v->sinamaOturum(durum, QStringLiteral("Ofis Mac"));
                     },
                     [this, durum] {
                         const QQuickItem* e = gecerliEkran();
                         if (!e || e->objectName() != QLatin1String("okumaEkrani"))
                             return false;
                         if (durum == QLatin1String("kapatiliyor")) {
                             const QObject* u = pencere_->findChild<QObject*>(QStringLiteral("kapatiliyorUyarisi"));
                             return u && u->property("opened").toBool();
                         }
                         const QObject* serit = e->findChild<QObject*>(QStringLiteral("kaydetmeyenKipSeridi"));
                         return serit && serit->property("visible").toBool()
                                && serit->property("durum").toString() == durum;
                     },
                     QStringLiteral("okuma (%1)").arg(durum)}};
    }
    // Üst çubukta Anytype durumu (Görev 8d, §7.11): beş durum; "-ipucu" çevrimdışıyken fare göstergenin üstünde (ipucu
    // açık), "-uzun" uzun kitap adıyla (eşitli). Durum AnytypeVekili'nin sınama sürücüleriyle (motorsuz), süzgeç kapalı.
    if (ekran.startsWith(QLatin1String("okuma-anytype-"))) {
        const QString tur = ekran.mid(QStringLiteral("okuma-anytype-").size());
        const bool uzun = tur == QLatin1String("uzun");
        // Görev 8b: "-bekliyor" çevrimdışı, 3 değişiklik bekliyor; "-ilk-esitleme" Anytype'ın ilk eşitlemesi, 4 bekliyor (ipucu açık).
        const bool bekliyor = tur == QLatin1String("bekliyor");
        const bool ilkEsitleme = tur == QLatin1String("ilk-esitleme");
        const bool sunucuYok = tur == QLatin1String("sunucu-yok");   // düzeltme 1: Okur sunucusuna ulaşılamıyor, 2 bekliyor
        const bool esitlenemiyor = tur == QLatin1String("esitlenemiyor");   // m2: kapı 5, 2 bekliyor (ipucu açık)
        const bool ipucu = tur == QLatin1String("ipucu") || bekliyor || ilkEsitleme || sunucuYok || esitlenemiyor;
        const QString beklenen = tur == QLatin1String("esitleniyor") || ilkEsitleme  ? QStringLiteral("esitleniyor")
                                 : tur == QLatin1String("bagli-degil") || esitlenemiyor ? QStringLiteral("bagliDegil")
                                 : tur == QLatin1String("cevrimdisi") || ipucu        ? QStringLiteral("cevrimdisi")
                                 : tur == QLatin1String("kurulmadi")                 ? QStringLiteral("kurulmadi")
                                                                                      : QStringLiteral("esitli");
        return {kutuphane,
                okuma(uzun ? UZUN_ADLI : SOZLER,
                      [uzun](QObject* o) {
                          return !o->property("ciftSayfa").toBool()
                                 && (uzun || o->property("basiliNo").toInt() == SOZLER_SAYFASI);
                      }),
                Evre{[beklenen, bekliyor, ilkEsitleme, sunucuYok, esitlenemiyor] {
                         using D = AnytypeVekili::Durum;
                         AnytypeVekili* v = AnytypeVekili::ornek();
                         v->sinamaKancasi([](const QString&, const QString&) {});
                         const bool kurulu = beklenen != QLatin1String("kurulmadi");
                         const D durum = !kurulu                                      ? D::Kurulmamis
                                         : ilkEsitleme || esitlenemiyor              ? D::Hazir
                                         : beklenen == QLatin1String("esitleniyor") ? D::Esitleniyor
                                         : beklenen == QLatin1String("bagliDegil")  ? D::Hata
                                                                                     : D::Hazir;
                         v->sinamaDurumu(durum, kurulu, true, QStringLiteral("0.51.15"));
                         v->sinamaAg(beklenen == QLatin1String("cevrimdisi") && !sunucuYok);
                         v->sinamaYazmaKapisi(esitlenemiyor ? 5 : sunucuYok ? 4 : ilkEsitleme ? 2
                                              : beklenen == QLatin1String("cevrimdisi") ? 1 : 0);
                         const qint64 son = QDateTime(QDate(2026, 12, 18), QTime(14, 32)).toMSecsSinceEpoch();
                         v->sinamaBekleyen(esitlenemiyor ? 2 : ilkEsitleme ? 4 : bekliyor ? 3 : beklenen == QLatin1String("esitleniyor") ? 3
                                           : beklenen == QLatin1String("cevrimdisi") ? 2 : 0,
                                           beklenen == QLatin1String("esitli") ? son : 0);
                     },
                     [this, beklenen, ipucu] {
                         const QQuickItem* e = gecerliEkran();
                         if (!e || e->objectName() != QLatin1String("okumaEkrani"))
                             return false;
                         QQuickItem* g = e->findChild<QQuickItem*>(QStringLiteral("anytypeGostergesi"));
                         if (!g || g->property("durum").toString() != beklenen)
                             return false;
                         const QQuickItem* simge = g->findChild<QQuickItem*>(QStringLiteral("durumSimgesi_") + beklenen);
                         if (!simge || simge->opacity() < 1)
                             return false;
                         // Fare: "-ipucu"da göstergenin ortasında, öbürlerinde sol altta (önceki ekrandan kalan fare
                         // göstergenin ipucunu açık tutmasın).
                         QQuickWindow* w = g->window();
                         const QPointF yer = ipucu ? g->mapToScene(QPointF(g->width() / 2, g->height() / 2))
                                                   : QPointF(4, w->height() - 4);
                         QMouseEvent olay(QEvent::MouseMove, yer, w->mapToGlobal(yer), Qt::NoButton, Qt::NoButton, Qt::NoModifier);
                         QCoreApplication::sendEvent(w, &olay);
                         const QObject* kutu = g->findChild<QObject*>(QStringLiteral("gostergeIpucu"));
                         return ipucu ? kutu && kutu->property("opened").toBool() : !(kutu && kutu->property("visible").toBool());
                     },
                     QStringLiteral("okuma (Anytype %1)").arg(tur)}};
    }
    // Görev 9b, kendiliğinden renkli vurgu ve vurgu notları (tasarım §7.10). Sözler s. 417; okuma temaları
    // KELAM_EKRAN_OKUMA_TEMASI ile.
    //   vurgu-cubuk        bir cümlenin ortasından üç kelime seçili: "Vurgula · Not al · Lügat · Kopyala" (Vurgula tek basış)
    //   vurgu-sayfa        aynı sayfada art arda altı vurgu: renkler kendiliğinden sırayla (ilk ikisi Arapça âyette), ikisinin
    //                      notu (📓 vurgunun sonunda; Arapça satırda solunda), bir "Not al" notu; karanlıkta doygun alt çizgi
    //   vurgu-menu         notsuz vurguya basılmış: not işareti (çizgi defter) · renkler (yuvası halkalı) · Lügat · Kopyala · Sil
    //   vurgu-menu-notlu   notlu vurguda: not işareti dolu
    //   vurgu-sil-sorusu   notlu vurguda Sil: "Bu vurgunun notu da silinecek. Silinsin mi?" Evet / Hayır
    //   vurgu-defter       Defter'de sayfanın notları: "Not al" notu üstte, altında vurgu notları metindeki sırayla, renkli
    // Vurgular gerçek yoldan kurulur (seçim + IsaretDenetleyici.vurgula(), yuva verilmeden), bir kez: sonraki ekranlar aynı
    // fikstürü kullanır (kaydı değiştirirler: listenin sonunda).
    if (ekran.startsWith(QLatin1String("vurgu-"))) {
        static const QString NOT_ARAPCA = QStringLiteral("Âyetin bu kısmına not: meali ve bağlamı");
        static const QString NOT_GOVDE = QStringLiteral("Vurgunun notu: burada iki mebhas sayılıyor");
        static const QString NOT_DUZ = QStringLiteral("Sayfanın genel notu, vurgusuz");
        const auto sayfaOgesi = [this] {
            QQuickItem* e = gecerliEkran();
            return e ? e->findChild<QQuickItem*>(QStringLiteral("tekSayfa")) : nullptr;
        };
        const auto gorunurYap = [this](qreal y) {
            QObject* o = okuyucu();
            const qreal ust = o->property("kaydirma").toReal(), boy = o->property("gorunumYuksekligi").toReal();
            if (y >= ust + 24 && y <= ust + boy * 0.6)
                return true;
            QMetaObject::invokeMethod(o, "kaydirmaAyarla", Q_ARG(qreal, std::max(0.0, y - boy * 0.3)));
            return false;
        };
        const auto fareyiCek = [this] {   // önceki ekrandan kalan fare (ipucu) uzaklaşır
            if (QQuickWindow* w = gecerliEkran()->window()) {
                const QPointF yer(4, 4);
                QMouseEvent olay(QEvent::MouseMove, yer, w->mapToGlobal(yer), Qt::NoButton, Qt::NoButton, Qt::NoModifier);
                QCoreApplication::sendEvent(w, &olay);
            }
        };
        // Sayfanın Arapça âyeti (en uzun Arapça blok) ve ilk uzun gövde paragrafı; ikisi de yoksa boş.
        const auto bloklar = [this]() -> std::pair<const Blok*, const Blok*> {
            auto* d = qobject_cast<OkuyucuDenetleyici*>(okuyucu());
            const OkunanBolumP v = d ? d->okunanBolum(d->bolum()) : nullptr;
            const EkranSayfasi* s = d ? d->sayfa(d->sira()) : nullptr;
            if (!v || !s)
                return {nullptr, nullptr};
            const QList<Sayfa>& sayfalar = v->bolum->sayfalar;   // bloklar okuyucunun bölümünde kalır (kopya değil)
            if (s->basiliSira < 0 || s->basiliSira >= sayfalar.size())
                return {nullptr, nullptr};
            const Blok *ayet = nullptr, *govde = nullptr;
            for (const Blok& b : sayfalar[s->basiliSira].bloklar) {
                const int boy = b.son() - b.bas();
                if (b.tur == BlokTuru::Arapca && (!ayet || boy > ayet->son() - ayet->bas()))
                    ayet = &b;
                if (b.tur == BlokTuru::Paragraf && !govde && boy > 200)
                    govde = &b;
            }
            return {ayet, govde};
        };
        // Blokta n. ile m. sözün (\S+) aralığı.
        const auto sozler = [this](const Blok& b, int n, int m) -> std::pair<int, int> {
            auto* d = qobject_cast<OkuyucuDenetleyici*>(okuyucu());
            const QString& metin = d->okunanBolum(d->bolum())->bolum->metin;
            static const QRegularExpression soz(QStringLiteral("\\S+"));
            int bas = -1, son = -1, i = 0;
            for (auto it = soz.globalMatchView(QStringView(metin).mid(b.bas(), b.son() - b.bas())); it.hasNext(); ++i) {
                const QRegularExpressionMatch x = it.next();
                if (i == n)
                    bas = b.bas() + int(x.capturedStart());
                if (i == m) {
                    son = b.bas() + int(x.capturedEnd());
                    break;
                }
            }
            return {bas, son};
        };
        QList<Evre> l{kutuphane, okuma(SOZLER, [](QObject*) { return true; }),
                      Evre{[this] { QMetaObject::invokeMethod(okuyucu(), "basiliSayfayaGit", Q_ARG(int, SOZLER_SAYFASI)); },
                           [this, sayfaOgesi] {
                               const QObject* o = okuyucu();
                               const QQuickItem* s = sayfaOgesi();
                               return o && o->property("hazir").toBool() && o->property("basiliNo").toInt() == SOZLER_SAYFASI
                                      && s && s->property("dolu").toBool();
                           },
                           QStringLiteral("s. %1").arg(SOZLER_SAYFASI)}};
        if (ekran == QLatin1String("vurgu-cubuk")) {
            // Gövdenin sondan bir önceki cümlesinden üç söz seçilir (vurgulanacak yerlerden uzakta), çubuk açılır.
            l << Evre{[this, bloklar, sozler] {
                          const auto [ayet, govde] = bloklar();
                          if (!govde)
                              return;
                          const auto [bas, son] = sozler(*govde, 30, 32);
                          auto* d = qobject_cast<OkuyucuDenetleyici*>(okuyucu());
                          if (bas >= 0 && son > bas)
                              d->secimAyarla(d->bolum(), bas, son);
                      },
                      [this, sayfaOgesi, gorunurYap] {
                          auto* d = qobject_cast<OkuyucuDenetleyici*>(okuyucu());
                          const QRectF sinir = d->secim().value(QStringLiteral("sinir")).toRectF();
                          if (sinir.isNull() || !gorunurYap(sinir.y()))
                              return false;
                          const QQuickItem* cubuk = gecerliEkran()->findChild<QQuickItem*>(QStringLiteral("secimCubugu"));
                          if (!cubuk->property("acik").toBool()) {
                              QMetaObject::invokeMethod(gecerliEkran(), "secimBitti",
                                                        Q_ARG(QVariant, QVariant::fromValue(sayfaOgesi())), Q_ARG(QVariant, sinir));
                              return false;
                          }
                          return cubuk->opacity() >= 1;
                      },
                      QStringLiteral("seçim çubuğu")};
            return l;
        }
        // Vurgular ve notlar (bir kez).
        l << Evre{[this, fareyiCek, bloklar, sozler] {
                      fareyiCek();
                      for (const Isaret& i : IsaretVekili::ornek()->kitapIsaretleri(SOZLER))
                          if (i.notMetni == NOT_GOVDE)
                              return;   // önceki ekran kurdu
                      auto* d = qobject_cast<OkuyucuDenetleyici*>(okuyucu());
                      auto* isaretci = gecerliEkran()->findChild<IsaretDenetleyici*>();
                      const auto [ayet, govde] = bloklar();
                      if (!d || !isaretci || !ayet || !govde)
                          return;
                      // Oluşturma sırası: âyette iki, gövdede dört (yuva 0–5 kendiliğinden).
                      const QList<std::pair<int, int>> araliklar{sozler(*ayet, 0, 1), sozler(*ayet, 3, 4), sozler(*govde, 2, 3),
                                                                 sozler(*govde, 8, 10), sozler(*govde, 15, 16),
                                                                 sozler(*govde, 21, 23)};
                      QList<Isaret> yeni;
                      for (const auto& [bas, son] : araliklar) {
                          if (bas < 0 || son <= bas)
                              return;
                          d->secimAyarla(d->bolum(), bas, son, false);
                          isaretci->vurgula();
                      }
                      IsaretPlani p;
                      for (Isaret i : IsaretVekili::ornek()->kitapIsaretleri(SOZLER)) {
                          if (i.bas == araliklar[4].first && i.tur == TUR_VURGU)
                              i.notMetni = NOT_GOVDE;   // önce yazılan not; metinde sonra
                          else if (i.bas == araliklar[1].first && i.tur == TUR_VURGU)
                              i.notMetni = NOT_ARAPCA;
                          else
                              continue;
                          p.guncellenen << i;
                      }
                      // "Not al" notu (vurgusuz): gövdenin bir cümlesi.
                      const OkunanBolumP v = d->okunanBolum(d->bolum());
                      const EkranSayfasi* s = d->sayfa(d->sira());
                      const auto [nb, ns] = sozler(*govde, 26, 28);
                      Isaret n = notAlTaslagi(*v->bolum, SOZLER, nb, ns, anytype::cumleSonu(*v->bolum, ns), s->basiliSira,
                                              int(v->bolum->sayfalar.size()), QDateTime::currentMSecsSinceEpoch());
                      n.notMetni = NOT_DUZ;
                      p.eklenen << n;
                      IsaretVekili::ornek()->planUygula(p);
                  },
                  [this, sayfaOgesi] {
                      const QObject* o = okuyucu();
                      return o && o->property("hazir").toBool() && sayfaOgesi()->property("notIsaretleri").toList().size() >= 3
                             && qobject_cast<OkuyucuDenetleyici*>(okuyucu())->bosta(true);
                  },
                  QStringLiteral("vurgular")};
        // Vurgu (yuva `yuva`, gövdede) görünür; sınırı.
        const auto vurgu = [](int yuva) -> std::optional<Isaret> {
            for (const Isaret& i : IsaretVekili::ornek()->kitapIsaretleri(SOZLER))
                if (i.tur == TUR_VURGU && renkYuvasi(i.renk) == yuva && !vurgusuz(i))
                    return i;
            return std::nullopt;
        };
        if (ekran == QLatin1String("vurgu-sayfa")) {
            l << Evre{nullptr,
                      [this, gorunurYap, vurgu] {
                          auto* d = qobject_cast<OkuyucuDenetleyici*>(okuyucu());
                          const std::optional<Isaret> i = vurgu(0);
                          const EkranSayfasi* s = d->sayfa(d->sira());
                          if (!i || !s)
                              return false;
                          const QList<QRectF> r = s->araliginDikdortgenleri(i->bas, i->son);
                          return !r.isEmpty() && gorunurYap(r.first().y() + 60);
                      },
                      QStringLiteral("vurgulu sayfa")};
            return l;
        }
        if (ekran == QLatin1String("vurgu-defter")) {
            const auto panel = [this] { return gecerliEkran()->findChild<QQuickItem*>(QStringLiteral("defterPaneli")); };
            l << Evre{[this] { QMetaObject::invokeMethod(gecerliEkran(), "defteriDegistir"); },
                      [this, panel] {
                          const QQuickItem* p = panel();
                          const DefterModeli* m = p ? p->property("model").value<DefterModeli*>() : nullptr;
                          return m && m->hazir() && p->opacity() >= 1 && !gecerliEkran()->property("kagitKayiyor").toBool();
                      },
                      QStringLiteral("defter")};
            l << Evre{[panel] {
                          QQuickItem* p = panel();
                          const DefterModeli* m = p->property("model").value<DefterModeli*>();
                          for (int i = 0; i < m->rowCount(); ++i)
                              if (m->data(m->index(i), DefterModeli::DuzenlemeMetniRolu).toString() == NOT_DUZ)
                                  QMetaObject::invokeMethod(p, "notaGit", Q_ARG(QVariant, m->data(m->index(i), DefterModeli::NotAnahtariRolu)),
                                                            Q_ARG(QVariant, QVariant()));
                      },
                      [panel, kare = std::make_shared<int>(0)] {
                          QQuickItem* p = panel();
                          const QQuickItem* alan = p->window()->activeFocusItem();
                          if (!alan || alan->objectName() != QLatin1String("defterNotAlani")
                              || alan->property("text").toString() != NOT_DUZ)
                              return false;
                          // Altındaki vurgu notları da görünsün: sayfanın son vurgu notunun satırı görünüme alınır.
                          const DefterModeli* m = p->property("model").value<DefterModeli*>();
                          int son = -1;
                          for (int i = 0; i < m->rowCount(); ++i)
                              if (m->data(m->index(i), DefterModeli::RenkYuvasiRolu).toInt() >= 0)
                                  son = i;
                          if (QObject* liste = p->property("liste").value<QObject*>(); liste && son >= 0)
                              QMetaObject::invokeMethod(liste, "positionViewAtIndex", Q_ARG(int, son), Q_ARG(int, 4));   // Contain
                          return ++*kare >= 4;
                      },
                      QStringLiteral("sayfanın notları")};
            return l;
        }
        // Vurgu menüsü: notsuz (yuva 2) ya da notlu (yuva 4) vurguya basılır.
        const int yuva = ekran == QLatin1String("vurgu-menu") ? 2 : 4;
        const auto cubuk = [this] { return gecerliEkran()->findChild<QQuickItem*>(QStringLiteral("secimCubugu")); };
        l << Evre{nullptr,
                  [this, yuva, vurgu, gorunurYap, sayfaOgesi, cubuk] {
                      auto* d = qobject_cast<OkuyucuDenetleyici*>(okuyucu());
                      const std::optional<Isaret> i = vurgu(yuva);
                      const EkranSayfasi* s = d->sayfa(d->sira());
                      if (!i || !s)
                          return false;
                      const QList<QRectF> r = s->araliginDikdortgenleri(i->bas, i->son);
                      if (r.isEmpty() || !gorunurYap(r.first().y()))
                          return false;
                      QQuickItem* c = cubuk();
                      if (!c->property("acik").toBool() || c->property("isaretAnahtari").toString() != i->anahtar) {
                          QMetaObject::invokeMethod(gecerliEkran(), "isaretTiklandi", Q_ARG(QVariant, QVariant::fromValue(sayfaOgesi())),
                                                    Q_ARG(QVariant, i->anahtar), Q_ARG(QVariant, r.first()));
                          return false;
                      }
                      return c->opacity() >= 1;
                  },
                  QStringLiteral("vurgu menüsü")};
        if (ekran == QLatin1String("vurgu-sil-sorusu"))
            l << Evre{[cubuk] { QMetaObject::invokeMethod(cubuk(), "silIstendi"); },
                      [cubuk] {
                          const QQuickItem* c = cubuk();
                          return c->property("kip").toString() == QLatin1String("silSorusu") && c->opacity() >= 1;
                      },
                      QStringLiteral("silme sorusu")};
        return l;
    }
    // Görev 9, Not al (tasarım §5.2, §7.1, §7.3, §5.4). Okuma temaları KELAM_EKRAN_OKUMA_TEMASI ile.
    //   not-al-cubuk          s. 417'de bir cümlenin ortasından üç kelime seçili, çubukta "Not al"
    //   not-al-defter         aynısında Not al'a basılmış: Defter açık, yeni notun boş alanı odakta, cümle sonunda 📓
    //   not-isaretli-sayfa    s. 309: "Not al"ın notu metni boyamaz, cümle sonunda 📓 ("-ipucu": fare üstünde, notun ilk satırı)
    //   not-silme-onayi       s. 309'un notu Defter'de bütünüyle silinmiş: "Bu not silinsin mi?" (Evet / Hayır)
    //   notlar-not-duzenleme  Notlar'da s. 296'nın biçimli notu düzenleyicide (Defter'in yazı alanı)
    //   notlar-silme-onayi    Notlar'da s. 296'nın notunda Sil: "Bu not silinsin mi?" ("Not al" kaydı: bütünüyle gider; AA15)
    //   notlar-silme-onayi-vurgu  aynı pencere renkli vurgunun notunda: "Vurgu kalır." (fikstürün notları "Not al"
    //                         kaydıdır; pencere renkli vurgu sorusuyla açılır)
    //   not-arapca            s. 309'un Arapça satırına not: 📓 son harfin solunda (sağdan sola; kaydı değiştirir, en sonda)
    //   not-bolum-notu        s. 417'nin bölümüne bölüm notu, bölüm başı: 📓 başlığın son harfinin sağında (P42; kaydı
    //                         değiştirir, en sonda)
    if (ekran.startsWith(QLatin1String("not-")) || ekran.startsWith(QLatin1String("notlar-"))) {
        if (ekran.startsWith(QLatin1String("notlar-silme-onayi"))) {
            const bool vurgu = ekran.endsWith(QLatin1String("-vurgu"));
            return {kutuphane,
                    Evre{[this] { gezgin("ac", QStringLiteral("Notlar"), {{QStringLiteral("kitap"), SOZLER}}); },
                         [this] {
                             QQuickItem* e = gecerliEkran();
                             if (!e || e->objectName() != QLatin1String("notlarEkrani"))
                                 return false;
                             auto* m = qobject_cast<IsaretlerModeli*>(e->property("model").value<QObject*>());
                             if (!m || m->kitap() != SOZLER)
                                 return false;
                             for (int i = 0; i < m->sayi(); ++i)
                                 if (m->satir(i).value(QStringLiteral("yer")).toString().startsWith(QStringLiteral("s. 296"))) {
                                     if (m->secili() != i) {
                                         m->seciliAyarla(i);
                                         return false;
                                     }
                                     return m->baglam().value(QStringLiteral("hazir")).toBool();
                                 }
                             return false;
                         },
                         QStringLiteral("notlar (s. 296)")},
                    Evre{[this, vurgu] {
                             QQuickItem* e = gecerliEkran();
                             if (!vurgu) {
                                 QMetaObject::invokeMethod(e, "silIste");
                                 return;
                             }
                             const QVariantMap s = e->property("model").value<QObject*>()->property("seciliSatir").toMap();
                             QMetaObject::invokeMethod(e->property("silPenceresi").value<QObject*>(), "sor",
                                                       Q_ARG(QVariant, s.value(QStringLiteral("anahtar"))),
                                                       Q_ARG(QVariant, s.value(QStringLiteral("not"))), Q_ARG(QVariant, true));
                         },
                         [this] {
                             const QObject* d = gecerliEkran()->property("silPenceresi").value<QObject*>();
                             return d && d->property("opened").toBool() && d->property("opacity").toReal() >= 1.0;
                         },
                         QStringLiteral("silme sorusu")}};
        }
        if (ekran == QLatin1String("notlar-not-duzenleme")) {
            return {kutuphane,
                    Evre{[this] { gezgin("ac", QStringLiteral("Notlar"), {{QStringLiteral("kitap"), SOZLER}}); },
                         [this] {
                             QQuickItem* e = gecerliEkran();
                             if (!e || e->objectName() != QLatin1String("notlarEkrani"))
                                 return false;
                             auto* m = qobject_cast<IsaretlerModeli*>(e->property("model").value<QObject*>());
                             if (!m || m->kitap() != SOZLER)
                                 return false;
                             for (int i = 0; i < m->sayi(); ++i)
                                 if (m->satir(i).value(QStringLiteral("yer")).toString().startsWith(QStringLiteral("s. 296"))) {
                                     if (m->secili() != i) {
                                         m->seciliAyarla(i);
                                         return false;
                                     }
                                     return m->baglam().value(QStringLiteral("hazir")).toBool();
                                 }
                             return false;
                         },
                         QStringLiteral("notlar (s. 296)")},
                    Evre{[this] { QMetaObject::invokeMethod(gecerliEkran(), "notAc"); },
                         [this] {
                             const QObject* d = gecerliEkran()->property("notDuzenleyici").value<QObject*>();
                             return d && d->property("opened").toBool() && d->property("opacity").toReal() >= 1.0;
                         },
                         QStringLiteral("not düzenleyici")}};
        }
        const bool isaretli = ekran.startsWith(QLatin1String("not-isaretli")) || ekran == QLatin1String("not-silme-onayi")
                              || ekran == QLatin1String("not-arapca");
        const int no = isaretli ? NOT_SAYFASI : SOZLER_SAYFASI;
        const auto sayfaOgesi = [this] {
            QQuickItem* e = gecerliEkran();
            return e ? e->findChild<QQuickItem*>(QStringLiteral("tekSayfa")) : nullptr;
        };
        // Sayfanın y'si (öğe koordinatı) görünümün üst üçte birinde değilse kaydırılır; görünürse true.
        const auto gorunurYap = [this](qreal y) {
            QObject* o = okuyucu();
            const qreal ust = o->property("kaydirma").toReal(), boy = o->property("gorunumYuksekligi").toReal();
            if (y >= ust + 24 && y <= ust + boy * 0.6)
                return true;
            QMetaObject::invokeMethod(o, "kaydirmaAyarla", Q_ARG(qreal, std::max(0.0, y - boy * 0.3)));
            return false;
        };
        QList<Evre> l{kutuphane, okuma(SOZLER, [](QObject*) { return true; }),
                      Evre{[this, no] { QMetaObject::invokeMethod(okuyucu(), "basiliSayfayaGit", Q_ARG(int, no)); },
                           [this, no, sayfaOgesi] {
                               const QObject* o = okuyucu();
                               const QQuickItem* s = sayfaOgesi();
                               return o && o->property("hazir").toBool() && o->property("basiliNo").toInt() == no && s
                                      && s->property("dolu").toBool();
                           },
                           QStringLiteral("s. %1").arg(no)}};
        if (ekran == QLatin1String("not-bolum-notu")) {
            l << Evre{[this] {
                          if (QQuickWindow* w = gecerliEkran()->window()) {   // önceki ekrandan kalan fare uzaklaşır
                              const QPointF yer(4, 4);
                              QMouseEvent olay(QEvent::MouseMove, yer, w->mapToGlobal(yer), Qt::NoButton, Qt::NoButton,
                                               Qt::NoModifier);
                              QCoreApplication::sendEvent(w, &olay);
                          }
                          auto* d = qobject_cast<OkuyucuDenetleyici*>(okuyucu());
                          const OkunanBolumP v = d ? d->okunanBolum(d->bolum()) : nullptr;
                          if (!v)
                              return;
                          const Bolum& b = *v->bolum;
                          IsaretPlani p;
                          p.eklenen << yeniBolumNotu(b, SOZLER, 0, 0, int(b.sayfalar.size()),
                                                     QStringLiteral("Bölümün özeti: ana fikirler ve sorular"),
                                                     QDateTime::currentMSecsSinceEpoch());
                          IsaretVekili::ornek()->planUygula(p);
                          d->bolumBasinaGit();
                      },
                      [this, sayfaOgesi] {
                          const QObject* o = okuyucu();
                          if (!o || !o->property("hazir").toBool())
                              return false;
                          for (const QVariant& x : sayfaOgesi()->property("notIsaretleri").toList())
                              if (x.toMap().value(QStringLiteral("metin")).toString().startsWith(QStringLiteral("Bölümün")))
                                  return true;
                          return false;
                      },
                      QStringLiteral("bölüm notu")};
            return l;
        }
        if (ekran == QLatin1String("not-arapca")) {
            // s. 309'un ilk Arapça satırına "Not al" notu (düzeltme turu 1, I2: sağdan sola satırda 📓 son harfin solunda).
            // Kaydı değiştirir: listenin sonunda.
            l << Evre{[this] {
                          // Önceki ekrandan kalan fare (ipucu) uzaklaşır.
                          if (QQuickWindow* w = gecerliEkran()->window()) {
                              const QPointF yer(4, 4);
                              QMouseEvent olay(QEvent::MouseMove, yer, w->mapToGlobal(yer), Qt::NoButton, Qt::NoButton,
                                               Qt::NoModifier);
                              QCoreApplication::sendEvent(w, &olay);
                          }
                          auto* d = qobject_cast<OkuyucuDenetleyici*>(okuyucu());
                          const OkunanBolumP v = d ? d->okunanBolum(d->bolum()) : nullptr;
                          const EkranSayfasi* s = d ? d->sayfa(d->sira()) : nullptr;
                          if (!v || !s)
                              return;
                          const Bolum& b = *v->bolum;
                          for (const Blok& bl : b.sayfalar.value(s->basiliSira).bloklar)
                              if (bl.tur == BlokTuru::Arapca && bl.son() - bl.bas() > 20) {
                                  const int bas = bl.bas() + 2, son = bl.bas() + 10;
                                  Isaret i = notAlTaslagi(b, SOZLER, bas, son, anytype::cumleSonu(b, son), s->basiliSira,
                                                          int(b.sayfalar.size()), QDateTime::currentMSecsSinceEpoch());
                                  i.notMetni = QStringLiteral("Arapça ibarenin notu");
                                  IsaretPlani p;
                                  p.eklenen << i;
                                  IsaretVekili::ornek()->planUygula(p);
                                  return;
                              }
                      },
                      [this, sayfaOgesi] {
                          const QObject* o = okuyucu();
                          return o && o->property("hazir").toBool() && sayfaOgesi()->property("notIsaretleri").toList().size() >= 2;
                      },
                      QStringLiteral("Arapça not")};
        }
        if (isaretli) {
            // 📓 görünür (gerekirse kaydırılır); "-ipucu": fare üstünde.
            l << Evre{nullptr,
                      [ekran, sayfaOgesi, gorunurYap] {
                          QQuickItem* s = sayfaOgesi();
                          const QVariantList n = s->property("notIsaretleri").toList();
                          if (n.isEmpty())
                              return false;
                          // "not-arapca": Arapça satırdaki işaret (son eklenen; noktası en büyük olmayabilir: anahtarla).
                          QVariantMap hedef = n.first().toMap();
                          if (ekran == QLatin1String("not-arapca")) {
                              hedef = {};
                              for (const QVariant& x : n)
                                  if (x.toMap().value(QStringLiteral("metin")).toString().startsWith(QStringLiteral("Arapça")))
                                      hedef = x.toMap();
                              if (hedef.isEmpty())
                                  return false;
                          }
                          if (!gorunurYap(hedef.value(QStringLiteral("kutu")).toRectF().y()))
                              return false;
                          if (!ekran.endsWith(QLatin1String("-ipucu")))
                              return true;
                          QQuickItem* isaret = gorselOge(s, QStringLiteral("defterIsareti"));
                          if (!isaret)
                              return false;
                          const QObject* ipucu = isaret->findChild<QObject*>(QStringLiteral("defterIsaretiIpucu"));
                          if (ipucu && ipucu->property("opened").toBool())
                              return true;
                          QQuickWindow* w = isaret->window();
                          const QPointF yer = isaret->mapToScene(QPointF(isaret->width() / 2, isaret->height() / 2));
                          QMouseEvent olay(QEvent::MouseMove, yer, w->mapToGlobal(yer), Qt::NoButton, Qt::NoButton, Qt::NoModifier);
                          QCoreApplication::sendEvent(w, &olay);
                          return false;
                      },
                      QStringLiteral("📓 (%1)").arg(ekran)};
            if (ekran != QLatin1String("not-silme-onayi"))
                return l;
            // Defter s. 309'un notunda; yazısı bütünüyle silinmiş, soru açık.
            const auto panel = [this] { return gecerliEkran()->findChild<QQuickItem*>(QStringLiteral("defterPaneli")); };
            l << Evre{[this] { QMetaObject::invokeMethod(gecerliEkran(), "defteriDegistir"); },
                      [this, panel] {
                          const QQuickItem* p = panel();
                          const DefterModeli* m = p ? p->property("model").value<DefterModeli*>() : nullptr;
                          return m && m->hazir() && p->opacity() >= 1 && !gecerliEkran()->property("kagitKayiyor").toBool();
                      },
                      QStringLiteral("defter")};
            l << Evre{[panel] {
                          QQuickItem* p = panel();
                          const DefterModeli* m = p->property("model").value<DefterModeli*>();
                          for (int i = 0; i < m->rowCount(); ++i)
                              if (m->data(m->index(i), DefterModeli::SozRolu).toString().startsWith(QStringLiteral("Herşey çok")))
                                  QMetaObject::invokeMethod(p, "notaGit", Q_ARG(QVariant, m->data(m->index(i), DefterModeli::NotAnahtariRolu)),
                                                            Q_ARG(QVariant, QVariant()));
                      },
                      [panel] {
                          QQuickItem* p = panel();
                          QQuickItem* alan = p->window()->activeFocusItem();
                          if (!alan || alan->objectName() != QLatin1String("defterNotAlani"))
                              return false;
                          if (!alan->property("text").toString().isEmpty()) {
                              alan->setProperty("text", QString());
                              return false;
                          }
                          const QQuickItem* soru = gorselOge(alan->parentItem(), QStringLiteral("silmeSorusu"));
                          return soru && soru->isVisible();
                      },
                      QStringLiteral("silme sorusu")};
            return l;
        }
        // s. 417: bir cümlenin ortasından üç kelime (sayfanın görünen ilk üçte birinde) seçilir, çubuk açılır.
        l << Evre{[this, sayfaOgesi] {
                      auto* d = qobject_cast<OkuyucuDenetleyici*>(okuyucu());
                      const EkranSayfasi* s = d ? d->sayfa(d->sira()) : nullptr;
                      const OkunanBolumP v = d ? d->okunanBolum(d->bolum()) : nullptr;
                      if (!s || !v)
                          return;
                      const QString& m = v->bolum->metin;
                      int p = m.indexOf(QStringLiteral(". "), s->hamBas + (s->hamSon - s->hamBas) / 8);
                      static const QRegularExpression kelime(QStringLiteral("[\\p{L}\\p{M}]{3,}"));
                      QList<std::pair<int, int>> k;
                      for (auto it = kelime.globalMatch(m, p + 2); it.hasNext() && k.size() < 5;)
                          if (const auto x = it.next(); x.capturedStart() < s->hamSon)
                              k.append({int(x.capturedStart()), int(x.capturedEnd())});
                      if (k.size() < 5)
                          return;
                      d->secimAyarla(d->bolum(), k[2].first, k[4].second);
                  },
                  [this, sayfaOgesi, gorunurYap] {
                      auto* d = qobject_cast<OkuyucuDenetleyici*>(okuyucu());
                      const QRectF sinir = d->secim().value(QStringLiteral("sinir")).toRectF();
                      if (sinir.isNull() || !gorunurYap(sinir.y()))
                          return false;
                      const QQuickItem* cubuk = gecerliEkran()->findChild<QQuickItem*>(QStringLiteral("secimCubugu"));
                      if (!cubuk->property("acik").toBool()) {
                          QMetaObject::invokeMethod(gecerliEkran(), "secimBitti", Q_ARG(QVariant, QVariant::fromValue(sayfaOgesi())),
                                                    Q_ARG(QVariant, sinir));
                          return false;
                      }
                      return cubuk->opacity() >= 1;
                  },
                  QStringLiteral("seçim çubuğu")};
        if (ekran == QLatin1String("not-al-cubuk"))
            return l;
        l << Evre{[this] { QMetaObject::invokeMethod(gecerliEkran(), "notAl", Q_ARG(QVariant, QString())); },
                  [this, sayfaOgesi] {
                      const QQuickItem* e = gecerliEkran();
                      const QQuickItem* p = e->findChild<QQuickItem*>(QStringLiteral("defterPaneli"));
                      const QQuickItem* alan = e->window()->activeFocusItem();
                      return p && p->opacity() >= 1 && !e->property("kagitKayiyor").toBool() && alan
                             && alan->objectName() == QLatin1String("defterNotAlani")
                             && !sayfaOgesi()->property("notIsaretleri").toList().isEmpty();
                  },
                  QStringLiteral("Not al")};
        return l;
    }
    // Defter paneli (Anytype Aşama 1 Task 8): notlu Sözler (bölümler kapalı / açık, yazarken, `/` menüsü, salt okunur not) ve
    // notsuz Lem'alar. Okuma temaları KELAM_EKRAN_OKUMA_TEMASI ile.
    if (ekran.startsWith(QLatin1String("defter"))) {
        const bool bos = ekran == QLatin1String("defter-bos");
        // Çift sayfa: Defter açıkken yalnız panelin solundaki alana sığarsa (Okuma.qml `genis`, P25).
        const bool cift = ekran.endsWith(QLatin1String("-cift"));
        const bool onceki = ekran.startsWith(QLatin1String("defter-onceki"));
        const auto panel = [this] {
            const QQuickItem* e = gecerliEkran();
            return e ? e->findChild<QQuickItem*>(QStringLiteral("defterPaneli")) : nullptr;
        };
        const auto model = [panel] {
            const QQuickItem* p = panel();
            return p ? p->property("model").value<DefterModeli*>() : nullptr;
        };
        QList<Evre> l{kutuphane, okuma(bos ? LEMALAR : SOZLER,
                                [this, cift](QObject* o) {
                                    // Çift sayfa yalnız geniş pencerede (Okuma.qml `genis`).
                                    return !cift || o->property("hazir").toBool();
                                }),
                      Evre{[this] { QMetaObject::invokeMethod(gecerliEkran(), "defteriDegistir"); },
                           [this, panel, model] {
                               const DefterModeli* m = model();
                               const QObject* o = okuyucu();
                               return m && m->hazir() && panel()->opacity() >= 1 && o && o->property("hazir").toBool()
                                      && !gecerliEkran()->property("kagitKayiyor").toBool();
                           },
                           QStringLiteral("defter")}};
        if (bos || ekran == QLatin1String("defter-cift") || ekran == QLatin1String("defter"))
            return l;
        if (onceki || ekran.startsWith(QLatin1String("defter-cihazlar"))) {
            // Sürümlü not (gerçek çakışma) ya da telefonun notu görünür; "-acik" ve "-cift": işaretinin balonu açık; "-ipucu":
            // fare işaretin üstünde, kimin ne zaman yazdığı ipucunda; "-devam": fare kartın üstünde, alt kenarda boş devamın
            // "Devamını yaz…" ipucu (8c düzeltme turu 3, G2').
            const auto aranan = [onceki](const auto& deger) {
                return onceki ? !deger(DefterModeli::OncekilerRolu, "oncekiler").toList().isEmpty()
                              : deger(DefterModeli::IsaretMetniRolu, "isaretMetni").toString().startsWith(QLatin1String("Telefon"));
            };
            const auto satiraGit = [panel, aranan, ekran] {
                QQuickItem* p = panel();
                const DefterModeli* m = p->property("model").value<DefterModeli*>();
                for (int i = 0; i < m->rowCount(); ++i)
                    if (aranan([m, i](int rol, const char*) { return m->data(m->index(i), rol); })) {
                        // Odak okumaya döner: alanın odak çerçevesi görüntüye girmez.
                        QMetaObject::invokeMethod(p, "notaGit", Q_ARG(QVariant, m->data(m->index(i), DefterModeli::NotAnahtariRolu)),
                            Q_ARG(QVariant, QVariant()));
                        QMetaObject::invokeMethod(p, "odagiBirak");
                        // "-devam": kart listenin ortasında (alt solmanın dışında; ipucunun olağan görünüşü).
                        if (ekran.endsWith(QLatin1String("-devam")))
                            if (QObject* liste = p->property("liste").value<QObject*>())
                                QMetaObject::invokeMethod(liste, "positionViewAtIndex", Q_ARG(int, i), Q_ARG(int, 1));
                        return;
                    }
            };
            l << Evre{satiraGit,
                      [ekran, panel, aranan] {
                          // Delegeler QObject çocuğu değil, yalnız görsel çocuktur: öğe ağacında aranır.
                          std::function<QQuickItem*(QQuickItem*, const QString&)> bul = [&bul](QQuickItem* k, const QString& ad) -> QQuickItem* {
                              if (k->objectName() == ad)
                                  return k;
                              for (QQuickItem* c : k->childItems())
                                  if (QQuickItem* b = bul(c, ad))
                                      return b;
                              return nullptr;
                          };
                          std::function<QQuickItem*(QQuickItem*)> satir = [&](QQuickItem* k) -> QQuickItem* {
                              if (k->property("grupSonu").isValid()
                                  && aranan([k](int, const char* ad) { return k->property(ad); }))
                                  return k;
                              for (QQuickItem* c : k->childItems())
                                  if (QQuickItem* b = satir(c))
                                      return b;
                              return nullptr;
                          };
                          QQuickItem* s = satir(panel());
                          QQuickItem* isaret = s ? bul(s, QStringLiteral("notIsareti")) : nullptr;
                          if (!isaret || !isaret->isVisible())
                              return false;
                          // Fare olayı pencereden dağıtılır (QTest::mouseMove gibi): hover öğelere oradan gider.
                          const auto fareyiGetir = [](QQuickItem* oge, QPointF yerel) {
                              QQuickWindow* w = oge->window();
                              const QPointF yer = oge->mapToScene(yerel);
                              QMouseEvent olay(QEvent::MouseMove, yer, w->mapToGlobal(yer), Qt::NoButton, Qt::NoButton,
                                  Qt::NoModifier);
                              QCoreApplication::sendEvent(w, &olay);
                          };
                          if (ekran.endsWith(QLatin1String("-devam"))) {
                              std::function<bool(QQuickItem*)> gorunur = [&](QQuickItem* k) {
                                  if (k->objectName() == QLatin1String("devamIpucu") && k->isVisible())
                                      return true;
                                  for (QQuickItem* c : k->childItems())
                                      if (gorunur(c))
                                          return true;
                                  return false;
                              };
                              // Kartın sol üstü: işaretten uzak (önceki ekrandan kalan fare işaretin ipucunu açık tutmasın).
                              fareyiGetir(s, QPointF(30, 12));
                              const QObject* isaretIpucu = isaret->findChild<QObject*>(QStringLiteral("notIsaretiIpucu"));
                              return gorunur(panel()) && !(isaretIpucu && isaretIpucu->property("visible").toBool());
                          }
                          if (ekran.endsWith(QLatin1String("-ipucu"))) {
                              const QObject* ipucu = isaret->findChild<QObject*>(QStringLiteral("notIsaretiIpucu"));
                              if (ipucu && ipucu->property("opened").toBool())
                                  return true;
                              fareyiGetir(isaret, QPointF(isaret->width() / 2, isaret->height() / 2));   // işaretin ortası
                              return false;
                          }
                          if (!ekran.endsWith(QLatin1String("-acik")) && !ekran.endsWith(QLatin1String("-cift")))
                              return true;
                          const QObject* balon = panel()->findChild<QObject*>(QStringLiteral("notBilgisi"));
                          if (balon && balon->property("opened").toBool())
                              return true;
                          if (balon && !balon->property("visible").toBool())
                              QMetaObject::invokeMethod(isaret, "click");
                          return false;
                      },
                      QStringLiteral("defter (%1)").arg(ekran)};
            return l;
        }
        if (ekran == QLatin1String("defter-dipnot") || ekran == QLatin1String("defter-vurgu")) {
            // Bütün bölümler açılır; "-dipnot": dipnot işareti olan ilk metin parçası listenin başında, işaretine basılır
            // (pencere sayfadaki gibi: numara başlıkta); "-vurgu": vurgulu ilk metin parçası listenin başında (koyu temada
            // KELAM_EKRAN_OKUMA_TEMASI=2: zemin sayfadaki dolguyla aynı).
            const QString aranan = ekran == QLatin1String("defter-dipnot") ? QStringLiteral("href=\"dipnot:")
                                                                          : QStringLiteral("background-color:");
            l << Evre{[panel, model, aranan] {
                          DefterModeli* m = model();
                          for (int i = m->rowCount() - 1; i >= 0; --i)   // sondan: açılan satırlar öncekilerin yerini kaydırmaz
                              if (m->data(m->index(i), DefterModeli::TurRolu) == QLatin1String("bolum")
                                  && !m->data(m->index(i), DefterModeli::AcikRolu).toBool())
                                  m->acKapa(i);
                          for (int i = 0; i < m->rowCount(); ++i)
                              if (m->data(m->index(i), DefterModeli::TurRolu) == QLatin1String("metin")
                                  && m->data(m->index(i), DefterModeli::HtmlRolu).toString().contains(aranan)) {
                                  if (QObject* liste = panel()->property("liste").value<QObject*>())   // ListView.Beginning
                                      QMetaObject::invokeMethod(liste, "positionViewAtIndex", Q_ARG(int, i), Q_ARG(int, 0));
                                  return;
                              }
                      },
                      [this, panel, ekran] {
                          QQuickItem* p = panel();
                          if (!p)
                              return false;
                          // Panelin içinde görünen kitap metinleri (delegeler yalnız görsel çocuk: öğe ağacında aranır).
                          QList<QQuickItem*> metinler;
                          std::function<void(QQuickItem*)> topla = [&](QQuickItem* k) {
                              if (k->objectName() == QLatin1String("defterMetinYazisi") && k->isVisible())
                                  metinler << k;
                              for (QQuickItem* c : k->childItems())
                                  topla(c);
                          };
                          topla(p);
                          const QRectF alan = p->mapRectToScene(QRectF(0, 80, p->width(), p->height() - 160));
                          QObject* liste = p->property("liste").value<QObject*>();
                          if (ekran == QLatin1String("defter-vurgu")) {
                              // İlk vurgulu parçanın satırı alanın içinde mi; değilse alanın ortasına kaydırılır (uzun
                              // parçaların boyu kurulunca değişir).
                              for (QQuickItem* k : std::as_const(metinler)) {
                                  const auto* qd = k->property("textDocument").value<QQuickTextDocument*>();
                                  const QTextDocument* d = qd ? qd->textDocument() : nullptr;
                                  if (!d)
                                      continue;
                                  for (QTextBlock b = d->begin(); b.isValid(); b = b.next())
                                      for (auto f = b.begin(); !f.atEnd(); ++f) {
                                          if (f.fragment().charFormat().background().style() == Qt::NoBrush || !b.layout())
                                              continue;
                                          const QTextLine satir = b.layout()->lineForTextPosition(f.fragment().position() - b.position());
                                          const qreal y = k->property("topPadding").toReal() + b.layout()->position().y()
                                                          + (satir.isValid() ? satir.y() : 0);
                                          const QPointF yer = k->mapToScene(QPointF(0, y));
                                          if (yer.y() >= alan.top() && yer.y() <= alan.center().y())
                                              return true;
                                          if (liste)
                                              liste->setProperty("contentY", liste->property("contentY").toReal() + yer.y()
                                                                                 - alan.top() - 40);
                                          return false;
                                      }
                              }
                              return false;
                          }
                          const QObject* pencere = gecerliEkran()->findChild<QObject*>(QStringLiteral("dipnotPenceresi"));
                          if (!pencere)
                              return false;
                          if (pencere->property("opened").toBool())
                              return true;
                          if (pencere->property("visible").toBool())
                              return false;   // açılıyor
                          for (QQuickItem* k : std::as_const(metinler))
                              for (qreal y = 4; y < k->height(); y += 3)
                                  for (qreal x = 2; x < k->width(); x += 2) {
                                      const QPointF yer = k->mapToScene(QPointF(x, y));
                                      if (!alan.contains(yer))
                                          continue;
                                      QString adres;
                                      QMetaObject::invokeMethod(k, "linkAt", Q_RETURN_ARG(QString, adres), Q_ARG(qreal, x),
                                                                Q_ARG(qreal, y));
                                      if (!adres.startsWith(QLatin1String("dipnot:")))
                                          continue;
                                      QQuickWindow* w = k->window();
                                      const QPointF s = k->mapToScene(QPointF(x + 2, y));
                                      for (const QEvent::Type t : {QEvent::MouseButtonPress, QEvent::MouseButtonRelease}) {
                                          QMouseEvent olay(t, s, w->mapToGlobal(s), Qt::LeftButton,
                                                           t == QEvent::MouseButtonPress ? Qt::LeftButton : Qt::NoButton,
                                                           Qt::NoModifier);
                                          QCoreApplication::sendEvent(w, &olay);
                                      }
                                      return false;
                                  }
                          // Görünen kısımda işaret yok (uzun parça ortalanır): ilk işaret alanın ortasına kaydırılır.
                          for (QQuickItem* k : std::as_const(metinler))
                              for (qreal y = 4; y < k->height(); y += 3)
                                  for (qreal x = 2; x < k->width(); x += 2) {
                                      QString adres;
                                      QMetaObject::invokeMethod(k, "linkAt", Q_RETURN_ARG(QString, adres), Q_ARG(qreal, x),
                                                                Q_ARG(qreal, y));
                                      if (!adres.startsWith(QLatin1String("dipnot:")) || !liste)
                                          continue;
                                      const qreal fark = k->mapToScene(QPointF(x, y)).y() - alan.center().y();
                                      liste->setProperty("contentY", liste->property("contentY").toReal() + fark);
                                      return false;
                                  }
                          return false;
                      },
                      QStringLiteral("defter (%1)").arg(ekran)};
            return l;
        }
        l << Evre{[ekran, panel, model] {
                      DefterModeli* m = model();
                      const auto rol = [m](int i, int r) { return m->data(m->index(i), r); };
                      const bool saltOkunur = ekran == QLatin1String("defter-salt-okunur");
                      if (ekran == QLatin1String("defter-acik")) {
                          for (int i = 0; i < m->rowCount(); ++i)
                              if (rol(i, DefterModeli::TurRolu) == QLatin1String("bolum")) {
                                  m->acKapa(i);
                                  break;
                              }
                          return;
                      }
                      for (int i = 0; i < m->rowCount(); ++i) {
                          const QString n = rol(i, DefterModeli::NotAnahtariRolu).toString();
                          if (n.isEmpty() || rol(i, DefterModeli::SaltOkunurRolu).toBool() != saltOkunur)
                              continue;
                          QMetaObject::invokeMethod(panel(), "notaGit", Q_ARG(QVariant, n), Q_ARG(QVariant, QVariant()));
                          if (saltOkunur)
                              return;
                          QQuickItem* alan = panel()->window()->activeFocusItem();
                          if (!alan || alan->objectName() != QLatin1String("defterNotAlani"))
                              return;
                          alan->setProperty("text", QStringLiteral("# Temsil\nBu temsili **ezberle**; *iki asker* kıssasıyla karşılaştır.\n"
                                                                   "- Nefis, talimsiz asker\n- Kalp, vazifesini bilen asker\n"
                                                                   "[x] Derste okundu\n[ ] Ders halkasında sor\n")
                                                       + (ekran == QLatin1String("defter-menu") ? QStringLiteral("/") : QString()));
                          alan->setProperty("cursorPosition", alan->property("length"));
                          return;
                      }
                  },
                  [ekran, panel] {
                      const QQuickItem* p = panel();
                      const QQuickItem* alan = p ? p->window()->activeFocusItem() : nullptr;
                      if (ekran == QLatin1String("defter-acik"))
                          return p != nullptr;
                      if (!alan || alan->objectName() != (ekran == QLatin1String("defter-salt-okunur")
                                                              ? QLatin1String("defterNotOkunur") : QLatin1String("defterNotAlani")))
                          return false;
                      return ekran != QLatin1String("defter-menu") || alan->parentItem()->property("menuAcik").toBool();
                  },
                  QStringLiteral("defter (%1)").arg(ekran)};
        return l;
    }
    if (ekran == QLatin1String("okuma-kaydirilmis")) {
        // s. 417'den sonraki ilk uzun (görünümün 1.4 katı) basılı sayfa, %45 kaydırılmış. Hazırlık denetimi ilerletir:
        // sayfa kısaysa çevirir, uzunsa bir kez kaydırır (yoklama her 100 ms).
        // Açık temada kaydırılan sayfa kapanışta kaydedilir: koyu tema aynı yerden başlasın diye önce s. 417'ye gidilir.
        return {kutuphane, okuma(SOZLER, [](QObject*) { return true; }),
                Evre{[this] {
                         if (QObject* o = okuyucu())
                             QMetaObject::invokeMethod(o, "basiliSayfayaGit", Q_ARG(int, SOZLER_SAYFASI));
                     },
                     [this] {
                         QObject* o = okuyucu();
                         if (!o || !o->property("hazir").toBool() || !o->property("kaydirmali").toBool())
                             return false;
                         const qreal icerik = o->property("icerikYuksekligi").toReal();
                         const qreal gorunum = o->property("gorunumYuksekligi").toReal();
                         if (icerik < gorunum * 1.4) {
                             QMetaObject::invokeMethod(o, "sonraki");
                             return false;
                         }
                         if (o->property("kaydirma").toReal() <= 0) {
                             QMetaObject::invokeMethod(o, "kaydirmaAyarla", Q_ARG(qreal, (icerik - gorunum) * 0.45));
                             return false;
                         }
                         return true;
                     },
                     QStringLiteral("kaydırılmış uzun sayfa")}};
    }
    if (ekran == QLatin1String("cift-sayfa"))
        return {kutuphane, okuma(MEKTUBAT, ciftM328)};
    if (ekran == QLatin1String("icindekiler"))
        return {kutuphane,
                okuma(LEMALAR, [](QObject* o) { return o->property("basiliNo").toInt() == LEMALAR_SAYFASI; }),
                Evre{[this] {
                         QObject* o = okuyucu();
                         gezgin("ac", QStringLiteral("Icindekiler"),
                                {{QStringLiteral("denetleyici"), QVariant::fromValue(o)}});
                     },
                     ekranAdi("icindekilerEkrani"), QStringLiteral("içindekiler")}};
    if (ekran == QLatin1String("arama"))
        return {kutuphane,
                Evre{[this] { gezgin("ac", QStringLiteral("Arama"), {{QStringLiteral("sorgu"), QStringLiteral("hikmet")}}); },
                     [this] {
                         const QQuickItem* e = gecerliEkran();
                         if (!e || e->objectName() != QLatin1String("aramaEkrani"))
                             return false;
                         const QObject* m = e->findChild<QObject*>(QStringLiteral("aramaModeli"));
                         return m && m->property("hazir").toBool() && !m->property("mesgul").toBool()
                                && m->property("toplam").toInt() > 0
                                && m->property("kapsam").toString() == QLatin1String("tumu");
                     },
                     QStringLiteral("arama")}};
    if (ekran == QLatin1String("ayarlar") || ekran == QLatin1String("ayarlar-solma"))
        return {kutuphane, Evre{[this] { gezgin("ac", QStringLiteral("AyarlarEkrani")); },
                                [this] {
                                    const QQuickItem* e = gecerliEkran();
                                    return e && e->objectName() == QLatin1String("ayarlarEkrani")
                                           && e->property("sekme").toString() == QLatin1String("gorunum");
                                },
                                QStringLiteral("ayarlar")}};
    // Ayarlar › Eşitleme (Bağlantı ve Sorumlunla paylaşım, Task 14).
    const Evre esitlemeEvresi{[this] {
                                  gezgin("ac", QStringLiteral("AyarlarEkrani"),
                                         {{QStringLiteral("sekme"), QStringLiteral("esitleme")}});
                              },
                              [this] {
                                  const QQuickItem* e = gecerliEkran();
                                  return e && e->objectName() == QLatin1String("ayarlarEkrani")
                                         && e->property("sekme").toString() == QLatin1String("esitleme")
                                         && e->findChild<QObject*>(QStringLiteral("paylasimPaneli"));
                              },
                              QStringLiteral("ayarlar › eşitleme")};
    if (ekran == QLatin1String("ayarlar-esitleme"))
        return {kutuphane, esitlemeEvresi};
    // Kitaplarım paneli (kitap ekleme onayı varken) ve geri çekme sorusu.
    if (ekran == QLatin1String("ayarlar-kitaplarim") || ekran == QLatin1String("ayarlar-kitap-onayi")) {
        Evre e = esitlemeEvresi;
        e.yap = [yap = e.yap] {
            KitapVekili::ornek()->sinamaDurumu(KitapVekili::SinamaDurumu{
                true, {}, {{QStringLiteral("kabul"), true}, {QStringLiteral("kullanim"), qint64(348) << 20},
                           {QStringLiteral("kota"), qint64(5) << 30}},
                {}, {}, {}});
            yap();
        };
        e.hazir = [this, hazir = e.hazir] {
            if (!hazir())
                return false;
            const auto* p = gecerliEkran()->findChild<QQuickItem*>(QStringLiteral("kitaplarimPaneli"));
            return p && p->isVisible();
        };
        if (ekran == QLatin1String("ayarlar-kitaplarim"))
            return {kutuphane, e};
        return {kutuphane, e,
                Evre{[this] {
                         if (QObject* p = gecerliEkran()->findChild<QObject*>(QStringLiteral("geriCekPenceresi")))
                             QMetaObject::invokeMethod(p, "open");
                     },
                     [this] {
                         const QObject* p = gecerliEkran()->findChild<QObject*>(QStringLiteral("geriCekPenceresi"));
                         return p && p->property("opened").toBool() && p->property("opacity").toReal() >= 1.0;
                     },
                     QStringLiteral("geri çekme sorusu")}};
    }
    if (ekran.startsWith(QLatin1String("ayarlar-sunum-"))) {
        const QString hal = ekran.mid(int(qstrlen("ayarlar-sunum-")));
        Evre e = esitlemeEvresi;
        e.yap = [yap = e.yap, hal] {
            if (hal == u"acik")   // Kitaplarım paneli de var
                KitapVekili::ornek()->sinamaDurumu(KitapVekili::SinamaDurumu{
                    true, {}, {{QStringLiteral("kabul"), true}, {QStringLiteral("kullanim"), qint64(348) << 20},
                               {QStringLiteral("kota"), qint64(5) << 30}},
                    {}, {}, {}});
            yap();
        };
        e.hazir = [this, hazir = e.hazir, hal] {
            if (!hazir())
                return false;
            auto* bolum = gecerliEkran()->findChild<QQuickItem*>(QStringLiteral("esitlemeBolumu"));
            auto* icerik = gecerliEkran()->findChild<QQuickItem*>(QStringLiteral("ayarIcerigi"));
            const auto* panel = gecerliEkran()->findChild<QQuickItem*>(QStringLiteral("sunumPaneli"));
            if (!bolum || !icerik || !panel)
                return false;
            if (!panel->isVisible()) {
                bolum->setProperty("durum", QVariantMap{{QStringLiteral("acik"), hal != u"pasif"},
                                                        {QStringLiteral("son"), QDateTime::currentMSecsSinceEpoch()}});
                bolum->setProperty("sunum", QVariantMap{{QStringLiteral("gorunur"), true},
                                                        {QStringLiteral("acik"), hal == u"acik"},
                                                        {QStringLiteral("kapaniyor"), hal == u"bekliyor"},
                                                        {QStringLiteral("ad"), QStringLiteral("Ayşe")}});
                return false;
            }
            const qreal son = std::max(0.0, icerik->property("contentHeight").toReal() - icerik->height());
            if (qAbs(icerik->property("contentY").toReal() - son) > 0.5) {
                icerik->setProperty("contentY", son);
                return false;
            }
            return true;
        };
        if (hal != u"izni")
            return {kutuphane, e};
        return {kutuphane, e,
                Evre{[this] {
                         if (QObject* p = gecerliEkran()->findChild<QObject*>(QStringLiteral("sunumPenceresi")))
                             QMetaObject::invokeMethod(p, "ac", Q_ARG(QVariant, false), Q_ARG(QVariant, QStringLiteral("Ayşe")));
                     },
                     [this] {
                         const QObject* p = gecerliEkran()->findChild<QObject*>(QStringLiteral("sunumPenceresi"));
                         return p && p->property("opened").toBool() && p->property("opacity").toReal() >= 1.0;
                     },
                     QStringLiteral("sunum izni")}};
    }
    // Bağlantı dosyası satırı (masaüstü 6): durum satırı kipe uyunca.
    if (ekran == QLatin1String("ayarlar-baglanti-yok") || ekran == QLatin1String("ayarlar-baglanti-var")
        || ekran == QLatin1String("ayarlar-sunucu-farkli")) {
        Evre e = esitlemeEvresi;
        const bool farkli = ekran == QLatin1String("ayarlar-sunucu-farkli");
        const QString beklenen = ekran.endsWith(QLatin1String("-yok")) ? QStringLiteral("Yüklü değil")
                                 : farkli                              ? QStringLiteral("Yüklü · 100.64.0.1")
                                                                       : QStringLiteral("Yüklü · 127.0.0.1");
        e.hazir = [this, hazir = e.hazir, beklenen, farkli] {
            if (!hazir())
                return false;
            const QObject* d = gecerliEkran()->findChild<QObject*>(QStringLiteral("baglantiDosyasiDurumu"));
            const QObject* ipucu = gecerliEkran()->findChild<QObject*>(QStringLiteral("sunucuFarkliSatiri"));
            return d && ipucu && d->property("text").toString() == beklenen
                   && ipucu->property("visible").toBool() == farkli;
        };
        return {kutuphane, e};
    }
    // Bir soru penceresi (IletiPenceresi) iki temada: Ayarlar › Eşitleme'de "Çıkış yapılsın mı?". Kütüphaneye dönüş
    // (sonraki adımın ilk evreleri) ekranı ve pencereyi kapatır.
    if (ekran == QLatin1String("cikis-sorusu"))
        return {kutuphane, esitlemeEvresi,
                Evre{[this] {
                         if (QQuickItem* e = gecerliEkran())
                             if (QObject* p = e->findChild<QObject*>(QStringLiteral("cikisPenceresi")))
                                 QMetaObject::invokeMethod(p, "open");
                     },
                     [this] {
                         const QQuickItem* e = gecerliEkran();
                         const QObject* p = e ? e->findChild<QObject*>(QStringLiteral("cikisPenceresi")) : nullptr;
                         return p && p->property("opened").toBool() && p->property("opacity").toReal() >= 1.0;
                     },
                     QStringLiteral("çıkış sorusu")}};
    // Bir kerelik hesap bildirimi (Task 14), plan bildirimini de görmemiş kurulumdaki gibi (sürüm 0: plan paragrafı
    // da), kütüphanenin üstünde. Sonraki ekranın ilk evresi sürümü yazınca kendiliğinden kapanır (yanıt sayılmaz).
    // hesap-bildirimi-surum1: plan bildirimini görmüş kurulum (sürüm 1): plan paragrafı yok.
    if (ekran == QLatin1String("hesap-bildirimi") || ekran == QLatin1String("hesap-bildirimi-surum1"))
        return {kutuphane, Evre{[surum = ekran == QLatin1String("hesap-bildirimi") ? 0 : 1] {
                                    Ayarlar::ornek()->hesapOnaySurumuAyarla(surum);
                                },
                                [this] {
                                    const QObject* p = pencere_->findChild<QObject*>(QStringLiteral("hesapOnayPenceresi"));
                                    return p && p->property("opened").toBool()
                                           && p->property("opacity").toReal() >= 1.0;
                                },
                                QStringLiteral("hesap bildirimi")}};
    if (ekran == QLatin1String("sozluk-bildirimi"))   // sürüm 1'i onaylamış kurulum
        return {kutuphane, Evre{[] {
                                    Ayarlar::ornek()->sozlukOnaySurumuAyarla(1);
                                },
                                [this] {
                                    const QObject* p = pencere_->findChild<QObject*>(QStringLiteral("sozlukOnayPenceresi"));
                                    return p && p->property("opened").toBool() && p->property("opacity").toReal() >= 1.0;
                                },
                                QStringLiteral("sözlük bildirimi")}};
    // Okuma süreleri ve hata özetleri izni; sorulan hesap çekimin kendisinindir (saklanan: geçici ayar dosyası).
    const auto kayitHesabi = [] {
        KayitPaylasimi::ornek()->durumAyarla(QStringLiteral("KK-0000"), {QStringLiteral("sure1"), QStringLiteral("hata1")}, true);
    };
    if (ekran == QLatin1String("kayit-onayi"))
        return {kutuphane, Evre{kayitHesabi,
                                [this] {
                                    const QObject* p = pencere_->findChild<QObject*>(QStringLiteral("kayitOnayPenceresi"));
                                    return p && p->property("opened").toBool()
                                           && p->property("opacity").toReal() >= 1.0;
                                },
                                QStringLiteral("kayıt onayı")}};
    if (ekran == QLatin1String("ayarlar-kayitlar") || ekran == QLatin1String("ayarlar-kayit-silme")) {
        Evre e = esitlemeEvresi;
        e.yap = [yap = e.yap, kayitHesabi] {
            yap();
            kayitHesabi();
            KayitPaylasimi::ornek()->surePaylas(true);   // biri açık, biri kapalı
        };
        e.hazir = [this, hazir = e.hazir] {
            if (!hazir())
                return false;
            const auto* a = gecerliEkran()->findChild<QQuickItem*>(QStringLiteral("hataPaylasimiAnahtari"));
            auto* icerik = gecerliEkran()->findChild<QQuickItem*>(QStringLiteral("ayarIcerigi"));
            if (!a || !a->isVisible() || !icerik)
                return false;
            const qreal son = std::max(0.0, icerik->property("contentHeight").toReal() - icerik->height());
            if (qAbs(icerik->property("contentY").toReal() - son) > 0.5) {
                icerik->setProperty("contentY", son);
                return false;
            }
            return true;
        };
        if (ekran == QLatin1String("ayarlar-kayit-silme"))   // kapalı anahtarın altındaki düğmenin sorusu
            return {kutuphane, e,
                    {[this] {
                         if (QObject* p = gecerliEkran()->findChild<QObject*>(QStringLiteral("kayitSilPenceresi")))
                             QMetaObject::invokeMethod(p, "sor", Q_ARG(QVariant, false));
                     },
                     [this] {
                         const QObject* p = gecerliEkran()->findChild<QObject*>(QStringLiteral("kayitSilPenceresi"));
                         return p && p->property("opened").toBool();
                     },
                     QStringLiteral("kayıt silme sorusu")}};
        return {kutuphane, e};
    }
    // Lügat: s. 417'de "Cennete"ye basılır. Panel zaten açıksa (ikinci tema) yalnız tema değişir: ikinci arama yeni
    // bakış yazıp "Geçtiği yerler"i değiştirirdi.
    const Evre lugatEvresi{[this] {
                               const auto bulunan = sayfadaBul(LUGAT_KELIMESI);
                               if (!bulunan)
                                   return bitir(4, QStringLiteral("Sözler s. %1'de \"%2\" görünmüyor")
                                                       .arg(SOZLER_SAYFASI).arg(LUGAT_KELIMESI));
                               QMetaObject::invokeMethod(gecerliEkran(), "kelimeAc",
                                                         Q_ARG(QVariant, QVariant(bulunan->first)));
                           },
                           [this] { return lugatHazir(); }, QStringLiteral("lügat"),
                           [this] {
                               const QObject* l = lugat();
                               const QString d = l ? l->property("durum").toString() : QString();
                               return d == QLatin1String("bulunamadi") || d == QLatin1String("ulasilamadi")
                                          ? QStringLiteral("panel \"%1\" (önbellek ıskaladı mı?)").arg(d)
                                          : QString();
                           }};
    const auto okumaS417 = [&] {
        return okuma(SOZLER, [](QObject* o) {
            return !o->property("ciftSayfa").toBool() && o->property("basiliNo").toInt() == SOZLER_SAYFASI;
        });
    };
    // Bağlantısız Lügat: önbellekte olmayan kelimeye basılır; panel "ulaşılamadı"da kartı gösterir.
    // Arka plandaki sayfa; çift sayfada yer, ayar değişince korunan konumdur.
    const Evre sozlukOkumasi = okuma(SOZLER, [cift = ekran.startsWith(QLatin1String("cift-sayfa"))](QObject* o) {
        return o->property("ciftSayfa").toBool() == cift;
    });
    const auto maddeEvresi = [this](const QString& site, const QString& maddeId) {
        return Evre{[this, site, maddeId] {
                        QMetaObject::invokeMethod(gecerliEkran()->property("buyukPencere").value<QObject*>(), "ac", Q_ARG(QVariant, site),
                                                  Q_ARG(QVariant, maddeId), Q_ARG(QVariant, false), Q_ARG(QVariant, QVariant()));
                    },
                    [this, maddeId] {
                        const QObject* bp = gecerliEkran()->property("buyukPencere").value<QObject*>();
                        const QObject* madde = bp->property("madde").value<QObject*>();
                        return bp->property("opened").toBool() && bp->property("opacity").toReal() >= 1.0 && madde
                               && madde->property("durum").toString() == QLatin1String("hazir")
                               && madde->property("maddeId").toString() == maddeId;
                    },
                    QStringLiteral("madde")};
    };
    if (ekran == QLatin1String("lugat-baglanti-yok")) {
        if (lugatKartiHazir())
            return {Evre{nullptr, [this] { return lugatKartiHazir(); }, QStringLiteral("lügat kartı (tema)")}};
        return {kutuphane, okumaS417(),
                Evre{[this] {
                         const auto bulunan = sayfadaBul(BAGLANTISIZ_KELIME);
                         if (!bulunan)
                             return bitir(4, QStringLiteral("Sözler s. %1'de \"%2\" görünmüyor")
                                                 .arg(SOZLER_SAYFASI).arg(BAGLANTISIZ_KELIME));
                         QMetaObject::invokeMethod(gecerliEkran(), "kelimeAc",
                                                   Q_ARG(QVariant, QVariant(bulunan->first)));
                     },
                     [this] { return lugatKartiHazir(); }, QStringLiteral("lügat kartı")}};
    }
    if (ekran == QLatin1String("lugat")) {
        if (lugatHazir())
            return {Evre{nullptr, [this] { return lugatHazir(); }, QStringLiteral("lügat (tema)")}};
        return {kutuphane, okumaS417(), lugatEvresi};
    }
    if (ekran == QLatin1String("lugat-tamlama") || ekran == QLatin1String("lugat-ayrinti")) {
        const QString kelime = ekran == QLatin1String("lugat-tamlama") ? TAMLAMA_KELIMESI : AYRINTILI_KELIME;
        const auto hazir = [this, kelime] {
            const QObject* l = lugat();
            const QObject* p = l ? gecerliEkran()->findChild<QObject*>(QStringLiteral("lugatPaneli")) : nullptr;
            return p && l->property("kelime").toString() == kelime && l->property("durum").toString() == QLatin1String("sonuc")
                   && !gecerliEkran()->property("kagitKayiyor").toBool() && p->property("opacity").toReal() >= 1.0;
        };
        if (hazir())
            return {Evre{nullptr, hazir, QStringLiteral("tamlama (tema)")}};
        return {kutuphane, okumaS417(),
                Evre{[this, kelime] {
                         const auto bulunan = sayfadaBul(kelime);
                         if (!bulunan)
                             return bitir(4, QStringLiteral("Sözler s. %1'de \"%2\" görünmüyor").arg(SOZLER_SAYFASI).arg(kelime));
                         QMetaObject::invokeMethod(gecerliEkran(), "kelimeAc", Q_ARG(QVariant, QVariant(bulunan->first)));
                     },
                     hazir, QStringLiteral("tamlama")}};
    }
    // Kelimenin kökü: bir kök, zincir, bağı kapalı kök (yalnız adı). "buyuk-pencere-kok": zincirli kelimenin maddesi.
    if (ekran.startsWith(QLatin1String("lugat-kok")) || ekran == QLatin1String("buyuk-pencere-kok")) {
        const QString kelime = ekran == QLatin1String("lugat-kok")          ? QStringLiteral("tezahür")
                               : ekran == QLatin1String("lugat-kok-kapali") ? QStringLiteral("ehil")
                                                                            : QStringLiteral("intisaptır");
        QList<Evre> l{kutuphane, okumaS417(),
                      Evre{[this, kelime] {
                               auto bulunan = sayfadaBul(kelime);
                               QObject* o = okuyucu();   // dar pencerede kelime görünene dek kaydırılır
                               const qreal gorunum = o->property("gorunumYuksekligi").toReal();
                               const qreal son = o->property("icerikYuksekligi").toReal() - gorunum;
                               for (qreal y = gorunum / 2; !bulunan && gorunum > 0 && y < son + gorunum / 2; y += gorunum / 2) {
                                   QMetaObject::invokeMethod(o, "kaydirmaAyarla", Q_ARG(qreal, std::min(y, son)));
                                   bulunan = sayfadaBul(kelime);
                               }
                               if (!bulunan)
                                   return bitir(4, QStringLiteral("Sözler s. %1'de \"%2\" görünmüyor").arg(SOZLER_SAYFASI).arg(kelime));
                               QMetaObject::invokeMethod(gecerliEkran(), "kelimeAc", Q_ARG(QVariant, QVariant(bulunan->first)));
                           },
                           [this, kelime] {
                               const QObject* l = lugat();
                               const QObject* p = l ? gecerliEkran()->findChild<QObject*>(QStringLiteral("lugatPaneli")) : nullptr;
                               if (!p || l->property("kelime").toString() != kelime || p->property("opacity").toReal() < 1.0
                                   || gecerliEkran()->property("kagitKayiyor").toBool())
                                   return false;
                               const QVariantList satirlar = l->property("satirlar").toList();
                               return std::any_of(satirlar.cbegin(), satirlar.cend(), [](const QVariant& s) {
                                   return s.toMap().value(QStringLiteral("tur")).toString() == QLatin1String("kok");
                               });
                           },
                           QStringLiteral("kök")}};
        if (ekran == QLatin1String("buyuk-pencere-kok"))
            l << maddeEvresi(QStringLiteral("kubbealti"), QStringLiteral("910001"));
        return l;
    }
    // Ctrl+K kutusu: "değirm" yazılmış, ikinci sonuç seçili.
    if (ekran.endsWith(QLatin1String("sozlukte-ara"))) {
        const auto kutu = [this] { return gecerliEkran()->findChild<QObject*>(QStringLiteral("sozlukAramaKutusu")); };
        return {kutuphane, sozlukOkumasi,
                Evre{[this] { QMetaObject::invokeMethod(gecerliEkran(), "sozlukteAra"); },
                     [kutu] { return kutu() && kutu()->property("opened").toBool() && kutu()->property("opacity").toReal() >= 1.0; },
                     QStringLiteral("arama kutusu")},
                Evre{[kutu] {
                         if (QObject* a = kutu()->findChild<QObject*>(QStringLiteral("sozlukAramaAlani")))
                             a->setProperty("metin", QStringLiteral("değirm"));
                     },
                     [kutu] {
                         const QObject* a = kutu()->property("arama").value<QObject*>();
                         if (!a || a->property("durum").toString() != QLatin1String("hazir"))
                             return false;
                         if (kutu()->property("secili").toInt() != 1)
                             QMetaObject::invokeMethod(kutu(), "sec", Q_ARG(QVariant, 1));
                         return true;
                     },
                     QStringLiteral("arama sonuçları")}};
    }
    // Aynı kutuda soru: sorulurken, cevabın açtığı madde, madde kapanınca kalan yerler, yapay zekâsız yerler; Kütüphane'de.
    if (ekran.startsWith(QLatin1String("soru-kutusu")) || ekran == QLatin1String("kutuphane-soru")) {
        const auto kutu = [this] { return gecerliEkran()->findChild<QObject*>(QStringLiteral("sozlukAramaKutusu")); };
        const auto madde = [this] { return gecerliEkran()->property("buyukPencere").value<QObject*>(); };
        const bool surer = ekran.endsWith(QLatin1String("-soruluyor")), kelimeyle = ekran.endsWith(QLatin1String("-kelimeyle"));
        const bool acilan = ekran.endsWith(QLatin1String("-acilan"));
        QList<Evre> l{kutuphane};
        if (ekran != QLatin1String("kutuphane-soru"))
            l << sozlukOkumasi;
        l << Evre{[this] { QMetaObject::invokeMethod(gecerliEkran(), "sozlukteAra"); },
                  [kutu] {
                      const QObject* s = kutu() ? kutu()->property("soru").value<QObject*>() : nullptr;
                      return s && s->property("sorVar").toBool() && kutu()->property("opacity").toReal() >= 1.0;
                  },
                  QStringLiteral("soru kutusu")}
          << Evre{[this, kutu, surer, kelimeyle] {
                      sozlukSunucusu()->sor = surer ? QString() : kelimeyle ? QStringLiteral("tdv-cevap-kelimeyle") : QStringLiteral("soru-kutusu");
                      kutu()->findChild<QObject*>(QStringLiteral("sozlukAramaAlani"))->setProperty("metin", QStringLiteral("Değirmenciyi kim seçer?"));
                      QMetaObject::invokeMethod(kutu(), "sor");
                  },
                  [kutu, madde, surer, kelimeyle] {
                      const QString d = kutu()->property("soruDurumu").toString();
                      if (surer || kelimeyle)
                          return d == (surer ? QLatin1String("soruluyor") : QLatin1String("kelime"));
                      return d == QLatin1String("baska") && madde()->property("opened").toBool() && madde()->property("opacity").toReal() >= 1.0
                             && madde()->property("madde").value<QObject*>()->property("durum").toString() == QLatin1String("hazir");
                  },
                  QStringLiteral("soru")};
        if (!surer && !kelimeyle && !acilan)
            l << Evre{[madde] { QMetaObject::invokeMethod(madde(), "close"); }, [madde] { return !madde()->property("visible").toBool(); },
                      QStringLiteral("cevabın yerleri")};
        return l;
    }
    // TDV maddesinde bulma ve soru; cevap ekranın adıyla sozluk-arama.json › sor'dan (yoksa soru sürer).
    if (ekran.startsWith(QLatin1String("tdv-")) || ekran == QLatin1String("cift-sayfa-tdv-cevap")) {
        const QString hal = ekran.mid(ekran.indexOf(QLatin1String("tdv-")));
        const auto soru = [this] {
            const QObject* bp = gecerliEkran()->property("buyukPencere").value<QObject*>();
            return bp ? bp->property("soru").value<QObject*>() : nullptr;
        };
        const bool bul = hal == QLatin1String("tdv-bul");
        const QString metin = bul ? QStringLiteral("değirmenci")
                              : hal == QLatin1String("tdv-cevap-baska") ? QStringLiteral("Su ne zaman bahçelere verilirdi?")
                              : hal == QLatin1String("tdv-cevap-yok")   ? QStringLiteral("Değirmenin kapısı ne renkti?")
                                                                        : QStringLiteral("Değirmenciyi kim seçer?");
        const QString durum = hal == QLatin1String("tdv-soruluyor")         ? QStringLiteral("soruluyor")
                              : hal == QLatin1String("tdv-cevap-baska")     ? QStringLiteral("baska")
                              : hal == QLatin1String("tdv-cevap-kelimeyle") ? QStringLiteral("kelime")
                              : hal == QLatin1String("tdv-cevap-yok")       ? QStringLiteral("yok")
                                                                            : QStringLiteral("madde");
        return {kutuphane, sozlukOkumasi, maddeEvresi(QStringLiteral("tdv"), QStringLiteral("ornek-degirmen")),
                Evre{nullptr, [soru] { return soru() && soru()->property("sorVar").toBool(); }, QStringLiteral("soru desteği")},
                Evre{[this, soru, hal, metin, bul] {
                         sozlukSunucusu()->sor = hal;
                         soru()->setProperty("metin", metin);
                         if (!bul)
                             QMetaObject::invokeMethod(soru(), "sor");
                     },
                     [this, soru, hal, durum, bul] {
                         if (bul)
                             return soru()->property("eslesmeSayisi").toInt() > 1;
                         if (soru()->property("soruDurumu").toString() != durum)
                             return false;
                         if (hal != QLatin1String("tdv-cevap-baska"))
                             return true;
                         const QObject* ust = gecerliEkran()->property("buyukPencere").value<QObject*>()->property("ustteki").value<QObject*>();
                         const QObject* madde = ust ? ust->property("madde").value<QObject*>() : nullptr;
                         return madde && ust->property("opacity").toReal() >= 1.0
                                && madde->property("durum").toString() == QLatin1String("hazir");
                     },
                     QStringLiteral("soru")}};
    }
    // Söz öbeği: s. 417'de iki kelime seçilip çubuktaki Lügat'e basılmış (cevaplar önbellekten).
    if (ekran.startsWith(QLatin1String("lugat-obek"))) {
        const QString obek = ekran == QLatin1String("lugat-obek-madde")   ? LUGAT_OBEGI_MADDELI
                             : ekran == QLatin1String("lugat-obek-baska") ? LUGAT_OBEGI_BASKA
                                                                          : LUGAT_OBEGI;
        const QString durum = obek == LUGAT_OBEGI_MADDELI ? QStringLiteral("sonuc") : QStringLiteral("parcalar");
        const auto hazir = [this, obek, durum] {
            QQuickItem* e = gecerliEkran();
            const QObject* l = lugat();
            if (!l || l->property("kelime").toString() != obek || l->property("durum").toString() != durum
                || e->property("kagitKayiyor").toBool())
                return false;
            for (const QVariant& s : l->property("satirlar").toList())
                if (s.toMap().value(QStringLiteral("metin")).toString() == ARANIYOR)
                    return false;
            const QObject* p = e->findChild<QObject*>(QStringLiteral("lugatPaneli"));
            return p && p->property("opacity").toReal() >= 1.0;
        };
        if (hazir())
            return {Evre{nullptr, hazir, QStringLiteral("söz öbeği (tema)")}};
        return {kutuphane, okumaS417(),
                Evre{[this, obek] {
                         auto* d = qobject_cast<OkuyucuDenetleyici*>(okuyucu());
                         const OkunanBolumP v = d ? d->okunanBolum(d->bolum()) : nullptr;
                         const EkranSayfasi* s = d ? d->sayfa(d->sira()) : nullptr;
                         const qsizetype i = v && s ? v->bolum->metin.indexOf(obek, s->hamBas) : -1;
                         if (i < 0)
                             return bitir(4, QStringLiteral("Sözler s. %1'de \"%2\" yok").arg(SOZLER_SAYFASI).arg(obek));
                         d->secimAyarla(d->bolum(), int(i), int(i + obek.size()));
                         QMetaObject::invokeMethod(gecerliEkran(), "lugatIstendi");
                     },
                     hazir, QStringLiteral("söz öbeği")}};
    }
    // Rengi kaldırılmış kelime: panelin alt satırı "Renklendir". Kaydı değiştirir (CENNET gizli kalır).
    if (ekran == QLatin1String("lugat-rengi-kaldirilmis")) {
        const auto hazir = [this] {
            return lugatHazir() && lugat()->property("renkDurumu").toString() == QLatin1String("kaldirilmis");
        };
        if (hazir())
            return {Evre{nullptr, hazir, QStringLiteral("rengi kaldırılmış (tema)")}};
        return {kutuphane, okumaS417(), lugatEvresi,
                Evre{[this] {
                         if (lugat()->property("renkDurumu").toString() == QLatin1String("boyali"))
                             QMetaObject::invokeMethod(lugat(), "rengiDegistir");
                     },
                     hazir, QStringLiteral("rengi kaldırılmış")}};
    }
    // Aşama 2 Görev 9 (motorsuz; AnytypeVekili'nin sınama sürücüleri, çağrılar kancada yutulur): "lugat-anytype" CENNET'in
    // Kelime sayfası "Anytype'ta" (nokta klavye odağında: ipucu açık) ve notu salt okunur; "lugat-kaydetmiyor" başka
    // cihazda açık oturum (şerit, soluk not alanı). "lugat-not-bekliyor" (düzeltme 1–2): kaydetmeyen kipte yazılamayıp bekleyen
    // not alanda tam kontrastla, "Bekliyor" etiketiyle ve altında "Kaydedilmemiş notun bu bilgisayarda saklanıyor…"; Kelime
    // sayfasının noktası "bekliyor" (saat); edilgin alanın katmanı klavye odağında (halka, bildirim).
    if (ekran == QLatin1String("lugat-anytype") || ekran == QLatin1String("lugat-kaydetmiyor")
        || ekran == QLatin1String("lugat-not-bekliyor")) {
        const bool bekliyor = ekran == QLatin1String("lugat-not-bekliyor");
        const bool kaydetmiyor = bekliyor || ekran == QLatin1String("lugat-kaydetmiyor");
        const Evre anytypeEvresi{[this, kaydetmiyor, bekliyor] {
                                     AnytypeVekili* v = AnytypeVekili::ornek();
                                     v->sinamaKancasi([](const QString&, const QString&) {});
                                     v->sinamaDurumu(AnytypeVekili::Hazir, true, true, QString());
                                     const QObject* l = lugat();
                                     const QVariantMap k = SozlukVekili::ornek()->sozcukKimlikleri(
                                         l ? l->property("sozcuk").toString() : QString());
                                     v->sinamaKelimeDurumu(k.value(QStringLiteral("katliAnahtar")).toString(),
                                                           bekliyor ? QStringLiteral("bekliyor") : QStringLiteral("esitli"));
                                     QQuickItem* p = gecerliEkran()->findChild<QQuickItem*>(QStringLiteral("lugatPaneli"));
                                     if (!bekliyor && p)
                                         // Önceki "lugat-not-bekliyor" ekranının bekleyen notu bu ekrana taşınmaz (kaydetmeye
                                         // dönünce de yazılmaz: fikstür değişmesin).
                                         QMetaObject::invokeMethod(p, "bekleyenleriTemizle");
                                     if (kaydetmiyor) {
                                         v->sinamaOturum(QStringLiteral("kaydetmiyor"), QStringLiteral("Ofis Mac"));
                                         v->sinamaKelimeSaltOkunur({});   // yalnız kaydetmeyen kip: alan soluk
                                         // Önceki ekranın odağı noktadan alınır (ipucu kapanır): odak kapsamı noktayı hatırlamasın.
                                         if (auto* n = gecerliEkran()->findChild<QQuickItem*>(QStringLiteral("lugatAnytypeNoktasi")))
                                             n->setFocus(false);
                                         if (auto* k = gecerliEkran()->findChild<QQuickItem*>(QStringLiteral("notAlaniKaydetmiyor")))
                                             k->setFocus(false);   // önceki "lugat-not-bekliyor"un klavye odağı
                                         QMetaObject::invokeMethod(gecerliEkran(), "okumayaOdaklan");
                                         if (bekliyor) {
                                             const QString sozcuk = l ? l->property("sozcuk").toString() : QString();
                                             if (p && !sozcuk.isEmpty())
                                                 QMetaObject::invokeMethod(p, "notuBeklet",
                                                     Q_ARG(QVariant, QVariant(QStringLiteral("Cennet tasvirlerini Onuncu Söz'le birlikte oku."))),
                                                     Q_ARG(QVariant, QVariant(sozcuk)),
                                                     Q_ARG(QVariant, QVariant(k.value(QStringLiteral("notAnahtari")).toString())));
                                         }
                                     } else {
                                         v->sinamaOturum(QStringLiteral("serbest"), QString());
                                         v->sinamaKelimeSaltOkunur({k.value(QStringLiteral("notAnahtari")).toString()});
                                         if (auto* n = gecerliEkran()->findChild<QQuickItem*>(QStringLiteral("lugatAnytypeNoktasi")))
                                             n->forceActiveFocus(Qt::TabFocusReason);
                                     }
                                 },
                                 [this, kaydetmiyor, bekliyor] {
                                     QQuickItem* e = gecerliEkran();
                                     const QObject* n = e ? e->findChild<QObject*>(QStringLiteral("lugatAnytypeNoktasi")) : nullptr;
                                     const QObject* a = e ? e->findChild<QObject*>(QStringLiteral("saltOkunurAciklamasi")) : nullptr;
                                     const QObject* alan = e ? e->findChild<QObject*>(QStringLiteral("notAlani")) : nullptr;
                                     if (!n || !n->property("visible").toBool() || !a || !alan)
                                         return false;
                                     // Panel sonuna kaydırılır: not alanı (ve açıklaması) görünür; başlıktaki nokta kaymaz.
                                     auto* f = e->findChild<QQuickItem*>(QStringLiteral("lugatKaydirma"));
                                     if (!f)
                                         return false;
                                     const qreal sonY = std::max<qreal>(0, f->property("contentHeight").toReal() - f->height());
                                     if (std::abs(f->property("contentY").toReal() - sonY) > 0.5) {
                                         f->setProperty("contentY", sonY);
                                         return false;
                                     }
                                     if (bekliyor) {
                                         const QObject* b = e->findChild<QObject*>(QStringLiteral("notBekliyorAciklamasi"));
                                         const QObject* et = e->findChild<QObject*>(QStringLiteral("notBekliyorEtiketi"));
                                         auto* katman = e->findChild<QQuickItem*>(QStringLiteral("notAlaniKaydetmiyor"));
                                         if (!b || !b->property("visible").toBool() || !et || !et->property("visible").toBool()
                                             || !katman)
                                             return false;
                                         if (!katman->hasActiveFocus()) {
                                             katman->forceActiveFocus(Qt::TabFocusReason);   // halka ve açıklama bildirimi
                                             return false;
                                         }
                                         return !alan->property("enabled").toBool() && !n->property("ipucuAcik").toBool();
                                     }
                                     return kaydetmiyor ? !alan->property("enabled").toBool() && !n->property("ipucuAcik").toBool()
                                                        : a->property("visible").toBool() && n->property("ipucuAcik").toBool();
                                 },
                                 QStringLiteral("lügat (anytype)")};
        if (lugatHazir())
            return {anytypeEvresi};
        return {kutuphane, okumaS417(), lugatEvresi, anytypeEvresi};
    }
    // Sözler s. 417'ye işaret koyar (sonraki örnek daha yenidir: üst üste binince üstte). İşaretler bu koşunun
    // fikstüründe kalır.
    struct Ornek { int bas, son; QString tur, renk; };
    const auto isaretler = [this](const std::function<QList<Ornek>(const FiksturYeri&)>& ornekler) {
        auto anahtarlar = std::make_shared<QStringList>();
        return Evre{[this, ornekler, anahtarlar] {
                        const std::optional<FiksturYeri> y = sayfaYeri(*ortakKulliyat(), SOZLER, SOZLER_SAYFASI);
                        const QList<Ornek> l = y ? ornekler(*y) : QList<Ornek>();
                        if (l.isEmpty())
                            return bitir(4, QStringLiteral("Sözler s. %1'de örnek metin yok").arg(SOZLER_SAYFASI));
                        IsaretPlani plan;
                        const qint64 simdi = planSaati().toMSecsSinceEpoch();
                        for (const Ornek& o : l) {
                            Isaret i;
                            i.anahtar = yeniAnahtar();
                            i.kitap = SOZLER;
                            i.bolum = y->bolumSirasi;
                            i.bas = o.bas;
                            i.son = o.son;
                            i.secili = y->bolum.metin.mid(o.bas, o.son - o.bas);
                            const auto [bk, sk] = vurguKonumlari(y->bolum.metin, i.bas, i.son, i.secili, konum::href(i.bolum));
                            i.basKonum = bk;
                            i.sonKonum = sk;
                            i.renk = o.renk;
                            i.tur = o.tur;
                            i.olusturma = i.guncelleme = simdi - l.size() + plan.eklenen.size();
                            plan.eklenen << i;
                            *anahtarlar << i.anahtar;
                        }
                        IsaretVekili::ornek()->planUygula(plan);
                    },
                    [anahtarlar] {
                        int n = 0;
                        for (const Isaret& i : IsaretVekili::ornek()->kitapIsaretleri(SOZLER))
                            n += anahtarlar->contains(i.anahtar);
                        return n == anahtarlar->size() && n > 0;
                    },
                    QStringLiteral("işaretler")};
    };
    // Lügat ve kullanıcı işaretleri aynı satırlarda (Görev 6 küçük 1): s. 417'de bakılmış kelimelerin (noktalı lügat
    // çizgisi) üstüne alt çizgi, eski (opak #DDC07E) vurgu ve yeni (%25) vurgu.
    if (ekran == QLatin1String("lugat-vurgu")) {
        if (lugatHazir())
            return {Evre{nullptr, [this] { return lugatHazir(); }, QStringLiteral("lügat (tema)")}};
        return {kutuphane, okumaS417(), isaretler([](const FiksturYeri& y) {
                    struct Alinti { const char16_t* metin; QString tur, renk; };
                    const QList<Alinti> alintilar{
                        {u"binler mehâsininden yalnız beşini", TUR_ALT_CIZGI, renkBasvurusu(0, TUR_ALT_CIZGI)},
                        {u"Şu Sözün iki Mebhası vardır", TUR_VURGU, QStringLiteral("#DDC07E")},
                        {u"iki Mebhası", TUR_VURGU, renkBasvurusu(3, TUR_VURGU)},   // öncekinin üstünde
                        {u"Nokta içinde beyan ederiz", TUR_VURGU, renkBasvurusu(2, TUR_VURGU)}};
                    QList<Ornek> l;
                    for (const Alinti& a : alintilar) {
                        const QString metin = QString::fromUtf16(a.metin);
                        for (const Blok& blok : y.sayfa().bloklar) {
                            const qsizetype i = y.bolum.metin.indexOf(metin, blok.bas());
                            if (i >= 0 && i + metin.size() <= blok.son()) {
                                l << Ornek{int(i), int(i + metin.size()), a.tur, a.renk};
                                break;
                            }
                        }
                    }
                    return l.size() == alintilar.size() ? l : QList<Ornek>();
                }),
                lugatEvresi};
    }
    // Paletin altı vurgusu yan yana: kırmızı âyetin ve gövde paragrafının ilk sözlerinde ikişer kelime.
    if (ekran == QLatin1String("alti-renk")) {
        return {kutuphane, okumaS417(), isaretler([](const FiksturYeri& y) {
                    QList<Ornek> l;
                    const auto boya = [&](const Blok& blok) {
                        static const QRegularExpression kelime(QStringLiteral("\\S+"));
                        auto it = kelime.globalMatchView(QStringView(y.bolum.metin).mid(blok.bas(), blok.son() - blok.bas()));
                        for (int yuva = 0; yuva < 6 && it.hasNext(); ++yuva) {
                            const QRegularExpressionMatch ilk = it.next(), ikinci = it.hasNext() ? it.next() : ilk;
                            l << Ornek{int(blok.bas() + ilk.capturedStart()), int(blok.bas() + ikinci.capturedEnd()), TUR_VURGU,
                                       renkBasvurusu(yuva, TUR_VURGU)};
                        }
                    };
                    const Blok *ayet = nullptr, *govde = nullptr;   // sayfanın en uzun Arapça bloğu, ilk uzun paragrafı
                    for (const Blok& b : y.sayfa().bloklar) {
                        const int boy = b.son() - b.bas();
                        if (b.tur == BlokTuru::Arapca && (!ayet || boy > ayet->son() - ayet->bas()))
                            ayet = &b;
                        if (b.tur == BlokTuru::Paragraf && !govde && boy > 200)
                            govde = &b;
                    }
                    if (ayet && govde) {
                        boya(*ayet);
                        boya(*govde);
                    }
                    return l.size() == 12 ? l : QList<Ornek>();
                })};
    }
    // Okudukça solan renk: gövde paragraflarının beşer kelimesi sırayla tam, ¾, ½, ¼ ve son adımda (yalnız kırmızı işaret).
    if (ekran == QLatin1String("solma")) {
        constexpr int KELIME = 40;
        return {kutuphane, okumaS417(),
                Evre{[this] {
                         auto* d = qobject_cast<OkuyucuDenetleyici*>(okuyucu());
                         const OkunanBolumP v = d ? d->okunanBolum(d->bolum()) : nullptr;
                         const EkranSayfasi* s = d ? d->sayfa(d->sira()) : nullptr;
                         if (!v || !s)
                             return bitir(4, QStringLiteral("Sözler s. %1 açık değil").arg(SOZLER_SAYFASI));
                         QHash<QString, int> adimlar;
                         for (auto it = kelimeDeseni().globalMatch(v->bolum->metin, s->hamBas); it.hasNext() && adimlar.size() < KELIME;) {
                             const QRegularExpressionMatch m = it.next();
                             const QString k = katliAnahtar(m.captured().remove(QChar(0x00AD)));
                             if (m.capturedStart() < s->hamSon && k.size() >= 4 && m.captured().front().script() == QChar::Script_Latin
                                 && !adimlar.contains(k))
                                 adimlar.insert(k, int(adimlar.size()) % 5);
                         }
                         d->solmaAdimlariAyarla(adimlar);
                         d->boyamaKumesiAyarla(QSet<QString>(adimlar.keyBegin(), adimlar.keyEnd()));
                     },
                     [this] {
                         const auto* d = qobject_cast<OkuyucuDenetleyici*>(okuyucu());
                         return d && d->bosta() && d->sayfaVerisi(d->sira()).solma.size() >= 20;
                     },
                     QStringLiteral("solan renk")}};
    }
    // Büyük pencere: panelin TDV kartından açılan pencere (sayılmadan: çerçeve fikstürü değiştirmez).
    if (ekran == QLatin1String("buyuk-pencere")) {
        const Evre pencereEvresi{[this] {
                                     QObject* bp = gecerliEkran()->property("buyukPencere").value<QObject*>();
                                     QMetaObject::invokeMethod(bp, "ac", Q_ARG(QVariant, QStringLiteral("tdv")),
                                                               Q_ARG(QVariant, CENNET_TDV), Q_ARG(QVariant, false), Q_ARG(QVariant, QVariant()));
                                 },
                                 [this] { return buyukPencereHazir(); }, QStringLiteral("büyük pencere")};
        if (buyukPencereHazir())
            return {Evre{nullptr, [this] { return buyukPencereHazir(); }, QStringLiteral("büyük pencere (tema)")}};
        if (lugatHazir())
            return {pencereEvresi};
        return {kutuphane, okumaS417(), lugatEvresi, pencereEvresi};
    }
    // Kelime kartları (Kelimeler'in Tekrar sekmesi). Kartların kaydı her görüntüde yeniden kurulur (önceki görüntü değiştirmiş
    // olabilir): TEFEKKÜR'ün günü gelmiş, öbürleri yeni; "tekrar-bitti"de hepsi yarına. "tekrar-bos": boş özet.
    if (ekran.startsWith(QLatin1String("tekrar"))) {
        const bool mana = ekran == QLatin1String("tekrar-mana"), bitti = ekran == QLatin1String("tekrar-bitti"),
                   bos = ekran == QLatin1String("tekrar-bos");
        const auto denetleyici = [this] {
            const QQuickItem* e = gecerliEkran();
            return e && e->objectName() == QLatin1String("kelimelerEkrani")
                       ? qobject_cast<TekrarDenetleyici*>(e->property("tekrar").value<QObject*>()) : nullptr;
        };
        const Evre ozetEvresi{[] { VeriVekili::ornek()->sozlukOzetiIste(); },
                              [] { return !SozlukVekili::ornek()->ozet().sozcukler.isEmpty(); }, QStringLiteral("sözlük özeti")};
        const Evre kartlar{[bitti] {
                               AnytypeVekili::ornek()->sinamaOturum(QStringLiteral("serbest"), QString());
                               SozlukVekili* v = SozlukVekili::ornek();
                               const qint64 simdi = v->simdi();
                               const QTimeZone dilim = QTimeZone::systemTimeZone();
                               for (const kelime_tekrar::Aday& a : v->ozet().tekrarAdaylari()) {
                                   TekrarKaydi k;
                                   if (bitti)
                                       k = TekrarKaydi{1, kelime_tekrar::gunBasi(simdi, dilim, 1), simdi, simdi, 1, false};
                                   else if (a.anahtar.startsWith(QLatin1String("tefekkur|")))
                                       k = TekrarKaydi{1, kelime_tekrar::gunBasi(simdi, dilim), simdi - 2 * GUN_MS, simdi - GUN_MS, 1, false};
                                   if (!a.kayit)
                                       v->tekrarBas(a.anahtar, kelime_tekrar::Dugme::Sorma);
                                   v->tekrarGeriAl(a.anahtar, v->ozet().tekrarlar.value(a.anahtar), k);
                               }
                           },
                           [] { return SozlukVekili::ornek()->bekleyenYazimSayisi() == 0; }, QStringLiteral("kart kayıtları")};
        const Evre sekme{[this, bos] {
                             QObject* e = gezgin("ac", QStringLiteral("Kelimeler")).value<QObject*>();
                             if (e)
                                 QMetaObject::invokeMethod(e, "bolumAc", Q_ARG(QVariant, 2));
                             if (bos) {
                                 SozlukOzeti o;
                                 o.sonYazim = SozlukVekili::ornek()->yazimSayaci();
                                 emit VeriVekili::ornek()->sozlukOzeti(o);
                             }
                         },
                         [this, denetleyici, mana, bitti, bos] {
                             TekrarDenetleyici* d = denetleyici();
                             const QQuickItem* icerik = d ? gecerliEkran()->findChild<QQuickItem*>(QStringLiteral("tekrarIcerigi")) : nullptr;
                             if (!icerik)
                                 return false;
                             if (mana && d->durum() == TekrarDenetleyici::Soru)
                                 d->goster();
                             const int beklenen = bos ? TekrarDenetleyici::Bos : bitti ? TekrarDenetleyici::Bitti
                                                  : mana ? TekrarDenetleyici::Cevap : TekrarDenetleyici::Soru;
                             if (d->durum() != beklenen)
                                 return false;
                             const QQuickItem* panel = gecerliEkran()->findChild<QQuickItem*>(
                                 bos || bitti ? QStringLiteral("tekrarDurumKarti") : QStringLiteral("manaPaneli"));
                             return bos || bitti ? panel && panel->opacity() >= 1
                                                 : icerik->opacity() >= 1 && !d->kart().value(QStringLiteral("kaynak")).toString().isEmpty()
                                                       && (!mana || (panel && panel->opacity() >= 1 && d->manaDurumu() == TekrarDenetleyici::ManaHazir));
                         },
                         QStringLiteral("kelime kartı")};
        return bos ? QList<Evre>{kutuphane, sekme} : QList<Evre>{kutuphane, ozetEvresi, kartlar, sekme};
    }
    // Kelimeler: TDV Listesi (tuvaldeki altı satır, ilki seçili) ya da Kelimelerim sekmesi. "kelimeler-anytype" (Aşama 2
    // Görev 9): TDV Listesi, seçili TEFEKKÜR'ün notu Anytype'ta biçimli (salt okunur).
    // "kelimeler-yazilamayan" (düzeltme 3): TDV Listesi, üstte yazılamayan iki not şeridi (sözlükte bulunamayan kelimenin notu,
    // kaydı silinmiş sözcüğün notu) ve açık "Yazılamayan notlar" penceresi.
    if (ekran == QLatin1String("kelimeler") || ekran == QLatin1String("kelimelerim") || ekran == QLatin1String("kelimeler-anytype")
        || ekran == QLatin1String("kelimeler-yazilamayan") || ekran == QLatin1String("kelimeler-sozlukte")) {
        const int bolum = ekran == QLatin1String("kelimelerim") ? 1 : 0;
        // Önceki ekranın kaydetmeyen oturumu kalkar; seçili kelimenin ilk notu salt okunur (notlar gelene dek yeniden denenir).
        const Evre saltOkunurEvresi{[] { AnytypeVekili::ornek()->sinamaOturum(QStringLiteral("serbest"), QString()); },
                                    [this] {
                                        const QQuickItem* e = gecerliEkran();
                                        const QObject* m = e ? e->property("model").value<QObject*>() : nullptr;
                                        const QVariantList notlar = m ? m->property("seciliNotlar").toList() : QVariantList();
                                        if (notlar.isEmpty())
                                            return false;
                                        AnytypeVekili::ornek()->sinamaKelimeSaltOkunur(
                                            {notlar.first().toMap().value(QStringLiteral("anahtar")).toString()});
                                        // Not satırları Repeater temsilcisi: QObject ağacında değil, görsel ağaçta aranır.
                                        const std::function<bool(const QQuickItem*)> gorunurAciklama = [&](const QQuickItem* o) {
                                            for (const QQuickItem* c : o->childItems())
                                                if ((c->objectName() == QLatin1String("saltOkunurAciklamasi") && c->isVisible())
                                                    || gorunurAciklama(c))
                                                    return true;
                                            return false;
                                        };
                                        return gorunurAciklama(e);
                                    },
                                    QStringLiteral("kelimeler (salt okunur)")};
        QList<Evre> l{kutuphane,
                Evre{[this, bolum] {
                         const QObject* e = gezgin("ac", QStringLiteral("Kelimeler")).value<QObject*>();
                         if (QObject* m = e ? e->property("model").value<QObject*>() : nullptr)
                             m->setProperty("bolum", bolum);
                     },
                     [this, bolum] {
                         QQuickItem* e = gecerliEkran();
                         if (!e || e->objectName() != QLatin1String("kelimelerEkrani"))
                             return false;
                         const QObject* m = e->property("model").value<QObject*>();
                         const QObject* kaynak = e->findChild<QObject*>(QStringLiteral("kartKaynagi"));
                         return m && m->property("bolum").toInt() == bolum && m->property("secili").toInt() == 0
                                && m->property("sayi").toInt() == (bolum == 0 ? m->property("tdvSayisi").toInt()
                                                                              : m->property("kelimeSayisi").toInt())
                                && m->property("tdvSayisi").toInt() == 6 && kaynak
                                && (bolum == 1 || !kaynak->property("text").toString().isEmpty());
                     },
                     QStringLiteral("kelimeler")}};
        if (ekran == QLatin1String("kelimeler-anytype"))
            l << saltOkunurEvresi;
        if (ekran == QLatin1String("kelimeler-sozlukte"))   // kutuya yazılan, listede ve altında sözlükte
            l << Evre{[this] {
                          gecerliEkran()->findChild<QQuickItem*>(QStringLiteral("kelimeAramasi"))->setProperty("metin", QStringLiteral("te"));
                      },
                      [this] {
                          // Liste altı ve satırları temsilcidir: görsel ağaçta aranır.
                          const std::function<bool(const QQuickItem*)> gorunur = [&](const QQuickItem* o) {
                              const QList<QQuickItem*> l = o->childItems();
                              return (o->objectName() == QLatin1String("sozlukOnerisi0") && o->isVisible())
                                     || std::any_of(l.cbegin(), l.cend(), gorunur);
                          };
                          return gorunur(gecerliEkran());
                      },
                      QStringLiteral("kelimeler (sözlükte)")};
        if (ekran == QLatin1String("kelimeler-yazilamayan"))
            l << Evre{[this] {
                          AnytypeVekili::ornek()->sinamaOturum(QStringLiteral("serbest"), QString());
                          QObject* t = motor_.singletonInstance<QObject*>("KelamOkur", "KelimeTaslaklari");
                          if (!t)
                              return;
                          const QVariantMap bilgi{{QStringLiteral("kelime"), QStringLiteral("müteşâbihât")}};
                          QMetaObject::invokeMethod(t, "aramaKoy", Q_ARG(QVariant, QStringLiteral("müteşâbihât")),
                              Q_ARG(QVariant, QStringLiteral("Yirmi Beşinci Söz'deki müteşâbih âyetler bahsiyle karşılaştır.")),
                              Q_ARG(QVariant, bilgi),
                              Q_ARG(QVariant, QVariant()), Q_ARG(QVariant, true));
                          // Kaydı silinmiş sözcük (özette yok): taslağı hiç yazılamaz.
                          QMetaObject::invokeMethod(t, "taslakKoy", Q_ARG(QVariant, QStringLiteral("zühd|0")),
                              Q_ARG(QVariant, QStringLiteral("Zühd bahsini Lem'alar'daki İhlâs Risalesi'yle birlikte oku; "
                                                             "dünyayı terk değil, kalbin ona bağlanmaması.")),
                              Q_ARG(QVariant, QVariant()));
                      },
                      [this] {
                          QQuickItem* e = gecerliEkran();
                          QObject* p = e ? e->findChild<QObject*>(QStringLiteral("yazilamayanNotlarPenceresi")) : nullptr;
                          const QObject* t = motor_.singletonInstance<QObject*>("KelamOkur", "KelimeTaslaklari");
                          if (!p || !t || t->property("yazilamayanSayisi").toInt() != 2)
                              return false;
                          if (!p->property("opened").toBool()) {
                              if (!p->property("visible").toBool())
                                  QMetaObject::invokeMethod(p, "open");
                              return false;
                          }
                          return p->property("opacity").toReal() >= 1.0;
                      },
                      QStringLiteral("yazılamayan notlar")};
        return l;
    }
    // Notlar: kütüphaneden Sözler'in Notlar'ı; ilk satır (s. 312, bugün) seçili, bütün satırların sayfa etiketi ve
    // seçili satırın bağlamı hazır.
    if (ekran == QLatin1String("notlar"))
        return {kutuphane,
                Evre{[this] { gezgin("ac", QStringLiteral("Notlar"), {{QStringLiteral("kitap"), SOZLER}}); },
                     [this] {
                         QQuickItem* e = gecerliEkran();
                         if (!e || e->objectName() != QLatin1String("notlarEkrani"))
                             return false;
                         auto* m = qobject_cast<IsaretlerModeli*>(e->property("model").value<QObject*>());
                         if (!m || m->kitap() != SOZLER || m->tumu() != 14 || m->yerImleri() != 2
                             || m->kitaplar().isEmpty() || m->sayi() != 14)
                             return false;
                         for (int i = 0; i < m->sayi(); ++i)
                             if (!m->satir(i).value(QStringLiteral("yer")).toString().startsWith(QStringLiteral("s. ")))
                                 return false;
                         const QStringList ilkYerler{QStringLiteral("s. 312 · bugün"), QStringLiteral("s. 309 · dün"),
                                                     QStringLiteral("s. 301 · 28 Kasım"),
                                                     QStringLiteral("s. 296 · 27 Kasım")};
                         for (int i = 0; i < ilkYerler.size(); ++i)
                             if (m->satir(i).value(QStringLiteral("yer")).toString() != ilkYerler.at(i))
                                 return false;
                         if (m->secili() != 0) {
                             m->seciliAyarla(0);
                             return false;
                         }
                         return m->baglam().value(QStringLiteral("hazir")).toBool();
                     },
                     QStringLiteral("notlar")}};
    // Plan: Sözler s. 312'ye alınır (özgünü saklanır), Plan sabit saatli denetleyiciyle açılır; hesap gelince alınır.
    if (ekran == QLatin1String("plan")) {
        const auto konumlar = planKonumlari(*ortakKulliyat());
        Evre konum = konumEvresi(konumlar, QStringLiteral("plan konumları"));
        konum.yap = [this, konumlar, yap = konum.yap] {
            const QHash<QString, KitapDurumu> durumlar = VeriVekili::ornek()->kitapDurumlari();
            for (auto it = konumlar.cbegin(); it != konumlar.cend(); ++it)
                if (!asilKonumlar_.contains(it.key()))
                    asilKonumlar_.insert(it.key(), {durumlar.value(it.key()).konumJson,
                                                    durumlar.value(it.key()).ilerleme});
            yap();
        };
        return {kutuphane, konum,
                Evre{[this] {
                         if (!plan_) {
                             const QDateTime saat = planSaati();
                             // Motorun çocuğu: motor önce kök nesneleri (pencere, ekranlar) siler, çocuklarını
                             // sonra; denetleyici ekrandan (ve bu yakalayıcıdan) uzun yaşar. Pencerenin çocuğu
                             // olunca kapanışta ekranla birlikte yıkılıyor, onDestruction'da etkin(false) null'a
                             // düşüyordu. QML sahiplenmez.
                             plan_ = new PlanDenetleyici(VeriVekili::ornek(), ortakKulliyat(),
                                                         [saat] { return saat; }, &motor_);
                             QQmlEngine::setObjectOwnership(plan_, QQmlEngine::CppOwnership);
                         }
                         gezgin("ac", QStringLiteral("Plan"),
                                {{QStringLiteral("denetleyici"), QVariant::fromValue(static_cast<QObject*>(plan_.data()))}});
                     },
                     [this] {
                         const QQuickItem* e = gecerliEkran();
                         return e && e->objectName() == QLatin1String("planEkrani") && plan_ && plan_->hazir()
                                && e->property("plan").value<QObject*>() == plan_.data()
                                && plan_->gorunum().kitaplar.size() == 3;
                     },
                     QStringLiteral("plan")}};
    }
    // Orman: her ekran kendi sabit saatli denetleyicisiyle (öncekinin sahneleri karışmasın). Eşitleme kapısı
    // sabitlenir (fikstürde eşitleme kapalı): ada %37 büyüyen bugünün ağacıyla (tuvalin bugunlu fidanı), harita
    // bugünün ağacı dikilmiş; boş durumda kayıtlı günler ve plan yok sayılır; eşitleme kapalıda kapı kapalı.
    if (ekran.startsWith(QLatin1String("orman-"))) {
        const QString tur = ekran.mid(6);
        return {kutuphane,
                Evre{[this, tur] {
                         if (orman_)
                             orman_->deleteLater();
                         const QDateTime saat = planSaati();
                         orman_ = new OrmanDenetleyici(VeriVekili::ornek(), ortakKulliyat(), [saat] { return saat; },
                                                       &motor_);   // plan_ gibi: ekrandan uzun yaşar
                         QQmlEngine::setObjectOwnership(orman_, QQmlEngine::CppOwnership);
                         VeriVekili::ornek()->ormanHazirSabitle(tur != QLatin1String("esitleme-kapali"));
                         if (tur == QLatin1String("bos")) {
                             orman_->kaynakSabitle(QHash<QDate, bool>{}, false);
                             orman_->bugunSabitle(OrmanBugunu{false, 0, false});
                         } else if (tur == QLatin1String("harita")) {
                             orman_->bugunSabitle(OrmanBugunu{true, 1, true});
                         } else {
                             orman_->bugunSabitle(OrmanBugunu{true, double(0.37f), false});
                         }
                         gezgin("ac", QStringLiteral("Orman"),
                                {{QStringLiteral("denetleyici"), QVariant::fromValue(static_cast<QObject*>(orman_.data()))},
                                 {QStringLiteral("gorunum"),
                                  tur == QLatin1String("harita") ? QStringLiteral("harita") : QStringLiteral("ada")}});
                     },
                     [this, tur] {
                         const QQuickItem* e = gecerliEkran();
                         if (!e || e->objectName() != QLatin1String("ormanEkrani") || !orman_
                             || e->property("orman").value<QObject*>() != orman_.data())
                             return false;
                         if (orman_->hesaplaniyor() || !orman_->adaSahnesi().isValid()
                             || !orman_->dunyaSahnesi().isValid())
                             return false;
                         if (tur == QLatin1String("esitleme-kapali"))
                             return !orman_->hazir();
                         if (tur == QLatin1String("bos"))
                             return orman_->bos();
                         return orman_->hazir() && orman_->gunSayisi() >= 260;
                     },
                     QStringLiteral("orman")}};
    }
    // Anytype (Aşama 1 Task 2): motorsuz; AnytypeVekili'nin durumu sinamaDurumu ile sürülür, çağrılar kancada yutulur.
    // Kelimeler örnektir (gerçek bir hesabın ifadesi değil).
    if (ekran.startsWith(QLatin1String("anytype-")) || ekran.startsWith(QLatin1String("ayarlar-anytype"))) {
        using D = AnytypeVekili::Durum;
        const bool ayarlar = ekran.startsWith(QLatin1String("ayarlar-"));
        const QStringList ornek{QStringLiteral("elma"),  QStringLiteral("armut"), QStringLiteral("kiraz"),
                                QStringLiteral("dut"),   QStringLiteral("erik"),  QStringLiteral("incir"),
                                QStringLiteral("gül"),   QStringLiteral("hayat"), QStringLiteral("iz"),
                                QStringLiteral("kalem"), QStringLiteral("lale"),  QStringLiteral("mavi")};
        D durum = D::Kurulmamis;
        bool kurulu = false;
        QVariantMap ozellikler;
        if (ekran == QLatin1String("anytype-giris")) {
            ozellikler = {{QStringLiteral("mod"), QStringLiteral("giris")},
                          {QStringLiteral("hata"), QStringLiteral("Bu kelimelerle hesap bulunamadı.")}};
        } else if (ekran == QLatin1String("anytype-hazirlaniyor")) {
            durum = D::Baslatiliyor;
            ozellikler = {{QStringLiteral("mod"), QStringLiteral("giris")}};
        } else if (ekran == QLatin1String("anytype-yeni-hesap")) {
            durum = D::Baslatiliyor;
            kurulu = true;
            ozellikler = {{QStringLiteral("kelimeler"), QVariant(ornek)}};
        } else if (ekran == QLatin1String("anytype-kurulum-hatasi")) {
            durum = D::Hata;
            kurulu = true;
            ozellikler = {{QStringLiteral("kelimeler"), QVariant(ornek)},
                          {QStringLiteral("ifadeOnayli"), true},
                          {QStringLiteral("hata"), QStringLiteral("Anytype hazırlanamadı.")}};
        } else if (ekran == QLatin1String("anytype-ifade-yeniden")) {
            // P46: anahtar zinciri yok, ifade kaydedilmemişti; Okur yeniden açıldı (hesap belli, kurulu değil).
        } else if (ayarlar) {
            durum = ekran == QLatin1String("ayarlar-anytype-hata") || ekran == QLatin1String("ayarlar-anytype-cikis-acilamiyor")
                        ? D::Hata : D::Hazir;
            kurulu = true;
        }
        const bool engelSahne = ekran == QLatin1String("ayarlar-anytype-cikis-acilamiyor")   // A2A-38: 3 değişiklik bekliyor
                                || ekran == QLatin1String("ayarlar-anytype-cikis-alan-yok")
                                || ekran == QLatin1String("ayarlar-anytype-cikis-okur-kapali");
        const bool alanYok = ekran == QLatin1String("ayarlar-anytype-alan-yok")   // P30: beş dakikada bulunamadı
                             || ekran == QLatin1String("ayarlar-anytype-cikis-alan-yok");
        // Dal düzeltmesi: P46 (ifade bellekte), I1 (çıkış penceresi: 3 bekleyen, çevrimdışı), I3 (güncelleme + son hata).
        const bool ifadeBellekte = ekran == QLatin1String("ayarlar-anytype-ifade-kaydedilmiyor")
                                   || ekran == QLatin1String("anytype-ifade-yeniden");
        const bool yenidenGir = ekran == QLatin1String("anytype-ifade-yeniden");
        // Görev 8b (P48): "-cikis-bekle" çevrimiçi, 3 bekleyen + 2 yüklenmemiş (Gönderilene dek bekle / Yine de çık);
        // "-cikis-bekleniyor" bekleme sürüyor, çevrimdışı ("Bağlantı bekleniyor"); "-yine-de-cik" ikinci onay.
        const bool bekleSahne = ekran == QLatin1String("ayarlar-anytype-cikis-bekle");
        const bool bekleniyorSahne = ekran == QLatin1String("ayarlar-anytype-cikis-bekleniyor");
        const bool yineDeSahne = ekran == QLatin1String("ayarlar-anytype-yine-de-cik");
        const bool yuklenmemisSahne = ekran == QLatin1String("ayarlar-anytype-cikis-yuklenmemis") || bekleSahne || yineDeSahne;
        const bool cikis = ekran == QLatin1String("ayarlar-anytype-cikis") || yuklenmemisSahne || bekleniyorSahne || engelSahne;
        const bool cikisCevrimdisi = cikis && !yuklenmemisSahne && !engelSahne;
        const bool guncelle = ekran == QLatin1String("ayarlar-anytype-guncelle");
        const bool sunucuYok = ekran == QLatin1String("ayarlar-anytype-sunucu-yok");   // kapı 4, 2 değişiklik bekliyor
        const bool esitlenemiyor = ekran == QLatin1String("ayarlar-anytype-esitlenemiyor");   // m2: kapı 5, 2 değişiklik bekliyor
        const bool okurKapali = ekran == QLatin1String("ayarlar-anytype-okur-kapali")   // kapı 6, 2 değişiklik bekliyor
                                || ekran == QLatin1String("ayarlar-anytype-cikis-okur-kapali");   // C-I1
        const bool acilamiyor = ekran == QLatin1String("ayarlar-anytype-acilamiyor");
        const bool kelimeAktarimi = ekran == QLatin1String("ayarlar-anytype-kelime-aktarimi");   // Görev 8: 40/310 kelime
        const bool kaydetmiyor = ekran == QLatin1String("ayarlar-anytype-kaydetmiyor");
        // Aşama 3 Görev 7b: "acik" | "yok" | "hata" | "kaldirilmis"; öbür sahnelerde boş (Anytype var, seçenek kapalı).
        const QString arapca = ekran == QLatin1String("ayarlar-anytype-arapca") ? QStringLiteral("acik")
                               : ekran == QLatin1String("ayarlar-anytype-arapca-yok") ? QStringLiteral("yok")
                               : ekran == QLatin1String("ayarlar-anytype-arapca-hata") ? QStringLiteral("hata")
                               : ekran == QLatin1String("ayarlar-anytype-arapca-kaldirilmis") ? QStringLiteral("kaldirilmis")
                                                                                              : QString();
        const bool giris = ekran == QLatin1String("anytype-giris") || ekran == QLatin1String("anytype-hazirlaniyor");
        const auto kokEvresi = [this, durum, kurulu, ozellikler, ayarlar, alanYok, ifadeBellekte, yenidenGir, cikis, guncelle,
                                yuklenmemisSahne, bekleSahne, bekleniyorSahne, yineDeSahne, cikisCevrimdisi, sunucuYok, esitlenemiyor,
                                okurKapali, acilamiyor, kelimeAktarimi, kaydetmiyor, arapca] {
            AnytypeVekili* v = AnytypeVekili::ornek();
            v->sinamaKancasi([](const QString&, const QString&) {});
            v->sinamaAcilamiyor({});
            v->sinamaDurumu(durum, kurulu, true, QStringLiteral("0.51.15"));
            // Sahneler aynı vekili paylaşır: her biri kendi durumunu baştan kurar.
            v->sinamaIfadeSaklamasi(!ifadeBellekte, yenidenGir);
            v->sinamaAg(cikisCevrimdisi);
            v->sinamaYazmaKapisi(okurKapali ? 6 : esitlenemiyor ? 5 : sunucuYok ? 4 : cikisCevrimdisi ? 1 : 0);
            v->sinamaCikisBeklemesi(bekleniyorSahne, bekleniyorSahne ? 3 : -1);
            v->sinamaOturum(kaydetmiyor ? QStringLiteral("kaydetmiyor") : QStringLiteral("serbest"),
                            kaydetmiyor ? QStringLiteral("Ofis Mac") : QString());
            v->sinamaBekleyen(sunucuYok || esitlenemiyor || okurKapali || kaydetmiyor ? 2 : cikis && (!yuklenmemisSahne || bekleSahne || yineDeSahne) ? 3 : 0,
                              cikis || guncelle ? planSaati().addSecs(-20 * 60).toMSecsSinceEpoch() : 0,
                              guncelle ? 1 : 0);
            // Servisin gerçek ret metni (SayfaYazici, Android'le ortak fikstürde).
            v->sinamaHata(guncelle ? QStringLiteral("Bu kitabın Anytype sayfası Okur'un daha yeni bir sürümüyle yazılmış; "
                                                    "sayfayı güncellemek için Okur'u güncelle.")
                                   : QString());
            // R15: birleştirilemeyen çift sayfa uyarısı (servisin metniyle) aynı kırmızı satırların altında.
            v->sinamaCiftUyarilari(guncelle ? QStringList{QStringLiteral(
                                                  "“Sözler” için ikinci bir sayfa birleştirilemedi (kopyalanamayan içerik var); "
                                                  "Anytype'ta elle birleştir.")}
                                            : QStringList{});
            v->sinamaKelimeAktarim(kelimeAktarimi || kaydetmiyor ? 40 : 0, kelimeAktarimi || kaydetmiyor ? 310 : 0);
            if (acilamiyor)
                v->sinamaAcilamiyor(QStringLiteral("Okur'un veri dosyası şu an açılamıyor, Anytype bekliyor. "
                                                   "Kendiliğinden yeniden denenecek."));
            v->sinamaArapcaYaziTipi(!arapca.isEmpty() && arapca != QLatin1String("yok"),
                                    arapca == QLatin1String("yok") || arapca == QLatin1String("kaldirilmis") ? QStringLiteral("yok")
                                    : arapca == QLatin1String("hata") ? QStringLiteral("cssKapali")
                                                                       : QStringLiteral("hazir"),
                                    arapca == QLatin1String("hata") ? QStringLiteral("Anytype'ın custom.css dosyasına yazılamadı.")
                                                                    : QString());
            v->sinamaAlan(alanYok ? 1 : 0, false);
            if (alanYok)
                v->sinamaAktarimBeklemesi(2);
            if (ayarlar) {
                gezgin("kok", QStringLiteral("AyarlarEkrani"), {{QStringLiteral("sekme"), QStringLiteral("anytype")}});
            } else {
                gezgin("kok", QStringLiteral("AnytypeKurulum"), ozellikler);
            }
        };
        const auto hazir = [this, ayarlar, giris, ornek, cikis, yuklenmemisSahne, yineDeSahne, bekleniyorSahne] {
            const QQuickItem* e = gecerliEkran();
            if (!e)
                return false;
            if (ayarlar) {
                const QObject* b = e->findChild<QObject*>(QStringLiteral("anytypeBolumu"));
                if (e->objectName() != QLatin1String("ayarlarEkrani") || !b || !b->property("visible").toBool())
                    return false;
                if (!cikis)
                    return true;
                QObject* p = b->property("cikisPenceresi").value<QObject*>();
                // "Yine de çık" (düzeltme 1, m7): ikinci onay ilk pencerenin yerini alır (düğmenin yaptığı gibi): ilk pencere
                // kapanmış, onay tam görünür olunca hazır.
                QObject* y = b->findChild<QObject*>(QStringLiteral("anytypeYineDeCikPenceresi"));
                const bool onayda = yineDeSahne && y && (y->property("opened").toBool() || y->property("visible").toBool());
                if (onayda) {
                    // Onay açılınca yüklenmemiş yeniden sorulur (A2A-38): servisin yanıtı; düğme de çift tıklama gecikmesinden sonra canlı.
                    if (AnytypeVekili::ornek()->yuklenmemisNesne() != 2)
                        AnytypeVekili::ornek()->sinamaYuklenmemis(2);
                    return y->property("opened").toBool() && y->property("opacity").toReal() >= 1.0 && p
                        && !p->property("visible").toBool() && y->property("onayHazir").toBool();
                }
                if (p && !p->property("opened").toBool() && !p->property("visible").toBool())
                    QMetaObject::invokeMethod(p, "open");
                // Pencere açılırken yoklama "denetleniyor" der; servisin yanıtı: 2 nesne yüklenmedi.
                if (yuklenmemisSahne && p && p->property("opened").toBool() && AnytypeVekili::ornek()->yuklenmemisNesne() != 2)
                    AnytypeVekili::ornek()->sinamaYuklenmemis(2);
                if (bekleniyorSahne && p && p->property("ilkKalan").toInt() != 5)
                    p->setProperty("ilkKalan", 5);   // beklemenin başında 5 vardı: ilerleme 2/5
                const bool acik = p && p->property("opened").toBool() && p->property("opacity").toReal() >= 1.0;
                if (!yineDeSahne || !acik)
                    return acik;
                QMetaObject::invokeMethod(p, "close");
                if (y)
                    QMetaObject::invokeMethod(y, "open");
                return false;
            }
            if (e->objectName() != QLatin1String("anytypeKurulum"))
                return false;
            const QObject* panel = e->findChild<QObject*>(QStringLiteral("anytypePaneli"));
            if (!panel || panel->property("gosterilen").toReal() != panel->property("hedefYukseklik").toReal())
                return false;
            if (giris) {
                // 12 kutuyu örnek kelimelerle doldur (kutular ekran kurulunca gelir; doldurma yinelenebilir).
                // Delegeler QObject çocuğu değil, yalnız görsel çocuktur: öğe ağacında aranır.
                std::function<QQuickItem*(QQuickItem*, const QString&)> bul = [&bul](QQuickItem* k, const QString& ad)
                    -> QQuickItem* {
                    if (k->objectName() == ad)
                        return k;
                    for (QQuickItem* c : k->childItems())
                        if (QQuickItem* b = bul(c, ad))
                            return b;
                    return nullptr;
                };
                for (int i = 0; i < 12; ++i) {
                    QQuickItem* k = bul(const_cast<QQuickItem*>(e), QStringLiteral("kelimeKutusu_%1").arg(i));
                    if (!k)
                        return false;
                    if (k->property("text").toString() != ornek.at(i))
                        k->setProperty("text", ornek.at(i));
                }
            }
            return true;
        };
        return {Evre{kokEvresi, hazir, ekran}};
    }
    // baglan: kod adımı (paylaşım onayı verilmiş). Uygulamanın kendi kapısına dokunmamak için ayrı denetleyici.
    // baglan-baglanti-yok: aynı adımda kod formunun yerine bağlantı kartı.
    const bool kartli = ekran == QLatin1String("baglan-baglanti-yok");
    return {Evre{[this] {
                     auto* d = new BaglanDenetleyici;
                     baglanti_.reset(d);
                     d->paylasimiKabulEt();
                     gezgin("kok", QStringLiteral("Baglan"),
                            {{QStringLiteral("denetleyici"), QVariant::fromValue(static_cast<QObject*>(d))}});
                 },
                 [this, kartli] {
                     const QQuickItem* e = gecerliEkran();
                     const auto* d = qobject_cast<BaglanDenetleyici*>(baglanti_.get());
                     if (!e || e->objectName() != QLatin1String("baglanEkrani") || !d
                         || d->adim() != BaglanDenetleyici::Kod)
                         return false;
                     const QQuickItem* kart = e->findChild<QQuickItem*>(QStringLiteral("baglantiKarti"));
                     const QQuickItem* kod = e->findChild<QQuickItem*>(QStringLiteral("kodAlani"));
                     return kartli ? kart && kart->isVisible() && !kod : kod && !kart;
                 },
                 QStringLiteral("bağlan")}};
}

} // namespace kelam

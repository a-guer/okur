// Okur Sunum uçtan uca (tasarım 2026-12-26 §4): gerçek pencere (OkurSunum/SunumMain), sahte bir ev dizini, sentetik
// külliyat ve hem kayıt hem sözlük sunucusunun yerinde duran tek SahteHttpSunucusu. Asıl söz: sunumda gezinmek hiçbir iz
// bırakmaz. Okur'un klasörü bayt bayt aynı kalır, Sunum'un klasöründe yalnız ayar, kilit ve silinebilir önbellek olur,
// sunucuya yalnız sözlük uçları ve yalnız "kayitsiz": true ile gidilir. Anahtar zinciri bellek içindedir
// (AnahtarZinciriDeposu::sinamaArkaUcu): kullanıcının gerçek zincirine dokunulmaz.
//
// Kişi verisi de iz bırakmaz: ikinci bir sahte sunucu (SahteSunum, kayıt sunucusunun yerinde) iki uydurma kişinin
// notlarını, bakışlarını ve grupla paylaşılan bir kitabı verir. Hiçbiri diske yazılmaz (yalnız kitabın geçici kopyası,
// kapanınca silinir), sunucuya yalnız GET ile gidilir.
//
// İşlevler sıralıdır, aynı pencerede sürer. KELAM_SUNUM_EKRAN=<dizin> verilirse ekran görüntüleri oraya yazılır
// (o koşuda külliyat uydurma bir masaldır, bkz. gosteriKulliyati; KELAM_HERKUL verilirse odur ve içinde
// corpus/pirlanta/deneme.json de olmalı, okuma görüntüleri KELAM_SUNUM_KITAP'tan; xvfb-run ve QT_QPA_PLATFORM=xcb ile).
// KELAM_SUNUM_YALNIZ_KISILER: yalnız kişi ekranları.

#include "arayuz/Ayarlar.h"
#include "arayuz/SozlukVekili.h"
#include "arayuz/TekSurec.h"
#include "arayuz/VeriVekili.h"
#include "cekirdek/Kaynaklar.h"
#include "cekirdek/hesap/OkuyucuAnahtari.h"
#include "cekirdek/hesap/SirDeposu.h"
#include "cekirdek/isaret/IsaretRenkleri.h"
#include "sunum/SunumKurulumu.h"
#include "sunum/SunumOrtami.h"
#include "sunum/SunumVerisi.h"
#include "yardimci/SahteHttpSunucusu.h"
#include "yardimci/SahteSunum.h"

#include <QCryptographicHash>
#include <QDirIterator>
#include <QElapsedTimer>
#include <QGuiApplication>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QQmlApplicationEngine>
#include <QQmlComponent>
#include <QQuickItem>
#include <QQuickWindow>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QtTest>

#include <atomic>
#include <optional>

using namespace kelam;
using namespace Qt::StringLiterals;
using sinama::SahteHttpSunucusu;
using sinama::SahteSunum;
using Istek = SahteHttpSunucusu::Istek;
using Yanit = SahteHttpSunucusu::Yanit;

namespace {

const QString KITAP = u"herkul:pirlanta:deneme"_s;
const QByteArray ANAHTAR = QByteArray(43, 'k');

// Uydurma kişiler ve diskte hiçbir yerde görünmemesi gereken izleri.
const QString KISI = sinama::okurKimligi(1), OBUR_KISI = sinama::okurKimligi(2);
const QString KISI_ADI = u"Nurbanu"_s, KISI_NOTU = u"yalnız bellekte kalacak not"_s;
const QString OBUR_NOT = u"öbür kişinin uzun notu"_s, YERSIZ_NOT = u"yeri kaybolmuş not"_s, KELIME_NOTU = u"kelimeye yazılmış not"_s;
const QString GECICI_KISI = sinama::okurKimligi(3), GECICI_AD = u"Zehra"_s, GECICI_NOT = u"birazdan izni kalkacak not"_s;
const QString GRUP_KITABI = u"u-435a4425b1fe4c9fa0a42dd99a1a8b20"_s;
// Tek kişinin eklediği, grupla paylaşılmayan kitap: metni hiç istenmez ve açılmaz, yalnız alıntı görünür.
const QString KENDI_KITABI = u"u-0123456789abcdef0123456789abcdef"_s, KENDI_ADI = u"Dedemin Defteri"_s,
              KENDI_ALINTI = u"defterin kenarına düşülmüş söz"_s, KENDI_NOT = u"kimsenin açamayacağı kitaptan"_s;

QString ev;   // sahte HOME

bool yaz(const QString& yol, const QByteArray& icerik)
{
    QFile f(yol);
    return QDir().mkpath(QFileInfo(yol).path()) && f.open(QIODevice::WriteOnly) && f.write(icerik) == icerik.size();
}

QByteArray fikstur(const QString& ad)
{
    QFile f(u"" KELAM_DEPO_KOKU "/app/src/test/resources/sozluk/%1.json"_s.arg(ad));
    return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
}

QStringList dosyalar(const QString& dizin)
{
    QStringList l;
    QDirIterator i(dizin, QDir::Files | QDir::Hidden | QDir::System, QDirIterator::Subdirectories);
    while (i.hasNext())
        l << QDir(dizin).relativeFilePath(i.next());
    l.sort();
    return l;
}

// Okur'un üç klasörü: her dosya ve dizin (ad, boy, izin, değişme zamanı, içeriğin özeti).
QStringList okurunHali()
{
    QStringList l;
    for (const QString& kok : {ev + u"/.config/kelam-okur"_s, ev + u"/.local/share/kelam-okur"_s, ev + u"/.cache/kelam-okur"_s}) {
        l << kok;
        QDirIterator i(kok, QDir::AllEntries | QDir::Hidden | QDir::System | QDir::NoDotAndDotDot, QDirIterator::Subdirectories);
        while (i.hasNext()) {
            const QFileInfo b(i.next());
            QByteArray ozet;
            if (b.isFile()) {
                QFile f(b.filePath());
                if (!f.open(QIODevice::ReadOnly))
                    ozet = "okunamadı";
                else
                    ozet = QCryptographicHash::hash(f.readAll(), QCryptographicHash::Sha256).toHex();
            }
            l << u"%1|%2|%3|%4|%5"_s.arg(b.filePath()).arg(b.size()).arg(int(b.permissions()), 0, 16)
                     .arg(b.lastModified().toMSecsSinceEpoch()).arg(QLatin1StringView(ozet));
        }
    }
    l.sort();
    return l;
}

// Ekran görüntüleri için baştan sona uydurma küçük kitaplık; kişilerin izleri (kisileriCek) ilk kitaptadır.
bool gosteriKulliyati(const QString& kok)
{
    const auto sayfa = [](int no, const QStringList& paragraflar) {
        return QJsonObject{{u"pageNumber"_s, no}, {u"content"_s, u"<p>"_s + paragraflar.join(u"</p><p>"_s) + u"</p>"_s}};
    };
    const QString son = u"Akşam olunca zeytin ağacının altına bir kilim serilir, çay ocağa konurdu. Kimse acele etmezdi; anlatılacak "
                        "ne varsa sırasını beklerdi."_s;
    const QJsonArray masal{
        QJsonObject{{u"id"_s, u"a"_s}, {u"title"_s, u"Birinci Bahçe"_s}, {u"pages"_s, QJsonArray{
            sayfa(1, {u"Eski bahçenin kapısından girince insanı önce serin bir koku karşılar, sonra yaprakların arasından süzülen ışık "
                      "taş yolun üstüne düşerdi. Öğle sıcağında çocuklar zeytin ağacının gölgesine toplanır, dede de her seferinde başka "
                      "bir yerinden başladığı masalı anlatmaya koyulurdu."_s,
                      u"Masalda derin bir kuyu, kuyunun başında da suyu hiç eksilmeyen bir testi vardı. Testiden içen, unuttuğu bir "
                      "iyiliği hatırlarmış; hatırladıkça da içine ince bir ferahlık yayılırmış; yüzüne sessiz bir gülümseme yerleşir, gün boyu orada kalırmış."_s,
                      u"Dede tam burada susar, uzaktaki tepelere bakardı. O sustukça çocuklar masalın sonunu merak ederek birbirine "
                      "sokulurdu."_s}),
            sayfa(2, {son, u"Rüzgâr yaprakları çevirdikçe gölgeler yer değiştirir, taşların üstünde yeni resimler çizerdi."_s})}}},
        QJsonObject{{u"id"_s, u"b"_s}, {u"title"_s, u"İkinci Bahçe"_s}, {u"pages"_s, QJsonArray{
            sayfa(3, {u"İkinci bahçenin duvarı alçak, kapısı ise hep aralıktı. İçeri giren ilk iş olarak kuyunun başına gider, orada duran "
                      "testi dolu mu diye bakardı."_s, son}),
            sayfa(4, {u"Masal o yaz hiç bitmedi. Belki de dede bitmesini istemediği için her akşam yeni bir kapı açtı."_s})}}}};
    QJsonArray kitaplar{QJsonObject{{u"slug"_s, u"deneme"_s}, {u"title"_s, u"Dedenin Bahçesi"_s}}};
    bool oldu = yaz(kok + u"/corpus/pirlanta/deneme.json"_s, QJsonDocument(masal).toJson());
    const QStringList adlar{u"Kuyunun Başında"_s, u"Zeytin Ağacı"_s, u"Rüzgârlı Tepe"_s, u"Taş Yol"_s, u"Aralık Kapı"_s,
                            u"Uzun Bir Yaz"_s, u"Akşam Kilimi"_s, u"Suyun Sesi"_s};
    for (int n = 0; n < adlar.size(); ++n) {
        kitaplar << QJsonObject{{u"slug"_s, u"ek%1"_s.arg(n)}, {u"title"_s, adlar[n]}};
        oldu = oldu && yaz(kok + u"/corpus/pirlanta/ek%1.json"_s.arg(n),
                           QJsonDocument(QJsonArray{QJsonObject{{u"id"_s, u"e"_s}, {u"title"_s, adlar[n]},
                                                                {u"pages"_s, QJsonArray{sayfa(1, {son})}}}}).toJson());
    }
    return oldu && yaz(kok + u"/corpus/books.json"_s, QJsonDocument(QJsonArray{QJsonObject{{u"books"_s, kitaplar}}}).toJson());
}

QString goruntuDizini() { return qEnvironmentVariable("KELAM_SUNUM_EKRAN"); }

QQuickItem* bul(QQuickItem* kok, const QString& ad)
{
    if (!kok || !kok->isVisible())
        return nullptr;
    if (kok->objectName() == ad)
        return kok;
    const QList<QQuickItem*> cocuklar = kok->childItems();
    for (auto i = cocuklar.crbegin(); i != cocuklar.crend(); ++i)   // en üstteki önce
        if (QQuickItem* b = bul(*i, ad))
            return b;
    return nullptr;
}

} // namespace

class SunumSinamasi : public QObject {
    Q_OBJECT

    std::unique_ptr<SahteHttpSunucusu> sunucu_;
    std::unique_ptr<SahteSunum> kisiler_;
    std::unique_ptr<TekSurec> tek_;
    std::unique_ptr<QQmlApplicationEngine> motor_;
    QQuickWindow* pencere_ = nullptr;
    bool kapandi_ = false;
    QStringList okur_;
    std::atomic_bool destekli_ = false;
    std::atomic_int zincirYazimi_ = 0;

    QQuickItem* oge(const QString& ad) const { return bul(pencere_->contentItem(), ad); }
    QObject* ekran() const
    {
        QQuickItem* y = oge(u"yigin"_s);
        return y ? y->property("currentItem").value<QObject*>() : nullptr;
    }
    QString ekranAdi() const { return ekran() ? ekran()->objectName() : QString(); }
    QObject* parca(const char* ad) const { return ekran() ? ekran()->property(ad).value<QObject*>() : nullptr; }
    // Ekran geçişi sürerken StackView fareyi yutar (yanlış basış olmasın diye); tıklamadan önce bitmesi beklenir.
    bool gecisSuruyor() const
    {
        const QQuickItem* y = oge(u"yigin"_s);
        return y && y->property("busy").toBool();
    }
    // Yerin oturması: görünür olan öğe henüz dizilmemiş (Column bir sonraki karede yerleşir) ya da kayarak geliyor
    // (panel 180 ms) olabilir. Nokta, araya en az iki kare girmişken 50 ms hiç değişmediyse verilir; olmazsa boş.
    template <typename Yer>
    std::optional<QPointF> oturanYer(Yer yer)
    {
        std::optional<QPointF> son;
        int kare = 0;
        QElapsedTimer sure;
        const auto bag = connect(pencere_, &QQuickWindow::afterAnimating, this, [&] { ++kare; });
        const bool oturdu = QTest::qWaitFor([&] {
            const std::optional<QPointF> simdi = gecisSuruyor() ? std::nullopt : yer();
            if (!simdi || simdi != son) {
                son = simdi;
                kare = 0;
                sure.start();
            } else if (kare >= 2 && sure.elapsed() >= 50) {
                return true;
            }
            pencere_->update();   // duran sahnede de kare çizilsin
            return false;
        }, 5000);
        disconnect(bag);
        return oturdu ? son : std::nullopt;
    }
    bool tikla(const QString& ad)
    {
        const auto yer = oturanYer([&]() -> std::optional<QPointF> {
            const QQuickItem* o = oge(ad);
            if (!o || !o->isEnabled() || o->width() <= 0)
                return std::nullopt;
            return o->mapToScene({o->width() / 2, o->height() / 2});
        });
        if (yer)
            QTest::mouseClick(pencere_, Qt::LeftButton, {}, yer->toPoint());
        return yer.has_value();
    }
    // Görünen sayfadaki n'inci farklı kelimenin pencere noktası.
    QPoint kelimeNoktasi(int n = 0) const
    {
        QQuickItem* s = oge(u"tekSayfa"_s);
        QString son;
        for (int y = 6; s && y < 400; y += 12)
            for (int x = 4; x < s->width() - 4; x += 12) {
                QVariantMap d;
                QMetaObject::invokeMethod(s, "kelimeAt", Q_RETURN_ARG(QVariantMap, d), Q_ARG(QPointF, QPointF(x, y)));
                const QString k = d.value(u"kelime"_s).toString();
                if (k.isEmpty() || k == son)
                    continue;
                son = k;
                if (n-- == 0)
                    return s->mapToScene(QPointF(x, y)).toPoint();
            }
        return {};
    }
    QPoint oturanKelime(int n = 0)
    {
        return oturanYer([&]() -> std::optional<QPointF> {
            const QPoint p = kelimeNoktasi(n);
            return p.isNull() ? std::nullopt : std::optional<QPointF>(p);
        }).value_or(QPointF()).toPoint();
    }
    int mana() const   // sağlık ve (mananın ardından giden) kök dışındaki istekler
    {
        int n = 0;
        for (const Istek& i : sunucu_->istekler())
            n += i.yol != "/v1/saglik" && !i.yol.startsWith("/v1/kok/");
        return n;
    }
    // Bütün istekler: yalnız sözlük uçları; mana soranlar kayıtsız işaretli; hesap ya da anahtar başlığı yok.
    QString kotuIstek() const
    {
        static const QRegularExpression izinli(u"\\A(GET /v1/saglik|POST /v1/(bak|ifade|tdv-sor)|GET /v1/(tdv|kubbealti|kok)/[^/?]+|GET /v1/oneri\\?q=[^&]+)\\z"_s);
        for (const Istek& i : sunucu_->istekler()) {
            const QString satir = QString::fromLatin1(i.yontem + ' ' + i.yol);
            if (!izinli.match(satir).hasMatch())
                return satir;
            if (i.yontem == "POST" && QJsonDocument::fromJson(i.govde).object().value(u"kayitsiz"_s) != QJsonValue(true))
                return satir + u" kayitsiz değil"_s;
            if (i.basliklar.contains("authorization") || i.govde.contains(ANAHTAR))
                return satir + u" anahtar taşıyor"_s;
        }
        return {};
    }
    // Kişi uçları: yalnız okunur, anahtarla, gövdesiz.
    QString kotuKisiIstegi() const
    {
        static const QRegularExpression izinli(
            u"\\A/v1/sunum/(okurlar|okur/o[0-9a-f]{24}/kayitlar\\?since=\\d+&limit=\\d+|kitap/u-[0-9a-f]{32}/(paket|dosya/.*))\\z"_s);
        for (const Istek& i : kisiler_->http().istekler())
            if (i.yontem != "GET" || !i.govde.isEmpty() || !izinli.match(QString::fromLatin1(i.yol)).hasMatch()
                || i.basliklar.value("authorization") != "Bearer " + ANAHTAR)
                return QString::fromLatin1(i.yontem + ' ' + i.yol);
        return {};
    }
    // Kişinin adı, kimliği, notu, kelimesi ve anahtar, Okur'unki dışında hiçbir dosyada yok.
    QString diskteKisiIzi() const
    {
        for (const QString& d : dosyalar(ev)) {
            QFile f(ev + u'/' + d);
            if (d.contains(u"/kelam-okur/"_s) || !f.open(QIODevice::ReadOnly))
                continue;
            const QByteArray icerik = f.readAll();
            for (const QString& iz : {KISI_ADI, KISI_NOTU, OBUR_NOT, YERSIZ_NOT, KELIME_NOTU, GECICI_AD, GECICI_NOT, KISI, OBUR_KISI, GECICI_KISI,
                                      KENDI_KITABI, KENDI_ADI, KENDI_ALINTI, KENDI_NOT, u"kavuşmak"_s, QString::fromLatin1(ANAHTAR)})
                for (const QByteArray& b : {iz.toUtf8(), QByteArray(reinterpret_cast<const char*>(iz.utf16()), iz.size() * 2)})
                    if (icerik.contains(b) || d.contains(iz))
                        return d + u": "_s + iz;
        }
        return {};
    }
    QString yazi(const QString& ad) const { return oge(ad) ? oge(ad)->property("text").toString() : QString(); }
    QList<QQuickItem*> etiketler() const
    {
        QList<QQuickItem*> l;
        if (QQuickItem* k = oge(u"kisiEtiketleri"_s))
            for (QQuickItem* e : k->childItems())
                if (e->objectName() == u"kisiEtiketi" && e->isVisible())
                    l << e;
        return l;
    }
    // Etiketlerin n'incisi yukarıdan; basılır.
    bool etiketeBas(int n = 0)
    {
        const auto yer = oturanYer([&]() -> std::optional<QPointF> {
            const auto l = etiketler();
            return n < l.size() ? std::optional(l[n]->mapToScene({l[n]->width() / 2, l[n]->height() / 2})) : std::nullopt;
        });
        if (yer)
            QTest::mouseClick(pencere_, Qt::LeftButton, {}, yer->toPoint());
        return yer.has_value();
    }
    void menudeSec(const QString& kisi)
    {
        QVERIFY(tikla(u"kisilerDugmesi"_s));
        QVERIFY(tikla(u"kisi_"_s + kisi));
        QTest::keyClick(pencere_, Qt::Key_Escape);
        QTRY_VERIFY(!oge(u"kisiListesi"_s));
    }
    // Uçuşan geçici kişi: bir notu ve grupla paylaştığı bir kitabı var.
    void geciciKisi()
    {
        Bolum bolum;
        bolum.metin = u"bahçedeki zeytin ağacı rüzgârla sallanırken"_s;
        kisiler_->okur(GECICI_KISI, GECICI_AD);
        kisiler_->kayit(GECICI_KISI, u"not"_s, u"z1"_s, sinama::notBelgesi(KITAP, bolum, u"bahçedeki"_s, GECICI_NOT, u"@highlight-slot:3:40"_s));
        SunumVerisi* v = SunumVerisi::ornek();
        v->yenidenDene();
        QTRY_COMPARE(v->kisiler()->sayi(), 3);
        v->sec(GECICI_KISI, true);
        QTRY_VERIFY(v->ozet(GECICI_KISI));
    }
    // Ulaşılamadan geçen 60 sn beklenmez.
    void gizlemeSuresiDolsun()
    {
        QTimer* saat = SunumVerisi::ornek()->findChild<QTimer*>(u"gizleme"_s);
        QVERIFY(saat && saat->isActive());
        const int sure = saat->interval();
        saat->start(0);
        QTRY_VERIFY(SunumVerisi::ornek()->gizli());
        saat->setInterval(sure);
        saat->stop();
    }
    void izniKalkti()
    {
        kisiler_->cikar(GECICI_KISI);
        SunumVerisi::ornek()->yenidenDene();
        QTRY_COMPARE(SunumVerisi::ornek()->kisiler()->sayi(), 2);
    }
    // Görünen sayfadaki ilk `kelime`ye basılır.
    // Kişi sayfasında iki gün önceki okuma çubuğunun üstüne gelir.
    bool gunuGoster()
    {
        const auto yer = oturanYer([&]() -> std::optional<QPointF> {
            const QQuickItem* c = oge(u"gunCubuklari"_s);
            return c ? std::optional(c->mapToScene({c->width() * 27.5 / 30, c->height() / 2})) : std::nullopt;
        });
        if (yer) {
            QTest::mouseMove(pencere_, QPoint(300, 30));   // imleç zaten oradaysa hareket olayı doğmaz
            QTest::mouseMove(pencere_, yer->toPoint());
        }
        return yer.has_value();
    }
    bool kelimeyeBas(const QString& kelime)
    {
        if (!QTest::qWaitFor([&] { return !gecisSuruyor(); }))
            return false;
        QQuickItem* s = oge(u"tekSayfa"_s);
        for (int y = 6; s && y < 400; y += 8)
            for (int x = 4; x < s->width() - 4; x += 8) {
                QVariantMap d;
                QMetaObject::invokeMethod(s, "kelimeAt", Q_RETURN_ARG(QVariantMap, d), Q_ARG(QPointF, QPointF(x, y)));
                if (d.value(u"kelime"_s).toString() != kelime)
                    continue;
                QTest::mouseClick(pencere_, Qt::LeftButton, {}, s->mapToScene(QPointF(x + 4, y + 4)).toPoint());
                return true;
            }
        return false;
    }
    void basaDon()
    {
        QCOMPARE(ekranAdi(), u"okumaEkrani"_s);
        QTest::keyClick(pencere_, Qt::Key_Home);
        QTRY_COMPARE(parca("okuyucu")->property("sira").toInt(), 0);
    }
    void kitabiAc(const QString& kitap = KITAP)
    {
        if (goruntuDizini().isEmpty())
            QVERIFY(tikla(u"kart_"_s + kitap));
        else   // gerçek külliyatta kart ekranın dışında olabilir
            QVERIFY(QMetaObject::invokeMethod(ekran(), "kitapAc", Q_ARG(QVariant, kitap)));
        QTRY_COMPARE(ekranAdi(), u"okumaEkrani"_s);
        QTRY_VERIFY(parca("okuyucu") && parca("okuyucu")->property("hazir").toBool());
        QTRY_VERIFY(!oge(u"yigin"_s)->property("busy").toBool());
        QTRY_VERIFY(!kelimeNoktasi().isNull());
    }

private slots:
    void initTestCase()
    {
        if (QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) != ev + u"/.local/share"_s
            || QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) != ev + u"/.config"_s)
            QSKIP("Bu işletim sisteminde sahte ev dizini geçerli değil");
        sunucu_ = std::make_unique<SahteHttpSunucusu>([this](const Istek& i) -> Yanit {
            if (i.yol == "/v1/saglik" && destekli_)
                return {200, R"({"durum":"ok","kayitsiz":true,"tdv_sor":true,"tdv_sor_genel":true})"};
            if (i.yol == "/v1/tdv-sor")
                return {200, fikstur(u"tdv-sor-madde"_s)};
            if (i.yol == "/v1/tdv/degirmenci")
                return {200, fikstur(u"tdv-soru-maddesi"_s)};
            if (i.yol.startsWith("/v1/kok/"))
                return {200, fikstur(u"kok-acik"_s)};
            if (i.yol == "/v1/saglik")
                return {200, R"({"durum":"ok"})"};
            if (i.yol == "/v1/bak")
                return {200, fikstur(u"bak-ihlas"_s)};
            if (i.yol.startsWith("/v1/tdv/"))
                return {200, fikstur(u"tdv-ihlas"_s)};
            if (i.yol.startsWith("/v1/oneri?q="))
                return Yanit{200, R"([{"kaynak":"tdv","id":"ihlas","baslik":"İHLÂS"}])"};
            if (i.yol.startsWith("/v1/kubbealti/"))
                return {200, fikstur(u"kubbealti-694355"_s)};
            return {404, "{}"};
        });
        kisiler_ = std::make_unique<SahteSunum>();
        kisiler_->okur(KISI, KISI_ADI);
        kisiler_->okur(OBUR_KISI, u"Veli"_s);
        Bolum bolum;   // main'in uydurma külliyatının ilk makalesi; yer alıntıdan bulunur
        bolum.metin = u"bahçedeki zeytin ağacı rüzgârla sallanırken"_s;
        kisiler_->kayit(KISI, u"not"_s, u"n1"_s, sinama::notBelgesi(KITAP, bolum, u"zeytin ağacı"_s, KISI_NOTU, u"@highlight-slot:1:40"_s));
        kisiler_->kayit(KISI, u"sozcuk"_s, u"kavusmak|"_s, sinama::sozcukBelgesi(u"kavuşmak"_s));
        kisiler_->kayit(KISI, u"sozcuk_bakis"_s, u"b1"_s, sinama::bakisBelgesi(u"kavusmak|"_s, KITAP, bolum, u"rüzgârla"_s));
        kisiler_->kayit(KISI, u"okuma_kaydi"_s, KITAP + u":2026-01-02:cbir"_s, sinama::sureBelgesi(600'000));
        kisiler_->kayit(KISI, u"kitaplarim"_s, GRUP_KITABI, sinama::eklenenBelgesi(u"Uydurma Kitap"_s));
        kisiler_->paylas(GRUP_KITABI, true);
        kisiler_->kayit(KISI, u"not"_s, u"yersiz"_s, sinama::notBelgesi(KITAP, bolum, u"metinde hiç geçmeyen söz"_s, YERSIZ_NOT, u"@highlight-slot:1:40"_s));
        kisiler_->kayit(KISI, u"sozcuk_notu"_s, u"kn1"_s, sinama::kelimeNotuBelgesi(u"kavusmak|"_s, KELIME_NOTU));
        kisiler_->kayit(OBUR_KISI, u"not"_s, u"v1"_s, sinama::notBelgesi(KITAP, bolum, u"ağacı rüzgârla"_s, OBUR_NOT, u"@highlight-slot:2:40"_s));
        // Dolu bir Okur: bağlantısı da var (başka adres). Sunum onu okusaydı kurulum ekranı açılmazdı.
        QVERIFY(yaz(ev + u"/.config/kelam-okur/kelam-okur.ini"_s,
                    "[baglanti]\nkayitSunucusu=http://127.0.0.1:9\nsozlukSunucusu=http://127.0.0.1:9\n[okuma]\npunto=27\n"));
        for (const QString& ad : {u"okur.sqlite"_s, u"okur.sqlite-wal"_s, u"sozluk-onbellek.sqlite"_s, u"sirlar.json"_s,
                                  u"okur.kilit"_s, u"kitaplarim/u-deneme/book.json"_s, u"hatalar/hata.jsonl"_s})
            QVERIFY(yaz(ev + u"/.local/share/kelam-okur/"_s + ad, "okurun " + ad.toUtf8()));
        QVERIFY(yaz(ev + u"/.cache/kelam-okur/arama-v1.bin"_s, "okurun arama dizini"));
        okur_ = okurunHali();
        QVERIFY(okur_.size() > 10);

        tek_ = std::make_unique<TekSurec>();
        QVERIFY(tek_->ilkMi(sunum::UYGULAMA));   // Okur'un kilit dosyası yerinde dururken
        sunum::kur(*qGuiApp);
        motor_ = std::make_unique<QQmlApplicationEngine>();
        motor_->loadFromModule("OkurSunum", "SunumMain");
        QVERIFY(!motor_->rootObjects().isEmpty());
        pencere_ = qobject_cast<QQuickWindow*>(motor_->rootObjects().constFirst());
        QVERIFY(pencere_);
        QVERIFY(QTest::qWaitForWindowExposed(pencere_));
    }

    void init()
    {
        if (!pencere_ && !kapandi_)
            QSKIP("Pencere yok");
        QTest::failOnWarning(QRegularExpression(u"qrc:"_s));   // QML hatası ya da uyarısı
    }

    // Kayıt yazan hiçbir parça kurulmaz.
    void yazan_parca_yok()
    {
        QVERIFY(!VeriVekili::ornek()->servis());
        QCOMPARE(Kaynaklar::uygulamaAdi(), u"okur-sunum"_s);
        const QDir qml(u"" KELAM_DEPO_KOKU "/masaustu/sunum/qml"_s);
        const QStringList dosya = qml.entryList({u"*.qml"_s});
        QVERIFY(dosya.size() >= 7);
        static const QRegularExpression yazan(
            u"\\b(OkuyucuDenetleyici|LugatDenetleyici|KutuphaneModeli|IsaretDenetleyici|IsaretVekili|SureIzleyici|AnytypeVekili|"
            "DefterPaneli|LugatPaneli|SecimCubugu|konumYaz|notYaz)\\b"_s);
        for (const QString& ad : dosya) {
            QFile f(qml.filePath(ad));
            QVERIFY(f.open(QIODevice::ReadOnly));
            const auto e = yazan.match(QString::fromUtf8(f.readAll()));
            QVERIFY2(!e.hasMatch(), qPrintable(ad + u": "_s + e.captured()));
        }
    }

    void ilk_acilista_baglanti_ve_anahtar_istenir()
    {
        QTRY_COMPARE(ekranAdi(), u"sunumKurulumEkrani"_s);
        QVERIFY(!SunumKurulumu::ornek()->baglantiVar());
        QVERIFY(oge(u"baglantiKartiDugmesi"_s));
        const QString dosya = ev + u"/indirilen/okur-baglanti.json"_s;
        const QString adres = sunucu_->adres().toString(QUrl::StripTrailingSlash);
        const QString kayitAdresi = kisiler_->adres().toString(QUrl::StripTrailingSlash);
        QVERIFY(yaz(dosya, QJsonDocument(QJsonObject{{u"tur"_s, u"okur-baglanti"_s},
                                                     {u"surum"_s, 1},
                                                     {u"kayitSunucusu"_s, kayitAdresi},
                                                     {u"sozlukSunucusu"_s, adres},
                                                     {u"yoneticiAnahtari"_s, OkuyucuAnahtari::acikBase64(
                                                                                 OkuyucuAnahtari::uret().acikNokta)}})
                               .toJson()));
        QCOMPARE(SunumKurulumu::ornek()->baglantiIceAktar(QUrl::fromLocalFile(dosya)), QString());
        QVERIFY(SunumKurulumu::ornek()->baglantiVar());

        QTRY_VERIFY(oge(u"anahtarGirdisi"_s));   // dosyada sunum anahtarı yok
        QVERIFY(tikla(u"anahtarGirdisi"_s));
        QQuickItem* girdi = oge(u"anahtarGirdisi"_s);
        QVERIFY(girdi->hasActiveFocus());
        girdi->setProperty("text", u"kisa"_s);
        QTest::keyClick(pencere_, Qt::Key_Return);
        QCOMPARE(ekranAdi(), u"sunumKurulumEkrani"_s);
        QVERIFY(!oge(u"anahtarHatasi"_s)->property("text").toString().isEmpty());
        QCOMPARE(girdi->property("displayText").toString().contains(u"kisa"_s), false);   // gizli yazılır
        girdi->setProperty("text", QString::fromLatin1(ANAHTAR.first(20) + "\n " + ANAHTAR.sliced(20)));
        QTest::keyClick(pencere_, Qt::Key_Return);
        QTRY_COMPARE(ekranAdi(), u"sunumKitapligi"_s);
        QVERIFY(SunumKurulumu::ornek()->hazir());
        QCOMPARE(zincirYazimi_.load(), 1);
        QCOMPARE(sunum::sirDeposu()->oku(SunumKurulumu::ANAHTAR_ADI), std::optional<QByteArray>(ANAHTAR));
    }

    // Kurulum bitince kişi verisi kendiliğinden bağlanır; seçilen kişinin izleri yerini bulur, grubun kitabı iner.
    void kisi_verisi_gelir()
    {
        SunumVerisi* v = SunumVerisi::ornek();
        QTRY_COMPARE(v->durum(), SunumVerisi::Durum::Bagli);
        QCOMPARE(v->kisiler()->sayi(), 2);
        QCOMPARE(v->kisiler()->seciliSayisi(), 0);
        v->hepsiniSec(true);
        QTRY_COMPARE(v->gorunenler().size(), 2);
        v->bolumleriIste(KITAP, {0, 1});
        QTRY_VERIFY(v->bolumIsaretleri(KISI, KITAP, 0));
        if (goruntuDizini().isEmpty())
            QCOMPARE(v->bolumIsaretleri(KISI, KITAP, 0)->isaretler.size(), 2);
        v->istatistik(KISI, KITAP);
        QTRY_VERIFY(v->istatistik(KISI, KITAP).yerBelli);
        QCOMPARE(v->istatistik(KISI, KITAP).sure, 600'000);
        QTRY_COMPARE(v->grupKitaplari().value(0).durum, sunum::PaylasilanKitap::Durum::Hazir);
        QVERIFY(QFile::exists(ev + u"/.cache/okur-sunum/kitaplarim/"_s + GRUP_KITABI + u"/book.json"_s));
        QCOMPARE(diskteKisiIzi(), QString());
    }

    void anahtar_bicimi()
    {
        QVERIFY(SunumKurulumu::anahtarGecerli(QString(43, u'A')));
        QVERIFY(SunumKurulumu::anahtarGecerli(QString(43, u'_') + u"=\n"_s));
        QVERIFY(SunumKurulumu::anahtarGecerli(QString(64, u'f')));
        QVERIFY(!SunumKurulumu::anahtarGecerli({}));
        QVERIFY(!SunumKurulumu::anahtarGecerli(QString(42, u'A')));
        QVERIFY(!SunumKurulumu::anahtarGecerli(QString(64, u'g')));
        QVERIFY(!SunumKurulumu::anahtarGecerli(QString(42, u'A') + u'/'));
    }

    void kisiler_menusu()
    {
        SunumVerisi* v = SunumVerisi::ornek();
        QCOMPARE(yazi(u"kisilerDugmesi"_s), u"Kişiler · 2"_s);
        QVERIFY(tikla(u"kisilerDugmesi"_s));
        QTRY_VERIFY(oge(u"kisi_"_s + KISI) && oge(u"kisi_"_s + OBUR_KISI));
        QVERIFY(!oge(u"kisilerBos"_s));
        QCOMPARE(oge(u"kisi_"_s + KISI)->property("etiket").toString(), u'@' + KISI_ADI);
        QCOMPARE(oge(u"kisi_"_s + KISI)->property("altYazi").toString(), u"2 not, 1 kelime"_s);
        QVERIFY(tikla(u"kisi_"_s + KISI));
        QCOMPARE(v->kisiler()->seciliSayisi(), 1);
        QVERIFY(!v->kisiler()->seciliMi(KISI));
        // Klavye: ↓ ikinci kişiye, Boşluk bırakır.
        QTest::keyClick(pencere_, Qt::Key_Down);
        QTest::keyClick(pencere_, Qt::Key_Space);
        QCOMPARE(v->kisiler()->seciliSayisi(), 0);
        QCOMPARE(yazi(u"hepsiniSecDugmesi"_s), u"Hepsini seç"_s);
        QVERIFY(tikla(u"hepsiniSecDugmesi"_s));
        QCOMPARE(v->kisiler()->seciliSayisi(), 2);
        QCOMPARE(yazi(u"hepsiniSecDugmesi"_s), u"Hepsini bırak"_s);
        QTest::keyClick(pencere_, Qt::Key_Escape);
        QTRY_VERIFY(!oge(u"kisiListesi"_s));
        QCOMPARE(ekranAdi(), u"sunumKitapligi"_s);
    }

    // Menünün boş ve hatalı hâlleri; sorun geçince kendine gelir.
    void kisiler_menusunun_halleri()
    {
        using Ariza = SahteSunum::Ariza;
        SunumVerisi* v = SunumVerisi::ornek();
        QVERIFY(tikla(u"kisilerDugmesi"_s));
        kisiler_->ariza(Ariza::Kopuk);
        v->yenidenDene();
        QTRY_VERIFY(oge(u"kisilerUyarisi"_s));   // kişiler daha duruyor
        QVERIFY(oge(u"kisi_"_s + KISI));
        kisiler_->ariza(Ariza::Yanlis401);
        v->yenidenDene();
        QTRY_COMPARE(yazi(u"kisilerBos"_s), u"Anahtar geçerli değil"_s);
        QVERIFY(oge(u"anahtarDegistirDugmesi"_s));
        kisiler_->ariza(Ariza::Kopuk);
        v->yenidenDene();
        QTRY_COMPARE(yazi(u"kisilerBos"_s), u"Bağlantı yok"_s);
        kisiler_->ariza(Ariza::Yok);
        kisiler_->bosListe(true);
        QVERIFY(tikla(u"yenidenDeneDugmesi"_s));
        QTRY_COMPARE(yazi(u"kisilerBos"_s), u"Henüz kimse izin vermedi"_s);
        QVERIFY(!oge(u"yenidenDeneDugmesi"_s));
        kisiler_->bosListe(false);
        v->yenidenDene();
        QTRY_VERIFY(oge(u"kisi_"_s + KISI));
        QCOMPARE(v->kisiler()->seciliSayisi(), 0);
        v->hepsiniSec(true);
        QTRY_COMPARE(v->gorunenler().size(), 2);
        QTest::keyClick(pencere_, Qt::Key_Escape);
        QTRY_VERIFY(!oge(u"kisiListesi"_s));
    }

    // Grupla paylaşılan kitap rafta; hazır olunca açılır.
    void grubun_kitabi_acilir()
    {
        QTRY_VERIFY(SunumVerisi::ornek()->grupRafi().value(0).toMap().value(u"hazir"_s).toBool());
        QTRY_VERIFY(oge(u"kart_"_s + GRUP_KITABI));
        QVERIFY(tikla(u"kart_"_s + GRUP_KITABI));
        QTRY_COMPARE(ekranAdi(), u"okumaEkrani"_s);
        QTRY_VERIFY(parca("okuyucu")->property("hazir").toBool());
        QCOMPARE(parca("okuyucu")->property("kitapBasligi").toString(), u"Uydurma Kitap"_s);
        QTRY_VERIFY(!oge(u"yigin"_s)->property("busy").toBool());
        // Paylaşım kalkınca (burada: kitabı bilen kalmayınca) açık kitap kapanır.
        kisiler_->kayit(KISI, u"kitaplarim"_s, GRUP_KITABI, {}, true);
        SunumVerisi::ornek()->yenidenDene();
        QTRY_COMPARE(ekranAdi(), u"sunumKitapligi"_s);
        QTRY_VERIFY(!oge(u"yigin"_s)->property("busy").toBool());
        QVERIFY(!oge(u"kart_"_s + GRUP_KITABI));
        kisiler_->kayit(KISI, u"kitaplarim"_s, GRUP_KITABI, sinama::eklenenBelgesi(u"Uydurma Kitap"_s));
        SunumVerisi::ornek()->yenidenDene();
        QTRY_VERIFY(oge(u"kart_"_s + GRUP_KITABI));
    }

    // Sınamanın kendi eli: yeni görünen öğe henüz dizilmemiş ya da kayarak geliyorken de tıklama son yerine
    // gider. Erken basılırsa araya giren dizilim öğeyi noktanın altından çeker, basmayı başka parça alır; kayıt yasağı
    // sınaması arada bir bundan düşüyordu.
    void tiklama_yerlesmeyi_bekler()
    {
        QQmlComponent c(motor_.get());
        c.setData(R"(
            import QtQuick
            MouseArea {   // alttaki kitaplık tıklanmasın
                id: kok
                property int sayi: 0
                property real basilanYer: -1
                anchors.fill: parent
                MouseArea {
                    objectName: "yerlesenDugme"
                    width: 200
                    height: 30
                    onPressed: kok.basilanYer = y
                    onClicked: ++kok.sayi
                    // Önce dizilim (olay döngüsünde, tek adımda), sonra 180 ms kayma.
                    Component.onCompleted: Qt.callLater(() => { y = 100; kayma.start() })
                    NumberAnimation on y { id: kayma; running: false; to: 200; duration: 180; easing.type: Easing.OutCubic }
                }
            })", QUrl());
        const std::unique_ptr<QObject> nesne(c.createWithInitialProperties(
            {{u"parent"_s, QVariant::fromValue(pencere_->contentItem())}}));
        QVERIFY2(nesne, qPrintable(c.errorString()));
        QVERIFY(tikla(u"yerlesenDugme"_s));
        QCOMPARE(nesne->property("basilanYer").toReal(), 200.0);
        QCOMPARE(nesne->property("sayi").toInt(), 1);
    }

    // Sunucu "kayitsiz": true demiyor: kelime hiç sorulmaz, nedeni panelde yazar; sunucu güncellenince aynı panel dolar.
    void destek_yoksa_mana_istenmez()
    {
        kitabiAc();
        QTest::mouseClick(pencere_, Qt::LeftButton, {}, oturanKelime());
        QTRY_VERIFY(oge(u"sunumLugatPaneli"_s));
        QTRY_VERIFY(oge(u"kayitsizYokNedeni"_s));
        QCOMPARE(mana(), 0);
        goruntu(u"kayitsiz-yok"_s);
        destekli_ = true;
        QVERIFY(tikla(u"yenidenBakDugmesi"_s));
        QTRY_COMPARE(parca("lugat")->property("durum").toString(), u"sonuc"_s);
        QVERIFY(!oge(u"kayitsizYokNedeni"_s));
        QCOMPARE(mana(), 1);
        QVERIFY(tikla(u"lugatKapat"_s));
        QTRY_VERIFY(!oge(u"sunumLugatPaneli"_s));
    }

    void gezinme_ve_buyuk_pencere()
    {
        QCOMPARE(ekranAdi(), u"okumaEkrani"_s);
        QObject* oku = parca("okuyucu");
        QCOMPARE(oku->property("kitap").toString(), KITAP);
        const int ilk = oku->property("sira").toInt();
        QTest::keyClick(pencere_, Qt::Key_Right);
        QTRY_COMPARE(oku->property("sira").toInt(), ilk + 1);
        QTRY_VERIFY(!kelimeNoktasi(3).isNull());
        const int once = mana();
        QTest::mouseClick(pencere_, Qt::LeftButton, {}, oturanKelime(3));
        QTRY_COMPARE(parca("lugat")->property("durum").toString(), u"sonuc"_s);
        QCOMPARE(mana(), once + 1);
        // Karttan büyük pencere
        QObject* buyuk = parca("buyukPencere");
        for (const char* tur : {"tdv", "kubbealti"}) {
            QVERIFY(QMetaObject::invokeMethod(parca("lugat"), "maddeAc", Q_ARG(QString, QString::fromLatin1(tur))));
            QTRY_VERIFY(buyuk->property("opened").toBool());
            QObject* madde = buyuk->property("madde").value<QObject*>();
            QTRY_COMPARE(madde->property("durum").toString(), u"hazir"_s);
            QCOMPARE(madde->property("sayi").toInt(), 0);   // açılış sayılmaz
            QTest::keyClick(pencere_, Qt::Key_Escape);
            QTRY_VERIFY(!buyuk->property("visible").toBool());
        }
        QTest::keyClick(pencere_, Qt::Key_Escape);   // önce panel
        QTRY_VERIFY(!oge(u"sunumLugatPaneli"_s));
        QCOMPARE(ekranAdi(), u"okumaEkrani"_s);
        // Sözlükte ara (Ctrl+K): açılan madde burada da sayılmaz.
        QTest::keyClick(pencere_, Qt::Key_K, Qt::ControlModifier);
        QTRY_VERIFY(oge(u"sozlukAramaAlani"_s) && oge(u"sozlukAramaAlani"_s)->hasActiveFocus());
        for (const char h : {'i', 'h', 'l'})
            QTest::keyClick(pencere_, h);
        QTRY_VERIFY(oge(u"sozlukOnerisi0"_s));
        QTest::keyClick(pencere_, Qt::Key_Return);
        QTRY_VERIFY(buyuk->property("opened").toBool());
        QTRY_COMPARE(buyuk->property("madde").value<QObject*>()->property("durum").toString(), u"hazir"_s);
        QCOMPARE(buyuk->property("madde").value<QObject*>()->property("sayi").toInt(), 0);
        // Kutu kapanınca tuşlar açılan pencerenindir: Esc onu kapatır, kitabı değil (Qt 6.12'de odak okumaya dönüyordu).
        QTRY_VERIFY(!oge(u"sozlukAramaAlani"_s));
        QTRY_VERIFY(buyuk->property("activeFocus").toBool());
        QTest::keyClick(pencere_, Qt::Key_Escape);
        QCOMPARE(ekranAdi(), u"okumaEkrani"_s);
        QTRY_VERIFY(!buyuk->property("visible").toBool());
        QTRY_VERIFY(qobject_cast<QQuickItem*>(ekran())->hasActiveFocus());
        // Sürükleyerek seçilen söz: öbek sorusu da kayıtsız.
        const QPoint a = oturanKelime(0), b = oturanKelime(2);
        QTest::mousePress(pencere_, Qt::LeftButton, {}, a);
        QTest::mouseMove(pencere_, (a + b) / 2);
        QTest::mouseMove(pencere_, b);
        QTest::mouseRelease(pencere_, Qt::LeftButton, {}, b);
        QTRY_VERIFY(parca("lugat")->property("acik").toBool());
        QTRY_VERIFY(parca("lugat")->property("durum").toString() != u"araniyor"_s);
        bool obek = false;
        for (const Istek& i : sunucu_->istekler())
            obek = obek || i.yol == "/v1/ifade";
        QVERIFY(obek);
        QVERIFY(tikla(u"lugatKapat"_s));
        QTRY_VERIFY(oku->property("secim").toMap().isEmpty());
        QTest::keyClick(pencere_, Qt::Key_Left);
        QTRY_COMPARE(oku->property("sira").toInt(), ilk);
    }

    // Ctrl+K kutusunda soru: maddesiz ve kayıtsız gider, cevabın maddesi kutunun üstünde açılır ve sayılmaz.
    // Esc sırayla maddeyi, kutuyu kapatır; kitap açık kalır.
    void sozluge_sor()
    {
        QCOMPARE(ekranAdi(), u"okumaEkrani"_s);
        QTest::keyClick(pencere_, Qt::Key_K, Qt::ControlModifier);
        QTRY_VERIFY(oge(u"sozlukAramaAlani"_s) && oge(u"sozlukAramaAlani"_s)->hasActiveFocus());
        QTRY_VERIFY(oge(u"kutuSorDugmesi"_s));
        for (const char h : QByteArray("nasil secilir?"))
            QTest::keyClick(pencere_, h);
        QTest::keyClick(pencere_, Qt::Key_Return);
        QObject* buyuk = parca("buyukPencere");
        QTRY_VERIFY(buyuk->property("opened").toBool());
        QTRY_COMPARE(buyuk->property("madde").value<QObject*>()->property("durum").toString(), u"hazir"_s);
        QCOMPARE(buyuk->property("madde").value<QObject*>()->property("sayi").toInt(), 0);
        QList<QJsonObject> sorular;
        for (const Istek& i : sunucu_->istekler())
            if (i.yol == "/v1/tdv-sor")
                sorular << QJsonDocument::fromJson(i.govde).object();
        QCOMPARE(sorular.size(), 1);
        QVERIFY(!sorular[0].contains(u"slug"_s));
        QCOMPARE(sorular[0].value(u"soru"_s).toString(), u"nasil secilir?"_s);
        QCOMPARE(sorular[0].value(u"kayitsiz"_s), QJsonValue(true));
        QTRY_VERIFY(buyuk->property("activeFocus").toBool());
        QTest::keyClick(pencere_, Qt::Key_Escape);
        QTRY_VERIFY(!buyuk->property("visible").toBool());
        QTRY_VERIFY(oge(u"sozlukAramaAlani"_s) && oge(u"sozlukAramaAlani"_s)->hasActiveFocus());
        QVERIFY(oge(u"cevapYeri0"_s));
        QTest::keyClick(pencere_, Qt::Key_Escape);
        QTRY_VERIFY(!oge(u"sozlukAramaAlani"_s));
        QCOMPARE(ekranAdi(), u"okumaEkrani"_s);
        QTRY_VERIFY(qobject_cast<QQuickItem*>(ekran())->hasActiveFocus());
    }

    void icindekiler()
    {
        QVERIFY(tikla(u"icindekilerDugmesi"_s));
        QTRY_COMPARE(ekranAdi(), u"sunumIcindekiler"_s);
        QTRY_VERIFY(!oge(u"yigin"_s)->property("busy").toBool());
        QVERIFY(tikla(u"icindekilerSatiri1"_s));
        QTRY_COMPARE(ekranAdi(), u"okumaEkrani"_s);
        QTRY_VERIFY(parca("okuyucu")->property("ustBaslik").toString().contains(u"İkinci"_s));
        QTRY_VERIFY(!oge(u"yigin"_s)->property("busy").toBool());
    }

    void yazi_paneli()
    {
        const int punto = Ayarlar::ornek()->property("punto").toInt();
        QVERIFY(punto != 27);   // Okur'un ayarı okunmadı
        QVERIFY(tikla(u"aaDugmesi"_s));
        QTest::qWait(300);
        goruntu(u"aa-paneli"_s);
        QTest::keyClick(pencere_, Qt::Key_Escape);
        QTest::qWait(300);
        Ayarlar::ornek()->setProperty("punto", punto + 1);
        QTRY_VERIFY(!kelimeNoktasi().isNull());
        QTest::keyClick(pencere_, Qt::Key_Escape);
        QTRY_COMPARE(ekranAdi(), u"sunumKitapligi"_s);
        QTRY_VERIFY(!oge(u"yigin"_s)->property("busy").toBool());
    }

    void arama_ile_acilir()
    {
        QVERIFY(QMetaObject::invokeMethod(ekran(), "ara", Q_ARG(QVariant, u"zeytin"_s)));
        QTRY_COMPARE(ekranAdi(), u"aramaEkrani"_s);
        QVERIFY(!oge(u"solukNotlarimda"_s));
        QObject* model = parca("model");
        QTRY_VERIFY_WITH_TIMEOUT(model->property("toplam").toInt() > 0, 15000);
        QVERIFY(QMetaObject::invokeMethod(ekran(), "sonucuAc", Q_ARG(QVariant, KITAP), Q_ARG(QVariant, 1), Q_ARG(QVariant, 0),
                                          Q_ARG(QVariant, 5)));
        QTRY_COMPARE(ekranAdi(), u"okumaEkrani"_s);
        QTRY_VERIFY(parca("okuyucu")->property("ustBaslik").toString().contains(u"İkinci"_s));
    }

    // Kâğıtta: satır başına bir etiket, çakışınca "+1"; listesinden açılan not panelde, tamamı.
    void kagittaki_izler()
    {
        if (!goruntuDizini().isEmpty())
            QSKIP("Uydurma külliyat ister");
        basaDon();
        QTRY_COMPARE(etiketler().size(), 1);
        QVERIFY(etiketler()[0]->property("modelData").toMap().value(u"digerleri"_s).toInt() == 1);
        // Etiket metne değmez.
        const QQuickItem* e = etiketler()[0];
        QTRY_VERIFY(e->mapToScene({e->width(), 0}).x() < oge(u"tekSayfa"_s)->mapToScene({0, 0}).x());
        QVERIFY(e->width() > 40);
        QVERIFY(etiketeBas());
        QTRY_VERIFY(oge(u"etiketListesi"_s) || oge(u"izSatiri"_s));
        QTRY_VERIFY(oge(u"izSatiri"_s));
        QTest::keyClick(pencere_, Qt::Key_Return);   // ilk: notu olan ilk kişi
        QTRY_VERIFY(oge(u"sunumNotPaneli"_s));
        QCOMPARE(yazi(u"notKisisi"_s), u'@' + KISI_ADI);
        QVERIFY(oge(u"notMetni"_s)->property("text").toString().contains(KISI_NOTU));
        QCOMPARE(yazi(u"notAlintisi"_s), u"zeytin ağacı"_s);
        QCOMPARE(yazi(u"notBilgisi"_s), u"Vurguladı · 2 Ocak 2026"_s);
        // Not seçilemez: Linux'ta seçim birincil panoya düşer, izin kalkınca da orada kalırdı.
        const auto metin = oturanYer([&]() -> std::optional<QPointF> { return oge(u"notMetni"_s)->mapToScene({2, oge(u"notMetni"_s)->height() / 2}); });
        QVERIFY(metin);
        QTest::mousePress(pencere_, Qt::LeftButton, {}, metin->toPoint());
        for (int x = 10; x <= 120; x += 10)
            QTest::mouseMove(pencere_, metin->toPoint() + QPoint(x, 0));
        QTest::mouseRelease(pencere_, Qt::LeftButton, {}, metin->toPoint() + QPoint(120, 0));
        QCOMPARE(oge(u"notMetni"_s)->property("selectedText").toString(), QString());
        // Aynı yerdeki öbür kişinin notuna geçilir.
        QVERIFY(tikla(u"izSatiri"_s));
        QTRY_COMPARE(yazi(u"notKisisi"_s), u"@Veli"_s);
        QTest::keyClick(pencere_, Qt::Key_Escape);
        QTRY_VERIFY(!oge(u"sunumNotPaneli"_s));
        QCOMPARE(ekranAdi(), u"okumaEkrani"_s);
        // Etiket klavyeyle de açılır.
        etiketler()[0]->forceActiveFocus(Qt::TabFocusReason);
        QTest::keyClick(pencere_, Qt::Key_Return);
        QTRY_VERIFY(oge(u"izSatiri"_s));
        QTest::keyClick(pencere_, Qt::Key_Escape);
        QTRY_VERIFY(!oge(u"izSatiri"_s));
        QTRY_VERIFY(qobject_cast<QQuickItem*>(ekran())->hasActiveFocus());
        QCOMPARE(diskteKisiIzi(), QString());
    }

    // Mana paneli açıkken sayfa çevrilince panel basılan kelimenin bakanlarını korur; yeni bölümde aynı ofsetlere düşen
    // başka kişinin izi ona karışmaz. İzni kalkan bakan, kelimenin sayfası görünmüyorken de panelden gider.
    void sayfa_cevrilince_bakanlar_karismaz()
    {
        if (!goruntuDizini().isEmpty())
            QSKIP("Uydurma külliyat ister");
        geciciKisi();
        Bolum b;
        b.metin = u"bahçedeki zeytin ağacı rüzgârla sallanırken"_s;
        kisiler_->kayit(GECICI_KISI, u"sozcuk"_s, u"ruzgar|"_s, sinama::sozcukBelgesi(u"rüzgâr"_s));
        b.sira = 1;
        kisiler_->kayit(GECICI_KISI, u"sozcuk_bakis"_s, u"zb1"_s, sinama::bakisBelgesi(u"ruzgar|"_s, KITAP, b, u"rüzgârla"_s));
        SunumVerisi::ornek()->yenidenDene();
        basaDon();
        QVERIFY(kelimeyeBas(u"rüzgârla"_s));
        QTRY_COMPARE(yazi(u"bakanKisi"_s), u'@' + KISI_ADI);
        for (int n = 1; n <= 3; ++n) {
            QTest::keyClick(pencere_, Qt::Key_Right);
            QTRY_COMPARE(parca("okuyucu")->property("sira").toInt(), n);
        }
        QCOMPARE(parca("okuyucu")->property("bolum").toInt(), 1);
        QTRY_COMPARE(etiketler().size(), 1);   // Zehra'nın bakışı bu sayfada
        QCOMPARE(yazi(u"bakanKisi"_s), u'@' + KISI_ADI);
        SunumVerisi::ornek()->sec(KISI, false);
        QTRY_VERIFY(!oge(u"bakanKisi"_s));
        SunumVerisi::ornek()->sec(KISI, true);
        izniKalkti();
        QTest::keyClick(pencere_, Qt::Key_Escape);
        QTRY_VERIFY(!oge(u"sunumLugatPaneli"_s));
        basaDon();
    }

    // Metindeki kelimeye basmak manasını açar; o kelimeye bakan ve oradaki not panelde görünür.
    void kelimeye_basinca_mana_ve_bakan()
    {
        if (!goruntuDizini().isEmpty())
            QSKIP("Uydurma külliyat ister");
        QVERIFY(kelimeyeBas(u"rüzgârla"_s));
        QTRY_COMPARE(parca("lugat")->property("durum").toString(), u"sonuc"_s);
        QTRY_COMPARE(yazi(u"bakanKisi"_s), u'@' + KISI_ADI);
        QCOMPARE(yazi(u"kelimeNotu"_s), KELIME_NOTU);
        // Oradaki not, uzun anlamın altında kalmaz: kaydırmadan görünür.
        const QQuickItem* k = oge(u"lugatKapatKaydirma"_s);
        const QQuickItem* n = oge(u"izSatiri"_s);
        QVERIFY(k && n);
        QVERIFY(n->mapToItem(k, QPointF(0, n->height())).y() < k->height() / 2);
        QVERIFY(tikla(u"izSatiri"_s));   // aynı yerdeki not
        QTRY_COMPARE(yazi(u"notKisisi"_s), u"@Veli"_s);
        QTRY_VERIFY(!parca("lugat")->property("acik").toBool());
    }

    // Kişinin sayfası: sayılar, iki sekme, yeri bulunamayan not, satırdan kitaptaki yere dönüş.
    void kisinin_sayfasi()
    {
        if (!goruntuDizini().isEmpty())
            QSKIP("Uydurma külliyat ister");
        QTest::keyClick(pencere_, Qt::Key_End);   // başka bölümde
        QTRY_VERIFY(parca("okuyucu")->property("bolum").toInt() == 1);
        QTest::keyClick(pencere_, Qt::Key_Escape);
        QTRY_VERIFY(!oge(u"sunumNotPaneli"_s));
        QVERIFY(tikla(u"kisilerDugmesi"_s));
        QVERIFY(tikla(u"kisiSayfasi_"_s + KISI));
        QTRY_COMPARE(ekranAdi(), u"sunumKisi"_s);
        QTRY_VERIFY(!oge(u"yigin"_s)->property("busy").toBool());
        QCOMPARE(yazi(u"kisiAdi"_s), u'@' + KISI_ADI);
        QCOMPARE(oge(u"sayiSure"_s)->property("deger").toString(), u"10 dk"_s);
        QCOMPARE(oge(u"sayiGun"_s)->property("deger").toString(), u"1"_s);
        QVERIFY(yazi(u"genelToplam"_s).startsWith(u"10 dk"));
        QObject* model = parca("model");
        QTRY_COMPARE(model->property("sayi").toInt(), 2);
        // En yeni not yersizdir: alıntısıyla durur, basınca bir şey olmaz.
        QTRY_VERIFY(yazi(u"satirYeri"_s).size() && oge(u"kisiSatiri0"_s) && oge(u"kisiSatiri1"_s));
        const auto satirYeri = [&](int n) { return bul(oge(u"kisiSatiri%1"_s.arg(n)), u"satirYeri"_s)->property("text").toString(); };
        QTRY_VERIFY(satirYeri(0).startsWith(u"Yeri bu kitapta bulunamadı"));
        QTRY_VERIFY2(satirYeri(1).startsWith(u"Sayfa 1 ·"), qPrintable(satirYeri(1)));
        QVERIFY(tikla(u"kisiSatiri0"_s));
        QTest::qWait(200);
        QCOMPARE(ekranAdi(), u"sunumKisi"_s);
        QCOMPARE(diskteKisiIzi(), QString());
        // Kelimeler sekmesi, klavyeyle: Enter kitaptaki yerine götürür ve manasını açar.
        QTest::keyClick(pencere_, Qt::Key_Right);
        QTRY_VERIFY(model->property("kelimeler").toBool());
        QTRY_COMPARE(model->property("sayi").toInt(), 1);
        QTRY_VERIFY(satirYeri(0).startsWith(u"Sayfa 1 ·"));
        QTest::keyClick(pencere_, Qt::Key_Return);
        QTRY_COMPARE(ekranAdi(), u"okumaEkrani"_s);
        QTRY_COMPARE(parca("okuyucu")->property("bolum").toInt(), 0);
        QTRY_VERIFY(parca("lugat")->property("acik").toBool());
        QTRY_COMPARE(yazi(u"bakanKisi"_s), u'@' + KISI_ADI);
        QTRY_VERIFY(!oge(u"yigin"_s)->property("busy").toBool());
        QTest::keyClick(pencere_, Qt::Key_Escape);
        QTRY_VERIFY(!oge(u"sunumLugatPaneli"_s));
    }

    // İçindekiler'deki kişi menüsünden de aynı sayfa açılır; geri okumaya döner.
    void icindekilerden_kisi_sayfasi()
    {
        if (!goruntuDizini().isEmpty())
            QSKIP("Uydurma külliyat ister");
        kisiler_->kayit(OBUR_KISI, u"okuma_kaydi"_s, KITAP + u':' + QDate::currentDate().addDays(-2).toString(Qt::ISODate) + u":cbir"_s,
                        sinama::sureBelgesi(25 * 60'000LL));
        SunumVerisi::ornek()->yenidenDene();
        QVERIFY(tikla(u"icindekilerDugmesi"_s));
        QTRY_COMPARE(ekranAdi(), u"sunumIcindekiler"_s);
        QTRY_VERIFY(!oge(u"yigin"_s)->property("busy").toBool());
        QVERIFY(tikla(u"kisilerDugmesi"_s));
        QVERIFY(tikla(u"kisiSayfasi_"_s + OBUR_KISI));
        QTRY_COMPARE(ekranAdi(), u"sunumKisi"_s);
        QTRY_VERIFY(!oge(u"yigin"_s)->property("busy").toBool());
        QCOMPARE(yazi(u"kisiAdi"_s), u"@Veli"_s);
        QTRY_COMPARE(parca("model")->property("sayi").toInt(), 1);
        // Gün çubuğunun üstüne gelince günü ve süresi yazar; pencere hangi boyda olursa olsun.
        for (const QSize boy : {QSize(1440, 900), QSize(960, 640), QSize(1920, 1080), QSize(1440, 900)}) {
            pencere_->resize(boy);
            QTRY_VERIFY(gunuGoster());
            QTRY_VERIFY(oge(u"gunIpucuMetni"_s));
            QTest::qWait(400);   // belirip sönmez
            QVERIFY(oge(u"gunIpucuMetni"_s));
            QVERIFY(yazi(u"gunIpucuMetni"_s).endsWith(u"\n25 dk"_s));
            QTest::mouseMove(pencere_, QPoint(300, 30));
            QTRY_VERIFY(!oge(u"gunIpucuMetni"_s));
        }
        QTest::keyClick(pencere_, Qt::Key_Escape);
        QTRY_COMPARE(ekranAdi(), u"okumaEkrani"_s);
        QTRY_VERIFY(!oge(u"yigin"_s)->property("busy").toBool());
        QTRY_VERIFY(qobject_cast<QQuickItem*>(ekran())->hasActiveFocus());
    }

    // İzni kalkan kişinin açık notu ve sayfası kapanır, etiketi ve adı ekrandan gider.
    void izin_kalkinca_paneli_ve_sayfasi_kapanir()
    {
        if (!goruntuDizini().isEmpty())
            QSKIP("Uydurma külliyat ister");
        geciciKisi();
        basaDon();
        QTRY_COMPARE(etiketler().size(), 1);
        QTRY_COMPARE(etiketler()[0]->property("modelData").toMap().value(u"digerleri"_s).toInt(), 2);
        const auto izi = [&] {
            for (const QVariant& i : etiketler()[0]->property("modelData").toMap().value(u"izler"_s).toList())
                if (i.toMap().value(u"kimlik"_s) == GECICI_KISI)
                    return i;
            return QVariant();
        };
        QVERIFY(QMetaObject::invokeMethod(ekran(), "izAc", Q_ARG(QVariant, izi())));
        QTRY_COMPARE(yazi(u"notKisisi"_s), u'@' + GECICI_AD);
        izniKalkti();
        QTRY_VERIFY(!oge(u"sunumNotPaneli"_s));
        QTRY_COMPARE(etiketler()[0]->property("modelData").toMap().value(u"digerleri"_s).toInt(), 1);

        geciciKisi();
        QTRY_VERIFY(!izi().isNull());
        QVERIFY(QMetaObject::invokeMethod(ekran(), "kisiAc", Q_ARG(QVariant, GECICI_KISI)));
        QTRY_COMPARE(ekranAdi(), u"sunumKisi"_s);
        QTRY_VERIFY(!oge(u"yigin"_s)->property("busy").toBool());
        QTRY_COMPARE(parca("model")->property("sayi").toInt(), 1);
        izniKalkti();
        QTRY_COMPARE(ekranAdi(), u"okumaEkrani"_s);
        QTRY_VERIFY(!oge(u"yigin"_s)->property("busy").toBool());
        // Seçimi bırakılanın notu da kapanır.
        QVERIFY(etiketeBas());
        QTRY_VERIFY(oge(u"izSatiri"_s));
        QTest::keyClick(pencere_, Qt::Key_Return);
        QTRY_VERIFY(oge(u"sunumNotPaneli"_s));
        SunumVerisi::ornek()->sec(KISI, false);
        QTRY_VERIFY(!oge(u"sunumNotPaneli"_s));
        SunumVerisi::ornek()->sec(KISI, true);
    }

    // Sunucuya süresince ulaşılamayınca kişinin adı da gizlenir (kopukken iznin kalktığı öğrenilemez); seçim durur, bağlantı
    // dönünce açık sayfa ve menü kendiliğinden geri gelir.
    void ulasilamayinca_adlar_da_gizlenir()
    {
        if (!goruntuDizini().isEmpty())
            QSKIP("Uydurma külliyat ister");
        SunumVerisi* v = SunumVerisi::ornek();
        QTRY_VERIFY(v->ozet(KISI));
        QVERIFY(QMetaObject::invokeMethod(ekran(), "kisiAc", Q_ARG(QVariant, KISI)));
        QTRY_COMPARE(ekranAdi(), u"sunumKisi"_s);
        QTRY_VERIFY(!gecisSuruyor());
        QTRY_COMPARE(yazi(u"kisiAdi"_s), u'@' + KISI_ADI);
        kisiler_->ariza(SahteSunum::Ariza::Kopuk);
        v->yenidenDene();
        QTRY_COMPARE(v->durum(), SunumVerisi::Durum::Ulasilamiyor);
        QCOMPARE(yazi(u"kisiAdi"_s), u'@' + KISI_ADI);   // süre dolmadan durur
        gizlemeSuresiDolsun();
        QTRY_COMPARE(yazi(u"kisiAdi"_s), QString());
        QVERIFY(oge(u"kisiAdi"_s));
        QCOMPARE(yazi(u"kisiListeBos"_s), u"Bağlantı yok"_s);
        QCOMPARE(v->kisi(KISI).value(u"secili"_s), QVariant(true));
        QVERIFY(!v->kisi(KISI).contains(u"etiket"_s));
        QTest::qWait(200);
        QCOMPARE(ekranAdi(), u"sunumKisi"_s);
        QVERIFY(tikla(u"kisilerDugmesi"_s));
        QTRY_COMPARE(yazi(u"kisilerBos"_s), u"Bağlantı yok"_s);
        QCOMPARE(yazi(u"kisilerDugmesi"_s), u"Kişiler · 2"_s);
        QVERIFY(!oge(u"kisi_"_s + KISI) && !oge(u"kisi_"_s + OBUR_KISI) && !oge(u"hepsiniSecDugmesi"_s));
        kisiler_->ariza(SahteSunum::Ariza::Yok);
        QVERIFY(tikla(u"yenidenDeneDugmesi"_s));
        QTRY_VERIFY(oge(u"kisi_"_s + KISI) && oge(u"kisi_"_s + OBUR_KISI));
        QCOMPARE(oge(u"kisi_"_s + KISI)->property("altYazi").toString(), u"2 not, 1 kelime"_s);
        QCOMPARE(yazi(u"kisiAdi"_s), u'@' + KISI_ADI);
        QTest::keyClick(pencere_, Qt::Key_Escape);
        QTRY_VERIFY(!oge(u"kisiListesi"_s));
        QTest::keyClick(pencere_, Qt::Key_Escape);
        QTRY_COMPARE(ekranAdi(), u"okumaEkrani"_s);
        QTRY_VERIFY(!gecisSuruyor());
    }

    // Okuma ekranında ve oradan açılan kişi sayfasında kişinin rengi her yerde kâğıttaki tondur (sepyada da).
    void renk_kagittakiyle_ayni()
    {
        if (!goruntuDizini().isEmpty())
            QSKIP("Uydurma külliyat ister");
        Ayarlar* a = Ayarlar::ornek();
        const QVariant eski = a->property("okumaTemasi");
        const int yuva = SunumVerisi::ornek()->kisiler()->yuva(KISI);
        basaDon();
        for (const int tema : {0, 1, 2}) {
            a->setProperty("okumaTemasi", tema);
            const QColor renk = SunumVerisi::cizgiRengi(yuva, tema);
            const auto rengi = [&](const char* ad) { return oge(QString::fromLatin1(ad))->property("color").value<QColor>(); };
            QVERIFY(tikla(u"kisilerDugmesi"_s));
            QTRY_VERIFY(oge(u"kisi_"_s + KISI));
            QQuickItem* daire = bul(oge(u"kisi_"_s + KISI), u"kisiDairesi"_s);
            QVERIFY(daire);
            QTRY_COMPARE(daire->property("color").value<QColor>(), renk);
            QTest::keyClick(pencere_, Qt::Key_Escape);
            QTRY_VERIFY(!oge(u"kisiListesi"_s));
            QVERIFY(etiketeBas());
            QTRY_VERIFY(oge(u"izSatiri"_s));
            QCOMPARE(bul(oge(u"izSatiri"_s), u"kisiBenegi"_s) != nullptr, true);
            QTest::keyClick(pencere_, Qt::Key_Return);
            QTRY_COMPARE(yazi(u"notKisisi"_s), u'@' + KISI_ADI);
            QTRY_VERIFY(!oge(u"etiketListesi"_s));
            QCOMPARE(bul(oge(u"sunumNotPaneli"_s), u"kisiBenegi"_s)->property("yuva").toInt(), SunumVerisi::ornek()->kisiler()->yuva(OBUR_KISI));
            QCOMPARE(bul(oge(u"sunumNotPaneli"_s), u"kisiBenegi"_s)->property("color").value<QColor>(),
                     SunumVerisi::cizgiRengi(SunumVerisi::ornek()->kisiler()->yuva(OBUR_KISI), tema));   // "aynı yerde" satırı
            QCOMPARE(oge(u"notAlintisi"_s)->property("cizgiRengi").value<QColor>(), renk);
            QVERIFY(tikla(u"notKisiSayfasi"_s));
            QTRY_COMPARE(ekranAdi(), u"sunumKisi"_s);
            QTRY_VERIFY(!gecisSuruyor());
            QCOMPARE(ekran()->property("renk").value<QColor>(), renk);
            QCOMPARE(rengi("kisiBenegi"), renk);
            QTest::keyClick(pencere_, Qt::Key_Escape);
            QTRY_COMPARE(ekranAdi(), u"okumaEkrani"_s);
            QTRY_VERIFY(!gecisSuruyor());
            QTest::keyClick(pencere_, Qt::Key_Escape);
            QTRY_VERIFY(!oge(u"sunumNotPaneli"_s));
        }
        a->setProperty("okumaTemasi", eski);
    }

    // Projeksiyon için yazı büyütülünce ve en küçük pencerede: olağan ad etikette kesilmez, kesilen uzun ad ipucuyla okunur;
    // not panelinde ad tamdır; kişi sayfası ve sözlük anlamı da Aa'yı izler.
    void buyuk_yazi_ve_uzun_ad()
    {
        if (!goruntuDizini().isEmpty())
            QSKIP("Uydurma külliyat ister");
        const QString UZUN = u"Abdurrahman Muhammed Selimoğlu Karahisar"_s;
        QCOMPARE(UZUN.size(), 40);   // sunucunun sınırı
        Ayarlar* a = Ayarlar::ornek();
        const QVariant eskiPunto = a->property("punto");
        const auto adi = [&](int n) {
            const auto l = etiketler();
            return n < l.size() ? bul(l[n], u"etiketAdi"_s) : nullptr;
        };
        const auto kesik = [](const QQuickItem* o) { return o->property("truncated").toBool(); };
        const auto ustuneGel = [&](const auto& hangi) {
            const auto yer = oturanYer([&]() -> std::optional<QPointF> {
                const QQuickItem* o = hangi();
                return o ? std::optional(o->mapToScene({o->width() / 2, o->height() / 2})) : std::nullopt;
            });
            QTest::mouseMove(pencere_, QPoint(300, 30));
            if (yer)
                QTest::mouseMove(pencere_, yer->toPoint());
        };
        basaDon();
        for (const int punto : {eskiPunto.toInt(), 27}) {
            a->setProperty("punto", punto);
            for (const QSize boy : {QSize(1920, 1080), QSize(960, 640)}) {
                pencere_->resize(boy);
                const QByteArray hal = QByteArray::number(punto) + ' ' + QByteArray::number(boy.width());
                QTRY_COMPARE(etiketler().size(), 1);
                QTRY_VERIFY(adi(0) && adi(0)->property("text").toString() == u'@' + KISI_ADI);
                QTRY_VERIFY2(!kesik(adi(0)), hal);
                QVERIFY(etiketeBas());
                QTRY_VERIFY(oge(u"izSatiri"_s));
                QTest::keyClick(pencere_, Qt::Key_Return);
                QTRY_VERIFY(oge(u"sunumNotPaneli"_s));
                QTest::qWait(400);   // panel ve kâğıt yerine otursun
                QTRY_VERIFY2(adi(0) && !kesik(adi(0)), hal + " panel");
                QTest::keyClick(pencere_, Qt::Key_Escape);
                QTRY_VERIFY(!oge(u"sunumNotPaneli"_s));
            }
        }
        // Yazı 27, pencere 960×640. Mana paneli: anlam kitap yazısına yakın boyda.
        QVERIFY(kelimeyeBas(u"rüzgârla"_s));
        QTRY_COMPARE(parca("lugat")->property("durum").toString(), u"sonuc"_s);
        QTRY_VERIFY(oge(u"kartMetni_tdv"_s));
        QVERIFY(oge(u"kartMetni_tdv"_s)->property("punto").toReal() >= 25);
        QTest::keyClick(pencere_, Qt::Key_Escape);
        QTRY_VERIFY(!oge(u"sunumLugatPaneli"_s));

        geciciKisi();
        kisiler_->adDegistir(GECICI_KISI, UZUN);
        Bolum b;
        b.metin = u"bahçedeki zeytin ağacı rüzgârla sallanırken"_s;
        kisiler_->kayit(GECICI_KISI, u"sozcuk"_s, u"ruzgar|"_s, sinama::sozcukBelgesi(u"rüzgâr"_s));
        kisiler_->kayit(GECICI_KISI, u"sozcuk_bakis"_s, u"zb1"_s, sinama::bakisBelgesi(u"ruzgar|"_s, KITAP, b, u"rüzgârla"_s));
        SunumVerisi::ornek()->sec(KISI, false);
        SunumVerisi::ornek()->sec(OBUR_KISI, false);
        SunumVerisi::ornek()->yenidenDene();
        QTRY_VERIFY(adi(0) && adi(0)->property("text").toString() == u'@' + UZUN);
        a->setProperty("punto", eskiPunto);
        QTRY_VERIFY(kesik(adi(0)));
        ustuneGel([&] { return adi(0); });
        QTRY_COMPARE(yazi(u"etiketIpucuMetni"_s), u'@' + UZUN);
        QTest::mouseMove(pencere_, QPoint(300, 30));
        QTRY_VERIFY(!oge(u"etiketIpucuMetni"_s));
        // Mana paneli: ad kısalır, "baktı" kısalmaz.
        QTRY_VERIFY(kelimeyeBas(u"rüzgârla"_s));
        QTRY_COMPARE(yazi(u"bakanKisi"_s), u'@' + UZUN);
        QTest::qWait(400);
        QQuickItem* bakti = oge(u"baktiYazisi"_s);
        QVERIFY(bakti && !kesik(bakti));
        QVERIFY(bakti->mapToItem(oge(u"sunumLugatPaneli"_s), QPointF(bakti->width(), 0)).x() <= oge(u"sunumLugatPaneli"_s)->width() - 20);
        QVERIFY(kesik(oge(u"bakanKisi"_s)));
        ustuneGel([&] { return oge(u"bakanKisi"_s); });
        QTRY_COMPARE(yazi(u"bakanIpucuMetni"_s), u'@' + UZUN);
        QTest::keyClick(pencere_, Qt::Key_Escape);
        QTRY_VERIFY(!oge(u"sunumLugatPaneli"_s));
        // Etiket listesinin satırı.
        QVERIFY(etiketeBas());
        QTRY_VERIFY(oge(u"izSatiri"_s));
        QVERIFY(kesik(oge(u"izAdi"_s)));
        ustuneGel([&] { return oge(u"izAdi"_s); });
        QTRY_COMPARE(yazi(u"izAdiIpucuMetni"_s), u'@' + UZUN);
        QTest::keyClick(pencere_, Qt::Key_Up);   // nota: ilk satır
        QTest::keyClick(pencere_, Qt::Key_Return);
        QTRY_VERIFY(oge(u"sunumNotPaneli"_s));
        QTRY_VERIFY(!oge(u"etiketListesi"_s));
        for (const QSize boy : {QSize(960, 640), QSize(1440, 900)}) {
            pencere_->resize(boy);
            QTest::qWait(300);
            QCOMPARE(yazi(u"notKisisi"_s), u'@' + UZUN);
            QVERIFY(!kesik(oge(u"notKisisi"_s)));
        }
        // Kişi sayfasında not, alıntı ve anlam not panelindeki boydadır.
        for (const int punto : {27, eskiPunto.toInt()}) {
            a->setProperty("punto", punto);
            const int notBoyu = oge(u"notMetni"_s)->property("font").value<QFont>().pixelSize();
            const qreal alintiBoyu = oge(u"notAlintisi"_s)->property("punto").toReal();
            QVERIFY(tikla(u"notKisiSayfasi"_s));
            QTRY_COMPARE(ekranAdi(), u"sunumKisi"_s);
            QTRY_VERIFY(!gecisSuruyor());
            QTRY_VERIFY(oge(u"satirNotu"_s));
            QCOMPARE(oge(u"satirNotu"_s)->property("punto").toInt(), notBoyu);
            QCOMPARE(oge(u"satirAlintisi"_s)->property("punto").toReal(), alintiBoyu);
            QTest::keyClick(pencere_, Qt::Key_Right);
            QTRY_VERIFY(oge(u"satirAnlami"_s));
            QCOMPARE(oge(u"satirAnlami"_s)->property("punto").toReal(), alintiBoyu);
            QTest::keyClick(pencere_, Qt::Key_Escape);
            QTRY_COMPARE(ekranAdi(), u"okumaEkrani"_s);
            QTRY_VERIFY(!gecisSuruyor());
        }
        QTest::keyClick(pencere_, Qt::Key_Escape);
        QTRY_VERIFY(!oge(u"sunumNotPaneli"_s));
        izniKalkti();
        SunumVerisi::ornek()->hepsiniSec(true);
        QTRY_COMPARE(SunumVerisi::ornek()->gorunenler().size(), 2);
    }

    // Paylaşılmayan kitabın kartı yoktur, metni istenmez; notu bütün kitapların listesinde alıntısıyla durur ve açılmaz.
    // "Listeden çıkar" denen kelime açık listeden aynı anda gider.
    void tek_kisinin_kitabi_acilmaz()
    {
        if (!goruntuDizini().isEmpty())
            QSKIP("Uydurma külliyat ister");
        while (ekranAdi() != u"sunumKitapligi") {
            QTest::keyClick(pencere_, Qt::Key_Escape);
            QTest::qWait(300);
        }
        geciciKisi();
        Bolum b;
        b.metin = KENDI_ALINTI;
        kisiler_->kayit(GECICI_KISI, u"kitaplarim"_s, KENDI_KITABI, sinama::eklenenBelgesi(KENDI_ADI));
        kisiler_->kayit(GECICI_KISI, u"not"_s, u"z2"_s, sinama::notBelgesi(KENDI_KITABI, b, KENDI_ALINTI, KENDI_NOT, u"@highlight-slot:3:40"_s));
        b.metin = u"bahçedeki zeytin ağacı rüzgârla sallanırken"_s;
        kisiler_->kayit(GECICI_KISI, u"sozcuk"_s, u"zeytin|"_s, sinama::sozcukBelgesi(u"zeytin"_s));
        kisiler_->kayit(GECICI_KISI, u"sozcuk_bakis"_s, u"zb"_s, sinama::bakisBelgesi(u"zeytin|"_s, KITAP, b, u"zeytin"_s));
        SunumVerisi::ornek()->yenidenDene();
        QTRY_VERIFY(kisiler_->istekSayisi(KENDI_KITABI.toLatin1()) > 0);   // paylaşılmış mı diye soruldu
        QVERIFY(tikla(u"kisilerDugmesi"_s));
        QVERIFY(tikla(u"kisiSayfasi_"_s + GECICI_KISI));
        QTRY_COMPARE(ekranAdi(), u"sunumKisi"_s);
        QTRY_VERIFY(!oge(u"yigin"_s)->property("busy").toBool());
        QTRY_COMPARE(parca("model")->property("sayi").toInt(), 2);
        const auto satirda = [&](const QString& ad) {
            QQuickItem* o = bul(oge(u"kisiSatiri0"_s), ad);
            return o ? o->property("text").toString() : QString();
        };
        QTRY_VERIFY2(satirda(u"satirYeri"_s).startsWith(KENDI_ADI + u" · Bu kitap burada açılamıyor"_s), qPrintable(satirda(u"satirYeri"_s)));
        QCOMPARE(satirda(u"satirAlintisi"_s), KENDI_ALINTI);
        QCOMPARE(satirda(u"satirNotu"_s), KENDI_NOT);
        QVERIFY(tikla(u"kisiSatiri0"_s));
        QTest::qWait(200);
        QCOMPARE(ekranAdi(), u"sunumKisi"_s);
        QVERIFY(!QFile::exists(ev + u"/.cache/okur-sunum/kitaplarim/"_s + KENDI_KITABI));
        QCOMPARE(kisiler_->istekSayisi(KENDI_KITABI.toLatin1() + "/dosya"), 0);

        QVERIFY(tikla(u"sekmeKelimeler"_s));
        QTRY_COMPARE(parca("model")->property("sayi").toInt(), 1);
        kisiler_->kayit(GECICI_KISI, u"tdv_gizli"_s, u"zeytin"_s, {});
        SunumVerisi::ornek()->yenidenDene();
        QTRY_COMPARE(yazi(u"kisiListeBos"_s), u"Henüz kelimeye bakmamış"_s);
        QCOMPARE(oge(u"sekmeKelimeler"_s)->property("adet").toInt(), 0);

        izniKalkti();
        QTRY_COMPARE(ekranAdi(), u"sunumKitapligi"_s);
        QTRY_VERIFY(!oge(u"yigin"_s)->property("busy").toBool());
        QVERIFY(!oge(u"kart_"_s + KENDI_KITABI));
        QCOMPARE(diskteKisiIzi(), QString());
    }

    void ekran_goruntuleri()
    {
        if (goruntuDizini().isEmpty())
            QSKIP("KELAM_SUNUM_EKRAN verilmedi");
        if (!qEnvironmentVariableIsSet("KELAM_SUNUM_YALNIZ_KISILER"))
            ekranlariCek();
        kisileriCek();
    }

    void kapaninca_iz_kalmaz()
    {
        pencere_->close();
        motor_.reset();
        pencere_ = nullptr;
        kapandi_ = true;
        SozlukVekili::ornek()->durdur();
        QCOMPARE(SunumVerisi::ornek()->gorunenler().size(), 2);   // sona dek açıktı
        delete SunumVerisi::ornek();                              // aboutToQuit'in yaptığı
        QCOMPARE(kotuIstek(), QString());
        QCOMPARE(kotuKisiIstegi(), QString());
        QVERIFY(kisiler_->istekSayisi("okurlar") >= 1);
        QVERIFY(mana() >= 4);
        tek_.reset();
        izBak();
    }

    // İkilinin kendisi: gerçek main, aynı ev dizini. Okur'a dokunmadan açılır, kendi kilidini alır.
    void ikili_kendi_klasorunde()
    {
        QProcessEnvironment ortam = QProcessEnvironment::systemEnvironment();
        ortam.insert(u"QT_QPA_PLATFORM"_s, u"offscreen"_s);
        ortam.insert(u"DBUS_SESSION_BUS_ADDRESS"_s, u"unix:path=/yok"_s);
        QProcess surum;
        surum.setProcessEnvironment(ortam);
        surum.start(QStringLiteral(OKUR_SUNUM_IKILISI), {u"--surum"_s});
        QVERIFY(surum.waitForFinished(20000));
        QVERIFY(surum.readAllStandardOutput().startsWith("Okur Sunum "));
        QProcess p;
        p.setProcessEnvironment(ortam);
        p.setProcessChannelMode(QProcess::MergedChannels);
        p.start(QStringLiteral(OKUR_SUNUM_IKILISI), {});
        QVERIFY(p.waitForStarted());
        QVERIFY2(!p.waitForFinished(4000), p.readAll().constData());
        QVERIFY(QFile::exists(ev + u"/.local/share/okur-sunum/okur.kilit"_s));
        p.terminate();
        QVERIFY(p.waitForFinished(10000));
        const QByteArray gunluk = p.readAll();
        QVERIFY2(!gunluk.contains("qrc:") && !gunluk.contains("is not"), gunluk.constData());
        izBak();
    }

    void cleanupTestCase() { AnahtarZinciriDeposu::sinamaArkaUcu({}); }

public:
    // Bellek içi anahtar zinciri; servis adı Okur'unki olamaz.
    void zinciriKur()
    {
        auto kasa = std::make_shared<QHash<QString, QByteArray>>();
        auto kilit = std::make_shared<QMutex>();
        AnahtarZinciriDeposu::sinamaArkaUcu([this, kasa, kilit](ZincirIslemi i, const QString& servis, const QString& ad,
                                                                const QByteArray& deger, std::function<void(ZincirYaniti)> bitti) {
            if (servis != u"Okur Sunum"_s)
                qFatal("Başka uygulamanın anahtar zinciri: %s", qPrintable(servis));
            ZincirYaniti y{ZincirYaniti::Tur::Tamam, {}, {}};
            {
                QMutexLocker k(kilit.get());
                if (i == ZincirIslemi::Yaz) {
                    (*kasa)[ad] = deger;
                    zincirYazimi_ += ad == SunumKurulumu::ANAHTAR_ADI;
                } else if (i == ZincirIslemi::Sil) {
                    kasa->remove(ad);
                } else if (kasa->contains(ad)) {
                    y.veri = kasa->value(ad);
                } else {
                    y.tur = ZincirYaniti::Tur::KayitYok;
                }
            }
            bitti(y);
        });
    }

private:
    void izBak()
    {
        QCOMPARE(okurunHali(), okur_);
        QCOMPARE(diskteKisiIzi(), QString());
        QVERIFY(!QFileInfo::exists(ev + u"/.cache/okur-sunum/kitaplarim"_s));
        // Çalışma dizininde de iz yok (":memory:" önbelleği orada ":" adlı bir klasör açıyordu).
        QCOMPARE(QDir(ev + u"/calisma"_s).entryList(QDir::AllEntries | QDir::Hidden | QDir::System | QDir::NoDotAndDotDot), QStringList());
        static const QRegularExpression izinli(
            u"\\A(\\.config/okur-sunum/okur-sunum\\.ini|\\.local/share/okur-sunum/(okur\\.kilit|sirlar\\.json\\.zincir)|"
            "\\.cache/(okur-sunum/(arama-v1\\.bin|qmlcache/.*)|fontconfig/.*|mesa_shader_cache.*))\\z"_s);
        for (const QString& d : dosyalar(ev)) {
            if (d.contains(u"/kelam-okur/"_s) || d.startsWith(u"indirilen/"_s) || d.startsWith(u"kulliyat/"_s))
                continue;
            QVERIFY2(izinli.match(d).hasMatch(), qPrintable(d));
        }
        // Ayar dosyasında ne kitap, ne kelime, ne anahtar.
        QFile ini(ev + u"/.config/okur-sunum/okur-sunum.ini"_s);
        QVERIFY(ini.open(QIODevice::ReadOnly));
        const QByteArray ayar = ini.readAll();
        for (const QByteArray& iz : {QByteArray("deneme"), QByteArray("zeytin"), QByteArray("ihlas"), ANAHTAR})
            QVERIFY2(!ayar.contains(iz), iz.constData());
    }

    void goruntu(const QString& ad)
    {
        const QString dizin = goruntuDizini();
        if (dizin.isEmpty())
            return;
        const QString dosya = dizin + u'/' + ad + u".png"_s;
        QDir().mkpath(QFileInfo(dosya).path());
        QTest::qWait(500);
        QVERIFY(pencere_->grabWindow().save(dosya));
    }
    // Üç uydurma kişi, yoğun bir sayfa (kisiler/ altına): KELAM_HERKUL'deki deneme kitabının ilk makalesi.
    void kisileriCek()
    {
        const Kulliyat kulliyat(qEnvironmentVariable("KELAM_HERKUL"));
        const Bolum b = kulliyat.bolum(*kulliyat.kitap(KITAP), 0), ikinci = kulliyat.bolum(*kulliyat.kitap(KITAP), 1);
        kisiler_->okur(GECICI_KISI, u"Abdurrahman Selim"_s);
        const QString renk = u"@highlight-slot:1:40"_s;
        const QHash<QString, QString> anlam{{u"serin"_s, u"Az soğuk, ılık ile soğuk arası."_s},
                                            {u"süzülen"_s, u"İnce aralıklardan sızarak gelen."_s},
                                            {u"testi"_s, u"Su koymaya yarayan, dar boğazlı, kulplu toprak kap."_s},
                                            {u"ferahlık"_s, u"İç açıklığı, gönül rahatlığı; darlıktan sonra gelen genişlik."_s},
                                            {u"merak"_s, u"Bir şeyi anlamak ya da öğrenmek için duyulan istek."_s},
                                            {u"gölgesine"_s, u"Saydam olmayan bir cismin ışığı kesmesiyle oluşan karanlık."_s}};
        int n = 0;
        const auto notKoy = [&](const QString& kim, const Bolum& bolum, const QString& soz, const QString& metin, const QString& tur, int gun) {
            QJsonObject o = sinama::notBelgesi(KITAP, bolum, soz, metin, tur == u"not" ? NOT_RENGI : renk,
                                               tur == u"cizgi" ? u"underline"_s : u"highlight"_s, gun);
            kisiler_->kayit(kim, u"not"_s, u"e%1"_s.arg(++n), o);
        };
        const auto bak = [&](const QString& kim, const Bolum& bolum, const QString& kelime, int gun, int ofset = 0) {
            const QString sozcuk = katliAnahtar(kelime) + u'|';
            QJsonObject s = sinama::sozcukBelgesi(kelime, gun);
            s[u"tdvTanim"_s] = anlam.value(kelime);
            kisiler_->kayit(kim, u"sozcuk"_s, sozcuk, s);
            kisiler_->kayit(kim, u"sozcuk_bakis"_s, u"eb%1"_s.arg(++n), sinama::bakisBelgesi(sozcuk, KITAP, bolum, kelime, ofset, gun));
        };
        const QString uzun = u"Masal hep aynı yerden başlamıyor; dede her seferinde başka bir kapıdan giriyor. Belki de çocukların "
                             "sonunu merak etmesi bundan.\n\nAkşam konuşurken şunu sormak istiyorum: Testinin suyu niçin hiç eksilmiyor? "
                             "Hatırlanan her iyilik onu yeniden dolduruyor olabilir mi?"_s;
        notKoy(KISI, b, u"insanı önce serin bir koku karşılar"_s, u"İlk cümlede koku var, görüntü sonra geliyor."_s, u"vurgu"_s, 20);
        notKoy(KISI, b, u"her seferinde başka bir yerinden başladığı masalı anlatmaya koyulurdu"_s, uzun, u"vurgu"_s, 21);
        notKoy(KISI, b, u"içine ince bir ferahlık yayılırmış"_s, u"Burayı birlikte okuyalım."_s, u"vurgu"_s, 22);
        notKoy(OBUR_KISI, b, u"başka bir yerinden başladığı masalı"_s, u"Aynı masal, başka kapı."_s, u"vurgu"_s, 19);
        notKoy(OBUR_KISI, b, u"suyu hiç eksilmeyen bir testi vardı"_s, {}, u"cizgi"_s, 19);
        notKoy(OBUR_KISI, ikinci, ikinci.metin.mid(ikinci.metin.indexOf(u'.') - 30, 30), u"İkinci bahçede de aynı kapı."_s, u"vurgu"_s, 23);
        notKoy(GECICI_KISI, b, u"masalı anlatmaya"_s, u"Bu kısmı sesli okumak güzel olur."_s, u"vurgu"_s, 24);
        notKoy(GECICI_KISI, b, u"çocuklar masalın sonunu merak ederek birbirine sokulurdu."_s, u"Merak, masalın yarısı."_s, u"not"_s, 24);
        bak(KISI, b, u"süzülen"_s, 20);
        bak(KISI, b, u"testi"_s, 22);
        bak(KISI, ikinci, u"testi"_s, 23);
        bak(KISI, b, u"ferahlık"_s, 22);
        bak(OBUR_KISI, b, u"serin"_s, 18);
        bak(OBUR_KISI, b, u"testi"_s, 19);
        bak(OBUR_KISI, b, u"merak"_s, 19);
        bak(GECICI_KISI, b, u"gölgesine"_s, 24);
        bak(GECICI_KISI, b, u"testi"_s, 24);
        bak(GECICI_KISI, b, u"süzülen"_s, 24);
        kisiler_->kayit(KISI, u"sozcuk_notu"_s, u"ekn"_s, sinama::kelimeNotuBelgesi(katliAnahtar(u"testi"_s) + u'|', u"Bizim köyde buna “bardak” derlerdi."_s));
        const QDate bugun = QDate::currentDate();
        const QList<int> dakikalar{12, 0, 25, 40, 0, 0, 18, 33, 8, 0, 52, 21, 0, 15, 30, 44, 0, 9, 27, 0, 0, 36, 14, 0, 22, 48, 5, 0, 31, 17};
        for (int g = 0; g < dakikalar.size(); ++g)
            if (dakikalar[g])
                for (const QString& kim : {KISI, OBUR_KISI, GECICI_KISI})
                    kisiler_->kayit(kim, u"okuma_kaydi"_s, KITAP + u':' + bugun.addDays(-g).toString(Qt::ISODate) + u":cbir"_s,
                                    sinama::sureBelgesi(dakikalar[g] * 60'000LL));
        for (const QString& kim : {KISI, OBUR_KISI})
            kisiler_->kayit(kim, u"kitap"_s, KITAP, {{u"readingProgress"_s, 0.5}, {u"locatorJson"_s, konum::olustur(ikinci, 40, 1, 2)},
                                                     {u"lastReadTime"_s, sinama::gunBasi(24)}});
        kisiler_->kayit(KISI, u"okunan_bolum"_s, KITAP + u":0"_s,
                        {{u"bookId"_s, KITAP}, {u"bolum"_s, 0}, {u"ilk"_s, sinama::gunBasi(20)}, {u"son"_s, sinama::gunBasi(24)}});
        SunumVerisi* v = SunumVerisi::ornek();
        v->yenidenDene();
        QTRY_COMPARE(v->kisiler()->sayi(), 3);
        v->hepsiniSec(true);
        QTRY_COMPARE(v->gorunenler().size(), 3);
        // Külliyatta kitaplığa dön.
        while (ekranAdi() != u"sunumKitapligi") {
            QTest::keyClick(pencere_, Qt::Key_Escape);
            QTest::qWait(500);
        }
        const auto cek = [&](const QString& ad) { goruntu(u"kisiler/"_s + ad); };
        const auto izBul = [&](const QString& kim, const QString& tur, const QString& alinti) {
            for (const QVariant& e : oge(u"kisiKatmani"_s)->property("etiketler").toList())
                for (const QVariant& i : e.toMap().value(u"izler"_s).toList())
                    if (const QVariantMap m = i.toMap(); m.value(u"kimlik"_s) == kim && m.value(u"tur"_s) == tur
                                                         && m.value(u"alinti"_s).toString().contains(alinti))
                        return i;
            return QVariant();
        };
        const auto bekle = [&] { QTRY_VERIFY(!oge(u"yigin"_s)->property("busy").toBool()); };
        const auto ac = [&](const QString& kim, const QString& tur, const QString& alinti) {
            const QVariant i = izBul(kim, tur, alinti);
            QVERIFY2(!i.isNull(), qPrintable(alinti));
            QVERIFY(QMetaObject::invokeMethod(ekran(), "izAc", Q_ARG(QVariant, i)));
            QTest::qWait(400);
        };
        const auto esc = [&] { QTest::keyClick(pencere_, Qt::Key_Escape); QTest::qWait(350); };
        Ayarlar* a = Ayarlar::ornek();
        for (int tema = 0; tema < 3; ++tema) {
            const QString ek = QStringList{u"acik"_s, u"sepya"_s, u"koyu"_s}[tema];
            a->setProperty("temaKipi", tema == 2 ? 1 : 2);
            a->setProperty("okumaTemasi", tema);
            for (const auto& [boy, en] : {std::pair{QSize(1440, 900), u""_s}, std::pair{QSize(960, 640), u"-dar"_s}, std::pair{QSize(1920, 1080), u"-genis"_s}}) {
                pencere_->resize(boy);
                QTest::qWait(400);
                cek(u"kitaplik"_s + en + u'-' + ek);
                kitabiAc(KITAP);
                QTRY_VERIFY(etiketler().size() >= 3);
                cek(u"sayfa"_s + en + u'-' + ek);
                QVERIFY(tikla(u"kisilerDugmesi"_s));
                cek(u"menu"_s + en + u'-' + ek);
                esc();
                QVERIFY(etiketeBas(en == u"-dar" ? 1 : 3));
                cek(u"etiket-listesi"_s + en + u'-' + ek);
                if (oge(u"izSatiri"_s))
                    esc();
                ac(KISI, u"vurgu"_s, u"her seferinde"_s);
                cek(u"not"_s + en + u'-' + ek);
                ac(KISI, u"kelime"_s, u"testi"_s);
                QTRY_COMPARE(parca("lugat")->property("durum").toString(), u"sonuc"_s);
                cek(u"kelime"_s + en + u'-' + ek);
                esc();
                QVERIFY(QMetaObject::invokeMethod(ekran(), "kisiAc", Q_ARG(QVariant, KISI)));
                QTRY_COMPARE(ekranAdi(), u"sunumKisi"_s);
                bekle();
                cek(u"kisi-notlar"_s + en + u'-' + ek);
                QTest::keyClick(pencere_, Qt::Key_Right);
                cek(u"kisi-kelimeler"_s + en + u'-' + ek);
                QVERIFY(gunuGoster());
                cek(u"kisi-ipucu"_s + en + u'-' + ek);
                QTest::mouseMove(pencere_, QPoint(300, 30));
                esc();
                bekle();
                esc();
                QTRY_COMPARE(ekranAdi(), u"sunumKitapligi"_s);
                bekle();
            }
            pencere_->resize(1440, 900);
            QVERIFY(QMetaObject::invokeMethod(ekran(), "kisiAc", Q_ARG(QVariant, OBUR_KISI)));
            QTRY_COMPARE(ekranAdi(), u"sunumKisi"_s);
            bekle();
            cek(u"kisi-butun-kitaplar-"_s + ek);
            esc();
            bekle();
            // Boş ve hatalı hâller.
            QVERIFY(tikla(u"kisilerDugmesi"_s));
            using Ariza = SahteSunum::Ariza;
            const auto hal = [&](Ariza z, bool bos, const QString& ad) {
                kisiler_->ariza(z);
                kisiler_->bosListe(bos);
                v->yenidenDene();
                QTest::qWait(500);
                cek(u"menu-"_s + ad + u'-' + ek);
            };
            hal(Ariza::Kopuk, false, u"uyari"_s);
            hal(Ariza::Yanlis401, false, u"anahtar"_s);
            hal(Ariza::Kopuk, false, u"baglanti-yok"_s);
            hal(Ariza::Yok, true, u"bos"_s);
            hal(Ariza::Yok, false, u"secilmemis"_s);
            v->hepsiniSec(true);
            QTRY_COMPARE(v->gorunenler().size(), 3);
            esc();
        }
        izniKalkti();
        QTRY_COMPARE(v->gorunenler().size(), 2);
        kenarHalleriniCek();
    }
    // En uzun ad (sunucunun sınırı 40 karakter), çok uzun not, paylaşılmayan kitap ve hiç izi olmayan kişi.
    void kenarHalleriniCek()
    {
        const Kulliyat kulliyat(qEnvironmentVariable("KELAM_HERKUL"));
        const Bolum b = kulliyat.bolum(*kulliyat.kitap(KITAP), 0);
        const QString UZUN = sinama::okurKimligi(4), IZSIZ = sinama::okurKimligi(5), renk = u"@highlight-slot:1:40"_s;
        const auto cek = [&](const QString& ad) { goruntu(u"kisiler/"_s + ad); };
        const auto bekle = [&] { QTRY_VERIFY(!oge(u"yigin"_s)->property("busy").toBool()); };
        const auto esc = [&] { QTest::keyClick(pencere_, Qt::Key_Escape); QTest::qWait(350); };
        QStringList uzun;
        for (int n = 1; n <= 14; ++n)
            uzun << u"Akşam %1: dede masalı anlatırken yine bir ayrıntıyı değiştiriyor: kimi zaman kuyunun taşı, kimi zaman testinin kulpu. "
                    "Dinleyenler farkı ayrı ayrı yerde yakalıyor, konuşunca masal tamamlanıyor."_s.arg(n);
        kisiler_->okur(UZUN, u"Abdurrahman Muhammed Selimoğlu Karahisar"_s);
        kisiler_->okur(IZSIZ, u"Elif"_s);
        kisiler_->kayit(UZUN, u"not"_s, u"u1"_s, sinama::notBelgesi(KITAP, b, u"suyu hiç eksilmeyen bir testi vardı. Testiden içen, unuttuğu "
                        "bir iyiliği hatırlarmış; hatırladıkça da içine ince bir ferahlık yayılırmış"_s, uzun.join(u"\n\n"_s), renk, u"highlight"_s, 20));
        kisiler_->kayit(UZUN, u"not"_s, u"u2"_s, sinama::notBelgesi(KITAP, b, u"metinde artık bulunmayan bir söz"_s, YERSIZ_NOT, renk, u"highlight"_s, 21));
        kisiler_->kayit(UZUN, u"sozcuk"_s, u"testi|"_s, sinama::sozcukBelgesi(u"testi"_s, 20));   // aynı kelimeye dördüncü bakan
        kisiler_->kayit(UZUN, u"sozcuk_bakis"_s, u"ub"_s, sinama::bakisBelgesi(u"testi|"_s, KITAP, b, u"testi"_s, 0, 20));
        Bolum defter;
        defter.metin = KENDI_ALINTI;
        kisiler_->kayit(UZUN, u"kitaplarim"_s, KENDI_KITABI, sinama::eklenenBelgesi(KENDI_ADI));
        kisiler_->kayit(UZUN, u"not"_s, u"u3"_s, sinama::notBelgesi(KENDI_KITABI, defter, KENDI_ALINTI, KENDI_NOT, renk, u"highlight"_s, 22));
        SunumVerisi* v = SunumVerisi::ornek();
        v->yenidenDene();
        QTRY_COMPARE(v->kisiler()->sayi(), 4);
        v->hepsiniSec(true);
        QTRY_COMPARE(v->gorunenler().size(), 4);
        Ayarlar* a = Ayarlar::ornek();
        for (const int tema : {0, 2}) {
            const QString ek = tema ? u"koyu"_s : u"acik"_s;
            a->setProperty("temaKipi", tema == 2 ? 1 : 2);
            a->setProperty("okumaTemasi", tema);
            for (const auto& [boy, en] : {std::pair{QSize(1440, 900), u""_s}, std::pair{QSize(960, 640), u"-dar"_s}}) {
                pencere_->resize(boy);
                QTest::qWait(400);
                kitabiAc(KITAP);
                QTRY_VERIFY(etiketler().size() >= 3);
                cek(u"uzun-sayfa"_s + en + u'-' + ek);
                QVERIFY(tikla(u"kisilerDugmesi"_s));
                cek(u"uzun-menu"_s + en + u'-' + ek);
                esc();
                QVariantMap iz;
                QVERIFY(QMetaObject::invokeMethod(oge(u"kisiKatmani"_s), "iz", Q_RETURN_ARG(QVariantMap, iz), Q_ARG(QString, UZUN),
                                                  Q_ARG(QString, u"u1"_s)));
                QVERIFY(!iz.isEmpty());
                QVERIFY(QMetaObject::invokeMethod(ekran(), "izAc", Q_ARG(QVariant, iz)));
                cek(u"uzun-not"_s + en + u'-' + ek);
                QQuickItem* k = oge(u"notKapatKaydirma"_s);
                QVERIFY(k && k->property("contentHeight").toReal() > k->height());   // tamamı kaydırılarak okunur
                k->setProperty("contentY", k->property("contentHeight").toReal() - k->height());
                cek(u"uzun-not-sonu"_s + en + u'-' + ek);
                esc();
                esc();
                QTRY_COMPARE(ekranAdi(), u"sunumKitapligi"_s);
                bekle();
                for (const QString& kim : {UZUN, IZSIZ}) {
                    const QString ad = kim == UZUN ? u"uzun-kisi"_s : u"izsiz"_s;
                    QVERIFY(QMetaObject::invokeMethod(ekran(), "kisiAc", Q_ARG(QVariant, kim)));
                    QTRY_COMPARE(ekranAdi(), u"sunumKisi"_s);
                    bekle();
                    cek(ad + u"-notlar"_s + en + u'-' + ek);
                    QTest::keyClick(pencere_, Qt::Key_Right);
                    cek(ad + u"-kelimeler"_s + en + u'-' + ek);
                    esc();
                    QTRY_COMPARE(ekranAdi(), u"sunumKitapligi"_s);
                    bekle();
                }
            }
        }
        // Projeksiyon: yazı en büyük boylarda.
        const QVariant punto = a->property("punto");
        a->setProperty("punto", 27);
        a->setProperty("temaKipi", 2);
        for (const int tema : {0, 1}) {
            const QString ek = tema ? u"sepya"_s : u"acik"_s;
            a->setProperty("okumaTemasi", tema);
            for (const auto& [boy, en] : {std::pair{QSize(1920, 1080), u"-genis"_s}, std::pair{QSize(960, 640), u"-dar"_s}}) {
                pencere_->resize(boy);
                QTest::qWait(400);
                kitabiAc(KITAP);
                QTRY_VERIFY(etiketler().size() >= 3);
                cek(u"buyuk-sayfa"_s + en + u'-' + ek);
                const auto ac = [&](const QString& kim, const QString& tur) {
                    for (const QVariant& e : oge(u"kisiKatmani"_s)->property("etiketler").toList())
                        for (const QVariant& i : e.toMap().value(u"izler"_s).toList())
                            if (i.toMap().value(u"kimlik"_s) == kim && i.toMap().value(u"tur"_s) == tur) {
                                QVERIFY(QMetaObject::invokeMethod(ekran(), "izAc", Q_ARG(QVariant, i)));
                                return;
                            }
                    QFAIL("iz yok");
                };
                ac(KISI, u"vurgu"_s);
                cek(u"buyuk-not"_s + en + u'-' + ek);
                ac(UZUN, u"kelime"_s);
                QTRY_COMPARE(parca("lugat")->property("durum").toString(), u"sonuc"_s);
                cek(u"buyuk-kelime"_s + en + u'-' + ek);
                esc();
                QVERIFY(QMetaObject::invokeMethod(ekran(), "kisiAc", Q_ARG(QVariant, KISI)));
                QTRY_COMPARE(ekranAdi(), u"sunumKisi"_s);
                bekle();
                cek(u"buyuk-kisi-notlar"_s + en + u'-' + ek);
                QTest::keyClick(pencere_, Qt::Key_Right);
                cek(u"buyuk-kisi-kelimeler"_s + en + u'-' + ek);
                esc();
                bekle();
                esc();
                QTRY_COMPARE(ekranAdi(), u"sunumKitapligi"_s);
                bekle();
            }
        }
        a->setProperty("punto", punto);
        a->setProperty("okumaTemasi", 0);
        // Sunucuya ulaşılamadan süre doldu: açık sayfada ve menüde ad yok.
        pencere_->resize(1440, 900);
        QVERIFY(QMetaObject::invokeMethod(ekran(), "kisiAc", Q_ARG(QVariant, KISI)));
        QTRY_COMPARE(ekranAdi(), u"sunumKisi"_s);
        bekle();
        kisiler_->ariza(SahteSunum::Ariza::Kopuk);
        v->yenidenDene();
        QTRY_COMPARE(v->durum(), SunumVerisi::Durum::Ulasilamiyor);
        gizlemeSuresiDolsun();
        cek(u"gizli-kisi"_s);
        QVERIFY(tikla(u"kisilerDugmesi"_s));
        cek(u"gizli-menu"_s);
        esc();
        kisiler_->ariza(SahteSunum::Ariza::Yok);
        v->yenidenDene();
        QTRY_VERIFY(!v->gizli());
        esc();
        QTRY_COMPARE(ekranAdi(), u"sunumKitapligi"_s);
        bekle();
        kisiler_->cikar(UZUN);
        kisiler_->cikar(IZSIZ);
        v->yenidenDene();
        QTRY_COMPARE(v->gorunenler().size(), 2);
    }
    void ekranlariCek()
    {
        Ayarlar* a = Ayarlar::ornek();
        QObject* oku = parca("okuyucu");
        for (int tema = 0; tema < 3; ++tema) {
            const QString ek = QStringList{u"acik"_s, u"sepya"_s, u"koyu"_s}[tema];
            a->setProperty("temaKipi", tema == 2 ? 1 : 2);   // 1 koyu, 2 açık
            a->setProperty("okumaTemasi", tema);
            QTest::qWait(400);
            if (ekranAdi() != u"okumaEkrani"_s)
                kitabiAc(qEnvironmentVariable("KELAM_SUNUM_KITAP", KITAP));
            oku = parca("okuyucu");
            QMetaObject::invokeMethod(oku, "sonraki");
            goruntu(u"okuma-"_s + ek);
            QTest::mouseClick(pencere_, Qt::LeftButton, {}, oturanKelime(5));
            QTRY_COMPARE(parca("lugat")->property("durum").toString(), u"sonuc"_s);
            goruntu(u"mana-"_s + ek);
            QMetaObject::invokeMethod(parca("lugat"), "maddeAc", Q_ARG(QString, u"tdv"_s));
            QTRY_VERIFY(parca("buyukPencere")->property("opened").toBool());
            goruntu(u"buyuk-"_s + ek);
            QTest::keyClick(pencere_, Qt::Key_Escape);
            QTRY_VERIFY(!parca("buyukPencere")->property("visible").toBool());
            QTest::keyClick(pencere_, Qt::Key_K, Qt::ControlModifier);
            QTRY_VERIFY(oge(u"sozlukAramaAlani"_s) && oge(u"sozlukAramaAlani"_s)->hasActiveFocus());
            for (const char h : {'i', 'h', 'l'})
                QTest::keyClick(pencere_, h);
            QTRY_VERIFY(oge(u"sozlukOnerisi0"_s));
            goruntu(u"sozlukte-ara-"_s + ek);
            QTest::keyClick(pencere_, Qt::Key_Escape);
            QTRY_VERIFY(!oge(u"sozlukAramaAlani"_s));
            QObject* buyuk = parca("buyukPencere");
            QMetaObject::invokeMethod(buyuk, "ac", Q_ARG(QVariant, u"tdv"_s), Q_ARG(QVariant, u"degirmenci"_s), Q_ARG(QVariant, false),
                                      Q_ARG(QVariant, QVariant()));
            QObject* soru = buyuk->property("soru").value<QObject*>();
            QTRY_VERIFY(soru->property("sorVar").toBool());
            QTRY_COMPARE(buyuk->property("madde").value<QObject*>()->property("durum").toString(), u"hazir"_s);
            soru->setProperty("metin", u"Değirmenciyi kim seçer?"_s);
            QMetaObject::invokeMethod(soru, "sor");
            QTRY_COMPARE(soru->property("soruDurumu").toString(), u"madde"_s);
            goruntu(u"soru-"_s + ek);
            QTRY_VERIFY(QMetaObject::invokeMethod(buyuk, "close") && !buyuk->property("visible").toBool());
            pencere_->resize(980, 660);
            goruntu(u"mana-dar-"_s + ek);
            pencere_->resize(1440, 900);
            QTest::keyClick(pencere_, Qt::Key_Escape);
            QVERIFY(tikla(u"icindekilerDugmesi"_s));
            QTRY_COMPARE(ekranAdi(), u"sunumIcindekiler"_s);
            goruntu(u"icindekiler-"_s + ek);
            QTest::keyClick(pencere_, Qt::Key_Escape);
            QTRY_COMPARE(ekranAdi(), u"okumaEkrani"_s);
            QTRY_VERIFY(!oge(u"yigin"_s)->property("busy").toBool());
            QTest::keyClick(pencere_, Qt::Key_Escape);
            QTRY_VERIFY(ekranAdi() != u"okumaEkrani"_s);
            if (ekranAdi() == u"aramaEkrani"_s) {
                goruntu(u"arama-"_s + ek);
                QTest::keyClick(pencere_, Qt::Key_Escape);
                QTRY_COMPARE(ekranAdi(), u"sunumKitapligi"_s);
            }
            goruntu(u"kitaplik-"_s + ek);
            QVERIFY(tikla(u"kisilerDugmesi"_s));
            goruntu(u"kisiler-"_s + ek);
            QTest::keyClick(pencere_, Qt::Key_Escape);
            QTest::qWait(300);
            QVERIFY(tikla(u"baglantiDugmesi"_s));
            QTRY_COMPARE(ekranAdi(), u"sunumKurulumEkrani"_s);
            goruntu(u"kurulum-dosya-"_s + ek);
            QVERIFY(tikla(u"dosyaKalsinDugmesi"_s));
            goruntu(u"kurulum-anahtar-"_s + ek);
            QTest::keyClick(pencere_, Qt::Key_Escape);
            QTRY_COMPARE(ekranAdi(), u"sunumKitapligi"_s);
            QTRY_VERIFY(!oge(u"yigin"_s)->property("busy").toBool());
        }
    }
};

int main(int argc, char* argv[])
{
    QTemporaryDir gecici;
    if (!gecici.isValid())
        qFatal("Geçici dizin yok");
    ev = QFileInfo(gecici.path()).canonicalFilePath();
    const auto koy = [](const char* ad, const QString& deger) { qputenv(ad, deger.toLocal8Bit()); };
    koy("HOME", ev);
    koy("XDG_CONFIG_HOME", ev + u"/.config"_s);
    koy("XDG_DATA_HOME", ev + u"/.local/share"_s);
    koy("XDG_CACHE_HOME", ev + u"/.cache"_s);
    koy("XDG_STATE_HOME", ev + u"/.local/state"_s);
    // Okur için konmuş değişkenler: Sunum bunlara uymaz, uysaydı Okur'un klasörüne yazardı.
    koy("KELAM_AYAR_DOSYASI", ev + u"/.config/kelam-okur/kelam-okur.ini"_s);
    koy("KELAM_VERI_DIZINI", ev + u"/.local/share/kelam-okur"_s);
    koy("KELAM_ONBELLEK_DIZINI", ev + u"/.cache/kelam-okur"_s);
    qunsetenv("KELAM_SUNUCU");   // adresler bağlantı dosyasından
    qunsetenv("KELAM_SOZLUK_SUNUCU");
    if (goruntuDizini().isEmpty()) {
        // İki makale, her birinde üç sayfa: uydurma metin.
        const QString kulliyat = ev + u"/kulliyat"_s;
        koy("KELAM_HERKUL", kulliyat);
        QJsonArray makaleler;
        const QStringList ad{u"Birinci Bahçe"_s, u"İkinci Bahçe"_s};
        for (int m = 0; m < 2; ++m) {
            QJsonArray sayfalar;
            for (int s = 1; s <= 3; ++s)
                sayfalar << QJsonObject{{u"pageNumber"_s, m * 3 + s},
                                        {u"content"_s, u"<p>%1 sayfa %2: bahçedeki zeytin ağacı rüzgârla sallanırken "
                                                       "çocuklar gölgede oturup eski bir masal dinliyordu.</p>"_s.arg(ad[m]).arg(s)}};
            makaleler << QJsonObject{{u"id"_s, QString(QChar(u'a' + m))}, {u"title"_s, ad[m]}, {u"pages"_s, sayfalar}};
        }
        if (!yaz(kulliyat + u"/corpus/books.json"_s, "[]")
            || !yaz(kulliyat + u"/corpus/pirlanta/deneme.json"_s, QJsonDocument(makaleler).toJson()))
            qFatal("Külliyat yazılamadı");
    } else if (!qEnvironmentVariableIsSet("KELAM_HERKUL")) {
        koy("KELAM_HERKUL", ev + u"/kulliyat"_s);
        if (!gosteriKulliyati(ev + u"/kulliyat"_s))
            qFatal("Gösteri külliyatı yazılamadı");
    }
    if (!QDir().mkpath(ev + u"/calisma"_s) || !QDir::setCurrent(ev + u"/calisma"_s))
        qFatal("Çalışma dizini yok");
    sunum::ortamiHazirla();
    QGuiApplication uygulama(argc, argv);
    SunumSinamasi s;
    s.zinciriKur();
    return QTest::qExec(&s, argc, argv);
}

#include "tst_sunum.moc"

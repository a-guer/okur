// Lügat paneli denetleyicisi ve pencere sunumu (Task 7). Saf sunum sınamaları Android PencereSunumuTest karşılıkları;
// denetleyici sınamaları gerçek VeriVekili (geçici dizin, "kelam-veri") + gerçek SozlukVekili ("kelam-sozluk") ile,
// sözlük sunucusu SahteHttpSunucusu; okuyucu gerçek külliyatta (Sözler).

#include <QtTest>

#include <QDateTime>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QQuickWindow>
#include <QRegularExpression>
#include <QTcpServer>
#include <QTemporaryDir>

#include <atomic>
#include <functional>
#include <memory>

#include "arayuz/Ayarlar.h"
#include "arayuz/KutuphaneModeli.h"
#include "arayuz/LugatDenetleyici.h"
#include "arayuz/MaddeDenetleyici.h"
#include "arayuz/OkuyucuDenetleyici.h"
#include "arayuz/SayfaOgesi.h"
#include "arayuz/SozlukServisi.h"
#include "arayuz/SozlukVekili.h"
#include "arayuz/Tema.h"
#include "arayuz/VeriVekili.h"
#include "cekirdek/arama/Katlama.h"
#include "cekirdek/dizgi/YaziTipleri.h"
#include "cekirdek/konum/Konum.h"
#include "cekirdek/kulliyat/Kulliyat.h"
#include "cekirdek/sozluk/Baglam.h"
#include "cekirdek/sozluk/Dokunus.h"
#include "cekirdek/sozluk/Ifade.h"
#include "cekirdek/sozluk/PencereSunumu.h"
#include "cekirdek/sozluk/SozlukBelgeleri.h"
#include "cekirdek/sozluk/SozlukJson.h"
#include "yardimci/SahteHttpSunucusu.h"
#include "yardimci/SureOrtami.h"
#include "yardimci/Varlik.h"

using namespace kelam;
using namespace kelam::sinama;
using namespace Qt::StringLiterals;

namespace {

using Yanit = SahteHttpSunucusu::Yanit;
using Istek = SahteHttpSunucusu::Istek;
using Tur = PencereSatiri::Tur;

const QString SOZLER = u"herkul:risale:sozler"_s;
const QString PIRLANTA = u"herkul:pirlanta:sonsuz-nur1-148"_s;
const QString IHLAS = u"ihlas|694355"_s;
const QString TEFEKKUR = u"tefekkur|700001"_s;
const QSizeF TEK(632, 560);

QByteArray fikstur(const QString& ad)
{
    QFile f(QStringLiteral(KELAM_DEPO_KOKU "/app/src/test/resources/sozluk/%1.json").arg(ad));
    if (!f.open(QIODevice::ReadOnly))
        qFatal("Fikstür yok: %s", qPrintable(f.fileName()));
    return f.readAll();
}

// TEFEKKÜR: doğrudan TDV + iki anlamlı Kubbealtı (sunucu biçimi).
QByteArray tefekkurJson()
{
    const QJsonObject tdv{{u"id"_s, u"tefekkur"_s}, {u"baslik"_s, u"TEFEKKÜR"_s}, {u"tanim"_s, u"Düşünme."_s},
                          {u"ozet"_s, u"Bir konu üzerinde derinlemesine düşünme."_s},
                          {u"url"_s, u"https://islamansiklopedisi.org.tr/tefekkur"_s}, {u"emin"_s, true},
                          {u"tur"_s, u"dogrudan"_s}};
    const QJsonArray anlamlar{QJsonObject{{u"sira"_s, 1}, {u"metin"_s, u"Düşünme, düşünüp taşınma."_s}},
                              QJsonObject{{u"sira"_s, 2}, {u"metin"_s, u"Bir şeyin hikmetini zihinde evirme."_s}}};
    const QJsonObject kub{{u"id"_s, u"700001"_s}, {u"baslik"_s, u"TEFEKKÜR"_s}, {u"arapca"_s, QJsonValue()},
                          {u"gramer"_s, u"i."_s}, {u"giris"_s, QJsonValue()}, {u"anlamlar"_s, anlamlar},
                          {u"emin"_s, true}};
    const QJsonObject o{{u"kelime"_s, u"tefekkür"_s}, {u"ifade"_s, QJsonValue()}, {u"yontem"_s, u"kural"_s},
                        {u"tdv"_s, tdv}, {u"kubbealti"_s, kub}};
    return QJsonDocument(o).toJson(QJsonDocument::Compact);
}

// Kubbealtı'nda tek anlamlı madde (/v1/bak ya da /v1/ifade biçimi).
QJsonObject kubMaddesi(const QString& id, const QString& baslik, const QString& anlam, bool emin = true)
{
    return QJsonObject{{u"id"_s, id}, {u"baslik"_s, baslik}, {u"giris"_s, QJsonValue()},
                       {u"anlamlar"_s, QJsonArray{QJsonObject{{u"sira"_s, 1}, {u"metin"_s, anlam}}}}, {u"emin"_s, emin}};
}

QByteArray bakJson(const QJsonObject& kub)
{
    return QJsonDocument(QJsonObject{{u"kelime"_s, u"k"_s}, {u"tdv"_s, QJsonValue()}, {u"kubbealti"_s, kub}})
        .toJson(QJsonDocument::Compact);
}

const QString OBEK = u"mevhibe-i sübhaniye"_s;
// Maddesi bulunmayan (ya da daha aranan) iki parçalı öbeğin satırları.
const QStringList MADDESIZ{u"obekDurumu"_s, u"parcalarBasligi"_s, u"parca"_s, u"parca"_s};

// Dinlemeyen bir yerel kapı (bağlantı reddedilir).
QUrl kapaliAdres()
{
    QTcpServer s;
    if (!s.listen(QHostAddress::LocalHost, 0))
        qFatal("kapı alınamadı");
    const quint16 kapi = s.serverPort();
    s.close();
    return QUrl(QStringLiteral("http://127.0.0.1:%1").arg(kapi));
}

// ---- Saf sunum fikstürleri (Android PencereSunumuTest) ----

TdvOzet tdvOzet(TdvTur tur, bool emin = true)
{
    TdvOzet t;
    t.id = u"ihlas"_s;
    t.baslik = u"İHLÂS"_s;
    t.tanim = u"tanım"_s;
    t.ozet = u"Allah'a karşı samimiyet"_s;
    t.url = u"u"_s;
    t.emin = emin;
    t.tur = tur;
    return t;
}

KubbealtiOzet kubOzet(bool emin = true, int anlam = 2, std::optional<QString> giris = std::nullopt)
{
    KubbealtiOzet k;
    k.id = u"k1"_s;
    k.baslik = u"ihlâs"_s;
    k.giris = giris;
    for (int i = 1; i <= anlam; ++i)
        k.anlamlar << KubbealtiAnlam{i, u"anlam %1"_s.arg(i)};
    k.emin = emin;
    return k;
}

PencereDurumu sonuc(std::optional<TdvOzet> t, std::optional<KubbealtiOzet> k)
{
    PencereDurumu d;
    d.tur = PencereDurumu::Tur::Sonuc;
    d.sonuc.kelime = u"ihlâs"_s;
    d.sonuc.yontem = u"tam"_s;
    d.sonuc.tdv = std::move(t);
    d.sonuc.kubbealti = std::move(k);
    return d;
}

PencereDurumu durum(PencereDurumu::Tur tur)
{
    PencereDurumu d;
    d.tur = tur;
    return d;
}

PencereSatiri satir(Tur tur, QString baslik = {}, QString metin = {}, QStringList anlamlar = {}, int sayi = 0)
{
    return PencereSatiri{tur, std::move(baslik), std::move(metin), std::move(anlamlar), sayi};
}

QList<Tur> turler(const QList<PencereSatiri>& l)
{
    QList<Tur> t;
    for (const PencereSatiri& s : l)
        t << s.tur;
    return t;
}

// ---- Denetleyici ortamı ----

// Okuyucunun okuma verisi uçları (sınamada yazılmaz; yalnız saat ve boş durum).
OkuyucuBaglantilari okuyucuUclari()
{
    OkuyucuBaglantilari b;
    b.saat = [] { return QDateTime::currentMSecsSinceEpoch(); };
    b.durum = [](const QString& k) {
        KitapDurumu d;
        d.kimlik = k;
        return d;
    };
    b.konumYaz = [](const QString&, const QString&, double) {};
    b.oturumYaz = [](const QString&, qint64, qint64, int, int) {};
    b.sonOkumaYaz = [](const QString&, const QString&, double) {};
    return b;
}

bool bosta(const OkuyucuDenetleyici& d)
{
    return QTest::qWaitFor([&d] { return d.bosta(false); }, 120000);
}

struct Ortam {
    QTemporaryDir veriDizini, sozlukDizini;
    VeriVekili* veri = VeriVekili::ornek();
    SozlukVekili* sozluk = SozlukVekili::ornek();
    std::atomic<int> tefekkurGecikmesi{0};
    std::atomic<int> bakSayisi{0};
    std::atomic<int> tdvGecikmesi{0};
    std::atomic<bool> kapali{false};
    // /v1/ifade: 0 eski sunucu (404), 1 maddesi yok, 2 maddesi var ve uyuyor, 3 aynı adlı üç maddesi var, 4 aranamadi, 5 maddesinin
    // anlamı başka, 6 maddesinin anlamı karşılaştırılamadı, 7 TDV uyuyor, Kubbealtı'nınki başka, 8 ulaşılamadı,
    // 9 TDV karşılaştırılamadı, Kubbealtı'nınki başka.
    std::atomic<int> ifadeKipi{0};
    std::atomic<bool> ifadeKelimeleri{false};   // maddeli cevapta öbeğin kelimeleri de (kelime_maddeleri)
    std::atomic<int> ifadeGecikmesi{0}, parcaGecikmesi{0};
    std::atomic<bool> parcaDusuyor{false};   // /v1/bak cevapsız
    std::atomic<int> kokKipi{0};   // /v1/kok: 0 eski sunucu (404), 1 açık, 2 zincir, 3 kapalı, 4 boş
    std::atomic<int> kokGecikmesi{0};
    std::function<Yanit(const Istek&)> sozlesme;   // doluysa bütün istekleri o cevaplar; baslat'tan önce
    SahteHttpSunucusu sunucu{[this](const Istek& i) { return isle(i); }};
    std::unique_ptr<OkuyucuDenetleyici> okuyucu;
    std::unique_ptr<LugatDenetleyici> lugat;
    SureIzleyici* sure = nullptr;   // okuma süreleri (Görev 10); baslat'tan önce

    Yanit isle(const Istek& i)
    {
        if (sozlesme)
            return sozlesme(i);
        if (kapali.load())
            return Yanit{503, "{}"};   // ağ yok yerine: 2xx değil → Ulaşılamadı
        if (i.yol == "/v1/tdv/ihlas") {
            Yanit y{200, fikstur(u"tdv-ihlas"_s)};
            y.gecikmeMs = tdvGecikmesi.load();
            return y;
        }
        if (i.yol == "/v1/kubbealti/694355")
            return Yanit{200, fikstur(u"kubbealti-694355"_s)};
        if (i.yol.startsWith("/v1/kok/") && kokKipi.load() > 0) {
            static const QStringList ADLAR{{}, u"kok-acik"_s, u"kok-zincir"_s, u"kok-kapali"_s, u"kok-bos"_s};
            Yanit y{200, fikstur(ADLAR.at(kokKipi.load()))};
            y.gecikmeMs = kokGecikmesi.load();
            return y;
        }
        if (i.yol == "/v1/kubbealti/102")
            return Yanit{200, R"({"id":"102","baslik":"ŞEFKAT","anlamlar":[{"sira":1,"metin":"Uydurma"}]})"};
        if (i.yol == "/v1/ifade" && ifadeKipi.load() > 0) {
            const int kip = ifadeKipi.load();
            Yanit y{200, R"({"durum":"yok"})"};
            y.gecikmeMs = ifadeGecikmesi.load();
            if (kip == 8)
                y.durum = 503;
            if (kip == 4)
                y.govde = R"({"durum":"aranamadi"})";
            if (kip == 3)
                y.govde = R"({"durum":"madde","kubbealti":{"id":"81","baslik":"DİL ALTI","anlamlar":[{"sira":1,"metin":"Uydurma"}],"emin":false,"uyum":"uygun","ayirt":"ilk"},"digerleri":{"tdv":[{"id":"dil-alti","baslik":"DİL ALTI"}],"kubbealti":[{"id":"82","baslik":"DİL ALTI","ayirt":"ikinci"},{"id":"81","baslik":"DİL ALTI"},{"id":"82","baslik":"DİL ALTI"}]}})";
            if (kip == 2 || kip >= 5) {
                QJsonObject kub = kubMaddesi(u"77"_s, u"MEVHİBE-İ SÜBHÂNİYYE"_s, u"Uydurma öbek anlamı"_s);
                if (kip != 6)
                    kub.insert(u"uyum"_s, kip == 2 ? u"uygun"_s : u"baska"_s);
                QJsonObject o{{u"ifade"_s, OBEK}, {u"durum"_s, u"madde"_s}, {u"tdv"_s, QJsonValue()}, {u"kubbealti"_s, kub}};
                if (kip == 7 || kip == 9)
                    o.insert(u"tdv"_s, QJsonObject{{u"id"_s, u"mevhibe-i-subhaniyye"_s}, {u"baslik"_s, u"MEVHİBE-i SÜBHÂNİYYE"_s},
                                                   {u"tanim"_s, u"Uydurma tanım"_s}, {u"emin"_s, true}, {u"tur"_s, u"dogrudan"_s},
                                                   {u"uyum"_s, kip == 7 ? u"uygun"_s : u"bilinmiyor"_s}});
                if (ifadeKelimeleri.load())
                    o.insert(u"kelime_maddeleri"_s, QJsonArray{QJsonObject{{u"soz"_s, u"mevhibe-i"_s}, {u"kubbealti"_s, kubMaddesi(u"71"_s, u"MEVHİBE"_s, u"Bağış"_s)}},
                                                               7, QJsonObject{{u"soz"_s, u"sübhaniye"_s}, {u"kubbealti"_s, kubMaddesi(u"72"_s, u"SÜBHAN"_s, u"Uydurma"_s)}}});
                y.govde = QJsonDocument(o).toJson();
            }
            return y;
        }
        if (i.yol != "/v1/bak")
            return Yanit{404, "{}"};
        ++bakSayisi;
        if (parcaDusuyor.load()) {
            Yanit y{503, "{}"};
            y.gecikmeMs = parcaGecikmesi.load();
            return y;
        }
        const QString kelime = QJsonDocument::fromJson(i.govde).object().value(u"kelime"_s).toString();
        // Eski uç bütün öbeği bulur (LİSÂN-I HÂL; yanında ilk kelimenin TDV maddesi) ya da yalnız bir kelimesini (GÜL).
        if (kelime == u"lisan-ı hal"_s)
            return Yanit{200, QJsonDocument(QJsonObject{{u"kelime"_s, kelime},
                                                        {u"tdv"_s, QJsonObject{{u"id"_s, u"lisan"_s}, {u"baslik"_s, u"LİSAN"_s},
                                                                               {u"tanim"_s, u"Uydurma"_s}, {u"emin"_s, true},
                                                                               {u"tur"_s, u"ilgili"_s}}},
                                                        {u"kubbealti"_s, kubMaddesi(u"5"_s, u"LİSÂN-I HÂL"_s, u"Uydurma"_s)}})
                                  .toJson()};
        const auto tdvli = [&](const QString& id, const QString& baslik) {
            return Yanit{200, QJsonDocument(QJsonObject{{u"kelime"_s, kelime},
                                                        {u"tdv"_s, QJsonObject{{u"id"_s, id}, {u"baslik"_s, baslik},
                                                                               {u"tanim"_s, u"Uydurma"_s}, {u"emin"_s, true},
                                                                               {u"tur"_s, u"dogrudan"_s}}},
                                                        {u"kubbealti"_s, QJsonValue()}}).toJson()};
        };
        if (kelime == u"hüsn-i hat"_s)
            return tdvli(u"husn-i-hat"_s, u"HÜSN-i HAT"_s);
        if (kelime.startsWith(u"hüsn-i "_s))   // öbeğin yalnız ilk kelimesi
            return tdvli(u"husn"_s, u"HÜSÜN"_s);
        if (kelime.startsWith(u"gül"_s))
            return Yanit{200, bakJson(kubMaddesi(u"8"_s, u"GÜL"_s, u"Uydurma"_s))};
        if (kelime.startsWith(u"mevhibe"_s))
            return Yanit{200, bakJson(kubMaddesi(u"71"_s, u"MEVHİBE"_s, u"Bağış, bahşiş (uydurma): “örnek cümle”"_s))};
        if (kelime == u"sübhaniye"_s) {
            QJsonObject k = kubMaddesi(u"72"_s, u"SÜBHAN"_s, u"Uydurma anlam"_s, false);
            k.insert(u"bicim"_s, QJsonObject{{u"baslik"_s, u"Sübhâniyye"_s}, {u"metin"_s, u"Uydurma biçim anlamı"_s}});
            Yanit y{200, bakJson(k)};
            y.gecikmeMs = parcaGecikmesi.load();
            return y;
        }
        if (kelime.startsWith(u"tefekkür"_s)) {
            Yanit y{200, tefekkurJson()};
            y.gecikmeMs = tefekkurGecikmesi.load();
            return y;
        }
        // Tamlamanın içinde: "zebercedin"in bütünü, "nâyâbın"ın kendisi de sözlükte yok.
        if (kelime == u"ihlâsın"_s || kelime == u"zebercedin"_s || kelime == u"nâyâbın"_s) {
            const QJsonObject ihlas = QJsonDocument::fromJson(fikstur(u"bak-ihlas"_s)).object();
            return Yanit{200, QJsonDocument(QJsonObject{{u"kelime"_s, kelime}, {u"ifade"_s, kelime == u"ihlâsın"_s ? QJsonValue(u"sûre-i ihlâsın"_s) : QJsonValue()}, {u"tdv"_s, QJsonValue()},
                                                        {u"kubbealti"_s, kelime == u"nâyâbın"_s ? QJsonValue() : QJsonValue(kubMaddesi(u"91"_s, u"İHLÂS SÛRESİ"_s, u"Uydurma bütün anlamı"_s))},
                                                        {u"kelime_maddeleri"_s, QJsonArray{7, QJsonObject{{u"soz"_s, kelime == u"ihlâsın"_s ? kelime : u"dürr-i"_s},
                                                                                                         {u"tdv"_s, ihlas.value(u"tdv"_s)},
                                                                                                         {u"kubbealti"_s, ihlas.value(u"kubbealti"_s)}}}}})
                                  .toJson()};
        }
        if (kelime == u"qxzv"_s)
            return Yanit{200, fikstur(u"bak-bos"_s)};
        if (kelime == u"zaman"_s)
            return Yanit{200, fikstur(u"bak-ilgili"_s)};
        return Yanit{200, fikstur(u"bak-ihlas"_s)};   // öteki her kelime İHLÂS'a çıkar
    }

    // Veri ve sözlük iş parçacıkları; okuyucu kitapla açılır.
    bool baslat(const QString& kitap = SOZLER, std::optional<QUrl> adres = std::nullopt)
    {
        if (kitap.startsWith(u"herkul:"_s))
            sinama::kulliyatGerek();
        veri->baslat(veriDizini.path());
        if (!QTest::qWaitFor([this] { return veri->hazir(); }, 10000))
            return false;
        const QUrl a = adres.value_or(sunucu.adres());
        sozluk->adresAyarla([a] { return a; });
        sozluk->baslat(sozlukDizini.path());
        OkuyucuBaglantilari uclar = okuyucuUclari();
        uclar.sure = sure;
        okuyucu = std::make_unique<OkuyucuDenetleyici>(ortakKulliyat(), uclar, Ayarlar::ornek(),
                                                       Tema::ornek());
        okuyucu->kutuAyarla(TEK, {});
        okuyucu->ac(kitap);
        if (!bosta(*okuyucu))
            return false;
        if (kitap == SOZLER) {   // kelimesi bol, basılı numaralı bir sayfa
            okuyucu->konumaGit(3, 1500);
            if (!bosta(*okuyucu))
                return false;
        }
        lugat = std::make_unique<LugatDenetleyici>(sozluk, ortakKulliyat());
        return true;
    }

    ~Ortam()
    {
        lugat.reset();
        okuyucu.reset();
        sozluk->durdur();
        sozluk->adresAyarla({});
        veri->durdur();
    }

    // Gösterilen sayfanın n. kelimesinin dokunuşu (SayfaOgesi::kelimeAt'ın haritası, elle).
    QVariantMap dokunus(int n) const
    {
        const auto v = okuyucu->sayfaVerisi(okuyucu->sira());
        const Bolum& b = *v.bolum->bolum;
        auto it = kelimeDeseni().globalMatch(b.metin, v.sayfa().hamBas);
        int i = 0;
        while (it.hasNext()) {
            const auto m = it.next();
            if (m.capturedStart() >= v.sayfa().hamSon)
                break;
            const auto d = kelimeDokunusu(b, v.sayfa().etkinler, int(m.capturedStart()));
            if (!d || i++ < n)
                continue;
            return QVariantMap{{u"kelime"_s, d->kelime}, {u"bolum"_s, b.sira}, {u"bas"_s, d->bas},
                               {u"son"_s, d->son}, {u"baglam"_s, d->baglam},
                               {u"baglamOfseti"_s, d->baglamOfseti}, {u"anlam"_s, QString()},
                               {u"konumJson"_s, okuyucu->konumJsonu(b.sira, d->bas)}};
        }
        return {};
    }

    static QVariantMap elle(const QString& kelime, const QString& anlam = {})
    {
        return QVariantMap{{u"kelime"_s, kelime}, {u"bolum"_s, 0}, {u"bas"_s, 0}, {u"son"_s, int(kelime.size())},
                           {u"baglam"_s, kelime}, {u"baglamOfseti"_s, 0}, {u"anlam"_s, anlam},
                           {u"konumJson"_s, QString()}};
    }

    bool sonucBekle(const QString& durum = u"sonuc"_s)
    {
        return QTest::qWaitFor([this, durum] { return lugat->durum() == durum; }, 10000);
    }
    int istekSayisi(const QByteArray& yol) const
    {
        int n = 0;
        for (const auto& i : sunucu.istekler())
            n += i.yol == yol;
        return n;
    }
    QStringList satirTurleri() const
    {
        QStringList l;
        for (const QVariant& s : lugat->satirlar())
            l << s.toMap().value(u"tur"_s).toString();
        return l;
    }
    // Öbeğin satırları ve parçaları geldi; aramaSuruyor: öbeğin kendi maddesi daha aranıyor.
    bool satirlarBekle(const QStringList& turler, bool aramaSuruyor = false)
    {
        return QTest::qWaitFor([&] {
            if (satirTurleri() != turler || (lugat->durum() == u"araniyor"_s) != aramaSuruyor)
                return false;
            for (const QVariant& s : lugat->satirlar())
                if (s.toMap().value(u"metin"_s).toString() == ARANIYOR)
                    return false;
            return true;
        }, 10000);
    }
    // Bütün yerel yazımlar anlık görüntüye girdi.
    bool yerlesti()
    {
        return QTest::qWaitFor([this] {
            return sozluk->bekleyenYazimSayisi() == 0 && sozluk->ozet().sonYazim == sozluk->yazimSayaci();
        }, 10000);
    }
};

QVariantMap satirHaritasi(const LugatDenetleyici& l, int i)
{
    return l.satirlar().value(i).toMap();
}

bool madde(const MaddeDenetleyici& m, const QString& durum = u"hazir"_s)
{
    return QTest::qWaitFor([&m, durum] { return m.durum() == durum; }, 10000);
}

// Söz öbeği sözleşmesi: gerçek sunucunun cevapları ve iki uygulamanın göstereceği satırlar (sozluk-sunucu/tests/ifade_sozlesmesi.py).
// Dosyada TDV ve Kubbealtı maddelerinden alıntı vardır: açık depo anlık görüntüsüne girmez, orada atlanır (SOZLESME_GEREK).
QString sozlesmeYolu() { return QStringLiteral(KELAM_DEPO_KOKU "/masaustu/tests/veri/ifade-sozlesme.json"); }

// Tam depoda (app/src/main/AndroidManifest.xml varken) dosya yoksa bu bir hatadır.
#define SOZLESME_GEREK()                                                                                          \
    do {                                                                                                          \
        if (!QFile::exists(sozlesmeYolu())) {                                                                     \
            if (QFile::exists(QStringLiteral(KELAM_DEPO_KOKU "/app/src/main/AndroidManifest.xml")))               \
                QFAIL("söz öbeği sözleşmesi yok: masaustu/tests/veri/ifade-sozlesme.json");                       \
            QSKIP("söz öbeği sözleşmesi açık depo anlık görüntüsünde yok (sözlük maddelerinden alıntı)");         \
        }                                                                                                         \
    } while (false)

QJsonObject ifadeSozlesmesi()
{
    QFile f(sozlesmeYolu());
    if (!f.open(QIODevice::ReadOnly))
        qFatal("Sözleşme yok: %s", qPrintable(f.fileName()));
    return QJsonDocument::fromJson(f.readAll()).object();
}

// Panelin satırları sözleşmenin biçiminde: yalnız gösterilen, telefonla ortak alanlar.
QJsonArray sozlesmeSatirlari(const QVariantList& satirlar)
{
    QJsonArray l;
    for (const QVariant& v : satirlar) {
        const QVariantMap m = v.toMap();
        const auto metin = [&m](const char* ad) { return m.value(QLatin1String(ad)).toString(); };
        const QString tur = metin("tur");
        if (tur == u"kelimeBasligi"_s)
            break;
        if (tur == u"ayrinti"_s)
            continue;
        QJsonObject o{{u"tur"_s, tur}};
        const auto ekle = [&](const char* ad, const QString& deger) {
            if (!deger.isEmpty())
                o.insert(QLatin1String(ad), deger);
        };
        ekle("baslik", metin("baslik"));
        ekle("site", tur == u"parca"_s && m.value(u"acilir"_s).toBool() ? metin("etiket").startsWith(u"TDV"_s) ? u"tdv"_s : u"kubbealti"_s
                                                                       : metin("site"));
        if (tur == u"kubbealti"_s)
            o.insert(u"anlamlar"_s, QJsonArray::fromStringList(m.value(u"anlamlar"_s).toStringList()));
        else if (tur != u"baskaAnlam"_s)   // iletisi her satırda aynıdır
            ekle("metin", metin("metin"));
        for (const char* ad : {"ayirt", "yonlendirme", "dipnot"})
            ekle(ad, metin(ad));
        if (tur == u"parca"_s && !m.value(u"emin"_s).toBool())
            o.insert(u"emin"_s, false);
        l << o;
    }
    return l;
}

int tdvIstekleri(const Ortam& o)
{
    int n = 0;
    for (const auto& i : o.sunucu.istekler())
        n += i.yol.startsWith("/v1/tdv/");
    return n;
}

} // namespace

class TstLugat : public QObject {
    Q_OBJECT

private slots:
    void initTestCase()
    {
        QVERIFY(YaziTipleri::yukle());
        Ayarlar::ornek()->ciftSayfaAyarla(false);
    }

    // ---------------------------------------------------------------- pencere sunumu (saf)

    void satir_sirasi_tdv_herkul_kubbealti()
    {
        const auto s = pencereSatirlari(sonuc(tdvOzet(TdvTur::Dogrudan), kubOzet()), u"Herkul hazır anlamı"_s,
                                        false, 0, 0);
        QCOMPARE(s, (QList<PencereSatiri>{
                        satir(Tur::Tdv, u"İHLÂS"_s, u"Allah'a karşı samimiyet"_s),
                        satir(Tur::HerkulAnlami, {}, u"Herkul hazır anlamı"_s),
                        satir(Tur::Kubbealti, u"ihlâs"_s, {}, {u"1. anlam 1"_s, u"2. anlam 2"_s})}));
        // Boş anlam gösterilmez; özet boşsa tanım.
        PencereDurumu d = sonuc(tdvOzet(TdvTur::Dogrudan), kubOzet());
        d.sonuc.tdv->ozet = u"  "_s;
        const auto bos = pencereSatirlari(d, u"  "_s, false, 0, 0);
        QCOMPARE(turler(bos), (QList<Tur>{Tur::Tdv, Tur::Kubbealti}));
        QCOMPARE(bos.first().metin, u"tanım"_s);
        // İlgili TDV altta; emin değil işareti Kubbealtı'nın altında, ilgili TDV'nin üstünde.
        QCOMPARE(turler(pencereSatirlari(sonuc(tdvOzet(TdvTur::Ilgili, false), kubOzet(false)), {}, false, 0, 0)),
                 (QList<Tur>{Tur::Kubbealti, Tur::EminDegil, Tur::IlgiliTdv}));
        QCOMPARE(turler(pencereSatirlari(sonuc(tdvOzet(TdvTur::Dogrudan), kubOzet()), {}, false, 0, 0)),
                 (QList<Tur>{Tur::Tdv, Tur::Kubbealti}));
        QCOMPARE(pencereSatirlari(sonuc(tdvOzet(TdvTur::Dogrudan, false), kubOzet()), {}, false, 0, 0)
                     .count(satir(Tur::EminDegil)), 1);
        // Kubbealtı ilk 3 anlam.
        QCOMPARE(pencereSatirlari(sonuc(std::nullopt, kubOzet(true, 5)), {}, false, 0, 0),
                 (QList<PencereSatiri>{satir(Tur::Kubbealti, u"ihlâs"_s, {},
                                             {u"1. anlam 1"_s, u"2. anlam 2"_s, u"3. anlam 3"_s})}));
    }

    // ---------------------------------------------------------------- üstteki mananın altında kelimelerin kendi manası

    static KelimeMaddesi kelimeMaddesi(const QString& soz, const QString& tdvId, const QString& kubId)
    {
        KelimeMaddesi m{soz, std::nullopt, std::nullopt};
        if (!tdvId.isEmpty()) {
            m.tdv = tdvOzet(TdvTur::Dogrudan);
            m.tdv->id = tdvId;
            m.tdv->baslik = u"HAZRET"_s;
            m.tdv->ozet = u"Saygı sözü"_s;
        }
        if (!kubId.isEmpty()) {
            m.kubbealti = kubOzet(true, 1);
            m.kubbealti->id = kubId;
            m.kubbealti->baslik = u"HAZRET"_s;
        }
        return m;
    }
    static PencereDurumu kelimeli(const QList<KelimeMaddesi>& l, std::optional<QString> ifade = u"Hz. Ali"_s)
    {
        PencereDurumu d = sonuc(tdvOzet(TdvTur::Dogrudan), kubOzet());
        d.sonuc.kelime = u"Hz."_s;
        d.sonuc.ifade = std::move(ifade);
        d.sonuc.kelimeMaddeleri = l;
        return d;
    }
    static PencereSatiri kelimenin(PencereSatiri s, const QString& site, const QString& id)
    {
        s.site = site;
        s.maddeId = id;
        return s;
    }

    void ustteki_mananin_altinda_kelimelerin_manasi()
    {
        const KelimeMaddesi hazret = kelimeMaddesi(u"Hz."_s, u"hazret"_s, u"k9"_s), kubsuz = kelimeMaddesi(u"Ali"_s, u"ali"_s, {});
        PencereDurumu d = kelimeli({hazret});
        const PencereSatiri ustTdv = satir(Tur::Tdv, u"İHLÂS"_s, u"Allah'a karşı samimiyet"_s),
                            ustKub = satir(Tur::Kubbealti, u"ihlâs"_s, {}, {u"1. anlam 1"_s, u"2. anlam 2"_s}),
                            ad = satir(Tur::KelimeBasligi, u"Hz."_s),
                            tdv = kelimenin(satir(Tur::Tdv, u"HAZRET"_s, u"Saygı sözü"_s), u"tdv"_s, u"hazret"_s),
                            kub = kelimenin(satir(Tur::Kubbealti, u"HAZRET"_s, {}, {u"1. anlam 1"_s}), u"kubbealti"_s, u"k9"_s);
        QCOMPARE(pencereSatirlari(d, {}, false, 0, 0), (QList<PencereSatiri>{ustTdv, ustKub, ad, tdv, kub}));
        QCOMPARE(ustBaslik(d.sonuc), u"Hz. Ali"_s);
        QCOMPARE(satirEtiketi(tdv), u"TDV · HAZRET"_s);
        QCOMPARE(gorunenTdvMaddeleri(d, pencereSatirlari(d, {}, false, 0, 0)),
                 (QList<TdvMaddesi>{{u"ihlas"_s, u"İHLÂS"_s}, {u"hazret"_s, u"HAZRET"_s}}));
        const QVariantMap m = satirHaritalari({kub}).first().toMap();
        QCOMPARE(m.value(u"site"_s).toString() + m.value(u"maddeId"_s).toString(), u"kubbealtik9"_s);
        QCOMPARE(satirHaritalari({ad}).first().toMap().value(u"tur"_s).toString(), u"kelimeBasligi"_s);
        // Liste boşsa pencere bugünküdür: `ifade` gelse de başlık yok.
        QCOMPARE(pencereSatirlari(kelimeli({}), {}, false, 0, 0), (QList<PencereSatiri>{ustTdv, ustKub}));
        QVERIFY(ustBaslik(kelimeli({}).sonuc).isEmpty());
        KelimeMaddesi oteki = hazret;
        oteki.soz = u"Ali"_s;
        for (const std::optional<QString>& ifade : {std::optional<QString>(), std::optional<QString>(u" "_s)}) {
            // Bütünün maddesi yoksa üstteki basılan kelimedir: başlık onun adı.
            QCOMPARE(ustBaslik(kelimeli({oteki}, ifade).sonuc), u"Hz."_s);
            // Basılan kelime alttaysa üstteki bütündür; metindeki yazılışı gelmediyse adı maddesinin başlığı.
            PencereDurumu b = kelimeli({hazret}, ifade);
            QCOMPARE(ustBaslik(b.sonuc), u"ihlâs"_s);
            b.sonuc.kubbealti.reset();
            QCOMPARE(ustBaslik(b.sonuc), u"İHLÂS"_s);
        }
        // Dört kelime, sırasıyla.
        QList<KelimeMaddesi> dort;
        QList<PencereSatiri> beklenen{ustTdv, ustKub};
        for (int i = 1; i <= 4; ++i) {
            dort << kelimeMaddesi(u"söz%1"_s.arg(i), {}, u"k%1"_s.arg(i));
            beklenen << satir(Tur::KelimeBasligi, u"söz%1"_s.arg(i)) << kelimenin(kub, u"kubbealti"_s, u"k%1"_s.arg(i));
        }
        QCOMPARE(pencereSatirlari(kelimeli(dort), {}, false, 0, 0), beklenen);

        // Yalnız Kubbealtı (TDV metnindeki kelime): Kubbealtı maddesi olanlar adlarıyla.
        const auto kubbealti = [](PencereDurumu p, bool ustte = true) {
            if (!ustte)
                p.sonuc.kubbealti.reset();
            return pencereSatirlari(p, {}, true, 0, 0);
        };
        QCOMPARE(kubbealti(kelimeli({kubsuz, hazret})), (QList<PencereSatiri>{satir(Tur::KelimeBasligi, u"Hz. Ali"_s), ustKub, ad, kub}));
        QCOMPARE(kubbealti(d, false), QList<PencereSatiri>{kub});   // yalnız basılan kelimeninki: ayrılacak bir şey yok
        QCOMPARE(kubbealti(kelimeli({kubsuz})), QList<PencereSatiri>{ustKub});
        QCOMPARE(kubbealti(kelimeli({oteki}, std::nullopt), false), (QList<PencereSatiri>{satir(Tur::KelimeBasligi, u"Ali"_s), kub}));   // tamlamanın öbür kelimesi
        QCOMPARE(kubbealti(kelimeli({kubsuz}), false), QList<PencereSatiri>{satir(Tur::Ileti, {}, u"Bulunamadı"_s)});

        // Öbeğin parçasında kelimenin kendi maddesi durur, bütününki değil; bütünün maddesi yoksa üstteki zaten kelimenindir.
        const auto parca = [](const PencereDurumu& p) {
            const PencereSatiri s = obekSatirlari({{u"Hz"_s, p}}, {}, ObekAramasi::Sorulamadi, {}).first();
            return s.site + s.maddeId;
        };
        QCOMPARE(parca(d), u"kubbealtik9"_s);
        QCOMPARE(parca(kelimeli({kelimeMaddesi(u"Hz."_s, u"ali"_s, {})})), u"tdvali"_s);
        QCOMPARE(parca(kelimeli({oteki}, std::nullopt)), u"kubbealtik1"_s);

        // Basılan kelimenin maddesi yok, tamlamanın öbür kelimesininki var.
        PencereDurumu maddesiz = kelimeli({oteki}, std::nullopt);
        maddesiz.sonuc.tdv.reset();
        maddesiz.sonuc.kubbealti.reset();
        QCOMPARE(turler(pencereSatirlari(maddesiz, u"Herkul"_s, false, 0, 0)),
                 (QList<Tur>{Tur::HerkulAnlami, Tur::Ileti, Tur::KelimeBasligi, Tur::Tdv, Tur::Kubbealti}));
        QCOMPARE(pencereSatirlari(maddesiz, {}, false, 0, 0).first(), satir(Tur::Ileti, {}, u"Bulunamadı"_s));
        QCOMPARE(kubbealti(maddesiz), (QList<PencereSatiri>{satir(Tur::KelimeBasligi, u"Ali"_s), kub}));
        for (const auto& [kelimeler, beklenen] : {std::pair{QStringList{u"Hz."_s}, u"-"_s}, {QStringList{u"Hz."_s, u"b"_s}, u"Bulunamadı"_s}}) {
            QList<ObekParcasi> parcalar{{kelimeler.first(), maddesiz}};
            if (kelimeler.size() > 1)
                parcalar << ObekParcasi{kelimeler.last(), d};
            QCOMPARE(obekSatirlari(parcalar, {}, ObekAramasi::Sorulamadi, u"-"_s).first().metin, beklenen);
        }
    }

    // Tek kelimede, altındaki kelimelerde ve öbeğin parçasında da uyan anlam önce, kendi numarasıyla; ötekiler sözlük sırasıyla.
    void tek_kelimede_uyan_anlam_once()
    {
        KubbealtiOzet k = kubOzet();
        k.anlamlar = {{1, u"a: “örnek”"_s}, {2, u"b"_s}, {3, u"c"_s}, {4, u"d: “örnek”"_s}};
        k.anlamSira = 4;
        KelimeMaddesi m = kelimeMaddesi(u"Hz."_s, {}, u"k9"_s);
        m.kubbealti->anlamlar = k.anlamlar;
        m.kubbealti->anlamSira = 2;
        PencereDurumu d = kelimeli({m});
        d.sonuc.kubbealti = k;
        for (const bool yalniz : {false, true}) {
            QList<QStringList> gelen;
            for (const PencereSatiri& s : pencereSatirlari(d, {}, yalniz, 0, 0))
                if (s.tur == Tur::Kubbealti)
                    gelen << s.anlamlar;
            QCOMPARE(gelen, (QList<QStringList>{{u"4. d: “örnek”"_s, u"1. a: “örnek”"_s, u"2. b"_s}, {u"2. b"_s, u"1. a: “örnek”"_s, u"3. c"_s}}));
        }
        const auto parca = [](const KubbealtiOzet& o) {
            return obekSatirlari({{u"a"_s, sonuc(std::nullopt, o)}}, {}, ObekAramasi::Sorulamadi, {}).first().metin;
        };
        QCOMPARE(parca(k), u"d"_s);
        k.anlamSira = 9;
        QCOMPARE(parca(k), u"a"_s);
        // Numara madde içindeki sözün metnindeyse maddenin öbür anlamlarının sırası değişmez.
        k.anlamSira = 2;
        k.bicim = KubbealtiBicim{u"Söz"_s, u"1. Bir; 2. İki."_s};
        QCOMPARE(pencereSatirlari(sonuc(std::nullopt, k), {}, false, 0, 0)[0].anlamlar,
                 (QStringList{u"Söz: 2. İki. 1. Bir;"_s, u"1. a: “örnek”"_s, u"2. b"_s, u"3. c"_s}));
        QCOMPARE(parca(k), u"Söz: 2. İki. 1. Bir;"_s);
    }

    // Numarası yinelenen maddede (PETEK: 1, 3, 3, 4) uyan anlamı listedeki yeri belirler; yeri bozuksa numarası.
    void uyan_anlam_listedeki_yeriyle()
    {
        for (const auto& [alan, beklenen] :
             {std::pair<QByteArray, QStringList>{R"(,"anlam_sira":3,"anlam_yeri":2)", {u"3. c"_s, u"1. a"_s, u"3. b"_s}},
              {R"(,"anlam_yeri":3)", {u"4. d"_s, u"1. a"_s, u"3. b"_s}},
              {R"(,"anlam_sira":3)", {u"3. b"_s, u"1. a"_s, u"3. c"_s}},
              {R"(,"anlam_sira":3,"anlam_yeri":0)", {u"1. a"_s, u"3. b"_s, u"3. c"_s}},
              {R"(,"anlam_sira":4,"anlam_yeri":4)", {u"4. d"_s, u"1. a"_s, u"3. b"_s}},
              {R"(,"anlam_sira":4,"anlam_yeri":-1)", {u"4. d"_s, u"1. a"_s, u"3. b"_s}},
              {R"(,"anlam_sira":4,"anlam_yeri":"2")", {u"4. d"_s, u"1. a"_s, u"3. b"_s}},
              {R"(,"anlam_sira":4,"anlam_yeri":null)", {u"4. d"_s, u"1. a"_s, u"3. b"_s}},
              {R"(,"anlam_sira":9,"anlam_yeri":9)", {u"1. a"_s, u"3. b"_s, u"3. c"_s}}}) {
            const QByteArray k = QByteArray(R"({"id":"5","baslik":"PETEK","anlamlar":[{"sira":1,"metin":"a"},{"sira":3,"metin":"b"},{"sira":3,"metin":"c"},{"sira":4,"metin":"d"}],"emin":true ALAN})").replace("ALAN", alan);
            PencereDurumu d;
            d.tur = PencereDurumu::Tur::Sonuc;
            d.sonuc = sozluk_json::bak(QByteArray(R"({"kelime":"a","tdv":null,"kubbealti":KUB,"kelime_maddeleri":[{"soz":"b","tdv":null,"kubbealti":KUB}]})").replace("KUB", k));
            const QList<PencereSatiri> l = pencereSatirlari(d, {}, false, 0, 0);
            QCOMPARE(turler(l), (QList<Tur>{Tur::Kubbealti, Tur::KelimeBasligi, Tur::Kubbealti}));
            QCOMPARE(l[0].anlamlar, beklenen);
            QCOMPARE(l[2].anlamlar, beklenen);
            QCOMPARE(obekSatirlari({{u"a"_s, d}}, {}, ObekAramasi::Sorulamadi, {}).first().metin, beklenen.first().mid(3));
        }
    }

    // Herkul anlamı çoğu kez bütünündür ("ehl-i dalâlet"): yeri değişmez. "(emin değil)" ve sayılar kendi maddesinindir.
    void kelimelerin_satirlari_kendi_isaretleriyle()
    {
        PencereDurumu d = kelimeli({kelimeMaddesi(u"Hz."_s, u"hazret"_s, u"k9"_s), kelimeMaddesi(u"Ali"_s, u"ali"_s, {})});
        d.sonuc.kelimeMaddeleri[0].tdv->tur = TdvTur::Ilgili;
        d.sonuc.kelimeMaddeleri[0].kubbealti->emin = false;
        const QList<PencereSatiri> l = pencereSatirlari(d, u"Herkul"_s, false, 1, 2, false, {{3, 4}, {5, 0}});
        QCOMPARE(turler(l), (QList<Tur>{Tur::Tdv, Tur::HerkulAnlami, Tur::Kubbealti, Tur::KelimeBasligi, Tur::Kubbealti, Tur::EminDegil, Tur::IlgiliTdv,
                                        Tur::KelimeBasligi, Tur::Tdv}));
        QCOMPARE((QList<int>{l[0].sayi, l[2].sayi, l[4].sayi, l[6].sayi, l[8].sayi}), (QList<int>{1, 2, 4, 3, 5}));
        QCOMPARE(l[6].site + l[6].maddeId, u"tdvhazret"_s);
        QCOMPARE(gorunenTdvMaddeleri(d, l), (QList<TdvMaddesi>{{u"ihlas"_s, u"İHLÂS"_s}, {u"ali"_s, u"HAZRET"_s}}));
        d = kelimeli({kelimeMaddesi(u"Hz."_s, u"hazret"_s, {})});
        d.sonuc.tdv->emin = false;
        QCOMPARE(turler(pencereSatirlari(d, {}, false, 0, 0)),
                 (QList<Tur>{Tur::Tdv, Tur::Kubbealti, Tur::EminDegil, Tur::KelimeBasligi, Tur::Tdv}));
    }

    void iletiler()
    {
        QCOMPARE(pencereSatirlari(durum(PencereDurumu::Tur::Yukleniyor), {}, false, 0, 0),
                 (QList<PencereSatiri>{satir(Tur::Ileti, {}, u"Aranıyor…"_s)}));
        QCOMPARE(pencereSatirlari(durum(PencereDurumu::Tur::Ulasilamadi), u"Herkul"_s, false, 0, 0),
                 (QList<PencereSatiri>{satir(Tur::HerkulAnlami, {}, u"Herkul"_s),
                                       satir(Tur::Ileti, {}, u"Sunucuya ulaşılamadı"_s)}));
        QCOMPARE(pencereSatirlari(durum(PencereDurumu::Tur::Bulunamadi), {}, false, 0, 0),
                 (QList<PencereSatiri>{satir(Tur::Ileti, {}, u"Bulunamadı"_s)}));
    }

    void sayilar_satirlarda()
    {
        const auto s = pencereSatirlari(sonuc(tdvOzet(TdvTur::Dogrudan), kubOzet()), {}, false, 3, 1);
        QCOMPARE(s.at(0), satir(Tur::Tdv, u"İHLÂS"_s, u"Allah'a karşı samimiyet"_s, {}, 3));
        QCOMPARE(s.at(1).tur, Tur::Kubbealti);
        QCOMPARE(s.at(1).sayi, 1);
    }

    void ilgili_tdv_sayisi()
    {
        QCOMPARE(pencereSatirlari(sonuc(tdvOzet(TdvTur::Ilgili), kubOzet()), {}, false, 2, 0).last(),
                 satir(Tur::IlgiliTdv, u"İHLÂS"_s, {}, {}, 2));
    }

    void sayili_etiket()
    {
        QCOMPARE(sayili(u"TDV · X"_s, 0), u"TDV · X"_s);
        QCOMPARE(sayili(u"TDV · X"_s, 5), u"TDV · X 5"_s);
        QCOMPARE(satirEtiketi(satir(Tur::Tdv, u"tefekkür"_s)), u"TDV · TEFEKKÜR"_s);
        QCOMPARE(satirEtiketi(satir(Tur::Kubbealti, u"ihlâs"_s)), u"KUBBEALTI · İHLÂS"_s);
        QCOMPARE(satirEtiketi(satir(Tur::IlgiliTdv, u"ZAMAN"_s)), u"İlgili TDV maddesi: ZAMAN"_s);
        QCOMPARE(satirEtiketi(satir(Tur::HerkulAnlami, {}, u"x"_s)), u"Herkul / Risale anlamı"_s);
        QCOMPARE(satirEtiketi(satir(Tur::EminDegil)), u"(emin değil)"_s);
        QCOMPARE(satirEtiketi(satir(Tur::Ileti, {}, u"Bulunamadı"_s)), QString());
    }

    void yalniz_kubbealti()
    {
        QCOMPARE(pencereSatirlari(sonuc(tdvOzet(TdvTur::Dogrudan, false), kubOzet()), u"Herkul"_s, true, 3, 1),
                 (QList<PencereSatiri>{satir(Tur::Kubbealti, u"ihlâs"_s, {}, {u"1. anlam 1"_s, u"2. anlam 2"_s}, 1)}));
        QCOMPARE(pencereSatirlari(sonuc(tdvOzet(TdvTur::Dogrudan), std::nullopt), {}, true, 0, 0),
                 (QList<PencereSatiri>{satir(Tur::Ileti, {}, u"Bulunamadı"_s)}));
        // İleti durumlarında da Herkul anlamı yok.
        QCOMPARE(pencereSatirlari(durum(PencereDurumu::Tur::Yukleniyor), u"Herkul"_s, true, 0, 0),
                 (QList<PencereSatiri>{satir(Tur::Ileti, {}, u"Aranıyor…"_s)}));
    }

    void yalniz_kubbealti_emin_degil()
    {
        QCOMPARE(pencereSatirlari(sonuc(tdvOzet(TdvTur::Dogrudan), kubOzet(false)), {}, true, 0, 0),
                 (QList<PencereSatiri>{satir(Tur::Kubbealti, u"ihlâs"_s, {}, {u"1. anlam 1"_s, u"2. anlam 2"_s}),
                                       satir(Tur::EminDegil)}));
    }

    void kubbealti_anlamsizsa_giris()
    {
        QCOMPARE(pencereSatirlari(sonuc(std::nullopt, kubOzet(true, 0, u"  İnandırıcı olan, iknâ eden. "_s)), {},
                                  false, 0, 0),
                 (QList<PencereSatiri>{satir(Tur::Kubbealti, u"ihlâs"_s, {}, {u"İnandırıcı olan, iknâ eden."_s})}));
        QCOMPARE(pencereSatirlari(sonuc(std::nullopt, kubOzet(true, 1, u"giriş notu"_s)), {}, false, 0, 0).value(0),
                 satir(Tur::Kubbealti, u"ihlâs"_s, {}, {u"1. anlam 1"_s}));
        QCOMPARE(pencereSatirlari(sonuc(std::nullopt, kubOzet(true, 0, u" "_s)), {}, false, 0, 0).value(0),
                 satir(Tur::Kubbealti, u"ihlâs"_s));
        // Sırası 0 olan anlam dizindeki yerini alır.
        KubbealtiOzet k = kubOzet(true, 0);
        k.anlamlar << KubbealtiAnlam{0, u"a"_s} << KubbealtiAnlam{0, u"b"_s};
        QCOMPARE(pencereSatirlari(sonuc(std::nullopt, k), {}, false, 0, 0).value(0).anlamlar,
                 (QStringList{u"1. a"_s, u"2. b"_s}));
    }

    // İlgili biçim (S6) Kubbealtı kartının ilk satırı; anlamlar ve giriş yerinde.
    void kubbealti_ilgili_bicim()
    {
        PencereDurumu d = durum(PencereDurumu::Tur::Sonuc);
        KubbealtiOzet k = kubOzet();
        const QStringList bicimsiz = [&] {
            d.sonuc.kubbealti = k;
            return pencereSatirlari(d, {}, false, 0, 0).first().anlamlar;
        }();
        k.bicim = KubbealtiBicim{u"Sübhâniyye"_s, u"Sübhâna âit"_s};
        d.sonuc.kubbealti = k;
        QCOMPARE(pencereSatirlari(d, {}, false, 0, 0).first().anlamlar, QStringList{u"Sübhâniyye: Sübhâna âit"_s} + bicimsiz);
    }

    // Üstteki bütün madde içi bir deyimse yalnız onun manası; maddenin öbür anlamları ve girişi deyimin adı altında yazılmaz.
    void butunun_biciminde_yalniz_o_yazilir()
    {
        const KelimeMaddesi hazret = kelimeMaddesi(u"Hz."_s, u"hazret"_s, u"k9"_s);
        KelimeMaddesi oteki = hazret;
        oteki.soz = u"Ali"_s;
        const QStringList yalnizO{u"Baş kaldırmak: 2. Karşı gelmek 1. Ayaklanmak;"_s};
        const KubbealtiBicim bicim{u"Baş kaldırmak"_s, u"1. Ayaklanmak; 2. Karşı gelmek"_s};
        for (const KubbealtiOzet& k0 : {kubOzet(), kubOzet(true, 0, u"giriş"_s)})
            for (const bool yalniz : {false, true}) {
                KubbealtiOzet k = k0;
                k.bicim = bicim;
                k.anlamSira = 2;
                const auto ustteki = [&](const QList<KelimeMaddesi>& l, std::optional<QString> ifade) {
                    PencereDurumu d = kelimeli(l, std::move(ifade));
                    d.sonuc.kubbealti = k;
                    for (const PencereSatiri& s : pencereSatirlari(d, {}, yalniz, 0, 0))
                        if (s.tur == Tur::Kubbealti)
                            return s.anlamlar;
                    return QStringList();
                };
                QCOMPARE(ustteki({hazret}, u"Hz. Ali"_s), yalnizO);
                QCOMPARE(ustteki({hazret}, std::nullopt), yalnizO);   // metindeki yazılışı gelmese de
                QCOMPARE(ustteki({}, u"Hz. Ali"_s), yalnizO);         // kelimelerin maddesi yoksa da
                // Üstteki basılan kelimenin kendi biçimi (SÜBHAN'da "Sübhâniyye"): maddenin anlamları da yazılır.
                QVERIFY(ustteki({}, std::nullopt).size() > 1);
                QVERIFY(ustteki({oteki}, u" "_s).size() > 1);
            }
        KelimeMaddesi bicimli = hazret;   // alttaki kelimenin kendi biçimi de öyle
        bicimli.kubbealti = kubOzet();
        bicimli.kubbealti->bicim = bicim;
        QCOMPARE(pencereSatirlari(kelimeli({bicimli}), {}, false, 0, 0).last().anlamlar.size(), 3);
    }

    void obek_satirlari()
    {
        const auto parca = [](const QString& kelime, const QString& id, const QString& anlam) {
            ObekParcasi p{kelime, durum(PencereDurumu::Tur::Sonuc)};
            KubbealtiOzet k;
            k.id = id;
            k.baslik = u"BAŞLIK "_s + id;
            k.anlamlar << KubbealtiAnlam{1, anlam};
            k.emin = true;
            p.durum.sonuc.kubbealti = k;
            return p;
        };
        const ObekParcasi bekleyen{u"süren"_s, durum(PencereDurumu::Tur::Yukleniyor)}, yok{u"yok"_s, durum(PencereDurumu::Tur::Bulunamadi)},
            ulasilamadi{u"uzak"_s, durum(PencereDurumu::Tur::Ulasilamadi)};
        // Kısa anlam örnekten önce biter; sıra öbektekidir; aynı madde bir kez.
        auto l = obekSatirlari({parca(u"a"_s, u"1"_s, u"Bağış, ihsan: “örnek”"_s), bekleyen, parca(u"b"_s, u"1"_s, u"x"_s), yok, ulasilamadi},
                               u"herkul"_s, ObekAramasi::Bulunamadi, u"-"_s);
        QCOMPARE(turler(l), (QList<Tur>{Tur::HerkulAnlami, Tur::ObekDurumu, Tur::ParcalarBasligi, Tur::Parca, Tur::Parca, Tur::Parca,
                                        Tur::Parca}));
        QCOMPARE(l[1].metin, u"Bu söz grubu Kubbealtı'nda ve TDV'de bulunamadı."_s);
        QCOMPARE(l[2].metin, u"Kelimeleri tek tek"_s);
        QCOMPARE(l[3].metin, u"Bağış, ihsan"_s);
        QCOMPARE(satirEtiketi(l[3]), u"KUBBEALTI · BAŞLIK 1"_s);
        QCOMPARE(l[3].sira, 0);
        QCOMPARE(satirEtiketi(l[4]), u"süren"_s);
        QCOMPARE(l[4].metin, u"Aranıyor…"_s);
        QCOMPARE(l[5].metin, u"Bulunamadı"_s);
        QCOMPARE(l[5].sira, 3);
        QCOMPARE(l[6].metin, u"Sunucuya ulaşılamadı"_s);
        // Arama sürerken; öbek sorulamadıysa (çevrimdışı) yalnız parçalar.
        l = obekSatirlari({bekleyen}, {}, ObekAramasi::Araniyor, {});
        QCOMPARE(l.first().metin, u"Sözlüklerde aranıyor…"_s);
        QVERIFY(l.first().araniyor);
        QCOMPARE(turler(obekSatirlari({bekleyen}, {}, ObekAramasi::Sorulamadi, {})), QList<Tur>{Tur::Parca});
        // Gösterilecek anlam yoksa başlıksız tek satır.
        l = obekSatirlari({yok, ulasilamadi}, {}, ObekAramasi::Sorulamadi, u"ileti"_s);
        QCOMPARE(turler(l), QList<Tur>{Tur::Ileti});
        QCOMPARE(l[0].metin, u"ileti"_s);
        l = obekSatirlari({yok}, {}, ObekAramasi::Bulunamadi, u"-"_s);
        QCOMPARE(turler(l), QList<Tur>{Tur::Ileti});
        QCOMPARE(l[0].metin, u"Bu söz grubu Kubbealtı'nda ve TDV'de bulunamadı."_s);
        QCOMPARE(turler(obekSatirlari({yok}, {}, ObekAramasi::Araniyor, u"-"_s)), QList<Tur>{Tur::ObekDurumu});
        // Maddesi var ama hiçbirinin anlamı uymuyor: parçalar üstte, "başka" satırları altta; ileti ilkinde bir kez.
        BakSonucu baska;
        baska.baskaTdv = tdvOzet(TdvTur::Dogrudan);
        baska.baskaKubbealti = kubOzet();
        l = obekSatirlari({bekleyen}, {}, ObekAramasi::AnlamiBaska, u"-"_s, baska);
        QCOMPARE(turler(l), (QList<Tur>{Tur::ParcalarBasligi, Tur::Parca, Tur::BaskaAnlam, Tur::BaskaAnlam}));
        QCOMPARE(l[2].metin, u"Sözlükte var, ama bu cümledeki anlamı farklı."_s);
        QCOMPARE(satirEtiketi(l[2]), u"TDV · İHLÂS"_s);
        QCOMPARE(l[2].site + l[2].maddeId, u"tdvihlas"_s);
        QVERIFY(l[3].metin.isEmpty());
        QCOMPARE(satirEtiketi(l[3]), u"KUBBEALTI · İHLÂS"_s);
        QCOMPARE(turler(obekSatirlari({yok}, {}, ObekAramasi::AnlamiBaska, u"-"_s, baska)), (QList<Tur>{Tur::BaskaAnlam, Tur::BaskaAnlam}));
        // Parçaların ikisi de aynı maddeye çıktı. Sunucu öbeğe "yok" dediyse madde öbeğin değildir (hüsn-ü hâtime → HÜSNÜHAT):
        // bir kez, parça olarak. Eski sunucuda yalnız başlığı bütün öbekse onundur.
        const auto ortak = [&](const QString& baslik, const QString& eskiObek) {
            ObekParcasi p = parca(u"a"_s, u"1"_s, u"x"_s);
            p.durum.sonuc.kubbealti->baslik = baslik;
            return turler(obekSatirlari({p, p}, {}, ObekAramasi::Bulunamadi, u"-"_s, {}, eskiObek));
        };
        const QList<Tur> parcaOlarak{Tur::ObekDurumu, Tur::ParcalarBasligi, Tur::Parca};
        QCOMPARE(ortak(u"HÜSNÜHAT – HÜSNİHAT"_s, {}), parcaOlarak);
        QCOMPARE(ortak(u"İSM-i A‘ZAM"_s, {}), parcaOlarak);
        QCOMPARE(ortak(u"İSM-i A‘ZAM"_s, u"ism-i azam"_s), QList<Tur>{Tur::Parca});
        QCOMPARE(ortak(u"HÜSNÜHAT – HÜSNİHAT"_s, u"hüsn-ü hâtime"_s), parcaOlarak);
        QCOMPARE(ortak(u"HAKÎM-İ MUTLAK"_s, u"Hâkim-i Mutlak"_s), parcaOlarak);
        QCOMPARE(gorunenTdvMaddeleri({}, l), QList<TdvMaddesi>());   // metni görünmeyen madde süre almaz
        // Kubbealtı yoksa TDV, tanımıyla.
        ObekParcasi t{u"t"_s, durum(PencereDurumu::Tur::Sonuc)};
        t.durum.sonuc.tdv = tdvOzet(TdvTur::Dogrudan, false);
        l = obekSatirlari({t}, {}, ObekAramasi::Sorulamadi, {});
        QCOMPARE(satirEtiketi(l[0]), u"TDV · İHLÂS"_s);
        QCOMPARE(l[0].metin, u"tanım"_s);
        QVERIFY(!l[0].emin);
    }

    // Öbeğin bulunan maddesi: başlığı seçilenden başka olabilir, ayrı ve büyük yazılır; öbür sözlükte yoksa sessizce söylenir.
    void obegin_maddesi_satirlari()
    {
        auto l = pencereSatirlari(sonuc(std::nullopt, kubOzet()), {}, false, 0, 0, true);
        QCOMPARE(turler(l), (QList<Tur>{Tur::Kubbealti, Tur::SozlukteYok}));
        QVERIFY(l[0].buyukBaslik);
        QCOMPARE(satirEtiketi(l[0]), u"KUBBEALTI"_s);
        QCOMPARE(l[1].metin, u"TDV'de yok"_s);
        l = pencereSatirlari(sonuc(tdvOzet(TdvTur::Dogrudan), std::nullopt), {}, false, 0, 0, true);
        QCOMPARE(turler(l), (QList<Tur>{Tur::Tdv, Tur::SozlukteYok}));
        QCOMPARE(satirEtiketi(l[0]), u"TDV"_s);
        QCOMPARE(l[1].metin, u"Kubbealtı'nda yok"_s);
        QCOMPARE(turler(pencereSatirlari(sonuc(tdvOzet(TdvTur::Dogrudan), kubOzet()), {}, false, 0, 0, true)),
                 (QList<Tur>{Tur::Tdv, Tur::Kubbealti}));
        // Karşılaştırılamayan metin gösterilir, söylenir; uyan maddede dipnot yok. "(emin değil)" öbekte yazılmaz (yerine bu).
        QCOMPARE(l[0].dipnot, u"Cümledeki anlamıyla karşılaştırılamadı."_s);
        PencereDurumu d = sonuc(tdvOzet(TdvTur::Dogrudan, false), kubOzet(false));
        d.sonuc.tdv->uyum = AnlamUyumu::Uygun;
        l = pencereSatirlari(d, {}, false, 0, 0, true);
        QCOMPARE(turler(l), (QList<Tur>{Tur::Tdv, Tur::Kubbealti}));
        QVERIFY(l[0].dipnot.isEmpty() && !l[1].dipnot.isEmpty());
        std::swap(d.sonuc.tdv->uyum, d.sonuc.kubbealti->uyum);   // uyduğu bilinen önce
        QCOMPARE(turler(pencereSatirlari(d, {}, false, 0, 0, true)), (QList<Tur>{Tur::Kubbealti, Tur::Tdv}));
        // Göndermeyle bulunan madde: okur onu öbeğin kendi maddesi sanmasın. Anlamı başka olanda da söylenir.
        QVERIFY(l[0].yonlendirme.isEmpty() && l[1].yonlendirme.isEmpty());
        const QString gonderme = u"“Selimiye Camii” başlığı bu maddeye gönderiyor."_s;
        d.sonuc.tdv->yonlendiren = d.sonuc.kubbealti->yonlendiren = u"Selimiye Camii"_s;
        l = pencereSatirlari(d, {}, false, 0, 0, true);
        QCOMPARE((QStringList{l[0].yonlendirme, l[1].yonlendirme}), (QStringList{gonderme, gonderme}));
        QCOMPARE(satirHaritalari(l)[0].toMap().value(u"yonlendirme"_s).toString(), gonderme);
        d.sonuc.baskaKubbealti = std::exchange(d.sonuc.kubbealti, std::nullopt);
        QCOMPARE(pencereSatirlari(d, {}, false, 0, 0, true)[1].yonlendirme, gonderme);
        d = sonuc(tdvOzet(TdvTur::Dogrudan, false), kubOzet(false));
        d.sonuc.tdv->uyum = AnlamUyumu::Uygun;
        // Cümledeki anlam önce, numarası kendisinin; en çok üç anlam.
        KubbealtiOzet k = kubOzet();
        k.anlamlar = {{1, u"a"_s}, {2, u"b"_s}, {3, u"c"_s}, {4, u"d"_s}};
        k.uyum = AnlamUyumu::Uygun;
        k.anlamSira = 3;
        QCOMPARE(pencereSatirlari(sonuc(std::nullopt, k), {}, false, 0, 0, true)[0].anlamlar, (QStringList{u"3. c"_s, u"1. a"_s, u"2. b"_s}));
        // Madde içindeki deyimlerde numaralama baştan başlar (HAK: hakkından gelmek): yalnız o numaralı ilk anlam öne geçer.
        k.anlamlar = {{1, u"a"_s}, {2, u"b"_s}, {3, u"c"_s}, {1, u"deyim"_s}, {3, u"deyim üç"_s}};
        QCOMPARE(pencereSatirlari(sonuc(std::nullopt, k), {}, false, 0, 0, true)[0].anlamlar, (QStringList{u"3. c"_s, u"1. a"_s, u"2. b"_s}));
        k.anlamSira = 9;   // olmayan numara yok sayılır
        QCOMPARE(pencereSatirlari(sonuc(std::nullopt, k), {}, false, 0, 0, true)[0].anlamlar.first(), u"1. a"_s);
        // Madde içindeki söz: yalnız onun metni; numara oradaki anlamındır.
        k.anlamSira = 2;
        k.bicim = KubbealtiBicim{u"Söz almak"_s, u"1. Söz verdirmek; 2. Konuşmaya başlamak."_s};
        QCOMPARE(pencereSatirlari(sonuc(std::nullopt, k), {}, false, 0, 0, true)[0].anlamlar,
                 QStringList{u"Söz almak: 2. Konuşmaya başlamak. 1. Söz verdirmek;"_s});
        // Numara baştan başlarsa yalnız ilki.
        KubbealtiOzet y = k;
        y.bicim->metin = u"1. Bir. 2. İki. 1. Deyim. 2. Deyimin ikisi."_s;
        QCOMPARE(pencereSatirlari(sonuc(std::nullopt, y), {}, false, 0, 0, true)[0].anlamlar,
                 QStringList{u"Söz almak: 2. İki. 1. Bir. 1. Deyim. 2. Deyimin ikisi."_s});
        k.anlamSira.reset();
        QCOMPARE(pencereSatirlari(sonuc(std::nullopt, k), {}, false, 0, 0, true)[0].anlamlar,
                 QStringList{u"Söz almak: "_s + k.bicim->metin});
        // Bir sözlükteki başka anlam: "yok" denmez, metni yerine satırı.
        d = sonuc(tdvOzet(TdvTur::Dogrudan), std::nullopt);
        d.sonuc.baskaKubbealti = kubOzet();
        QCOMPARE(turler(pencereSatirlari(d, {}, false, 0, 0, true)), (QList<Tur>{Tur::Tdv, Tur::BaskaAnlam}));
        // Öbür sözlükteki aynı adlı madde altta sıralanıyorsa "yok" denmez; tek kelimede hiçbiri denmez.
        d = sonuc(std::nullopt, kubOzet());
        DigerMadde m;
        m.site = u"tdv"_s;
        m.id = u"x"_s;
        m.baslik = u"X"_s;
        d.sonuc.digerleri = {m};
        QVERIFY(!turler(pencereSatirlari(d, {}, false, 0, 0, true)).contains(Tur::SozlukteYok));
        l = pencereSatirlari(sonuc(std::nullopt, kubOzet()), {}, false, 0, 0);
        QCOMPARE(turler(l), QList<Tur>{Tur::Kubbealti});
        QVERIFY(!l[0].buyukBaslik && l[0].dipnot.isEmpty());
    }

    // Okuma süreleri (B2, B3): yalnız TDV metni görünen satırın maddesi; adı yazan satır ve Kubbealtı değil.
    // ---- Kök (tasarım 2027-01-01 §1.3) ----

    void kok_satirlari()
    {
        const auto kokler = [](const QString& ad) { return sozluk_json::kokler(fikstur(ad)); };
        const BakSonucu bos;
        const QList<KokMaddesi> acik = kokler(u"kok-acik"_s);
        QList<PencereSatiri> l = kokSatirlari(acik, bos);
        QCOMPARE(l.size(), 1);
        QCOMPARE(satirEtiketi(l.first()), u"Kökü: ŞEFKAT"_s);
        QCOMPARE(l.first().maddeId, u"102"_s);
        QCOMPARE(l.first().anlamlar.size(), 3);
        for (int i = 0; i < 3; ++i)   // metin sözlüğün aynısı
            QCOMPARE(l.first().anlamlar.at(i), u"%1. "_s.arg(i + 1) + acik.first().anlamlar.at(i).metin);
        const QList<KokMaddesi> zincir = kokler(u"kok-zincir"_s);
        l = kokSatirlari(zincir, bos);
        QCOMPARE(l.size(), 2);
        QCOMPARE(satirEtiketi(l.at(0)), u"Kökü: GÖZLÜK"_s);
        QCOMPARE(l.at(0).anlamlar.size(), 2);
        QCOMPARE(satirEtiketi(l.at(1)), u"Onun kökü: GÖZ"_s);
        QCOMPARE(l.at(1).anlamlar, QStringList{u"1. "_s + zincir.at(1).anlamlar.first().metin});
        l = kokSatirlari(kokler(u"kok-kapali"_s), bos);
        QCOMPARE(l.size(), 1);
        QCOMPARE(satirEtiketi(l.first()), u"Kökü: KUL"_s);
        QVERIFY(l.first().anlamlar.isEmpty());
        QVERIFY(kokSatirlari(kokler(u"kok-bos"_s), bos).isEmpty());
        // Anlamı girişte duran kök.
        KokMaddesi girisli{u"9"_s, u"TEK"_s, {}, {}, u" Uydurma tek anlam "_s, {}, true};
        QCOMPARE(kokGosterimleri({girisli}).first().anlamlar, QStringList{u"Uydurma tek anlam"_s});
        // Pencerede zaten duran kök yinelenmez, öteki kalır.
        BakSonucu s;
        s.kelime = u"gözlükçü"_s;
        s.kubbealti = kubOzet();
        s.kubbealti->id = u"202"_s;
        l = kokSatirlari(zincir, s);
        QCOMPARE(l.size(), 1);
        QCOMPARE(l.first().maddeId, u"203"_s);
        QCOMPARE(satirEtiketi(l.first()), u"Kökü: GÖZ"_s);
        s.kubbealti->id = u"1"_s;
        KelimeMaddesi alttaki{u"göz"_s, std::nullopt, kubOzet()};
        alttaki.kubbealti->id = u"203"_s;
        s.kelimeMaddeleri << alttaki;
        QCOMPARE(kokSatirlari(zincir, s).first().maddeId, u"202"_s);
        QCOMPARE(kokSatirlari(zincir, s).size(), 1);
    }

    // Hemen üstte başka kelimenin manası duruyorsa kök onun sanılmaz: önüne basılan kelimenin adı yazılır (Android kokSatirlari gibi).
    void kok_basilan_kelimenin_adiyla()
    {
        const QList<KokMaddesi> kokler = sozluk_json::kokler(fikstur(u"kok-zincir"_s));
        const KelimeMaddesi basilan = kelimeMaddesi(u"Hz."_s, u"hazret"_s, u"k9"_s), oteki = kelimeMaddesi(u"Ali"_s, {}, u"k8"_s),
                            kubsuz = kelimeMaddesi(u"Ali"_s, u"ali"_s, {});
        const auto ekler = [&](const PencereDurumu& d, bool yalnizKubbealti) {
            QStringList l;
            for (const PencereSatiri& s : kokSatirlari(kokler, d.sonuc, pencereSatirlari(d, {}, yalnizKubbealti, 0, 0)))
                l << (s.tur == Tur::KelimeBasligi ? s.baslik : satirEtiketi(s));
            return l;
        };
        const QStringList kok{u"Kökü: GÖZLÜK"_s, u"Onun kökü: GÖZ"_s};
        for (const bool yalniz : {false, true}) {
            QCOMPARE(ekler(kelimeli({basilan, oteki}), yalniz), QStringList{u"Hz."_s} + kok);
            QCOMPARE(ekler(kelimeli({oteki}, std::nullopt), yalniz), QStringList{u"Hz."_s} + kok);   // üstteki kelimenin kendisi
            QCOMPARE(ekler(kelimeli({oteki, basilan}), yalniz), kok);   // hemen üstündeki zaten onun
            QCOMPARE(ekler(kelimeli({}, std::nullopt), yalniz), kok);
        }
        QCOMPARE(ekler(kelimeli({basilan, kubsuz}), true), kok);   // küçük pencerede öbür kelime hiç yok
        QVERIFY(kokSatirlari({}, kelimeli({basilan, oteki}).sonuc, pencereSatirlari(kelimeli({basilan, oteki}), {}, false, 0, 0)).isEmpty());
    }

    void koku_sorulan_madde()
    {
        BakSonucu s;
        s.kelime = u"şefkatli"_s;
        QCOMPARE(kokuSorulan(s), std::nullopt);
        s.tdv = tdvOzet(TdvTur::Dogrudan);
        QCOMPARE(kokuSorulan(s), std::nullopt);
        s.kubbealti = kubOzet();
        QCOMPARE(kokuSorulan(s), std::optional(u"k1"_s));
        s.ifade = u"şefkatli el"_s;   // üstteki bütünün: kelimenin Kubbealtı maddesi gelmedi
        QCOMPARE(kokuSorulan(s), std::nullopt);
        KelimeMaddesi m{u"el"_s, std::nullopt, kubOzet()};
        m.kubbealti->id = u"k2"_s;
        s.kelimeMaddeleri = {m};
        QCOMPARE(kokuSorulan(s), std::nullopt);
        m.soz = u"şefkatli"_s;
        m.kubbealti->id = u"k3"_s;
        s.kelimeMaddeleri << m;
        QCOMPARE(kokuSorulan(s), std::optional(u"k3"_s));
        s.ifade.reset();
        QCOMPARE(kokuSorulan(s), std::optional(u"k3"_s));
        s.kelimeMaddeleri.last().kubbealti.reset();
        s.kelimeMaddeleri.last().tdv = tdvOzet(TdvTur::Dogrudan);
        QCOMPARE(kokuSorulan(s), std::nullopt);
    }

    // Mana kök beklenmeden gösterilir; kök gelince altına eklenir. Kayıt köklü ve köksüz aynıdır.
    void kok_sonradan_alta_eklenir()
    {
        Ortam o;
        o.kokKipi = 2;
        o.kokGecikmesi = 300;
        QVERIFY(o.baslat());
        o.lugat->ac(o.okuyucu.get(), Ortam::elle(u"ihlâs"_s));
        QVERIFY(o.sonucBekle());
        const QStringList once = o.satirTurleri();
        QVERIFY(!once.contains(u"kok"_s));
        const QVariantList onceki = o.lugat->satirlar();
        const int surum = int(o.sozluk->yazimSayaci());
        QVERIFY(QTest::qWaitFor([&] { return o.satirTurleri() == once + QStringList{u"kok"_s, u"kok"_s}; }, 5000));
        QCOMPARE(o.lugat->satirlar().first(onceki.size()), onceki);
        QCOMPARE(int(o.sozluk->yazimSayaci()), surum);   // kök hiçbir şey yazmaz
        QCOMPARE(o.lugat->kok(), QString());
        QCOMPARE(o.istekSayisi("/v1/kok/694355"), 1);
        QVERIFY(o.yerlesti());
        QCOMPARE(o.sozluk->ozet().sozcukler.keys(), QStringList{IHLAS});
        QCOMPARE(o.sozluk->ozet().bakislar.value(IHLAS).size(), 1);
        QCOMPARE(o.satirTurleri(), once + QStringList({u"kok"_s, u"kok"_s}));   // özet yenilenince de durur
        QSignalSpy ac(o.lugat.get(), &LugatDenetleyici::maddeAcIstendi);
        o.lugat->kokMaddesiAc(u"203"_s);
        o.lugat->kokMaddesiAc(u"999"_s);
        QCOMPARE(ac.size(), 1);
        QCOMPARE(ac.first(), (QVariantList{u"kubbealti"_s, u"203"_s}));
        // Saklı: bağlantı yokken de gelir; notu aynı sözcüktedir.
        o.kapali = true;
        o.lugat->ac(o.okuyucu.get(), Ortam::elle(u"ihlâs"_s));
        QVERIFY(QTest::qWaitFor([&] { return o.satirTurleri().contains(u"kok"_s); }, 5000));
        QCOMPARE(o.lugat->sozcuk(), IHLAS);
    }

    void gec_gelen_kok_baska_kelimeye_dusmez()
    {
        Ortam o;
        o.kokKipi = 1;
        o.kokGecikmesi = 500;
        QVERIFY(o.baslat());
        o.lugat->ac(o.okuyucu.get(), Ortam::elle(u"ihlâs"_s));
        QVERIFY(o.sonucBekle());
        o.lugat->ac(o.okuyucu.get(), Ortam::elle(u"qxzv"_s));
        QVERIFY(o.sonucBekle(u"bulunamadi"_s));
        QTest::qWait(700);
        QCOMPARE(o.satirTurleri(), QStringList{u"ileti"_s});
        o.kokKipi = 0;   // eski sunucu: kök satırı da hata da yok
        o.lugat->ac(o.okuyucu.get(), Ortam::elle(u"tefekkür"_s));
        QVERIFY(o.sonucBekle());
        QTest::qWait(200);
        QCOMPARE(o.istekSayisi("/v1/kok/700001"), 1);
        QVERIFY(!o.satirTurleri().contains(u"kok"_s));
        // Kapatılmış panele gelmez.
        o.kokKipi = 1;
        o.lugat->ac(o.okuyucu.get(), Ortam::elle(u"tefekkür"_s));
        QVERIFY(o.sonucBekle());
        o.lugat->kapat();
        QTest::qWait(700);
        QVERIFY(o.lugat->satirlar().isEmpty());
    }

    void obekte_kok_sorulmaz()
    {
        Ortam o;
        o.kokKipi = 1;
        o.ifadeKipi = 2;
        o.ifadeKelimeleri = true;
        QVERIFY(o.baslat());
        o.lugat->ac(o.okuyucu.get(), Ortam::elle(OBEK));
        QVERIFY(o.sonucBekle());
        QTest::qWait(200);
        for (const auto& i : o.sunucu.istekler())
            QVERIFY(!i.yol.startsWith("/v1/kok/"));
    }

    void buyuk_pencerede_kok()
    {
        Ortam o;
        o.kokKipi = 1;
        QVERIFY(o.baslat());
        MaddeDenetleyici m(o.sozluk);
        m.ac(u"kubbealti"_s, u"694355"_s, false);
        QVERIFY(madde(m));
        QVERIFY(QTest::qWaitFor([&] { return !m.kokler().isEmpty(); }, 5000));
        const QVariantMap k = m.kokler().first().toMap();
        QCOMPARE(k.value(u"etiket"_s).toString(), u"Kökü: ŞEFKAT"_s);
        QCOMPARE(k.value(u"maddeId"_s).toString(), u"102"_s);
        QCOMPARE(k.value(u"anlamlar"_s).toList().size(), 4);   // bütün anlamları
        QCOMPARE(k.value(u"anlamlar"_s).toList().last().toMap().value(u"no"_s).toString(), u"4."_s);
        o.kokKipi = 3;
        m.ac(u"kubbealti"_s, u"102"_s, true);
        QVERIFY(m.kokler().isEmpty());
        QVERIFY(QTest::qWaitFor([&] { return !m.kokler().isEmpty(); }, 5000));
        QCOMPARE(m.kokler().first().toMap().value(u"etiket"_s).toString(), u"Kökü: KUL"_s);
        QVERIFY(m.kokler().first().toMap().value(u"anlamlar"_s).toList().isEmpty());
        m.ac(u"tdv"_s, u"ihlas"_s, false);
        QVERIFY(madde(m));
        QTest::qWait(200);
        QVERIFY(m.kokler().isEmpty());
        m.kapat();
    }

    void tdv_metni_gorunen_maddeler()
    {
        const auto l = [](const PencereDurumu& d) { return gorunenTdvMaddeleri(d, pencereSatirlari(d, {}, false, 0, 0)); };
        const TdvMaddesi ihlas{u"ihlas"_s, u"İHLÂS"_s};
        QCOMPARE(l(sonuc(tdvOzet(TdvTur::Dogrudan), kubOzet())), QList<TdvMaddesi>{ihlas});
        QCOMPARE(l(sonuc(tdvOzet(TdvTur::Ilgili), kubOzet())), QList<TdvMaddesi>());
        QCOMPARE(l(sonuc(std::nullopt, kubOzet())), QList<TdvMaddesi>());
        QCOMPARE(l(durum(PencereDurumu::Tur::Yukleniyor)), QList<TdvMaddesi>());
        TdvOzet bos = tdvOzet(TdvTur::Dogrudan);
        bos.ozet = bos.tanim = u" "_s;
        QCOMPARE(l(sonuc(bos, std::nullopt)), QList<TdvMaddesi>());
        // Aynı adlı öteki maddeler: ayırt eden metni olan sayılır.
        PencereDurumu d = sonuc(tdvOzet(TdvTur::Dogrudan), std::nullopt);
        DigerMadde metinli, adi;
        metinli.site = adi.site = u"tdv"_s;
        metinli.baslik = adi.baslik = u"İHLÂS"_s;
        metinli.id = u"ihlas--2"_s;
        metinli.ayirt = u"Bir sûre"_s;
        adi.id = u"ihlas--3"_s;
        d.sonuc.digerleri = {metinli, adi};
        QCOMPARE(l(d), (QList<TdvMaddesi>{ihlas, {u"ihlas--2"_s, u"İHLÂS"_s}}));
        // Öbeğin parçaları: Kubbealtı'sı olanda o görünür, TDV metni değil.
        TdvOzet sabir = tdvOzet(TdvTur::Dogrudan);
        sabir.id = u"sabir"_s;
        sabir.baslik = u"SABIR"_s;
        const QList<ObekParcasi> parcalar{{u"ihlâs"_s, sonuc(tdvOzet(TdvTur::Dogrudan), std::nullopt)},
                                          {u"sabır"_s, sonuc(sabir, std::nullopt)},
                                          {u"zaman"_s, sonuc(tdvOzet(TdvTur::Dogrudan), kubOzet())},
                                          {u"xq"_s, durum(PencereDurumu::Tur::Yukleniyor)}};
        QCOMPARE(gorunenTdvMaddeleri({}, obekSatirlari(parcalar, {}, ObekAramasi::Bulunamadi, {})), (QList<TdvMaddesi>{ihlas, {u"sabir"_s, u"SABIR"_s}}));
    }

    void kok_yazisi()
    {
        QCOMPARE(kokYazisi(u"TEFEKKÜR"_s, u"tefekkürün"_s), u"tefekkür"_s);
        QCOMPARE(kokYazisi(u"İHLÂS"_s, u"İhlâs"_s), QString());
        QCOMPARE(kokYazisi(u"İHLÂS"_s, u"İHLÂS"_s), QString());
        QCOMPARE(kokYazisi(u"IŞIK"_s, u"ışığın"_s), u"ışık"_s);
        QCOMPARE(turkceBuyuk(u"ihlâs ışık"_s), u"İHLÂS IŞIK"_s);
        QCOMPARE(turkceKucuk(u"İHLÂS IŞIK"_s), u"ihlâs ışık"_s);
    }

    void gecis_alintisi()
    {
        Bakis b;
        b.cevreMetin = u"Kelime göze çarpar, mana kalbe iner; arada kalan zaman tefekkürün zamanıdır."_s;
        b.katliYazilis = katliAnahtar(u"tefekkürün"_s);
        QCOMPARE(gecisAlintisi(b), u"“arada kalan zaman…”"_s);
        // Önünde kelime yok: kelime ve sonraki 2 kelime.
        b.cevreMetin = u"Tefekkürün zamanıdır bu; okuyan anlar."_s;
        QCOMPARE(gecisAlintisi(b), u"“Tefekkürün zamanıdır bu…”"_s);
        // Önünde bir kelime: yalnız o.
        b.cevreMetin = u"— Ve tefekkürün"_s;
        QCOMPARE(gecisAlintisi(b), u"“Ve…”"_s);
        // Kesmeli yazılış katlanarak bulunur.
        b.cevreMetin = u"bir iki üç dört Allah’ın rahmeti"_s;
        b.katliYazilis = katliAnahtar(u"Allah’ın"_s);
        QCOMPARE(gecisAlintisi(b), u"“iki üç dört…”"_s);
        // Bulunamazsa ilk 3 kelime; boşsa boş.
        b.katliYazilis = u"yok"_s;
        QCOMPARE(gecisAlintisi(b), u"“bir iki üç…”"_s);
        b.cevreMetin.clear();
        QCOMPARE(gecisAlintisi(b), QString());
    }

    void gecis_etiketi()
    {
        sinama::kulliyatGerek();
        const auto k = ortakKulliyat();
        const KitapBilgisi sozler = *k->kitap(SOZLER);
        const Bolum b3 = k->bolum(sozler, 3);
        Bakis b;
        b.kitapId = SOZLER;
        b.bolum = 3;
        b.konum = int(b3.metin.size() / 2);
        const int sira = konum::sayfaSirasi(b3, b.konum);
        QVERIFY(b3.sayfalar.at(sira).no);
        QCOMPARE(gecisEtiketi(*k, b), u"Sözler · s. %1"_s.arg(*b3.sayfalar.at(sira).no));
        // Basılı sayfası olmayan kitap (dua): bölüm.
        b.kitapId = u"herkul:dua:ekd"_s;
        b.bolum = 1;
        b.konum = 0;
        const KitapBilgisi dua = *k->kitap(b.kitapId);
        QVERIFY(!k->bolum(dua, 1).sayfalar.first().no);
        QCOMPARE(gecisEtiketi(*k, b), u"%1 · Bölüm 2"_s.arg(dua.baslik));
        QVERIFY(gecisYeri(*k, b).acilir);
        // Bilinmeyen kitap (telefonda okunan, masaüstünde yok): kimlik; satır açılmaz.
        b.kitapId = u"yok:kitap"_s;
        QCOMPARE(gecisEtiketi(*k, b), u"yok:kitap"_s);
        QVERIFY(!gecisYeri(*k, b).acilir);
        // Bu cihazda olmayan eklenen kitap: ham kimlik değil.
        b.kitapId = u"u-"_s + QString(32, u'a');
        QCOMPARE(gecisEtiketi(*k, b), u"Silinmiş kitap"_s);
        QVERIFY(!gecisYeri(*k, b).acilir);
        // Uzunluk bölüm metnindeki kelimeden.
        b.kitapId = SOZLER;
        b.bolum = 3;
        const auto kelime = kelimeAraligi(b3.metin, int(b3.metin.indexOf(u' ', b3.metin.size() / 2)) + 1);
        QVERIFY(kelime);
        b.konum = kelime->first;
        QCOMPARE(gecisYeri(*k, b).uzunluk, kelime->second - kelime->first);
    }

    // ---------------------------------------------------------------- denetleyici

    void ac_hemen_araniyor_gosterir()
    {
        Ortam o;
        QVERIFY(o.baslat());
        QSignalSpy degisti(o.lugat.get(), &LugatDenetleyici::degisti);
        QVERIFY(!o.lugat->acik());
        QCOMPARE(o.lugat->durum(), QString());   // kapalı: durum yok
        o.lugat->ac(o.okuyucu.get(), Ortam::elle(u"İhlâs"_s));
        // Aynı olay döngüsünde: ağ beklenmez.
        QVERIFY(o.lugat->acik());
        QCOMPARE(o.lugat->kelime(), u"İhlâs"_s);
        QCOMPARE(o.lugat->durum(), u"araniyor"_s);
        QCOMPARE(o.lugat->satirlar().size(), 1);
        QCOMPARE(satirHaritasi(*o.lugat, 0).value(u"tur"_s).toString(), u"ileti"_s);
        QCOMPARE(satirHaritasi(*o.lugat, 0).value(u"metin"_s).toString(), u"Aranıyor…"_s);
        QVERIFY(degisti.size() >= 1);
        QVERIFY(o.sonucBekle());
        QCOMPARE(satirHaritasi(*o.lugat, 0).value(u"tur"_s).toString(), u"tdv"_s);
        QCOMPARE(satirHaritasi(*o.lugat, 0).value(u"baslik"_s).toString(), u"İHLÂS"_s);
        QCOMPARE(satirHaritasi(*o.lugat, 0).value(u"etiket"_s).toString(), u"TDV · İHLÂS"_s);
        QCOMPARE(satirHaritasi(*o.lugat, 1).value(u"tur"_s).toString(), u"kubbealti"_s);
        QCOMPARE(satirHaritasi(*o.lugat, 1).value(u"anlamlar"_s).toStringList().size(), 3);
        QCOMPARE(o.lugat->sozcuk(), IHLAS);
        // Boş kelimeli dokunuş paneli değiştirmez.
        o.lugat->ac(o.okuyucu.get(), QVariantMap{});
        QCOMPARE(o.lugat->kelime(), u"İhlâs"_s);
        QCOMPARE(o.lugat->durum(), u"sonuc"_s);
    }

    // Review Focus: eski kelimenin geç gelen cevabı yeni paneli ezmez; iki bakış da kaydedilir (Android gibi).
    void gec_gelen_eski_cevap_yeni_paneli_ezmez()
    {
        Ortam o;
        o.tefekkurGecikmesi = 1000;
        QVERIFY(o.baslat());
        QVariantMap ilk = o.dokunus(0), ikinci = o.dokunus(1);
        ilk[u"kelime"_s] = u"tefekkürün"_s;
        ikinci[u"kelime"_s] = u"ihlâs"_s;
        o.lugat->ac(o.okuyucu.get(), ilk);
        QCOMPARE(o.lugat->durum(), u"araniyor"_s);
        o.lugat->ac(o.okuyucu.get(), ikinci);
        QCOMPARE(o.lugat->kelime(), u"ihlâs"_s);
        QCOMPARE(o.lugat->durum(), u"araniyor"_s);
        QTest::qWait(1500);
        QCOMPARE(o.lugat->kelime(), u"ihlâs"_s);
        QCOMPARE(o.lugat->durum(), u"sonuc"_s);
        QCOMPARE(satirHaritasi(*o.lugat, 0).value(u"baslik"_s).toString(), u"İHLÂS"_s);
        QCOMPARE(o.lugat->sozcuk(), IHLAS);
        QCOMPARE(o.bakSayisi.load(), 2);
        // İki bakış da kaydedildi (yerleriyle).
        QTRY_VERIFY_WITH_TIMEOUT(o.sozluk->ozet().bakislar.value(TEFEKKUR).size() == 1, 5000);
        QCOMPARE(o.sozluk->ozet().bakislar.value(IHLAS).size(), 1);
        QCOMPARE(o.sozluk->ozet().bakislar.value(TEFEKKUR).first().katliYazilis, u"tefekkürün"_s);
    }

    // Spec Kabul 4: sunucu kapalıyken "Sunucuya ulaşılamadı"; okuyucu takılmaz.
    void sunucu_kapaliyken_ulasilamadi()
    {
        Ortam o;
        QVERIFY(o.baslat(SOZLER, kapaliAdres()));
        const int sira = o.okuyucu->sira();
        o.lugat->ac(o.okuyucu.get(), o.dokunus(0));
        QCOMPARE(o.lugat->durum(), u"araniyor"_s);
        o.okuyucu->sonraki();   // panel açıkken okuyucu çalışır
        QVERIFY(bosta(*o.okuyucu));
        QCOMPARE(o.okuyucu->sira(), sira + 1);
        QVERIFY(o.sonucBekle(u"ulasilamadi"_s));
        QCOMPARE(o.lugat->satirlar().size(), 1);
        QCOMPARE(satirHaritasi(*o.lugat, 0).value(u"tur"_s).toString(), u"ileti"_s);
        QCOMPARE(satirHaritasi(*o.lugat, 0).value(u"metin"_s).toString(), u"Sunucuya ulaşılamadı"_s);
        QCOMPARE(o.lugat->sozcuk(), QString());
        QVERIFY(o.sozluk->ozet().sozcukler.isEmpty());   // bulunamayan kayıt bırakmaz
    }

    // "Sözlüğü kapalı tut" seçilmişse panel genel "ulaşılamadı" yerine "kapalı" durumunu gösterir (ileti satırı yok;
    // QML kendi satırını ve "Sözlüğü aç" düğmesini çizer), ağa çıkılmaz. sozluguAc ayarı açar ve o kelimeye hemen
    // yeniden bakar.
    void kapali_sozluk_paneli_ve_yeniden_acma()
    {
        Ayarlar* a = Ayarlar::ornek();
        a->sozlukKapaliAyarla(true);
        const auto geriAl = qScopeGuard([a] { a->sozlukKapaliAyarla(false); });
        Ortam o;
        QVERIFY(o.baslat());
        QVERIFY(o.lugat->sozlukKapali());
        QSignalSpy kapaliDegisti(o.lugat.get(), &LugatDenetleyici::sozlukKapaliDegisti);
        const QVariantMap d = o.dokunus(0);
        o.lugat->ac(o.okuyucu.get(), d);
        QVERIFY(o.sonucBekle(u"kapali"_s));
        QVERIFY(o.lugat->satirlar().isEmpty());   // "Sunucuya ulaşılamadı" iletisi yok
        QTest::qWait(100);
        QCOMPARE(o.sunucu.istekler().size(), 0);

        o.lugat->sozluguAc();
        QVERIFY(!a->sozlukKapali());
        QVERIFY(!o.lugat->sozlukKapali());
        QCOMPARE(kapaliDegisti.size(), 1);
        QCOMPARE(o.lugat->kelime(), d.value(u"kelime"_s).toString());
        QVERIFY(o.sonucBekle());
        QCOMPARE(o.bakSayisi.load(), 1);
        QCOMPARE(satirHaritasi(*o.lugat, 0).value(u"tur"_s).toString(), u"tdv"_s);

        // Panel kapalıyken açılırsa yalnız ayar değişir (bakılacak kelime yok).
        o.lugat->kapat();
        a->sozlukKapaliAyarla(true);
        o.lugat->sozluguAc();
        QVERIFY(!a->sozlukKapali());
        QTest::qWait(100);
        QCOMPARE(o.bakSayisi.load(), 1);
        QVERIFY(!o.lugat->acik());
    }

    // ---- Söz öbeği (tasarım 2026-12-24 §5)

    // Maddesi olan öbek: tek istek, bugünkü gibi kayıt ve not.
    void obegin_maddesi_kaydedilir_ve_tek_istek_gider()
    {
        Ortam o;
        o.ifadeKipi = 2;
        QVERIFY(o.baslat());
        QVariantMap d = o.dokunus(0);
        d[u"kelime"_s] = OBEK;
        o.lugat->ac(o.okuyucu.get(), d);
        QCOMPARE(o.lugat->durum(), u"araniyor"_s);
        QVERIFY(o.lugat->obek());
        QVERIFY(o.sonucBekle());
        QVERIFY(!o.lugat->obek());
        QCOMPARE(o.satirTurleri(), (QStringList{u"kubbealti"_s, u"sozlukteYok"_s}));
        QCOMPARE(satirHaritasi(*o.lugat, 0).value(u"baslik"_s).toString(), u"MEVHİBE-İ SÜBHÂNİYYE"_s);
        QVERIFY(satirHaritasi(*o.lugat, 0).value(u"buyukBaslik"_s).toBool());
        QVERIFY(!satirHaritasi(*o.lugat, 0).contains(u"dipnot"_s));
        QCOMPARE(o.istekSayisi("/v1/ifade"), 1);
        // Çevre metin kelimedeki gibi gider (Baglam.h).
        const BakIstegi b0 = bakIstegi(d.value(u"baglam"_s).toString(), d.value(u"baglamOfseti"_s).toInt(), OBEK);
        for (const auto& i : o.sunucu.istekler())
            if (i.yol == "/v1/ifade")
                QCOMPARE(QJsonDocument::fromJson(i.govde).object(),
                         (QJsonObject{{u"ifade"_s, OBEK}, {u"genis_sol"_s, b0.genisSol}, {u"genis_sag"_s, b0.genisSag}}));
        QCOMPARE(o.lugat->sozcuk(), u"|77"_s);
        QVERIFY(o.yerlesti());
        const QList<Bakis> b = o.sozluk->ozet().bakislar.value(u"|77"_s);
        QCOMPARE(b.size(), 1);
        QCOMPARE(b.first().kitapId, SOZLER);
        o.lugat->notYaz(u"öbek notu"_s);
        QVERIFY(o.yerlesti());
        QCOMPARE(o.sozluk->ozet().notlar.value(u"|77"_s).size(), 1);
    }

    // Aynı adlı birkaç madde: ilki gösterilir, ötekiler "İlgili TDV maddesi" gibi basılan satırlarla.
    void ayni_adli_maddeler()
    {
        Ortam o;
        o.ifadeKipi = 3;
        QVERIFY(o.baslat());
        o.lugat->ac(o.okuyucu.get(), Ortam::elle(u"dil altı"_s));
        QVERIFY(o.sonucBekle());
        QCOMPARE(o.satirTurleri(), (QStringList{u"kubbealti"_s, u"digerMadde"_s, u"digerMadde"_s}));
        QCOMPARE(satirHaritasi(*o.lugat, 1).value(u"etiket"_s).toString(), u"TDV’de aynı adlı 1. madde: DİL ALTI"_s);
        QCOMPARE(satirHaritasi(*o.lugat, 2).value(u"etiket"_s).toString(), u"Kubbealtı’nda aynı adlı 2. madde: DİL ALTI"_s);
        QSignalSpy madde(o.lugat.get(), &LugatDenetleyici::maddeAcIstendi);
        QCOMPARE(satirHaritasi(*o.lugat, 0).value(u"ayirt"_s).toString(), u"ilk"_s);
        QVERIFY(!satirHaritasi(*o.lugat, 1).contains(u"ayirt"_s));
        const QVariantMap son = satirHaritasi(*o.lugat, 2);
        QCOMPARE(son.value(u"ayirt"_s).toString(), u"ikinci"_s);
        o.lugat->digerMaddeAc(son.value(u"site"_s).toString(), son.value(u"maddeId"_s).toString());
        o.lugat->digerMaddeAc(u"tdv"_s, u"82"_s);   // kimlik site + id
        QCOMPARE(madde.size(), 1);
        QCOMPARE(madde.at(0), (QVariantList{u"kubbealti"_s, u"82"_s}));
        QCOMPARE(o.lugat->sozcuk(), u"|81"_s);
        // Sonraki kelimede öteki maddeler kalmaz.
        o.lugat->ac(o.okuyucu.get(), Ortam::elle(u"ihlâs"_s));
        QVERIFY(o.sonucBekle());
        QVERIFY(!o.satirTurleri().contains(u"digerMadde"_s));
    }

    // Maddesiz öbek: "bulunamadı" ve parçalar (komşular bağlam); Kelimeler'e ve boyamaya iz düşmez.
    void maddesiz_obek_parcalari()
    {
        Ortam o;
        o.ifadeKipi = 1;
        QVERIFY(o.baslat());
        const quint64 yazim = o.sozluk->yazimSayaci();
        o.lugat->ac(o.okuyucu.get(), Ortam::elle(u"“mevhibe i sübhaniye,”"_s));
        QVERIFY(o.satirlarBekle(MADDESIZ));
        QCOMPARE(o.lugat->durum(), u"parcalar"_s);
        QVERIFY(o.lugat->obek());
        QCOMPARE(satirHaritasi(*o.lugat, 0).value(u"metin"_s).toString(), u"Bu söz grubu Kubbealtı'nda ve TDV'de bulunamadı."_s);
        QVERIFY(!satirHaritasi(*o.lugat, 0).value(u"araniyor"_s).toBool());
        QCOMPARE(satirHaritasi(*o.lugat, 1).value(u"metin"_s).toString(), u"Kelimeleri tek tek"_s);
        const QVariantMap ilk = satirHaritasi(*o.lugat, 2), ikinci = satirHaritasi(*o.lugat, 3);
        QCOMPARE(ilk.value(u"etiket"_s).toString(), u"KUBBEALTI · MEVHİBE"_s);
        QCOMPARE(ilk.value(u"metin"_s).toString(), u"Bağış, bahşiş (uydurma)"_s);
        QVERIFY(ilk.value(u"acilir"_s).toBool() && ilk.value(u"emin"_s).toBool());
        QCOMPARE(ikinci.value(u"metin"_s).toString(), u"Sübhâniyye: Uydurma biçim anlamı"_s);
        QVERIFY(!ikinci.value(u"emin"_s).toBool());
        QCOMPARE(o.istekSayisi("/v1/ifade"), 1);
        QCOMPARE(o.istekSayisi("/v1/bak"), 2);
        for (const auto& i : o.sunucu.istekler()) {
            const QJsonObject j = QJsonDocument::fromJson(i.govde).object();
            if (j.value(u"kelime"_s) == u"sübhaniye"_s)
                QCOMPARE(j.value(u"sol"_s).toString(), u"vhibe-i "_s);
        }
        // Parçaya basınca onun maddesi.
        QSignalSpy madde(o.lugat.get(), &LugatDenetleyici::maddeAcIstendi);
        o.lugat->parcaAc(1);
        o.lugat->parcaAc(9);
        QCOMPARE(madde.size(), 1);
        QCOMPARE(madde.at(0), (QVariantList{u"kubbealti"_s, u"72"_s}));
        // İz yok.
        QVERIFY(o.sozluk->ozet().sozcukler.isEmpty());
        QCOMPARE(o.sozluk->yazimSayaci(), yazim);
        QVERIFY(o.lugat->sozcuk().isEmpty() && o.lugat->yerler().isEmpty() && o.lugat->renkDurumu().isEmpty());
        // İkinci bakış önbellekten: yeni istek yok.
        const qsizetype n = o.sunucu.istekler().size();
        o.lugat->ac(o.okuyucu.get(), Ortam::elle(OBEK));
        QVERIFY(o.satirlarBekle(MADDESIZ));
        QTest::qWait(100);
        QVERIFY(o.sunucu.istekler().size() <= n + 1);   // emin olmayan parça ağdan tazelenir (bugünkü kural)
    }

    // Aranırken söylenir, parçalar beklemez; bulunan madde onların yerine geçer ve tek kelimenin sonucu gibi kaydedilir.
    void parcalar_aramayi_beklemez()
    {
        Ortam o;
        o.ifadeKipi = 2;
        o.ifadeGecikmesi = 1200;
        QVERIFY(o.baslat());
        o.lugat->ac(o.okuyucu.get(), Ortam::elle(OBEK));
        QCOMPARE(satirHaritasi(*o.lugat, 0).value(u"metin"_s).toString(), u"Sözlüklerde aranıyor…"_s);
        QVERIFY(o.satirlarBekle(MADDESIZ, true));
        QCOMPARE(satirHaritasi(*o.lugat, 0).value(u"metin"_s).toString(), u"Sözlüklerde aranıyor…"_s);
        QVERIFY(satirHaritasi(*o.lugat, 0).value(u"araniyor"_s).toBool());
        QCOMPARE(o.lugat->durum(), u"araniyor"_s);
        QVERIFY(o.sozluk->ozet().sozcukler.isEmpty());
        QSignalSpy madde(o.lugat.get(), &LugatDenetleyici::maddeAcIstendi);
        o.lugat->parcaAc(0);
        QCOMPARE(madde.size(), 1);
        QVERIFY(o.sonucBekle());
        QCOMPARE(o.satirTurleri(), (QStringList{u"kubbealti"_s, u"sozlukteYok"_s}));
        QCOMPARE(o.lugat->sozcuk(), u"|77"_s);
        QVERIFY(o.yerlesti());
        QCOMPARE(o.sozluk->ozet().bakislar.value(u"|77"_s).size(), 1);
    }

    // Maddenin anlamı cümledekinden başkaysa anlam diye gösterilmez ve Kelimeler'e yazılmaz; satırı metnini açar.
    void anlami_baska_madde()
    {
        Ortam o;
        o.ifadeKipi = 5;
        QVERIFY(o.baslat());
        QSignalSpy bitti(o.lugat.get(), &LugatDenetleyici::aramaTaslagiBitti);
        o.lugat->ac(o.okuyucu.get(), Ortam::elle(OBEK));
        o.lugat->notYaz(u"yazım"_s);
        QVERIFY(o.satirlarBekle({u"parcalarBasligi"_s, u"parca"_s, u"parca"_s, u"baskaAnlam"_s}));
        QCOMPARE(bitti.size(), 1);   // yazılan not yitmez
        QCOMPARE(bitti.at(0).at(2).toString(), u"yazım"_s);
        QCOMPARE(bitti.at(0).at(3).toBool(), false);
        const QVariantMap b = satirHaritasi(*o.lugat, 3);
        QCOMPARE(b.value(u"metin"_s).toString(), u"Sözlükte var, ama bu cümledeki anlamı farklı."_s);
        QCOMPARE(b.value(u"etiket"_s).toString(), u"KUBBEALTI · MEVHİBE-İ SÜBHÂNİYYE"_s);
        QSignalSpy madde(o.lugat.get(), &LugatDenetleyici::maddeAcIstendi);
        o.lugat->digerMaddeAc(b.value(u"site"_s).toString(), b.value(u"maddeId"_s).toString());
        o.lugat->digerMaddeAc(u"tdv"_s, u"77"_s);
        QCOMPARE(madde.size(), 1);
        QCOMPARE(madde.at(0), (QVariantList{u"kubbealti"_s, u"77"_s}));
        QVERIFY(o.sozluk->ozet().sozcukler.isEmpty() && o.lugat->sozcuk().isEmpty());
        // TDV'ninki uyuyor: o gösterilir ve yalnız o kaydedilir.
        o.ifadeKipi = 7;
        o.lugat->ac(o.okuyucu.get(), Ortam::elle(u"mevhibe-i sübhâniyye"_s));
        QVERIFY(o.sonucBekle());
        QCOMPARE(o.satirTurleri(), (QStringList{u"tdv"_s, u"baskaAnlam"_s}));
        QCOMPARE(o.lugat->sozcuk(), u"mevhibe-i-subhaniyye|"_s);
        o.lugat->digerMaddeAc(u"kubbealti"_s, u"77"_s);
        QCOMPARE(madde.size(), 2);
        // Biri başka, öbürü karşılaştırılamadı: metni gösterilir (kaydı yalnız onun), "anlamı farklı"nın üstünde parçalar kalır.
        o.ifadeKipi = 9;
        o.parcaGecikmesi = 300;
        o.lugat->ac(o.okuyucu.get(), Ortam::elle(u"mevhibe-yi sübhaniye"_s));
        QVERIFY(o.sonucBekle());
        QVERIFY(o.satirlarBekle({u"tdv"_s, u"parcalarBasligi"_s, u"parca"_s, u"parca"_s, u"baskaAnlam"_s}));
        QVERIFY(satirHaritasi(*o.lugat, 0).contains(u"dipnot"_s));
        QCOMPARE(o.lugat->sozcuk(), u"mevhibe-i-subhaniyye|"_s);
        o.lugat->parcaAc(0);
        QCOMPARE(madde.last(), (QVariantList{u"kubbealti"_s, u"71"_s}));
        o.lugat->ac(o.okuyucu.get(), Ortam::elle(u"ihlâs"_s));   // sonraki kelimede kalmazlar
        QVERIFY(o.sonucBekle());
        QVERIFY(!o.satirTurleri().contains(u"parca"_s));
    }

    // Bulunan öbeğin altında kelimelerinin kendi manası, önbellekten de; parçaların gösterildiği durumda yinelenmez.
    void bulunan_obegin_altinda_kelimeleri()
    {
        Ortam o;
        o.ifadeKipi = 2;
        o.ifadeKelimeleri = true;
        QVERIFY(o.baslat());
        o.lugat->ac(o.okuyucu.get(), Ortam::elle(OBEK));
        for (const bool onbellekten : {false, true}) {
            QVERIFY(o.sonucBekle());
            QCOMPARE(o.satirTurleri(), (QStringList{u"kubbealti"_s, u"sozlukteYok"_s, u"kelimeBasligi"_s, u"kubbealti"_s, u"kelimeBasligi"_s, u"kubbealti"_s}));
            QVERIFY(satirHaritasi(*o.lugat, 0).value(u"buyukBaslik"_s).toBool() && !satirHaritasi(*o.lugat, 3).value(u"buyukBaslik"_s).toBool());
            QCOMPARE(satirHaritasi(*o.lugat, 4).value(u"baslik"_s).toString(), u"sübhaniye"_s);
            QCOMPARE(o.lugat->baslik(), OBEK);
            QVERIFY(o.yerlesti());
            QCOMPARE(o.sozluk->ozet().sozcukler.keys(), QStringList{u"|77"_s});
            QCOMPARE(o.istekSayisi("/v1/ifade"), 1);
            if (!onbellekten)
                o.lugat->yenidenBak();
        }
        QSignalSpy madde(o.lugat.get(), &LugatDenetleyici::maddeAcIstendi);
        o.lugat->digerMaddeAc(u"kubbealti"_s, u"72"_s);
        QCOMPARE(madde.size(), 1);
        o.ifadeKipi = 9;   // karşılaştırılamadı + başka anlam: parçalar durur
        o.lugat->ac(o.okuyucu.get(), Ortam::elle(u"mevhibe-yi sübhaniye"_s));
        QVERIFY(o.sonucBekle());
        QVERIFY(o.satirlarBekle({u"tdv"_s, u"parcalarBasligi"_s, u"parca"_s, u"parca"_s, u"baskaAnlam"_s}));
    }

    // Deyim cümleye uymuyor (sofranın ⟦başına geldik⟧): yalnız adı geçer; kelimeler bir kez, parça olarak. Önbellekten de.
    void uymayan_obekte_kelimeler_bir_kez()
    {
        Ortam o;
        o.ifadeKipi = 5;
        o.ifadeKelimeleri = true;
        QVERIFY(o.baslat());
        for (int i = 0; i < 2; ++i) {
            o.lugat->ac(o.okuyucu.get(), Ortam::elle(OBEK));
            QVERIFY(o.satirlarBekle({u"parcalarBasligi"_s, u"parca"_s, u"parca"_s, u"baskaAnlam"_s}));
            QCOMPARE(satirHaritasi(*o.lugat, 3).value(u"maddeId"_s).toString(), u"77"_s);
            QVERIFY(!QDebug::toString(o.lugat->satirlar()).contains(u"Uydurma öbek anlamı"_s));
            QVERIFY(o.lugat->sozcuk().isEmpty());
        }
        QCOMPARE(o.istekSayisi("/v1/ifade"), 1);
    }

    // Parçanın kendi bakışı düşerse (zaman aşımı) aynı cevaptaki maddesi gösterilir ve açılır; kelime yine bir kez geçer.
    void dusen_parcanin_yedegi_ayni_cevaptandir()
    {
        Ortam o;
        o.ifadeKelimeleri = true;
        o.parcaDusuyor = true;
        QVERIFY(o.baslat());
        int n = 0;
        for (const auto& [kip, turler] : {std::pair{5, QStringList{u"parcalarBasligi"_s, u"parca"_s, u"parca"_s, u"baskaAnlam"_s}},
                                          {9, QStringList{u"tdv"_s, u"parcalarBasligi"_s, u"parca"_s, u"parca"_s, u"baskaAnlam"_s}}})
            for (const bool parcaGec : {false, true}) {   // yedek de parça da önce gelebilir
                o.ifadeKipi = kip;
                o.parcaGecikmesi = parcaGec ? 200 : 0;
                o.ifadeGecikmesi = parcaGec ? 0 : 200;
                QVariantMap d = Ortam::elle(OBEK);
                d.insert(u"baglam"_s, OBEK + u" cümle %1"_s.arg(++n));
                o.lugat->ac(o.okuyucu.get(), d);
                const int ilk = int(turler.indexOf(u"parca"_s));
                QTRY_COMPARE_WITH_TIMEOUT(satirHaritasi(*o.lugat, ilk).value(u"etiket"_s).toString(), u"KUBBEALTI · MEVHİBE"_s, 10000);
                QTRY_COMPARE_WITH_TIMEOUT(satirHaritasi(*o.lugat, ilk + 1).value(u"metin"_s).toString(), u"Uydurma"_s, 10000);
                QCOMPARE(o.satirTurleri(), turler);
                QSignalSpy madde(o.lugat.get(), &LugatDenetleyici::maddeAcIstendi);
                o.lugat->parcaAc(1);
                QCOMPARE(madde.size(), 1);
                QCOMPARE(madde.at(0), (QVariantList{u"kubbealti"_s, u"72"_s}));
            }
    }

    // Ayrıntının yazıldığı madde tanımın hemen altında, basınca açılır; öbekte ve alttaki kelimede de.
    void ayrintisi_baska_maddede()
    {
        TdvOzet fetih = tdvOzet(TdvTur::Dogrudan);
        fetih.id = u"fethul-kadir"_s;
        fetih.yonlendirdigi = TdvBaslik{u"el-hidaye"_s, u"el-HİDÂYE"_s};
        const PencereDurumu tek = sonuc(fetih, std::nullopt);
        for (const bool obek : {false, true}) {
            const auto l = pencereSatirlari(tek, {}, false, 0, 0, obek);
            QCOMPARE(turler(l).mid(0, 2), (QList<Tur>{Tur::Tdv, Tur::Ayrinti}));
            QCOMPARE(satirEtiketi(l[1]), u"Ayrıntısı: el-HİDÂYE"_s);
            QCOMPARE(l[1].site + l[1].maddeId, u"tdvel-hidaye"_s);
            QCOMPARE(gorunenTdvMaddeleri(tek, l), (QList<TdvMaddesi>{{u"fethul-kadir"_s, fetih.baslik}}));
        }
        PencereDurumu altta = sonuc(std::nullopt, kubOzet());
        altta.sonuc.kelimeMaddeleri = {KelimeMaddesi{u"söz"_s, fetih, std::nullopt}};
        const auto l = pencereSatirlari(altta, {}, false, 0, 0);
        QCOMPARE(turler(l).mid(1), (QList<Tur>{Tur::KelimeBasligi, Tur::Tdv, Tur::Ayrinti}));
        QCOMPARE(l[2].maddeId, u"fethul-kadir"_s);
        fetih.tur = TdvTur::Ilgili;
        QCOMPARE(turler(pencereSatirlari(sonuc(fetih, std::nullopt), {}, false, 0, 0)), QList<Tur>{Tur::IlgiliTdv});
        QVERIFY(!turler(pencereSatirlari(tek, {}, true, 0, 0)).contains(Tur::Ayrinti));

        Ortam o;
        o.sozlesme = [](const Istek& i) {
            const auto tdv = [](const char* id, const char* hedef) {
                return QByteArray(R"({"id":"ID","baslik":"B","ozet":"t","tur":"dogrudan","emin":true,"yonlendirdigi":{"id":"HEDEF","baslik":"H"}})").replace("ID", id).replace("HEDEF", hedef);
            };
            return i.yol == "/v1/bak" ? Yanit{200, R"({"kelime":"k","ifade":"k l","tdv":)" + tdv("a", "a-hedefi") + R"(,"kelime_maddeleri":[{"soz":"k","tdv":)" + tdv("b", "b-hedefi") + "}]}"}
                                      : Yanit{404, "{}"};
        };
        QVERIFY(o.baslat());
        QSignalSpy madde(o.lugat.get(), &LugatDenetleyici::maddeAcIstendi);
        o.lugat->ac(o.okuyucu.get(), Ortam::elle(u"fetih"_s));
        QVERIFY(o.sonucBekle());
        for (const char* id : {"a-hedefi", "b-hedefi", "baska"})
            o.lugat->digerMaddeAc(u"tdv"_s, QString::fromLatin1(id));
        QCOMPARE(madde.size(), 2);
        QCOMPARE(madde.at(0), (QVariantList{u"tdv"_s, u"a-hedefi"_s}));
        QCOMPARE(madde.at(1), (QVariantList{u"tdv"_s, u"b-hedefi"_s}));
    }

    // Kesin cevap öbeğin geçtiği cümleyle saklanır. Bağlantı yokken başka cümledeki cevap "karşılaştırılamadı" diye gelir.
    void baska_cumlede_yeniden_sorulur()
    {
        Ortam o;
        o.ifadeKipi = 5;
        QVERIFY(o.baslat());
        const auto cumlede = [](const QString& once) {
            QVariantMap d = Ortam::elle(OBEK);
            d[u"baglam"_s] = QString(once + OBEK + u" dedi."_s);
            d[u"baglamOfseti"_s] = int(once.size());
            return d;
        };
        const QStringList BASKA{u"parcalarBasligi"_s, u"parca"_s, u"parca"_s, u"baskaAnlam"_s};
        o.lugat->ac(o.okuyucu.get(), cumlede(u"Bir gün "_s));
        QVERIFY(o.satirlarBekle(BASKA));
        o.ifadeKipi = 2;
        o.lugat->ac(o.okuyucu.get(), cumlede(u"Bir gün "_s));   // önbellekten
        QVERIFY(o.satirlarBekle(BASKA));
        QCOMPARE(o.istekSayisi("/v1/ifade"), 1);
        o.lugat->ac(o.okuyucu.get(), cumlede(u"Ertesi gün "_s));
        QVERIFY(o.sonucBekle());
        QCOMPARE(o.istekSayisi("/v1/ifade"), 2);
        QVERIFY(!satirHaritasi(*o.lugat, 0).contains(u"dipnot"_s));
        o.kapali = true;
        o.lugat->ac(o.okuyucu.get(), cumlede(u"Ertesi gün "_s));
        QVERIFY(o.sonucBekle());
        QVERIFY(!satirHaritasi(*o.lugat, 0).contains(u"dipnot"_s));
        o.lugat->ac(o.okuyucu.get(), cumlede(u"Bir akşam "_s));
        QVERIFY(o.sonucBekle());
        QCOMPARE(satirHaritasi(*o.lugat, 0).value(u"dipnot"_s).toString(), u"Cümledeki anlamıyla karşılaştırılamadı."_s);
    }

    // Aranamayan, ulaşılamayan ve karşılaştırılamayan cevap saklanmaz; "yok" saklanır.
    void kesin_olmayan_cevap_yeniden_sorulur()
    {
        const QString yok = u"Bu söz grubu Kubbealtı'nda ve TDV'de bulunamadı."_s;
        Ortam o;
        QVERIFY(o.baslat());
        int n = 0;
        for (const auto& [kip, metin] : {std::pair{4, yok}, {8, u"Bağış, bahşiş (uydurma)"_s}, {1, yok}}) {   // 8: yalnız parçalar
            o.ifadeKipi = kip;
            o.lugat->ac(o.okuyucu.get(), Ortam::elle(OBEK));
            QTRY_COMPARE_WITH_TIMEOUT(satirHaritasi(*o.lugat, 0).value(u"metin"_s).toString(), metin, 10000);
            QVERIFY(o.satirlarBekle(kip == 8 ? QStringList{u"parca"_s, u"parca"_s} : MADDESIZ));
            QCOMPARE(o.istekSayisi("/v1/ifade"), ++n);
        }
        o.ifadeKipi = 6;
        o.lugat->ac(o.okuyucu.get(), Ortam::elle(OBEK));   // "yok" önbellekten
        QVERIFY(o.satirlarBekle(MADDESIZ));
        QCOMPARE(o.istekSayisi("/v1/ifade"), n);
        for (int i = 0; i < 2; ++i) {
            o.lugat->ac(o.okuyucu.get(), Ortam::elle(u"mevhibe-i sübhâniyye"_s));
            QVERIFY(o.sonucBekle());
            QCOMPARE(satirHaritasi(*o.lugat, 0).value(u"dipnot"_s).toString(), u"Cümledeki anlamıyla karşılaştırılamadı."_s);
            QCOMPARE(o.istekSayisi("/v1/ifade"), ++n);
        }
    }

    void eski_sunucuda_parcalar_gelir()
    {
        Ortam o;
        QVERIFY(o.baslat());
        o.lugat->ac(o.okuyucu.get(), Ortam::elle(OBEK));
        QVERIFY(o.satirlarBekle(MADDESIZ));
        QTest::qWait(150);
        QCOMPARE(o.istekSayisi("/v1/ifade"), 1);
        // Sunucu yenilenince aynı öbek maddesiyle gelir (404 saklanmadı).
        o.ifadeKipi = 2;
        o.lugat->yenidenBak();
        QVERIFY(o.sonucBekle());
        QCOMPARE(o.lugat->sozcuk(), u"|77"_s);
    }

    // Aynı maddeye çıkan parçalar bir kez; hiçbiri bulunamazsa tek ileti; bağlaçlar bakılmaz.
    void ayni_madde_tek_satir_ve_bulunamayan()
    {
        Ortam o;
        o.ifadeKipi = 1;
        QVERIFY(o.baslat());
        const QStringList ortak{u"obekDurumu"_s, u"parcalarBasligi"_s, u"parca"_s};
        o.lugat->ac(o.okuyucu.get(), Ortam::elle(u"kalb ve rûh"_s));   // ikisi de İHLÂS'a çıkar (sahte sunucu)
        QVERIFY(o.satirlarBekle(ortak));
        QCOMPARE(o.istekSayisi("/v1/bak"), 2);
        o.ifadeKipi = 4;   // aranamadi
        o.lugat->ac(o.okuyucu.get(), Ortam::elle(u"rûh ve kalb"_s));
        QVERIFY(o.satirlarBekle(ortak));
        o.ifadeKipi = 0;   // eski sunucu: İHLÂS "sır ve kalb" değil
        o.lugat->ac(o.okuyucu.get(), Ortam::elle(u"sır ve kalb"_s));
        QVERIFY(o.satirlarBekle(ortak));
        QVERIFY(o.sozluk->ozet().sozcukler.isEmpty());
        o.ifadeKipi = 1;
        o.lugat->ac(o.okuyucu.get(), Ortam::elle(u"qxzv qxzv"_s));
        QVERIFY(o.sonucBekle(u"bulunamadi"_s));
        QCOMPARE(o.satirTurleri(), QStringList{u"ileti"_s});
        QCOMPARE(satirHaritasi(*o.lugat, 0).value(u"metin"_s).toString(), u"Bu söz grubu Kubbealtı'nda ve TDV'de bulunamadı."_s);
        o.lugat->ac(o.okuyucu.get(), Ortam::elle(u"bu da"_s));
        QVERIFY(o.sonucBekle(u"bulunamadi"_s));
    }

    void yedi_kelimede_istek_gitmez()
    {
        Ortam o;
        o.ifadeKipi = 1;
        QVERIFY(o.baslat());
        o.lugat->ac(o.okuyucu.get(), Ortam::elle(u"bir iki üç dört beş altı yedi"_s));
        QCOMPARE(o.lugat->durum(), u"uzun"_s);
        QVERIFY(o.lugat->obek());
        QCOMPARE(o.lugat->satirlar().size(), 1);
        QCOMPARE(satirHaritasi(*o.lugat, 0).value(u"metin"_s).toString(), u"Seçim uzun. En çok 6 kelime seçin."_s);
        QTest::qWait(150);
        QCOMPARE(o.sunucu.istekler().size(), 0);
        // Sonraki tek kelime etkilenmez.
        o.lugat->ac(o.okuyucu.get(), Ortam::elle(u"ihlâs"_s));
        QVERIFY(o.sonucBekle());
        QVERIFY(!o.lugat->obek());
    }

    // Telefonla ortak sözleşme (IfadeSozlesmesiTest aynı vakaları koşar): gerçek sunucunun cevabıyla aynı satırlar, aynı kayıt, aynı
    // saklama. Panelin gönderdiği istekler de sunucuya sorulmuş olanlardır.
    void ifade_sozlesmesi_data()
    {
        SOZLESME_GEREK();
        QTest::addColumn<QJsonObject>("vaka");
        for (const QJsonValue& v : ifadeSozlesmesi().value(u"vakalar"_s).toArray())
            QTest::newRow(v[u"ad"].toString().toUtf8().constData()) << v.toObject();
    }
    void ifade_sozlesmesi()
    {
        QFETCH(QJsonObject, vaka);
        const QJsonArray istekler = vaka.value(u"istekler"_s).toArray();
        Ortam o;
        std::atomic<bool> taninmayan{false};
        o.sozlesme = [&](const Istek& i) {
            const QJsonObject govde = QJsonDocument::fromJson(i.govde).object();
            for (const QJsonValue& s : istekler)
                if (s[u"yol"].toString().toUtf8() == i.yol && s[u"govde"].toObject() == govde)
                    return Yanit{s[u"kod"].toInt(), QJsonDocument(s[u"cevap"].toObject()).toJson()};
            qWarning().noquote() << "sözleşmede olmayan istek:" << i.yol << i.govde;
            taninmayan = true;
            return Yanit{503, "{}"};
        };
        QVERIFY(o.baslat());
        const QString sol = vaka[u"secim"][u"sol"].toString(), secim = vaka[u"secim"][u"metin"].toString();
        QVariantMap d = Ortam::elle(secim);
        d.insert(u"baglam"_s, sol + secim + vaka[u"secim"][u"sag"].toString());
        d.insert(u"baglamOfseti"_s, int(sol.size()));
        const auto bak = [&] {
            o.lugat->ac(o.okuyucu.get(), d);
            return QTest::qWaitFor([&] {
                const QVariantList l = o.lugat->satirlar();
                return o.lugat->durum() != u"araniyor"_s
                       && std::none_of(l.cbegin(), l.cend(), [](const QVariant& s) { return s.toMap().value(u"metin"_s) == ARANIYOR; });
            }, 10000);
        };
        QVERIFY(bak());
        QVERIFY(!taninmayan);
        // Kelimelerin kendi manası `pencere`de yazmaz: adları cevaptaki sırayla, parçalar yokken.
        QStringList sozler, basliklar;
        for (const QJsonValue& i : vaka.value(u"istekler"_s).toArray())
            if (i[u"yol"].toString() == u"/v1/ifade"_s)
                for (const QJsonValue& m : i[u"cevap"][u"kelime_maddeleri"].toArray())
                    sozler << m[u"soz"].toString();
        for (const QVariant& s : o.lugat->satirlar())
            if (s.toMap().value(u"tur"_s) == u"kelimeBasligi"_s)
                basliklar << s.toMap().value(u"baslik"_s).toString();
        QCOMPARE(basliklar, o.satirTurleri().contains(u"parca"_s) ? QStringList() : sozler);
        const QJsonArray satirlar = sozlesmeSatirlari(o.lugat->satirlar());
        if (satirlar != vaka.value(u"pencere"_s).toArray())
            QFAIL(("pencere: " + QJsonDocument(satirlar).toJson(QJsonDocument::Compact)).constData());
        QCOMPARE(o.lugat->sozcuk(), vaka.value(u"kayit"_s).toString());
        QCOMPARE(o.istekSayisi("/v1/ifade"), 1);
        QVERIFY(bak());
        QCOMPARE(sozlesmeSatirlari(o.lugat->satirlar()), satirlar);
        QCOMPARE(o.istekSayisi("/v1/ifade"), vaka.value(u"saklanir"_s).toBool() ? 1 : 2);
    }

    // Sunucunun geri çevireceği seçim gönderilmez.
    void ifade_sozlesmesi_hatalari()
    {
        SOZLESME_GEREK();
        for (const QJsonValue& h : ifadeSozlesmesi().value(u"hatalar"_s).toArray()) {
            QCOMPARE(h[u"kod"].toInt(), 400);
            QVERIFY(secimTuru(h[u"govde"][u"ifade"].toString()) != SecimTuru::Obek);
        }
    }

    // Çevrimdışı: önbellekteki öbek ve parça gelir; olmayan parça söyler; hiçbiri yoksa tek "ulaşılamadı".
    void cevrimdisi_obek()
    {
        Ortam o;
        o.ifadeKipi = 1;
        QVERIFY(o.baslat());
        o.lugat->ac(o.okuyucu.get(), Ortam::elle(OBEK));
        QVERIFY(o.satirlarBekle(MADDESIZ));
        o.kapali = true;
        o.lugat->ac(o.okuyucu.get(), Ortam::elle(OBEK));
        QVERIFY(o.satirlarBekle(MADDESIZ));
        // "mevhibe-i" aynı komşuyla önbellekte; ikinci parça yeni.
        o.lugat->ac(o.okuyucu.get(), Ortam::elle(u"mevhibe-i sübhaniler"_s));
        QVERIFY(o.satirlarBekle({u"parca"_s, u"parca"_s}));
        QCOMPARE(satirHaritasi(*o.lugat, 0).value(u"etiket"_s).toString(), u"KUBBEALTI · MEVHİBE"_s);
        QCOMPARE(satirHaritasi(*o.lugat, 1).value(u"etiket"_s).toString(), u"sübhaniler"_s);
        QCOMPARE(satirHaritasi(*o.lugat, 1).value(u"metin"_s).toString(), u"Sunucuya ulaşılamadı"_s);
        QVERIFY(!satirHaritasi(*o.lugat, 1).value(u"acilir"_s).toBool());
        o.lugat->ac(o.okuyucu.get(), Ortam::elle(u"hiç bakılmamış öbek"_s));
        QVERIFY(o.sonucBekle(u"ulasilamadi"_s));
        QCOMPARE(o.satirTurleri(), QStringList{u"ileti"_s});
        QCOMPARE(satirHaritasi(*o.lugat, 0).value(u"metin"_s).toString(), u"Sunucuya ulaşılamadı"_s);
        // Sözlük kapalı tutuluyorsa panelin kendi satırı.
        Ayarlar::ornek()->sozlukKapaliAyarla(true);
        const auto geriAl = qScopeGuard([] { Ayarlar::ornek()->sozlukKapaliAyarla(false); });
        QCOMPARE(o.lugat->durum(), u"kapali"_s);
        QVERIFY(o.lugat->satirlar().isEmpty());
    }

    // Kapanan ya da başka kelimeye geçen panele geç parça ve arama sonucu gelmez.
    void gec_gelen_parca_ve_arama_yok_sayilir()
    {
        Ortam o;
        o.ifadeKipi = 1;
        o.ifadeGecikmesi = 500;
        QVERIFY(o.baslat());
        o.lugat->ac(o.okuyucu.get(), Ortam::elle(OBEK));
        QTRY_COMPARE_WITH_TIMEOUT(o.istekSayisi("/v1/ifade"), 1, 10000);   // arama yolda
        o.lugat->kapat();
        QVERIFY(!o.lugat->obek());
        o.lugat->ac(o.okuyucu.get(), Ortam::elle(u"ihlâs"_s));
        QTest::qWait(800);
        QCOMPARE(o.lugat->durum(), u"sonuc"_s);
        QCOMPARE(satirHaritasi(*o.lugat, 0).value(u"tur"_s).toString(), u"tdv"_s);
        QVERIFY(!o.satirTurleri().contains(u"obekDurumu"_s) && !o.satirTurleri().contains(u"parca"_s));
        // Parça yoldayken kapanış.
        o.parcaGecikmesi = 400;
        o.lugat->ac(o.okuyucu.get(), Ortam::elle(u"kalb sübhaniye"_s));
        QTRY_VERIFY(o.satirTurleri().contains(u"parca"_s));
        o.lugat->kapat();
        QTest::qWait(600);
        QVERIFY(!o.lugat->acik() && o.lugat->satirlar().isEmpty() && o.lugat->durum().isEmpty());
    }

    // Eski sürümden kalan öbek notu taslağı: maddesi yoksa yazılmaz, "sözlükte yok" diye geri verilir; öbek kaydolmaz.
    void obek_taslagi_yanlis_maddeye_yazilmaz()
    {
        Ortam o;
        o.ifadeKipi = 1;
        QVERIFY(o.baslat());
        QSignalSpy bitti(o.lugat.get(), &LugatDenetleyici::aramaTaslagiBitti);
        o.lugat->taslakIcinBak(Ortam::elle(OBEK), u"eski not"_s);
        QTRY_COMPARE_WITH_TIMEOUT(bitti.size(), 1, 10000);
        QCOMPARE(bitti.at(0), (QVariantList{OBEK, QString(), u"eski not"_s, false, true}));
        QCOMPARE(o.istekSayisi("/v1/bak"), 0);
        QVERIFY(o.sozluk->ozet().sozcukler.isEmpty());
        QVERIFY(!o.lugat->acik());
        o.ifadeKipi = 2;
        o.lugat->taslakIcinBak(Ortam::elle(u"mevhibe-i sübhâniyye"_s), u"yeni not"_s);
        QTRY_COMPARE_WITH_TIMEOUT(bitti.size(), 2, 10000);
        QCOMPARE(bitti.at(1).at(3).toBool(), true);
        QCOMPARE(o.sozluk->ozet().notlar.value(u"|77"_s).size(), 1);
    }

    // Yayımlanmış uygulamanın yolu: /v1/ifade'yi tanımayan sunucuda bütün öbek /v1/bak'ta aranır; madde kaydedilir, not yazılır.
    // Öbür sözlüğün ilk kelimeye bulduğu madde (LİSAN) atılır;
    // o sözlükte öbek aranmadığından "yok" denmez. Aranırken yazılan not da öbeğinkine gider.
    // Sonra bağlantı yokken önbellekteki cevap ve notu gelir, istek gitmez.
    void eski_sunucuda_butun_obegin_maddesi()
    {
        Ortam o;
        QVERIFY(o.baslat());
        QVariantMap d = o.dokunus(0);
        d[u"kelime"_s] = u"lisan-ı hal"_s;
        o.lugat->ac(o.okuyucu.get(), d);
        o.lugat->notDuzenlemeBasladi();
        QVERIFY(o.sonucBekle());
        QVERIFY(!o.lugat->obek());
        QCOMPARE(o.satirTurleri(), QStringList{u"kubbealti"_s});
        QCOMPARE(o.istekSayisi("/v1/ifade"), 1);
        QCOMPARE(o.istekSayisi("/v1/bak"), 3);   // öbek ve iki parçası
        const QString sozcuk = u"|5"_s;
        QCOMPARE(o.lugat->sozcuk(), sozcuk);
        o.lugat->notYaz(u"notum"_s);
        QVERIFY(o.yerlesti());
        QCOMPARE(o.sozluk->ozet().bakislar.value(sozcuk).size(), 1);
        QCOMPARE(o.lugat->notMetni(), u"notum"_s);
        o.lugat->kapat();
        o.kapali = true;
        o.lugat->ac(o.okuyucu.get(), d);
        QVERIFY(o.sonucBekle());
        QCOMPARE(o.satirTurleri(), QStringList{u"kubbealti"_s});
        QCOMPARE(o.lugat->sozcuk(), sozcuk);
        QCOMPARE(o.lugat->notMetni(), u"notum"_s);
        QCOMPARE(o.istekSayisi("/v1/bak"), 3);   // yalnız önbellek
        // Bekleyen taslak (aranırken yazılıp kalan not) da öbeğin sözcüğüne yazılır.
        o.kapali = false;
        QSignalSpy bitti(o.lugat.get(), &LugatDenetleyici::aramaTaslagiBitti);
        o.lugat->taslakIcinBak(d, u"bekleyen"_s);
        QTRY_COMPARE_WITH_TIMEOUT(bitti.size(), 1, 10000);
        QCOMPARE(bitti.at(0), (QVariantList{u"lisan-ı hal"_s, sozcuk, u"bekleyen"_s, true, false}));
        QVERIFY(o.yerlesti());
        QCOMPARE(o.sozluk->ozet().notlar.value(sozcuk).size(), 2);
    }

    // Yayımlanmış sürüm öbeği iki maddeyle birden kaydetmişti (LİSAN | LİSÂN-I HÂL): ona yazılmış not öbeğin panelinde kalır.
    void eski_iki_maddeli_kaydin_notu_erisilir()
    {
        Ortam o;
        QVERIFY(o.baslat());
        BakSonucu eski;
        eski.tdv = tdvOzet(TdvTur::Dogrudan);
        eski.tdv->id = u"lisan"_s;
        eski.kubbealti = kubOzet();
        eski.kubbealti->id = u"5"_s;
        BakisYeri yer;
        yer.kitapId = SOZLER;
        yer.cevreMetin = u"lisan-ı hal"_s;
        o.sozluk->bakisKaydet(eski, u"lisan-ı hal"_s, yer);
        o.sozluk->notKaydet(u"lisan|5"_s, QString(), u"eski not"_s);
        QVERIFY(o.yerlesti());
        o.lugat->ac(o.okuyucu.get(), Ortam::elle(u"lisan-ı hal"_s));
        QVERIFY(o.sonucBekle());
        QCOMPARE(o.satirTurleri(), QStringList{u"kubbealti"_s});
        QCOMPARE(o.lugat->notMetni(), u"eski not"_s);
        QCOMPARE(o.lugat->sozcuk(), u"lisan|5"_s);
    }

    // Eski uç yalnız bir kelimenin maddesini verirse öbeğin sayılmaz: iz bırakmaz, parçalara geçilir, taslak geri verilir.
    void eski_ucun_baska_basligi_obegin_sayilmaz()
    {
        Ortam o;
        QVERIFY(o.baslat());
        const quint64 yazim = o.sozluk->yazimSayaci();
        QSignalSpy bitti(o.lugat.get(), &LugatDenetleyici::aramaTaslagiBitti);
        o.lugat->ac(o.okuyucu.get(), Ortam::elle(u"gül-i tefekkür"_s));
        o.lugat->notYaz(u"yazım"_s);
        QVERIFY(o.satirlarBekle(MADDESIZ));
        QCOMPARE(o.lugat->durum(), u"parcalar"_s);
        QCOMPARE(bitti.size(), 1);
        QCOMPARE(bitti.at(0), (QVariantList{u"gül-i tefekkür"_s, QString(), u"yazım"_s, false, false}));
        o.kapali = true;   // yanlış cevap önbellekte: yine öbeğin sayılmaz
        o.lugat->ac(o.okuyucu.get(), Ortam::elle(u"gül-i tefekkür"_s));
        QVERIFY(o.satirlarBekle({u"parca"_s, u"parca"_s}));
        QCOMPARE(o.sozluk->yazimSayaci(), yazim);
        QVERIFY(o.sozluk->ozet().sozcukler.isEmpty());
    }

    // Eski sürüm öbeği başka maddeye kaydetmiş ve kullanıcı ona not yazmışsa not öbeğin panelinde erişilir ve düzenlenir: yeni
    // sunucuda, eskisinde, bağlantı yokken ve öbek artık başka maddeye çıkıyorken.
    void obegin_eski_notu_her_durumda_erisilir()
    {
        Ortam o;
        QVERIFY(o.baslat());
        BakSonucu eski;
        eski.kubbealti = KubbealtiOzet{};
        eski.kubbealti->id = u"9"_s;
        eski.kubbealti->baslik = u"MEVHİBE"_s;
        BakisYeri yer;
        yer.kitapId = SOZLER;
        yer.cevreMetin = OBEK;
        o.sozluk->bakisKaydet(eski, OBEK, yer);
        o.sozluk->bakisKaydet(eski, u"mevhibe-i sübhân"_s, yer);
        o.sozluk->notKaydet(u"|9"_s, QString(), u"eski not"_s);
        QVERIFY(o.yerlesti());
        for (const int kip : {1, 0, -1}) {
            o.ifadeKipi = std::max(kip, 0);
            o.kapali = kip < 0;
            o.lugat->ac(o.okuyucu.get(), Ortam::elle(OBEK));
            QTRY_COMPARE_WITH_TIMEOUT(o.lugat->durum(), u"parcalar"_s, 10000);
            QCOMPARE(o.lugat->sozcuk(), u"|9"_s);
            QCOMPARE(o.lugat->notMetni(), u"eski not"_s);
        }
        o.lugat->notDuzenlemeBasladi();
        o.lugat->notYaz(u"eski not, yeni hâli"_s);
        QVERIFY(o.yerlesti());
        QCOMPARE(o.sozluk->ozet().notlar.value(u"|9"_s).size(), 1);
        QCOMPARE(o.lugat->notMetni(), u"eski not, yeni hâli"_s);
        // Öbeğin kendi maddesi (|77) var ama notu yok: eski not gösterilir; silinince |77'nin boş notu.
        o.kapali = false;
        o.ifadeKipi = 2;
        o.lugat->ac(o.okuyucu.get(), Ortam::elle(u"“mevhibe i sübhân”"_s));   // OBEK'in "yok" cevabı önbellekte
        QVERIFY(o.sonucBekle());
        QCOMPARE(o.lugat->notMetni(), u"eski not, yeni hâli"_s);
        o.lugat->notYaz(QString());
        QVERIFY(o.yerlesti());
        QCOMPARE(o.lugat->notMetni(), QString());
        QCOMPARE(o.lugat->sozcuk(), u"|77"_s);
        // Notu olmayan öbekte sözcük yok.
        o.ifadeKipi = 1;
        o.lugat->ac(o.okuyucu.get(), Ortam::elle(u"mevhibe-i tefekkür"_s));
        QVERIFY(o.satirlarBekle(MADDESIZ));
        QVERIFY(o.lugat->sozcuk().isEmpty() && o.lugat->notMetni().isEmpty());
    }

    void bulunamadi()
    {
        Ortam o;
        QVERIFY(o.baslat());
        o.lugat->ac(o.okuyucu.get(), Ortam::elle(u"qxzv"_s));
        QVERIFY(o.sonucBekle(u"bulunamadi"_s));
        QCOMPARE(satirHaritasi(*o.lugat, 0).value(u"metin"_s).toString(), u"Bulunamadı"_s);
        QCOMPARE(o.lugat->kok(), QString());
        QVERIFY(o.sozluk->ozet().sozcukler.isEmpty());
    }

    void kok_kelimeden_farkliysa()
    {
        Ortam o;
        QVERIFY(o.baslat());
        o.lugat->ac(o.okuyucu.get(), Ortam::elle(u"tefekkürün"_s));
        QCOMPARE(o.lugat->kok(), QString());   // aranırken kök yok
        QVERIFY(o.sonucBekle());
        QCOMPARE(o.lugat->kok(), u"tefekkür"_s);
        o.lugat->ac(o.okuyucu.get(), Ortam::elle(u"İhlâs"_s));
        QCOMPARE(o.lugat->kok(), QString());
        QVERIFY(o.sonucBekle());
        QCOMPARE(o.lugat->kok(), QString());
        o.lugat->ac(o.okuyucu.get(), Ortam::elle(u"İHLÂS"_s));
        QVERIFY(o.sonucBekle());
        QCOMPARE(o.lugat->kok(), QString());
    }

    void herkul_anlami_yalniz_risalede()
    {
        {
            Ortam o;
            QVERIFY(o.baslat(SOZLER));
            QCOMPARE(o.okuyucu->koleksiyon(), u"risale"_s);
            o.lugat->ac(o.okuyucu.get(), Ortam::elle(u"ihlâs"_s, u"samimiyet"_s));
            QCOMPARE(o.lugat->satirlar().size(), 2);   // aranırken de Herkul anlamı üstte
            QCOMPARE(satirHaritasi(*o.lugat, 0).value(u"tur"_s).toString(), u"herkul"_s);
            QCOMPARE(satirHaritasi(*o.lugat, 0).value(u"etiket"_s).toString(), u"Herkul / Risale anlamı"_s);
            QVERIFY(o.sonucBekle());
            QCOMPARE(satirHaritasi(*o.lugat, 1).value(u"tur"_s).toString(), u"herkul"_s);
            QCOMPARE(satirHaritasi(*o.lugat, 1).value(u"metin"_s).toString(), u"samimiyet"_s);
        }
        {
            Ortam o;
            QVERIFY(o.baslat(PIRLANTA));
            QCOMPARE(o.okuyucu->koleksiyon(), u"pirlanta"_s);
            o.lugat->ac(o.okuyucu.get(), Ortam::elle(u"ihlâs"_s, u"samimiyet"_s));
            QCOMPARE(o.lugat->satirlar().size(), 1);
            QVERIFY(o.sonucBekle());
            for (const QVariant& s : o.lugat->satirlar())
                QVERIFY(s.toMap().value(u"tur"_s).toString() != u"herkul"_s);
        }
    }

    void bakis_yer_ile_kaydedilir()
    {
        Ortam o;
        QVERIFY(o.baslat());
        const QVariantMap d = o.dokunus(2);
        QVERIFY(!d.isEmpty());
        o.lugat->ac(o.okuyucu.get(), d);
        QVERIFY(o.sonucBekle());
        QCOMPARE(o.sozluk->ozet().bakislar.value(IHLAS).size(), 1);   // iyimser: hemen
        QVERIFY(o.yerlesti());
        const Bakis b = o.sozluk->ozet().bakislar.value(IHLAS).first();
        QCOMPARE(b.kitapId, SOZLER);
        QCOMPARE(b.bolum, d.value(u"bolum"_s).toInt());
        QCOMPARE(b.konum, d.value(u"bas"_s).toInt());
        QVERIFY(b.locatorJson);
        QCOMPARE(QJsonDocument::fromJson(b.locatorJson->toUtf8()).object().value(u"version"_s).toInt(), 2);
        QCOMPARE(*b.locatorJson, d.value(u"konumJson"_s).toString());
        QCOMPARE(b.cevreMetin, d.value(u"baglam"_s).toString());
        QCOMPARE(b.katliYazilis, katliAnahtar(d.value(u"kelime"_s).toString()));
        // Sözcüğün sonBakis'i ilerledi, sayılar değişmedi (panel saymaz).
        QCOMPARE(o.sozluk->acilisSayisi(u"tdv"_s, u"ihlas"_s), 0);
    }

    void sayilar_ozetten_yenilenir()
    {
        Ortam o;
        QVERIFY(o.baslat());
        o.lugat->ac(o.okuyucu.get(), Ortam::elle(u"ihlâs"_s));
        QVERIFY(o.sonucBekle());
        QCOMPARE(satirHaritasi(*o.lugat, 0).value(u"sayi"_s).toInt(), 0);
        for (int i = 0; i < 3; ++i)
            o.sozluk->maddeAcildi(u"tdv"_s, u"ihlas"_s);
        o.sozluk->maddeAcildi(u"kubbealti"_s, u"694355"_s);
        QCOMPARE(satirHaritasi(*o.lugat, 0).value(u"sayi"_s).toInt(), 3);
        QCOMPARE(satirHaritasi(*o.lugat, 1).value(u"sayi"_s).toInt(), 1);
        QVERIFY(o.yerlesti());
        QCOMPARE(satirHaritasi(*o.lugat, 0).value(u"sayi"_s).toInt(), 3);   // anlık görüntü iki kez saymaz
    }

    // Tasarım 2026-12-24 R1–R4, R8: panelin "Rengi kaldır" / "Renklendir" durumu.
    void renk_durumu_ve_degistirme()
    {
        Ortam o;
        QVERIFY(o.baslat());
        QCOMPARE(o.lugat->renkDurumu(), QString());
        o.lugat->ac(o.okuyucu.get(), Ortam::elle(u"ihlâs"_s));
        QVERIFY(o.sonucBekle());
        QCOMPARE(o.lugat->renkDurumu(), QString());   // maddesi açılmamış: boyalı değil
        o.lugat->rengiDegistir();                     // yapacak bir şey yok
        QVERIFY(o.sozluk->ozet().renkler.isEmpty());

        QSignalSpy degisti(o.lugat.get(), &LugatDenetleyici::degisti);
        o.sozluk->maddeAcildi(u"tdv"_s, u"ihlas"_s);
        QCOMPARE(o.lugat->renkDurumu(), u"boyali"_s);
        QVERIFY(degisti.count() >= 1);
        QVERIFY(o.yerlesti());
        const QVariantList satirlar = o.lugat->satirlar();
        const QString sozcuk = o.lugat->sozcuk();

        o.lugat->rengiDegistir();
        QCOMPARE(o.lugat->renkDurumu(), u"kaldirilmis"_s);
        QCOMPARE(o.lugat->satirlar(), satirlar);   // sayı, sonuç ve kayıt yerinde
        QCOMPARE(o.lugat->sozcuk(), sozcuk);
        QVERIFY(o.yerlesti());
        QVERIFY(!o.veri->boyamaKumesi().contains(u"ihlas"_s));

        // Aynı kelimeye sunucusuz yeniden bakış: durum yine doğru, geri getirmek ağ istemez.
        o.kapali = true;
        o.lugat->ac(o.okuyucu.get(), QVariantMap{{u"kelime"_s, u"İhlâs"_s}, {u"bolum"_s, 0}, {u"bas"_s, 0},
                                                 {u"son"_s, 5}, {u"baglam"_s, u"başka İhlâs bağlam"_s},
                                                 {u"baglamOfseti"_s, 6}});
        QCOMPARE(o.lugat->renkDurumu(), u"kaldirilmis"_s);   // aranırken de
        QVERIFY(o.sonucBekle(u"ulasilamadi"_s));
        QCOMPARE(o.lugat->renkDurumu(), u"kaldirilmis"_s);
        const int istek = o.bakSayisi;
        o.lugat->rengiDegistir();
        QCOMPARE(o.lugat->renkDurumu(), u"boyali"_s);
        QVERIFY(o.yerlesti());
        QVERIFY(o.veri->boyamaKumesi().contains(u"ihlas"_s));
        QCOMPARE(int(o.bakSayisi), istek);

        // "Bakılan kelimelerin altını çiz" kapalıysa boya yoktur: satır da yok.
        const auto ac = qScopeGuard([] { Ayarlar::ornek()->boyamaAyarla(true); });
        Ayarlar::ornek()->boyamaAyarla(false);
        QCOMPARE(o.lugat->renkDurumu(), QString());
        Ayarlar::ornek()->boyamaAyarla(true);
        QCOMPARE(o.lugat->renkDurumu(), u"boyali"_s);
        o.lugat->kapat();
        QCOMPARE(o.lugat->renkDurumu(), QString());
    }

    // Kaldırılan renk yazılışındır: başka cümlede başka maddeye (yeni, önceden bakılmış ya da bilinen) varınca, o açılınca da dönmez.
    void kaldirilan_renk_baska_maddeyle_donmez()
    {
        Ortam o;
        QVERIFY(o.baslat());
        BakSonucu r;
        r.kubbealti = KubbealtiOzet{};
        const auto baska = [&](const QString& id, const QString& baslik, const QString& kelime) {
            r.kubbealti->id = id;
            r.kubbealti->baslik = baslik;
            o.sozluk->bakisKaydet(r, kelime, BakisYeri{});
            o.sozluk->maddeAcildi(u"kubbealti"_s, id);
        };
        baska(u"bilinen"_s, u"HALİS"_s, u"halis"_s);
        o.lugat->ac(o.okuyucu.get(), Ortam::elle(u"ihlâs"_s));
        QVERIFY(o.sonucBekle());
        o.sozluk->maddeAcildi(u"tdv"_s, u"ihlas"_s);
        o.lugat->rengiDegistir();
        QCOMPARE(o.lugat->renkDurumu(), u"kaldirilmis"_s);
        baska(u"yeni"_s, u"İHLÂS"_s, u"ihlâs"_s);
        baska(u"bilinen"_s, u"HALİS"_s, u"ihlâs"_s);
        QVERIFY(o.yerlesti());
        QCOMPARE(o.lugat->renkDurumu(), u"kaldirilmis"_s);
        QCOMPARE(o.veri->boyamaKumesi(), QSet<QString>{u"halis"_s});
        o.lugat->rengiDegistir();
        QCOMPARE(o.lugat->renkDurumu(), u"boyali"_s);
        QVERIFY(o.yerlesti());
        QVERIFY(o.veri->boyamaKumesi().contains(u"ihlas"_s));
    }

    void kaydetmeyen_kipte_renk_degismez()
    {
        Ortam o;
        QVERIFY(o.baslat());
        const auto ac = qScopeGuard([&] { o.veri->kaydetmeAyarla(true); });
        o.lugat->ac(o.okuyucu.get(), Ortam::elle(u"ihlâs"_s));
        QVERIFY(o.sonucBekle());
        o.sozluk->maddeAcildi(u"tdv"_s, u"ihlas"_s);
        QVERIFY(o.yerlesti());
        o.veri->kaydetmeAyarla(false);
        const quint64 sayac = o.sozluk->yazimSayaci();
        o.lugat->rengiDegistir();
        QCOMPARE(o.lugat->renkDurumu(), u"boyali"_s);
        QCOMPARE(o.sozluk->yazimSayaci(), sayac);
    }

    void madde_ac_sinyali()
    {
        Ortam o;
        QVERIFY(o.baslat());
        QSignalSpy istendi(o.lugat.get(), &LugatDenetleyici::maddeAcIstendi);
        o.lugat->ac(o.okuyucu.get(), Ortam::elle(u"ihlâs"_s));
        o.lugat->maddeAc(u"tdv"_s);   // aranırken madde yok
        QCOMPARE(istendi.size(), 0);
        QVERIFY(o.sonucBekle());
        o.lugat->maddeAc(u"tdv"_s);
        o.lugat->maddeAc(u"kubbealti"_s);
        o.lugat->maddeAc(u"ilgiliTdv"_s);   // doğrudan TDV: ilgili yok
        QCOMPARE(istendi.size(), 2);
        QCOMPARE(istendi.at(0), (QVariantList{u"tdv"_s, u"ihlas"_s}));
        QCOMPARE(istendi.at(1), (QVariantList{u"kubbealti"_s, u"694355"_s}));
        o.lugat->ac(o.okuyucu.get(), Ortam::elle(u"zaman"_s));
        QVERIFY(o.sonucBekle());
        o.lugat->maddeAc(u"tdv"_s);   // ilgili TDV: doğrudan satır yok
        o.lugat->maddeAc(u"ilgiliTdv"_s);
        QCOMPARE(istendi.size(), 3);
        QCOMPARE(istendi.at(2), (QVariantList{u"tdv"_s, u"zaman"_s}));
        QCOMPARE(o.lugat->satirlar().last().toMap().value(u"etiket"_s).toString(), u"İlgili TDV maddesi: ZAMAN"_s);
        // Sayı panelde artmaz (büyük pencere sayar).
        QCOMPARE(o.sozluk->acilisSayisi(u"tdv"_s, u"ihlas"_s), 0);
    }

    // Tamlamanın içindeki kelime: başlık tamlamanın adı, kelimenin kimliği (not, renk) basılan; kayıt bütünün, basılan açılır.
    void tamlama_ve_kelimenin_kendi_maddesi()
    {
        Ortam o;
        QVERIFY(o.baslat());
        const QStringList turler{u"kubbealti"_s, u"kelimeBasligi"_s, u"tdv"_s, u"kubbealti"_s};
        const QString anahtar = sozcukAnahtari({}, u"91"_s);
        QSignalSpy istendi(o.lugat.get(), &LugatDenetleyici::maddeAcIstendi);
        o.lugat->ac(o.okuyucu.get(), Ortam::elle(u"ihlâsın"_s));
        QCOMPARE(o.lugat->baslik(), u"ihlâsın"_s);   // aranırken basılan kelime
        for (const bool onbellekten : {false, true}) {
            QVERIFY(o.sonucBekle());
            QCOMPARE(o.satirTurleri(), turler);
            QCOMPARE(o.lugat->baslik(), u"sûre-i ihlâsın"_s);
            QCOMPARE(o.lugat->kelime(), u"ihlâsın"_s);
            QVERIFY(o.lugat->kok().isEmpty());   // bütünün adı başlıktadır, kökü yazılmaz
            QVERIFY(o.yerlesti());
            QCOMPARE(o.sozluk->ozet().sozcukler.keys(), QStringList{anahtar});
            QCOMPARE(o.lugat->sozcuk(), anahtar);
            QCOMPARE(o.istekSayisi("/v1/bak"), 1);
            if (!onbellekten)
                o.lugat->yenidenBak();
        }
        const QVariantMap kelimenin = satirHaritasi(*o.lugat, 3);
        o.lugat->maddeAc(u"kubbealti"_s);
        o.lugat->digerMaddeAc(kelimenin.value(u"site"_s).toString(), kelimenin.value(u"maddeId"_s).toString());
        o.lugat->digerMaddeAc(u"tdv"_s, u"ihlas"_s);
        o.lugat->digerMaddeAc(u"tdv"_s, u"694355"_s);   // gösterilmeyen madde açılmaz
        QCOMPARE(istendi.size(), 3);
        QCOMPARE(istendi.at(0), (QVariantList{u"kubbealti"_s, u"91"_s}));
        QCOMPARE(istendi.at(1), (QVariantList{u"kubbealti"_s, u"694355"_s}));
        QCOMPARE(istendi.at(2), (QVariantList{u"tdv"_s, u"ihlas"_s}));
        // Kelimenin maddesinin sayısı da görünür.
        o.sozluk->maddeAcildi(u"tdv"_s, u"ihlas"_s);
        QTRY_COMPARE(satirHaritasi(*o.lugat, 2).value(u"sayi"_s).toInt(), 1);
        // Bütünün maddesi yoksa üstteki basılan kelimedir: başlık ve kök onun.
        o.lugat->ac(o.okuyucu.get(), Ortam::elle(u"zebercedin"_s));
        QVERIFY(o.sonucBekle());
        QCOMPARE(o.satirTurleri(), turler);
        QCOMPARE(o.lugat->baslik(), u"zebercedin"_s);
        QCOMPARE(o.lugat->kok(), u"ihlâs sûresi"_s);
        // Kendisinin maddesi yoksa öbür kelime yine görünür; Kelimeler'e bir şey yazılmaz.
        QVERIFY(o.yerlesti());
        const auto kayitlar = o.sozluk->ozet().sozcukler.keys();
        o.lugat->ac(o.okuyucu.get(), Ortam::elle(u"nâyâbın"_s));
        QVERIFY(o.sonucBekle(u"bulunamadi"_s));   // not ona yazılamaz
        QCOMPARE(o.satirTurleri(), (QStringList{u"ileti"_s, u"kelimeBasligi"_s, u"tdv"_s, u"kubbealti"_s}));
        QCOMPARE(o.lugat->baslik(), u"nâyâbın"_s);
        QVERIFY(o.yerlesti());
        QVERIFY(o.lugat->sozcuk().isEmpty() && o.lugat->kok().isEmpty());
        QCOMPARE(o.sozluk->ozet().sozcukler.keys(), kayitlar);
        o.lugat->kapat();
        QVERIFY(o.lugat->baslik().isEmpty());
    }

    // Üstteki yalnız madde içi deyimse ("baş kaldırmıştı" → BAŞ) Kelimelerim'e, not alanına ve "Geçtiği yerler"e basılan kelimenin
    // kendi maddesi bağlanır; bütünün kendi maddesi varsa, basılanınki yoksa ya da öbek seçildiyse üstteki.
    // Bütünün kendi TDV maddesi varsa yalnız o yazılır.
    void madde_ici_deyimde_basilan_kelimenin_maddesi_yazilir()
    {
        Ortam o;
        const auto deyim = [](const QByteArray& kelime, const QByteArray& tdv, const QByteArray& bicim, const QByteArray& soz) {
            return Yanit{200, QByteArray(R"({"kelime":"KELIME","ifade":"baş kaldırmıştı","durum":"madde","tdv":TDV,"kubbealti":{"id":"bas","baslik":"BAŞ","giris":"g","emin":true,"uyum":"uygun","bicim":BICIM},"kelime_maddeleri":[{"soz":"SOZ","tdv":null,"kubbealti":{"id":"kaldirmak","baslik":"KALDIRMAK","giris":"g","emin":true}}]})")
                                  .replace("KELIME", kelime).replace("TDV", tdv).replace("BICIM", bicim).replace("SOZ", soz)};
        };
        const QByteArray BICIM = R"({"baslik":"Baş kaldırmak","metin":"Ayaklanmak"})", TDV = R"({"id":"t","baslik":"T","ozet":"o","emin":true,"tur":"TUR"})";
        o.sozlesme = [=](const Istek& i) {
            const QByteArray k = QJsonDocument::fromJson(i.govde).object().value(u"kelime"_s).toString().toUtf8();
            const QByteArray dogrudan = QByteArray(TDV).replace("TUR", "dogrudan");
            if (i.yol == "/v1/ifade")
                return i.govde.contains("tdvli") ? deyim("tdvli söz", dogrudan, BICIM, "tdvli") : deyim("baş kaldırmıştı", "null", BICIM, "kaldırmıştı");
            if (i.yol != "/v1/bak")
                return Yanit{404, "{}"};
            if (k == "tdvli")
                return deyim(k, dogrudan, BICIM, k);
            if (k == "bicimli")   // biçim tek kelime: maddenin kendisidir (Sübhâniyye)
                return deyim(k, dogrudan, R"({"baslik":"Başlı","metin":"Başı olan"})", "baş");
            if (k == "ilgili")
                return deyim(k, QByteArray(TDV).replace("TUR", "ilgili"), BICIM, k);
            if (k == "maddeli")
                return deyim(k, "null", "null", k);
            if (k == "maddesiz")
                return deyim(k, "null", BICIM, "baş");
            return deyim(k, "null", BICIM, k);
        };
        QVERIFY(o.baslat());
        const QString kaldirmak = sozcukAnahtari({}, u"kaldirmak"_s), bas = sozcukAnahtari({}, u"bas"_s);
        for (const bool aranirken : {true, false}) {   // aranırken yazılan taslak da, sonradan yazılan not da
            o.lugat->ac(o.okuyucu.get(), Ortam::elle(u"kaldırmıştı"_s));
            if (aranirken)
                o.lugat->notYaz(u"taslak"_s);
            QVERIFY(o.sonucBekle());
            QCOMPARE(satirHaritasi(*o.lugat, 0).value(u"baslik"_s).toString(), u"BAŞ"_s);   // üstte yine deyim
            QCOMPARE(o.lugat->sozcuk(), kaldirmak);
            QTRY_COMPARE(o.lugat->notMetni(), aranirken ? u"taslak"_s : u"notum"_s);
            if (aranirken)
                o.lugat->notYaz(u"notum"_s);
            QVERIFY(o.yerlesti());
            QCOMPARE(o.sozluk->ozet().sozcukler.keys(), QStringList{kaldirmak});
            QCOMPARE(o.sozluk->ozet().notlar.keys(), QStringList{kaldirmak});
            QTRY_COMPARE(o.lugat->yerler().size(), aranirken ? 1 : 2);
        }
        QCOMPARE(o.sozluk->ozet().sozcukler.value(kaldirmak).gorunen, u"KALDIRMAK"_s);
        for (const auto& [kelime, beklenen] : {std::pair{u"tdvli"_s, sozcukAnahtari(u"t"_s, {})}, {u"tdvli söz"_s, sozcukAnahtari(u"t"_s, {})},
                                               {u"bicimli"_s, sozcukAnahtari(u"t"_s, u"bas"_s)}, {u"ilgili"_s, kaldirmak}, {u"maddeli"_s, bas},
                                               {u"maddesiz"_s, bas}, {u"baş kaldırmıştı"_s, bas}}) {
            o.lugat->ac(o.okuyucu.get(), Ortam::elle(kelime));
            QVERIFY(o.sonucBekle());
            QVERIFY2(o.lugat->sozcuk() == beklenen, qPrintable(kelime + u" → "_s + o.lugat->sozcuk()));
            QStringList basliklar;
            for (const QVariant& s : o.lugat->satirlar())
                basliklar << s.toMap().value(u"baslik"_s).toString();
            QVERIFY(basliklar.contains(u"BAŞ"_s));   // pencere deyimi yine gösterir
        }
        QVERIFY(o.yerlesti());
        QCOMPARE(o.sozluk->ozet().sozcukler.value(sozcukAnahtari(u"t"_s, {})).gorunen, u"T"_s);
        QCOMPARE(o.sozluk->ozet().bakislar.value(sozcukAnahtari(u"t"_s, {})).size(), 2);
    }

    // Sözcüğün kimliği değişince (sunucu artık yönlendiren başlığın kendi kimliğini verir: hilim → hilm; bütünün TDV'si varken
    // Kubbealtı yazılmaz: t|bas → t|) eski kimlikle bu yazılışa yazılmış not yitmiş görünmez: gösterilir, düzenlenince yerinde yazılır.
    void kimligi_degisen_sozcugun_eski_notu()
    {
        for (const auto& [kelime, eskiTdv, eskiKub, yeni] : {std::tuple{u"hilm"_s, u"hilim"_s, u"692949"_s, sozcukAnahtari(u"hilm"_s, u"692949"_s)},
                                                             {u"Ravza-i"_s, u"t"_s, u"bas"_s, sozcukAnahtari(u"t"_s, {})},
                                                             {u"ravza-i mutahhara"_s, u"t"_s, u"bas"_s, sozcukAnahtari(u"t"_s, {})}}) {
            Ortam o;
            o.sozlesme = [](const Istek& i) {
                if (i.yol == "/v1/bak" && i.govde.contains("hilm"))
                    return Yanit{200, R"({"kelime":"hilm","tdv":{"id":"hilm","baslik":"HİLM","ozet":"o","emin":true,"tur":"dogrudan","yonlendirdigi":{"id":"hilim","baslik":"HİLİM"}},"kubbealti":{"id":"692949","baslik":"HİLİM – HİLM","giris":"g","emin":true}})"};
                return Yanit{200, QByteArray(R"({"kelime":"KELIME","ifade":"Ravza-i mutahhara","durum":"madde","tdv":{"id":"t","baslik":"RAVZA-i MUTAHHARA","ozet":"o","emin":true,"tur":"dogrudan","uyum":"uygun"},"kubbealti":{"id":"bas","baslik":"RAVZA","giris":"g","emin":true,"uyum":"uygun","bicim":{"baslik":"Ravza-i mutahhara","metin":"m"}}})")
                                      .replace("KELIME", i.yol == "/v1/bak" ? "Ravza-i" : "ravza-i mutahhara")};
            };
            QVERIFY(o.baslat());
            const QString eski = sozcukAnahtari(eskiTdv, eskiKub);
            BakSonucu b;
            b.tdv = TdvOzet{};
            b.tdv->id = eskiTdv;
            b.kubbealti = KubbealtiOzet{};
            b.kubbealti->id = eskiKub;
            BakisYeri yer;
            yer.kitapId = SOZLER;
            yer.cevreMetin = kelime;
            o.sozluk->bakisKaydet(b, kelime, yer);
            QVERIFY(o.yerlesti());
            o.lugat->ac(o.okuyucu.get(), Ortam::elle(kelime));   // not yokken yeni kimlik
            QVERIFY(o.sonucBekle());
            QCOMPARE(o.lugat->sozcuk(), yeni);
            o.sozluk->notKaydet(eski, QString(), u"eski not"_s);
            QVERIFY(o.yerlesti());
            QCOMPARE(o.lugat->notMetni(), u"eski not"_s);   // açık panelde de
            o.lugat->ac(o.okuyucu.get(), Ortam::elle(kelime));
            QVERIFY(o.sonucBekle());
            QCOMPARE(o.lugat->sozcuk(), eski);
            QCOMPARE(o.lugat->notMetni(), u"eski not"_s);
            o.lugat->notDuzenlemeBasladi();
            o.lugat->notYaz(u"düzenlendi"_s);
            QVERIFY(o.yerlesti());
            QCOMPARE(o.sozluk->ozet().notlar.keys(), QStringList{eski});   // aynı yere yazılır, kopyalanmaz
            QCOMPARE(o.sozluk->ozet().notlar.value(eski).size(), 1);
            QCOMPARE(o.lugat->notMetni(), u"düzenlendi"_s);
            QVERIFY(o.sozluk->ozet().bakislar.contains(yeni));   // bakış yenisine yazıldı
            o.sozluk->notKaydet(yeni, QString(), u"yeni not"_s);
            QVERIFY(o.yerlesti());
            QCOMPARE(o.lugat->sozcuk(), yeni);   // yenisinin notu varsa o
            QCOMPARE(o.lugat->notMetni(), u"yeni not"_s);
            QCOMPARE(o.sozluk->ozet().notlar.value(eski).size(), 1);
        }
    }

    // Yönlendirilen madde başka kelimenin de sözcüğüdür: ona bu yazılışla bakılmamışsa notu gösterilmez, yeni not ona yazılmaz.
    void baska_yazilisin_notu_gosterilmez()
    {
        Ortam o;
        o.sozlesme = [](const Istek&) {
            return Yanit{200, R"({"kelime":"Makāsıdü'l-felâsife","tdv":{"id":"makasidul-felasife","baslik":"MAKĀSIDÜ'l-FELÂSİFE","ozet":"o","emin":true,"tur":"dogrudan","yonlendirdigi":{"id":"gazzali","baslik":"GAZZÂLÎ"}},"kubbealti":null})"};
        };
        QVERIFY(o.baslat());
        BakSonucu b;
        b.tdv = TdvOzet{};
        b.tdv->id = u"gazzali"_s;
        b.tdv->baslik = u"GAZZÂLÎ"_s;
        BakisYeri yer;
        yer.kitapId = SOZLER;
        yer.cevreMetin = u"Gazzâlî"_s;
        o.sozluk->bakisKaydet(b, u"Gazzâlî"_s, yer);
        const QString gazzali = sozcukAnahtari(u"gazzali"_s, {}), yeni = sozcukAnahtari(u"makasidul-felasife"_s, {});
        o.sozluk->notKaydet(gazzali, QString(), u"Gazzâlî notu"_s);
        QVERIFY(o.yerlesti());
        o.lugat->ac(o.okuyucu.get(), Ortam::elle(u"Makāsıdü'l-felâsife"_s));
        QVERIFY(o.sonucBekle());
        QCOMPARE(o.lugat->sozcuk(), yeni);
        QVERIFY(o.lugat->notMetni().isEmpty());
        o.lugat->notYaz(u"yeni"_s);
        QVERIFY(o.yerlesti());
        QCOMPARE(o.sozluk->ozet().notlar.value(gazzali).size(), 1);
        QCOMPARE(o.sozluk->ozet().notlar.value(gazzali).first().metin, u"Gazzâlî notu"_s);
        QCOMPARE(o.sozluk->ozet().notlar.value(yeni).size(), 1);
    }

    void yerler_en_cok_bes_ve_etiketli()
    {
        Ortam o;
        QVERIFY(o.baslat());
        QSignalSpy yerDegisti(o.lugat.get(), &LugatDenetleyici::yerlerDegisti);
        QList<QVariantMap> dokunuslar;
        for (int i = 0; i < 7; ++i) {
            dokunuslar << o.dokunus(i * 2);
            QVERIFY(!dokunuslar.last().isEmpty());
            o.lugat->ac(o.okuyucu.get(), dokunuslar.last());
            QVERIFY(o.sonucBekle());
            QTest::qWait(3);   // bakış tarihleri ayrı
        }
        const quint64 erisim = Kulliyat::buIsParcacigindakiErisim();
        QTRY_COMPARE_WITH_TIMEOUT(o.lugat->yerler().size(), 5, 5000);
        QCOMPARE(o.sozluk->ozet().bakislar.value(IHLAS).size(), 7);
        QCOMPARE(Kulliyat::buIsParcacigindakiErisim(), erisim);   // etiketler GUI iş parçacığında hazırlanmaz
        QVERIFY(yerDegisti.size() >= 1);
        const auto v = o.okuyucu->sayfaVerisi(o.okuyucu->sira());
        QVERIFY(v.sayfa().basiliNo);
        for (int i = 0; i < 5; ++i) {
            const QVariantMap y = o.lugat->yerler().at(i).toMap();
            const QVariantMap d = dokunuslar.at(6 - i);   // en yeni önce
            QCOMPARE(y.value(u"kitap"_s).toString(), SOZLER);
            QCOMPARE(y.value(u"bolum"_s).toInt(), d.value(u"bolum"_s).toInt());
            QCOMPARE(y.value(u"konum"_s).toInt(), d.value(u"bas"_s).toInt());
            QCOMPARE(y.value(u"uzunluk"_s).toInt(), d.value(u"son"_s).toInt() - d.value(u"bas"_s).toInt());
            QCOMPARE(y.value(u"etiket"_s).toString(), u"Sözler · s. %1"_s.arg(*v.sayfa().basiliNo));
            const QString alinti = y.value(u"alinti"_s).toString();
            QVERIFY2(alinti.startsWith(u'“') && alinti.endsWith(u"…”"_s), qPrintable(alinti));
        }
        // Kapatıp aynı kelimeyi açınca yerler yine gelir (yeni hazırlık).
        o.lugat->kapat();
        QVERIFY(o.lugat->yerler().isEmpty());
        o.lugat->ac(o.okuyucu.get(), dokunuslar.first());
        QVERIFY(o.lugat->yerler().isEmpty());   // aranırken boş
        QVERIFY(o.sonucBekle());
        QTRY_COMPARE_WITH_TIMEOUT(o.lugat->yerler().size(), 5, 5000);
        QCOMPARE(o.lugat->yerler().first().toMap().value(u"konum"_s).toInt(),
                 dokunuslar.first().value(u"bas"_s).toInt());
    }

    void yere_gitme_sinyali()
    {
        Ortam o;
        QVERIFY(o.baslat());
        const QVariantMap d = o.dokunus(1);
        o.lugat->ac(o.okuyucu.get(), d);
        QVERIFY(o.sonucBekle());
        QTRY_COMPARE_WITH_TIMEOUT(o.lugat->yerler().size(), 1, 5000);
        QSignalSpy git(o.lugat.get(), &LugatDenetleyici::konumaGitIstendi);
        o.lugat->yereGit(1);
        o.lugat->yereGit(-1);
        QCOMPARE(git.size(), 0);
        o.lugat->yereGit(0);
        QCOMPARE(git.size(), 1);
        QCOMPARE(git.first(), (QVariantList{SOZLER, d.value(u"bolum"_s).toInt(), d.value(u"bas"_s).toInt(),
                                            d.value(u"son"_s).toInt() - d.value(u"bas"_s).toInt()}));
    }

    // Masaüstünde olmayan kitaptaki bakış (eşitlemeyle telefondan): satır gösterilir (etiket kitap kimliği) ama
    // açılmaz (acilir false; yereGit sinyal vermez: açılamayan okuma ekranı açılmaz).
    void olmayan_kitaptaki_yer_acilmaz()
    {
        Ortam o;
        QVERIFY(o.baslat());
        BakisYeri yabanci;
        yabanci.kitapId = u"telefon:yok:kitap"_s;
        yabanci.bolum = 2;
        yabanci.konum = 10;
        yabanci.cevreMetin = u"önce ihlâs sonra"_s;
        o.sozluk->bakisKaydet(sozluk_json::bak(fikstur(u"bak-ihlas"_s)), u"ihlâs"_s, yabanci);
        QVERIFY(o.yerlesti());
        QTest::qWait(3);
        const QVariantMap d = o.dokunus(1);
        o.lugat->ac(o.okuyucu.get(), d);
        QVERIFY(o.sonucBekle());
        QTRY_COMPARE_WITH_TIMEOUT(o.lugat->yerler().size(), 2, 5000);
        const QVariantMap yeni = o.lugat->yerler().at(0).toMap();
        const QVariantMap eski = o.lugat->yerler().at(1).toMap();
        QCOMPARE(yeni.value(u"kitap"_s).toString(), SOZLER);
        QVERIFY(yeni.value(u"acilir"_s).toBool());
        QCOMPARE(eski.value(u"kitap"_s).toString(), u"telefon:yok:kitap"_s);
        QCOMPARE(eski.value(u"etiket"_s).toString(), u"telefon:yok:kitap"_s);
        QVERIFY(eski.contains(u"acilir"_s));
        QVERIFY(!eski.value(u"acilir"_s).toBool());
        QSignalSpy git(o.lugat.get(), &LugatDenetleyici::konumaGitIstendi);
        o.lugat->yereGit(1);
        QCOMPARE(git.size(), 0);
        o.lugat->yereGit(0);
        QCOMPARE(git.size(), 1);
    }

    void not_yazimi()
    {
        Ortam o;
        QVERIFY(o.baslat());
        o.lugat->ac(o.okuyucu.get(), Ortam::elle(u"ihlâs"_s));
        QVERIFY(o.sonucBekle());
        QCOMPARE(o.lugat->notMetni(), QString());
        o.lugat->notYaz(u"  ilk not  "_s);
        const QList<SozcukNotu> ilk = o.sozluk->ozet().notlar.value(IHLAS);
        QCOMPARE(ilk.size(), 1);
        QVERIFY(!ilk.first().anahtar.isEmpty());
        QCOMPARE(ilk.first().metin, u"ilk not"_s);
        QCOMPARE(o.lugat->notMetni(), u"ilk not"_s);
        o.lugat->notYaz(u"ikinci"_s);
        QCOMPARE(o.sozluk->ozet().notlar.value(IHLAS).size(), 1);
        QCOMPARE(o.sozluk->ozet().notlar.value(IHLAS).first().anahtar, ilk.first().anahtar);
        QCOMPARE(o.lugat->notMetni(), u"ikinci"_s);
        // Aynı metin yazım değildir.
        const quint64 yazim = o.sozluk->yazimSayaci();
        o.lugat->notYaz(u"ikinci "_s);
        QCOMPARE(o.sozluk->yazimSayaci(), yazim);
        QVERIFY(o.yerlesti());
        QCOMPARE(o.sozluk->ozet().notlar.value(IHLAS).first().metin, u"ikinci"_s);
        // Panel yeniden açılınca not görünür.
        o.lugat->kapat();
        QCOMPARE(o.lugat->notMetni(), QString());
        o.lugat->ac(o.okuyucu.get(), Ortam::elle(u"ihlâs"_s));
        QVERIFY(o.sonucBekle());
        QCOMPARE(o.lugat->notMetni(), u"ikinci"_s);
        o.lugat->notYaz(u"   "_s);
        QVERIFY(o.sozluk->ozet().notlar.value(IHLAS).isEmpty());
        QCOMPARE(o.lugat->notMetni(), QString());
        QVERIFY(o.yerlesti());
        QVERIFY(o.sozluk->ozet().notlar.value(IHLAS).isEmpty());
        // Boşken boş not yazımı bir şey yapmaz.
        const quint64 yazim2 = o.sozluk->yazimSayaci();
        o.lugat->notYaz(QString());
        QCOMPARE(o.sozluk->yazimSayaci(), yazim2);
    }

    // Aranırken yazılan not taslaktır; bakış sonucu kaydedilirken sözcüğe YENİ not olarak yazılır (Android
    // KelimeViewModel.notKaydet(null, …): sözcük başına birden çok not). Panel açıksa sonra o not düzenlenir.
    void aranirken_yazilan_not_sonra_yazilir()
    {
        Ortam o;
        o.tefekkurGecikmesi = 300;
        QVERIFY(o.baslat());
        o.lugat->ac(o.okuyucu.get(), Ortam::elle(u"tefekkür"_s));
        o.lugat->notYaz(u"tas"_s);
        o.lugat->notYaz(u"  taslak "_s);
        QVERIFY(o.sozluk->ozet().notlar.isEmpty());
        QVERIFY(o.sonucBekle());
        QCOMPARE(o.sozluk->ozet().notlar.value(TEFEKKUR).size(), 1);
        const QString anahtar = o.sozluk->ozet().notlar.value(TEFEKKUR).first().anahtar;
        QCOMPARE(o.sozluk->ozet().notlar.value(TEFEKKUR).first().metin, u"taslak"_s);
        QCOMPARE(o.lugat->notMetni(), u"taslak"_s);
        o.lugat->notYaz(u"taslak 2"_s);   // aynı not güncellenir
        QCOMPARE(o.sozluk->ozet().notlar.value(TEFEKKUR).size(), 1);
        QCOMPARE(o.sozluk->ozet().notlar.value(TEFEKKUR).first().anahtar, anahtar);
        QCOMPARE(o.lugat->notMetni(), u"taslak 2"_s);
        // Yazılıp silinen taslak bir şey yazmaz.
        o.lugat->ac(o.okuyucu.get(), Ortam::elle(u"qxzv"_s));
        o.lugat->notYaz(u"x"_s);
        o.lugat->notYaz(QString());
        o.lugat->ac(o.okuyucu.get(), Ortam::elle(u"ihlâs"_s));
        o.lugat->notYaz(u"y"_s);
        o.lugat->notYaz(u"  "_s);
        QVERIFY(o.sonucBekle());
        QVERIFY(o.sozluk->ozet().notlar.value(IHLAS).isEmpty());
    }

    // Kapatılan (ya da başka kelimeyle değişen) panelin taslağı kaybolmaz: o bakışın sonucu kaydedilirken yazılır.
    void taslak_kapatinca_da_yazilir()
    {
        Ortam o;
        o.tefekkurGecikmesi = 300;
        QVERIFY(o.baslat());
        o.lugat->ac(o.okuyucu.get(), Ortam::elle(u"tefekkür"_s));
        o.lugat->notYaz(u"bırakılan"_s);
        o.lugat->kapat();
        QTRY_COMPARE_WITH_TIMEOUT(o.sozluk->ozet().notlar.value(TEFEKKUR).size(), 1, 5000);
        QCOMPARE(o.sozluk->ozet().notlar.value(TEFEKKUR).first().metin, u"bırakılan"_s);
        QVERIFY(!o.lugat->acik());
        // Yeni ac: eski bakışın taslağı onun sözcüğüne, yeni panel etkilenmez.
        o.lugat->ac(o.okuyucu.get(), Ortam::elle(u"tefekkürü"_s));
        o.lugat->notYaz(u"ikinci"_s);
        o.lugat->ac(o.okuyucu.get(), Ortam::elle(u"ihlâs"_s));
        QVERIFY(o.sonucBekle());
        QCOMPARE(o.lugat->notMetni(), QString());
        QTRY_COMPARE_WITH_TIMEOUT(o.sozluk->ozet().notlar.value(TEFEKKUR).size(), 2, 5000);
        QCOMPARE(o.sozluk->ozet().notlar.value(TEFEKKUR).first().metin, u"ikinci"_s);
        QVERIFY(o.sozluk->ozet().notlar.value(IHLAS).isEmpty());
        QCOMPARE(o.lugat->notMetni(), QString());
    }

    // ---- Görev 9 düzeltme 2 (I1): bakış taslağının sonu bildirilir; kaydetmeyen kipte yazılmaz, yitmez ----

    // Kaydederken: taslak yeni not olarak yazılır ve aramaTaslagiBitti(kelime, sözcük, metin, true, false) yayılır (panelin
    // taslak deposu bekleyeni siler). Düzeltme 3 (m1): sinyal yazımın veri iş parçacığındaki sonucu gelince yayılır (iyimser
    // not hemen görünür).
    void aranirken_taslak_yazilinca_bildirilir()
    {
        Ortam o;
        o.tefekkurGecikmesi = 300;
        QVERIFY(o.baslat());
        QSignalSpy bitti(o.lugat.get(), &LugatDenetleyici::aramaTaslagiBitti);
        o.lugat->ac(o.okuyucu.get(), Ortam::elle(u"tefekkür"_s));
        o.lugat->notYaz(u" taslak "_s);
        QVERIFY(o.sonucBekle());
        QCOMPARE(o.sozluk->ozet().notlar.value(TEFEKKUR).size(), 1);
        QTRY_COMPARE_WITH_TIMEOUT(bitti.count(), 1, 5000);
        QCOMPARE(bitti.at(0), (QVariantList{u"tefekkür"_s, TEFEKKUR, u"taslak"_s, true, false}));
        QCOMPARE(o.sozluk->ozet().notlar.value(TEFEKKUR).size(), 1);
        // Taslaksız bakış bildirmez.
        o.lugat->ac(o.okuyucu.get(), Ortam::elle(u"ihlâs"_s));
        QVERIFY(o.sonucBekle());
        QCOMPARE(bitti.count(), 1);
    }

    // Kaydetmeyen kipe aranırken düşülürse taslak yazılmaz (kapı kapalı: yazım yiterdi), bakış da kaydedilmeye çalışılmaz
    // (iyimser kayıt bir an görünüp düşerdi); aramaTaslagiBitti(..., false) taslağı geri verir: panelin deposu saklar.
    // Sonuç gelmezse (ulaşılamadı) de geri verilir (sözcük boş).
    void kaydetmeyen_kipte_taslak_yazilmaz_geri_verilir()
    {
        Ortam o;
        o.tefekkurGecikmesi = 300;
        QVERIFY(o.baslat());
        const auto ac = qScopeGuard([&] { o.veri->kaydetmeAyarla(true); });
        QSignalSpy bitti(o.lugat.get(), &LugatDenetleyici::aramaTaslagiBitti);
        o.lugat->ac(o.okuyucu.get(), Ortam::elle(u"tefekkür"_s));
        o.lugat->notYaz(u"yazılamayan"_s);
        o.veri->kaydetmeAyarla(false);
        QVERIFY(o.sonucBekle());
        QCOMPARE(bitti.count(), 1);
        QCOMPARE(bitti.at(0), (QVariantList{u"tefekkür"_s, TEFEKKUR, u"yazılamayan"_s, false, false}));
        QVERIFY(o.sozluk->ozet().notlar.value(TEFEKKUR).isEmpty());
        QVERIFY(!o.sozluk->ozet().sozcukler.contains(TEFEKKUR));   // iyimser bakış bile yok
        QTest::qWait(300);   // sonradan da gelmez (yazım denenmedi; yerlesti() yazımı olmayan kapalı kapıda beklemez)
        QVERIFY(!o.sozluk->ozet().sozcukler.contains(TEFEKKUR));
        // Ulaşılamadı: sözcük boş, yine geri verilir.
        o.veri->kaydetmeAyarla(true);
        o.kapali = true;
        o.lugat->ac(o.okuyucu.get(), Ortam::elle(u"tefekkürü"_s));
        o.lugat->notYaz(u"ulaşılamayan"_s);
        QVERIFY(o.sonucBekle(u"ulasilamadi"_s));
        QCOMPARE(bitti.count(), 2);
        QCOMPARE(bitti.at(1), (QVariantList{u"tefekkürü"_s, QString(), u"ulaşılamayan"_s, false, false}));   // bulunamadı değil
    }

    // Aranırken odak alınıp yazılan metin sonuç gelince yeni not olur; düzenleme sürüp odak bırakılınca AYNI not güncellenir
    // (ikinci not açılmaz).
    void aranirken_odakli_taslak_tek_not_kalir()
    {
        Ortam o;
        o.tefekkurGecikmesi = 300;
        QVERIFY(o.baslat());
        o.lugat->ac(o.okuyucu.get(), Ortam::elle(u"tefekkür"_s));
        o.lugat->notDuzenlemeBasladi();   // odak aranırken
        o.lugat->notYaz(u"abc"_s);        // QML: aranırken her değişiklik
        QVERIFY(o.sonucBekle());
        QCOMPARE(o.sozluk->ozet().notlar.value(TEFEKKUR).size(), 1);
        o.lugat->notYaz(u"abcd"_s);       // odak kaybı
        QVERIFY(o.yerlesti());
        QCOMPARE(o.sozluk->ozet().notlar.value(TEFEKKUR).size(), 1);
        QCOMPARE(o.sozluk->ozet().notlar.value(TEFEKKUR).first().metin, u"abcd"_s);
        QCOMPARE(o.lugat->notMetni(), u"abcd"_s);
    }

    // Başsız bakış (panel kapalıyken kaydetmeye dönülünce bekleyen taslak için): panel açılmaz, okuyucunun seçimi değişmez;
    // sonuç gelince bakış (yeriyle) kaydedilir ve taslak yeni not olarak yazılır, sonu bildirilir. aramaBilgisi panelin son
    // açılışını verir (kapalıyken boş).
    void bassiz_bakis_taslagi_yazar()
    {
        QVariantMap bilgi;
        {
            Ortam o;
            QVERIFY(o.baslat());
            const QVariantMap d = o.dokunus(2);
            QVERIFY(!d.isEmpty());
            o.lugat->ac(o.okuyucu.get(), d);
            bilgi = o.lugat->aramaBilgisi();
            QCOMPARE(bilgi.value(u"kelime"_s), d.value(u"kelime"_s));
            QCOMPARE(bilgi.value(u"kitap"_s).toString(), SOZLER);
            QCOMPARE(bilgi.value(u"bolum"_s), d.value(u"bolum"_s));
            QCOMPARE(bilgi.value(u"bas"_s), d.value(u"bas"_s));
            QCOMPARE(bilgi.value(u"baglam"_s), d.value(u"baglam"_s));
            QCOMPARE(bilgi.value(u"baglamOfseti"_s), d.value(u"baglamOfseti"_s));
            QCOMPARE(bilgi.value(u"konumJson"_s), d.value(u"konumJson"_s));
            o.lugat->kapat();
            QVERIFY(o.lugat->aramaBilgisi().isEmpty());
        }

        Ortam p;   // yeni dizinler: kelimenin kaydı yok
        QVERIFY(p.baslat());
        QSignalSpy bitti(p.lugat.get(), &LugatDenetleyici::aramaTaslagiBitti);
        QSignalSpy degisti(p.lugat.get(), &LugatDenetleyici::degisti);
        p.lugat->taslakIcinBak(bilgi, u"başsız not"_s);
        QTRY_COMPARE_WITH_TIMEOUT(bitti.count(), 1, 10000);
        QCOMPARE(bitti.at(0).at(2).toString(), u"başsız not"_s);
        QVERIFY(bitti.at(0).at(3).toBool());
        QVERIFY(!p.lugat->acik());
        QCOMPARE(degisti.count(), 0);
        QVERIFY(p.yerlesti());
        const QString sozcuk = bitti.at(0).at(1).toString();
        QCOMPARE(p.sozluk->ozet().bakislar.value(sozcuk).size(), 1);
        QCOMPARE(p.sozluk->ozet().bakislar.value(sozcuk).first().kitapId, SOZLER);
        QCOMPARE(p.sozluk->ozet().notlar.value(sozcuk).size(), 1);
        QCOMPARE(p.sozluk->ozet().notlar.value(sozcuk).first().metin, u"başsız not"_s);
    }

    // Kullanıcı verisi: aranırken gelen boş metin (QML alanı notMetni boşalınca) var olan notu silmez; dolu taslak var
    // olan notun üstüne yazılmaz (yeni not olur).
    void taslak_var_olan_notu_korur()
    {
        Ortam o;
        QVERIFY(o.baslat());
        o.lugat->ac(o.okuyucu.get(), Ortam::elle(u"tefekkür"_s));
        QVERIFY(o.sonucBekle());
        o.lugat->notYaz(u"eski"_s);
        QVERIFY(o.yerlesti());
        o.lugat->kapat();

        // Boş taslak (aranırken): sonuç gelince not yerinde.
        o.lugat->ac(o.okuyucu.get(), Ortam::elle(u"tefekkür"_s));
        QCOMPARE(o.lugat->notMetni(), QString());
        o.lugat->notYaz(QString());
        o.lugat->notYaz(u"   "_s);
        QVERIFY(o.sonucBekle());
        QVERIFY(o.yerlesti());
        QCOMPARE(o.sozluk->ozet().notlar.value(TEFEKKUR).size(), 1);
        QCOMPARE(o.sozluk->ozet().notlar.value(TEFEKKUR).first().metin, u"eski"_s);
        QCOMPARE(o.lugat->notMetni(), u"eski"_s);

        // Dolu taslak: eski not korunur, taslak yeni not (en yeni: panelde o).
        o.lugat->ac(o.okuyucu.get(), Ortam::elle(u"tefekkür"_s));
        o.lugat->notYaz(u"yeni"_s);
        QVERIFY(o.sonucBekle());
        QVERIFY(o.yerlesti());
        QStringList metinler;
        for (const SozcukNotu& n : o.sozluk->ozet().notlar.value(TEFEKKUR))
            metinler << n.metin;
        metinler.sort();
        QCOMPARE(metinler, (QStringList{u"eski"_s, u"yeni"_s}));
        QCOMPARE(o.lugat->notMetni(), u"yeni"_s);
    }

    // Genel denetim I-3 (Görev 9 K1): kaydeden kipte odak alındıktan sonra not uzaktan (başka cihaz, Anytype) değişti ve kullanıcı
    // da yazdı: yazılan metin değişen notun üstüne yazılmaz, yeni not olur; boşaltmak arada değişen notu silmez.
    void odakli_not_uzaktan_degisince_ustune_yazmaz()
    {
        Ortam o;
        QVERIFY(o.baslat());
        const auto metinler = [&](const QString& sozcuk) {
            QStringList l;
            for (const SozcukNotu& n : o.sozluk->ozet().notlar.value(sozcuk))
                l << n.metin;
            l.sort();
            return l;
        };
        o.lugat->ac(o.okuyucu.get(), Ortam::elle(u"ihlâs"_s));
        QVERIFY(o.sonucBekle());
        o.lugat->notYaz(u"benim notum"_s);
        QVERIFY(o.yerlesti());
        const QString benim = o.sozluk->ozet().notlar.value(IHLAS).first().anahtar;

        o.lugat->notDuzenlemeBasladi();
        QCOMPARE(o.sozluk->notKaydet(IHLAS, benim, u"telefonda düzenlendi"_s), benim);
        QVERIFY(o.yerlesti());
        o.lugat->notYaz(u"benim notum, düzeltildi"_s);   // odak kaybı
        QVERIFY(o.yerlesti());
        QCOMPARE(metinler(IHLAS), (QStringList{u"benim notum, düzeltildi"_s, u"telefonda düzenlendi"_s}));

        // Boşaltma: arada değişen not silinmez.
        QString ikinci;
        for (const SozcukNotu& n : o.sozluk->ozet().notlar.value(IHLAS))
            if (n.metin == u"benim notum, düzeltildi"_s)
                ikinci = n.anahtar;
        QVERIFY(!ikinci.isEmpty());
        QTest::qWait(5);
        QCOMPARE(o.sozluk->notKaydet(IHLAS, ikinci, u"en yeni hâli"_s), ikinci);   // odaktaki not en yeni olsun
        QVERIFY(o.yerlesti());
        QCOMPARE(o.lugat->notMetni(), u"en yeni hâli"_s);
        o.lugat->notDuzenlemeBasladi();
        QCOMPARE(o.sozluk->notKaydet(IHLAS, ikinci, u"uzakta yine"_s), ikinci);
        QVERIFY(o.yerlesti());
        o.lugat->notYaz(u"  "_s);
        QVERIFY(o.yerlesti());
        QCOMPARE(metinler(IHLAS), (QStringList{u"telefonda düzenlendi"_s, u"uzakta yine"_s}));
    }

    // Odaklı düzenleme odak alındığındaki nota yazılır (notDuzenlemeBasladi hedefi yakalar): düzenleme sürerken
    // eşitlemeyle başka cihazın notu en yeni olsa da onun üstüne yazılmaz; odakta not yoksa yeni not olur; boşaltmak
    // yalnız yakalanan notu siler; odaktan beri değişmeyen metin (uzaktan düzenlenmiş notu) ezmez.
    void odakli_not_duzenlemesi_hedefini_korur()
    {
        Ortam o;
        QVERIFY(o.baslat());
        const auto metinler = [&](const QString& sozcuk) {
            QHash<QString, QString> h;
            for (const SozcukNotu& n : o.sozluk->ozet().notlar.value(sozcuk))
                h.insert(n.anahtar, n.metin);
            return h;
        };
        o.lugat->ac(o.okuyucu.get(), Ortam::elle(u"ihlâs"_s));
        QVERIFY(o.sonucBekle());
        o.lugat->notYaz(u"benim notum"_s);
        QVERIFY(o.yerlesti());
        const QString benim = o.sozluk->ozet().notlar.value(IHLAS).first().anahtar;

        // Odak alındı; telefonun notu eşitlemeyle gelir ve en yeni olur. Not tarihleri ms: aynı milisaniyeye düşerse
        // sıra eşitlikte rastgele anahtarla çözülür (Görev 9 düzeltme turu 1, Mi-8).
        o.lugat->notDuzenlemeBasladi();
        QTest::qWait(5);
        const QString telefon = o.sozluk->notKaydet(IHLAS, QString(), u"telefonun notu"_s);
        QVERIFY(!telefon.isEmpty());
        QVERIFY(o.yerlesti());
        QCOMPARE(o.lugat->notMetni(), u"telefonun notu"_s);
        QTest::qWait(5);   // not tarihleri ms: düzeltme telefonun notundan açıkça yeni olsun (en yeni = benimki)
        o.lugat->notYaz(u"benim notum, düzeltildi"_s);   // odak kaybı
        QVERIFY(o.yerlesti());
        QCOMPARE(metinler(IHLAS), (QHash<QString, QString>{{benim, u"benim notum, düzeltildi"_s},
                                                            {telefon, u"telefonun notu"_s}}));

        // Odaktan beri değişmeyen metin yazılmaz: aynı not uzaktan düzenlense de eski metin onu ezmez.
        QCOMPARE(o.lugat->notMetni(), u"benim notum, düzeltildi"_s);
        o.lugat->notDuzenlemeBasladi();
        QCOMPARE(o.sozluk->notKaydet(IHLAS, benim, u"telefonda düzenlendi"_s), benim);
        QVERIFY(o.yerlesti());
        o.lugat->notYaz(u"benim notum, düzeltildi"_s);
        QVERIFY(o.yerlesti());
        QCOMPARE(metinler(IHLAS).value(benim), u"telefonda düzenlendi"_s);

        // Boşaltmak yalnız odaktaki notu siler (sonradan en yeni olan telefonunkini değil).
        QCOMPARE(o.lugat->notMetni(), u"telefonda düzenlendi"_s);
        o.lugat->notDuzenlemeBasladi();
        QTest::qWait(5);
        QVERIFY(!o.sozluk->notKaydet(IHLAS, QString(), u"telefon 2"_s).isEmpty());
        QVERIFY(o.yerlesti());
        o.lugat->notYaz(u"  "_s);
        QVERIFY(o.yerlesti());
        QStringList kalan = metinler(IHLAS).values();
        kalan.sort();
        QCOMPARE(kalan, (QStringList{u"telefon 2"_s, u"telefonun notu"_s}));

        // Odakta not yoktu: yazılan yeni not olur (arada gelen notun üstüne değil).
        o.lugat->ac(o.okuyucu.get(), Ortam::elle(u"tefekkür"_s));
        QVERIFY(o.sonucBekle());
        QCOMPARE(o.lugat->notMetni(), QString());
        o.lugat->notDuzenlemeBasladi();
        QVERIFY(!o.sozluk->notKaydet(TEFEKKUR, QString(), u"telefon"_s).isEmpty());
        QVERIFY(o.yerlesti());
        o.lugat->notYaz(u"masaüstü"_s);
        QVERIFY(o.yerlesti());
        QStringList tefekkur = metinler(TEFEKKUR).values();
        tefekkur.sort();
        QCOMPARE(tefekkur, (QStringList{u"masaüstü"_s, u"telefon"_s}));

        // Aranırken alınan odak: sonuç düzenleme sürerken gelirse yazı yeni not olur.
        o.tefekkurGecikmesi = 300;
        o.lugat->ac(o.okuyucu.get(), Ortam::elle(u"tefekkürü"_s));
        o.lugat->notDuzenlemeBasladi();
        QVERIFY(o.sonucBekle());
        QVERIFY(o.yerlesti());
        o.lugat->notYaz(u"üçüncü"_s);
        QVERIFY(o.yerlesti());
        QCOMPARE(metinler(TEFEKKUR).size(), 3);
        QVERIFY(metinler(TEFEKKUR).values().contains(u"masaüstü"_s));
    }

    // İlgisiz özet değişimi notMetni'ni yeniden bildirmez (QML alanında imleç kaçmaz); degisti de yalnız panelde bir
    // şey değişince.
    void ilgisiz_ozet_degisimi_notu_bildirmez()
    {
        Ortam o;
        QVERIFY(o.baslat());
        o.lugat->ac(o.okuyucu.get(), Ortam::elle(u"ihlâs"_s));
        QVERIFY(o.sonucBekle());
        QSignalSpy not_(o.lugat.get(), &LugatDenetleyici::notDegisti);
        o.lugat->notYaz(u"not"_s);
        QCOMPARE(not_.size(), 1);
        QVERIFY(o.yerlesti());
        QCOMPARE(not_.size(), 1);   // anlık görüntü aynı notu getirir
        QSignalSpy degisti(o.lugat.get(), &LugatDenetleyici::degisti);
        o.sozluk->maddeAcildi(u"tdv"_s, u"baska"_s);   // başka sözcük
        QVERIFY(o.yerlesti());
        QCOMPARE(degisti.size(), 0);
        QCOMPARE(not_.size(), 1);
        o.sozluk->maddeAcildi(u"tdv"_s, u"ihlas"_s);   // sayı değişir, not değil
        QCOMPARE(degisti.size(), 1);
        QCOMPARE(not_.size(), 1);
        QVERIFY(o.yerlesti());
        o.lugat->notYaz(u"not 2"_s);
        QCOMPARE(not_.size(), 2);
        o.lugat->kapat();
        QCOMPARE(not_.size(), 3);
        QCOMPARE(o.lugat->durum(), QString());   // kapalı panel aramıyor
    }

    void secili_kelime_isaretlenir()
    {
        Ortam o;
        QVERIFY(o.baslat());
        QQuickWindow pencere;
        pencere.resize(800, 700);
        SayfaOgesi oge(pencere.contentItem());
        oge.setSize(TEK);
        oge.setDenetleyici(o.okuyucu.get());
        oge.setSira(o.okuyucu->sira());
        const QVariantMap el = o.dokunus(3);
        const auto v = o.okuyucu->sayfaVerisi(o.okuyucu->sira());
        const QList<QRectF> r = v.sayfa().araliginDikdortgenleri(el.value(u"bas"_s).toInt(), el.value(u"son"_s).toInt());
        QVERIFY(!r.isEmpty());
        const QVariantMap d = oge.kelimeAt(r.first().center());
        QCOMPARE(d.value(u"kelime"_s).toString(), el.value(u"kelime"_s).toString());
        QVERIFY(d.value(u"sinir"_s).toRectF().contains(r.first().center()));
        // Üstüne gelince el imleci: noktadaki() kelimenin üstünde kelime = true, sayfa dışında false.
        QCOMPARE(oge.noktadaki(r.first().center()).value(u"kelime"_s).toBool(), true);
        QCOMPARE(oge.noktadaki(QPointF(-50, -50)).value(u"kelime"_s).toBool(), false);
        QVERIFY(o.okuyucu->sayfaVerisi(o.okuyucu->sira()).secili.isEmpty());
        pencere.show();
        QVERIFY(QTest::qWaitForWindowExposed(&pencere));
        // Seçili kelime süs düğümlerini yeniden kurar (çizim: Tema.boya dolgu + Tema.vurgu halka; sınamanın yazılım
        // çizicisi özel geometri düğümlerini göstermediğinden piksel değil düğüm kurulumu denetlenir). Metin düğümü
        // yeniden kurulmaz (okuma araçları Task 5: süsler ayrı kap düğümde).
        (void)pencere.grabWindow();
        const quint64 kurulum = oge.dugumKurulumu(), sus = oge.susKurulumu();
        o.lugat->ac(o.okuyucu.get(), d);
        QCOMPARE(o.okuyucu->sayfaVerisi(o.okuyucu->sira()).secili, r);
        (void)pencere.grabWindow();
        QCOMPARE(oge.susKurulumu(), sus + 1);
        QCOMPARE(oge.dugumKurulumu(), kurulum);
        // Sonraki çevirmede (ve dönüşte) kalır.
        o.okuyucu->sonraki();
        QVERIFY(bosta(*o.okuyucu));
        o.okuyucu->onceki();
        QVERIFY(bosta(*o.okuyucu));
        QCOMPARE(o.okuyucu->sayfaVerisi(o.okuyucu->sira()).secili, r);
        // Başka kelime: işaret ona geçer.
        const QVariantMap baska = o.dokunus(5);
        o.lugat->ac(o.okuyucu.get(), baska);
        QCOMPARE(o.okuyucu->sayfaVerisi(o.okuyucu->sira()).secili,
                 v.sayfa().araliginDikdortgenleri(baska.value(u"bas"_s).toInt(), baska.value(u"son"_s).toInt()));
        o.lugat->kapat();
        QVERIFY(!o.lugat->acik());
        QVERIFY(o.okuyucu->sayfaVerisi(o.okuyucu->sira()).secili.isEmpty());
        const quint64 acikken = oge.susKurulumu();
        (void)pencere.grabWindow();
        QVERIFY(oge.susKurulumu() > acikken);
    }

    // Seçili halkası (1–3 px dışarıda) kırpılan öğe kutusunun üst ve alt kenarında kesilmez: oradaki kelimede halka
    // içeri kayar. Yanlarda kaymaz (harfin üstüne binerdi): öğe ve tek sayfa görünümü yanlarda SECILI_HALKA_DISI kadar
    // dışarıyı da çizer (piksel sınaması tst_sayfa_cizimi::secili_halkasi_satir_ucunda_disarida).
    void secili_halkasi_kutuda_kalir()
    {
        const QRectF kutu(QPointF(0, 0), TEK);
        const qreal p = SECILI_HALKA_DISI;
        const QRectF genis = kutu.adjusted(-p, 0, p, 0);   // çizilen alan
        const auto icinde = [&](const QRectF& r) {
            const QRectF dis = seciliHalkaTabani(r, kutu).adjusted(-p, -p, p, p);
            return genis.contains(dis);
        };
        const QRectF orta(100, 100, 40, 24);
        QCOMPARE(seciliHalkaTabani(orta, kutu), orta);   // kenardan uzak: kelimenin kendisi
        for (const QRectF& r : {QRectF(0, 100, 40, 24), QRectF(TEK.width() - 40, 100, 40, 24), QRectF(100, 0, 40, 24),
                                QRectF(100, TEK.height() - 24, 40, 24), QRectF(0, 0, TEK.width(), 24)})
            QVERIFY2(icinde(r), qPrintable(u"%1,%2 %3x%4"_s.arg(r.x()).arg(r.y()).arg(r.width()).arg(r.height())));
        // Yan kenardaki kelimenin tabanı kelimenin kendisidir; üst kenardaki içeri kayar.
        QCOMPARE(seciliHalkaTabani(QRectF(TEK.width() - 40, 100, 40, 24), kutu), QRectF(TEK.width() - 40, 100, 40, 24));
        QCOMPARE(seciliHalkaTabani(QRectF(0, 100, 40, 24), kutu), QRectF(0, 100, 40, 24));
        QCOMPARE(seciliHalkaTabani(QRectF(100, 0, 40, 24), kutu).top(), p);
        // Gerçek sayfa: satır başındaki kelimenin dikdörtgeni x = 0'dadır; halkası çizilen alanın içindedir.
        Ortam o;
        QVERIFY(o.baslat());
        const auto v = o.okuyucu->sayfaVerisi(o.okuyucu->sira());
        bool bulundu = false;
        for (int n = 0; n < 200 && !bulundu; ++n) {
            const QVariantMap d = o.dokunus(n);
            if (d.isEmpty())
                break;
            for (const QRectF& r : v.sayfa().araliginDikdortgenleri(d.value(u"bas"_s).toInt(), d.value(u"son"_s).toInt()))
                if (r.left() < 0.5) {
                    bulundu = true;
                    QVERIFY(icinde(r));
                    QCOMPARE(seciliHalkaTabani(r, kutu).left(), r.left());
                }
        }
        QVERIFY(bulundu);
    }

    // ---------------------------------------------------------------- büyük pencere (MaddeDenetleyici)
    // Android BuyukPencereYuklemeTest karşılıkları + sayım ve TDV metnindeki kelime.

    void tdv_tam_metin()
    {
        Ortam o;
        QVERIFY(o.baslat());
        QSignalSpy istendi(o.sozluk->servis(), &SozlukServisi::maddeIstendi);
        MaddeDenetleyici m(o.sozluk);
        QCOMPARE(m.durum(), QString());   // kapalı
        m.ac(u"tdv"_s, u"ihlas"_s, true);
        QVERIFY(m.acik());
        QCOMPARE(m.site(), u"tdv"_s);
        QCOMPARE(m.maddeId(), u"ihlas"_s);
        QCOMPARE(m.durum(), u"yukleniyor"_s);   // aynı olay döngüsünde: ağ beklenmez
        QVERIFY(madde(m));
        QVERIFY(m.tam());
        QCOMPARE(m.baslik(), u"İHLÂS"_s);
        QCOMPARE(m.arapca(), u"الإخلاص"_s);
        QCOMPARE(m.url(), u"https://islamansiklopedisi.org.tr/ihlas"_s);
        const QVariantList ogeler = m.ogeler();
        QVERIFY(ogeler.size() > 3);
        const QVariantMap ilk = ogeler.first().toMap();
        QCOMPARE(ilk.value(u"tur"_s).toString(), u"tanim"_s);
        QVERIFY(ilk.value(u"metin"_s).toString().startsWith(u"Sınama için uydurulmuş"_s));
        QStringList turler;
        for (const QVariant& v : ogeler)
            turler << v.toMap().value(u"tur"_s).toString();
        QVERIFY(turler.contains(u"muellif"_s));
        QVERIFY(turler.contains(u"paragraf"_s));
        QVERIFY(turler.contains(u"bibliyografyaBasligi"_s));
        const QVariantMap paragraf = ogeler.at(turler.indexOf(u"paragraf"_s)).toMap();
        QVERIFY(paragraf.value(u"metin"_s).toString().contains(u"<b>"_s));   // satır içi HTML kalır
        QVERIFY(!paragraf.value(u"duz"_s).toString().contains(u'<'));         // düz metin
        QVERIFY(m.etiketler().isEmpty());
        // Önce sayıldı, sonra sabit istendi (tam metin sabitlenir).
        QCOMPARE(m.sayi(), 1);
        QVERIFY(!istendi.isEmpty());
        QCOMPARE(istendi.first(), (QVariantList{u"tdv|ihlas"_s, true}));
    }

    // Okuma süreleri (Görev 10): panel, büyük pencere, sayfaya dönüş ve kapanış; gerçek denetleyicilerle.
    void sureler_panel_ve_buyuk_pencere()
    {
        SureOrtami s;
        s.izleyici.ondeAyarla(true);
        s.izleyici.izinDegisti(u"KK-0001"_s, true);
        Ortam o;
        o.sure = &s.izleyici;
        QVERIFY(o.baslat());
        const auto sayfa = [&] {
            return u"%1/%2/%3"_s.arg(SOZLER).arg(o.okuyucu->bolum()).arg(o.okuyucu->basiliNo());
        };
        const QString ilk = sayfa();
        s.saniye(10);
        o.lugat->ac(o.okuyucu.get(), o.dokunus(0));
        s.saniye(1);   // aranıyor
        QVERIFY(o.sonucBekle());
        s.saniye(4);
        MaddeDenetleyici m(o.sozluk);
        m.sureAyarla(&s.izleyici);
        m.ac(u"tdv"_s, u"ihlas"_s, true);
        s.saniye(7);   // yükleniyor
        QVERIFY(madde(m));
        s.saniye(20);
        m.kelimeBak(0, 0);   // TDV metnindeki kelimenin küçük penceresi süreyi kesmez
        s.saniye(5);
        m.kapat();
        s.saniye(2);
        QVERIFY(o.lugat->acik());
        o.okuyucu->sonraki();   // sayfa çevrildi, panel açık
        QVERIFY(bosta(*o.okuyucu));
        const QString ikinci = sayfa();
        s.saniye(12);
        m.ac(u"kubbealti"_s, u"694355"_s, true);
        QVERIFY(madde(m));
        s.saniye(9);
        m.kapat();
        s.saniye(3);
        // Aynı kelimeye yeniden bakmak yeni bakıştır; panel kapanınca biter.
        o.lugat->ac(o.okuyucu.get(), o.dokunus(1));
        QVERIFY(o.sonucBekle());
        s.saniye(2);
        o.lugat->kapat();
        s.saniye(3);
        // İlgili TDV satırı yalnız addır.
        o.lugat->ac(o.okuyucu.get(), Ortam::elle(u"zaman"_s));
        QVERIFY(o.sonucBekle());
        s.saniye(3);
        o.okuyucu->kapat();
        const auto k = s.kayit();
        QCOMPARE(k.maddeler, (QMap<QString, SureOrtami::Sayac>{{u"ihlas"_s, {33'000, 2}}}));
        QCOMPARE(k.sayfalar.value(ilk).first, 11'000);
        QCOMPARE(k.sayfalar.value(ikinci).first, 12'000 + 3'000 + 3'000 + 3'000);
        QCOMPARE(k.toplam(), 33'000 + 32'000);
    }

    // Eski sunucuda öbek bütün olarak /v1/bak'ta aranır: gelen TDV metni her zamanki gibi maddeye yazılır. Cevap öbeğin değilse
    // (yalnız bir kelimesinin maddesi) o maddeye bir şey yazılmaz; parçaların TDV metni sayılır.
    void sureler_eski_sunucuda_obek()
    {
        SureOrtami s;
        s.izleyici.ondeAyarla(true);
        s.izleyici.izinDegisti(u"KK-0001"_s, true);
        Ortam o;
        o.sure = &s.izleyici;
        QVERIFY(o.baslat());
        s.saniye(10);
        o.lugat->ac(o.okuyucu.get(), Ortam::elle(u"hüsn-i hat"_s));
        s.saniye(1);   // aranıyor
        QVERIFY(o.sonucBekle());
        QVERIFY(!o.lugat->obek());
        QCOMPARE(o.satirTurleri(), QStringList{u"tdv"_s});
        QCOMPARE(o.istekSayisi("/v1/bak"), 3);   // öbek ve iki parçası
        s.saniye(20);
        o.lugat->kapat();
        s.saniye(2);
        // Bağlantı yok: aynı madde önbellekten, yeni bakış.
        o.kapali = true;
        o.lugat->ac(o.okuyucu.get(), Ortam::elle(u"hüsn-i hat"_s));
        QVERIFY(o.sonucBekle());
        s.saniye(5);
        o.lugat->kapat();
        o.kapali = false;
        s.saniye(3);
        o.lugat->ac(o.okuyucu.get(), Ortam::elle(u"hüsn-i tefekkür"_s));
        QVERIFY(o.satirlarBekle(MADDESIZ));
        s.saniye(8);
        o.okuyucu->kapat();
        const auto k = s.kayit();
        QCOMPARE(k.maddeler.value(u"husn-i-hat"_s), (SureOrtami::Sayac{25'000, 2}));
        QVERIFY(!k.maddeler.contains(u"husn"_s));   // reddedilen cevabın maddesi
        QCOMPARE(k.toplam(), 49'000);
    }

    void internetsiz_acilmis_tdv_tam_metin()
    {
        Ortam o;
        QVERIFY(o.baslat());
        MaddeDenetleyici m(o.sozluk);
        m.ac(u"tdv"_s, u"ihlas"_s, true);
        QVERIFY(madde(m));
        m.kapat();
        QVERIFY(!m.acik());
        QCOMPARE(m.durum(), QString());
        o.kapali = true;
        m.ac(u"tdv"_s, u"ihlas"_s, false);
        QVERIFY(madde(m));   // sabit önbellekten
        QVERIFY(m.tam());
        QCOMPARE(m.baslik(), u"İHLÂS"_s);
        QVERIFY(m.ogeler().size() > 3);
        QCOMPARE(tdvIstekleri(o), 1);
    }

    void internetsiz_acilmamis_tdv_kisa_tanim()
    {
        Ortam o;
        QVERIFY(o.baslat());
        // Kelimeye bakıldı (sözcük kayıtlı), madde hiç açılmadı (önbellekte yok).
        o.lugat->ac(o.okuyucu.get(), Ortam::elle(u"ihlâs"_s));
        QVERIFY(o.sonucBekle());
        o.kapali = true;
        MaddeDenetleyici m(o.sozluk);
        m.ac(u"tdv"_s, u"ihlas"_s, false);
        QVERIFY(madde(m));
        QVERIFY(!m.tam());
        QCOMPARE(m.baslik(), u"İHLÂS"_s);
        QCOMPARE(m.url(), QString());
        const QString tanim =
            u"Sınama için uydurulmuş örnek tanım: işi gösterişsiz yapma hâli."_s;
        QCOMPARE(m.ogeler(), (QVariantList{QVariantMap{{u"tur"_s, u"tanim"_s}, {u"metin"_s, tanim}, {u"duz"_s, tanim}}}));
        // Sözcüğü olmayan TDV maddesi: hata.
        m.ac(u"tdv"_s, u"tefekkur"_s, false);
        QVERIFY(madde(m, u"hata"_s));
        QVERIFY(m.ogeler().isEmpty());
        QCOMPARE(m.baslik(), QString());
    }

    void kubbealti_madde()
    {
        Ortam o;
        QVERIFY(o.baslat());
        MaddeDenetleyici m(o.sozluk);
        m.ac(u"kubbealti"_s, u"694355"_s, false);
        QCOMPARE(m.durum(), u"yukleniyor"_s);
        QVERIFY(madde(m));
        QCOMPARE(m.site(), u"kubbealti"_s);
        QCOMPARE(m.baslik(), u"İHLÂS"_s);
        QCOMPARE(m.arapca(), u"ﺍﺧﻼﺹ"_s);
        QCOMPARE(m.url(), QString());
        QVERIFY(m.ogeler().isEmpty());
        // Telaffuz yok (null): atlanır.
        QCOMPARE(m.etiketler().size(), 2);
        QCOMPARE(m.etiketler().at(0).toMap().value(u"etiket"_s).toString(), u"Köken"_s);
        QVERIFY(m.etiketler().at(0).toMap().value(u"deger"_s).toString().startsWith(u"Ar. "_s));
        QCOMPARE(m.etiketler().at(1).toMap(), (QVariantMap{{u"etiket"_s, u"Gramer"_s}, {u"deger"_s, u"i."_s}}));
        QCOMPARE(m.giris(), QString());
        QCOMPARE(m.anlamlar().size(), 4);
        QCOMPARE(m.anlamlar().at(0).toMap().value(u"no"_s).toString(), u"1."_s);
        QVERIFY(m.anlamlar().at(0).toMap().value(u"metin"_s).toString().startsWith(u"Riyâsız"_s));
        QCOMPARE(m.anlamlar().at(3).toMap().value(u"no"_s).toString(), u"4."_s);
        QCOMPARE(m.sayi(), 0);   // saymadan açıldı
    }

    void kubbealti_internetsiz_hata()
    {
        Ortam o;
        QVERIFY(o.baslat());
        o.kapali = true;
        MaddeDenetleyici m(o.sozluk);
        m.ac(u"kubbealti"_s, u"694355"_s, true);
        QVERIFY(madde(m, u"hata"_s));
        QCOMPARE(m.sayi(), 1);
        // Yeniden dene: saymadan yükler.
        o.kapali = false;
        m.yenidenDene();
        QCOMPARE(m.durum(), u"yukleniyor"_s);
        QVERIFY(madde(m));
        QCOMPARE(m.baslik(), u"İHLÂS"_s);
        QCOMPARE(m.sayi(), 1);
        QCOMPARE(o.sozluk->acilisSayisi(u"kubbealti"_s, u"694355"_s), 1);
        // Bulunmayan madde: yok.
        m.ac(u"tdv"_s, u"olmayan"_s, false);
        QVERIFY(madde(m, u"yok"_s));
        // Geçersiz site ya da boş kimlik: hiçbir şey yapılmaz.
        m.ac(u"herkul"_s, u"x"_s, true);
        m.ac(u"tdv"_s, QString(), true);
        QCOMPARE(m.site(), u"tdv"_s);
        QCOMPARE(m.maddeId(), u"olmayan"_s);
        QCOMPARE(m.durum(), u"yok"_s);
    }

    void say_dogruysa_sayac_artar_degilse_artmaz()
    {
        Ortam o;
        QVERIFY(o.baslat());
        MaddeDenetleyici m(o.sozluk);
        QSignalSpy sayi(&m, &MaddeDenetleyici::sayiDegisti);
        m.ac(u"tdv"_s, u"ihlas"_s, true);
        // İyimser: sayı aynı olay döngüsünde artar.
        QCOMPARE(o.sozluk->acilisSayisi(u"tdv"_s, u"ihlas"_s), 1);
        QCOMPARE(m.sayi(), 1);
        QVERIFY(madde(m));
        m.ac(u"tdv"_s, u"ihlas"_s, false);   // Kelimeler ekranı: saymaz
        QVERIFY(madde(m));
        m.yenidenDene();
        QVERIFY(madde(m));
        QCOMPARE(o.sozluk->acilisSayisi(u"tdv"_s, u"ihlas"_s), 1);
        m.ac(u"tdv"_s, u"ihlas"_s, true);
        QCOMPARE(m.sayi(), 2);
        QVERIFY(madde(m));
        QVERIFY(o.yerlesti());
        QCOMPARE(o.sozluk->acilisSayisi(u"tdv"_s, u"ihlas"_s), 2);   // anlık görüntü iki kez saymaz
        QCOMPARE(m.sayi(), 2);
        QVERIFY(sayi.size() >= 2);
        QCOMPARE(o.sozluk->acilisSayisi(u"kubbealti"_s, u"694355"_s), 0);
    }

    // Eski açılışın geç gelen cevabı yeni pencereyi ezmez, kapatılmış pencereyi açmaz (Android BuyukPencereTutucu).
    void gec_gelen_madde_cevabi_ezmez()
    {
        Ortam o;
        o.tdvGecikmesi = 600;
        QVERIFY(o.baslat());
        MaddeDenetleyici m(o.sozluk);
        m.ac(u"tdv"_s, u"ihlas"_s, false);
        m.ac(u"kubbealti"_s, u"694355"_s, false);
        QVERIFY(madde(m));
        QCOMPARE(m.site(), u"kubbealti"_s);
        QTest::qWait(900);
        QCOMPARE(m.site(), u"kubbealti"_s);
        QVERIFY(m.ogeler().isEmpty());
        QCOMPARE(m.anlamlar().size(), 4);
        m.ac(u"tdv"_s, u"ihlas"_s, false);
        m.kapat();
        QTest::qWait(900);
        QVERIFY(!m.acik());
        QCOMPARE(m.durum(), QString());
        QVERIFY(m.ogeler().isEmpty());
    }

    // Sözlük II: TDV metnindeki kelime iz bırakmaz (bakış, sözcük, sayı yazılmaz); küçük pencere yalnız Kubbealtı.
    void tdv_kelimesi_iz_birakmaz()
    {
        Ortam o;
        o.kokKipi = 1;
        QVERIFY(o.baslat());
        MaddeDenetleyici m(o.sozluk);
        m.ac(u"tdv"_s, u"ihlas"_s, true);
        QVERIFY(madde(m));
        QVERIFY(o.yerlesti());
        const int bakisOnce = o.bakSayisi.load();
        int oge = -1;
        for (int i = 0; i < m.ogeler().size() && oge < 0; ++i)
            if (m.ogeler().at(i).toMap().value(u"tur"_s).toString() == u"paragraf"_s)
                oge = i;
        QVERIFY(oge >= 0);
        const QString duz = m.ogeler().at(oge).toMap().value(u"duz"_s).toString();
        const int bas = int(duz.indexOf(u"ihlâs"_s));
        QVERIFY(bas > 0);
        QSignalSpy kucuk(&m, &MaddeDenetleyici::kucukPencereDegisti);
        // Kelime olmayan yer (boşluk): küçük pencere açılmaz.
        m.kelimeBak(oge, int(duz.indexOf(u' ')));
        QCOMPARE(kucuk.size(), 0);
        m.kelimeBak(99, 0);
        m.kelimeBak(oge, -1);
        QCOMPARE(kucuk.size(), 0);
        m.kelimeBak(oge, bas + 2);
        QCOMPARE(m.kucukPencere().value(u"acik"_s).toBool(), true);
        QCOMPARE(m.kucukPencere().value(u"durum"_s).toString(), u"araniyor"_s);
        QCOMPARE(m.kucukPencere().value(u"kelime"_s).toString(), u"ihlâs"_s);
        QVERIFY(QTest::qWaitFor([&m] { return m.kucukPencere().value(u"durum"_s).toString() == u"sonuc"_s; }, 10000));
        const QVariantList satirlar = m.kucukPencere().value(u"satirlar"_s).toList();
        QVERIFY(!satirlar.isEmpty());
        QCOMPARE(satirlar.first().toMap().value(u"tur"_s).toString(), u"kubbealti"_s);
        QCOMPARE(satirlar.first().toMap().value(u"etiket"_s).toString(), u"KUBBEALTI · İHLÂS"_s);
        for (const QVariant& s : satirlar)
            QVERIFY(s.toMap().value(u"tur"_s).toString() != u"tdv"_s);
        // İstek bağlamlı gitti.
        QCOMPARE(o.bakSayisi.load(), bakisOnce + 1);
        QJsonObject govde;
        for (const auto& i : o.sunucu.istekler())
            if (i.yol == "/v1/bak")
                govde = QJsonDocument::fromJson(i.govde).object();
        QCOMPARE(govde.value(u"kelime"_s).toString(), u"ihlâs"_s);
        QVERIFY(!govde.value(u"sol"_s).toString().isEmpty());
        // Kökü altına eklenir (üstteki satırlar aynı kalır).
        QVERIFY(QTest::qWaitFor([&m] {
            return m.kucukPencere().value(u"satirlar"_s).toList().last().toMap().value(u"etiket"_s).toString() == u"Kökü: ŞEFKAT"_s;
        }, 5000));
        QCOMPARE(m.kucukPencere().value(u"satirlar"_s).toList().first(satirlar.size()), satirlar);
        // İz yok: sözcük, bakış, not yazılmadı; sayılar değişmedi (iyimser ve anlık görüntüde).
        QTest::qWait(200);
        QVERIFY(o.yerlesti());
        QVERIFY(o.sozluk->ozet().sozcukler.isEmpty());
        QVERIFY(o.sozluk->ozet().bakislar.isEmpty());
        QCOMPARE(o.sozluk->acilisSayisi(u"tdv"_s, u"ihlas"_s), 1);
        QCOMPARE(o.sozluk->acilisSayisi(u"kubbealti"_s, u"694355"_s), 0);
        m.kucukPencereyiKapat();
        QCOMPARE(m.kucukPencere().value(u"acik"_s).toBool(), false);
        // Kubbealtı maddesinde kelimeye bakılmaz (yalnız TDV metni).
        m.ac(u"kubbealti"_s, u"694355"_s, false);
        QVERIFY(madde(m));
        const int kucukOnce = int(kucuk.size());
        m.kelimeBak(0, 2);
        QCOMPARE(int(kucuk.size()), kucukOnce);
    }
};

QTEST_MAIN(TstLugat)
#include "tst_lugat.moc"

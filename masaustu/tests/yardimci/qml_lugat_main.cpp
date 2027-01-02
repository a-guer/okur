#include "arayuz/AnytypeVekili.h"
#include "arayuz/IsaretVekili.h"
#include "arayuz/OkuyucuDenetleyici.h"
#include "arayuz/SozlukVekili.h"
#include "arayuz/VeriServisi.h"
#include "arayuz/VeriVekili.h"
#include "cekirdek/anytype/LugatKoleksiyonu.h"
#include "cekirdek/depo/Depo.h"
#include "cekirdek/depo/Hlc.h"
#include "cekirdek/dizgi/Dizgici.h"
#include "cekirdek/dizgi/YaziTipleri.h"
#include "cekirdek/isaret/IsaretBelgeleri.h"
#include "cekirdek/isaret/IsaretPlani.h"
#include "cekirdek/isaret/IsaretRenkleri.h"
#include "cekirdek/konum/Konum.h"
#include "cekirdek/sozluk/SozlukBelgeleri.h"
#include "cekirdek/sozluk/SozlukJson.h"
#include "yardimci/SahteHttpSunucusu.h"
#include "yardimci/SureOrtami.h"

#include <QClipboard>
#include <QCoreApplication>
#include <QDeadlineTimer>
#include <QFile>
#include <QGuiApplication>
#include <QInputMethodEvent>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMutex>
#include <QQmlEngine>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QTemporaryDir>
#include <QtQuickTest>

#include <atomic>
#include <memory>

// Lügat paneli ve büyük pencere QML sınaması (qml/tst_lugat.qml): gerçek okuma ekranı, gerçek VeriVekili
// ("kelam-veri", geçici dizin) ve SozlukVekili ("kelam-sozluk"); sözlük sunucusu SahteHttpSunucusu. Kurulum
// qml_test_main.cpp'deki gibi (Basic stil, yerel metin çizimi, uygulama yazı tipleri, sıfır ayar dosyası).
// QML'e KelamSinama.Sinama tekili verilir: sunucunun hata/gecikme anahtarları, dizgi sayacı, bağlantı sabitleme.
// Anytype (Aşama 2 Görev 9) motorsuz sürülür: kurulum, oturum, kelime iş durumları, salt okunur notlar ve Lügat'ın
// arşivde olması AnytypeVekili'nin sınama girişlerinden; QML'in çağrıları (kelimeCek…) kancayla kaydedilir.

using kelam::sinama::SahteHttpSunucusu;

namespace {

QByteArray fikstur(const QString& ad)
{
    QFile f(QStringLiteral(KELAM_DEPO_KOKU "/app/src/test/resources/sozluk/%1.json").arg(ad));
    if (!f.open(QIODevice::ReadOnly))
        qFatal("Fikstür yok: %s", qPrintable(f.fileName()));
    return f.readAll();
}

// ~200 KB'lık TDV maddesi (Review Focus): tdv-ihlas'ın gövdesi çoğaltılır (slug "buyuk").
// Uydurma, 1.500 paragraflık madde: her paragrafın numarası vardır, "altın" sözü 3., 700. ve 1400. paragraftadır.
QByteArray uzunMadde()
{
    QString govde;
    for (int i = 0; i < 1500; ++i) {
        govde += QStringLiteral("<p>Paragraf %1. Irmak akar, <i>taş</i> döner; kuşlar köprünün üstünden geçer ve akşam olur.%2 Sonra yine sabah gelir.</p>")
                     .arg(i).arg(i == 3 || i == 700 || i == 1400 ? QStringLiteral(" Burada altın parlar.") : QString());
    }
    const QJsonObject o{{QStringLiteral("slug"), QStringLiteral("uzun")}, {QStringLiteral("baslik"), QStringLiteral("UZUN")},
                        {QStringLiteral("tanim"), QStringLiteral("Uydurma madde.")}, {QStringLiteral("url"), QStringLiteral("https://ornek.invalid/uzun")},
                        {QStringLiteral("bolumler"), QJsonArray{QJsonObject{{QStringLiteral("sira"), 1}, {QStringLiteral("govde_html"), govde}}}}};
    return QJsonDocument(o).toJson(QJsonDocument::Compact);
}

QByteArray buyukMadde()
{
    QJsonObject o = QJsonDocument::fromJson(fikstur(QStringLiteral("tdv-ihlas"))).object();
    QJsonArray bolumler = o.value(QStringLiteral("bolumler")).toArray();
    QJsonObject b = bolumler.at(0).toObject();
    const QString govde = b.value(QStringLiteral("govde_html")).toString();
    QString buyuk;
    while (buyuk.toUtf8().size() < 200 * 1024)
        buyuk += govde;
    b.insert(QStringLiteral("govde_html"), buyuk);
    bolumler.replace(0, b);
    o.insert(QStringLiteral("bolumler"), bolumler);
    o.insert(QStringLiteral("slug"), QStringLiteral("buyuk"));
    o.insert(QStringLiteral("baslik"), QStringLiteral("BÜYÜK MADDE"));
    return QJsonDocument(o).toJson(QJsonDocument::Compact);
}

// Sunucu cevabının görünen metinleri (ozet, tanim, metin, giris) zengin metin etiketiyle başlar: panel ve büyük pencere
// bunları düz metin göstermeli (uzak resim yüklenmez).
const QString ZARARLI = QStringLiteral("<img src=\"http://127.0.0.1:9/x.png\"><b>x</b>");

QJsonValue zararliDeger(const QJsonValue& v, const QString& anahtar = {})
{
    if (v.isObject()) {
        QJsonObject o = v.toObject();
        for (auto it = o.begin(); it != o.end(); ++it)
            *it = zararliDeger(*it, it.key());
        return o;
    }
    if (v.isArray()) {
        QJsonArray a = v.toArray();
        for (qsizetype i = 0; i < a.size(); ++i)
            a.replace(i, zararliDeger(a.at(i), anahtar));
        return a;
    }
    static const QStringList alanlar{QStringLiteral("ozet"), QStringLiteral("tanim"), QStringLiteral("metin"),
                                     QStringLiteral("giris")};
    if (v.isString() && alanlar.contains(anahtar))
        return ZARARLI + v.toString();
    return v;
}

QByteArray zararli(const QByteArray& json)
{
    return QJsonDocument(zararliDeger(QJsonDocument::fromJson(json).object()).toObject()).toJson(QJsonDocument::Compact);
}

} // namespace

class LugatSinamasi : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool tdvHatasi READ tdvHatasi WRITE setTdvHatasi NOTIFY degisti)
    Q_PROPERTY(bool kubbealtiHatasi READ kubbealtiHatasi WRITE setKubbealtiHatasi NOTIFY degisti)
    Q_PROPERTY(bool bakHatasi READ bakHatasi WRITE setBakHatasi NOTIFY degisti)
    Q_PROPERTY(int bakGecikmesi READ bakGecikmesi WRITE setBakGecikmesi NOTIFY degisti)
    // Bak ve Kubbealtı cevaplarının metinleri zengin metin etiketli (ZARARLI).
    Q_PROPERTY(bool zararli READ zararliMi WRITE setZararli NOTIFY degisti)
    // Bu kelimeye bakınca bak-ilgili (ZAMAN; başka sözcük), ötekilere bak-ihlas (İHLÂS).
    Q_PROPERTY(QString ikinciKelime READ ikinciKelime WRITE setIkinciKelime NOTIFY degisti)
    // Söz öbeği (/v1/ifade): "" eski sunucu (404) | "yok" | "uygun" | "bilinmiyor" | "baska" | "esadli"; ifadeGecikmesi ms sonra.
    Q_PROPERTY(QString ifadeDurumu READ ifadeDurumu WRITE setIfadeDurumu NOTIFY degisti)
    Q_PROPERTY(int ifadeGecikmesi READ ifadeGecikmesi WRITE setIfadeGecikmesi NOTIFY degisti)
    // Her kelime tamlamanın parçası: üstte ZAMAN ("tamlama" adıyla), altında İHLÂS maddeli kelimeler ("|" ile ayrık adları).
    Q_PROPERTY(QString tamlama READ tamlama WRITE setTamlama NOTIFY degisti)
    Q_PROPERTY(QString altKelimeler MEMBER altKelimeler_ NOTIFY degisti)
    // Görev 9 düzeltme 3 (Y1): bu kelimeye bakınca sözlükte yok (bak-bos: Bulunamadı); "*" bütün kelimeler.
    Q_PROPERTY(QString bulunamayanKelime READ bulunamayanKelime WRITE setBulunamayanKelime NOTIFY degisti)
    // Sözlükte arama (/v1/oneri): "" iki uydurma sonuç (ÖRNEK, İHLÂS), "cok" yirmi sonuç, "yok" boş liste, "hata" 503; oneriGecikmesi ms sonra.
    Q_PROPERTY(QString oneriDurumu READ oneriDurumu WRITE setOneriDurumu NOTIFY degisti)
    Q_PROPERTY(int oneriGecikmesi READ oneriGecikmesi WRITE setOneriGecikmesi NOTIFY degisti)
    // TDV'de soru (/v1/tdv-sor): "" eski sunucu (sağlıkta alan yok, uç 404); "madde"|"baska"|"yok"|"kelime"|"sinir" ortak örnekler;
    // "emin-degil" tek yer, emin değil; "zehir" yapay zekânın sözünü taşıyan cevap; "hata" 503; "kaldirildi" sağlıkta var, uç 404.
    Q_PROPERTY(bool soruGenel MEMBER soruGenel_ NOTIFY degisti)   // sunucu maddesiz soruyu da biliyor (soruDurumu doluyken)
    Q_PROPERTY(QString soruDurumu READ soruDurumu WRITE setSoruDurumu NOTIFY degisti)
    Q_PROPERTY(int soruGecikmesi READ soruGecikmesi WRITE setSoruGecikmesi NOTIFY degisti)
    Q_PROPERTY(bool kesinti READ kesinti WRITE setKesinti NOTIFY degisti)   // ağ yok: sağlık ve öneri cevapsız
    // Kök (/v1/kok): "" eski sunucu (404), "acik" | "zincir" | "kapali" | "bos"; kokGecikmesi ms sonra.
    Q_PROPERTY(QString kokDurumu READ kokDurumu WRITE setKokDurumu NOTIFY degisti)
    Q_PROPERTY(int kokGecikmesi READ kokGecikmesi WRITE setKokGecikmesi NOTIFY degisti)

public:
    LugatSinamasi()
        : buyuk_(buyukMadde()),
          uzun_(uzunMadde()),
          soruMaddesi_(fikstur(QStringLiteral("tdv-soru-maddesi"))),
          ihlasBak_(fikstur(QStringLiteral("bak-ihlas"))),
          ilgiliBak_(fikstur(QStringLiteral("bak-ilgili"))),
          bosBak_(fikstur(QStringLiteral("bak-bos"))),
          ihlasTdv_(fikstur(QStringLiteral("tdv-ihlas"))),
          ihlasKub_(fikstur(QStringLiteral("kubbealti-694355"))),
          sunucu_(std::make_unique<SahteHttpSunucusu>([this](const SahteHttpSunucusu::Istek& i) { return isle(i); }))
    {
    }

    bool tdvHatasi() const { return tdvHatasi_.load(); }
    void setTdvHatasi(bool h) { tdvHatasi_ = h; emit degisti(); }
    bool kubbealtiHatasi() const { return kubbealtiHatasi_.load(); }
    void setKubbealtiHatasi(bool h) { kubbealtiHatasi_ = h; emit degisti(); }
    bool bakHatasi() const { return bakHatasi_.load(); }
    void setBakHatasi(bool h) { bakHatasi_ = h; emit degisti(); }
    bool zararliMi() const { return zararli_.load(); }
    void setZararli(bool z) { zararli_ = z; emit degisti(); }
    int bakGecikmesi() const { return bakGecikmesi_.load(); }
    void setBakGecikmesi(int ms) { bakGecikmesi_ = ms; emit degisti(); }
    QString kokDurumu() const
    {
        QMutexLocker k(&kilit_);
        return kokDurumu_;
    }
    void setKokDurumu(const QString& d)
    {
        {
            QMutexLocker k(&kilit_);
            kokDurumu_ = d;
        }
        emit degisti();
    }
    QString soruDurumu() const
    {
        QMutexLocker k(&kilit_);
        return soruDurumu_;
    }
    void setSoruDurumu(const QString& d)
    {
        {
            QMutexLocker k(&kilit_);
            soruDurumu_ = d;
        }
        emit degisti();
    }
    int soruGecikmesi() const { return soruGecikmesi_.load(); }
    void setSoruGecikmesi(int ms) { soruGecikmesi_ = ms; emit degisti(); }
    // Son sorunun gövdesi.
    Q_INVOKABLE QVariantMap sonSoru() const
    {
        QVariantMap son;
        for (const auto& i : sunucu_->istekler())
            if (i.yol == "/v1/tdv-sor")
                son = QJsonDocument::fromJson(i.govde).object().toVariantMap();
        return son;
    }
    bool kesinti() const { return kesinti_.load(); }
    void setKesinti(bool k) { kesinti_ = k; emit degisti(); }
    QString oneriDurumu() const
    {
        QMutexLocker k(&kilit_);
        return oneriDurumu_;
    }
    void setOneriDurumu(const QString& d)
    {
        {
            QMutexLocker k(&kilit_);
            oneriDurumu_ = d;
        }
        emit degisti();
    }
    int oneriGecikmesi() const { return oneriGecikmesi_.load(); }
    void setOneriGecikmesi(int ms) { oneriGecikmesi_ = ms; emit degisti(); }
    int kokGecikmesi() const { return kokGecikmesi_.load(); }
    void setKokGecikmesi(int ms) { kokGecikmesi_ = ms; emit degisti(); }
    QString ikinciKelime() const
    {
        QMutexLocker k(&kilit_);
        return ikinciKelime_;
    }
    QString bulunamayanKelime() const
    {
        QMutexLocker k(&kilit_);
        return bulunamayanKelime_;
    }
    void setBulunamayanKelime(const QString& k)
    {
        {
            QMutexLocker kl(&kilit_);
            bulunamayanKelime_ = k;
        }
        emit degisti();
    }
    QString ifadeDurumu() const
    {
        QMutexLocker k(&kilit_);
        return ifadeDurumu_;
    }
    void setIfadeDurumu(const QString& d)
    {
        {
            QMutexLocker kl(&kilit_);
            ifadeDurumu_ = d;
        }
        emit degisti();
    }
    QString tamlama() const
    {
        QMutexLocker k(&kilit_);
        return tamlama_;
    }
    void setTamlama(const QString& t)
    {
        {
            QMutexLocker kl(&kilit_);
            tamlama_ = t;
        }
        emit degisti();
    }
    int ifadeGecikmesi() const { return ifadeGecikmesi_.load(); }
    void setIfadeGecikmesi(int ms)
    {
        ifadeGecikmesi_ = ms;
        emit degisti();
    }
    void setIkinciKelime(const QString& k)
    {
        {
            QMutexLocker kl(&kilit_);
            ikinciKelime_ = k;
        }
        emit degisti();
    }

    // Her sınamadan önce: anahtarlar sıfırlanır; veri ve sözlük iş parçacıkları yeni boş dizinlerle yeniden başlar
    // (sözlük önbelleği, sözcükler ve sayılar önceki sınamadan kalmaz).
    Q_INVOKABLE void sifirla()
    {
        tdvHatasi_ = false;
        kubbealtiHatasi_ = false;
        bakHatasi_ = false;
        kesinti_ = false;
        bakGecikmesi_ = 0;
        zararli_ = false;
        setOneriDurumu({});
        setOneriGecikmesi(0);
        setSoruDurumu({});
        soruGenel_ = false;
        setSoruGecikmesi(0);
        setKokDurumu({});
        setKokGecikmesi(0);
        setIkinciKelime({});
        setBulunamayanKelime({});
        setIfadeDurumu({});
        setTamlama({});
        altKelimeler_.clear();
        setIfadeGecikmesi(0);
        baglantiKaldir(false);
        anytypeSifirla();
        kelam::SozlukVekili::ornek()->durdur();
        kelam::VeriVekili::ornek()->durdur();
        baslat();
    }
    // Okuma süreleri (kayıt planı Görev 10): boş kayıtla ölçüm başlar; saati sureGec ilerletir. Ekran süreleri kurulurken
    // SureIzleyici::ornek()'e bağlandığından izleyici süreç boyunca aynıdır, sınama başına hesabı ayrıdır.
    Q_INVOKABLE void sureBaslat(QQuickWindow* pencere)
    {
        sure_.izleyici.pencereyiIzle(pencere);
        sure_.izleyici.izinDegisti(QStringLiteral("KK-%1").arg(++sureHesabi_), true);
    }
    Q_INVOKABLE void sureBitir() { sure_.izleyici.izinDegisti({}, false); }
    Q_INVOKABLE void sureGec(int saniye) { sure_.saniye(saniye); }
    // Biten görünümler: {"madde:<kimlik>" ya da "<kitap>/<bölüm>/<sayfa>": saniye, "kez:<kimlik>": bakış sayısı}.
    Q_INVOKABLE QVariantMap sureler()
    {
        QVariantMap l;
        const auto k = sure_.kayit(QStringLiteral("KK-%1").arg(sureHesabi_));
        for (auto it = k.sayfalar.cbegin(); it != k.sayfalar.cend(); ++it)
            l.insert(it.key(), it->first / 1000.0);
        for (auto it = k.maddeler.cbegin(); it != k.maddeler.cend(); ++it) {
            l.insert(QStringLiteral("madde:") + it.key(), it->first / 1000.0);
            l.insert(QStringLiteral("kez:") + it.key(), it->second);
        }
        return l;
    }
    void sureKur() { kelam::SureIzleyici::ornekAyarla(&sure_.izleyici); }
    Q_INVOKABLE double dizmeSayaci() const { return double(kelam::Dizgici::dizmeSayaci()); }
    // Bütün iş parçacıkları (okuyucu havuzda dizer): yeniden dizgi oldu mu.
    Q_INVOKABLE double toplamDizmeSayaci() const { return double(kelam::Dizgici::toplamDizmeSayaci()); }
    // Okuyucunun bekleyen işi kalmadı: açılış, bölüm yükleme/komşu ön yüklemesi, ertelenmiş yeniden dizgi ve arka
    // plandaki sayfa sayımı (o da dizer; toplam sayaca girer). "Yeniden dizgi yok" denetimleri sayacı bundan sonra
    // okur (süre sezgisi yavaş CI'da ön yüklemenin aralarında erken dönüyordu).
    Q_INVOKABLE bool okuyucuBosta(QObject* okuyucu) const
    {
        const auto* d = qobject_cast<const kelam::OkuyucuDenetleyici*>(okuyucu);
        if (!d)
            qFatal("okuyucuBosta: OkuyucuDenetleyici değil");
        return d->bosta(true);
    }
    // İşaret sınaması (qml/tst_isaret.qml): kitabın görünen işaretleri (iyimser dahil) ve pano.
    Q_INVOKABLE QVariantList isaretler(const QString& kitap) const
    {
        QVariantList l;
        for (const kelam::Isaret& i : kelam::IsaretVekili::ornek()->kitapIsaretleri(kitap))
            l << QVariantMap{{QStringLiteral("anahtar"), i.anahtar}, {QStringLiteral("tur"), i.tur},
                             {QStringLiteral("renk"), i.renk},       {QStringLiteral("not"), i.notMetni},
                             {QStringLiteral("bas"), i.bas},         {QStringLiteral("son"), i.son},
                             {QStringLiteral("secili"), i.secili}};
        return l;
    }
    // Eşitlemeyle gelmiş gibi işaret (okuyucunun yüklü bölümünde; tur "section": bölüm notu); anahtarı döner, yüklü
    // değilse boş. Görev 9 düzeltme turu 3.
    Q_INVOKABLE QString isaretYaz(QObject* okuyucu, int bolum, int bas, int son, const QString& tur, const QString& notMetni)
    {
        const auto* d = qobject_cast<const kelam::OkuyucuDenetleyici*>(okuyucu);
        const kelam::OkunanBolumP v = d ? d->okunanBolum(bolum) : nullptr;
        if (!v)
            return {};
        const kelam::Bolum& b = *v->bolum;
        kelam::Isaret i;
        i.anahtar = kelam::yeniAnahtar();
        i.kitap = d->kitap();
        i.bolum = bolum;
        i.bas = bas;
        i.son = son;
        if (tur == kelam::TUR_BOLUM) {
            i.basKonum = kelam::konum::olustur(b, bas, kelam::konum::sayfaSirasi(b, bas), int(b.sayfalar.size()));
            i.sonKonum = i.basKonum;
            i.renk = kelam::BOLUM_NOTU_RENGI;
        } else {
            i.secili = b.metin.mid(bas, son - bas);
            const auto [bk, sk] = kelam::vurguKonumlari(b.metin, bas, son, i.secili, kelam::konum::href(bolum));
            i.basKonum = bk;
            i.sonKonum = sk;
            i.renk = kelam::renkBasvurusu(0, tur);
        }
        i.notMetni = notMetni;
        i.tur = tur;
        i.olusturma = i.guncelleme = QDateTime::currentMSecsSinceEpoch();
        kelam::IsaretPlani p;
        p.eklenen << i;
        kelam::IsaretVekili::ornek()->planUygula(p);
        return i.anahtar;
    }
    // Var olan işaretin notu başka cihazda değişmiş gibi (eşitleme): yalnız not metni yazılır.
    Q_INVOKABLE bool isaretNotuDegistir(const QString& kitap, const QString& anahtar, const QString& metin)
    {
        for (kelam::Isaret i : kelam::IsaretVekili::ornek()->kitapIsaretleri(kitap)) {
            if (i.anahtar != anahtar)
                continue;
            i.notMetni = metin;
            i.guncelleme = QDateTime::currentMSecsSinceEpoch();
            kelam::IsaretPlani p;
            p.guncellenen << i;
            kelam::IsaretVekili::ornek()->planUygula(p);
            return true;
        }
        return false;
    }
    // keyClick'in yazamadığı harfler (Türkçe, şapkalı): klavyeden gelmiş gibi odaktaki pencereye.
    Q_INVOKABLE void harfYaz(const QString& metin)
    {
        for (const QChar h : metin)
            for (const auto tur : {QEvent::KeyPress, QEvent::KeyRelease}) {
                QKeyEvent olay(tur, Qt::Key_unknown, Qt::NoModifier, QString(h));
                QCoreApplication::sendEvent(QGuiApplication::focusWindow(), &olay);
            }
    }
    // Giriş yöntemi (ölü tuş, IBus): bitmemiş yazı ve kesinleşen yazı.
    Q_INVOKABLE void girisYontemi(const QString& bitmemis, const QString& kesin)
    {
        QInputMethodEvent olay(bitmemis, {});
        olay.setCommitString(kesin);
        if (QGuiApplication::focusObject())
            QCoreApplication::sendEvent(QGuiApplication::focusObject(), &olay);
    }
    Q_INVOKABLE QString pano() const { return QGuiApplication::clipboard()->text(); }
    Q_INVOKABLE void panoyaYaz(const QString& metin) const { QGuiApplication::clipboard()->setText(metin); }
    // Eski sürümün İHLÂS'a kaydettiği öbek ve kullanıcının ona notu.
    Q_INVOKABLE void obekNotuYaz(const QString& obek, const QString& metin)
    {
        kelam::BakisYeri yer;
        yer.kitapId = QStringLiteral("herkul:risale:sozler");
        yer.cevreMetin = obek;
        const kelam::BakSonucu s = kelam::sozluk_json::bak(ihlasBak_);
        auto* v = kelam::SozlukVekili::ornek();
        v->bakisKaydet(s, obek, yer);
        v->notKaydet(kelam::sozcukAnahtari(s.tdv ? s.tdv->id : QString(), s.kubbealti ? s.kubbealti->id : QString()), {}, metin);
    }
    // Masaüstünde olmayan kitapta (eşitlemeyle telefondan gelmiş gibi) İHLÂS bakışı.
    Q_INVOKABLE void yabanciKitaptaBakis()
    {
        kelam::BakisYeri yer;
        yer.kitapId = QStringLiteral("telefon:yok:kitap");
        yer.bolum = 2;
        yer.konum = 10;
        yer.cevreMetin = QStringLiteral("önce ihlâs sonra");
        kelam::SozlukVekili::ornek()->bakisKaydet(kelam::sozluk_json::bak(ihlasBak_), QStringLiteral("ihlâs"), yer);
    }
    Q_INVOKABLE void baglantiSabitle(int durum) { kelam::SozlukVekili::ornek()->baglantiSabitle(durum); }
    // Bağlantı dosyası yok (masaüstü 6): KELAM_SUNUCU kaldırılır (ayar dosyasında bağlantı yok) ve baglantiDegisti
    // yayılır → VeriVekili.baglantiVar false. false: eski adres geri konur (içe aktarma gibi baglantiDegisti).
    // Sözlük adresi sahte sunucuya bağlı kalır (adresAyarla).
    Q_INVOKABLE void baglantiKaldir(bool kaldir)
    {
        if (kaldir) {
            if (sunucuOrtami_.isEmpty())
                sunucuOrtami_ = qgetenv("KELAM_SUNUCU");
            qunsetenv("KELAM_SUNUCU");
        } else if (!sunucuOrtami_.isEmpty()) {
            qputenv("KELAM_SUNUCU", sunucuOrtami_);
            sunucuOrtami_.clear();
        } else {
            return;
        }
        kelam::VeriVekili::ornek()->baglantiYenile();
    }
    // Yolu yolBasi ile başlayan istek sayısı.
    Q_INVOKABLE int istekSayisi(const QString& yolBasi) const
    {
        int n = 0;
        for (const SahteHttpSunucusu::Istek& i : sunucu_->istekler())
            n += i.yol.startsWith(yolBasi.toUtf8());
        return n;
    }

    // Görev 9 düzeltme 3 (m1): sözcüğün kaydı veri iş parçacığında sessizce silinir (başka cihazdan silinmiş, GUI'nin özeti
    // henüz bayat): görünen özet değişmez, o sözcüğe not yazımı SozlukYazici'de reddedilir.
    Q_INVOKABLE void sozcuguSessizSil(const QString& sozcuk)
    {
        kelam::VeriServisi* s = kelam::VeriVekili::ornek()->servis();
        QMetaObject::invokeMethod(s, [s, sozcuk] {
            s->depo()->yerelSil(kelam::sozluk_ns::SOZCUK, sozcuk, s->hlc()->damga());
        }, Qt::BlockingQueuedConnection);
    }
    // Görev 9 düzeltme 3 (m3): Okur bir hesaba bağlanır (veri iş parçacığında; GUI bu turda duymaz). İlk bağlanışta veri
    // silinmez; başka hesapta önceki hesabın verisi silinir. korunan: yeni hesapta da aynı sözcük varmış gibi (eşitlemeyle
    // gelmiş) sözcük kaydı silmeden sonra yeniden yazılır.
    Q_INVOKABLE void hesapDegistir(const QString& hesap, const QString& korunan)
    {
        kelam::VeriServisi* s = kelam::VeriVekili::ornek()->servis();
        QMetaObject::invokeMethod(s, [s, hesap, korunan] {
            const std::optional<kelam::Kayit> k = korunan.isEmpty()
                ? std::nullopt : s->depo()->kayit(kelam::sozluk_ns::SOZCUK, korunan);
            s->kimlikAyarla(QUrl(QStringLiteral("http://127.0.0.1:9/")), QStringLiteral("t"), hesap);
            if (k && k->doc && !k->silindi)
                s->depo()->yerelYaz(kelam::sozluk_ns::SOZCUK, korunan, *k->doc, s->hlc()->damga());
        }, Qt::BlockingQueuedConnection);
    }

    // ---- Anytype (motorsuz) ----
    // kurulu: Anytype kurulmuş ve hazır gibi; false: kurulmamış.
    Q_INVOKABLE void anytypeKur(bool kurulu)
    {
        using V = kelam::AnytypeVekili;
        V::ornek()->sinamaDurumu(kurulu ? V::Hazir : V::Kurulmamis, kurulu, true, QString());
    }
    Q_INVOKABLE void anytypeKelimeDurumu(const QString& anahtar, const QString& durum)
    {
        kelam::AnytypeVekili::ornek()->sinamaKelimeDurumu(anahtar, durum);
    }
    Q_INVOKABLE void anytypeSaltOkunur(const QStringList& notlar)
    {
        kelam::AnytypeVekili::ornek()->sinamaKelimeSaltOkunur(notlar);
    }
    Q_INVOKABLE void anytypeOturum(const QString& durum, const QString& ad)
    {
        kelam::AnytypeVekili::ornek()->sinamaOturum(durum, ad);
    }
    Q_INVOKABLE void anytypeLugatArsivde(bool arsivde)
    {
        kelam::AnytypeVekili::ornek()->sinamaCiftUyarilari(arsivde ? QStringList{kelam::anytype::LugatKoleksiyonu::ARSIVDE_UYARISI}
                                                                    : QStringList{});
    }
    // Görev 4 I-1: kelime şeması alanın eşitlenmesini uzun bekliyor (AnytypeVekili.kelimeBeklemesi).
    Q_INVOKABLE void anytypeKelimeBeklemesi(bool bekliyor) { kelam::AnytypeVekili::ornek()->sinamaKelimeBeklemesi(bekliyor); }
    // QML'in AnytypeVekili çağrıları: "ad:argüman" (ör. "kelimeCek:ihlas").
    Q_INVOKABLE QStringList anytypeCagrilari() const { return cagrilar_; }
    void anytypeSifirla()
    {
        kelam::AnytypeVekili* v = kelam::AnytypeVekili::ornek();
        v->sinamaKancasi([this](const QString& ad, const QString& arguman) { cagrilar_ << ad + u':' + arguman; });
        v->sinamaOturum(QStringLiteral("serbest"), QString());
        anytypeKur(false);
        v->sinamaKelimeDurumlariniSil();
        v->sinamaKelimeSaltOkunur({});
        v->sinamaCiftUyarilari({});
        v->sinamaKelimeBeklemesi(false);
        cagrilar_.clear();
    }

    // Veri ve sözlük iş parçacıkları (geçici dizinlerde; sözlük sunucusu sahte).
    void baslat()
    {
        kelam::VeriVekili* veri = kelam::VeriVekili::ornek();
        kelam::SozlukVekili* sozluk = kelam::SozlukVekili::ornek();
        veriDizini_ = std::make_unique<QTemporaryDir>();
        sozlukDizini_ = std::make_unique<QTemporaryDir>();
        veri->baslat(veriDizini_->path());
        const QDeadlineTimer son(10000);
        while (!veri->hazir() && !son.hasExpired())
            QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
        if (!veri->hazir())
            qFatal("Veri iş parçacığı hazır olmadı");
        const QUrl adres = sunucu_->adres();
        sozluk->adresAyarla([adres] { return adres; });
        sozluk->baslat(sozlukDizini_->path());
    }

    void durdur()
    {
        kelam::SozlukVekili::ornek()->durdur();
        kelam::SozlukVekili::ornek()->adresAyarla({});
        kelam::VeriVekili::ornek()->durdur();
        sunucu_.reset();
    }

signals:
    void degisti();

private:
    QByteArray sunucuOrtami_;   // baglantiKaldir(true) öncesi KELAM_SUNUCU
    QStringList cagrilar_;      // anytypeCagrilari
    SahteHttpSunucusu::Yanit isle(const SahteHttpSunucusu::Istek& i)
    {
        const QString soru = soruDurumu();
        if (kesinti_.load() && (i.yol == "/v1/saglik" || i.yol.startsWith("/v1/oneri")))
            return {503, "{}"};
        if (i.yol == "/v1/saglik" && !soru.isEmpty() && soruGenel_)
            return {200, R"({"durum":"tamam","kayitsiz":true,"tdv_sor":true,"tdv_sor_genel":true})"};
        if (i.yol == "/v1/saglik")
            return {200, soru.isEmpty() ? R"({"durum":"tamam"})" : R"({"durum":"tamam","kayitsiz":true,"tdv_sor":true})"};
        if (i.yol == "/v1/tdv-sor") {
            SahteHttpSunucusu::Yanit y{200, {}};
            if (soru == QLatin1String("hata"))
                y = {503, "{}"};
            else if (soru.isEmpty() || soru == QLatin1String("kaldirildi"))
                y = {404, "{}"};
            else if (soru == QLatin1String("emin-degil"))
                y.govde = R"({"durum":"madde","emin":false,"yontem":"yz","neden":null,"yerler":[{"slug":"degirmenci","baslik":"DEĞİRMENCİ","sira":3,"bolum_basligi":"Değirmenin İşleyişi","ara_baslik":null,"paragraf":0,"alinti":"Seçim günü taş yeniden bilenir."}]})";
            else if (soru == QLatin1String("zehir"))
                y.govde = R"({"durum":"madde","emin":true,"yontem":"yz","neden":"YAPAYZEKASOZU","cevap":"YAPAYZEKASOZU","ileti":"YAPAYZEKASOZU","yerler":[{"slug":"degirmenci","baslik":"DEĞİRMENCİ","sira":3,"bolum_basligi":"YAPAYZEKASOZU","ara_baslik":"YAPAYZEKASOZU","paragraf":0,"alinti":"YAPAYZEKASOZU maddede olmayan cümle.","aciklama":"YAPAYZEKASOZU"}]})";
            else
                y.govde = fikstur(QStringLiteral("tdv-sor-") + soru);
            y.gecikmeMs = soruGecikmesi_.load();
            return y;
        }
        if (i.yol == "/v1/ifade" && !ifadeDurumu().isEmpty()) {
            if (bakHatasi_.load())
                return {503, "{}"};
            if (ifadeDurumu() == QLatin1String("esadli"))   // aynı adlı iki madde; ikincisi gerçek kaydın (ZAMAN) numarası
                return {200, R"({"durum":"madde","kubbealti":{"id":"1","baslik":"UYDURMA","anlamlar":[{"sira":1,"metin":"Uydurma"}],"emin":false},"digerleri":{"tdv":[],"kubbealti":[{"id":"742896","baslik":"UYDURMA","ayirt":"<i>ikinci</i> madde"}]}})"};
            SahteHttpSunucusu::Yanit y{200, R"({"durum":"yok"})"};
            if (ifadeDurumu() != QLatin1String("yok"))
                y.govde = QByteArray(R"({"durum":"madde","kubbealti":{"id":"742896","baslik":"<i>ZAMÂN-I</i> UYDURMA","anlamlar":[{"sira":1,"metin":"Bir"},{"sira":2,"metin":"İki"}],"emin":true,"anlam_sira":2,"yonlendiren":"<i>Zamân</i>","uyum":"UYUM"}})")
                              .replace("UYUM", ifadeDurumu().toUtf8());
            y.gecikmeMs = ifadeGecikmesi_.load();
            return y;
        }
        if (i.yol == "/v1/bak") {
            if (bakHatasi_.load()) {
                SahteHttpSunucusu::Yanit y{503, "{}"};
                y.gecikmeMs = bakGecikmesi_.load();
                return y;
            }
            const QString kelime =
                QJsonDocument::fromJson(i.govde).object().value(QStringLiteral("kelime")).toString();
            if (const QString t = tamlama(); !t.isEmpty()) {
                QJsonObject o = QJsonDocument::fromJson(ilgiliBak_).object();
                const QJsonObject ihlas = QJsonDocument::fromJson(ihlasBak_).object();
                QJsonObject tdv = ihlas.value(QStringLiteral("tdv")).toObject();   // yazısı başka maddede
                tdv.insert(QStringLiteral("yonlendirdigi"), QJsonObject{{QStringLiteral("id"), QStringLiteral("buyuk")}, {QStringLiteral("baslik"), QStringLiteral("el-BÜYÜK")}});
                o.insert(QStringLiteral("kelime"), kelime);
                o.insert(QStringLiteral("ifade"), t);
                QJsonArray l;
                for (const QString& soz : altKelimeler_.split(u'|', Qt::SkipEmptyParts))
                    l << QJsonObject{{QStringLiteral("soz"), soz},
                                     {QStringLiteral("tdv"), tdv},
                                     {QStringLiteral("kubbealti"), ihlas.value(QStringLiteral("kubbealti"))}};
                o.insert(QStringLiteral("kelime_maddeleri"), l);
                return {200, QJsonDocument(o).toJson(QJsonDocument::Compact)};
            }
            const QString bulunamayan = bulunamayanKelime();
            const bool yok = bulunamayan == QLatin1String("*") || (!kelime.isEmpty() && kelime == bulunamayan);
            const QByteArray& govde = yok                                            ? bosBak_
                                    : !kelime.isEmpty() && kelime == ikinciKelime() ? ilgiliBak_
                                                                                    : ihlasBak_;
            SahteHttpSunucusu::Yanit y{200, zararli_.load() ? zararli(govde) : govde};
            y.gecikmeMs = bakGecikmesi_.load();
            return y;
        }
        if (i.yol.startsWith("/v1/oneri?q=")) {
            SahteHttpSunucusu::Yanit y{200, R"([{"kaynak":"kubbealti","id":"102","baslik":"ÖRNEK"},{"kaynak":"tdv","id":"ihlas","baslik":"İHLÂS"}])"};
            if (oneriDurumu() == QLatin1String("yok"))
                y.govde = "[]";
            else if (oneriDurumu() == QLatin1String("hata"))
                y = {503, "{}"};
            else if (oneriDurumu() == QLatin1String("cok")) {
                QJsonArray l;
                for (int n = 1; n <= 20; ++n)
                    l << QJsonObject{{QStringLiteral("kaynak"), n % 3 ? QStringLiteral("kubbealti") : QStringLiteral("tdv")},
                                     {QStringLiteral("id"), QString::number(n)}, {QStringLiteral("baslik"), QStringLiteral("ÖRNEK %1").arg(n)}};
                y.govde = QJsonDocument(l).toJson(QJsonDocument::Compact);
            }
            y.gecikmeMs = oneriGecikmesi_.load();
            return y;
        }
        if (i.yol.startsWith("/v1/kok/") && !kokDurumu().isEmpty()) {
            // Kökün kökü sorulunca yok (kökün maddesi pencerede tek başına durur).
            SahteHttpSunucusu::Yanit y{200, i.yol == "/v1/kok/694355" ? fikstur(QStringLiteral("kok-") + kokDurumu()) : R"({"kokler":[]})"};
            y.gecikmeMs = kokGecikmesi_.load();
            return y;
        }
        if (i.yol == "/v1/kubbealti/102")
            return {200, R"({"id":"102","baslik":"ŞEFKAT","anlamlar":[{"sira":1,"metin":"Uydurma kök anlamı"}]})"};
        if (i.yol == "/v1/tdv/ihlas")
            return tdvHatasi_.load() ? SahteHttpSunucusu::Yanit{503, "{}"} : SahteHttpSunucusu::Yanit{200, ihlasTdv_};
        if (i.yol == "/v1/tdv/buyuk")
            return {200, buyuk_};
        if (i.yol == "/v1/tdv/uzun")
            return {200, uzun_};
        if (i.yol == "/v1/tdv/degirmenci")
            return {200, soruMaddesi_};
        if (i.yol == "/v1/tdv/degirmen") {
            QJsonObject o = QJsonDocument::fromJson(soruMaddesi_).object();
            o.insert(QStringLiteral("slug"), QStringLiteral("degirmen"));
            o.insert(QStringLiteral("baslik"), QStringLiteral("DEĞİRMEN"));
            return {200, QJsonDocument(o).toJson(QJsonDocument::Compact)};
        }
        if (i.yol == "/v1/tdv/ornek-irmak")
            return {200, R"({"slug":"ornek-irmak","baslik":"IRMAK","tanim":"Uydurma akarsu.","url":"","bolumler":[{"sira":1,"govde_html":"<p>Irmağın kıyısında üç değirmen vardır.</p><p>Suyu kışın bulanır.</p><p>Irmak kıyısında oturanlar değirmencilerini kendileri seçer.</p>"}]})"};
        if (i.yol == "/v1/tdv/ornek-kaynakca")
            return {200, R"({"slug":"ornek-kaynakca","baslik":"KAYNAKÇA","tanim":"Uydurma liste.","url":"","bolumler":[{"sira":1,"govde_html":"<p>Uydurma gövde.</p>","bibliyografya_html":"<p>Uydurma kaynak, s. 1.</p>"}]})"};
        if (i.yol == "/v1/tdv/ornek-tasci")
            return {200, R"({"slug":"ornek-tasci","baslik":"TAŞÇI","tanim":"Uydurma usta.","url":"","bolumler":[{"sira":1,"govde_html":"<p>Taş yontar.</p>"},{"sira":2,"baslik":"Görevleri","govde_html":"<p>Taşçı, seçim gününde değirmencinin yanında durur.</p>"}]})"};
        if (i.yol == "/v1/kubbealti/694355")
            return kubbealtiHatasi_.load() ? SahteHttpSunucusu::Yanit{503, "{}"}
                                           : SahteHttpSunucusu::Yanit{200, zararli_.load() ? zararli(ihlasKub_) : ihlasKub_};
        return {404, "{}"};
    }

    const QByteArray buyuk_, uzun_, soruMaddesi_, ihlasBak_, ilgiliBak_, bosBak_, ihlasTdv_, ihlasKub_;
    bool soruGenel_ = false;   // bakıştan önce ayarlanır
    std::atomic<bool> tdvHatasi_{false}, kubbealtiHatasi_{false}, bakHatasi_{false}, zararli_{false}, kesinti_{false};
    std::atomic<int> bakGecikmesi_{0}, ifadeGecikmesi_{0}, kokGecikmesi_{0}, oneriGecikmesi_{0}, soruGecikmesi_{0};
    mutable QMutex kilit_;
    QString ikinciKelime_;
    QString bulunamayanKelime_;
    QString ifadeDurumu_, tamlama_, kokDurumu_, oneriDurumu_, soruDurumu_;
    QString altKelimeler_;   // bakıştan önce ayarlanır
    std::unique_ptr<QTemporaryDir> veriDizini_, sozlukDizini_;
    std::unique_ptr<SahteHttpSunucusu> sunucu_;
    kelam::sinama::SureOrtami sure_;
    int sureHesabi_ = 0;
};

class Kurulum : public QObject {
    Q_OBJECT
public slots:
    void applicationAvailable()
    {
        QQuickStyle::setStyle(QStringLiteral("Basic"));
        QQuickWindow::setTextRenderType(QQuickWindow::NativeTextRendering);
        const QString ayar = qEnvironmentVariable("KELAM_AYAR_DOSYASI");
        if (!ayar.isEmpty())
            QFile::remove(ayar);
        if (!kelam::YaziTipleri::yukle())
            qFatal("Yazı tipleri yüklenemedi");
        sinama_ = new LugatSinamasi;
        sinama_->sureKur();
        sinama_->baslat();
        sinama_->anytypeSifirla();
        qmlRegisterSingletonInstance("KelamSinama", 1, 0, "Sinama", sinama_);
    }
    void cleanupTestCase()
    {
        if (sinama_)
            sinama_->durdur();
    }

private:
    LugatSinamasi* sinama_ = nullptr;   // QML tekili; süreç sonuna dek yaşar
};

QUICK_TEST_MAIN_WITH_SETUP(kelamlugat, Kurulum)
#include "qml_lugat_main.moc"

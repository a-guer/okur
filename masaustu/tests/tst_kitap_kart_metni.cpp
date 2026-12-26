// Kitaplarım kartının durum satırı (kitap ekleme Aşama 3, Görev 13): ortak fikstür
// (app/src/test/resources/kitaplarim/kart-metinleri.json; Android KartMetniTest aynı dosyayı okur), kartın hata rengi ve
// açılıp açılmayacağı, başlık/yazar düzenleme alanının kuralı (sunucunun `Kitaplik._bilgi_metni`'si; beklenen değerler
// Android BilgiMetniTest'teki gibi o işlevle hesaplandı).

#include <QtTest>

#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

#include "cekirdek/kitaplarim/BilgiMetni.h"
#include "cekirdek/kitaplarim/GrupKitaplari.h"
#include "cekirdek/kitaplarim/KartMetni.h"
#include "cekirdek/kitaplarim/KitapMetinleri.h"
#include "cekirdek/kitaplarim/YalnizBuradaMetinleri.h"

using namespace kelam;
using namespace Qt::StringLiterals;

namespace M = kelam::KitapMetinleri;

namespace {

const QString KIMLIK = u"u-0123456789abcdef0123456789abcdef"_s;

QJsonArray fiksturOgeleri()
{
    QFile f(qEnvironmentVariable("KELAM_DEPO_KOKU") + u"/app/src/test/resources/kitaplarim/kart-metinleri.json"_s);
    if (!f.open(QIODevice::ReadOnly))
        return {};
    return QJsonDocument::fromJson(f.readAll()).object().value(u"ogeler").toArray();
}

KitaplarimOgesi fiksturOgesi(const QJsonObject& o)
{
    KitaplarimOgesi k;
    k.kayit = KitaplarimKaydi::coz(o.value(u"kimlik").toString(), o.value(u"kayit").toObject()).value();
    k.yerelDurum = o.value(u"yerelDurum").toString();
    k.oran = o.value(u"oran").toDouble();
    k.yerelHata = o.value(u"yerelHata").toString();   // null → boş
    return k;
}

KitaplarimOgesi oge(const QString& bicim, const QString& durum, const QString& yerel, const QString& yerelHata = {},
                    bool kopya = false)
{
    KitaplarimOgesi k;
    k.kayit.kimlik = KIMLIK;
    k.kayit.kaynakBicimi = bicim;
    k.kayit.durum = durum;
    k.kayit.paketOzeti = QString(64, u'0');
    k.yerelDurum = yerel;
    k.yerelHata = yerelHata;
    k.kopyaVar = kopya;
    return k;
}

} // namespace

class TstKitapKartMetni : public QObject {
    Q_OBJECT

private slots:
    // Ortak fikstürün her durumu iki istemcide aynı metni verir.
    void ortak_fikstur()
    {
        const QJsonArray ogeler = fiksturOgeleri();
        QVERIFY2(ogeler.size() >= 47, qPrintable(QString::number(ogeler.size())));
        for (const QJsonValue& v : ogeler) {
            const QJsonObject o = v.toObject();
            const QString ad = o.value(u"ad").toString();
            QVERIFY2(KitaplarimKaydi::coz(o.value(u"kimlik").toString(), o.value(u"kayit").toObject()), qPrintable(ad));
            QCOMPARE(kartMetni(fiksturOgesi(o)), o.value(u"metin").toString());
            // A3-45: kartın ipucu ve erişilebilir açıklaması (yoksa kartın kendi metni).
            QCOMPARE(kartAciklamasi(fiksturOgesi(o)), o.value(u"aciklama").toString(o.value(u"metin").toString()));
        }
    }

    // Sunucuda bulunmayan kitap: kaydın sunucudaki durumu (hata, çeviri, kontrol sayısı) söylenmez; inmiş kopya açılır,
    // inmemiş kitap rafta gösterilmez.
    void yalniz_bu_cihazda()
    {
        namespace Y = YalnizBuradaMetinleri;
        for (const QString& bicim : {u"epub"_s, u"pdf"_s})
            for (const QString& durum : {u"hazir"_s, u"hata"_s, u"donusturuluyor"_s, u"duraklatildi"_s}) {
                KitaplarimOgesi k = oge(bicim, durum, u"hazir"_s);
                k.kayit.hata = u"Sunucunun metni"_s;
                k.kayit.denetim = {3, 1, true};
                k.kayit.yalnizBurada = true;
                QCOMPARE(kartMetni(k), u"Yalnız bu cihazda"_s);
                QCOMPARE(kartAciklamasi(k), Y::ACIKLAMA);
                QVERIFY(!kartHatali(k));
                QVERIFY(kitapAcilir(k));
                QVERIFY(raftaGosterilir(k));
                k.yerelDurum = u"denetleniyor"_s;
                QCOMPARE(kartMetni(k), Y::KART);
                QVERIFY(!kitapAcilir(k) && raftaGosterilir(k));
                k.yerelDurum = u"guncelle"_s;   // bu sürüm okuyamıyor
                QCOMPARE(kartMetni(k), M::GUNCELLE);
                QVERIFY(!kitapAcilir(k) && raftaGosterilir(k));
                for (const QString& yerel : {u"yok"_s, u"indiriliyor"_s, u"hata"_s}) {
                    k.yerelDurum = yerel;
                    QVERIFY(!raftaGosterilir(k) && !kitapAcilir(k) && !kartHatali(k));
                    k.kayit.yalnizBurada = false;
                    QVERIFY(raftaGosterilir(k));   // sunucudaki kitap her durumda rafta
                    k.kayit.yalnizBurada = true;
                }
            }
    }

    // Duraklamanın nedeni (kota, günlük sınır, geçici arıza, tavan, ayar, disk) kartta görünmez: her nedende aynı metin.
    void duraklama_nedeni_gorunmez()
    {
        QSet<QString> nedenler, metinler;
        for (const QJsonValue& v : fiksturOgeleri()) {
            const QJsonObject o = v.toObject();
            const KitaplarimOgesi k = fiksturOgesi(o);
            if (k.kayit.durum != u"duraklatildi" || k.yerelDurum != u"hazir" || !k.kayit.pdf)
                continue;
            nedenler.insert(k.kayit.pdf->neden);
            metinler.insert(kartMetni(k));
        }
        QCOMPARE(nedenler, (QSet<QString>{u"kota"_s, u"gunluk"_s, u"gecici"_s, u"tavan"_s, u"ayar"_s, u"disk"_s}));
        QCOMPARE(metinler, QSet<QString>{M::DURAKLADI});
    }

    // Metinler ortak sabitlerden kurulur (kontrol sayısı, sayfa ilerlemesi).
    void sabitlerden_kurulur()
    {
        KitaplarimOgesi k = oge(u"pdf"_s, u"donusturuluyor"_s, u"yok"_s);
        k.kayit.pdf = PdfDurumu{312, 140, 600, {}, 0};
        QCOMPARE(kartMetni(k), M::DONUSTURULUYOR_SAYFA.arg(u"140"_s, u"312"_s));
        k = oge(u"pdf"_s, u"hazir"_s, u"hazir"_s);
        k.kayit.denetim.kontrol = 7;
        QCOMPARE(kartMetni(k), M::KONTROL_SAYISI.arg(7));
        QCOMPARE(kartAciklamasi(k), M::KONTROL_SAYISI.arg(7));
        // A3-43, A3-45: taranmış hazır PDF'in kartında kısa PDF_TARANMIS_KART her zaman (kontrol sayısının önünde),
        // tam PDF_TARANMIS ipucunda ve erişilebilir açıklamada; indirilirken değil.
        k.kayit.denetim.taranmis = true;
        QCOMPARE(kartMetni(k), M::PDF_TARANMIS_KART);
        QCOMPARE(kartAciklamasi(k), M::PDF_TARANMIS);
        k.kayit.denetim.kontrol = 0;
        QCOMPARE(kartMetni(k), M::PDF_TARANMIS_KART);
        QCOMPARE(kartAciklamasi(k), M::PDF_TARANMIS);
        k.yerelDurum = u"indiriliyor"_s;
        k.oran = 0.5;
        QCOMPARE(kartMetni(k), M::INDIRILIYOR_ONEK + u"50"_s);
        QCOMPARE(kartAciklamasi(k), M::INDIRILIYOR_ONEK + u"50"_s);
    }

    // Kart metni hata renginde mi: sunucunun dönüştürme hatası (her biçimde) ve PDF'in kalıcı indirme hatası. Kontrol
    // uyarısı, çeviri ilerlemesi, duraklama ve "güncelle" hata değildir.
    void hata_rengi_data()
    {
        QTest::addColumn<QString>("bicim");
        QTest::addColumn<QString>("durum");
        QTest::addColumn<QString>("yerel");
        QTest::addColumn<QString>("yerelHata");
        QTest::addColumn<bool>("hatali");
        QTest::newRow("epub hata") << u"epub"_s << u"hata"_s << u"yok"_s << QString() << true;
        QTest::newRow("pdf hata") << u"pdf"_s << u"hata"_s << u"hazir"_s << QString() << true;
        QTest::newRow("pdf kalıcı indirme hatası") << u"pdf"_s << u"hazir"_s << u"hata"_s << u"not_found"_s << true;
        QTest::newRow("pdf yer yok") << u"pdf"_s << u"donusturuluyor"_s << u"hata"_s << u"yer_yok"_s << true;
        QTest::newRow("pdf geçici hata") << u"pdf"_s << u"hazir"_s << u"hata"_s << QString() << false;
        QTest::newRow("epub kodlu indirme hatası") << u"epub"_s << u"hazir"_s << u"hata"_s << u"yer_yok"_s << false;
        QTest::newRow("pdf güncelle") << u"pdf"_s << u"hazir"_s << u"guncelle"_s << u"eksik"_s << false;
        QTest::newRow("pdf dönüşüyor") << u"pdf"_s << u"donusturuluyor"_s << u"hazir"_s << QString() << false;
        QTest::newRow("pdf durakladı") << u"pdf"_s << u"duraklatildi"_s << u"hazir"_s << QString() << false;
        QTest::newRow("pdf kontrol") << u"pdf"_s << u"hazir"_s << u"hazir"_s << QString() << false;
    }
    void hata_rengi()
    {
        QFETCH(QString, bicim);
        QFETCH(QString, durum);
        QFETCH(QString, yerel);
        QFETCH(QString, yerelHata);
        QFETCH(bool, hatali);
        KitaplarimOgesi k = oge(bicim, durum, yerel, yerelHata);
        k.kayit.denetim.kontrol = 2;
        QCOMPARE(kartHatali(k), hatali);
    }

    // Kart açılır mı: bu cihazda denetlenmiş bir kopya varsa. PDF'te sunucudaki durumdan bağımsız (çeviri sürerken,
    // duraklamışken, yarıda kalmışken biten bölümler okunur); kalıcı indirme hatasında ve "Okur'u güncelle"de (A3-42)
    // diskteki geçerli kopya açık kalır. EPUB/TXT Aşama 1'deki gibi yalnız sunucuda hazırken.
    void acilir_data()
    {
        QTest::addColumn<QString>("bicim");
        QTest::addColumn<QString>("durum");
        QTest::addColumn<QString>("yerel");
        QTest::addColumn<bool>("kopya");
        QTest::addColumn<bool>("acilir");
        QTest::newRow("epub hazır") << u"epub"_s << u"hazir"_s << u"hazir"_s << false << true;
        QTest::newRow("epub yeniden dönüşüyor") << u"epub"_s << u"donusturuluyor"_s << u"hazir"_s << false << false;
        QTest::newRow("epub hata, kopya") << u"epub"_s << u"hata"_s << u"hazir"_s << false << false;
        QTest::newRow("epub indirme hatası") << u"epub"_s << u"hazir"_s << u"hata"_s << false << false;
        QTest::newRow("epub güncelle, kopyasız") << u"epub"_s << u"hazir"_s << u"guncelle"_s << false << false;
        QTest::newRow("epub güncelle, kopya (A3-42)") << u"epub"_s << u"hazir"_s << u"guncelle"_s << true << true;
        QTest::newRow("epub denetleniyor") << u"epub"_s << u"hazir"_s << u"denetleniyor"_s << false << false;
        QTest::newRow("pdf dönüşüyor, bölüm inmiş") << u"pdf"_s << u"donusturuluyor"_s << u"hazir"_s << false << true;
        QTest::newRow("pdf dönüşüyor, inmemiş") << u"pdf"_s << u"donusturuluyor"_s << u"yok"_s << false << false;
        QTest::newRow("pdf durakladı, bölüm inmiş") << u"pdf"_s << u"duraklatildi"_s << u"hazir"_s << false << true;
        QTest::newRow("pdf yarıda kaldı, bölüm inmiş") << u"pdf"_s << u"hata"_s << u"hazir"_s << false << true;
        QTest::newRow("pdf kalıcı hata, kopya") << u"pdf"_s << u"hazir"_s << u"hata"_s << true << true;
        QTest::newRow("pdf kalıcı hata, kopyasız") << u"pdf"_s << u"hazir"_s << u"hata"_s << false << false;
        QTest::newRow("pdf güncelle, kopya (A3-42)") << u"pdf"_s << u"donusturuluyor"_s << u"guncelle"_s << true << true;
        QTest::newRow("pdf güncelle, kopyasız") << u"pdf"_s << u"hazir"_s << u"guncelle"_s << false << false;
        QTest::newRow("pdf iniyor") << u"pdf"_s << u"hazir"_s << u"indiriliyor"_s << false << false;
    }
    void acilir()
    {
        QFETCH(QString, bicim);
        QFETCH(QString, durum);
        QFETCH(QString, yerel);
        QFETCH(bool, kopya);
        QFETCH(bool, acilir);
        QCOMPARE(kitapAcilir(oge(bicim, durum, yerel, kopya ? u"not_found"_s : QString(), kopya)), acilir);
    }

    // ---- Başlık/yazar alanı (S20, S39) ----

    void sunucuyla_ayni_data()
    {
        QTest::addColumn<QString>("ham");
        QTest::addColumn<QString>("beklenen");
        QTest::newRow("boşluk") << u"  Risale-i  Nur \t Külliyatı \n"_s << u"Risale-i Nur Külliyatı"_s;
        QTest::newRow("NFC") << u"Ke\u0301mal"_s << u"Kémal"_s;
        QTest::newRow("denetim") << u"A\u0007B"_s << u"AB"_s;
        QTest::newRow("sıfır genişlikli boşluk") << u"A\u200bB"_s << u"AB"_s;
        QTest::newRow("yön işaretleri") << u"a\u200eb\u202ec"_s << u"abc"_s;
        QTest::newRow("moğol ünlü ayırıcı") << u"a\u180eb"_s << u"ab"_s;
        QTest::newRow("bitiştirmeyen kalır") << u"می\u200cخواهم"_s << u"می\u200cخواهم"_s;
        QTest::newRow("baştaki ZWNJ") << u"\u200cx"_s << u"\u200cx"_s;
        QTest::newRow("yalnız birleştirici") << u"\u200c \u200d"_s << QString();
        QTest::newRow("boş") << QString() << QString();
        QTest::newRow("yalnız boşluk") << u"   "_s << QString();
        QTest::newRow("bölünmez boşluk") << u"\u00a0x\u00a0"_s << u"x"_s;
        QTest::newRow("satır ayırıcı, ideografik boşluk") << u"\u2028a\u3000b"_s << u"a b"_s;
        QTest::newRow("dosya ayırıcı") << u"a\u001cb"_s << u"a b"_s;
        QTest::newRow("NEL") << u"a\u0085b"_s << u"a b"_s;
        QTest::newRow("özel kullanım") << u"\ue000"_s << u"\ue000"_s;
        QString vekil = u"ab"_s;
        vekil.insert(1, QChar(0xD800));   // yalnız (eşsiz) vekil
        QTest::newRow("yalnız vekil") << vekil << u"ab"_s;
    }
    void sunucuyla_ayni()
    {
        QFETCH(QString, ham);
        QFETCH(QString, beklenen);
        QCOMPARE(bilgiMetni(ham), beklenen);
    }

    void kod_noktasiyla_200()
    {
        QCOMPARE(BILGI_AZAMI, 200);
        QCOMPARE(bilgiMetni(QString(250, u'a')), QString(200, u'a'));
        QCOMPARE(bilgiMetni(QString(199, u'a') + u" bb"_s), QString(199, u'a'));   // kesimden sonra sondaki boşluk atılır
        const QString gulen = u"\U0001F600"_s;   // UTF-16'da iki birim, bir sayılır
        QCOMPARE(bilgiMetni(gulen.repeated(201)), gulen.repeated(200));
        QCOMPARE(bilgiUzunlugu(gulen.repeated(200)), 200);
        QCOMPARE(bilgiUzunlugu(u"  a   b\u200b "_s), 3);
    }

    void alan_sinirda_yaziyi_almaz()
    {
        const QString dolu(BILGI_AZAMI, u'a');
        SigdirilmisAd s = bilgiAlaniSigdir(dolu, dolu + u'b');
        QCOMPARE(s.metin, dolu);
        QCOMPARE(s.imlec, BILGI_AZAMI);
        s = bilgiAlaniSigdir(dolu, dolu.left(10) + u'x' + dolu.mid(10));
        QCOMPARE(s.metin, dolu);
        QCOMPARE(s.imlec, 10);
        // Fazla boşluk ve biçim karakteri sınıra sayılmaz: yazılabilir.
        s = bilgiAlaniSigdir(dolu, dolu + u' ');
        QCOMPARE(s.metin, dolu + u' ');
        // Sığmayan yapıştırmanın sığan başı girer, imleç onun sonunda.
        s = bilgiAlaniSigdir(u"ab"_s, u'a' + QString(300, u'x') + u'b');
        QCOMPARE(s.metin, u'a' + QString(BILGI_AZAMI - 2, u'x') + u'b');
        QCOMPARE(s.imlec, BILGI_AZAMI - 1);
        // Karakter (birleşik) bölünmez; metin NFC'ye çevrilir.
        s = bilgiAlaniSigdir(QString(), u"e\u0301"_s);
        QCOMPARE(s.metin, u"é"_s);
        QCOMPARE(s.imlec, 1);
        QCOMPARE(bilgiAlaniSigdir(u"Kö"_s, u"Kök"_s).metin, u"Kök"_s);
        // Arapça harf + harekeler sınırda bölünmez.
        const QString harf = u"\u0628\u064e\u0651"_s;   // be + üstün + şedde: üç kod noktası, bir karakter
        s = bilgiAlaniSigdir(QString(BILGI_AZAMI - 2, u'a'), QString(BILGI_AZAMI - 2, u'a') + harf);
        QCOMPARE(s.metin, QString(BILGI_AZAMI - 2, u'a'));
    }

    // T6 N2: ortaya yazılan birleşen işaret (ölü tuş, NFD üreten IME) NFC'de metni kısaltınca imleç sona atlamaz,
    // düzenlenen bölümün sonunda (eklenen harfin hemen ardında) kalır.
    void nfc_imleci_duzenlenenin_sonunda()
    {
        SigdirilmisAd s = paylasimAdiSigdir(u"Kasa"_s, u"Kas\u0327a"_s);
        QCOMPARE(s.metin, u"Kaşa"_s);
        QCOMPARE(s.imlec, 3);
        s = bilgiAlaniSigdir(u"Kasa Kitabı"_s, u"Kas\u0327a Kitabı"_s);
        QCOMPARE(s.metin, u"Kaşa Kitabı"_s);
        QCOMPARE(s.imlec, 3);
        QCOMPARE(paylasimAdiSigdir(u"Kaşa"_s, u"Kaşa"_s).imlec, -1);   // değişmeyen metne dokunulmaz
    }

    // Ortak algoritmayı kullanan paylaşma adı alanı eskisi gibi (40).
    void paylasim_adi_degismedi()
    {
        const QString dolu(PAYLASIM_ADI_AZAMI, u'a');
        const SigdirilmisAd s = paylasimAdiSigdir(dolu, dolu + u'b');
        QCOMPARE(s.metin, dolu);
        QCOMPARE(s.imlec, PAYLASIM_ADI_AZAMI);
    }
};

QTEST_GUILESS_MAIN(TstKitapKartMetni)
#include "tst_kitap_kart_metni.moc"

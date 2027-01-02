// Kelimeler ekranının modeli (Task 9): sekme sayıları, arama gecikmesi, sıralamalar, üçüncü satır, boş metinler,
// listeden çıkarma, satır açma (sayılmaz), notlar, seçimin korunması, tekrar kartı. Gerçek VeriVekili (geçici dizin,
// "kelam-veri"); sözlük verisi başlamadan önce depoya tohumlanır (yardimci/SozlukTohumu.h).

#include <QtTest>

#include <QAbstractItemModelTester>
#include <QSignalSpy>
#include <QTemporaryDir>

#include "arayuz/KelimelerModeli.h"
#include "arayuz/KutuphaneModeli.h"
#include "arayuz/SozlukVekili.h"
#include "arayuz/VeriVekili.h"
#include "cekirdek/sozluk/PencereSunumu.h"
#include "yardimci/SozlukTohumu.h"
#include "yardimci/SureOrtami.h"
#include "yardimci/Varlik.h"

using namespace kelam;
using namespace kelam::sinama;
using namespace Qt::StringLiterals;

namespace {

const QString TEFEKKUR = u"tefekkur|700001"_s;
const QString IHLAS = u"ihlas|694355"_s;
const QString HIKMET = u"hikmet|"_s;
const QString SEBAT = u"|800001"_s;
const QString ZAMAN = u"zaman|900001"_s;

QList<TohumSozcuk> tohum() { return kelimelerTohumu(); }

struct Ortam {
    QTemporaryDir dizin;
    VeriVekili* veri = VeriVekili::ornek();
    SozlukVekili* sozluk = SozlukVekili::ornek();

    bool baslat(const QList<TohumSozcuk>& t = tohum())
    {
        if (!tohumla(dizin.filePath(u"kelam.sqlite"_s), t))
            return false;
        veri->baslat(dizin.path());
        return QTest::qWaitFor([this, n = t.size()] {
            return veri->hazir() && sozluk->ozet().sozcukler.size() == n;
        }, 10000);
    }
    bool yerlesti()
    {
        return QTest::qWaitFor([this] {
            return sozluk->bekleyenYazimSayisi() == 0 && sozluk->ozet().sonYazim == sozluk->yazimSayaci();
        }, 10000);
    }
    ~Ortam() { veri->durdur(); }
};

QStringList sutun(const KelimelerModeli& m, int rol)
{
    QStringList l;
    for (int i = 0; i < m.rowCount(); ++i)
        l << m.data(m.index(i), rol).toString();
    return l;
}

} // namespace

class TstKelimeler : public QObject {
    Q_OBJECT

private slots:
    void sekme_sayilari()
    {
        Ortam o;
        QVERIFY(o.baslat());
        KelimelerModeli m(o.sozluk, ortakKulliyat());
        QAbstractItemModelTester denetci(&m, QAbstractItemModelTester::FailureReportingMode::QtTest);
        QCOMPARE(m.tdvSayisi(), 3);
        QCOMPARE(m.kelimeSayisi(), 5);
        QCOMPARE(m.rowCount(), 3);
        m.bolumAyarla(1);
        QCOMPARE(m.rowCount(), 5);
        // Arama satırları süzer, sekme sayılarını değiştirmez.
        m.araAyarla(u"ihl"_s);
        QTRY_COMPARE(m.rowCount(), 1);
        QCOMPARE(m.tdvSayisi(), 3);
        QCOMPARE(m.kelimeSayisi(), 5);
        m.bolumAyarla(0);
        QCOMPARE(m.rowCount(), 1);
        QCOMPARE(sutun(m, KelimelerModeli::BaslikRol), QStringList{u"İHLÂS"_s});
    }

    // Okuma süreleri: okurun seçtiği satırın kartında TDV tanımı görünürken madde işler; kendiliğinden seçilen satır değil.
    void sureler_kart()
    {
        SureOrtami s;
        s.izleyici.ondeAyarla(true);
        s.izleyici.izinDegisti(u"KK-0001"_s, true);
        Ortam o;
        QVERIFY(o.baslat());
        {
            KelimelerModeli m(o.sozluk, ortakKulliyat());
            m.sureAyarla(&s.izleyici);
            m.ustteAyarla(true);
            QCOMPARE(m.secili(), 0);
            s.saniye(60);
            m.seciliAyarla(1);
            s.saniye(5);
            m.ustteAyarla(false);
            s.saniye(60);
            m.ustteAyarla(true);
            s.saniye(2);
            s.izleyici.sayfayaDonuldu();   // listede kaydırıyor
            s.saniye(60);
            m.bolumAyarla(1);
            for (int i = 0; i < m.rowCount(); ++i)
                if (m.data(m.index(i), KelimelerModeli::SozcukRol).toString() == SEBAT) {
                    m.seciliAyarla(i);   // TDV maddesi yok
                    s.saniye(60);
                }
            m.seciliAyarla(0);
        }
        s.saniye(60);
        QCOMPARE(s.kayit().maddeler, (QMap<QString, SureOrtami::Sayac>{{u"ihlas"_s, {7'000, 1}}}));
    }

    void arama_300ms_bos_hemen()
    {
        Ortam o;
        QVERIFY(o.baslat());
        KelimelerModeli m(o.sozluk, ortakKulliyat());
        QElapsedTimer sure;
        sure.start();
        m.araAyarla(u"tefek"_s);
        QCOMPARE(m.ara(), u"tefek"_s);   // kutudaki metin hemen
        QCOMPARE(m.rowCount(), 3);       // süzgeç henüz değil
        QTest::qWait(200);
        QCOMPARE(m.rowCount(), 3);
        // Yazmaya devam: gecikme yeniden başlar.
        m.araAyarla(u"tefekk"_s);
        QTest::qWait(200);
        QCOMPARE(m.rowCount(), 3);
        QTRY_COMPARE(m.rowCount(), 1);
        QVERIFY(sure.elapsed() >= 400);
        // Boşaltma hemen.
        m.araAyarla(QString());
        QCOMPARE(m.rowCount(), 3);
    }

    void tdv_siralamalari()
    {
        Ortam o;
        QVERIFY(o.baslat());
        KelimelerModeli m(o.sozluk, ortakKulliyat());
        QAbstractItemModelTester denetci(&m, QAbstractItemModelTester::FailureReportingMode::QtTest);
        QCOMPARE(sutun(m, KelimelerModeli::BaslikRol), (QStringList{u"TEFEKKÜR"_s, u"İHLÂS"_s, u"HİKMET"_s}));
        m.siralamaAyarla(int(Siralama::Alfabe));
        QCOMPARE(sutun(m, KelimelerModeli::BaslikRol), (QStringList{u"HİKMET"_s, u"İHLÂS"_s, u"TEFEKKÜR"_s}));
        m.siralamaAyarla(int(Siralama::EnCok));
        QCOMPARE(sutun(m, KelimelerModeli::BaslikRol), (QStringList{u"İHLÂS"_s, u"TEFEKKÜR"_s, u"HİKMET"_s}));
        QCOMPARE(m.data(m.index(0), KelimelerModeli::AcilisRol).toInt(), 5);
        QCOMPARE(m.data(m.index(0), KelimelerModeli::TdvIdRol).toString(), u"ihlas"_s);
        QCOMPARE(m.data(m.index(0), KelimelerModeli::TanimRol).toString(), u"Bir işi yalnız rıza için, gösterişsiz yapma."_s);
    }

    void kelimelerim_siralamalari()
    {
        Ortam o;
        QVERIFY(o.baslat());
        KelimelerModeli m(o.sozluk, ortakKulliyat());
        QAbstractItemModelTester denetci(&m, QAbstractItemModelTester::FailureReportingMode::QtTest);
        m.bolumAyarla(1);
        // Son bakış azalan.
        QCOMPARE(sutun(m, KelimelerModeli::SozcukRol), (QStringList{ZAMAN, TEFEKKUR, IHLAS, HIKMET, SEBAT}));
        m.siralamaAyarla(int(Siralama::Alfabe));
        QCOMPARE(sutun(m, KelimelerModeli::BaslikRol),
                 (QStringList{u"hikmet"_s, u"ihlâs"_s, u"sebat"_s, u"tefekkür"_s, u"zaman"_s}));
        // En çok bakılan = bakış sayısı (eşitte son bakış).
        m.siralamaAyarla(int(Siralama::EnCok));
        QCOMPARE(sutun(m, KelimelerModeli::SozcukRol), (QStringList{IHLAS, TEFEKKUR, ZAMAN, HIKMET, SEBAT}));
        QCOMPARE(m.data(m.index(0), KelimelerModeli::BakisSayisiRol).toInt(), 3);
        // TDV maddesi olmayan sözcük.
        QCOMPARE(m.data(m.index(4), KelimelerModeli::TdvVarRol).toBool(), false);
        QCOMPARE(m.data(m.index(2), KelimelerModeli::TdvVarRol).toBool(), true);
    }

    void ucuncu_satir()
    {
        QCOMPARE(tdvUcuncuSatir(gun(2026, 12, 1), 3, 1), u"1 Aralık 2026 · TDV 3 kez · 1 not"_s);
        QCOMPARE(tdvUcuncuSatir(gun(2026, 11, 30), 5, 0), u"30 Kasım 2026 · TDV 5 kez"_s);
        QCOMPARE(tdvUcuncuSatir(gun(2026, 11, 29), 0, 2), u"29 Kasım 2026 · 2 not"_s);
        QCOMPARE(tdvUcuncuSatir(gun(2026, 11, 28), 0, 0), u"28 Kasım 2026"_s);

        Ortam o;
        QVERIFY(o.baslat());
        KelimelerModeli m(o.sozluk, ortakKulliyat());
        QCOMPARE(sutun(m, KelimelerModeli::AltRol),
                 (QStringList{u"1 Aralık 2026 · TDV 3 kez · 1 not"_s, u"30 Kasım 2026 · TDV 5 kez"_s,
                              u"29 Kasım 2026 · TDV 1 kez · 2 not"_s}));
        m.bolumAyarla(1);
        QCOMPARE(m.data(m.index(1), KelimelerModeli::AltRol).toString(), u"Son bakış: 1 Aralık 2026"_s);
        QCOMPARE(m.data(m.index(0), KelimelerModeli::AltRol).toString(), u"Son bakış: 2 Aralık 2026"_s);
        // Kelimelerim'de tanım: sözcüğün TDV kısa tanımı (yoksa boş).
        QCOMPARE(m.data(m.index(1), KelimelerModeli::TanimRol).toString(), u"Bir konu üzerinde derinlemesine düşünme."_s);
        QCOMPARE(m.data(m.index(4), KelimelerModeli::TanimRol).toString(), QString());
    }

    void bos_metinler()
    {
        QCOMPARE(bosDurumMetni(0, QString()), u"Henüz TDV maddesine bakılmadı"_s);
        QCOMPARE(bosDurumMetni(1, QString()), u"Henüz bakılan kelime yok"_s);
        QCOMPARE(bosDurumMetni(0, u"x"_s), u"Eşleşen kayıt yok"_s);
        QCOMPARE(bosDurumMetni(1, u"x"_s), u"Eşleşen kayıt yok"_s);
        QCOMPARE(bosDurumMetni(0, u"  "_s), u"Henüz TDV maddesine bakılmadı"_s);

        Ortam o;
        QVERIFY(o.baslat({}));
        KelimelerModeli m(o.sozluk, ortakKulliyat());
        QCOMPARE(m.rowCount(), 0);
        QCOMPARE(m.bosMetin(), u"Henüz TDV maddesine bakılmadı"_s);
        m.bolumAyarla(1);
        QCOMPARE(m.bosMetin(), u"Henüz bakılan kelime yok"_s);
        m.araAyarla(u"yok"_s);
        QTRY_COMPARE(m.bosMetin(), u"Eşleşen kayıt yok"_s);
    }

    void dolu_listede_bos_metin_yok()
    {
        Ortam o;
        QVERIFY(o.baslat());
        KelimelerModeli m(o.sozluk, ortakKulliyat());
        QCOMPARE(m.bosMetin(), QString());
        m.araAyarla(u"zzz"_s);
        QTRY_COMPARE(m.rowCount(), 0);
        QCOMPARE(m.bosMetin(), u"Eşleşen kayıt yok"_s);
    }

    // İyimser: aynı olay döngüsü turunda satır gider; anlık görüntü gelince de dönmez. Seçim aynı sıradaki satıra geçer.
    void listeden_cikar_satiri_dusurur()
    {
        Ortam o;
        QVERIFY(o.baslat());
        KelimelerModeli m(o.sozluk, ortakKulliyat());
        QAbstractItemModelTester denetci(&m, QAbstractItemModelTester::FailureReportingMode::QtTest);
        QSignalSpy cikan(&m, &QAbstractItemModel::rowsRemoved);
        QSignalSpy sifir(&m, &QAbstractItemModel::modelReset);
        QCOMPARE(m.secili(), 0);
        m.listedenCikar(0);   // TEFEKKÜR
        QCOMPARE(m.rowCount(), 2);
        QCOMPARE(m.tdvSayisi(), 2);
        QCOMPARE(sutun(m, KelimelerModeli::BaslikRol), (QStringList{u"İHLÂS"_s, u"HİKMET"_s}));
        QCOMPARE(cikan.size(), 1);   // artımlı: sıfırlama yok
        QCOMPARE(sifir.size(), 0);
        QCOMPARE(m.secili(), 0);
        QCOMPARE(m.seciliKart().value(u"baslik"_s).toString(), u"ihlâs"_s);
        QVERIFY(o.yerlesti());
        QCOMPARE(m.rowCount(), 2);
        // Kelimelerim'de etkisiz; sözcük orada kalır.
        m.bolumAyarla(1);
        QCOMPARE(m.kelimeSayisi(), 5);
        m.listedenCikar(0);
        QCOMPARE(m.tdvSayisi(), 2);
    }

    void satir_acma_saymaz()
    {
        Ortam o;
        QVERIFY(o.baslat());
        KelimelerModeli m(o.sozluk, ortakKulliyat());
        QSignalSpy ac(&m, &KelimelerModeli::maddeAcIstendi);
        const quint64 yazim = o.sozluk->yazimSayaci();
        const int tdvAcilis = o.sozluk->acilisSayisi(u"tdv"_s, u"tefekkur"_s);
        m.satirAc(0);
        QCOMPARE(ac.size(), 1);
        QCOMPARE(ac.at(0).at(0).toString(), u"tdv"_s);
        QCOMPARE(ac.at(0).at(1).toString(), u"tefekkur"_s);
        m.bolumAyarla(1);
        m.satirAc(4);   // sebat: TDV maddesi yok → Kubbealtı
        QCOMPARE(ac.size(), 2);
        QCOMPARE(ac.at(1).at(0).toString(), u"kubbealti"_s);
        QCOMPARE(ac.at(1).at(1).toString(), u"800001"_s);
        m.satirAc(99);   // geçersiz satır
        QCOMPARE(ac.size(), 2);
        // Açma isteği yazım yapmaz (sayan büyük penceredir ve Kelimeler'den say=false): olay döngüsü döndükten sonra
        // da bekleyen yazım yoktur; yazım sayacı ve açılış sayısı aynıdır.
        QTest::qWait(100);
        QCOMPARE(o.sozluk->bekleyenYazimSayisi(), 0);
        QCOMPARE(o.sozluk->yazimSayaci(), yazim);
        QCOMPARE(o.sozluk->acilisSayisi(u"tdv"_s, u"tefekkur"_s), tdvAcilis);
    }

    void notlar_ekle_duzenle_sil()
    {
        Ortam o;
        QVERIFY(o.baslat());
        KelimelerModeli m(o.sozluk, ortakKulliyat());
        m.siralamaAyarla(int(Siralama::Alfabe));   // HİKMET, İHLÂS, TEFEKKÜR
        QCOMPARE(m.secili(), 2);   // seçili kayıt (TEFEKKÜR, ilk satırdı) yeni sırada da seçili; bir notu var
        QCOMPARE(m.seciliNotlar().size(), 1);
        QCOMPARE(m.seciliNotlar().at(0).toMap().value(u"metin"_s).toString(), u"Düşünmek ibadettir."_s);

        QCOMPARE(m.seciliSozcuk(), TEFEKKUR);
        QSignalSpy secim(&m, &KelimelerModeli::seciliDegisti);
        m.notEkle(m.seciliSozcuk(), u"  yeni not  "_s);
        QCOMPARE(secim.size(), 1);
        QCOMPARE(m.seciliNotlar().size(), 2);
        const QVariantMap yeni = m.seciliNotlar().at(0).toMap();   // en yeni önce
        QCOMPARE(yeni.value(u"metin"_s).toString(), u"yeni not"_s);
        QCOMPARE(m.data(m.index(2), KelimelerModeli::NotSayisiRol).toInt(), 2);
        QCOMPARE(m.data(m.index(2), KelimelerModeli::AltRol).toString(), u"1 Aralık 2026 · TDV 3 kez · 2 not"_s);
        QCOMPARE(o.sozluk->ozet().notlar.value(TEFEKKUR).size(), 2);

        // Düzenle: aynı anahtar, kendi sözcüğünde.
        const QString anahtar = yeni.value(u"anahtar"_s).toString();
        m.notKaydet(anahtar, u"düzeltilmiş"_s);
        QCOMPARE(m.seciliNotlar().size(), 2);
        QCOMPARE(m.seciliNotlar().at(0).toMap().value(u"anahtar"_s).toString(), anahtar);
        QCOMPARE(m.seciliNotlar().at(0).toMap().value(u"metin"_s).toString(), u"düzeltilmiş"_s);

        // Boş metin var olan notu siler; boş yeni not yazılmaz.
        m.notKaydet(anahtar, u"   "_s);
        QCOMPARE(m.seciliNotlar().size(), 1);
        m.notEkle(TEFEKKUR, u" "_s);
        QCOMPARE(m.seciliNotlar().size(), 1);
        // Anahtarsız kayıt yeni not yazmaz (yeni not hedef sözcükle notEkle'dir; seçime bakılmaz).
        m.notKaydet(QString(), u"seçime yazılmaz"_s);
        QCOMPARE(m.seciliNotlar().size(), 1);

        // Genel denetim I-3 (Görev 9 K1): alan odaktayken not uzaktan değişti (kayit: odak alındığındaki kayıtlı metin). Yazılan
        // metin değişen notun üstüne yazılmaz, yeni not olur; boşaltmak değişen notu silmez.
        {
            const QString kalan = m.seciliNotlar().at(0).toMap().value(u"anahtar"_s).toString();
            const QString odakKaydi = m.seciliNotlar().at(0).toMap().value(u"metin"_s).toString();
            QCOMPARE(o.sozluk->notKaydet(TEFEKKUR, kalan, u"uzakta düzenlendi"_s), kalan);
            m.notKaydet(kalan, u"benim düzeltmem"_s, odakKaydi);
            QStringList l;
            QString yeniAnahtar;
            for (const QVariant& v : m.seciliNotlar()) {
                l << v.toMap().value(u"metin"_s).toString();
                if (v.toMap().value(u"metin"_s).toString() == u"benim düzeltmem"_s)
                    yeniAnahtar = v.toMap().value(u"anahtar"_s).toString();
            }
            l.sort();
            QCOMPARE(l, (QStringList{u"benim düzeltmem"_s, u"uzakta düzenlendi"_s}));
            QVERIFY(!yeniAnahtar.isEmpty() && yeniAnahtar != kalan);
            QCOMPARE(o.sozluk->notKaydet(TEFEKKUR, yeniAnahtar, u"yine uzakta"_s), yeniAnahtar);
            m.notKaydet(yeniAnahtar, u"  "_s, u"benim düzeltmem"_s);
            QCOMPARE(m.seciliNotlar().size(), 2);
            m.notSil(yeniAnahtar);
            QCOMPARE(m.seciliNotlar().size(), 1);
        }

        // Dar denetim I-a: alan odaktayken not uzaktan silindi. Yazılan metin kaybolmaz: satırın sözcüğüne yeni not olur.
        // Sözcüğün kaydı da yoksa yazılmaz ve false döner (çağıran metni "Yazılamayan notlar"a koyar). Boş metin için yapılacak
        // bir şey yok (true).
        {
            QCOMPARE(m.seciliNotlar().at(0).toMap().value(u"sozcuk"_s).toString(), TEFEKKUR);
            m.notEkle(TEFEKKUR, u"silinecek"_s);
            QString silinen;
            for (const QVariant& v : m.seciliNotlar())
                if (v.toMap().value(u"metin"_s).toString() == u"silinecek"_s)
                    silinen = v.toMap().value(u"anahtar"_s).toString();
            QVERIFY(!silinen.isEmpty());
            o.sozluk->notSil(silinen);
            QCOMPARE(m.seciliNotlar().size(), 1);
            QVERIFY(m.notKaydet(silinen, u"silinirken yazdım"_s, u"silinecek"_s, TEFEKKUR));
            QString yeni;
            for (const QVariant& v : m.seciliNotlar())
                if (v.toMap().value(u"metin"_s).toString() == u"silinirken yazdım"_s)
                    yeni = v.toMap().value(u"anahtar"_s).toString();
            QVERIFY(!yeni.isEmpty() && yeni != silinen);
            QCOMPARE(m.seciliNotlar().size(), 2);
            QVERIFY(!m.notKaydet(silinen, u"yeri yok"_s, u"silinecek"_s, u"olmayan|1"_s));
            QVERIFY(!m.notKaydet(silinen, u"sözcüksüz"_s, u"silinecek"_s));
            QVERIFY(m.notKaydet(silinen, u"  "_s, u"silinecek"_s, TEFEKKUR));
            QCOMPARE(m.seciliNotlar().size(), 2);
            m.notSil(yeni);
            QCOMPARE(m.seciliNotlar().size(), 1);
        }

        // Sil.
        m.notSil(m.seciliNotlar().at(0).toMap().value(u"anahtar"_s).toString());
        QCOMPARE(m.seciliNotlar().size(), 0);
        QCOMPARE(m.data(m.index(2), KelimelerModeli::AltRol).toString(), u"1 Aralık 2026 · TDV 3 kez"_s);
        QVERIFY(o.yerlesti());
        QCOMPARE(o.sozluk->ozet().notlar.value(TEFEKKUR).size(), 0);

        // HİKMET: iki not, en yeni önce.
        m.seciliAyarla(0);
        QCOMPARE(m.seciliSozcuk(), HIKMET);
        QCOMPARE(m.seciliNotlar().size(), 2);
        QCOMPARE(m.seciliNotlar().at(0).toMap().value(u"metin"_s).toString(), u"ikinci not"_s);

        // Yeni not açıldığı sözcüğe yazılır, seçim başka satıra geçmiş olsa da.
        m.seciliAyarla(1);
        m.notEkle(HIKMET, u"taslak"_s);
        QCOMPARE(m.seciliNotlar().size(), 0);   // İHLÂS'a yazılmadı
        QCOMPARE(o.sozluk->ozet().notlar.value(HIKMET).size(), 3);
        QCOMPARE(m.data(m.index(0), KelimelerModeli::NotSayisiRol).toInt(), 3);
    }

    // Uygulanan süzgeç değişince boş metin bildirilir (zaten boş listede arama da; QML bağı bayat kalmaz).
    void bos_metin_bildirilir()
    {
        Ortam o;
        QVERIFY(o.baslat({}));
        KelimelerModeli m(o.sozluk, ortakKulliyat());
        QStringList bildirilen;   // her degisti anında okunan bosMetin
        connect(&m, &KelimelerModeli::degisti, &m, [&] { bildirilen << m.bosMetin(); });
        m.araAyarla(u"yok"_s);
        QTRY_COMPARE(m.bosMetin(), u"Eşleşen kayıt yok"_s);
        QVERIFY(!bildirilen.isEmpty());
        QCOMPARE(bildirilen.last(), u"Eşleşen kayıt yok"_s);
        bildirilen.clear();
        m.araAyarla(QString());   // boşaltma hemen
        QCOMPARE(m.bosMetin(), u"Henüz TDV maddesine bakılmadı"_s);
        QVERIFY(!bildirilen.isEmpty());
        QCOMPARE(bildirilen.last(), u"Henüz TDV maddesine bakılmadı"_s);
    }

    // Aramanın gizlediği seçili kayıt unutulmaz: arama boşalınca seçim ona döner.
    void arama_secimi_unutmaz()
    {
        Ortam o;
        QVERIFY(o.baslat());
        KelimelerModeli m(o.sozluk, ortakKulliyat());
        m.seciliAyarla(1);   // İHLÂS
        QCOMPARE(m.seciliKart().value(u"baslik"_s).toString(), u"ihlâs"_s);
        m.araAyarla(u"tefek"_s);
        QTRY_COMPARE(m.rowCount(), 1);
        QCOMPARE(m.secili(), 0);   // görünen satır seçili (kart onu gösterir)
        QCOMPARE(m.seciliKart().value(u"baslik"_s).toString(), u"tefekkür"_s);
        m.araAyarla(QString());
        QCOMPARE(m.rowCount(), 3);
        QCOMPARE(m.secili(), 1);
        QCOMPARE(m.seciliKart().value(u"baslik"_s).toString(), u"ihlâs"_s);

        // Arama sırasında açıkça seçilen kayıt ise kalır.
        m.araAyarla(u"i"_s);
        QTRY_COMPARE(m.rowCount(), 2);   // İHLÂS, HİKMET
        m.seciliAyarla(1);
        QCOMPARE(m.seciliSozcuk(), HIKMET);
        m.araAyarla(QString());
        QCOMPARE(m.secili(), 2);
        QCOMPARE(m.seciliSozcuk(), HIKMET);
    }

    // Artımlı ekleme ve taşıma yolu (arama boşalınca satırlar yerine eklenir) model denetçisi altında.
    void artimli_ekleme_denetlenir()
    {
        Ortam o;
        QVERIFY(o.baslat());
        KelimelerModeli m(o.sozluk, ortakKulliyat());
        QAbstractItemModelTester denetci(&m, QAbstractItemModelTester::FailureReportingMode::QtTest);
        m.araAyarla(u"ihl"_s);
        QTRY_COMPARE(m.rowCount(), 1);
        QSignalSpy eklenen(&m, &QAbstractItemModel::rowsInserted);
        QSignalSpy sifir(&m, &QAbstractItemModel::modelReset);
        m.araAyarla(QString());
        QCOMPARE(sutun(m, KelimelerModeli::BaslikRol), (QStringList{u"TEFEKKÜR"_s, u"İHLÂS"_s, u"HİKMET"_s}));
        QCOMPARE(eklenen.size(), 2);
        QCOMPARE(sifir.size(), 0);
        // Kelimelerim'de de (ayrı sıralama, beş satır).
        m.bolumAyarla(1);
        m.araAyarla(u"zaman"_s);
        QTRY_COMPARE(m.rowCount(), 1);
        eklenen.clear();
        sifir.clear();
        m.araAyarla(QString());
        QCOMPARE(sutun(m, KelimelerModeli::SozcukRol), (QStringList{ZAMAN, TEFEKKUR, IHLAS, HIKMET, SEBAT}));
        QCOMPARE(eklenen.size(), 4);
        QCOMPARE(sifir.size(), 0);
    }

    // Uzaktan yenilemede (anlık görüntü, başka sözcüğün sırası değişir) seçili kayıt seçili kalır.
    void ozet_degisince_secim_korunur()
    {
        Ortam o;
        QVERIFY(o.baslat());
        KelimelerModeli m(o.sozluk, ortakKulliyat());
        QAbstractItemModelTester denetci(&m, QAbstractItemModelTester::FailureReportingMode::QtTest);
        m.siralamaAyarla(int(Siralama::EnCok));   // İHLÂS 5, TEFEKKÜR 3, HİKMET 1
        m.seciliAyarla(1);
        QCOMPARE(m.data(m.index(1), KelimelerModeli::TdvIdRol).toString(), u"tefekkur"_s);
        QSignalSpy sifir(&m, &QAbstractItemModel::modelReset);
        // HİKMET 1 → 6 (başka cihazın açılışı gibi): en üste çıkar, TEFEKKÜR üçüncü satıra iner.
        for (int i = 0; i < 5; ++i)
            o.sozluk->maddeAcildi(u"tdv"_s, u"hikmet"_s);
        QCOMPARE(sutun(m, KelimelerModeli::TdvIdRol), (QStringList{u"hikmet"_s, u"ihlas"_s, u"tefekkur"_s}));
        QCOMPARE(m.secili(), 2);
        QCOMPARE(m.seciliKart().value(u"baslik"_s).toString(), u"tefekkür"_s);
        QVERIFY(o.yerlesti());
        QCOMPARE(m.secili(), 2);
        QCOMPARE(sifir.size(), 0);
        // Bölüm başına ayrı seçim.
        m.bolumAyarla(1);
        QCOMPARE(m.secili(), 0);
        m.seciliAyarla(3);
        m.bolumAyarla(0);
        QCOMPARE(m.secili(), 2);
        m.bolumAyarla(1);
        QCOMPARE(m.secili(), 3);
    }

    // Kart: görünen, TDV tanımı, ilk bakışın alıntısı ve kaynağı (külliyattan, havuzda).
    void tekrar_karti()
    {
        sinama::kulliyatGerek();
        Ortam o;
        QVERIFY(o.baslat());
        KelimelerModeli m(o.sozluk, ortakKulliyat());
        QCOMPARE(m.secili(), 0);
        const QVariantMap k = m.seciliKart();
        QCOMPARE(k.value(u"baslik"_s).toString(), u"tefekkür"_s);
        QCOMPARE(k.value(u"tanim"_s).toString(), u"Bir konu üzerinde derinlemesine düşünme."_s);
        // İlk (en eski) bakış.
        QCOMPARE(k.value(u"alinti"_s).toString(), u"“çünkü arada kalan zaman tefekkürün zamanıdır, ey insan.”"_s);
        QTRY_VERIFY(m.seciliKart().value(u"kaynak"_s).toString().startsWith(u"Sözler · "_s));
        // Bakışı olmayan sözcük: alıntı ve kaynak boş.
        m.bolumAyarla(1);
        m.seciliAyarla(4);   // sebat
        QCOMPARE(m.seciliKart().value(u"baslik"_s).toString(), u"sebat"_s);
        QCOMPARE(m.seciliKart().value(u"alinti"_s).toString(), QString());
        QCOMPARE(m.seciliKart().value(u"kaynak"_s).toString(), QString());
        m.seciliAyarla(-1);
        QVERIFY(m.seciliKart().isEmpty());
        QCOMPARE(m.seciliNotlar().size(), 0);
    }

    void kart_alintisi()
    {
        Bakis b;
        b.cevreMetin = u"Evet, çünkü arada kalan zaman tefekkürün zamanıdır, ey insan; bil ki ömür kısadır."_s;
        b.katliYazilis = u"tefekkürün"_s;
        QCOMPARE(kartAlintisi(b), u"“…çünkü arada kalan zaman tefekkürün zamanıdır, ey insan; bil…”"_s);
        b.cevreMetin = u"tefekkür"_s;
        b.katliYazilis = u"tefekkür"_s;
        QCOMPARE(kartAlintisi(b), u"“tefekkür”"_s);
        b.cevreMetin = QString();
        QCOMPARE(kartAlintisi(b), QString());
    }

    void kart_cumlesi()
    {
        const auto cumle = [](const QString& cevre, const QString& katli) {
            Bakis b;
            b.cevreMetin = cevre;
            b.katliYazilis = katli;
            return kartCumlesi(b);
        };
        // Bütün paragraf çevrede: kesik yok, noktalama kalır, boşluklar teke iner.
        QCOMPARE(cumle(u" Evet, arada  kalan zaman tefekkürün\nzamanıdır. "_s, u"tefekkürün"_s),
                 (KartCumlesi{u"Evet, arada kalan zaman "_s, u"tefekkürün"_s, u" zamanıdır."_s}));
        // İki yanda 60 karakterde kesilmiş: yarım kalan kelimeler atılır.
        const QString uzun = u"ınlarca kelimenin ardından gelen bu cümlede okur durup biraz "_s;
        QCOMPARE(uzun.size(), 61);
        const QString sag = u" eder ve sonra okumasına kaldığı yerden devam ederek bitirir mi"_s;
        QCOMPARE(cumle(uzun.mid(1) + u"Tefekkür"_s + sag.left(60), u"tefekkür"_s),
                 (KartCumlesi{u"…kelimenin ardından gelen bu cümlede okur durup biraz "_s, u"Tefekkür"_s,
                              u" eder ve sonra okumasına kaldığı yerden devam ederek…"_s}));
        // Söz öbeği; tireli yazılış; katlı eş.
        QCOMPARE(cumle(u"bu ihlâs-ı tâm ile olur"_s, katliAnahtar(u"ihlâs-ı tâm"_s)),
                 (KartCumlesi{u"bu "_s, u"ihlâs-ı tâm"_s, u" ile olur"_s}));
        // Yazılış yoksa vurgusuz; metin yoksa boş.
        QCOMPARE(cumle(u"başka bir cümle"_s, u"yok"_s), (KartCumlesi{u"başka bir cümle"_s, {}, {}}));
        QCOMPARE(cumle(u"başka bir cümle"_s, {}), (KartCumlesi{u"başka bir cümle"_s, {}, {}}));
        QCOMPARE(cumle({}, u"yok"_s), KartCumlesi{});
        // Yinelenen yazılışta bakılan (ortadaki) vurgulanır.
        const QString on = u"zaman "_s + QString(48, u'a') + u" ve "_s;
        QCOMPARE(cumle(on + u" zaman geçer"_s, u"zaman"_s).sonra, u" geçer"_s);
    }
};

QTEST_MAIN(TstKelimeler)
#include "tst_kelimeler.moc"

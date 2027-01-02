// Uyum testleri (tasarım §9.1): Okur'un ihtiyaç duyduğu her blok biçimi GERÇEK motora (LocalOnly) yazılıp
// geri okunur. Motor sürümü yükseltilirken ilk bu takım koşulur. KELAM_ANYTYPE_MOTORU (grpc-server yolu) yoksa
// bütün takım QSKIP olur. Tek motor + tek yerel hesap tüm takımı paylaşır; her test kendi nesnesini yaratır.
//
// Karşılaştırma BİREBİRDİR: okunan blok metni beklenenle harfi harfine eşit olmalıdır (işaret/kaçış farkı
// gizlenmez, `karsilastir` metni olduğu gibi kıyaslar). Motorun girdimizi kanonikleştirdiği yerler (örn. `_x_` → `*x*`,
// bağlantının kalının dışına alınması) ayrı testlerde ham dizgeyle sınanır ve motorun okuma metni kayda geçer.

#include <QtTest>

#include "cekirdek/Kaynaklar.h"
#include "cekirdek/anytype/AnyBlockCevirici.h"
#include "cekirdek/anytype/AnytypeIstemcisi.h"
#include "cekirdek/kulliyat/Kulliyat.h"
#include "yardimci/Varlik.h"

#include <QElapsedTimer>
#include <QFile>
#include <QJsonDocument>
#include <QTemporaryDir>
#include <QUuid>

#include <memory>

using namespace kelam;
using namespace kelam::anytype;
using namespace Qt::StringLiterals;

namespace {

// Blok kurucusu. `indent` mutlak derinliktir (belge biçimi); boş `id` motora bırakılır.
QJsonObject blok(const QString& tur, const QString& metin, int indent = 0, const QString& id = {})
{
    QJsonObject o{{u"type"_s, tur}, {u"text"_s, metin}};
    if (indent > 0)
        o[u"indent"_s] = indent;
    if (!id.isEmpty())
        o[u"id"_s] = id;
    return o;
}

// Kaçış çözücü: `\` + özel karakter → karakter. (Motor `_`'yi kaçışsız döndürür; kaçışlı da geçerlidir.)
QString coz(const QString& t)
{
    static const QString ozel = u"*\\`[]~<_&"_s;
    QString s;
    for (qsizetype i = 0; i < t.size(); ++i) {
        if (t[i] == u'\\' && i + 1 < t.size() && ozel.contains(t[i + 1]))
            ++i;
        s += t[i];
    }
    return s;
}

}  // namespace

class TstAnytypeUyum : public QObject {
    Q_OBJECT

    std::unique_ptr<QTemporaryDir> m_dizin;
    std::unique_ptr<AnytypeIstemcisi> m_i;
    QString m_alan;
    QString m_kelimeTuru;

    static QString motorYolu() { return qEnvironmentVariable("KELAM_ANYTYPE_MOTORU"); }

    // Kitap türünden yeni nesne (gizli okur_kitap_kimligi özelliğiyle); bloklar belge biçiminde.
    QString yeni(const QString& ad, const QJsonArray& bloklar, QString* kimlik = nullptr, const QString& tur = u"kitap"_s)
    {
        QString hata;
        const QString k = u"uyum:"_s + QUuid::createUuid().toString(QUuid::WithoutBraces);
        if (kimlik)
            *kimlik = k;
        QJsonObject props{{u"name"_s, ad}};
        if (tur == u"kitap"_s)
            props[u"okur_kitap_kimligi"_s] = k;
        QJsonObject belge{{u"type"_s, tur}, {u"properties"_s, props}};
        if (!bloklar.isEmpty())
            belge[u"blocks"_s] = bloklar;
        const QString id = m_i->nesneOlustur(m_alan, belge, k, &hata);
        if (id.isEmpty())
            qWarning() << "nesneOlustur:" << hata;
        return id;
    }

    QJsonArray oku(const QString& id)
    {
        QString hata;
        const auto o = m_i->nesneOku(m_alan, id, &hata);
        if (!o)
            qWarning() << "nesneOku:" << hata;
        return o ? o->value(u"blocks"_s).toArray() : QJsonArray();
    }

    std::optional<QJsonObject> yamala(const QString& id, const QJsonArray& islemler, QString* hata)
    {
        return m_i->yamala(m_alan, id, islemler, hata);
    }

    // Beklenen blok listesi ile okunanı karşılaştırır: tür, girinti, hiza, renkler, (verilmişse) kimlik ve
    // birebir metin.
    void karsilastir(const QJsonArray& okunan, const QJsonArray& beklenen)
    {
        QCOMPARE(okunan.size(), beklenen.size());
        for (int i = 0; i < beklenen.size(); ++i) {
            const QJsonObject b = beklenen[i].toObject(), o = okunan[i].toObject();
            const QByteArray n = QByteArray("blok ") + QByteArray::number(i);
            QVERIFY2(o.value(u"type"_s) == b.value(u"type"_s), n + " tür");
            QVERIFY2(o.value(u"indent"_s).toInt() == b.value(u"indent"_s).toInt(), n + " girinti");
            QVERIFY2(o.value(u"align"_s).toString(u"left"_s) == b.value(u"align"_s).toString(u"left"_s), n + " hiza");
            QVERIFY2(o.value(u"background_color"_s) == b.value(u"background_color"_s), n + " arka plan");
            QVERIFY2(o.value(u"color"_s) == b.value(u"color"_s), n + " renk");
            if (b.contains(u"id"_s))
                QVERIFY2(o.value(u"id"_s) == b.value(u"id"_s), n + " kimlik");
            // Metin BİREBİR aynı olmalı (kaçış/işaret farkı gizlenmez). Normalleştirme bekleyen testler (kaçış,
            // bağlantı iç içeliği) bu işlevi kullanmaz; ham dizgeleri kendileri sınar.
            QVERIFY2(o.value(u"text"_s).toString() == b.value(u"text"_s).toString(),
                qPrintable(QString::fromLatin1(n) + u" metin: "_s + o.value(u"text"_s).toString().left(120)));
        }
    }

    // Aranan sorgu dizinlemesi gecikebilir: sınırlı süre yokla.
    QJsonArray araBekle(const QString& tur, const QString& suzgec, int beklenen)
    {
        QString hata;
        QJsonArray s;
        QElapsedTimer t;
        t.start();
        do {
            s = m_i->ara(m_alan, tur, suzgec, &hata);
            if (!hata.isEmpty())
                qWarning() << "ara:" << hata;
            if (s.size() == beklenen && beklenen > 0)
                break;
            QTest::qWait(250);
        } while (t.elapsed() < (beklenen > 0 ? 10000 : 3000));
        return s;
    }

private slots:
    void initTestCase()
    {
        if (motorYolu().isEmpty())
            QSKIP("KELAM_ANYTYPE_MOTORU tanımsız; uyum testleri atlandı");
        m_dizin = std::make_unique<QTemporaryDir>();
        m_i = std::make_unique<AnytypeIstemcisi>();
        QString hata, ifade;
        QVERIFY2(m_i->baslat({motorYolu(), m_dizin->path(), std::chrono::seconds(30)}, &hata), qPrintable(hata));
        QVERIFY2(m_i->hesapOlustur(u"Okur Uyum"_s, AgKipi::YalnizYerel, &ifade, &hata).has_value(), qPrintable(hata));
        m_alan = m_i->alanOlustur(u"Uyum"_s, &hata);
        QVERIFY2(!m_alan.isEmpty(), qPrintable(hata));
        // Tür tanımı önce oluşturulan özelliğe başvurur (karar R5).
        QVERIFY2(!m_i->ozellikOlustur(m_alan,
                          QJsonObject{{u"key"_s, u"okur_kitap_kimligi"_s}, {u"name"_s, u"Okur Kitap Kimliği"_s},
                              {u"format"_s, u"text"_s}},
                          &hata)
                      .isEmpty(),
            qPrintable(hata));
        QVERIFY2(!m_i->turOlustur(m_alan,
                          QJsonObject{{u"name"_s, u"Kitap"_s}, {u"plural_name"_s, u"Kitaplar"_s},
                              {u"api_key"_s, u"kitap"_s}, {u"layout"_s, u"basic"_s},
                              {u"property_definitions"_s,
                                  QJsonArray{QJsonObject{
                                      {u"property"_s, u"okur_kitap_kimligi"_s}, {u"section"_s, u"hidden"_s}}}}},
                          &hata)
                      .isEmpty(),
            qPrintable(hata));
        QVERIFY2(!m_i->turOlustur(m_alan,
                          QJsonObject{{u"name"_s, u"Kelime"_s}, {u"plural_name"_s, u"Kelimeler"_s},
                              {u"api_key"_s, u"kelime"_s}, {u"layout"_s, u"basic"_s}},
                          &hata)
                      .isEmpty(),
            qPrintable(hata));
    }

    void cleanupTestCase()
    {
        if (m_i)
            m_i->kapat();
    }

    void test_motor_surumu_beklenen()
    {
        QFile f(QStringLiteral(KELAM_DEPO_KOKU "/masaustu/anytype/surum.json"));
        QVERIFY2(f.open(QIODevice::ReadOnly), qPrintable(f.fileName()));
        QString beklenen = QJsonDocument::fromJson(f.readAll()).object().value(u"surum"_s).toString();
        QVERIFY(!beklenen.isEmpty());
        QString hata;
        QString gercek = m_i->motorSurumu(&hata);
        QVERIFY2(!gercek.isEmpty(), qPrintable(hata));
        qInfo() << "motor sürümü:" << gercek << "beklenen:" << beklenen;
        if (beklenen.startsWith(u'v'))
            beklenen.remove(0, 1);
        if (gercek.startsWith(u'v'))
            gercek.remove(0, 1);
        QCOMPARE(gercek, beklenen);
    }

    void test_toggle_ve_cocuklari()
    {
        const QJsonArray b{blok(u"toggle"_s, u"Birinci Söz"_s, 0, u"t-0001"_s),
            blok(u"paragraph"_s, u"Birinci çocuk"_s, 1, u"t-0002"_s),
            blok(u"heading_3"_s, u"İkinci çocuk"_s, 1, u"t-0003"_s),
            blok(u"paragraph"_s, u"Üçüncü çocuk"_s, 1, u"t-0004"_s), blok(u"paragraph"_s, u"Toggle dışı"_s, 0, u"t-0005"_s)};
        const QString id = yeni(u"Toggle"_s, b);
        QVERIFY(!id.isEmpty());
        const QJsonArray o = oku(id);
        karsilastir(o, b);
        // Kimlikler aynı, çocuklar indent 1, toggle dışı kardeş indent 0.
        QCOMPARE(o[0].toObject().value(u"id"_s).toString(), u"t-0001"_s);
        QCOMPARE(o[3].toObject().value(u"indent"_s).toInt(), 1);
        QCOMPARE(o[4].toObject().value(u"indent"_s).toInt(), 0);
        // Metinler motorun kanonik biçiminde de aynen dönüyor mu (kayda geçer).
        for (int i = 0; i < b.size(); ++i)
            QCOMPARE(o[i].toObject().value(u"text"_s).toString(), b[i].toObject().value(u"text"_s).toString());
    }

    void test_dort_hizalama()
    {
        QJsonArray b;
        for (const QString& h : {u"left"_s, u"center"_s, u"right"_s, u"justify"_s}) {
            QJsonObject o = blok(u"paragraph"_s, u"Hiza "_s + h);
            o[u"align"_s] = h;
            b << o;
        }
        const QString id = yeni(u"Hiza"_s, b);
        QVERIFY(!id.isEmpty());
        const QJsonArray o = oku(id);
        karsilastir(o, b);
        // `left` varsayılandır: okununca ya yok ya "left".
        QVERIFY(o[0].toObject().value(u"align"_s).toString(u"left"_s) == u"left"_s);
        QCOMPARE(o[1].toObject().value(u"align"_s).toString(), u"center"_s);
        QCOMPARE(o[2].toObject().value(u"align"_s).toString(), u"right"_s);
        QCOMPARE(o[3].toObject().value(u"align"_s).toString(), u"justify"_s);
        qInfo() << "left hizası okununca:" << o[0].toObject().value(u"align"_s);
    }

    void test_basliklar_1_3()
    {
        const QJsonArray b{blok(u"heading_1"_s, u"Başlık bir"_s), blok(u"heading_2"_s, u"Başlık iki"_s),
            blok(u"heading_3"_s, u"Başlık üç"_s), blok(u"paragraph"_s, u"Gövde"_s)};
        const QString id = yeni(u"Başlıklar"_s, b);
        QVERIFY(!id.isEmpty());
        karsilastir(oku(id), b);
    }

    void test_arka_plan_ve_yazi_rengi()
    {
        QJsonObject a = blok(u"paragraph"_s, u"Arka planlı blok"_s);
        a[u"background_color"_s] = u"yellow"_s;
        QJsonObject y = blok(u"paragraph"_s, u"Yazı rengi kırmızı blok"_s);
        y[u"color"_s] = u"red"_s;
        const QJsonObject s = blok(u"paragraph"_s,
            u"önce <font color=\"red\">kırmızı</font> <font background=\"yellow\">sarı fon</font> "
            u"<font color=\"blue\" background=\"lime\">ikisi</font> <u>altı çizili</u> **kalın** *eğik* "
            u"<font background=\"ice\">**kalın fonlu**</font> son"_s);
        const QJsonArray b{a, y, s};
        const QString id = yeni(u"Renkler"_s, b);
        QVERIFY(!id.isEmpty());
        const QJsonArray o = oku(id);
        karsilastir(o, b);
        QCOMPARE(o[0].toObject().value(u"background_color"_s).toString(), u"yellow"_s);
        QCOMPARE(o[1].toObject().value(u"color"_s).toString(), u"red"_s);
        // Satır içi işaretlerin kanonik biçimi: motor aynı dizgeyi mi döndürüyor?
        const QString dondu = o[2].toObject().value(u"text"_s).toString();
        qInfo().noquote() << "satır içi gönderilen:" << s.value(u"text"_s).toString();
        qInfo().noquote() << "satır içi dönen     :" << dondu;
        QCOMPARE(dondu, s.value(u"text"_s).toString());
    }

    void test_nesne_baglantisi()
    {
        // Gerçek Kelime nesnesi.
        const QString kelime = yeni(u"Kelime sayfası"_s, {}, nullptr, u"kelime"_s);
        QVERIFY(!kelime.isEmpty());
        const QString baglanti = u"[hakikat](anytype://object?objectId=%1)"_s.arg(kelime);
        // Kanonik biçim (çevirici de böyle yazar): bağlantı en dışta, kalın/eğik içeride.
        const QString kanonik = u"Önce "_s + baglanti + u" sonra **kalın** [**hakikat**](anytype://object?objectId=%1) biter."_s.arg(kelime);
        const QJsonArray b{blok(u"paragraph"_s, kanonik)};
        const QString id = yeni(u"Bağlantı"_s, b);
        QVERIFY(!id.isEmpty());
        const QJsonArray o = oku(id);
        karsilastir(o, b);
        QCOMPARE(o[0].toObject().value(u"text"_s).toString(), kanonik);   // aynen döner

        // Motor normalleştirmesi (kayıt): bağlantı kalının İÇİNDE gelirse motor bağlantıyı dışa alır.
        const QString ic = u"**kalın %1**"_s.arg(baglanti);
        const QString id2 = yeni(u"Bağlantı iç içe"_s, {blok(u"paragraph"_s, ic)});
        QVERIFY(!id2.isEmpty());
        const QString dis = oku(id2)[0].toObject().value(u"text"_s).toString();
        qInfo().noquote() << "iç içe gönderilen:" << ic;
        qInfo().noquote() << "iç içe dönen     :" << dis;
        QCOMPARE(dis, u"**kalın** [**hakikat**](anytype://object?objectId=%1)"_s.arg(kelime));
    }

    void test_alinti_ve_callout()
    {
        QJsonObject c = blok(u"callout"_s, u"Dikkat: not"_s);
        c[u"icon"_s] = QJsonObject{{u"format"_s, u"emoji"_s}, {u"emoji"_s, u"💡"_s}};
        const QJsonArray b{blok(u"quote"_s, u"Bir alıntı"_s), c};
        const QString id = yeni(u"Alıntı"_s, b);
        QVERIFY(!id.isEmpty());
        const QJsonArray o = oku(id);
        karsilastir(o, b);
        QCOMPARE(o[1].toObject().value(u"icon"_s).toObject().value(u"emoji"_s).toString(), u"💡"_s);
    }

    void test_insert_inside_toggle()
    {
        const QJsonArray b{blok(u"toggle"_s, u"Başlık"_s, 0, u"tg-1"_s), blok(u"paragraph"_s, u"mevcut"_s, 1, u"tg-2"_s),
            blok(u"paragraph"_s, u"toggle dışı"_s, 0, u"tg-3"_s)};
        const QString id = yeni(u"İçine ekle"_s, b);
        QVERIFY(!id.isEmpty());
        QString hata;
        const QJsonArray islem{QJsonObject{{u"op"_s, u"insert_blocks"_s}, {u"inside"_s, u"tg-1"_s},
            {u"position"_s, u"last"_s},
            {u"blocks"_s, QJsonArray{blok(u"paragraph"_s, u"yeni bir"_s),
                              [] { auto o = blok(u"paragraph"_s, u"yeni iki (alt)"_s); o[u"relative_indent"_s] = 1; return o; }()}}}};
        const auto y = yamala(id, islem, &hata);
        QVERIFY2(y.has_value(), qPrintable(hata));
        const QJsonObject cb = y->value(u"created_blocks"_s).toObject();
        QCOMPARE(cb.size(), 2);
        QVERIFY(cb.contains(u"ops[0].blocks[0]"_s));
        QVERIFY(cb.contains(u"ops[0].blocks[1]"_s));
        const QJsonArray o = oku(id);
        // Toggle'ın çocuklarının sonuna, toggle dışı kardeşten ÖNCE.
        QCOMPARE(o.size(), 5);
        const QStringList sira{u"tg-1"_s, u"tg-2"_s, cb.value(u"ops[0].blocks[0]"_s).toString(),
            cb.value(u"ops[0].blocks[1]"_s).toString(), u"tg-3"_s};
        const QList<int> girinti{0, 1, 1, 2, 0};
        for (int i = 0; i < 5; ++i) {
            QCOMPARE(o[i].toObject().value(u"id"_s).toString(), sira[i]);
            QCOMPARE(o[i].toObject().value(u"indent"_s).toInt(), girinti[i]);
        }
        QCOMPARE(o[2].toObject().value(u"text"_s).toString(), u"yeni bir"_s);
        QCOMPARE(o[3].toObject().value(u"text"_s).toString(), u"yeni iki (alt)"_s);
    }

    void test_bolum_bolme()
    {
        // Bir toggle'ın son yarısı yeni bir toggle'a taşınır.
        QJsonArray b{blok(u"toggle"_s, u"Bölüm"_s, 0, u"a-0"_s)};
        for (int i = 1; i <= 6; ++i)
            b << blok(u"paragraph"_s, u"çocuk %1"_s.arg(i), 1, u"a-%1"_s.arg(i));
        b << blok(u"paragraph"_s, u"sonraki"_s, 0, u"a-9"_s);
        const QString id = yeni(u"Bölme"_s, b);
        QVERIFY(!id.isEmpty());
        QString hata;
        // Yeni toggle, eski toggle'ın hemen arkasına (sibling): çocuğundan sonra, dışarıda değil mi? Önce yerleştir.
        const auto y1 = yamala(id,
            QJsonArray{QJsonObject{{u"op"_s, u"insert_blocks"_s}, {u"before"_s, u"a-9"_s},
                {u"blocks"_s, QJsonArray{blok(u"toggle"_s, u"Bölüm (devam)"_s)}}}},
            &hata);
        QVERIFY2(y1.has_value(), qPrintable(hata));
        const QString yeniToggle = y1->value(u"created_blocks"_s).toObject().value(u"ops[0].blocks[0]"_s).toString();
        QVERIFY(!yeniToggle.isEmpty());
        // Çocuk 4..6'yı sırayla yeni toggle'ın içine taşı (tek PATCH).
        QJsonArray tasi;
        for (int i = 4; i <= 6; ++i)
            tasi << QJsonObject{{u"op"_s, u"move_block"_s}, {u"id"_s, u"a-%1"_s.arg(i)}, {u"inside"_s, yeniToggle},
                {u"position"_s, u"last"_s}};
        const auto y2 = yamala(id, tasi, &hata);
        QVERIFY2(y2.has_value(), qPrintable(hata));
        const QJsonArray o = oku(id);
        const QStringList sira{u"a-0"_s, u"a-1"_s, u"a-2"_s, u"a-3"_s, yeniToggle, u"a-4"_s, u"a-5"_s, u"a-6"_s, u"a-9"_s};
        const QList<int> girinti{0, 1, 1, 1, 0, 1, 1, 1, 0};
        QCOMPARE(o.size(), sira.size());
        for (int i = 0; i < sira.size(); ++i) {
            QVERIFY2(o[i].toObject().value(u"id"_s).toString() == sira[i], qPrintable(u"sıra %1"_s.arg(i)));
            QVERIFY2(o[i].toObject().value(u"indent"_s).toInt() == girinti[i], qPrintable(u"girinti %1"_s.arg(i)));
        }
        // Taşınan bloklar kimliğini ve metnini korur.
        QCOMPARE(o[5].toObject().value(u"text"_s).toString(), u"çocuk 4"_s);
        QCOMPARE(o[6].toObject().value(u"text"_s).toString(), u"çocuk 5"_s);
        QCOMPARE(o[7].toObject().value(u"text"_s).toString(), u"çocuk 6"_s);
        // after/before hedefleri de çalışmalı: a-1'i a-3'ün arkasına al.
        const auto y3 = yamala(id, QJsonArray{QJsonObject{{u"op"_s, u"move_block"_s}, {u"id"_s, u"a-1"_s}, {u"after"_s, u"a-3"_s}}}, &hata);
        QVERIFY2(y3.has_value(), qPrintable(hata));
        const QJsonArray o2 = oku(id);
        QCOMPARE(o2[3].toObject().value(u"id"_s).toString(), u"a-1"_s);
        QCOMPARE(o2[3].toObject().value(u"indent"_s).toInt(), 1);
        // Üçüncü PATCH'ten sonra tam sıra: a-1, a-3'ün arkasına geçti.
        const QStringList sira2{u"a-0"_s, u"a-2"_s, u"a-3"_s, u"a-1"_s, yeniToggle, u"a-4"_s, u"a-5"_s, u"a-6"_s, u"a-9"_s};
        QCOMPARE(o2.size(), sira2.size());
        for (int i = 0; i < sira2.size(); ++i) {
            QVERIFY2(o2[i].toObject().value(u"id"_s).toString() == sira2[i], qPrintable(u"sıra2 %1"_s.arg(i)));
            QVERIFY2(o2[i].toObject().value(u"indent"_s).toInt() == girinti[i], qPrintable(u"girinti2 %1"_s.arg(i)));
        }
    }

    void test_delete_recursive()
    {
        const QJsonArray b{blok(u"toggle"_s, u"Silinecek"_s, 0, u"d-0"_s), blok(u"paragraph"_s, u"c1"_s, 1, u"d-1"_s),
            blok(u"paragraph"_s, u"c1.1"_s, 2, u"d-2"_s), blok(u"paragraph"_s, u"kalan"_s, 0, u"d-3"_s)};
        const QString id = yeni(u"Silme"_s, b);
        QVERIFY(!id.isEmpty());
        QString hata;
        // Çocuklu blok recursive olmadan silinmez (motor reddeder).
        const auto red = yamala(id, QJsonArray{QJsonObject{{u"op"_s, u"delete_block"_s}, {u"id"_s, u"d-0"_s}}}, &hata);
        qInfo().noquote() << "recursive'siz silme:" << (!red ? hata : u"KABUL"_s);
        QVERIFY2(!red.has_value(), "çocuklu blok recursive olmadan silinmemeliydi");
        QCOMPARE(oku(id).size(), 4);
        hata.clear();
        const auto y = yamala(id, QJsonArray{QJsonObject{{u"op"_s, u"delete_block"_s}, {u"id"_s, u"d-0"_s}, {u"recursive"_s, true}}}, &hata);
        QVERIFY2(y.has_value(), qPrintable(hata));
        const QJsonArray o = oku(id);
        QCOMPARE(o.size(), 1);
        QCOMPARE(o[0].toObject().value(u"id"_s).toString(), u"d-3"_s);
    }

    void test_update_block_metin()
    {
        const QJsonArray b{blok(u"paragraph"_s, u"eski metin"_s, 0, u"u-1"_s), blok(u"paragraph"_s, u"dokunulmaz"_s, 0, u"u-2"_s)};
        const QString id = yeni(u"Güncelle"_s, b);
        QVERIFY(!id.isEmpty());
        QString hata;
        const auto y = yamala(id,
            QJsonArray{QJsonObject{{u"op"_s, u"update_block"_s}, {u"id"_s, u"u-1"_s},
                {u"set"_s, QJsonObject{{u"text"_s, u"yeni **kalın** metin"_s}}}}},
            &hata);
        QVERIFY2(y.has_value(), qPrintable(hata));
        const QJsonArray o = oku(id);
        QCOMPARE(o.size(), 2);
        QCOMPARE(o[0].toObject().value(u"id"_s).toString(), u"u-1"_s);
        QCOMPARE(o[0].toObject().value(u"text"_s).toString(), u"yeni **kalın** metin"_s);
        QCOMPARE(o[1].toObject().value(u"text"_s).toString(), u"dokunulmaz"_s);
    }

    // Görev 9b düzeltme turu 1, I1: vurgu notunun zemini `update_block` ile değişir (`set {background_color}`): ver,
    // başka renge çevir, "default" ile kaldır; metin ve öbür blok dokunulmaz.
    void test_update_block_zemin()
    {
        const QJsonArray b{blok(u"paragraph"_s, u"vurgunun notu"_s, 0, u"z-1"_s), blok(u"paragraph"_s, u"komşu"_s, 0, u"z-2"_s)};
        const QString id = yeni(u"Zemin"_s, b);
        QVERIFY(!id.isEmpty());
        for (const QString& renk : {u"lime"_s, u"orange"_s, u"default"_s}) {
            QString hata;
            const auto y = yamala(id,
                QJsonArray{QJsonObject{{u"op"_s, u"update_block"_s}, {u"id"_s, u"z-1"_s},
                    {u"set"_s, QJsonObject{{u"background_color"_s, renk}}}}},
                &hata);
            QVERIFY2(y.has_value(), qPrintable(renk + u": "_s + hata));
            const QJsonArray o = oku(id);
            QCOMPARE(o.size(), 2);
            const QString okunan = o[0].toObject().value(u"background_color"_s).toString();
            qInfo().noquote() << "update_block background_color" << renk << "→ geri okunan" << (okunan.isEmpty() ? u"(yok)"_s : okunan);
            QCOMPARE(okunan.isEmpty() ? u"default"_s : okunan, renk);
            QCOMPARE(o[0].toObject().value(u"text"_s).toString(), u"vurgunun notu"_s);
            QVERIFY(o[1].toObject().value(u"background_color"_s).toString().isEmpty());
        }
    }

    void test_gizli_ozellikle_tekil_arama()
    {
        QString k1, k2;
        const QString n1 = yeni(u"Aranan bir"_s, {blok(u"paragraph"_s, u"x"_s)}, &k1);
        const QString n2 = yeni(u"Aranan iki"_s, {blok(u"paragraph"_s, u"y"_s)}, &k2);
        QVERIFY(!n1.isEmpty() && !n2.isEmpty());
        const QJsonArray s = araBekle(u"kitap"_s, u"okur_kitap_kimligi = \"%1\""_s.arg(k1), 1);
        QCOMPARE(s.size(), 1);
        QCOMPARE(s[0].toObject().value(u"id"_s).toString(), n1);
        const QJsonArray s2 = araBekle(u"kitap"_s, u"okur_kitap_kimligi = \"%1\""_s.arg(k2), 1);
        QCOMPARE(s2.size(), 1);
        QCOMPARE(s2[0].toObject().value(u"id"_s).toString(), n2);
        // Olmayan kimlik → 0 sonuç.
        const QJsonArray yok = araBekle(u"kitap"_s, u"okur_kitap_kimligi = \"uyum:yok\""_s, 0);
        QCOMPARE(yok.size(), 0);
    }

    // HARFİ HARFİNE: kacis'lı metin motordan, motorun kanonik kaçışıyla ama işarete dönüşmeden gelir. Ham dönen
    // dizge birebir sınanır; `coz` yalnızca ikincil denetimdir (ham metin geri kazanılır).
    void test_ozel_karakterler_harfi_harfine()
    {
        const QString ham = u"a_b_c *yıldız* [köşe] <açı> ters\\bölü ~dalga~ _eğik_ snake_case_ad bayt\\*son \\_x"_s;
        const QJsonArray b{blok(u"paragraph"_s, kacis(ham))};
        const QString id = yeni(u"Kaçış"_s, b);
        QVERIFY(!id.isEmpty());
        const QJsonArray o = oku(id);
        QCOMPARE(o.size(), 1);
        const QString dondu = o[0].toObject().value(u"text"_s).toString();
        qInfo().noquote() << "kaçışlı gönderilen:" << b[0].toObject().value(u"text"_s).toString();
        qInfo().noquote() << "kaçışlı dönen     :" << dondu;
        // Kaçışlı kalanlar (kaçışsız hâlleri işaret olurdu): işarete DÖNÜŞMEMİŞ olmalı.
        QVERIFY2(dondu.contains(u"\\*yıldız\\*"_s), qPrintable(dondu));
        QVERIFY2(!dondu.contains(u" *yıldız*"_s), "yıldızlı metin eğik işarete dönüştü");
        QVERIFY2(dondu.contains(u"\\[köşe"_s), qPrintable(dondu));
        QVERIFY2(dondu.contains(u"\\<açı>"_s), qPrintable(dondu));
        QVERIFY2(dondu.contains(u"\\_eğik\\_"_s), qPrintable(dondu));
        QVERIFY2(!dondu.contains(u" *eğik*"_s), "`_eğik_` metni eğik işarete dönüştü");
        // Motorun kaçışsız döndürdüğü (belirsizlik yok) biçimler.
        QVERIFY2(dondu.contains(u"a_b_c "_s), qPrintable(dondu));
        QVERIFY2(dondu.contains(u"snake_case_ad"_s), qPrintable(dondu));
        QVERIFY2(dondu.contains(u"köşe] "_s), qPrintable(dondu));   // `\]` → `]`
        QVERIFY2(dondu.contains(u" ~dalga~ "_s), qPrintable(dondu));   // `\~` → `~`
        QVERIFY2(dondu.contains(u"ters\\bölü"_s), qPrintable(dondu));   // `\\b` → `\b`
        // Tam kanonik dizge (kayıt; yükseltmede değişirse burada görülür).
        QCOMPARE(dondu,
            u"a_b_c \\*yıldız\\* \\[köşe] \\<açı> ters\\bölü ~dalga~ \\_eğik\\_ snake_case_ad bayt\\\\\\*son \\\\\\_x"_s);
        // İkincil: kaçışlar çözülünce ham metin.
        QCOMPARE(coz(dondu), ham);
    }

    // İŞARET NORMALLEŞTİRMESİ (kaçışsız girdi): motor `_x_`'i eğik kanonik biçimine çevirir.
    void test_alt_cizgi_egik_normallesir()
    {
        const QString id = yeni(u"Alt çizgi"_s, {blok(u"paragraph"_s, u"_eğik_ ve **kalın**"_s)});
        QVERIFY(!id.isEmpty());
        const QString e = oku(id)[0].toObject().value(u"text"_s).toString();
        qInfo().noquote() << "`_eğik_` döndü:" << e;
        QCOMPARE(e, u"*eğik* ve **kalın**"_s);
    }

    // Çevirici → motor → okuma, dipnot + bağlantı + vurgu: SPEC §8.3 adım 5 kanonik sırası (bağlantı > font > ** ) motorun
    // okuma metniyle BİREBİR aynıdır (gri yazı rengi dilim katmanında; bağlantı dışta, font içte, `**` en içte).
    void test_dipnot_baglanti_vurgu_kanonik()
    {
        const QString kelime = yeni(u"Kelime"_s, {}, nullptr, u"kelime"_s);
        QVERIFY(!kelime.isEmpty());
        Bolum b;
        QString metin;
        auto parca = [&](const QString& m, bool kalin = false, const QString& anlam = {}) {
            Parca p;
            p.bas = int(metin.size());
            p.metin = m;
            p.kalin = kalin;
            p.anlam = anlam;
            metin += m;
            return p;
        };
        Blok dipnot;
        dipnot.tur = BlokTuru::Dipnot;
        dipnot.parcalar = {parca(u"Nur "_s), parca(u"hakikat"_s, true, u"hakikat"_s), parca(u" son"_s)};
        Blok dipnot2;   // iki satırlı, ikinci satırın tamamı arka planlı: gri+arka plan TEK etikette birleşir
        dipnot2.tur = BlokTuru::Dipnot;
        Parca sonu;
        sonu.bas = 0;
        sonu.metin = u"\n"_s;
        sonu.tur = ParcaTuru::SatirSonu;
        const Parca bir = parca(u"bir"_s);
        Parca sonu2 = sonu;
        sonu2.bas = int(metin.size());
        metin += u"\n"_s;
        const Parca ab = parca(u"ab"_s);
        dipnot2.parcalar = {bir, sonu2, ab};
        Sayfa s;
        s.dipnotlar = {dipnot, dipnot2};
        b.metin = metin;
        b.sayfalar = {s};
        CeviriAyari ayar;
        ayar.kelimeNesnesi = [&](const QString&) { return kelime; };
        ayar.vurgular << VurguAraligi{ab.bas, ab.bas + 2, u"#9DAFC1"_s, false};   // ikinci dipnotun ikinci satırı
        const QJsonArray bloklar = bolumBloklari(b, ayar, 0);
        QCOMPARE(bloklar.size(), 2);
        const QString beklenen1 = u"<font color=\"grey\">¹ Nur </font>[<font color=\"grey\">**hakikat**</font>]"_s
            + u"(anytype://object?objectId=%1)<font color=\"grey\"> son</font>"_s.arg(kelime);
        const QString beklenen2 = u"<font color=\"grey\">² bir</font>\n<font color=\"grey\" background=\"%1\">ab</font>"_s.arg(anytypeRengi(u"#9DAFC1"_s));
        QCOMPARE(bloklar[0].toObject().value(u"text"_s).toString(), beklenen1);
        QCOMPARE(bloklar[1].toObject().value(u"text"_s).toString(), beklenen2);
        const QString id = yeni(u"Dipnot"_s, bloklar);
        QVERIFY(!id.isEmpty());
        const QJsonArray o = oku(id);
        QCOMPARE(o.size(), 2);
        QCOMPARE(o[0].toObject().value(u"text"_s).toString(), beklenen1);   // motor aynen döndürür
        QCOMPARE(o[1].toObject().value(u"text"_s).toString(), beklenen2);

        // Eski iç içelik (font dışta, bağlantı içte) motorca kanoniğe çevrilir: çeviricinin artık yazdığı biçim budur.
        const QString eski = u"<font color=\"grey\">¹ **kalın** [hakikat](anytype://object?objectId=%1) son</font>"_s.arg(kelime);
        const QString id2 = yeni(u"Dipnot eski"_s, {blok(u"paragraph"_s, eski)});
        QCOMPARE(oku(id2)[0].toObject().value(u"text"_s).toString(),
            u"<font color=\"grey\">¹ **kalın** </font>[<font color=\"grey\">hakikat</font>](anytype://object?objectId=%1)"_s.arg(kelime)
                + u"<font color=\"grey\"> son</font>"_s);
    }

    // `]` ve `~`: çevirici hep kaçışlar (`\]`, `\~`); motor okumada gereksiz kaçışları kaldırır. NORMALLEŞTİRME (kayıt):
    // `]` bağlantı etiketi DIŞINDA kaçışsız döner, etiket İÇİNDE `\]` kalır; `~` yalnız bitişik başka `~` ile ya da
    // işaret sınırında kaçışlı kalır. Aşama 1 karşılaştırmayı bu okuma metnine göre yapar.
    void test_koseli_kapama_ve_dalga_motor_okumasi()
    {
        const QString kelime = yeni(u"Kelime"_s, {}, nullptr, u"kelime"_s);
        const QString ham = u"a ] b ~ c ~~ d ~"_s;
        const QString id = yeni(u"Köşeli dalga"_s, {blok(u"paragraph"_s, kacis(ham))});
        QVERIFY(!id.isEmpty());
        QCOMPARE(kacis(ham), u"a \\] b \\~ c \\~\\~ d \\~"_s);
        QCOMPARE(oku(id)[0].toObject().value(u"text"_s).toString(), u"a ] b ~ c \\~\\~ d ~"_s);

        const QString baglantili = nesneBaglantisi(u"a]b ~ c"_s, kelime);
        const QString id2 = yeni(u"Etiket"_s, {blok(u"paragraph"_s, baglantili)});
        QCOMPARE(oku(id2)[0].toObject().value(u"text"_s).toString(),
            u"[a\\]b ~ c](anytype://object?objectId=%1)"_s.arg(kelime));
    }

    // `&`: görünür `&amp;`/`&lt;` metni çeviriciden `\&amp;` olarak çıkar ve motordan AYNEN döner (varlığa dönüşmez);
    // varlık olmayan `&` kaçışsız yazılır ve kaçışsız döner.
    void test_ve_isareti_varlik_metni_aynen_doner()
    {
        const QString ham = u"R&amp;D &lt;b&gt; A & B &#65; &x"_s;
        const QString gonderilen = kacis(ham);
        QCOMPARE(gonderilen, u"R\\&amp;D \\&lt;b\\&gt; A & B \\&#65; &x"_s);
        const QString id = yeni(u"Ve"_s, {blok(u"paragraph"_s, gonderilen)});
        QVERIFY(!id.isEmpty());
        const QString dondu = oku(id)[0].toObject().value(u"text"_s).toString();
        QCOMPARE(dondu, gonderilen);
        QCOMPARE(coz(dondu), ham);   // görünür metin: `&amp;` hâlâ `&amp;`
        // Kaçışsız girilseydi varlık çözülürdü (kayıt): bu yüzden çevirici kaçışlar.
        const QString id2 = yeni(u"Ve çıplak"_s, {blok(u"paragraph"_s, u"R&amp;D &lt;b"_s)});
        QCOMPARE(oku(id2)[0].toObject().value(u"text"_s).toString(), u"R&D \\<b"_s);
    }

    void test_buyuk_bolum_parcali_yazim()
    {
        sinama::kulliyatGerek();
        const Kulliyat kulliyat(Kaynaklar::herkulKoku());
        const auto kitap = kulliyat.kitap(u"herkul:risale:sozler"_s);
        QVERIFY(kitap);
        // En uzun bölüm (en çok blok üreten).
        const int n = int(kulliyat.bolumler(*kitap).size());
        QJsonArray hepsi;
        Bolum enUzun;
        qsizetype enCok = -1;
        for (int i = 0; i < n; ++i) {
            const Bolum b = kulliyat.bolum(*kitap, i);
            qsizetype blokSayisi = 0;
            for (const Sayfa& s : b.sayfalar)
                blokSayisi += s.bloklar.size() + s.dipnotlar.size() + 1;
            if (blokSayisi > enCok) {
                enCok = blokSayisi;
                enUzun = b;
            }
        }
        // Birkaç sözcüğü gerçek Kelime nesnelerine eşle.
        QHash<QString, QString> nesneler;
        QStringList kelimeNesneleri;
        for (int i = 0; i < 3; ++i) {
            const QString k = yeni(u"Kelime %1"_s.arg(i), {}, nullptr, u"kelime"_s);
            QVERIFY(!k.isEmpty());
            kelimeNesneleri << k;
        }
        CeviriAyari ayar;
        ayar.kelimeNesnesi = [&](const QString& anahtar) -> QString {
            if (const auto it = nesneler.constFind(anahtar); it != nesneler.constEnd())
                return it.value();
            if (nesneler.size() >= kelimeNesneleri.size())
                return {};
            return nesneler[anahtar] = kelimeNesneleri[nesneler.size()];
        };
        const QJsonArray cevrilen = bolumBloklari(enUzun, ayar, 1);
        QVERIFY(cevrilen.size() > 256);   // parçalama gerçekten sınanıyor
        qInfo() << "en uzun bölüm:" << enUzun.sira << "blok:" << cevrilen.size() << "bağlantılı sözcük:" << nesneler.size();

        // Toggle'ı çocuksuz yarat; çocuklar geçidin bloklariEkle'siyle (256'lık işlemler) eklenir.
        const QString id = yeni(u"Büyük bölüm"_s, {blok(u"toggle"_s, u"Bölüm"_s, 0, u"buyuk-0"_s)});
        QVERIFY(!id.isEmpty());
        QElapsedTimer t;
        t.start();
        QString yazHata;
        QStringList olusan;
        QVERIFY2(m_i->bloklariEkle(m_alan, id, u"buyuk-0"_s, cevrilen, &olusan, &yazHata), qPrintable(yazHata));
        QCOMPARE(olusan.size(), cevrilen.size());
        const qint64 yazimMs = t.elapsed();
        t.restart();
        const QJsonArray o = oku(id);
        const qint64 okumaMs = t.elapsed();
        qInfo() << "büyük bölüm yazım ms:" << yazimMs << "okuma ms:" << okumaMs << "okunan blok:" << o.size();
        QCOMPARE(o.size(), cevrilen.size() + 1);   // + toggle
        QCOMPARE(o[0].toObject().value(u"id"_s).toString(), u"buyuk-0"_s);
        for (int i = 0; i < cevrilen.size(); ++i)   // dönen kimlikler blok sırasıyla aynı
            QVERIFY2(o[i + 1].toObject().value(u"id"_s).toString() == olusan[i], qPrintable(u"kimlik %1"_s.arg(i)));
        // Sıra, tür, girinti, hiza ve metin (çözülmüş) bire bir aynı.
        int bagli = 0;
        for (int i = 0; i < cevrilen.size(); ++i) {
            const QJsonObject b = cevrilen[i].toObject(), r = o[i + 1].toObject();
            QVERIFY2(r.value(u"type"_s) == b.value(u"type"_s), qPrintable(u"tür %1"_s.arg(i)));
            QVERIFY2(r.value(u"indent"_s).toInt() == 1, qPrintable(u"girinti %1"_s.arg(i)));
            QVERIFY2(r.value(u"align"_s).toString(u"left"_s) == b.value(u"align"_s).toString(u"left"_s),
                qPrintable(u"hiza %1"_s.arg(i)));
            const QString bm = b.value(u"text"_s).toString(), rm = r.value(u"text"_s).toString();
            if (bm != rm)
                qInfo().noquote() << "kanonik fark" << i << ":" << bm.left(200) << "=>" << rm.left(200);
            QVERIFY2(rm == bm, qPrintable(u"metin %1: %2 <> %3"_s.arg(i).arg(bm.left(200), rm.left(200))));
            bagli += rm.contains(u"anytype://object?objectId="_s);
        }
        qInfo() << "bağlantı içeren blok:" << bagli;
        QVERIFY(bagli > 0);
    }
};

QTEST_GUILESS_MAIN(TstAnytypeUyum)
#include "tst_anytype_uyum.moc"

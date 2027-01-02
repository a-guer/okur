// Okuma araçları Task 8: mühürlü kutu (SealedBox) açma ve yönetici imzası (Signed) doğrulama. Fikstür
// tests/veri/muhur/fikstur.json, araclar/muhur-fikstur.py ile sunucunun gerçek seal_box'ı (server/forest_server.py)
// ve Orman Takip'in imza biçimiyle üretilmiştir; masaüstü aynı baytları açıp doğrulamalı. Anahtarlar yalnız sınama
// anahtarlarıdır (sunucu sınamalarının parolası, sabit skalerli okuyucu).

#include <QtTest>

#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

#include "cekirdek/hesap/OkuyucuAnahtari.h"
#include "cekirdek/plan/Muhur.h"

#include <openssl/err.h>

using namespace kelam;

class MuhurTest : public QObject {
    Q_OBJECT

    QJsonObject f;
    QByteArray ozelDer, yonetici;

    QString kutu(const char* ad) const { return f.value(QLatin1String(ad)).toObject().value(u"kutu").toString(); }
    QString content(const char* ad) const { return f.value(QLatin1String(ad)).toObject().value(u"content").toString(); }
    static QByteArray b64(const QJsonValue& v) { return QByteArray::fromBase64(v.toString().toLatin1()); }

private slots:
    void initTestCase()
    {
        QFile d(QStringLiteral(KELAM_DEPO_KOKU "/masaustu/tests/veri/muhur/fikstur.json"));
        QVERIFY(d.open(QIODevice::ReadOnly));
        f = QJsonDocument::fromJson(d.readAll()).object();
        QVERIFY(!f.isEmpty());
        ozelDer = b64(f.value(u"okuyucuOzelDer"));
        yonetici = b64(f.value(u"yoneticiNoktasi"));
        QVERIFY(!ozelDer.isEmpty());
    }

    void fikstur_yonetici_python_ile_ayni()
    {
        QCOMPARE(yonetici.size(), 65);
        QVERIFY(OkuyucuAnahtari::gecerliMi(yonetici));
        // Okuyucu özel anahtarı fikstürdeki noktayla uyuşur (Python'un PKCS#8'i OpenSSL'de okunur).
        const auto acik = OkuyucuAnahtari::ozeldenAcik(ozelDer);
        QVERIFY(acik.has_value());
        QCOMPARE(*acik, b64(f.value(u"okuyucuNoktasi")));
    }

    void liste_acilir_ve_dogrulanir()
    {
        const auto c = muhur::yoneticidenAc(ozelDer, yonetici, kutu("liste"), QStringLiteral("planlist:KK-0001"));
        QVERIFY(c.has_value());
        QCOMPARE(*c, content("liste"));
        QVERIFY(c->contains(u"\"plans\""));
    }

    void plan_acilir()
    {
        const auto c = muhur::yoneticidenAc(ozelDer, yonetici, kutu("plan"), QStringLiteral("plan:KK-0001:plan-0001:3"));
        QVERIFY(c.has_value());
        QCOMPARE(*c, content("plan"));
        // UTF-8 içerik ve içerikteki "\/" kaçışı (Takip putPlan: org.json plan.toString()) birebir döner; JSON olarak
        // okununca "/" olur.
        QVERIFY(c->contains(u"Sözler"));
        QVERIFY(c->contains(uR"(OEBPS\/Text\/bolum-001.xhtml)"));
        const QJsonObject plan = QJsonDocument::fromJson(c->toUtf8()).object();
        const QJsonObject hedef = plan.value(u"gunler").toArray().first().toObject().value(u"hedef").toObject();
        QCOMPARE(hedef.value(u"href").toString(), QStringLiteral("OEBPS/Text/bolum-001.xhtml"));
    }

    void baska_anahtarla_imzali_reddedilir()
    {
        const QString baglam = QStringLiteral("planlist:KK-0001");
        // Kutu okuyucuya doğru mühürlü: reddeden imzadır.
        const auto acik = muhur::kutuAc(ozelDer, kutu("baskaYonetici"), baglam);
        QVERIFY(acik.has_value());
        QVERIFY(!muhur::imzaDogrula(yonetici, *acik, baglam).has_value());
        QVERIFY(!muhur::yoneticidenAc(ozelDer, yonetici, kutu("baskaYonetici"), baglam).has_value());
        // Gerçek liste de başka yönetici noktasıyla doğrulanmaz.
        QVERIFY(!muhur::yoneticidenAc(ozelDer, OkuyucuAnahtari::uret().acikNokta, kutu("liste"), baglam).has_value());
    }

    void baska_baglamda_acilmaz()
    {
        QVERIFY(!muhur::yoneticidenAc(ozelDer, yonetici, kutu("plan"), QStringLiteral("plan:KK-0001:plan-0001:4"))
                     .has_value());
        QVERIFY(!muhur::yoneticidenAc(ozelDer, yonetici, kutu("liste"), QStringLiteral("planlist:KK-0002"))
                     .has_value());
        QVERIFY(!muhur::kutuAc(ozelDer, kutu("liste"), QStringLiteral("planlist:KK-0002")).has_value());
        QVERIFY(!muhur::kutuAc(ozelDer, kutu("plan"), QStringLiteral("planlist:KK-0001")).has_value());
        // Kutu doğru bağlamda açılsa da imza başka bağlam için geçmez.
        const auto acik = muhur::kutuAc(ozelDer, kutu("liste"), QStringLiteral("planlist:KK-0001"));
        QVERIFY(acik.has_value());
        QVERIFY(!muhur::imzaDogrula(yonetici, *acik, QStringLiteral("planlist:KK-0002")).has_value());
        QVERIFY(!muhur::imzaDogrula(yonetici, *acik, QStringLiteral("plan:KK-0001:plan-0001:3")).has_value());
    }

    void baska_anahtarla_acilmaz()
    {
        const auto baska = OkuyucuAnahtari::uret();
        QVERIFY(!muhur::kutuAc(baska.ozelDer, kutu("liste"), QStringLiteral("planlist:KK-0001")).has_value());
        QVERIFY(!muhur::kutuAc(QByteArray("bozuk der"), kutu("liste"), QStringLiteral("planlist:KK-0001")).has_value());
        QVERIFY(!muhur::kutuAc(QByteArray(), kutu("liste"), QStringLiteral("planlist:KK-0001")).has_value());
        // DER'in arkasına eklenmiş artık bayt kabul edilmez.
        QVERIFY(!muhur::kutuAc(ozelDer + '\0', kutu("liste"), QStringLiteral("planlist:KK-0001")).has_value());
    }

    void bozuk_etiket_acilmaz()
    {
        QVERIFY(!muhur::kutuAc(ozelDer, kutu("bozukEtiket"), QStringLiteral("planlist:KK-0001")).has_value());
        // Şifreli metnin ve nonce'un tek biti de.
        QByteArray ham = QByteArray::fromBase64(kutu("liste").toLatin1());
        for (int i : {1 + 65, 1 + 65 + muhur::NONCE, int(ham.size()) - muhur::ETIKET - 1}) {
            QByteArray b = ham;
            b[i] = char(b[i] ^ 0x01);
            QVERIFY2(!muhur::kutuAc(ozelDer, QString::fromLatin1(b.toBase64()), QStringLiteral("planlist:KK-0001"))
                          .has_value(),
                     qPrintable(QString::number(i)));
        }
    }

    void kisa_ya_da_surumsuz_kutu()
    {
        const QString baglam = QStringLiteral("planlist:KK-0001");
        const QByteArray ham = QByteArray::fromBase64(kutu("liste").toLatin1());
        QVERIFY(ham.size() > muhur::EK);
        QVERIFY(!muhur::kutuAc(ozelDer, QString::fromLatin1(ham.left(muhur::EK - 1).toBase64()), baglam).has_value());
        QVERIFY(!muhur::kutuAc(ozelDer, QString::fromLatin1(ham.left(muhur::EK).toBase64()), baglam).has_value());
        QByteArray surum = ham;
        surum[0] = 2;
        QVERIFY(!muhur::kutuAc(ozelDer, QString::fromLatin1(surum.toBase64()), baglam).has_value());
        surum[0] = 0;
        QVERIFY(!muhur::kutuAc(ozelDer, QString::fromLatin1(surum.toBase64()), baglam).has_value());
    }

    void egri_disi_nokta_acilmaz()
    {
        const QString baglam = QStringLiteral("planlist:KK-0001");
        const QByteArray ham = QByteArray::fromBase64(kutu("liste").toLatin1());
        QByteArray disari = ham;
        disari[65] = char(disari[65] ^ 0x01);   // y'nin son biti: nokta eğriden çıkar
        QVERIFY(!muhur::kutuAc(ozelDer, QString::fromLatin1(disari.toBase64()), baglam).has_value());
        QByteArray sikistirilmis = ham;
        sikistirilmis[1] = 0x02;   // 65 baytta sıkıştırılmış önek geçersiz
        QVERIFY(!muhur::kutuAc(ozelDer, QString::fromLatin1(sikistirilmis.toBase64()), baglam).has_value());
        QByteArray sifir = ham;
        std::fill(sifir.begin() + 2, sifir.begin() + 66, '\0');   // (0, 0)
        QVERIFY(!muhur::kutuAc(ozelDer, QString::fromLatin1(sifir.toBase64()), baglam).has_value());
    }

    void gecersiz_base64()
    {
        const QString baglam = QStringLiteral("planlist:KK-0001");
        const QString k = kutu("liste");
        QVERIFY(muhur::kutuAc(ozelDer, k, baglam).has_value());
        QVERIFY(!muhur::kutuAc(ozelDer, QString(), baglam).has_value());
        QVERIFY(!muhur::kutuAc(ozelDer, QStringLiteral("!!!!"), baglam).has_value());
        QVERIFY(!muhur::kutuAc(ozelDer, k.left(k.size() / 2) + u'*' + k.mid(k.size() / 2 + 1), baglam).has_value());
        QVERIFY(!muhur::kutuAc(ozelDer, k.left(40) + u' ' + k.mid(40), baglam).has_value());
        QVERIFY(!muhur::kutuAc(ozelDer, k + u'\n', baglam).has_value());
        QVERIFY(!muhur::kutuAc(ozelDer, k.left(k.size() - 1), baglam).has_value());   // eksik dolgu
        QVERIFY(!muhur::kutuAc(ozelDer, k.left(40) + u'ş' + k.mid(41), baglam).has_value());
        QVERIFY(!muhur::kutuAc(ozelDer, k.left(40) + u'=' + k.mid(41), baglam).has_value());
    }

    void imza_alani_birebir()
    {
        const QString baglam = QStringLiteral("plan:KK-0001:plan-0001:3");
        const auto imzali = muhur::kutuAc(ozelDer, kutu("plan"), baglam);
        QVERIFY(imzali.has_value());
        QCOMPARE(muhur::imzaDogrula(yonetici, *imzali, baglam), std::optional<QString>(content("plan")));

        QJsonObject belge = QJsonDocument::fromJson(*imzali).object();
        const QString icerik = belge.value(u"content").toString();
        // content tek bayt değişince.
        QString degisik = icerik;
        degisik[degisik.size() - 2] = QChar(degisik.at(degisik.size() - 2).unicode() ^ 1);
        QJsonObject b = belge;
        b.insert(u"content", degisik);
        QVERIFY(!muhur::imzaDogrula(yonetici, QJsonDocument(b).toJson(QJsonDocument::Compact), baglam).has_value());
        // Yeniden yazılmış (kaçışsız, boşluklu) aynı belge geçer: imza JSON metnini değil content'i kapsar.
        QCOMPARE(muhur::imzaDogrula(yonetici, QJsonDocument(belge).toJson(QJsonDocument::Indented), baglam),
                 std::optional<QString>(icerik));

        QVERIFY(!muhur::imzaDogrula(yonetici, QByteArray("not json"), baglam).has_value());
        QVERIFY(!muhur::imzaDogrula(yonetici, QByteArray(), baglam).has_value());
        QVERIFY(!muhur::imzaDogrula(yonetici, QByteArray("[\"content\",\"sig\"]"), baglam).has_value());
        auto bozuk = [&](auto degistir) {
            QJsonObject o = belge;
            degistir(o);
            return muhur::imzaDogrula(yonetici, QJsonDocument(o).toJson(QJsonDocument::Compact), baglam);
        };
        QVERIFY(!bozuk([](QJsonObject& o) { o.remove(u"sig"); }).has_value());
        QVERIFY(!bozuk([](QJsonObject& o) { o.remove(u"content"); }).has_value());
        QVERIFY(!bozuk([](QJsonObject& o) { o.insert(u"sig", 5); }).has_value());
        QVERIFY(!bozuk([](QJsonObject& o) { o.insert(u"content", QJsonObject()); }).has_value());
        QVERIFY(!bozuk([](QJsonObject& o) { o.insert(u"sig", QString()); }).has_value());
        QVERIFY(!bozuk([](QJsonObject& o) { o.insert(u"sig", QStringLiteral("!!!!")); }).has_value());
        QVERIFY(!bozuk([](QJsonObject& o) {
                    QByteArray s = QByteArray::fromBase64(o.value(u"sig").toString().toLatin1());
                    s[s.size() - 1] = char(s[s.size() - 1] ^ 0x01);
                    o.insert(u"sig", QString::fromLatin1(s.toBase64()));
                }).has_value());
        // Geçersiz yönetici noktası.
        QVERIFY(!muhur::imzaDogrula(yonetici.left(64), *imzali, baglam).has_value());
        QVERIFY(!muhur::imzaDogrula(QByteArray(65, '\x04'), *imzali, baglam).has_value());
        QVERIFY(!muhur::imzaDogrula(QByteArray(), *imzali, baglam).has_value());
    }

    void basarisizlik_hata_kuyrugunu_bosaltir()
    {
        // Reddedilen kutu/imza OpenSSL hata kuyruğunda iz bırakmaz (aynı iş parçacığındaki TLS onu kendi hatası sanmaz).
        ERR_clear_error();
        QByteArray ham = QByteArray::fromBase64(kutu("liste").toLatin1());
        ham[65] = char(ham[65] ^ 0x01);
        QVERIFY(!muhur::kutuAc(ozelDer, QString::fromLatin1(ham.toBase64()), QStringLiteral("planlist:KK-0001")));
        QCOMPARE(ERR_peek_error(), 0UL);
        QVERIFY(!muhur::kutuAc(ozelDer, kutu("bozukEtiket"), QStringLiteral("planlist:KK-0001")));
        QCOMPARE(ERR_peek_error(), 0UL);
        QVERIFY(!muhur::yoneticidenAc(ozelDer, yonetici, kutu("baskaYonetici"), QStringLiteral("planlist:KK-0001")));
        QCOMPARE(ERR_peek_error(), 0UL);
    }

    // Kuyruk çağıranındır: mühür işlevleri yalnız kendi eklediklerini kaldırır (ERR_set_mark / ERR_pop_to_mark),
    // çağıranın daha önce bıraktığı hata yerinde kalır.
    void onceki_openssl_hatasi_korunur()
    {
        ERR_clear_error();
        ERR_raise(ERR_LIB_USER, 77);
        const unsigned long onceki = ERR_peek_last_error();
        QVERIFY(onceki != 0);
        QVERIFY(!muhur::kutuAc(ozelDer, kutu("bozukEtiket"), QStringLiteral("planlist:KK-0001")));
        QVERIFY(!muhur::kutuAc(QByteArray("bozuk"), kutu("liste"), QStringLiteral("planlist:KK-0001")));
        QVERIFY(!muhur::yoneticidenAc(ozelDer, yonetici, kutu("baskaYonetici"), QStringLiteral("planlist:KK-0001")));
        QVERIFY(!muhur::imzaDogrula(QByteArray(65, '\x04'), "{\"content\":\"a\",\"sig\":\"AAAA\"}", QStringLiteral("x")));
        // Başarılı açma da kuyruğa dokunmaz.
        QVERIFY(muhur::yoneticidenAc(ozelDer, yonetici, kutu("liste"), QStringLiteral("planlist:KK-0001")));
        QCOMPARE(ERR_peek_error(), onceki);
        QCOMPARE(ERR_peek_last_error(), onceki);
        ERR_clear_error();
    }

    // Yönetici anahtarı (bağlantı dosyası ya da KELAM_YONETICI_ANAHTARI) sıkı çözülür: biçim, boy ve eğri.
    void yonetici_anahtari_cozumu_siki()
    {
        const QByteArray b64 = yonetici.toBase64();
        QCOMPARE(muhur::yoneticiNoktasiCoz(b64), std::optional<QByteArray>(yonetici));
        QVERIFY(!muhur::yoneticiNoktasiCoz(QByteArray()));
        QVERIFY(!muhur::yoneticiNoktasiCoz(b64.left(40) + '*' + b64.mid(41)));
        QVERIFY(!muhur::yoneticiNoktasiCoz(b64.left(40) + ' ' + b64.mid(40)));
        QVERIFY(!muhur::yoneticiNoktasiCoz(yonetici.left(64).toBase64()));          // 64 bayt
        QVERIFY(!muhur::yoneticiNoktasiCoz((yonetici + '\0').toBase64()));          // 66 bayt
        QByteArray egriDisi = yonetici;
        egriDisi[64] = char(egriDisi[64] ^ 0x01);
        QVERIFY(!muhur::yoneticiNoktasiCoz(egriDisi.toBase64()));
        QByteArray sikistirilmis = yonetici;
        sikistirilmis[0] = 0x02;
        QVERIFY(!muhur::yoneticiNoktasiCoz(sikistirilmis.toBase64()));
    }
};

QTEST_GUILESS_MAIN(MuhurTest)
#include "tst_muhur.moc"

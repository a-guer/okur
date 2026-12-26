#include <QtTest>

#include "cekirdek/anytype/MotorMesajlari.h"
#include "cekirdek/anytype/Protobuf.h"

using namespace kelam::anytype;
using namespace Qt::StringLiterals;

class TstAnytypeProtobuf : public QObject {
    Q_OBJECT
private slots:
    void test_varint_kodlama()
    {
        ProtoYazici y;
        y.varint(1, 300);
        QCOMPARE(y.bitir().toHex(), QByteArray("08ac02"));
    }

    void test_metin_ve_ic_mesaj()
    {
        ProtoYazici ic;
        ic.metin(1, u"çay"_s);
        ic.mantik(2, true);
        ProtoYazici y;
        y.metin(3, u"merhaba"_s);
        y.ic(4, ic);
        y.bayt(5, QByteArray("\x01\x02", 2));
        const ProtoOkuyucu o(y.bitir());
        QVERIFY(o.gecerli());
        QCOMPARE(o.metin(3), u"merhaba"_s);
        QCOMPARE(o.ic(4).metin(1), u"çay"_s);
        QCOMPARE(o.ic(4).varint(2).value_or(9), quint64(1));
        QCOMPARE(o.bayt(5), QByteArray("\x01\x02", 2));
        QVERIFY(!o.varint(77).has_value());
    }

    void test_tekrarli_alan()
    {
        ProtoYazici y;
        y.metin(1, u"a"_s);
        y.metin(1, u"b"_s);
        const ProtoOkuyucu o(y.bitir());
        QCOMPARE(o.tekrarli(1), (QList<QByteArray>{"a", "b"}));
        QCOMPARE(o.metin(1), u"b"_s);  // sonuncusu kazanır
    }

    void test_sifir_degerler_yazilmaz()
    {
        ProtoYazici y;
        y.varint(1, 0);
        y.metin(2, QString());
        y.bayt(3, QByteArray());
        y.mantik(4, false);
        y.ic(5, ProtoYazici());
        QVERIFY(y.bitir().isEmpty());
    }

    void test_okuyucu_bilinmeyen_alani_atlar()
    {
        ProtoYazici y;
        y.varint(1, 7);
        y.metin(2, u"bilinmeyen"_s);
        QByteArray veri = y.bitir();
        veri.append(char(0x1d));  // alan 3, tel 5 (sabit32)
        veri.append(QByteArray(4, '\0'));
        veri.append(char(0x21));  // alan 4, tel 1 (sabit64)
        veri.append(QByteArray(8, '\0'));
        ProtoYazici son;
        son.metin(9, u"son"_s);
        veri.append(son.bitir());
        const ProtoOkuyucu o(veri);
        QVERIFY(o.gecerli());
        QCOMPARE(o.varint(1).value_or(0), quint64(7));
        QCOMPARE(o.metin(9), u"son"_s);
    }

    void test_okuyucu_bozuk_girdi()
    {
        QVERIFY(!ProtoOkuyucu(QByteArray::fromHex("0a05616263")).gecerli());  // uzunluk 5, yalnız 3 bayt
        QVERIFY(!ProtoOkuyucu(QByteArray::fromHex("08")).gecerli());           // varint değeri yok
        QVERIFY(!ProtoOkuyucu(QByteArray::fromHex("08ff")).gecerli());         // varint bitmiyor
        QVERIFY(!ProtoOkuyucu(QByteArray::fromHex("0b")).gecerli());           // grup teli
        QVERIFY(!ProtoOkuyucu(QByteArray::fromHex("00")).gecerli());           // alan numarası 0
        QVERIFY(ProtoOkuyucu(QByteArray()).gecerli());
        QVERIFY(!ProtoOkuyucu(QByteArray::fromHex("0a05616263")).varint(1).has_value());
    }

    void test_account_create_alanlari()
    {
        const ProtoOkuyucu o(accountCreate(u"Okur"_s, AgKipi::YalnizYerel, u"127.0.0.1:31009"_s));
        QVERIFY(o.gecerli());
        QCOMPARE(o.metin(1), u"Okur"_s);
        QCOMPARE(o.varint(6).value_or(0), quint64(1));
        QCOMPARE(o.metin(9), u"127.0.0.1:31009"_s);
        // Varsayılan ağ kipi (0) yazılmaz.
        QVERIFY(!ProtoOkuyucu(accountCreate(u"x"_s, AgKipi::Varsayilan, {})).varint(6).has_value());
    }

    void test_account_select_alanlari()
    {
        const ProtoOkuyucu o(accountSelect(u"kimlik"_s, u"/kok"_s, AgKipi::YalnizYerel, u"127.0.0.1:1"_s));
        QCOMPARE(o.metin(1), u"kimlik"_s);
        QCOMPARE(o.metin(2), u"/kok"_s);
        QCOMPARE(o.varint(4).value_or(0), quint64(1));
        QCOMPARE(o.metin(7), u"127.0.0.1:1"_s);
    }

    void test_local_link_create_app_alanlari()
    {
        const ProtoOkuyucu o(accountLocalLinkCreateApp(u"Okur"_s));
        QVERIFY(o.gecerli());
        const ProtoOkuyucu app = o.ic(1);
        QCOMPARE(app.metin(2), u"Okur"_s);
        QCOMPARE(app.varint(7).value_or(0), quint64(1));
        QVERIFY(!app.varint(6).has_value());
        const ProtoOkuyucu grant = app.ic(9);
        QCOMPARE(grant.varint(3).value_or(0), quint64(1));
        QCOMPARE(grant.varint(2).value_or(0), quint64(1));
    }

    // Gizlilik: motor günlük/telemetri göndermemeli (commands.proto:8291 doNotSendLogs=5, doNotSendTelemetry=7);
    // günlük yerelde kalır (doNotSaveLogs=6 yazılmaz).
    void test_initial_set_parameters_telemetri_kapali()
    {
        const ProtoOkuyucu p(initialSetParameters(u"Okur"_s, u"1.0.0"_s, u"/w"_s));
        QCOMPARE(p.varint(5).value_or(0), quint64(1));
        QCOMPARE(p.varint(7).value_or(0), quint64(1));
        QVERIFY(!p.varint(6).has_value());
        // Bayt düzeyi: alan 5 ve 7 varint 1, sonda.
        QVERIFY(initialSetParameters(u"Okur"_s, u"1.0.0"_s, u"/w"_s).endsWith(QByteArray::fromHex("2801" "3801")));
    }

    void test_diger_istekler()
    {
        const ProtoOkuyucu p(initialSetParameters(u"Okur"_s, u"1.0.0"_s, u"/w"_s));
        QCOMPARE(p.metin(1), u"Okur"_s);
        QCOMPARE(p.metin(2), u"1.0.0"_s);
        QCOMPARE(p.metin(3), u"/w"_s);
        QCOMPARE(ProtoOkuyucu(walletCreate(u"/k"_s)).metin(1), u"/k"_s);
        const ProtoOkuyucu r(walletRecover(u"/k"_s, u"a b c"_s));
        QCOMPARE(r.metin(1), u"/k"_s);
        QCOMPARE(r.metin(2), u"a b c"_s);
        QCOMPARE(ProtoOkuyucu(walletCreateSession(u"a b"_s)).metin(1), u"a b"_s);
        QCOMPARE(ProtoOkuyucu(accountChangeJsonApiAddr(u"127.0.0.1:2"_s)).metin(1), u"127.0.0.1:2"_s);
        QCOMPARE(ProtoOkuyucu(accountStop(true)).varint(1).value_or(0), quint64(1));
        QVERIFY(accountStop(false).isEmpty());
        QCOMPARE(ProtoOkuyucu(spaceMakeShareable(u"s1"_s)).metin(1), u"s1"_s);
        const ProtoOkuyucu d(spaceInviteGenerate(u"s1"_s));
        QCOMPARE(d.metin(1), u"s1"_s);
        QCOMPARE(d.varint(2).value_or(0), quint64(2));
        QVERIFY(!d.varint(3).has_value());  // Reader = 0, yazılmaz
    }

    void test_hata_alani_cozulur()
    {
        ProtoYazici hata;
        hata.varint(1, 2);
        hata.metin(2, u"kötü girdi"_s);
        ProtoYazici y;
        y.ic(1, hata);
        const BosYanit b = BosYanit::coz(y.bitir());
        QVERIFY(b.hata.var());
        QCOMPARE(b.hata.kod, 2);
        QCOMPARE(b.hata.aciklama, u"kötü girdi"_s);
        QVERIFY(!BosYanit::coz(QByteArray()).hata.var());
        QVERIFY(BosYanit::coz(QByteArray::fromHex("0a05")).hata.var());  // bozuk -> hata
    }

    void test_yanit_cozuculer()
    {
        {
            ProtoYazici y;
            y.metin(2, u"on iki kelime"_s);
            const auto c = WalletCreateYaniti::coz(y.bitir());
            QVERIFY(!c.hata.var());
            QCOMPARE(c.ifade, u"on iki kelime"_s);
        }
        {
            ProtoYazici y;
            y.metin(2, u"tok"_s);
            y.metin(4, u"hesap"_s);
            const auto c = OturumYaniti::coz(y.bitir());
            QCOMPARE(c.token, u"tok"_s);
            QCOMPARE(c.hesapId, u"hesap"_s);
        }
        {
            ProtoYazici bilgi, hesap, y;
            bilgi.metin(9, u"alan1"_s);
            bilgi.metin(106, u"ag1"_s);
            hesap.metin(1, u"hid"_s);
            hesap.ic(6, bilgi);
            y.ic(2, hesap);
            const auto c = HesapYaniti::coz(y.bitir());
            QCOMPARE(c.hesapId, u"hid"_s);
            QCOMPARE(c.ilkAlanId, u"alan1"_s);
            QCOMPARE(c.agId, u"ag1"_s);
        }
        {
            ProtoYazici durum, y;
            durum.mantik(1, true);
            durum.metin(2, u"127.0.0.1:31009"_s);
            y.ic(1, durum);
            const auto c = JsonApiDurumu::coz(y.bitir());
            QVERIFY(c.basarili);
            QCOMPARE(c.adres, u"127.0.0.1:31009"_s);
        }
        {
            ProtoYazici durum, hata, y;
            durum.metin(2, u"127.0.0.1:1"_s);
            durum.metin(3, u"adres kullanımda"_s);
            hata.varint(1, 4);
            y.ic(1, durum);
            y.ic(2, hata);
            const auto c = JsonApiDurumu::coz(y.bitir());
            QVERIFY(!c.basarili);
            QCOMPARE(c.aciklama, u"adres kullanımda"_s);
            QCOMPARE(c.hata.kod, 4);
        }
        {
            ProtoYazici y;
            y.metin(2, u"anahtar"_s);
            QCOMPARE(UygulamaAnahtari::coz(y.bitir()).anahtar, u"anahtar"_s);
        }
        {
            ProtoYazici y;
            y.metin(2, u"cid"_s);
            y.metin(3, u"key"_s);
            const auto c = DavetYaniti::coz(y.bitir());
            QCOMPARE(c.cid, u"cid"_s);
            QCOMPARE(c.anahtar, u"key"_s);
        }
    }

    void test_surum_yaniti()
    {
        QVERIFY(appGetVersion().isEmpty());
        ProtoYazici y;
        y.metin(2, u"v0.51.15"_s);
        y.metin(3, u"ayrıntı"_s);
        const SurumYaniti s = SurumYaniti::coz(y.bitir());
        QVERIFY(!s.hata.var());
        QCOMPARE(s.surum, u"v0.51.15"_s);
        ProtoYazici h, g;
        h.varint(1, 2);
        h.metin(2, u"kötü"_s);
        g.ic(1, h);
        const SurumYaniti k = SurumYaniti::coz(g.bitir());
        QCOMPARE(k.hata.kod, 2);
        QVERIFY(SurumYaniti::coz(QByteArray::fromHex("0a05")).hata.var());
    }
};

QTEST_GUILESS_MAIN(TstAnytypeProtobuf)
#include "tst_anytype_protobuf.moc"

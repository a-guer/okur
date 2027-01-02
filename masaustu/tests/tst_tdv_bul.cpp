#include "cekirdek/sozluk/SozlukJson.h"
#include "cekirdek/sozluk/TdvBul.h"
#include "cekirdek/sozluk/TdvHtml.h"

#include <QElapsedTimer>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QtTest>

// Maddede bulma, soru ayrımı ve alıntının yeri: üç dilin ortak örnekleri (app/src/test/resources/sozluk).

using namespace kelam;
using namespace Qt::StringLiterals;

namespace {

QByteArray fikstur(const QString& ad)
{
    QFile f(QStringLiteral(KELAM_DEPO_KOKU "/app/src/test/resources/sozluk/%1.json").arg(ad));
    if (!f.open(QIODevice::ReadOnly))
        qFatal("Fikstür yok: %s", qPrintable(f.fileName()));
    return f.readAll();
}

QJsonArray satirlar(const QString& ad)
{
    return QJsonDocument::fromJson(fikstur(ad)).array();
}

TdvOgesi paragraf(const QString& metin, int sira, int no)
{
    TdvOgesi o{TdvOgesi::Tur::Paragraf, metin, metin};
    o.bolumSira = sira;
    o.paragraf = no;
    return o;
}

// Vurgulanan dilim alıntının aynısıdır: fark yalnız boşluk türü ve resim yeri olabilir.
QString gorunen(QString s)
{
    return s.remove(QChar(0xFFFC)).simplified();
}

} // namespace

class TstTdvBul : public QObject {
    Q_OBJECT

private slots:
    void bulma_ornekleri()
    {
        const QJsonArray l = satirlar(u"tdv-bul"_s);
        QCOMPARE(l.size(), 28);
        for (const QJsonValue& v : l) {
            const QString metin = v[u"metin"_s].toString(), aranan = v[u"aranan"_s].toString();
            QList<MetinYeri> beklenen;
            for (const QJsonValue& y : v[u"yerler"_s].toArray())
                beklenen << MetinYeri{0, y[0].toInt(), y[1].toInt()};
            const QList<MetinYeri> bulunan = tdvdeBul({paragraf(metin, 1, 0)}, aranan);
            QVERIFY2(bulunan == beklenen, qPrintable(metin + u" / "_s + aranan));
        }
    }

    void aranan_ogeler()
    {
        using Tur = TdvOgesi::Tur;
        QList<TdvOgesi> ogeler;
        for (const Tur t : {Tur::Tanim, Tur::BolumBasligi, Tur::Muellif, Tur::Paragraf, Tur::BibliyografyaBasligi, Tur::Bibliyografya,
                            Tur::Kunye})
            ogeler << TdvOgesi{t, u"taş"_s, u"taş"_s};
        QList<int> yerler;
        for (const MetinYeri& y : tdvdeBul(ogeler, u"Taş"_s))
            yerler << y.oge;
        QCOMPARE(yerler, (QList<int>{0, 1, 3, 5}));
        // Görünmeyen karakter ve çoğul boşluk bulmayı bozmaz; yer özgün metindedir.
        QCOMPARE(tdvdeBul({paragraf(u"değir\u00admenci  taşı"_s, 1, 0)}, u"değirmenci taşı"_s), (QList<MetinYeri>{{0, 0, 17}}));
        QCOMPARE(tdvdeBul({paragraf(u"Çag\u0306 açıldı"_s, 1, 0)}, u"çağ"_s), (QList<MetinYeri>{{0, 0, 4}}));   // ayrık yazılmış ğ
        QVERIFY(tdvdeBul({paragraf(u"Çag\u0306 açıldı"_s, 1, 0)}, u"çag"_s).isEmpty());
    }

    void soru_ornekleri()
    {
        const QJsonArray l = satirlar(u"soru-mu"_s);
        QCOMPARE(l.size(), 9);
        for (const QJsonValue& v : l)
            QVERIFY2(soruMu(v[u"metin"_s].toString(), v[u"eslesme"_s].toInt()) == v[u"soru"_s].toBool(), qPrintable(v[u"metin"_s].toString()));
        for (const QString& s : {u"kimdir"_s, u"NEDEN düştü"_s, u"niçin"_s, u"nerededir"_s, u"hangisi"_s, u"kaç yıl"_s, u"farz mı"_s, u"nedir"_s,
                                 u"kaç tane"_s, u"Nasıl?"_s, u"caiz midir"_s, u"oldu mu"_s})
            QVERIFY2(soruMu(s, 5), qPrintable(s));
        for (const QString& s : {u"kimse"_s, u"nefis"_s, u"mihrap"_s, u"kaçak"_s, u"neşe"_s, u"mimar"_s, u"?"_s, u"nesne"_s, u"Mina"_s})
            QVERIFY2(!soruMu(s, 5), qPrintable(s));
    }

    void paragraf_numarasi()
    {
        for (const QJsonValue& v : satirlar(u"tdv-paragraf"_s)) {
            TdvMadde m;
            TdvBolum b;
            b.sira = 7;
            b.govdeHtml = v[u"html"_s].toString();
            m.bolumler << b;
            QStringList duz;
            for (const TdvOgesi& o : tdvGorunumu(m).ogeler) {
                QCOMPARE(o.bolumSira, 7);
                QCOMPARE(o.paragraf, int(duz.size()));
                duz << gorunen(o.duz);
            }
            QStringList beklenen;
            for (const QJsonValue& p : v[u"paragraflar"_s].toArray())
                beklenen << p.toString();
            QCOMPARE(duz, beklenen);
        }
    }

    void cevabin_yerleri()
    {
        const TdvGorunumu g = tdvGorunumu(sozluk_json::tdvMadde(fikstur(u"tdv-soru-maddesi"_s)));
        const QJsonArray yerler = QJsonDocument::fromJson(fikstur(u"tdv-sor-madde"_s)).object().value(u"yerler"_s).toArray();
        QCOMPARE(yerler.size(), 3);
        for (const QJsonValue& v : yerler) {
            const QString alinti = v[u"alinti"_s].toString();
            const auto y = alintiYeri(g.ogeler, v[u"sira"_s].toInt(), v[u"paragraf"_s].toInt(), alinti);
            QVERIFY(y);
            const TdvOgesi& o = g.ogeler.at(y->oge);
            QCOMPARE(o.bolumSira, v[u"sira"_s].toInt());   // aynı cümle iki bölümde de geçer
            QCOMPARE(o.paragraf, v[u"paragraf"_s].toInt());
            QCOMPARE(gorunen(o.duz.sliced(y->bas, y->son - y->bas)), gorunen(alinti));
        }
        // Yönlendiren başlığın yapay bölümü (sira 0) paragraf saymaz; müellif, bibliyografya ve künyenin yeri yoktur.
        for (const TdvOgesi& o : g.ogeler)
            QCOMPARE(o.paragraf >= 0, o.tur == TdvOgesi::Tur::Paragraf);
    }

    void eski_maddede_yanlis_cumle_vurgulanmaz()
    {
        const QList<TdvOgesi> ogeler{paragraf(u"Birinci."_s, 1, 0), paragraf(u"Taş döner. Su akar."_s, 1, 1), paragraf(u"Su akar."_s, 2, 0)};
        QCOMPARE(alintiYeri(ogeler, 1, 1, u"Su akar."_s), (MetinYeri{1, 11, 19}));
        QCOMPARE(alintiYeri(ogeler, 1, 0, u"Su akar."_s), (MetinYeri{1, 11, 19}));    // aynı bölümde
        QCOMPARE(alintiYeri(ogeler, 2, 0, u"Taş döner."_s), (MetinYeri{1, 0, 10}));   // bütün maddede
        QCOMPARE(alintiYeri(ogeler, 1, 1, u"Artık olmayan cümle."_s), (MetinYeri{1, 0, 0}));   // yalnız gidilir
        QCOMPARE(alintiYeri(ogeler, 1, 1, {}), (MetinYeri{1, 0, 0}));
        QCOMPARE(alintiYeri(ogeler, 4, 0, u"Artık olmayan cümle."_s), std::nullopt);
    }

    // En uzun madde (~570 bin harf) yazdıkça aranır: katlama bir kez, arama her harfte.
    void uzun_maddede_hizli()
    {
        QList<TdvOgesi> ogeler;
        for (int i = 0; i < 1000; ++i)
            ogeler << paragraf(u"Ḳāḍî değirmene üç çuval buğday götürdü; Kur’ân okundu. "_s.repeated(10), 1, i);
        QElapsedTimer s;
        s.start();
        const QList<KatliMetin> katli = aramayaKatla(ogeler);
        const qint64 katlama = s.restart();
        QCOMPARE(katlidaBul(katli, u"kadı"_s).size(), 10000);
        qInfo() << "katlama" << katlama << "ms, arama" << s.elapsed() << "ms";
        QVERIFY(s.elapsed() < 500);
        QVERIFY(katlama < 5000);
    }
};

QTEST_GUILESS_MAIN(TstTdvBul)
#include "tst_tdv_bul.moc"

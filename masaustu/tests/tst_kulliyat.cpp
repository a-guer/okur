#include <QCryptographicHash>
#include <QDeadlineTimer>
#include <QFile>
#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMap>
#include <QMutex>
#include <QRegularExpression>
#include <QSet>
#include <QTemporaryDir>
#include <QThreadPool>
#include <QWaitCondition>
#include <QtConcurrent>
#include <QtTest>

#include "cekirdek/Kaynaklar.h"
#include "cekirdek/kulliyat/HtmlBloklari.h"
#include "cekirdek/kulliyat/Kulliyat.h"
#include "cekirdek/kulliyat/MetinKurucu.h"
#include "yardimci/Varlik.h"
#include "yardimci/Yavas.h"

using namespace kelam;

namespace {
QString sha256(const QString& metin)
{
    return QString::fromLatin1(
        QCryptographicHash::hash(metin.toUtf8(), QCryptographicHash::Sha256).toHex());
}

const Kulliyat& kulliyat()
{
    sinama::kulliyatGerek();
    static const Kulliyat k(Kaynaklar::herkulKoku());
    return k;
}

// İşlev KulliyatHatasi fırlatırsa iletisi; fırlatmazsa boş.
template<typename F>
QString hataIletisi(F islev)
{
    try {
        islev();
    } catch (const KulliyatHatasi& h) {
        return QString::fromStdString(h.what());
    }
    return {};
}

void yaz(const QString& yol, const QByteArray& icerik)
{
    QDir().mkpath(QFileInfo(yol).path());
    QFile f(yol);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate) || f.write(icerik) != icerik.size())
        qFatal("Yazılamadı: %s", qPrintable(yol));
}

KitapBilgisi kitap(const QString& kimlik)
{
    const auto k = kulliyat().kitap(kimlik);
    if (!k)
        qFatal("Kitap yok: %s", qPrintable(kimlik));
    return *k;
}

// Bölüm dışı notların karşılaştırılabilir dökümü: hedef, blok ve parçaların türü, ofseti, hedefi, metni (sıralı).
QStringList disNotDokumu(const Bolum& b)
{
    QStringList l;
    for (auto it = b.disNotlar.cbegin(); it != b.disNotlar.cend(); ++it) {
        QString s = it.key();
        for (const Blok& blok : it.value()) {
            s += QStringLiteral("\n[%1/%2]").arg(blok.kimlik).arg(int(blok.tur));
            for (const Parca& p : blok.parcalar)
                s += QStringLiteral("|%1@%2>%3:").arg(int(p.tur)).arg(p.bas).arg(p.hedef) + p.metin;
        }
        l << s;
    }
    l.sort();
    return l;
}

// Kitabın makalelerinin doğrulanmadan önceki işaretleri (HtmlBloklari): bölüm metni → yeni biçimli işaretlerin
// ofsetleri ve hedefleri. Bölüm, metni aynı olan makaledir.
QHash<QString, QHash<int, QString>> hamYeniIsaretler(const KitapBilgisi& k)
{
    QFile f(kulliyat().kok() + QStringLiteral("/corpus/") + k.kaynak);
    if (!f.open(QIODevice::ReadOnly))
        qFatal("Okunamadı: %s", qPrintable(f.fileName()));
    QHash<QString, QHash<int, QString>> sonuc;
    const QJsonArray makaleler = QJsonDocument::fromJson(f.readAll()).array();
    for (const QJsonValue& m : makaleler) {
        MetinKurucu metin;
        metin.parca(m.toObject().value(u"title").toString());
        QHash<int, QString> isaretler;
        const QJsonArray sayfalar = m.toObject().value(u"pages").toArray();
        for (const QJsonValue& s : sayfalar) {
            HtmlBloklari h(metin);
            const QList<Blok> bloklar = h.ayristir(s.toObject().value(u"content").toString());
            for (const Blok& b : bloklar)
                for (const Parca& p : b.parcalar)
                    if (p.tur == ParcaTuru::DipnotIsareti && h.dogrulanacakHedefler().contains(p.hedef))
                        isaretler.insert(p.bas, p.hedef);
        }
        sonuc.insert(metin.metin(), isaretler);
    }
    return sonuc;
}
}

class TstKulliyat : public QObject {
    Q_OBJECT
private slots:
    void taban_cizgisi_ayni()
    {
        KELAM_YAVAS();
        QFile dosya(QStringLiteral(KELAM_DEPO_KOKU "/app/src/test/resources/herkul/chapter-text-baseline.tsv"));
        QVERIFY2(dosya.open(QIODevice::ReadOnly | QIODevice::Text), qPrintable(dosya.fileName()));
        QHash<QString, QStringList> beklenen;
        QStringList beklenenKitaplar;
        int satir = 0;
        for (const QString& s : QString::fromUtf8(dosya.readAll()).split(u'\n')) {
            if (s.trimmed().isEmpty() || s.startsWith(u'#'))
                continue;
            const QStringList alanlar = s.split(u'\t');
            QCOMPARE(alanlar.size(), 4);
            beklenen.insert(alanlar[0] + u'#' + alanlar[1], alanlar);
            if (!beklenenKitaplar.contains(alanlar[0]))
                beklenenKitaplar << alanlar[0];
            ++satir;
        }
        QCOMPARE(satir, 5382);

        QHash<QString, QStringList> gercek;
        QStringList gercekKitaplar;
        for (const KitapBilgisi& k : kulliyat().kitaplar()) {
            gercekKitaplar << k.kimlik;
            const int sayi = int(kulliyat().bolumler(k).size());
            for (int i = 0; i < sayi; ++i) {
                const QString metin = kulliyat().bolum(k, i).metin;
                gercek.insert(k.kimlik + u'#' + QString::number(i),
                              {k.kimlik, QString::number(i), QString::number(metin.size()), sha256(metin)});
            }
        }

        QSet<QString> anahtarlar(beklenen.keyBegin(), beklenen.keyEnd());
        for (auto it = gercek.keyBegin(); it != gercek.keyEnd(); ++it)
            anahtarlar.insert(*it);
        QStringList sorunlar;
        for (const QString& a : anahtarlar) {
            if (beklenen.value(a) != gercek.value(a))
                sorunlar << QStringLiteral("%1: %2 -> %3")
                                .arg(a, beklenen.value(a).mid(2).join(u' '), gercek.value(a).mid(2).join(u' '));
        }
        sorunlar.sort();
        QVERIFY2(sorunlar.isEmpty(),
                 qPrintable(QStringLiteral("%1 bölüm taban çizgisinden farklı, kayıtlı konumlar kayar:\n%2")
                                .arg(sorunlar.size())
                                .arg(sorunlar.mid(0, 40).join(u'\n'))));
        QCOMPARE(gercekKitaplar, beklenenKitaplar);
    }

    // O18 (Görev 9 minor 1): aynı bölümdeki yeni biçimli hedef de numarayla doğrulanır. Boş _idFootnote div'inden
    // sonraki not başka numaralıysa (kimlik bir not kaymış) işaret düz yazı olur; numarası tutan işaret hap kalır.
    void yeni_isaret_numarasi_tutmazsa_duz_yazi()
    {
        MetinKurucu m;
        HtmlBloklari html(m);
        const QList<Blok> bloklar = html.ayristir(QStringLiteral(
            "<p>Bir<a class=\"_idFootnoteLink\" href=\"#footnote-1\">1</a> iki<a class=\"_idFootnoteLink\" "
            "href=\"#footnote-2\">2</a> son.</p>\n<div class=\"_idFootnotes\">\n"
            "<div class=\"_idFootnote\" id=\"footnote-1\"></div>\n<p class=\"Dipnot\">7 Yanlış not.</p>\n"
            "<div class=\"_idFootnote\" id=\"footnote-2\"></div>\n<p class=\"Dipnot\">2 Doğru not.</p>\n</div>"));
        Bolum b{0, QStringLiteral("B"), {Sayfa{1, bloklar, {}}}, m.metin()};
        isaretleriDogrula(b, html.dogrulanacakHedefler());
        QMap<QString, ParcaTuru> tur;
        for (const Parca& p : b.sayfalar[0].bloklar[0].parcalar)
            if (p.metin == u"1" || p.metin == u"2")
                tur.insert(p.metin, p.tur);
        QCOMPARE(tur.value(QStringLiteral("1")), ParcaTuru::Metin);
        QCOMPARE(tur.value(QStringLiteral("2")), ParcaTuru::DipnotIsareti);
        QCOMPARE(b.metin, m.metin());   // metin ve ofset değişmez
    }

    // O18 (Görev 9 minor 3): iki kitabın bölüm dışı not tablosu iki iş parçacığında aynı anda kurulur (biri ötekini
    // beklemez) ve sonuç seri kurulumla aynıdır. Süre ölçülmez (yük altında ve az çekirdekte oran anlamsız): her kurulum
    // kancada öbürünün de oraya varmasını bekler. Kurulum kilit altında olsaydı ikincisi hiç varamaz, bekleme zaman
    // aşımıyla biter ve buluşma sayılmazdı.
    void dis_notlar_eszamanli()
    {
        sinama::kulliyatGerek();
        KELAM_YAVAS();
        const QString kt14 = QStringLiteral("herkul:pirlanta:buhranli-gunler-ve-umit-atlasimiz-kirik-testi-14-170");
        const QString hitap = QStringLiteral("herkul:pirlanta:hitap-cicekleri-192");
        const auto ac = [](const Kulliyat& k, const QString& kimlik, int sira) {
            return disNotDokumu(k.bolum(*k.kitap(kimlik), sira));
        };
        const Kulliyat a(Kaynaklar::herkulKoku());
        const QStringList seriKt14 = ac(a, kt14, 1), seriHitap = ac(a, hitap, 0);
        QCOMPARE(a.bolum(*a.kitap(kt14), 1).disNotlar.size(), 8);
        QCOMPARE(a.bolum(*a.kitap(hitap), 0).disNotlar.size(), 4);

        QMutex kilit;
        QWaitCondition geldi;
        QSet<QString> varanlar;
        int bulusan = 0;
        Kulliyat b(Kaynaklar::herkulKoku());
        b.sinamaDisNotKancasi([&](const QString& kaynak) {
            QMutexLocker l(&kilit);
            varanlar << kaynak;
            geldi.wakeAll();
            const QDeadlineTimer son(30000);   // yalnız seri kurulumda dolar
            while (varanlar.size() < 2 && geldi.wait(&kilit, son)) { }
            if (varanlar.size() == 2)
                ++bulusan;
        });
        QThreadPool havuz;   // genel havuz tek çekirdekli makinede tek iş parçacıklıdır
        havuz.setMaxThreadCount(2);
        QFuture<QStringList> x = QtConcurrent::run(&havuz, [&] { return ac(b, kt14, 1); });
        QFuture<QStringList> y = QtConcurrent::run(&havuz, [&] { return ac(b, hitap, 0); });
        const QStringList paralelKt14 = x.result(), paralelHitap = y.result();
        // İlk varan, ikincisi varmadan bitmedi: ikisi de buluşmayı gördü.
        QCOMPARE(bulusan, 2);
        QCOMPARE(paralelKt14, seriKt14);
        QCOMPARE(paralelHitap, seriHitap);
    }

    // O18 (Görev 9 minor 4): kitabın bir makalesi bozuksa öbür bölümler ve bölüm dışı notlar yine kurulur.
    void bozuk_makale_dis_notu_engellemez()
    {
        QTemporaryDir dizin;
        QVERIFY(dizin.isValid());
        yaz(dizin.filePath(QStringLiteral("corpus/books.json")), "[]");
        yaz(dizin.filePath(QStringLiteral("corpus/pirlanta/deneme.json")),
            "[{\"id\":\"a\",\"title\":\"Bir\",\"pages\":[{\"pageNumber\":1,\"content\":\"<p>Söz<a class=\\\"_idFootnoteLink\\\" "
            "href=\\\"#footnote-9\\\">9</a> son.</p>\"}]},{\"id\":\"b\",\"title\":\"Bozuk\",\"pages\":\"sayfa değil\"},42,"
            "{\"id\":\"c\",\"title\":\"Notlar\",\"pages\":[{\"pageNumber\":1,\"content\":\"<div class=\\\"_idFootnote\\\" "
            "id=\\\"footnote-9\\\"></div><p class=\\\"Dipnot\\\">9 Not dokuz.</p>\"}]}]");
        const Kulliyat k(dizin.path());
        const auto deneme = k.kitap(QStringLiteral("herkul:pirlanta:deneme"));
        QVERIFY(deneme);
        const Bolum b = k.bolum(*deneme, 0);
        QVERIFY(b.disNotlar.contains(QStringLiteral("footnote-9")));
        QCOMPARE(dipnotMetni(b, 0, QStringLiteral("footnote-9")), QStringLiteral("9 Not dokuz."));
    }

    // Görev 9 (O14, O16): bütün Pırlanta'da her işaretin (bugünkü ve InDesign/Word/Calibre) notu bulunur (bölümde ya
    // da kitabın başka bölümünde) ve notun numarası işaretin numarasıdır: yanlış nota giden yok. Notu bulunmayan yeni biçimli işaret düz yazı kalır; bugünkü
    // "?" işaretleri (48) hap kalır. İkisi de adıyla sabit.
    void butun_pirlanta_isaretleri_kendi_notunda()
    {
        KELAM_YAVAS();
        int isaret = 0, yeni = 0;
        QStringList numarasiz;
        QMap<QString, int> bicimler;
        QStringList yanlis, notsuz, duzKalan;
        static const QRegularExpression word(QStringLiteral("^_(ftn|edn)\\d+$")), calibre(QStringLiteral("^(dipnotlar|default)\\d+$"));
        for (const KitapBilgisi& k : kulliyat().kitaplar()) {
            if (k.bicim != Bicim::Pirlanta)
                continue;
            const QHash<QString, QHash<int, QString>> ham = hamYeniIsaretler(k);
            for (int i = 0; i < int(kulliyat().bolumler(k).size()); ++i) {
                const Bolum b = kulliyat().bolum(k, i);
                QVERIFY2(ham.contains(b.metin), qPrintable(k.slug));
                QHash<int, QString> yeniler = ham.value(b.metin);
                for (qsizetype si = 0; si < b.sayfalar.size(); ++si) {
                    for (const Blok& x : b.sayfalar[si].bloklar) {
                        for (const Parca& p : x.parcalar) {
                            // Bağlantının yalnız boşluk olan metin düğümü de işaret parçasıdır; hap çizilmez, sayılmaz.
                            if (p.tur != ParcaTuru::DipnotIsareti || p.numara || p.metin.trimmed().isEmpty()) {
                                if (p.tur == ParcaTuru::DipnotIsareti)
                                    yeniler.remove(p.bas);
                                continue;
                            }
                            ++isaret;
                            const QString ad = QStringLiteral("%1 s. %2 %3").arg(k.slug).arg(b.sayfalar[si].no.value_or(0)).arg(p.hedef);
                            if (yeniler.remove(p.bas)) {
                                ++yeni;
                                const QString bicim = word.match(p.hedef).hasMatch()                     ? QStringLiteral("Word")
                                                      : calibre.match(p.hedef).hasMatch() || k.slug == u"kirik-mizrap-183" ? QStringLiteral("Calibre")
                                                      : k.slug == u"kirik-testi-19"                        ? QStringLiteral("KT19")
                                                      : x.tur == BlokTuru::Baslik || k.slug.startsWith(u"asrin") || k.slug.startsWith(u"cekirdekten")
                                                              || k.slug.startsWith(u"olcu")
                                                          ? QStringLiteral("ters sınıflı")
                                                          : QStringLiteral("InDesign");
                                ++bicimler[bicim];
                            }
                            const QList<NotDilimi> n = notBul(b, int(si), p.hedef);
                            if (n.isEmpty()) {
                                notsuz << ad;
                                continue;
                            }
                            const QString no = notunNumarasi(n), beklenen = p.metin.trimmed().remove(u'[').remove(u']');
                            if (no.isEmpty())
                                numarasiz << ad;
                            else if (no != beklenen)
                                yanlis << ad + QStringLiteral(": işaret ") + beklenen + QStringLiteral(", not ") + no;
                        }
                    }
                }
                // Doğrulanamayan yeni işaretler düz yazıya döndü.
                for (auto it = yeniler.cbegin(); it != yeniler.cend(); ++it)
                    duzKalan << QStringLiteral("%1 %2").arg(k.slug, it.value());
            }
        }
        qInfo("%d işaret, %d yeni biçimli hap; numarasız not: %s", isaret, yeni, qPrintable(numarasiz.join(u", ")));
        for (auto it = bicimler.cbegin(); it != bicimler.cend(); ++it)
            qInfo("  %s: %d", qPrintable(it.key()), it.value());
        qInfo("düz kalan %lld", duzKalan.size());
        qInfo("notsuz %lld, yanlış %lld", notsuz.size(), yanlis.size());
        QVERIFY2(yanlis.isEmpty(), qPrintable(yanlis.mid(0, 40).join(u'\n')));
        // 12 505 bugünkü + 3279 yeni biçimli işaret: aynı bölümde notu bulunan 3044 (InDesign 2465, KT19 126, Word 436,
        // Calibre 14, ters sınıflı 3) ve notu kitabın başka bölümünde olan 235 (Kırık Testi 14 166, Hitap Çiçekleri 69).
        QCOMPARE(isaret, 15784);
        QCOMPARE(yeni, 3279);
        QCOMPARE(bicimler.value(QStringLiteral("InDesign")), 2631);
        QCOMPARE(bicimler.value(QStringLiteral("Calibre")), 83);
        QCOMPARE(notsuz.size(), 48);   // bugünkü "?" işaretleri (Hac, Kalbin Solukları, Yûsuf Sûresi)
        // Numarasını kaynağın vermediği tek not: bağlantı notun bütün metnini sarar, "[1]" yok.
        QCOMPARE(numarasiz, QStringList{QStringLiteral("prizma9-kendi-ruhumuzu-ararken-155 s. 1 _ftn1")});
        // Notu kitapta olmayan ya da boş olan işaret düz yazı kalır: Hitap Çiçekleri'nin "Dipnotlar"ında 53 ve 68 yok,
        // 32, 43, 44, 50, 54 ve 55 yalnız numaradır ("[32.]").
        duzKalan.sort();
        QStringList hitap;
        for (const char* n : {"32", "43", "44", "50", "53", "54", "55", "68"})
            hitap << QStringLiteral("hitap-cicekleri-192 dipnotlar") + QLatin1String(n);
        QCOMPARE(duzKalan, hitap);
    }

    void parcalar_ofsetini_bilir()
    {
        KELAM_YAVAS();
        for (const KitapBilgisi& k : kulliyat().kitaplar()) {
            const QList<BolumBilgisi> bilgiler = kulliyat().bolumler(k);
            for (int i = 0; i < bilgiler.size(); ++i) {
                const Bolum b = kulliyat().bolum(k, i);
                QCOMPARE(b.sira, i);
                if (k.bicim == Bicim::Risale || k.bicim == Bicim::Pirlanta) {
                    QList<int> nolar;
                    for (const Sayfa& s : b.sayfalar) {
                        QVERIFY2(s.no.has_value(), qPrintable(k.kimlik));
                        nolar << *s.no;
                    }
                    QVERIFY2(nolar == bilgiler[i].sayfaNolari,
                             qPrintable(QStringLiteral("%1 %2 sayfaları").arg(k.kimlik).arg(i)));
                }
                for (const Sayfa& s : b.sayfalar) {
                    for (const QList<Blok>* liste : {&s.bloklar, &s.dipnotlar}) {
                        for (const Blok& blok : *liste) {
                            for (const Parca& p : blok.parcalar) {
                                if (b.metin.mid(p.bas, p.metin.size()) != p.metin)
                                    QFAIL(qPrintable(QStringLiteral("%1 %2 @%3").arg(k.kimlik).arg(i).arg(p.bas)));
                            }
                        }
                    }
                }
            }
        }
    }

    void dipnot_isaretleri_sayfasinda_cozulur()
    {
        int isaret = 0;
        for (const KitapBilgisi& k : kulliyat().kitaplar()) {
            if (k.bicim != Bicim::Risale)
                continue;
            const int sayi = int(kulliyat().bolumler(k).size());
            for (int i = 0; i < sayi; ++i) {
                const Bolum b = kulliyat().bolum(k, i);
                for (int si = 0; si < b.sayfalar.size(); ++si) {
                    const Sayfa& s = b.sayfalar[si];
                    QSet<QString> kimlikler;
                    for (const Blok& d : s.dipnotlar)
                        kimlikler.insert(d.kimlik);
                    for (const Blok& blok : s.bloklar) {
                        for (const Parca& p : blok.parcalar) {
                            if (p.tur != ParcaTuru::DipnotIsareti)
                                continue;
                            ++isaret;
                            QVERIFY2(kimlikler.contains(p.hedef) || kimlikler.isEmpty(),
                                     qPrintable(QStringLiteral("%1 sayfa %2: %3").arg(k.kimlik).arg(*s.no).arg(p.hedef)));
                            if (kimlikler.contains(p.hedef))
                                QVERIFY(!dipnotMetni(b, si, p.hedef).isEmpty());
                        }
                    }
                }
            }
        }
        QVERIFY2(isaret > 1000, qPrintable(QString::number(isaret)));
    }

    void pirlanta_turleri()
    {
        int kitaplar = 0;
        QHash<BlokTuru, int> sayilar;
        for (const KitapBilgisi& k : kulliyat().kitaplar()) {
            if (k.bicim != Bicim::Pirlanta)
                continue;
            ++kitaplar;
            const int sayi = int(kulliyat().bolumler(k).size());
            for (int i = 0; i < sayi; ++i)
                for (const Sayfa& s : kulliyat().bolum(k, i).sayfalar)
                    for (const Blok& b : s.bloklar)
                        ++sayilar[b.tur];
        }
        QCOMPARE(kitaplar, 85);
        const auto enAz = [&](BlokTuru tur, int sinir) {
            const int n = sayilar.value(tur);
            if (n <= sinir)
                qWarning("tür %d: %d, beklenen > %d", int(tur), n, sinir);
            return n > sinir;
        };
        QVERIFY(enAz(BlokTuru::Siir, 3500));
        QVERIFY(enAz(BlokTuru::Farsca, 100));
        QVERIFY(enAz(BlokTuru::Kaynakca, 2000));
    }

    void kimlik_bicimi()
    {
        QVERIFY(kulliyat().kitap(QStringLiteral("herkul:risale:sozler")));
        QVERIFY(kulliyat().kitap(QStringLiteral("herkul:pirlanta:sonsuz-nur1-148")));
        QVERIFY(kulliyat().kitap(QStringLiteral("herkul:dua:cevsen")));
        QVERIFY(!kulliyat().kitap(QStringLiteral("herkul:risale:yok")));
        const KitapBilgisi sozler = kitap(QStringLiteral("herkul:risale:sozler"));
        QCOMPARE(sozler.koleksiyon, QStringLiteral("risale"));
        QCOMPARE(sozler.slug, QStringLiteral("sozler"));
        QCOMPARE(sozler.kaynak, QStringLiteral("risale/sozler/book.json"));
        QCOMPARE(sozler.bicim, Bicim::Risale);
        QVERIFY(!sozler.baslik.isEmpty());
        QCOMPARE(kitap(QStringLiteral("herkul:pirlanta:sonsuz-nur1-148")).baslik, QStringLiteral("Sonsuz Nur 1"));
        QCOMPARE(kitap(QStringLiteral("herkul:pirlanta:sonsuz-nur1-148")).yazar, QStringLiteral("M. Fethullah Gülen"));
        QCOMPARE(kitap(QStringLiteral("herkul:dua:tesbihat_en")).baslik, QStringLiteral("Tesbihat — EN"));
        QCOMPARE(kitap(QStringLiteral("herkul:dua:tesbihat")).baslik, QStringLiteral("Tesbihat"));
    }

    void raf_sirasi()
    {
        const QList<Raf> raflar = kulliyat().raflar();
        QStringList basliklar;
        int toplam = 0;
        for (const Raf& r : raflar) {
            basliklar << r.baslik;
            toplam += int(r.kitaplar.size());
        }
        QCOMPARE(basliklar, (QStringList{QStringLiteral("Risale-i Nur"), QStringLiteral("Pırlanta"),
                                         QStringLiteral("Dua"), QStringLiteral("Tesbihat"),
                                         QStringLiteral("Arapça eserler")}));
        QCOMPARE(raflar[0].kitaplar.first().kimlik, QStringLiteral("herkul:risale:asa-yi-musa"));
        QCOMPARE(raflar[1].kitaplar.first().kimlik, QStringLiteral("herkul:pirlanta:asrin-getirdigi-tereddutler1-144"));
        // books.json sırası alfabeden ayrıldığı yerde: "İbadet Hayatımız" kitapları Hitap
        // Çiçekleri'nin hemen ardından gelir (alfabede "inancin-golgesinde1-190" gelirdi).
        QStringList pirlanta;
        for (const KitapBilgisi& k : raflar[1].kitaplar)
            pirlanta << k.slug;
        const qsizetype hitap = pirlanta.indexOf(QStringLiteral("hitap-cicekleri-192"));
        QVERIFY(hitap >= 0);
        QCOMPARE(pirlanta.mid(hitap + 1, 3), (QStringList{QStringLiteral("mirac-enginlikli-ibadet-namaz"),
                                                          QStringLiteral("oruc"), QStringLiteral("zekat")}));
        QCOMPARE(raflar[3].kitaplar.size(), 3);
        QCOMPARE(toplam, int(kulliyat().kitaplar().size()));
    }

    void tesbihat_anahtar_sirasi()
    {
        // Tesbihat bölümleri JSON nesnesindeki anahtar sırasıyla gelir (QJsonObject sıralar).
        const QList<BolumBilgisi> b = kulliyat().bolumler(kitap(QStringLiteral("herkul:dua:tesbihat")));
        QVERIFY(b.size() > 3);
        QCOMPARE(b[0].baslik, QStringLiteral("selam"));
        QCOMPARE(b[1].baslik, QStringLiteral("tuncina"));
        QCOMPARE(b[2].baslik, QStringLiteral("nukaddimu"));
    }

    void arapca_kitap_ve_dua_basliklari()
    {
        const QList<BolumBilgisi> cevsen = kulliyat().bolumler(kitap(QStringLiteral("herkul:dua:cevsen")));
        QVERIFY(cevsen.first().baslik.endsWith(QStringLiteral(" — 1")));
        QVERIFY(cevsen.first().sayfaNolari.isEmpty());
        const QList<BolumBilgisi> aksam = kulliyat().bolumler(kitap(QStringLiteral("herkul:dua:aksam-dualari")));
        QVERIFY(aksam.first().baslik.contains(QStringLiteral(" — ")));
        QVERIFY(!aksam.first().baslik.endsWith(QStringLiteral("null")));
    }

    void icindekiler_risale_agaci()
    {
        const QList<IcindekilerDugumu> toc = kulliyat().icindekiler(kitap(QStringLiteral("herkul:risale:sozler")));
        QVERIFY(!toc.isEmpty());
        bool cocuklu = false;
        for (const IcindekilerDugumu& d : toc) {
            QVERIFY(!d.baslik.isEmpty() || !d.cocuklar.isEmpty());
            cocuklu = cocuklu || !d.cocuklar.isEmpty();
        }
        QVERIFY(cocuklu);
        const QList<IcindekilerDugumu> pirlanta =
            kulliyat().icindekiler(kitap(QStringLiteral("herkul:pirlanta:sonsuz-nur1-148")));
        QCOMPARE(pirlanta.size(), kulliyat().bolumler(kitap(QStringLiteral("herkul:pirlanta:sonsuz-nur1-148"))).size());
        QVERIFY(pirlanta.first().sayfaNo.has_value());
    }

    void eksik_bolum_hata_firlatir()
    {
        QVERIFY_THROWS_EXCEPTION(KulliyatHatasi,
                                 kulliyat().bolum(kitap(QStringLiteral("herkul:risale:sozler")), 100000));
    }

    void eksik_risale_sayfasi_hata_firlatir()
    {
        // pagesIndex 1 ve 2 der, parça dosyası yalnız 1. sayfayı taşır.
        QTemporaryDir dizin;
        QVERIFY(dizin.isValid());
        yaz(dizin.filePath(QStringLiteral("corpus/books.json")), "[]");
        yaz(dizin.filePath(QStringLiteral("corpus/risale/deneme/book.json")),
            R"({"meta":{"title":"Deneme","author":"Y"},"toc":[{"title":"Bir","pageNumber":1}],
                "pagesIndex":[{"pageNumber":1},{"pageNumber":2}],
                "chunksIndex":[{"firstPage":1,"lastPage":2,"path":"chunks/0001.json"}]})");
        yaz(dizin.filePath(QStringLiteral("corpus/risale/deneme/chunks/0001.json")),
            R"([{"pageNumber":1,"blocks":[{"id":"b1","type":"paragraph","content":[{"text":"Bir"}]}]}])");
        const Kulliyat k(dizin.path());
        const auto deneme = k.kitap(QStringLiteral("herkul:risale:deneme"));
        QVERIFY(deneme);
        QCOMPARE(k.bolumler(*deneme).size(), 1);
        QVERIFY(hataIletisi([&] { k.bolum(*deneme, 0); }).contains(QStringLiteral("sayfaları parçalarda eksik")));
    }

    void eksik_ya_da_bozuk_json_hata_firlatir()
    {
        QTemporaryDir dizin;
        QVERIFY(dizin.isValid());
        const Kulliyat eksik(dizin.path());   // corpus/books.json yok
        QVERIFY(hataIletisi([&] { eksik.kitaplar(); }).contains(QStringLiteral("açılamadı")));
        QVERIFY_THROWS_EXCEPTION(KulliyatHatasi, eksik.raflar());

        const QString books = dizin.filePath(QStringLiteral("corpus/books.json"));
        yaz(books, "[{\"books\": [");
        const Kulliyat bozuk(dizin.path());
        QVERIFY(hataIletisi([&] { bozuk.kitaplar(); }).contains(QStringLiteral("bozuk")));
        // Başarısızlık saklanmaz: dosya düzelince aynı nesne okur.
        yaz(books, "[]");
        QCOMPARE(bozuk.kitaplar().size(), 0);

        // Kitap listesinde olup kaynağı bozuk olan Pırlanta kitabı.
        yaz(dizin.filePath(QStringLiteral("corpus/pirlanta/bozuk.json")), "{");
        const Kulliyat pirlanta(dizin.path());
        const auto kitap = pirlanta.kitap(QStringLiteral("herkul:pirlanta:bozuk"));
        QVERIFY(kitap);
        QVERIFY_THROWS_EXCEPTION(KulliyatHatasi, pirlanta.bolumler(*kitap));
        QVERIFY_THROWS_EXCEPTION(KulliyatHatasi, pirlanta.bolum(*kitap, 0));
    }

    void es_zamanli_okuma_sirayla_ayni()
    {
        sinama::kulliyatGerek();
        // Ayrı (soğuk) külliyat: LRU önbelleği iş parçacıkları arasında çekişir.
        const Kulliyat k(Kaynaklar::herkulKoku());
        QList<std::pair<KitapBilgisi, int>> isler;
        for (const QString& kimlik : {QStringLiteral("herkul:risale:sozler"), QStringLiteral("herkul:risale:lemalar"),
                                      QStringLiteral("herkul:pirlanta:sonsuz-nur1-148"), QStringLiteral("herkul:dua:cevsen"),
                                      QStringLiteral("herkul:dua:tesbihat")}) {
            const KitapBilgisi b = *k.kitap(kimlik);
            const int sayi = int(std::min<qsizetype>(k.bolumler(b).size(), 8));
            for (int i = 0; i < sayi; ++i)
                isler.append({b, i});
        }
        const auto oku = [&k](const std::pair<KitapBilgisi, int>& is) {
            const Bolum b = k.bolum(is.first, is.second);
            return sha256(b.metin) + QString::number(b.sayfalar.size());
        };
        const QStringList paralel = QtConcurrent::blockingMapped<QStringList>(isler, oku);
        QStringList sirayla;
        for (const auto& is : isler)
            sirayla << oku(is);
        QVERIFY(isler.size() > 30);
        QCOMPARE(paralel, sirayla);
    }

    void kapak_yolu()
    {
        const QString yol = kulliyat().kapakYolu(kitap(QStringLiteral("herkul:risale:asa-yi-musa")));
        QVERIFY(yol.endsWith(QStringLiteral("covers/asa-yi-musa.jpeg")));
        QVERIFY(QFile::exists(yol));
        QCOMPARE(kulliyat().kapakYolu(kitap(QStringLiteral("herkul:dua:tesbihat"))), QString());
    }

    void onbellek_sayaci()
    {
        sinama::kulliyatGerek();
        const Kulliyat k(Kaynaklar::herkulKoku());
        const KitapBilgisi sozler = *k.kitap(QStringLiteral("herkul:risale:sozler"));
        const Bolum ilk = k.bolum(sozler, 2);
        const quint64 once = k.dosyaOkumaSayaci();
        QVERIFY(once > 0);
        const Bolum ikinci = k.bolum(sozler, 2);
        QCOMPARE(k.dosyaOkumaSayaci(), once);
        QCOMPARE(ikinci.metin, ilk.metin);
    }

    // Uygulamanın kökünde külliyat yok: külliyatlı derlemede bozuk kurulumdur (hata), özel varlık paketi olmayan
    // derlemede (açık depo) kütüphane boştur.
    void kokte_kulliyat_yok()
    {
        QTemporaryDir dizin;
        qputenv("KELAM_HERKUL", dizin.path().toUtf8());
        const auto geriKoy = qScopeGuard([] { qunsetenv("KELAM_HERKUL"); });
        const Kulliyat k(Kaynaklar::herkulKoku());
        QCOMPARE(Kaynaklar::kulliyatsiz(), !KELAM_KULLIYATLI_DERLEME);
        if (KELAM_KULLIYATLI_DERLEME) {
            QVERIFY(!hataIletisi([&] { k.kitaplar(); }).isEmpty());
            return;
        }
        QVERIFY(k.kitaplar().isEmpty());
        QVERIFY(k.raflar().isEmpty());
        QVERIFY(!k.kitap(QStringLiteral("herkul:risale:sozler")).has_value());
        // Başka kökteki eksik külliyat yine hatadır.
        QVERIFY(!hataIletisi([&] { Kulliyat(dizin.filePath(QStringLiteral("baska"))).kitaplar(); }).isEmpty());
    }

    void herkul_koku_ortamdan()
    {
        qputenv("KELAM_HERKUL", "/yok/herkul");
        QCOMPARE(Kaynaklar::herkulKoku(), QStringLiteral("/yok/herkul"));
        qunsetenv("KELAM_HERKUL");
        QVERIFY(Kaynaklar::herkulKoku().endsWith(QStringLiteral("/herkul")));   // varlığı: tst_iskelet
        const QByteArray veri = qgetenv("KELAM_VERI_DIZINI");   // sınama yalıtımının dizini
        const auto geriKoy = qScopeGuard([&veri] { qputenv("KELAM_VERI_DIZINI", veri); });
        qputenv("KELAM_VERI_DIZINI", "/tmp/kelam-veri");
        QCOMPARE(Kaynaklar::veriDizini(), QStringLiteral("/tmp/kelam-veri"));
        qunsetenv("KELAM_VERI_DIZINI");
        QVERIFY(!Kaynaklar::veriDizini().isEmpty());
        QVERIFY(!Kaynaklar::onbellekDizini().isEmpty());
    }
};

QTEST_GUILESS_MAIN(TstKulliyat)
#include "tst_kulliyat.moc"

// AnytypeUygulamasi (Aşama 3 Ek §5): Anytype masaüstü uygulamasının kullanıcı klasörünü bulur ve oradaki
// custom.css'e Okur bölümünü yazar/çıkarır. Motorsuz. Sınamalar yalnız geçici dizine yazar: KELAM_ANYTYPE_UYGULAMA_KOKU
// her zaman geçici bir köke çevrilir, varsayılan kökleri sınayan işlev HOME'u da geçici dizine çevirir.
#include <QtTest>

#include "cekirdek/anytype/AnytypeUygulamasi.h"
#include "cekirdek/anytype/OzelCss.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QScopeGuard>
#include <QTemporaryDir>
#include <QTimeZone>

using namespace kelam::anytype;
using namespace Qt::StringLiterals;

namespace {

// Ortam değişkenini işlev boyunca değiştirir, sonunda eski hâline getirir.
class OrtamDegiskeni {
public:
    OrtamDegiskeni(const char* ad, const QByteArray* deger)
        : ad_(ad), vardi_(qEnvironmentVariableIsSet(ad)), eski_(qgetenv(ad))
    {
        if (deger)
            qputenv(ad_, *deger);
        else
            qunsetenv(ad_);
    }
    ~OrtamDegiskeni()
    {
        if (vardi_)
            qputenv(ad_, eski_);
        else
            qunsetenv(ad_);
    }
    OrtamDegiskeni(const OrtamDegiskeni&) = delete;
    OrtamDegiskeni& operator=(const OrtamDegiskeni&) = delete;

private:
    const char* ad_;
    bool vardi_;
    QByteArray eski_;
};

void yaz(const QString& yol, const QByteArray& icerik)
{
    QVERIFY(QDir().mkpath(QFileInfo(yol).absolutePath()));
    QFile f(yol);
    QVERIFY(f.open(QIODevice::WriteOnly | QIODevice::Truncate));
    QCOMPARE(f.write(icerik), icerik.size());
}

QByteArray oku(const QString& yol)
{
    QFile f(yol);
    if (!f.open(QIODevice::ReadOnly))
        return {};
    return f.readAll();
}

// Kullanıcının kendi iki kuralı: Türkçe yorum (UTF-8) ve geçersiz bir UTF-8 baytı (0xFF) da içerir; Okur bunları
// bayt bayt korumalıdır.
const QByteArray kKullanici = QByteArray("/* benim kurallar\xc4\xb1m: \xc3\xa7ok \xc3\xb6nemli */\n"
                                         ".block { color: red; }\n"
                                         ".header { margin: 0 \xff; }\n");

} // namespace

class TstAnytypeUygulamasi : public QObject {
    Q_OBJECT
private slots:
    void initTestCase()
    {
        // Hiçbir sınama gerçek kullanıcı klasörüne bakmasın: varsayılan kök her zaman geçici dizin.
        QVERIFY(guvenliKok_.isValid());
        qputenv("KELAM_ANYTYPE_UYGULAMA_KOKU", guvenliKok_.path().toLocal8Bit());
    }

    void aday_sirasi()
    {
        QTemporaryDir k1, k2;
        // Yalnız "Anytype/devconfig.json" var → o seçilir.
        yaz(k1.filePath(u"Anytype/devconfig.json"_s), "{}");
        auto u = anytypeUygulamaKlasoru({k1.path()});
        QVERIFY(u.has_value());
        QCOMPARE(u->klasor, k1.filePath(u"Anytype"_s));
        QCOMPARE(u->ozelCssKapali, false);

        // Önceki kökteki aday sonrakinden önce gelir.
        yaz(k2.filePath(u"anytype/devconfig.json"_s), "{}");
        u = anytypeUygulamaKlasoru({k2.path(), k1.path()});
        QVERIFY(u.has_value());
        QCOMPARE(u->klasor, k2.filePath(u"anytype"_s));
        u = anytypeUygulamaKlasoru({k1.path(), k2.path()});
        QVERIFY(u.has_value());
        QCOMPARE(u->klasor, k1.filePath(u"Anytype"_s));

        // Aynı kökte "anytype", "Anytype"tan önce (büyük/küçük harf ayrımlı dosya sisteminde).
        if (!QDir(k1.filePath(u"anytype"_s)).exists()) {
            yaz(k1.filePath(u"anytype/devconfig.json"_s), "{}");
            u = anytypeUygulamaKlasoru({k1.path()});
            QVERIFY(u.has_value());
            QCOMPARE(u->klasor, k1.filePath(u"anytype"_s));
        }
    }

    void devconfig_yoksa_aday_degil()
    {
        QTemporaryDir k1, k2;
        // Klasör ve custom.css var ama devconfig.json yok → aday değil.
        yaz(k1.filePath(u"anytype/custom.css"_s), "body {}\n");
        QVERIFY(QDir().mkpath(k1.filePath(u"Anytype"_s)));
        QVERIFY(!anytypeUygulamaKlasoru({k1.path()}).has_value());
        // devconfig.json adında bir klasör de dosya sayılmaz.
        QVERIFY(QDir().mkpath(k2.filePath(u"anytype/devconfig.json"_s)));
        QVERIFY(!anytypeUygulamaKlasoru({k2.path()}).has_value());
        QVERIFY(!anytypeUygulamaKlasoru({}).has_value());

        // Sonraki kökte devconfig.json varsa o seçilir.
        QTemporaryDir k3;
        yaz(k3.filePath(u"Anytype/devconfig.json"_s), "{}");
        const auto u = anytypeUygulamaKlasoru({k1.path(), k2.path(), k3.path()});
        QVERIFY(u.has_value());
        QCOMPARE(u->klasor, k3.filePath(u"Anytype"_s));
    }

    void user_data_path_izlenir()
    {
        QTemporaryDir k, tasinmis;
        const QString hedef = tasinmis.filePath(u"veri"_s);
        yaz(k.filePath(u"anytype/devconfig.json"_s),
            u"{\"userDataPath\": \"%1\", \"disableCss\": false}"_s.arg(hedef).toUtf8());
        auto u = anytypeUygulamaKlasoru({k.path()});
        QVERIFY(u.has_value());
        QCOMPARE(u->klasor, hedef);

        // Boş userDataPath → aday klasörün kendisi.
        yaz(k.filePath(u"anytype/devconfig.json"_s), "{\"userDataPath\": \"\"}");
        u = anytypeUygulamaKlasoru({k.path()});
        QVERIFY(u.has_value());
        QCOMPARE(u->klasor, k.filePath(u"anytype"_s));

        // Metin olmayan userDataPath yok sayılır.
        yaz(k.filePath(u"anytype/devconfig.json"_s), "{\"userDataPath\": 5}");
        u = anytypeUygulamaKlasoru({k.path()});
        QVERIFY(u.has_value());
        QCOMPARE(u->klasor, k.filePath(u"anytype"_s));
    }

    // Electron göreli yolu reddeder; Okur da çalışma dizinine göre çözüp başka yere yazmamalı.
    void goreli_user_data_path_yok_sayilir()
    {
        QTemporaryDir k;
        yaz(k.filePath(u"anytype/devconfig.json"_s), "{\"userDataPath\": \"veri\"}");
        const auto u = anytypeUygulamaKlasoru({k.path()});
        QVERIFY(u.has_value());
        QCOMPARE(u->klasor, k.filePath(u"anytype"_s));
    }

    void kok_degiskeni_yalniz_onu_verir()
    {
        QTemporaryDir k;
        const QByteArray yol = k.path().toLocal8Bit();
        OrtamDegiskeni kok("KELAM_ANYTYPE_UYGULAMA_KOKU", &yol);
        QCOMPARE(varsayilanKokler(), QStringList{k.path()});
        yaz(k.filePath(u"anytype/devconfig.json"_s), "{}");
        const auto u = anytypeUygulamaKlasoru();
        QVERIFY(u.has_value());
        QCOMPARE(u->klasor, k.filePath(u"anytype"_s));
    }

    void flatpak_koku()
    {
#if defined(Q_OS_MACOS)
        QTemporaryDir ev;
        const QByteArray evYolu = ev.path().toLocal8Bit();
        OrtamDegiskeni kok("KELAM_ANYTYPE_UYGULAMA_KOKU", nullptr);
        OrtamDegiskeni home("HOME", &evYolu);
        QCOMPARE(varsayilanKokler(), QStringList{ev.filePath(u"Library/Application Support"_s)});
        QSKIP("Flatpak/Snap kökleri yalnız Linux'ta");
#else
        QTemporaryDir ev;
        const QByteArray evYolu = ev.path().toLocal8Bit();
        OrtamDegiskeni kok("KELAM_ANYTYPE_UYGULAMA_KOKU", nullptr);
        OrtamDegiskeni home("HOME", &evYolu);
        OrtamDegiskeni xdg("XDG_CONFIG_HOME", nullptr);
        const QStringList beklenen{ev.filePath(u".config"_s), ev.filePath(u".var/app/io.anytype.anytype/config"_s),
                                   ev.filePath(u"snap/anytype/current/.config"_s)};
        QCOMPARE(varsayilanKokler(), beklenen);

        // Yalnız Flatpak'ta kurulu Anytype bulunur.
        QVERIFY(!anytypeUygulamaKlasoru().has_value());
        yaz(ev.filePath(u".var/app/io.anytype.anytype/config/anytype/devconfig.json"_s), "{}");
        auto u = anytypeUygulamaKlasoru();
        QVERIFY(u.has_value());
        QCOMPARE(u->klasor, ev.filePath(u".var/app/io.anytype.anytype/config/anytype"_s));

        // Snap, Flatpak'tan sonra; olağan kurulum ikisinden önce.
        yaz(ev.filePath(u"snap/anytype/current/.config/anytype/devconfig.json"_s), "{}");
        u = anytypeUygulamaKlasoru();
        QVERIFY(u.has_value());
        QCOMPARE(u->klasor, ev.filePath(u".var/app/io.anytype.anytype/config/anytype"_s));
        yaz(ev.filePath(u".config/anytype/devconfig.json"_s), "{}");
        u = anytypeUygulamaKlasoru();
        QVERIFY(u.has_value());
        QCOMPARE(u->klasor, ev.filePath(u".config/anytype"_s));

        // XDG_CONFIG_HOME doluysa ~/.config yerine o.
        const QByteArray xdgYolu = ev.filePath(u"xdg"_s).toLocal8Bit();
        OrtamDegiskeni xdgDolu("XDG_CONFIG_HOME", &xdgYolu);
        QCOMPARE(varsayilanKokler().value(0), ev.filePath(u"xdg"_s));
        QCOMPARE(varsayilanKokler().size(), 3);
#endif
    }

    void disable_css_okunur()
    {
        QTemporaryDir k;
        const QString dc = k.filePath(u"anytype/devconfig.json"_s);
        yaz(dc, "{\"disableCss\": true}");
        auto u = anytypeUygulamaKlasoru({k.path()});
        QVERIFY(u.has_value());
        QCOMPARE(u->ozelCssKapali, true);
        yaz(dc, "{\"disableCss\": false}");
        u = anytypeUygulamaKlasoru({k.path()});
        QVERIFY(u.has_value());
        QCOMPARE(u->ozelCssKapali, false);
        // Yalnız JSON true: metin "true" ya da 1 kapalı saymaz.
        yaz(dc, "{\"disableCss\": \"true\"}");
        u = anytypeUygulamaKlasoru({k.path()});
        QVERIFY(u.has_value());
        QCOMPARE(u->ozelCssKapali, false);
        yaz(dc, "{\"disableCss\": 1}");
        u = anytypeUygulamaKlasoru({k.path()});
        QVERIFY(u.has_value());
        QCOMPARE(u->ozelCssKapali, false);
    }

    void bozuk_devconfig_cokertmez()
    {
        QTemporaryDir k;
        const QString dc = k.filePath(u"anytype/devconfig.json"_s);
        for (const QByteArray& bozuk : {QByteArray("{bozuk"), QByteArray(""), QByteArray("[1, 2]"),
                                        QByteArray("\xff\xfe\x00"), QByteArray("null")}) {
            yaz(dc, bozuk);
            const auto u = anytypeUygulamaKlasoru({k.path()});
            QVERIFY2(u.has_value(), bozuk.toHex().constData());
            QCOMPARE(u->klasor, k.filePath(u"anytype"_s));
            QCOMPARE(u->ozelCssKapali, false);
        }
    }

    void acinca_bolum_eklenir_baska_icerik_korunur()
    {
        QTemporaryDir k;
        const QString css = k.filePath(u"custom.css"_s);

        // Dosya yokken açmak: yalnız Okur bölümü.
        QString hata = u"eski"_s;
        QVERIFY(ozelCssUygula(k.path(), true, QByteArray("TTF1"), &hata));
        QCOMPARE(oku(css), okurBolumu(QByteArray("TTF1")).toLatin1());

        // Kullanıcının kuralları varken açmak: kurallar bayt bayt başta kalır, Okur bölümü sona eklenir.
        yaz(css, kKullanici);
        QVERIFY(ozelCssUygula(k.path(), true, QByteArray("TTF1"), &hata));
        const QByteArray bir = oku(css);
        QVERIFY(bir.startsWith(kKullanici));
        QCOMPARE(bir, kKullanici + okurBolumu(QByteArray("TTF1")).toLatin1());

        // Yazı tipi değişince bölüm tazelenir; tek bölüm, kullanıcı kuralları yine aynı.
        QVERIFY(ozelCssUygula(k.path(), true, QByteArray("TTF2"), nullptr));
        const QByteArray iki = oku(css);
        QCOMPARE(iki, kKullanici + okurBolumu(QByteArray("TTF2")).toLatin1());
        QCOMPARE(iki.count("/* okur:baslangic */"), 1);
    }

    void kapatinca_yalniz_okur_bolumu_cikar()
    {
        QTemporaryDir k;
        const QString css = k.filePath(u"custom.css"_s);
        yaz(css, kKullanici);
        QVERIFY(ozelCssUygula(k.path(), true, QByteArray("TTF"), nullptr));
        // Kullanıcı sonradan bölümün ardına kendi kuralını ekler.
        const QByteArray sonra = ".son { top: 0; } /* \xc5\x9f */\n";
        yaz(css, oku(css) + sonra);

        QString hata;
        QVERIFY(ozelCssUygula(k.path(), false, QByteArray("TTF"), &hata));
        QCOMPARE(oku(css), kKullanici + sonra);
    }

    void degismediyse_yazilmaz()
    {
        QTemporaryDir k;
        const QString css = k.filePath(u"custom.css"_s);
        yaz(css, kKullanici);
        QVERIFY(ozelCssUygula(k.path(), true, QByteArray("TTF"), nullptr));
        const QDateTime eski = QDateTime::currentDateTimeUtc().addDays(-3);
        {
            QFile f(css);
            QVERIFY(f.open(QIODevice::ReadWrite));
            QVERIFY(f.setFileTime(eski, QFileDevice::FileModificationTime));
        }
        const auto zaman = [&] { return QFileInfo(css).lastModified(QTimeZone::UTC); };
        const QDateTime once = zaman();
        QCOMPARE(once.toSecsSinceEpoch(), eski.toSecsSinceEpoch());

        // Aynı yazı tipiyle yeniden açmak: içerik aynı → dosyaya dokunulmaz.
        QVERIFY(ozelCssUygula(k.path(), true, QByteArray("TTF"), nullptr));
        QCOMPARE(zaman(), once);

        // Okur bölümü olmayan dosyada kapatmak da dokunmaz.
        yaz(css, kKullanici);
        {
            QFile f(css);
            QVERIFY(f.open(QIODevice::ReadWrite));
            QVERIFY(f.setFileTime(eski, QFileDevice::FileModificationTime));
        }
        QVERIFY(ozelCssUygula(k.path(), false, QByteArray("TTF"), nullptr));
        QCOMPARE(zaman().toSecsSinceEpoch(), eski.toSecsSinceEpoch());
        QCOMPARE(oku(css), kKullanici);
    }

    void dosya_yoksa_kapatmak_olusturmaz()
    {
        QTemporaryDir k;
        QString hata;
        QVERIFY(ozelCssUygula(k.path(), false, QByteArray("TTF"), &hata));
        QVERIFY(!QFileInfo::exists(k.filePath(u"custom.css"_s)));
        // Geçici dosya da kalmaz.
        QCOMPARE(QDir(k.path()).entryList(QDir::AllEntries | QDir::NoDotAndDotDot | QDir::Hidden), QStringList{});
    }

    // Denetim C1: bitişi silinmiş bölümün ardındaki kullanıcı kuralı, seçenek her açılışta tazelenince de kalır.
    void yarim_bolumde_kullanici_kurali_silinmez()
    {
        QTemporaryDir k;
        const QString css = k.filePath(u"custom.css"_s);
        const QByteArray yarim = ".a{}\n/* okur:baslangic */\n@font-face{}\n" + kKullanici;
        yaz(css, yarim);
        int adim = 0;
        for (const bool acik : {true, true, false}) {
            ++adim;
            QVERIFY(ozelCssUygula(k.path(), acik, QByteArray("TTF"), nullptr));
            QVERIFY2(oku(css).contains(kKullanici), qPrintable(u"%1. adımda kullanıcı kuralı silindi"_s.arg(adim)));
        }
        yaz(css, yarim);
        const QByteArray kalan = ".a{}\n@font-face{}\n" + kKullanici;
        const QByteArray bolum = okurBolumu(QByteArray("TTF")).toLatin1();
        for (int i = 0; i < 3; ++i) {
            QVERIFY(ozelCssUygula(k.path(), true, QByteArray("TTF"), nullptr));
            QCOMPARE(oku(css), kalan + bolum);
        }
        for (int i = 0; i < 2; ++i) {
            QVERIFY(ozelCssUygula(k.path(), false, QByteArray("TTF"), nullptr));
            QCOMPARE(oku(css), kalan);
        }
    }

    // Denetim I1: bölüm iki kez girmişse açmak tek bölüm bırakır, kapatmak iz bırakmaz.
    void iki_bolumde_iz_kalmaz()
    {
        QTemporaryDir k;
        const QString css = k.filePath(u"custom.css"_s);
        const QByteArray eski = okurBolumu(QByteArray("ESKI")).toLatin1();
        const QByteArray iki = ".a{}\n" + eski + kKullanici + eski;
        yaz(css, iki);
        QVERIFY(ozelCssUygula(k.path(), false, QByteArray("TTF"), nullptr));
        QCOMPARE(oku(css), ".a{}\n" + kKullanici);
        yaz(css, iki);
        QVERIFY(ozelCssUygula(k.path(), true, QByteArray("TTF"), nullptr));
        QCOMPARE(oku(css), ".a{}\n" + okurBolumu(QByteArray("TTF")).toLatin1() + kKullanici);
    }

    // Y2: dosyanın başındaki BOM (EF BB BF) kullanıcının içeriğidir; bölüm onun ardına eklenir ve iz bırakmadan çıkar.
    void bom_korunur_bolum_eklenir_ve_cikar()
    {
        const QTemporaryDir dizin;
        const QString css = dizin.filePath(u"custom.css"_s);
        const QByteArray bom = "\xef\xbb\xbf";
        const QByteArray bolum = okurBolumu("TTF").toLatin1();

        yaz(css, bom + kKullanici);
        QVERIFY(ozelCssUygula(dizin.path(), true, "TTF", nullptr));
        QCOMPARE(oku(css), bom + kKullanici + bolum);
        QVERIFY(ozelCssUygula(dizin.path(), true, "TTF", nullptr));
        QCOMPARE(oku(css), bom + kKullanici + bolum);
        QVERIFY(ozelCssUygula(dizin.path(), false, {}, nullptr));
        QCOMPARE(oku(css), bom + kKullanici);

        // Düzenleyici BOM'u Okur bölümünün önüne koymuş: BOM bölümün satırını paylaşır, bölüm kendi satırına iner. Bir satır
        // sonu eklenir, yinelenince birikmez; kullanıcının baytları aynen kalır.
        yaz(css, bom + bolum + kKullanici);
        for (int i = 0; i < 3; ++i) {
            QVERIFY(ozelCssUygula(dizin.path(), true, "YENI", nullptr));
            QCOMPARE(oku(css), bom + "\n" + okurBolumu("YENI").toLatin1() + "\n" + kKullanici);
        }
        QVERIFY(ozelCssUygula(dizin.path(), false, {}, nullptr));
        QCOMPARE(oku(css), bom + "\n\n" + kKullanici);
    }

    void sembolik_bag_korunur()
    {
        // Ayar dosyalarını bir depodan bağlayan kullanıcı: custom.css bağ olarak kalır, hedefi güncellenir.
        QTemporaryDir k, depo;
        const QString hedef = depo.filePath(u"benim.css"_s);
        yaz(hedef, kKullanici);
        const QString css = k.filePath(u"custom.css"_s);
        QVERIFY(QFile::link(hedef, css));
        QVERIFY(ozelCssUygula(k.path(), true, QByteArray("TTF"), nullptr));
        QVERIFY(QFileInfo(css).isSymLink());
        QCOMPARE(oku(hedef), kKullanici + okurBolumu(QByteArray("TTF")).toLatin1());
        QVERIFY(ozelCssUygula(k.path(), false, QByteArray("TTF"), nullptr));
        QVERIFY(QFileInfo(css).isSymLink());
        QCOMPARE(oku(hedef), kKullanici);
    }

    void salt_okunur_dosyada_hata_metni()
    {
        QTemporaryDir k;
        const QString css = k.filePath(u"custom.css"_s);
        yaz(css, kKullanici);
        QVERIFY(QFile::setPermissions(css, QFileDevice::ReadOwner | QFileDevice::ReadUser));
        if (QFileInfo(css).isWritable())
            QSKIP("Salt okunur dosyaya yazılabiliyor (root?)");

        QString hata;
        QVERIFY(!ozelCssUygula(k.path(), true, QByteArray("TTF"), &hata));
        QCOMPARE(hata, u"Anytype'ın custom.css dosyasına yazılamadı."_s);
        QVERIFY(!hata.contains(k.path()));
        QVERIFY(!hata.contains(u'/'));
        QCOMPARE(oku(css), kKullanici);
        QVERIFY(!QFileInfo(css).isWritable());
        // Yazılamayan bir dosyada kapatmak da hata verir; dosya yine aynı.
        QVERIFY(QFile::setPermissions(css, QFileDevice::ReadOwner | QFileDevice::WriteOwner));
        QVERIFY(ozelCssUygula(k.path(), true, QByteArray("TTF"), nullptr));
        QVERIFY(QFile::setPermissions(css, QFileDevice::ReadOwner | QFileDevice::ReadUser));
        hata.clear();
        const QByteArray acik = oku(css);
        QVERIFY(!ozelCssUygula(k.path(), false, QByteArray("TTF"), &hata));
        QCOMPARE(hata, u"Anytype'ın custom.css dosyasına yazılamadı."_s);
        QCOMPARE(oku(css), acik);

        // Okunamayan dosya: ayrı, yolsuz metin; dosya aynen kalır.
        QVERIFY(QFile::setPermissions(css, QFileDevice::WriteOwner));
        hata.clear();
        QVERIFY(!ozelCssUygula(k.path(), true, QByteArray("TTF"), &hata));
        QCOMPARE(hata, u"Anytype'ın custom.css dosyası okunamadı."_s);
        QVERIFY(QFile::setPermissions(css, QFileDevice::ReadOwner | QFileDevice::WriteOwner));
        QCOMPARE(oku(css), acik);

        // Yazılamayan klasörde dosya yoksa açmak hata verir, bir şey oluşmaz.
        QTemporaryDir k2;
        const auto geriAl = qScopeGuard([&] {
            QFile::setPermissions(k2.path(), QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner);
        });
        QVERIFY(QFile::setPermissions(k2.path(), QFileDevice::ReadOwner | QFileDevice::ExeOwner));
        hata.clear();
        QVERIFY(!ozelCssUygula(k2.path(), true, QByteArray("TTF"), &hata));
        QCOMPARE(hata, u"Anytype'ın custom.css dosyasına yazılamadı."_s);
        QVERIFY(!QFileInfo::exists(k2.filePath(u"custom.css"_s)));
    }

private:
    QTemporaryDir guvenliKok_;
};

QTEST_GUILESS_MAIN(TstAnytypeUygulamasi)
#include "tst_anytype_uygulamasi.moc"

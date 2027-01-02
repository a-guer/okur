// Kitap sayfası yazıcı (Task 5), motorsuz: SayfaYazici::hesapla işlem üretimi ve SahteSayfa (küçük bir blok ağacı
// benzetimi: insert/move/update/delete/set_properties) üzerinde uçtan uca yazım. Gerçek motor:
// tst_anytype_sayfa_motor.

#include <QtTest>

#include "cekirdek/anytype/AnyBlockCevirici.h"
#include "cekirdek/anytype/AnytypeIstemcisi.h"
#include "cekirdek/anytype/DefterKaydi.h"
#include "cekirdek/anytype/EslemeKaydi.h"
#include "cekirdek/anytype/HerkulAnlamlari.h"
#include "cekirdek/anytype/KelimeYazici.h"
#include "cekirdek/anytype/KitapSayfasiPlani.h"
#include "cekirdek/anytype/NotBloklari.h"
#include "cekirdek/anytype/NotEsitleyici.h"
#include "cekirdek/anytype/OzellikDegeri.h"
#include "cekirdek/anytype/SayfaYazici.h"
#include "cekirdek/arama/Katlama.h"
#include "cekirdek/depo/Depo.h"
#include "cekirdek/kulliyat/Kulliyat.h"
#include "cekirdek/okuma/OkunanBolumler.h"

#include "yardimci/OrtakSenaryo.h"
#include "yardimci/SahteSayfa.h"
#include "yardimci/SozlukTohumu.h"
#include "yardimci/Varlik.h"

#include <QJsonDocument>
#include <QRandomGenerator>
#include <QSqlDatabase>
#include <QSqlQuery>
#include <QTemporaryDir>
#include <QTimeZone>

#include <cmath>

using namespace kelam;
using namespace kelam::anytype;
using namespace Qt::StringLiterals;
using namespace kelam::anytype::ortak;

namespace {

// Sentetik kitap (Kurulum, bolumYap, sayfalaraBol) ve yazım (yaz): yardimci/OrtakSenaryo.h.

// Tek seferde, boş sayfaya yazılmış hâlin düzeni (karşılaştırma tabanı).
QStringList temizDuzen(const Kurulum& k)
{
    SahteSayfa s;
    yaz(s, k);
    return s.duzen();
}

int islemSayisi(const QList<QJsonArray>& yamalar, const QString& op)
{
    int n = 0;
    for (const QJsonArray& a : yamalar)
        for (const QJsonValue& v : a) n += v.toObject().value(u"op"_s).toString() == op;
    return n;
}

SayfaYazimi hesapla(SahteSayfa& s, const Kurulum& k, int butce = INT_MAX)
{
    const QJsonObject o = *s.oku(nullptr);
    const QJsonObject oz = o.value(u"properties"_s).toObject();
    return SayfaYazici::hesapla(k.plan(), EslemeKaydi::parcalardan(oz), o.value(u"blocks"_s).toArray(), k.icerik(), oz,
        butce);
}

QStringList islemTurleri(const QList<QJsonObject>& l)
{
    QStringList s;
    for (const QJsonObject& o : l) s << o.value(u"op"_s).toString();
    return s;
}

// `id`ye dokunan (silen/güncelleyen) işlem var mı.
bool dokunur(const QList<QJsonObject>& l, const QString& id)
{
    for (const QJsonObject& o : l) {
        const QString op = o.value(u"op"_s).toString();
        if ((op == u"delete_block"_s || op == u"update_block"_s) && o.value(u"id"_s).toString() == id) return true;
    }
    return false;
}
bool dokunur(const QList<QJsonArray>& l, const QString& id)
{
    for (const QJsonArray& a : l)
        for (const QJsonValue& v : a)
            if (dokunur(QList<QJsonObject>{v.toObject()}, id)) return true;
    return false;
}

QString gri(const QString& m) { return u"<font color=\"grey\">%1</font>"_s.arg(m); }

// `n` paragraflık bölüm: her paragraf iki cümle ("A7 bir. A7 iki."); not paragraf sonuna da ortasına da düşebilir.
QStringList ikiCumleli(const QString& ad, int n)
{
    QStringList l;
    for (int i = 0; i < n; ++i) l << u"%1%2 bir. %1%2 iki."_s.arg(ad).arg(i);
    return l;
}

// Kitap metninin cümleleri, sayfadaki sırayla: (blok, cümle).
QList<std::pair<QString, QString>> cumleler(SahteSayfa& s)
{
    static const QRegularExpression cumle(u"[A-Z]\\d+ (?:bir|iki)\\."_s);
    QList<std::pair<QString, QString>> l;
    for (const QJsonValue& v : s.bloklarListesi()) {
        const QJsonObject o = v.toObject();
        if (o.value(u"indent"_s).toInt() != 1) continue;
        for (auto it = cumle.globalMatch(o.value(u"text"_s).toString()); it.hasNext();)
            l << std::pair{o.value(u"id"_s).toString(), it.next().captured(0)};
    }
    return l;
}

// --- Kelime bağlantıları (Görev 6) ---

// Bölümdeki her `kelime` geçişini `anlam`'lı ayrı parça yapar (Risale lügati).
Bolum anlamli(Bolum b, const QString& kelime, const QString& anlam = u"mana"_s)
{
    for (Sayfa& sf : b.sayfalar)
        for (Blok& bl : sf.bloklar) {
            QList<Parca> yeni;
            for (const Parca& p : std::as_const(bl.parcalar)) {
                const qsizetype i = p.anlam.isEmpty() ? p.metin.indexOf(kelime) : -1;
                if (i < 0) {
                    yeni << p;
                    continue;
                }
                Parca a = p, k = p, z = p;
                a.metin = p.metin.left(i);
                k.bas = p.bas + int(i);
                k.metin = kelime;
                k.anlam = anlam;
                z.bas = k.son();
                z.metin = p.metin.mid(i + kelime.size());
                for (const Parca* x : {&a, &k, &z})
                    if (!x->metin.isEmpty()) yeni << *x;
            }
            bl.parcalar = yeni;
        }
    return b;
}

// Kurulum; "Alfa" (bölüm 0, üç blok) ve "Gama" (bölüm 1) anlamlı, "Epsilon" okunmamış bölümde anlamlı.
Kurulum kelimeKurulumu()
{
    Kurulum k;
    k.bolumler[0] = anlamli(k.bolumler[0], u"Alfa"_s);
    k.bolumler[1] = anlamli(k.bolumler[1], u"Gama"_s);
    k.bolumler[2] = anlamli(k.bolumler[2], u"Epsilon"_s);
    return k;
}

// KelimeAyari ve kelimeIcerigi: yardimci/OrtakSenaryo.h.

// Kelime verisiyle yazım ve saf hesap: kayıtçı açıkken örnek olur (kitap_kelime.json; yardimci/OrtakSenaryo.h).
bool kelimeYaz(SahteSayfa& s, const Kurulum& k, const KelimeAyari& a, int butce = INT_MAX, bool* devam = nullptr)
{
    return kayitli::kitapKelimeYaz(s, k, a, butce, devam);
}

SayfaYazimi kelimeHesapla(SahteSayfa& s, const Kurulum& k, const KelimeAyari& a) { return kayitli::kitapKelimeHesapla(s, k, a); }

// update_block işlemlerinin kimlikleri.
QSet<QString> guncellenenler(const QList<QJsonObject>& l)
{
    QSet<QString> g;
    for (const QJsonObject& o : l)
        if (o.value(u"op"_s).toString() == u"update_block"_s) g.insert(o.value(u"id"_s).toString());
    return g;
}

// Kitap metni bloklarından metninde `parca` geçenler.
QSet<QString> metinBloklari(SahteSayfa& s, const QString& parca)
{
    QSet<QString> l;
    const EslemeKaydi k = s.kayit();
    for (const auto& b : k.bolumler)
        for (const QString& id : b.metin)
            if (s.metni(id).contains(parca)) l.insert(id);
    return l;
}

QSet<QString> kayitKimlikleri(const EslemeKaydi& k)
{
    QSet<QString> s{k.yerImleri.baslik, k.yerImleri.liste};
    for (const auto* l : {&k.bolumler, &k.eski})
        for (const auto& b : *l) {
            s.insert(b.toggle);
            for (const QString& m : b.metin) s.insert(m);
        }
    s.remove(QString());
    return s;
}


// --- Okuma günlüğü ve özellikler (Aşama 3 Görev 5) ---

constexpr qint64 DAKIKA = 60'000;
// İstanbul saatiyle an (Kurulum::Okuma'nın öntanımlı dilimi).
qint64 an(int yil, int ay, int gun, int saat = 12, int dakika = 0)
{
    return QDateTime(QDate(yil, ay, gun), QTime(saat, dakika), QTimeZone("Europe/Istanbul")).toMSecsSinceEpoch();
}
GunKatkisi katki(qint64 bas, int dakika, int basBolum, int sonBolum)
{
    GunKatkisi g;
    g.sure = dakika * DAKIKA;
    g.basZaman = bas;
    g.basBolum = basBolum;
    g.sonZaman = bas + dakika * DAKIKA;
    g.sonBolum = sonBolum;
    return g;
}
QString cihazA() { return cihazOzeti(u"cihaz-a"_s); }
QString cihazB() { return cihazOzeti(u"cihaz-b"_s); }

// Okuma verili kurulum: cihaz A 14 Ara 2026'da 25 dk okumuş (1. → 2. Bölüm); ilerleme %42; kitabın %65'i okunmuş.
Kurulum gunlukKurulumu()
{
    Kurulum k;
    k.okuma.emplace();
    k.okuma->yerelKatkilar[u"2026-12-14"_s][cihazA()] = katki(an(2026, 12, 14, 9, 30), 25, 0, 1);
    k.okuma->okunanKayitlari = {{0, an(2026, 12, 14, 9, 30), an(2026, 12, 14, 9, 40)},
        {1, an(2026, 12, 14, 9, 40), an(2026, 12, 14, 9, 55)}};
    k.okuma->ilerleme = 0.42;
    k.okuma->sonOkuma = an(2026, 12, 14, 9, 55);
    return k;
}
const QString ARALIK_14 = u"14 Ara 2026 · 25 dk · 1. Bölüm → 2. Bölüm"_s;
const QString ARALIK_15 = u"15 Ara 2026 · 10 dk · 2. Bölüm"_s;
const QString OCAK_3 = u"3 Oca 2027 · 1 sa 10 dk · 2. Bölüm → 4. Bölüm"_s;
void aralik15Ekle(Kurulum* k) { k->okuma->yerelKatkilar[u"2026-12-15"_s][cihazA()] = katki(an(2026, 12, 15, 20, 0), 10, 1, 1); }
void ocak3Ekle(Kurulum* k) { k->okuma->yerelKatkilar[u"2027-01-03"_s][cihazA()] = katki(an(2027, 1, 3, 21, 0), 70, 1, 3); }

QString gunlukBasligi() { return u"0|heading_3|"_s + kacis(SayfaYazici::GUNLUK_BASLIGI); }
QString ayMetni(const QStringList& satirlar)
{
    QStringList l;
    for (const QString& x : satirlar) l << kacis(x);
    return l.join(u'\n');
}
QString ayBlogu(const QStringList& satirlar) { return u"0|paragraph|"_s + ayMetni(satirlar); }

// Gönderilen yamalarda taşınan ve silinen blokların kimlikleri.
QStringList tasinanVeSilinenler(const QList<QJsonArray>& yamalar)
{
    QStringList l;
    for (const QJsonArray& a : yamalar)
        for (const QJsonValue& v : a)
            if (const QString op = v.toObject().value(u"op"_s).toString(); op == u"move_block"_s || op == u"delete_block"_s)
                l << v.toObject().value(u"id"_s).toString();
    return l;
}

// Blok işlemleri (set_properties dışındakiler).
QStringList blokIslemleri(const QList<QJsonObject>& l)
{
    QStringList s = islemTurleri(l);
    s.removeAll(u"set_properties"_s);
    return s;
}
// İlk insert_blocks işlemi.
QJsonObject eklemeIslemi(const QList<QJsonObject>& l)
{
    for (const QJsonObject& o : l)
        if (o.value(u"op"_s).toString() == u"insert_blocks"_s) return o;
    return {};
}
// Kullanıcının Anytype'taki eylemi (sayaçlara ve kayıtlı çağrılara girmez).
bool kullanici(SahteSayfa& s, const QJsonObject& op)
{
    QString h;
    const bool tamam = s.islemUygula(op, &h);
    if (!tamam) qWarning() << "kullanici:" << h;
    return tamam;
}
QJsonObject tasi(const QString& id, QJsonObject hedef)
{
    hedef[u"op"_s] = u"move_block"_s;
    hedef[u"id"_s] = id;
    return hedef;
}
QJsonObject sil(const QString& id) { return QJsonObject{{u"op"_s, u"delete_block"_s}, {u"id"_s, id}}; }
QJsonObject metinYap(const QString& id, const QString& metin)
{
    return QJsonObject{{u"op"_s, u"update_block"_s}, {u"id"_s, id}, {u"set"_s, QJsonObject{{u"text"_s, metin}}}};
}
// Metni verilen (tek) bloğun kimliği.
QString metniOlanBlok(const SahteSayfa& s, const QString& metin)
{
    for (auto it = s.d.cbegin(); it != s.d.cend(); ++it)
        if (it->alan.value(u"text"_s).toString() == metin) return it.key();
    return {};
}
// Sayfadaki 📖 başlığı sayısı.
int gunlukBasligiSayisi(SahteSayfa& s) { return int(s.duzen().count(gunlukBasligi())); }
// Kaydın parçalarından ay girdisini (`a`) taşıyanın özellik anahtarı.
QString ayParcasi(const SahteSayfa& s, const QString& ay)
{
    for (int i = 1; i < EslemeKaydi::PARCA_SAYISI; ++i) {
        const QString a = EslemeKaydi::parcaAnahtari(i);
        if (QJsonDocument::fromJson(s.ozellikler.value(a).toString().toUtf8()).object().value(u"a"_s).toObject().contains(ay)) return a;
    }
    return {};
}
QJsonValue ayGirdisi(const SahteSayfa& s, const QString& ay)
{
    return QJsonDocument::fromJson(s.ozellikler.value(ayParcasi(s, ay)).toString().toUtf8()).object().value(u"a"_s).toObject().value(ay);
}
// Bu yazımda eşleme kaydını taşıyan yamanın sırası (çağrının kendi sayacıyla, 1'den; yoksa 0). Sayfanın kopyasında denenir,
// ortak fikstüre girmez.
int kayitYamasiSirasi(const SahteSayfa& s, const Kurulum& k)
{
    SahteSayfa kopya = s;
    Kayitci* const kayitcisi = std::exchange(kayitci, nullptr);
    const bool tamam = yaz(kopya, k);
    kayitci = kayitcisi;
    if (!tamam) return 0;
    for (qsizetype i = s.yamalar.size(); i < kopya.yamalar.size(); ++i)
        for (const QJsonValue& v : std::as_const(kopya.yamalar[i])) {
            const QJsonObject set = v.toObject().value(u"set"_s).toObject();
            for (int p = 0; p < EslemeKaydi::PARCA_SAYISI; ++p)
                if (set.contains(EslemeKaydi::parcaAnahtari(p))) return int(i - s.yamalar.size()) + 1;
        }
    return 0;
}

}  // namespace

class TstAnytypeSayfa : public QObject {
    Q_OBJECT

private slots:
    void test_esleme_kaydi_gidis_donus()
    {
        const EslemeKaydi k = ornekKayit();   // OrtakSenaryo.h (kayit.json da bundan)
        const QString j = k.yaz();
        QVERIFY(j.contains(u"\"s\":1"_s));
        const EslemeKaydi c = EslemeKaydi::coz(j);
        QVERIFY(!c.bozuk);
        QVERIFY(!c.yeniSurum);
        QVERIFY(c == k);
        QCOMPARE(c.yaz(), j);
        QCOMPARE(c.notlar[u"n1"_s].surum.value(u"s2"_s), u"-"_s);
        QVERIFY(!c.kimlikler().contains(u"s1"_s));   // sürüm blokları kullanıcınındır: SayfaYazici dokunmaz
        QVERIFY(c.notlar[u"n2"_s].surum.isEmpty());
        for (const QString& m : bozukKayitMetinleri()) QVERIFY2(EslemeKaydi::coz(m).bozuk, qPrintable(m));   // sürümsüz dahil
        QVERIFY(!EslemeKaydi::coz(QString()).bozuk);
        QCOMPARE(ozet16(u"abc"_s), u"ba7816bf8f01cfea"_s);
        // Daha yeni bir Okur'un kaydı bozuk değildir: tanınır, içeriği okunmaz.
        const EslemeKaydi yeni = EslemeKaydi::coz(u"{\"s\":4,\"b\":\"başka biçim\"}"_s);
        QVERIFY(yeni.yeniSurum);
        QVERIFY(!yeni.bozuk);
        QVERIFY(yeni.bolumler.isEmpty());

        // Sıkılık: her blok kimliği kayıtta bir kez geçer; özetler sırayla tek dizede.
        EslemeKaydi buyuk;
        EslemeKaydi::Bolum bb;
        bb.k = u"0.0-1.0"_s;
        bb.toggle = u"toggle-kimligi-000000000"_s;
        bb.uretimOzet.insert(bb.toggle, EslemeKaydi::uretimOzeti(QJsonObject{{u"type"_s, u"toggle"_s}}));
        for (int i = 0; i < 1000; ++i) {
            const QString id = u"%1"_s.arg(i, 24, 10, QChar(u'0'));
            bb.metin << id;
            bb.metinOzet.insert(id, EslemeKaydi::metinOzeti(id));
            bb.uretimOzet.insert(id, EslemeKaydi::uretimOzeti(QJsonObject{{u"text"_s, id}}));
        }
        buyuk.bolumler << bb;
        const QString bj = buyuk.yaz();
        QCOMPARE(bj.count(bb.metin[500]), 1);
        const double blokBasina = double(bj.size()) / 1001;
        qInfo() << "kayıt: blok başına" << blokBasina << "bayt (24 karakterlik kimlikle)";
        QVERIFY2(blokBasina < 50, qPrintable(QString::number(blokBasina)));
        QVERIFY(EslemeKaydi::coz(bj) == buyuk);
        QCOMPARE(EslemeKaydi::uretimOzeti(QJsonObject{{u"text"_s, u"x"_s}}).size(), EslemeKaydi::URETIM_OZETI);
    }

    void test_ilk_yazim()
    {
        Kurulum k;
        SahteSayfa s;
        const KitapSayfasiPlani plan = k.plan();
        QCOMPARE(plan.bolumler.size(), 4);
        const SayfaYazimi y = hesapla(s, k);
        // Boş sayfada yalnız ekleme ve özellik; taşıma/silme/güncelleme yok.
        for (const QString& t : islemTurleri(y.islemler))
            QVERIFY2(t == u"insert_blocks"_s || t == u"set_properties"_s, qPrintable(t));
        QVERIFY(yaz(s, k));
        const int s3 = int(k.bolumler[0].metin.indexOf(u"Alfa üç."_s));   // notun sayfası (s. 2) burada biter
        const QStringList beklenen{
            u"0|heading_3|🔖 Yer imleri"_s,
            u"0|paragraph|· 2. Bölüm, s.5 — “Gama bir. Delta bir…”"_s,
            u"0|toggle|"_s + kacis(plan.bolumler[0].baslik),
            u"1|paragraph|Alfa bir."_s,
            u"1|paragraph|"_s + gri(u"— 1 —"_s),
            u"1|paragraph|Alfa iki."_s,
            u"1|paragraph|"_s + gri(u"— 2 —"_s),
            u"0|paragraph|Birinci not"_s,
            u"0|toggle|"_s + kacis(plan.bolumler[1].baslik),
            u"1|paragraph|Alfa üç."_s,
            u"1|paragraph|"_s + gri(u"— 3 —"_s),
            u"1|paragraph|Beta bir."_s,
            u"1|paragraph|"_s + gri(u"— 4 —"_s),
            u"1|paragraph|Gama bir."_s,
            u"1|paragraph|Delta bir."_s,
            u"1|paragraph|"_s + gri(u"— 5 —"_s),
            u"0|paragraph|"_s + gri(u"· 3. Bölüm okunmadı ·"_s),
            u"0|toggle|"_s + kacis(plan.bolumler[3].baslik),
            u"1|paragraph|Zeta bir. Zeta iki."_s,
            u"1|paragraph|"_s + gri(u"— 7 —"_s),
        };
        QCOMPARE(s.duzen(), beklenen);
        // Okunmadı satırı ortalı.
        const QJsonArray b = s.bloklarListesi();
        QCOMPARE(b[16].toObject().value(u"align"_s).toString(), u"center"_s);
        // Kayıt: her Okur bloğu sayılı, notlar ayrı, özetler motorun okuduğu metinden.
        const EslemeKaydi kayit = s.kayit();
        QVERIFY(!kayit.bozuk);
        QCOMPARE(kayit.bolumler.size(), 4);
        QCOMPARE(kayit.bolumler[0].k, u"0.0-0.%1"_s.arg(s3));
        QCOMPARE(kayit.bolumler[2].k, u"u2-2"_s);
        QCOMPARE(kayit.bolumler[0].toggle, b[2].toObject().value(u"id"_s).toString());
        QCOMPARE(kayit.bolumler[0].metin.size(), 4);
        QCOMPARE(kayit.bolumler[0].metin[0], b[3].toObject().value(u"id"_s).toString());
        QCOMPARE(kayit.bolumler[0].notlar, QStringList{u"n1"_s});
        QCOMPARE(kayit.bolumler[1].metin.size(), 7);
        QCOMPARE(kayit.yerImleri.baslik, b[0].toObject().value(u"id"_s).toString());
        QCOMPARE(kayit.yerImleri.liste, b[1].toObject().value(u"id"_s).toString());
        QCOMPARE(kayit.notlar.value(u"n1"_s).bloklar, QStringList{b[7].toObject().value(u"id"_s).toString()});
        QCOMPARE(kayit.notlar.value(u"n1"_s).zaman, 1000);
        QVERIFY(!kayit.notlar.value(u"n1"_s).ozet.isEmpty());
        for (const QJsonValue& v : b) {
            const QString id = v.toObject().value(u"id"_s).toString();
            if (id == kayit.notlar.value(u"n1"_s).bloklar.value(0)) continue;
            const QString oz = EslemeKaydi::metinOzeti(v.toObject().value(u"text"_s).toString());
            bool bulundu = kayit.yerImleri.metinOzet.value(id) == oz;
            for (const auto& bl : kayit.bolumler) bulundu = bulundu || bl.metinOzet.value(id) == oz;
            QVERIFY2(bulundu, qPrintable(id));
        }
        QCOMPARE(s.ozellikler.value(u"okur_yazar"_s).toString(), u"Yazar Adı"_s);
        QCOMPARE(kayit.ozellikler.value(u"okur_yazar"_s).toString(), u"Yazar Adı"_s);
    }

    void test_degisiklik_yoksa_islem_yok()
    {
        Kurulum k;
        SahteSayfa s;
        QVERIFY(yaz(s, k));
        const SayfaYazimi y = hesapla(s, k);
        QVERIFY2(y.islemler.isEmpty(), qPrintable(islemTurleri(y.islemler).join(u',')));
        QCOMPARE(y.yeniKayit.yaz(), s.kayit().yaz());
        const int once = s.yamaSayisi + s.eklemeSayisi;
        QVERIFY(yaz(s, k));
        QCOMPARE(s.yamaSayisi + s.eklemeSayisi, once);
    }

    // Genel denetim I-2 (R3-m1 + R2-m3): kapı kapalıyken uygulanıp sayfaya yazılamamış kayıt (defter "kayitbekler": t = sayfanın o
    // anki kaydı, k = bu cihazın uyguladığı hâl) kitap sayfası yazımında da taban olur; sayfanın kaydı yazılırken yerel taban
    // düşmez (sonraki not eşitlemesi bayat tabanla iki eki çoğaltmasın). Sayfanın kaydı arada değiştiyse (t tutmuyor) k geçmez.
    void test_bekleyen_yerel_kayit_sayfa_yaziminda_taban_olur()
    {
        for (const bool tutar : {true, false}) {
            Kurulum k;
            SahteSayfa s;
            QVERIFY(yaz(s, k));
            const EslemeKaydi t = s.kayit();
            EslemeKaydi yerel = t;
            EslemeKaydi::Not& n1 = yerel.notlar[u"n1"_s];
            n1.ozet = u"0123456789abcdef"_s;   // Anytype'tan inen ek yerelde uygulandı (özet ilerledi)
            n1.hlc = Hlc::bicim(5000, 0, u"masa"_s);
            n1.zaman = 5000;
            const QString tMetni = tutar ? t.yaz() : u"baska-kayit"_s;
            s.defter.insert(SayfaYazici::KAYIT_BEKLER_DEFTERI,
                QString::fromUtf8(QJsonDocument(QJsonObject{{u"t"_s, tMetni}, {u"k"_s, yerel.yaz()}}).toJson(QJsonDocument::Compact)));
            k.notEkle(u"n2"_s, 1, u"Gama bir."_s, u"İkinci not"_s, 200);   // kapı açılınca kuyruktaki kitap_sayfasi
            QVERIFY(yaz(s, k));
            const EslemeKaydi sonra = s.kayit();
            QVERIFY(sonra.notlar.contains(u"n2"_s));
            const EslemeKaydi::Not& beklenen = tutar ? n1 : t.notlar[u"n1"_s];
            QCOMPARE(sonra.notlar.value(u"n1"_s).ozet, beklenen.ozet);
            QCOMPARE(sonra.notlar.value(u"n1"_s).hlc, beklenen.hlc);
            QCOMPARE(sonra.notlar.value(u"n1"_s).bloklar, t.notlar.value(u"n1"_s).bloklar);
        }
    }

    void test_bolme_kullanici_bloklarini_korur()
    {
        Kurulum k;
        SahteSayfa s;
        QVERIFY(yaz(s, k));
        const EslemeKaydi ilk = s.kayit();
        const QString notBlogu = ilk.notlar.value(u"n1"_s).bloklar.value(0);
        // Kullanıcı: bölüm toggle'ı ile notu arasına bir blok, notun arkasına bir blok.
        const QString u0 = s.kullaniciEkle(QJsonObject{{u"after"_s, ilk.bolumler[0].toggle}}, u"Kullanıcı önce"_s);
        const QString u1 = s.kullaniciEkle(QJsonObject{{u"after"_s, notBlogu}}, u"Kullanıcı sonra"_s);
        QVERIFY(!u0.isEmpty() && !u1.isEmpty());
        // Aynı bölümün ortasına yeni not: bölüm ikiye ayrılır.
        k.notEkle(u"n2"_s, 0, u"Alfa bir."_s, u"İkinci not"_s, 200);
        const SayfaYazimi y = hesapla(s, k);
        QVERIFY(!dokunur(y.islemler, u0));
        QVERIFY(!dokunur(y.islemler, u1));
        QVERIFY(!dokunur(y.islemler, notBlogu));
        s.yamalar.clear();
        QVERIFY(yaz(s, k));
        QVERIFY(!dokunur(s.yamalar, u0));
        QVERIFY(!dokunur(s.yamalar, u1));
        const KitapSayfasiPlani plan = k.plan();
        QCOMPARE(plan.bolumler.size(), 5);
        const QStringList d = s.duzen();
        const QStringList beklenenBas{
            u"0|heading_3|🔖 Yer imleri"_s,
            u"0|paragraph|· 2. Bölüm, s.5 — “Gama bir. Delta bir…”"_s,
            u"0|toggle|"_s + kacis(plan.bolumler[0].baslik),
            u"1|paragraph|Alfa bir."_s,
            u"1|paragraph|"_s + gri(u"— 1 —"_s),
            u"0|paragraph|İkinci not"_s,
            u"0|toggle|"_s + kacis(plan.bolumler[1].baslik),
            u"1|paragraph|Alfa iki."_s,
            u"1|paragraph|"_s + gri(u"— 2 —"_s),
            u"0|paragraph|Kullanıcı önce"_s,
            u"0|paragraph|Birinci not"_s,
            u"0|paragraph|Kullanıcı sonra"_s,
            u"0|toggle|"_s + kacis(plan.bolumler[2].baslik),
        };
        QCOMPARE(d.mid(0, beklenenBas.size()), beklenenBas);
        // Kimlikler korunur; dokunulmayan bölümün toggle'ı aynı kalır.
        QCOMPARE(s.metni(u0), u"Kullanıcı önce"_s);
        QCOMPARE(s.metni(u1), u"Kullanıcı sonra"_s);
        QCOMPARE(s.metni(notBlogu), u"Birinci not"_s);
        const EslemeKaydi kayit = s.kayit();
        QCOMPARE(kayit.bolumler.size(), 5);
        QCOMPARE(kayit.bolumler[0].notlar, QStringList{u"n2"_s});
        QCOMPARE(kayit.bolumler[1].notlar, QStringList{u"n1"_s});
        QCOMPARE(kayit.bolumler[2].toggle, ilk.bolumler[1].toggle);
        QCOMPARE(kayit.notlar.value(u"n1"_s).bloklar, QStringList{notBlogu});
        // Bölünen bölüm yeniden yazılmaz: ilk parça toggle'ı tutar, ikincisinin blokları taşınır; hiçbir Okur bloğu
        // silinmez.
        QCOMPARE(kayit.bolumler[0].toggle, ilk.bolumler[0].toggle);
        QCOMPARE(kayit.bolumler[0].metin + kayit.bolumler[1].metin, ilk.bolumler[0].metin);
        QCOMPARE(islemSayisi(s.yamalar, u"delete_block"_s), 0);
        for (const auto& b : ilk.bolumler) {
            QVERIFY(s.d.contains(b.toggle));
            for (const QString& m : b.metin) QVERIFY(s.d.contains(m));
        }
        // Kararlı: ikinci yazım işlem göndermez.
        QVERIFY(hesapla(s, k).islemler.isEmpty());
    }

    void test_bolum_uzayinca_eski_bloklar_silinmez()
    {
        // Okuma ilerler: son bölüm (notsuz) bir bölüm daha uzar. Eski toggle ve kitap metni yerinde kalır; yalnız
        // yeni bölümün blokları sona eklenir (ve toggle başlığı güncellenir).
        Kurulum k;
        k.okunan = {0, 3};
        k.yerImleri.clear();
        SahteSayfa s;
        QVERIFY(yaz(s, k));
        const EslemeKaydi ilk = s.kayit();
        QCOMPARE(ilk.bolumler.size(), 4);   // [not öncesi, not sonrası], okunmadı 2.–3., 4.
        const QString okunmadiSatiri = ilk.bolumler[2].toggle;
        k.okunan = {0, 1, 3};
        s.yamalar.clear();
        const int eklemeOnce = s.eklemeSayisi;
        QVERIFY(yaz(s, k));
        const EslemeKaydi son = s.kayit();
        QCOMPARE(son.bolumler.size(), 4);
        QCOMPARE(islemSayisi(s.yamalar, u"delete_block"_s), 0);
        QCOMPARE(son.bolumler[1].toggle, ilk.bolumler[1].toggle);
        QCOMPARE(son.bolumler[1].metin.mid(0, ilk.bolumler[1].metin.size()), ilk.bolumler[1].metin);
        QCOMPARE(son.bolumler[1].metin.size(), ilk.bolumler[1].metin.size() + 3);   // Gama, Delta, — 5 —
        QCOMPARE(son.bolumler[2].toggle, okunmadiSatiri);   // okunmadı satırı da yeniden kullanılır
        QCOMPARE(s.eklemeSayisi - eklemeOnce, 1);            // tek ekleme çağrısı: yeni üç blok
        QCOMPARE(islemSayisi(s.yamalar, u"move_block"_s), 0);
        QCOMPARE(s.duzen(), temizDuzen(k));
        QVERIFY(hesapla(s, k).islemler.isEmpty());
    }

    void test_bolmede_kucuk_parca_tasinir()
    {
        // Uzun bölümün başına not: büyük parça eski toggle'ı tutar, yalnız küçük parçanın blokları taşınır (motorda
        // her taşıma bütün belgeyi yeniden işler).
        Kurulum k;
        QStringList p;
        for (int i = 0; i < 60; ++i) p << u"Cümle %1."_s.arg(i);
        k.bolumler = {sayfalaraBol(bolumYap(0, p, 1), 3)};
        k.okunan = {0};
        k.isaretler.clear();
        k.yerImleri.clear();
        SahteSayfa s;
        QVERIFY(yaz(s, k));
        const EslemeKaydi ilk = s.kayit();
        QCOMPARE(ilk.bolumler.size(), 1);
        k.notEkle(u"n1"_s, 0, u"Cümle 2."_s, u"Baştaki not"_s, 1);
        s.yamalar.clear();
        QVERIFY(yaz(s, k));
        const EslemeKaydi son = s.kayit();
        QCOMPARE(son.bolumler.size(), 2);
        QCOMPARE(son.bolumler[1].toggle, ilk.bolumler[0].toggle);   // büyük parça
        QCOMPARE(son.bolumler[0].metin.size(), 4);   // üç paragraf ve sayfa ayracı
        int cocukTasima = 0;
        for (const QJsonArray& a : s.yamalar)
            for (const QJsonValue& v : a)
                if (v.toObject().value(u"op"_s).toString() == u"move_block"_s && son.bolumler[0].metin.contains(v.toObject().value(u"id"_s).toString()))
                    ++cocukTasima;
        QCOMPARE(cocukTasima, 4);
        QCOMPARE(islemSayisi(s.yamalar, u"delete_block"_s), 0);
        QCOMPARE(s.duzen(), temizDuzen(k));
        QVERIFY(hesapla(s, k).islemler.isEmpty());
    }

    void test_patch_boyu_belgeye_gore()
    {
        QCOMPARE(SayfaYazici::paketBoyu(10), SayfaYazici::ISLEM_SINIRI);
        const int n = SayfaYazici::paketBoyu(9000);
        QVERIFY(n * 9000 <= SayfaYazici::PATCH_RENDER_SINIRI);
        QVERIFY(n >= 50);
        QCOMPARE(SayfaYazici::paketBoyu(5000000), 1);
    }

    void test_kullanici_bolumu_elle_tasir()
    {
        // Kullanıcı ikinci bölümün toggle'ını (çocuklarıyla) sayfanın sonuna taşır: Okur yerine geri koyar, hiçbir
        // şey silmez, eklemez.
        Kurulum k;
        SahteSayfa s;
        QVERIFY(yaz(s, k));
        const QStringList once = s.duzen();
        const EslemeKaydi ilk = s.kayit();
        QString hata;
        QVERIFY(s.islemUygula(QJsonObject{{u"op"_s, u"move_block"_s}, {u"id"_s, ilk.bolumler[1].toggle},
                                  {u"position"_s, u"last"_s}},
            &hata));
        QVERIFY(s.duzen() != once);
        const SayfaYazimi y = hesapla(s, k);
        QVERIFY(!y.islemler.isEmpty());
        for (const QString& t : islemTurleri(y.islemler)) QCOMPARE(t, u"move_block"_s);
        QVERIFY(yaz(s, k));
        QCOMPARE(s.duzen(), once);
        QCOMPARE(s.kayit().bolumler[1].toggle, ilk.bolumler[1].toggle);
        QVERIFY(hesapla(s, k).islemler.isEmpty());
    }

    void test_birlesme_notlari_ve_kullanici_bloklarini_korur()
    {
        Kurulum k;
        k.notEkle(u"n2"_s, 0, u"Alfa bir."_s, u"İkinci not"_s, 200);
        SahteSayfa s;
        QVERIFY(yaz(s, k));
        const EslemeKaydi ilk = s.kayit();
        const QString u0 = s.kullaniciEkle(
            QJsonObject{{u"after"_s, ilk.notlar.value(u"n2"_s).bloklar.value(0)}}, u"İkinci notun ardı"_s);
        // n2 silinir (Okur'da): iki bölüm birleşir; Anytype'taki not bloğu ve kullanıcı bloğu kalır.
        k.isaretler.removeIf([](const Isaret& i) { return i.anahtar == u"n2"_s; });
        const SayfaYazimi y = hesapla(s, k);
        QVERIFY(!dokunur(y.islemler, u0));
        QVERIFY(!dokunur(y.islemler, ilk.notlar.value(u"n2"_s).bloklar.value(0)));
        QVERIFY(yaz(s, k));
        QCOMPARE(s.metni(u0), u"İkinci notun ardı"_s);
        QCOMPARE(s.metni(ilk.notlar.value(u"n2"_s).bloklar.value(0)), u"İkinci not"_s);
        const QStringList d = s.duzen();
        const KitapSayfasiPlani plan = k.plan();
        QCOMPARE(d.mid(2, 9),
            (QStringList{u"0|toggle|"_s + kacis(plan.bolumler[0].baslik), u"1|paragraph|Alfa bir."_s,
                u"1|paragraph|"_s + gri(u"— 1 —"_s), u"1|paragraph|Alfa iki."_s, u"1|paragraph|"_s + gri(u"— 2 —"_s),
                u"0|paragraph|İkinci not"_s, u"0|paragraph|İkinci notun ardı"_s, u"0|paragraph|Birinci not"_s,
                u"0|toggle|"_s + kacis(plan.bolumler[1].baslik)}));
        QVERIFY(hesapla(s, k).islemler.isEmpty());
    }

    // 8c düzeltme turu 1 (M5): P29'dan önce yazılmış sayfa notun cümlesinin sonundan bölünmüştü (paragrafın ortası). Yeni
    // planla yeniden yazılınca paragraf tek bloğa döner, artan blok ve boş kalan toggle kalmaz; kullanıcının bloğu durur.
    void test_cumleden_bolunmus_eski_sayfa_toparlanir()
    {
        Kurulum k;
        k.notEkle(u"n3"_s, 3, u"Zeta bir."_s, u"Zeta notu"_s, 300);
        // Eski plan: n3'ün bölümü "Zeta bir."in sonunda biter, "Zeta iki." notsuz son bölümdür.
        KitapSayfasiPlani eski = k.plan();
        const QString zeta = k.bolumler[3].metin;
        const int kesim = int(zeta.indexOf(u"Zeta iki."_s));
        QVERIFY(kesim > 0);
        qsizetype b = -1;
        for (qsizetype i = 0; i < eski.bolumler.size(); ++i)
            if (eski.bolumler[i].notlar.contains(u"n3"_s)) b = i;
        QVERIFY(b >= 0);
        QCOMPARE(eski.bolumler[b].sonBolum, 3);
        PlanBolumu kalan = eski.bolumler[b];
        kalan.basBolum = 3;
        kalan.basOfset = kesim;
        kalan.notlar.clear();
        kalan.baslik = u"4. Bölüm (devam)"_s;
        eski.bolumler[b].sonOfset = kesim;
        eski.bolumler.insert(b + 1, kalan);
        SahteSayfa s;
        QString hata;
        SayfaYazici::YerelDefter d = defteri(s);
        QVERIFY(SayfaYazici::sayfayiYaz(s, eski, k.icerik(), [] { return true; }, &hata, INT_MAX, nullptr, &d));
        QVERIFY(s.duzen().contains(u"1|paragraph|Zeta iki."_s));   // eski bölmenin artan bloğu
        const QString u0 = s.kullaniciEkle(
            QJsonObject{{u"after"_s, s.kayit().notlar.value(u"n3"_s).bloklar.value(0)}}, u"Zeta notunun ardı"_s);
        // Yeni planla yeniden yazım (plan sürümü değişince her sayfa bir kez).
        QVERIFY(yaz(s, k));
        QStringList beklenen = temizDuzen(k);
        const qsizetype notSatiri = beklenen.indexOf(u"0|paragraph|Zeta notu"_s);
        QVERIFY(notSatiri > 0);
        beklenen.insert(notSatiri + 1, u"0|paragraph|Zeta notunun ardı"_s);
        QCOMPARE(s.duzen(), beklenen);
        QCOMPARE(s.metni(u0), u"Zeta notunun ardı"_s);
        QVERIFY(hesapla(s, k).islemler.isEmpty());
    }

    void test_kitap_metnine_eklenen_blok_tasinir()
    {
        Kurulum k;
        SahteSayfa s;
        QVERIFY(yaz(s, k));
        const EslemeKaydi ilk = s.kayit();
        // Kullanıcı ikinci bölümün kitap metninin içine (ilk çocuğun arkasına) bir blok koyar.
        const QString x = s.kullaniciEkle(QJsonObject{{u"after"_s, ilk.bolumler[1].metin[0]}}, u"Araya yazdım"_s);
        const SayfaYazimi y = hesapla(s, k);
        QVERIFY(!dokunur(y.islemler, x));
        QVERIFY(islemTurleri(y.islemler).contains(u"move_block"_s));
        QVERIFY(yaz(s, k));
        QCOMPARE(s.d.value(x).ebeveyn, QString());   // artık toggle'ın içinde değil
        const QStringList d = s.duzen();
        const int t = int(d.indexOf(u"0|paragraph|"_s + gri(u"· 3. Bölüm okunmadı ·"_s)));
        QVERIFY(t > 2);
        QCOMPARE(d.mid(t - 3, 3),
            (QStringList{u"1|paragraph|"_s + gri(u"— 5 —"_s), u"0|paragraph|"_s + SayfaYazici::EKLENDI_ETIKETI,
                u"0|paragraph|Araya yazdım"_s}));
        // Bölümün Okur blokları yerinde; ikinci yazımda etiket yeniden eklenmez.
        QCOMPARE(s.kayit().bolumler[1].toggle, ilk.bolumler[1].toggle);
        QVERIFY(hesapla(s, k).islemler.isEmpty());
        QVERIFY(yaz(s, k));
        QCOMPARE(s.duzen().count(u"0|paragraph|"_s + SayfaYazici::EKLENDI_ETIKETI), 1);
    }

    void test_kanonik_fark_degisiklik_sayilmaz()
    {
        Kurulum k;
        SahteSayfa s;
        // Motor yazılanı kendi kanonik biçimine çevirir (çeviricinin çıktısından farklı).
        s.kanonik = [](QString t) { return t.replace(u"bir."_s, u"bir\\."_s); };
        QVERIFY(yaz(s, k));
        QVERIFY(s.duzen().contains(u"1|paragraph|Gama bir\\."_s));
        // Anytype'ta kimse değiştirmedi: çevirici çıktısı farklı olsa da işlem yok.
        const SayfaYazimi y = hesapla(s, k);
        QVERIFY2(y.islemler.isEmpty(), qPrintable(islemTurleri(y.islemler).join(u',')));
    }

    void test_elle_degisen_metin_aslina_doner()
    {
        Kurulum k;
        SahteSayfa s;
        QVERIFY(yaz(s, k));
        const EslemeKaydi ilk = s.kayit();
        const QString blok = ilk.bolumler[1].metin[2];   // "Beta bir."
        s.d[blok].alan[u"text"_s] = u"Beta bozuldu."_s;
        const SayfaYazimi y = hesapla(s, k);
        QCOMPARE(y.islemler.size(), 1);
        QCOMPARE(y.islemler[0].value(u"op"_s).toString(), u"update_block"_s);
        QCOMPARE(y.islemler[0].value(u"id"_s).toString(), blok);
        QCOMPARE(y.islemler[0].value(u"set"_s).toObject().value(u"text"_s).toString(), u"Beta bir."_s);
        QVERIFY(yaz(s, k));
        QCOMPARE(s.metni(blok), u"Beta bir."_s);
        QVERIFY(hesapla(s, k).islemler.isEmpty());
        // Okur'da vurgu eklenir: çevirici çıktısı değişir, yalnız o blok yeniden yazılır.
        Isaret v;
        v.anahtar = u"v1"_s;
        v.kitap = KITAP;
        v.bolum = 0;
        v.bas = int(k.bolumler[0].metin.indexOf(u"Beta"_s));
        v.son = v.bas + 4;
        v.renk = u"#FFEB3B"_s;
        v.tur = TUR_VURGU;
        k.isaretler << v;
        const SayfaYazimi y2 = hesapla(s, k);
        QCOMPARE(y2.islemler.size(), 1);
        QCOMPARE(y2.islemler[0].value(u"id"_s).toString(), blok);
        QVERIFY(y2.islemler[0].value(u"set"_s).toObject().value(u"text"_s).toString().contains(u"background"_s));
    }

    void test_elle_degisen_blok_turu_aslina_doner()
    {
        Kurulum k;
        SahteSayfa s;
        QVERIFY(yaz(s, k));
        const QString blok = s.kayit().bolumler[1].metin[1];   // "Beta bir."
        s.d[blok].alan[u"type"_s] = u"heading_1"_s;
        const SayfaYazimi y = hesapla(s, k);
        QCOMPARE(y.islemler.size(), 1);
        QCOMPARE(y.islemler[0].value(u"op"_s).toString(), u"update_block"_s);
        QCOMPARE(y.islemler[0].value(u"set"_s).toObject().value(u"type"_s).toString(), u"paragraph"_s);
        QVERIFY(yaz(s, k));
        QCOMPARE(s.d.value(blok).alan.value(u"type"_s).toString(), u"paragraph"_s);
        QVERIFY(hesapla(s, k).islemler.isEmpty());
        // İşaretli onay kutusuna çevrilmişse `checked` de temizlenir (motor paragrafta reddeder).
        s.d[blok].alan[u"type"_s] = u"checkbox"_s;
        s.d[blok].alan[u"checked"_s] = true;
        QVERIFY(yaz(s, k));
        QCOMPARE(s.d.value(blok).alan.value(u"type"_s).toString(), u"paragraph"_s);
    }

    void test_elle_degisen_ozellik_bir_daha_yazilmaz()
    {
        Kurulum k;
        SahteSayfa s;
        QVERIFY(yaz(s, k));
        QCOMPARE(s.kayit().ozellikler.value(u"okur_yazar"_s).toString(), u"Yazar Adı"_s);
        s.ozellikler[u"okur_yazar"_s] = u"Elle Yazar"_s;
        auto yazarYazar = [](const QList<QJsonObject>& l) {
            for (const QJsonObject& o : l)
                if (o.value(u"op"_s).toString() == u"set_properties"_s
                    && o.value(u"set"_s).toObject().contains(u"okur_yazar"_s))
                    return true;
            return false;
        };
        const SayfaYazimi y = hesapla(s, k);
        QVERIFY(!yazarYazar(y.islemler));
        QVERIFY(!y.yeniKayit.ozellikler.contains(u"okur_yazar"_s));
        QVERIFY(y.yeniKayit.elle.contains(u"okur_yazar"_s));
        QVERIFY(yaz(s, k));
        // Okur'daki değer değişse de o özelliğe bir daha yazılmaz.
        k.yazar = u"Yeni Yazar"_s;
        QVERIFY(!yazarYazar(hesapla(s, k).islemler));
        QVERIFY(yaz(s, k));
        QCOMPARE(s.ozellikler.value(u"okur_yazar"_s).toString(), u"Elle Yazar"_s);
        // Kullanıcı özelliği boşaltsa da yazılmaz.
        s.ozellikler[u"okur_yazar"_s] = QString();
        QVERIFY(!yazarYazar(hesapla(s, k).islemler));
    }

    void test_bozuk_kayit_onarir()
    {
        Kurulum k;
        SahteSayfa s;
        QVERIFY(yaz(s, k));
        const QString u = s.kullaniciEkle(QJsonObject{}, u"Sayfa sonunda kullanıcı"_s);
        QVERIFY(!u.isEmpty());
        const QStringList onceki = s.d.keys();
        s.ozellikler[u"okur_esleme"_s] = u"{bozuk"_s;
        const SayfaYazimi y = hesapla(s, k);
        QVERIFY(s.defter.value(u"bozuk"_s).isEmpty());
        for (const QString& t : islemTurleri(y.islemler))
            QVERIFY2(t != u"delete_block"_s && t != u"update_block"_s, qPrintable(t));
        QVERIFY(yaz(s, k));
        // Üzerine yazılmadan önce yerelde saklandı (bütün kayıt özellikleri).
        QVERIFY2(s.defter.value(u"bozuk"_s).contains(u"\"okur_esleme\":\"{bozuk\""_s), qPrintable(s.defter.value(u"bozuk"_s).left(80)));
        // Hiçbir blok silinmedi ya da değişmedi; eksik bölümler (yeniden) yazıldı.
        for (const QString& id : onceki) QVERIFY2(s.d.contains(id), qPrintable(id));
        QCOMPARE(s.metni(u), u"Sayfa sonunda kullanıcı"_s);
        const EslemeKaydi kayit = s.kayit();
        QVERIFY(!kayit.bozuk);
        QCOMPARE(kayit.bolumler.size(), 4);
        for (const auto& b : kayit.bolumler) QVERIFY(!onceki.contains(b.toggle));
        QVERIFY(hesapla(s, k).islemler.isEmpty());
    }

    void test_eksik_okur_blogu_onarilir()
    {
        Kurulum k;
        SahteSayfa s;
        QVERIFY(yaz(s, k));
        const EslemeKaydi ilk = s.kayit();
        // Kullanıcı ilk bölümün kitap metni bloğunu siler: eksik blok yeniden yazılır, not yerinde kalır.
        const QString silinen = ilk.bolumler[0].metin[0];
        s.liste(s.d[silinen].ebeveyn).removeAll(silinen);
        s.d.remove(silinen);
        const QString notBlogu = ilk.notlar.value(u"n1"_s).bloklar.value(0);
        QVERIFY(yaz(s, k));
        QCOMPARE(s.duzen(), [&] {
            Kurulum k2;
            SahteSayfa s2;
            yaz(s2, k2);
            return s2.duzen();
        }());
        QCOMPARE(s.metni(notBlogu), u"Birinci not"_s);
        // Bölüm baştan yazılmaz: toggle aynı, yalnız eksik blok eklenir.
        QCOMPARE(s.kayit().bolumler[0].toggle, ilk.bolumler[0].toggle);
        QVERIFY(s.d.contains(ilk.bolumler[0].toggle));
        QVERIFY(hesapla(s, k).islemler.isEmpty());
    }

    void test_blok_sinirda_bolunur()
    {
        // Blok ortasındaki sınır (sayfa birimli plan üretmez; eski kayıtta ve `bolumMetni`nde geçerli): bölünen bloğun iki
        // parçası birleşince aslı; sayfanın dipnotu ve sayfa ayracı sonraki parçada (dipnot metni sayfa sonunda).
        Kurulum k;
        k.bolumler = {bolumYap(0, {u"Bir iki. Üç dört. Beş altı."_s}, 9, {u"Dipnot metni."_s})};
        k.okunan = {0};
        k.isaretler.clear();
        k.yerImleri.clear();
        k.notEkle(u"n1"_s, 0, u"Üç dört."_s, u"Not"_s, 1);
        KitapSayfasiPlani plan = k.plan();
        QCOMPARE(plan.bolumler.size(), 1);
        plan.bolumler << plan.bolumler[0];
        plan.bolumler[0].sonOfset = plan.bolumler[1].basOfset = cumleSonu(k.bolumler[0], k.isaretler[0].son);
        const QJsonArray a = SayfaYazici::bolumMetni(plan.bolumler[0], plan, k.icerik());
        const QJsonArray b = SayfaYazici::bolumMetni(plan.bolumler[1], plan, k.icerik());
        QCOMPARE(a.size(), 1);
        QCOMPARE(b.size(), 3);
        QCOMPARE(a[0].toObject().value(u"text"_s).toString() + b[0].toObject().value(u"text"_s).toString(),
            u"Bir iki. Üç dört. Beş altı."_s);
        QCOMPARE(a[0].toObject().value(u"text"_s).toString(), u"Bir iki. Üç dört. "_s);   // sınır boşluğu ilk parçada
        QCOMPARE(a[0].toObject().value(u"indent"_s).toInt(), 1);
        QCOMPARE(b[1].toObject().value(u"text"_s).toString(), gri(u"¹ Dipnot metni."_s));
        QCOMPARE(b[2].toObject().value(u"text"_s).toString(), gri(u"— 9 —"_s));
    }

    // Eklenen kitabın tablosu: bölüm sınırı tablonun ortasına düşerse her hücre tam bir parçada yazılır.
    void test_tablo_sinirda_bolunur()
    {
        Kurulum k;
        Bolum b;
        Sayfa s;
        const auto parca = [&](const QString& m) {
            Parca p;
            p.bas = int(b.metin.size());
            p.metin = m;
            b.metin += m;
            return p;
        };
        const auto hucre = [&](const QString& m) {
            TabloHucresi h;
            h.parcalar << parca(m);
            return h;
        };
        Blok once, tablo;
        once.parcalar << parca(u"Önce."_s);
        tablo.tur = BlokTuru::Tablo;
        tablo.yer = int(b.metin.size());
        tablo.tablo = std::make_shared<const Tablo>(Tablo{2, {TabloSatiri{{hucre(u"A"_s), hucre(u"B"_s)}},
                                                              TabloSatiri{{hucre(u"Bir."_s), hucre(u"İki."_s)}},
                                                              TabloSatiri{{hucre(u"Üç."_s), hucre(u"Dört."_s)}}}});
        s.bloklar << once << tablo;
        b.sayfalar << s;
        k.bolumler = {b};
        const auto metinler = [&](int bas, int son) {
            PlanBolumu p;
            p.basOfset = bas;
            p.sonOfset = son;
            QStringList l;
            for (const QJsonValue& v : SayfaYazici::bolumMetni(p, {}, k.icerik()))
                l << v.toObject().value(u"text"_s).toString();
            return l;
        };
        const int n = int(b.metin.size()), sinir = int(b.metin.indexOf(u"İki."_s));
        QCOMPARE(metinler(0, n), (QStringList{u"Önce."_s, u"A | B"_s, u"Bir. | İki."_s, u"Üç. | Dört."_s}));
        QCOMPARE(metinler(0, sinir), (QStringList{u"Önce."_s, u"A | B"_s, u"Bir."_s}));
        QCOMPARE(metinler(sinir, n), (QStringList{u"İki."_s, u"Üç. | Dört."_s}));
        QCOMPARE(metinler(0, tablo.yer), (QStringList{u"Önce."_s}));
        // Tablodaki notun cümle sonu hücrenin içinde bulunur (birleşme k5 M1: Anytype'taki not yerinin bekçisi).
        QCOMPARE(cumleSonu(k.bolumler[0], int(b.metin.indexOf(u"Bir."_s)) + 1), int(b.metin.indexOf(u"İki."_s)));

        // Plan: tablodaki notun bloğu tablodur. P29 bölmesiyle (birleşme kitap-k5 → anytype) numarasız metinde kesim,
        // NUMARASIZ_SAYFA_BOYU'nu dolduran bloğun sonudur: önceki paragraf tek başına doldurmaz, tabloyla doldurur, kesim
        // tablonun sonu. Tablo boş blok sayılsaydı (metni hücrelerde) kesim olmaz, bölüm tek sayfa kalırdı.
        b = Bolum{};
        Blok uzun;
        uzun.parcalar << parca(QString(NUMARASIZ_SAYFA_BOYU - 10, u'a') + u"."_s);
        tablo.yer = int(b.metin.size());
        tablo.tablo = std::make_shared<const Tablo>(Tablo{2, {TabloSatiri{{hucre(u"Bir."_s), hucre(u"İki."_s)}},
                                                              TabloSatiri{{hucre(u"Üç."_s), hucre(u"Dört."_s)}}}});
        const int tabloSonu = int(b.metin.size());
        Blok sonraki;
        sonraki.parcalar << parca(u"Sonraki paragraf."_s);
        Sayfa ikinci;
        ikinci.bloklar << uzun << tablo << sonraki;
        b.sayfalar = {ikinci};
        k.bolumler = {b};
        k.okunan = {0};
        k.isaretler.clear();
        k.yerImleri.clear();
        k.notEkle(u"n1"_s, 0, u"Bir."_s, u"Not"_s, 1);
        const KitapSayfasiPlani plan = k.plan();
        QCOMPARE(plan.bolumler.size(), 2);
        QCOMPARE(plan.bolumler[0].sonOfset, tabloSonu);
        QCOMPARE(plan.bolumler[0].notlar, QStringList{u"n1"_s});
    }

    void test_islem_sinirlari()
    {
        Kurulum k;
        QStringList p;
        for (int i = 0; i < 1153; ++i) p << u"Cümle %1."_s.arg(i);
        k.bolumler = {bolumYap(0, p, 1)};
        k.okunan = {0};
        k.isaretler.clear();
        k.yerImleri.clear();
        SahteSayfa s;
        const SayfaYazimi y = hesapla(s, k);
        int cocuk = 0;
        for (const QJsonObject& o : y.islemler) {
            if (o.value(u"op"_s).toString() != u"insert_blocks"_s) continue;
            const int n = int(o.value(u"blocks"_s).toArray().size());
            QVERIFY2(n <= SayfaYazici::BLOK_SINIRI, qPrintable(QString::number(n)));
            if (o.contains(u"inside"_s)) cocuk += n;
        }
        QCOMPARE(cocuk, 1154);   // 1153 paragraf + sayfa ayracı
        QVERIFY(yaz(s, k));
        QVERIFY(s.enCokIslem <= SayfaYazici::ISLEM_SINIRI);
        // Bütün kitap metni elle değişti: 1154 update_block, PATCH başına ≤512. Ruling P12: uzun aralık ~400
        // blokluk toggle'lara bölünür.
        const EslemeKaydi yazilan = s.kayit();
        QCOMPARE(yazilan.bolumler.size(), 3);
        for (const auto& b : yazilan.bolumler) {
            QVERIFY(b.metin.size() <= TOGGLE_BLOK_SINIRI);
            for (const QString& id : b.metin) s.d[id].alan[u"text"_s] = u"x"_s;
        }
        const SayfaYazimi y2 = hesapla(s, k);
        QCOMPARE(y2.islemler.size(), 1154);
        const QList<QJsonArray> paket = SayfaYazici::paketle(y2.islemler);
        QCOMPARE(paket.size(), 3);
        int toplam = 0;
        for (const QJsonArray& a : paket) {
            QVERIFY(a.size() <= SayfaYazici::ISLEM_SINIRI);
            toplam += int(a.size());
        }
        QCOMPARE(toplam, 1154);
        // Bütçe güncellemeleri de sayar: bir işte bütçe kadar, gerisi sonraki işe.
        {
            const QJsonObject o = *s.oku(nullptr);
            const QJsonObject oz = o.value(u"properties"_s).toObject();
            const SayfaYazimi y3 = SayfaYazici::hesapla(k.plan(), EslemeKaydi::parcalardan(oz),
                o.value(u"blocks"_s).toArray(), k.icerik(), oz, 500);
            // Güncelleme ağır işlemdir: birimi belge boyuyla büyür (bir işin motor işi IS_RENDER_BUTCESI'yi aşmaz).
            const int agirlik = int(std::ceil(500.0 * o.value(u"blocks"_s).toArray().size() / SayfaYazici::IS_RENDER_BUTCESI));
            QVERIFY(agirlik > 1);
            QCOMPARE(int(islemTurleri(y3.islemler).count(u"update_block"_s)), 500 / agirlik);
            QVERIFY(y3.eksik);
        }
        s.enCokIslem = 0;
        QVERIFY(yaz(s, k));
        QVERIFY(s.enCokIslem <= SayfaYazici::ISLEM_SINIRI);
        QCOMPARE(s.metni(s.kayit().bolumler[0].metin[7]), u"Cümle 7."_s);
        QVERIFY(hesapla(s, k).islemler.isEmpty());
    }

    void test_parcali_yazim_kaldigi_yerden_surer()
    {
        // Büyük kitap: ilk yazım birkaç işe bölünür. Bütçe üst düzey sırayı ve kitap metnini plan sırasıyla kapsar:
        // her işin sonunda sayfa, tek seferde yazılanın bir önekidir (silme yok, kopya yok); sonunda aynı sayfa.
        Kurulum k;
        QStringList p;
        for (int i = 0; i < 700; ++i) p << u"Cümle %1."_s.arg(i);
        k.bolumler = {bolumYap(0, p, 1), bolumYap(1, p.mid(0, 200), 2)};
        k.okunan = {0, 1};
        k.isaretler.clear();
        k.yerImleri.clear();
        k.notEkle(u"n1"_s, 0, u"Cümle 300."_s, u"Ortada not"_s, 1);
        SahteSayfa tek;
        QVERIFY(yaz(tek, k));
        const QStringList hedefDuzen = tek.duzen();
        SahteSayfa s;
        int is = 0;
        for (bool devam = true; devam; ++is) {
            QVERIFY(is < 10);
            const SayfaYazimi y = hesapla(s, k, 300);
            int eklenen = 0;
            for (const QJsonObject& o : y.islemler) {
                QVERIFY2(o.value(u"op"_s).toString() != u"delete_block"_s, "parçalı yazım silmemeli");
                if (o.value(u"op"_s).toString() == u"insert_blocks"_s) eklenen += int(o.value(u"blocks"_s).toArray().size());
            }
            QVERIFY2(eklenen <= 300, qPrintable(QString::number(eklenen)));
            QString hata;
            devam = false;
            QVERIFY2(SayfaYazici::sayfayiYaz(s, k.plan(), k.icerik(), [] { return true; }, &hata, 300, &devam),
                qPrintable(hata));
            const QStringList d = s.duzen();
            QCOMPARE(d, hedefDuzen.mid(0, d.size()));
            QVERIFY(devam || d.size() == hedefDuzen.size());
        }
        QVERIFY2(is >= 3 && is <= 5, qPrintable(QString::number(is)));   // ~910 blok, 300'lük işler
        QCOMPARE(s.duzen(), hedefDuzen);
        QVERIFY(hesapla(s, k).islemler.isEmpty());
    }

    void test_gecersiz_toggle_icindeki_kullanici_blogu_tasinir()
    {
        // Birleşmede kalkan toggle'ın içindeki kullanıcı bloğu silinmez: not alanına taşınır (etiketle).
        Kurulum k;
        k.notEkle(u"n2"_s, 0, u"Alfa bir."_s, u"İkinci not"_s, 200);
        SahteSayfa s;
        QVERIFY(yaz(s, k));
        const EslemeKaydi ilk = s.kayit();
        const QString giden = ilk.bolumler[1].toggle;
        const QString u = s.kullaniciEkle(QJsonObject{{u"inside"_s, giden}, {u"position"_s, u"last"_s}}, u"Toggle içinde"_s);
        QVERIFY(!u.isEmpty());
        k.isaretler.removeIf([](const Isaret& i) { return i.anahtar == u"n2"_s; });
        QVERIFY(yaz(s, k));
        QVERIFY(!s.d.contains(giden));
        QCOMPARE(s.metni(u), u"Toggle içinde"_s);
        QCOMPARE(s.d.value(u).ebeveyn, QString());
        const QStringList d = s.duzen();
        const int i = int(d.indexOf(u"0|paragraph|Toggle içinde"_s));
        QCOMPARE(d.value(i - 1), u"0|paragraph|"_s + SayfaYazici::EKLENDI_ETIKETI);
        QVERIFY(hesapla(s, k).islemler.isEmpty());
    }

    void test_silme_gorunmeyen_kullanici_cocugunu_silmez()
    {
        // Okuma ile PATCH arasında (ya da eşitlemeden) kalkacak toggle'a kullanıcı bloğu girer: silme alt ağacı
        // götürmez (recursive yok, aşağıdan yukarı); motor o silmeyi reddeder, toggle kalır (kayıtta), sayfanın
        // gerisi sürer; sonraki yazım bloğu taşır, toggle'ı siler.
        Kurulum k;
        k.notEkle(u"n2"_s, 0, u"Alfa bir."_s, u"İkinci not"_s, 200);
        SahteSayfa s;
        QVERIFY(yaz(s, k));
        const QString giden = s.kayit().bolumler[1].toggle;
        k.isaretler.removeIf([](const Isaret& i) { return i.anahtar == u"n2"_s; });
        QVERIFY(islemTurleri(hesapla(s, k).islemler).contains(u"delete_block"_s));
        QString gorunmeyen;
        s.yamaOncesi = [&](SahteSayfa& x) {
            if (gorunmeyen.isEmpty())
                gorunmeyen = x.kullaniciEkle(QJsonObject{{u"inside"_s, giden}, {u"position"_s, u"last"_s}}, u"Eşitlemeden gelen"_s);
        };
        QVERIFY(yaz(s, k));
        QVERIFY(!gorunmeyen.isEmpty());
        QCOMPARE(s.metni(gorunmeyen), u"Eşitlemeden gelen"_s);
        QVERIFY(s.d.contains(giden));
        QVERIFY(kayitKimlikleri(s.kayit()).contains(giden));   // Okur'un olarak kaldı
        s.yamaOncesi = {};
        QVERIFY(yaz(s, k));
        QCOMPARE(s.metni(gorunmeyen), u"Eşitlemeden gelen"_s);
        QCOMPARE(s.d.value(gorunmeyen).ebeveyn, QString());
        QVERIFY(!s.d.contains(giden));
        QVERIFY(hesapla(s, k).islemler.isEmpty());
    }

    void test_kesilen_ekleme_kopya_birakmaz_data()
    {
        QTest::addColumn<int>("kesinti");   // 0 düşer, 1 yanıt kayıp, 2 eksik kimlik, 3 kapı kapanır
        QTest::newRow("ekleme düşer") << 0;
        QTest::newRow("yanıt kayıp (motor uyguladı)") << 1;
        QTest::newRow("blok sayısı tutmaz") << 2;
        QTest::newRow("kapı iş ortasında kapanır") << 3;
    }

    void test_kesilen_ekleme_kopya_birakmaz()
    {
        // İlk yazım: üst düzey ekleme (bölüm başları, notlar, yer imleri), sonra her toggle'ın çocukları ayrı
        // eklemede. İkinci ekleme kesilir; sonraki başarılı yazım tek kopya bırakır.
        QFETCH(int, kesinti);
        Kurulum k;
        SahteSayfa s;
        int kapi = 0;
        std::function<bool()> izin;
        if (kesinti == 3) {
            izin = [&kapi] { return ++kapi < 3; };   // 1: hesaptan sonra, 2: ilk ekleme, 3: ikinci ekleme → kapalı
        } else {
            s.ekleHatasi = 2;
            s.ekleKesintisi = kesinti == 0 ? SahteSayfa::Kesinti::Dusur
                : kesinti == 1             ? SahteSayfa::Kesinti::YanitKayip
                                           : SahteSayfa::Kesinti::EksikKimlik;
        }
        QString hata;
        QVERIFY(!yaz(s, k, &hata, izin));
        QVERIFY(!hata.isEmpty());
        QVERIFY(s.eklemeSayisi >= 1);
        QVERIFY(!s.d.isEmpty());   // ilk ekleme sayfada
        s.ekleHatasi = 0;
        QVERIFY(yaz(s, k));
        QCOMPARE(s.duzen(), temizDuzen(k));
        QVERIFY(hesapla(s, k).islemler.isEmpty());
        QVERIFY(s.defter.value(u"yetim"_s).isEmpty());   // iz temizlendi
    }

    void test_niyetle_bulunan_kullanici_satiri_dokunulmaz()
    {
        // I-1: yanıtı belirsiz kalan ekleme (istek gitmedi ama bu kesin değil) niyetini bırakır. Kullanıcı aynı yere,
        // öncülün hemen ardına, imzası aynı satırlar yazar (noktalama farkı: imza yalnız harf/rakam). Sonraki yazım
        // onları birebir tutmadığı için kullanıcınındır: silinmez, güncellenmez; kitap metni ayrıca yazılır.
        Kurulum k;
        SahteSayfa s;
        s.ekleHatasi = 2;   // ilk toggle'ın çocukları
        s.ekleKesintisi = SahteSayfa::Kesinti::Dusur;
        QString hata;
        QVERIFY(!yaz(s, k, &hata));
        QVERIFY(QJsonDocument::fromJson(s.defter.value(u"yetim"_s).toUtf8()).object().contains(u"n"_s));
        const QJsonObject capa = s.eklemeler.value(1);
        QVERIFY(capa.contains(u"inside"_s));
        // Beklenen bloklar: tek seferde yazılmış sayfanın ilk toggle'ı.
        SahteSayfa t;
        QVERIFY(yaz(t, k));
        const QString tt = t.kayit().bolumler[0].toggle;
        QStringList kullanici;
        QString onceki;
        for (const QString& c : t.d[tt].cocuk) {
            const QString m = t.metni(c);
            QString benim = m;
            benim.replace(u'.', u',').replace(u'—', u'-');
            QVERIFY(benim != m);
            const QJsonObject h = onceki.isEmpty() ? QJsonObject{{u"inside"_s, capa.value(u"inside"_s)}, {u"position"_s, u"first"_s}}
                                                   : QJsonObject{{u"after"_s, onceki}};
            onceki = s.kullaniciEkle(h, benim);
            QVERIFY(!onceki.isEmpty());
            s.d[onceki].alan[u"type"_s] = t.d[c].alan.value(u"type"_s);
            kullanici << onceki;
        }
        QVERIFY(!kullanici.isEmpty());
        QHash<QString, QString> metinler;
        for (const QString& id : kullanici) metinler.insert(id, s.metni(id));
        QVERIFY(yaz(s, k));
        for (const QString& id : kullanici) {
            QVERIFY2(s.d.contains(id), qPrintable(id));
            QCOMPARE(s.metni(id), metinler.value(id));
            QVERIFY(!dokunur(s.yamalar, id));
        }
        QVERIFY(!kayitKimlikleri(s.kayit()).intersects(QSet<QString>(kullanici.begin(), kullanici.end())));
        QVERIFY(hesapla(s, k).islemler.isEmpty());
        QVERIFY(s.defter.value(u"yetim"_s).isEmpty());
    }

    void test_iki_belirsiz_kesintide_kullanici_satiri_dokunulmaz()
    {
        // Tur 3 Important: niyetle bulunan (şüpheli) blok ize girer; aynı ekleme yine belirsiz düşerse ikinci bulunuşta
        // "kimliği kesin" sayılmamalı. Kullanıcının harfleri aynı, noktalaması farklı satırı güncellenmez, silinmez.
        Kurulum k;
        k.isaretler.clear();
        k.yerImleri.clear();
        k.bolumler = {bolumYap(0, {u"Alfa bir."_s, u"Alfa iki."_s}, 1), bolumYap(1, {u"Beta bir."_s}, 2)};
        for (Bolum& b : k.bolumler) b.sayfalar[0].no.reset();
        k.okunan = {0};
        SahteSayfa s;
        QVERIFY(yaz(s, k));
        const QString oncul = s.kayit().bolumler[0].metin.last();
        k.okunan = {0, 1};
        QString hata;
        s.ekleHatasi = s.eklemeSayisi + 1;
        QVERIFY(!yaz(s, k, &hata));
        const QString u = s.kullaniciEkle(QJsonObject{{u"after"_s, oncul}}, u"Beta <b>bir</b>!?"_s);
        s.ekleHatasi = s.eklemeSayisi + 2;   // 1: kullanıcı bloğunun etiketi, 2: aynı kitap metni eklemesi
        QVERIFY(!yaz(s, k, &hata));
        const QJsonObject iz = QJsonDocument::fromJson(s.defter.value(u"yetim"_s).toUtf8()).object();
        QVERIFY(iz.contains(u"n"_s));   // aynı eklemenin niyeti yine duruyor; satır izde şüpheli
        QVERIFY(QJsonDocument(iz).toJson().contains(u.toUtf8()));
        s.ekleHatasi = 0;
        QVERIFY(yaz(s, k));
        QVERIFY(s.d.contains(u));
        QCOMPARE(s.metni(u), u"Beta <b>bir</b>!?"_s);
        QVERIFY(!dokunur(s.yamalar, u));
        QVERIFY(!kayitKimlikleri(s.kayit()).contains(u));
        QCOMPARE(s.duzen().count(u"1|paragraph|Beta bir."_s), 1);
        QVERIFY(hesapla(s, k).islemler.isEmpty());
    }

    void test_reddedilen_eklemenin_niyeti_silinir()
    {
        // Motor 4xx ile reddetti (PATCH atomik, uygulanmadı) ya da istemci meşguldü: niyet hemen silinir.
        Kurulum k;
        SahteSayfa s;
        s.ekleHatasi = 2;
        s.ekleKesintisi = SahteSayfa::Kesinti::Reddet;
        QString hata;
        QVERIFY(!yaz(s, k, &hata));
        QVERIFY(AnytypeIstemcisi::uygulanmadigiKesin(hata));
        QVERIFY(!QJsonDocument::fromJson(s.defter.value(u"yetim"_s).toUtf8()).object().contains(u"n"_s));
        QVERIFY(AnytypeIstemcisi::uygulanmadigiKesin(u"Anytype istemcisi meşgul: yeniden girişe izin yok (çağrı sürerken ikinci çağrı)"_s));
        QVERIFY(!AnytypeIstemcisi::uygulanmadigiKesin(u"JSON API PATCH /v1/x: zaman aşımı (30000 ms)"_s));
        QVERIFY(!AnytypeIstemcisi::uygulanmadigiKesin(u"JSON API PATCH /v1/x: HTTP 500 internal: x"_s));
        s.ekleHatasi = 0;
        QVERIFY(yaz(s, k));
        QCOMPARE(s.duzen(), temizDuzen(k));
    }

    void test_tasinan_yetim_kullanicinin()
    {
        // m1: kimliği kesin bilinen yetim blok, kullanıcı onu başka bir ebeveyne taşımışsa ya da metnini
        // değiştirmişse Okur'un sayılmaz (silinmez).
        Kurulum k;
        SahteSayfa s;
        s.ekleHatasi = 2;
        QString hata;
        QVERIFY(!yaz(s, k, &hata));
        // İlk ekleme (üst düzey: yer imleri, toggle'lar, notlar) kesin; yer imi listesini kullanıcı kendi bloğunun
        // altına alır, notun metnini değiştirir.
        const QJsonArray yetim = QJsonDocument::fromJson(s.defter.value(u"yetim"_s).toUtf8()).object().value(u"b"_s).toArray();
        QVERIFY(yetim.size() > 2);
        QString liste, notBlogu;
        for (int i = 0; i < s.kok.size(); ++i) {
            if (s.metni(s.kok[i]) == SayfaYazici::YER_IMLERI_BASLIGI) liste = s.kok.value(i + 1);
            if (s.metni(s.kok[i]) == u"Birinci not"_s) notBlogu = s.kok[i];
        }
        QVERIFY2(!liste.isEmpty() && !notBlogu.isEmpty(), qPrintable(s.duzen().join(u'\n')));
        const QString u = s.kullaniciEkle(QJsonObject{}, u"Benim kabım"_s);
        QVERIFY(s.islemUygula(QJsonObject{{u"op"_s, u"move_block"_s}, {u"id"_s, liste}, {u"inside"_s, u}}, &hata));
        s.d[notBlogu].alan[u"text"_s] = u"Notu ben değiştirdim"_s;
        const QString listeMetni = s.metni(liste);
        s.ekleHatasi = 0;
        QVERIFY(yaz(s, k));
        QCOMPARE(s.metni(liste), listeMetni);
        QCOMPARE(s.d.value(liste).ebeveyn, u);
        QCOMPARE(s.metni(notBlogu), u"Notu ben değiştirdim"_s);
        QVERIFY(!kayitKimlikleri(s.kayit()).contains(liste));
        QVERIFY(hesapla(s, k).islemler.isEmpty());
    }

    void test_araya_okunan_bolum_sirada_data()
    {
        QTest::addColumn<QList<int>>("boylar");
        QTest::addColumn<QList<int>>("once");
        QTest::newRow("1 ve 3 okunmuş, sonra 2") << QList<int>{5, 3, 8} << QList<int>{0, 2};
        QTest::newRow("3 daha kısa") << QList<int>{8, 3, 5} << QList<int>{0, 2};
        QTest::newRow("araya 256'dan uzun bölüm, sonra bir yenisi") << QList<int>{20, 300, 10, 5} << QList<int>{0, 2};
    }

    void test_araya_okunan_bolum_sirada()
    {
        // Tur 3 Critical: eklemeler taşımalardan önce yapılır; sonraki ekleme ve taşıma, bu işte eklenmiş blokları da
        // yerinde saymalı. Yoksa arası okunan iki bölümün metni "2, 1, 3" sırasında kalır.
        QFETCH(QList<int>, boylar);
        QFETCH(QList<int>, once);
        Kurulum k;
        k.isaretler.clear();
        k.yerImleri.clear();
        k.bolumler.clear();
        for (int b = 0; b < boylar.size(); ++b)
            k.bolumler << bolumYap(b, ikiCumleli(QString(QChar(u'A' + b)), boylar[b]), b + 1);
        k.okunan = QSet<int>(once.begin(), once.end());
        SahteSayfa s;
        QVERIFY(yaz(s, k));
        for (int b = 0; b < boylar.size(); ++b) k.okunan.insert(b);
        QVERIFY(yaz(s, k));
        QCOMPARE(s.duzen(), temizDuzen(k));
        QVERIFY(hesapla(s, k).islemler.isEmpty());
    }

    void test_ust_duzeyde_tasinan_oge_yeninin_onunde_kalir()
    {
        // Aynı kural üst düzeyde: kullanıcı ilk bölümün toggle'ını sona taşımış, sonra o bölüme not eklenmiş. Toggle
        // (taşınır) notun (yeni) önüne dönmeli.
        Kurulum k;
        k.isaretler.clear();
        k.yerImleri.clear();
        k.okunan = {0, 2};
        SahteSayfa s;
        QVERIFY(yaz(s, k));
        const QString ilk = s.kayit().bolumler[0].toggle;
        s.kok.removeAll(ilk);
        s.kok.append(ilk);
        k.notEkle(u"n1"_s, 0, u"Beta bir."_s, u"Bölüm sonu notu"_s, 100);
        QVERIFY(yaz(s, k));
        QCOMPARE(s.duzen(), temizDuzen(k));
        QVERIFY(hesapla(s, k).islemler.isEmpty());
    }

    void test_esit_kaynakta_en_kucuk_toggle_secilir()
    {
        // Görev 5 denetimi M1: bölümün dışarıdaki blokları iki önceki toggle'a eşit sayıda dağılmışsa ters taşımanın
        // kaynağı en küçük indisli toggle'dır (eskiden QHash sırası: uygulamada süreçten sürece değişirdi, ortak fikstür
        // sabitleyemezdi). C'nin bir bloğu B'de; D'nin biri B'de, biri C'de: D'nin kaynağı B, C'ninkiyle aynı, ikisi bir
        // grup ve sondan başa taşınır. Bütçe tek taşımaya yetince önce D'nin son taşınan bloğu (d1) gider; kaynak C
        // seçilseydi C ayrı grup olur, önce c0 giderdi. (QtTest karmayı sabit tohumla kurar: 0 indisi her zaman ilk kovada
        // olduğundan eşitlik A'yı değil B (6) ile C'yi (14) anar; bu tohumda eski kod 14'ü önce gezer.)
        Kurulum k;
        k.isaretler.clear();
        k.yerImleri.clear();
        k.bolumler.clear();
        for (int b = 0; b < 4; ++b) k.bolumler << bolumYap(b, ikiCumleli(QString(QChar(u'A' + b)), 3), b + 1);
        k.okunan = {0, 1, 2, 3};
        // Bölüm sonundaki notlar planı dört bölüme ayırır.
        k.notEkle(u"n1"_s, 0, u"A2 iki."_s, u"A'nın notu"_s, 100);
        k.notEkle(u"n2"_s, 1, u"B2 iki."_s, u"B'nin notu"_s, 200);
        k.notEkle(u"n3"_s, 2, u"C2 iki."_s, u"C'nin notu"_s, 300);
        SahteSayfa s;
        QVERIFY(yaz(s, k));
        const EslemeKaydi ilk = s.kayit();
        QCOMPARE(ilk.bolumler.size(), 4);
        const auto tasi = [&](const QString& id, const QString& icine) {
            QString hata;
            QVERIFY2(s.islemUygula(QJsonObject{{u"op"_s, u"move_block"_s}, {u"id"_s, id}, {u"inside"_s, icine}}, &hata),
                qPrintable(hata));
        };
        const QString b = ilk.bolumler[1].toggle, c = ilk.bolumler[2].toggle, d = ilk.bolumler[3].toggle;
        const QString c0 = ilk.bolumler[2].metin.value(0), d0 = ilk.bolumler[3].metin.value(0),
                      d1 = ilk.bolumler[3].metin.value(1);
        tasi(c0, b);
        tasi(d0, b);
        tasi(d1, c);
        QCOMPARE(s.bloklarListesi()[6].toObject().value(u"id"_s).toString(), b);
        QCOMPARE(s.bloklarListesi()[14].toObject().value(u"id"_s).toString(), c);
        QStringList tasinan;
        for (const QJsonObject& o : hesapla(s, k, 1).islemler)
            if (o.value(u"op"_s).toString() == u"move_block"_s) tasinan << o.value(u"id"_s).toString();
        QCOMPARE(tasinan, QStringList{d1});
        bool devam = false;
        QVERIFY(yaz(s, k, nullptr, {}, 1, &devam));
        QVERIFY(devam);
        QCOMPARE(s.d.value(d1).ebeveyn, d);
        QCOMPARE(s.d.value(c0).ebeveyn, b);
        QVERIFY(yaz(s, k));
        QCOMPARE(s.duzen(), temizDuzen(k));
        QVERIFY(hesapla(s, k).islemler.isEmpty());
    }

    void test_rastgele_okuma_sirasinda_bolumler_sirada()
    {
        // Sabit tohumlu rastgele kullanım: bölümler herhangi bir sırayla okunur (ara sıra okunmadı olur), notlar
        // eklenir/silinir, kullanıcı araya blok koyar ya da toggle taşır; bütçe de rastgele. Her adımın sonunda Okur'un
        // blokları tek seferde yazılan sayfadakiyle aynı sırada, işler arasında da kalıcı kitap metni geri gitmiyor
        // (bütçe dolunca silinmeyi bekleyen eski bloklar hariç), kullanıcının blokları duruyor.
        int adimSayisi = 0, isSayisi = 0;
        for (quint32 tohum = 1; tohum <= 60; ++tohum) {
            QRandomGenerator g(tohum);
            Kurulum k;
            k.isaretler.clear();
            k.yerImleri.clear();
            k.bolumler.clear();
            k.okunan.clear();
            QHash<QString, int> yer;   // cümle → kitaptaki sırası
            for (int b = 0; b < 6; ++b) {
                const int n = 1 + g.bounded(g.bounded(4) == 0 ? 320 : 12);
                k.bolumler << bolumYap(b, ikiCumleli(QString(QChar(u'A' + b)), n), b + 1);
                for (int i = 0; i < n; ++i)
                    for (const QString& c : {u"bir"_s, u"iki"_s})
                        yer.insert(u"%1%2 %3."_s.arg(QChar(u'A' + b)).arg(i).arg(c), int(yer.size()));
            }
            SahteSayfa s;
            QHash<QString, QString> kullanici;
            QSet<QString> silinenNotlar;
            int notNo = 0;
            for (int adim = 0; adim < 6; ++adim, ++adimSayisi) {
                const QString nerede = u"tohum %1 adım %2"_s.arg(tohum).arg(adim);
                for (int i = 0, n = 1 + g.bounded(3); i < n; ++i) k.okunan.insert(g.bounded(6));
                if (g.bounded(6) == 0 && k.okunan.size() > 1) k.okunan.remove(g.bounded(6));
                if (g.bounded(2) == 0) {
                    const int b = g.bounded(6);
                    const int n = int(k.bolumler[b].sayfalar[0].bloklar.size());
                    const QString secili = u"%1%2 %3."_s.arg(QChar(u'A' + b)).arg(g.bounded(n)).arg(g.bounded(2) ? u"bir"_s : u"iki"_s);
                    if (k.okunan.contains(b)
                        && std::none_of(k.isaretler.begin(), k.isaretler.end(), [&](const Isaret& i) { return i.secili == secili; })) {
                        ++notNo;
                        k.notEkle(u"n%1"_s.arg(notNo), b, secili, u"not %1"_s.arg(notNo), 100 + notNo);
                    }
                }
                if (g.bounded(6) == 0 && !k.isaretler.isEmpty())
                    silinenNotlar << k.isaretler.takeAt(g.bounded(int(k.isaretler.size()))).notMetni;
                if (!s.kok.isEmpty() && g.bounded(3) == 0) {
                    const QString id = s.kullaniciEkle(QJsonObject{{u"after"_s, s.kok[g.bounded(int(s.kok.size()))]}},
                        u"kullanıcı %1"_s.arg(kullanici.size()));
                    kullanici.insert(id, s.metni(id));
                }
                if (!s.kok.isEmpty() && g.bounded(5) == 0) {
                    const auto kb = s.kayit().bolumler;
                    if (!kb.isEmpty()) {
                        const QString t = kb[g.bounded(int(kb.size()))].toggle;
                        s.kok.removeAll(t);
                        s.kok.insert(g.bounded(int(s.kok.size()) + 1), t);
                        // Elle bozulan sıra ara durumda da bozuk kalabilir: yalnız son duruma bakılır.
                    }
                }
                // Cümleler kitap sırasında mı; `kalan` verilirse yalnız o bloklar. Geride kalan ilk cümle döner.
                auto geride = [&](const QList<std::pair<QString, QString>>& l, const SahteSayfa* kalan) {
                    int on = -1;
                    for (const auto& [id, c] : l) {
                        if (kalan && !kalan->d.contains(id)) continue;
                        if (yer.value(c, -1) < on) return c;
                        on = yer.value(c);
                    }
                    return QString();
                };
                const bool araBakilir = geride(cumleler(s), nullptr).isEmpty();   // kullanıcı toggle sırasını bozmadıysa
                const int butce = g.bounded(2) ? SayfaYazici::VARSAYILAN_BLOK_BUTCESI : 60 + g.bounded(300);
                QList<QList<std::pair<QString, QString>>> araDurumlar;
                int is = 0;
                for (bool devam = true; devam; ++is, ++isSayisi) {
                    QVERIFY2(is < 200, qPrintable(nerede + u": işler bitmiyor"_s));
                    devam = false;
                    QVERIFY2(yaz(s, k, nullptr, {}, butce, &devam), qPrintable(nerede));
                    araDurumlar << cumleler(s);
                }
                for (int a = 0; araBakilir && a < araDurumlar.size(); ++a) {
                    const QString c = geride(araDurumlar[a], &s);
                    QVERIFY2(c.isEmpty(), qPrintable(u"%1 iş %2 bütçe %3: %4 geride"_s.arg(nerede).arg(a).arg(butce).arg(c)));
                }
                // Okur'un blokları (kullanıcının ve silinmiş notların blokları, etiketler hariç).
                auto okurun = [&](const QStringList& d) {
                    QStringList l;
                    for (const QString& x : d) {
                        const QString m = x.section(u'|', 2);
                        if (!m.startsWith(u"kullanıcı "_s) && !silinenNotlar.contains(m) && m != SayfaYazici::EKLENDI_ETIKETI) l << x;
                    }
                    return l;
                };
                const QStringList var = okurun(s.duzen()), beklenen = okurun(temizDuzen(k));
                if (var != beklenen) qInfo().noquote() << nerede << "bütçe" << butce;
                QCOMPARE(var, beklenen);
                for (auto it = kullanici.cbegin(); it != kullanici.cend(); ++it) QCOMPARE(s.metni(it.key()), it.value());
                QVERIFY2(hesapla(s, k).islemler.isEmpty(), qPrintable(nerede));
            }
        }
        qInfo() << adimSayisi << "adım," << isSayisi << "iş";
    }

    void test_cok_uzun_not_sonlu_iste_biter_data()
    {
        QTest::addColumn<int>("satir");
        QTest::newRow("1100 satır (tek PATCH'e sığmaz)") << 1100;
        QTest::newRow("1500 satır (iş bütçesini aşar)") << 1500;
        QTest::newRow("4000 satır") << 4000;
    }

    void test_cok_uzun_not_sonlu_iste_biter()
    {
        // Tur 3 Minor 2: 1024'ten çok bloklu not hiçbir ekleme çağrısına sığmıyor (sonsuz döngü), bütçeden pahalı not
        // da hiç yazılmıyor ve ardındaki her şeyi durduruyordu.
        QFETCH(int, satir);
        Kurulum k;
        QStringList l;
        for (int i = 0; i < satir; ++i) l << u"satır %1"_s.arg(i);
        k.notEkle(u"n2"_s, 3, u"Zeta bir."_s, l.join(u'\n'), 200);
        SahteSayfa s;
        int is = 0;
        for (bool devam = true; devam; ++is) {
            QVERIFY2(is < 10, "işler bitmiyor");
            devam = false;
            QString hata;
            // İzin sayacı sonsuz döngüyü keser (kilitlenme yerine düşsün).
            int sorgu = 0;
            QVERIFY2(yaz(s, k, &hata, [&] { return ++sorgu < 500; }, SayfaYazici::VARSAYILAN_BLOK_BUTCESI, &devam), qPrintable(hata));
        }
        const QStringList d = s.duzen();
        const int ilk = int(d.indexOf(u"0|paragraph|satır 0"_s));
        QVERIFY(ilk > 0);
        for (int i = 0; i < satir; ++i) QCOMPARE(d.value(ilk + i), u"0|paragraph|satır %1"_s.arg(i));
        QCOMPARE(d.filter(u"|satır "_s).size(), satir);
        QCOMPARE(s.kayit().notlar.value(u"n2"_s).bloklar.size(), satir);
        QVERIFY(hesapla(s, k).islemler.isEmpty());
    }

    void test_altmis_not_butceyle_islere_bolunur()
    {
        // I-3: üst düzey taşıma/güncelleme/silme ve eklemeler de iş bütçesine girer. Yazılmış büyük bir bölüme bir
        // anda 60 not: birden çok iş; her işin bedeli bütçe içinde; her ara durumda kitap metni tam ve sırasında.
        Kurulum k;
        QStringList p;
        for (int i = 0; i < 1200; ++i) p << u"Cümle %1."_s.arg(i);
        k.bolumler = {sayfalaraBol(bolumYap(0, p, 1), 10)};
        k.okunan = {0};
        k.isaretler.clear();
        k.yerImleri.clear();
        SahteSayfa s;
        QVERIFY(yaz(s, k));
        auto kitapMetni = [](SahteSayfa& x) {
            QStringList l;
            for (const QString& d : x.duzen())
                if (d.startsWith(u"1|"_s)) l << d;
            return l;
        };
        const QStringList metin = kitapMetni(s);
        QCOMPARE(metin.size(), 1320);
        for (int i = 0; i < 60; ++i) k.notEkle(u"n%1"_s.arg(i, 2, 10, QChar(u'0')), 0, u"Cümle %1."_s.arg(20 * i + 7), u"Not %1"_s.arg(i), 10 + i);
        const QStringList hedef = temizDuzen(k);
        const int butce = SayfaYazici::VARSAYILAN_BLOK_BUTCESI;
        int is = 0;
        for (bool devam = true; devam; ++is) {
            QVERIFY(is < 40);
            const int belge = int(s.bloklarListesi().size());
            const int agirlik = int(std::ceil(double(butce) * belge / SayfaYazici::IS_RENDER_BUTCESI));
            const SayfaYazimi y = hesapla(s, k, butce);
            int bedel = 0, agir = 0;
            for (const QJsonObject& o : y.islemler) {
                const QString op = o.value(u"op"_s).toString();
                if (op == u"set_properties"_s) continue;
                ++agir;
                if (op == u"insert_blocks"_s) bedel += int(o.value(u"blocks"_s).toArray().size());
            }
            bedel += agir * agirlik;
            QVERIFY2(bedel <= butce, qPrintable(u"iş %1: bedel %2 > %3 (ağır %4 × %5)"_s.arg(is).arg(bedel).arg(butce).arg(agir).arg(agirlik)));
            // Bir işin motor işi: ağır işlem × belge ≤ IS_RENDER_BUTCESI (+ bir birimlik yuvarlama).
            QVERIFY(double(agir) * belge <= SayfaYazici::IS_RENDER_BUTCESI + belge);
            QString hata;
            devam = false;
            QVERIFY2(SayfaYazici::sayfayiYaz(s, k.plan(), k.icerik(), [] { return true; }, &hata, butce, &devam,
                         nullptr),
                qPrintable(hata));
            QCOMPARE(kitapMetni(s), metin);   // ara durumda kitap metni eksiksiz ve sırasında
        }
        qInfo() << "60 not:" << is << "iş";
        QVERIFY(is > 1);
        QCOMPARE(s.duzen(), hedef);
        QVERIFY(hesapla(s, k).islemler.isEmpty());
    }

    void test_kayit_yalniz_degisen_parcasiyla_yazilir()
    {
        // I-4: kayıt iş başına en çok bir kez ve yalnız değişen parçalarıyla yazılır.
        Kurulum k;
        k.bolumler.clear();
        for (int i = 0; i < 30; ++i) k.bolumler << bolumYap(i, {u"Bölüm %1 metni. İkinci cümle."_s.arg(i)}, i + 1);
        k.okunan.clear();
        for (int i = 0; i < 30; i += 2) k.okunan.insert(i);
        k.isaretler.clear();
        k.yerImleri.clear();
        SahteSayfa s;
        QVERIFY(yaz(s, k));
        auto kayitYazimlari = [&](int bas) {
            QList<QStringList> l;
            for (int i = bas; i < s.yamalar.size(); ++i)
                for (const QJsonValue& v : s.yamalar[i]) {
                    QStringList anahtarlar;
                    for (const QString& a : v.toObject().value(u"set"_s).toObject().keys())
                        if (a.startsWith(u"okur_esleme"_s)) anahtarlar << a;
                    if (!anahtarlar.isEmpty()) l << anahtarlar;
                }
            return l;
        };
        QCOMPARE(kayitYazimlari(0).size(), 1);
        int dolu = 0;
        for (int i = 0; i < EslemeKaydi::PARCA_SAYISI; ++i)
            dolu += !s.ozellikler.value(EslemeKaydi::parcaAnahtari(i)).toString().isEmpty();
        QVERIFY2(dolu >= 8, qPrintable(QString::number(dolu)));
        // Değişiklik yok: hiçbir şey yazılmaz.
        int once = int(s.yamalar.size());
        QVERIFY(yaz(s, k));
        QCOMPARE(int(s.yamalar.size()), once);
        // Bir bölüme not: o bölüm bölünür; yalnız onun (ve notun) parçaları yazılır.
        k.notEkle(u"n1"_s, 14, u"Bölüm 14 metni."_s, u"Not"_s, 5);
        once = int(s.yamalar.size());
        QVERIFY(yaz(s, k));
        const QList<QStringList> yazilan = kayitYazimlari(once);
        QCOMPARE(yazilan.size(), 1);
        qInfo() << "not eklenince yazılan kayıt parçaları:" << yazilan[0] << "/" << dolu;
        QVERIFY2(yazilan[0].size() <= 3, qPrintable(yazilan[0].join(u',')));
        QVERIFY(!s.kayit().bozuk);
        QVERIFY(hesapla(s, k).islemler.isEmpty());
    }

    void test_parcali_kayit_gidis_donus()
    {
        EslemeKaydi k;
        k.yerImleri.baslik = u"a"_s;
        k.yerImleri.liste = u"b"_s;
        for (int i = 0; i < 40; ++i) {
            EslemeKaydi::Bolum b;
            b.k = i % 3 == 0 ? u"u%1-%2"_s.arg(i).arg(i) : u"%1.%2-%3.0"_s.arg(i).arg(i * 7).arg(i + 1);
            b.toggle = u"t%1"_s.arg(i);
            b.metin = {u"m%1"_s.arg(i)};
            b.uretimOzet.insert(b.toggle, u"aaaaaaaaaaaa"_s);
            k.bolumler << b;
            k.notlar.insert(u"n%1"_s.arg(i), EslemeKaydi::Not{{u"x%1"_s.arg(i)}, u"ff"_s, i, u"h"_s});
        }
        EslemeKaydi::Bolum e;
        e.k = u"~"_s;
        e.metin = {u"eski"_s};
        k.eski << e;
        k.elle << u"okur_yazar"_s;
        const QMap<QString, QString> p = k.parcalar();
        QCOMPARE(p.size(), EslemeKaydi::PARCA_SAYISI);
        QJsonObject oz;
        for (auto it = p.cbegin(); it != p.cend(); ++it) oz.insert(it.key(), it.value());
        const EslemeKaydi c = EslemeKaydi::parcalardan(oz);
        QVERIFY(!c.bozuk);
        QVERIFY(c == k);   // bölümler başlangıç sırasıyla (plan sırası)
        QCOMPARE(c.parcalar(), p);
        // Boş sayfa: boş kayıt. Başsız parça, bozuk parça, eksik alan (m3): bozuk.
        QVERIFY(!EslemeKaydi::parcalardan(QJsonObject{}).bozuk);
        QJsonObject x = oz;
        x.remove(EslemeKaydi::parcaAnahtari(0));
        QVERIFY(EslemeKaydi::parcalardan(x).bozuk);
        for (int i = 1; i < EslemeKaydi::PARCA_SAYISI; ++i)
            if (!oz.value(EslemeKaydi::parcaAnahtari(i)).toString().isEmpty()) {
                x = oz;
                x[EslemeKaydi::parcaAnahtari(i)] = u"{\"b\":[]}"_s;   // "n" yok
                QVERIFY(EslemeKaydi::parcalardan(x).bozuk);
                break;
            }
        QVERIFY(EslemeKaydi::coz(u"{\"s\":1,\"b\":[],\"n\":{},\"p\":{}}"_s).bozuk);   // "y" yok
        // Daha yeni sürüm.
        x = oz;
        x[EslemeKaydi::parcaAnahtari(0)] = u"{\"s\":4}"_s;
        QVERIFY(EslemeKaydi::parcalardan(x).yeniSurum);
    }

    void test_islemlerden_sonra_kesinti_data()
    {
        QTest::addColumn<int>("dusen");   // eklemelerden sonraki kaçıncı PATCH düşer
        QTest::newRow("taşıma PATCH'i") << 1;
        QTest::newRow("kayıt") << 2;
    }

    void test_islemlerden_sonra_kesinti()
    {
        // Bölme: eklemeler yapıldı, sonra taşımaların PATCH'i ya da kaydın yazımı düştü. Sonraki yazım tek kopyayla
        // tamamlar (yetim izi eklenenleri bilir).
        QFETCH(int, dusen);
        Kurulum k;
        SahteSayfa s, t;
        QVERIFY(yaz(s, k));
        QVERIFY(yaz(t, k));
        k.notEkle(u"n2"_s, 0, u"Alfa bir."_s, u"İkinci not"_s, 200);
        s.yamaHatasi = s.yamaSayisi + dusen;
        QString hata;
        QVERIFY(!yaz(s, k, &hata));
        QVERIFY(hata.contains(u"yama düştü"_s));
        QVERIFY(yaz(s, k));
        QVERIFY(yaz(t, k));
        QCOMPARE(s.duzen(), t.duzen());
        QVERIFY(hesapla(s, k).islemler.isEmpty());
    }

    void test_kesintide_etiket_ikilenmez_data()
    {
        QTest::addColumn<int>("dusen");
        QTest::newRow("taşıma PATCH'i düşer (etiket sahipsiz)") << 1;
        QTest::newRow("kayıt düşer (etiket kullanıcı bloğunun önünde)") << 2;
    }

    void test_kesintide_etiket_ikilenmez()
    {
        // Etiket eklendikten sonra kesinti: ne ikilenir ne kaybolur (m7).
        QFETCH(int, dusen);
        Kurulum k;
        SahteSayfa s;
        QVERIFY(yaz(s, k));
        const EslemeKaydi ilk = s.kayit();
        const QString x = s.kullaniciEkle(QJsonObject{{u"after"_s, ilk.bolumler[1].metin[0]}}, u"Araya yazdım"_s);
        k.yazar = u"Başka Yazar"_s;   // kayıt değişsin (değişmeyen kayıt yazılmaz): 1 işlemler, 2 kayıt
        s.yamaHatasi = s.yamaSayisi + dusen;
        QString hata;
        QVERIFY(!yaz(s, k, &hata));
        QVERIFY(yaz(s, k));
        const QStringList d = s.duzen();
        QCOMPARE(d.count(u"0|paragraph|"_s + SayfaYazici::EKLENDI_ETIKETI), 1);
        QCOMPARE(d.value(d.indexOf(u"0|paragraph|Araya yazdım"_s) - 1), u"0|paragraph|"_s + SayfaYazici::EKLENDI_ETIKETI);
        QCOMPARE(s.metni(x), u"Araya yazdım"_s);
        QVERIFY(hesapla(s, k).islemler.isEmpty());
    }

    void test_yeni_surum_kaydina_yazilmaz()
    {
        Kurulum k;
        SahteSayfa s;
        QVERIFY(yaz(s, k));
        const QString yeni = u"{\"s\":4,\"baska\":\"biçim\"}"_s;
        s.ozellikler[u"okur_esleme"_s] = yeni;
        const int once = s.yamaSayisi + s.eklemeSayisi;
        const QStringList duzen = s.duzen();
        QString hata;
        QVERIFY(!yaz(s, k, &hata));
        QVERIFY2(hata.contains(u"güncelle"_s), qPrintable(hata));
        QCOMPARE(s.yamaSayisi + s.eklemeSayisi, once);
        QCOMPARE(s.duzen(), duzen);
        QCOMPARE(s.ozellikler.value(u"okur_esleme"_s).toString(), yeni);
    }

    // Sonradan eşitlenen daha eski not sayfadaki sırasına girer (Defter de aynı sırayla gösterir); kullanıcının nota
    // eklediği satır notuyla kalır, var olan blok taşınmaz.
    void test_gec_gelen_not_sirasina_girer()
    {
        Kurulum k;
        SahteSayfa s;
        k.notEkle(u"n3"_s, 0, u"Alfa iki."_s, u"Üçüncü not"_s, 300);
        QVERIFY(yaz(s, k));
        QVERIFY(!s.kullaniciEkle({{u"after"_s, s.kayit().notlar[u"n1"_s].bloklar[0]}}, u"benim satırım"_s).isEmpty());
        k.notEkle(u"n2"_s, 0, u"Alfa iki."_s, u"İkinci not"_s, 200);
        k.notEkle(u"n0"_s, 0, u"Alfa iki."_s, u"İlk not"_s, 50);
        QVERIFY(!islemTurleri(hesapla(s, k).islemler).contains(u"move_block"_s));
        QVERIFY(yaz(s, k));
        const auto notlar = [&] {
            QStringList l;
            for (const QString& b : s.duzen())
                if (b.startsWith(u"0|paragraph|"_s) && (b.endsWith(u" not"_s) || b.endsWith(u"satırım"_s)))
                    l << b.mid(12);
            return l;
        };
        QCOMPARE(notlar(), (QStringList{u"İlk not"_s, u"Birinci not"_s, u"benim satırım"_s, u"İkinci not"_s, u"Üçüncü not"_s}));
        k.notEkle(u"n4"_s, 0, u"Alfa iki."_s, u"Dördüncü not"_s, 400);
        QVERIFY(yaz(s, k));
        QCOMPARE(notlar().last(), u"Dördüncü not"_s);
        QVERIFY(hesapla(s, k).islemler.isEmpty());
    }

    void test_not_varligi_kimlikle()
    {
        // Kullanıcı not bloğunu kendi bloğunun altına alır: not silinmiş sayılmaz (T6 bunu "Anytype'ta silindi"
        // saymasın), yeniden yazılmaz, yerinden oynatılmaz. Blokları gerçekten silinen not ise bildirilir.
        Kurulum k;
        SahteSayfa s;
        QVERIFY(yaz(s, k));
        const QString notBlogu = s.kayit().notlar.value(u"n1"_s).bloklar.value(0);
        const QString u = s.kullaniciEkle(QJsonObject{}, u"Benim başlığım"_s);
        QString hata;
        QVERIFY(s.islemUygula(QJsonObject{{u"op"_s, u"move_block"_s}, {u"id"_s, notBlogu}, {u"inside"_s, u}}, &hata));
        SayfaYazimi y = hesapla(s, k);
        QVERIFY(y.silinenNotlar.isEmpty());
        QVERIFY2(y.islemler.isEmpty(), qPrintable(islemTurleri(y.islemler).join(u',')));
        QVERIFY(y.yeniKayit.notlar.contains(u"n1"_s));
        // Gerçekten silinince.
        s.liste(u).removeAll(notBlogu);
        s.d.remove(notBlogu);
        y = hesapla(s, k);
        QCOMPARE(y.silinenNotlar, QStringList{u"n1"_s});
        QVERIFY(!islemTurleri(y.islemler).contains(u"insert_blocks"_s));
    }

    void test_bolumuyle_kaybolan_not_yeniden_yazilir()
    {
        // Boşaltılmış sayfa ya da notuyla birlikte silinmiş bölüm: bölüm geri gelirken not da gelir (yoksa sonraki
        // okumada "Anytype'ta silinmiş" sayılırdı).
        Kurulum k;
        for (const bool hepsi : {false, true}) {
            SahteSayfa s;
            QVERIFY(yaz(s, k));
            const QStringList duzen = s.duzen();
            if (hepsi) {
                s.d.clear();
                s.kok.clear();
            } else {
                const EslemeKaydi kayit = s.kayit();
                for (const QString& id : kayit.bolumler[0].metin + QStringList{kayit.bolumler[0].toggle} + kayit.notlar[u"n1"_s].bloklar) {
                    s.liste(s.d[id].ebeveyn).removeAll(id);
                    s.d.remove(id);
                }
            }
            QVERIFY(yaz(s, k));
            QCOMPARE(s.duzen(), duzen);
            QVERIFY(s.d.contains(s.kayit().notlar.value(u"n1"_s).bloklar.value(0)));
        }
    }

    void test_bolumu_kayitta_bulunmayan_not_yeniden_yazilir()
    {
        Kurulum k;
        SahteSayfa s;
        QVERIFY(yaz(s, k));
        const QStringList duzen = s.duzen();
        EslemeKaydi kayit = s.kayit();
        const QString blok = kayit.notlar[u"n1"_s].bloklar.value(0);
        s.kok.removeAll(blok);
        s.d.remove(blok);
        for (auto& b : kayit.bolumler) b.notlar.clear();   // iki cihazın parçaları birleşmiş
        const auto p = kayit.parcalar();
        for (auto it = p.begin(); it != p.end(); ++it) s.ozellikler[it.key()] = it.value();
        QVERIFY(yaz(s, k));
        QCOMPARE(s.duzen(), duzen);
        QVERIFY(s.d.contains(s.kayit().notlar.value(u"n1"_s).bloklar.value(0)));
    }

    void test_notun_komsulari_kayitta()
    {
        Kurulum k;
        SahteSayfa s;
        QVERIFY(yaz(s, k));
        auto komsular = [&] {
            const qsizetype i = s.kok.indexOf(s.kayit().notlar[u"n1"_s].bloklar[0]);
            return QStringList{s.kok.value(i - 1), s.kok.value(i + 1)};
        };
        QCOMPARE(s.kayit().notlar[u"n1"_s].komsu, komsular());   // yeni not
        QCOMPARE(s.kayit().notlar[u"n1"_s].kendi, s.kayit().notlar[u"n1"_s].bloklar);   // Okur yazdı
        // Okur'un sayfada yaptığı değişiklik (yeni bölüm başı, taşınan kullanıcı bloğu) yeni yazı sanılmasın: komşular yenilenir.
        const QString benim = s.kullaniciEkle({{u"after"_s, s.kayit().bolumler[1].toggle}}, u"benim"_s);
        QVERIFY(!benim.isEmpty());
        k.isaretler.clear();
        Isaret yeni;
        yeni.anahtar = u"n1"_s;
        yeni.kitap = k.kitap.kimlik;
        yeni.bolum = 0;
        const QString& m0 = k.bolumler[0].metin;
        yeni.bas = int(m0.indexOf(u"Alfa iki."_s));
        yeni.son = yeni.bas + 9;
        yeni.notMetni = u"Birinci not"_s;
        yeni.olusturma = 1000;
        k.isaretler << yeni;
        yeni.anahtar = u"n5"_s;
        yeni.bas = int(m0.indexOf(u"Beta bir."_s));
        yeni.son = yeni.bas + 9;
        yeni.notMetni = u"Araya not"_s;
        yeni.olusturma = 2000;
        k.isaretler << yeni;
        QVERIFY(yaz(s, k));
        QCOMPARE(s.kayit().notlar[u"n1"_s].komsu, komsular());
        // Kullanıcının henüz eşitlenmemiş yeni satırı eski komşu diye yazılmaz (sonraki eşitleme nota katacak).
        const QStringList once = s.kayit().notlar[u"n1"_s].komsu;
        s.kullaniciEkle({{u"after"_s, s.kayit().notlar[u"n1"_s].bloklar[0]}}, u"yeni satır"_s);
        k.isaretler.removeLast();
        QVERIFY(yaz(s, k));
        const QString sonraki = s.kayit().notlar[u"n1"_s].komsu.value(1);
        QVERIFY2(sonraki == once[1] || sonraki == u"?"_s, qPrintable(sonraki));
    }

    void test_bolumler_birlesince_eski_yazi_nota_katilmaz_data()
    {
        QTest::addColumn<int>("kesinti");
        QTest::newRow("kesintisiz") << 0;
        QTest::newRow("düzen değişti, kayıt yazılamadı, not taraması") << 1;
        QTest::newRow("düzen değişti, kayıt yazılamadı, yeniden yazım") << 2;
    }
    void test_bolumler_birlesince_eski_yazi_nota_katilmaz()
    {
        QFETCH(int, kesinti);
        // Üstteki not silinir, bölümü alttakiyle birleşir: aradaki eski serbest yazı alttaki notun hemen üstüne düşer. Yeni
        // satır sanılıp nota katılmamalı.
        Kurulum k;
        Isaret alt = k.isaretler[0];
        alt.anahtar = u"n5"_s;
        const QString& m0 = k.bolumler[0].metin;
        alt.bolum = 0;
        alt.bas = int(m0.indexOf(u"Beta bir."_s));
        alt.son = alt.bas + 9;
        alt.notMetni = u"Alttaki not"_s;
        alt.olusturma = 2000;
        k.isaretler << alt;
        SahteSayfa s;
        QVERIFY(yaz(s, k));
        const QString ust = s.kayit().notlar[u"n1"_s].bloklar[0];
        QVERIFY(s.kayit().notlar.contains(u"n5"_s));
        const QString benim = s.kullaniciEkle({{u"after"_s, ust}}, u"serbest yazım"_s);
        EslemeKaydi kayit = s.kayit();
        kayit.notlar[u"n1"_s].komsu[1] = benim;   // not eşitlemesi onu çoktan gördü
        kayit.notlar.remove(u"n1"_s);
        for (auto& b : kayit.bolumler) b.notlar.removeAll(u"n1"_s);
        const auto p = kayit.parcalar();
        for (auto it = p.begin(); it != p.end(); ++it) s.ozellikler[it.key()] = it.value();
        s.kok.removeAll(ust);
        s.d.remove(ust);
        k.isaretler.removeIf([](const Isaret& i) { return i.anahtar == u"n1"_s; });
        if (kesinti) {
            SahteSayfa kopya = s;
            QVERIFY(yaz(kopya, k));
            s.yamaHatasi = kopya.yamaSayisi;   // sonuncusu kayıt
            QVERIFY(!yaz(s, k));
            QCOMPARE(s.duzen(), kopya.duzen());
        }
        if (kesinti != 1) QVERIFY(yaz(s, k));
        QString metin = alt.notMetni;
        NotEsitleyici::Baglam b;
        b.oku = [&](const QString&) {
            OkurNotu n;
            n.isaret = alt;
            n.isaret.notMetni = metin;
            n.hlc = s.kayit().notlar[u"n5"_s].hlc;
            return std::optional(n);
        };
        b.yaz = [&](const QString&, const QString& h, const QString& m) {
            metin = m;
            return std::optional(h + u'x');
        };
        b.sil = [](const QString&, const QString&) { return false; };
        b.defter = defteri(s);
        QCOMPARE(b.defter.oku(SayfaYazici::DUZEN_DEFTERI).isEmpty(), kesinti != 1);
        NotEsitleyici::Sonuc sonuc;
        QString hata;
        QVERIFY2(NotEsitleyici(b).esitle(s, {}, &sonuc, &hata), qPrintable(hata));
        QCOMPARE(metin, u"Alttaki not"_s);
        QVERIFY(!s.kayit().notlar[u"n5"_s].bloklar.contains(benim));
        QVERIFY(s.d.contains(benim));
    }

    void test_eksik_kayit_parcasi_bilinir()
    {
        Kurulum k;
        SahteSayfa s;
        QVERIFY(yaz(s, k));
        QVERIFY(!s.kayit().eksikParca);
        QJsonObject oz = s.ozellikler;
        for (int p = 1; p < EslemeKaydi::PARCA_SAYISI; ++p) {
            if (oz.value(EslemeKaydi::parcaAnahtari(p)).toString().isEmpty()) continue;
            oz.remove(EslemeKaydi::parcaAnahtari(p));
            break;
        }
        QVERIFY(EslemeKaydi::parcalardan(oz).eksikParca);
    }

    // İkinci cihazın yerelinde yalnız kendi okuduğu bölüm var: sayfada metni bulunan bölümler okunmuş sayılır, silinmez.
    void test_sayfada_metni_olan_bolum_okunmus_sayilir()
    {
        Kurulum a;
        a.bolumler << bolumYap(4, {u"Eta bir."_s}, 5);
        a.okunan = {0, 1, 2};
        SahteSayfa s;
        QVERIFY(yaz(s, a));
        Kurulum b = a;
        b.okunan = {4};
        auto bYaz = [&] { return yaz(s, b, nullptr, {}, INT_MAX, nullptr, /*yazilmisOkunur=*/true); };
        QVERIFY(bYaz());
        Kurulum hepsi = a;
        hepsi.okunan = {0, 1, 2, 4};
        QCOMPARE(s.duzen(), temizDuzen(hepsi));
        // Değişmeyen sayfaya ikinci yazım işlem göndermez.
        const int n = s.yamaSayisi + s.eklemeSayisi;
        QVERIFY(bYaz());
        QCOMPARE(s.yamaSayisi + s.eklemeSayisi, n);
        // Okunmadı satırı, bölümü bilinmeyen bloklar ve aralığın 0 ofsetli son bölümü okunmuş sayılmaz.
        EslemeKaydi k;
        k.bolumler << EslemeKaydi::Bolum() << EslemeKaydi::Bolum();
        k.bolumler[0].k = u"1.5-2.0"_s;
        k.bolumler[1].k = u"u3-7"_s;
        k.eski << EslemeKaydi::Bolum() << EslemeKaydi::Bolum();
        k.eski[0].k = u"9.0-9.4"_s;
        k.eski[1].k = u"~"_s;
        QCOMPARE(SayfaYazici::yazilmisBolumler(k), (QSet<int>{1, 9}));
    }

    // D11 (Android ile aynı kural): bir cihaz 0–2'yi okuyup yazmış; okuma kaydı henüz gelmemiş öbür cihazda yalnız 5
    // okunmuş. Öbür cihazın yazımı 0–2'nin metnini silmez, 5'i ekler. Kaydın metin anahtarlarındaki bölümler okunmuş
    // sayılır; okunmadı satırı, '~' ve aralığın ofseti 0 olan son bölümü (orada metin yok) sayılmaz.
    void test_kayitta_metni_olan_bolum_okunmus_sayilir()
    {
        Kurulum a;
        a.bolumler << bolumYap(4, {u"Eta bir."_s}, 5) << bolumYap(5, {u"Teta bir."_s, u"Teta iki."_s}, 6);
        a.okunan = {0, 1, 2};
        SahteSayfa s;
        QVERIFY(yaz(s, a));
        Kurulum b = a;
        b.okunan = {5};
        auto bYaz = [&] { return yaz(s, b, nullptr, {}, INT_MAX, nullptr, /*yazilmisOkunur=*/true); };
        QVERIFY(bYaz());
        Kurulum hepsi = a;
        hepsi.okunan = {0, 1, 2, 5};
        QCOMPARE(s.duzen(), temizDuzen(hepsi));
        const int n = s.yamaSayisi + s.eklemeSayisi;
        QVERIFY(bYaz());
        QCOMPARE(s.yamaSayisi + s.eklemeSayisi, n);

        EslemeKaydi k;
        k.bolumler << EslemeKaydi::Bolum() << EslemeKaydi::Bolum() << EslemeKaydi::Bolum();
        k.bolumler[0].k = u"1.5-3.0"_s;
        k.bolumler[1].k = u"u3-4"_s;
        k.bolumler[2].k = u"6.0-6.0"_s;
        k.eski << EslemeKaydi::Bolum() << EslemeKaydi::Bolum();
        k.eski[0].k = u"4.0-4.4"_s;
        k.eski[1].k = u"~"_s;
        QCOMPARE(SayfaYazici::yazilmisBolumler(k), (QSet<int>{1, 2, 4}));
        QCOMPARE(SayfaYazici::okunmusBolumler({9}, k), (QSet<int>{1, 2, 4, 9}));
        QCOMPARE(SayfaYazici::okunmusBolumler({}, EslemeKaydi()), QSet<int>());
    }

    // ---- Görev 6: kelime bağlantıları ve 🔤 listesi ----

    // K6: var olan bölüm eşleşmesi değişmez; yalnız bağlantılı kitap metni blokları update_block alır.
    void test_eslesme_yalniz_update_block()
    {
        const Kurulum k = kelimeKurulumu();
        SahteSayfa s;
        QVERIFY(kelimeYaz(s, k, {}));
        const EslemeKaydi once = s.kayit();
        QVERIFY(once.kelimeler.bos());
        const QString kul = s.kullaniciEkle(QJsonObject{{u"after"_s, once.bolumler[0].toggle}}, u"Alfa üzerine kullanıcı"_s);
        const QSet<QString> alfalar = metinBloklari(s, u"Alfa"_s);
        QCOMPARE(alfalar.size(), 3);
        const QString alfa = katliAnahtar(u"Alfa"_s);
        KelimeAyari a;
        a.nesneler = {{alfa, u"nesne-alfa"_s}, {katliAnahtar(u"Epsilon"_s), u"nesne-eps"_s}};
        const SayfaYazimi y = kelimeHesapla(s, k, a);
        for (const QString& t : islemTurleri(y.islemler)) QCOMPARE(t, u"update_block"_s);
        QCOMPARE(guncellenenler(y.islemler), alfalar);
        QVERIFY(!dokunur(y.islemler, kul));
        QVERIFY(kelimeYaz(s, k, a));
        const EslemeKaydi sonra = s.kayit();
        QCOMPARE(sonra.bolumler.size(), once.bolumler.size());
        for (int i = 0; i < once.bolumler.size(); ++i) {
            QCOMPARE(sonra.bolumler[i].k, once.bolumler[i].k);
            QCOMPARE(sonra.bolumler[i].toggle, once.bolumler[i].toggle);
            QCOMPARE(sonra.bolumler[i].metin, once.bolumler[i].metin);
            QCOMPARE(sonra.bolumler[i].notlar, once.bolumler[i].notlar);
        }
        for (const QString& id : alfalar) QVERIFY2(s.metni(id).contains(nesneBaglantisi(u"Alfa"_s, u"nesne-alfa"_s)), qPrintable(s.metni(id)));
        QCOMPARE(s.metni(kul), u"Alfa üzerine kullanıcı"_s);
        // Okunmamış bölümün kelimesi bağlanmaz (okunmadı satırı aynen), kayıtta yalnız yazılan bağlantı.
        QCOMPARE(sonra.kelimeler.nesneler, (QMap<QString, QString>{{alfa, u"nesne-alfa"_s}}));
        QVERIFY(s.ozellikler.value(EslemeKaydi::parcaAnahtari(0)).toString().contains(u"\"s\":2"_s));
        // İkinci istemci aynı veriyle: işlem yok.
        const int islem = s.yamaSayisi + s.eklemeSayisi;
        QVERIFY(kelimeHesapla(s, k, a).islemler.isEmpty());
        QVERIFY(kelimeYaz(s, k, a));
        QCOMPARE(s.yamaSayisi + s.eklemeSayisi, islem);
    }

    // K7: Sözler, okunan {0,1,2}: "hakikat" sayfası oluşunca yalnız onun geçtiği okunmuş bloklar güncellenir.
    void test_yeni_kelime_yalniz_gecen_bloklari_gunceller()
    {
        sinama::kulliyatGerek();
        Kulliyat kulliyat(Kaynaklar::herkulKoku());
        const auto kitap = kulliyat.kitap(u"herkul:risale:sozler"_s);
        if (!kitap) QSKIP("Sözler külliyatta yok");
        Kurulum k;
        k.kitap = *kitap;
        k.bolumler.clear();
        const int n = int(kulliyat.bolumler(*kitap).size());
        for (int i = 0; i < n; ++i) k.bolumler << kulliyat.bolum(*kitap, i);
        k.okunan = {0, 1, 2};
        k.isaretler.clear();
        k.yerImleri.clear();
        SahteSayfa s;
        QVERIFY(kelimeYaz(s, k, {}));
        const EslemeKaydi kayit = s.kayit();
        const QString kul = s.kullaniciEkle(QJsonObject{{u"after"_s, kayit.bolumler[0].toggle}}, u"Kullanıcının satırı"_s);
        QSet<QString> okurunOlmayan{kul};
        for (const auto& b : kayit.bolumler) okurunOlmayan.insert(b.toggle);   // başlıklar, okunmadı satırları

        // Beklenen: bağlantı verilince çevirici çıktısı değişen bloklar; her birinde anlamlı "hakikat" var.
        const QString hakikat = u"hakikat"_s;
        KelimeAyari a;
        a.nesneler = {{hakikat, u"nesne-hakikat"_s}};
        const KitapSayfasiPlani plan = k.plan();
        const IcerikKaynagi ic0 = kelimeIcerigi(k, {}), ic1 = kelimeIcerigi(k, a);
        int beklenen = 0;
        for (const PlanBolumu& p : plan.bolumler) {
            const QJsonArray x = SayfaYazici::bolumMetni(p, plan, ic0), z = SayfaYazici::bolumMetni(p, plan, ic1);
            QCOMPARE(x.size(), z.size());
            for (qsizetype i = 0; i < x.size(); ++i) {
                const QString m = z[i].toObject().value(u"text"_s).toString();
                if (x[i].toObject().value(u"text"_s).toString() == m) continue;
                ++beklenen;
                QVERIFY(m.contains(u"objectId=nesne-hakikat"_s));
            }
        }
        QVERIFY2(beklenen > 0, "okunan bölümlerde anlamlı 'hakikat' yok");

        const int belge = int(s.bloklarListesi().size());
        const int ekleme = s.eklemeSayisi;
        s.yamalar.clear();
        int is = 0;
        bool devam = true;
        while (devam && is < 200) {
            QVERIFY(kelimeYaz(s, k, a, SayfaYazici::VARSAYILAN_BLOK_BUTCESI, &devam));
            ++is;
        }
        QVERIFY(!devam);
        QCOMPARE(s.eklemeSayisi, ekleme);
        QSet<QString> guncellenen;
        int guncelleme = 0;
        for (const QJsonArray& yama : std::as_const(s.yamalar)) {
            QVERIFY2(yama.size() <= SayfaYazici::paketBoyu(belge), qPrintable(QString::number(yama.size())));
            for (const QJsonValue& v : yama) {
                const QString op = v.toObject().value(u"op"_s).toString();
                if (op == u"set_properties"_s) continue;
                QCOMPARE(op, u"update_block"_s);
                ++guncelleme;
                guncellenen.insert(v.toObject().value(u"id"_s).toString());
            }
        }
        QCOMPARE(guncelleme, beklenen);
        QVERIFY(!guncellenen.intersects(okurunOlmayan));
        qInfo() << "hakikat:" << beklenen << "blok," << belge << "bloklu sayfada" << is << "işte (varsayılan bütçe)";

        // Bütçe dolunca devamVar: küçük bütçeyle (blok başına 1 birim) en az üç iş.
        KelimeAyari geri;
        geri.tam = true;   // dizin tam: bağlantı kalkar
        for (devam = true, is = 0; devam && is < 200; ++is) QVERIFY(kelimeYaz(s, k, geri, INT_MAX, &devam));
        QVERIFY(metinBloklari(s, u"nesne-hakikat"_s).isEmpty());
        const int butce = std::max(1, (beklenen + 2) / 3);
        int devamli = 0;
        for (devam = true, is = 0; devam && is < 200; ++is) {
            QVERIFY(kelimeYaz(s, k, a, butce, &devam));
            devamli += devam;
        }
        QVERIFY2(devamli >= 1, qPrintable(QString::number(devamli)));
        QCOMPARE(metinBloklari(s, u"nesne-hakikat"_s).size(), int(guncellenen.size()));
        QVERIFY(kelimeHesapla(s, k, a).islemler.isEmpty());
    }

    // Ruling A2A-8 (Android Görev 8 denetimi, dal sonu): küçük kitapta küçük bütçeyle (3; bütçe 2'de yer imi kolu döngüye girer,
    // iki tarafta da önceden var) parçalı kelime yazımı. Her iş kitap_kelime.json'a "butce" alanıyla kaydedilir; Android
    // koşucusu aynı girdiden aynı çağrıları üretmeli. Sonuç sınırsız bütçeyle yazılan ikiz sayfayla aynı.
    void test_kelime_yazimi_kucuk_butceyle_parcalanir()
    {
        const Kurulum k = kelimeKurulumu();
        SahteSayfa s, t;
        QVERIFY(kelimeYaz(s, k, {}));
        QVERIFY(kelimeYaz(t, k, {}));
        KelimeAyari a;
        a.nesneler = {{katliAnahtar(u"Alfa"_s), u"nesne-alfa"_s}, {katliAnahtar(u"Epsilon"_s), u"nesne-eps"_s}};
        for (int i = 0; i < 60; ++i) a.liste << BakilanKelime{u"k%1"_s.arg(i), u"K%1"_s.arg(i), u"n%1"_s.arg(i)};
        QVERIFY(kelimeYaz(t, k, a));
        int is = 0, devamli = 0;
        for (bool devam = true; devam && is < 50; ++is) {
            QVERIFY(kelimeYaz(s, k, a, 3, &devam));
            devamli += devam;
        }
        QVERIFY2(devamli >= 1, qPrintable(QString::number(devamli)));
        QVERIFY2(is < 50, "bütçe 3'te yazım bitmedi");
        QCOMPARE(s.duzen(), t.duzen());
        QCOMPARE(s.kayit().kelimeler.nesneler, t.kayit().kelimeler.nesneler);
        QCOMPARE(s.kayit().kelimeler.liste.size(), t.kayit().kelimeler.liste.size());
        QVERIFY(kelimeHesapla(s, k, a).islemler.isEmpty());
        qInfo() << "bütçe 3:" << is << "iş," << devamli << "devamlı";
    }

    void test_kelime_listesi()
    {
        const Kurulum k;
        SahteSayfa s;
        KelimeAyari a;
        QStringList ogeler;
        for (int i = 0; i < 120; ++i) {
            a.liste << BakilanKelime{u"kelime%1"_s.arg(i), u"kelime%1"_s.arg(i), u"n%1"_s.arg(i)};
            ogeler << nesneBaglantisi(u"kelime%1"_s.arg(i), u"n%1"_s.arg(i));
            if (i % 17 == 0) a.liste << BakilanKelime{u"nesnesiz%1"_s.arg(i), u"nesnesiz%1"_s.arg(i), QString()};
        }
        QVERIFY(kelimeYaz(s, k, a));
        QStringList d = s.duzen();
        const QStringList son = d.mid(d.size() - 4);
        QCOMPARE(son[0], u"0|heading_3|"_s + kacis(SayfaYazici::KELIME_BASLIGI));
        QCOMPARE(son[1], u"0|paragraph|"_s + ogeler.mid(0, 50).join(SayfaYazici::KELIME_AYRACI));
        QCOMPARE(son[2], u"0|paragraph|"_s + ogeler.mid(50, 50).join(SayfaYazici::KELIME_AYRACI));
        QCOMPARE(son[3], u"0|paragraph|"_s + ogeler.mid(100, 20).join(SayfaYazici::KELIME_AYRACI));
        QVERIFY(!d.join(u'\n').contains(u"nesnesiz"_s));
        const EslemeKaydi kayit = s.kayit();
        QCOMPARE(kayit.kelimeler.liste.size(), 3);
        QVERIFY(!kayit.kelimeler.baslik.isEmpty());
        QCOMPARE(kayit.gerekliSurum(), 2);
        // Kullanıcı 🔤 bölümünün ardına yazar; listeye yeni kelime: yalnız son paragraf güncellenir.
        const QString kul = s.kullaniciEkle(QJsonObject{{u"after"_s, kayit.kelimeler.liste[2]}}, u"Sonra bakarım"_s);
        a.liste << BakilanKelime{u"yeni"_s, u"yeni"_s, u"n-yeni"_s};
        const SayfaYazimi y = kelimeHesapla(s, k, a);
        QCOMPARE(islemTurleri(y.islemler), QStringList{u"update_block"_s});
        QCOMPARE(y.islemler[0].value(u"id"_s).toString(), kayit.kelimeler.liste[2]);
        QVERIFY(kelimeYaz(s, k, a));
        d = s.duzen();
        QCOMPARE(d.last(), u"0|paragraph|Sonra bakarım"_s);
        QVERIFY(d[d.size() - 2].endsWith(nesneBaglantisi(u"yeni"_s, u"n-yeni"_s)));
        QVERIFY(kelimeHesapla(s, k, a).islemler.isEmpty());
        // Elle değişen paragraf aslına döner.
        QVERIFY(s.yamala(QJsonArray{QJsonObject{{u"op"_s, u"update_block"_s}, {u"id"_s, kayit.kelimeler.liste[0]},
                             {u"set"_s, QJsonObject{{u"text"_s, u"bozdum"_s}}}}},
            nullptr));
        QCOMPARE(guncellenenler(kelimeHesapla(s, k, a).islemler), QSet<QString>{kayit.kelimeler.liste[0]});
        QVERIFY(kelimeYaz(s, k, a));
        // Liste boşalınca başlık da gider; kullanıcının bloğu kalır.
        QVERIFY(kelimeYaz(s, k, {}));
        d = s.duzen();
        QVERIFY(!d.join(u'\n').contains(kacis(SayfaYazici::KELIME_BASLIGI)));
        QCOMPARE(d.last(), u"0|paragraph|Sonra bakarım"_s);
        QVERIFY(s.kayit().kelimeler.bos());
        QCOMPARE(s.kayit().gerekliSurum(), 1);
    }

    // Kelime sayfaları birleşince (çift) yazılışın nesnesi değişir: bağlantılar yeni nesneye döner.
    void test_nesne_degisince_baglanti_doner()
    {
        const Kurulum k = kelimeKurulumu();
        SahteSayfa s;
        const QString alfa = katliAnahtar(u"Alfa"_s);
        KelimeAyari a;
        a.nesneler = {{alfa, u"n-eski"_s}};
        a.liste = {{alfa, u"Alfa"_s, u"n-eski"_s}};
        QVERIFY(kelimeYaz(s, k, a));
        const QSet<QString> alfalar = metinBloklari(s, u"n-eski"_s);
        QCOMPARE(alfalar.size(), 3);
        a.nesneler[alfa] = u"n-yeni"_s;
        a.liste = {{alfa, u"Alfa"_s, u"n-yeni"_s}};
        const SayfaYazimi y = kelimeHesapla(s, k, a);
        for (const QString& t : islemTurleri(y.islemler)) QCOMPARE(t, u"update_block"_s);
        QCOMPARE(guncellenenler(y.islemler), alfalar + QSet<QString>{s.kayit().kelimeler.liste.value(0)});
        QVERIFY(kelimeYaz(s, k, a));
        QCOMPARE(metinBloklari(s, u"n-yeni"_s), alfalar);
        QVERIFY(!s.duzen().join(u'\n').contains(u"n-eski"_s));
        QVERIFY(s.duzen().join(u'\n').contains(nesneBaglantisi(u"Alfa"_s, u"n-yeni"_s)));
        QCOMPARE(s.kayit().kelimeler.nesneler.value(alfa), u"n-yeni"_s);
    }

    // A2-3, A2-25: kelime dizini tam değilken yerelde olmayan bağlantı (başka cihazın) kalır: kitap metninde ve 🔤'de.
    void test_dizin_eksikken_baska_cihazin_baglantisi_kalir()
    {
        const Kurulum k = kelimeKurulumu();
        SahteSayfa s;
        const QString alfa = katliAnahtar(u"Alfa"_s), gama = katliAnahtar(u"Gama"_s);
        KelimeAyari a;   // girdinin anahtarı kendi yazılışıdır (A2-13): kitap metninde de aynı nesne
        a.nesneler = {{alfa, u"nesne-alfa"_s}, {gama, u"nesne-gama"_s}};
        a.liste = {{gama, u"Gama"_s, u"nesne-gama"_s}, {alfa, u"Alfa"_s, u"nesne-alfa"_s}};
        QVERIFY(kelimeYaz(s, k, a));   // birinci cihaz
        const QStringList duzen = s.duzen();
        QVERIFY(duzen.last().contains(nesneBaglantisi(u"Gama"_s, u"nesne-gama"_s) + SayfaYazici::KELIME_AYRACI
                                      + nesneBaglantisi(u"Alfa"_s, u"nesne-alfa"_s)));
        const QMap<QString, QString> nesneler{{alfa, u"nesne-alfa"_s}, {gama, u"nesne-gama"_s}};
        QCOMPARE(s.kayit().kelimeler.nesneler, nesneler);
        const int islem = s.yamaSayisi + s.eklemeSayisi;
        // İkinci cihaz: sözlüğü eşitlenmiş (aynı girdiler), Kelime sayfalarını henüz bilmiyor, aktarımı sürüyor.
        KelimeAyari b;
        b.liste = {{gama, u"Gama"_s, QString()}, {alfa, u"Alfa"_s, QString()}};
        QVERIFY(kelimeHesapla(s, k, b).islemler.isEmpty());
        QVERIFY(kelimeYaz(s, k, b));
        QCOMPARE(s.yamaSayisi + s.eklemeSayisi, islem);
        QCOMPARE(s.duzen(), duzen);
        QCOMPARE(metinBloklari(s, u"nesne-alfa"_s).size(), 3);
        QVERIFY(!metinBloklari(s, u"nesne-gama"_s).isEmpty());
        QCOMPARE(s.kayit().kelimeler.nesneler, nesneler);
        // Birinci cihaz yeniden yazınca da işlem yok (gidip gelme yok).
        QVERIFY(kelimeHesapla(s, k, a).islemler.isEmpty());
    }

    void test_dizin_tamken_baglanti_kalkar()
    {
        const Kurulum k = kelimeKurulumu();
        SahteSayfa s;
        const QString alfa = katliAnahtar(u"Alfa"_s), gama = katliAnahtar(u"Gama"_s);
        KelimeAyari a;
        a.nesneler = {{alfa, u"nesne-alfa"_s}};
        a.liste = {{gama, u"Gama"_s, u"nesne-gama"_s}, {alfa, u"Alfa"_s, u"nesne-alfa"_s}};
        QVERIFY(kelimeYaz(s, k, a));
        const QSet<QString> alfalar = metinBloklari(s, u"nesne-alfa"_s);
        const QString liste0 = s.kayit().kelimeler.liste.value(0);
        // Dizin tam: yerelde olmayan bağlantı kalkar; 🔤'de yalnız yerel nesnesi olan öğe kalır.
        KelimeAyari b;
        b.tam = true;
        b.liste = {{gama, u"Gama"_s, u"nesne-gama"_s}, {alfa, u"Alfa"_s, QString()}};
        const SayfaYazimi y = kelimeHesapla(s, k, b);
        QCOMPARE(guncellenenler(y.islemler), alfalar + QSet<QString>{liste0});
        QVERIFY(kelimeYaz(s, k, b));
        QVERIFY(metinBloklari(s, u"nesne-alfa"_s).isEmpty());
        QCOMPARE(s.duzen().last(), u"0|paragraph|"_s + nesneBaglantisi(u"Gama"_s, u"nesne-gama"_s));
        QCOMPARE(s.kayit().kelimeler.nesneler, (QMap<QString, QString>{{gama, u"nesne-gama"_s}}));
        // Hiçbiri kalmayınca 🔤 ve kl gider.
        KelimeAyari c;
        c.tam = true;
        c.liste = {{gama, u"Gama"_s, QString()}};
        QVERIFY(kelimeYaz(s, k, c));
        QVERIFY(!s.duzen().join(u'\n').contains(kacis(SayfaYazici::KELIME_BASLIGI)));
        QVERIFY(s.kayit().kelimeler.bos());
        QCOMPARE(s.kayit().gerekliSurum(), 1);
    }

    // A2-25: sözlük okunamadıysa 🔤'ye dokunulmaz (boş listeyle yazılmaz); kitap metni bağlantıları kayıttan kalır.
    void test_sozluk_okunamayinca_kelime_listesi_korunur()
    {
        const Kurulum k = kelimeKurulumu();
        SahteSayfa s;
        const QString alfa = katliAnahtar(u"Alfa"_s);
        KelimeAyari a;
        a.nesneler = {{alfa, u"nesne-alfa"_s}};
        for (int i = 0; i < 60; ++i) a.liste << BakilanKelime{u"k%1"_s.arg(i), u"K%1"_s.arg(i), u"n%1"_s.arg(i)};
        QVERIFY(kelimeYaz(s, k, a));
        const EslemeKaydi once = s.kayit();
        QCOMPARE(once.kelimeler.liste.size(), 2);
        const QStringList duzen = s.duzen();
        const int islem = s.yamaSayisi + s.eklemeSayisi;
        KelimeAyari yok;
        yok.yok = true;
        yok.tam = true;   // işaret varken dizin tam sayılmaz
        QVERIFY(kelimeHesapla(s, k, yok).islemler.isEmpty());
        QVERIFY(kelimeYaz(s, k, yok));
        QCOMPARE(s.yamaSayisi + s.eklemeSayisi, islem);
        QCOMPARE(s.duzen(), duzen);
        QCOMPARE(s.kayit().kelimeler, once.kelimeler);
        // Kullanıcı bir 🔤 paragrafını silmiş: geri konmaz, öbürü kalır, kayıttan düşer.
        QVERIFY(s.yamala(QJsonArray{QJsonObject{{u"op"_s, u"delete_block"_s}, {u"id"_s, once.kelimeler.liste[0]}}}, nullptr));
        QVERIFY(kelimeHesapla(s, k, yok).islemler.isEmpty());
        const int ekleme = s.eklemeSayisi;
        QVERIFY(kelimeYaz(s, k, yok));
        QCOMPARE(s.eklemeSayisi, ekleme);
        const EslemeKaydi sonra = s.kayit();
        QCOMPARE(sonra.kelimeler.baslik, once.kelimeler.baslik);
        QCOMPARE(sonra.kelimeler.liste, (QStringList{QString(), once.kelimeler.liste[1]}));
        QCOMPARE(sonra.kelimeler.nesneler, once.kelimeler.nesneler);
        QVERIFY(s.metni(once.kelimeler.liste[1]).contains(nesneBaglantisi(u"K59"_s, u"n59"_s)));
        // Sözlük yeniden okununca 🔤 tamamlanır.
        QVERIFY(kelimeYaz(s, k, a));
        QCOMPARE(s.kayit().kelimeler.liste.size(), 2);
        QVERIFY(kelimeHesapla(s, k, a).islemler.isEmpty());
    }

    // M6: 🔤 eklendi ama kayıt yazılamadı: kimliği bilinen 🔤 blokları sonraki yazımda yeniden kullanılır (silinip yeniden
    // eklenmez).
    void test_kesintide_kelime_listesi_yeniden_kullanilir()
    {
        const Kurulum k;
        SahteSayfa s, t;
        QVERIFY(kelimeYaz(s, k, {}));
        QVERIFY(kelimeYaz(t, k, {}));
        KelimeAyari a;
        for (int i = 0; i < 60; ++i) a.liste << BakilanKelime{u"k%1"_s.arg(i), u"K%1"_s.arg(i), u"n%1"_s.arg(i)};
        s.yamaHatasi = s.yamaSayisi + 1;
        QVERIFY(!kelimeYaz(s, k, a));
        s.yamaHatasi = 0;
        QCOMPARE(s.duzen().filter(kacis(SayfaYazici::KELIME_BASLIGI)).size(), 1);
        const int ekleme = s.eklemeSayisi;
        QVERIFY(kelimeYaz(s, k, a));
        QCOMPARE(s.eklemeSayisi, ekleme);
        QVERIFY(kelimeYaz(t, k, a));
        QCOMPARE(s.duzen(), t.duzen());
        QCOMPARE(s.kayit().kelimeler.liste.size(), 2);
        QVERIFY(kelimeHesapla(s, k, a).islemler.isEmpty());
    }

    // Görev 6 R3 (dal sonu): kullanıcı 🔤 bölümünü silmiş, Okur'un eklediği yeni başlığın kayıt yaması düşmüş. Kayıttaki
    // başlık kimliği sayfada artık yok: yeri boş sayılır, yeni başlık o yere benimsenir (silinip üçüncüsü eklenmez).
    void test_silinen_kelime_basliginin_yeri_bos_sayilir()
    {
        const Kurulum k;
        SahteSayfa s;
        KelimeAyari a;
        for (int i = 0; i < 3; ++i) a.liste << BakilanKelime{u"k%1"_s.arg(i), u"K%1"_s.arg(i), u"n%1"_s.arg(i)};
        QVERIFY(kelimeYaz(s, k, a));
        const QString eski = s.kayit().kelimeler.baslik;
        QVERIFY(!eski.isEmpty());
        for (const QString& id : QStringList{eski} + s.kayit().kelimeler.liste) {   // kullanıcı 🔤 bölümünü sildi
            s.liste(s.d[id].ebeveyn).removeAll(id);
            s.altAgaciSil(id);
        }
        ++s.surum;
        QCOMPARE(s.duzen().filter(kacis(SayfaYazici::KELIME_BASLIGI)).size(), 0);
        // Okur yeni başlığı ekler; eklemeden sonraki ilk yama (kayıt) düşer.
        const int eklemeOnce = s.eklemeSayisi;
        bool dustu = false;
        s.yamaOncesi = [&](SahteSayfa& x) {
            if (!dustu && x.eklemeSayisi > eklemeOnce) {
                x.yamaHatasi = x.yamaSayisi;
                dustu = true;
            }
        };
        QVERIFY(!kelimeYaz(s, k, a));
        QVERIFY(dustu);
        s.yamaOncesi = {};
        s.yamaHatasi = 0;
        QCOMPARE(s.duzen().filter(kacis(SayfaYazici::KELIME_BASLIGI)).size(), 1);
        QCOMPARE(s.kayit().kelimeler.baslik, eski);   // kayıt hâlâ silinen başlığı gösteriyor
        const int ekleme = s.eklemeSayisi;
        QVERIFY(kelimeYaz(s, k, a));
        QCOMPARE(s.eklemeSayisi, ekleme);
        QCOMPARE(s.duzen().filter(kacis(SayfaYazici::KELIME_BASLIGI)).size(), 1);
        QVERIFY(s.kayit().kelimeler.baslik != eski);
        QVERIFY(kelimeHesapla(s, k, a).islemler.isEmpty());
    }

    // A2-41 (8a düzeltme 1): dizin tamken de sayfası bilinmeyen kelime (görüntüsü yok ya da işi kuyrukta: aktarımda geçilen,
    // üç kez yazılamayan) "bilinmiyor"dur: kayıttaki (öbür cihazın) bağlantısı ve 🔤 öğesi kalır (A2-3, A2-20). Bilinen ve
    // yerelde olmayan kelimenin bağlantısı kalkar. Kayıt eksikken bilinmeyen varsa dizin tam sayılmaz (R2 ertelemesi).
    void test_bilinmeyen_kelimenin_baglantisi_korunur()
    {
        const Kurulum k = kelimeKurulumu();
        SahteSayfa s;
        const QString alfa = katliAnahtar(u"Alfa"_s), gama = katliAnahtar(u"Gama"_s);
        KelimeAyari a;   // öbür cihaz: iki kelimenin de sayfası var
        a.nesneler = {{alfa, u"nesne-alfa"_s}, {gama, u"nesne-gama"_s}};
        a.liste = {{gama, u"Gama"_s, u"nesne-gama"_s}, {alfa, u"Alfa"_s, u"nesne-alfa"_s}};
        QVERIFY(kelimeYaz(s, k, a));
        const QSet<QString> alfalar = metinBloklari(s, u"nesne-alfa"_s);
        QCOMPARE(alfalar.size(), 3);
        // Bu cihaz: aktarım bitti (dizin tam), "alfa" yazılamadı (işi kuyrukta), "gama" bilinen ve yerelde yok.
        KelimeAyari b;
        b.tam = true;
        b.liste = {{gama, u"Gama"_s, QString()}, {alfa, u"Alfa"_s, QString()}};
        b.bilinmeyen = {alfa};
        QVERIFY(kelimeYaz(s, k, b));
        QCOMPARE(metinBloklari(s, u"nesne-alfa"_s), alfalar);
        QVERIFY(metinBloklari(s, u"nesne-gama"_s).isEmpty());
        QCOMPARE(s.duzen().last(), u"0|paragraph|"_s + nesneBaglantisi(u"Alfa"_s, u"nesne-alfa"_s));
        QCOMPARE(s.kayit().kelimeler.nesneler, (QMap<QString, QString>{{alfa, u"nesne-alfa"_s}}));
        // Eksik kayıtta bilinmeyen kelime varken (dizin tam olsa da) yazılmaz, ertelenir.
        for (int i = 1; i < EslemeKaydi::PARCA_SAYISI; ++i)
            if (s.ozellikler.value(EslemeKaydi::parcaAnahtari(i)).toString().contains(u"\"kn\""_s)) {
                s.ozellikler[EslemeKaydi::parcaAnahtari(i)] = QString();
                break;
            }
        QVERIFY(s.kayit().eksikParca);
        const int islem = s.yamaSayisi + s.eklemeSayisi;
        int ertelendi = 0;
        IcerikKaynagi ic = kelimeIcerigi(k, b);
        ic.eksikKayitta = [&] { ++ertelendi; };
        const SayfaYazici::YerelDefter d = defteri(s);
        QString h;
        QVERIFY(!SayfaYazici::sayfayiYaz(s, k.plan(), ic, {}, &h, INT_MAX, nullptr, &d));
        QCOMPARE(ertelendi, 1);
        QCOMPARE(s.yamaSayisi + s.eklemeSayisi, islem);
    }

    // 8a düzeltme 1 (m2, Aşama 1 gerilemesi): kelime izi taşımayan (s:1) eksik kayıt dizin tam değilken de yazılır ve onarılır.
    void test_kelimesiz_eksik_kayit_ertelenmez()
    {
        Kurulum k;
        SahteSayfa s;
        QVERIFY(kelimeYaz(s, k, KelimeAyari{}));
        QCOMPARE(s.kayit().gerekliSurum(), 1);
        int bosaltilan = -1;
        for (int i = 1; i < EslemeKaydi::PARCA_SAYISI && bosaltilan < 0; ++i)
            if (!s.ozellikler.value(EslemeKaydi::parcaAnahtari(i)).toString().isEmpty()) {
                s.ozellikler[EslemeKaydi::parcaAnahtari(i)] = QString();
                bosaltilan = i;
            }
        QVERIFY(bosaltilan > 0);
        QVERIFY(s.kayit().eksikParca);
        int ertelendi = 0;
        IcerikKaynagi ic = kelimeIcerigi(k, KelimeAyari{});
        ic.eksikKayitta = [&] { ++ertelendi; };
        const SayfaYazici::YerelDefter d = defteri(s);
        QString h;
        QVERIFY2(SayfaYazici::sayfayiYaz(s, k.plan(), ic, {}, &h, INT_MAX, nullptr, &d), qPrintable(h));
        QCOMPARE(ertelendi, 0);
        QVERIFY(!s.kayit().eksikParca);
    }

    // A2-41: kelime verisinde "bilinmiyor": yerel sayfası olmayan ve (görüntüsü yok ya da `kelime_sayfasi` işi kuyrukta)
    // kelime; yazılış da kendi girdisinin anahtarıyla sorulur. Bilinmeyen yoksa işlev boş.
    void test_kelime_verisi_bilinmeyenler()
    {
        QTemporaryDir dizin;
        const QString yol = dizin.filePath(u"kelam.sqlite"_s);
        using namespace kelam::sinama;
        auto sozcuk = [&](const QString& tdv, const QString& gorunen, qint64 tarih) {
            TohumSozcuk t;
            t.tdvId = tdv;
            t.gorunen = gorunen;
            t.ilkBakis = tarih;
            t.bakislar = {TohumBakis{u"çevre"_s, katliAnahtar(gorunen), 0, 1, tarih}};
            return t;
        };
        QVERIFY(tohumla(yol, {sozcuk(u"1"_s, u"Hakikat"_s, gun(2026, 3, 1)), sozcuk(u"2"_s, u"Rahmet"_s, gun(2026, 2, 1)),
                                sozcuk(u"3"_s, u"Şefkat"_s, gun(2026, 4, 1)), sozcuk(u"4"_s, u"Sabır"_s, gun(2026, 5, 1))}));
        Depo depo(yol);
        QVERIFY(depo.ac());
        const QString hak = katliAnahtar(u"Hakikat"_s), rah = katliAnahtar(u"Rahmet"_s), sef = katliAnahtar(u"Şefkat"_s),
                      sab = katliAnahtar(u"Sabır"_s);
        const QString g = kelime_durum::GORUNTU_ONEKI;
        depo.durumYaz(SayfaYazici::KELIME_AKTARIM_DURUM, u"bitti"_s);
        depo.durumYaz(KelimeYazici::durumAnahtari(hak), u"n-hak"_s);
        for (const QString& a : {hak, rah, sab}) depo.durumYaz(g + a, u"0123456789abcdef"_s);
        // rah: görüntüsü var, işi kuyrukta (yazılamadı); sef: görüntüsü yok; sab: görüntüsü var, işi yok (bilinen, sayfasız).
        depo.durumYaz(u"anytype.kuyruk.000000000007"_s,
            QString::fromUtf8(QJsonDocument(QJsonObject{{u"tur"_s, u"kelime_sayfasi"_s}, {u"anahtar"_s, rah},
                                                {u"veri"_s, QJsonObject{{u"aktarim"_s, true}}}})
                    .toJson(QJsonDocument::Compact)));
        depo.durumYaz(u"anytype.kuyruk.000000000008"_s,
            QString::fromUtf8(QJsonDocument(QJsonObject{{u"tur"_s, u"kitap_sayfasi"_s}, {u"anahtar"_s, sab}, {u"veri"_s, QJsonObject{}}})
                    .toJson(QJsonDocument::Compact)));
        SayfaYazici::KitapVerisi v;
        QString hata;
        SayfaYazici::kelimeVerisiniDoldur(depo, TOHUM_KITABI, &v, &hata);
        QVERIFY(v.kelimeDizinTam);
        QCOMPARE(v.kelimeSayisi, 4);   // okur_kelime_sayisi: kitapta bakılan kelime (Görev 5)
        QVERIFY(v.kelimeBilinmiyor);
        QVERIFY(v.kelimeBilinmiyor(rah));
        QVERIFY(v.kelimeBilinmiyor(sef));
        QVERIFY(!v.kelimeBilinmiyor(hak));
        QVERIFY(!v.kelimeBilinmiyor(sab));
        QVERIFY(!v.kelimeBilinmiyor(u"sozlukte-yok"_s));
        // R1-m1 (8a): denemesi tükenmiş (kalıcı başarısız) kelime işi kelimeyi bilinmeyen yapmaz; yoksa tek bir kelime s:2 eksik
        // kayıtlı kitabı süresiz bekletirdi. Görüntüsü olmayan yine bilinmeyen.
        depo.durumYaz(u"anytype.kuyruk.000000000007"_s,
            QString::fromUtf8(QJsonDocument(QJsonObject{{u"tur"_s, u"kelime_sayfasi"_s}, {u"anahtar"_s, rah},
                                                {u"veri"_s, QJsonObject{{u"aktarim"_s, true}}}, {u"tukendi"_s, true}})
                    .toJson(QJsonDocument::Compact)));
        depo.durumYaz(u"anytype.kuyruk.000000000009"_s,
            QString::fromUtf8(QJsonDocument(QJsonObject{{u"tur"_s, u"kelime_sayfasi"_s}, {u"anahtar"_s, sef},
                                                {u"veri"_s, QJsonObject{}}, {u"tukendi"_s, true}})
                    .toJson(QJsonDocument::Compact)));
        {
            SayfaYazici::KitapVerisi t;
            SayfaYazici::kelimeVerisiniDoldur(depo, TOHUM_KITABI, &t, &hata);
            QVERIFY(t.kelimeBilinmiyor);
            QVERIFY(!t.kelimeBilinmiyor(rah));
            QVERIFY(t.kelimeBilinmiyor(sef));
        }
        depo.durumSil(u"anytype.kuyruk.000000000009"_s);
        for (const QString& a : {rah, sef}) depo.durumYaz(g + a, u"0123456789abcdef"_s);
        depo.durumSil(u"anytype.kuyruk.000000000007"_s);
        SayfaYazici::KitapVerisi w;
        SayfaYazici::kelimeVerisiniDoldur(depo, TOHUM_KITABI, &w, &hata);
        QVERIFY(!w.kelimeBilinmiyor);
    }

    // A2-31 R2 (Görev 8): kayıt eksik parçalıyken (eşzamanlı iki yazımın karışımı; bir parçanın "kn"si görünmüyor) dizini tam
    // olmayan cihaz yazmaz, iş ertelenir (eksikKayitta): başka cihazın bağlantısı ve 🔤 kalkmaz. Dizin tamken yazılır, kayıt
    // tamamlanır. Kanca verilmemişse (Aşama 1 yolu) davranış değişmez.
    void test_eksik_parcada_dizin_tam_degilken_yazilmaz()
    {
        const Kurulum k = kelimeKurulumu();
        SahteSayfa s;
        const QString alfa = katliAnahtar(u"Alfa"_s), gama = katliAnahtar(u"Gama"_s);
        KelimeAyari a;
        a.nesneler = {{alfa, u"nesne-alfa"_s}, {gama, u"nesne-gama"_s}};
        a.liste = {{gama, u"Gama"_s, u"nesne-gama"_s}, {alfa, u"Alfa"_s, u"nesne-alfa"_s}};
        QVERIFY(kelimeYaz(s, k, a));   // birinci cihaz
        int bosaltilan = -1;
        for (int i = 1; i < EslemeKaydi::PARCA_SAYISI && bosaltilan < 0; ++i) {
            const QString p = s.ozellikler.value(EslemeKaydi::parcaAnahtari(i)).toString();
            if (p.contains(u"\"kn\""_s) && p.contains(alfa)) {
                s.ozellikler[EslemeKaydi::parcaAnahtari(i)] = QString();
                bosaltilan = i;
            }
        }
        QVERIFY(bosaltilan > 0);
        QVERIFY(s.kayit().eksikParca);
        QVERIFY(!s.kayit().kelimeler.nesneler.contains(alfa));
        const int islem = s.yamaSayisi + s.eklemeSayisi;
        const QStringList duzen = s.duzen();
        const SayfaYazici::YerelDefter d = defteri(s);
        // İkinci cihaz: sözlüğü eşitlenmiş, Kelime sayfalarını bilmiyor, kelime aktarımı sürüyor.
        KelimeAyari b;
        b.liste = {{gama, u"Gama"_s, QString()}, {alfa, u"Alfa"_s, QString()}};
        int ertelendi = 0;
        IcerikKaynagi ic = kelimeIcerigi(k, b);
        ic.eksikKayitta = [&] { ++ertelendi; };
        QString h;
        QVERIFY(!SayfaYazici::sayfayiYaz(s, k.plan(), ic, {}, &h, INT_MAX, nullptr, &d));
        QCOMPARE(ertelendi, 1);
        QVERIFY(!h.isEmpty());
        QCOMPARE(s.yamaSayisi + s.eklemeSayisi, islem);
        QCOMPARE(s.duzen(), duzen);
        QCOMPARE(metinBloklari(s, u"nesne-alfa"_s).size(), 3);
        // Dizin tam (kelime aktarımı bitti): yazılır, kayıt tamamlanır.
        KelimeAyari c = a;
        c.tam = true;
        IcerikKaynagi tam = kelimeIcerigi(k, c);
        tam.eksikKayitta = [&] { ++ertelendi; };
        QVERIFY2(SayfaYazici::sayfayiYaz(s, k.plan(), tam, {}, &h, INT_MAX, nullptr, &d), qPrintable(h));
        QCOMPARE(ertelendi, 1);
        QVERIFY(!s.kayit().eksikParca);
        QCOMPARE(s.kayit().kelimeler.nesneler.value(alfa), u"nesne-alfa"_s);
    }

    // R1-m3 (8a): eksik parça iki yazımın karışımı olabilir: baş parça s:1 bir yazıcıdan (kelimesiz), görünen parçalar s:2 bir
    // yazıcıdan kelime bağlantısıyla (kn). Kelime izi baş parçanın sürümünden değil görünen kelime verisinden de okunur: dizini
    // tam olmayan cihaz yine yazmaz (eksik parçadaki bağlantılar kalkmasın).
    void test_eksik_parcada_karisik_surumde_kelime_izi_gorunur()
    {
        const Kurulum k = kelimeKurulumu();
        SahteSayfa s;
        const QString alfa = katliAnahtar(u"Alfa"_s), gama = katliAnahtar(u"Gama"_s);
        KelimeAyari a;
        a.nesneler = {{alfa, u"nesne-alfa"_s}, {gama, u"nesne-gama"_s}};
        a.liste = {{gama, u"Gama"_s, u"nesne-gama"_s}, {alfa, u"Alfa"_s, u"nesne-alfa"_s}};
        QVERIFY(kelimeYaz(s, k, a));
        // Bir kelimenin kn'li parçası görünmüyor, öbürününki görünüyor.
        int bosaltilan = -1;
        for (int i = 1; i < EslemeKaydi::PARCA_SAYISI && bosaltilan < 0; ++i) {
            const QString p = s.ozellikler.value(EslemeKaydi::parcaAnahtari(i)).toString();
            if (p.contains(u"\"kn\""_s) && p.contains(alfa) && !p.contains(gama)) {
                s.ozellikler[EslemeKaydi::parcaAnahtari(i)] = QString();
                bosaltilan = i;
            }
        }
        if (bosaltilan < 0)
            QSKIP("alfa ile gama aynı parçada: karışık sürüm kurulamadı");
        // Baş parça s:1 (Aşama 1 yazıcısı).
        QJsonObject bas = QJsonDocument::fromJson(s.ozellikler.value(EslemeKaydi::parcaAnahtari(0)).toString().toUtf8()).object();
        bas[u"s"_s] = 1;
        s.ozellikler[EslemeKaydi::parcaAnahtari(0)] = QString::fromUtf8(QJsonDocument(bas).toJson(QJsonDocument::Compact));
        const EslemeKaydi okunan = s.kayit();
        QVERIFY(okunan.eksikParca);
        QCOMPARE(okunan.okunanSurum, 1);
        QVERIFY(!okunan.kelimeler.bos());
        const int islem = s.yamaSayisi + s.eklemeSayisi;
        const SayfaYazici::YerelDefter d = defteri(s);
        KelimeAyari b;
        b.liste = {{gama, u"Gama"_s, QString()}, {alfa, u"Alfa"_s, QString()}};
        int ertelendi = 0;
        IcerikKaynagi ic = kelimeIcerigi(k, b);
        ic.eksikKayitta = [&] { ++ertelendi; };
        QString h;
        QVERIFY(!SayfaYazici::sayfayiYaz(s, k.plan(), ic, {}, &h, INT_MAX, nullptr, &d));
        QCOMPARE(ertelendi, 1);
        QCOMPARE(s.yamaSayisi + s.eklemeSayisi, islem);
    }

    // M3 (Görev 6 denetimi): kitapta okunan bölümlerde `anlam`'lı parça ve kitapta bakış yoksa (eklenen kitaplar) kelime dizini
    // hiç kurulmaz: bağlantı işlevi boş, liste boş; dizin tamlığı yine durumdan.
    void test_kelime_verisi_anlamsiz_kitapta_dizin_kurulmaz()
    {
        QTemporaryDir dizin;
        const QString yol = dizin.filePath(u"kelam.sqlite"_s);
        using namespace kelam::sinama;
        TohumSozcuk t;
        t.tdvId = u"1"_s;
        t.gorunen = u"Hakikat"_s;
        t.ilkBakis = gun(2026, 3, 1);
        t.bakislar = {TohumBakis{u"çevre"_s, u"hakikat"_s, 0, 1, t.ilkBakis}};   // TOHUM_KITABI'nda
        QVERIFY(tohumla(yol, {t}));
        Depo depo(yol);
        QVERIFY(depo.ac());
        depo.durumYaz(KelimeYazici::durumAnahtari(u"hakikat"_s), u"n-hak"_s);
        depo.durumYaz(SayfaYazici::KELIME_AKTARIM_DURUM, u"bitti"_s);
        const Kurulum k = kelimeKurulumu();
        SayfaYazici::KitapVerisi bos;   // eklenen kitap: anlamlı parça yok, bakış yok
        bos.bolumler = {Kurulum().bolumler[0]};
        bos.kelimeSayisi = 9;
        QString hata;
        SayfaYazici::kelimeVerisiniDoldur(depo, u"eklenen:kitap"_s, &bos, &hata);
        QVERIFY(!bos.kelimeVerisiYok);
        QVERIFY(!bos.kelimeNesnesi);
        QVERIFY(bos.bakilanKelimeler.isEmpty());
        QVERIFY(bos.kelimeDizinTam);
        QCOMPARE(bos.kelimeSayisi, 0);   // dizin kurulmadı (M3): bakılan kelime yok
        SayfaYazici::KitapVerisi anlamli;   // anlamlı parçalı bölüm: dizin kurulur
        anlamli.bolumler = {k.bolumler[0]};
        SayfaYazici::kelimeVerisiniDoldur(depo, u"eklenen:kitap"_s, &anlamli, &hata);
        QVERIFY(anlamli.kelimeNesnesi);
        QCOMPARE(anlamli.kelimeNesnesi(u"hakikat"_s), u"n-hak"_s);
        SayfaYazici::KitapVerisi bakisli;   // bakışlı kitap: dizin kurulur (🔤)
        SayfaYazici::kelimeVerisiniDoldur(depo, TOHUM_KITABI, &bakisli, &hata);
        QCOMPARE(bakisli.bakilanKelimeler.size(), 1);
    }

    // M7 (A2-25): servisin kelime verisi Depo'dan: arşivli sayfa bağlanmaz, nesnesiz öğe boş nesneyle, sözlük hatası işaretli.
    void test_kelime_verisi_depodan()
    {
        QTemporaryDir dizin;
        const QString yol = dizin.filePath(u"kelam.sqlite"_s);
        using namespace kelam::sinama;
        const QString kitap = TOHUM_KITABI;
        auto sozcuk = [&](const QString& tdv, const QString& gorunen, qint64 tarih) {
            TohumSozcuk t;
            t.tdvId = tdv;
            t.gorunen = gorunen;
            t.ilkBakis = tarih;
            t.bakislar = {TohumBakis{u"çevre"_s, katliAnahtar(gorunen), 0, 1, tarih}};
            return t;
        };
        QVERIFY(tohumla(yol, {sozcuk(u"1"_s, u"Hakikat"_s, gun(2026, 3, 1)), sozcuk(u"2"_s, u"Rahmet"_s, gun(2026, 2, 1)),
                                sozcuk(u"3"_s, u"Şefkat"_s, gun(2026, 4, 1))}));
        Depo depo(yol);
        QVERIFY(depo.ac());
        const QString hak = katliAnahtar(u"Hakikat"_s), rah = katliAnahtar(u"Rahmet"_s), sef = katliAnahtar(u"Şefkat"_s);
        depo.durumYaz(KelimeYazici::durumAnahtari(hak), u"n-hak"_s);
        depo.durumYaz(KelimeYazici::durumAnahtari(sef), u"n-sef"_s);
        depo.durumYaz(KelimeYazici::durumAnahtari(sef) + u".arsiv"_s, u"1"_s);
        SayfaYazici::KitapVerisi v;
        QString hata;
        SayfaYazici::kelimeVerisiniDoldur(depo, kitap, &v, &hata);
        QVERIFY(!v.kelimeVerisiYok);
        QVERIFY(!v.kelimeDizinTam);
        QCOMPARE(v.bakilanKelimeler, (QList<BakilanKelime>{{rah, u"Rahmet"_s, QString()}, {hak, u"Hakikat"_s, u"n-hak"_s},
                                         {sef, u"Şefkat"_s, QString()}}));
        QVERIFY(v.kelimeNesnesi);
        QCOMPARE(v.kelimeNesnesi(hak), u"n-hak"_s);
        QCOMPARE(v.kelimeNesnesi(sef), QString());
        depo.durumYaz(SayfaYazici::KELIME_AKTARIM_DURUM, u"bitti"_s);
        SayfaYazici::KitapVerisi w;
        SayfaYazici::kelimeVerisiniDoldur(depo, kitap, &w, &hata);
        QVERIFY(w.kelimeDizinTam);
        // Sözlük okunamıyor (kayıt tablosu başka bağlantıdan bozuldu): işaret, öbür alanlar boş.
        {
            QSqlDatabase b = QSqlDatabase::addDatabase(u"QSQLITE"_s, u"bozucu"_s);
            b.setDatabaseName(yol);
            QVERIFY(b.open());
            QVERIFY(QSqlQuery(b).exec(u"ALTER TABLE kayit RENAME TO kayit_bozuk"_s));
            b.close();
        }
        QSqlDatabase::removeDatabase(u"bozucu"_s);
        SayfaYazici::KitapVerisi x;
        SayfaYazici::kelimeVerisiniDoldur(depo, kitap, &x, &hata);
        QVERIFY(x.kelimeVerisiYok);
        QVERIFY(!hata.isEmpty());
        QVERIFY(x.bakilanKelimeler.isEmpty());
        QVERIFY(!x.kelimeNesnesi);
        QVERIFY(!x.kelimeDizinTam);
    }

    void test_kayit_surumu_kelimeli()
    {
        QCOMPARE(ornekKayit().gerekliSurum(), 1);
        const EslemeKaydi k = kelimeliKayit();   // OrtakSenaryo.h (kayit.json da bundan)
        QCOMPARE(k.gerekliSurum(), 2);
        const QMap<QString, QString> p = k.parcalar();
        const QString bas = p.value(EslemeKaydi::parcaAnahtari(0));
        QVERIFY(bas.contains(u"\"s\":2"_s));
        QVERIFY(bas.contains(u"\"kl\":{"_s));
        // A2-26: kl.n baş parçada değil, anahtar özetiyle bir parçada ("kn").
        QVERIFY(!bas.contains(u"nesne-1"_s));
        QString knParcasi;
        for (auto it = p.cbegin(); it != p.cend(); ++it)
            if (it.value().contains(u"\"kn\":{\"hakikat\":\"nesne-1\"}"_s)) knParcasi = it.key();
        QVERIFY(!knParcasi.isEmpty());
        QJsonObject oz;
        for (auto it = p.cbegin(); it != p.cend(); ++it) oz.insert(it.key(), it.value());
        const EslemeKaydi c = EslemeKaydi::parcalardan(oz);
        QVERIFY(!c.bozuk);
        QVERIFY(c == k);
        QCOMPARE(c.kelimeler, k.kelimeler);
        QVERIFY(EslemeKaydi::coz(k.yaz()) == k);
        QVERIFY(c.kimlikler().contains(u"kb"_s) && c.kimlikler().contains(u"kl2"_s));
        QVERIFY(c.tasimaGirdisi().okurBloklari.contains(u"kl1"_s));
        // Biçimi bozuk "kl" kaydı bozar.
        QJsonObject bozuk = oz;
        bozuk[knParcasi] = oz.value(knParcasi).toString().replace(u"\"nesne-1\""_s, u"5"_s);
        QVERIFY(EslemeKaydi::parcalardan(bozuk).bozuk);
        bozuk[knParcasi] = oz.value(knParcasi).toString().replace(u"\"kn\":{\"hakikat\":\"nesne-1\"}"_s, u"\"kn\":[]"_s);
        QVERIFY(EslemeKaydi::parcalardan(bozuk).bozuk);
        // Eski biçim (Görev 6 ilk turu: kl.n baş parçada) okunur.
        QCOMPARE(EslemeKaydi::parcalardan(eskiBicim(k)), k);
        // Kelimesiz kitapta kayıt kelime alanlarından etkilenmez (A1 fikstürü: anytype_ortak_yazmaz bayt bayt denetler).
        const Kurulum kur;
        SahteSayfa s1, s2;
        QVERIFY(kelimeYaz(s1, kur, {}));
        KelimeAyari bos;
        bos.tam = true;
        QVERIFY(kelimeYaz(s2, kur, bos));
        QCOMPARE(s2.ozellikler, s1.ozellikler);
        QVERIFY(!s1.ozellikler.value(EslemeKaydi::parcaAnahtari(0)).toString().contains(u"\"kl\""_s));
        QVERIFY(s1.ozellikler.value(EslemeKaydi::parcaAnahtari(0)).toString().contains(u"\"s\":1"_s));
    }

    // A2-26: kl.n anahtar özetiyle parçalara dağılır; yeni bağlantı yalnız kendi parçasını (boşsa bir de baş parçanın
    // dolu listesini) yazdırır. Eski biçim ilk yazımda yeni biçime taşınır.
    void test_kelime_nesneleri_parcalarda()
    {
        const EslemeKaydi k = cokNesneliKayit();   // OrtakSenaryo.h (kayit.json da bundan)
        const QMap<QString, QString> p = k.parcalar();
        QJsonObject oz;
        for (auto it = p.cbegin(); it != p.cend(); ++it) oz.insert(it.key(), it.value());
        QCOMPARE(EslemeKaydi::parcalardan(oz), k);
        QVERIFY(!p.value(EslemeKaydi::parcaAnahtari(0)).contains(u"nesne-"_s));
        QVERIFY(EslemeKaydi::coz(k.yaz()) == k);
        for (int i = 0; i < 10; ++i) {
            EslemeKaydi k2 = k;
            k2.kelimeler.nesneler.insert(u"yeni%1"_s.arg(i), u"n-yeni"_s);
            const QJsonObject d = k2.degisenParcalar(oz);
            QStringList parca = d.keys();
            parca.removeAll(EslemeKaydi::parcaAnahtari(0));
            QCOMPARE(parca.size(), 1);
            const bool bostu = oz.value(parca[0]).toString().isEmpty();
            QCOMPARE(d.contains(EslemeKaydi::parcaAnahtari(0)), bostu);
        }
        // Sayfada: eski biçimdeki kayıt ilk yazımda taşınır, bağlantılar kalır, sonra işlem yok.
        const Kurulum kur = kelimeKurulumu();
        SahteSayfa s;
        const QString alfa = katliAnahtar(u"Alfa"_s);
        KelimeAyari a;
        a.nesneler = {{alfa, u"nesne-alfa"_s}};
        a.liste = {{alfa, u"Alfa"_s, u"nesne-alfa"_s}};
        QVERIFY(kelimeYaz(s, kur, a));
        const EslemeKaydi yeni = s.kayit();
        const QJsonObject eski = eskiBicim(yeni);
        for (auto it = eski.begin(); it != eski.end(); ++it) s.ozellikler.insert(it.key(), it.value());
        QVERIFY(s.ozellikler.value(EslemeKaydi::parcaAnahtari(0)).toString().contains(u"nesne-alfa"_s));
        QCOMPARE(s.kayit(), yeni);
        KelimeAyari b;   // aktarımı süren ikinci cihaz da taşır
        b.liste = {{alfa, u"Alfa"_s, QString()}};
        QVERIFY(kelimeHesapla(s, kur, b).islemler.isEmpty());
        QVERIFY(kelimeYaz(s, kur, b));
        QVERIFY(!s.ozellikler.value(EslemeKaydi::parcaAnahtari(0)).toString().contains(u"nesne-alfa"_s));
        QCOMPARE(s.kayit(), yeni);
        QVERIFY(kelimeHesapla(s, kur, a).islemler.isEmpty());
    }

    // K19: yayılım adayı okunan ∪ sayfadaki bölümler; bakışın kitabı da (🔤).
    void test_yayilim_kitaplari()
    {
        QTemporaryDir dizin;
        Depo depo(dizin.filePath(u"kelam.sqlite"_s));
        QVERIFY(depo.ac());
        const QString A = u"kitap:a"_s, B = u"kitap:b"_s, C = u"kitap:c"_s, D = u"kitap:d"_s;
        for (const QString& x : {A, B, D}) depo.durumYaz(u"anytype.sayfa."_s + x, u"sayfa-"_s + x);
        const QString hlc = u"1765000000000-0000-sinama"_s;
        auto oku = [&](const QString& kitap, int b) {
            depo.yerelYaz(okunan_bolum::NS, okunan_bolum::anahtar(kitap, b),
                QJsonObject{{u"bookId"_s, kitap}, {u"bolum"_s, b}, {u"ilk"_s, 1.0}, {u"son"_s, 2.0}}, hlc);
        };
        oku(A, 3);
        oku(B, 1);
        defter_kaydi::sayfadakileriYaz(depo, B, {2});
        QCOMPARE(defter_kaydi::sayfadakiler(depo, B), QSet<int>{2});
        QCOMPARE(defter_kaydi::sayfadakiler(depo, A), QSet<int>());
        // "hakikat" A:3, B:5, C:1 (C'nin sayfası yok); yazılış "hakiki" B:7.
        const auto gecti = [&](const QString& y) -> QList<KitapBolumu> {
            if (y == u"hakikat"_s) return {{A, 3}, {B, 5}, {C, 1}};
            if (y == u"hakiki"_s) return {{B, 7}};
            return {};
        };
        const QSet<QString> yazilislar{u"hakikat"_s, u"hakiki"_s};
        QCOMPARE(kayitli::kelimeYayilimi(depo, yazilislar, gecti, {}), QStringList{A});
        // Bakışın kitabı da (sayfası olan; C'nin yok), tekil.
        QCOMPARE(kayitli::kelimeYayilimi(depo, yazilislar, gecti, {D, C, A, D}), (QStringList{A, D}));
        // Sayfadaki bölüm de aday (başka cihazda okunmuş).
        defter_kaydi::sayfadakileriYaz(depo, B, {2, 7});
        QCOMPARE(kayitli::kelimeYayilimi(depo, yazilislar, gecti, {}), (QStringList{A, B}));
        // Sayfası boşaltılmış kitap aday değil.
        depo.durumYaz(u"anytype.sayfa."_s + A, u""_s);
        QCOMPARE(kayitli::kelimeYayilimi(depo, yazilislar, gecti, {}), QStringList{B});
    }

    // kitapVerisi okuma alanlarını Depo'dan doldurur (okuma_kaydi, okunan_bolum, kitap durumu; başka kitabın, silinmiş ve bozuk
    // kayıtların verisi girmez); kitapOkumasi onları kayıttaki katkı ve bitirmelerle birleştirir (Görev 5).
    void test_kitap_verisi_okuma_alanlari()
    {
        sinama::kulliyatGerek();
        QTemporaryDir dizin;
        Depo depo(dizin.filePath(u"kelam.sqlite"_s));
        QVERIFY(depo.ac());
        Kulliyat kulliyat(Kaynaklar::herkulKoku());
        const QString kitap = u"herkul:risale:sozler"_s, baska = u"herkul:risale:mektubat"_s;
        const QString hlc = u"1765000000000-0000-sinama"_s;
        const auto okuma = [&](const QString& k, const QString& gun, qint64 bas, int dk, int b0, int b1) {
            depo.yerelYaz(u"okuma_kaydi"_s, k + u':' + gun + u":cihaz-a"_s,
                QJsonObject{{u"duration"_s, double(dk * DAKIKA)}, {u"startTime"_s, double(bas)}, {u"startChapter"_s, b0},
                    {u"endTime"_s, double(bas + dk * DAKIKA)}, {u"endChapter"_s, b1}},
                hlc);
        };
        const auto okundu = [&](const QString& k, int bolum, qint64 ilk, qint64 son) {
            depo.yerelYaz(okunan_bolum::NS, okunan_bolum::anahtar(k, bolum),
                QJsonObject{{u"bookId"_s, k}, {u"bolum"_s, bolum}, {u"ilk"_s, double(ilk)}, {u"son"_s, double(son)}}, hlc);
        };
        const qint64 bas = an(2026, 12, 14, 9, 30), son = an(2026, 12, 15, 20, 10);
        okuma(kitap, u"2026-12-14"_s, bas, 25, 0, 1);
        okuma(kitap, u"2026-12-15"_s, an(2026, 12, 15, 20, 0), 10, 1, 1);
        okuma(baska, u"2026-12-14"_s, bas, 99, 0, 0);
        okuma(kitap, u"2026-12-16"_s, an(2026, 12, 16, 8, 0), 30, 1, 1);
        depo.yerelSil(u"okuma_kaydi"_s, kitap + u":2026-12-16:cihaz-a"_s, u"1765000000001-0000-sinama"_s);
        okundu(kitap, 0, bas, bas + 10 * DAKIKA);
        okundu(kitap, 1, bas + 10 * DAKIKA, son);
        okundu(baska, 5, 1, 2);
        okundu(kitap, 2, 1, 2);
        depo.yerelSil(okunan_bolum::NS, okunan_bolum::anahtar(kitap, 2), u"1765000000001-0000-sinama"_s);
        depo.yerelYaz(okunan_bolum::NS, kitap + u":bozuk"_s, QJsonObject{{u"bookId"_s, kitap}, {u"bolum"_s, u"3"_s}, {u"ilk"_s, 1.0}, {u"son"_s, 2.0}}, hlc);
        depo.yerelYaz(u"kitap"_s, kitap,
            QJsonObject{{u"readingProgress"_s, 0.42}, {u"locatorJson"_s, QJsonValue::Null}, {u"lastReadTime"_s, double(son)},
                {u"isFavorite"_s, true}, {u"rafta"_s, true}},
            hlc);
        depo.yerelYaz(u"kitap"_s, baska, QJsonObject{{u"readingProgress"_s, 0.9}, {u"isFavorite"_s, false}}, hlc);
        QString hata;
        const auto v = SayfaYazici::kitapVerisi(depo, kulliyat, kitap, &hata);
        QVERIFY2(v, qPrintable(hata));
        QCOMPARE(v->yerelKatkilar.keys(), (QStringList{u"2026-12-14"_s, u"2026-12-15"_s}));
        QCOMPARE(v->yerelKatkilar[u"2026-12-14"_s].keys(), QStringList{cihazA()});
        QCOMPARE(v->yerelKatkilar[u"2026-12-14"_s][cihazA()], katki(bas, 25, 0, 1));
        QList<OkunanBolumKaydi> okunan = v->okunanKayitlari;
        std::sort(okunan.begin(), okunan.end(), [](const OkunanBolumKaydi& a, const OkunanBolumKaydi& b) { return a.bolum < b.bolum; });
        QCOMPARE(okunan.size(), 2);
        QCOMPARE(okunan[0].bolum, 0);
        QCOMPARE(okunan[0].ilk, bas);
        QCOMPARE(okunan[0].son, bas + 10 * DAKIKA);
        QCOMPARE(okunan[1].bolum, 1);
        QCOMPARE(okunan[1].son, son);
        QCOMPARE(v->durum.ilerleme, 0.42);
        QCOMPARE(v->durum.sonOkuma, son);
        QVERIFY(v->durum.favori);
        QVERIFY(!v->durumYazilir);   // servis kurar (okuma şeması hazırsa)
        QCOMPARE(v->kelimeSayisi, 0);

        // kitapOkumasi: yerel katkı + kayıttaki (öbür cihazın) katkı; kayıttaki bitirme ve önceki değerler taban.
        EslemeKaydi kayit;
        const GunKatkisi obur = katki(an(2026, 12, 14, 22, 0), 10, 1, 3);
        kayit.gunluk.aylar[u"2026-12"_s].katkilar[u"14"_s][cihazB()] = obur;
        const QList<Bitirme> bitirmeler{{an(2026, 11, 1, 12, 0), 5}};
        kayit.bitirmeler = bitirmeler;
        kayit.ozellikler[u"okur_baslama"_s] = u"2026-10-01T00:00:00Z"_s;
        SayfaYazici::KitapVerisi veri = *v;
        veri.kelimeSayisi = 7;
        const QTimeZone dilim("Europe/Istanbul");
        KitapOkumasi o = SayfaYazici::kitapOkumasi(veri, kayit, dilim);
        QVERIFY(!o.ozellikler.contains(u"okur_durum"_s));   // durumYazilir = false
        QCOMPARE(o.ozellikler.value(u"okur_ilerleme"_s).toInt(), 42);
        QCOMPARE(o.ozellikler.value(u"okur_favori"_s).toBool(), true);
        QCOMPARE(o.ozellikler.value(u"okur_baslama"_s).toString(), u"2026-10-01T00:00:00Z"_s);
        QCOMPARE(o.ozellikler.value(u"okur_son_okuma"_s).toString(), u"2026-12-15T17:10:00Z"_s);
        QCOMPARE(o.ozellikler.value(u"okur_okuma_sayisi"_s).toInt(), 1);
        QCOMPARE(o.ozellikler.value(u"okur_kelime_sayisi"_s).toInt(), 7);
        QCOMPARE(o.ozellikler.value(u"okur_not_sayisi"_s).toInt(), 0);
        QCOMPARE(o.bitirmeler, bitirmeler);
        QCOMPARE(o.katkilar.value(u"2026-12-14"_s).value(cihazB()), obur);
        QCOMPARE(o.katkilar.value(u"2026-12-14"_s).value(cihazA()), katki(bas, 25, 0, 1));
        QVERIFY(!o.aylar.isEmpty());
        QCOMPARE(o.aylar.last().ay, u"2026-12"_s);
        QCOMPARE(o.aylar.last().satirlar.size(), 2);
        QVERIFY2(o.aylar.last().satirlar.first().startsWith(u"14 Ara 2026 · 35 dk · "_s), qPrintable(o.aylar.last().satirlar.first()));
        QVERIFY(o.aylar.last().satirlar.last().startsWith(u"15 Ara 2026 · 10 dk · "_s));
        QCOMPARE(o.aylar.first().ay, u"2026-11"_s);   // kayıttaki bitirmenin günü
        // Okuma şeması hazır: Durum da; sözlük okunamadıysa kelime sayısı yok.
        veri.durumYazilir = true;
        veri.kelimeVerisiYok = true;
        o = SayfaYazici::kitapOkumasi(veri, kayit, dilim);
        // Kayıttaki bitirmeden sonra yalnız ilk kez okunan bölümler var (A3-6): Durum "Bitti" kalır; bitirme yoksa "Okunuyor".
        QCOMPARE(o.ozellikler.value(u"okur_durum"_s).toString(), u"Bitti"_s);
        QVERIFY(!o.ozellikler.contains(u"okur_kelime_sayisi"_s));
        QCOMPARE(SayfaYazici::kitapOkumasi(veri, EslemeKaydi(), dilim).ozellikler.value(u"okur_durum"_s).toString(), u"Okunuyor"_s);
        // Saat dilimi satırın gününü belirler: 14 Ara 22:00 TSİ = 15 Ara 04:00 (UTC+9) → kayıttaki günün anahtarı değişmez
        // (anahtar katkıyı yazan cihazın günüdür), bitirmenin günü dilimle hesaplanır.
        QCOMPARE(SayfaYazici::kitapOkumasi(veri, kayit, QTimeZone("Asia/Tokyo")).aylar.last().ay, u"2026-12"_s);
    }

    void test_yazim_izni_yoksa_yazmaz()
    {
        Kurulum k;
        SahteSayfa s;
        QString hata;
        QVERIFY(!SayfaYazici::sayfayiYaz(s, k.plan(), k.icerik(), [] { return false; }, &hata));
        QVERIFY(!hata.isEmpty());
        QCOMPARE(s.yamaSayisi + s.eklemeSayisi, 0);
        QVERIFY(s.d.isEmpty());
    }

    // ================================================================== Okuma günlüğü ve özellikler (Aşama 3 Görev 5)

    // İlk yazım: 📖 başlığı ve ay blokları son plan bölümünün ardında. Art arda ikinci yazım işlem göndermez (Ç5/I1); okuma
    // verisi olmayan (Aşama 1/2) yazım da günlüğe dokunmaz, kayıttan düşürmez.
    void test_gunluk_ilk_yazim()
    {
        Kurulum k = gunlukKurulumu();
        ocak3Ekle(&k);
        SahteSayfa s;
        QVERIFY(yaz(s, k));
        const QStringList d = s.duzen();
        QCOMPARE(d.mid(d.size() - 3), (QStringList{gunlukBasligi(), ayBlogu({ARALIK_14}), ayBlogu({OCAK_3})}));
        const QJsonArray bloklar = s.bloklarListesi();
        const EslemeKaydi kayit = s.kayit();
        QCOMPARE(kayit.gerekliSurum(), 3);
        QVERIFY(!kayit.eksikParca && !kayit.gunlukEksik());
        QCOMPARE(kayit.gunluk.baslik, bloklar[bloklar.size() - 3].toObject().value(u"id"_s).toString());
        QCOMPARE(kayit.gunluk.aylar.keys(), (QStringList{u"2026-12"_s, u"2027-01"_s}));
        QCOMPARE(kayit.gunluk.aylar[u"2026-12"_s].blok, bloklar[bloklar.size() - 2].toObject().value(u"id"_s).toString());
        QCOMPARE(kayit.gunluk.aylar[u"2027-01"_s].blok, bloklar[bloklar.size() - 1].toObject().value(u"id"_s).toString());
        QVERIFY(!kayit.gunluk.baslikUretim.isEmpty() && !kayit.gunluk.baslikMetin.isEmpty());
        for (const auto& a : kayit.gunluk.aylar) QVERIFY(!a.uretimOzet.isEmpty() && !a.metinOzet.isEmpty());
        QCOMPARE(kayit.katkilar(), k.okuma->yerelKatkilar);
        QVERIFY(kayit.kimlikler().contains(kayit.gunluk.baslik) && kayit.kimlikler().contains(kayit.gunluk.aylar[u"2027-01"_s].blok));
        // İkinci yazım: işlem yok, kayıt aynı.
        const SayfaYazimi y = hesapla(s, k);
        QVERIFY2(y.islemler.isEmpty(), qPrintable(islemTurleri(y.islemler).join(u',')));
        QCOMPARE(y.yeniKayit.yaz(), kayit.yaz());
        const int once = s.yamaSayisi + s.eklemeSayisi;
        const QJsonObject ozellikler = s.ozellikler;
        QVERIFY(yaz(s, k));
        QCOMPARE(s.yamaSayisi + s.eklemeSayisi, once);
        QCOMPARE(s.duzen(), d);
        // Okuma verisi olmayan yazım (Aşama 1/2 yolu): günlük yerinde, kayıtta; işlem yok.
        Kurulum eski = k;
        eski.okuma.reset();
        QVERIFY(hesapla(s, eski).islemler.isEmpty());
        QVERIFY(yaz(s, eski));
        QCOMPARE(s.yamaSayisi + s.eklemeSayisi, once);
        QCOMPARE(s.ozellikler, ozellikler);
        QCOMPARE(s.kayit().yaz(), kayit.yaz());
        QVERIFY(yaz(s, k));
        QCOMPARE(s.yamaSayisi + s.eklemeSayisi, once);
    }

    // 🔤 listesi varsa günlük onun hemen önündedir: hangisi önce yazılırsa yazılsın.
    void test_gunluk_kelime_listesinin_onunde()
    {
        Kurulum k = gunlukKurulumu();
        KelimeAyari a;
        a.tam = true;
        a.liste = {{u"alfa"_s, u"Alfa"_s, u"nesne-alfa"_s}};
        const QStringList son{gunlukBasligi(), ayBlogu({ARALIK_14}), u"0|heading_3|"_s + kacis(SayfaYazici::KELIME_BASLIGI),
            u"0|paragraph|"_s + nesneBaglantisi(u"Alfa"_s, u"nesne-alfa"_s)};
        {   // ikisi birlikte
            SahteSayfa s;
            QVERIFY(kelimeYaz(s, k, a));
            QCOMPARE(s.duzen().mid(s.duzen().size() - 4), son);
            const int once = s.yamaSayisi + s.eklemeSayisi;
            QVERIFY(kelimeYaz(s, k, a));
            QCOMPARE(s.yamaSayisi + s.eklemeSayisi, once);
        }
        {   // önce 🔤 (günlüksüz sürüm), sonra günlük: 🔤'nın önüne girer, 🔤 taşınmaz
            Kurulum eski = k;
            eski.okuma.reset();
            SahteSayfa s;
            QVERIFY(kelimeYaz(s, eski, a));
            const EslemeKaydi once = s.kayit();
            const SayfaYazimi y = kelimeHesapla(s, k, a);
            QCOMPARE(blokIslemleri(y.islemler), QStringList{u"insert_blocks"_s});
            QVERIFY(kelimeYaz(s, k, a));
            QCOMPARE(s.duzen().mid(s.duzen().size() - 4), son);
            QCOMPARE(s.kayit().kelimeler.baslik, once.kelimeler.baslik);
        }
        {   // önce günlük, sonra 🔤: günlüğün ardına
            SahteSayfa s;
            QVERIFY(kelimeYaz(s, k, KelimeAyari{}));
            const QString baslik = s.kayit().gunluk.baslik;
            QVERIFY(kelimeYaz(s, k, a));
            QCOMPARE(s.duzen().mid(s.duzen().size() - 4), son);
            QCOMPARE(s.kayit().gunluk.baslik, baslik);
            QCOMPARE(islemSayisi(s.yamalar, u"move_block"_s), 0);
        }
    }

    // Yeni gün: yalnız o ayın bloğu güncellenir.
    void test_yeni_gun_yalniz_ay_blogu_guncellenir()
    {
        Kurulum k = gunlukKurulumu();
        ocak3Ekle(&k);
        SahteSayfa s;
        QVERIFY(yaz(s, k));
        const EslemeKaydi once = s.kayit();
        aralik15Ekle(&k);
        const SayfaYazimi y = hesapla(s, k);
        QCOMPARE(blokIslemleri(y.islemler), QStringList{u"update_block"_s});
        QCOMPARE(guncellenenler(y.islemler), QSet<QString>{once.gunluk.aylar[u"2026-12"_s].blok});
        QVERIFY(yaz(s, k));
        const QStringList d = s.duzen();
        QCOMPARE(d.mid(d.size() - 3), (QStringList{gunlukBasligi(), ayBlogu({ARALIK_14, ARALIK_15}), ayBlogu({OCAK_3})}));
        QCOMPARE(s.kayit().gunluk.aylar[u"2026-12"_s].blok, once.gunluk.aylar[u"2026-12"_s].blok);
        QCOMPARE(s.kayit().gunluk.aylar[u"2027-01"_s].metinOzet, once.gunluk.aylar[u"2027-01"_s].metinOzet);
        QVERIFY(hesapla(s, k).islemler.isEmpty());
    }

    // Yeni ay: bir önceki ayın bloğunun ardına; öncesi yoksa başlığın ardına. Var olanlara dokunulmaz, taşıma yok.
    void test_yeni_ay_yeni_blok()
    {
        Kurulum k = gunlukKurulumu();
        SahteSayfa s;
        QVERIFY(yaz(s, k));
        const EslemeKaydi once = s.kayit();
        ocak3Ekle(&k);
        SayfaYazimi y = hesapla(s, k);
        QCOMPARE(blokIslemleri(y.islemler), QStringList{u"insert_blocks"_s});
        QCOMPARE(eklemeIslemi(y.islemler).value(u"after"_s).toString(), once.gunluk.aylar[u"2026-12"_s].blok);
        QVERIFY(yaz(s, k));
        QCOMPARE(s.duzen().mid(s.duzen().size() - 3), (QStringList{gunlukBasligi(), ayBlogu({ARALIK_14}), ayBlogu({OCAK_3})}));
        // Önceki bir ay (başka cihazın eski okuması eşitlendi): başlığın ardına.
        k.okuma->yerelKatkilar[u"2026-11-30"_s][cihazB()] = katki(an(2026, 11, 30, 8, 0), 5, 0, 0);
        y = hesapla(s, k);
        QCOMPARE(blokIslemleri(y.islemler), QStringList{u"insert_blocks"_s});
        QCOMPARE(eklemeIslemi(y.islemler).value(u"after"_s).toString(), once.gunluk.baslik);
        QVERIFY(yaz(s, k));
        QCOMPARE(s.duzen().mid(s.duzen().size() - 4),
            (QStringList{gunlukBasligi(), ayBlogu({u"30 Kas 2026 · 5 dk · 1. Bölüm"_s}), ayBlogu({ARALIK_14}), ayBlogu({OCAK_3})}));
        QCOMPARE(s.kayit().gunluk.baslik, once.gunluk.baslik);
        QCOMPARE(s.kayit().gunluk.aylar[u"2026-12"_s].blok, once.gunluk.aylar[u"2026-12"_s].blok);
        QCOMPARE(islemSayisi(s.yamalar, u"move_block"_s) + islemSayisi(s.yamalar, u"delete_block"_s), 0);
        QCOMPARE(s.duzen(), temizDuzen(k));
        QVERIFY(hesapla(s, k).islemler.isEmpty());
    }

    // Yeni okunan bölüm günlüğün önüne girer; günlük taşınmaz.
    void test_yeni_bolum_gunlugun_onune_girer()
    {
        Kurulum k = gunlukKurulumu();
        SahteSayfa s;
        QVERIFY(yaz(s, k));
        const EslemeKaydi once = s.kayit();
        k.okunan << 2;
        k.notEkle(u"n2"_s, 3, u"Zeta iki."_s, u"Son bölümün notu"_s, 200);
        QVERIFY(yaz(s, k));
        QCOMPARE(s.duzen(), temizDuzen(k));
        QCOMPARE(s.duzen().mid(s.duzen().size() - 2), (QStringList{gunlukBasligi(), ayBlogu({ARALIK_14})}));
        QCOMPARE(s.kayit().gunluk.baslik, once.gunluk.baslik);
        QCOMPARE(s.kayit().gunluk.aylar[u"2026-12"_s].blok, once.gunluk.aylar[u"2026-12"_s].blok);
        // Plan değişti (bölümler yeniden bölündü): kitap metni blokları taşınır, "okunmadı" etiketi silinir; günlük blokları değil.
        const QStringList dokunulan = tasinanVeSilinenler(s.yamalar);
        QVERIFY(!dokunulan.isEmpty());
        QVERIFY2(!dokunulan.contains(once.gunluk.baslik) && !dokunulan.contains(once.gunluk.aylar[u"2026-12"_s].blok),
            qPrintable(dokunulan.join(u',')));
        QVERIFY(hesapla(s, k).islemler.isEmpty());
    }

    // Satırı olmayan günlük: başlık da yok. Eşiğin altındaki günün katkısı yine kayıtta durur (öbür cihazınkiyle toplanır).
    void test_gunluk_bossa_baslik_yok()
    {
        Kurulum k;
        k.okuma.emplace();
        SahteSayfa s;
        QVERIFY(yaz(s, k));
        QCOMPARE(gunlukBasligiSayisi(s), 0);
        QCOMPARE(s.duzen(), [] { Kurulum e; return temizDuzen(e); }());
        QCOMPARE(s.kayit().gerekliSurum(), 1);
        QVERIFY(hesapla(s, k).islemler.isEmpty());
        k.okuma->yerelKatkilar[u"2026-12-14"_s][cihazA()] = katki(an(2026, 12, 14, 9, 30), 0, 0, 0);
        k.okuma->yerelKatkilar[u"2026-12-14"_s][cihazA()].sure = 40'000;   // eşik 60 sn
        QVERIFY(yaz(s, k));
        QCOMPARE(gunlukBasligiSayisi(s), 0);
        QCOMPARE(s.kayit().katkilar(), k.okuma->yerelKatkilar);
        QVERIFY(s.kayit().gunluk.baslik.isEmpty() && s.kayit().gunluk.aylar[u"2026-12"_s].blok.isEmpty());
        QVERIFY(hesapla(s, k).islemler.isEmpty());
        // Öbür cihazın 30 saniyesi gelince gün eşiği geçer: başlık ve ay yazılır.
        k.okuma->yerelKatkilar[u"2026-12-14"_s][cihazB()] = katki(an(2026, 12, 14, 22, 0), 0, 1, 1);
        k.okuma->yerelKatkilar[u"2026-12-14"_s][cihazB()].sure = 30'000;
        QVERIFY(yaz(s, k));
        QCOMPARE(s.duzen().mid(s.duzen().size() - 2),
            (QStringList{gunlukBasligi(), ayBlogu({u"14 Ara 2026 · 1 dk · 1. Bölüm → 2. Bölüm"_s})}));
    }

    // Anytype'ta elle değiştirilen başlık ve ay bloğu aslına döner (R14).
    void test_elle_degisen_gunluk_aslina_doner()
    {
        Kurulum k = gunlukKurulumu();
        SahteSayfa s;
        QVERIFY(yaz(s, k));
        const EslemeKaydi once = s.kayit();
        const QString ay = once.gunluk.aylar[u"2026-12"_s].blok;
        QVERIFY(kullanici(s, metinYap(ay, u"bozdum"_s)));
        QVERIFY(kullanici(s, metinYap(once.gunluk.baslik, u"Günlüğüm"_s)));
        const SayfaYazimi y = hesapla(s, k);
        QCOMPARE(guncellenenler(y.islemler), (QSet<QString>{ay, once.gunluk.baslik}));
        QCOMPARE(blokIslemleri(y.islemler).size(), 2);
        QVERIFY(yaz(s, k));
        QCOMPARE(s.duzen().mid(s.duzen().size() - 2), (QStringList{gunlukBasligi(), ayBlogu({ARALIK_14})}));
        QVERIFY(hesapla(s, k).islemler.isEmpty());
    }

    // Kayıtta olup sayfada olmayan başlık ya da ay bloğu yeniden eklenir: ay başlığın ardına, başlık ilk ayın önüne; hepsi
    // silinmişse ilk yazımdaki yere.
    void test_silinen_ay_blogu_yeniden_yazilir()
    {
        Kurulum k = gunlukKurulumu();
        ocak3Ekle(&k);
        SahteSayfa s;
        QVERIFY(yaz(s, k));
        const QStringList d = s.duzen();
        EslemeKaydi once = s.kayit();
        QVERIFY(kullanici(s, sil(once.gunluk.aylar[u"2026-12"_s].blok)));
        SayfaYazimi y = hesapla(s, k);
        QCOMPARE(blokIslemleri(y.islemler), QStringList{u"insert_blocks"_s});
        QCOMPARE(eklemeIslemi(y.islemler).value(u"after"_s).toString(), once.gunluk.baslik);
        QVERIFY(yaz(s, k));
        QCOMPARE(s.duzen(), d);
        QVERIFY(s.kayit().gunluk.aylar[u"2026-12"_s].blok != once.gunluk.aylar[u"2026-12"_s].blok);
        QCOMPARE(s.kayit().gunluk.aylar[u"2027-01"_s].blok, once.gunluk.aylar[u"2027-01"_s].blok);
        once = s.kayit();
        QVERIFY(kullanici(s, sil(once.gunluk.baslik)));
        y = hesapla(s, k);
        QCOMPARE(blokIslemleri(y.islemler), QStringList{u"insert_blocks"_s});
        QCOMPARE(eklemeIslemi(y.islemler).value(u"before"_s).toString(), once.gunluk.aylar[u"2026-12"_s].blok);
        QVERIFY(yaz(s, k));
        QCOMPARE(s.duzen(), d);
        once = s.kayit();
        for (const QString& id : {once.gunluk.baslik, once.gunluk.aylar[u"2026-12"_s].blok, once.gunluk.aylar[u"2027-01"_s].blok})
            QVERIFY(kullanici(s, sil(id)));
        QVERIFY(yaz(s, k));
        QCOMPARE(s.duzen(), d);
        QCOMPARE(gunlukBasligiSayisi(s), 1);
        QVERIFY(hesapla(s, k).islemler.isEmpty());
    }

    // Kullanıcının günlüğün içine/arasına yazdığı bloklar işlem almaz; yeni gün ve yeni ay yine doğru yere.
    void test_gunluk_arasindaki_kullanici_blogu_korunur()
    {
        Kurulum k = gunlukKurulumu();
        SahteSayfa s;
        QVERIFY(yaz(s, k));
        const EslemeKaydi once = s.kayit();
        const QString aralik = once.gunluk.aylar[u"2026-12"_s].blok;
        const QString ara = s.kullaniciEkle(QJsonObject{{u"after"_s, once.gunluk.baslik}}, u"Araya yazdım"_s);
        const QString ic = s.kullaniciEkle(QJsonObject{{u"inside"_s, aralik}, {u"position"_s, u"last"_s}}, u"Ayın altına yazdım"_s);
        const QString sonra = s.kullaniciEkle(QJsonObject{{u"after"_s, aralik}}, u"Ardına yazdım"_s);
        QVERIFY(!ara.isEmpty() && !ic.isEmpty() && !sonra.isEmpty());
        QVERIFY2(hesapla(s, k).islemler.isEmpty(), qPrintable(islemTurleri(hesapla(s, k).islemler).join(u',')));
        aralik15Ekle(&k);
        ocak3Ekle(&k);
        k.okunan << 2;
        const SayfaYazimi y = hesapla(s, k);
        for (const QString& id : {ara, ic, sonra}) {
            QVERIFY(!dokunur(y.islemler, id));
            for (const QJsonObject& o : y.islemler) QVERIFY(o.value(u"id"_s).toString() != id);   // taşıma da yok
        }
        QVERIFY(yaz(s, k));
        const QStringList d = s.duzen();
        QCOMPARE(d.mid(d.size() - 6),
            (QStringList{gunlukBasligi(), u"0|paragraph|Araya yazdım"_s, ayBlogu({ARALIK_14, ARALIK_15}),
                u"1|paragraph|Ayın altına yazdım"_s, ayBlogu({OCAK_3}), u"0|paragraph|Ardına yazdım"_s}));
        QVERIFY(d.indexOf(u"0|toggle|"_s + kacis(u"3. Bölüm"_s)) >= 0 || d.join(u'\n').contains(u"Epsilon bir."_s));
        QVERIFY(d.join(u'\n').indexOf(u"Epsilon bir."_s) < d.join(u'\n').indexOf(kacis(SayfaYazici::GUNLUK_BASLIGI)));
        const QStringList dokunulan = tasinanVeSilinenler(s.yamalar);   // plan değişti: yalnız kitap metni ve etiket
        for (const QString& id : {ara, ic, sonra, once.gunluk.baslik, aralik})
            QVERIFY2(!dokunulan.contains(id), qPrintable(dokunulan.join(u',')));
        QCOMPARE(s.kayit().gunluk.aylar[u"2026-12"_s].blok, aralik);
        QVERIFY(hesapla(s, k).islemler.isEmpty());
    }

    // Kullanıcının başka yere taşıdığı 📖'nın yeri düzeltilmez; yeni bölüm ve yeni 🔤 kendi yerlerine girer.
    void test_tasinmis_gunlugun_yeri_duzeltilmez()
    {
        Kurulum k = gunlukKurulumu();
        SahteSayfa s;
        QVERIFY(yaz(s, k));
        const EslemeKaydi once = s.kayit();
        const QString aralik = once.gunluk.aylar[u"2026-12"_s].blok;
        QVERIFY(kullanici(s, tasi(once.gunluk.baslik, {{u"position"_s, u"first"_s}})));
        QVERIFY(kullanici(s, tasi(aralik, {{u"after"_s, once.gunluk.baslik}})));
        QVERIFY2(hesapla(s, k).islemler.isEmpty(), qPrintable(islemTurleri(hesapla(s, k).islemler).join(u',')));
        aralik15Ekle(&k);
        ocak3Ekle(&k);
        k.okunan << 2;
        KelimeAyari a;
        a.tam = true;
        a.liste = {{u"alfa"_s, u"Alfa"_s, u"nesne-alfa"_s}};
        QVERIFY(kelimeYaz(s, k, a));
        const QStringList d = s.duzen();
        QCOMPARE(d.mid(0, 3), (QStringList{gunlukBasligi(), ayBlogu({ARALIK_14, ARALIK_15}), ayBlogu({OCAK_3})}));
        QCOMPARE(d.mid(d.size() - 2), (QStringList{u"0|heading_3|"_s + kacis(SayfaYazici::KELIME_BASLIGI),
                                          u"0|paragraph|"_s + nesneBaglantisi(u"Alfa"_s, u"nesne-alfa"_s)}));
        // Günlüğün dışında kalan her şey, günlüksüz temiz yazımın düzeniyle aynı.
        Kurulum gunluksuz = k;
        gunluksuz.okuma.reset();
        SahteSayfa t;
        QVERIFY(kelimeYaz(t, gunluksuz, a));
        QCOMPARE(d.mid(3), t.duzen());
        for (const QJsonArray& yama : s.yamalar)
            for (const QJsonValue& v : yama)
                if (v.toObject().value(u"op"_s).toString() == u"move_block"_s)
                    QVERIFY(v.toObject().value(u"id"_s).toString() != once.gunluk.baslik && v.toObject().value(u"id"_s).toString() != aralik);
        QVERIFY(kelimeHesapla(s, k, a).islemler.isEmpty());
    }

    // Bölüm toggle'ının (Okur bloğu) içine alınmış ay bloğu yeniden kullanılmaz: silinir, başlığın ardına yenisi eklenir.
    void test_bolumun_icine_alinan_ay_blogu_yeniden_yazilir()
    {
        Kurulum k = gunlukKurulumu();
        SahteSayfa s;
        QVERIFY(yaz(s, k));
        const QStringList d = s.duzen();
        const EslemeKaydi once = s.kayit();
        QVERIFY(kullanici(s, tasi(once.gunluk.aylar[u"2026-12"_s].blok, {{u"inside"_s, once.bolumler[0].toggle}, {u"position"_s, u"last"_s}})));
        QVERIFY(yaz(s, k));
        QCOMPARE(s.duzen(), d);
        QVERIFY(s.kayit().gunluk.aylar[u"2026-12"_s].blok != once.gunluk.aylar[u"2026-12"_s].blok);
        QVERIFY(hesapla(s, k).islemler.isEmpty());
    }

    // Özellikler: bütün anahtarlar, tarih biçimi, Durum; bitirince Bitti, bitirme tarihi ve okuma sayısı. İki okuma kipinde.
    void test_ozellikler_yazilir_data()
    {
        QTest::addColumn<bool>("motor");
        QTest::newRow("duz") << false;
        QTest::newRow("motor bicimi") << true;
    }
    void test_ozellikler_yazilir()
    {
        QFETCH(bool, motor);
        Kurulum k = gunlukKurulumu();
        k.okuma->kelimeSayisi = 7;
        SahteSayfa s;
        s.motorBicimi = motor;
        QVERIFY(yaz(s, k));
        const QJsonObject beklenen{{u"okur_ilerleme"_s, 42}, {u"okur_baslama"_s, u"2026-12-14T06:30:00Z"_s},
            {u"okur_son_okuma"_s, u"2026-12-14T06:55:00Z"_s}, {u"okur_okuma_sayisi"_s, 0}, {u"okur_favori"_s, false},
            {u"okur_not_sayisi"_s, 1}, {u"okur_vurgu_sayisi"_s, 1}, {u"okur_yer_imi_sayisi"_s, 1}, {u"okur_kelime_sayisi"_s, 7},
            {u"okur_durum"_s, u"Okunuyor"_s}, {SayfaYazici::OZELLIK_YAZAR, u"Yazar Adı"_s}};
        for (auto it = beklenen.begin(); it != beklenen.end(); ++it)
            QVERIFY2(s.ozellikler.value(it.key()) == it.value(), qPrintable(it.key()));   // 0 ve false da ilk yazımda yazılır
        QVERIFY(!s.ozellikler.contains(u"okur_bitirme"_s));
        EslemeKaydi kayit = s.kayit();
        QCOMPARE(kayit.ozellikler, beklenen);
        QVERIFY(kayit.elle.isEmpty() && kayit.bitirmeler.isEmpty());
        QVERIFY(hesapla(s, k).islemler.isEmpty());
        // Kalan bölümler de okundu: kitap bitti.
        const qint64 bitis = an(2026, 12, 16, 22, 10);
        k.okuma->yerelKatkilar[u"2026-12-16"_s][cihazA()] = katki(an(2026, 12, 16, 21, 30), 40, 2, 3);
        k.okuma->okunanKayitlari << OkunanBolumKaydi{2, an(2026, 12, 16, 21, 30), an(2026, 12, 16, 21, 50)}
                                 << OkunanBolumKaydi{3, an(2026, 12, 16, 21, 50), bitis};
        k.okuma->ilerleme = 1.0;
        k.okuma->sonOkuma = bitis;
        k.okunan << 2;
        QVERIFY(yaz(s, k));
        QCOMPARE(s.ozellikler.value(u"okur_durum"_s).toString(), u"Bitti"_s);
        QCOMPARE(s.ozellikler.value(u"okur_bitirme"_s).toString(), u"2026-12-16T19:10:00Z"_s);
        QCOMPARE(s.ozellikler.value(u"okur_okuma_sayisi"_s).toInt(), 1);
        QCOMPARE(s.ozellikler.value(u"okur_ilerleme"_s).toInt(), 100);
        kayit = s.kayit();
        QCOMPARE(kayit.bitirmeler, (QList<Bitirme>{{bitis, 3}}));
        QVERIFY(kayit.elle.isEmpty());
        QCOMPARE(s.duzen().last(),
            ayBlogu({ARALIK_14, u"16 Ara 2026 · 40 dk · 3. Bölüm → 4. Bölüm · Kitabı bitirdin"_s}));
        const int once = s.yamaSayisi + s.eklemeSayisi;
        QVERIFY(yaz(s, k));
        QCOMPARE(s.yamaSayisi + s.eklemeSayisi, once);
        QVERIFY(s.kayit().elle.isEmpty());
    }

    // Motorun (heart v0.51.15) okuma biçimi "elle değişti" sayılmaz, yeniden yazım da üretmez (C2): seçim tek öğeli ad dizisi
    // okunur; tarih milisaniyesiz, 0 ve false olduğu gibi.
    void test_motor_biciminde_elle_sayilmaz()
    {
        Kurulum k = gunlukKurulumu();
        SahteSayfa s;
        s.motorBicimi = true;
        QVERIFY(yaz(s, k));
        const QJsonObject okunan = s.oku(nullptr)->value(u"properties"_s).toObject();
        QCOMPARE(okunan.value(u"okur_durum"_s), QJsonValue(QJsonArray{u"Okunuyor"_s}));   // seçim: tek öğeli dizi
        QCOMPARE(okunan.value(u"okur_baslama"_s).toString(), u"2026-12-14T06:30:00Z"_s);
        QCOMPARE(okunan.value(u"okur_favori"_s), QJsonValue(false));
        QCOMPARE(okunan.value(u"okur_okuma_sayisi"_s), QJsonValue(0));
        // Tutulmayan seçenek adı: yamanın bütünü reddedilir (öbür özellik de yazılmaz).
        QString h;
        QVERIFY(!s.islemUygula(QJsonObject{{u"op"_s, u"set_properties"_s},
                                   {u"set"_s, QJsonObject{{u"okur_durum"_s, u"Yok"_s}, {u"okur_ilerleme"_s, 55}}}}, &h));
        QCOMPARE(s.ozellikler.value(u"okur_ilerleme"_s).toInt(), 42);
        const int once = s.yamaSayisi + s.eklemeSayisi;
        const SayfaYazimi y = hesapla(s, k);
        QVERIFY2(y.islemler.isEmpty(), qPrintable(QString::fromUtf8(QJsonDocument(dizi(y.islemler)).toJson())));
        QVERIFY(y.yeniKayit.elle.isEmpty());
        QVERIFY(yaz(s, k));
        QCOMPARE(s.yamaSayisi + s.eklemeSayisi, once);
        QVERIFY(s.kayit().elle.isEmpty());
    }

    // Motorun başka sürümlerinde görülebilecek okuma biçimleri de "elle değişti" sayılmaz ve yeniden yazılmaz (C2'nin
    // kötümser hâlleri): milisaniyeli ya da sayı (saniye) tarih, hiç dönmeyen 0 ve false.
    void test_baska_okuma_bicimleri_elle_sayilmaz()
    {
        Kurulum k = gunlukKurulumu();
        SahteSayfa s;
        QVERIFY(yaz(s, k));
        QCOMPARE(s.ozellikler.value(u"okur_baslama"_s).toString(), u"2026-12-14T06:30:00Z"_s);
        QCOMPARE(s.ozellikler.value(u"okur_okuma_sayisi"_s), QJsonValue(0));
        QCOMPARE(s.ozellikler.value(u"okur_favori"_s), QJsonValue(false));
        s.ozellikler[u"okur_baslama"_s] = u"2026-12-14T06:30:00.000Z"_s;
        s.ozellikler[u"okur_son_okuma"_s] = double(an(2026, 12, 14, 9, 55) / 1000);
        s.ozellikler.remove(u"okur_okuma_sayisi"_s);
        s.ozellikler.remove(u"okur_favori"_s);
        s.ozellikler[u"okur_durum"_s] = QJsonArray{u"Okunuyor"_s};
        const int once = s.yamaSayisi + s.eklemeSayisi;
        const SayfaYazimi y = hesapla(s, k);
        QVERIFY2(y.islemler.isEmpty(), qPrintable(QString::fromUtf8(QJsonDocument(dizi(y.islemler)).toJson())));
        QVERIFY(y.yeniKayit.elle.isEmpty());
        QVERIFY(yaz(s, k));
        QCOMPARE(s.yamaSayisi + s.eklemeSayisi, once);
        QVERIFY(s.kayit().elle.isEmpty());
        // Gerçek değişiklik yine görülür: başka an, 0'dan farklı sayı, true.
        s.ozellikler[u"okur_baslama"_s] = u"2026-12-14T06:31:00.000Z"_s;
        s.ozellikler[u"okur_okuma_sayisi"_s] = 2;
        s.ozellikler[u"okur_favori"_s] = true;
        const QStringList elle = hesapla(s, k).yeniKayit.elle;
        QCOMPARE(QSet<QString>(elle.begin(), elle.end()), (QSet<QString>{u"okur_baslama"_s, u"okur_okuma_sayisi"_s, u"okur_favori"_s}));
    }

    // Kullanıcının Anytype'ta değiştirdiği özellik (Durum, İlerleme) bir daha yazılmaz; öbürleri yazılmaya devam eder.
    void test_elle_degisen_okuma_ozelligi_yazilmaz_data() { test_ozellikler_yazilir_data(); }
    void test_elle_degisen_okuma_ozelligi_yazilmaz()
    {
        QFETCH(bool, motor);
        Kurulum k = gunlukKurulumu();
        SahteSayfa s;
        s.motorBicimi = motor;
        QVERIFY(yaz(s, k));
        QVERIFY(kullanici(s, QJsonObject{{u"op"_s, u"set_properties"_s},
                                 {u"set"_s, QJsonObject{{u"okur_durum"_s, u"Bitti"_s}, {u"okur_ilerleme"_s, 7}, {u"okur_favori"_s, true}}}}));
        aralik15Ekle(&k);
        k.okuma->ilerleme = 0.5;
        k.okuma->sonOkuma = an(2026, 12, 15, 20, 10);
        QVERIFY(yaz(s, k));
        QCOMPARE(s.ozellikler.value(u"okur_durum"_s).toString(), u"Bitti"_s);
        QCOMPARE(s.ozellikler.value(u"okur_ilerleme"_s).toInt(), 7);
        QCOMPARE(s.ozellikler.value(u"okur_favori"_s).toBool(), true);
        QCOMPARE(s.ozellikler.value(u"okur_son_okuma"_s).toString(), u"2026-12-15T17:10:00Z"_s);
        EslemeKaydi kayit = s.kayit();
        QCOMPARE(QSet<QString>(kayit.elle.begin(), kayit.elle.end()), (QSet<QString>{u"okur_durum"_s, u"okur_ilerleme"_s, u"okur_favori"_s}));
        QVERIFY(!kayit.ozellikler.contains(u"okur_durum"_s));
        // Sonraki yazımlar da dokunmaz (kullanıcı eski değere döndürse bile).
        QVERIFY(kullanici(s, QJsonObject{{u"op"_s, u"set_properties"_s}, {u"set"_s, QJsonObject{{u"okur_durum"_s, u"Okunuyor"_s}}}}));
        k.okuma->ilerleme = 0.6;
        const int once = s.yamaSayisi + s.eklemeSayisi;
        QVERIFY(yaz(s, k));
        QCOMPARE(s.yamaSayisi + s.eklemeSayisi, once);
        QCOMPARE(s.ozellikler.value(u"okur_ilerleme"_s).toInt(), 7);
        QCOMPARE(s.ozellikler.value(u"okur_durum"_s).toString(), u"Okunuyor"_s);
    }

    // I1 (Görev 5 denetimi): özellikler eşleme kaydıyla AYNI yamada yazılır. Kaydın yazımı düşen iş sayfada Okur'un kayıtsız
    // değerini bırakmaz; yeniden koşunca hiçbir özellik "elle değişti" sayılmaz, güncel değer yazılır. Sayfanın ilk okuma
    // yazımında ve sonrakinde; kesintiden sonra okumaya devam edilse de.
    void test_kayit_yazimi_dusunce_ozellik_elle_sayilmaz_data()
    {
        QTest::addColumn<bool>("ilk");     // sayfanın ilk okuma yazımı (kayıtta okuma özelliği yok)
        QTest::addColumn<bool>("devam");   // kesintiden sonra, yeniden koşmadan önce biraz daha okundu
        QTest::addColumn<bool>("motor");
        QTest::newRow("sonraki yazım") << false << false << false;
        QTest::newRow("sonraki yazım, okuma sürdü") << false << true << false;
        QTest::newRow("ilk yazım") << true << false << false;
        QTest::newRow("ilk yazım, okuma sürdü") << true << true << false;
        QTest::newRow("sonraki yazım, okuma sürdü, motor biçimi") << false << true << true;
    }
    void test_kayit_yazimi_dusunce_ozellik_elle_sayilmaz()
    {
        QFETCH(bool, ilk);
        QFETCH(bool, devam);
        QFETCH(bool, motor);
        Kurulum k = ilk ? Kurulum() : gunlukKurulumu();
        SahteSayfa s;
        s.motorBicimi = motor;
        QVERIFY(yaz(s, k));
        if (ilk) k = gunlukKurulumu();
        aralik15Ekle(&k);
        k.okuma->ilerleme = 0.5;
        k.okuma->sonOkuma = an(2026, 12, 15, 20, 10);
        const QJsonObject onceki = s.ozellikler;
        const int sira = kayitYamasiSirasi(s, k);
        QVERIFY(sira > 0);
        s.yamaHatasi = s.yamaSayisi + sira;
        QString hata;
        QVERIFY(!yaz(s, k, &hata));
        QVERIFY2(hata.contains(u"yama düştü"_s), qPrintable(hata));
        const QJsonObject kesintiSonrasi = s.ozellikler;
        if (devam) {
            k.okuma->yerelKatkilar[u"2026-12-15"_s][cihazA()] = katki(an(2026, 12, 15, 20, 0), 70, 1, 1);
            k.okuma->ilerleme = 0.6;
            k.okuma->sonOkuma = an(2026, 12, 15, 21, 10);
        }
        QVERIFY(yaz(s, k));
        const EslemeKaydi kayit = s.kayit();
        QVERIFY2(kayit.elle.isEmpty(), qPrintable(kayit.elle.join(u' ')));
        const int yuzde = devam ? 60 : 50;
        const QString sonOkuma = devam ? u"2026-12-15T18:10:00Z"_s : u"2026-12-15T17:10:00Z"_s;
        QCOMPARE(s.ozellikler.value(u"okur_ilerleme"_s).toInt(), yuzde);
        QCOMPARE(s.ozellikler.value(u"okur_son_okuma"_s).toString(), sonOkuma);
        QCOMPARE(kayit.ozellikler.value(u"okur_ilerleme"_s).toInt(), yuzde);
        QCOMPARE(kayit.ozellikler.value(u"okur_son_okuma"_s).toString(), sonOkuma);
        // Kesilmeden yazılmış sayfayla aynı özellikler ve aynı düzen.
        SahteSayfa t;
        t.motorBicimi = motor;
        QVERIFY(yaz(t, k));
        QCOMPARE(kayit.ozellikler, t.kayit().ozellikler);
        QCOMPARE(s.duzen(), t.duzen());
        // Kesinti anında sayfada kayıtsız özellik değeri kalmadı (kayıtla aynı yamadaydı).
        QCOMPARE(kesintiSonrasi, onceki);
        const int once = s.yamaSayisi + s.eklemeSayisi;
        QVERIFY(yaz(s, k));
        QCOMPARE(s.yamaSayisi + s.eklemeSayisi, once);
        QVERIFY(s.kayit().elle.isEmpty());
    }

    // Aynı kesinti, ama kullanıcı da özellik değiştirdi (biri kesilen yazımdan önce, öbürleri kesintiyle yeniden koşma
    // arasında): onun değerleri yerinde kalır ve "elle" sayılır; Okur'un öbür özellikleri yazılır, elle sayılmaz.
    void test_kesilen_yazimda_elle_degisen_ozellik_korunur_data() { test_ozellikler_yazilir_data(); }
    void test_kesilen_yazimda_elle_degisen_ozellik_korunur()
    {
        QFETCH(bool, motor);
        Kurulum k = gunlukKurulumu();
        SahteSayfa s;
        s.motorBicimi = motor;
        QVERIFY(yaz(s, k));
        QVERIFY(kullanici(s, QJsonObject{{u"op"_s, u"set_properties"_s}, {u"set"_s, QJsonObject{{u"okur_ilerleme"_s, 7}}}}));
        aralik15Ekle(&k);
        k.okuma->ilerleme = 0.5;
        k.okuma->sonOkuma = an(2026, 12, 15, 20, 10);
        const int sira = kayitYamasiSirasi(s, k);
        QVERIFY(sira > 0);
        s.yamaHatasi = s.yamaSayisi + sira;
        QString hata;
        QVERIFY(!yaz(s, k, &hata));
        QVERIFY2(hata.contains(u"yama düştü"_s), qPrintable(hata));
        QCOMPARE(s.ozellikler.value(u"okur_ilerleme"_s).toInt(), 7);
        QVERIFY(kullanici(s, QJsonObject{{u"op"_s, u"set_properties"_s},
                                 {u"set"_s, QJsonObject{{u"okur_durum"_s, u"Bitti"_s}, {u"okur_favori"_s, true}}}}));
        QVERIFY(yaz(s, k));
        QCOMPARE(s.ozellikler.value(u"okur_ilerleme"_s).toInt(), 7);
        QCOMPARE(s.ozellikler.value(u"okur_durum"_s).toString(), u"Bitti"_s);
        QCOMPARE(s.ozellikler.value(u"okur_favori"_s).toBool(), true);
        QCOMPARE(s.ozellikler.value(u"okur_son_okuma"_s).toString(), u"2026-12-15T17:10:00Z"_s);
        EslemeKaydi kayit = s.kayit();
        QCOMPARE(QSet<QString>(kayit.elle.begin(), kayit.elle.end()),
            (QSet<QString>{u"okur_ilerleme"_s, u"okur_durum"_s, u"okur_favori"_s}));
        for (const QString& ad : {u"okur_ilerleme"_s, u"okur_durum"_s, u"okur_favori"_s}) QVERIFY2(!kayit.ozellikler.contains(ad), qPrintable(ad));
        QCOMPARE(kayit.ozellikler.value(u"okur_son_okuma"_s).toString(), u"2026-12-15T17:10:00Z"_s);
        // Sonraki yazım da dokunmaz; öbür özellik yazılmaya devam eder.
        k.okuma->ilerleme = 0.6;
        k.okuma->sonOkuma = an(2026, 12, 15, 21, 10);
        QVERIFY(yaz(s, k));
        QCOMPARE(s.ozellikler.value(u"okur_ilerleme"_s).toInt(), 7);
        QCOMPARE(s.ozellikler.value(u"okur_durum"_s).toString(), u"Bitti"_s);
        QCOMPARE(s.ozellikler.value(u"okur_favori"_s).toBool(), true);
        QCOMPARE(s.ozellikler.value(u"okur_son_okuma"_s).toString(), u"2026-12-15T18:10:00Z"_s);
        kayit = s.kayit();
        QCOMPARE(kayit.elle.size(), 3);
    }

#ifndef KELAM_ORTAK_URETICI   // iş sürerken geri çağrı: ortak fikstüre taşınamaz, örneği de değişmez
    // Genel denetim I2: iş sürerken (ilk okuma ile geri okuma arasında) kullanıcının değiştirdiği özellik ezilmez ve kayda
    // Okur'un değeri yazılmış gibi girmez (kayıttaki eski değer kalır, hiç yazılmamışsa kayda girmez); sonraki iş onu elle
    // verilmiş sayar. Aynı işin öbür özellikleri yazılır.
    void test_is_surerken_elle_degisen_ozellik_ezilmez_data() { test_ozellikler_yazilir_data(); }
    void test_is_surerken_elle_degisen_ozellik_ezilmez()
    {
        QFETCH(bool, motor);
        Kurulum k = gunlukKurulumu();
        SahteSayfa s;
        s.motorBicimi = motor;
        QVERIFY(yaz(s, k));
        // Kitap bitti: Bitirme tarihi ilk kez yazılacak, İlerleme 42 → 100, Durum Bitti, Favori değişmiyor.
        const qint64 bitis = an(2026, 12, 16, 22, 10);
        k.okuma->yerelKatkilar[u"2026-12-16"_s][cihazA()] = katki(an(2026, 12, 16, 21, 30), 40, 2, 3);
        k.okuma->okunanKayitlari << OkunanBolumKaydi{2, an(2026, 12, 16, 21, 30), an(2026, 12, 16, 21, 50)}
                                 << OkunanBolumKaydi{3, an(2026, 12, 16, 21, 50), bitis};
        k.okuma->ilerleme = 1.0;
        k.okuma->sonOkuma = bitis;
        k.okunan << 2;
        const int once = s.yamaSayisi;
        s.yamaOncesi = [&](SahteSayfa& x) {   // blokların ilk yamasından hemen önce, bir kez
            if (x.yamaSayisi != once + 1) return;
            x.ozellikler[u"okur_bitirme"_s] = u"2026-12-10T09:00:00Z"_s;
            x.ozellikler[u"okur_ilerleme"_s] = 7;
            x.ozellikler[u"okur_favori"_s] = true;
        };
        QVERIFY(yaz(s, k));
        s.yamaOncesi = {};
        QVERIFY(s.yamaSayisi > once + 1);   // araya girilen yama kaydınki değil, blokların yaması
        const auto kullanicininki = [&] {
            QCOMPARE(s.ozellikler.value(u"okur_bitirme"_s).toString(), u"2026-12-10T09:00:00Z"_s);
            QCOMPARE(s.ozellikler.value(u"okur_ilerleme"_s).toInt(), 7);
            QCOMPARE(s.ozellikler.value(u"okur_favori"_s).toBool(), true);
        };
        kullanicininki();
        if (QTest::currentTestFailed()) return;
        QCOMPARE(s.ozellikler.value(u"okur_durum"_s).toString(), u"Bitti"_s);
        QCOMPARE(s.ozellikler.value(u"okur_okuma_sayisi"_s).toInt(), 1);
        EslemeKaydi kayit = s.kayit();
        QVERIFY(!kayit.ozellikler.contains(u"okur_bitirme"_s));
        QCOMPARE(kayit.ozellikler.value(u"okur_ilerleme"_s).toInt(), 42);
        QCOMPARE(kayit.ozellikler.value(u"okur_durum"_s).toString(), u"Bitti"_s);
        // Sonraki iş: üçü de elle verilmiş, bir daha yazılmaz.
        QVERIFY(yaz(s, k));
        kullanicininki();
        if (QTest::currentTestFailed()) return;
        kayit = s.kayit();
        QCOMPARE(QSet<QString>(kayit.elle.begin(), kayit.elle.end()),
            (QSet<QString>{u"okur_bitirme"_s, u"okur_ilerleme"_s, u"okur_favori"_s}));
        const int son = s.yamaSayisi + s.eklemeSayisi;
        QVERIFY(yaz(s, k));
        QCOMPARE(s.yamaSayisi + s.eklemeSayisi, son);
        kullanicininki();
    }

    // m-1: iş sürerken değeri değiştiren Okur'un kendisiyse (öbür cihaz; geri okunan sayfanın kendi kaydındaki değer) ya da
    // değer zaten yazılacak olansa kullanıcı değişikliği sayılmaz: Okur'un değeri yazılır, kayda girer, sonraki iş elle
    // verilmiş saymaz. Aynı anda kullanıcının değiştirdiği (o kayıtta olmayan) değer yine korunur.
    void test_is_surerken_okurun_yazdigi_deger_elle_sayilmaz_data() { test_ozellikler_yazilir_data(); }
    void test_is_surerken_okurun_yazdigi_deger_elle_sayilmaz()
    {
        QFETCH(bool, motor);
        Kurulum k = gunlukKurulumu();
        SahteSayfa s;
        s.motorBicimi = motor;
        QVERIFY(yaz(s, k));
        const qint64 bitis = an(2026, 12, 16, 22, 10);
        k.okuma->yerelKatkilar[u"2026-12-16"_s][cihazA()] = katki(an(2026, 12, 16, 21, 30), 40, 2, 3);
        k.okuma->okunanKayitlari << OkunanBolumKaydi{2, an(2026, 12, 16, 21, 30), an(2026, 12, 16, 21, 50)}
                                 << OkunanBolumKaydi{3, an(2026, 12, 16, 21, 50), bitis};
        k.okuma->ilerleme = 1.0;
        k.okuma->sonOkuma = bitis;
        k.okunan << 2;
        const int once = s.yamaSayisi;
        s.yamaOncesi = [&](SahteSayfa& x) {
            if (x.yamaSayisi != once + 1) return;
            // Öbür cihaz: İlerleme 77 ve kendi kaydı. Durum yalnız sayfada, ama yazılacak değer. Bitirme'yi kullanıcı verdi.
            EslemeKaydi oteki = x.kayit();
            oteki.ozellikler[u"okur_ilerleme"_s] = 77;
            const QJsonObject parcalar = oteki.degisenParcalar(x.ozellikler);
            QVERIFY(!parcalar.isEmpty());
            for (auto it = parcalar.begin(); it != parcalar.end(); ++it) x.ozellikler[it.key()] = it.value();
            x.ozellikler[u"okur_ilerleme"_s] = 77;
            x.ozellikler[u"okur_durum"_s] = u"Bitti"_s;
            x.ozellikler[u"okur_bitirme"_s] = u"2026-12-10T09:00:00Z"_s;
        };
        QVERIFY(yaz(s, k));
        s.yamaOncesi = {};
        QVERIFY(s.yamaSayisi > once + 1);
        for (int is = 0; is < 2; ++is) {
            QCOMPARE(s.ozellikler.value(u"okur_ilerleme"_s).toInt(), 100);
            QCOMPARE(s.ozellikler.value(u"okur_durum"_s).toString(), u"Bitti"_s);
            QCOMPARE(s.ozellikler.value(u"okur_bitirme"_s).toString(), u"2026-12-10T09:00:00Z"_s);
            const EslemeKaydi kayit = s.kayit();
            QCOMPARE(kayit.ozellikler.value(u"okur_ilerleme"_s).toInt(), 100);
            QCOMPARE(kayit.ozellikler.value(u"okur_durum"_s).toString(), u"Bitti"_s);
            QCOMPARE(kayit.elle, is == 0 ? QStringList() : QStringList{u"okur_bitirme"_s});
            QVERIFY(yaz(s, k));
        }
    }
#endif

    // Özellikleri kayıttan önce ayrı yamayla yazmış bir yazımın izi (sayfada Okur'un şimdi yazacağı değer, kayıtta eskisi)
    // çelişki değildir: elle sayılmaz, yeniden yazılmaz, kayda girer (KelimeYazici'deki kural). Değer istenenden de
    // farklıysa kullanıcınındır: korunur.
    void test_sayfadaki_deger_istenense_elle_sayilmaz()
    {
        Kurulum k = gunlukKurulumu();
        SahteSayfa s;
        QVERIFY(yaz(s, k));
        aralik15Ekle(&k);
        k.okuma->ilerleme = 0.5;
        k.okuma->sonOkuma = an(2026, 12, 15, 20, 10);
        s.ozellikler[u"okur_ilerleme"_s] = 50;
        s.ozellikler[u"okur_son_okuma"_s] = u"2026-12-15T17:10:00Z"_s;
        const auto yazilanlar = [](const QList<QJsonObject>& l) {
            QStringList adlar;
            for (const QJsonObject& o : l)
                if (o.value(u"op"_s).toString() == u"set_properties"_s) adlar << o.value(u"set"_s).toObject().keys();
            return adlar;
        };
        SayfaYazimi y = hesapla(s, k);
        QVERIFY2(y.yeniKayit.elle.isEmpty(), qPrintable(y.yeniKayit.elle.join(u' ')));
        QCOMPARE(y.yeniKayit.ozellikler.value(u"okur_ilerleme"_s).toInt(), 50);
        QCOMPARE(y.yeniKayit.ozellikler.value(u"okur_son_okuma"_s).toString(), u"2026-12-15T17:10:00Z"_s);
        QVERIFY(!yazilanlar(y.islemler).contains(u"okur_ilerleme"_s) && !yazilanlar(y.islemler).contains(u"okur_son_okuma"_s));
        s.ozellikler[u"okur_ilerleme"_s] = 51;
        y = hesapla(s, k);
        QCOMPARE(y.yeniKayit.elle, QStringList{u"okur_ilerleme"_s});
        QVERIFY(!yazilanlar(y.islemler).contains(u"okur_ilerleme"_s));
        QVERIFY(yaz(s, k));
        QCOMPARE(s.ozellikler.value(u"okur_ilerleme"_s).toInt(), 51);
        QCOMPARE(s.kayit().elle, QStringList{u"okur_ilerleme"_s});
    }

    // Görev 5 düzeltme 2: Okur açıkken Durum'un seçeneği silinmiş (ya da adı değişmiş). Durum'u taşıyan yama kesin reddedilir;
    // kayıt özelliksiz yazılır: aynı gün okudukça ay bloğu güncellenir, sayfada bayat kopya kalmaz. İş yine düşer (özellikler
    // yazılmadı). Kaydın p'si ve el'i eskisi gibi kalır: seçenek gelince özellikler yazılır, hiçbiri "elle" sayılmaz.
    void test_silinen_secenekte_ay_ikilenmez_data()
    {
        QTest::addColumn<bool>("biten");
        QTest::newRow("yeni kitap") << false;   // günlüksüz sayfa; "Okunuyor" silinmiş
        QTest::newRow("biten kitap") << true;   // Aralık'ı ve "Okunuyor"u yazılmış sayfa; Ocak'ta bitti, "Bitti" silinmiş
    }
    void test_silinen_secenekte_ay_ikilenmez()
    {
        QFETCH(bool, biten);
        Kurulum k = biten ? gunlukKurulumu() : Kurulum();
        SahteSayfa s;
        s.motorBicimi = true;
        QVERIFY(yaz(s, k));
        const EslemeKaydi once = s.kayit();
        const auto gorunen = [](QJsonObject o) {
            for (int p = 0; p < EslemeKaydi::PARCA_SAYISI; ++p) o.remove(EslemeKaydi::parcaAnahtari(p));
            return o;
        };
        const QJsonObject ozellikler = gorunen(s.ozellikler);
        if (biten)
            for (int b = 0; b < k.bolumler.size(); ++b) k.okuma->okunanKayitlari << OkunanBolumKaydi{b, an(2027, 1, 3, 21, 0), an(2027, 1, 3, 21, 5)};
        else
            k = gunlukKurulumu();
        const auto secimler = std::exchange(s.secimler, {{u"okur_durum"_s, {biten ? u"Okunuyor"_s : u"Bitti"_s}}});
        const QString ay = biten ? u"2027-01"_s : u"2026-12"_s;
        for (const int dakika : {25, 35, 45}) {   // aynı gün okudukça
            if (biten)
                k.okuma->yerelKatkilar[u"2027-01-03"_s][cihazA()] = katki(an(2027, 1, 3, 21, 0), dakika, 1, 3);
            else
                k.okuma->yerelKatkilar[u"2026-12-14"_s][cihazA()] = katki(an(2026, 12, 14, 9, 30), dakika, 0, 1);
            k.okuma->ilerleme = dakika / 100.0;
            QString hata;
            QVERIFY(!yaz(s, k, &hata));
            QVERIFY2(hata.contains(u"option does not exist"_s), qPrintable(hata));
            QCOMPARE(s.duzen(), temizDuzen(k));
            QCOMPARE(gorunen(s.ozellikler), ozellikler);
        }
        const EslemeKaydi kayit = s.kayit();
        QVERIFY(s.d.contains(kayit.gunluk.aylar.value(ay).blok));
        QCOMPARE(kayit.ozellikler, once.ozellikler);
        QCOMPARE(kayit.elle, once.elle);
        QVERIFY(s.defter.value(u"yetim"_s).isEmpty() && s.defter.value(u"duzen"_s).isEmpty());
        // Değişiklik yokken yeniden denenen iş sayfayı ve kaydı değiştirmez.
        const QJsonObject sonOzellikler = s.ozellikler;
        const int surum = s.surum;
        QString hata;
        QVERIFY(!yaz(s, k, &hata));
        QCOMPARE(s.surum, surum);
        QCOMPARE(s.ozellikler, sonOzellikler);
        s.secimler = secimler;
        QVERIFY(yaz(s, k));
        SahteSayfa t;
        t.motorBicimi = true;
        QVERIFY(yaz(t, k));
        QCOMPARE(s.duzen(), t.duzen());
        QVERIFY(s.kayit().elle.isEmpty());
        QCOMPARE(s.kayit().ozellikler, t.kayit().ozellikler);
        QCOMPARE(gorunen(s.ozellikler), gorunen(t.ozellikler));
        QVERIFY(hesapla(s, k).islemler.isEmpty());
    }

    // Aynı durumda 🔤 listesi büyür: tek liste güncellenir (benimseme yolu olmadığı için ilk güncellemede ikileniyordu).
    void test_silinen_secenekte_kelime_listesi_ikilenmez()
    {
        SahteSayfa s;
        s.motorBicimi = true;
        QVERIFY(kelimeYaz(s, Kurulum(), {}));
        s.secimler = {{u"okur_durum"_s, {u"Bitti"_s}}};
        const Kurulum k = gunlukKurulumu();
        KelimeAyari a;
        for (int i = 0; i < 3; ++i) {
            a.liste << BakilanKelime{u"k%1"_s.arg(i), u"K%1"_s.arg(i), u"n%1"_s.arg(i)};
            QVERIFY(!kelimeYaz(s, k, a));
            SahteSayfa t;
            QVERIFY(kelimeYaz(t, k, a));
            QCOMPARE(s.duzen(), t.duzen());
        }
        QCOMPARE(s.kayit().kelimeler.liste.size(), 1);
    }

    // Özelliksiz yazılan kayıt kullanıcının değerini de yazısını da ezmez: elle değiştirilen özellik yerinde kalır, seçenek
    // gelince yine elle sayılır; Okur'un öbür özellikleri yazılır.
    void test_silinen_secenekte_elle_degisen_ozellik_korunur()
    {
        Kurulum k = gunlukKurulumu();
        SahteSayfa s;
        s.motorBicimi = true;
        QVERIFY(yaz(s, k));
        const EslemeKaydi once = s.kayit();
        QVERIFY(kullanici(s, QJsonObject{{u"op"_s, u"set_properties"_s}, {u"set"_s, QJsonObject{{u"okur_ilerleme"_s, 7}}}}));
        const QString benim = s.kullaniciEkle(QJsonObject{{u"after"_s, once.gunluk.aylar.value(u"2026-12"_s).blok}}, u"Kendi satırım"_s);
        for (int b = 0; b < k.bolumler.size(); ++b) k.okuma->okunanKayitlari << OkunanBolumKaydi{b, an(2027, 1, 3, 21, 0), an(2027, 1, 3, 21, 5)};
        const auto secimler = std::exchange(s.secimler, {{u"okur_durum"_s, {u"Okunuyor"_s}}});
        for (const int dakika : {20, 30, 40}) {
            k.okuma->yerelKatkilar[u"2027-01-03"_s][cihazA()] = katki(an(2027, 1, 3, 21, 0), dakika, 1, 3);
            k.okuma->ilerleme = dakika / 100.0;
            k.okuma->sonOkuma = an(2027, 1, 3, 21, dakika);
            QString hata;
            QVERIFY(!yaz(s, k, &hata));
            QCOMPARE(s.ozellikler.value(u"okur_ilerleme"_s).toInt(), 7);
            QCOMPARE(s.metni(benim), u"Kendi satırım"_s);
            QVERIFY(!s.kayit().kimlikler().contains(benim));
            QCOMPARE(s.kayit().ozellikler, once.ozellikler);
            QCOMPARE(s.kayit().elle, once.elle);
        }
        s.secimler = secimler;
        QVERIFY(yaz(s, k));
        QCOMPARE(s.ozellikler.value(u"okur_ilerleme"_s).toInt(), 7);
        QCOMPARE(s.ozellikler.value(u"okur_durum"_s).toString(), u"Bitti"_s);
        QCOMPARE(s.ozellikler.value(u"okur_son_okuma"_s).toString(), u"2027-01-03T18:40:00Z"_s);
        QCOMPARE(s.kayit().elle, QStringList{u"okur_ilerleme"_s});
        QCOMPARE(s.duzen().count(u"0|paragraph|Kendi satırım"_s), 1);
        QVERIFY(!dokunur(s.yamalar, benim));
    }

    // Reddin ardından özelliksiz yazım da düşerse kayıt yazılmamıştır: eklenen blokların izi defterde kalır, sonraki iş onları
    // yeniden kullanır. İşin hatası ilk rettir.
    void test_ozelliksiz_kayit_da_duserse_iz_kalir()
    {
        SahteSayfa s;
        s.motorBicimi = true;
        QVERIFY(yaz(s, Kurulum()));
        Kurulum k = gunlukKurulumu();
        const QJsonObject onceki = s.ozellikler;
        const int sira = kayitYamasiSirasi(s, k);
        QVERIFY(sira > 0);
        s.secimler = {{u"okur_durum"_s, {u"Bitti"_s}}};
        s.yamaHatasi = s.yamaSayisi + sira + 1;   // reddedilenden sonraki yama
        QString hata;
        QVERIFY(!yaz(s, k, &hata));
        QCOMPARE(s.yamaSayisi, s.yamaHatasi);
        QVERIFY2(hata.contains(u"option does not exist"_s), qPrintable(hata));
        QCOMPARE(s.ozellikler, onceki);
        const QString ay = metniOlanBlok(s, ayMetni({ARALIK_14}));
        QVERIFY(!ay.isEmpty());
        QVERIFY2(s.defter.value(u"yetim"_s).contains(ay), qPrintable(s.defter.value(u"yetim"_s)));
        k.okuma->yerelKatkilar[u"2026-12-14"_s][cihazA()] = katki(an(2026, 12, 14, 9, 30), 35, 0, 1);
        QVERIFY(!yaz(s, k, &hata));
        QCOMPARE(s.duzen(), temizDuzen(k));
        QCOMPARE(s.kayit().gunluk.aylar.value(u"2026-12"_s).blok, ay);
    }

    // Yazma kapısı reddin ardından kapanırsa özelliksiz kayıt da yazılmaz.
    void test_kapi_kapaninca_ozelliksiz_kayit_yazilmaz()
    {
        SahteSayfa s;
        s.motorBicimi = true;
        QVERIFY(yaz(s, Kurulum()));
        const Kurulum k = gunlukKurulumu();
        const QJsonObject onceki = s.ozellikler;
        const int son = s.yamaSayisi + kayitYamasiSirasi(s, k);
        QVERIFY(son > s.yamaSayisi);
        s.secimler = {{u"okur_durum"_s, {u"Bitti"_s}}};
        QString hata;
        QVERIFY(!yaz(s, k, &hata, [&] { return s.yamaSayisi < son; }));
        QCOMPARE(s.yamaSayisi, son);
        QCOMPARE(s.ozellikler, onceki);
        QVERIFY(!s.defter.value(u"yetim"_s).isEmpty());
    }

    // İki cihaz aynı ayı yazar: kayıttaki (öbür cihazın) katkı korunur, satır iki katkının toplamıdır; sonra yazan cihaz
    // ötekinin gününü silmez ve işlem göndermez.
    void test_kayittaki_katki_korunur()
    {
        Kurulum b = gunlukKurulumu();   // cihaz B: yerelinde yalnız kendi 14 Ara ve 20 Ara okuması
        b.okuma->yerelKatkilar.clear();
        b.okuma->yerelKatkilar[u"2026-12-14"_s][cihazB()] = katki(an(2026, 12, 14, 22, 0), 10, 1, 3);
        b.okuma->yerelKatkilar[u"2026-12-20"_s][cihazB()] = katki(an(2026, 12, 20, 8, 0), 15, 3, 3);
        SahteSayfa s;
        QVERIFY(yaz(s, b));
        QCOMPARE(s.duzen().last(), ayBlogu({u"14 Ara 2026 · 10 dk · 2. Bölüm → 4. Bölüm"_s, u"20 Ara 2026 · 15 dk · 4. Bölüm"_s}));
        const QString blok = s.kayit().gunluk.aylar[u"2026-12"_s].blok;
        Kurulum a = gunlukKurulumu();   // cihaz A: yalnız kendi 14 Ara okuması (25 dk)
        QVERIFY(yaz(s, a));
        const QString birlesik = ayBlogu({u"14 Ara 2026 · 35 dk · 1. Bölüm → 4. Bölüm"_s, u"20 Ara 2026 · 15 dk · 4. Bölüm"_s});
        QCOMPARE(s.duzen().last(), birlesik);
        EslemeKaydi kayit = s.kayit();
        QCOMPARE(kayit.gunluk.aylar[u"2026-12"_s].blok, blok);
        QCOMPARE(kayit.katkilar().value(u"2026-12-14"_s).value(cihazB()), b.okuma->yerelKatkilar[u"2026-12-14"_s][cihazB()]);
        QCOMPARE(kayit.katkilar().value(u"2026-12-14"_s).value(cihazA()), a.okuma->yerelKatkilar[u"2026-12-14"_s][cihazA()]);
        QCOMPARE(kayit.katkilar().value(u"2026-12-20"_s).size(), 1);
        QCOMPARE(gunlukBasligiSayisi(s), 1);
        // B yeniden yazar (A'nın katkısı yerelinde yok): hiçbir şey değişmez.
        const int once = s.yamaSayisi + s.eklemeSayisi;
        QVERIFY(yaz(s, b));
        QCOMPARE(s.yamaSayisi + s.eklemeSayisi, once);
        QCOMPARE(s.duzen().last(), birlesik);
        QCOMPARE(s.kayit().yaz(), kayit.yaz());
        // B'nin kendi günü uzar: yerelindeki geçerlidir.
        b.okuma->yerelKatkilar[u"2026-12-14"_s][cihazB()] = katki(an(2026, 12, 14, 22, 0), 20, 1, 3);
        QVERIFY(yaz(s, b));
        QCOMPARE(s.duzen().last(), ayBlogu({u"14 Ara 2026 · 45 dk · 1. Bölüm → 4. Bölüm"_s, u"20 Ara 2026 · 15 dk · 4. Bölüm"_s}));
    }

    // A3-19 (I2): öbür cihazın yereldeki BAYAT katkısı (Okur eşitlemesi geç kalmış ya da kapalı) kayıttaki daha uzun süreyi
    // ezmez, satır küçülmez; iki cihaz birbirini düzeltip durmaz. Yereldeki uzunsa o, eşitse yine yereldeki.
    void test_bayat_yerel_katki_kayittaki_sureyi_kisaltmaz()
    {
        const QString GUN = u"2026-12-14"_s;
        Kurulum a = gunlukKurulumu();   // cihaz A: 14 Ara'da 50 dk
        a.okuma->yerelKatkilar[GUN][cihazA()] = katki(an(2026, 12, 14, 9, 30), 50, 0, 1);
        SahteSayfa s;
        QVERIFY(yaz(s, a));
        QCOMPARE(s.duzen().last(), ayBlogu({u"14 Ara 2026 · 50 dk · 1. Bölüm → 2. Bölüm"_s}));
        Kurulum b = gunlukKurulumu();   // cihaz B: A'nın günü yerelinde 10 dk'da kalmış; kendi 10 dk'sı
        b.okuma->yerelKatkilar.clear();
        b.okuma->yerelKatkilar[GUN][cihazA()] = katki(an(2026, 12, 14, 9, 30), 10, 0, 0);
        b.okuma->yerelKatkilar[GUN][cihazB()] = katki(an(2026, 12, 14, 22, 0), 10, 1, 3);
        QVERIFY(yaz(s, b));
        const QString birlesik = ayBlogu({u"14 Ara 2026 · 1 sa · 1. Bölüm → 4. Bölüm"_s});
        QCOMPARE(s.duzen().last(), birlesik);
        EslemeKaydi kayit = s.kayit();
        QCOMPARE(kayit.katkilar().value(GUN).value(cihazA()), a.okuma->yerelKatkilar[GUN][cihazA()]);
        QCOMPARE(kayit.katkilar().value(GUN).value(cihazB()), b.okuma->yerelKatkilar[GUN][cihazB()]);
        // A ve B sırayla yeniden yazar: işlem yok.
        const int once = s.yamaSayisi + s.eklemeSayisi;
        QVERIFY(yaz(s, a));
        QVERIFY(yaz(s, b));
        QCOMPARE(s.yamaSayisi + s.eklemeSayisi, once);
        QCOMPARE(s.duzen().last(), birlesik);
        QCOMPARE(s.kayit().yaz(), kayit.yaz());
        // A'nın günü B'nin yerelinde kayıttakinden uzun: yereldeki.
        b.okuma->yerelKatkilar[GUN][cihazA()] = katki(an(2026, 12, 14, 9, 30), 55, 0, 1);
        QVERIFY(yaz(s, b));
        QCOMPARE(s.duzen().last(), ayBlogu({u"14 Ara 2026 · 1 sa 5 dk · 1. Bölüm → 4. Bölüm"_s}));
        QCOMPARE(s.kayit().katkilar().value(GUN).value(cihazA()), b.okuma->yerelKatkilar[GUN][cihazA()]);
        // Süre eşit, öbür alanlar farklı: yereldeki.
        b.okuma->yerelKatkilar[GUN][cihazA()] = katki(an(2026, 12, 14, 9, 35), 55, 0, 2);
        QVERIFY(yaz(s, b));
        QCOMPARE(s.kayit().katkilar().value(GUN).value(cihazA()), b.okuma->yerelKatkilar[GUN][cihazA()]);
    }

    // C7: günlüklü (s:3) kayıtta ay parçası eksikken günlüğe dokunulmaz (ekleme, güncelleme, silme yok), kayıttaki günlük aynen
    // taşınır; bitirme, okuma sayısı ve Durum o yazımda yazılmaz; öbür özellikler ve bölümler yazılır.
    void test_eksik_ay_parcasinda_gunluge_dokunulmaz()
    {
        Kurulum k = gunlukKurulumu();
        ocak3Ekle(&k);
        SahteSayfa s;
        QVERIFY(yaz(s, k));
        const EslemeKaydi once = s.kayit();
        const QStringList gunluk = s.duzen().mid(s.duzen().size() - 3);
        const QString parca = ayParcasi(s, u"2026-12"_s);
        QVERIFY(!parca.isEmpty());
        QVERIFY(ayParcasi(s, u"2027-01"_s) != parca);   // sınama iki ayın ayrı parçalarda olmasına dayanır
        s.ozellikler[parca] = QString();   // parça inmemiş
        const EslemeKaydi eksik = s.kayit();
        QVERIFY(eksik.eksikParca && !eksik.bozuk);
        QVERIFY(!eksik.gunluk.aylar.contains(u"2026-12"_s));
        // Yeni gün, yeni ay, kitabın bitişi, yeni bölüm.
        aralik15Ekle(&k);
        k.okuma->yerelKatkilar[u"2027-02-01"_s][cihazA()] = katki(an(2027, 2, 1, 9, 0), 30, 2, 3);
        k.okuma->okunanKayitlari << OkunanBolumKaydi{2, an(2027, 2, 1, 9, 0), an(2027, 2, 1, 9, 10)}
                                 << OkunanBolumKaydi{3, an(2027, 2, 1, 9, 10), an(2027, 2, 1, 9, 30)};
        k.okuma->ilerleme = 1.0;
        k.okuma->sonOkuma = an(2027, 2, 1, 9, 30);
        k.okunan << 2;
        const SayfaYazimi y = hesapla(s, k);
        for (const QString& id : {once.gunluk.baslik, once.gunluk.aylar[u"2026-12"_s].blok, once.gunluk.aylar[u"2027-01"_s].blok})
            QVERIFY(!dokunur(y.islemler, id));
        QVERIFY(yaz(s, k));
        QCOMPARE(s.duzen().mid(s.duzen().size() - 3), gunluk);
        QCOMPARE(gunlukBasligiSayisi(s), 1);
        QVERIFY(s.duzen().join(u'\n').contains(u"Epsilon bir."_s));   // yeni bölüm yazıldı
        QCOMPARE(s.ozellikler.value(u"okur_durum"_s).toString(), u"Okunuyor"_s);
        QVERIFY(!s.ozellikler.contains(u"okur_bitirme"_s));
        QCOMPARE(s.ozellikler.value(u"okur_okuma_sayisi"_s).toInt(), 0);
        QCOMPARE(s.ozellikler.value(u"okur_ilerleme"_s).toInt(), 100);
        QCOMPARE(s.ozellikler.value(u"okur_son_okuma"_s).toString(), u"2027-02-01T06:30:00Z"_s);
        const EslemeKaydi sonra = s.kayit();
        QCOMPARE(sonra.gunluk.baslik, once.gunluk.baslik);
        QCOMPARE(sonra.gunluk.aylar.value(u"2027-01"_s).blok, once.gunluk.aylar[u"2027-01"_s].blok);
        QCOMPARE(sonra.gunluk.aylar.value(u"2027-01"_s).katkilar, once.gunluk.aylar[u"2027-01"_s].katkilar);
        QVERIFY(sonra.bitirmeler.isEmpty());
        QVERIFY(!sonra.gunluk.aylar.contains(u"2027-02"_s));
        QVERIFY(sonra.elle.isEmpty());
    }

    // A3-17: eksik parçalı kaydın onarımı okunabilen ayları ve bitirmeyi düşürmez. Onarımdan sonra parçası kaybolan ayın
    // sayfadaki (artık sahipsiz) bloğu, yalnız günlük bölümünün içindeyse ve metni Okur'un o ay için ürettiği metne birebir
    // eşitse (bugünkü ya da önceki hesap: bugünkü satırların baştan bir kısmı) benimsenir. Değilse ona dokunulmaz, ay yeni
    // blokla yazılır (ayın çift görünmesi kabul).
    void test_onarimdan_sonra_ay_blogu_data()
    {
        QTest::addColumn<QString>("durum");
        QTest::newRow("ayni metin: benimsenir") << u"ayni"_s;
        QTest::newRow("onceki hesap: benimsenir, guncellenir") << u"onceki"_s;
        QTest::newRow("elle degismis: yeni blok") << u"elle"_s;
        QTest::newRow("ayni gunun satiri degismis: yeni blok") << u"satir"_s;
        QTest::newRow("satir ortasinda biten onek: yeni blok") << u"yarim"_s;
        QTest::newRow("gunlugun disinda: yeni blok") << u"disarida"_s;
        QTest::newRow("paragraf degil: yeni blok") << u"tur"_s;
    }
    void test_onarimdan_sonra_ay_blogu()
    {
        QFETCH(QString, durum);
        // 14 Ara'da okundu, 3 Oca'da kitap bitti.
        Kurulum k = gunlukKurulumu();
        ocak3Ekle(&k);
        const qint64 bitis = an(2027, 1, 3, 22, 10);
        k.okuma->okunanKayitlari << OkunanBolumKaydi{2, an(2027, 1, 3, 21, 0), an(2027, 1, 3, 21, 30)}
                                 << OkunanBolumKaydi{3, an(2027, 1, 3, 21, 30), bitis};
        k.okuma->ilerleme = 1.0;
        k.okuma->sonOkuma = bitis;
        k.okunan << 2;
        SahteSayfa s;
        QVERIFY(yaz(s, k));
        const EslemeKaydi once = s.kayit();
        QCOMPARE(once.bitirmeler, (QList<Bitirme>{{bitis, 3}}));
        const QString eskiBlok = once.gunluk.aylar[u"2026-12"_s].blok;
        const QString eskiSatir = ayBlogu({ARALIK_14});
        QCOMPARE(s.duzen().count(eskiSatir), 1);
        const QString parca = ayParcasi(s, u"2026-12"_s);
        QVERIFY(!parca.isEmpty() && ayParcasi(s, u"2027-01"_s) != parca);
        s.ozellikler[parca] = QString();   // Aralık'ın parçası kayboldu
        QVERIFY(s.kayit().eksikParca);

        // Onarım yazımı: günlüğe dokunulmaz; okunabilen ay, başlık ve bitirme kayıtta kalır; kayıt tamamlanır.
        const QStringList duzen = s.duzen();
        QVERIFY(yaz(s, k));
        QCOMPARE(s.duzen(), duzen);
        const EslemeKaydi onarilan = s.kayit();
        QVERIFY(!onarilan.bozuk && !onarilan.eksikParca);
        QCOMPARE(onarilan.bitirmeler, once.bitirmeler);
        QCOMPARE(onarilan.gunluk.baslik, once.gunluk.baslik);
        QCOMPARE(onarilan.gunluk.aylar.keys(), QStringList{u"2027-01"_s});
        QCOMPARE(onarilan.gunluk.aylar[u"2027-01"_s].blok, once.gunluk.aylar[u"2027-01"_s].blok);
        QCOMPARE(onarilan.gunluk.aylar[u"2027-01"_s].katkilar, once.gunluk.aylar[u"2027-01"_s].katkilar);
        QCOMPARE(s.ozellikler.value(u"okur_bitirme"_s).toString(), u"2027-01-03T19:10:00Z"_s);
        QCOMPARE(s.ozellikler.value(u"okur_okuma_sayisi"_s).toInt(), 1);
        QCOMPARE(s.ozellikler.value(u"okur_durum"_s).toString(), u"Bitti"_s);

        // Sonraki yazım: Aralık yeniden yazılacak.
        QString yeniSatir = eskiSatir, kalanSatir = eskiSatir;
        if (durum == u"onceki"_s) {
            aralik15Ekle(&k);
            yeniSatir = ayBlogu({ARALIK_14, ARALIK_15});
        } else if (durum == u"elle"_s) {
            QVERIFY(kullanici(s, metinYap(eskiBlok, ayMetni({ARALIK_14}) + u" okudum"_s)));
            kalanSatir = eskiSatir + u" okudum"_s;
        } else if (durum == u"satir"_s) {
            k.okuma->yerelKatkilar[u"2026-12-14"_s][cihazA()] = katki(an(2026, 12, 14, 9, 30), 30, 0, 1);
            yeniSatir = ayBlogu({u"14 Ara 2026 · 30 dk · 1. Bölüm → 2. Bölüm"_s});
        } else if (durum == u"yarim"_s) {
            // Kullanıcı satırın sonunu silmiş: önek ama satır sınırında bitmiyor, Okur'un ürettiği bir metin değil.
            QVERIFY(kullanici(s, metinYap(eskiBlok, kacis(u"14 Ara 2026 · 25 dk"_s))));
            kalanSatir = u"0|paragraph|"_s + kacis(u"14 Ara 2026 · 25 dk"_s);
        } else if (durum == u"disarida"_s) {
            QVERIFY(kullanici(s, tasi(eskiBlok, {{u"position"_s, u"first"_s}})));
        } else if (durum == u"tur"_s) {
            QVERIFY(kullanici(s, QJsonObject{{u"op"_s, u"update_block"_s}, {u"id"_s, eskiBlok}, {u"set"_s, QJsonObject{{u"type"_s, u"quote"_s}}}}));
            kalanSatir = u"0|quote|"_s + ayMetni({ARALIK_14});
        }
        const bool benimsenir = durum == u"ayni"_s || durum == u"onceki"_s;
        const int blokSayisi = int(s.duzen().size());
        const SayfaYazimi y = hesapla(s, k);
        if (benimsenir) {
            QCOMPARE(blokIslemleri(y.islemler), durum == u"ayni"_s ? QStringList{} : QStringList{u"update_block"_s});
        } else {
            QVERIFY(!dokunur(y.islemler, eskiBlok));
            QCOMPARE(blokIslemleri(y.islemler), QStringList{u"insert_blocks"_s});
            QCOMPARE(eklemeIslemi(y.islemler).value(u"after"_s).toString(), once.gunluk.baslik);
        }
        QVERIFY(yaz(s, k));
        const EslemeKaydi sonra = s.kayit();
        QVERIFY(!sonra.bozuk && !sonra.eksikParca);
        QCOMPARE(gunlukBasligiSayisi(s), 1);
        const QString blok = sonra.gunluk.aylar.value(u"2026-12"_s).blok;
        if (benimsenir) {
            QCOMPARE(blok, eskiBlok);
            QCOMPARE(int(s.duzen().size()), blokSayisi);
            QCOMPARE(s.duzen().count(yeniSatir), 1);
        } else {
            QVERIFY(!blok.isEmpty() && blok != eskiBlok);
            QVERIFY(!sonra.kimlikler().contains(eskiBlok));
            QCOMPARE(int(s.duzen().size()), blokSayisi + 1);
            // Eski blok olduğu gibi, yerinde; ay iki kez görünebilir.
            QCOMPARE(s.duzen().count(kalanSatir), kalanSatir == yeniSatir ? 2 : 1);
            QCOMPARE(s.duzen().count(yeniSatir), kalanSatir == yeniSatir ? 2 : 1);
            if (durum == u"disarida"_s) QCOMPARE(s.duzen().first(), eskiSatir);
        }
        QCOMPARE(sonra.katkilar().value(u"2026-12-14"_s).value(cihazA()), k.okuma->yerelKatkilar[u"2026-12-14"_s][cihazA()]);
        QCOMPARE(sonra.gunluk.aylar[u"2027-01"_s].blok, once.gunluk.aylar[u"2027-01"_s].blok);
        QCOMPARE(sonra.bitirmeler, once.bitirmeler);
        const int n = s.yamaSayisi + s.eklemeSayisi;
        QVERIFY(yaz(s, k));
        QCOMPARE(s.yamaSayisi + s.eklemeSayisi, n);
    }

    // A3-8: okunamayan ay girdisi bayt bayt korunur; yalnız o ayın bloğuna ve girdisine dokunulmaz. Öbür aylar, yeni ay, bütün
    // özellikler (Durum dahil), bölümler yazılır; kayıt eksik parçalı sayılmaz.
    void test_okunamayan_ayda_yalniz_o_aya_dokunulmaz()
    {
        Kurulum k = gunlukKurulumu();
        ocak3Ekle(&k);
        SahteSayfa s;
        QVERIFY(yaz(s, k));
        const EslemeKaydi once = s.kayit();
        const QString aralik = once.gunluk.aylar[u"2026-12"_s].blok;
        // Aralık girdisinin katkısı bozulur (dizi boyu 5 değil).
        const QString parca = ayParcasi(s, u"2026-12"_s);
        QJsonObject p = QJsonDocument::fromJson(s.ozellikler.value(parca).toString().toUtf8()).object();
        QJsonObject aylar = p.value(u"a"_s).toObject(), girdi = aylar.value(u"2026-12"_s).toObject(), c = girdi.value(u"c"_s).toObject();
        c[u"14"_s] = QJsonObject{{cihazA(), QJsonArray{1, 2, 3}}};
        girdi[u"c"_s] = c;
        aylar[u"2026-12"_s] = girdi;
        p[u"a"_s] = aylar;
        s.ozellikler[parca] = QString::fromUtf8(QJsonDocument(p).toJson(QJsonDocument::Compact));
        const EslemeKaydi bozuk = s.kayit();
        QVERIFY(bozuk.gunlukEksik() && !bozuk.eksikParca && !bozuk.bozuk);
        QVERIFY(bozuk.kimlikler().contains(aralik));
        const QJsonValue ham = ayGirdisi(s, u"2026-12"_s);
        // Aralık'a yeni gün, Ocak'a yeni gün, yeni ay (Şubat), kitabın bitişi, yeni bölüm.
        aralik15Ekle(&k);
        k.okuma->yerelKatkilar[u"2027-01-04"_s][cihazA()] = katki(an(2027, 1, 4, 8, 0), 12, 3, 3);
        k.okuma->yerelKatkilar[u"2027-02-01"_s][cihazA()] = katki(an(2027, 2, 1, 9, 0), 30, 2, 3);
        k.okuma->okunanKayitlari << OkunanBolumKaydi{2, an(2027, 2, 1, 9, 0), an(2027, 2, 1, 9, 10)}
                                 << OkunanBolumKaydi{3, an(2027, 2, 1, 9, 10), an(2027, 2, 1, 9, 30)};
        k.okuma->ilerleme = 1.0;
        k.okuma->sonOkuma = an(2027, 2, 1, 9, 30);
        k.okunan << 2;
        const SayfaYazimi y = hesapla(s, k);
        QVERIFY(!dokunur(y.islemler, aralik));
        // Ay hem okunabilen hem okunamayan girdi olmaz (yeni katkı okunamayan ayın girdisine katılmaz); bloğu sahiplidir,
        // "sayfada kalan eski Okur bloğu" (e) sayılmaz.
        QVERIFY(!y.yeniKayit.gunluk.aylar.contains(u"2026-12"_s));
        QVERIFY(y.yeniKayit.gunluk.okunamayan.contains(u"2026-12"_s));
        for (const auto& e : y.yeniKayit.eski) QVERIFY(e.toggle != aralik && !e.metin.contains(aralik));
        QVERIFY(yaz(s, k));
        const QStringList d = s.duzen();
        QCOMPARE(d.mid(d.size() - 4),
            (QStringList{gunlukBasligi(), ayBlogu({ARALIK_14}), ayBlogu({OCAK_3, u"4 Oca 2027 · 12 dk · 4. Bölüm"_s}),
                ayBlogu({u"1 Şub 2027 · 30 dk · 3. Bölüm → 4. Bölüm · Kitabı bitirdin"_s})}));
        QVERIFY(d.join(u'\n').contains(u"Epsilon bir."_s));
        QCOMPARE(ayGirdisi(s, u"2026-12"_s), ham);   // girdi aynen
        const EslemeKaydi sonra = s.kayit();
        QVERIFY(sonra.gunlukEksik() && !sonra.eksikParca);
        QVERIFY(sonra.kimlikler().contains(aralik));
        QCOMPARE(sonra.bitirmeler.size(), 1);
        QCOMPARE(s.ozellikler.value(u"okur_durum"_s).toString(), u"Bitti"_s);
        QCOMPARE(s.ozellikler.value(u"okur_okuma_sayisi"_s).toInt(), 1);
        QCOMPARE(gunlukBasligiSayisi(s), 1);
        const int islem = s.yamaSayisi + s.eklemeSayisi;
        QVERIFY2(hesapla(s, k).islemler.isEmpty(), qPrintable(islemTurleri(hesapla(s, k).islemler).join(u',')));
        QVERIFY(yaz(s, k));
        QCOMPARE(s.yamaSayisi + s.eklemeSayisi, islem);
        // Kullanıcı o ayın bloğunu silse de yenisi eklenmez (girdi okunamıyor).
        QVERIFY(kullanici(s, sil(aralik)));
        QVERIFY(yaz(s, k));
        QCOMPARE(s.duzen().mid(s.duzen().size() - 3).first(), gunlukBasligi());
        QCOMPARE(ayGirdisi(s, u"2026-12"_s), ham);
    }

    // Yarıda kesilen günlük eklemesi yeniden koşunca kopya bırakmaz: yanıtı kaybolan (uygulanmış), düşen (uygulanmamış),
    // kimlikleri eksik dönen ekleme ve eklemeden sonra düşen kayıt yazımı.
    void test_yarida_kesilen_gunluk_yazimi_yeniden_kosar_data()
    {
        QTest::addColumn<int>("tur");
        QTest::newRow("ekleme düştü") << 0;
        QTest::newRow("yanıt kayboldu") << 1;
        QTest::newRow("kimlikler eksik") << 2;
        QTest::newRow("kayıt yazımı düştü") << 3;
    }
    void test_yarida_kesilen_gunluk_yazimi_yeniden_kosar()
    {
        QFETCH(int, tur);
        Kurulum k;
        SahteSayfa s;
        QVERIFY(yaz(s, k));   // günlüksüz sayfa
        k = gunlukKurulumu();
        ocak3Ekle(&k);
        const QStringList temiz = temizDuzen(k);
        if (tur == 3) {
            const int sira = kayitYamasiSirasi(s, k);   // eşleme kaydını (ve özellikleri) taşıyan yama
            QVERIFY(sira > 0);
            s.yamaHatasi = s.yamaSayisi + sira;
        } else {
            s.ekleHatasi = s.eklemeSayisi + 1;
            s.ekleKesintisi = tur == 0 ? SahteSayfa::Kesinti::Dusur : tur == 1 ? SahteSayfa::Kesinti::YanitKayip : SahteSayfa::Kesinti::EksikKimlik;
        }
        QString hata;
        QVERIFY(!yaz(s, k, &hata));
        QVERIFY(yaz(s, k));
        QCOMPARE(s.duzen(), temiz);
        QCOMPARE(gunlukBasligiSayisi(s), 1);
        const EslemeKaydi kayit = s.kayit();
        QVERIFY(!kayit.gunluk.baslik.isEmpty());
        QCOMPARE(kayit.gunluk.aylar.size(), 2);
        QVERIFY(kayit.eski.isEmpty());
        const int once = s.yamaSayisi + s.eklemeSayisi;
        QVERIFY(yaz(s, k));
        QCOMPARE(s.yamaSayisi + s.eklemeSayisi, once);
        // Bir sonraki ay eklemesi de kesilir: yine tek kopya.
        k.okuma->yerelKatkilar[u"2027-02-01"_s][cihazA()] = katki(an(2027, 2, 1, 9, 0), 30, 2, 3);
        if (tur == 3) {
            s.yamaHatasi = s.yamaSayisi + kayitYamasiSirasi(s, k);
        } else {
            s.ekleHatasi = s.eklemeSayisi + 1;
        }
        QVERIFY(!yaz(s, k, &hata));
        QVERIFY(yaz(s, k));
        QCOMPARE(s.duzen(), temizDuzen(k));
    }

    // Yanıtı kaybolan günlük eklemesi yeniden koşmadan önce aynı gün biraz daha okundu (ayın satırı değişti): niyetle bulunan
    // blok artık istenenle birebir değil ama Okur'un eklediği blokla birebir (izdeki üretim özeti; A3-17'nin "önceki hesap"ı) —
    // Okur'undur, güncellenir; ay ikilenmez.
    void test_kesilen_eklemeden_sonra_satiri_degisen_ay_ikilenmez()
    {
        Kurulum k;
        SahteSayfa s;
        QVERIFY(yaz(s, k));
        k = gunlukKurulumu();
        s.ekleHatasi = s.eklemeSayisi + 1;
        s.ekleKesintisi = SahteSayfa::Kesinti::YanitKayip;
        QString hata;
        QVERIFY(!yaz(s, k, &hata));
        const QString ay = metniOlanBlok(s, ayMetni({ARALIK_14}));   // eklenmiş ama kayda girmemiş ay bloğu
        QVERIFY(!ay.isEmpty());
        k.okuma->yerelKatkilar[u"2026-12-14"_s][cihazA()] = katki(an(2026, 12, 14, 9, 30), 30, 0, 1);
        const QString yeni = ayBlogu({u"14 Ara 2026 · 30 dk · 1. Bölüm → 2. Bölüm"_s});
        QVERIFY(yaz(s, k));
        QCOMPARE(s.duzen(), temizDuzen(k));
        QCOMPARE(s.duzen().count(yeni), 1);
        QCOMPARE(s.duzen().count(ayBlogu({ARALIK_14})), 0);
        QCOMPARE(gunlukBasligiSayisi(s), 1);
        QCOMPARE(s.kayit().gunluk.aylar[u"2026-12"_s].blok, ay);
        QVERIFY(hesapla(s, k).islemler.isEmpty());
    }

    // Art arda iki belirsiz kesinti: niyetle bulunan ay bloğu izde şüpheli kalır. Kullanıcı o bloğu sonra değiştirirse blok ne
    // istenenle ne Okur'un eklediğiyle birebirdir: kullanıcınındır (A2-20) — dokunulmaz, ay yeni blokla yazılır.
    void test_supheli_gunluk_blogu_degismisse_kullanicinin()
    {
        Kurulum k;
        SahteSayfa s;
        QVERIFY(yaz(s, k));
        k = gunlukKurulumu();
        s.ekleHatasi = s.eklemeSayisi + 1;
        s.ekleKesintisi = SahteSayfa::Kesinti::YanitKayip;
        QString hata;
        QVERIFY(!yaz(s, k, &hata));
        const QString ay = metniOlanBlok(s, ayMetni({ARALIK_14}));
        QVERIFY(!ay.isEmpty());
        s.yamaHatasi = s.yamaSayisi + 1;   // ikinci deneme: bloklar niyetle bulunur, sonraki yama düşer
        QVERIFY(!yaz(s, k, &hata));
        QVERIFY2(s.defter.value(u"yetim"_s).contains(ay), qPrintable(s.defter.value(u"yetim"_s)));   // izde, şüpheli
        QVERIFY(!s.kayit().kimlikler().contains(ay));
        QVERIFY(kullanici(s, metinYap(ay, u"Kendi satırım"_s)));
        QVERIFY(yaz(s, k));
        QCOMPARE(s.metni(ay), u"Kendi satırım"_s);
        QVERIFY(!dokunur(s.yamalar, ay));
        QVERIFY(!s.kayit().kimlikler().contains(ay));
        QCOMPARE(s.duzen().count(ayBlogu({ARALIK_14})), 1);
        QCOMPARE(gunlukBasligiSayisi(s), 1);
        QVERIFY(hesapla(s, k).islemler.isEmpty());
    }

    // Kullanıcı günlüğü sayfanın başına (yer imlerinin önüne) almış. Yer imlerinin ardındaki kullanıcı bloğu günlüğün ardı
    // sayılmaz, sayfa başının bloğudur: silinen ilk bölüm yeniden yazılırken onun ardına girer (günlük yokken olduğu gibi).
    void test_basa_alinan_gunlukten_sonraki_blok_sayfa_basinin()
    {
        Kurulum k = gunlukKurulumu();
        SahteSayfa s;
        QVERIFY(yaz(s, k));
        const QStringList temiz = s.duzen();
        const EslemeKaydi once = s.kayit();
        const QString ay = once.gunluk.aylar[u"2026-12"_s].blok;
        QVERIFY(kullanici(s, tasi(once.gunluk.baslik, {{u"position"_s, u"first"_s}})));
        QVERIFY(kullanici(s, tasi(ay, {{u"after"_s, once.gunluk.baslik}})));
        const QString benim = s.kullaniciEkle(QJsonObject{{u"after"_s, once.yerImleri.liste}}, u"Başa yazdım"_s);
        QVERIFY(!benim.isEmpty());
        QVERIFY2(hesapla(s, k).islemler.isEmpty(), qPrintable(islemTurleri(hesapla(s, k).islemler).join(u',')));
        const QStringList tasinmis = s.duzen();
        QCOMPARE(tasinmis.mid(0, 5),
            (QStringList{gunlukBasligi(), ayBlogu({ARALIK_14}), temiz[0], temiz[1], u"0|paragraph|Başa yazdım"_s}));
        for (const QString& c : QStringList(s.d[once.bolumler[0].toggle].cocuk)) QVERIFY(kullanici(s, sil(c)));
        QVERIFY(kullanici(s, sil(once.bolumler[0].toggle)));
        QVERIFY(s.duzen() != tasinmis);
        QVERIFY(yaz(s, k));
        QCOMPARE(s.duzen(), tasinmis);   // bölüm kullanıcının bloğunun ardına, eski yerine
        const QStringList dokunulan = tasinanVeSilinenler(s.yamalar);
        for (const QString& id : {benim, ay, once.gunluk.baslik}) QVERIFY(!dokunulan.contains(id));
    }

    // Sayfada duran günlüğe yeni ay eklemesi de bütçeye bağlıdır: bütçeyi bölüm işleri bitirdiyse ay bu işte eklenmez (iş
    // eksik kalır, kayıtta ayın bloğu boş), sonraki işte eklenir.
    void test_gunluk_eklemesi_butceyi_asmaz()
    {
        Kurulum k = gunlukKurulumu();
        SahteSayfa s;
        QVERIFY(yaz(s, k));
        ocak3Ekle(&k);
        k.okunan << 2;
        const auto ocakYazilir = [](const SayfaYazimi& y) {
            for (const QJsonObject& o : y.islemler)
                if (QString::fromUtf8(QJsonDocument(o).toJson()).contains(u"3 Oca 2027"_s)) return true;
            return false;
        };
        const SayfaYazimi y = hesapla(s, k, 2);
        QVERIFY(y.eksik);
        QVERIFY(!y.islemler.isEmpty());   // bütçe bölüm işine gitti
        QVERIFY(!ocakYazilir(y));
        QVERIFY(y.yeniKayit.gunluk.aylar.value(u"2027-01"_s).blok.isEmpty());
        QVERIFY(ocakYazilir(hesapla(s, k)));
    }

    // Satırı olmayan ay (hesap böyle bir ay üretmez; kaynak yine de verirse) blok olmaz, kayda girmez.
    void test_satirsiz_ay_blok_olmaz()
    {
        Kurulum k = gunlukKurulumu();
        SahteSayfa s;
        QVERIFY(yaz(s, k));
        IcerikKaynagi ic = k.icerik();
        const auto asil = ic.okuma;
        ic.okuma = [asil](const EslemeKaydi& kayit) {
            KitapOkumasi o = asil(kayit);
            o.aylar << GunlukAyi{u"2027-03"_s, {}};
            return o;
        };
        const QJsonObject o = *s.oku(nullptr);
        const QJsonObject oz = o.value(u"properties"_s).toObject();
        const SayfaYazimi y = SayfaYazici::hesapla(k.plan(), EslemeKaydi::parcalardan(oz), o.value(u"blocks"_s).toArray(), ic, oz, INT_MAX);
        QVERIFY2(y.islemler.isEmpty(), qPrintable(islemTurleri(y.islemler).join(u',')));
        QVERIFY(!y.yeniKayit.gunluk.aylar.contains(u"2027-03"_s));
    }

    // Okur'un hiç yazmadığı (kayıtta olmayan) özelliği kullanıcı önceden doldurmuş: ezilmez, elle sayılır; öbürleri yazılır.
    void test_onceden_doldurulmus_okuma_ozelligi_ezilmez()
    {
        Kurulum eski;   // günlüksüz (Aşama 2) sayfa
        SahteSayfa s;
        QVERIFY(yaz(s, eski));
        QVERIFY(!s.kayit().ozellikler.contains(u"okur_ilerleme"_s));
        s.ozellikler[u"okur_ilerleme"_s] = 77;
        const Kurulum k = gunlukKurulumu();
        QVERIFY(yaz(s, k));
        QCOMPARE(s.ozellikler.value(u"okur_ilerleme"_s).toInt(), 77);
        const EslemeKaydi kayit = s.kayit();
        QCOMPARE(kayit.elle, QStringList{u"okur_ilerleme"_s});
        QVERIFY(!kayit.ozellikler.contains(u"okur_ilerleme"_s));
        QCOMPARE(s.ozellikler.value(u"okur_durum"_s).toString(), u"Okunuyor"_s);
        QVERIFY(hesapla(s, k).islemler.isEmpty());
    }

    // Günlüğü olmayan eski kayıt (s:1 kitap, s:2 kelimeli): günlük eklenir, kayıt s:3 olur; kitap metnine ve 🔤'ya işlem yok.
    void test_s1_sayfa_yukseltilir()
    {
        Kurulum eski;
        SahteSayfa s;
        QVERIFY(yaz(s, eski));
        QCOMPARE(s.kayit().gerekliSurum(), 1);
        const EslemeKaydi once = s.kayit();
        Kurulum k = gunlukKurulumu();
        const SayfaYazimi y = hesapla(s, k);
        QCOMPARE(blokIslemleri(y.islemler), QStringList{u"insert_blocks"_s});
        for (const QString& id : kayitKimlikleri(once)) QVERIFY(!dokunur(y.islemler, id));
        QVERIFY(yaz(s, k));
        QCOMPARE(s.kayit().gerekliSurum(), 3);
        QCOMPARE(s.duzen(), temizDuzen(k));
        QCOMPARE(s.kayit().bolumler, once.bolumler);
        QCOMPARE(islemSayisi(s.yamalar, u"move_block"_s) + islemSayisi(s.yamalar, u"delete_block"_s) + islemSayisi(s.yamalar, u"update_block"_s), 0);
    }
    void test_s2_sayfa_yukseltilir()
    {
        Kurulum eski;
        KelimeAyari a;
        a.tam = true;
        a.liste = {{u"alfa"_s, u"Alfa"_s, u"nesne-alfa"_s}};
        SahteSayfa s;
        QVERIFY(kelimeYaz(s, eski, a));
        QCOMPARE(s.kayit().gerekliSurum(), 2);
        const EslemeKaydi once = s.kayit();
        Kurulum k = gunlukKurulumu();
        QVERIFY(kelimeYaz(s, k, a));
        const EslemeKaydi sonra = s.kayit();
        QCOMPARE(sonra.gerekliSurum(), 3);
        QCOMPARE(sonra.kelimeler, once.kelimeler);
        QCOMPARE(sonra.bolumler, once.bolumler);
        QCOMPARE(islemSayisi(s.yamalar, u"move_block"_s) + islemSayisi(s.yamalar, u"delete_block"_s) + islemSayisi(s.yamalar, u"update_block"_s), 0);
        QCOMPARE(gunlukBasligiSayisi(s), 1);
        QVERIFY(kelimeHesapla(s, k, a).islemler.isEmpty());
    }

    // Okuma şeması hazır değilken (durumYazilir false) Durum yazılmaz; öbür özellikler ve günlük yazılır. Hazır olunca yazılır.
    void test_durum_sema_hazir_degilken_yazilmaz()
    {
        Kurulum k = gunlukKurulumu();
        k.okuma->durumYazilir = false;
        SahteSayfa s;
        QVERIFY(yaz(s, k));
        QVERIFY(!s.ozellikler.contains(u"okur_durum"_s));
        QVERIFY(!s.kayit().ozellikler.contains(u"okur_durum"_s));
        QCOMPARE(s.ozellikler.value(u"okur_ilerleme"_s).toInt(), 42);
        QCOMPARE(gunlukBasligiSayisi(s), 1);
        QVERIFY(hesapla(s, k).islemler.isEmpty());
        k.okuma->durumYazilir = true;
        QVERIFY(yaz(s, k));
        QCOMPARE(s.ozellikler.value(u"okur_durum"_s).toString(), u"Okunuyor"_s);
        QVERIFY(s.kayit().elle.isEmpty());
    }

    // Sözlük okunamadıysa (kelimeVerisiYok) kelime sayısı o yazımda yazılmaz (K4, A2-25); okununca yazılır.
    void test_kelime_verisi_yoksa_kelime_sayisi_yazilmaz()
    {
        Kurulum k = gunlukKurulumu();
        k.okuma->kelimeSayisi = 5;
        KelimeAyari yok;
        yok.yok = true;
        SahteSayfa s;
        QVERIFY(kelimeYaz(s, k, yok));
        QVERIFY(!s.ozellikler.contains(u"okur_kelime_sayisi"_s));
        QCOMPARE(s.ozellikler.value(u"okur_not_sayisi"_s).toInt(), 1);
        QVERIFY(kelimeYaz(s, k, KelimeAyari{}));
        QCOMPARE(s.ozellikler.value(u"okur_kelime_sayisi"_s).toInt(), 5);
        k.okuma->kelimeSayisi = 6;
        QVERIFY(kelimeYaz(s, k, yok));
        QCOMPARE(s.ozellikler.value(u"okur_kelime_sayisi"_s).toInt(), 5);   // bilinmiyorken eski değer kalır
        QVERIFY(s.kayit().elle.isEmpty());
    }

    // Satırı kalmayan ayın bloğu silinir (bitirme günü başka aya kaydı, A3-15); altında kullanıcı bloğu varsa kalır.
    void test_satiri_kalmayan_ay_blogu_data()
    {
        QTest::addColumn<bool>("cocuklu");
        QTest::newRow("boş blok silinir") << false;
        QTest::newRow("altında kullanıcı bloğu varsa kalır") << true;
    }
    void test_satiri_kalmayan_ay_blogu()
    {
        QFETCH(bool, cocuklu);
        // Kitap 1 Oca 2027 00:10'da bitmiş; o günün katkısı yok (yalnız Aralık'ın katkısı): bitirme günü cihazın dilimiyle 1 Ocak.
        Kurulum k = gunlukKurulumu();
        const qint64 bitis = an(2027, 1, 1, 0, 10);
        k.okuma->okunanKayitlari << OkunanBolumKaydi{2, an(2026, 12, 31, 23, 50), an(2026, 12, 31, 23, 58)}
                                 << OkunanBolumKaydi{3, an(2026, 12, 31, 23, 58), bitis};
        SahteSayfa s;
        QVERIFY(yaz(s, k));
        QCOMPARE(s.duzen().last(), ayBlogu({u"1 Oca 2027 · Kitabı bitirdin"_s}));
        const QString ocak = s.kayit().gunluk.aylar[u"2027-01"_s].blok;
        QString alt;
        if (cocuklu) alt = s.kullaniciEkle(QJsonObject{{u"inside"_s, ocak}, {u"position"_s, u"last"_s}}, u"Bitirdim!"_s);
        // Öbür cihazın 31 Aralık gecesi süren okuması eşitlenir: bitirme o katkının gününe (31 Ara) geçer.
        k.okuma->yerelKatkilar[u"2026-12-31"_s][cihazB()] = katki(an(2026, 12, 31, 23, 50), 30, 2, 3);
        QVERIFY(yaz(s, k));
        const QStringList d = s.duzen();
        const QString aralik = ayBlogu({ARALIK_14, u"31 Ara 2026 · 30 dk · 3. Bölüm → 4. Bölüm · Kitabı bitirdin"_s});
        if (cocuklu) {
            QCOMPARE(d.mid(d.size() - 3), (QStringList{aralik, ayBlogu({u"1 Oca 2027 · Kitabı bitirdin"_s}), u"1|paragraph|Bitirdim!"_s}));
            QCOMPARE(s.kayit().gunluk.aylar.value(u"2027-01"_s).blok, ocak);
        } else {
            QCOMPARE(d.last(), aralik);
            QVERIFY(!s.d.contains(ocak));
            QVERIFY(!s.kayit().gunluk.aylar.contains(u"2027-01"_s));
        }
        QCOMPARE(s.kayit().bitirmeler, (QList<Bitirme>{{bitis, 3}}));
        const int once = s.yamaSayisi + s.eklemeSayisi;
        QVERIFY(yaz(s, k));
        QCOMPARE(s.yamaSayisi + s.eklemeSayisi, once);
    }

    // Ay anahtarı kayda yazılamayacak bitirme anı (bozuk `okunan_bolum.son`): o ayın bloğu yazılmaz, yazım düşmez, yinelenmez.
    void test_gecersiz_ay_anahtari_yazilmaz()
    {
        Kurulum k = gunlukKurulumu();
        const qint64 uzak = QDateTime(QDate(12000, 1, 1), QTime(0, 0), QTimeZone::UTC).toMSecsSinceEpoch();   // ay "12000-01"
        k.okuma->okunanKayitlari << OkunanBolumKaydi{2, an(2026, 12, 14, 10, 0), an(2026, 12, 14, 10, 5)} << OkunanBolumKaydi{3, uzak, uzak};
        SahteSayfa s;
        QVERIFY(yaz(s, k));
        QCOMPARE(s.duzen().mid(s.duzen().size() - 2), (QStringList{gunlukBasligi(), ayBlogu({ARALIK_14})}));
        const EslemeKaydi kayit = s.kayit();
        QVERIFY(!kayit.bozuk && !kayit.eksikParca && !kayit.gunlukEksik());
        QCOMPARE(kayit.bitirmeler.size(), 1);
        QCOMPARE(kayit.gunluk.aylar.keys(), QStringList{u"2026-12"_s});
        const int once = s.yamaSayisi + s.eklemeSayisi;
        QVERIFY(yaz(s, k));
        QCOMPARE(s.yamaSayisi + s.eklemeSayisi, once);
    }

    // Küçük bütçe: günlük parça parça yazılır (devamVar), sonunda temiz yazımla aynı; hiçbir ara adım kopya bırakmaz.
    void test_gunluk_kucuk_butceyle_tamamlanir()
    {
        Kurulum k = gunlukKurulumu();
        ocak3Ekle(&k);
        k.okuma->yerelKatkilar[u"2027-02-01"_s][cihazA()] = katki(an(2027, 2, 1, 9, 0), 30, 2, 3);
        const QStringList temiz = temizDuzen(k);
        SahteSayfa s;
        bool devam = true;
        int tur = 0;
        for (; devam && tur < 200; ++tur) {
            QVERIFY(yaz(s, k, nullptr, {}, 3, &devam));
            QVERIFY(gunlukBasligiSayisi(s) <= 1);
        }
        QVERIFY(!devam);
        QCOMPARE(s.duzen(), temiz);
        // Var olan günlüğe küçük bütçeyle iki yeni ay ve bir güncelleme.
        aralik15Ekle(&k);
        k.okuma->yerelKatkilar[u"2026-11-30"_s][cihazB()] = katki(an(2026, 11, 30, 8, 0), 5, 0, 0);
        k.okuma->yerelKatkilar[u"2027-03-01"_s][cihazA()] = katki(an(2027, 3, 1, 9, 0), 30, 2, 3);
        devam = true;
        for (tur = 0; devam && tur < 200; ++tur) QVERIFY(yaz(s, k, nullptr, {}, 1, &devam));
        QVERIFY(!devam);
        QCOMPARE(s.duzen(), temizDuzen(k));
        QCOMPARE(gunlukBasligiSayisi(s), 1);
    }
};

#ifdef KELAM_ORTAK_URETICI
QObject* ortakSinamasiSayfa() { return new TstAnytypeSayfa; }   // tst_anytype_ortak senaryoları kaydederek koşar
#else
QTEST_GUILESS_MAIN(TstAnytypeSayfa)
#endif
#include "tst_anytype_sayfa.moc"

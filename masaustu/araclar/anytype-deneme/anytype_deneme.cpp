// kelam-anytype-deneme: Anytype motoruna karşı Aşama 0 denemeleri (Okur × Anytype, tasarım §6, §8.3, §11).
// Geliştirici aracıdır: derlenir, ctest'e girmez, pakete girmez. Motor: anytype-heart grpc-server.
//
//   kelam-anytype-deneme <kip> --motor <grpc-server> --dizin <çalışma> [seçenekler]
//     ag             --ifade-dosyasi <yol> [--davet-dosyasi <yol>]
//                    Varsayılan Anytype ağında "Okur Deneme" alanı: Sözler'in ilk 3 bölümünden §6.1 düzeninde
//                    örnek Kitap sayfası + o bölümlerdeki bütün anlamlı kelimelerin Kelime sayfaları + "Lügat"
//                    koleksiyonu; eşitlemeyi bekler; davet bağlantısını basar (kullanıcının telefonu/masaüstü için).
//     basarim        --ifade-dosyasi <yol> [--rapor <md>] [--davet-dosyasi <yol>]
//                    Aynı hesapta ayrı "Okur Başarım" alanı: Sözler'in TAMAMI tek Kitap sayfasında + bütün anlamlı
//                    kelimelerin Kelime sayfaları. Süre/nesne/blok/bellek ölçümü rapora yazılır.
//     yerel-basarim  [--rapor <md>]      `basarim`'ın aynısı, YalnizYerel hesapta (ağ yok, davet yok).
//     davet          --ifade-dosyasi <yol> [--alan-adi <ad>] [--davet-dosyasi <yol>]   var olan alan için yalnız davet
//     css            --cikti <yol> [--yazi-tipi <ttf>] [--mevcut <custom.css>]
//                    OzelCss ile örnek custom.css (Herkul Mushaf gömülü).
//   Ortak: --kelime-sinir <N> (yalnız geliştirme: ilk N kelime), --esitleme-sn <sn> (eşitleme bekleme tavanı).
//
// İfade (kurtarma cümlesi), JSON API anahtarı ve oturum belirteci hiçbir yere yazdırılmaz; ifade yalnız
// --ifade-dosyasi'na (0600) yazılır. Davet bağlantısı kullanıcıya verilmek içindir, basılır.

#include "cekirdek/Kaynaklar.h"
#include "cekirdek/anytype/AnyBlockCevirici.h"
#include "cekirdek/anytype/AnytypeIstemcisi.h"
#include "cekirdek/anytype/OzelCss.h"
#include "cekirdek/arama/Katlama.h"
#include "cekirdek/kulliyat/Kulliyat.h"

#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QDirIterator>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QSaveFile>
#include <QTimer>

#include <algorithm>
#include <cstdio>

using namespace kelam;
using namespace kelam::anytype;
using namespace Qt::StringLiterals;

namespace {

constexpr const char* kKitapKimligi = "herkul:risale:sozler";

// ----------------------------------------------------------------------------------------- yardımcılar

void yaz(const QString& s)
{
    std::fputs((s + u'\n').toUtf8().constData(), stdout);
    std::fflush(stdout);
}

[[noreturn]] void bitir(const QString& ileti, int kod = 1)
{
    std::fputs((u"HATA: "_s + ileti + u'\n').toUtf8().constData(), stderr);
    std::exit(kod);
}

void bekle(int ms)
{
    QEventLoop d;
    QTimer::singleShot(ms, &d, &QEventLoop::quit);
    d.exec();
}

QJsonObject blok(const QString& tur, const QString& metin, int girinti = 0, const QString& id = {})
{
    QJsonObject o{{u"type"_s, tur}, {u"text"_s, metin}};
    if (girinti > 0)
        o[u"indent"_s] = girinti;
    if (!id.isEmpty())
        o[u"id"_s] = id;
    return o;
}

QString soluk(const QString& metin)
{
    return u"<font color=\"grey\">"_s + metin + u"</font>"_s;
}

QString baglanti(const QString& etiket, const QString& nesne)
{
    return nesneBaglantisi(etiket, nesne);   // kimlik çeviricideki gibi yüzde-kodlanır
}

QString kisalt(const QString& s, int sozcuk)
{
    const QStringList w = s.simplified().split(u' ', Qt::SkipEmptyParts);
    QString r = w.mid(0, sozcuk).join(u' ');
    while (!r.isEmpty() && (r.back().isPunct()))
        r.chop(1);
    return w.size() > sozcuk ? r + u"…"_s : r;
}

qint64 proc(qint64 pid, const char* alan)
{
    if (pid <= 0)
        return -1;
    QFile f(u"/proc/%1/status"_s.arg(pid));
    if (!f.open(QIODevice::ReadOnly))
        return -1;
    for (const QByteArray& satir : f.readAll().split('\n'))
        if (satir.startsWith(alan)) {
            const QList<QByteArray> p = satir.simplified().split(' ');
            return p.size() >= 2 ? p[1].toLongLong() : -1;   // kB
        }
    return -1;
}

qint64 dizinBoyu(const QString& yol)
{
    qint64 t = 0;
    QDirIterator it(yol, QDir::Files | QDir::Hidden, QDirIterator::Subdirectories);
    while (it.hasNext()) {
        it.next();
        t += it.fileInfo().size();
    }
    return t;
}

QString mb(qint64 kb) { return kb < 0 ? u"?"_s : QString::number(kb / 1024.0, 'f', 1) + u" MB"_s; }

// ---------------------------------------------------------------------------------------------- ölçüm

struct Olcum {
    QString ad;
    qint64 ms = 0;
    int nesne = 0;
    int blok = 0;
    QString not_;
};

struct Rapor {
    QString baslik;
    QList<Olcum> adimlar;
    QStringList satirlar;
    QList<QPair<QString, qint64>> bellek;   // ad → VmRSS kB
    qint64 motorTepeKb = -1;

    void adim(const QString& ad, qint64 ms, int nesne = 0, int blok = 0, const QString& n = {})
    {
        adimlar.append({ad, ms, nesne, blok, n});
        yaz(u"  [%1] %2 ms%3%4%5"_s.arg(ad).arg(ms)
                .arg(nesne ? u", nesne %1"_s.arg(nesne) : QString())
                .arg(blok ? u", blok %1"_s.arg(blok) : QString())
                .arg(n.isEmpty() ? QString() : u" — "_s + n));
    }
    void bellekOku(const QString& ad, qint64 pid)
    {
        const qint64 r = proc(pid, "VmRSS:");
        bellek.append({ad, r});
        motorTepeKb = std::max(motorTepeKb, proc(pid, "VmHWM:"));
        yaz(u"  [bellek %1] motor RSS %2"_s.arg(ad, mb(r)));
    }
    QString md() const
    {
        QString s = u"# "_s + baslik + u"\n\n"_s;
        for (const QString& l : satirlar)
            s += l + u"\n"_s;
        s += u"\n| Adım | Süre | Nesne | Blok | Not |\n|---|---:|---:|---:|---|\n"_s;
        for (const Olcum& o : adimlar)
            s += u"| %1 | %2 ms (%3 sn) | %4 | %5 | %6 |\n"_s.arg(o.ad).arg(o.ms).arg(o.ms / 1000.0, 0, 'f', 1)
                     .arg(o.nesne ? QString::number(o.nesne) : u"–"_s)
                     .arg(o.blok ? QString::number(o.blok) : u"–"_s)
                     .arg(o.not_);
        s += u"\n| Ölçüm noktası | Motor RSS |\n|---|---:|\n"_s;
        for (const auto& b : bellek)
            s += u"| %1 | %2 |\n"_s.arg(b.first, mb(b.second));
        s += u"| tepe (VmHWM) | %1 |\n"_s.arg(mb(motorTepeKb));
        return s;
    }
};

// ----------------------------------------------------------------------------------- kitap verisi tarama

struct KelimeKaydi {
    QString anahtar;
    QHash<QString, int> yuzeyler;   // görünen yazılış → kez
    QHash<QString, int> anlamlar;   // Herkul anlamı → kez
    QStringList yerler;             // "Birinci Söz, s.28 — “…bağlam…”" (en çok 2; yalnız örnek sayfada)
    int sayi = 0;

    QString gorunen() const
    {
        QString en;
        int enSayi = -1;
        for (auto it = yuzeyler.cbegin(); it != yuzeyler.cend(); ++it)
            if (it.value() > enSayi || (it.value() == enSayi && it.key() < en)) {
                en = it.key();
                enSayi = it.value();
            }
        return en;
    }
    QStringList siraliAnlamlar() const
    {
        QList<QPair<QString, int>> l;
        for (auto it = anlamlar.cbegin(); it != anlamlar.cend(); ++it)
            l.append({it.key(), it.value()});
        std::sort(l.begin(), l.end(), [](const auto& a, const auto& b) {
            return a.second != b.second ? a.second > b.second : a.first < b.first;
        });
        QStringList r;
        for (const auto& x : l)
            r << x.first;
        return r;
    }
};

struct Tarama {
    QHash<QString, KelimeKaydi> kelimeler;
    QStringList sira;   // ilk görülme sırası
    int parca = 0;      // anlamlı parça sayısı
};

QString blokDuzMetni(const Blok& b)
{
    QString s;
    for (const Parca& p : b.parcalar)
        s += p.tur == ParcaTuru::SatirSonu ? u" "_s : p.metin;
    return s;
}

QString sayfaEtiketi(const Sayfa& s) { return s.no ? u", s.%1"_s.arg(*s.no) : QString(); }

// `bolumler` listesindeki bölümlerin bütün anlamlı sözcükleri toplar. baglam: "Geçtiği yerler" örnekleri.
Tarama tara(const Kulliyat& k, const KitapBilgisi& kitap, const QList<BolumBilgisi>& bilgi, const QList<int>& bolumler, bool baglam)
{
    Tarama t;
    for (const int b : bolumler) {
        const Bolum bolum = k.bolum(kitap, b);
        for (const Sayfa& sayfa : bolum.sayfalar) {
            for (const QList<Blok>* liste : {&sayfa.bloklar, &sayfa.dipnotlar})
                for (const Blok& bl : *liste)
                    for (const Parca& p : bl.parcalar) {
                        if (p.anlam.isEmpty() || p.metin.trimmed().isEmpty())
                            continue;
                        const QString anahtar = katliAnahtar(p.metin);
                        if (anahtar.isEmpty())
                            continue;
                        ++t.parca;
                        if (!t.kelimeler.contains(anahtar))
                            t.sira << anahtar;
                        KelimeKaydi& r = t.kelimeler[anahtar];
                        r.anahtar = anahtar;
                        ++r.sayi;
                        ++r.yuzeyler[p.metin.trimmed()];
                        ++r.anlamlar[p.anlam.trimmed()];
                        if (baglam && r.yerler.size() < 2 && liste == &sayfa.bloklar) {
                            const QString dz = blokDuzMetni(bl);
                            const int konum = dz.indexOf(p.metin);
                            if (konum >= 0) {
                                const int a = std::max(0, konum - 40), z = std::min<int>(dz.size(), konum + int(p.metin.size()) + 40);
                                QString c = dz.mid(a, z - a).simplified();
                                r.yerler << u"%1%2 — “%3%4%5”"_s.arg(bilgi[b].baslik, sayfaEtiketi(sayfa), a > 0 ? u"…"_s : QString(),
                                                kacis(c), z < dz.size() ? u"…"_s : QString());
                            }
                        }
                    }
        }
    }
    return t;
}

// ----------------------------------------------------------------------------------------- Anytype yazımı

struct Ortam {
    AnytypeIstemcisi i;
    QString alan;
    QString kitapTuru = u"kitap"_s;
    QString kelimeTuru = u"kelime"_s;
    Rapor rapor;
    QString motor, dizin;
    int kelimeSinir = 0;
    int esitlemeSn = 300;
    int istekSayisi = 0;
};

void hataysaBitir(const QString& nerede, const QString& hata)
{
    bitir(nerede + u": "_s + hata);
}

QString ozellik(Ortam& o, const QString& anahtar, const QString& ad, const QString& bicim)
{
    QString h;
    const QString id = o.i.ozellikOlustur(o.alan,
        QJsonObject{{u"key"_s, anahtar}, {u"name"_s, ad}, {u"format"_s, bicim}}, &h);
    if (id.isEmpty())
        hataysaBitir(u"özellik "_s + anahtar, h);
    return id;
}

// Kitap ve Kelime türleri (tasarım §6.1, §6.3). `tam`: §6.1 özelliklerinin hepsi.
void turleriKur(Ortam& o)
{
    QString h;
    struct Ozel {
        const char* anahtar;
        const char* ad;
        const char* bicim;
        const char* bolum;   // "featured" | "hidden" | ""
    };
    const Ozel kitapOzellikleri[] = {
        {"okur_kitap_kimligi", "Okur Kitap Kimliği", "text", "hidden"},
        {"okur_yazar", "Yazar", "text", "featured"},
        {"okur_ilerleme", "İlerleme (%)", "number", "featured"},
        {"okur_baslama", "Başlama tarihi", "date", ""},
        {"okur_son_okuma", "Son okuma", "date", "featured"},
        {"okur_not_sayisi", "Not sayısı", "number", ""},
        {"okur_vurgu_sayisi", "Vurgu sayısı", "number", ""},
        {"okur_yer_imi_sayisi", "Yer imi sayısı", "number", ""},
        {"okur_kelime_sayisi", "Bakılan kelime sayısı", "number", ""},
    };
    QJsonArray tanimlar;
    for (const Ozel& p : kitapOzellikleri) {
        ozellik(o, QString::fromLatin1(p.anahtar), QString::fromUtf8(p.ad), QString::fromLatin1(p.bicim));
        QJsonObject t{{u"property"_s, QString::fromLatin1(p.anahtar)}};
        if (*p.bolum)
            t[u"section"_s] = QString::fromLatin1(p.bolum);
        tanimlar << t;
    }
    if (o.i.turOlustur(o.alan,
            QJsonObject{{u"name"_s, u"Kitap"_s}, {u"plural_name"_s, u"Kitaplar"_s}, {u"api_key"_s, o.kitapTuru},
                {u"layout"_s, u"basic"_s}, {u"property_definitions"_s, tanimlar}},
            &h).isEmpty())
        hataysaBitir(u"Kitap türü"_s, h);

    ozellik(o, u"okur_kelime_anahtari"_s, u"Okur Kelime Anahtarı"_s, u"text"_s);
    if (o.i.turOlustur(o.alan,
            QJsonObject{{u"name"_s, u"Kelime"_s}, {u"plural_name"_s, u"Kelimeler"_s}, {u"api_key"_s, o.kelimeTuru},
                {u"layout"_s, u"basic"_s},
                {u"property_definitions"_s,
                    QJsonArray{QJsonObject{{u"property"_s, u"okur_kelime_anahtari"_s}, {u"section"_s, u"hidden"_s}}}}},
            &h).isEmpty())
        hataysaBitir(u"Kelime türü"_s, h);
}

// Kelime sayfalarını yazar; dönen: anahtar → nesne kimliği. `ornek`: "Geçtiği yerler" örnek bölümü.
QHash<QString, QString> kelimeSayfalari(Ortam& o, const Tarama& t, const QStringList& secim, bool ornek, int* blokSayisi)
{
    QHash<QString, QString> kimlikler;
    QStringList sira = secim.isEmpty() ? t.sira : secim;
    if (o.kelimeSinir > 0)
        sira = sira.mid(0, o.kelimeSinir);
    int blok_ = 0, n = 0;
    QElapsedTimer sayac;
    sayac.start();
    for (const QString& anahtar : sira) {
        const KelimeKaydi& r = t.kelimeler[anahtar];
        QJsonArray bloklar;
        const QStringList anlamlar = r.siraliAnlamlar();
        bloklar << blok(u"heading_3"_s, u"Herkul anlamı"_s);
        for (const QString& a : anlamlar)
            bloklar << blok(u"paragraph"_s, anlamlar.size() > 1 ? kacis(a) + u" "_s + soluk(u"· %1 kez"_s.arg(r.anlamlar[a])) : kacis(a));
        if (ornek && !r.yerler.isEmpty()) {
            bloklar << blok(u"heading_3"_s, u"Geçtiği yerler (örnek veri)"_s);
            for (const QString& y : r.yerler)
                bloklar << blok(u"bulleted_list_item"_s, y);
        }
        const QString gorunen = r.gorunen();
        QJsonObject belge{{u"type"_s, o.kelimeTuru},
            {u"properties"_s, QJsonObject{{u"name"_s, gorunen}, {u"okur_kelime_anahtari"_s, anahtar}}},
            {u"blocks"_s, bloklar}};
        const QString tekrar = u"kelime:"_s
            + QString::fromLatin1(QCryptographicHash::hash((o.alan + u'|' + anahtar).toUtf8(), QCryptographicHash::Sha1).toHex());
        QString h;
        QString id;
        for (int deneme = 0; id.isEmpty(); ++deneme) {   // aynı Idempotency-Key: yeniden deneme çift nesne üretmez
            h.clear();
            id = o.i.nesneOlustur(o.alan, belge, tekrar, &h);
            if (!id.isEmpty())
                break;
            if (deneme >= 8 || !h.contains(u"sync tree is closed"_s))
                hataysaBitir(u"Kelime sayfası "_s + gorunen, h);
            yaz(u"    yeniden deneniyor (%1): %2"_s.arg(deneme + 1).arg(h.right(80)));
            bekle(3000);
        }
        kimlikler[anahtar] = id;
        blok_ += int(bloklar.size());
        if (++n % 1000 == 0)
            yaz(u"    … %1/%2 kelime sayfası, %3 sn"_s.arg(n).arg(sira.size()).arg(sayac.elapsed() / 1000));
    }
    if (blokSayisi)
        *blokSayisi = blok_;
    return kimlikler;
}

// "Lügat" koleksiyonu: ilk 1000 üye oluşturmada, kalanı add_items ile.
QString lugatKoleksiyonu(Ortam& o, const QStringList& uyeler)
{
    QString h;
    QJsonArray ilk;
    for (const QString& u : uyeler.mid(0, 1000))
        ilk << u;
    const auto y = o.i.istek("POST", u"/v2/spaces/"_s + QString::fromLatin1(QUrl::toPercentEncoding(o.alan)) + u"/collections"_s,
        QJsonObject{{u"name"_s, u"Lügat"_s}, {u"items"_s, ilk}}, &h);
    if (!y)
        hataysaBitir(u"Lügat koleksiyonu"_s, h);
    const QString id = y->value(u"id"_s).toString();
    if (id.isEmpty())
        hataysaBitir(u"Lügat koleksiyonu"_s, u"yanıtta id yok"_s);
    QJsonArray islemler;
    auto gonder = [&] {
        if (islemler.isEmpty())
            return;
        if (!o.i.yamala(o.alan, id, islemler, &h))
            hataysaBitir(u"Lügat add_items"_s, h);
        islemler = QJsonArray();
    };
    for (qsizetype bas = 1000; bas < uyeler.size(); bas += 500) {
        QJsonArray parca;
        for (const QString& u : uyeler.mid(bas, 500))
            parca << u;
        islemler << QJsonObject{{u"op"_s, u"add_items"_s}, {u"items"_s, parca}};
        if (islemler.size() == 4)
            gonder();
    }
    gonder();
    return id;
}

// Bir bölümün bloklarını (girinti 1) toggle'in içine yazar (geçidin bloklariEkle'si: 256'lık işlemler, "sync tree is
// closed" yeniden denemesi geçitte); dönen: blok sayısı.
int cocuklariYaz(Ortam& o, const QString& nesne, const QString& toggleId, const QJsonArray& bloklar)
{
    QString h;
    if (!o.i.bloklariEkle(o.alan, nesne, toggleId, bloklar, nullptr, &h))
        hataysaBitir(u"çocuk blokları yazma"_s, h);
    return int(bloklar.size());
}

QString sayfaAraligi(const BolumBilgisi& b)
{
    if (b.sayfaNolari.isEmpty())
        return {};
    const int a = b.sayfaNolari.first(), z = b.sayfaNolari.last();
    return a == z ? u"s.%1"_s.arg(a) : u"s.%1–%2"_s.arg(a).arg(z);
}

// Bir paragraf bloğundan not için uygun bir cümle bulur: tek paragraf içinde, Arapça/dipnot işareti olmayan,
// 50–140 karakter. Dönen aralık Bolum::metin UTF-16 ofsetleridir.
struct Cumle {
    int bas = -1, son = -1;
    QString metin;
    bool var() const { return bas >= 0; }
};

Cumle cumleBul(const Bolum& bolum, int enAz, const QStringList& tercih)
{
    static const QRegularExpression cumle(uR"((?:^|(?<=[.!?] ))([A-ZÇĞİÖŞÜÂÎÛ“"][^.!?\n]{45,135}[.!?]))"_s);
    static const QRegularExpression ozel(uR"([\x{0600}-\x{06FF}\x{00B9}\x{00B2}\x{00B3}\x{2070}-\x{209F}])"_s);
    Cumle ilk;
    for (const Sayfa& s : bolum.sayfalar)
        for (const Blok& b : s.bloklar) {
            if (b.tur != BlokTuru::Paragraf || b.bas() < enAz)
                continue;
            bool temiz = true;
            for (const Parca& p : b.parcalar)
                temiz = temiz && p.tur == ParcaTuru::Metin;
            if (!temiz)
                continue;
            const QString dz = bolum.metin.mid(b.bas(), b.son() - b.bas());
            for (auto it = cumle.globalMatch(dz); it.hasNext();) {
                const QRegularExpressionMatch m = it.next();
                const QString c = m.captured(1);
                if (c.contains(ozel))
                    continue;
                const Cumle aday{b.bas() + int(m.capturedStart(1)), b.bas() + int(m.capturedEnd(1)), c};
                for (const QString& t : tercih)
                    if (c.contains(t, Qt::CaseInsensitive))
                        return aday;
                if (!ilk.var())
                    ilk = aday;
            }
        }
    return ilk;
}

// Bir sayfanın (basılı numara) ilk paragrafından yer imi satırı için metin başı.
QString sayfaBasi(const Bolum& bolum, int no)
{
    for (const Sayfa& s : bolum.sayfalar)
        if (s.no && *s.no == no)
            for (const Blok& b : s.bloklar)
                if (b.tur == BlokTuru::Paragraf && blokDuzMetni(b).trimmed().at(0).isUpper())
                    return kisalt(blokDuzMetni(b), 4);
    return {};
}

// ----------------------------------------------------------------------------- tam Kitap sayfası (`basarim`)

struct KitapSonucu {
    QString id;
    int blok = 0;
    int bolumSayisi = 0;
};

KitapSonucu tamKitapSayfasi(Ortam& o, const Kulliyat& k, const KitapBilgisi& kitap, const QList<BolumBilgisi>& bilgi,
    const QHash<QString, QString>& kelimeler, int* toggleMs, int* cocukMs)
{
    QJsonArray ust;
    QStringList kimlikler;
    for (int b = 0; b < bilgi.size(); ++b) {
        const QString tid = u"okur-tg-%1"_s.arg(b);
        kimlikler << tid;
        ust << blok(u"toggle"_s, kacis(bilgi[b].baslik) + u" · "_s + sayfaAraligi(bilgi[b]), 0, tid);
    }
    QString h;
    QElapsedTimer t;
    t.start();
    const QString id = o.i.nesneOlustur(o.alan,
        QJsonObject{{u"type"_s, o.kitapTuru},
            {u"properties"_s,
                QJsonObject{{u"name"_s, kitap.baslik + u" (başarım sayfası)"_s},
                    {u"description"_s, u"Başarım ölçümü: kitabın tamamı bölüm bölüm toggle; Kelime sayfalarına bağlantılı."_s},
                    {u"okur_kitap_kimligi"_s, kitap.slug + u":"_s + kitap.kimlik}, {u"okur_yazar"_s, kitap.yazar}}},
            {u"blocks"_s, ust}},
        u"kitap:basarim:"_s + o.alan, &h);
    if (id.isEmpty())
        hataysaBitir(u"Kitap sayfası"_s, h);
    *toggleMs = int(t.elapsed());
    t.restart();
    int toplam = int(ust.size());
    for (int b = 0; b < bilgi.size(); ++b) {
        CeviriAyari ayar;
        ayar.kelimeNesnesi = [&](const QString& a) { return kelimeler.value(a); };
        toplam += cocuklariYaz(o, id, kimlikler[b], bolumBloklari(k.bolum(kitap, b), ayar, 1));
        if ((b + 1) % 6 == 0)
            yaz(u"    … %1/%2 bölüm, %3 sn"_s.arg(b + 1).arg(bilgi.size()).arg(t.elapsed() / 1000));
    }
    *cocukMs = int(t.elapsed());
    return {id, toplam, int(bilgi.size())};
}

// -------------------------------------------------------------------------------------- eşitleme / davet

struct EsitlemeSonucu {
    QString durum;       // son görülen status
    qint64 ms = -1;      // beklemenin süresi; ölçülemezse -1
    int bekleyenIlk = -1, bekleyenSon = -1;
    bool tamam = false;
    QString not_;
};

EsitlemeSonucu esitlemeBekle(Ortam& o, int tavanSn)
{
    EsitlemeSonucu s;
    QElapsedTimer t;
    t.start();
    int ardisikTamam = 0;
    qint64 sonYazi = 0;
    QString sonDurum, h;
    while (t.elapsed() < qint64(tavanSn) * 1000) {
        std::optional<QJsonObject> y;
        for (int okuma = 0; okuma < 3 && !y; ++okuma) {   // başarısız GET iki kez daha denenir
            h.clear();
            y = o.i.istek("GET", u"/v2/spaces/"_s + QString::fromLatin1(QUrl::toPercentEncoding(o.alan)) + u"/sync"_s, std::nullopt, &h);
            if (!y && okuma < 2)
                bekle(2000);
        }
        if (!y) {
            s.not_ = u"eşitleme okunamadı: "_s + h.left(200);
            s.durum = u"okunamadı"_s;
            return s;
        }
        const QString durum = y->value(u"status"_s).toString();
        // Alan yoksa -1 ("bilinmiyor"): eksik sayaç synced sayılmaz.
        const int bekleyen = y->contains(u"pending_object_count"_s) ? y->value(u"pending_object_count"_s).toInt(-1) : -1;
        if (s.bekleyenIlk < 0)
            s.bekleyenIlk = bekleyen;
        s.bekleyenSon = bekleyen;
        s.durum = durum;
        if (t.elapsed() - sonYazi >= 15000) {
            sonYazi = t.elapsed();
            yaz(u"    eşitleme: %1, bekleyen nesne %2 (%3 sn)"_s.arg(durum).arg(bekleyen).arg(t.elapsed() / 1000));
        }
        if (durum != sonDurum) {
            yaz(u"    eşitleme durumu: %1 (bekleyen nesne %2, %3 sn)"_s.arg(durum).arg(bekleyen).arg(t.elapsed() / 1000));
            sonDurum = durum;
        }
        if (durum == u"local_only"_s) {
            s.not_ = u"yerel hesap: eşitleme yok (ölçülemez)"_s;
            return s;
        }
        if (durum == u"synced"_s && bekleyen == 0) {
            if (++ardisikTamam >= 3) {   // 3 ardışık okuma (2 sn aralıkla): geçici "synced" yanıltmasın
                s.tamam = true;
                s.ms = std::max<qint64>(0, t.elapsed() - 4000);   // son iki doğrulama beklemesi (2×2 sn) çıkarılır
                return s;
            }
        } else {
            ardisikTamam = 0;
        }
        bekle(2000);
    }
    s.ms = t.elapsed();
    s.not_ = u"tavan (%1 sn) aşıldı; son durum %2"_s.arg(tavanSn).arg(s.durum);
    return s;
}

// ----------------------------------------------------------------------------------------- hesap / motor

QString ifadeOku(const QString& yol)
{
    QFile f(yol);
    if (!f.open(QIODevice::ReadOnly))
        return {};
    return QString::fromUtf8(f.readAll()).simplified();
}

void ifadeYaz(const QString& yol, const QString& ifade)
{
    QDir().mkpath(QFileInfo(yol).absolutePath());
    QSaveFile f(yol);
    if (!f.open(QIODevice::WriteOnly))
        bitir(u"ifade dosyası açılamadı"_s);
    if (!f.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner))   // 0600, içerik yazılmadan ve commit'ten önce
        bitir(u"ifade dosyası izinleri ayarlanamadı"_s);
    if (f.write(ifade.toUtf8() + "\n") < 0 || !f.commit())
        bitir(u"ifade dosyası yazılamadı"_s);
    // Qt dosya sahibi için ReadUser/WriteUser bitlerini de bildirir: tam eşitlik yerine "grup/diğer yok, sahip okur-yazar" denetlenir.
    const QFileDevice::Permissions izin = QFile::permissions(yol);
    constexpr QFileDevice::Permissions baskasi = QFileDevice::ReadGroup | QFileDevice::WriteGroup | QFileDevice::ExeGroup
        | QFileDevice::ReadOther | QFileDevice::WriteOther | QFileDevice::ExeOther;
    if ((izin & baskasi) || !(izin & QFileDevice::ReadOwner) || !(izin & QFileDevice::WriteOwner))
        bitir(u"ifade dosyası izni 0600 değil"_s);
}

void motoruAc(Ortam& o, bool yerel, const QString& ifadeDosyasi, const QString& hesapAdi)
{
    QString h;
    QDir().mkpath(o.dizin);
    if (!o.i.baslat({o.motor, o.dizin, std::chrono::seconds(60)}, &h))
        hataysaBitir(u"motor başlatılamadı"_s, h);
    const AgKipi kip = yerel ? AgKipi::YalnizYerel : AgKipi::Varsayilan;
    std::optional<Oturum> oturum;
    const QString ifade = yerel ? QString() : ifadeOku(ifadeDosyasi);
    if (!yerel && !ifade.isEmpty()) {
        yaz(u"Mevcut deneme hesabıyla giriliyor (%1)."_s.arg(u"ifade dosyası var"_s));
        oturum = o.i.hesabaGir(ifade, kip, &h);
    } else {
        QString yeniIfade;
        yaz(yerel ? u"Yerel (ağsız) hesap açılıyor."_s : u"Varsayılan ağda yeni deneme hesabı açılıyor."_s);
        oturum = o.i.hesapOlustur(hesapAdi, kip, &yeniIfade, &h);
        // Kural: *ifade doluysa sonuç ne olursa olsun hemen yaz (hesap ağda oluşmuş olabilir).
        if (!yerel && !yeniIfade.isEmpty()) {
            ifadeYaz(ifadeDosyasi, yeniIfade);
            yaz(u"İfade dosyaya yazıldı (0600); ekrana basılmaz."_s);
        }
    }
    if (!oturum)
        hataysaBitir(u"hesap"_s, h);
    QString sur = o.i.motorSurumu(&h);
    o.rapor.satirlar << u"- Motor: anytype-heart %1 (linux-arm64), ağ kipi: %2"_s.arg(sur, yerel ? u"YalnizYerel"_s : u"Varsayılan Anytype ağı"_s);
    yaz(u"Motor %1 hazır."_s.arg(sur));
}

QString alanAc(Ortam& o, const QString& ad)
{
    QString h;
    const QString alan = o.i.alanOlustur(ad, &h);
    if (alan.isEmpty())
        hataysaBitir(u"alan "_s + ad, h);
    yaz(u"Alan \"%1\" oluşturuldu."_s.arg(ad));
    return alan;
}

QString davet(Ortam& o, const QString& ad, const QString& dosya)
{
    // Alan eşitleme düğümüne henüz yüklenmemişse SpaceMakeShareable "space not exists" döner: sınırlı (≈3 dk) geri çekilmeyle yeniden dener.
    QString h, b;
    for (int deneme = 0; deneme < 18; ++deneme) {
        h.clear();
        b = o.i.davetBaglantisi(o.alan, &h);
        if (!b.isEmpty() || !h.contains(u"space not exists"_s))
            break;
        yaz(u"    davet: alan henüz ağda yok, bekleniyor (%1/18)"_s.arg(deneme + 1));
        bekle(10000);
    }
    if (b.isEmpty()) {
        yaz(u"DAVET ÜRETİLEMEDİ (%1): %2"_s.arg(ad, h));
        o.rapor.satirlar << u"- Davet bağlantısı üretilemedi: %1"_s.arg(h.left(300));
        return {};
    }
    yaz(u"DAVET %1: %2"_s.arg(ad, b));
    if (!dosya.isEmpty()) {
        QFile f(dosya);
        if (f.open(QIODevice::WriteOnly | QIODevice::Append))
            f.write((ad + u": "_s + b + u"\n"_s).toUtf8());
    }
    o.rapor.satirlar << u"- Davet bağlantısı üretildi (okuyucu, onaysız); dosyada."_s;
    return b;
}

void raporYaz(const QString& yol, const Rapor& r)
{
    if (yol.isEmpty())
        return;
    QDir().mkpath(QFileInfo(yol).absolutePath());
    QSaveFile f(yol);
    if (f.open(QIODevice::WriteOnly)) {
        f.write(r.md().toUtf8());
        f.commit();
        yaz(u"Rapor yazıldı: "_s + yol);
    }
}

// ------------------------------------------------------------------------------------------------ kipler

struct Secenekler {
    QHash<QString, QString> d;
    QString al(const QString& ad, const QString& varsayilan = {}) const { return d.value(ad, varsayilan); }
};

int kipAg(const QString& kip, const Secenekler& s);

int kipEg(const QString& kip, const Secenekler& s)
{
    if (kip == u"ag"_s || kip == u"yerel-ag"_s)
        return kipAg(kip, s);
    const bool yerel = kip == u"yerel-basarim"_s || kip == u"yerel-ag"_s;   // yerel-ag: yalnız geliştirme (ağsız deneme)
    const bool basarim = kip == u"basarim"_s || kip == u"yerel-basarim"_s;
    Ortam o;
    o.motor = s.al(u"motor"_s);
    o.dizin = s.al(u"dizin"_s);
    o.kelimeSinir = s.al(u"kelime-sinir"_s, u"0"_s).toInt();
    o.esitlemeSn = s.al(u"esitleme-sn"_s, basarim ? u"3600"_s : u"900"_s).toInt();
    if (o.motor.isEmpty() || o.dizin.isEmpty())
        bitir(u"--motor ve --dizin gerekli"_s, 2);
    const QString ifadeDosyasi = s.al(u"ifade-dosyasi"_s);
    if (!yerel && ifadeDosyasi.isEmpty())
        bitir(u"--ifade-dosyasi gerekli"_s, 2);
    o.rapor.baslik = yerel ? u"Anytype başarım ölçümü — yerel (ağsız)"_s
                           : (basarim ? u"Anytype başarım ölçümü — Varsayılan ağ"_s : u"Anytype örnek sayfa (ağ denemesi)"_s);
    o.rapor.satirlar << u"- Tarih: %1"_s.arg(QDateTime::currentDateTime().toString(Qt::ISODate));

    QElapsedTimer toplam;
    toplam.start();
    QElapsedTimer t;
    t.start();
    motoruAc(o, yerel, ifadeDosyasi, basarim ? u"Okur Başarım"_s : u"Okur Deneme"_s);
    o.rapor.adim(u"motor + hesap"_s, t.elapsed());
    t.restart();
    const qint64 pid = o.i.surec()->pid();
    o.rapor.bellekOku(u"hesap açıldı"_s, pid);

    if (basarim && !yerel) {   // önceki (yarım kalmış) denemenin alanı varsa adı değişir: iki "Okur Başarım" karışmasın
        QString hh;
        const auto liste = o.i.istek("GET", u"/v2/spaces"_s, std::nullopt, &hh);
        if (liste)
            for (const QJsonValue& v : liste->value(u"data"_s).toArray()) {
                const QString ad = v.toObject().value(u"name"_s).toString();
                if (ad != u"Okur Başarım"_s)
                    continue;
                o.i.istek("PATCH", u"/v2/spaces/"_s + QString::fromLatin1(QUrl::toPercentEncoding(v.toObject().value(u"id"_s).toString())),
                    QJsonObject{{u"name"_s, u"Okur Başarım (eski, yarım)"_s}}, &hh);
                yaz(u"Önceki yarım \"Okur Başarım\" alanı yeniden adlandırıldı."_s);
            }
    }
    o.alan = alanAc(o, basarim ? u"Okur Başarım"_s : u"Okur Deneme"_s);
    turleriKur(o);
    o.rapor.adim(u"alan + 2 tür + 10 özellik"_s, t.elapsed());
    t.restart();

    Kulliyat kulliyat(Kaynaklar::herkulKoku());
    const std::optional<KitapBilgisi> kitap = kulliyat.kitap(QString::fromLatin1(kKitapKimligi));
    if (!kitap)
        bitir(u"Sözler külliyatta yok"_s);
    const QList<BolumBilgisi> bilgi = kulliyat.bolumler(*kitap);
    const int bolumSayisi = basarim ? int(bilgi.size()) : 3;
    QList<int> tumBolumler;
    for (int b = 0; b < bolumSayisi; ++b)
        tumBolumler << b;
    const Tarama tarama = tara(kulliyat, *kitap, bilgi, tumBolumler, !basarim);
    const qint64 taramaMs = t.restart();
    o.rapor.adim(u"külliyat tarama (Okur tarafı, motorsuz)"_s, taramaMs, int(tarama.sira.size()), 0,
        u"%1 bölüm, %2 anlamlı parça, %3 ayrı kelime"_s.arg(bolumSayisi).arg(tarama.parca).arg(tarama.sira.size()));
    o.rapor.satirlar << u"- Kitap: Sözler, %1 bölüm; anlamlı parça %2; ayrı kelime (katlanmış anahtar) %3"_s
                            .arg(bolumSayisi).arg(tarama.parca).arg(tarama.sira.size());

    int kelimeBlok = 0;
    const QHash<QString, QString> kelimeler = kelimeSayfalari(o, tarama, {}, !basarim, &kelimeBlok);
    const qint64 kelimeMs = t.restart();
    o.rapor.adim(u"Kelime sayfaları"_s, kelimeMs, int(kelimeler.size()), kelimeBlok,
        u"%1 sayfa/sn"_s.arg(kelimeler.size() * 1000.0 / std::max<qint64>(1, kelimeMs), 0, 'f', 1));
    o.rapor.bellekOku(u"Kelime sayfalarından sonra"_s, pid);

    QStringList uyeler;
    for (const QString& a : tarama.sira)
        if (kelimeler.contains(a))
            uyeler << kelimeler[a];
    lugatKoleksiyonu(o, uyeler);
    const qint64 lugatMs = t.restart();
    o.rapor.adim(u"Lügat koleksiyonu"_s, lugatMs, 1, 0, u"%1 üye"_s.arg(uyeler.size()));

    KitapSonucu ks;
    if (basarim) {
        int tg = 0, cm = 0;
        ks = tamKitapSayfasi(o, kulliyat, *kitap, bilgi, kelimeler, &tg, &cm);
        o.rapor.adim(u"Kitap sayfası: sayfa + toggle başlıkları"_s, tg, 1, int(bilgi.size()));
        o.rapor.adim(u"Kitap sayfası: bölüm metinleri (çocuk blokları)"_s, cm, 0, ks.blok - int(bilgi.size()),
            u"256'lık insert_blocks, PATCH başına ≤4 işlem"_s);
        t.restart();
    } else {
        bitir(u"iç hata: örnek kip kipAg'dan geçmeli"_s);
    }
    o.rapor.bellekOku(u"Kitap sayfasından sonra"_s, pid);

    // Geri okuma: sayfanın blok sayısı ve okuma süresi.
    {
        QString h;
        const QJsonObject oku = o.i.nesneOku(o.alan, ks.id, &h).value_or(QJsonObject());
        const int okunan = int(oku.value(u"blocks"_s).toArray().size());
        if (!s.al(u"dok"_s).isEmpty()) {   // yalnız geliştirme: okunan sayfanın JSON dökümü
            QFile d(s.al(u"dok"_s));
            if (d.open(QIODevice::WriteOnly | QIODevice::Truncate))
                d.write(QJsonDocument(oku).toJson(QJsonDocument::Indented));
        }
        o.rapor.adim(u"Kitap sayfası geri okuma (GET ?ids=full)"_s, t.elapsed(), 0, okunan,
            oku.isEmpty() ? u"okunamadı: "_s + h.left(160) : u"yazılan blok %1"_s.arg(ks.blok));
    }
    const qint64 yazimMs = toplam.elapsed();
    o.rapor.satirlar << u"- Toplam nesne: %1 Kelime + 1 Lügat koleksiyonu + 1 Kitap = %2; toplam blok (Kitap + Kelime): %3"_s
                            .arg(kelimeler.size()).arg(kelimeler.size() + 2).arg(ks.blok + kelimeBlok);

    // Eşitleme, sonra davet: alan ağa yüklenmeden SpaceMakeShareable "space not exists" döner (`ag` ile aynı sıra).
    t.restart();
    const EsitlemeSonucu es = esitlemeBekle(o, o.esitlemeSn);
    o.rapor.adim(u"eşitlemenin bitmesi (yazımlar bittikten sonra)"_s, es.ms < 0 ? 0 : es.ms, 0, 0,
        es.tamam ? u"synced; bekleyen %1 → %2"_s.arg(es.bekleyenIlk).arg(es.bekleyenSon)
                 : (es.durum == u"local_only"_s ? u"ölçülemez: %1"_s : u"TAMAMLANMADI: %1"_s).arg(es.not_));
    QString davetBaglantisi;
    if (!yerel) {
        t.restart();
        davetBaglantisi = davet(o, basarim ? u"Okur Başarım"_s : u"Okur Deneme"_s, s.al(u"davet-dosyasi"_s));
        o.rapor.adim(u"davet (SpaceMakeShareable + SpaceInviteGenerate; eşitlemeden sonra)"_s, t.elapsed());
    }
    o.rapor.bellekOku(u"son"_s, pid);
    o.rapor.satirlar << u"- Yazım toplamı (hesap + alan + sayfalar, eşitleme beklemesi hariç): %1 sn"_s.arg(yazimMs / 1000.0, 0, 'f', 1);
    o.rapor.satirlar << u"- Eşitleme: %1"_s.arg(es.tamam ? u"synced (3 ardışık okuma)"_s : es.not_);
    o.rapor.satirlar << u"- Motor veri dizini boyutu: %1"_s.arg(mb(dizinBoyu(o.dizin) / 1024));
    if (!es.tamam && !yerel && !davetBaglantisi.isEmpty())
        yaz(u"UYARI: eşitleme tamamlanmadı; bağlantıyı açan içeriği eksik görebilir."_s);

    raporYaz(s.al(u"rapor"_s), o.rapor);
    o.i.kapat();
    yaz(u"Bitti: %1 sn."_s.arg(toplam.elapsed() / 1000.0, 0, 'f', 1));
    return 0;
}

// ------------------------------------------------------------- `ag`: kayıt okundukça büyür (tasarım §6.2, §6.3)

// "Birinci Söz" gibi başlıklardan sıra numaralı kısa ad ("4.–5. Söz okunmadı" satırı için); Sözler'de bölüm i = (i+1). Söz.
QString okunmadiSatiri(const QList<BolumBilgisi>& bilgi, int ilk, int son)
{
    const QString ek = bilgi[ilk].baslik.endsWith(u" Söz"_s) ? u" Söz"_s : QString();
    const QString metin = ilk == son ? u"%1.%2 okunmadı"_s.arg(ilk + 1).arg(ek) : u"%1.–%2.%3 okunmadı"_s.arg(ilk + 1).arg(son + 1).arg(ek);
    return soluk(metin);
}

bool yamalaDene(Ortam& o, const QString& nesne, const QJsonArray& ops, QString* hata)
{
    // Geçici "sync tree is closed" yeniden denemesi geçitin yamala'sındadır.
    return o.i.yamala(o.alan, nesne, ops, hata).has_value();
}

// Bölümleri (okunanlar) bloklara çevirir; kelime bağlantıları yalnız `kelimeler`de olanlara.
QJsonArray bolumBlokDizisi(const Kulliyat& k, const KitapBilgisi& kitap, int bolumNo, const QHash<QString, QString>& kelimeler,
    const QList<VurguAraligi>& vurgular)
{
    CeviriAyari ayar;
    ayar.kelimeNesnesi = [&](const QString& a) { return kelimeler.value(a); };
    ayar.vurgular = vurgular;
    return bolumBloklari(k.bolum(kitap, bolumNo), ayar, 1);
}

int kipAg(const QString& kip, const Secenekler& s)
{
    const bool yerel = kip == u"yerel-ag"_s;   // yerel-ag: yalnız geliştirme (ağsız deneme)
    Ortam o;
    o.motor = s.al(u"motor"_s);
    o.dizin = s.al(u"dizin"_s);
    o.esitlemeSn = s.al(u"esitleme-sn"_s, u"900"_s).toInt();
    if (o.motor.isEmpty() || o.dizin.isEmpty())
        bitir(u"--motor ve --dizin gerekli"_s, 2);
    const QString ifadeDosyasi = s.al(u"ifade-dosyasi"_s);
    if (!yerel && ifadeDosyasi.isEmpty())
        bitir(u"--ifade-dosyasi gerekli"_s, 2);
    const QString alanAdi = s.al(u"alan-adi"_s, u"Okur Deneme 2"_s);
    o.rapor.baslik = u"Anytype örnek sayfa — kayıt okundukça büyür (gerçekçi ölçüm)"_s;
    o.rapor.satirlar << u"- Tarih: %1"_s.arg(QDateTime::currentDateTime().toString(Qt::ISODate));

    QElapsedTimer toplam, t;
    toplam.start();
    t.start();
    motoruAc(o, yerel, ifadeDosyasi, alanAdi);
    o.rapor.adim(u"motor + hesap"_s, t.elapsed());
    const qint64 pid = o.i.surec()->pid();
    o.rapor.bellekOku(u"hesap açıldı"_s, pid);

    // Yazımın başı: alan + türler + sayfalar (hesap açma hariç).
    QElapsedTimer yazim;
    yazim.start();
    o.alan = alanAc(o, alanAdi);
    turleriKur(o);

    Kulliyat kulliyat(Kaynaklar::herkulKoku());
    const std::optional<KitapBilgisi> kitap = kulliyat.kitap(QString::fromLatin1(kKitapKimligi));
    if (!kitap)
        bitir(u"Sözler külliyatta yok"_s);
    const QList<BolumBilgisi> bilgi = kulliyat.bolumler(*kitap);
    // Okunan bölümler: 1.–3. Söz ve 6. Söz; 4.–5. tek gri satır.
    const QList<int> okunan{0, 1, 2, 5};
    const Tarama tarama = tara(kulliyat, *kitap, bilgi, okunan, true);

    // ~30 bakılan kelime: okunan bölümlerde en sık geçen anlamlı sözcükler (gerçek); 31.si "yeni bakış" adımı için.
    QStringList sirali = tarama.sira;
    std::stable_sort(sirali.begin(), sirali.end(), [&](const QString& a, const QString& b) {
        return tarama.kelimeler[a].sayi > tarama.kelimeler[b].sayi;
    });
    constexpr int kBakilan = 30;
    const QStringList bakilanlar = sirali.mid(0, kBakilan);
    const QString yeniAnahtar = sirali.value(kBakilan);
    o.rapor.satirlar << u"- Okunan: %1 (bölüm indeksleri 0,1,2,5; 4.–5. Söz okunmadı satırı); okunanlarda anlamlı parça %2, ayrı kelime %3; bakılan kelime %4"_s
                            .arg(u"1.–3. ve 6. Söz"_s).arg(tarama.parca).arg(tarama.sira.size()).arg(bakilanlar.size());

    int kelimeBlok = 0;
    QElapsedTimer ta;
    ta.start();
    QHash<QString, QString> kelimeler = kelimeSayfalari(o, tarama, bakilanlar, true, &kelimeBlok);
    o.rapor.adim(u"Kelime sayfaları (bakılan)"_s, ta.elapsed(), int(kelimeler.size()), kelimeBlok);
    QStringList uyeler;
    for (const QString& a : bakilanlar)
        uyeler << kelimeler[a];
    ta.restart();
    const QString lugatId = lugatKoleksiyonu(o, uyeler);
    o.rapor.adim(u"Lügat koleksiyonu"_s, ta.elapsed(), 1, 0, u"%1 üye"_s.arg(uyeler.size()));

    // --- Kitap sayfası ---
    QList<Bolum> bolumler;
    for (const int b : okunan)
        bolumler << kulliyat.bolum(*kitap, b);
    const Cumle c1 = cumleBul(bolumler[0], 600, {u"başıdır"_s, u"besmele"_s, u"bismillâh"_s});
    const Cumle c2 = cumleBul(bolumler[1], 200, {u"cennet"_s, u"iman"_s});
    if (!c1.var() || !c2.var())
        hataysaBitir(u"örnek not"_s, u"bölümde uygun cümle bulunamadı"_s);
    const Cumle cumleler[4] = {c1, c2, {}, {}};
    const QString notlar[4] = {u"Bunu başlangıç cümlesi olarak sevdim; akşam tekrar okuyup düşüneceğim."_s,
        u"İkinci okumada daha net: aynı durum, iki farklı bakış."_s, {}, {}};
    const QString tarihler[4] = {u"14 Ara 2026"_s, u"15 Ara 2026"_s, {}, {}};

    QJsonArray ust;
    ust << blok(u"heading_2"_s, u"🔖 Yer imleri"_s);
    const int sayfa3 = bilgi[2].sayfaNolari.size() > 1 ? bilgi[2].sayfaNolari[1] : bilgi[2].sayfaNolari.value(0);
    const int sayfa1 = bilgi[0].sayfaNolari.size() > 3 ? bilgi[0].sayfaNolari[3] : bilgi[0].sayfaNolari.value(0);
    ust << blok(u"bulleted_list_item"_s, u"%1, s.%2 — “%3”"_s.arg(bilgi[2].baslik).arg(sayfa3).arg(kacis(sayfaBasi(bolumler[2], sayfa3))));
    ust << blok(u"bulleted_list_item"_s, u"%1, s.%2 — “%3”"_s.arg(bilgi[0].baslik).arg(sayfa1).arg(kacis(sayfaBasi(bolumler[0], sayfa1))));
    QStringList toggleKimlikleri;
    for (int j = 0; j < okunan.size(); ++j) {
        const int b = okunan[j];
        if (j > 0 && b > okunan[j - 1] + 1)   // atlanan bölümler: gri tek satır
            ust << blok(u"paragraph"_s, okunmadiSatiri(bilgi, okunan[j - 1] + 1, b - 1));
        const QString tid = u"okur-tg-%1"_s.arg(b);
        toggleKimlikleri << tid;
        QString baslik = kacis(bilgi[b].baslik) + u" · "_s + sayfaAraligi(bilgi[b]);
        if (cumleler[j].var())
            baslik += u" · “"_s + kacis(kisalt(cumleler[j].metin, 5)) + u"”"_s;
        ust << blok(u"toggle"_s, baslik, 0, tid);
        if (cumleler[j].var()) {
            ust << blok(u"quote"_s, kacis(cumleler[j].metin));
            ust << blok(u"paragraph"_s, u"Notum: "_s + kacis(notlar[j]) + u"   "_s + soluk(tarihler[j]));
        }
    }
    ust << blok(u"heading_2"_s, u"📖 Okuma günlüğü"_s);
    ust << blok(u"bulleted_list_item"_s, u"14 Ara 2026 · 35 dk · %1 → %2"_s.arg(bilgi[0].baslik, bilgi[1].baslik));
    ust << blok(u"bulleted_list_item"_s, u"15 Ara 2026 · 25 dk · %1 → %2"_s.arg(bilgi[2].baslik, bilgi[5].baslik));
    QStringList etiketler;
    for (const QString& a : bakilanlar)
        etiketler << baglanti(tarama.kelimeler[a].gorunen(), kelimeler[a]);
    ust << blok(u"heading_2"_s, u"🔤 Bu kitapta baktığın kelimeler"_s);
    ust << blok(u"paragraph"_s, etiketler.join(u" · "_s));

    const QString aciklama = u"ÖRNEK VERİ — Okur × Anytype Aşama 0 denemesi. Yer imleri, notlar, okuma günlüğü, "
                             u"bakılan kelimeler ve sayaçlar uydurmadır; kitap metni ve Herkul anlamları gerçektir. "
                             u"Kayıt okundukça büyür: yalnız okunan bölümlerin metni burada."_s;
    const QJsonObject ozellikler{{u"name"_s, kitap->baslik + u" (örnek sayfa)"_s}, {u"description"_s, aciklama},
        {u"okur_kitap_kimligi"_s, kitap->slug + u":"_s + kitap->kimlik}, {u"okur_yazar"_s, kitap->yazar}, {u"okur_ilerleme"_s, 17},
        {u"okur_baslama"_s, u"2026-12-14"_s}, {u"okur_son_okuma"_s, u"2026-12-15"_s}, {u"okur_not_sayisi"_s, 2},
        {u"okur_vurgu_sayisi"_s, 1}, {u"okur_yer_imi_sayisi"_s, 2}, {u"okur_kelime_sayisi"_s, int(bakilanlar.size())}};
    QString h;
    ta.restart();
    const QString kitapId = o.i.nesneOlustur(o.alan, QJsonObject{{u"type"_s, o.kitapTuru}, {u"properties"_s, ozellikler}, {u"blocks"_s, ust}},
        u"kitap:ornek:"_s + o.alan, &h);
    if (kitapId.isEmpty())
        hataysaBitir(u"Kitap sayfası"_s, h);
    int kitapBlok = int(ust.size());
    QList<QJsonArray> yazilan;   // her okunan bölümün yazılan blokları (sonradan bağlantı güncellemesi için)
    for (int j = 0; j < okunan.size(); ++j) {
        QList<VurguAraligi> vurgular;
        if (j == 0)   // tek örnek vurgu: notun cümlesi, sarı arka plan, metnin içinde
            vurgular << VurguAraligi{c1.bas, c1.son, u"#FFEB3B"_s, false};
        yazilan << bolumBlokDizisi(kulliyat, *kitap, okunan[j], kelimeler, vurgular);
        kitapBlok += cocuklariYaz(o, kitapId, toggleKimlikleri[j], yazilan.last());
    }
    o.rapor.adim(u"Kitap sayfası (üst yapı + okunan 4 bölümün metni)"_s, ta.elapsed(), 1, kitapBlok);
    const qint64 yazimMs = yazim.elapsed();
    o.rapor.bellekOku(u"yazımdan sonra"_s, pid);

    // Eşitleme: yazım bitiminden itibaren (tavan esitleme-sn). Davet, alan ağa yüklendikten (synced) sonra üretilir.
    EsitlemeSonucu es1 = esitlemeBekle(o, o.esitlemeSn);
    if (!yerel)
        davet(o, alanAdi, s.al(u"davet-dosyasi"_s));
    o.rapor.adim(u"eşitleme (yazım bittikten sonra)"_s, es1.ms < 0 ? 0 : es1.ms, 0, 0,
        es1.tamam ? u"synced; bekleyen %1 → %2"_s.arg(es1.bekleyenIlk).arg(es1.bekleyenSon)
                  : (es1.durum == u"local_only"_s ? u"ölçülemez: %1"_s : u"TAMAMLANMADI: %1"_s).arg(es1.not_));
    o.rapor.satirlar << u"- Gerçekçi yazım süresi (alan + türler + 30 Kelime sayfası + Lügat + Kitap sayfası): %1 sn; nesne %2 (30 Kelime + Lügat + Kitap), blok (Kitap) %3, blok (Kelime) %4"_s
                            .arg(yazimMs / 1000.0, 0, 'f', 1).arg(kelimeler.size() + 2).arg(kitapBlok).arg(kelimeBlok);

    // --- "Yeni bakış" adımı: bir Kelime sayfası + okunan blokların bağlantılanması ---
    QElapsedTimer yb;
    yb.start();
    QHash<QString, QString> yeniKelimeler = kelimeler;
    const KelimeKaydi& yk = tarama.kelimeler[yeniAnahtar];
    {
        Tarama tek;
        tek.kelimeler[yeniAnahtar] = yk;
        tek.sira << yeniAnahtar;
        int bl = 0;
        const QHash<QString, QString> yeni = kelimeSayfalari(o, tek, {}, true, &bl);
        yeniKelimeler[yeniAnahtar] = yeni[yeniAnahtar];
        if (!yamalaDene(o, lugatId, QJsonArray{QJsonObject{{u"op"_s, u"add_items"_s}, {u"items"_s, QJsonArray{yeni[yeniAnahtar]}}}}, &h))
            hataysaBitir(u"Lügat add_items"_s, h);
    }
    const qint64 sayfaMs = yb.elapsed();
    // Okunan bloklar: sayfayı oku, her bölümün çocuk kimliklerini eşle, yeni metni olanları update_block ile güncelle.
    const QJsonObject oku = o.i.nesneOku(o.alan, kitapId, &h).value_or(QJsonObject());
    const QJsonArray okunanBloklar = oku.value(u"blocks"_s).toArray();
    QJsonArray guncellemeler;
    int incelenen = 0;
    for (int j = 0; j < okunan.size(); ++j) {
        QList<VurguAraligi> vurgular;
        if (j == 0)
            vurgular << VurguAraligi{c1.bas, c1.son, u"#FFEB3B"_s, false};
        const QJsonArray yeniBloklar = bolumBlokDizisi(kulliyat, *kitap, okunan[j], yeniKelimeler, vurgular);
        QStringList kimlikler;
        bool icinde = false;
        for (const QJsonValue& v : okunanBloklar) {
            const QJsonObject b = v.toObject();
            if (b.value(u"indent"_s).toInt() == 0) {
                icinde = b.value(u"id"_s).toString() == toggleKimlikleri[j];
                continue;
            }
            if (icinde)
                kimlikler << b.value(u"id"_s).toString();
        }
        if (kimlikler.size() != yeniBloklar.size())
            hataysaBitir(u"bağlantı güncelleme"_s, u"bölüm %1: okunan blok %2 ≠ üretilen %3"_s.arg(okunan[j]).arg(kimlikler.size()).arg(yeniBloklar.size()));
        for (int i = 0; i < yeniBloklar.size(); ++i) {
            ++incelenen;
            const QString eski = yazilan[j][i].toObject().value(u"text"_s).toString();
            const QString yeniMetin = yeniBloklar[i].toObject().value(u"text"_s).toString();
            if (eski != yeniMetin)
                guncellemeler << QJsonObject{{u"op"_s, u"update_block"_s}, {u"id"_s, kimlikler[i]},
                    {u"set"_s, QJsonObject{{u"text"_s, yeniMetin}}}};
        }
    }
    int guncellenen = 0;
    for (qsizetype bas = 0; bas < guncellemeler.size(); bas += 200) {
        QJsonArray parca;
        for (qsizetype k = bas; k < qMin(bas + 200, guncellemeler.size()); ++k)
            parca << guncellemeler[k];
        if (!yamalaDene(o, kitapId, parca, &h))
            hataysaBitir(u"update_block"_s, h);
        guncellenen += int(parca.size());
    }
    const qint64 yeniMs = yb.elapsed();

    // Doğrulama: PATCH sonrası sayfayı yeniden oku. Güncellenen her blok yeniden üretilen metinle BİREBİR aynı olmalı;
    // güncellenmeyen her blok (vurgulu ve eski bağlantılı olanlar dahil) öncekiyle bayt bayt aynı kalmalı.
    {
        const QJsonObject sonra = o.i.nesneOku(o.alan, kitapId, &h).value_or(QJsonObject());
        const QJsonArray sonraBloklar = sonra.value(u"blocks"_s).toArray();
        if (sonraBloklar.isEmpty())
            bitir(u"doğrulama: sayfa yeniden okunamadı: "_s + h.left(200));
        if (sonraBloklar.size() != okunanBloklar.size())
            bitir(u"doğrulama: blok sayısı değişti %1 → %2"_s.arg(okunanBloklar.size()).arg(sonraBloklar.size()));
        QHash<QString, QString> sonrakiMetin;
        for (const QJsonValue& v : sonraBloklar)
            sonrakiMetin[v.toObject().value(u"id"_s).toString()] = v.toObject().value(u"text"_s).toString();
        QHash<QString, QString> beklenen;   // güncellenenler: id → yeniden üretilen metin
        for (const QJsonValue& v : guncellemeler)
            beklenen[v.toObject().value(u"id"_s).toString()] = v.toObject().value(u"set"_s).toObject().value(u"text"_s).toString();
        int tamam = 0, ayniKalan = 0;
        QString vurguluId, baglantiliId;
        for (const QJsonValue& v : okunanBloklar) {
            const QJsonObject b = v.toObject();
            const QString id = b.value(u"id"_s).toString();
            const QString once = b.value(u"text"_s).toString();
            if (!sonrakiMetin.contains(id))
                bitir(u"doğrulama: blok kayboldu: "_s + id);
            if (beklenen.contains(id)) {
                if (sonrakiMetin[id] != beklenen[id]) {
                    qsizetype i = 0;
                    while (i < sonrakiMetin[id].size() && i < beklenen[id].size() && sonrakiMetin[id][i] == beklenen[id][i])
                        ++i;
                    bitir(u"doğrulama: güncellenen blok %1 beklenen metinle aynı değil (ilk fark %2. karakter). Beklenen: …%3 | Saklanan: …%4"_s
                              .arg(id).arg(i).arg(beklenen[id].mid(std::max<qsizetype>(0, i - 20), 80), sonrakiMetin[id].mid(std::max<qsizetype>(0, i - 20), 80)));
                }
                ++tamam;
            } else {
                if (sonrakiMetin[id] != once)
                    bitir(u"doğrulama: güncellenmemesi gereken blok değişti: "_s + id);
                ++ayniKalan;
                if (vurguluId.isEmpty() && once.contains(u"<font background"_s))
                    vurguluId = id;
                if (baglantiliId.isEmpty() && once.contains(u"anytype://object?objectId="_s))
                    baglantiliId = id;
            }
        }
        if (tamam != guncellenen)
            bitir(u"doğrulama: güncellenen blok sayısı tutmuyor %1 ≠ %2"_s.arg(tamam).arg(guncellenen));
        if (vurguluId.isEmpty() || baglantiliId.isEmpty())
            bitir(u"doğrulama: vurgulu ya da bağlantılı güncellenmemiş blok bulunamadı"_s);
        // Yeni bağlantı güncellenen bloklarda gerçekten var mı.
        for (auto it = beklenen.cbegin(); it != beklenen.cend(); ++it)
            if (!it.value().contains(yeniKelimeler[yeniAnahtar]))
                bitir(u"doğrulama: güncellenen blokta yeni kelime bağlantısı yok: "_s + it.key());
        const QString dogrulama = u"DOĞRULAMA TAMAM: %1 güncellenen blok saklanan metinle birebir aynı; %2 güncellenmeyen blok bayt bayt aynı "
                                  u"(vurgulu blok %3, eski bağlantılı blok %4 dahil); blok sayısı %5 değişmedi"_s
                                      .arg(tamam).arg(ayniKalan).arg(vurguluId, baglantiliId).arg(sonraBloklar.size());
        yaz(u"  "_s + dogrulama);
        o.rapor.satirlar << u"- "_s + dogrulama;
    }
    o.rapor.adim(u"Yeni bakış: 1 Kelime sayfası + Lügat'a ekleme"_s, sayfaMs, 1, 0, u"“%1”, metinde %2 kez geçiyor"_s.arg(yk.gorunen()).arg(yk.sayi));
    o.rapor.adim(u"Yeni bakış: okunan blokları bağlantılama (update_block)"_s, yeniMs - sayfaMs, 0, guncellenen,
        u"%1 blok incelendi, %2 blok güncellendi"_s.arg(incelenen).arg(guncellenen));
    o.rapor.satirlar << u"- Yeni bakış (“%1”): toplam yazım %2 ms; güncellenen blok %3 (incelenen %4)"_s.arg(yk.gorunen()).arg(yeniMs).arg(guncellenen).arg(incelenen);
    const EsitlemeSonucu es2 = esitlemeBekle(o, o.esitlemeSn);
    o.rapor.adim(u"eşitleme (yeni bakıştan sonra)"_s, es2.ms < 0 ? 0 : es2.ms, 0, 0,
        es2.tamam ? u"synced; bekleyen %1 → %2"_s.arg(es2.bekleyenIlk).arg(es2.bekleyenSon)
                  : (es2.durum == u"local_only"_s ? u"ölçülemez: %1"_s : u"TAMAMLANMADI: %1"_s).arg(es2.not_));
    o.rapor.bellekOku(u"son"_s, pid);
    o.rapor.satirlar << u"- Eşitleme (ilk yazım): %1; (yeni bakış): %2"_s.arg(es1.tamam ? u"synced"_s : es1.not_, es2.tamam ? u"synced"_s : es2.not_);
    if (!s.al(u"dok"_s).isEmpty()) {   // yalnız geliştirme: son sayfa dökümü
        QFile d(s.al(u"dok"_s));
        if (d.open(QIODevice::WriteOnly | QIODevice::Truncate))
            d.write(QJsonDocument(o.i.nesneOku(o.alan, kitapId, &h).value_or(QJsonObject())).toJson(QJsonDocument::Indented));
    }
    raporYaz(s.al(u"rapor"_s), o.rapor);
    o.i.kapat();
    yaz(u"Bitti: %1 sn."_s.arg(toplam.elapsed() / 1000.0, 0, 'f', 1));
    return 0;
}

// Var olan hesaptaki alanların eşitlemesini bekler (motor açık kaldıkça yükleme sürer).
int kipEsitle(const Secenekler& s)
{
    Ortam o;
    o.motor = s.al(u"motor"_s);
    o.dizin = s.al(u"dizin"_s);
    const int sn = s.al(u"esitleme-sn"_s, u"1200"_s).toInt();
    motoruAc(o, false, s.al(u"ifade-dosyasi"_s), u"Okur Deneme"_s);
    QString h;
    const auto y = o.i.istek("GET", u"/v2/spaces"_s, std::nullopt, &h);
    if (!y)
        hataysaBitir(u"alanlar"_s, h);
    for (const QJsonValue& v : y->value(u"data"_s).toArray()) {
        o.alan = v.toObject().value(u"id"_s).toString();
        const QString ad = v.toObject().value(u"name"_s).toString();
        if (ad != u"Okur Deneme"_s && ad != u"Okur Başarım"_s)
            continue;
        yaz(u"Alan %1 bekleniyor."_s.arg(ad));
        const EsitlemeSonucu es = esitlemeBekle(o, sn);
        yaz(u"SONUÇ %1: %2, %3 sn, bekleyen %4 → %5 %6"_s.arg(ad, es.durum).arg(es.ms / 1000).arg(es.bekleyenIlk).arg(es.bekleyenSon).arg(es.not_));
    }
    o.i.kapat();
    return 0;
}

// Var olan hesapta var olan alan için yalnız davet üretir (yeniden yazım/ölçüm yok).
int kipDavet(const Secenekler& s)
{
    Ortam o;
    o.motor = s.al(u"motor"_s);
    o.dizin = s.al(u"dizin"_s);
    const QString ad = s.al(u"alan-adi"_s, u"Okur Deneme 2"_s);
    if (ifadeOku(s.al(u"ifade-dosyasi"_s)).isEmpty())
        bitir(u"ifade dosyası yok: davet yalnız var olan hesap için"_s);
    motoruAc(o, false, s.al(u"ifade-dosyasi"_s), ad);
    QString h;
    const auto y = o.i.istek("GET", u"/v2/spaces"_s, std::nullopt, &h, {{u"ids"_s, u"full"_s}});
    if (!y)
        hataysaBitir(u"alanlar"_s, h);
    for (const QJsonValue& v : y->value(u"data"_s).toArray())
        if (v.toObject().value(u"name"_s).toString() == ad)
            o.alan = v.toObject().value(u"id"_s).toString();
    if (o.alan.isEmpty())
        hataysaBitir(u"alan bulunamadı"_s, ad);
    const EsitlemeSonucu es = esitlemeBekle(o, 300);
    yaz(u"Alan eşitleme durumu: %1"_s.arg(es.durum));
    davet(o, ad, s.al(u"davet-dosyasi"_s));
    o.i.kapat();
    return 0;
}

int kipCss(const Secenekler& s)
{
    const QString cikti = s.al(u"cikti"_s);
    if (cikti.isEmpty())
        bitir(u"--cikti gerekli"_s, 2);
    QString yazi = s.al(u"yazi-tipi"_s);
    if (yazi.isEmpty())
        yazi = QDir::cleanPath(Kaynaklar::herkulKoku() + u"/../../res/font/herkul_shaikh_hamdullah_mushaf.ttf"_s);
    QFile f(yazi);
    if (!f.open(QIODevice::ReadOnly))
        bitir(u"yazı tipi okunamadı: "_s + yazi);
    const QByteArray ttf = f.readAll();
    QString mevcut;
    if (!s.al(u"mevcut"_s).isEmpty()) {
        QFile m(s.al(u"mevcut"_s));
        if (m.open(QIODevice::ReadOnly))
            mevcut = QString::fromUtf8(m.readAll());
    }
    const QString css = birlestir(mevcut, okurBolumu(ttf));
    QDir().mkpath(QFileInfo(cikti).absolutePath());
    QFile c(cikti);
    if (!c.open(QIODevice::WriteOnly | QIODevice::Truncate))
        bitir(u"çıktı yazılamadı"_s);
    c.write(css.toUtf8());
    yaz(u"custom.css yazıldı: %1 (%2 bayt, yazı tipi %3 bayt)"_s.arg(cikti).arg(css.toUtf8().size()).arg(ttf.size()));
    return 0;
}

} // namespace

int main(int argc, char** argv)
{
    QCoreApplication uygulama(argc, argv);
    const QStringList arg = uygulama.arguments().mid(1);
    if (arg.isEmpty())
        bitir(u"Kullanım: kelam-anytype-deneme ag|basarim|yerel-basarim|css [seçenekler] (dosya başındaki açıklamaya bakın)"_s, 2);
    const QString kip = arg.first();
    Secenekler s;
    for (qsizetype i = 1; i < arg.size(); ++i) {
        if (!arg[i].startsWith(u"--"_s) || i + 1 >= arg.size())
            bitir(u"Geçersiz seçenek: "_s + arg[i], 2);
        s.d[arg[i].mid(2)] = arg[i + 1];
        ++i;
    }
    if (kip == u"css"_s)
        return kipCss(s);
    if (kip == u"esitle"_s)
        return kipEsitle(s);
    if (kip == u"davet"_s)
        return kipDavet(s);
    if (kip == u"ag"_s || kip == u"basarim"_s || kip == u"yerel-basarim"_s || kip == u"yerel-ag"_s)
        return kipEg(kip, s);
    bitir(u"Bilinmeyen kip: "_s + kip, 2);
}

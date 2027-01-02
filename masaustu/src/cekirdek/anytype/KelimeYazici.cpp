#include "cekirdek/anytype/KelimeYazici.h"

#include "cekirdek/anytype/AnytypeIstemcisi.h"
#include "cekirdek/anytype/CiftBirlestirici.h"
#include "cekirdek/anytype/LugatKoleksiyonu.h"
#include "cekirdek/anytype/NotBloklari.h"
#include "cekirdek/anytype/NotEsitleyici.h"
#include "cekirdek/anytype/OzellikDegeri.h"
#include "cekirdek/anytype/SayfaAgaci.h"
#include "cekirdek/depo/Hlc.h"

#include <QCryptographicHash>
#include <QDateTime>
#include <QJsonDocument>
#include <QRegularExpression>
#include <QUrl>

#include <algorithm>

using namespace Qt::StringLiterals;

namespace kelam::anytype {

namespace {

const QString OP = u"op"_s;
const QString ID = u"id"_s;
const QString EKLE = u"insert_blocks"_s;
const QString IZIN_YOK = u"Anytype'a yazım şu an kapalı (yazma kapısı kapalı, kaydetmeyen kip ya da oturum belirsiz)"_s;
// Sayfadaki bölüm sırası (KelimeSayfasiPlani): yeni bölümün yeri bununla bulunur.
const QStringList BOLUM_SIRASI{u"herkul"_s, u"tdv"_s, u"kubbealti"_s, u"notlar"_s, u"yerler"_s};
const QString NOTLAR = u"notlar"_s;
// Bölüm başlıkları (KelimeSayfasiPlani.cpp): bozuk kayıtta bölge sınırı.
const QString BASLIK_TURU = u"heading_3"_s;
const QStringList BASLIKLAR{u"Herkul anlamı"_s, u"TDV"_s, u"Kubbealtı"_s, u"Notlarım"_s, u"Geçtiği yerler"_s};

// Plan anahtarının bölümü (KelimeSayfasiPlani.h'deki biçimler).
QString bolumu(const QString& k)
{
    if (k.startsWith(u"bas:"_s)) return k.mid(4);
    if (k.startsWith(u"herkul:"_s)) return u"herkul"_s;
    if (k.startsWith(u"tdv:"_s)) return u"tdv"_s;
    if (k.startsWith(u"kub:"_s)) return u"kubbealti"_s;
    if (k.startsWith(u"yer:"_s)) return u"yerler"_s;
    return {};
}

bool korunur(const QString& k, const QSet<QString>& onekler)
{
    return std::any_of(onekler.begin(), onekler.end(), [&](const QString& o) { return !o.isEmpty() && k.startsWith(o); });
}

// Motorun yazılanı kanonikleştirmesine dayanıklı imza (CiftBirlestirici ve SayfaYazici'deki gibi): tür + metnin etiketsiz
// harf ve rakamları.
QString imza(const QString& tur, QString metin)
{
    static const QRegularExpression etiket(u"<[^>]*>"_s);
    metin.remove(etiket);
    QString s;
    for (const QChar c : std::as_const(metin))
        if (c.isLetterOrNumber()) s += c.toLower();
    return ozet(tur + u'\x1f' + s, 12);
}

QJsonObject belgeBlogu(const SayfaBlogu& b)
{
    QJsonObject o{{u"type"_s, b.tur}, {u"text"_s, b.metin}};
    if (!b.hiza.isEmpty() && hizaNormal(b.hiza) != hizaNormal(QString())) o.insert(u"align"_s, b.hiza);
    return o;
}

// Bloğu hedefe döndürür: metin (ve varsa hiza); tür yalnız farklıysa (SayfaYazici ile aynı kural).
QJsonObject guncellemeIslemi(const QString& id, const QJsonObject& hedef, const QString& simdikiTur)
{
    QJsonObject set{{u"text"_s, hedef.value(u"text"_s).toString()}};
    if (hedef.contains(u"align"_s)) set[u"align"_s] = hedef.value(u"align"_s);
    if (simdikiTur != hedef.value(u"type"_s).toString()) {
        set[u"type"_s] = hedef.value(u"type"_s);
        if (simdikiTur == u"checkbox"_s) set[u"checked"_s] = QJsonValue::Null;   // motor başka türde `checked` kabul etmez
    }
    return QJsonObject{{OP, u"update_block"_s}, {ID, id}, {u"set"_s, set}};
}

// ---- özellik değerlerinin karşılaştırması: ortak başlıkta (OzellikDegeri.h; A3-1/C2) ----
using ozellik_degeri::ayniDeger;
using ozellik_degeri::bos;

// ---- yerel defter: yarıda kalan eklemenin izi ----
struct Yetim {
    QMap<QString, std::pair<QString, QString>> bilinen;   // plan k → (kimlik, üretim özeti)
    // Sonucu bilinmeyen ekleme (A1 niyeti): çapa, plan k'leri, üretim özetleri ve imzaları (sırayla).
    QJsonObject capa;
    QStringList niyet, uretim, imzalar;

    bool bos() const { return bilinen.isEmpty() && niyet.isEmpty(); }
    void niyetiSil()
    {
        capa = {};
        niyet.clear();
        uretim.clear();
        imzalar.clear();
    }
    static Yetim coz(const QString& metin)
    {
        Yetim y;
        const QJsonObject o = QJsonDocument::fromJson(metin.toUtf8()).object();
        const QJsonObject k = o.value(u"k"_s).toObject();
        for (auto it = k.begin(); it != k.end(); ++it) {
            const QJsonArray a = it.value().toArray();
            if (!a.at(0).toString().isEmpty()) y.bilinen.insert(it.key(), {a.at(0).toString(), a.at(1).toString()});
        }
        const QJsonObject n = o.value(u"n"_s).toObject();
        const auto liste = [&n](const QString& ad) {
            QStringList l;
            for (const QJsonValue& v : n.value(ad).toArray()) l << v.toString();
            return l;
        };
        y.capa = n.value(u"c"_s).toObject();
        y.niyet = liste(u"k"_s);
        y.uretim = liste(u"u"_s);
        y.imzalar = liste(u"i"_s);
        if (y.capa.isEmpty() || y.niyet.isEmpty() || y.uretim.size() != y.niyet.size() || y.imzalar.size() != y.niyet.size())
            y.niyetiSil();   // eksik iz: niyet aranmaz (en çok bir kopya)
        return y;
    }
    QString yaz() const
    {
        if (bos()) return u""_s;
        QJsonObject k;
        for (auto it = bilinen.cbegin(); it != bilinen.cend(); ++it) k.insert(it.key(), QJsonArray{it->first, it->second});
        QJsonObject o{{u"k"_s, k}};
        if (!niyet.isEmpty())
            o.insert(u"n"_s, QJsonObject{{u"c"_s, capa}, {u"k"_s, QJsonArray::fromStringList(niyet)},
                                 {u"u"_s, QJsonArray::fromStringList(uretim)}, {u"i"_s, QJsonArray::fromStringList(imzalar)}});
        return QString::fromUtf8(QJsonDocument(o).toJson(QJsonDocument::Compact));
    }
};

const QString YETIM = u"yetim"_s;

QString etiketsiz(QString m)
{
    static const QRegularExpression etiket(u"<[^>]*>"_s);
    return m.remove(etiket);
}

// A1 niyetiBul'un kelime eşi: eklemenin konduğu yerdeki ardışık k kardeş (çapanın hemen ardı / hemen önü / sayfanın sonu).
// Sayfanın geri kalanı aranmaz.
// Nesne yok (kalıcı silinmiş ya da hiç olmamış): JSON API'nin "HTTP 404 …" / "HTTP 410 …" yanıtı (JsonApi.cpp biçimi). Metnin
// başka bir yerinde geçen "404" (ağ geçidi iletisi) sayılmaz.
bool nesneYok(const QString& hata)
{
    static const QRegularExpression yok(u"(^|[^0-9A-Za-z])HTTP 4(04|10)\\b"_s);
    return yok.match(hata).hasMatch();
}

QList<int> niyetAdaylari(const QJsonObject& capa, const Agac& agac, int k)
{
    QList<int> l;
    if (capa.contains(u"after"_s) || capa.contains(u"before"_s)) {
        const bool ardi = capa.contains(u"after"_s);
        const int a = agac.bul(capa.value(ardi ? u"after"_s : u"before"_s).toString());
        if (a < 0) return {};
        const QList<int>& kard = agac.kardesler(a);
        const int p = int(kard.indexOf(a));
        const int bas = ardi ? p + 1 : p - k;
        if (bas < 0 || bas + k > kard.size()) return {};
        return kard.mid(bas, k);
    }
    if (k > agac.ustler.size()) return {};
    return agac.ustler.mid(agac.ustler.size() - k, k);
}

}  // namespace

KelimeYazici::KelimeYazici(Baglam baglam) : baglam_(std::move(baglam)) {}

// ---------------------------------------------------------------------------------------------------------------- hesapla

KelimeYazimi KelimeYazici::hesapla(const KelimeSayfasiPlani& plan, const KelimeEslemesi& kayit, const QJsonArray& mevcutBloklar,
    const QJsonObject& mevcutOzellikler)
{
    KelimeYazimi y;
    const Agac agac(mevcutBloklar);
    const QList<PlanBlogu>& pl = plan.okurBloklari;
    QSet<QString> plandaki;
    for (const PlanBlogu& b : pl) plandaki.insert(b.k);

    // 1. Kayıttaki Okur bloklarından sayfada olanlar (k → indis).
    QHash<QString, int> var;
    for (auto it = kayit.bloklar.cbegin(); it != kayit.bloklar.cend(); ++it)
        if (const int i = agac.bul(*it); i >= 0) var.insert(it.key(), i);

    // 2. Şüpheli bloklar (A2-20): imzası plan bloğununkiyle tutmayan ya da plandan düşen şüpheli kayıttan bırakılır (kullanıcının
    //    olur, işlem almaz); planda imzası tutan şüpheli yerini korur ama güncellenmez.
    QSet<QString> sahipli = kayit.kimlikler();
    QHash<QString, const PlanBlogu*> planda;
    for (const PlanBlogu& b : pl) planda.insert(b.k, &b);
    for (auto it = var.begin(); it != var.end();) {
        const SayfaBlogu& sb = agac.b[*it];
        const PlanBlogu* b = planda.value(it.key());
        if (kayit.supheli.contains(sb.id) && !korunur(it.key(), plan.korunacakOnekler)
            && (!b || imza(sb.tur, sb.metin) != imza(b->blok.value(u"type"_s).toString(), b->blok.value(u"text"_s).toString()))) {
            sahipli.remove(sb.id);
            it = var.erase(it);
        } else {
            ++it;
        }
    }

    // 3. K35 (A2-20): kayıt bozuksa yalnız üretim özeti birebir tutan, KENDİ BÖLÜMÜNÜN içindeki üst düzey kayıtsız blok geri
    //    sahiplenilir, plan sırasıyla artan. Bölüm: sahiplenilen kendi başlığından sonra, sayfadaki bir sonraki bölüm
    //    başlığından önce (Notlarım'ın altı hiçbir plan bloğunun bölgesi değildir). Başlığı bulunamayan bölümün blokları
    //    sahiplenilmez, yeniden eklenir (en çok bir kopya; kullanıcı içeriğine dokunulmaz).
    QSet<QString> sahiplenilen;
    if (kayit.bozuk) {
        const QList<int>& ust = agac.ustler;
        QList<int> sinirlar;
        for (int p = 0; p < ust.size(); ++p) {
            const SayfaBlogu& sb = agac.b[ust[p]];
            if (sb.tur == BASLIK_TURU && BASLIKLAR.contains(etiketsiz(sb.metin).trimmed())) sinirlar << p;
        }
        const auto uygun = [&](int p, const QString& u) {
            const SayfaBlogu& sb = agac.b[ust[p]];
            return !sahipli.contains(sb.id) && EslemeKaydi::uretimOzeti(belgeBlogu(sb)) == u;
        };
        const auto sahiplen = [&](const QString& k, int p) {
            var.insert(k, ust[p]);
            sahipli.insert(agac.b[ust[p]].id);
            sahiplenilen.insert(agac.b[ust[p]].id);
        };
        QHash<QString, int> basKonumu;
        int imlec = -1;
        for (const PlanBlogu& b : pl) {
            if (!b.k.startsWith(u"bas:"_s) || var.contains(b.k)) continue;
            const QString u = EslemeKaydi::uretimOzeti(b.blok);
            for (int p = imlec + 1; p < ust.size(); ++p)
                if (uygun(p, u)) {
                    sahiplen(b.k, p);
                    basKonumu.insert(bolumu(b.k), p);
                    imlec = p;
                    break;
                }
        }
        QHash<QString, int> bolumImleci;
        for (const PlanBlogu& b : pl) {
            if (b.k.startsWith(u"bas:"_s) || var.contains(b.k)) continue;
            const QString bolum = bolumu(b.k);
            if (!basKonumu.contains(bolum)) continue;
            const int bas = basKonumu.value(bolum);
            int son = int(ust.size());
            for (const int x : std::as_const(sinirlar))
                if (x > bas) {
                    son = x;
                    break;
                }
            int& im = bolumImleci.insert(bolum, bolumImleci.value(bolum, bas)).value();
            const QString u = EslemeKaydi::uretimOzeti(b.blok);
            for (int p = im + 1; p < son; ++p)
                if (uygun(p, u)) {
                    sahiplen(b.k, p);
                    im = p;
                    break;
                }
        }
    }

    // 3. Yeni kayıt ve güncellemeler.
    KelimeEslemesi& yeni = y.yeniKayit;
    yeni = kayit;
    yeni.bloklar.clear();
    yeni.metinOzet.clear();
    yeni.uretimOzet.clear();
    yeni.supheli.clear();
    yeni.bozuk = false;
    const auto tasi = [&](const QString& k, const QString& id) {
        yeni.bloklar.insert(k, id);
        if (kayit.supheli.contains(id)) yeni.supheli.insert(id);
        if (kayit.metinOzet.contains(id)) yeni.metinOzet.insert(id, kayit.metinOzet.value(id));
        if (kayit.uretimOzet.contains(id)) yeni.uretimOzet.insert(id, kayit.uretimOzet.value(id));
    };
    QList<QJsonObject> guncellemeler;
    for (const PlanBlogu& b : pl) {
        const QString planUretim = EslemeKaydi::uretimOzeti(b.blok);
        if (!var.contains(b.k)) {
            const QString tutucu = YENI_ONEKI + b.k;
            yeni.bloklar.insert(b.k, tutucu);
            yeni.uretimOzet.insert(tutucu, planUretim);
            continue;
        }
        const SayfaBlogu& sb = agac.b[var.value(b.k)];
        yeni.bloklar.insert(b.k, sb.id);
        if (sahiplenilen.contains(sb.id) || kayit.supheli.contains(sb.id)) {
            // Birebir sahiplenilen güncel; şüpheli hiç güncellenmez (imzası tutuyor, yerini korur).
            if (kayit.supheli.contains(sb.id)) yeni.supheli.insert(sb.id);
            yeni.uretimOzet.insert(sb.id, planUretim);
            yeni.metinOzet.insert(sb.id, EslemeKaydi::metinOzeti(sb.metin));
            continue;
        }
        const QString hedefMetin = b.blok.value(u"text"_s).toString();
        const QString simdiOzet = EslemeKaydi::metinOzeti(sb.metin);
        const QString kayitliMetin = kayit.metinOzet.value(sb.id);
        // R14: elle değişiklik geri okunan metnin özetine göre; özet yoksa metne göre.
        const bool elleDegisti = kayitliMetin.isEmpty()
            ? sb.metin != hedefMetin && simdiOzet != EslemeKaydi::metinOzeti(hedefMetin)
            : kayitliMetin != simdiOzet;
        const bool guncelle = kayit.uretimOzet.value(sb.id) != planUretim || sb.tur != b.blok.value(u"type"_s).toString()
            || elleDegisti;
        yeni.uretimOzet.insert(sb.id, planUretim);
        if (guncelle)
            guncellemeler << guncellemeIslemi(sb.id, b.blok, sb.tur);   // metinOzet yürütücünün geri okumasından
        else if (!kayitliMetin.isEmpty())
            yeni.metinOzet.insert(sb.id, kayitliMetin);
        else
            yeni.metinOzet.insert(sb.id, simdiOzet);
    }

    // 4. Plandan düşen Okur blokları: korunacaklar kalır; öbürleri A1 kuralıyla silinir (aşağıdan yukarı, recursive'siz; altında
    //    silinmeyecek bir blok olan kalır, kayıtta bekler).
    QSet<int> dusen;
    QHash<int, QString> dusenK;
    for (auto it = kayit.bloklar.cbegin(); it != kayit.bloklar.cend(); ++it) {
        if (plandaki.contains(it.key()) || !var.contains(it.key())) continue;
        if (korunur(it.key(), plan.korunacakOnekler)) {
            tasi(it.key(), *it);
            continue;
        }
        dusen.insert(var.value(it.key()));
        dusenK.insert(var.value(it.key()), it.key());
    }
    QHash<int, bool> silinir;
    std::function<bool(int)> silinebilir = [&](int i) -> bool {
        if (const auto it = silinir.constFind(i); it != silinir.cend()) return *it;
        bool s = dusen.contains(i);
        for (const int c : agac.cocuklar[i]) s = silinebilir(c) && s;
        silinir.insert(i, s);
        return s;
    };
    QList<int> silinecek;
    for (const int i : std::as_const(dusen)) {
        if (silinebilir(i))
            silinecek << i;
        else
            tasi(dusenK.value(i), agac.b[i].id);
    }
    std::sort(silinecek.begin(), silinecek.end(), std::greater<int>());   // belge sırasının tersi: çocuklar önce

    // 5. Eklemeler (K3): ardışık yeni plan blokları tek insert_blocks; çapa bölümdeki önceki Okur bloğu.
    const auto sayfadaki = [&](int j) -> QString {
        const auto it = var.constFind(pl[j].k);
        return it == var.cend() ? QString() : agac.b[*it].id;
    };
    // Bölüm → sayfada duran Okur blokları (plan ve korunacaklar; silinecekler değil), sayfa indisiyle.
    QHash<QString, QList<int>> bolumdeki;
    for (auto it = yeni.bloklar.cbegin(); it != yeni.bloklar.cend(); ++it)
        if (const int i = agac.bul(*it); i >= 0) bolumdeki[bolumu(it.key())] << i;
    for (auto& l : bolumdeki) std::sort(l.begin(), l.end());
    QList<QJsonObject> eklemeler;
    for (int a = 0; a < pl.size();) {
        if (var.contains(pl[a].k)) {
            ++a;
            continue;
        }
        int b = a;
        while (b + 1 < pl.size() && !var.contains(pl[b + 1].k)) ++b;
        const QString bolum = bolumu(pl[a].k);
        QJsonObject capa;
        for (int j = a - 1; j >= 0 && bolumu(pl[j].k) == bolum && capa.isEmpty(); --j)
            if (const QString id = sayfadaki(j); !id.isEmpty()) capa = QJsonObject{{u"after"_s, id}};
        for (int j = b + 1; j < pl.size() && bolumu(pl[j].k) == bolum && capa.isEmpty(); ++j)
            if (const QString id = sayfadaki(j); !id.isEmpty()) capa = QJsonObject{{u"before"_s, id}};
        const int sira = int(BOLUM_SIRASI.indexOf(bolum));
        for (int s = sira + 1; sira >= 0 && s < BOLUM_SIRASI.size() && capa.isEmpty(); ++s) {
            const QString bas = yeni.bloklar.value(u"bas:"_s + BOLUM_SIRASI[s]);
            if (agac.bul(bas) >= 0) capa = QJsonObject{{u"before"_s, bas}};
        }
        for (int s = sira - 1; s >= 0 && capa.isEmpty(); --s) {
            const QList<int> l = bolumdeki.value(BOLUM_SIRASI[s]);
            if (l.isEmpty()) continue;
            // Notlarım'ın altında notlar ve kullanıcı blokları durur: yeni bölüm onların ardına, sayfanın sonuna.
            capa = BOLUM_SIRASI[s] == NOTLAR ? QJsonObject{{u"position"_s, u"last"_s}} : QJsonObject{{u"after"_s, agac.b[l.last()].id}};
        }
        if (capa.isEmpty()) capa = QJsonObject{{u"position"_s, u"last"_s}};
        QJsonArray bloklar;
        for (int j = a; j <= b; ++j) {
            QJsonObject o = pl[j].blok;
            o.insert(ID, YENI_ONEKI + pl[j].k);
            bloklar << o;
        }
        QJsonObject islem = capa;
        islem.insert(OP, EKLE);
        islem.insert(u"blocks"_s, bloklar);
        eklemeler << islem;
        a = b + 1;
    }

    // 6. Özellikler (§7.4): elle değiştirilene bir daha yazılmaz.
    QJsonObject yazilacak;
    for (auto it = plan.ozellikler.begin(); it != plan.ozellikler.end(); ++it) {
        const QString ad = it.key();
        if (yeni.elle.contains(ad)) continue;
        const QJsonValue mevcut = mevcutOzellikler.value(ad);
        const bool kayitli = kayit.ozellikler.contains(ad);
        // Sayfadaki değer Okur'un şimdi yazacağı değerse çelişki yoktur (kesilmiş bir yazımın izi olabilir: I2).
        if (!ayniDeger(mevcut, it.value())
            && (kayitli ? !ayniDeger(mevcut, kayit.ozellikler.value(ad)) : !bos(mevcut))) {
            yeni.ozellikler.remove(ad);   // kullanıcı değiştirdi
            yeni.elle << ad;
            continue;
        }
        // İlk yazımda sayfada olmayan değer (false, 0 dahil) bir kez yazılır; sonra motorun boş değeri okutmaması fark sayılmaz.
        if (!ayniDeger(mevcut, it.value()) || (!kayitli && mevcut.isUndefined() && !it.value().isUndefined()))
            yazilacak.insert(ad, it.value());
        yeni.ozellikler.insert(ad, it.value());
    }

    // 7. Notlar kayıtla yaşar (Görev 7: notlariEsitle); blok başına özetleri de (K26). Blokları sayfada hiç kalmamış olanlar
    //    bildirilir.
    for (auto it = kayit.notlar.cbegin(); it != kayit.notlar.cend(); ++it)
        for (const QString& id : it->bloklar)
            if (kayit.metinOzet.contains(id) && !yeni.metinOzet.contains(id)) yeni.metinOzet.insert(id, kayit.metinOzet.value(id));
    for (auto it = kayit.notlar.cbegin(); it != kayit.notlar.cend(); ++it)
        if (!it->bloklar.isEmpty()
            && std::none_of(it->bloklar.begin(), it->bloklar.end(), [&](const QString& id) { return agac.bul(id) >= 0; }))
            y.silinenNotlar << it.key();

    y.islemler << eklemeler << guncellemeler;
    if (!yazilacak.isEmpty()) y.islemler << QJsonObject{{OP, u"set_properties"_s}, {u"set"_s, yazilacak}};
    for (const int i : std::as_const(silinecek)) y.islemler << QJsonObject{{OP, u"delete_block"_s}, {ID, agac.b[i].id}};
    return y;
}

// -------------------------------------------------------------------------------------------------------------- yürütücü

bool KelimeYazici::sayfayiYaz(SayfaHedefi& hedef, const KelimeSayfasiPlani& plan, const SayfaGirdisi& girdi,
    const std::function<bool()>& yazimIzni, Sonuc* sonuc, QString* hata)
{
    Sonuc yerel;
    if (!sonuc) sonuc = &yerel;
    const auto hataVer = [&](const QString& h) {
        if (hata) *hata = h;
        return false;
    };
    const auto izinVar = [&] { return !yazimIzni || yazimIzni() || hataVer(IZIN_YOK); };
    const auto defterOku = [&](const QString& ad) { return girdi.defter && girdi.defter->oku ? girdi.defter->oku(ad) : QString(); };
    const auto defterYaz = [&](const QString& ad, const QString& d) {
        if (girdi.defter && girdi.defter->yaz) girdi.defter->yaz(ad, d);
    };

    const auto okunan = hedef.oku(hata);
    if (!okunan) return false;
    const QJsonObject nesne = nesneGovdesi(*okunan);
    const QJsonObject ozellikler = nesne.value(u"properties"_s).toObject();
    const QJsonArray sayfaBloklari = nesne.value(u"blocks"_s).toArray();
    const QString kayitMetni = ozellikler.value(KelimeEslemesi::OZELLIK).toString();
    KelimeEslemesi kayit = KelimeEslemesi::coz(kayitMetni);
    if (kayit.yeniSurum) {
        sonuc->guncelle = true;   // K36: başka bir cihazdaki daha yeni Okur yazmış; bu sürüm kaydı anlamaz, dokunmaz
        return hataVer(GUNCELLE_HATASI);
    }
    // Genel denetim I-2 (R2-m3'ün kelime eşi): kapı kapalıyken not eşitlemesinin uygulayıp yazamadığı kayıt, sayfanın kaydı o
    // zamandan beri değişmediyse taban olur (NotEsitlemesi::calis ile aynı kural); bu yazım yerel tabanı düşürmez.
    if (!kayit.bozuk && !kayitMetni.isEmpty())
        if (const QJsonObject bekleyen = QJsonDocument::fromJson(defterOku(SayfaYazici::KAYIT_BEKLER_DEFTERI).toUtf8()).object();
            !bekleyen.isEmpty() && bekleyen.value(u"t"_s).toString() == kayitMetni)
            if (KelimeEslemesi k = KelimeEslemesi::coz(bekleyen.value(u"k"_s).toString()); !k.bozuk && !k.yeniSurum)
                kayit = std::move(k);

    // Yarıda kalmış eklemeler: kimliği bilinenler (sayfada, kayıtsız) Okur'un. Niyet (A2-20) yalnız eklemenin konduğu yerde,
    // imzayla aranır: üretim özeti birebir tutan Okur'un, yalnız imzası tutan şüphelidir (güncellenmez, silinmez).
    const Agac agac(sayfaBloklari);
    Yetim yetim = Yetim::coz(defterOku(YETIM));
    const bool yetimVardi = !yetim.bos();
    KelimeEslemesi kayitIle = kayit;
    if (yetimVardi) {
        const QSet<QString> sahipli = kayit.kimlikler();
        for (auto it = yetim.bilinen.cbegin(); it != yetim.bilinen.cend(); ++it) {
            if (agac.bul(it->first) < 0 || sahipli.contains(it->first)) continue;
            if (agac.bul(kayitIle.bloklar.value(it.key())) >= 0) continue;   // kayıttaki blok sayfada: o kalır
            kayitIle.bloklar.insert(it.key(), it->first);
            kayitIle.uretimOzet.insert(it->first, it->second);
            kayitIle.metinOzet.remove(it->first);
        }
        if (!yetim.niyet.isEmpty()) {
            const QList<int> aday = niyetAdaylari(yetim.capa, agac, int(yetim.niyet.size()));
            bool tutar = aday.size() == yetim.niyet.size();
            const QSet<QString> kayitli = kayitIle.kimlikler();
            for (int j = 0; tutar && j < aday.size(); ++j) {
                const SayfaBlogu& sb = agac.b[aday[j]];
                tutar = !kayitli.contains(sb.id) && imza(sb.tur, sb.metin) == yetim.imzalar[j];
            }
            for (int j = 0; tutar && j < aday.size(); ++j) {
                const QString& k = yetim.niyet[j];
                if (agac.bul(kayitIle.bloklar.value(k)) >= 0) continue;
                const SayfaBlogu& sb = agac.b[aday[j]];
                kayitIle.bloklar.insert(k, sb.id);
                kayitIle.uretimOzet.insert(sb.id, yetim.uretim[j]);
                kayitIle.metinOzet.insert(sb.id, EslemeKaydi::metinOzeti(sb.metin));
                if (EslemeKaydi::uretimOzeti(belgeBlogu(sb)) != yetim.uretim[j]) kayitIle.supheli.insert(sb.id);
            }
        }
    }
    // Yarım çift birleştirmenin kalana kopyaladığı notlar (kimliği bilinen ya da imleçle uygulandığı anlaşılan) kayda katılır
    // (I3). Defteri birleştirme temizler.
    const QString ciftDefteri = defterOku(CiftBirlestirici::DEFTER_ADI);
    if (!ciftDefteri.isEmpty() && !kayitIle.bozuk) {
        EslemeKaydi e = kayitIle.kitapKaydi();
        CiftBirlestirici::defteriKat(ciftDefteri, &e, sayfaBloklari);
        kayitIle.kitapKaydindanAl(e);
    }
    // Kalmış birleştirme imleci: fazla arşivlenmiş (ya da yok) ise imleç silinir.
    QSet<QString> oluFazlalar;
    if (girdi.fazlaYasiyor)
        for (const QString& f : kayit.tasinan.keys())
            if (!girdi.fazlaYasiyor(f)) {
                kayitIle.tasinan.remove(f);
                oluFazlalar.insert(f);
            }

    const KelimeYazimi y = hesapla(plan, kayitIle, sayfaBloklari, ozellikler);
    sonuc->silinenNotlar = y.silinenNotlar;

    // 1) Eklemeler: her biri tek PATCH; öncesinde niyet, sonrasında kimlikler yerel deftere.
    QHash<QString, QString> esle;   // yer tutucu → motor kimliği
    int i = 0;
    const int n = int(y.islemler.size());
    for (; i < n && y.islemler[i].value(OP).toString() == EKLE; ++i) {
        QJsonObject capa = y.islemler[i];
        const QJsonArray yuk = capa.take(u"blocks"_s).toArray();
        capa.remove(OP);
        QJsonArray bloklar;
        QStringList tutucular, kler;
        for (const QJsonValue& v : yuk) {
            QJsonObject o = v.toObject();
            tutucular << o.take(ID).toString();
            kler << tutucular.last().mid(YENI_ONEKI.size());
            bloklar << o;
        }
        if (!izinVar()) return false;
        yetim.capa = capa;
        yetim.niyet = kler;
        yetim.uretim.clear();
        yetim.imzalar.clear();
        for (const QJsonValue& v : std::as_const(bloklar)) {
            const QJsonObject o = v.toObject();
            yetim.uretim << EslemeKaydi::uretimOzeti(o);
            yetim.imzalar << imza(o.value(u"type"_s).toString(), o.value(u"text"_s).toString());
        }
        defterYaz(YETIM, yetim.yaz());
        QStringList kimlikler;
        QString h;
        const bool tamam = hedef.bloklariEkle(capa, bloklar, &kimlikler, &h);
        if (tamam && kimlikler.size() == tutucular.size()) {
            for (int j = 0; j < tutucular.size(); ++j) {
                esle.insert(tutucular[j], kimlikler[j]);
                yetim.bilinen.insert(kler[j], {kimlikler[j], y.yeniKayit.uretimOzet.value(tutucular[j])});
            }
            yetim.niyetiSil();
            defterYaz(YETIM, yetim.yaz());
            continue;
        }
        // Sonuç belirsiz: niyet kalır (sonraki yazım blokları imzayla bulur); uygulanmadığı kesinse silinir.
        if (!tamam && AnytypeIstemcisi::uygulanmadigiKesin(h)) yetim.niyetiSil();
        defterYaz(YETIM, yetim.yaz());
        return hataVer(!tamam ? h : u"eklenen blok sayısı tutmuyor (%1/%2)"_s.arg(kimlikler.size()).arg(tutucular.size()));
    }

    // 2) Diğer işlemler; silmeler en sonda, ayrı PATCH'lerde. Görmediğimiz bir çocuk ("has N descendant") o bloğu ve
    //    atalarını bırakır; gerisi sürer (kayıtta bekler).
    //    Özellikler bloklarla değil, kayıtla aynı PATCH'te yazılır (I2): arada kesilen yazım Okur'un kendi değerini "elle"
    //    saydırmaz.
    QList<QJsonObject> kalan, silmeler;
    QJsonObject ozellikSet;
    QSet<QString> silinecekler;
    for (; i < n; ++i) {
        const QString op = y.islemler[i].value(OP).toString();
        if (op == u"set_properties"_s) {
            ozellikSet = y.islemler[i].value(u"set"_s).toObject();
        } else if (op == u"delete_block"_s) {
            silmeler << y.islemler[i];
            silinecekler.insert(y.islemler[i].value(ID).toString());
        } else {
            kalan << y.islemler[i];
        }
    }
    QHash<QString, QString> ebeveyni;
    for (int j = 0; j < agac.b.size(); ++j)
        if (agac.b[j].ebeveyn >= 0) ebeveyni.insert(agac.b[j].id, agac.b[agac.b[j].ebeveyn].id);
    const int belgeBoyu = int(sayfaBloklari.size()) + int(esle.size());
    const auto gonder = [&](QList<QJsonObject> l, bool silme) {
        int enCok = SayfaYazici::paketBoyu(belgeBoyu);
        for (int k = 0; k < l.size();) {
            if (!izinVar()) return false;
            const QJsonArray paket = SayfaYazici::paketle(l.mid(k, enCok), enCok).value(0);
            QString h;
            if (hedef.yamala(paket, &h)) {
                k += int(paket.size());
                continue;
            }
            if (h.contains(u"re-rendering work"_s) && enCok > 1) {
                enCok = std::max(1, enCok / 2);
                continue;
            }
            static const QRegularExpression cocuklu(uR"re(block "([^"]+)" has \d+ descendant)re"_s);
            if (const auto m = cocuklu.match(h); silme && m.hasMatch()) {
                QSet<QString> birak{m.captured(1)};
                for (QString e = ebeveyni.value(m.captured(1)); !e.isEmpty(); e = ebeveyni.value(e)) birak.insert(e);
                const qsizetype once = l.size();
                for (qsizetype j = l.size() - 1; j >= k; --j)
                    if (birak.contains(l[j].value(ID).toString())) l.removeAt(j);
                if (l.size() < once) continue;
            }
            return hataVer(h);
        }
        return true;
    };
    if (!gonder(kalan, false) || !gonder(silmeler, true)) return false;

    // 3) Geri oku (işlem olduysa): yeni ve güncellenen blokların özetleri motorun okuduğu metinden (R14).
    QJsonArray sonBloklar = sayfaBloklari;
    QJsonObject sonOzellikler = ozellikler;
    if (!kalan.isEmpty() || !silmeler.isEmpty() || !esle.isEmpty()) {
        const auto geri = hedef.oku(hata);
        if (!geri) return false;
        sonBloklar = nesneGovdesi(*geri).value(u"blocks"_s).toArray();
        sonOzellikler = nesneGovdesi(*geri).value(u"properties"_s).toObject();
    }
    QHash<QString, QString> okunanMetin;
    for (const QJsonValue& v : sonBloklar) okunanMetin.insert(v.toObject().value(ID).toString(), v.toObject().value(u"text"_s).toString());
    const auto coz = [&](const QString& s) { return s.startsWith(YENI_ONEKI) ? esle.value(s) : s; };
    KelimeEslemesi son = y.yeniKayit;
    ozellik_degeri::isteDegiseniBirak(&ozellikSet, &son.ozellikler, kayit.ozellikler, ozellikler, sonOzellikler,
        KelimeEslemesi::coz(sonOzellikler.value(KelimeEslemesi::OZELLIK).toString()).ozellikler);
    son.bloklar.clear();
    son.uretimOzet.clear();
    son.metinOzet.clear();
    for (auto it = y.yeniKayit.bloklar.cbegin(); it != y.yeniKayit.bloklar.cend(); ++it) {
        const QString id = coz(*it);
        if (id.isEmpty() || !okunanMetin.contains(id)) continue;
        son.bloklar.insert(it.key(), id);
        if (const QString u = y.yeniKayit.uretimOzet.value(*it); !u.isEmpty()) son.uretimOzet.insert(id, u);
        son.metinOzet.insert(id, y.yeniKayit.metinOzet.contains(*it) ? y.yeniKayit.metinOzet.value(*it)
                                                                     : EslemeKaydi::metinOzeti(okunanMetin.value(id)));
    }
    // Not bloklarının özetleri (K26; notlariEsitle yazar) blok sayfada durdukça kalır.
    for (auto it = y.yeniKayit.notlar.cbegin(); it != y.yeniKayit.notlar.cend(); ++it)
        for (const QString& id : it->bloklar)
            if (y.yeniKayit.metinOzet.contains(id) && okunanMetin.contains(id) && !son.metinOzet.contains(id))
                son.metinOzet.insert(id, y.yeniKayit.metinOzet.value(id));
    QSet<QString> sup;
    for (const QString& id : std::as_const(y.yeniKayit.supheli))
        if (okunanMetin.contains(id)) sup.insert(id);
    son.supheli = sup;
    // Silinemeyen (motor reddi: görmediğimiz çocuk) eski Okur blokları kayıttan düşmesin: sonraki yazım yeniden dener.
    for (auto it = kayitIle.bloklar.cbegin(); it != kayitIle.bloklar.cend(); ++it)
        if (silinecekler.contains(*it) && !son.bloklar.contains(it.key()) && okunanMetin.contains(*it)) {
            son.bloklar.insert(it.key(), *it);
            if (kayitIle.uretimOzet.contains(*it)) son.uretimOzet.insert(*it, kayitIle.uretimOzet.value(*it));
            son.metinOzet.insert(*it, kayitIle.metinOzet.value(*it, EslemeKaydi::metinOzeti(okunanMetin.value(*it))));
        }
    QStringList yazilislar(girdi.yazilislar.cbegin(), girdi.yazilislar.cend());
    yazilislar.removeAll(QString());
    std::sort(yazilislar.begin(), yazilislar.end());
    son.yazilislar = yazilislar;
    const QSet<QString> eskiYazilis(kayit.yazilislar.cbegin(), kayit.yazilislar.cend());
    const QSet<QString> yeniYazilis(yazilislar.cbegin(), yazilislar.cend());
    sonuc->baglantiDegisti = !(yeniYazilis - eskiYazilis).isEmpty();
    sonuc->degisenYazilislar = (yeniYazilis - eskiYazilis) + (eskiYazilis - yeniYazilis);

    // 4) Lügat (K34): kayıtta yoksa bir kez eklenir (yazım kapısını lugataEkle sorar); kullanıcı sonra çıkarırsa geri eklenmez.
    if (!son.lugat && girdi.lugataEkle && girdi.lugataEkle()) son.lugat = true;
    sonuc->lugatta = son.lugat;

    // 5) Özellikler ve kayıt tek set_properties'te (kayıt yalnız değiştiyse; her yazım nesnenin geçmişine değerin tamamını
    //    ekler).
    const QString yeniMetin = son.yaz();
    if (yeniMetin != kayitMetni) ozellikSet.insert(KelimeEslemesi::OZELLIK, yeniMetin);
    if (!ozellikSet.isEmpty()) {
        if (!izinVar()) return false;
        if (!hedef.yamala(QJsonArray{QJsonObject{{OP, u"set_properties"_s}, {u"set"_s, ozellikSet}}}, hata)) return false;
    }
    if (yetimVardi || !esle.isEmpty()) defterYaz(YETIM, u""_s);
    if (!oluFazlalar.isEmpty() && !ciftDefteri.isEmpty())
        defterYaz(CiftBirlestirici::DEFTER_ADI, CiftBirlestirici::defterdenSil(ciftDefteri, oluFazlalar));
    // 6) Notlar (Görev 7): bloklar ve "Notlarım" başlığı yerindeyken.
    if (girdi.notlar && girdi.notlar->gecerli()) return notlariEsitle(hedef, plan.notlar, *girdi.notlar, &sonuc->notlar, hata);
    return true;
}

// ------------------------------------------------------------------------------------------------------------------ notlar

namespace {

const QString NOT_NIYETI = u"notyazim"_s;
// A2-37: kapı kapalıyken yazılamayan kayıt: {"t": sayfanın o anki kaydı, "k": bu cihazın uyguladığı hâl} (KelimeEslemesi::yaz).
const QString& KAYIT_BEKLER = SayfaYazici::KAYIT_BEKLER_DEFTERI;
const QString ONCEKI_SURUM = u"Önceki sürüm"_s;
const QString OKURDAKI_SURUM = u"Okur'daki sürüm"_s;
const QString SURUM_BILINMIYOR = u"-"_s;
const QString ANYTYPE_ADI = u"Anytype"_s;
const QString BASKA_CIHAZ = u"başka cihaz"_s;

// Bir sayfadaki notların eşitlenmesi (KelimeYazici::notlariEsitle). Her not ayrı PATCH; sayfa her yazımdan sonra yeniden
// okunur (kelime sayfası küçüktür). Kayıt bellekte ilerler, en sonda tek set_properties'te yazılır.
class NotEsitlemesi {
public:
    NotEsitlemesi(SayfaHedefi& hedef, const QStringList& sira, const KelimeNotBaglami& b, KelimeNotSonucu* sonuc, QString* hata)
        : hedef_(hedef), sira_(sira), b_(b), sonuc_(sonuc), hata_(hata)
    {
    }

    bool calis()
    {
        if (!oku()) return false;
        if (arsiv_) return true;   // çöpteki sayfa: hiçbir not silinmez, yazılmaz
        kayitMetni_ = ozellikler_.value(KelimeEslemesi::OZELLIK).toString();
        kayit_ = KelimeEslemesi::coz(kayitMetni_);
        if (kayit_.yeniSurum) return hataVer(KelimeYazici::GUNCELLE_HATASI);
        if (kayit_.bozuk || kayitMetni_.isEmpty()) {
            // Kayıt yok ya da onarılacak: önce kelime_sayfasi (Okur blokları ve kaydı).
            sonuc_->sayfaYaz = true;
            return true;
        }
        // A2-37: kapı kapalıyken uygulanıp yazılamamış kayıt, sayfanın kaydı o zamandan beri değişmediyse geçer.
        const QJsonObject bekleyen = QJsonDocument::fromJson(defterOku(KAYIT_BEKLER).toUtf8()).object();
        if (!bekleyen.isEmpty() && bekleyen.value(u"t"_s).toString() == kayitMetni_)
            // Daha yeni bir Okur'un (sürüm düşürüldü) ya da bozuk k taban olmaz: boş kayıt sayılıp sayfanınkini boşaltırdı.
            if (KelimeEslemesi k = KelimeEslemesi::coz(bekleyen.value(u"k"_s).toString()); !k.bozuk && !k.yeniSurum)
                kayit_ = std::move(k);
        // R3-m3 (kitap notlarındaki R2-m1): önceki yerel kip okumalarında bütün blokları yok görülen notlar
        // (anahtar → {"h": Okur HLC'si, "z": ilk görülme}).
        eskiGozlem_ = bekleyen.value(u"s"_s).toObject();
        simdi_ = b_.saat ? b_.saat() : QDateTime::currentMSecsSinceEpoch();
        ilkDegisme_ = degisme_;
        niyet_ = QJsonDocument::fromJson(defterOku(NOT_NIYETI).toUtf8()).object();
        niyetleriSahiplen();

        QStringList notlar = sira_;
        for (const QString& n : kayit_.notlar.keys())
            if (!notlar.contains(n)) notlar << n;
        bool tamam = true;
        for (const QString& n : std::as_const(notlar)) {
            const bool kayitliydi = kayit_.notlar.contains(n);
            const EslemeKaydi::Not once = kayit_.notlar.value(n);
            if (!notuEsitle(n)) {
                if (std::exchange(bekletildi_, false)) {
                    // A2-37: bu notun Anytype'a yazımı kapıyı bekliyor; kaydı olduğu gibi kalır, öbür notlar Okur'a inmeyi sürdürür.
                    if (kayitliydi)
                        kayit_.notlar.insert(n, once);
                    else
                        kayit_.notlar.remove(n);
                    continue;
                }
                tamam = false;
                break;
            }
            islenen_.insert(n);
        }
        // Biten notların kaydı yazılır (yarıda kalan notun kaydı aynı kalır).
        const QString hataMetni = hata_ ? *hata_ : QString();
        if (!kaydiYaz()) return false;
        if (!tamam && hata_) *hata_ = hataMetni;
        return tamam;
    }

private:
    bool hataVer(const QString& h)
    {
        if (hata_) *hata_ = h;
        return false;
    }
    QString defterOku(const QString& ad) const { return b_.defter.oku ? b_.defter.oku(ad) : QString(); }
    void defterYaz(const QString& ad, const QString& d) const
    {
        if (b_.defter.yaz) b_.defter.yaz(ad, d);
    }
    void niyetleriYaz() const
    {
        defterYaz(NOT_NIYETI,
            niyet_.isEmpty() ? QString() : QString::fromUtf8(QJsonDocument(niyet_).toJson(QJsonDocument::Compact)));
    }
    bool izinVar() { return !b_.yazimIzni || b_.yazimIzni() || hataVer(IZIN_YOK); }
    // A2-37: kapı kapalı ve çekme sürebilir: yazım bekletilir (hata değil).
    bool kapiBekletir() const { return b_.yazimIzni && !b_.yazimIzni() && yerelSurer(); }
    bool yerelSurer() const { return b_.yerelSurebilir && b_.yerelSurebilir(); }

    bool oku()
    {
        const auto o = hedef_.oku(hata_);
        if (!o) return false;
        const QJsonObject nesne = nesneGovdesi(*o);
        etag_ = o->value(u"etag"_s).toString(nesne.value(u"etag"_s).toString());
        ham_ = nesne.value(u"blocks"_s).toArray();
        agac_.emplace(ham_);
        ozellikler_ = nesne.value(u"properties"_s).toObject();
        degisme_ = tarihOzelligi(nesne, u"last_modified_date"_s).value_or(0);
        arsiv_ = arsivde(nesne);
        return true;
    }
    const Agac& agac() const { return *agac_; }

    // Tek PATCH, If-Match ile; sonra sayfa yeniden okunur. olusan: created_blocks.
    bool yamala(const QJsonArray& islemler, QJsonObject* olusan, bool* belirsiz = nullptr)
    {
        if (kapiBekletir()) {
            bekletildi_ = true;   // notun yazımı kapıyı bekler (calis); belirsiz değil: niyet geri alınır
            sonuc_->kayitBekliyor = true;
            return false;
        }
        if (!izinVar()) return false;
        QString h;
        const auto y = hedef_.yamalaKosullu(islemler, etag_, &h);
        if (!y) {
            if (belirsiz) *belirsiz = !AnytypeIstemcisi::uygulanmadigiKesin(h);
            return hataVer(h);
        }
        if (olusan) *olusan = y->value(u"created_blocks"_s).toObject();
        return oku();
    }

    // Sayfadaki indisler, belge sırasıyla.
    QList<int> yerler(const QStringList& ids) const
    {
        QList<int> l;
        for (const QString& id : ids)
            if (const int i = agac().bul(id); i >= 0) l << i;
        std::sort(l.begin(), l.end());
        return l;
    }
    QJsonArray icerik(const QList<int>& l) const
    {
        QJsonArray a;
        for (const int i : l) a << ham_[i];
        return a;
    }
    QStringList kimlikleri(const QList<int>& l) const
    {
        QStringList s;
        for (const int i : l) s << agac().b[i].id;
        return s;
    }
    int ustAtasi(int i) const
    {
        while (agac().b[i].ebeveyn >= 0) i = agac().b[i].ebeveyn;
        return i;
    }
    QString cihazAdi(const QString& hlc) const
    {
        return b_.cihaz.isEmpty() || Hlc::cihazi(hlc) == b_.cihaz ? b_.cihazAdi : BASKA_CIHAZ;
    }
    // Kayıttaki ya da sürüm bloğu olarak sahiplenilmiş bütün bloklar.
    QSet<QString> sahipli() const
    {
        QSet<QString> s = kayit_.kimlikler();
        for (const EslemeKaydi::Not& n : std::as_const(kayit_.notlar))
            for (auto it = n.surum.cbegin(); it != n.surum.cend(); ++it) s.insert(it.key());
        return s;
    }
    // Notun (blokları ve sürüm grupları) sayfadaki son üst düzey bloğu; yoksa boş.
    QString notunSonu(const EslemeKaydi::Not& k) const
    {
        int en = -1;
        for (const QString& id : k.bloklar + k.surum.keys())
            if (const int i = agac().bul(id); i >= 0) en = std::max(en, ustAtasi(i));
        return en < 0 ? QString() : agac().b[en].id;
    }
    QString notunBasi(const EslemeKaydi::Not& k) const
    {
        const QList<int> l = yerler(k.bloklar);
        return l.isEmpty() ? QString() : agac().b[ustAtasi(l.first())].id;
    }
    void altlari(int i, QList<int>* l) const
    {
        for (const int c : agac().cocuklar[i]) {
            *l << c;
            altlari(c, l);
        }
    }

    // Yarıda kalmış eklemeler: kimliği bilinen ya da çapanın hemen yanında imzası tutan bloklar notundur. Not yankı kuralıyla
    // (ya da çakışma olarak) yeniden karara girer; ikilenmez.
    void niyetleriSahiplen()
    {
        const QSet<QString> sahip = sahipli();
        for (auto it = niyet_.begin(); it != niyet_.end(); ++it) {
            const QString n = it.key();
            const QJsonObject y = it.value().toObject();
            if (!yerler(kayit_.notlar.value(n).bloklar).isEmpty()) continue;
            QStringList ids;
            if (y.contains(u"b"_s)) {
                for (const QJsonValue& v : y.value(u"b"_s).toArray())
                    if (agac().bul(v.toString()) >= 0 && !sahip.contains(v.toString())) ids << v.toString();
            } else {
                const QJsonArray imzalar = y.value(u"i"_s).toArray();
                const QJsonArray duzler = y.value(u"d"_s).toArray();   // satırların düz özeti (M3); eski niyette yok
                const QList<int> aday = niyetAdaylari(y.value(u"c"_s).toObject(), agac(), int(imzalar.size()));
                bool tutar = !imzalar.isEmpty() && aday.size() == imzalar.size();
                for (int j = 0; tutar && j < aday.size(); ++j) {
                    const SayfaBlogu& sb = agac().b[aday[j]];
                    tutar = !sahip.contains(sb.id) && imza(sb.tur, sb.metin) == imzalar[j].toString()
                        && (duzler.isEmpty()
                            || NotBloklari::duzOzet(NotBloklari::duzMetin(QJsonArray{ham_[aday[j]]})) == duzler[j].toString());
                }
                if (tutar) ids = kimlikleri(aday);
            }
            if (ids.isEmpty()) continue;
            EslemeKaydi::Not k = kayit_.notlar.value(n);
            k.bloklar = ids;
            k.kendi = ids;
            k.ozet.clear();
            k.duzOzet.clear();
            k.hlc.clear();
            kayit_.notlar.insert(n, k);
        }
    }

    // Kaydı geri okunan hâlle tamamlar: özet, blok özetleri, sürüm bloklarının özetleri.
    void kaydet(const QString& n, EslemeKaydi::Not k, const QString& hlc, const QString& duz)
    {
        for (const QString& id : kayit_.notlar.value(n).bloklar) kayit_.metinOzet.remove(id);
        const QList<int> l = yerler(k.bloklar);
        k.bloklar = kimlikleri(l);
        QStringList kendi;
        for (const QString& id : std::as_const(k.kendi))
            if (k.bloklar.contains(id)) kendi << id;
        k.kendi = kendi;
        k.ozet = NotBloklari::ozet(icerik(l));
        k.duzOzet = NotBloklari::duzOzet(duz);
        k.hlc = hlc;
        k.zaman = std::max(Hlc::ms(hlc), ilkDegisme_);
        for (const int i : l) kayit_.metinOzet.insert(agac().b[i].id, EslemeKaydi::metinOzeti(agac().b[i].metin));
        QMap<QString, QString> surum;
        for (auto it = k.surum.cbegin(); it != k.surum.cend(); ++it)
            if (const int i = agac().bul(it.key()); i >= 0)
                surum.insert(it.key(), *it == SURUM_BILINMIYOR ? EslemeKaydi::metinOzeti(agac().b[i].metin) : *it);
        k.surum = surum;
        kayit_.notlar.insert(n, k);
    }

    void notuBirak(const QString& n)
    {
        for (const QString& id : kayit_.notlar.value(n).bloklar) kayit_.metinOzet.remove(id);
        kayit_.notlar.remove(n);
        saltOkunurYaz(n, false);
    }

    // Bütün blokları yok görülen notun gözlemi: SILME_GOZLEMI_MS önce de yok görülmüşse true; değilse bu gözlem yazılır.
    bool ikinciGozlem(const QString& n, const QString& hlc)
    {
        const QJsonObject g = eskiGozlem_.value(n).toObject();
        const qint64 ilk = g.value(u"h"_s).toString() == hlc ? std::min(g.value(u"z"_s).toInteger(simdi_), simdi_) : simdi_;
        if (simdi_ - ilk >= NotEsitleyici::SILME_GOZLEMI_MS) return true;
        yeniGozlem_[n] = QJsonObject{{u"h"_s, hlc}, {u"z"_s, ilk}};
        return false;
    }

    // A2-53: kapı, tek gözlemle verilen silme kararından sonra kapandı; silmeyi koruyacak If-Match'li kayıt yazımı yok. Karar
    // gözleme döner: not (notuBirak'tan önceki hâliyle) kayda geri konur, iş sürer.
    void silmeleriGozlemeCevir()
    {
        silinecekler_.removeIf([&](const Silinecek& s) {
            if (!s.tekGozlem || ikinciGozlem(s.n, s.hlc)) return false;
            kayit_.notlar.insert(s.n, s.kayit);
            for (auto it = s.ozetler.cbegin(); it != s.ozetler.cend(); ++it) kayit_.metinOzet.insert(it.key(), it.value());
            saltOkunurYaz(s.n, s.saltOkunur);
            return true;
        });
    }

    bool saltOkunur(const QString& n) const
    {
        return b_.durumOku && b_.durumOku(KelimeYazici::saltOkunurAnahtari(n)).value_or(QString()) == u"1"_s;
    }
    void saltOkunurYaz(const QString& n, bool salt)
    {
        const QString a = KelimeYazici::saltOkunurAnahtari(n);
        if (saltOkunur(n) == salt || !b_.durumYaz) return;
        b_.durumYaz(a, salt ? u"1"_s : QString());
        sonuc_->saltOkunurDegisti = true;
    }

    // Aynı sürüm grubu (başlık ve satırları) notun altında duruyor mu: notun son bloğundan sonra, başka bir notun ya da Okur
    // bloğunun başladığı yere dek. Duruyorsa kimlikleri.
    std::optional<QStringList> surumDuruyor(const QString& n, const QJsonArray& yuk) const
    {
        const EslemeKaydi::Not k = kayit_.notlar.value(n);
        const QList<int> l = yerler(k.bloklar);
        if (l.isEmpty() || yuk.isEmpty()) return std::nullopt;
        QSet<QString> baskasi = sahipli();
        for (const QString& id : k.bloklar + k.surum.keys()) baskasi.remove(id);
        const QString baslik = NotBloklari::duzMetin(QJsonArray{yuk[0]}).trimmed();
        QStringList satirlar;
        for (int j = 1; j < yuk.size(); ++j) satirlar << NotBloklari::duzMetin(QJsonArray{yuk[j]}).trimmed();
        const QList<int>& ust = agac().ustler;
        for (int p = int(agac().ustSira.value(ustAtasi(l.last()))) + 1; p < ust.size(); ++p) {
            const int i = ust[p];
            if (baskasi.contains(agac().b[i].id)) break;
            if (NotBloklari::duzMetin(QJsonArray{ham_[i]}).trimmed() != baslik) continue;
            QList<int> alt;
            altlari(i, &alt);
            QStringList s;
            for (const int c : std::as_const(alt)) s << NotBloklari::duzMetin(QJsonArray{ham_[c]}).trimmed();
            if (s == satirlar) return kimlikleri(QList<int>{i} + alt);
        }
        return std::nullopt;
    }

    // Sürüm grubunun eklemesi (notun sonuna): işlem ve sonucunun kayda katılması. Aynısı duruyorsa işlem yok, kimlikleri kayda.
    std::optional<QJsonObject> surumIslemi(const QString& n, const QString& baslik, const QString& ad, qint64 zaman,
        const QJsonArray& eski)
    {
        const QJsonArray yuk = NotEsitleyici::surumBloklari(baslik, ad, zaman, eski);
        if (const auto var = surumDuruyor(n, yuk)) {
            EslemeKaydi::Not& k = kayit_.notlar[n];
            for (const QString& id : *var)
                if (!k.surum.contains(id)) k.surum.insert(id, SURUM_BILINMIYOR);
            return std::nullopt;
        }
        return QJsonObject{{OP, EKLE}, {u"after"_s, notunSonu(kayit_.notlar.value(n))}, {u"blocks"_s, yuk}};
    }
    void olusanSurum(const QString& n, const QJsonObject& olusan, int islem, qsizetype boy)
    {
        for (qsizetype j = 0; j < boy; ++j)
            if (const QString id = olusan.value(u"ops[%1].blocks[%2]"_s.arg(islem).arg(j)).toString(); !id.isEmpty())
                kayit_.notlar[n].surum.insert(id, SURUM_BILINMIYOR);
    }

    // Kaydı olmayan (ya da blokları silinmiş, P34) notu notların sırasındaki yerine yazar.
    bool yeniYaz(const QString& n, const KelimeNotuHali& o)
    {
        const qsizetype sira = sira_.indexOf(n);
        QJsonObject capa;
        for (qsizetype j = sira - 1; j >= 0 && capa.isEmpty(); --j)
            if (const QString id = notunSonu(kayit_.notlar.value(sira_[j])); !id.isEmpty()) capa = {{u"after"_s, id}};
        for (qsizetype j = sira + 1; sira >= 0 && j < sira_.size() && capa.isEmpty(); ++j)
            if (const QString id = notunBasi(kayit_.notlar.value(sira_[j])); !id.isEmpty()) capa = {{u"before"_s, id}};
        if (capa.isEmpty()) {
            const QString baslik = kayit_.bloklar.value(u"bas:notlar"_s);
            if (agac().bul(baslik) < 0) {
                sonuc_->sayfaYaz = true;   // "Notlarım" başlığını kelime_sayfasi yazar, not onunla gelir
                return true;
            }
            capa = {{u"after"_s, baslik}};
        }
        const QJsonArray bloklar = NotBloklari::duzMetinden(o.metin);
        QJsonArray imzalar, duzler;
        for (const QJsonValue& v : bloklar) {
            imzalar << imza(v.toObject().value(u"type"_s).toString(), v.toObject().value(u"text"_s).toString());
            duzler << NotBloklari::duzOzet(NotBloklari::duzMetin(QJsonArray{v}));
        }
        const QJsonValue onceki = niyet_.value(n);
        niyet_.insert(n, QJsonObject{{u"c"_s, capa}, {u"i"_s, imzalar}, {u"d"_s, duzler}});
        niyetleriYaz();
        QJsonObject islem = capa;
        islem.insert(OP, EKLE);
        islem.insert(u"blocks"_s, bloklar);
        QJsonObject olusan;
        bool belirsiz = false;
        if (!yamala(QJsonArray{islem}, &olusan, &belirsiz)) {
            if (!belirsiz) {
                if (onceki.isUndefined())
                    niyet_.remove(n);
                else
                    niyet_.insert(n, onceki);
                niyetleriYaz();
            }
            return false;
        }
        QStringList ids;
        for (qsizetype j = 0; j < bloklar.size(); ++j) ids << olusan.value(u"ops[0].blocks[%1]"_s.arg(j)).toString();
        if (ids.contains(QString())) return hataVer(u"kelime notu: yanıtta eklenen bloğun kimliği yok"_s);
        niyet_.insert(n, QJsonObject{{u"b"_s, QJsonArray::fromStringList(ids)}});
        niyetleriYaz();
        EslemeKaydi::Not k = kayit_.notlar.value(n);   // varsa sürüm grupları kalır
        k.bloklar = ids;
        k.kendi = ids;
        kaydet(n, k, o.hlc, o.metin);
        return true;
    }

    // K26: Okur'da silinen not. Değişmemiş Okur blokları ve değişmemiş sürüm blokları silinir; kullanıcının değiştirdiği kalır.
    bool okurdaSilindi(const QString& n)
    {
        const EslemeKaydi::Not k = kayit_.notlar.value(n);
        const QList<int> l = yerler(k.bloklar);
        const bool hicDegismedi = NotBloklari::ozet(icerik(l)) == k.ozet;
        QSet<int> silinir;
        for (const int i : l) {
            const QString& id = agac().b[i].id;
            const QString kayitli = kayit_.metinOzet.value(id);
            const bool ayni = kayitli.isEmpty() ? hicDegismedi : kayitli == EslemeKaydi::metinOzeti(agac().b[i].metin);
            if (k.kendi.contains(id) && ayni) silinir.insert(i);
        }
        for (auto it = k.surum.cbegin(); it != k.surum.cend(); ++it)
            if (const int i = agac().bul(it.key()); i >= 0 && *it != SURUM_BILINMIYOR && *it == EslemeKaydi::metinOzeti(agac().b[i].metin))
                silinir.insert(i);
        // Silinmeyecek bir çocuğu olan blok kalır (recursive yok).
        std::function<bool(int)> silinebilir = [&](int i) {
            bool s = silinir.contains(i);
            for (const int c : agac().cocuklar[i]) s = silinebilir(c) && s;
            return s;
        };
        QList<int> sil;
        for (const int i : std::as_const(silinir))
            if (silinebilir(i)) sil << i;
        std::sort(sil.begin(), sil.end(), std::greater<int>());   // çocuklar önce
        QJsonArray islemler;
        for (const int i : std::as_const(sil)) islemler << QJsonObject{{OP, u"delete_block"_s}, {ID, agac().b[i].id}};
        if (!islemler.isEmpty() && !yamala(islemler, nullptr)) return false;
        notuBirak(n);
        return true;
    }

    // Notun bloklarını Okur'un düz metnine döndürür (satır satır; değişmeyen satıra dokunmaz). `ek`: önce eklenecek sürüm.
    bool okuraDondur(const QString& n, const KelimeNotuHali& o, const std::optional<QJsonObject>& ek)
    {
        const EslemeKaydi::Not k = kayit_.notlar.value(n);
        const QList<int> l = yerler(k.bloklar);
        const QJsonArray hedef = NotBloklari::duzMetinden(o.metin);
        QJsonArray islemler;
        if (ek) islemler << *ek;
        const qsizetype ortak = std::min<qsizetype>(l.size(), hedef.size());
        for (qsizetype j = 0; j < ortak; ++j) {
            const SayfaBlogu& sb = agac().b[l[j]];
            const QJsonObject h = hedef[j].toObject();
            if (sb.tur == u"paragraph"_s
                && NotBloklari::duzMetin(QJsonArray{ham_[l[j]]}) == NotBloklari::duzMetin(QJsonArray{h}))
                continue;
            islemler << guncellemeIslemi(sb.id, h, sb.tur);
        }
        int ekleme = -1;
        if (hedef.size() > l.size()) {
            QJsonArray fazla;
            for (qsizetype j = l.size(); j < hedef.size(); ++j) fazla << hedef[j];
            ekleme = int(islemler.size());
            islemler << QJsonObject{{OP, EKLE}, {u"after"_s, agac().b[l.last()].id}, {u"blocks"_s, fazla}};
        }
        QStringList kalan = kimlikleri(l.mid(0, ortak));
        for (qsizetype j = l.size() - 1; j >= ortak; --j) {
            const int i = l[j];
            if (agac().cocuklar[i].isEmpty())
                islemler << QJsonObject{{OP, u"delete_block"_s}, {ID, agac().b[i].id}};   // çocuklu satır kullanıcıya kalır
        }
        QJsonObject olusan;
        if (!islemler.isEmpty() && !yamala(islemler, &olusan)) return false;
        if (ek) olusanSurum(n, olusan, 0, ek->value(u"blocks"_s).toArray().size());
        if (ekleme >= 0)
            for (qsizetype j = 0; j < hedef.size() - l.size(); ++j)
                if (const QString id = olusan.value(u"ops[%1].blocks[%2]"_s.arg(ekleme).arg(j)).toString(); !id.isEmpty()) kalan << id;
        EslemeKaydi::Not y = kayit_.notlar.value(n);
        y.bloklar = kalan;
        y.kendi = kalan;
        kaydet(n, y, o.hlc, o.metin);
        return true;
    }

    bool notuEsitle(const QString& n)
    {
        const std::optional<KelimeNotuHali> okur = b_.oku ? b_.oku(n) : std::nullopt;
        const bool kayitli = kayit_.notlar.contains(n);
        if (!kayitli) {
            if (!okur || okur->silindi || okur->metin.trimmed().isEmpty() || !sira_.contains(n)) return true;
            return yeniYaz(n, *okur);
        }
        if (!okur) return true;   // kayıt Okur'da hiç yok (hesap değişti): dokunulmaz
        const EslemeKaydi::Not k = kayit_.notlar.value(n);
        const QString okurMetni = okur->silindi ? QString() : okur->metin;
        const bool okurBos = okurMetni.trimmed().isEmpty();
        const bool okurDegisti = okur->hlc > k.hlc && NotBloklari::duzOzet(okurMetni) != k.duzOzet;
        const QList<int> l = yerler(k.bloklar);
        const QJsonArray bloklar = icerik(l);
        const QString duz = NotBloklari::duzMetin(bloklar);

        // Notun bütün blokları Anytype'ta silinmiş ya da yazısı boşaltılmış (C6, P34).
        if (l.isEmpty() || (duz.trimmed().isEmpty() && NotBloklari::ozet(bloklar) != k.ozet)) {
            if (okurBos) {
                notuBirak(n);   // iki tarafta da gitmiş
                return true;
            }
            if (okurDegisti) {
                if (l.isEmpty()) return yeniYaz(n, *okur);   // gönderilmemiş yerel düzeltme kazanır: not geri yazılır
                return okuraDondur(n, *okur, std::nullopt);
            }
            if (!b_.sil) return true;
            Silinecek y{n, okur->hlc};
            if (kapiBekletir()) {
                // R3-m3: kapı kapalı; çöpe atılan sayfayı motorun reddeden If-Match'li kayıt yazımı yok, "is_archived" ise
                // okunuşta gecikebilir. Not ancak SILME_GOZLEMI_MS sonraki bir okumada (sayfa çöpte değilken) hâlâ yoksa silinir.
                if (!ikinciGozlem(n, okur->hlc)) return true;   // kayıt olduğu gibi: not sonraki okumada yeniden görülür
            } else {
                y.tekGozlem = true;
            }
            // R3-m3: Okur'da silme ancak kayıt yazımı kabul edilince (kaydiYaz; çöpteki sayfaya motor If-Match'li yazımı reddeder).
            y.kayit = k;
            for (const QString& id : k.bloklar)
                if (kayit_.metinOzet.contains(id)) y.ozetler.insert(id, kayit_.metinOzet.value(id));
            y.saltOkunur = saltOkunur(n);
            silinecekler_ << y;
            notuBirak(n);
            return true;
        }
        const bool yazilabilir = NotBloklari::duzYazilabilir(bloklar);
        saltOkunurYaz(n, !yazilabilir);

        if (okurBos) {
            if (okurDegisti) return okurdaSilindi(n);
            return true;
        }
        // Yankı: iki tarafın metni aynı (yazılan geri döndü, kesilen işin yarısı): yalnız kayıt.
        if (NotBloklari::ayniMetin(duz, okurMetni)) {
            if (k.hlc != okur->hlc || k.ozet != NotBloklari::ozet(bloklar) || k.duzOzet != NotBloklari::duzOzet(okurMetni)
                || k.bloklar != kimlikleri(l))
                kaydet(n, k, std::max(k.hlc, okur->hlc), okurMetni);
            return true;
        }
        const NotEsitleyici::Karar karar = NotEsitleyici::karar(okur->hlc, okurMetni, k, bloklar, ilkDegisme_);
        using K = NotEsitleyici::Karar;
        switch (karar) {
        case K::Degismedi:
            return true;
        case K::YalnizAnytype:
        case K::Ikisi_AnytypeYeni: {
            if (karar == K::Ikisi_AnytypeYeni) {
                const auto ek = surumIslemi(n, ONCEKI_SURUM, cihazAdi(okur->hlc), Hlc::ms(okur->hlc), NotBloklari::duzMetinden(okurMetni));
                QJsonObject olusan;
                if (ek && !yamala(QJsonArray{*ek}, &olusan)) return false;
                if (ek) olusanSurum(n, olusan, 0, ek->value(u"blocks"_s).toArray().size());
            }
            const auto hlc = b_.yaz ? b_.yaz(n, okur->hlc, duz) : std::nullopt;
            if (!hlc) {
                // Kullanıcı tam bu sırada Okur'da yazdı: kayıt (özetler, HLC) ilerlemez, sonraki çekme yeniden karar verir (eklenen
                // sürüm grubu kayıtta kalır: aynısı bir daha eklenmez).
                return true;
            }
            sonuc_->degisen << n;
            kaydet(n, kayit_.notlar.value(n), *hlc, duz);
            return true;
        }
        case K::YalnizOkur:
        case K::Ikisi_OkurYeni: {
            if (!yazilabilir) {
                // K30: salt okunur notun bloklarına yazılmaz; Okur'daki metin altına.
                const auto ek = surumIslemi(n, OKURDAKI_SURUM, cihazAdi(okur->hlc), Hlc::ms(okur->hlc), NotBloklari::duzMetinden(okurMetni));
                QJsonObject olusan;
                if (ek && !yamala(QJsonArray{*ek}, &olusan)) return false;
                if (ek) olusanSurum(n, olusan, 0, ek->value(u"blocks"_s).toArray().size());
                EslemeKaydi::Not y = kayit_.notlar.value(n);
                kaydet(n, y, okur->hlc, okurMetni);
                return true;
            }
            std::optional<QJsonObject> ek;
            if (karar == K::Ikisi_OkurYeni) ek = surumIslemi(n, ONCEKI_SURUM, ANYTYPE_ADI, ilkDegisme_, bloklar);
            return okuraDondur(n, *okur, ek);
        }
        }
        return true;
    }

    bool kaydiYaz()
    {
        // Kapıya bir kez bakılır: silmenin yolu (kayıt yazımı ya da gözlem) ile kaydın yolu ayrılmasın.
        const bool acik = !b_.yazimIzni || b_.yazimIzni();
        const bool kapali = !acik && yerelSurer();
        if (kapali || sonuc_->kayitBekliyor) silmeleriGozlemeCevir();   // kayıt bu işte yazılmayacak
        const QString yeni = kayit_.yaz();
        if (kapali && yeni != kayitMetni_) sonuc_->kayitBekliyor = true;   // A2-37: kayıt kapıyı bekleyen işte
        if (kapali && !yeniGozlem_.isEmpty()) sonuc_->kayitBekliyor = true;   // R3-m3: gözlenen silme de kapıyı bekler
        if (sonuc_->kayitBekliyor) {
            // Bu cihazın uyguladığı hâl yerelde bekler (sayfanın bugünkü kaydının üstüne); kayıt yazılmadı: yarım yazımların
            // niyetleri de kalır. "s": silinmesi ikinci okumayı bekleyen notlar.
            QJsonObject bekleyen;
            if (yeni != kayitMetni_) bekleyen = QJsonObject{{u"t"_s, kayitMetni_}, {u"k"_s, yeni}};
            if (!yeniGozlem_.isEmpty()) bekleyen[u"s"_s] = yeniGozlem_;
            defterYaz(KAYIT_BEKLER,
                bekleyen.isEmpty() ? QString() : QString::fromUtf8(QJsonDocument(bekleyen).toJson(QJsonDocument::Compact)));
            notlariSil();   // gözlem süresi dolmuş silmeler (kapı kapalıyken kayıt yazımı yok)
            return true;
        }
        // Tek gözlemli silmede kayıt değişmemiş olsa da yazılır (not yalnız yerel tabandaydı): silmeyi motor onaylasın.
        if (yeni != kayitMetni_ || std::any_of(silinecekler_.cbegin(), silinecekler_.cend(), [](const Silinecek& s) { return s.tekGozlem; })) {
            if (!acik) return hataVer(IZIN_YOK);
            // Okunan hâlin üzerine (If-Match). Okur'da silme de ancak bu yazım kabul edilirse (R3-m3).
            if (!silinecekler_.isEmpty() && etag_.isEmpty())
                return hataVer(u"sayfanın sürümü (etag) bilinmiyor, not silinmedi"_s);
            QString h;
            if (!hedef_.yamalaKosullu(
                    QJsonArray{QJsonObject{{OP, u"set_properties"_s}, {u"set"_s, QJsonObject{{KelimeEslemesi::OZELLIK, yeni}}}}},
                    etag_, &h))
                return hataVer(h);
        }
        if (!defterOku(KAYIT_BEKLER).isEmpty()) defterYaz(KAYIT_BEKLER, QString());   // kayıt yazıldı: bekleyen hâl biter
        notlariSil();
        bool degisti = false;
        // Biten notun niyeti silinir; yarıda kalanınki (sonucu belirsiz ekleme) sonraki işe kalır. Ne sırada ne kayıtta olan
        // notun niyeti artık kullanılmaz.
        for (const QString& n : niyet_.keys())
            if (islenen_.contains(n) || (!kayit_.notlar.contains(n) && !sira_.contains(n))) {
                niyet_.remove(n);
                degisti = true;
            }
        if (degisti) niyetleriYaz();
        return true;
    }

    // Kayıttan çıkmış, Anytype'ta silinmiş notlar Okur'da silinir; silinemediyse kullanıcı tam şimdi Okur'da yazdı: not
    // kayıtta yok, sonraki iş onu sayfaya yeniden yazar (kaybolmaz).
    void notlariSil()
    {
        for (const Silinecek& s : std::as_const(silinecekler_))
            if (b_.sil(s.n, s.hlc)) sonuc_->degisen << s.n;
        silinecekler_.clear();
    }

    SayfaHedefi& hedef_;
    const QStringList& sira_;
    const KelimeNotBaglami& b_;
    KelimeNotSonucu* sonuc_;
    QString* hata_;
    QString etag_, kayitMetni_;
    QJsonArray ham_;
    std::optional<Agac> agac_;
    QJsonObject ozellikler_, niyet_;
    qint64 degisme_ = 0, ilkDegisme_ = 0, simdi_ = 0;
    // R3-m3: Anytype'ta silinmiş not: kayıttan çıkarıldı, Okur'da kayıt yazılınca silinir (kaydiYaz).
    struct Silinecek {
        QString n, hlc;   // beklenen Okur HLC'si
        bool tekGozlem = false;   // kapı açıkken karar verildi: kayıt yazılmadan silinmez (A2-53)
        EslemeKaydi::Not kayit = {};   // geri konacak hâl: kaydı, bloklarının özetleri, salt okunurluğu
        QMap<QString, QString> ozetler = {};
        bool saltOkunur = false;
    };
    QList<Silinecek> silinecekler_;
    QJsonObject eskiGozlem_, yeniGozlem_;   // R3-m3: silinmesi ikinci okumayı bekleyen notlar (önceki / bu okuma)
    bool arsiv_ = false;
    bool bekletildi_ = false;   // A2-37: son notun Anytype'a yazımı kapıyı bekliyor
    KelimeEslemesi kayit_;
    QSet<QString> islenen_;
};

}  // namespace

bool KelimeYazici::notlariEsitle(SayfaHedefi& hedef, const QStringList& notSirasi, const KelimeNotBaglami& baglam,
    KelimeNotSonucu* sonuc, QString* hata)
{
    KelimeNotSonucu yerel;
    if (!sonuc) sonuc = &yerel;
    *sonuc = {};
    return NotEsitlemesi(hedef, notSirasi, baglam, sonuc, hata).calis();
}

// --------------------------------------------------------------------------------------------------------------- uçtan uca

QString KelimeYazici::tekrarAnahtari(const QString& anahtar, const QString& eskiKimlik)
{
    const auto kodla = [](const QString& s) { return QString::fromLatin1(QUrl::toPercentEncoding(s)); };
    const auto hex = [](const QString& s) {
        return QString::fromLatin1(QCryptographicHash::hash(s.toUtf8(), QCryptographicHash::Sha256).toHex());
    };
    const QString taban = kodla(anahtar);
    QString a = TEKRAR_ONEKI + (TEKRAR_ONEKI.size() + taban.size() > TEKRAR_SINIRI ? u"h:"_s + hex(anahtar) : taban);
    if (eskiKimlik.isEmpty()) return a;
    a += u':' + kodla(eskiKimlik);
    if (a.size() > TEKRAR_SINIRI) a = TEKRAR_ONEKI + u"h:"_s + hex(anahtar + u':' + eskiKimlik);
    return a;
}

QString KelimeYazici::suzgec(const QString& anahtar)
{
    QString d = anahtar;
    d.replace(u'\\', u"\\\\"_s).replace(u'"', u"\\\""_s);
    return u"%1 = \"%2\""_s.arg(OZELLIK_ANAHTAR, d);
}

SayfaYazici::YerelDefter KelimeYazici::yerelDefter(const QString& anahtar) const
{
    SayfaYazici::YerelDefter defter;
    defter.oku = [this, anahtar](const QString& ad) {
        return baglam_.durumOku ? baglam_.durumOku(durumAnahtari(anahtar) + u'.' + ad).value_or(QString()) : QString();
    };
    defter.yaz = [this, anahtar](const QString& ad, const QString& deger) {
        // Boşaltma null QString ile gelebilir; durum.deger NOT NULL.
        if (baglam_.durumYaz) baglam_.durumYaz(durumAnahtari(anahtar) + u'.' + ad, deger.isNull() ? u""_s : deger);
    };
    return defter;
}

bool KelimeYazici::yaz(AnytypeIstemcisi& istemci, const QString& alan, const KelimeGirdisi& girdi, const KelimeSayfasiPlani& plan,
    Sonuc* sonuc, QString* hata)
{
    Sonuc yerel;
    if (!sonuc) sonuc = &yerel;
    *sonuc = {};
    const auto hataVer = [&](const QString& h) {
        if (hata) *hata = h;
        return false;
    };
    const auto izinVar = [&] { return !baglam_.yazimIzni || baglam_.yazimIzni(); };
    const auto oku = [&](const QString& a) { return baglam_.durumOku ? baglam_.durumOku(a).value_or(QString()) : QString(); };
    const auto yazDurum = [&](const QString& a, const QString& d) {
        if (baglam_.durumYaz && oku(a) != d) baglam_.durumYaz(a, d);
    };
    const QString anahtar = girdi.anahtar;
    if (anahtar.isEmpty()) return hataVer(u"kelime sayfası: anahtar boş"_s);
    const QString durum = durumAnahtari(anahtar);
    const QString arsivAnahtari = durum + u".arsiv"_s;

    QString h;
    const QJsonArray bulunan = istemci.ara(alan, baglam_.kelimeTuru, suzgec(anahtar), &h);
    if (!h.isEmpty()) return hataVer(h);
    const auto secim = CiftBirlestirici::secOkuyarak(istemci, alan, bulunan, &h);
    if (!secim) return hataVer(h);
    // Çift sayfa: birleştirmeyi servis (ciftleriTara → cift_birlestir:kelime:<anahtar>) yapar; tek sayfada dolu anahtar boşalır.
    if (!secim->fazlalar.isEmpty())
        yazDurum(ciftAnahtari(anahtar),
            QString::fromUtf8(QJsonDocument(QJsonArray::fromStringList(secim->fazlalar)).toJson(QJsonDocument::Compact)));
    else if (!secim->kalan.isEmpty())
        yazDurum(ciftAnahtari(anahtar), QString());

    QString nesne = secim->kalan;
    const QString onceki = oku(durum);
    QString eski;   // kullanıcının arşivlediği sayfa (yeniden oluşturmada Idempotency-Key'e)
    if (nesne.isEmpty() && !onceki.isEmpty()) {
        // C11, A2-3: arama dizini yeni sayfayı henüz görmüyor olabilir; arşiv sayılmadan önce doğrudan okunur.
        QString h2;
        const auto o = istemci.nesneOku(alan, onceki, &h2);
        const bool yok = !o && nesneYok(h2);
        if (o && !arsivde(nesneGovdesi(*o))) {
            nesne = onceki;
        } else if (o || yok) {
            // Kullanıcı arşivlemiş (ya da silinmiş): yalnız sonraki yeni bakışta yeniden oluşur (tasarım Açık soru 7).
            const QString arsiv = oku(arsivAnahtari);
            if (arsiv.isEmpty() || girdi.sonBakis <= arsiv.toLongLong()) {
                if (arsiv.isEmpty()) {
                    yazDurum(arsivAnahtari, QString::number(girdi.sonBakis));
                    sonuc->arsivYeni = true;
                }
                sonuc->arsivde = true;
                return true;
            }
            eski = onceki;
        } else {
            return hataVer(h2.isEmpty() ? u"kelime sayfası okunamadı"_s : h2);
        }
    }
    if (nesne.isEmpty()) {
        if (!izinVar()) return hataVer(IZIN_YOK);
        const QJsonObject belge{{u"type"_s, baglam_.kelimeTuru},
            {u"properties"_s, QJsonObject{{u"name"_s, plan.ad.isEmpty() ? anahtar : plan.ad}, {OZELLIK_ANAHTAR, anahtar}}}};
        nesne = istemci.nesneOlustur(alan, belge, tekrarAnahtari(anahtar, eski), hata);
        if (nesne.isEmpty()) return false;
    }
    yazDurum(durum, nesne);
    yazDurum(arsivAnahtari, QString());   // I3: elde canlı sayfa var; bayat arşiv işareti sonraki arşivi yanlış yorumlatmasın
    sonuc->nesne = nesne;
    const bool yeniKimlik = nesne != onceki;

    SayfaGirdisi g;
    g.yazilislar = girdi.yazilislar;
    g.yazilislar.insert(anahtar);
    if (!baglam_.lugat.isEmpty())
        g.lugataEkle = [&] {
            // A2-16: Lügat yazımından önce de yazım kapısı.
            if (!izinVar()) return false;
            QString h2;   // eklenemezse yazım sürer, kayıtta "lugat" yok: sonraki yazım yeniden dener
            return LugatKoleksiyonu::ekle(istemci, alan, baglam_.lugat, {nesne}, &h2);
        };
    if (secim->fazlalar.isEmpty() && !secim->kalan.isEmpty())
        g.fazlaYasiyor = [&istemci, &alan](const QString& fazla) {
            QString h2;
            const auto o = istemci.nesneOku(alan, fazla, &h2);
            if (o) return !arsivde(nesneGovdesi(*o));
            return !nesneYok(h2);   // emin değilse kalır
        };
    const SayfaYazici::YerelDefter defter = yerelDefter(anahtar);
    g.defter = &defter;
    if (baglam_.notlar.gecerli()) g.notlar = &baglam_.notlar;
    const auto hedef = SayfaYazici::hedefYap(istemci, alan, nesne);
    const bool tamam = sayfayiYaz(*hedef, plan, g, baglam_.yazimIzni, sonuc, hata);
    sonuc->nesne = nesne;
    sonuc->yeniKimlik = yeniKimlik;
    sonuc->baglantiDegisti = sonuc->baglantiDegisti || yeniKimlik;
    return tamam;
}

QSet<QString> KelimeYazici::yayilimYazilislari(const Sonuc& sonuc, const QSet<QString>& yazilislar, bool zorla)
{
    if (sonuc.yeniKimlik || sonuc.arsivYeni || zorla) return yazilislar + sonuc.degisenYazilislar;
    return sonuc.degisenYazilislar;
}

}  // namespace kelam::anytype

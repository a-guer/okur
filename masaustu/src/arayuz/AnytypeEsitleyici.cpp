#include "arayuz/AnytypeEsitleyici.h"

#include "arayuz/AnytypeServisi.h"
#include "cekirdek/anytype/EslemeKaydi.h"
#include "cekirdek/anytype/KelimeDizini.h"
#include "cekirdek/anytype/KelimeDurumlari.h"
#include "cekirdek/anytype/KitapSayfasiPlani.h"
#include "cekirdek/anytype/NotEsitleyici.h"
#include "cekirdek/anytype/OkumaGunlugu.h"
#include "cekirdek/depo/Depo.h"
#include "cekirdek/depo/Hlc.h"
#include "cekirdek/isaret/IsaretBelgeleri.h"
#include "cekirdek/konum/Konum.h"
#include "cekirdek/okuma/KitapDurumu.h"
#include "cekirdek/okuma/OkunanBolumler.h"
#include "cekirdek/sozluk/SozlukBelgeleri.h"
#include "cekirdek/sozluk/SozlukOzeti.h"

#include <QCryptographicHash>
#include <QDateTime>
#include <QJsonArray>
#include <QJsonDocument>
#include <QLoggingCategory>

#include <algorithm>
#include <exception>

using namespace Qt::StringLiterals;

namespace kelam {

namespace {
Q_LOGGING_CATEGORY(lcEsitleyici, "kelam.anytype.esitleyici")

const QString BITTI = u"bitti"_s;
const QString SURUYOR = u"suruyor"_s;
const QString KITAP_KIMLIGI = u"bookId"_s;
// Bu kadar denemede yazılamayan kitap aktarımı tutmaz: işi kuyrukta kalır, sıradaki kitaba geçilir.
constexpr int AKTARIM_DENEMESI = 3;
constexpr qint64 CEKME_PAYI_MS = 1000;   // bekleme süresinin dolduğu andan sonraki pay

namespace kd = anytype::kelime_durum;
const QString KUBBEALTI_ONEKI = u"anytype.kubbealti."_s;
const QString SAYFA_ONEKI = u"anytype.sayfa."_s;

anytype::KelimeDizini dizinKur(const Depo& depo)
{
    const SozlukOzeti ozet = SozlukOzeti::kur(depo);
    QHash<QString, QString> hlc;   // not → HLC (kelime_sayfasi işleyicisi de kayıttan okur)
    for (const Kayit& k : depo.kayitlar(sozluk_ns::NOT)) hlc.insert(k.key, k.hlc);
    return anytype::KelimeDizini::kur(ozet, [&hlc](const QString& n) { return hlc.value(n); });
}

// Kelime görüntüsü: girdinin özeti (KelimeDizini::ozet; Kubbealtı önbelleği özete girmez, A2-11: doluysa onunla yeniden
// özetlenir) ve bakışlarının kitapları (M1 a). Yazımı: özet, sonra her kitap bir satırda.
struct KelimeGoruntusu {
    QString ozet;
    QStringList kitaplar;   // sıralı, tekil

    static KelimeGoruntusu kur(const anytype::KelimeGirdisi& g, const QByteArray& iz, const QHash<QString, QString>& kubbealti)
    {
        KelimeGoruntusu k;
        k.ozet = anytype::KelimeDizini::girdiOzeti(g, iz);
        QStringList ek;
        for (const Sozcuk& s : g.sozcukler)
            if (const auto it = kubbealti.constFind(s.kubbealtiId); !s.kubbealtiId.isEmpty() && it != kubbealti.cend())
                ek << s.kubbealtiId + QChar(0x1f) + *it;
        if (!ek.isEmpty()) {
            ek.sort();
            ek.removeDuplicates();
            const QByteArray metin = (k.ozet + u'\n' + ek.join(u'\n')).toUtf8();
            k.ozet = QString::fromLatin1(QCryptographicHash::hash(metin, QCryptographicHash::Sha256).toHex().left(16));
        }
        for (const Bakis& b : g.bakislar)
            if (!b.kitapId.isEmpty()) k.kitaplar << b.kitapId;
        k.kitaplar.sort();
        k.kitaplar.removeDuplicates();
        return k;
    }
    QString yaz() const
    {
        QStringList l{ozet};
        l += kitaplar;
        return l.join(u'\n');
    }
    static KelimeGoruntusu coz(const QString& s)
    {
        QStringList l = s.split(u'\n');
        KelimeGoruntusu k;
        k.ozet = l.takeFirst();
        k.kitaplar = l;
        return k;
    }
};

QHash<QString, QString> kubbealtiOnbellegi(const Depo& depo)
{
    QHash<QString, QString> h;
    for (const auto& [a, d] : depo.durumlar(KUBBEALTI_ONEKI)) h.insert(a.mid(KUBBEALTI_ONEKI.size()), d);
    return h;
}

bool gunlugeGirer(const QMap<QString, anytype::GunKatkisi>& gun)
{
    qint64 sure = 0;
    for (const anytype::GunKatkisi& c : gun) sure += c.sure;
    return sure >= anytype::GUN_ESIGI_MS;   // gunlukAylari'nın eşiği
}

// Kitabın okuma özeti (görüntünün `o`su). Bitirme, Durum ve kelime sayısı girmez: işin içinde hesaplanır. `durum`: canlı `kitap`
// kaydı; o da günlüğe girecek gün de yoksa boş.
QString okumaOzeti(const anytype::GunlukKatkilari& katkilar, const std::optional<KitapDurumu>& durum)
{
    QJsonObject gunler;
    for (auto g = katkilar.cbegin(); g != katkilar.cend(); ++g) {
        if (!gunlugeGirer(g.value())) continue;
        QJsonObject cihazlar;
        for (auto c = g.value().cbegin(); c != g.value().cend(); ++c)
            cihazlar[c.key()] = QJsonArray{qRound64(double(c->sure) / 60'000), c->basBolum, c->sonBolum};
        gunler[g.key()] = cihazlar;
    }
    if (gunler.isEmpty() && !durum) return {};
    const KitapDurumu d = durum.value_or(KitapDurumu());
    const QJsonObject o{{u"g"_s, gunler}, {u"i"_s, qRound(d.ilerleme * 100)}, {u"f"_s, d.favori},
        {u"s"_s, d.sonOkuma > 0 ? QDateTime::fromMSecsSinceEpoch(d.sonOkuma).date().toString(u"yyyy-MM-dd"_s) : QString()}};
    return anytype::ozet16(QString::fromUtf8(QJsonDocument(o).toJson(QJsonDocument::Compact)));
}
}  // namespace

// ---- görüntü ----

QString AnytypeEsitleyici::Goruntu::yaz() const
{
    QJsonObject n, y;
    for (auto it = notlar.cbegin(); it != notlar.cend(); ++it)
        n[it.key()] = it->yazili ? it->hlc + u'|' : it->hlc;   // '|': notun yazısı var
    for (auto it = yerImleri.cbegin(); it != yerImleri.cend(); ++it) y[it.key()] = it.value();
    QList<int> b(bolumler.begin(), bolumler.end());
    std::sort(b.begin(), b.end());
    QJsonArray bl;
    for (const int i : b) bl << i;
    QJsonObject o{{u"n"_s, n}, {u"y"_s, y}, {u"b"_s, bl}};
    if (!okuma.isEmpty()) o[u"o"_s] = okuma;
    return QString::fromUtf8(QJsonDocument(o).toJson(QJsonDocument::Compact));
}

AnytypeEsitleyici::Goruntu AnytypeEsitleyici::Goruntu::coz(const QString& json)
{
    Goruntu g;
    const QJsonObject o = QJsonDocument::fromJson(json.toUtf8()).object();
    const QJsonObject n = o.value(u"n"_s).toObject(), y = o.value(u"y"_s).toObject();
    for (auto it = n.begin(); it != n.end(); ++it) {
        NotHali h{it.value().toString(), false};
        h.yazili = h.hlc.endsWith(u'|');
        if (h.yazili) h.hlc.chop(1);
        g.notlar.insert(it.key(), h);
    }
    for (auto it = y.begin(); it != y.end(); ++it) g.yerImleri.insert(it.key(), it.value().toString());
    for (const QJsonValue& v : o.value(u"b"_s).toArray()) g.bolumler.insert(v.toInt());
    g.okuma = o.value(u"o"_s).toString();
    return g;
}

AnytypeEsitleyici::Kayitlar AnytypeEsitleyici::oku(const Depo& depo) const
{
    Kayitlar s;
    const auto kitabi = [](const Kayit& k) { return k.silindi || !k.doc ? QString() : k.doc->value(KITAP_KIMLIGI).toString(); };
    for (const Kayit& k : depo.kayitlar(isaret_ns::NOT)) {
        if (const QString kitap = kitabi(k); !kitap.isEmpty())
            s.kitaplar[kitap].notlar.insert(k.key, {k.hlc, Isaret::belgeden(k.key, *k.doc, 0).notlu()});
        else
            s.silinenNotlar.insert(k.key);
    }
    for (const Kayit& k : depo.kayitlar(isaret_ns::YER_IMI)) {
        if (const QString kitap = kitabi(k); !kitap.isEmpty())
            s.kitaplar[kitap].yerImleri.insert(k.key, k.hlc);
        else
            s.silinenYerImleri.insert(k.key);
    }
    for (const Kayit& k : depo.kayitlar(okunan_bolum::NS))
        if (const QString kitap = kitabi(k); !kitap.isEmpty())
            if (const int b = k.doc->value(u"bolum"_s).toInt(-1); b >= 0) s.kitaplar[kitap].bolumler.insert(b);
    // Okuma: en az bir günü günlüğe girecek kitaplar da kapsanır; özet kapsanan her kitabındır.
    const QHash<QString, anytype::GunlukKatkilari> katkilar = anytype::butunYerelKatkilar(depo);
    for (auto it = katkilar.cbegin(); it != katkilar.cend(); ++it)
        if (std::any_of(it->cbegin(), it->cend(), gunlugeGirer)) s.kitaplar[it.key()];
    QHash<QString, KitapDurumu> durumlar;
    for (const Kayit& k : depo.kayitlar(u"kitap"_s))
        if (!k.silindi && k.doc) durumlar.insert(k.key, KitapDurumu::belgeden(k.key, k.doc, false));
    for (auto it = s.kitaplar.begin(); it != s.kitaplar.end(); ++it) {
        const auto d = durumlar.constFind(it.key());
        it->okuma = okumaOzeti(katkilar.value(it.key()), d != durumlar.cend() ? std::optional(*d) : std::nullopt);
    }
    return s;
}

// ---- zamanlama ----

AnytypeEsitleyici::AnytypeEsitleyici(Baglam baglam) : b_(std::move(baglam)) {}

void AnytypeEsitleyici::kayitlarDegisti()
{
    dizin_.reset();
    uzlastirMs_ = b_.saat() + b_.ertelemeMs;   // her değişiklik sessizlik süresini yeniden başlatır
}

void AnytypeEsitleyici::okumaDegisti() { enGecUzlastir(b_.saat() + b_.ertelemeMs); }

void AnytypeEsitleyici::kitapKapandi(const QString& kitap)
{
    sonOkumaIsi_.remove(kitap);
    enGecUzlastir(b_.saat() + b_.ertelemeMs);
}

// Kapı açılınca (Anytype hazır oldu, ifade onaylandı, kaydetme bu cihaza geçti) açık kapatılır ve bütün sayfalara bakılır.
bool AnytypeEsitleyici::kapiDenetle()
{
    const bool acik = b_.acik();
    if (acik != acikti_) {
        acikti_ = acik;
        if (acik) {
            uzlastirMs_ = b_.saat();
            cekmeMs_ = b_.saat();
            dizin_.reset();   // kapalıyken haber kaybolmuş olabilir
        } else {
            aktarimYay(0, 0);   // gösterge sürmeyen aktarımı sürüyor göstermesin
            kelimeAktarimYay(0, 0);
            beklemeYay(0);
            beklemeBasi_.reset();
        }
    }
    return acik;
}

std::optional<qint64> AnytypeEsitleyici::sonraki()
{
    if (!kapiDenetle()) return {};
    qint64 en = cekmeMs_;
    if (uzlastirMs_) en = std::min(en, *uzlastirMs_);
    if (kelimeMs_) en = std::min(en, *kelimeMs_);
    for (const BekleyenNot& n : std::as_const(bekleyenler_)) en = std::min(en, n.ms);
    return en;
}

bool AnytypeEsitleyici::vadesiGeldi()
{
    const auto t = sonraki();
    return t && *t <= b_.saat();
}

void AnytypeEsitleyici::calis()
{
    Depo* depo = b_.depo();
    if (!depo || !kapiDenetle()) return;
    if (uzlastirMs_ && *uzlastirMs_ <= b_.saat()) {
        uzlastirMs_.reset();
        try {
            uzlastir(*depo);
        } catch (const std::exception& e) {
            qCWarning(lcEsitleyici) << "Okur kayıtları karşılaştırılamadı (yeniden denenecek):" << e.what();
            uzlastirMs_ = b_.saat() + b_.cekmeAraligiMs;
        }
    }
    if (kelimeMs_ && *kelimeMs_ <= b_.saat()) {
        kelimeMs_.reset();
        try {
            kelimeUzlastir(*depo);
        } catch (const std::exception& e) {
            qCWarning(lcEsitleyici) << "Sözlük kayıtları karşılaştırılamadı (yeniden denenecek):" << e.what();
            kelimeMs_ = b_.saat() + b_.cekmeAraligiMs;
        }
    }
    QSet<QString> dolan;
    bekleyenler_.removeIf([&](const std::pair<const QString&, BekleyenNot&>& n) {
        if (n.second.ms > b_.saat()) return false;
        dolan.insert(n.second.kitap);
        return true;
    });
    for (const QString& kitap : std::as_const(dolan)) kitapCek(kitap);
    if (cekmeMs_ <= b_.saat()) {
        cekmeMs_ = b_.saat() + b_.cekmeAraligiMs;
        cekmeTuru();
        try {
            kelimeCekmeTuru(*depo);
        } catch (const std::exception& e) {
            qCWarning(lcEsitleyici) << "Kelime sayfaları çekilemedi (sonraki turda yeniden):" << e.what();
        }
    }
}

void AnytypeEsitleyici::sifirla()
{
    acikti_ = false;
    uzlastirMs_.reset();
    sonOkumaIsi_.clear();
    tarih_.clear();
    sonCekme_.clear();
    kelimeTarih_.clear();
    bekleyenler_.clear();
    aktarilan_.clear();
    aktarimYay(0, 0);
    beklemeYay(0);
    beklemeBasi_.reset();
    kelimeMs_.reset();
    aktarilanKelime_.clear();
    kelimeAktarimYay(0, 0);
    dizin_.reset();
    herkulBekleme_ = 0;
}

// ---- Okur'dan Anytype'a ----

void AnytypeEsitleyici::uzlastir(Depo& depo)
{
    const Kayitlar k = oku(depo);
    QMap<QString, Goruntu> onceki;
    for (const auto& [anahtar, deger] : depo.durumlar(GORUNTU_ONEKI)) onceki.insert(anahtar.mid(GORUNTU_ONEKI.size()), Goruntu::coz(deger));

    const auto aktarimDurumu = depo.durum(AKTARIM_DURUM);
    const Baglam::Alan alan = !aktarimDurumu && b_.alanHazir ? b_.alanHazir() : Baglam::Alan::Hazir;
    if (alan != Baglam::Alan::Hazir) {
        // İlk aktarım alanın ilk eşitlemesini bekler; bu sırada hiçbir iş ve görüntü yazılmaz (kapandığında aynı karşılaştırma).
        const qint64 t = b_.saat();
        if (!beklemeBasi_) beklemeBasi_ = t;
        const bool uzun = t - *beklemeBasi_ >= b_.alanTavanMs;
        beklemeYay(uzun ? 2 : 1);
        uzlastirMs_ = t + (uzun && alan == Baglam::Alan::Bekliyor ? b_.cekmeAraligiMs : b_.alanYoklamaMs);
        return;
    }
    beklemeBasi_.reset();
    beklemeYay(0);
    if (const QString surum = QString::number(anytype::PLAN_SURUMU); depo.durum(PLAN_SURUMU) != surum) {
        // Bölme kuralı değişti: eski planla yazılmış sayfalar yeni plana bir kez toparlanır (SayfaYazici kullanıcı bloklarını
        // korur). Yalnız sayfası açılmış kitaplar; iş kuyruğa girmeden sürüm yazılmaz.
        const bool tamam = depo.islem([&] {
            for (auto it = onceki.cbegin(); it != onceki.cend(); ++it)
                if (b_.kitapVar(it.key()) && !depo.durum(u"anytype.sayfa."_s + it.key()).value_or(QString()).isEmpty())
                    b_.isEkle({KITAP_SAYFASI_ISI, it.key(), QJsonObject()});
            depo.durumYaz(PLAN_SURUMU, surum);
        });
        if (!tamam) throw DepoHatasi("AnytypeEsitleyici: plan sürümü yazılamadı");
    }
    const bool aktariliyor = aktarimDurumu != BITTI;
    if (!aktarimDurumu) {
        // Aktarım yalnız işaretli kitapları taşır (§7.7). Yalnız okunmuş kitaplara şimdi sayfa açılmaz; bugünkü hâlleri
        // taban olur, sonra okunan bölümle ya da ilk notla sayfaları açılır. Okuma özeti tabana girmez (K7): aktarım bitince
        // okunmuş kitap günlüğüyle bir kez sayfa alsın.
        for (auto it = k.kitaplar.cbegin(); it != k.kitaplar.cend(); ++it)
            if (!it->isaretli() && !onceki.contains(it.key())) {
                Goruntu taban = *it;
                taban.okuma.clear();
                depo.durumYaz(GORUNTU_ONEKI + it.key(), taban.yaz());
                onceki.insert(it.key(), taban);
            }
        depo.durumYaz(AKTARIM_DURUM, SURUYOR);
    }
    const QString son = depo.durum(AKTARIM_SON).value_or(QString());
    const QString cihaz = depo.durum(u"cihaz.kurulum"_s).value_or(QString());
    const qint64 simdi = b_.simdi();
    const auto yerel = [&](const QString& hlc) { return !cihaz.isEmpty() && Hlc::cihazi(hlc) == cihaz; };

    // Yalnız okuması değişen kitap şimdi iş alabilir mi; alamıyorsa karşılaştırma alabileceği ana kurulur.
    const auto okumaIsiAcik = [&](const QString& kitap) {
        if (depo.durum(SAYFA_ONEKI + kitap).value_or(QString()).isEmpty()) {
            if (aktariliyor) return false;   // aktarım bitince aktarimSurdur kurar
            if (b_.alanHazir && b_.alanHazir() != Baglam::Alan::Hazir) {
                enGecUzlastir(b_.saat() + b_.alanYoklamaMs);
                return false;
            }
        }
        const auto son = sonOkumaIsi_.constFind(kitap);
        if (son == sonOkumaIsi_.cend() || b_.saat() - *son >= b_.okumaKismaMs) return true;
        enGecUzlastir(*son + b_.okumaKismaMs);
        return false;
    };

    QSet<QString> adlar(k.kitaplar.keyBegin(), k.kitaplar.keyEnd());
    adlar.unite(QSet<QString>(onceki.keyBegin(), onceki.keyEnd()));
    QStringList sirali(adlar.begin(), adlar.end());
    sirali.sort();
    for (const QString& kitap : std::as_const(sirali)) {
        Goruntu yeni = k.kitaplar.value(kitap);
        const bool ilk = !onceki.contains(kitap);
        if (!b_.kitapVar(kitap)) continue;
        // Başka cihazda yazılmış not metni: biçimli hâli gelmezse beklemenin sonunda çekilirken düz metni yazılır.
        for (auto n = yeni.notlar.cbegin(); n != yeni.notlar.cend(); ++n) {
            const qint64 yas = simdi - Hlc::ms(n->hlc);
            if (!n->yazili || yerel(n->hlc)) continue;
            if (yas < 0) {   // damgası ileride (saat farkı): NotEsitleyici beklemez; yalnız yeni hâl bir kez, hemen çekilir
                if (onceki.value(kitap).notlar.value(n.key()) != *n) bekleyenler_[n.key()] = {kitap, b_.saat()};
            } else if (yas < anytype::NotEsitleyici::BEKLEME_MS) {
                bekleyenler_[n.key()] = {kitap, b_.saat() + anytype::NotEsitleyici::BEKLEME_MS - yas + CEKME_PAYI_MS};
            }
        }
        if (aktariliyor && ilk && yeni.isaretli() && kitap > son) continue;   // sırası aktarımda
        const Goruntu eski = onceki.value(kitap);
        if (yeni == eski) continue;

        bool sayfa = !(yeni.bolumler - eski.bolumler).isEmpty();
        QList<AnytypeIsi> notIsleri;
        const auto silinen = [&](const QString& n) {
            notIsleri << AnytypeIsi{NOT_YAZ_ISI, n, QJsonObject{{u"metin"_s, u""_s}, {u"kitap"_s, kitap}}};
        };
        for (auto it = yeni.notlar.cbegin(); it != yeni.notlar.cend(); ++it) {
            const NotHali e = eski.notlar.value(it.key());
            if (e == *it) continue;
            sayfa = true;
            if (!it->yazili) {
                if (e.yazili) silinen(it.key());
            } else if (yerel(it->hlc)) {
                notIsleri << AnytypeIsi{NOT_YAZ_ISI, it.key(), QJsonObject{{u"kitap"_s, kitap}}};
            }
        }
        for (auto it = eski.notlar.cbegin(); it != eski.notlar.cend(); ++it)
            if (!yeni.notlar.contains(it.key()) && k.silinenNotlar.contains(it.key())) {
                sayfa = true;
                if (it->yazili) silinen(it.key());
            }
        for (auto it = yeni.yerImleri.cbegin(); it != yeni.yerImleri.cend(); ++it)
            sayfa = sayfa || eski.yerImleri.value(it.key()) != it.value();
        for (auto it = eski.yerImleri.cbegin(); it != eski.yerImleri.cend(); ++it)
            sayfa = sayfa || (!yeni.yerImleri.contains(it.key()) && k.silinenYerImleri.contains(it.key()));

        bool okumaIsi = false;   // yalnız okuma değişti
        if (yeni.okuma.isEmpty()) {
            sonOkumaIsi_.remove(kitap);   // okuması kayboldu: sonra gelen (yeni hesabın) okuması kısılmaz
        } else if (!sayfa && yeni.okuma != eski.okuma) {
            okumaIsi = okumaIsiAcik(kitap);
            if (!okumaIsi) {
                yeni.okuma = eski.okuma;   // K6: fark görüntüde kalır
                if (yeni == eski) continue;
            }
        }

        // İş kalıcı kuyruğa girmeden görüntü ilerlemez.
        const bool tamam = depo.islem([&] {
            if (okumaIsi) b_.devamEkle({KITAP_SAYFASI_ISI, kitap, QJsonObject()});
            if (sayfa)
                b_.isEkle({KITAP_SAYFASI_ISI, kitap, ilk && yeni.isaretli() ? QJsonObject{{ILK, true}} : QJsonObject()});
            for (const AnytypeIsi& i : std::as_const(notIsleri))
                i.veri.contains(u"metin"_s) ? b_.isEkle(i) : b_.devamEkle(i);
            depo.durumYaz(GORUNTU_ONEKI + kitap, yeni.yaz());
        });
        if (!tamam) throw DepoHatasi("AnytypeEsitleyici: görüntü yazılamadı");
        if (sayfa || okumaIsi) sonOkumaIsi_[kitap] = b_.saat();   // not işi de okumayı taşır
    }
    // Yeniden açılan kapıda süren kitabın işi kuyrukta olabilir: aynı iş birleşir, gösterge geri gelir.
    if (aktariliyor && (aktarilan_.isEmpty() || yayinlanan_.second == 0 || !b_.isVar(KITAP_SAYFASI_ISI, aktarilan_)))
        aktarimSurdur(depo, k);
    kelimeMs_ = b_.saat();   // kelimeler aynı turda (calis), kendi hata yoluyla
}

void AnytypeEsitleyici::okuraYazildi(
    const QString& kitap, const QString& not_, const QString& beklenen, const QString& hlc, bool yazili)
{
    Depo* depo = b_.depo();
    if (!depo) return;
    try {
        const auto d = depo->durum(GORUNTU_ONEKI + kitap);
        if (!d) return;
        Goruntu g = Goruntu::coz(*d);
        const auto it = g.notlar.find(not_);
        if (it == g.notlar.end() || it->hlc != beklenen) return;   // Okur'un henüz iş olmamış değişikliği var
        *it = {hlc, yazili};
        depo->durumYaz(GORUNTU_ONEKI + kitap, g.yaz());
    } catch (const std::exception& e) {
        qCWarning(lcEsitleyici) << "Görüntü yenilenemedi (fazladan bir karşılaştırma işi çıkar):" << e.what();
    }
}

// ---- ilk aktarım ----

void AnytypeEsitleyici::aktarimSurdur(Depo& depo, const Kayitlar& k)
{
    const QString son = depo.durum(AKTARIM_SON).value_or(QString());
    QStringList kitaplar;
    for (auto it = k.kitaplar.cbegin(); it != k.kitaplar.cend(); ++it)   // anahtar sırasıyla
        if (it->isaretli() && b_.kitapVar(it.key())) kitaplar << it.key();
    const auto siradaki = std::upper_bound(kitaplar.cbegin(), kitaplar.cend(), son);
    if (siradaki == kitaplar.cend()) {
        depo.durumYaz(AKTARIM_DURUM, BITTI);
        aktarilan_.clear();
        aktarimYay(0, 0);
        kelimeMs_ = b_.saat();   // kelime aktarımı başlar
        enGecUzlastir(b_.saat());   // K7: yalnız okunmuş kitaplar şimdi sayfa alır
        return;
    }
    aktarilan_ = *siradaki;
    const bool tamam = depo.islem([&] {
        b_.isEkle({KITAP_SAYFASI_ISI, aktarilan_, QJsonObject{{ILK, true}}});
        if (!depo.durum(GORUNTU_ONEKI + aktarilan_)) depo.durumYaz(GORUNTU_ONEKI + aktarilan_, k.kitaplar.value(aktarilan_).yaz());
    });
    if (!tamam) throw DepoHatasi("AnytypeEsitleyici: aktarım işi yazılamadı");
    aktarimYay(int(siradaki - kitaplar.cbegin()), int(kitaplar.size()));
}

void AnytypeEsitleyici::isBitti(const AnytypeIsi& is, bool tamam, bool bekletildi, int deneme)
{
    if (is.tur == KELIME_SAYFASI_ISI && !aktarilanKelime_.isEmpty() && is.anahtar == aktarilanKelime_) {
        Depo* depo = b_.depo();
        if (!depo) return;
        if (tamam) {
            if (b_.isVar(KELIME_SAYFASI_ISI, aktarilanKelime_)) return;   // çalışırken gelen daha yeni veri bekliyor
        } else {
            if (!b_.acik() || (!bekletildi && deneme < AKTARIM_DENEMESI)) return;
            qCWarning(lcEsitleyici) << "Aktarımda kelime yazılamadı ya da ertelendi, sıradakine geçiliyor (işi kuyrukta)";
        }
        try {
            depo->durumYaz(kd::AKTARIM_SON, aktarilanKelime_);
            aktarilanKelime_.clear();
            kelimeUzlastir(*depo);
        } catch (const std::exception& e) {
            qCWarning(lcEsitleyici) << "Kelime aktarımı sürdürülemedi (yeniden denenecek):" << e.what();
            kelimeMs_ = b_.saat() + b_.ertelemeMs;
        }
        return;
    }
    if (is.tur != KITAP_SAYFASI_ISI || aktarilan_.isEmpty() || is.anahtar != aktarilan_) return;
    Depo* depo = b_.depo();
    if (!depo) return;
    if (tamam) {
        if (b_.isVar(KITAP_SAYFASI_ISI, aktarilan_)) return;   // parçalı yazımın kalanı
    } else {
        // Ertelenen kitap işi (A2-31 R2: kayıt eksik, kelime dizini tam değil) ancak kelime aktarımı bitince yazılabilir.
        if (!b_.acik() || (!bekletildi && deneme < AKTARIM_DENEMESI)) return;
        qCWarning(lcEsitleyici) << "Aktarımda kitap yazılamadı, sıradakine geçiliyor (işi kuyrukta):" << aktarilan_;
    }
    try {
        depo->durumYaz(AKTARIM_SON, aktarilan_);
        aktarilan_.clear();
        aktarimSurdur(*depo, oku(*depo));
    } catch (const std::exception& e) {
        qCWarning(lcEsitleyici) << "Aktarım sürdürülemedi (yeniden denenecek):" << e.what();
        uzlastirMs_ = b_.saat() + b_.ertelemeMs;
    }
}

// ---- kelimeler (Görev 8) ----

std::optional<QByteArray> AnytypeEsitleyici::herkulIzi() const
{
    return b_.herkulParmakIzi ? b_.herkulParmakIzi() : std::optional<QByteArray>(QByteArray());
}

void AnytypeEsitleyici::kelimeUzlastir(Depo& depo)
{
    if (depo.durum(AKTARIM_DURUM) != BITTI) return;   // kitapların ilk aktarımı sürüyor (bitince kelimeMs_)
    if (!depo.durum(kd::AKTARIM_DURUM) && b_.okurCekti && !b_.okurCekti()) {
        // Genel denetim M-1 (dal sonu): taze cihazda sözlük Okur sunucusundan inmeden boş dizinle aktarım "bitti" sayılmasın;
        // sonradan inen kelimeler aktarım işaretiyle (gösterge, A2-24 birikimi) gitsin. Çekme bitince yeniden bakılır.
        kelimeMs_ = b_.saat() + b_.alanYoklamaMs;
        return;
    }
    // Herkul izi sözlük dizininden önce (m1): dizin beklerken kurulmaz. Sözlükte kelime yoksa Herkul gerekmez (kurulmaya da
    // başlatılmaz).
    QByteArray iz;
    if (depo.canliSayisi({sozluk_ns::SOZCUK}, false) > 0) {
        const auto h = herkulIzi();
        if (!h) {
            herkulBekle();
            return;
        }
        iz = *h;
    }
    herkulBekleme_ = 0;
    const anytype::KelimeDizini& dizin = dizinAl(depo);
    if (depo.durum(kd::AKTARIM_DURUM) != kd::BITTI) {
        // Yeniden açılan kapıda süren kelimenin işi kuyrukta olabilir: aynı iş birleşir, gösterge geri gelir.
        if (aktarilanKelime_.isEmpty() || kelimeYayinlanan_.second == 0 || !b_.isVar(KELIME_SAYFASI_ISI, aktarilanKelime_))
            kelimeAktarimSurdur(depo, dizin, iz);
        return;
    }
    QMap<QString, QString> onceki;
    for (const auto& [a, d] : depo.durumlar(kd::GORUNTU_ONEKI)) onceki.insert(a.mid(kd::GORUNTU_ONEKI.size()), d);
    const QStringList anahtarlar = dizin.anahtarlar();
    if (anahtarlar.isEmpty() && onceki.isEmpty()) return;
    const QHash<QString, QString> kubbealti = kubbealtiOnbellegi(depo);
    struct Fark {
        QString anahtar, goruntu;
        bool kelime = false;
        QStringList kitaplar;
    };
    QList<Fark> farklar;
    for (const QString& a : anahtarlar) {
        const auto g = dizin.girdi(a);
        if (!g) continue;
        const KelimeGoruntusu yeni = KelimeGoruntusu::kur(*g, iz, kubbealti);
        const QString yazim = yeni.yaz();
        const auto it = onceki.constFind(a);
        const bool vardi = it != onceki.cend();
        const QString eskiYazim = vardi ? *it : QString();
        onceki.remove(a);
        if (vardi && eskiYazim == yazim) continue;
        Fark f{a, yazim, true, {}};
        if (vardi) {
            const KelimeGoruntusu eski = KelimeGoruntusu::coz(eskiYazim);
            f.kelime = eski.ozet != yeni.ozet;
            // Kelime kitaptan girdi ya da çıktı: sayfası olan kitabın 🔤'sü (yeni kelimede yayılım yapar).
            const QSet<QString> e(eski.kitaplar.cbegin(), eski.kitaplar.cend()), y(yeni.kitaplar.cbegin(), yeni.kitaplar.cend());
            for (const QString& k : (e - y) + (y - e))
                if (b_.kitapVar(k) && !depo.durum(SAYFA_ONEKI + k).value_or(QString()).isEmpty()) f.kitaplar << k;
            f.kitaplar.sort();
        }
        farklar << f;
    }
    if (farklar.isEmpty() && onceki.isEmpty()) return;
    // Dizinden düşen kelime (m4): bakış kitaplarından sayfası olanların 🔤'sünden kalksın.
    QStringList dusenKitaplar;
    for (auto it = onceki.cbegin(); it != onceki.cend(); ++it)
        for (const QString& k : KelimeGoruntusu::coz(*it).kitaplar)
            if (!dusenKitaplar.contains(k) && b_.kitapVar(k) && !depo.durum(SAYFA_ONEKI + k).value_or(QString()).isEmpty())
                dusenKitaplar << k;
    // İş kalıcı kuyruğa girmeden görüntü ilerlemez; dizinden düşenin görüntüsü düşer (sayfaya dokunulmaz).
    const bool tamam = depo.islem([&] {
        for (const Fark& f : std::as_const(farklar)) {
            if (f.kelime) b_.isEkle({KELIME_SAYFASI_ISI, f.anahtar, QJsonObject()});
            for (const QString& k : f.kitaplar) b_.isEkle({KITAP_SAYFASI_ISI, k, QJsonObject()});
            depo.durumYaz(kd::GORUNTU_ONEKI + f.anahtar, f.goruntu);
        }
        for (auto it = onceki.cbegin(); it != onceki.cend(); ++it) depo.durumSil(kd::GORUNTU_ONEKI + it.key());
        for (const QString& k : std::as_const(dusenKitaplar)) b_.isEkle({KITAP_SAYFASI_ISI, k, QJsonObject()});
    });
    if (!tamam) throw DepoHatasi("AnytypeEsitleyici: kelime görüntüsü yazılamadı");
}

void AnytypeEsitleyici::kelimeAktarimSurdur(Depo& depo, const anytype::KelimeDizini& dizin, const QByteArray& iz)
{
    if (!depo.durum(kd::AKTARIM_DURUM)) depo.durumYaz(kd::AKTARIM_DURUM, kd::SURUYOR);
    // A2-41 (I1): sıradaki, güncel dizinde görüntüsü olmayan ilk kelime (aktarım sürerken eski ilk bakışla dizine giren de);
    // aktarım ancak her kelimenin görüntüsü varken biter. `son` yalnız gösterge ve teşhis için.
    const QStringList anahtarlar = dizin.anahtarlar();
    QSet<QString> goruntulu;
    for (const auto& [a, d] : depo.durumlar(kd::GORUNTU_ONEKI)) goruntulu.insert(a.mid(kd::GORUNTU_ONEKI.size()));
    qsizetype i = -1;
    int biten = 0;
    for (qsizetype j = 0; j < anahtarlar.size(); ++j) {
        if (goruntulu.contains(anahtarlar.at(j)))
            ++biten;
        else if (i < 0)
            i = j;
    }
    if (i < 0) {
        kelimeAktarimiBitir(depo);
        return;
    }
    const QString anahtar = anahtarlar.at(i);
    const auto g = dizin.girdi(anahtar);
    const QString goruntu = KelimeGoruntusu::kur(*g, iz, kubbealtiOnbellegi(depo)).yaz();
    aktarilanKelime_ = anahtar;
    const bool tamam = depo.islem([&] {
        b_.isEkle({KELIME_SAYFASI_ISI, anahtar, QJsonObject{{kd::AKTARIM_ISARETI, true}}});
        depo.durumYaz(kd::GORUNTU_ONEKI + anahtar, goruntu);
    });
    if (!tamam) {
        aktarilanKelime_.clear();
        throw DepoHatasi("AnytypeEsitleyici: kelime aktarım işi yazılamadı");
    }
    kelimeAktarimYay(biten, int(anahtarlar.size()));
}

const anytype::KelimeDizini& AnytypeEsitleyici::dizinAl(const Depo& depo)
{
    if (!dizin_) {
        dizin_ = std::make_shared<const anytype::KelimeDizini>(dizinKur(depo));
        ++dizinKurma_;
    }
    return *dizin_;
}

void AnytypeEsitleyici::herkulBekle()
{
    // Herkul dizini kuruluyor (ya da kurulamıyor): yoklama seyrekleşir, en çok çekme aralığına dek.
    herkulBekleme_ = herkulBekleme_ > 0 ? std::min<qint64>(herkulBekleme_ * 2, std::max(b_.cekmeAraligiMs, b_.alanYoklamaMs))
                                        : b_.alanYoklamaMs;
    kelimeMs_ = b_.saat() + herkulBekleme_;
}

void AnytypeEsitleyici::kelimeAktarimiBitir(Depo& depo)
{
    // Yayılımın biriken kitapları (A2-24): her birine bir sayfa işi; dizin artık tam (kelimeVerisiniDoldur).
    const QStringList kitaplar = kd::kitaplariOku(depo.durum(kd::AKTARIM_KITAPLAR).value_or(QString()));
    const bool tamam = depo.islem([&] {
        depo.durumYaz(kd::AKTARIM_DURUM, kd::BITTI);   // önce: eksik kayıtta ertelenen kitap işi beklemesini bıraksın
        depo.durumSil(kd::AKTARIM_KITAPLAR);
        for (const QString& k : kitaplar)
            if (b_.kitapVar(k)) b_.isEkle({KITAP_SAYFASI_ISI, k, QJsonObject()});
    });
    if (!tamam) throw DepoHatasi("AnytypeEsitleyici: kelime aktarımı bitirilemedi");
    aktarilanKelime_.clear();
    kelimeAktarimYay(0, 0);
    kelimeMs_ = b_.saat();   // aktarım sırasında değişenler
}

void AnytypeEsitleyici::kelimeAktarimYay(int biten, int toplam)
{
    if (std::pair{biten, toplam} == kelimeYayinlanan_) return;
    kelimeYayinlanan_ = {biten, toplam};
    if (b_.kelimeAktarim) b_.kelimeAktarim(biten, toplam);
}

void AnytypeEsitleyici::beklemeYay(int durum)
{
    if (durum == bekleme_) return;
    bekleme_ = durum;
    if (b_.bekleme) b_.bekleme(durum);
}

void AnytypeEsitleyici::aktarimYay(int biten, int toplam)
{
    if (std::pair{biten, toplam} == yayinlanan_) return;
    yayinlanan_ = {biten, toplam};
    b_.aktarim(biten, toplam);
}

QSet<int> AnytypeEsitleyici::ekBolumler(const Depo& depo, const QString& kitap, int bolumSayisi)
{
    QSet<int> s;
    for (const Kayit& k : depo.kayitlar(isaret_ns::YER_IMI))
        if (!k.silindi && k.doc && k.doc->value(KITAP_KIMLIGI).toString() == kitap) s.insert(YerImi::belgeden(k.key, *k.doc, 0).bolum);
    if (const auto k = depo.kayit(u"kitap"_s, kitap); k && k->doc) {
        const KitapDurumu d = KitapDurumu::belgeden(kitap, k->doc, k->silindi);
        if (!d.konumJson.isEmpty()) s.insert(konum::geriYukle(d.konumJson, d.ilerleme, bolumSayisi).bolum);
    }
    s.removeIf([&](int b) { return b < 0 || b >= bolumSayisi; });
    return s;
}

// ---- Anytype'tan çekme ----

void AnytypeEsitleyici::kitapCek(const QString& kitap)
{
    if (!kapiDenetle() || !b_.kitapVar(kitap)) return;
    sonCekme_[kitap] = b_.saat();
    b_.devamEkle({KITAP_CEK_ISI, kitap, {}});
}

void AnytypeEsitleyici::kelimeCek(const QString& katliAnahtar)
{
    if (!kapiDenetle() || katliAnahtar.isEmpty()) return;
    b_.devamEkle({KELIME_CEK_ISI, katliAnahtar, {}});
}

void AnytypeEsitleyici::kelimeCekmeTuru(const Depo& depo)
{
    if (!b_.kelimeSayfalari) return;
    QString hata;
    const auto sayfalar = b_.kelimeSayfalari(&hata);
    if (!sayfalar) {
        qCWarning(lcEsitleyici).noquote() << "Anytype Kelime sayfalarının listesi alınamadı:"
                                              << anytype::AnytypeIstemcisi::gunlukHatasi(hata);
        return;
    }
    // Değişen sayfalar; anahtarlar ancak gerekirse (notlu kelime kümesi depoyu tarar). Tarih yalnız sonucu belli olunca yazılır
    // (iş eklendi ya da sayfanın çekilecek notu yok): depo okunamazsa sonraki tur yeniden bakar (M1).
    QList<const SayfaBilgisi*> degisen;
    for (const SayfaBilgisi& s : *sayfalar)
        if (!s.nesne.isEmpty() && !(kelimeTarih_.contains(s.nesne) && kelimeTarih_.value(s.nesne) == s.degisme)) degisen << &s;
    if (degisen.isEmpty()) return;
    const QString onek = u"anytype.kelime."_s;
    QHash<QString, QString> anahtari;   // nesne → katlı anahtar
    for (const auto& [a, d] : depo.durumlar(onek)) {
        const QString k = a.mid(onek.size());
        if (!k.isEmpty() && !k.contains(u'.') && !k.startsWith(u'~') && !d.isEmpty()) anahtari.insert(d, k);
    }
    QSet<QString> notlu;   // canlı notu olan kelimeler (notun sözcüğünün katlı anahtarı)
    QHash<QString, QString> sozcukKatli;
    for (const Kayit& k : depo.kayitlar(sozluk_ns::NOT)) {
        if (k.silindi || !k.doc) continue;
        const QString sozcuk = k.doc->value(u"sozcuk"_s).toString();
        auto it = sozcukKatli.find(sozcuk);
        if (it == sozcukKatli.end()) {
            const auto z = depo.kayit(sozluk_ns::SOZCUK, sozcuk);
            it = sozcukKatli.insert(sozcuk, z && !z->silindi && z->doc ? z->doc->value(u"katliAnahtar"_s).toString() : QString());
        }
        if (!it->isEmpty()) notlu.insert(*it);
    }
    for (const SayfaBilgisi* s : std::as_const(degisen)) {
        const QString k = anahtari.value(s->nesne);
        if (!k.isEmpty() && notlu.contains(k)) b_.devamEkle({KELIME_CEK_ISI, k, {}});
        kelimeTarih_[s->nesne] = s->degisme;
    }
}

void AnytypeEsitleyici::cekmeTuru()
{
    QString hata;
    const auto sayfalar = b_.sayfalar(&hata);
    if (!sayfalar) {
        qCWarning(lcEsitleyici).noquote() << "Anytype sayfalarının listesi alınamadı:"
                                              << anytype::AnytypeIstemcisi::gunlukHatasi(hata);
        return;
    }
    bool cekildi = false;
    const SayfaBilgisi* enEski = nullptr;
    for (const SayfaBilgisi& s : *sayfalar) {
        if (s.kitap.isEmpty() || !b_.kitapVar(s.kitap)) continue;
        if (!tarih_.contains(s.nesne) || tarih_.value(s.nesne) != s.degisme) {
            tarih_[s.nesne] = s.degisme;
            kitapCek(s.kitap);
            cekildi = true;
        } else if (!enEski || sonCekme_.value(s.kitap) < sonCekme_.value(enEski->kitap)) {
            enEski = &s;
        }
    }
    if (!cekildi && enEski && b_.saat() - sonCekme_.value(enEski->kitap) >= TAM_CEKME_MS) kitapCek(enEski->kitap);
}

}  // namespace kelam

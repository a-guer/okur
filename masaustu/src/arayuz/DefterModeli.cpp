#include "arayuz/DefterModeli.h"

#include "arayuz/AnytypeVekili.h"
#include "arayuz/Ayarlar.h"
#include "arayuz/IsaretVekili.h"
#include "arayuz/KutuphaneModeli.h"
#include "arayuz/Tema.h"
#include "arayuz/VeriVekili.h"
#include "cekirdek/anytype/NotBloklari.h"
#include "cekirdek/dizgi/NotMetni.h"
#include "cekirdek/isaret/IsaretPlani.h"
#include "cekirdek/isaret/IsaretRenkleri.h"
#include "cekirdek/konum/CapaCozucu.h"
#include "cekirdek/konum/Konum.h"
#include "cekirdek/kulliyat/SecimGosterimi.h"
#include "cekirdek/sozluk/Dokunus.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QJSEngine>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLocale>
#include <QLoggingCategory>
#include <QRegularExpression>
#include <QScopedValueRollback>
#include <QtConcurrent>

#include <algorithm>
#include <utility>

using namespace Qt::StringLiterals;

namespace kelam {

namespace {
Q_LOGGING_CATEGORY(lcDefter, "kelam.defter")

using anytype::NotBloklari;

QString tarihMetni(qint64 ms)
{
    return ms > 0 ? QLocale(QLocale::Turkish, QLocale::Turkey).toString(QDateTime::fromMSecsSinceEpoch(ms), u"d MMM yyyy"_s)
                  : QString();
}

QString duzu(const QString& duzenleme) { return NotBloklari::duzMetin(NotBloklari::bloklar(duzenleme)); }

// Ortak baş + ortak son.
qsizetype ortakBoy(const QString& a, const QString& b)
{
    const qsizetype kisa = std::min(a.size(), b.size());
    qsizetype bas = 0, son = 0;
    while (bas < kisa && a.at(bas) == b.at(bas))
        ++bas;
    while (son < kisa - bas && a.at(a.size() - 1 - son) == b.at(b.size() - 1 - son))
        ++son;
    return bas + son;
}

bool bosMu(const QString& duzenleme) { return duzu(duzenleme).trimmed().isEmpty(); }

void ekle(QStringList& l, const QStringList& yeni)
{
    for (const QString& m : yeni)
        if (!l.contains(m))
            l << m;
}

// Kaydetmeyen kipte yazılamadan ekranı kapanan düzenlemeler (kitap → not anahtarı → metin): kitabın Defter'i yeniden açılınca
// ya da kaydetmeye dönünce yazılır. Yerel depoda da durur (Ö-1): uygulama yeniden açılınca oradan buraya gelir. `not_` notun
// son bilinen hâlidir: o arada başka yerde silinmişse metin onun yerinde yeni not olur. `devam`: kaydı hiç olmamış devam
// parçası ya da "Not al" taslağı (`not_` onun taslağı): kendi anahtarıyla eklenir, "silinmişti" denmez (8c düzeltme turu 1,
// M8). `taslak`: "Not al" taslağı; Defter yeniden açılınca taslak satırı olur.
struct Sahipsiz {
    QString metin, taban;
    std::optional<Isaret> not_;
    bool devam = false;
    bool taslak = false;
    QStringList yaninda = {};
};
QHash<QString, QHash<QString, Sahipsiz>>& sahipsizler()
{
    static QHash<QString, QHash<QString, Sahipsiz>> l;
    return l;
}

// Yerel depodaki Defter taslağı (Ö-1, VeriServisi::defterTaslagiYaz): {k kitap, m metin, t taban, s "not" | "devam" |
// "taslak" | "eski", i notun son bilinen hâli (Isaret::belge), g onun güncellemesi, y DefterYazimi::yaninda (boşsa
// yok)}. "eski": eski sürümün kitap taslağı (I-1; yalnız k ve m).
const QString ESKI_ONEKI = u"eski."_s;

QString jsonMetni(const QJsonObject& o) { return QString::fromUtf8(QJsonDocument(o).toJson(QJsonDocument::Compact)); }

QString taslakJson(const QString& kitap, const Sahipsiz& s)
{
    QJsonObject o{{u"k"_s, kitap}, {u"m"_s, s.metin}, {u"t"_s, s.taban},
                  {u"s"_s, s.taslak ? u"taslak"_s : s.devam ? u"devam"_s : u"not"_s}};
    if (s.not_) {
        o.insert(u"i"_s, s.not_->belge());
        o.insert(u"g"_s, double(s.not_->guncelleme));
    }
    if (!s.yaninda.isEmpty())
        o.insert(u"y"_s, QJsonArray::fromStringList(s.yaninda));
    return jsonMetni(o);
}

// Okunamayan, kitabı ya da metni olmayan kayıt yok sayılır.
std::optional<std::pair<QString, Sahipsiz>> taslakCoz(const QString& anahtar, const QString& json)
{
    const QJsonObject o = QJsonDocument::fromJson(json.toUtf8()).object();
    const QString kitap = o.value(u"k"_s).toString();
    Sahipsiz s;
    s.metin = o.value(u"m"_s).toString();
    if (kitap.isEmpty() || duzu(s.metin).trimmed().isEmpty())
        return std::nullopt;
    s.taban = o.value(u"t"_s).toString();
    for (const QJsonValue& m : o.value(u"y"_s).toArray())
        if (!m.toString().trimmed().isEmpty())
            s.yaninda << m.toString();
    const QString tur = o.value(u"s"_s).toString();
    s.taslak = tur == u"taslak"_s;
    s.devam = s.taslak || tur == u"devam"_s;
    if (o.value(u"i"_s).isObject())
        s.not_ = Isaret::belgeden(anahtar, o.value(u"i"_s).toObject(), qint64(o.value(u"g"_s).toDouble()));
    return std::pair{kitap, s};
}

QSet<DefterModeli*>& canlilar()
{
    static QSet<DefterModeli*> l;
    return l;
}

QString zamanMetni(qint64 ms)
{
    return QLocale(QLocale::Turkish, QLocale::Turkey).toString(QDateTime::fromMSecsSinceEpoch(ms), u"dd MMM yyyy HH:mm"_s);
}

// Notun Defter yazımı: kaydın yeni düz metni, biçimli hâli ve §7.9 tabanı.
anytype::DefterYazimi yazimKur(Isaret i, const QString& metin, const QString& taban, qint64 simdi)
{
    i.notMetni = duzu(metin);
    i.guncelleme = simdi;
    anytype::DefterYazimi y;
    y.plan.guncellenen << i;
    y.anahtar = i.anahtar;
    y.kitap = i.kitap;
    y.metin = metin;
    y.taban = taban;
    return y;
}

// `i`nin yerinde (ve anahtarıyla) yeni not.
anytype::DefterYazimi eklemeKur(Isaret i, const QString& metin, qint64 simdi)
{
    i.notMetni = duzu(metin);
    i.olusturma = i.guncelleme = simdi;
    anytype::DefterYazimi y;
    y.plan.eklenen << i;
    y.anahtar = i.anahtar;
    y.kitap = i.kitap;
    y.metin = metin;
    return y;
}

// Silinmiş notun yerine yeni not: aynı yer, yeni anahtar.
anytype::DefterYazimi yerineKur(Isaret i, const QString& metin, qint64 simdi)
{
    i.anahtar = yeniAnahtar();
    return eklemeKur(std::move(i), metin, simdi);
}

// "11. Söz · s.186–187" + "11. Söz (devam) · s.187–190 · “…”" → "11. Söz · s.186–190 · “…”"; adlar ayrıysa boş.
QString devamBasligi(const QString& once, const QString& sonra)
{
    static const QRegularExpression r(u"^(.*?)(?: \\(devam\\))?(?: · s\\.(\\d+)(?:–(\\d+))?)?((?: · “.*)?)$"_s);
    const QRegularExpressionMatch a = r.match(once), b = r.match(sonra);
    if (!a.hasMatch() || !b.hasMatch() || a.captured(1) != b.captured(1) || !a.captured(4).isEmpty())
        return {};
    const QString bas = a.captured(2);
    QString son = b.captured(3).isEmpty() ? b.captured(2) : b.captured(3);
    if (son.isEmpty())
        son = a.captured(3).isEmpty() ? bas : a.captured(3);
    QString l = a.captured(1);
    if (!bas.isEmpty())
        l += son.isEmpty() || son == bas ? u" · s."_s + bas : u" · s.%1–%2"_s.arg(bas, son);
    return l + b.captured(4);
}

// Bölüm başlığındaki alıntı ("· “Evet, insana…”") notun seçili metniyle başlıyor mu.
bool alintiBasliktaVar(const QString& baslik, const QString& secili)
{
    static const QRegularExpression r(u"“(.*?)…?”$"_s);
    const QRegularExpressionMatch m = r.match(baslik);
    const QString a = m.hasMatch() ? m.captured(1).trimmed() : QString();
    return !a.isEmpty() && secili.simplified().startsWith(a);
}

} // namespace

DefterBekleyenleri* DefterBekleyenleri::ornek()
{
    static DefterBekleyenleri* o = new DefterBekleyenleri(QCoreApplication::instance());
    return o;
}

DefterBekleyenleri* DefterBekleyenleri::create(QQmlEngine*, QJSEngine*)
{
    DefterBekleyenleri* o = ornek();
    QJSEngine::setObjectOwnership(o, QJSEngine::CppOwnership);
    return o;
}

DefterBekleyenleri::DefterBekleyenleri(QObject* ebeveyn) : QObject(ebeveyn)
{
    VeriVekili* veri = VeriVekili::ornek();
    connect(veri, &VeriVekili::hazirDegisti, this, &DefterBekleyenleri::veriHazir);
    connect(veri, &VeriVekili::defterTaslaklariGeldi, this, &DefterBekleyenleri::taslaklarGeldi);
    connect(IsaretVekili::ornek(), &IsaretVekili::ozetDegisti, this, [this] {
        if (yuklenenVar_)
            yuklenenleriYaz();
    });
    if (veri->hazir())
        veriHazir();
}

void DefterBekleyenleri::yenile()
{
    int n = 0;
    for (const DefterModeli* m : std::as_const(canlilar()))
        n += m->bekleyenMetin();
    for (const auto& kitap : std::as_const(sahipsizler()))
        n += int(kitap.size());
    // Veri deposu açık değilken yazılan metin yerel depoya gidemez: kapanınca yitirilir (açılınca hepsi yazılır).
    const int yitecek = VeriVekili::ornek()->hazir() ? 0 : n;
    if (n != sayi_ || yitecek != yitecek_) {
        sayi_ = n;
        yitecek_ = yitecek;
        emit sayiDegisti();
    }
}

// Veri deposu açıldı: bellekteki bekleyenler (depo yokken yazılanlar) yerel depoya yazılır, sonra oradakiler istenir (yazımlar
// istekten önce işlenir). Kapandı: sonraki açılışta yeniden okunur.
void DefterBekleyenleri::veriHazir()
{
    VeriVekili* veri = VeriVekili::ornek();
    if (!veri->hazir()) {
        yuklendi_ = false;
        yenile();
        return;
    }
    for (DefterModeli* m : std::as_const(canlilar()))
        for (auto it = m->duzenlenen_.cbegin(); it != m->duzenlenen_.cend(); ++it)
            m->taslagiKoy(it.key());
    for (auto k = sahipsizler().cbegin(); k != sahipsizler().cend(); ++k)
        for (auto it = k->cbegin(); it != k->cend(); ++it)
            veri->defterTaslagiYaz(it.key(), taslakJson(k.key(), *it));
    for (auto e = eskiler_.cbegin(); e != eskiler_.cend(); ++e)
        eskiYaz(e.key());
    veri->defterTaslaklariniIste();
    yenile();
}

// Yerel depodaki taslaklar geldi. İlk gelişte (bu veri oturumunda) bellekte olmayanlar bekleyenlere katılır: Defter'i açık
// kitabınkiler o Defter'e, öbürleri kitap açılınca. Sonraki gelişlerde bellek doğrudur (yalnız eski taslakların taşınması
// doğrulanır).
void DefterBekleyenleri::taslaklarGeldi(const QVariantMap& taslaklar, bool silindi)
{
    if (silindi) {   // hesap değişti: önceki hesabın yazılmamış not metinleri (M-4), açık Defter'lerinki de (M-1)
        for (DefterModeli* m : std::as_const(canlilar()))
            m->hesapVerisiSilindi();
        sahipsizler().clear();
        eskiler_.clear();
        Ayarlar::ornek()->notTaslaklariniHepsiniSil();
        yuklendi_ = false;   // yeni hesabınkiler ardından gelir
        yuklenenVar_ = false;
        ++eskiSurum_;
        emit eskiTaslaklarDegisti();
        yenile();
        return;
    }
    if (!yuklendi_) {
        QSet<QString> kitaplar;
        for (auto it = taslaklar.cbegin(); it != taslaklar.cend(); ++it) {
            if (it.key().startsWith(ESKI_ONEKI)) {
                const QJsonObject o = QJsonDocument::fromJson(it.value().toString().toUtf8()).object();
                const QString kitap = it.key().mid(ESKI_ONEKI.size()), m = o.value(u"m"_s).toString();
                if (!m.trimmed().isEmpty() && !eskiler_.contains(kitap))
                    eskiler_.insert(kitap, m);
                continue;
            }
            const auto t = taslakCoz(it.key(), it.value().toString());
            if (!t)
                continue;
            const auto& [kitap, s] = *t;
            if (std::any_of(canlilar().cbegin(), canlilar().cend(),
                            [&](const DefterModeli* m) { return m->kimlik_ == kitap && m->duzenlenen_.contains(it.key()); })
                || sahipsizler().value(kitap).contains(it.key()))
                continue;   // bellekteki daha yeni
            sahipsizler()[kitap].insert(it.key(), s);
            kitaplar.insert(kitap);
        }
        for (DefterModeli* m : std::as_const(canlilar()))
            if (kitaplar.contains(m->kimlik_))
                m->sahipsizleriAl();
        yuklendi_ = true;
        yuklenenVar_ = !sahipsizler().isEmpty();
        ++eskiSurum_;
        emit eskiTaslaklarDegisti();
        yenile();
        if (yuklenenVar_)
            yuklenenleriYaz();
    }
    eskileriTasi(taslaklar);
}

// I-1: ayar dosyasındaki eski sürüm taslakları yerel depoya yazılır (aynı kitapta ikisi de varsa birleşir); ayar dosyasından
// ancak yerel depoda görülünce silinir (arada kapanırsa yitmesin).
void DefterBekleyenleri::eskileriTasi(const QVariantMap& taslaklar)
{
    const QHash<QString, QString> ayardakiler = Ayarlar::ornek()->notTaslaklari();
    bool yazildi = false, degisti = false;
    for (auto it = ayardakiler.cbegin(); it != ayardakiler.cend(); ++it) {
        const QString& kitap = it.key();
        const QString depodaki = QJsonDocument::fromJson(taslaklar.value(ESKI_ONEKI + kitap).toString().toUtf8())
                                     .object().value(u"m"_s).toString();
        if (!depodaki.isEmpty() && depodaki.contains(it.value().trimmed())) {
            Ayarlar::ornek()->notTaslagiYaz(kitap, QString());
            continue;
        }
        const QString eski = eskiler_.value(kitap);
        const QString yeni = eski.trimmed().isEmpty() || it.value().contains(eski.trimmed()) ? it.value()
                           : eski.contains(it.value().trimmed()) ? eski
                                                                 : eski.trimmed() + u"\n\n"_s + it.value().trimmed();
        if (yeni != eski) {
            eskiler_.insert(kitap, yeni);
            degisti = true;
        }
        eskiYaz(kitap);
        yazildi = true;
    }
    if (degisti) {
        ++eskiSurum_;
        emit eskiTaslaklarDegisti();
    }
    // Yazıldığı görülünce ayar dosyasından silinir. Denetim düzeltme 1 (M-4): yerel depo yazamıyorsa (disk dolu, salt
    // okunur) veri ve GUI iş parçacıkları arasında durmayan döngü olmasın: bu veri oturumunda en çok ENCOK_TASIMA deneme;
    // taslak ayar dosyasında kalır, Defter'de görünür (eskiler_), sonraki açılışta yeniden denenir.
    constexpr int ENCOK_TASIMA = 3;
    if (yazildi && tasimaDenemesi_ < ENCOK_TASIMA) {
        ++tasimaDenemesi_;
        VeriVekili::ornek()->defterTaslaklariniIste();
    } else if (yazildi) {
        qCWarning(lcDefter) << "Önceki sürümün not taslakları yerel depoya yazılamadı; ayar dosyasında kalıyor";
    }
}

void DefterBekleyenleri::eskiYaz(const QString& kitap)
{
    const QString m = eskiler_.value(kitap);
    VeriVekili::ornek()->defterTaslagiYaz(ESKI_ONEKI + kitap,
                                         m.trimmed().isEmpty() ? QString() : jsonMetni({{u"k"_s, kitap}, {u"m"_s, m},
                                                                                        {u"s"_s, u"eski"_s}}));
}

QString DefterBekleyenleri::eskiTaslak(const QString& kitap) const
{
    if (kitap.isEmpty())
        return {};
    // Taşınmamışsa (yerel depo henüz okunmadı) ayar dosyasındaki: taşınınca oradan silinir.
    return eskiler_.value(kitap, Ayarlar::ornek()->notTaslagi(kitap));
}

void DefterBekleyenleri::eskiTaslagiAt(const QString& kitap)
{
    if (!eskiler_.remove(kitap) && Ayarlar::ornek()->notTaslagi(kitap).isEmpty())
        return;
    Ayarlar::ornek()->notTaslagiYaz(kitap, QString());
    VeriVekili::ornek()->defterTaslagiYaz(ESKI_ONEKI + kitap, QString());
    ++eskiSurum_;
    emit eskiTaslaklarDegisti();
}

void DefterBekleyenleri::eskiTaslagiGeriKoy(const QString& kitap, const QString& metin)
{
    if (kitap.isEmpty() || metin.trimmed().isEmpty())
        return;
    eskiler_.insert(kitap, metin);
    eskiYaz(kitap);
    ++eskiSurum_;
    emit eskiTaslaklarDegisti();
}

void DefterBekleyenleri::sinamaYenidenAc()
{
    sahipsizler().clear();
    eskiler_.clear();
    tasimaDenemesi_ = 0;
    yuklendi_ = false;
    yuklenenVar_ = false;
    ++eskiSurum_;
    emit eskiTaslaklarDegisti();
    yenile();
    if (VeriVekili::ornek()->hazir())
        VeriVekili::ornek()->defterTaslaklariniIste();
}

// Yerel depodan gelen bekleyenler, Defter'leri açılmadan da yazılır: kaydediliyorsa ve işaretlerin bugünkü hâli biliniyorsa
// (yoksa var olan not "silinmiş" sanılıp yeni not açılırdı). Kaydetmeye dönünce de (anytypeBagla).
void DefterBekleyenleri::yuklenenleriYaz()
{
    if (sahipsizler().isEmpty()) {
        yuklenenVar_ = false;
        return;
    }
    AnytypeVekili* anytype = AnytypeVekili::ornek();
    anytypeBagla(anytype);
    if (!IsaretVekili::ornek()->ozetVar() || !anytype->kaydediyor() || !anytype->oturumKarari())
        return;
    yuklenenVar_ = false;
    sahipsizleriYaz();
}

void DefterBekleyenleri::anytypeBagla(AnytypeVekili* anytype)
{
    if (anytypeBagli_ || !anytype)
        return;
    anytypeBagli_ = true;
    connect(anytype, &AnytypeVekili::kaydediyorDegisti, this, [this, anytype] {
        if (anytype->kaydediyor())
            sahipsizleriYaz();
    });
    // Soğuk açılış (ileri birleşme): oturum kararından önce yazılmayan bekleyenler karar gelince (kaydediyorsa) yazılır.
    connect(anytype, &AnytypeVekili::oturumKarariDegisti, this, [this, anytype] {
        if (!anytype->oturumKarari() || !anytype->kaydediyor())   // karar geri alındıysa (kararBekle) yazılmaz
            return;
        if (yuklenenVar_)
            yuklenenleriYaz();
        else
            sahipsizleriYaz();
    });
    // Defter'i açık olmayan kitabın yazılamayan metni (panel kapandıktan sonra düşen yazım) yitmesin.
    // İleri birleşme (M-3): kayıt yerel depodaki taslağın anahtarı ve bayraklarıyla (son bilinen yer, devam, "Not al")
    // alınır. "Not al"ın ya da silinmiş notun yerine yeni notun yazımında `anahtar`ın işareti yoktur; öyle konan kayıt hiç
    // yazılamaz, her açılışta yeniden sayılırdı. Taslak okunamadıysa eski bilgiyle (taslağın anahtarında) konur.
    connect(VeriVekili::ornek(), &VeriVekili::defterNotuYazilamadi, this,
            [this](const QString& kitap, const QString& anahtar, const QString& metin, const QString& taban,
                   const QString& taslak, const QString& json, const QStringList& yaninda, quint64 yazim) {
                if (bosMu(metin))
                    return;
                if (IsaretVekili::ornek()->sonNotYazimi(anahtar) > yazim) {   // yenisi sırada: onun sonucu geçerli
                    // O arada burada silindiyse (hangi yoldan olursa olsun) düşen metnin taslağı da gider.
                    if (IsaretVekili::ornek()->sonSilme(anahtar) > yazim && !bekliyor(anahtar))
                        VeriVekili::ornek()->defterTaslagiYaz(anahtar, QString(), taslak);
                    return;
                }
                for (const DefterModeli* m : std::as_const(canlilar()))
                    if (m->kimlik_ == kitap)
                        return;   // model kendisi geri alır
                const QString t = taslak.isEmpty() ? anahtar : taslak;
                if (!sahipsizler().value(kitap).contains(t)) {
                    if (const auto c = taslakCoz(t, json); c && c->first == kitap)
                        sahipsizler()[kitap].insert(t, c->second);
                    else
                        sahipsizler()[kitap].insert(
                            t, {metin, taban, IsaretVekili::ornek()->ozet().isaret(t), false, false, yaninda});
                }
                // Yazım yoldayken yeniden yazıldıysa bekleyenin tabanı düşen metindir, yanında kalanları da bilmez.
                Sahipsiz& s = sahipsizler()[kitap][t];
                ekle(s.yaninda, yaninda);
                if (s.metin == metin || s.taban == duzu(metin))
                    s.taban = taban;
                // Düzeltme 1 (m2): taslak yerel depoda olmayabilir (kurtarılan metin; okunamadı). Yalnız bellekte kalsaydı
                // kapanış penceresi "bu bilgisayarda saklanıyor" derken metin kapanınca yiterdi.
                VeriVekili::ornek()->defterTaslagiYaz(t, taslakJson(kitap, s));
                IsaretVekili::ornek()->yazimDustu(yazim);   // düşen metin kayıtlı sanılmasın (DefterModeli::yazilamadi gibi)
                yenile();
            });
}

bool DefterBekleyenleri::bekliyor(const QString& anahtar)
{
    return std::any_of(canlilar().cbegin(), canlilar().cend(),
                       [&](const DefterModeli* m) { return m->duzenlenen_.contains(anahtar); })
           || std::any_of(sahipsizler().cbegin(), sahipsizler().cend(),
                          [&](const QHash<QString, Sahipsiz>& k) { return k.contains(anahtar); });
}

void DefterBekleyenleri::sahipsizleriYaz()
{
    IsaretVekili* isaretler = IsaretVekili::ornek();
    // Soğuk açılış: oturum kararından önce yazılmaz (kaydetmeyen kipin metni oturum başka cihazdayken yazılmasın).
    if (sahipsizYaziliyor_ || !VeriVekili::ornek()->hazir() || !isaretler->ozetVar()
        || !AnytypeVekili::ornek()->oturumKarari())
        return;
    // Yazım (IsaretVekili::notYaz) ozetDegisti'yi eşzamanlı yayar; oradan yuklenenleriYaz buraya yeniden girer: aynı kayıt
    // ikinci kez yazılır, dolaşılan liste değişirdi. Bu geçiş hepsini dener.
    const QScopedValueRollback<bool> suruyor(sahipsizYaziliyor_, true);
    QSet<QString> acik;
    for (const DefterModeli* m : std::as_const(canlilar()))
        acik.insert(m->kimlik_);
    for (auto k = sahipsizler().begin(); k != sahipsizler().end();) {
        if (acik.contains(k.key())) {   // açık Defter kendisi yazar
            ++k;
            continue;
        }
        for (auto it = k->begin(); it != k->end();) {
            const auto i = isaretler->ozet().isaret(it.key());
            const qint64 simdi = QDateTime::currentMSecsSinceEpoch();
            std::optional<anytype::DefterYazimi> y;
            if (i)
                y = yazimKur(*i, it->metin, it->taban, simdi);
            else if (it->not_)
                y = it->devam ? eklemeKur(*it->not_, it->metin, std::max(simdi, it->not_->olusturma))
                              : yerineKur(*it->not_, it->metin, simdi);
            if (y)
                y->taslak = it.key();   // yerel depodaki taslağı (yeni anahtarla yazılsa da) yazım düşürür
            if (y)
                y->yaninda = it->yaninda;
            if (y && isaretler->notYaz(*y))
                it = k->erase(it);
            else
                ++it;
        }
        k = k->isEmpty() ? sahipsizler().erase(k) : std::next(k);
    }
    yenile();
}

DefterModeli::DefterModeli(QObject* ebeveyn)
    : DefterModeli(VeriVekili::ornek(), IsaretVekili::ornek(), AnytypeVekili::ornek(), ortakKulliyat(), ebeveyn)
{
}

DefterModeli::DefterModeli(VeriVekili* veri, IsaretVekili* isaretler, AnytypeVekili* anytype,
                           std::shared_ptr<const Kulliyat> kulliyat, QObject* ebeveyn)
    : QAbstractListModel(ebeveyn), veri_(veri), isaretler_(isaretler), anytype_(anytype), kulliyat_(std::move(kulliyat)),
      saat_([] { return QDateTime::currentMSecsSinceEpoch(); })
{
    yazimSaati_.setSingleShot(true);
    connect(&yazimSaati_, &QTimer::timeout, this, &DefterModeli::yazimlariBosalt);
    canlilar().insert(this);
    connect(this, &DefterModeli::yazimDegisti, DefterBekleyenleri::ornek(), &DefterBekleyenleri::yenile);
    bagla();
}

DefterModeli::~DefterModeli()
{
    // Son yazım yıkılan nesneye özet/satır sinyali döndürmesin.
    if (isaretler_)
        disconnect(isaretler_, nullptr, this, nullptr);
    if (veri_)
        disconnect(veri_, nullptr, this, nullptr);
    if (anytype_)
        disconnect(anytype_, nullptr, this, nullptr);
    disconnect(this, &DefterModeli::yazimDegisti, nullptr, nullptr);
    bosaltilanlariGetir();
    yazimlariBosalt();
    for (auto it = duzenlenen_.cbegin(); it != duzenlenen_.cend(); ++it)
        if (!duzu(it->metin).trimmed().isEmpty())
            sahipsizBirak(it.key(), *it);
    canlilar().remove(this);
    if (!QCoreApplication::closingDown())
        DefterBekleyenleri::ornek()->yenile();
}

void DefterModeli::bekleyenKaydi(const QString& anahtar, std::optional<Isaret>& i, bool& devam, bool& taslak) const
{
    i = isaret(anahtar);
    if (const auto s = sonBilinen_.constFind(anahtar); !i && s != sonBilinen_.cend())
        i = *s;
    if (const auto t = taslaklar_.constFind(anahtar); !i && t != taslaklar_.cend())
        i = *t;
    devam = !isaret(anahtar) && (devamMi(anahtar) || sahipsizDevamlar_.contains(anahtar));
    taslak = taslakMi(anahtar);
}

void DefterModeli::sahipsizBirak(const QString& anahtar, const Duzenleme& d) const
{
    // Aynı düşen metin açık başka bir Defter'de duruyorsa sahipsiz kalmaz: orada değiştirilince eskisi üstüne yazılırdı.
    if (const quint64 yazim = kopya_.value(anahtar);
        yazim && std::any_of(canlilar().cbegin(), canlilar().cend(),
                             [&](const DefterModeli* m) { return m != this && m->kopya_.value(anahtar) == yazim; }))
        return;
    std::optional<Isaret> i;
    bool devam = false, taslak = false;
    bekleyenKaydi(anahtar, i, devam, taslak);
    sahipsizler()[kimlik_].insert(anahtar, {d.metin, d.taban, i, devam, taslak, d.yaninda});
}

// Bekleyen metin yerel depoda da tutulur (Ö-1); boş ya da bekleyen olmayan metnin taslağı silinir. Boşaltılan notun silmeden
// önceki metni de bekler: uygulama soru yanıtlanmadan kapanabilir. Sonucu bilinmeyen yazım varsa taslağı ancak o
// yazım düşmediyse silinir: düştüyse metin başka yerde yoktur, taslak ona döner.
void DefterModeli::taslagiKoy(const QString& anahtar) const
{
    if (!veri_ || kimlik_.isEmpty())
        return;
    const auto d = duzenlenen_.constFind(anahtar);
    const Duzenleme e = d == duzenlenen_.cend() ? Duzenleme() : silinmedenOnce(anahtar, *d).value_or(*d);
    if (bosMu(e.metin)) {
        veri_->defterTaslagiYaz(anahtar, QString(), eskiTaslak_.value(anahtar),
                                isaretler_ ? isaretler_->yoldakiNotYazimi(anahtar) : 0);
        return;
    }
    Sahipsiz s{e.metin, e.taban, std::nullopt, false, false, e.yaninda};
    bekleyenKaydi(anahtar, s.not_, s.devam, s.taslak);
    veri_->defterTaslagiYaz(anahtar, taslakJson(kimlik_, s), eskiTaslak_.value(anahtar));
}

// Kapanmış Defter'den ya da yerel depodan kalan bekleyenleri alır: yazıları alanlarına döner, "Not al" taslakları taslak
// satırı, devam parçaları grubunun devam satırı olur.
void DefterModeli::sahipsizleriAl()
{
    const auto bekleyen = sahipsizler().take(kimlik_);
    bool taslakVar = false;
    for (auto it = bekleyen.cbegin(); it != bekleyen.cend(); ++it) {
        if (duzenlenen_.contains(it.key()))
            continue;
        duzenlenen_.insert(it.key(), {it->metin, it->taban, it->yaninda});
        if (it->not_)
            sonBilinen_.insert(it.key(), *it->not_);   // silinmişse yeniden eklemek için
        if (it->taslak && it->not_) {
            taslaklar_.insert(it.key(), *it->not_);
            taslakVar = true;
        } else if (it->devam && it->not_) {
            sahipsizDevamlar_.insert(it.key());        // grubunun devam satırı olur (notSatirlari)
        }
    }
    if (bekleyen.isEmpty())
        return;
    yazimSaati_.start(YAZIM_MS);
    emit yazimDegisti();
    if (taslakVar || hazir_)
        planIste();
    DefterBekleyenleri::ornek()->yenile();
}

int DefterModeli::bekleyenMetin() const
{
    return int(std::count_if(duzenlenen_.cbegin(), duzenlenen_.cend(),
                             [](const Duzenleme& d) { return !duzu(d.metin).trimmed().isEmpty(); }));
}

void DefterModeli::bagla()
{
    if (isaretler_)
        connect(isaretler_, &IsaretVekili::ozetDegisti, this, [this] {
            if (kimlik_.isEmpty())
                return;
            kaybolanlariKurtar();
            yereliTemizle();
            notlariTazele();
            planIste();
        });
    if (veri_) {
        connect(veri_, &VeriVekili::defterVerisi, this, &DefterModeli::veriGeldi);
        connect(veri_, &VeriVekili::anytypeKayitlariDegisti, this, &DefterModeli::veriIste);
        connect(veri_, &VeriVekili::defterNotuYazilamadi, this, &DefterModeli::yazilamadi);
        connect(veri_, &VeriVekili::hazirDegisti, this, [this] {
            veriBekleniyor_ = false;
            veriIste();
        });
    }
    if (anytype_) {
        connect(anytype_, &AnytypeVekili::defterDegisti, this, [this](const QString& kitap) {
            if (kitap.isEmpty() || kitap == kimlik_)
                veriIste();
        });
        connect(anytype_, &AnytypeVekili::kaydediyorDegisti, this, [this] {
            if (anytype_->kaydediyor())
                yazimlariBosalt();
            if (hazir_)
                satirlariKur();   // yazılacak yer görünür ya da kalkar
        });
        // Kaydetmeyen kipe geçmeden: bekleyen metin kapı kapanmadan sıraya girer (P25).
        connect(anytype_, &AnytypeVekili::kaydetmeBitiyor, this, &DefterModeli::yazimlariBosalt);
        // Soğuk açılış (ileri birleşme): oturum kararına dek bekleyen metin karar gelince yazılır (kaydediyorsa).
        connect(anytype_, &AnytypeVekili::oturumKarariDegisti, this, [this] {
            if (anytype_->oturumKarari() && anytype_->kaydediyor())   // geri alınan karar yazdırmaz
                yazimlariBosalt();
        });
        DefterBekleyenleri::ornek()->anytypeBagla(anytype_);
    }
    connect(Ayarlar::ornek(), &Ayarlar::degisti, this, &DefterModeli::bicimiTazele);
    connect(Tema::ornek(), &Tema::okumaTemasiDegisti, this, &DefterModeli::bicimiTazele);
    connect(Tema::ornek(), &Tema::kitapYazisiDegisti, this, &DefterModeli::bicimiTazele);
}

// ---- Liste ----

int DefterModeli::rowCount(const QModelIndex& ebeveyn) const { return ebeveyn.isValid() ? 0 : int(satirlar_.size()); }

QHash<int, QByteArray> DefterModeli::roleNames() const
{
    return {{TurRolu, "tur"}, {BaslikRolu, "baslik"}, {NotAnahtariRolu, "notAnahtari"},
            {DuzenlemeMetniRolu, "duzenlemeMetni"}, {SaltOkunurRolu, "saltOkunur"}, {TarihRolu, "tarih"},
            {HedefRolu, "hedef"}, {AcikRolu, "acik"}, {HtmlRolu, "html"}, {SozRolu, "soz"}, {OncekilerRolu, "oncekiler"},
            {GrupRolu, "grup"}, {GrupBasiRolu, "grupBasi"}, {GrupSonuRolu, "grupSonu"}, {IsaretMetniRolu, "isaretMetni"},
            {DevamRolu, "devam"}, {ArdindaDevamRolu, "ardindaDevam"}, {TaslakRolu, "taslak"},
            {RenkYuvasiRolu, "renkYuvasi"}, {AralikRolu, "aralik"}, {SozErisimRolu, "sozErisim"}};
}

QVariant DefterModeli::data(const QModelIndex& yer, int rol) const
{
    if (!yer.isValid() || yer.row() >= satirlar_.size())
        return {};
    const Satir& s = satirlar_.at(yer.row());
    const bool not_ = !s.not_.isEmpty();
    switch (rol) {
    case TurRolu: return s.tur;
    case BaslikRolu: return s.baslik;
    case NotAnahtariRolu: return s.not_;
    case DuzenlemeMetniRolu: return not_ ? notGorunumu(s.not_).metin : QString();
    case SaltOkunurRolu: return not_ && notGorunumu(s.not_).saltOkunur;
    case TarihRolu: return s.tarih;
    case SozRolu: return s.soz;
    case SozErisimRolu: return erisimMetni(s.soz);
    case HedefRolu:
        return QVariantMap{{u"bolum"_s, s.bolum}, {u"ham"_s, s.ham}, {u"uzunluk"_s, s.uzunluk}};
    case AcikRolu: return s.acik;
    case OncekilerRolu: return not_ ? oncekilerHaritasi(s.not_) : QVariantList();
    case GrupRolu: return s.grup;
    case GrupBasiRolu: return s.grupBasi;
    case GrupSonuRolu: return s.grupSonu;
    case IsaretMetniRolu: return not_ ? isaretMetni(s.not_) : QString();
    case DevamRolu: return not_ && devamMi(s.not_);
    case TaslakRolu: return not_ && taslakMi(s.not_);
    case RenkYuvasiRolu: return s.yuva;
    case AralikRolu:
        if (s.tur != u"bolum"_s && s.tur != u"okunmadi"_s)
            return QVariantList();
        return QVariantList{s.bas.bolum, s.bas.ofset, s.bit.bolum, s.bit.ofset};
    case ArdindaDevamRolu: {
        if (!not_ || yer.row() + 1 >= satirlar_.size())
            return false;
        const QString& sonraki = satirlar_.at(yer.row() + 1).not_;
        return !sonraki.isEmpty() && devamMi(sonraki);
    }
    case HtmlRolu: {
        if (s.tur != u"metin"_s || !kitap_)
            return QString();
        const auto it = html_.constFind(s.kimlik);
        if (it != html_.cend())
            return *it;
        const QString h = BolumHtml::uret(kitap_->bolumler.at(s.bolum), s.ham, s.son, vurgular_.value(s.bolum), bicim_);
        html_.insert(s.kimlik, h);
        return h;
    }
    default: return {};
    }
}

int DefterModeli::notaKay(const QString& anahtar) const
{
    if (!anahtar.isEmpty())
        for (int i = 0; i < satirlar_.size(); ++i)
            if (satirlar_[i].not_ == anahtar)
                return i;
    return -1;
}

QString DefterModeli::bosDevam(const QString& anahtar) const
{
    const int s = notaKay(anahtar);
    if (s < 0 || s + 1 >= satirlar_.size() || satirlar_[s].grup.isEmpty() || satirlar_[s + 1].grup != satirlar_[s].grup)
        return {};
    const QString& d = satirlar_[s + 1].not_;
    return devamMi(d) && notGorunumu(d).metin.trimmed().isEmpty() ? d : QString();
}

QString DefterModeli::basinaYazilacak(const QString& anahtar) const
{
    const int s = notaKay(anahtar);
    if (s < 0 || s + 1 >= satirlar_.size() || satirlar_[s].grup.isEmpty() || satirlar_[s + 1].grup != satirlar_[s].grup)
        return {};
    if (!yazilabilir() || !(yabanci(anahtar) || notGorunumu(anahtar).saltOkunur))
        return {};
    const QString& d = satirlar_[s + 1].not_;
    return yabanci(d) || notGorunumu(d).saltOkunur ? QString() : d;
}

// ---- Kitap ve plan ----

void DefterModeli::sifirla()
{
    bosaltilanlariGetir();
    yazimlariBosalt();
    for (auto it = duzenlenen_.cbegin(); it != duzenlenen_.cend(); ++it)
        if (!duzu(it->metin).trimmed().isEmpty())
            sahipsizBirak(it.key(), *it);
    ++nesil_;
    beginResetModel();
    satirlar_.clear();
    endResetModel();
    kitap_.reset();
    hata_.clear();
    veriler_.reset();
    veriBekleniyor_ = veriKirli_ = planSuruyor_ = planKirli_ = false;
    plan_ = {};
    vurgular_.clear();
    acik_.clear();
    yerImleriAcik_ = true;
    sonBilinen_.clear();
    gosterilen_.clear();
    gosterilenOncekiler_.clear();
    duzenlenen_.clear();
    kopya_.clear();
    silmeler_.clear();
    devam_.clear();
    taslaklar_.clear();
    sahipsizDevamlar_.clear();
    eskiTaslak_.clear();
    yerel_.clear();
    html_.clear();
    hazir_ = false;
    bos_ = true;
}

void DefterModeli::kitapAyarla(const QString& bookId)
{
    if (bookId == kimlik_) {
        if (!kimlik_.isEmpty()) {
            veriIste();
            if (anytype_ && anytypeCek_)
                anytype_->defterAcildi(kimlik_);
        }
        return;
    }
    sifirla();
    kimlik_ = bookId;
    emit kitapDegisti();
    emit hazirDegisti();
    emit satirlarDegisti();
    emit yazimDegisti();
    if (bookId.isEmpty())
        return;
    sahipsizleriAl();
    DefterBekleyenleri::ornek()->yenile();
    const quint64 nesil = nesil_;
    QtConcurrent::run([kulliyat = kulliyat_, bookId]() -> KitapP {
        auto k = std::make_shared<Kitap>();
        try {
            const auto bilgi = kulliyat->kitap(bookId);
            if (!bilgi) {
                k->hata = u"Kitap bu bilgisayarda yok."_s;
                return k;
            }
            k->bilgi = *bilgi;
            const int n = int(kulliyat->bolumler(*bilgi).size());
            k->bolumler.reserve(n);
            for (int i = 0; i < n; ++i)
                k->bolumler << kulliyat->bolum(*bilgi, i);
        } catch (const std::exception& e) {
            k->hata = QString::fromUtf8(e.what());
            k->bolumler.clear();
        }
        return k;
    }).then(this, [this, nesil](const KitapP& k) {
        if (nesil != nesil_)
            return;
        kitap_ = k;
        hata_ = k->hata;
        bicim_ = BolumHtml::gecerliAyar(k->bilgi.bicim);
        if (!hata_.isEmpty()) {
            qCWarning(lcDefter) << "Defter'in kitabı okunamadı:" << hata_;
            emit hazirDegisti();
            return;
        }
        planIste();
    });
    veriIste();
    if (anytype_ && anytypeCek_)
        anytype_->defterAcildi(bookId);
}

bool DefterModeli::notlarHazir() const
{
    return !kimlik_.isEmpty() && (veriler_.has_value() || !veri_ || !veri_->hazir());
}

void DefterModeli::anytypeCekAyarla(bool c)
{
    if (c == anytypeCek_)
        return;
    anytypeCek_ = c;
    emit anytypeCekDegisti();
}

void DefterModeli::veriIste()
{
    if (kimlik_.isEmpty())
        return;
    if (!veri_ || !veri_->hazir()) {
        planIste();   // veri iş parçacığı yokken kayıtlar da yoktur
        return;
    }
    if (veriBekleniyor_) {
        veriKirli_ = true;
        return;
    }
    veriBekleniyor_ = true;
    veri_->defterVerisiIste(kimlik_);
}

void DefterModeli::veriGeldi(const anytype::DefterVerisi& v)
{
    if (v.kitap != kimlik_)
        return;
    veriBekleniyor_ = false;
    const bool ilk = !veriler_;
    const anytype::DefterVerisi eski = std::exchange(veriler_, v).value_or(anytype::DefterVerisi());
    yereliTemizle();
    notlariTazele();
    if (!ilk)
        for (auto it = v.oncekiler.cbegin(); it != v.oncekiler.cend(); ++it) {
            const QList<anytype::OncekiNot> bilinen = eski.oncekiler.value(it.key());
            const bool yeni = std::any_of(it->cbegin(), it->cend(), [&](const anytype::OncekiNot& o) {
                return !yanindaYazilan_.contains(o.metin)
                       && std::none_of(bilinen.cbegin(), bilinen.cend(), [&](const anytype::OncekiNot& b) { return b.metin == o.metin; });
            });
            if (yeni && notaKay(it.key()) >= 0)
                emit oncekiSaklandi(it.key());
        }
    if (ilk)
        emit hazirDegisti();   // notlarHazir
    if (ilk || eski.okunan != v.okunan)
        planIste();
    else if (hazir_ && eski.buCihaz != v.buCihaz)
        satirlariKur();
    if (std::exchange(veriKirli_, false))
        veriIste();
}

void DefterModeli::planIste()
{
    if (!kitap_ || !kitap_->hata.isEmpty() || (!veriler_ && veri_ && veri_->hazir()))
        return;
    if (planSuruyor_) {
        planKirli_ = true;
        return;
    }
    planSuruyor_ = true;
    taslaklariTemizle();
    const QSet<int> okunan = veriler_ ? veriler_->okunan : QSet<int>();
    QList<Isaret> isaretler = isaretler_ ? isaretler_->kitapIsaretleri(kimlik_) : QList<Isaret>();
    // Taslaklar planda notlu sayılır (yeri ve bölmesi görünsün); yazısı satırdan gelir, buradaki yer tutucu görünmez.
    if (!taslaklar_.isEmpty()) {
        QSet<QString> var;
        for (Isaret& i : isaretler)
            if (taslaklar_.contains(i.anahtar)) {
                i.notMetni = u"…"_s;
                var.insert(i.anahtar);
            }
        for (const Isaret& t : std::as_const(taslaklar_))
            if (!var.contains(t.anahtar)) {
                Isaret i = t;
                i.notMetni = u"…"_s;
                isaretler << i;
            }
    }
    const QList<YerImi> yerImleri = isaretler_ ? isaretler_->kitapYerImleri(kimlik_) : QList<YerImi>();
    const quint64 nesil = nesil_;
    QtConcurrent::run([kitap = kitap_, okunan, isaretler, yerImleri] {
        return anytype::planla(kitap->bilgi, kitap->bolumler, okunan, isaretler, yerImleri);
    }).then(this, [this, nesil](const anytype::KitapSayfasiPlani& plan) {
        if (nesil != nesil_)
            return;
        planSuruyor_ = false;
        plan_ = plan;
        satirlariKur();
        if (!hazir_) {
            hazir_ = true;
            emit hazirDegisti();
        }
        if (std::exchange(planKirli_, false))
            planIste();
    });
}

bool DefterModeli::acikMi(const Konum& bas, const Konum& bit) const
{
    // Bölüm bir notla bölününce iki parçası da açık kalır; birleşince de.
    return std::any_of(acik_.cbegin(), acik_.cend(),
                       [&](const std::pair<Konum, Konum>& a) { return a.first < bit && bas < a.second; });
}

void DefterModeli::satirlariKur()
{
    const QList<Bolum>& bolumler = kitap_->bolumler;
    // Vurgusu değişen bölümlerin metni yeniden üretilir.
    QHash<int, QList<anytype::VurguAraligi>> vurgular;
    for (const Isaret& i : std::as_const(plan_.vurguIsaretleri))
        if (!vurgular.contains(i.bolum))
            vurgular.insert(i.bolum, plan_.vurgularYenidenEskiye(i.bolum));
    const auto ayni = [](const QList<anytype::VurguAraligi>& a, const QList<anytype::VurguAraligi>& b) {
        return std::equal(a.cbegin(), a.cend(), b.cbegin(), b.cend(), [](const auto& x, const auto& y) {
            return x.bas == y.bas && x.son == y.son && x.renk == y.renk && x.altiCizili == y.altiCizili;
        });
    };
    QSet<int> boyanan;
    for (int b = 0; b < bolumler.size(); ++b)
        if (!ayni(vurgular.value(b), vurgular_.value(b)))
            boyanan.insert(b);
    vurgular_ = vurgular;
    if (!boyanan.isEmpty())
        for (int i = 0; i < satirlar_.size(); ++i)
            if (satirlar_[i].tur == u"metin"_s && boyanan.contains(satirlar_[i].bolum)) {
                html_.remove(satirlar_[i].kimlik);
                emit dataChanged(index(i), index(i), {HtmlRolu});
            }

    QList<Satir> l;
    if (!plan_.yerImleri.isEmpty()) {
        Satir b;
        b.kimlik = u"yb"_s;
        b.tur = u"yerimi_baslik"_s;
        b.baslik = u"Yer imleri"_s;
        b.acik = yerImleriAcik_;
        l << b;
        if (yerImleriAcik_)
            for (const YerImi& y : std::as_const(plan_.yerImleri)) {
                Satir s;
                s.kimlik = u"y:"_s + y.anahtar;
                s.tur = u"yerimi"_s;
                s.bolum = std::clamp(y.bolum, 0, int(bolumler.size()) - 1);
                s.ham = y.karakter().value_or(0);
                const QString ad = bolumler.value(s.bolum).baslik.simplified();
                s.baslik = ad.isEmpty() || y.baslik.contains(ad) ? y.baslik : y.baslik.isEmpty() ? ad : ad + u" · "_s + y.baslik;
                s.tarih = tarihMetni(y.olusturma);
                l << s;
            }
    }
    QHash<QString, Isaret> notlar;
    if (isaretler_)
        for (const Isaret& i : isaretler_->kitapIsaretleri(kimlik_))
            notlar.insert(i.anahtar, i);
    for (const Isaret& t : std::as_const(taslaklar_))
        if (!notlar.contains(t.anahtar))
            notlar.insert(t.anahtar, t);
    bool bos = plan_.yerImleri.isEmpty();
    // Anytype'ın blok sınırından doğan "(devam)" parçaları (araya not girmemiş) Defter'de tek satır.
    QList<anytype::PlanBolumu> bolumlerPlani;
    for (const anytype::PlanBolumu& p : std::as_const(plan_.bolumler)) {
        if (!bolumlerPlani.isEmpty()) {
            anytype::PlanBolumu& o = bolumlerPlani.last();
            const QString baslik = o.tur == anytype::PlanBolumu::Metin && p.tur == anytype::PlanBolumu::Metin
                                           && o.notlar.isEmpty() && o.sonBolum == p.basBolum && o.sonOfset == p.basOfset
                                           && p.baslik.contains(u" (devam)"_s)
                                       ? devamBasligi(o.baslik, p.baslik)
                                       : QString();
            if (!baslik.isEmpty()) {
                o.sonBolum = p.sonBolum;
                o.sonOfset = p.sonOfset;
                o.notlar = p.notlar;
                o.baslik = baslik;
                continue;
            }
        }
        bolumlerPlani << p;
    }
    for (const anytype::PlanBolumu& p : std::as_const(bolumlerPlani)) {
        Satir s;
        s.baslik = p.baslik;
        s.bas = {p.basBolum, p.basOfset};
        s.bit = {p.sonBolum, p.sonOfset};
        s.bolum = p.basBolum;
        s.ham = p.basOfset;
        if (s.ham >= bolumler[s.bolum].metin.size() && p.sonBolum > p.basBolum) {
            ++s.bolum;   // not bölümün tam sonundaydı: sonraki bölümün başı
            s.ham = 0;
        }
        const QString ad = u"%1.%2-%3.%4"_s.arg(p.basBolum).arg(p.basOfset).arg(p.sonBolum).arg(p.sonOfset);
        if (p.tur == anytype::PlanBolumu::Okunmadi) {
            s.tur = u"okunmadi"_s;
            s.kimlik = u"u:"_s + ad;
            l << s;
            continue;
        }
        bos = false;
        s.tur = u"bolum"_s;
        s.kimlik = u"b:"_s + ad;
        s.acik = acikMi(s.bas, s.bit);
        l << s;
        if (s.acik)
            for (int b = p.basBolum; b <= p.sonBolum; ++b) {
                const int bas = b == p.basBolum ? p.basOfset : 0;
                const int son = b == p.sonBolum ? p.sonOfset : int(bolumler[b].metin.size());
                for (const auto& [a, z] : BolumHtml::parcalar(bolumler[b], bas, son)) {
                    Satir m;
                    m.tur = u"metin"_s;
                    m.bolum = b;
                    m.ham = a;
                    m.son = z;
                    m.kimlik = u"m:%1.%2-%3"_s.arg(b).arg(a).arg(z);
                    l << m;
                }
            }
        notSatirlari(l, s.baslik, p.notlar, notlar);
    }
    satirlariUygula(std::move(l));
    if (bos_ != bos)
        bos_ = bos;
    emit satirlarDegisti();
}

// Bölümün notları: art arda gelen aynı sayfanın vurgusuz notları bir grup; sonuna gerekirse devam satırı.
void DefterModeli::notSatirlari(QList<Satir>& l, const QString& bolumBasligi, const QStringList& notlar,
                                const QHash<QString, Isaret>& hepsi)
{
    const auto satirEkle = [&](const Isaret& i, const QString& grup) {
        Satir m;
        m.tur = u"not"_s;
        m.not_ = i.anahtar;
        m.kimlik = u"n:"_s + i.anahtar;
        // Bölüm başlığı notun sözüyle bitiyorsa alıntı yinelenmez. Eklenen kitapta, çapanın çözdüğü aralık (Notlar kartıyla
        // aynı: IsaretlerModeli; ofset kaymış olsa da) seçili metinle örtüşüyorsa (secimOrtusur: Notlar'la aynı kural,
        // boşluklar yok sayılır; k5 dalga 2 Minor 2) söz kopyanın ve Android not kartının kuralıyla (secimGosterimi:
        // hücreler " | "; istemci dalgası m6, k5 dalga denetimi Minor 3).
        m.soz = i.secili.simplified();
        if (kitap_ && kitaplarimKimligi(kitap_->bilgi.kimlik) && i.bolum >= 0 && i.bolum < kitap_->bolumler.size()
            && i.son > i.bas) {
            const Bolum& b = kitap_->bolumler.at(i.bolum);
            const auto ref = CapaCozucu::referans(i.basKonum.value_or(QString()), i.sonKonum.value_or(QString()), i.secili);
            if (const auto a = CapaCozucu::coz(b.metin, i.bas, i.son, i.secili, ref);
                a && secimOrtusur(b, a->bas, a->son, i.secili))
                m.soz = secimGosterimi(b, a->bas, a->son).simplified();
        }
        m.baslik = alintiBasliktaVar(bolumBasligi, i.secili) ? QString() : m.soz;
        m.bolum = i.bolum;
        m.ham = i.bas;
        m.uzunluk = std::max(0, i.son - i.bas);
        m.tarih = tarihMetni(i.olusturma);
        m.grup = grup;
        m.yuva = vurgusuz(i) ? -1 : renkYuvasi(i.renk).value_or(-1);
        m.grupBasi = grup.isEmpty() || l.isEmpty() || l.last().grup != grup;
        m.grupSonu = true;
        if (!m.grupBasi)
            l.last().grupSonu = false;
        l << m;
        sonBilinen_.insert(i.anahtar, i);
        if (!gosterilen_.contains(i.anahtar)) {
            gosterilen_.insert(i.anahtar, notGorunumu(i.anahtar));
            gosterilenOncekiler_.insert(i.anahtar, oncekilerHaritasi(i.anahtar));
        }
    };
    const auto grubu = [&](const Isaret& i) { return grupAdi(i); };
    const auto grubuBitir = [&](const Isaret& son, const QString& grup) {
        if (grup.isEmpty())
            return;
        auto d = devam_.find(grup);
        if (d != devam_.end() && notlar.contains(d->anahtar)) {   // kaydı planda: artık sıradan parça
            devam_.erase(d);
            d = devam_.end();
        }
        if (d == devam_.end())   // Defter kapanırken yazılamamış devam: yazısıyla yerine döner
            for (const QString& k : std::as_const(sahipsizDevamlar_))
                if (const auto t = sonBilinen_.constFind(k); t != sonBilinen_.cend() && !isaret(k) && grubu(*t) == grup) {
                    d = devam_.insert(grup, *t);
                    break;
                }
        const bool yazilan = d != devam_.end() && (duzenlenen_.contains(d->anahtar) || isaret(d->anahtar));   // planı yolda
        if (!yazilan && !(yazilabilir() && (yabanci(son.anahtar) || notGorunumu(son.anahtar).saltOkunur)))
            return;
        const Bolum& b = kitap_->bolumler.at(son.bolum);
        const anytype::NotSayfasi sayfa = anytype::notSayfasi(b, son);
        const int ofset = std::clamp(son.son, sayfa.bas, std::max(sayfa.bas, sayfa.son));
        Isaret t = yeniBolumNotu(b, kimlik_, ofset, b.sayfalar.isEmpty() ? 0 : konum::sayfaSirasi(b, ofset),
                                 std::max(1, int(b.sayfalar.size())), QString(), std::max(saat_(), son.olusturma + 1));
        if (d != devam_.end())
            t.anahtar = d->anahtar;
        devam_.insert(grup, t);
        satirEkle(t, grup);
    };
    std::optional<Isaret> son;
    QString sonGrup;
    for (const QString& n : notlar) {
        const auto it = hepsi.constFind(n);
        if (it == hepsi.cend())
            continue;   // plan kurulurken silindi: yenisi yolda
        const QString grup = grubu(*it);
        if (son && grup != sonGrup)
            grubuBitir(*son, sonGrup);
        satirEkle(*it, grup);
        son = *it;
        sonGrup = grup;
    }
    if (son)
        grubuBitir(*son, sonGrup);
}

// Yeni satır dizisini kimliklere göre en az ekleme/silmeyle uygular: ortak baş ve son yerinde kalır, aradaki satırlardan
// yeni dizide olmayanlar silinir, olmayanlar eklenir. Yer değiştiren satır silinip eklenir (yalnız not başka bölüme
// geçince olur).
void DefterModeli::satirlariUygula(QList<Satir> yeni)
{
    QSet<QString> yeniler;
    for (const Satir& s : std::as_const(yeni))
        yeniler.insert(s.kimlik);
    for (int i = int(satirlar_.size()); i > 0;) {
        int son = i;
        while (i > 0 && !yeniler.contains(satirlar_[i - 1].kimlik))
            --i;
        if (i < son) {
            beginRemoveRows({}, i, son - 1);
            satirlar_.remove(i, son - i);
            endRemoveRows();
        }
        if (i > 0)
            --i;
    }
    for (int i = 0; i < yeni.size();) {
        if (i < satirlar_.size() && satirlar_[i].kimlik == yeni[i].kimlik) {
            if (satirlar_[i] != yeni[i]) {
                satirlar_[i] = yeni[i];
                emit dataChanged(index(i), index(i));
            }
            ++i;
            continue;
        }
        // Ardışık yeni satırlar tek eklemede.
        QSet<QString> eskiler;
        for (qsizetype k = i; k < satirlar_.size(); ++k)
            eskiler.insert(satirlar_[k].kimlik);
        int son = i;
        while (son < yeni.size() && !eskiler.contains(yeni[son].kimlik))
            ++son;
        if (son > i) {
            beginInsertRows({}, i, son - 1);
            satirlar_.insert(i, son - i, Satir());
            for (int k = i; k < son; ++k)
                satirlar_[k] = yeni[k];
            endInsertRows();
            i = son;
            continue;
        }
        // Satır daha aşağıda duruyor: buradaki çıkarılır, kendi sırası gelince eklenir.
        beginRemoveRows({}, i, i);
        satirlar_.remove(i);
        endRemoveRows();
    }
    if (satirlar_.size() > yeni.size()) {
        beginRemoveRows({}, int(yeni.size()), int(satirlar_.size()) - 1);
        satirlar_.resize(yeni.size());
        endRemoveRows();
    }
}

void DefterModeli::acKapa(int satir)
{
    if (satir < 0 || satir >= satirlar_.size() || !kitap_)
        return;
    const Satir s = satirlar_[satir];
    if (s.tur == u"yerimi_baslik"_s)
        yerImleriAcik_ = !yerImleriAcik_;
    else if (s.tur != u"bolum"_s)
        return;
    else if (s.acik)
        acik_.removeIf([&](const std::pair<Konum, Konum>& a) { return a.first < s.bit && s.bas < a.second; });
    else
        acik_ << std::pair{s.bas, s.bit};
    satirlariKur();
}

void DefterModeli::bicimiTazele()
{
    if (!kitap_)
        return;
    const BolumHtml::Ayar a = BolumHtml::gecerliAyar(kitap_->bilgi.bicim);
    if (a == bicim_)
        return;
    bicim_ = a;
    html_.clear();
    for (int i = 0; i < satirlar_.size(); ++i)
        if (satirlar_[i].tur == u"metin"_s)
            emit dataChanged(index(i), index(i), {HtmlRolu});
}

// ---- Notlar ----

std::optional<Isaret> DefterModeli::isaret(const QString& anahtar) const
{
    return isaretler_ ? isaretler_->ozet().isaret(anahtar) : std::nullopt;
}

bool DefterModeli::yazilabilir() const { return !anytype_ || anytype_->kaydediyor(); }

bool DefterModeli::yabanci(const QString& anahtar) const
{
    const QString c = isaretler_ ? isaretler_->ozet().cihazlar.value(anahtar) : QString();
    return !c.isEmpty() && veriler_ && !veriler_->buCihaz.isEmpty() && c != veriler_->buCihaz;
}

bool DefterModeli::devamMi(const QString& anahtar) const
{
    return (std::any_of(devam_.cbegin(), devam_.cend(), [&](const Isaret& i) { return i.anahtar == anahtar; }) && !isaret(anahtar))
           || taslakMi(anahtar);
}

bool DefterModeli::taslakMi(const QString& anahtar) const
{
    if (!taslaklar_.contains(anahtar))
        return false;
    const auto i = isaret(anahtar);
    return !i || !i->notlu();
}

QString DefterModeli::grupAdi(const Isaret& i) const
{
    if (!kitap_ || !vurgusuz(i) || i.bolum < 0 || i.bolum >= kitap_->bolumler.size())
        return {};
    return u"%1.%2"_s.arg(i.bolum).arg(anytype::notSayfasi(kitap_->bolumler.at(i.bolum), i).bas);
}

void DefterModeli::taslaklariTemizle()
{
    for (auto it = taslaklar_.begin(); it != taslaklar_.end();) {
        if (taslakMi(it.key())) {
            ++it;
            continue;
        }
        const QString a = it.key();
        it = taslaklar_.erase(it);
        emit taslakBitti(a, true);
    }
}

QString DefterModeli::notAl(const QVariant& taslak)
{
    if (!hazir_ || !kitap_ || !taslak.canConvert<Isaret>())
        return {};
    const Isaret t = taslak.value<Isaret>();
    if (t.kitap != kimlik_ || t.anahtar.isEmpty() || t.bolum < 0 || t.bolum >= kitap_->bolumler.size())
        return {};
    // Bırakılan taslağın ya da silinen notun satırı plan gelene dek durur: imleç ona konursa satır gidince komşu nota düşerdi.
    const auto yasiyor = [this](const QString& a) { return duzenlenen_.contains(a) || isaret(a) || devamMi(a); };
    if (notaKay(t.anahtar) >= 0 && yasiyor(t.anahtar))
        return t.anahtar;
    // Aynı sayfanın notları tek not gibi akar: grubun son satırı (devam satırı varsa o).
    if (const QString grup = grupAdi(t); !grup.isEmpty()) {
        QString son;
        for (const Satir& r : std::as_const(satirlar_))
            if (r.tur == u"not"_s && r.grup == grup && yasiyor(r.not_))
                son = r.not_;
        if (!son.isEmpty())
            return son;
    }
    if (!taslaklar_.contains(t.anahtar)) {
        taslaklar_.insert(t.anahtar, t);
        sonBilinen_.insert(t.anahtar, t);
        planIste();
    }
    return t.anahtar;
}

void DefterModeli::taslakBirak(const QString& anahtar)
{
    if (!taslakMi(anahtar))
        return;
    if (const auto d = duzenlenen_.constFind(anahtar); d != duzenlenen_.cend() && !duzu(d->metin).trimmed().isEmpty())
        return;
    notGeriAl(anahtar);
    taslaklar_.remove(anahtar);
    emit taslakBitti(anahtar, false);
    planIste();
}

void DefterModeli::taslaklariBirak()
{
    const QStringList l = taslaklar_.keys();
    for (const QString& a : l)
        taslakBirak(a);
}

QString DefterModeli::notYeri(const QString& anahtar) const
{
    std::optional<Isaret> i;
    bool devam = false, taslak = false;
    bekleyenKaydi(anahtar, i, devam, taslak);
    if (!i || !kitap_ || i->bolum < 0 || i->bolum >= kitap_->bolumler.size())
        return {};
    const Bolum& b = kitap_->bolumler.at(i->bolum);
    const int bas = anytype::notSayfasi(b, *i).bas;
    for (const Sayfa& s : b.sayfalar)
        for (const Blok& bl : s.bloklar)
            if (bl.son() > bas)
                return s.no && *s.no > 0 ? u"s. %1"_s.arg(*s.no) : u"Bölüm %1"_s.arg(i->bolum + 1);
    return u"Bölüm %1"_s.arg(i->bolum + 1);
}

QVariantMap DefterModeli::notDurumu(const QString& anahtar) const
{
    if (!isaret(anahtar))
        return {};
    const NotGorunumu g = metniVeKilidi(anahtar);
    return {{u"metin"_s, g.metin}, {u"saltOkunur"_s, g.saltOkunur}};
}

QString DefterModeli::isaretMetni(const QString& anahtar) const
{
    const auto i = isaret(anahtar);
    if (!i)
        return {};
    const QString zaman = zamanMetni(i->guncelleme);
    if (!veriler_)
        return zaman;
    const QString cihaz = isaretler_->ozet().cihazlar.value(anahtar, veriler_->buCihaz);
    // Anytype'taki düzenleme bu cihazın damgasıyla yazılır: yazanı Anytype, zamanı Anytype'taki değişme.
    if (const auto a = veriler_->anytypeYazdi.constFind(anahtar); a != veriler_->anytypeYazdi.cend() && cihaz == veriler_->buCihaz)
        return u"Anytype · "_s + zamanMetni(*a);
    const QString ad = veriler_->cihazlar.value(cihaz);
    return ad.isEmpty() ? zaman : ad + u" · "_s + zaman;
}

DefterModeli::NotGorunumu DefterModeli::notGorunumu(const QString& anahtar) const
{
    NotGorunumu g = metniVeKilidi(anahtar);
    g.isaret = isaretMetni(anahtar);
    g.devam = devamMi(anahtar);
    return g;
}

DefterModeli::NotGorunumu DefterModeli::metniVeKilidi(const QString& anahtar) const
{
    if (const auto d = duzenlenen_.constFind(anahtar); d != duzenlenen_.cend())
        return {d->metin, false};
    return kayitliMetin(anahtar);
}

DefterModeli::NotGorunumu DefterModeli::kayitliMetin(const QString& anahtar) const
{
    const auto i = isaret(anahtar);
    const QString duz = i ? i->notMetni : sonBilinen_.value(anahtar).notMetni;
    if (const auto y = yerel_.constFind(anahtar); y != yerel_.cend() && NotBloklari::ayniMetin(duzu(y->metin), duz))
        return {y->metin, false};
    if (veriler_)
        if (const auto n = veriler_->notlar.constFind(anahtar); n != veriler_->notlar.cend()) {
            if (n->saltOkunur)
                return {NotBloklari::duzdenMetin(duz), true};   // görünüm biçimler: yazı olan işaret kaçışlı
            if (NotBloklari::ayniMetin(duzu(n->metin), duz))
                return {n->metin, false};
        }
    return {NotBloklari::duzdenMetin(duz), false};
}

QVariantList DefterModeli::oncekilerHaritasi(const QString& anahtar) const
{
    // Sayfadaki sürümler (Anytype'tan okunan; Görev 6'nın çakışma sürümleri dahil), sonra henüz Anytype'a gitmemiş olanlar.
    // Aynı metin bir kez.
    QVariantList l;
    if (!veriler_)
        return l;
    // Metin düzenleme biçiminde (notun alanı gibi boyanır, kopyalanınca biçimiyle yapışır).
    QStringList duzler;
    for (const anytype::SurumNotu& s : veriler_->surumler.value(anahtar)) {
        duzler << duzu(s.metin);
        l << QVariantMap{{u"baslik"_s, s.baslik}, {u"metin"_s, s.metin}};
    }
    for (const anytype::OncekiNot& o : veriler_->oncekiler.value(anahtar)) {
        const QString m = duzu(o.metin);
        if (std::any_of(duzler.cbegin(), duzler.cend(), [&](const QString& x) { return NotBloklari::ayniMetin(x, m); }))
            continue;
        l << QVariantMap{{u"baslik"_s, u"Önceki sürüm · %1 · %2"_s.arg(o.ad, zamanMetni(o.zaman))}, {u"metin"_s, o.metin}};
    }
    return l;
}

// Metni, salt okunurluğu ya da eski hâlleri değişen notları bildirir.
void DefterModeli::notlariTazele()
{
    for (int i = 0; i < satirlar_.size(); ++i) {
        const QString& n = satirlar_[i].not_;
        if (n.isEmpty())
            continue;
        const NotGorunumu g = notGorunumu(n);
        const QVariantList o = oncekilerHaritasi(n);
        const bool ayni = gosterilen_.value(n) == g && gosterilenOncekiler_.value(n) == o;
        gosterilen_.insert(n, g);
        gosterilenOncekiler_.insert(n, o);
        if (!ayni) {
            emit dataChanged(index(i), index(i), {DuzenlemeMetniRolu, SaltOkunurRolu, OncekilerRolu, IsaretMetniRolu, DevamRolu});
            if (i > 0)   // devam kayda dönüşünce önceki parça artık kartın sonu değil
                emit dataChanged(index(i - 1), index(i - 1), {ArdindaDevamRolu});
        }
    }
}

// Alan `an`da `onceki`den `yeni`ye geçti.
void DefterModeli::SilmeOncesi::degisti(const QString& onceki, const QString& yeni, qint64 an)
{
    // Alana başka cihazın metni gelmişse baştan; kendi kaydımızın dönüşü (düz metni aynı) değil.
    if (onceki != son && !NotBloklari::ayniMetin(duzu(onceki), duzu(son)))
        *this = {onceki};
    else if (sonAn <= an - YAZIM_MS)
        durdu();
    son = yeni;
    sonAn = an;
}

void DefterModeli::SilmeOncesi::durdu()
{
    if (ortakBoy(duran, son) < son.size() && !bosMu(son)) {   // yalnız kısaltma değil, yazısı var
        sonEkleyen = son;
        if (son.size() >= enUzun.size() || bosMu(enUzun))
            enUzun = son;
    }
    duran = son;
}

std::pair<QString, std::optional<QString>> DefterModeli::SilmeOncesi::geriGelen() const
{
    if (!sonEkleyen)
        return {enUzun, std::nullopt};
    const bool sonuncu = 2 * sonEkleyen->size() >= enUzun.size();
    const QString& gelen = sonuncu ? *sonEkleyen : enUzun;
    const QString& oteki = sonuncu ? enUzun : *sonEkleyen;
    const auto sozler = [](const QString& m) {
        static const QRegularExpression bosluk(u"\\s+"_s);
        const QStringList l = duzu(m).split(bosluk, Qt::SkipEmptyParts);
        return QSet<QString>(l.cbegin(), l.cend());
    };
    return {gelen, sozler(gelen).contains(sozler(oteki)) ? std::nullopt : std::optional(oteki)};
}

void DefterModeli::silmeyiIzle(const QString& anahtar, const QString& onceki, const QString& yeni)
{
    silmeler_.removeIf([&](const std::pair<const QString&, SilmeOncesi&>& s) {   // sorusu bekleyen notunki kalır
        const auto d = duzenlenen_.constFind(s.first);
        return s.first != anahtar && (d == duzenlenen_.cend() || !bosMu(d->metin));
    });
    if (onceki == yeni)
        return;
    auto s = silmeler_.find(anahtar);
    if (s == silmeler_.end())
        s = silmeler_.insert(anahtar, {onceki});
    s->degisti(onceki, yeni, saat_());
}

// Boşaltılmış `d`nin yerine geçecek, silmeden önceki metinli düzenleme (yanında kalan yazılarla). Önceki metin boşsa, not artık
// yoksa ya da yanında yazı yokken kayıt zaten o metinse veya kaydedilmeden başka yerde değiştiyse nullopt: düzenleme bırakılır,
// alan kaydı gösterir. Silerken kaydedildikten sonra başka yerde değiştiyse yazıcı öteki hâli "Önceki sürüm" yapar (§7.9).
std::optional<DefterModeli::Duzenleme> DefterModeli::silinmedenOnce(const QString& anahtar, const Duzenleme& d) const
{
    const auto s = silmeler_.constFind(anahtar);
    if (s == silmeler_.cend() || !bosMu(d.metin))
        return std::nullopt;
    const auto [metin, oteki] = s->geriGelen();
    const auto i = isaret(anahtar);
    const bool dogmadi = d.taban.trimmed().isEmpty();   // ilk yazımı düştü: metin yalnız burada
    if (bosMu(metin) || (!dogmadi && (!i || i->notMetni.trimmed().isEmpty())))
        return std::nullopt;
    Duzenleme y{metin, d.taban, d.yaninda};
    if (oteki)
        ekle(y.yaninda, {*oteki});
    if (y.yaninda.isEmpty() && NotBloklari::ayniMetin(duzu(metin), d.taban)) {
        const QString kayit = kayitliMetin(anahtar).metin;
        if (kayit == metin || !NotBloklari::ayniMetin(duzu(kayit), d.taban))
            return std::nullopt;
    }
    return y;
}

bool DefterModeli::silineniGetir(const QString& anahtar)
{
    const auto d = duzenlenen_.find(anahtar);
    if (d == duzenlenen_.end())
        return false;
    const auto once = silinmedenOnce(anahtar, *d);
    if (once)
        *d = *once;
    return once.has_value();
}

void DefterModeli::bosaltilanlariGetir()
{
    const QStringList hepsi = duzenlenen_.keys();
    for (const QString& a : hepsi)
        silineniGetir(a);
}

void DefterModeli::notYaz(const QString& anahtar, const QString& metin)
{
    if (anahtar.isEmpty())
        return;
    if (devamMi(anahtar) && metin.trimmed().isEmpty()) {   // boş bırakılan devam kayıt olmaz
        if (duzenlenen_.contains(anahtar))
            notGeriAl(anahtar);
        return;
    }
    auto it = duzenlenen_.find(anahtar);
    const NotGorunumu g = metniVeKilidi(anahtar);
    if (it == duzenlenen_.end() && (g.metin == metin || g.saltOkunur))
        return;
    if (g.metin != metin)
        sahiplen(anahtar);
    silmeyiIzle(anahtar, g.metin, metin);
    if (it == duzenlenen_.end()) {
        const auto i = isaret(anahtar);
        it = duzenlenen_.insert(anahtar, {metin, i ? i->notMetni : sonBilinen_.value(anahtar).notMetni});
        if (!yazimSaati_.isActive())
            ilkYazim_.start();
        emit yazimDegisti();
    } else {
        const bool bosMuydu = it->metin.trimmed().isEmpty();
        it->metin = metin;
        if (bosMuydu != metin.trimmed().isEmpty())
            emit yazimDegisti();                     // bekleyenMetin değişti (yayın DefterBekleyenleri'ni de yeniler)
        else
            DefterBekleyenleri::ornek()->yenile();   // boşalan/dolan metin sayıyı değiştirir
    }
    taslagiKoy(anahtar);
    gosterilen_.insert(anahtar, notGorunumu(anahtar));
    if (const int s = notaKay(anahtar); s >= 0)
        emit dataChanged(index(s), index(s), {DuzenlemeMetniRolu});   // alan zaten bunu gösteriyor; bağ da bilsin
    if (!yazimSaati_.isActive())
        ilkYazim_.start();
    yazimSaati_.start(int(std::clamp<qint64>(ENCOK_MS - ilkYazim_.elapsed(), 0, YAZIM_MS)));
}

void DefterModeli::yazimlariBosalt()
{
    yazimSaati_.stop();
    // Soğuk açılış: oturum kararından önce de yazılmaz (karar gelince oturumKarariDegisti yazdırır).
    if (duzenlenen_.isEmpty() || (anytype_ && (!anytype_->kaydediyor() || !anytype_->oturumKarari())))
        return;
    const auto hepsi = duzenlenen_;
    bool degisti = false;
    for (auto it = hepsi.cbegin(); it != hepsi.cend(); ++it) {
        if (duzu(it->metin).trimmed().isEmpty())
            continue;   // silme onayı bekler
        duzenlenen_.remove(it.key());   // karşılaştırma notun bugünkü hâliyle
        if (yaz(it.key(), *it)) {
            degisti = true;
            sahiplen(it.key());
        } else {
            duzenlenen_.insert(it.key(), *it);
        }
    }
    if (degisti)
        emit yazimDegisti();
}

bool DefterModeli::yaz(const QString& anahtar, const Duzenleme& d)
{
    if (!isaretler_ || !veri_ || !veri_->hazir())
        return false;
    if (const auto s = silmeler_.find(anahtar); s != silmeler_.end() && s->son == d.metin)
        s->durdu();   // kaydedilen metin de duran metindir: ara vermeden yazılan yitmesin
    for (const QString& m : d.yaninda)
        yanindaYazilan_.insert(m);
    auto i = isaret(anahtar);
    if (!i) {
        const auto devam = std::find_if(devam_.cbegin(), devam_.cend(), [&](const Isaret& t) { return t.anahtar == anahtar; });
        std::optional<Isaret> taslak;
        if (devam != devam_.cend())
            taslak = *devam;
        else if (const auto t = taslaklar_.constFind(anahtar); t != taslaklar_.cend())
            taslak = *t;   // "Not al": yeri, alıntısı ve anahtarıyla ilk kaydı
        else if (sahipsizDevamlar_.contains(anahtar) && sonBilinen_.contains(anahtar))
            taslak = sonBilinen_.value(anahtar);   // grubu artık yok: yine kendi anahtarıyla, yerinde
        if (!taslak)
            return !yeniNotOlarakYaz(anahtar, d.metin, d.yaninda).isEmpty();
        anytype::DefterYazimi y = eklemeKur(*taslak, d.metin, std::max(saat_(), taslak->olusturma));
        y.yaninda = d.yaninda;
        y.taslak = eskiTaslak_.value(anahtar);
        sonBilinen_.insert(anahtar, y.plan.eklenen.first());
        yerel_.insert(anahtar, {isaretler_->yazimSayaci() + 1, d.metin, d.yaninda, true});
        if (isaretler_->notYaz(y)) {
            sahipsizDevamlar_.remove(anahtar);
            return true;
        }
        yerel_.remove(anahtar);
        return false;
    }
    if (d.yaninda.isEmpty() && notGorunumu(anahtar).metin == d.metin) {
        // Geri alınmış: notun metni zaten bu, taslağa gerek yok.
        veri_->defterTaslagiYaz(anahtar, QString(), eskiTaslak_.value(anahtar), isaretler_->yoldakiNotYazimi(anahtar));
        return true;
    }
    anytype::DefterYazimi y = yazimKur(*i, d.metin, d.taban, saat_());
    y.yaninda = d.yaninda;
    y.taslak = eskiTaslak_.value(anahtar);
    // Sıra, özet yayılmadan önce bilinsin: yayım sırasında gösterilen biçimli metin kalsın.
    yerel_.insert(anahtar, {isaretler_->yazimSayaci() + 1, d.metin, d.yaninda, yerel_.value(anahtar).ekleme});
    if (isaretler_->notYaz(y))
        return true;
    yerel_.remove(anahtar);
    return false;
}

QString DefterModeli::yeniNotOlarakYaz(const QString& eskiAnahtar, const QString& metin, const QStringList& yaninda)
{
    const auto eski = sonBilinen_.constFind(eskiAnahtar);
    if (eski == sonBilinen_.cend())
        return {};
    anytype::DefterYazimi y = yerineKur(*eski, metin, saat_());
    y.taslak = eskiAnahtar;   // eski anahtarın taslağı yeni notun yazımıyla düşer
    y.yaninda = yaninda;
    const Isaret& i = y.plan.eklenen.first();
    yerel_.insert(i.anahtar, {isaretler_->yazimSayaci() + 1, metin, yaninda, true});
    sonBilinen_.insert(i.anahtar, i);
    if (!isaretler_->notYaz(y)) {
        yerel_.remove(i.anahtar);
        sonBilinen_.remove(i.anahtar);
        return {};
    }
    sonBilinen_.remove(eskiAnahtar);
    eskiTaslak_.remove(eskiAnahtar);
    eskiTaslak_.insert(i.anahtar, eskiAnahtar);
    if (duzenlenen_.contains(eskiAnahtar)) {   // yazım yoldayken sürdürülen yazı
        duzenlenen_.insert(i.anahtar, duzenlenen_.take(eskiAnahtar));
        taslagiKoy(i.anahtar);
    }
    if (silmeler_.contains(eskiAnahtar))
        silmeler_.insert(i.anahtar, silmeler_.take(eskiAnahtar));
    emit yenidenEklendi(i.anahtar);
    return i.anahtar;
}

// Yazılan biçimli metin hem işaret özetine hem Defter verisine işlendikten sonra yerelden düşer: biri önce gelirse
// (özet: kaybolanlariKurtar; veri: biçimli hâl) öbürünün gereği kalır.
void DefterModeli::yereliTemizle()
{
    if (!veriler_)
        return;
    const quint64 islenen = std::min(veriler_->sonYazim, isaretler_ ? isaretler_->ozet().sonYazim : veriler_->sonYazim);
    yerel_.removeIf([&](const std::pair<const QString&, YerelMetin&>& y) { return y.second.sira <= islenen; });
}

// Hesap değişti, önceki hesabın verisi silindi (ileri birleşme M-1; KelimeTaslaklari.yukle(…, true) gibi): bekleyen metin,
// "Not al" taslakları ve son bilinen hâller bırakılır; yeni hesaba yazılmaz, kapanışta sayılmaz. Yerel depodaki taslakları
// Depo::hesapVerisiniSil zaten sildi; silmeden önce kuyruğa girmiş taslak yazımını veri iş parçacığı hesap nesliyle düşürür.
void DefterModeli::hesapVerisiSilindi()
{
    yazimSaati_.stop();
    const bool bekleyenVardi = !duzenlenen_.isEmpty();
    duzenlenen_.clear();
    kopya_.clear();
    silmeler_.clear();
    sonBilinen_.clear();
    sahipsizDevamlar_.clear();
    eskiTaslak_.clear();
    yerel_.clear();
    const QStringList taslaklar = taslaklar_.keys();
    taslaklar_.clear();
    for (const QString& a : taslaklar)
        emit taslakBitti(a, false);
    notlariTazele();
    if (hazir_ && !taslaklar.isEmpty())
        planIste();
    if (bekleyenVardi)
        emit yazimDegisti();
}

// Düşen metni kitabı açık her Defter geri alır; ilk dokunulan (yazma, kaydetme, silme, vazgeçme) onun sahibi olur. Ötekilerin
// eski kopyası kalsaydı kapanınca silinen notu geri getirir, yeni metnin üstüne yazardı.
void DefterModeli::sahiplen(const QString& anahtar)
{
    const quint64 yazim = kopya_.take(anahtar);
    if (!yazim)
        return;
    const auto hepsi = canlilar();
    for (DefterModeli* m : hepsi)
        if (m != this && m->kopya_.value(anahtar) == yazim)
            m->kopyayiBirak(anahtar);
}

// Yerel depodaki taslağa dokunmaz: o, sahibinindir.
void DefterModeli::kopyayiBirak(const QString& anahtar)
{
    kopya_.remove(anahtar);
    duzenlenen_.remove(anahtar);
    if (const bool kaydoldu = !taslakMi(anahtar); taslaklar_.remove(anahtar)) {
        emit taslakBitti(anahtar, kaydoldu);
        planIste();
    }
    gosterilen_.insert(anahtar, notGorunumu(anahtar));
    if (const int s = notaKay(anahtar); s >= 0)
        emit dataChanged(index(s), index(s), {DuzenlemeMetniRolu});
    emit yazimDegisti();
}

// Yazım veri iş parçacığında düştü: metin alana (bekleyenlere) döner, yeniden yazılmayı bekler. taslak, json: yerel depodaki
// taslağının anahtarı ve hâli (VeriServisi::defterNotuYazilamadi).
void DefterModeli::yazilamadi(const QString& kitap, const QString& anahtar, const QString& metin, const QString& taban,
                              const QString& taslak, const QString& json, const QStringList& yaninda, quint64 yazim)
{
    if (kitap != kimlik_ || bosMu(metin) || !isaretler_)
        return;
    if (isaretler_->sonNotYazimi(anahtar) > yazim)
        return;   // aynı notun yenisi sırada: onun sonucu geçerli (düşenin tabanını veri iş parçacığı ona geçirir)
    bool ekleme = yerel_.value(anahtar).ekleme;
    // Yazan Defter kapandı, kitap haber gelmeden yeniden açıldı: notu bu model hiç görmedi. Yeri ve kaydının doğmadığı taslağından
    // öğrenilir (eski anahtardaki taslak: silinenin yerine yazılıyordu); yeri olmayan metin nota yazılamaz. Notu özetten gören
    // açık Defter de kaydının doğmadığını oradan öğrenir.
    if (const auto t = taslakCoz(anahtar, json); t && t->second.not_) {
        if (!sonBilinen_.contains(anahtar))
            sonBilinen_.insert(anahtar, *t->second.not_);
        ekleme = ekleme || t->second.devam || (!taslak.isEmpty() && taslak != anahtar);
    }
    if (const auto y = yerel_.constFind(anahtar); y != yerel_.cend() && y->metin == metin)
        yerel_.erase(y);
    const bool surdurulen = duzenlenen_.contains(anahtar);   // kullanıcı o arada yine yazdı: yenisi bekliyor
    if (surdurulen) {
        Duzenleme& d = duzenlenen_[anahtar];
        if (d.taban == duzu(metin))   // tabanı düşen metindi: kaydın gerçek hâline döner
            d.taban = taban;
        ekle(d.yaninda, yaninda);
    } else {
        duzenlenen_.insert(anahtar, {metin, taban, yaninda});
        kopya_.insert(anahtar, yazim);
    }
    // Kaydı hiç doğmadıysa kendi anahtarıyla yine taslaktır. Yazım özetten çıkmadan konur: çıkınca plan hemen başlar, notu
    // bilmeseydi satırı bir plan boyunca kalkardı (yazılan alan yıkılırdı).
    const bool taslakti = taslaklar_.contains(anahtar);
    const bool dogmamis = ekleme && sonBilinen_.contains(anahtar);
    if (dogmamis) {
        Isaret t = sonBilinen_.value(anahtar);
        t.notMetni.clear();
        taslaklar_.insert(anahtar, t);
    }
    isaretler_->yazimDustu(yazim);   // düşen metin kayıtlı sanılmasın
    if (dogmamis && !isaret(anahtar)) {
        sonBilinen_.insert(anahtar, taslaklar_.value(anahtar));
        planIste();
    } else if (dogmamis && !taslakti) {
        taslaklar_.remove(anahtar);   // kaydı varmış
    }
    taslagiKoy(anahtar);   // taslak düşmemişti; o arada atıldıysa yine yazılır
    if (surdurulen)
        return;
    gosterilen_.insert(anahtar, notGorunumu(anahtar));
    if (const int s = notaKay(anahtar); s >= 0)
        emit dataChanged(index(s), index(s), {DuzenlemeMetniRolu});
    emit yazimDegisti();
}

// Yazdığımız not, yazımımız depoya varmadan başka yerde silinmişti (yazıcı silinmiş kaydı diriltmez): metin kaybolmasın.
// Yazımdan sonra bu cihazda silindiyse (Notlar ekranı, okuma sayfası) geri eklenmez.
void DefterModeli::kaybolanlariKurtar()
{
    if (!isaretler_)
        return;
    const quint64 islenen = isaretler_->ozet().sonYazim;
    const auto l = yerel_;
    for (auto it = l.cbegin(); it != l.cend(); ++it)
        if (it->sira <= islenen && !isaret(it.key())) {
            yerel_.remove(it.key());
            if (isaretler_->sonSilme(it.key()) < it->sira)
                yeniNotOlarakYaz(it.key(), it->metin, it->yaninda);
        }
}

void DefterModeli::notSil(const QString& anahtar)
{
    if (!isaretler_ || (anytype_ && !anytype_->kaydediyor()))
        return;
    const auto i = isaret(anahtar);
    const auto d = duzenlenen_.constFind(anahtar);
    // Soru açıkken not başka yerde değişmiş (boş alan gelen yazıyı gizliyordu): silinmez, alan yeni yazıyı gösterir.
    if (i && d != duzenlenen_.cend() && !NotBloklari::ayniMetin(i->notMetni, d->taban)) {
        duzenlenen_.erase(d);
        kopya_.remove(anahtar);
        taslagiKoy(anahtar);
        yerel_.remove(anahtar);
        gosterilen_.insert(anahtar, notGorunumu(anahtar));
        if (const int s = notaKay(anahtar); s >= 0)
            emit dataChanged(index(s), index(s), {DuzenlemeMetniRolu});
        emit yazimDegisti();
        emit silmedenDegisti(anahtar);
        return;
    }
    const QString taban = d != duzenlenen_.cend() ? d->taban : i ? i->notMetni : QString();
    sahiplen(anahtar);
    const bool vardi = duzenlenen_.remove(anahtar);
    silmeler_.remove(anahtar);
    yerel_.remove(anahtar);
    // Silinen notun yoldaki metni korunmaz: yazımı düşse de taslağı kalmaz. Başka Defter'de yazılmamış metni varsa taslak onundur.
    if (veri_ && !DefterBekleyenleri::bekliyor(anahtar))
        veri_->defterTaslagiYaz(anahtar, QString(), eskiTaslak_.value(anahtar));
    if (i) {
        anytype::DefterYazimi y;
        y.anahtar = anahtar;
        y.kitap = i->kitap;
        y.taban = taban;
        Isaret bos = *i;
        if (metinBoyanmaz(i->tur, i->renk)) {
            y.plan.silinen << bos;   // bölüm notu ve "Not al"ın kaydı: görünür vurgusu yok, kayıt gider
        } else {
            bos.notMetni.clear();   // vurgu kalır
            bos.guncelleme = saat_();
            y.plan.guncellenen << bos;
        }
        isaretler_->notYaz(y);
    } else if (taslaklar_.remove(anahtar)) {   // kaydı hiç doğmadı
        emit taslakBitti(anahtar, false);
        planIste();
    }
    if (vardi)
        emit yazimDegisti();
}

DefterModeli::SilmeSonucu DefterModeli::gorulenNotuSil(const QString& anahtar, const QString& gorulen)
{
    // Soru açıkken başka cihaz oturumu devralmış olabilir: neden ayrı söylenir (dal düzeltmesi m3).
    if (anytype_ && !anytype_->kaydediyor())
        return SilmeSonucu::Kaydetmiyor;
    if (!isaretler_)
        return SilmeSonucu::Bulunamadi;
    const auto i = isaret(anahtar);
    if (i && !NotBloklari::ayniMetin(i->notMetni, gorulen)) {
        emit silmedenDegisti(anahtar);   // silme, görülen metne verilmiş karardır (8c M4)
        return SilmeSonucu::Bulunamadi;
    }
    notSil(anahtar);
    return SilmeSonucu::Silindi;
}

void DefterModeli::notGeriAl(const QString& anahtar)
{
    const bool yazilacak = silineniGetir(anahtar);
    silmeler_.remove(anahtar);
    if (!yazilacak && !duzenlenen_.remove(anahtar))
        return;
    sahiplen(anahtar);
    taslagiKoy(anahtar);
    const int i = notaKay(anahtar);
    if (i >= 0) {
        gosterilen_.insert(anahtar, notGorunumu(anahtar));
        emit dataChanged(index(i), index(i), {DuzenlemeMetniRolu});
    }
    emit yazimDegisti();
    if (yazilacak)
        yazimlariBosalt();
}

QString DefterModeli::silmeBekleyen() const
{
    QString ilk;
    int ilkSatir = -1;
    for (auto it = duzenlenen_.cbegin(); it != duzenlenen_.cend(); ++it) {
        if (!bosMu(it->metin))
            continue;
        const int s = notaKay(it.key());
        if (ilk.isEmpty() || (s >= 0 && (ilkSatir < 0 || s < ilkSatir))) {
            ilk = it.key();
            ilkSatir = s;
        }
    }
    return ilk;
}

// ---- Metindeki bağlantılar ----

QVariantMap DefterModeli::kelimeDokunusu(int satir, int harf, const QRectF& sinir) const
{
    if (!kitap_ || satir < 0 || satir >= satirlar_.size() || satirlar_[satir].tur != u"metin"_s)
        return {};
    const Satir& s = satirlar_[satir];
    const Bolum& b = kitap_->bolumler.at(s.bolum);
    const int ham = BolumHtml::metinYeri(b, s.ham, s.son, harf);
    QList<EtkinAralik> anlamlar;
    for (const Sayfa& y : b.sayfalar)
        for (const QList<Blok>* l : {&y.bloklar, &y.dipnotlar})
            for (const Blok& bl : *l)
                if (bl.bas() <= ham && ham < bl.son())
                    bl.herAkis([&](const QList<Parca>& akis) {   // tabloda hücreler (paket v2)
                        for (const Parca& p : akis)
                            if (!p.anlam.isEmpty())
                                anlamlar << EtkinAralik{p.bas, p.son(), EtkinAralik::Anlam, p.anlam};
                    });
    const std::optional<KelimeDokunusu> d = kelam::kelimeDokunusu(b, anlamlar, ham);
    if (!d)
        return {};
    return {{u"kelime"_s, d->kelime}, {u"bolum"_s, s.bolum}, {u"bas"_s, d->bas}, {u"son"_s, d->son}, {u"baglam"_s, d->baglam},
            {u"baglamOfseti"_s, d->baglamOfseti},
            {u"anlam"_s, kitap_->bilgi.bicim == Bicim::Risale ? d->anlam : QString()},
            {u"konumJson"_s, konum::olustur(b, d->bas, konum::sayfaSirasi(b, d->bas), int(b.sayfalar.size()))},
            {u"sinir"_s, sinir}};
}

QVariantMap DefterModeli::dipnot(int satir, int isaretBasi) const
{
    if (!kitap_ || satir < 0 || satir >= satirlar_.size() || satirlar_[satir].tur != u"metin"_s)
        return {};
    const Bolum& b = kitap_->bolumler.at(satirlar_[satir].bolum);
    for (int i = 0; i < b.sayfalar.size(); ++i)
        for (const QList<Blok>* l : {&b.sayfalar[i].bloklar, &b.sayfalar[i].dipnotlar})
            for (const Blok& bl : *l)
                // Tabloda işaret hücrededir (paket v2): parcaBul bütün akışlara bakar.
                if (const Parca* p = bl.parcaBul(
                        [&](const Parca& x) { return x.tur == ParcaTuru::DipnotIsareti && x.bas == isaretBasi; })) {
                    const std::optional<NotMetni> n = notMetni(b, i, p->hedef, p->metin);
                    if (!n)
                        return {};
                    return {{u"numara"_s, n->numara}, {u"html"_s, n->html}, {u"metin"_s, n->duz}};
                }
    return {};
}

} // namespace kelam

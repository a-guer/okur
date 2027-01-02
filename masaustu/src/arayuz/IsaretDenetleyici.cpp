#include "arayuz/IsaretDenetleyici.h"

#include "arayuz/IsaretVekili.h"
#include "arayuz/OkuyucuDenetleyici.h"
#include "cekirdek/anytype/KitapSayfasiPlani.h"
#include "cekirdek/isaret/IsaretPlani.h"
#include "cekirdek/isaret/IsaretRenkleri.h"
#include "cekirdek/konum/CapaCozucu.h"

#include <QClipboard>
#include <QDateTime>
#include <QGuiApplication>
#include <QHash>
#include <QLoggingCategory>

#include <algorithm>

Q_LOGGING_CATEGORY(lcIsaretDenetleyici, "kelam.isaret.denetleyici")

namespace kelam {

IsaretDenetleyici::IsaretDenetleyici(QObject* ebeveyn)
    : IsaretDenetleyici(IsaretVekili::ornek(), [] { return QDateTime::currentMSecsSinceEpoch(); }, ebeveyn)
{
}

IsaretDenetleyici::IsaretDenetleyici(IsaretVekili* vekil, std::function<qint64()> saat, QObject* ebeveyn)
    : QObject(ebeveyn), vekil_(vekil), saat_(std::move(saat))
{
}

IsaretDenetleyici::~IsaretDenetleyici() = default;

void IsaretDenetleyici::setOkuyucu(OkuyucuDenetleyici* okuyucu)
{
    if (okuyucu == okuyucu_)
        return;
    okuyucu_ = okuyucu;
    emit okuyucuDegisti();
}

std::optional<Isaret> IsaretDenetleyici::kayitli(const QString& anahtar) const
{
    if (!vekil_ || !okuyucu_ || anahtar.isEmpty())
        return std::nullopt;
    for (const Isaret& i : vekil_->kitapIsaretleri(okuyucu_->kitap()))
        if (i.anahtar == anahtar)
            return i;
    return std::nullopt;
}

QList<Isaret> IsaretDenetleyici::cozulmusMevcut(int bolum) const
{
    QList<Isaret> sonuc;
    if (!vekil_ || !okuyucu_)
        return sonuc;
    QHash<QString, CozulmusIsaret> cozulmus;
    for (const CozulmusIsaret& c : okuyucu_->cozulmusIsaretler(bolum))
        cozulmus.insert(c.anahtar, c);
    QHash<QString, Isaret> capalanan;
    for (const Isaret& i : okuyucu_->capalananlar(bolum))
        capalanan.insert(i.anahtar, i);
    for (Isaret i : vekil_->kitapIsaretleri(okuyucu_->kitap())) {
        if (i.bolum != bolum || i.tur == TUR_BOLUM)
            continue;
        const auto it = cozulmus.constFind(i.anahtar);
        if (it != cozulmus.cend()) {
            i.bas = it->bas;
            i.son = it->son;
            sonuc << i;
        } else if (capalanan.value(i.anahtar) != i) {
            // Çapalaması sürüyor (az önce yazıldı ya da değişti): saklanan ofsetleriyle. Bu bölümün yüklü metniyle
            // yazıldığından ofsetler geçerlidir; üst üste ikinci işlem onu da kırpar.
            sonuc << i;
        }
        // Çapalanıp çözülemeyen: yok (Android _readerNotes; dokunulmaz).
    }
    return sonuc;
}

void IsaretDenetleyici::vurgula(int yuva)
{
    if (!vekil_ || !okuyucu_)
        return;
    const QVariantMap s = okuyucu_->secim();
    if (s.isEmpty())
        return;
    const int bolum = s.value(QStringLiteral("bolum")).toInt();
    const OkunanBolumP v = okuyucu_->okunanBolum(bolum);
    if (!v)
        return;
    const QString& metin = v->bolum->metin;
    const qint64 simdi = saat_();
    const int bas = s.value(QStringLiteral("bas")).toInt(), son = s.value(QStringLiteral("son")).toInt();
    const QList<Isaret> mevcut = cozulmusMevcut(bolum);
    // P44: notlu vurgu korunur; seçim tümüyle onun içindeyse yeni vurgu olmaz.
    if (korunmayanAraliklar(mevcut, okuyucu_->kitap(), bolum, bas, son, TUR_VURGU).isEmpty()) {
        okuyucu_->secimTemizle();
        emit bildirim(NOTLU_VURGU_KORUNDU);
        return;
    }
    if (yuva < 0) {
        // Kendiliğinden renk (§7.10): yeni vurgunun örttüğü ya da kırptığı vurgular sayfada kalan hâlleriyle sayılır.
        const IsaretPlani kalan = araligiKaldir(mevcut, metin, okuyucu_->kitap(), bolum, bas, son, TUR_VURGU);
        QHash<QString, Isaret> sonra;
        for (const Isaret& i : mevcut)
            sonra.insert(i.anahtar, i);
        for (const Isaret& i : kalan.silinen)
            sonra.remove(i.anahtar);
        for (const Isaret& i : kalan.guncellenen)
            sonra.insert(i.anahtar, i);
        QList<Isaret> l = sonra.values();
        l << kalan.eklenen;   // sağda kalan parçalar (anahtarsız; özgün rengi ve oluşturma anıyla)
        yuva = anytype::vurguRenkYuvasi(*v->bolum, l, bas);
    }
    IsaretPlani plan = araligiDegistir(mevcut, metin, okuyucu_->kitap(), bolum, bas, son, TUR_VURGU,
                                       renkBasvurusu(yuva, TUR_VURGU), simdi);
    planiHazirla(plan, metin, bolum, simdi);
    okuyucu_->secimTemizle();
    vekil_->planUygula(plan);
}

// Defter'de aynı not grubuna düşen kitap sayfası (DefterModeli::grupAdi gibi).
static QString kitapSayfasi(const Bolum& b, const anytype::NotSayfasi& s)
{
    return QStringLiteral("%1.%2").arg(b.sira).arg(s.bas);
}

QVariantMap IsaretDenetleyici::notAl(const QString& anahtar)
{
    if (!okuyucu_)
        return {};
    if (!anahtar.isEmpty()) {
        const std::optional<Isaret> i = kayitli(anahtar);
        if (!i)
            return {};
        return {{QStringLiteral("isaret"), QVariant::fromValue(*i)}, {QStringLiteral("anahtar"), i->anahtar},
                {QStringLiteral("bolum"), i->bolum}, {QStringLiteral("yeni"), false}};
    }
    const QVariantMap s = okuyucu_->secim();
    if (s.isEmpty())
        return {};
    const EkranSayfasi* sayfa = okuyucu_->sayfa(s.value(QStringLiteral("sira")).toInt());
    const OkunanBolumP v = okuyucu_->okunanBolum(s.value(QStringLiteral("bolum")).toInt());
    if (!sayfa || !v)
        return {};
    const Bolum& b = *v->bolum;
    const int bas = s.value(QStringLiteral("bas")).toInt(), son = s.value(QStringLiteral("son")).toInt();
    const int nokta = anytype::cumleSonu(b, son);
    const Isaret i = notAlTaslagi(b, okuyucu_->kitap(), bas, son, nokta, sayfa->basiliSira, sayfa->basiliSayisi, saat_());
    okuyucu_->secimTemizle();
    return {{QStringLiteral("isaret"), QVariant::fromValue(i)}, {QStringLiteral("anahtar"), i.anahtar},
            {QStringLiteral("bolum"), i.bolum}, {QStringLiteral("nokta"), nokta}, {QStringLiteral("yeni"), true},
            {QStringLiteral("sayfa"), kitapSayfasi(b, anytype::notSayfasi(b, i))}};
}

QString IsaretDenetleyici::sayfaKimligi(int sira) const
{
    const OkuyucuDenetleyici::SayfaVerisi v = okuyucu_ ? okuyucu_->sayfaVerisi(sira) : OkuyucuDenetleyici::SayfaVerisi{};
    if (!v)
        return {};
    const Bolum& b = *v.bolum->bolum;
    const auto [bas, son] = okuyucu_->gorunenAralik(sira);
    const auto aralik = anytype::sayfaNotuAraligi(b, bas, son);
    return aralik ? kitapSayfasi(b, anytype::notSayfasi(b, std::max(0, anytype::cumleSonu(b, aralik->second) - 1))) : QString();
}

QVariantMap IsaretDenetleyici::sayfaNotu(int tercih)
{
    if (!vekil_ || !okuyucu_)
        return {};
    const int sol = okuyucu_->sira();
    const bool cift = okuyucu_->ciftSayfa();
    const int ilk = cift && tercih == sol + 1 ? tercih : sol;
    for (const int sira : cift ? QList<int>{ilk, 2 * sol + 1 - ilk} : QList<int>{sol}) {
        const OkuyucuDenetleyici::SayfaVerisi v = okuyucu_->sayfaVerisi(sira);
        if (!v)
            continue;
        const Bolum& b = *v.bolum->bolum;
        const auto [ekranBas, ekranSon] = okuyucu_->gorunenAralik(sira);
        const auto aralik = anytype::sayfaNotuAraligi(b, ekranBas, ekranSon);
        if (!aralik)
            continue;
        const auto [bas, son] = *aralik;
        const int nokta = anytype::cumleSonu(b, son);
        const Isaret i = notAlTaslagi(b, okuyucu_->kitap(), bas, son, nokta, v.sayfa().basiliSira, v.sayfa().basiliSayisi, saat_());
        const anytype::NotSayfasi sayfa = anytype::notSayfasi(b, i);
        const QList<Isaret> kayitlar = vekil_->kitapIsaretleri(okuyucu_->kitap());
        const bool notlu = std::any_of(kayitlar.cbegin(), kayitlar.cend(), [&](const Isaret& k) {
            return k.bolum == b.sira && vurgusuz(k) && !CapaCozucu::bos(k.notMetni) && anytype::notSayfasi(b, k) == sayfa;
        });
        return {{QStringLiteral("isaret"), QVariant::fromValue(i)}, {QStringLiteral("anahtar"), i.anahtar},
                {QStringLiteral("bolum"), i.bolum}, {QStringLiteral("nokta"), nokta}, {QStringLiteral("yeni"), true},
                {QStringLiteral("notlu"), notlu}, {QStringLiteral("sira"), sira},
                {QStringLiteral("sayfa"), kitapSayfasi(b, sayfa)}};
    }
    return {};
}

void IsaretDenetleyici::kopyala()
{
    if (!okuyucu_)
        return;
    // Kopya ayraçlıdır (eklenen kitapta hücre " | ", blok satır sonu; A2 I1); kaydedilen seçim metni değişmez.
    const QString metin = okuyucu_->secim().value(QStringLiteral("kopya")).toString();
    if (metin.isEmpty())
        return;
    QGuiApplication::clipboard()->setText(metin);
}

QVariantMap IsaretDenetleyici::isaret(const QString& anahtar) const
{
    const std::optional<Isaret> i = kayitli(anahtar);
    if (!i)
        return {};
    int bas = i->bas, son = i->son;
    for (const CozulmusIsaret& c : okuyucu_->cozulmusIsaretler(i->bolum))
        if (c.anahtar == anahtar) {
            bas = c.bas;
            son = c.son;
            break;
        }
    return QVariantMap{{QStringLiteral("anahtar"), i->anahtar},
                       {QStringLiteral("tur"), i->tur},
                       {QStringLiteral("yuva"), renkYuvasi(i->renk).value_or(-1)},
                       {QStringLiteral("not"), i->notMetni},
                       {QStringLiteral("secili"), i->secili},
                       {QStringLiteral("bolum"), i->bolum},
                       {QStringLiteral("bas"), bas},
                       {QStringLiteral("son"), son}};
}

void IsaretDenetleyici::renkDegistir(const QString& anahtar, int yuva)
{
    std::optional<Isaret> i = kayitli(anahtar);
    if (!i || i->tur == TUR_BOLUM)
        return;
    const QString renk = renkBasvurusu(yuva, i->tur);
    if (renk == i->renk)
        return;
    i->renk = renk;
    i->guncelleme = saat_();
    IsaretPlani plan;
    plan.guncellenen << *i;   // yerinde: ofsetler, konumlar ve not aynen
    vekil_->planUygula(plan);
}

void IsaretDenetleyici::notYaz(const QString& anahtar, const QString& metin)
{
    std::optional<Isaret> i = kayitli(anahtar);
    if (!i || i->notMetni == metin)
        return;
    IsaretPlani plan;
    if (metinBoyanmaz(i->tur, i->renk) && CapaCozucu::bos(metin)) {
        plan.silinen << *i;   // notsuz "Not al" kaydı ve bölüm notu görünmez: silinir (P38)
    } else {
        i->notMetni = metin;
        i->guncelleme = saat_();
        plan.guncellenen << *i;
    }
    vekil_->planUygula(plan);
}

void IsaretDenetleyici::sil(const QString& anahtar)
{
    const std::optional<Isaret> i = kayitli(anahtar);
    if (!i)
        return;
    IsaretPlani plan;
    std::optional<CozulmusIsaret> c;
    for (const CozulmusIsaret& x : okuyucu_->cozulmusIsaretler(i->bolum))
        if (x.anahtar == anahtar)
            c = x;
    const OkunanBolumP v = okuyucu_->okunanBolum(i->bolum);
    if (i->tur != TUR_BOLUM && c && v) {
        // Android removeAnnotationRange: işaretin (çözülmüş) aralığındaki aynı türden her şey kalkar/kırpılır.
        const qint64 simdi = saat_();
        plan = araligiKaldir(cozulmusMevcut(i->bolum), v->bolum->metin, okuyucu_->kitap(), i->bolum, c->bas, c->son,
                             i->tur, i->anahtar);   // P44: aralıktaki "Not al" notları ve öbür notlu işaretler kalır
        planiHazirla(plan, v->bolum->metin, i->bolum, simdi);
    }
    if (plan.bos())
        plan.silinen << *i;   // bölüm notu (aralığı boş) ya da çizilmeyen işaret: yalnız kendisi
    vekil_->planUygula(plan);
}

void IsaretDenetleyici::yerImiDegistir()
{
    if (!vekil_ || !okuyucu_ || okuyucu_->kitap().isEmpty())
        return;
    const QString var = okuyucu_->yerImi();
    if (!var.isEmpty()) {
        vekil_->yerImiSil(var);
        emit bildirim(QStringLiteral("Yer imi kaldırıldı"));
        return;
    }
    const OkunanBolumP v = okuyucu_->okunanBolum(okuyucu_->bolum());
    const EkranSayfasi* sayfa = okuyucu_->sayfa(okuyucu_->sira());
    if (!v || !sayfa) {
        qCWarning(lcIsaretDenetleyici) << "Gösterilen sayfa yok; yer imi eklenmedi.";
        return;
    }
    vekil_->yerImiYaz(yeniYerImi(*v->bolum, okuyucu_->kitap(), okuyucu_->konumHami(), sayfa->basiliSira,
                                 sayfa->basiliSayisi, saat_()));
    emit bildirim(QStringLiteral("Yer imi eklendi"));
}

void IsaretDenetleyici::yerImiSil(const QString& anahtar)
{
    if (!vekil_ || !okuyucu_ || anahtar.isEmpty())
        return;
    const QList<YerImi> l = vekil_->kitapYerImleri(okuyucu_->kitap());
    if (std::none_of(l.cbegin(), l.cend(), [&](const YerImi& y) { return y.anahtar == anahtar; }))
        return;
    vekil_->yerImiSil(anahtar);
    emit bildirim(QStringLiteral("Yer imi kaldırıldı"));
}

QStringList IsaretDenetleyici::palet() const
{
    return VARSAYILAN_PALET;
}

} // namespace kelam

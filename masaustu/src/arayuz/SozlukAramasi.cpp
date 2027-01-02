#include "arayuz/SozlukAramasi.h"

#include "arayuz/SozlukVekili.h"

#include <QVariantMap>

namespace kelam {

SozlukAramasi::SozlukAramasi(QObject* ebeveyn) : SozlukAramasi(SozlukVekili::ornek(), ebeveyn) {}

SozlukAramasi::SozlukAramasi(SozlukVekili* vekil, QObject* ebeveyn) : QObject(ebeveyn), vekil_(vekil)
{
    Q_ASSERT(vekil);
    bekle_.setSingleShot(true);
    bekle_.setInterval(BEKLEME_MS);
    connect(&bekle_, &QTimer::timeout, this, &SozlukAramasi::sor);
    connect(vekil, &SozlukVekili::onerilerGeldi, this, &SozlukAramasi::geldi);
    connect(vekil, &SozlukVekili::agDurumuDegisti, this, [this] {
        if (durum_ != QLatin1String("bos"))
            yenidenDene();
    });
}

void SozlukAramasi::setMetin(const QString& metin)
{
    if (metin == metin_)
        return;
    const bool ayni = metin.trimmed() == metin_.trimmed();   // yalnız boşluk: aynı arama
    metin_ = metin;
    emit metinDegisti();
    if (ayni)
        return;
    istek_ = 0;
    if (metin.trimmed().size() < EN_AZ) {
        bekle_.stop();
        durumYap(QStringLiteral("bos"), {});
        return;
    }
    bekle_.start();
    durumYap(QStringLiteral("araniyor"), sonuclar_);
}

void SozlukAramasi::yenidenDene()
{
    if (metin_.trimmed().size() < EN_AZ)
        return;
    bekle_.stop();
    durumYap(QStringLiteral("araniyor"), sonuclar_);
    sor();
}

void SozlukAramasi::sor()
{
    // Sınırı aşan yazının başı sorulur: "yok" ancak sunucu cevap verince denir (sözlük kapalıyken ve ulaşılamayınca kendi iletisi).
    if (vekil_)
        istek_ = vekil_->oneri(metin_.trimmed().left(EN_UZUN));
}

void SozlukAramasi::geldi(quint64 istek, CevapTuru tur, const QList<Oneri>& oneriler)
{
    if (istek == 0 || istek != istek_)
        return;
    istek_ = 0;
    if (tur != CevapTuru::Tamam) {
        durumYap(QStringLiteral("hata"), {});
        return;
    }
    QVariantList l;
    const bool uzun = metin_.trimmed().size() > EN_UZUN;   // bu kadar uzun başlık yoktur; gelenler yalnız başına uyar
    for (const Oneri& o : uzun ? QList<Oneri>() : oneriler)
        l << QVariantMap{{QStringLiteral("site"), o.kaynak}, {QStringLiteral("id"), o.id}, {QStringLiteral("baslik"), o.baslik}};
    durumYap(l.isEmpty() ? QStringLiteral("yok") : QStringLiteral("hazir"), l);
}

void SozlukAramasi::durumYap(const QString& durum, const QVariantList& sonuclar)
{
    if (durum == durum_ && sonuclar == sonuclar_)
        return;
    durum_ = durum;
    sonuclar_ = sonuclar;
    emit degisti();
}

bool SozlukAramasi::kapali() const
{
    return durum_ == QLatin1String("hata") && vekil_ && vekil_->agKapali();
}

QString SozlukAramasi::ileti() const
{
    if (durum_ == QLatin1String("araniyor"))
        return QStringLiteral("Aranıyor…");
    if (durum_ == QLatin1String("yok"))
        return QStringLiteral("Sözlükte bu harflerle başlayan madde yok.");
    if (durum_ != QLatin1String("hata"))
        return {};
    if (kapali())
        return QStringLiteral("Sözlük kapalı: yazdığın harfler sözlük sunucusuna gönderilmiyor.");
    if (vekil_ && vekil_->onayBekliyor())
        return QStringLiteral("Sözlük bildirimi yanıtlanınca aranır; yazdığın harfler henüz gönderilmedi.");
    return QStringLiteral("Sözlüğe ulaşılamadı.");
}

} // namespace kelam

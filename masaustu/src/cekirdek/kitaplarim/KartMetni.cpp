#include "cekirdek/kitaplarim/KartMetni.h"

#include "cekirdek/kitaplarim/KitapMetinleri.h"
#include "cekirdek/kitaplarim/YalnizBuradaMetinleri.h"

#include <cmath>

namespace kelam {

namespace {

bool pdfMi(const KitaplarimOgesi& o) { return o.kayit.kaynakBicimi.compare(u"pdf", Qt::CaseInsensitive) == 0; }

bool pdfIndirmeHatasi(const KitaplarimOgesi& o)
{
    return pdfMi(o) && o.kayit.durum != u"hata" && o.yerelDurum == u"hata" && !o.yerelHata.isEmpty();
}

} // namespace

QString kartMetni(const KitaplarimOgesi& o)
{
    namespace M = KitapMetinleri;
    const KitaplarimKaydi& k = o.kayit;
    const bool pdf = pdfMi(o);
    if (k.yalnizBurada)
        return o.yerelDurum == u"guncelle" && !o.kopyaVar ? M::GUNCELLE : YalnizBuradaMetinleri::KART;
    if (k.durum == u"hata")
        return pdf && !k.hata.trimmed().isEmpty() ? k.hata : M::DONUSTURULEMEDI;
    if (pdf && o.yerelDurum == u"guncelle")
        return M::GUNCELLE;
    if (pdfIndirmeHatasi(o))
        return o.yerelHata == u"yer_yok" ? M::YER_KALMADI : M::INDIRILEMEDI;
    if (pdf && k.durum == u"donusturuluyor")
        return k.pdf && k.pdf->sayfa > 0 ? M::DONUSTURULUYOR_SAYFA.arg(k.pdf->biten).arg(k.pdf->sayfa)
                                         : M::DONUSTURULUYOR;
    if (pdf && k.durum == u"duraklatildi")
        return M::DURAKLADI;
    if (k.durum != u"hazir")
        return M::DONUSTURULUYOR;
    if (o.yerelDurum == u"hazir" || o.yerelDurum == u"denetleniyor") {
        // A3-43, A3-45: taranmış PDF kartta her zaman söylenir (kontrol sayısının önünde), tek satıra sığan kısa
        // metinle; tamamı kartAciklamasi'nda.
        if (pdf && k.denetim.taranmis)
            return M::PDF_TARANMIS_KART;
        return pdf && k.denetim.kontrol > 0 ? M::KONTROL_SAYISI.arg(k.denetim.kontrol) : QString();
    }
    if (o.yerelDurum == u"indiriliyor") {
        const double oran = std::isnan(o.oran) ? 0.0 : std::clamp(o.oran, 0.0, 1.0);
        return M::INDIRILIYOR_ONEK + QString::number(int(std::floor(oran * 100.0 + 1e-9)));
    }
    if (o.yerelDurum == u"guncelle")
        return M::GUNCELLE;
    return M::INDIRILECEK;   // "yok" ya da başarısız indirme (sonraki eşitlemede yeniden denenir)
}

QString kartAciklamasi(const KitaplarimOgesi& o)
{
    const QString metin = kartMetni(o);
    if (metin == YalnizBuradaMetinleri::KART)
        return YalnizBuradaMetinleri::ACIKLAMA;
    return metin == KitapMetinleri::PDF_TARANMIS_KART ? KitapMetinleri::PDF_TARANMIS : metin;
}

bool kartHatali(const KitaplarimOgesi& o)
{
    return !o.kayit.yalnizBurada && (o.kayit.durum == u"hata" || pdfIndirmeHatasi(o));
}

bool kitapAcilir(const KitaplarimOgesi& o)
{
    const bool kopya = o.yerelDurum == u"hazir"
                       || ((o.yerelDurum == u"hata" || o.yerelDurum == u"guncelle") && o.kopyaVar);
    return kopya && (o.kayit.yalnizBurada || pdfMi(o) || o.kayit.durum == u"hazir");
}

bool raftaGosterilir(const KitaplarimOgesi& o)
{
    return !o.kayit.yalnizBurada || o.kopyaVar || o.yerelDurum == u"hazir" || o.yerelDurum == u"denetleniyor"
           || o.yerelDurum == u"guncelle";
}

} // namespace kelam

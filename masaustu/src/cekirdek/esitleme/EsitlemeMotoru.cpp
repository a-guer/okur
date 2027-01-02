#include "cekirdek/esitleme/EsitlemeMotoru.h"

#include "cekirdek/anytype/DefterKaydi.h"
#include "cekirdek/anytype/HesapBagi.h"
#include "cekirdek/anytype/NotBloklari.h"
#include "cekirdek/esitleme/Paket.h"
#include "cekirdek/isaret/IsaretBelgeleri.h"
#include "cekirdek/isaret/IsaretYazici.h"
#include "cekirdek/okuma/KitapDurumu.h"
#include "cekirdek/okuma/OkunanBolumler.h"
#include "cekirdek/okuma/Yazicilar.h"
#include "cekirdek/orman/OrmanGunleri.h"
#include "cekirdek/sozluk/SozlukBelgeleri.h"

#include <QJsonDocument>
#include <QLoggingCategory>

#include <algorithm>
#include <QRegularExpression>
#include <QSet>

Q_LOGGING_CATEGORY(lcEsitleme, "kelam.esitleme")

namespace kelam {

namespace D = esitleme_durum;

namespace {
const QString KITAP = QStringLiteral("kitap");
const QString KITAPLARIM = QStringLiteral("kitaplarim");
const QString KITAP_KASASI = QStringLiteral("kitaplarim.");   // saklananTaban ile

// Tek değişikliği hedefleyen (index'li) ret kodları: o değişiklik düşer, paketin kalanı yeniden gönderilir.
bool tekDegisiklikHatasi(const SunucuHatasi& h)
{
    return (h.durum == 400 || h.durum == 413)
           && (h.kod.startsWith(u"bad_") || h.kod == u"too_large" || h.kod == u"hlc_future");
}
} // namespace

struct EsitlemeMotoru::Dongu {
    EsitlemeSunucusu& sunucu;
    QSet<QString> denenenBloblar;   // bu döngüde indirilmeye çalışılanlar
    bool epochDegisti = false;
};

struct EsitlemeMotoru::Hazir {
    GidenDegisiklik degisiklik;
    QString gidenHlc;   // okunduğu andaki giden HLC'si: yalnız o değişmediyse giden satırı silinir
};

namespace {
// Kullanıcının yazdığı kayıtlar (hesap değişimi sorusu bunları sayar).
const QStringList& notAlanlari()
{
    static const QStringList l{isaret_ns::NOT, isaret_ns::YER_IMI, sozluk_ns::NOT};
    return l;
}
} // namespace

EsitlemeMotoru::EsitlemeMotoru(Depo& depo, Hlc& hlc, BlobDeposu& bloblar, std::function<qint64()> saat)
    : depo_(depo), hlc_(hlc), bloblar_(bloblar), saat_(std::move(saat))
{
}

// ---- döngü ----

DonguSonucu EsitlemeMotoru::dongu(EsitlemeSunucusu& sunucu)
{
    DonguSonucu sonuc = DonguSonucu::Tekrar;
    try {
        if (depo_.durum(D::ONAY).value_or(QString()) != u"1")
            return DonguSonucu::Atlandi;
        if (depo_.durum(D::KAPANIYOR).value_or(QString()) == u"1") {
            // Yarım kalmış kapanış: onay hiçbir yoldan kendiliğinden yenilenmez; yalnız onayVer kaldırır.
            depo_.durumYaz(D::ONAY, QStringLiteral("0"));
            return DonguSonucu::Kapandi;
        }
        if (const auto t = depo_.durum(D::DESTEKLENMIYOR)) {
            const qint64 fark = saat_() - t->toLongLong();
            if (fark >= 0 && fark < GUN_MS)
                return DonguSonucu::Desteklenmiyor;
        }
        sonuc = calistir(sunucu, false);
    } catch (const DepoHatasi& h) {
        qCWarning(lcEsitleme) << "Eşitleme durumu okunamadı:" << h.what();
        return DonguSonucu::Tekrar;
    }
    try {
        // Yalnız büyütülür (A2-32 N2): Anytype iş parçacığının sakladığı daha büyük damga küçülmez.
        depo_.durumBuyut(D::HLC_SON, hlc_.son());   // yalnız büyür, koşullu tek ifade
    } catch (const DepoHatasi& h) {
        qCWarning(lcEsitleme) << "hlc.son saklanamadı:" << h.what();
    }
    return sonuc;
}

DonguSonucu EsitlemeMotoru::calistir(EsitlemeSunucusu& sunucu, bool onayYenilendi)
{
    try {
        Dongu d{sunucu, {}, false};
        donguIc(d);
        depo_.durumYaz(D::SON, QString::number(saat_()));
        depo_.durumSil(D::DESTEKLENMIYOR);
        depo_.durumSil(D::ALAN_DOLDU);
        return DonguSonucu::Tamam;
    } catch (const SunucuHatasi& h) {
        try {
            return hataEsle(h, sunucu, onayYenilendi);
        } catch (const SunucuHatasi& h2) {
            // Onay yenilenirken /v1/inbox ya da /v1/sync/consent 401: cihaz sunucuda kaldırılmış.
            return h2.durum == 401 ? DonguSonucu::KimlikReddedildi : DonguSonucu::Tekrar;
        } catch (const AgHatasi&) {
            return DonguSonucu::Tekrar;
        } catch (const DepoHatasi& h2) {
            qCWarning(lcEsitleme) << "Eşitleme hatası işlenirken depo hatası:" << h2.what();
            return DonguSonucu::Tekrar;
        }
    } catch (const AgHatasi&) {
        return DonguSonucu::Tekrar;
    } catch (const DepoHatasi& h) {
        qCWarning(lcEsitleme) << "Eşitleme depo hatası; sonra yeniden denenecek:" << h.what();
        return DonguSonucu::Tekrar;
    }
}

void EsitlemeMotoru::donguIc(Dongu& d)
{
    // Ruling 5b: her döngüde önce çekilir; yerel bekleyen `kitap` yazımı uzak isFavorite/rafta ile birleşir,
    // push eski değerleri sunucuya taşımaz.
    const bool imlecVardi = depo_.durum(D::IMLEC).has_value();
    // A2-49: sahibi dönmüş, sunucuda olduğu bilinen kayıtların kararı bu baştan çekmenindir. Görülenler yalnız bellekte
    // işaretlenir: çekme yarıda kalırsa karar da yoktur, sonraki yine baştandır.
    QSet<QPair<QString, QString>> gorulmeyen;
    // A2-51: sunucudaki sürümü buradakinden eski olanlar (yedekten dönmüş ya da sıfırlanıp eski bir cihazdan dolmuş sunucu).
    QHash<QPair<QString, QString>, UzakKayit> eskiKalan;
    if (!imlecVardi) {
        saklananlariGeriKoy();   // açılışta konamadıysa: karar depodaki kayda verilir
        gorulmeyen = kararBekleyenler();
    }
    qint64 sonImlec = 0;
    QSet<QString> gorulenKitaplarim;   // baştan çekmede sunucunun verdiği `kitaplarim` anahtarları
    const int alinan = [&] {
        int n = 0;
        qint64 since = imlecVardi ? depo_.durum(D::IMLEC)->toLongLong() : 0;
        while (true) {
            const CekYaniti sayfa = d.sunucu.cek(since, SAYFA_SINIRI);
            if (epochGozle(d, sayfa.epoch))
                return n;
            bloblariIndir(d, sayfa.degisiklikler);
            // Sözlük önceliği: ebeveyn sözcük aynı sayfadaki bakış/notlarından önce (Android sortedWith(oncelik, seq)).
            QList<UzakKayit> sirali = sayfa.degisiklikler;
            std::stable_sort(sirali.begin(), sirali.end(), [](const UzakKayit& a, const UzakKayit& b) {
                const int oa = sozlukOnceligi(a.ns), ob = sozlukOnceligi(b.ns);
                return oa != ob ? oa < ob : a.seq < b.seq;
            });
            QList<std::pair<QString, QString>> uygulananlar;
            int bozuk = 0;
            const bool tamam = depo_.islem([&] {
                // Baştan çekme: sıraları yalnız bu çekmede görülen kayıtlar alır; eskiden kalan sıra kanıt değildir.
                if (!imlecVardi && since == 0)
                    depo_.siralariSifirla();
                for (const UzakKayit& k : sirali) {
                    const QPair<QString, QString> a{k.ns, k.key};
                    if (eskiSurumMu(k)) {   // buradakini ezmez
                        if (imlecVardi)
                            eskisiniKarsila(k, uygulananlar);   // imleç bu işlemde ilerler: kayıt bir daha gelmez
                        else
                            eskiKalan.insert(a, k);   // çekmenin sonuna kalır
                        continue;
                    }
                    if (!kayitUygula(k, uygulananlar)) {
                        ++bozuk;
                        continue;
                    }
                    gorulmeyen.remove(a);   // canlı ya da mezar: görüldü
                    eskiKalan.remove(a);    // önceki sayfadaki eski sürümün yenisi geldi
                }
                if (!imlecVardi)
                    for (const UzakKayit& k : sirali)
                        if (k.ns == KITAPLARIM)
                            gorulenKitaplarim.insert(k.key);
                // İlk eşitlemede imleç ancak sonunda, dökümle aynı işlemde yazılır: arada çöküş ya da hata olursa
                // imleç yoktur, sonraki döngü baştan çeker ve (boşsa) döker. Sayfalar yeniden uygulanabilir.
                if (imlecVardi)
                    depo_.durumYaz(D::IMLEC, QString::number(sayfa.next));
            });
            if (!tamam)
                throw DepoHatasi("Eşitleme sayfası uygulanamadı");
            if (bozuk > 0)
                dusenArtir(bozuk);
            bildir(uygulananlar);
            n += int(sayfa.degisiklikler.size());
            sonImlec = sayfa.next;
            if (!sayfa.more)
                return n;
            if (sayfa.next <= since) {
                // "Devamı var" deyip ilerlemeyen yanıt: baştan çekme bitmiş sayılmaz (eksik listeden sonuç çıkmaz).
                if (!imlecVardi)
                    throw AgHatasi("Eşitleme sayfası ilerlemiyor");
                return n;
            }
            since = sayfa.next;
        }
    }();
    if (d.epochDegisti)
        return;
    if (!imlecVardi) {
        // `kitaplarim`ı yalnız sunucu yazar; onay geri çekilince ya da sunucu yedekten dönünce kaydı mezarsız yok olur.
        // Cihazdaki paket son kopya olabilir: baştan çekmede gelmeyen kayıt silinmez, işaretlenir. Yalnız mezar siler
        // (eldeki kayıttan eskiyse o da işaretler: kayitUygula).
        QList<std::pair<QString, QString>> uygulananlar;
        const bool tamam = depo_.islem([&] {
            for (const Kayit& k : depo_.kayitlar(KITAPLARIM)) {
                const QString isaret = D::YALNIZ_BURADA_ONEKI + k.key;
                if (k.silindi || gorulenKitaplarim.contains(k.key) || depo_.durum(isaret))
                    continue;
                depo_.durumYaz(isaret, QStringLiteral("1"));
                uygulananlar.append({KITAPLARIM, k.key});
            }
            if (alinan == 0)
                dok();   // boş sunucu: K8
            gorulmeyenleriKuyrugaAl(gorulmeyen);
            for (const UzakKayit& k : std::as_const(eskiKalan))
                eskisiniKarsila(k, uygulananlar);
            depo_.durumYaz(D::KAYIT_KANITSIZ, QStringLiteral("0"));   // bundan sonra kanıt kayıt kayıt
            depo_.durumYaz(D::IMLEC, QString::number(sonImlec));
            depo_.durumYaz(D::ILK_CEKME, QStringLiteral("1"));
        });
        if (!tamam)
            throw DepoHatasi("İlk eşitleme dökümü ve imleç yazılamadı");
        bildir(uygulananlar);
    } else if (!depo_.durum(D::ILK_CEKME)) {
        // Onay yerelde kapanıp (Çıkış/401) yeniden açıldı: imleçten bugüne çekme bitti, sunucunun hâli biliniyor.
        depo_.durumYaz(D::ILK_CEKME, QStringLiteral("1"));
    }
    oturumdaCekildi_ = true;
    // Ertelenen açılış denetimi (notIsaretiniKur): çekme gönderilmiş notların sırasını getirdi, bu döngünün gönderimi
    // daha başlamadı (yeni notlar kuyrukta, sayılmaz).
    if (notIsaretiBekliyor_)
        notIsaretiDenetimi();
    gonder(d);
}

DonguSonucu EsitlemeMotoru::hataEsle(const SunucuHatasi& h, EsitlemeSunucusu& sunucu, bool onayYenilendi)
{
    if (h.durum == 404) {
        depo_.durumYaz(D::DESTEKLENMIYOR, QString::number(saat_()));
        return DonguSonucu::Desteklenmiyor;
    }
    if (h.durum == 401)
        return DonguSonucu::KimlikReddedildi;
    if (h.durum == 403 && h.kod == u"sync_consent_required") {
        if (depo_.durum(D::KAPANIYOR).value_or(QString()) == u"1")
            return DonguSonucu::Kapandi;
        const HesapDurumu hesap = sunucu.hesapDurumu();
        if (hesap.epoch <= 0) {
            // Epoch bilinmiyor (eski /v1/inbox ya da bozuk yanıt): değişiklik sayılmaz, onay da yenilenmez.
            qCWarning(lcEsitleme) << "Hesap epoch'u bilinmiyor; eşitleme sonra yeniden denenecek";
            return DonguSonucu::Tekrar;
        }
        const std::optional<QString> kayitli = depo_.durum(D::EPOCH);
        if (kayitli && kayitli->toLongLong() != hesap.epoch) {
            // Onay başka bir cihazda geri alındı (sunucu verisi silindi): bu cihazda da kapanır.
            return kapat(true) ? DonguSonucu::Kapandi : DonguSonucu::Tekrar;
        }
        if (onayYenilendi)
            return DonguSonucu::Tekrar;
        // Aynı epoch (ya da hiç kaydedilmemiş): sunucu bu cihazın onayını başka bir yoldan unutmuş; sessizce yenile.
        Dongu d{sunucu, {}, false};
        epochGozle(d, sunucu.onay(true));
        return calistir(sunucu, true);
    }
    if (h.kod == u"sync_quota") {
        qCWarning(lcEsitleme) << "Eşitleme alanı doldu (sync_quota); eşitleme duraklıyor";
        depo_.durumYaz(D::ALAN_DOLDU, QString::number(saat_()));
        return DonguSonucu::AlanDoldu;
    }
    qCWarning(lcEsitleme).noquote() << "Eşitleme sunucu hatası:" << h.durum << h.kod;
    return DonguSonucu::Tekrar;
}

// ---- pull ----

bool EsitlemeMotoru::kayitUygula(const UzakKayit& k, QList<std::pair<QString, QString>>& uygulananlar, bool kazanan)
{
    if ((!k.silindi && !k.doc) || !Hlc::desen().match(k.hlc).hasMatch() || k.ns.isEmpty() || k.key.isEmpty()) {
        qCWarning(lcEsitleme).noquote() << "Bozuk uzak kayıt düşürüldü (ns=" + k.ns + ")";
        return false;
    }
    hlc_.gozlem(k.hlc);
    bool uygulandi = false;
    const bool tamam = depo_.islem([&] {
        if (sozlukAdAlani(k.ns)) {
            const bool yerelBekliyor = !kazanan && depo_.gidenHlc(k.ns, k.key).has_value();
            const SozlukSonucu sonuc = sozluk_.uygula(k, yerelBekliyor);
            if (sonuc == SozlukSonucu::GeriGonder) {
                // Birleşik belge uzaktakinden farklı: taze HLC'yle gönderilmek üzere işaretlenir (tazeIsaretle).
                const std::optional<Kayit> birlesik = depo_.kayit(k.ns, k.key);
                if (birlesik && !birlesik->silindi && birlesik->doc)
                    depo_.yerelYaz(k.ns, k.key, *birlesik->doc, hlc_.damga());
            }
            uygulandi = sonuc != SozlukSonucu::Yoksay;
            return;
        }
        if (k.ns == orman_ns::ORMAN_GUNU) {
            uygulandi = ormanGunuUygula(k);
            return;
        }
        if (k.ns == KITAP) {
            const std::optional<QString> bekleyen = depo_.gidenHlc(KITAP, k.key);
            const std::optional<Kayit> yerel = depo_.kayit(KITAP, k.key);
            if (bekleyen && yerel && !yerel->silindi && yerel->doc && yerel->hlc > k.hlc) {
                const QJsonObject uzak = k.silindi ? KitapDurumu::belgeden(k.key, {}, true).belge() : *k.doc;
                const QString tabanAnahtari = KitapYazici::SON_OKUMA_TABANI + k.key;
                const std::optional<QString> taban = depo_.durum(tabanAnahtari);
                QJsonObject birlesik;
                if (taban && k.hlc > *taban) {
                    // Bekleyen yazım yalnız son okuma (sayfa değişmeden kapanış) ve uzak kayıt onun üstüne yazıldığı
                    // kayıttan yeni: konum/ilerleme dahil uzak kazanır, lastReadTime ikisinin büyüğü (inceleme 1).
                    birlesik = uzak;
                    const qint64 son = std::max(yerel->doc->value(u"lastReadTime").toInteger(),
                                                uzak.value(u"lastReadTime").toInteger());
                    birlesik.insert(QStringLiteral("lastReadTime"), son);
                    depo_.durumYaz(tabanAnahtari, k.hlc);   // bekleyen son okuma artık bu kaydın üstünde
                } else {
                    // K7: konum yerelden (gerçek, daha yeni), isFavorite/rafta uzaktan.
                    birlesik = kitapBirlestir(*yerel->doc, uzak);
                }
                depo_.yerelYaz(KITAP, k.key, birlesik, yerel->hlc);
                uygulandi = true;
                return;
            }
        }
        if (k.ns == okunan_bolum::NS && !k.silindi && k.doc) {
            // HLC-LWW'ye ek: ilk = en küçük, son = en büyük. Hangi tarafın HLC'si kazanırsa kazansın birleşik belge
            // saklanır; uzaktakinden farklıysa taze HLC'yle geri gönderilir (sözlükteki GERI_GONDER gibi).
            const std::optional<Kayit> yerel = depo_.kayit(k.ns, k.key);
            if (yerel && !yerel->silindi && yerel->doc) {
                const QJsonObject birlesik = okunanBolumBirlestir(*yerel->doc, *k.doc);
                depo_.uzaktanUygula(Kayit{k.ns, k.key, k.doc, k.hlc, false, k.seq});
                const std::optional<Kayit> simdi = depo_.kayit(k.ns, k.key);
                if (!simdi || simdi->silindi || !simdi->doc || *simdi->doc != birlesik)
                    depo_.yerelYaz(k.ns, k.key, birlesik, hlc_.damga());
                const std::optional<Kayit> son = depo_.kayit(k.ns, k.key);
                uygulandi = !son || !son->doc || *son->doc != *yerel->doc;
                return;
            }
        }
        if (k.ns == KITAPLARIM) {
            const QString isaret = D::YALNIZ_BURADA_ONEKI + k.key;
            const std::optional<Kayit> yerel = k.silindi ? depo_.kayit(k.ns, k.key) : std::nullopt;
            if (yerel && !yerel->silindi && k.hlc < yerel->hlc) {
                // Mezar eldeki kayıttan eski: sunucu, kitabın silinip yeniden eklenmesinden önceki yedeğe döndü. Sonradan
                // silinen kitabın mezarı hep daha yenidir (sunucu_hlc). Silinmez, sunucuda yok sayılır.
                uygulandi = !depo_.durum(isaret);
                depo_.durumYaz(isaret, QStringLiteral("1"));
                return;
            }
            depo_.durumSil(isaret);   // sunucuda var (ya da gerçekten silindi)
        }
        bool saklandi = false;
        const std::optional<QJsonObject> birlesik =
            k.ns == isaret_ns::NOT ? bekleyenNotuKoru(k, saklandi) : std::nullopt;
        uygulandi = depo_.uzaktanUygula(Kayit{k.ns, k.key, k.silindi ? std::nullopt : k.doc, k.hlc, k.silindi, k.seq})
                    == Depo::Uygulama::Uygulandi;
        if (birlesik) {
            // Birleşik metin uygulanan uzak kaydın üstüne yazılmış bekleyen yazımdır: tabanı artık uzak metin.
            depo_.yerelYaz(k.ns, k.key, *birlesik, hlc_.damga());
            if (k.silindi || !k.doc) {
                depo_.durumSil(IsaretYazici::NOT_TABANI + k.key);   // sunucuda not yok: taban bilinmez
            } else {
                depo_.durumYaz(IsaretYazici::NOT_TABANI + k.key, k.doc->value(u"note").toString());
                depo_.durumYaz(IsaretYazici::NOT_TABANI_HLC + k.key, k.hlc);
            }
            uygulandi = true;
        } else if (uygulandi) {
            tabanTemizle(k.ns, k.key);
        }
        uygulandi = uygulandi || saklandi;
    });
    if (!tamam) {
        qCWarning(lcEsitleme).noquote() << "Uzak kayıt uygulanamadı, düşürüldü (ns=" + k.ns + ")";
        return false;
    }
    if (uygulandi)
        uygulananlar.append({k.ns, k.key});
    return true;
}

std::optional<QJsonObject> EsitlemeMotoru::bekleyenNotuKoru(const UzakKayit& k, bool& saklandi)
{
    using anytype::NotBloklari;
    namespace dk = anytype::defter_kaydi;
    if (!depo_.gidenHlc(k.ns, k.key))
        return std::nullopt;
    const std::optional<Kayit> yerel = depo_.kayit(k.ns, k.key);
    if (!yerel || yerel->silindi || !yerel->doc || yerel->hlc == k.hlc)
        return std::nullopt;
    const QString yerelNot = yerel->doc->value(u"note").toString();
    const bool uzakYeni = k.hlc > yerel->hlc;
    if (k.silindi || !k.doc || k.doc->value(u"note").toString().trimmed().isEmpty()) {
        // Karar P34, "not kaybolmaz": uzak taraf notu silmiş ya da yazısını boşaltmış, burada gönderilmemiş bir metin
        // düzeltmesi var: düzeltme kazanır, not geri gelir. Karar P35: notun son hâliyle aynı metin "Önceki sürüm" olarak
        // saklanmaz (kopya). Yerelde yalnız renk vb. değiştiyse (metin tabanla aynı) silme/boşaltma geçer; uzak eskiyse
        // yerel zaten kazanır.
        if (!uzakYeni || yerelNot.trimmed().isEmpty())
            return std::nullopt;
        if (const std::optional<QString> taban = depo_.durum(IsaretYazici::NOT_TABANI + k.key);
            taban && NotBloklari::ayniMetin(*taban, yerelNot))
            return std::nullopt;
        if (k.silindi || !k.doc)
            return *yerel->doc;
        QJsonObject doc = *k.doc;
        doc.insert(QStringLiteral("note"), yerelNot);
        return doc;
    }
    const QString uzakNot = k.doc->value(u"note").toString();
    if (yerelNot.trimmed().isEmpty() || NotBloklari::ayniMetin(yerelNot, uzakNot))
        return std::nullopt;
    // Yeni olan eskiyi zaten taşıyor: kayıp yok.
    if (NotBloklari::kapsar(uzakYeni ? uzakNot : yerelNot, uzakYeni ? yerelNot : uzakNot))
        return std::nullopt;
    std::optional<QString> taban = depo_.durum(IsaretYazici::NOT_TABANI + k.key);
    // Uzak kayıt, yazımın üstüne yapıldığı sürümden eski: sunucu geride kalmış (E-I1). Birleşmeye girmez, metni "Önceki sürüm"
    // olur.
    if (const std::optional<QString> tabanHlc = depo_.durum(IsaretYazici::NOT_TABANI_HLC + k.key); tabanHlc && k.hlc < *tabanHlc)
        taban.reset();
    // Yerelin biçimli hâli (Defter'de yazıldıysa); değilse düz metin.
    const std::optional<anytype::DefterNotu> bicimli = dk::notOku(depo_, k.key);
    const bool bicimliGecerli = bicimli && !bicimli->saltOkunur
        && NotBloklari::ayniMetin(NotBloklari::duzMetin(NotBloklari::bloklar(bicimli->metin)), yerelNot);
    const QString yerelMetin = bicimliGecerli ? bicimli->metin : NotBloklari::duzdenMetin(yerelNot);
    const QJsonObject& kazanan = uzakYeni ? *k.doc : *yerel->doc;
    const auto kazananaYaz = [&](const QString& metin) {
        QJsonObject doc = kazanan;
        doc.insert(QStringLiteral("note"), NotBloklari::duzMetin(NotBloklari::bloklar(metin)));
        return doc;
    };
    if (taban) {
        // Metni yalnız bir taraf değiştirmiş (öbürü renk vb.): kazanan belge o metinle.
        if (NotBloklari::ayniMetin(*taban, yerelNot))
            return uzakYeni ? std::nullopt : std::optional(kazananaYaz(NotBloklari::duzdenMetin(uzakNot)));
        if (NotBloklari::ayniMetin(*taban, uzakNot)) {
            if (!uzakYeni)
                return std::nullopt;
            if (bicimliGecerli)
                dk::notYaz(depo_, k.key, {yerelMetin, false, true});
            return kazananaYaz(yerelMetin);
        }
        // İkisi de değiştirmiş. Uzak eski ve yerel yalnız eklemiş: önce uzağın eki (zamanca önce), sonra yerelin. Değilse
        // uzak yalnız eklemişse eki yerelin sonuna.
        std::optional<QString> birlesik =
            uzakYeni ? std::nullopt : NotBloklari::ekleriBirlestir(*taban, NotBloklari::duzdenMetin(uzakNot), yerelMetin);
        if (!birlesik)
            birlesik = NotBloklari::uzakEkiniEkle(*taban, yerelMetin, uzakNot);
        // Yerel yalnız eklemiş, uzak eski satıra dokunmuş (Mi-1): uzağın metni + yerelin eki.
        if (!birlesik)
            birlesik = NotBloklari::yerelEkiniEkle(*taban, yerelMetin, uzakNot);
        if (birlesik) {
            if (bicimliGecerli)
                dk::notYaz(depo_, k.key, {*birlesik, false, true});
            return kazananaYaz(*birlesik);
        }
    }
    anytype::OncekiNot o;
    const QString cihaz = Hlc::cihazi(uzakYeni ? yerel->hlc : k.hlc);
    const QHash<QString, QString> adlar = dk::cihazlar(depo_);
    o.ad = adlar.value(cihaz, cihaz == hlc_.cihaz() ? dk::cihazAdi(depo_) : QStringLiteral("başka cihaz"));
    o.zaman = Hlc::ms(uzakYeni ? yerel->hlc : k.hlc);
    o.metin = uzakYeni ? yerelMetin : NotBloklari::duzdenMetin(uzakNot);
    dk::oncekiYaz(depo_, k.key, o);
    saklandi = true;
    return std::nullopt;
}

bool EsitlemeMotoru::ormanGunuUygula(const UzakKayit& k)
{
    const std::optional<Kayit> yerel = depo_.kayit(k.ns, k.key);
    if (ormanBaslangicindanOnce(depo_, k.key)) {
        const std::optional<QString> bekleyen = depo_.gidenHlc(k.ns, k.key);
        // Bekleyen silmeden yeni yazım: sunucu silmeyi reddeder, bir daha gönderilmez. Silme gelirse burada bekleyen yazım kalmaz.
        if (bekleyen && (k.silindi ? yerel && !yerel->silindi : *bekleyen <= k.hlc))
            depo_.gidenDusur(k.ns, k.key);
        return k.silindi
               && depo_.uzaktanUygula(Kayit{k.ns, k.key, std::nullopt, k.hlc, true, k.seq}) == Depo::Uygulama::Uygulandi;
    }
    const bool yerelTamam = yerel && !yerel->silindi && ormanGunuTamam(yerel->doc);
    const bool uzakTamam = !k.silindi && ormanGunuTamam(k.doc);
    if (yerelTamam && !uzakTamam) {
        // Android GERI_GONDER (tazeIsaretle): tamamlanmış gün kaybolmaz; yerel belge taze HLC'yle yeniden gider.
        depo_.yerelYaz(k.ns, k.key, *yerel->doc, hlc_.damga());
        return false;
    }
    if (uzakTamam) {
        // Uzak true her durumda kazanır (bekleyen yerel yazım false ya da zaten true): bekleyen yazım düşer, uzak
        // kayıt olduğu gibi (HLC, seq) uygulanır.
        depo_.gidenDusur(k.ns, k.key);
    }
    return depo_.uzaktanUygula(Kayit{k.ns, k.key, k.silindi ? std::nullopt : k.doc, k.hlc, k.silindi, k.seq})
           == Depo::Uygulama::Uygulandi;
}

void EsitlemeMotoru::bloblariIndir(Dongu& d, const QList<UzakKayit>& kayitlar)
{
    for (const UzakKayit& k : kayitlar) {
        if (!k.doc)
            continue;
        for (const QString& sha : bloblar(k.ns, k.key, *k.doc)) {
            if (!BlobDeposu::gecerliSha(sha) || bloblar_.var(sha) || d.denenenBloblar.contains(sha))
                continue;
            d.denenenBloblar.insert(sha);
            try {
                const std::optional<QByteArray> veri = d.sunucu.blobAl(sha);
                if (!veri || !bloblar_.yaz(sha, *veri))
                    qCWarning(lcEsitleme).noquote() << "Blob sunucuda yok ya da bozuk (ns=" + k.ns + ")";
            } catch (const SunucuHatasi& h) {
                if (h.durum == 401 || h.durum == 403)
                    throw;
                qCWarning(lcEsitleme).noquote() << "Blob indirilemedi (ns=" + k.ns + "," << h.kod << ")";
            }
        }
    }
}

void EsitlemeMotoru::dok()
{
    // Sözlük süzgeci: öbür cihazın açılış payı ve ebeveyni canlı olmayan bakış/not dökülmez.
    for (const Kayit& k : depo_.butunKayitlar())
        if (!k.silindi && k.doc && k.ns != u"kitaplarim" && sozluk_.dokulur(k))
            depo_.gideneEkleYoksa(k.ns, k.key, k.hlc);
    depo_.durumSil(D::NOT_KANITSIZ);   // bütün notlar kuyrukta
}

bool EsitlemeMotoru::eskiSurumMu(const UzakKayit& k) const
{
    // Bekleyen yazımın kendi birleşme kuralı vardır; `kitaplarim`ı yalnız sunucu yazar.
    if (k.ns == u"kitaplarim" || depo_.gidenHlc(k.ns, k.key))
        return false;
    const std::optional<Kayit> yerel = depo_.kayit(k.ns, k.key);
    return yerel && yerel->seq == 0 && k.hlc < yerel->hlc;
}

void EsitlemeMotoru::eskisiniKarsila(const UzakKayit& k, QList<std::pair<QString, QString>>& uygulananlar)
{
    const std::optional<Kayit> yerel = depo_.kayit(k.ns, k.key);
    if (!yerel)
        return;
    if (yerel->silindi || sozluk_.dokulur(*yerel))
        depo_.gideneEkleYoksa(k.ns, k.key, yerel->hlc);
    if (eskisindenAlinir(k, *yerel))
        kayitUygula(k, uygulananlar);
}

bool EsitlemeMotoru::eskisindenAlinir(const UzakKayit& k, const Kayit& yerel)
{
    if (yerel.silindi)
        return false;
    if (k.ns == orman_ns::ORMAN_GUNU)
        return !ormanGunuTamam(yerel.doc);
    return k.ns == isaret_ns::NOT || k.ns == sozluk_ns::SOZCUK || k.ns == sozluk_ns::ACILIS || k.ns == sozluk_ns::SOLMA
           || k.ns == okunan_bolum::NS;
}

QSet<QPair<QString, QString>> EsitlemeMotoru::kararBekleyenler() const
{
    QSet<QPair<QString, QString>> l;
    if (const std::optional<QString> hesap = depo_.durum(D::HESAP))
        for (const Depo::Saklanan& s : depo_.saklananlar(anytype::hesap_bagi::etiket(*hesap)))
            l.insert({s.kayit.ns, s.kayit.key});
    return l;
}

void EsitlemeMotoru::gorulmeyenleriKuyrugaAl(const QSet<QPair<QString, QString>>& gorulmeyen)
{
    for (const auto& [ns, key] : gorulmeyen) {
        const std::optional<Kayit> k = depo_.kayit(ns, key);
        if (k && (k->silindi || sozluk_.dokulur(*k)))
            depo_.gideneEkleYoksa(ns, key, k->hlc);
    }
    if (const std::optional<QString> hesap = depo_.durum(D::HESAP))
        depo_.saklananlariSil(anytype::hesap_bagi::etiket(*hesap));
}

// ---- push ----

void EsitlemeMotoru::gonder(Dongu& d)
{
    const qint64 simdi = saat_();
    QList<Hazir> hazir;
    for (const Depo::Giden& g : depo_.giden(-1)) {
        if (g.ns == u"kitaplarim") {
            // `kitaplarim`ı yalnız sunucu yazar; eski bir istemcinin bıraktığı satır bütün isteği reddettirirdi.
            depo_.gidenDusur(g.ns, g.key);
            continue;
        }
        const std::optional<Kayit> k = depo_.kayit(g.ns, g.key);
        Hazir h{GidenDegisiklik{g.ns, g.key, std::nullopt, g.hlc, false}, g.hlc};
        if (!k || (!k->silindi && !k->doc)) {
            dusur(h, QStringLiteral("bad_doc"));   // gönderilecek belge yok
            continue;
        }
        h.degisiklik = GidenDegisiklik{g.ns, g.key, k->silindi ? std::nullopt : k->doc, k->hlc, k->silindi};
        if (const auto kod = paket::yerelDenetim(h.degisiklik, simdi)) {
            dusur(h, *kod);
            continue;
        }
        bool bloblarTamam = true;
        if (h.degisiklik.doc)
            for (const QString& sha : bloblar(g.ns, g.key, *h.degisiklik.doc))
                if (!blobYukle(d, sha)) {
                    bloblarTamam = false;
                    break;
                }
        if (!bloblarTamam) {
            dusur(h, QStringLiteral("bad_blob"));
            continue;
        }
        hazir.append(h);
    }
    QList<GidenDegisiklik> degisiklikler;
    for (const Hazir& h : hazir)
        degisiklikler.append(h.degisiklik);
    qsizetype i = 0;
    for (const QList<GidenDegisiklik>& p : paket::paketle(degisiklikler)) {
        paketGonder(d, hazir.mid(i, p.size()));
        i += p.size();
        if (d.epochDegisti)
            return;
    }
}

// Belgenin blobunu (yüklenmemişse ve dosyası varsa) belgeden önce yükler. false: sunucu blobu reddetti
// (too_large/bad_blob), belge düşer. Dosyası olmayan blob yüklenmez, belge yine gider (blob sunucuda olabilir:
// masaüstü blobları yalnız pull'dan alır).
bool EsitlemeMotoru::blobYukle(Dongu& d, const QString& sha)
{
    if (!BlobDeposu::gecerliSha(sha) || depo_.durum(D::BLOB_ONEKI + sha))
        return true;
    const std::optional<QByteArray> veri = bloblar_.oku(sha);
    if (!veri)
        return true;
    try {
        d.sunucu.blobKoy(sha, *veri);
    } catch (const SunucuHatasi& h) {
        if (h.kod == u"too_large" || h.kod == u"bad_blob")
            return false;
        throw;
    }
    depo_.durumYaz(D::BLOB_ONEKI + sha, QStringLiteral("1"));
    return true;
}

void EsitlemeMotoru::paketGonder(Dongu& d, const QList<Hazir>& paket)
{
    if (paket.isEmpty())
        return;
    QList<GidenDegisiklik> degisiklikler;
    for (const Hazir& h : paket)
        degisiklikler.append(h.degisiklik);
    GonderYaniti yanit;
    try {
        yanit = d.sunucu.gonder(degisiklikler);
    } catch (const SunucuHatasi& h) {
        if (h.kod == u"body_too_large") {
            bol(d, paket);
            return;
        }
        if (h.index && *h.index >= 0 && *h.index < paket.size() && tekDegisiklikHatasi(h)) {
            dusur(paket[*h.index], h.kod);
            QList<Hazir> kalan = paket;
            kalan.removeAt(*h.index);
            paketGonder(d, kalan);
            return;
        }
        throw;
    }
    if (yanit.sonuclar.size() != paket.size())
        throw AgHatasi("Push yanıtı değişikliklerle eşleşmiyor");
    epochGozle(d, yanit.epoch);
    depo_.durumSil(D::ALAN_DOLDU);
    for (qsizetype i = 0; i < paket.size(); ++i) {
        const Hazir& h = paket[i];
        const GonderSonucu& s = yanit.sonuclar[i];
        if (s.ns != h.degisiklik.ns || s.key != h.degisiklik.key)
            throw AgHatasi("Push yanıtı değişikliklerle eşleşmiyor");
        hlc_.gozlem(h.degisiklik.hlc);
        if (s.kabul || !s.kazanan) {
            if (s.kabul)
                depo_.gonderildi(h.degisiklik.ns, h.degisiklik.key, h.gidenHlc, s.seq);
            else
                gonderilmedenSil(h);   // ret, kazanan bildirilmedi: yeniden denense de reddedilir
            tabanTemizle(h.degisiklik.ns, h.degisiklik.key);
            continue;
        }
        // Ret: sunucudaki kazanan pull'daki gibi uygulanır.
        bloblariIndir(d, {*s.kazanan});
        kazananiUygula(h, *s.kazanan);
    }
}

void EsitlemeMotoru::kazananiUygula(const Hazir& h, const UzakKayit& kazanan)
{
    const QString& ns = h.degisiklik.ns;
    const QString& key = h.degisiklik.key;
    // Android kazananiBenimse gibi kazananın HLC'si her durumda (uygulanmasa da) önce gözlenir: sonraki yerel
    // damga gözlenen kazanandan büyük olur. Desene uymayan damga gözlemde yok sayılır.
    hlc_.gozlem(kazanan.hlc);
    QList<std::pair<QString, QString>> uygulananlar;
    bool tamam = true;
    const bool islem = depo_.islem([&] {
        if (sozlukAdAlani(ns)) {
            // Android kazananiBenimse: uçuştayken yeniden yazılan kayıtta kazanan uygulanmaz (yeni yazım, yukarıda
            // gözlenen kazanandan büyük HLC'yle sonraki döngüde gider); değilse giden satırı silinir ve kazanan
            // yerel bekleyen yokmuş gibi birleşir (GeriGonder birleşiği yeniden işaretler).
            if (depo_.gidenHlc(ns, key) != h.gidenHlc)
                return;
            depo_.gonderildi(ns, key, h.gidenHlc);
            depo_.sirayiSifirla(ns, key);   // kazanan yok sayılırsa buradaki sürüm sunucuda değildir; uygulanırsa sırası yazılır
            // Uygulanamazsa işlem geri alınır: giden satırı gonderilmedenSil'e kalır, işareti o koyar.
            if (!kayitUygula(kazanan, uygulananlar, true))
                throw DepoHatasi("Kazanan kayıt uygulanamadı");
            return;
        }
        // Giden satırı kazanandan küçük HLC'deyse uzaktanUygula onu siler; uçuştayken daha yeni yazıldıysa (HLC
        // büyük) yerel kalır ve sonra gider.
        tamam = kayitUygula(kazanan, uygulananlar);
    });
    if (!islem || !tamam) {
        gonderilmedenSil(h);
        dusenArtir();
    }
    bildir(uygulananlar);
}

void EsitlemeMotoru::bol(Dongu& d, const QList<Hazir>& paket)
{
    if (paket.size() == 1) {
        dusur(paket.first(), QStringLiteral("body_too_large"));
        return;
    }
    const qsizetype yari = paket.size() / 2;
    paketGonder(d, paket.mid(0, yari));
    if (!d.epochDegisti)
        paketGonder(d, paket.mid(yari));
}

void EsitlemeMotoru::tabanTemizle(const QString& ns, const QString& key)
{
    // Son okuma tabanı yalnız bekleyen yazım varken anlamlıdır; giden satırı gidince işaret de gider.
    if (ns == KITAP && !depo_.gidenHlc(KITAP, key))
        depo_.durumSil(KitapYazici::SON_OKUMA_TABANI + key);
    if (ns == isaret_ns::NOT && !depo_.gidenHlc(ns, key)) {
        depo_.durumSil(IsaretYazici::NOT_TABANI + key);
        depo_.durumSil(IsaretYazici::NOT_TABANI_HLC + key);
    }
}

void EsitlemeMotoru::dusur(const Hazir& h, const QString& kod)
{
    gonderilmedenSil(h);
    tabanTemizle(h.degisiklik.ns, h.degisiklik.key);
    dusenArtir();
    qCWarning(lcEsitleme).noquote() << "Eşitleme değişikliği gönderilemez, düşürüldü (ns=" + h.degisiklik.ns + ", " + kod + ")";
}

// ---- ortak ----

bool EsitlemeMotoru::epochGozle(Dongu& d, qint64 epoch)
{
    if (epoch <= 0)
        return d.epochDegisti;
    const std::optional<QString> kayitli = depo_.durum(D::EPOCH);
    if (kayitli && kayitli->toLongLong() == epoch)
        return d.epochDegisti;
    const bool tamam = depo_.islem([&] {
        depo_.durumYaz(D::EPOCH, QString::number(epoch));
        if (kayitli) {
            // Sunucunun eşitleme verisi silinmiş: imleç silinir, sonraki döngü baştan çeker (boşsa döker). Dökemezse
            // (başka cihaz önce yazmış) buradaki notların kopyası kalmamıştır.
            kopyalarSilindi();
            depo_.durumSil(D::IMLEC);
            depo_.durumSil(D::ILK_CEKME);
        }
    });
    if (!tamam)
        throw DepoHatasi("Sunucunun epoch'u yazılamadı");
    if (kayitli)
        d.epochDegisti = true;
    return d.epochDegisti;
}

bool EsitlemeMotoru::kapat(bool baskaCihazda)
{
    // Tek işlem: yarıda kalırsa hiçbiri yazılmaz (onay "1" kalır, sonraki döngü yeniden kapatır). Kapanış işareti
    // aynı işlemde: bundan sonra onay yalnız onayVer ile açılır.
    const bool tamam = depo_.islem([&] {
        kopyalarSilindi();   // imleçten önce: eski deponun kanıtı ona bakar
        depo_.durumSil(D::IMLEC);
        depo_.durumSil(D::ILK_CEKME);
        depo_.durumSil(D::EPOCH);
        depo_.durumOnekiSil(D::BLOB_ONEKI);
        // Kuyruk ve tabanlar kalır (A2-51): eşitleme yeniden açılınca bekleyen yazımlar kendi HLC'leriyle yarışır.
        depo_.durumYaz(D::ONAY, QStringLiteral("0"));
        depo_.durumYaz(D::KAPANIYOR, QStringLiteral("1"));
        if (baskaCihazda)
            depo_.durumYaz(D::BASKA_CIHAZDA_KAPANDI, QStringLiteral("1"));
    });
    if (!tamam)
        qCWarning(lcEsitleme) << "Eşitleme kapanışı yazılamadı; sonra yeniden denenecek";
    return tamam;
}

void EsitlemeMotoru::dusenArtir(int n)
{
    const qint64 eski = depo_.durum(D::DUSEN).value_or(QStringLiteral("0")).toLongLong();
    depo_.durumYaz(D::DUSEN, QString::number(eski + n));
}

void EsitlemeMotoru::bildir(const QList<std::pair<QString, QString>>& uygulananlar)
{
    if (!uygulandi_)
        return;
    for (const auto& [ns, key] : uygulananlar)
        uygulandi_(ns, key);
}

// ---- onay ve hesap ----

DonguSonucu EsitlemeMotoru::onayVer(EsitlemeSunucusu& sunucu)
{
    // Önce yerel: kapanış işaretleri kalkar ve onay yazılır (tek işlem). Sunucuya ulaşılamazsa yerel onay kalır;
    // sonraki döngü 403 alınca (aynı epoch) onayı kendisi yeniler.
    const bool yazildi = depo_.islem([&] {
        depo_.durumSil(D::KAPANIYOR);
        depo_.durumSil(D::BASKA_CIHAZDA_KAPANDI);
        depo_.durumYaz(D::ONAY, QStringLiteral("1"));
    });
    if (!yazildi)
        return DonguSonucu::Tekrar;
    try {
        Dongu d{sunucu, {}, false};
        epochGozle(d, sunucu.onay(true));
        depo_.durumSil(D::DESTEKLENMIYOR);
        return DonguSonucu::Tamam;
    } catch (const SunucuHatasi& h) {
        if (h.durum == 404) {
            depo_.durumYaz(D::DESTEKLENMIYOR, QString::number(saat_()));
            return DonguSonucu::Desteklenmiyor;
        }
        if (h.durum == 401)
            return DonguSonucu::KimlikReddedildi;
        qCWarning(lcEsitleme).noquote() << "Eşitleme onayı sunucuya iletilemedi:" << h.durum << h.kod;
    } catch (const AgHatasi&) {
        qCWarning(lcEsitleme) << "Eşitleme onayı sunucuya iletilemedi (ağ)";
    } catch (const DepoHatasi& h) {
        qCWarning(lcEsitleme) << h.what();
    }
    return DonguSonucu::Tekrar;
}

DonguSonucu EsitlemeMotoru::onayiGeriAl(EsitlemeSunucusu& sunucu)
{
    // İstek sunucudaki kopyaları siler ve yanıtı gelmeyebilir (ağ, uygulamanın ölmesi): işaret önceden, kendi işleminde
    // konur; yazılamazsa sunucuya gidilmez (K28).
    bool onceden = false;
    std::optional<QString> kayitOnceki;
    if (!depo_.islem([&] {
            onceden = depo_.durum(D::NOT_KANITSIZ).has_value();
            kayitOnceki = depo_.durum(D::KAYIT_KANITSIZ);
            kopyalarSilindi();
        })) {
        qCWarning(lcEsitleme) << "Not işareti yazılamadı; eşitleme kapatma isteği gönderilmedi";
        return DonguSonucu::Tekrar;
    }
    try {
        sunucu.onay(false);
    } catch (const SunucuHatasi& h) {
        // Kesin ret: sunucu hiçbir şey silmedi. 5xx ve ağ hatasında bu bilinmez, işaret kalır. Geri alınamazsa da kalır:
        // yalnız sayı fazla çıkar.
        if (h.durum >= 400 && h.durum < 500 && h.durum != 404)
            depo_.islem([&] {
                if (!onceden)
                    depo_.durumSil(D::NOT_KANITSIZ);
                if (kayitOnceki)
                    depo_.durumYaz(D::KAYIT_KANITSIZ, *kayitOnceki);
                else
                    depo_.durumSil(D::KAYIT_KANITSIZ);
            });
        if (h.durum == 401)
            return DonguSonucu::KimlikReddedildi;
        if (h.durum != 404)   // eşitlemesiz eski sunucuda silinecek veri yok: yerelde kapatılır
            return DonguSonucu::Tekrar;
    } catch (const AgHatasi&) {
        return DonguSonucu::Tekrar;
    }
    return kapat(false) ? DonguSonucu::Kapandi : DonguSonucu::Tekrar;
}

// Saklanan kaydın yanında gidip gelen tabanlar (bekleyen yazımın birleştirmesi): "esitleme." öneki hesapla silinir.
static const QStringList& tabanlar()
{
    static const QStringList l{IsaretYazici::NOT_TABANI, IsaretYazici::NOT_TABANI_HLC, KitapYazici::SON_OKUMA_TABANI};
    return l;
}
static QString saklananTaban(const QString& kullanici, const QString& taban)
{
    return QStringLiteral("saklanan.") + anytype::hesap_bagi::etiket(kullanici) + QLatin1Char('.') + taban;
}

// Kaydedilmemiş not metinleri ("taslak.kelime", "taslak.defter.…") yazıldıkları hesabındır (A3-29): sahibi yokken kasada durur,
// orada okunmaz, yazılmaz.
static const QString TASLAK_TABANI = QStringLiteral("taslak.");
static QString taslakKasasi(const QString& kullanici)
{
    return QStringLiteral("taslakKasa.") + anytype::hesap_bagi::etiket(kullanici) + QLatin1Char('.');
}

bool EsitlemeMotoru::hepsiKanitsiz() const
{
    // İşaret varsa imleç aranmaz: her cihazda kapatma imleci siler, kaydın kendi kanıtını değil (A2A-42).
    if (const std::optional<QString> kayit = depo_.durum(D::KAYIT_KANITSIZ))
        return *kayit != u"0";
    // İşareti bilmeyen sürümün deposu: imleç yokken (hiç açılmamış, kapatılmış, ilk çekme bitmemiş) sıralara güvenilmez.
    return !depo_.durum(D::IMLEC) || depo_.durum(D::NOT_KANITSIZ).has_value();
}

void EsitlemeMotoru::sakla(const QString& kullanici)
{
    try {
        // İmleç yok ve sunucudaki kopyalar kaybolmamış: sahibinin bilinen kayıtları daha çekmenin kararını bekliyor olabilir.
        const bool kararBekler = !depo_.durum(D::IMLEC) && depo_.durum(D::KAYIT_KANITSIZ).value_or(QString()) != u"1";
        depo_.kayitlariSakla(anytype::hesap_bagi::etiket(kullanici), hepsiKanitsiz(), kararBekler);
    } catch (const DepoHatasi& h) {
        throw SaklamaHatasi(h.what());
    }
}

void EsitlemeMotoru::geriKoy(const QString& kullanici)
{
    const QString sahip = anytype::hesap_bagi::etiket(kullanici);
    const QList<Depo::Saklanan> saklananlar = depo_.saklananlar(sahip);
    if (saklananlar.isEmpty())
        return;
    const bool imlecVar = depo_.durum(D::IMLEC).has_value();
    bool eksikti = false;   // bilinen bir kayıt depoda yoktu
    QList<Depo::Saklanan> donen;
    for (const Depo::Saklanan& s : saklananlar) {
        const std::optional<Kayit> k = depo_.kayit(s.kayit.ns, s.kayit.key);
        if (k && k->hlc >= s.kayit.hlc)
            continue;
        if (s.kayit.ns == orman_ns::ORMAN_GUNU && !s.kayit.silindi && ormanBaslangicindanOnce(depo_, s.kayit.key))
            continue;
        depo_.uzaktanUygula(s.kayit);
        if (s.bilinen())
            eksikti = true;
        else
            donen.append(s);
    }
    // Bilinmeyenlerin hepsi kuyruğa girer: çekmede daha yeni olan kazanır (kuyrukta olmayan kaydı sunucudaki eski hâl de ezerdi)
    // ve sunucuda yoksa oraya gider. Süzgeç dök()'ünki gibi, sözcükler depoya döndükten sonra bakılır.
    for (const Depo::Saklanan& s : donen)
        if (s.giden || s.kayit.silindi || sozluk_.dokulur(s.kayit))
            depo_.gideneEkleYoksa(s.kayit.ns, s.kayit.key, s.giden.value_or(s.kayit.hlc));
    for (const QString& taban : tabanlar())
        depo_.durumOnekiTasi(saklananTaban(kullanici, taban), taban);
    // Bilinen kayıt kuyruğa girmez ("bekleyen düzenleme" sayılır, telefonda silinen dirilirdi, D1): satırı, sunucuda hâlâ olup
    // olmadığını gösterecek baştan çekmeyi bekler. İmleç varken depoda eksik çıktıysa o çekme istenir; eksik yoksa hesap hiç
    // değişmemiştir, bekleyecek karar yoktur.
    if (imlecVar && eksikti) {
        depo_.durumSil(D::IMLEC);
        depo_.durumSil(D::ILK_CEKME);
    }
    depo_.saklananlariSil(sahip, !imlecVar || eksikti);
}

// Eklenen kitapların kasası: "saklanan.<etiket>.kitaplarim.<kimlik>" → {hlc, doc}. `saklanan` tablosunda değil: orada bekleyen
// kayıt kuyruğa girer, `kitaplarim`ı ise yalnız sunucu yazar.
void EsitlemeMotoru::kitaplariSakla(const QString& kullanici)
{
    const bool cekildi = oturumdaCekildi_ && depo_.durum(D::IMLEC);
    for (const Kayit& k : depo_.kayitlar(KITAPLARIM)) {
        if (k.silindi || !k.doc || (cekildi && !depo_.durum(D::YALNIZ_BURADA_ONEKI + k.key)))
            continue;
        const QJsonObject o{{QStringLiteral("hlc"), k.hlc}, {QStringLiteral("doc"), *k.doc}};
        depo_.durumYaz(saklananTaban(kullanici, KITAP_KASASI) + k.key,
                       QString::fromUtf8(QJsonDocument(o).toJson(QJsonDocument::Compact)));
    }
}

void EsitlemeMotoru::kitaplariGeriKoy(const QString& kullanici)
{
    const QString kasa = saklananTaban(kullanici, KITAP_KASASI);
    for (const auto& [anahtar, deger] : depo_.durumlar(kasa)) {
        const QString kitap = anahtar.mid(kasa.size());
        const QJsonObject o = QJsonDocument::fromJson(deger.toUtf8()).object();
        const QString hlc = o.value(u"hlc").toString();
        if (hlc.isEmpty() || !o.value(u"doc").isObject())
            continue;   // okunamıyor: kasada, paketi kenarda kalır
        if (!depo_.kayit(KITAPLARIM, kitap)) {
            depo_.uzaktanUygula(Kayit{KITAPLARIM, kitap, o.value(u"doc").toObject(), hlc, false, 0});
            depo_.durumYaz(D::YALNIZ_BURADA_ONEKI + kitap, QStringLiteral("1"));
        }
        depo_.durumSil(anahtar);
    }
}

KitapKenari EsitlemeMotoru::kitapKenari() const
{
    KitapKenari k;
    k.sahip = anytype::hesap_bagi::etiket(depo_.durum(D::HESAP).value_or(QString()));
    for (const auto& [anahtar, deger] : depo_.durumlar(QStringLiteral("saklanan."))) {
        const QString kalan = anahtar.section(u'.', 2);
        if (kalan.startsWith(KITAP_KASASI))
            k.kitaplar[anahtar.section(u'.', 1, 1)].insert(kalan.mid(KITAP_KASASI.size()));
    }
    return k;
}

bool EsitlemeMotoru::hesabaBaglanildi(const QString& kullanici)
{
    const std::optional<QString> onceki = depo_.durum(D::HESAP);
    if (onceki == kullanici)
        return false;
    std::exception_ptr saklama;
    const bool tamam = depo_.islem([&] {
        if (onceki) {
            try {
                sakla(*onceki);
            } catch (const SaklamaHatasi&) {
                saklama = std::current_exception();
                throw;
            }
            for (const QString& taban : tabanlar())
                depo_.durumOnekiTasi(taban, saklananTaban(*onceki, taban));
            kitaplariSakla(*onceki);
            depo_.durumOnekiTasi(TASLAK_TABANI, taslakKasasi(*onceki));
            depo_.hesapVerisiniSil();
            kitaplariGeriKoy(kullanici);
            depo_.durumOnekiTasi(taslakKasasi(kullanici), TASLAK_TABANI);
        }
        // Her hesabın Anytype'ı kendisinin: önceki hesabın kurulumu bu işlemde kasasına kalkar, `kullanici`nınki iner.
        anytype::hesap_bagi::degistir(depo_, onceki, kullanici);
        geriKoy(kullanici);
        if (onceki)
            depo_.durumYaz(D::KAYIT_KANITSIZ, QStringLiteral("0"));   // depo boşaldı: her kayıt kendi kanıtıyla döndü
        depo_.durumYaz(D::HESAP, kullanici);
    });
    if (saklama)
        std::rethrow_exception(saklama);
    if (!tamam)
        throw DepoHatasi("Hesap değişimi yazılamadı");
    return onceki.has_value();
}

void EsitlemeMotoru::degisimeHazirla(const QString& kullanici)
{
    if (const std::optional<QString> onceki = depo_.durum(D::HESAP); onceki && *onceki != kullanici)
        sakla(*onceki);
}

void EsitlemeMotoru::saklananlariGeriKoy()
{
    const std::optional<QString> hesap = depo_.durum(D::HESAP);
    if (!hesap || !depo_.saklananVar(anytype::hesap_bagi::etiket(*hesap)))
        return;
    if (!depo_.islem([&] { geriKoy(*hesap); }))
        throw DepoHatasi("Saklanan kayıtlar geri konamadı");
}

void EsitlemeMotoru::yerelOnayiKapat()
{
    // Oturum bitti (çıkış, 401): sunucudaki kopyalar bundan sonra mezarsız silinebilir, bu cihaz öğrenemez (A3-30).
    oturumdaCekildi_ = false;
    const bool tamam = depo_.islem([&] {
        depo_.durumSil(D::ILK_CEKME);
        depo_.durumYaz(D::ONAY, QStringLiteral("0"));
    });
    if (!tamam)
        throw DepoHatasi("Yerel onay kapatılamadı");
}

void EsitlemeMotoru::onayiYereldeReddet()
{
    // Kuyruk, tabanlar ve imleç kalır (A2-50): silinseydi, eşitleme sonra açılınca sunucudaki eski hâl yerel düzenlemeyi ezer,
    // silineni diriltirdi.
    yerelOnayiKapat();
}

SilinecekNotlar EsitlemeMotoru::silinecekNotlar() const
{
    // Açılış denetimi ilk çekmeyi bekliyorsa onun eski (fazla sayan, güvenli) kuralı geçer.
    const bool kanitsiz = depo_.durum(D::NOT_KANITSIZ).has_value() || (notIsaretiBekliyor_ && notIsaretiGerekli());
    const int sayi = depo_.canliSayisi(notAlanlari(), !kanitsiz);
    return {sayi, kanitsiz && sayi > 0};
}

bool EsitlemeMotoru::notIsaretiGerekli() const
{
    return depo_.durum(D::HESAP)
           && (depo_.hicGonderilmemisVar(notAlanlari())
               || (!depo_.durum(D::IMLEC)
                   && depo_.canliSayisi(notAlanlari(), false) > depo_.canliSayisi(notAlanlari(), true)));
}

void EsitlemeMotoru::notIsaretiniKur()
{
    if (depo_.durum(D::NOT_ISARETI_KURULDU))
        return;
    if (depo_.durum(D::IMLEC)) {
        // K28 minor: eski sürümün son döngüde gönderdiği notun sırası (seq) daha gelmemiş olabilir; ilk çekme getirir.
        notIsaretiBekliyor_ = true;
        return;
    }
    notIsaretiDenetimi();
}

void EsitlemeMotoru::notIsaretiDenetimi()
{
    const bool tamam = depo_.islem([&] {
        if (notIsaretiGerekli()) {
            kopyalarSilindi();
            depo_.durumYaz(D::KAYIT_KANITSIZ, QStringLiteral("1"));   // eski sürümün sıraları
        }
        depo_.durumYaz(D::NOT_ISARETI_KURULDU, QStringLiteral("1"));
    });
    if (!tamam)
        throw DepoHatasi("Not işareti kurulamadı");
    notIsaretiBekliyor_ = false;
}

void EsitlemeMotoru::kopyalarSilindi()
{
    // Kayıtların sırası kalır: burada değişmemiş kayıt "gönderilmemiş düzenleme" olmaz (A2A-42).
    const bool hepsi = hepsiKanitsiz();
    if (depo_.canliSayisi(notAlanlari(), false) > 0)
        depo_.durumYaz(D::NOT_KANITSIZ, QStringLiteral("1"));
    depo_.durumYaz(D::KAYIT_KANITSIZ, hepsi ? QStringLiteral("1") : QStringLiteral("0"));
}

void EsitlemeMotoru::gonderilmedenSil(const Hazir& h)
{
    const QString& ns = h.degisiklik.ns;
    const QString& key = h.degisiklik.key;
    const bool tamam = depo_.islem([&] {
        const bool hepsi = hepsiKanitsiz();
        if (notAlanlari().contains(ns) && depo_.gidenHlc(ns, key) == h.gidenHlc) {
            const std::optional<Kayit> k = depo_.kayit(ns, key);
            if (k && !k->silindi)
                depo_.durumYaz(D::NOT_KANITSIZ, QStringLiteral("1"));
        }
        if (!hepsi)
            depo_.durumYaz(D::KAYIT_KANITSIZ, QStringLiteral("0"));   // not işareti öbür kayıtlara yayılmaz
        depo_.sirayiSifirla(ns, key);
        depo_.gonderildi(ns, key, h.gidenHlc);
    });
    if (!tamam)
        throw DepoHatasi("Gönderilemeyen değişiklik düşürülemedi");
}

bool EsitlemeMotoru::ilkCekmeBitti() const
{
    return depo_.durum(D::ILK_CEKME).value_or(QString()) == u"1";
}

EsitlemeDurumu EsitlemeMotoru::durum() const
{
    EsitlemeDurumu d;
    d.acik = depo_.durum(D::ONAY).value_or(QString()) == u"1" && depo_.durum(D::KAPANIYOR).value_or(QString()) != u"1";
    if (const auto s = depo_.durum(D::SON))
        d.son = s->toLongLong();
    if (const auto t = depo_.durum(D::DESTEKLENMIYOR)) {
        const qint64 fark = saat_() - t->toLongLong();
        d.desteklenmiyor = fark >= 0 && fark < GUN_MS;
    }
    d.baskaCihazdaKapandi = depo_.durum(D::BASKA_CIHAZDA_KAPANDI).value_or(QString()) == u"1";
    d.alanDoldu = depo_.durum(D::ALAN_DOLDU).has_value();
    d.bekleyen = depo_.gidenSayisi();
    // ILK_CEKME kapanışta ve epoch değişiminde silinir, yalnız biten çekmede yazılır: ikisi birlikte "bu oturumda, bu
    // hesapta bitti" demektir.
    d.cekmeBitti = d.acik && oturumdaCekildi_ && ilkCekmeBitti();
    return d;
}

} // namespace kelam

#pragma once

// Sözlüğün yerel yazımları (Android SozlukDeposu.kaydet/maddeAcildi/notKaydet/notSil/listedenCikar ve SozlukDao
// karşılıkları). Her yöntem tek Depo::islem'dir ve yazdığı her kaydı Depo::yerelYaz/yerelSil ile taze HLC'yle
// giden'e işaretler. Yalnız veri iş parçacığında (Depo'nun iş parçacığı). SQL hatasında işlem geri alınır ve
// DepoHatasi fırlatılır; iletisi asıl nedeni (sorgu adı ve SQLite hata metni) taşır.
//
//   bakisKaydet    sozcukGuncelle (doldurma kuralı) → sozcuk; yer varsa bakış (katliYazilis = katliAnahtar(basilan),
//                  tarih = sözcüğün sonBakis'i). İki sözlük de boşsa ya da yer verilmiş ama bakisAnahtari boşsa
//                  hiçbir şey yazılmaz, nullopt.
//   maddeAcildi    yalnız bu cihazın payı (site:maddeId:<kurulum>): sayi + 1, son = şimdi; site "tdv" ise gizlilik
//                  mezar taşıyla kalkar.
//   notKaydet      metin kırpılır; boşsa, not anahtarı boşsa, sözcük anahtarı ayrıştırılamıyorsa ya da sözcük canlı
//                  değilse (yetim not: hiç yok ya da başka cihazdan silindi) reddedilir (false, hiçbir şey yazılmaz). Canlı notun metniyle aynıysa yazılmaz ama kabul edilir (true).
//                  Yeni not olusturma = guncelleme = şimdi (ya da verilen zaman: GUI'nin iyimser yazımınınki, Görev 9
//                  A2-17); var olanda olusturma kalır.
//   notSil         mezar taşı (canlı değilse yazılmaz).
//   notMetniYaz    Anytype'tan dönen metin (Aşama 2 Görev 7; C14, K24): yalnız not canlı, HLC'si hâlâ `beklenenHlc` ve sözcüğü
//                  canlıyken; metin kırpılır, boşsa yazılmaz (boşalan not notSilKosullu yoludur). Dönen: yeni HLC (aynı
//                  metindeyse yazmadan bugünkü HLC); yazılmadıysa nullopt (arada Okur'da değişti: sonraki çekme yeniden karar
//                  verir). Damga kaydın HLC'sini gözledikten sonra alınır (kayıttakinden büyük olur).
//   notSilKosullu  aynı koşulla (sözcük ölü olsa da) mezar taşı; silindiyse true.
//   listedenCikar  tdv_gizli {tarih: şimdi}.
//   rengiKaldir    kelimenin (ve yalnız onunla boyanan öbür yazılışların) kelime_rengi kaydı kapalı; boyalı değilse yazılmaz.
//                  Sözcük, bakış, not ve açılışa dokunmaz (SozlukOzeti::kaldirilacaklar).
//   rengiGeriGetir onunla birlikte kaldırılanların kaydı açık; rengi kaldırılmış değilse yazılmaz (renklendirilecekler).
//   tekrarBas      kelime kartının düğmesi: depodaki kelime_tekrar kaydına kural (kelime_tekrar::basildi) uygulanır. Sözcük canlı
//                  değilse yazılmaz. zaman: GUI'nin iyimser yazımınınki (kart ekranda da depoda da aynı güne yazılır).
//   tekrarGeriAl   son basış: kayıt hâlâ `beklenen` ise `onceki` yazılır (silinmez; hiç yoktuysa boş kayıt, yani yeni kart). Arada
//                  başka cihazdan değiştiyse yazılmaz.
//   sayfaOkundu    okunan sayfadaki yazılışların okuma günü (kelime_solma): yalnız boyalı, puanı en çoğun altında ve o gün
//                  yazılmamış olanlar (SozlukOzeti::solmaYazilacaklar).
// Var olan belgenin bilinmeyen alanları (telefonun yeni sürümü) korunur.

#include "cekirdek/sozluk/KelimeTekrar.h"
#include "cekirdek/sozluk/SozlukBelgeleri.h"

#include <QHash>
#include <QString>
#include <QStringList>

#include <functional>
#include <optional>

namespace kelam {

class Depo;
class Hlc;

class SozlukYazici {
public:
    // saat: duvar saati (ms); belge tarihleri. Damgalar hlc'den.
    SozlukYazici(Depo& depo, Hlc& hlc, std::function<qint64()> saat);

    // Yazılan sözcüğün anahtarı (tdvId|kubbealtiId); iki sözlük de boşsa nullopt.
    [[nodiscard]] std::optional<QString> bakisKaydet(const BakSonucu& sonuc, const QString& basilan,
                                                     const std::optional<BakisYeri>& yer, const QString& bakisAnahtari);
    void maddeAcildi(const QString& site, const QString& maddeId);
    // false: girdi reddedildi (hiçbir şey yazılmadı); true: not bu metinle kayıtlı (yazıldı ya da zaten aynıydı).
    // zaman: notun olusturma/guncelleme zamanı (GUI'nin iyimser yazımınınki); verilmezse yazıcının saati.
    [[nodiscard]] bool notKaydet(const QString& notAnahtari, const QString& sozcuk, const QString& metin,
                                 std::optional<qint64> zaman = std::nullopt);
    void notSil(const QString& notAnahtari);
    [[nodiscard]] std::optional<QString> notMetniYaz(const QString& notAnahtari, const QString& beklenenHlc,
                                                     const QString& metin);
    [[nodiscard]] bool notSilKosullu(const QString& notAnahtari, const QString& beklenenHlc);
    void listedenCikar(const QString& tdvId);
    void rengiKaldir(const QString& kelime);
    void rengiGeriGetir(const QString& kelime);
    void tekrarBas(const QString& sozcuk, kelime_tekrar::Dugme dugme, qint64 zaman);
    void tekrarGeriAl(const QString& sozcuk, const TekrarKaydi& beklenen, const TekrarKaydi& onceki);
    void sayfaOkundu(const QStringList& yazilislar, qint64 gun);

private:
    void renkYaz(const QHash<QString, RenkKaydi>& kayitlar);   // işlem içinde
    void islem(const char* ad, const std::function<void()>& is);
    // Not kaydının (canlı ya da mezar) HLC'si gözlenip damga verilir (A2-32 N2).
    QString damga(const QString& notAnahtari);

    Depo& depo_;
    Hlc& hlc_;
    const std::function<qint64()> saat_;
};

} // namespace kelam

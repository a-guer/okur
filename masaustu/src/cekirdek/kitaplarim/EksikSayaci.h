#pragma once

// Özeti tutan ama denetimden PaketDenetimi::Eksik çıkan paketin art arda kaç kez indiği (Android EksikSayaci). Yeniden
// inmesi aynı sonucu verir: SINIR'dan sonra kitap "hata"da kalır; yeni özet (yeni dönüştürme) ya da uygulamanın yeni
// sürümü gelene dek indirilmez.
//
// Kitaplarım kökünde `.eksik-<kimlik>` dosyası (`<özet> <sayı> <sürüm>`): paket silinince de kalmalıdır. Başarılı
// kurulumda ve kitabın kopyaları silinirken kalkar. Geçersiz kimlikte hiçbir işlev dosyaya dokunmaz.

#include "cekirdek/Surum.h"

#include <QString>

namespace kelam::eksikSayaci {

constexpr int SINIR = 3;

// Bu özetin bu sürümde art arda eksik çıkma sayısı; kayıt yoksa, bozuksa, özet ya da sürüm başkaysa 0.
int sayi(const QString& kok, const QString& kitap, const QString& ozet, const QString& surum = kelam::surum());
// Yazılamazsa yalnız bir indirme fazla olur.
void yaz(const QString& kok, const QString& kitap, const QString& ozet, int sayi, const QString& surum = kelam::surum());
void sil(const QString& kok, const QString& kitap);

} // namespace kelam::eksikSayaci

// A3-42: sunucu kitabı bu sürümün okuyamayacağı biçime çıkardı ("guncelle"). Karar yeniden açılışta da geçerli olsun
// diye diske yazılır: kart açılışta "hazır"a dönüp manifest isteğiyle yeniden "guncelle"ye geçmez, sunucuya da
// sorulmaz. Kitaplarım kökünde `.guncelle-<kimlik>` dosyası (`<özet> <sürüm>`); yeni özet ya da uygulamanın yeni sürümü
// kararı geçersiz kılar. Geçersiz kimlikte hiçbir işlev dosyaya dokunmaz.
namespace kelam::guncelleIsareti {

// Bu sürümde "guncelle" çıkmış özet; kayıt yoksa, bozuksa ya da sürüm başkaysa boş.
QString ozet(const QString& kok, const QString& kitap, const QString& surum = kelam::surum());
void yaz(const QString& kok, const QString& kitap, const QString& ozet, const QString& surum = kelam::surum());
void sil(const QString& kok, const QString& kitap);

} // namespace kelam::guncelleIsareti

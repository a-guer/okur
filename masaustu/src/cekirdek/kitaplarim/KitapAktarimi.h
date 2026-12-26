#pragma once

// Kitap dosyası yükleme (parçalı, kaldığı yerden) ve hazır paketi indirme (K3: doğrulamalı, atomik, sürdürülebilir).
// Eşzamanlıdır; aktarım iş parçacığında çağrılır.

#include "cekirdek/kitaplarim/KitapSunucusu.h"

#include <QFileDevice>
#include <QString>

#include <climits>
#include <functional>
#include <stdexcept>

namespace kelam {

constexpr qint64 KITAP_PARCA_BAYT = 4 * 1024 * 1024;
constexpr qint64 KITAP_DOSYA_AZAMI = 200 * 1024 * 1024;
// Bir paketin en çok dosya sayısı ve toplam boyutu (sunucunun gerçek paketleri bunun çok altındadır; Android ile aynı).
constexpr int PAKET_DOSYA_AZAMI = 10'000;
constexpr qint64 PAKET_BOYUT_AZAMI = qint64(1) << 30;
// İndirmeden sonra cihazda kalması istenen en az boş yer.
constexpr qint64 YER_PAYI = 32 * 1024 * 1024;

// Klasörün bulunduğu diskte kullanılabilir bayt.
using BosYer = std::function<qint64(const QString& klasor)>;

// Ilerleme false dönerse aktarım bırakılır ve AktarimIptali fırlar (yarım indirme sürdürülebilir kalır).
using Ilerleme = std::function<bool(qint64 bitti, qint64 toplam)>;

class AktarimIptali : public std::runtime_error {
public:
    AktarimIptali() : std::runtime_error("Aktarım iptal edildi") {}
};

// Dosya adının uzantısından sunucuya gidecek biçim (büyük/küçük harf duyarsız): "epub", "txt", "md" (.md ve .markdown;
// MD1/M10), "textpack" (Markdown paketi: .textpack ve .zip; MD6); başka her şey (pdf, uzantısız, klasör adındaki nokta)
// boş. Yalnız ad bakılır, dosya açılmaz.
QString kitapBicimi(const QString& dosyaYolu);

// Sunucuya gitmeden: PDF ise (uzantı .pdf ya da ilk 5 baytı "%PDF-"; S37, imza boyuttan önce) "pdf_yalniz_sahip"
// (PDF_YALNIZ_SAHIP); kitapBicimi boşsa (uzantı .epub/.txt/.md/.markdown/.textpack/.zip değil; büyük/küçük harf fark
// etmez) ya da yol klasörse BICIM_DESTEKLENMIYOR; Markdown paketi `PK\x03\x04` ile başlamıyorsa DOSYA_OKUNAMADI, ilk ZIP
// girdisi `mimetype` = `application/epub+zip` ise (adı değiştirilmiş EPUB) BICIM_DESTEKLENMIYOR; dosya boşsa,
// okunamıyorsa ya da 200 MiB'tan büyükse KitapHatasi.
void kitapDosyasiniDenetle(const QString& dosyaYolu);

// Dosyaya sahip olma kanıtının özeti (G7): sha256(tuz baytları ‖ aralıkların baytları, verildiği sırayla), küçük harf
// hex. Aralık dosyanın dışına taşıyorsa, toplamı dosyadan büyükse ya da dosya okunamıyorsa boş (kanıt yok sayılır).
// Dosya parça parça okunur.
QString kanitOzeti(QFileDevice& dosya, const Kanit& kanit);

// İçerik sunucuda zaten varsa (yanıtta `kanit`) dosya yüklenmez, önce kanıtlanır: doğruysa tek parça gitmeden biter.
// Reddedilen (400/409), hesaplanamayan ya da dosya özetten sonra değiştiği için gönderilmeyen kanıtta aynı oturuma
// tam yükleme sürer, hata çıkmaz; yanıtı gelmeyen ya da oturumu bulunamayan (404) kanıtta yükleme yeniden başlatılır.
// Önce kitapDosyasiniDenetle; sunucuya biçim olarak kitapBicimi gider. Döner: kitap kimliği. Sunucu kitabı oluşturduysa Ilerleme'nin false'u artık sayılmaz.
// Oturum sunucuda düşünce (404) yeniden başlatmadan önce Ilerleme sorulur: iptal edildiyse hiçbir istek çıkmaz.
// acikOturum: sunucuda açılan yükleme oturumunun kimliği; yükleme bitince boşalır, yarıda kalınca dolu kalır (aynı
// dosya kaldığı yerden sürebilir ya da KitapSunucusu::yuklemeIptal ile kapatılır). Doğru kanıta gelen 413 kota_doldu'da
// da dolu kalır: bu dosya paya sığmaz, çağıran oturumu kapatmalıdır.
QString kitapYukle(KitapSunucusu& sunucu, const QString& dosyaYolu, const QString& gorunenAd, const Ilerleme& ilerleme,
                   QString* acikOturum = nullptr);

// `kok/.indirme/<kitap>` altında dosya dosya indirir; SHA'sı tutan dosya atlanır, yarım dosya boyundan sürer; cihazdaki
// kurulu paketin (`kok/<kitap>`) SHA'sı ve boyu tutan dosyası ağa çıkmadan oradan kopyalanır (büyüyen paket v3'te yalnız
// yeni bölümler ve book.json iner; kurulu kopyaya dokunulmaz, açık okuyucu okumaya devam eder). Hepsi doğrulanınca
// `kok/<kitap>`'a taşır; orada eski paket varsa önce `kok/.eski-<kitap>`'a alınır, sonra silinir (yarıda kalan
// `.eski-*` her çağrının başında süpürülür). Döner: kurulan paketin özeti (indirme sürerken paket büyüdüyse
// beklenenOzet'ten yenidir).
//
// İlk manifestin paketOzeti beklenenOzet'ten farklıysa hiçbir dosya istenmeden KitapHatasi (kod PAKET_OZETI_DEGISTI);
// manifestin (ilk ya da yeniden istenen) bicimSurumu enBuyukBicim'den büyükse ondan sonra hiçbir dosya istenmeden
// KitapHatasi (kod YENI_BICIM_GEREKLI, GUNCELLE): kurulu kopya yerinde kalır.
// Bir dosyanın SHA'sı ya da boyu manifestle tutmazsa (paket indirilirken büyüdü: book.json değişti) manifest bir kez
// yeniden istenir: özet değişmişse yeni manifestle sürer (inen dosyalar yeniden kullanılır), değişmemişse ya da ikinci
// kez tutmazsa dosya silinir ve KitapHatasi. Manifestin paketOzeti kendi dosya listesinden farklıysa, bir yol paket
// klasöründen çıkıyorsa, nokta ile başlıyorsa ya da başka bir yolun klasörüyse, paket PAKET_DOSYA_AZAMI/
// PAKET_BOYUT_AZAMI'yı aşıyorsa ("paket_cok_buyuk") ya da bosYer toplam + YER_PAYI'ya yetmiyorsa ("yer_yok",
// YER_KALMADI) o manifestin hiçbir dosyası istenmeden KitapHatasi. Yer değiştirmeden önce bütün ağacın (gizliler dahil)
// özeti manifestle karşılaştırılır. bosYer boşsa QStorageInfo; kök henüz yoksa var olan ilk üst klasör ölçülür.
QString paketIndir(KitapSunucusu& sunucu, const QString& kok, const QString& kitap, const QString& beklenenOzet,
                   const Ilerleme& ilerleme, const BosYer& bosYer = {}, int enBuyukBicim = INT_MAX);

// Sunucudaki paket kayıttakinden başka (paketIndir'in ilk manifesti beklenen özeti taşımıyor): büyüyen paket (v3)
// kayıttan önde olabilir (yayım ile kaydın eşitlenmesi arası). Kalıcı hata değildir; yeni kayıt yeni bir iş kurar.
inline const QString PAKET_OZETI_DEGISTI = QStringLiteral("ozet_degisti");
// Manifestin bicimSurumu paketIndir'in enBuyukBicim'inden büyük: hiçbir dosya istenmeden (Android YeniBicimGerekli).
inline const QString YENI_BICIM_GEREKLI = QStringLiteral("yeni_bicim");

// `kok/<kitap>` altındaki dosyalardan paket özeti (sunucudaki paket_ozeti ile aynı hesap); paket yoksa boş.
QString yerelPaketOzeti(const QString& kok, const QString& kitap);

// Kurulu özet işareti (A3-41, Android'le aynı `kok/<kitap>/.paket-ozeti`): denetimden geçen paketin özeti paketin içine
// gizli dosya olarak yazılır (yerel paket özetine girmez). Yeniden açılışta bütün ağaç okunmadan kurulu sürüm bilinir;
// kayıt bu arada değişmiş olsa da okunan kopya tanınır. İşaret yoksa, bozuksa ya da kimlik geçersizse boş.
QString kuruluPaketOzeti(const QString& kok, const QString& kitap);
// Geçici dosya + yeniden adlandırma; paket klasörü yoksa ya da yazılamazsa hiçbir şey yapmaz (işaretsiz kopyada
// yerel özet dosyalardan hesaplanır).
void kuruluOlarakIsaretle(const QString& kok, const QString& kitap, const QString& ozet);

// Yüklenen asıl dosyayı geçici dosyaya (QSaveFile) indirir; boyut tam ve yazma hatasızsa atomik olarak `hedefYol`'a
// taşır. Başarısızlıkta hedefteki eski dosya korunur.
void asilIndir(KitapSunucusu& sunucu, const QString& kitap, const QString& hedefYol, const Ilerleme& ilerleme);
// Asıl dosyanın SHA-256'sı (`sha`, ham) kitabın kimliğini veriyor mu (A1 m7): sunucunun kuralıyla (`kimlik_ozeti`)
// kimlik "u-" + onaltılık özetin ilk 32 hanesi; özet EPUB/TXT/PDF'te dosyanınki, md ve textpack'te
// sha256("okur-<biçim>:" + onaltılık sha). Biçim bilinmeden üçü de denenir. Kimlik bu biçimde değilse false.
// Android `asilKimlikleTutar` ile aynı.
bool asilKimlikleTutar(const QString& kitap, const QByteArray& sha);

} // namespace kelam

#pragma once

// Lügat panelinin sunumu (Android sozluk/ui/PencereSunumu.kt aktarımı) ve "Geçtiği yerler" satırları.
//
// Satır sırası (yukarıdan aşağı): doğrudan TDV (özet, boşsa tanım; TDV açılış sayısıyla), Herkul / Risale anlamı,
// Kubbealtı (ilk 3 anlam "n. …"; anlam yoksa giriş; Kubbealtı açılış sayısıyla), "(emin değil)" (TDV ya da Kubbealtı
// emin değilse), ilgili TDV (TDV açılış sayısıyla). yalnizKubbealti (TDV metnindeki kelime): yalnız Kubbealtı (ve emin
// değilse işaret), Kubbealtı yoksa Bulunamadı. Kubbealtı'nda ilgili biçim varsa ilk anlam satırı odur ("Sübhâniyye: …"); üstteki
// bir bütünse (BakSonucu::butun, seçilen öbek) yalnız o yazılır: maddenin öbür anlamları bütünün değildir.
// Yükleniyor / Bulunamadı / Ulaşılamadı: (boş değilse Herkul) + ileti.

#include "cekirdek/okuma/SureSayaci.h"
#include "cekirdek/sozluk/SozlukBelgeleri.h"
#include "cekirdek/sozluk/SozlukModelleri.h"

#include <QHash>
#include <QList>
#include <QString>
#include <QStringList>

namespace kelam {

class Kulliyat;

inline const QString ARANIYOR = QStringLiteral("Aranıyor…");
inline const QString BULUNAMADI = QStringLiteral("Bulunamadı");
inline const QString ULASILAMADI = QStringLiteral("Sunucuya ulaşılamadı");
inline const QString EMIN_DEGIL = QStringLiteral("(emin değil)");
inline const QString SECIM_UZUN = QStringLiteral("Seçim uzun. En çok 6 kelime seçin.");
inline const QString OBEK_ARANIYOR = QStringLiteral("Sözlüklerde aranıyor…");
inline const QString OBEK_BULUNAMADI = QStringLiteral("Bu söz grubu Kubbealtı'nda ve TDV'de bulunamadı.");
inline const QString PARCALAR_BASLIGI = QStringLiteral("Kelimeleri tek tek");
inline const QString TDV_YOK = QStringLiteral("TDV'de yok");
inline const QString KUBBEALTI_YOK = QStringLiteral("Kubbealtı'nda yok");
inline const QString ANLAMI_BASKA = QStringLiteral("Sözlükte var, ama bu cümledeki anlamı farklı.");
inline const QString KARSILASTIRILAMADI = QStringLiteral("Cümledeki anlamıyla karşılaştırılamadı.");
// Kelime kartında (Tekrar), madde içi deyimin manası cihazda saklı değilken; %1 maddenin başlığı.
inline const QString ICINDE_GECIYOR = QStringLiteral("Bu söz %1 maddesinin içinde geçiyor.");
inline const QString HERKUL_ETIKETI = QStringLiteral("Herkul / Risale anlamı");

struct PencereSatiri {
    enum class Tur { Tdv, HerkulAnlami, Kubbealti, EminDegil, IlgiliTdv, Ileti, Parca, DigerMadde, ObekDurumu, ParcalarBasligi, SozlukteYok, BaskaAnlam, KelimeBasligi, Ayrinti, Kok } tur = Tur::Ileti;
    QString baslik, metin;
    QStringList anlamlar;
    int sayi = 0;
    // Parca (söz öbeğinin parçası): maddesi (yoksa boş: kelimenin kendisi ve iletisi), öbekteki sırası, emin mi.
    // DigerMadde (öbekle aynı adlı öteki madde): maddesi, sözlüğünde kaçıncı (adSirasi).
    // Ayrinti (Tdv'nin hemen altında): tanımı kısa olan başlığın yazısının bulunduğu madde.
    // Kok (ötekilerin altında): kökün maddesi ve gösterilen anlamları (kapalı bağda yalnız adı).
    // Tdv, Kubbealti, IlgiliTdv: doluysa üstteki değil, altındaki kelimenin (KelimeBasligi) maddesi.
    QString site = {}, maddeId = {};
    int sira = -1;
    bool emin = true;
    int adSirasi = 0;
    QString ayirt = {};   // Tdv, IlgiliTdv, Kubbealti, DigerMadde: aynı adlı maddelerden ayıran küçük satır; yoksa boş
    // Tdv, Kubbealti: söz öbeğinin maddesi; başlığı seçilenden başka olabilir, etikette değil kendi satırında büyük yazılır.
    bool buyukBaslik = false;
    QString dipnot = {};     // KARSILASTIRILAMADI (öbekte; tek kelimede PencereDurumu::karsilastirilmadi) ya da boş
    QString yonlendirme = {};   // Tdv, Kubbealti, BaskaAnlam: başlığın altındaki "“…” başlığı bu maddeye gönderiyor." ya da boş
    bool ikinci = false;     // Kok: kökün kökü
    bool araniyor = false;   // ObekDurumu: arama sürüyor
    bool operator==(const PencereSatiri&) const = default;
};

// Cümledeki anlam (anlamSira) önce, kendi numarasıyla. obek: sonuç seçilen söz öbeğinin maddesidir: buyukBaslik; anlamı cümleyle karşılaştırılamayan metnin
// dipnotu ("(emin değil)" yerine); öbür sözlük için BaskaAnlam ya da "TDV'de yok" / "Kubbealtı'nda yok".
// BakSonucu::kelimeMaddeleri doluysa üstteki mananın satırları (adı ustBaslik), altında her kelime için KelimeBasligi (adı) ve kendi
// satırları, kendi sayılarıyla (kelimeAcilislari: {TDV, Kubbealtı}, aynı sırayla). Herkul anlamı üstte kalır: çoğu kez bütünündür
// ("ehl-i dalâlet"). yalnizKubbealti'da yalnız Kubbealtı maddesi olanlar, üsttekinin adı da satırdır; basılan kelimeninki tek kalırsa
// başlık yoktur.
QList<PencereSatiri> pencereSatirlari(const PencereDurumu& d, const QString& herkulAnlami, bool yalnizKubbealti,
                                      int tdvAcilis, int kubbealtiAcilis, bool obek = false,
                                      const QList<std::pair<int, int>>& kelimeAcilislari = {});
// Kökü sorulacak Kubbealtı maddesi: basılan kelimenin kendi maddesi; üstteki madde onu içine alan sözünse ve kelimenin Kubbealtı maddesi
// yoksa hiçbiri (tasarım 2027-01-01 §1.3).
std::optional<QString> kokuSorulan(const BakSonucu& s);
struct KokGosterimi {
    QString maddeId, baslik;
    QStringList anlamlar;   // Kubbealtı satırındaki gibi ("1. …", anlam yoksa giriş)
};
// Yakın kök en çok 3 anlamıyla, onun kökü yalnız ilk anlamıyla; kapalı bağda anlam yoktur.
QList<KokGosterimi> kokGosterimleri(const QList<KokMaddesi>& kokler);
// `ustundekiler` satırlarının altına eklenecek kök satırları; penceredeki (üstte ya da kelimelerin altında) Kubbealtı maddesi yinelenmez.
// Hemen üstte başka kelimenin manası varsa önüne basılan kelimenin adı (KelimeBasligi) konur: kök onun sanılmasın.
QList<PencereSatiri> kokSatirlari(const QList<KokMaddesi>& kokler, const BakSonucu& s, const QList<PencereSatiri>& ustundekiler = {});

// Üstteki mananın adı: bütünün metindeki yazılışı (gelmediyse maddesinin başlığı), bütünün maddesi yoksa basılan kelime.
// kelimeMaddeleri boşsa boş.
QString ustBaslik(const BakSonucu& s);

// "Sübhâniyye: Sübhâna âit…". Metni numaralı anlamlardan oluşuyorsa ("1. …; 2. …") cümleye uyan (sira) öne alınır, metin değişmez.
QString bicimSatiri(const KubbealtiBicim& b, std::optional<int> sira = std::nullopt);

// Maddesi olmayan söz öbeğinin (tasarım 2026-12-24 §5) parçası: kelime ve kayıtsız bakışının durumu.
struct ObekParcasi {
    QString kelime;
    PencereDurumu durum;
};
// Öbeğin kendi maddesinin araması. Sorulamadi: çevrimdışı ya da sözlük kapalı, durumu yazılmaz. AnlamiBaska: maddesi var,
// anlamı cümledeki değil.
enum class ObekAramasi { Sorulamadi, Araniyor, Bulunamadi, AnlamiBaska };
// Öbeğin satırları: (Herkul), aramanın durumu ve "Kelimeleri tek tek" başlığı, parçalar sırayla (Kubbealtı, yoksa TDV; kısa
// anlam; aynı madde bir kez). Bakılan parça "Aranıyor…", bulunamayan ve ulaşılamayan kendi iletisiyle; gösterilecek hiçbir anlam
// yoksa yalnız aramanın durumu (yazılmıyorsa `ileti`). Parçaların hepsi aynı maddeye çıksa da "bulunamadı" denir, madde parça
// olarak durur; yalnız eski sunucuda (`eskiObek`: öbeğin kendisi) başlığı bütün öbekse denmez. AnlamiBaska'da durum yerine en
// altta `baska`nın maddeleri (BaskaAnlam; ANLAMI_BASKA ilkinde bir kez).
QList<PencereSatiri> obekSatirlari(const QList<ObekParcasi>& parcalar, const QString& herkulAnlami, ObekAramasi arama,
                                   const QString& ileti, const BakSonucu& baska = {}, const QString& eskiObek = {});

// Satırlarda TDV metni görünen maddeler (okuma süreleri; kayıt tasarımı B2/B3). Yalnız adı yazan satır (ilgili madde, anlamı ya
// da ayırt eden metni gelmeyen madde) TDV metni değildir. d: tek kelimenin (ya da maddesi olan öbeğin) sonucu.
QList<TdvMaddesi> gorunenTdvMaddeleri(const PencereDurumu& d, const QList<PencereSatiri>& satirlar);

// Etiketin sonuna açılış sayısı; 0 (ya da eksi) ise yazılmaz.
QString sayili(const QString& etiket, int sayi);
// Satırın panel etiketi (sayısız): "TDV · <BAŞLIK>", "KUBBEALTI · <BAŞLIK>", "İlgili TDV maddesi: <BAŞLIK>", "Ayrıntısı: <başlık>", "Kökü: <BAŞLIK>", "Onun kökü: <BAŞLIK>",
// "Herkul / Risale anlamı", "(emin değil)"; parçada maddesinin etiketi (maddesizse kelime); buyukBaslik'ta yalnız sözlüğün adı; öbürlerinde boş. Başlık
// Türkçe büyük harfle.
QString satirEtiketi(const PencereSatiri& s);

// Türkçe küçük/büyük harf (I ↔ ı, İ ↔ i); ICU'suz Qt'de de aynı sonucu verir.
QString turkceKucuk(const QString& s);
QString turkceBuyuk(const QString& s);
// Panelin "→ kök" yazısı: görünen biçimin Türkçe küçük harfi; katlısı tıklanan kelimeninkiyle aynıysa boş
// ("tefekkürün" → "tefekkür"; "İhlâs" / "İHLÂS" → "").
QString kokYazisi(const QString& gorunen, const QString& kelime);

// "Geçtiği yerler" satırı. Külliyat okur (kitap bilgisi ve bölüm): GUI iş parçacığında çağrılmaz.
struct GecisYeri {
    QString etiket, alinti;
    int uzunluk = 0;   // bölüm metninde kelimenin uzunluğu (işaret); bulunamazsa katlı yazılışın uzunluğu
    bool acilir = false;   // kitap bu bilgisayarın külliyatında var (yoksa satır edilgin: okuma ekranı açılmaz)
};
// adlar: eklenen kitapların bilinen adları (VeriVekili::eklenenKitapAdlari); kitap bu bilgisayarda yoksa etiket odur.
GecisYeri gecisYeri(const Kulliyat& k, const Bakis& b, const QHash<QString, QString>& adlar = {});
// "Sözler · s. 312" (bakışın basılı sayfası); basılı sayfa numarası yoksa "Sözler · Bölüm 4" (bolum + 1); kitap
// bulunamazsa kitap kimliği (eklenen kitapta adı, o da bilinmiyorsa "Silinmiş kitap"). Bölüm okunamazsa "Sözler · Bölüm n".
QString gecisEtiketi(const Kulliyat& k, const Bakis& b, const QHash<QString, QString>& adlar = {});
// cevreMetin'de bakılan kelimeden (katliYazilis) önceki en çok 3 kelime + "…"; önünde kelime yoksa kelime ve sonraki
// en çok 2 kelime + "…"; tırnak içinde: “arada kalan zaman…”. Kelime bulunamazsa metnin ilk 3 kelimesi; metin boşsa boş.
QString gecisAlintisi(const Bakis& b);
// Kelimeler ekranının tekrar kartı: cevreMetin'de bakılan kelime (gecisAlintisi'ndeki gibi bulunur; bulunamazsa ilk
// kelime) ve iki yanında en çok 4'er kelime, metnin kendi noktalamasıyla; kesilen yanda "…", tırnak içinde:
// “…çünkü arada kalan zaman tefekkürün zamanıdır, ey insan; bil…”. Metnin sonuna varınca sondaki noktalama kalır.
// Metin boşsa boş.
QString kartAlintisi(const Bakis& b);

// Kelime kartının cümlesi (Tekrar): bakışın bütün çevresi, bakılan yazılış (söz öbeği olabilir) ayrı parçada. Çevre
// BAGLAM_KARAKTERI'nda kesildiği yanda yarım kalmış olabilecek kelime atılır, yerine "…" konur. Yazılış bulunamazsa metnin
// tamamı `once`dedir.
struct KartCumlesi {
    QString once, kelime, sonra;
    bool operator==(const KartCumlesi&) const = default;
};
KartCumlesi kartCumlesi(const Bakis& b);

// Kartın sözü; baslik yazılmış Kubbealtı maddesininki.
KartSozu kartSozu(const Bakis& b, const QString& baslik);

} // namespace kelam

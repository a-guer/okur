#pragma once

#include "cekirdek/kitaplarim/KitaplarimKaydi.h"

#include <QString>

namespace kelam {

// Kitaplarım kartının durum satırı (Android KartMetni.kt `kartMetni` ile aynı; ortak fikstür
// app/src/test/resources/kitaplarim/kart-metinleri.json). Boş: satır yok (kitap okunur, söylenecek bir şey yok).
// Aşama 1 kuralları EPUB/TXT'de değişmez. Sahibin eklediği PDF'te (Aşama 3, Görev 13):
// - `hata` → kaydın hata metni (boşsa "Dönüştürülemedi"); sunucunun metni yalnız PDF'te gösterilir;
// - paket bu sürüme yeni (yerel "guncelle") → "Bu kitap için Okur'u güncelle" (çeviri ilerlemesinin önünde);
// - kalıcı indirme hatası (yerel "hata" + yerelHata, A3-38) → yer yoksa YER_KALMADI, değilse INDIRILEMEDI;
// - `donusturuluyor` → "Dönüştürülüyor · 140/312 sayfa" (sayfa sayısı yoksa "Dönüştürülüyor…");
// - `duraklatildi` → her nedende aynı sade metin (nedeni sahip görür);
// - `hazir` ve inmiş: taranmış PDF'te her zaman kısa PDF_TARANMIS_KART (A3-43, A3-45; kontrol sayısının önünde; tek
//   satıra sığar), değilse kontrol > 0 → "2 sayfa kontrol edilmeli"; inmemişse indirme metinleri.
// Yalnız bu cihazda kalan kitapta (`yalnizBurada`) kaydın sunucudaki durumu artık geçersizdir: YALNIZ_BU_CIHAZDA; kopyayı
// bu sürüm okuyamıyorsa "Bu kitap için Okur'u güncelle".
QString kartMetni(const KitaplarimOgesi& o);

// Kartın ipucunda ve erişilebilir açıklamasında söylenen tam durum metni (Android `kartAciklamasi`; ortak fikstürün
// `aciklama` alanı): taranmış PDF'in kısa kart metni yerine tam PDF_TARANMIS (A3-45), öbürlerinde kartın metni.
QString kartAciklamasi(const KitaplarimOgesi& o);

// Durum satırı hata renginde mi: sunucunun dönüştüremediği kitap ya da PDF'in kalıcı indirme hatası.
bool kartHatali(const KitaplarimOgesi& o);

// Kart okumayı açar mı. Diskte denetlenmiş okunabilir kopya gerekir: yerel "hazir", ya da kalıcı indirme hatası ve
// "guncelle" (A3-42: sunucu kitabı daha yeni biçime çıkardı, eldeki kopya okunur kalır) iken kopyaVar. EPUB/TXT ayrıca
// sunucuda hazır olmalı (Aşama 1); PDF'in biten bölümleri çeviri sürerken, duraklamışken ya da yarıda kalmışken de
// okunur. Yalnız bu cihazda kalan kitapta kaydın durumuna bakılmaz.
bool kitapAcilir(const KitaplarimOgesi& o);

// Kitap rafta gösterilir mi: yalnız bu cihazda kalan kitabın paketi inmemişse ne açılır ne indirilir, satırı gizlenir
// (silinmiş sayılmaz: notları ve kaydı durur).
bool raftaGosterilir(const KitaplarimOgesi& o);

} // namespace kelam

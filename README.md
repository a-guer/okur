# Okur masaüstü

Okur, Risale-i Nur ve Herkul külliyatını okumak için bir masaüstü uygulamasıdır: kütüphane, okuma, notlar ve
vurgular, sözlük, okuma planı ve okuma ormanı. Qt 6 (Qt Quick) ve C++20 ile yazılmıştır; Linux (Arch/CachyOS,
Debian 13) ve macOS (Apple Silicon ve Intel) üzerinde derlenir. Aynı derlemeden ikinci bir uygulama çıkar: **Okur Sunum**,
bir kitap üzerine birlikte konuşurken kullanılan salt okunur okuyucu (`masaustu/sunum/`); kendi paketiyle gelir.

Bu depo, uygulamanın özel geliştirme deposundan alınmış geçmişsiz bir anlık görüntüdür. Yalnız masaüstü
derlemesinin ve testlerinin ihtiyaç duyduğu dosyaları içerir.

## İçerik

| Yol | Ne |
|---|---|
| `masaustu/` | Uygulamanın kaynağı, testleri, araçları ve paketleme dosyaları |
| `app/src/main/res/values/activation_strings.xml` | Android'le ortak onay metinleri |
| `app/src/test/resources/` | Sözlük ve külliyat sınama dosyaları |
| `forest-art/src/main/assets/kaykit/` | Orman modelleri ve dokusu (CC0, `LICENSE.txt`) |
| `docs/masaustu/tasarim/` | Ekran tasarımları; tema testleri renkleri buradan okur |

## Özel varlıklar

Herkul külliyatı, kapaklar ve Herkul yazı tipleri (Souvenir ailesi, Shaikh Hamdullah Mushaf) bu depoda yoktur:
lisansları açık dağıtıma izin vermez. Varsa depo dışı bir varlık paketinden alınırlar. Paketi depo köküne
`okur-varliklar/` adıyla koyun (`.gitignore`'dadır) ya da yerini `KELAM_VARLIK_DIZINI` ortam değişkeniyle
(CMake'te `-DKELAM_VARLIK_DIZINI=…`) verin. Paketin düzeni:

```
okur-varliklar/
  res/font/herkul_*.ttf          (altı yazı tipi)
  assets/herkul/corpus/, covers/ (külliyat ve kapaklar)
```

Paket yoksa uygulama yine derlenir: Herkul yazı tiplerinin yerine Lora (OFL) gömülür, külliyat gelmez
(kütüphane boştur). Bu varlıklara muhtaç testler nedenleriyle atlanır (`Özel varlık yok: …`). Paket varken
`KELAM_KABUL_ZORUNLU=1` verin: o zaman atlanmazlar, düşerler. CI'ın paketi alması ve paketsiz koşu:
`masaustu/paket/VARLIK-PAKETI.md`.

## Derleme

Gerekenler: CMake 3.21+, Ninja, Qt 6.8 ya da üstü (qtbase ve özel başlıkları, qtdeclarative, qtshadertools),
QtKeychain (Qt 6), OpenSSL 3. Tam paket listeleri `.github/workflows/masaustu.yml` içindedir.

```sh
cmake -S masaustu -B yapi -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build yapi
./yapi/src/kelam-okur
./yapi/sunum/okur-sunum
```

Testler:

```sh
cmake -S masaustu -B yapi-test -G Ninja -DCMAKE_BUILD_TYPE=Debug -DKELAM_TESTLER=ON
cmake --build yapi-test
cd yapi-test && QT_QPA_PLATFORM=offscreen ctest --output-on-failure -LE "yavas|canli"
```

Paketler: Arch için `masaustu/araclar/arsiv-olustur.sh` ve `masaustu/paket/PKGBUILD`, macOS için
`masaustu/paket/mac-derle.sh`. Kurulum adımları `masaustu/paket/KURULUM.md` içindedir. CI aynı adımları
`.github/workflows/masaustu.yml` ile koşar.

## Bağlantı dosyası

Kütüphane, okuma, notlar ve orman çevrimdışı çalışır. Hesap ve eşitleme, sözlük ve okuma planı ise bir sunucu
ister. Sunucu adresleri ve yöneticinin açık anahtarı bu depoda yoktur. Bunlar, okuma grubunun sorumlusunun verdiği
`okur-baglanti.json` dosyasıyla gelir:

```json
{ "tur": "okur-baglanti", "surum": 1,
  "kayitSunucusu": "http://100.64.0.1:8787/", "sozlukSunucusu": "http://100.64.0.1:8790",
  "yoneticiAnahtari": "B…=" }
```

Dosyayı **Ayarlar › Eşitleme › Bağlantı dosyası › İçe aktar…** ile yükleyin. Adres yukarıda yalnız
örnektir. Geliştirme ve testlerde aynı değerler ortam değişkenleriyle de verilebilir: `KELAM_SUNUCU`,
`KELAM_SOZLUK_SUNUCU`, `KELAM_YONETICI_ANAHTARI`.

## Lisans

GPL-3.0 (`LICENSE`). Orman modelleri ve dokusu CC0'dır (`forest-art/src/main/assets/kaykit/LICENSE.txt`).
Depodaki yazı tiplerinin (Lora, Literata, Plus Jakarta Sans; SIL OFL 1.1) lisansları kendi klasörlerindedir.

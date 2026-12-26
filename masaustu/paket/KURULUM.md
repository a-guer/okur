# Okur masaüstü — kurulum (sürüm 0.5.0)

Arşiv `kelam-okur-masaustu-0.5.0.tar.gz` kaynak kodu, Herkul külliyatını, yazı tiplerini ve orman modellerini
içerir. Uygulama kendi bilgisayarınızda, tek komutla kaynaktan derlenir. İnternet yalnız bağımlılıkları ve Anytype
motorunu indirmek için gerekir.

**Anytype motoru:** Okur'un not defteri Anytype'ın açık kaynak motoruyla (anytype-heart) çalışır. Derleme sırasında
motorun sabit bir sürümü GitHub'dan indirilir, SHA-256 özeti doğrulanır ve uygulamayla birlikte kurulur. Motor
Any Association'ın Any Source Available License 1.0 lisansıyla dağıtılır; lisans metni uygulamanın yanındadır
(Linux: `/usr/share/licenses/kelam-okur-masaustu/anytype-ASAL-1.0.md`, macOS: `Okur.app/Contents/Resources/licenses/`).

## CachyOS (Arch Linux)

Önce derleme araçları (bir kez): `sudo pacman -S --needed base-devel`. `makepkg`'i **root olarak
çalıştırmayın**; normal kullanıcıyla çalıştırın, gerektiğinde kendisi `sudo` ister.

1. `kelam-okur-masaustu-0.5.0.tar.gz` ile `kelam-okur-masaustu-0.5.0.PKGBUILD` dosyalarını aynı klasöre koyun
   (ör. `~/Indirilenler/kelam`). makepkg bu klasörde `src/` ve `pkg/` açar; paylaşılan bir klasörde
   çalıştırmayın.
2. O klasörde:

   ```sh
   makepkg -si -p kelam-okur-masaustu-0.5.0.PKGBUILD
   ```

   `-s` eksik bağımlılıkları pacman ile kurar (qt6-base, qt6-declarative, qt6-imageformats, qt6-svg,
   qtkeychain-qt6, openssl; derleme için cmake, ninja, qt6-shadertools), `-i` paketi kurar.
3. Uygulama menüde **Okur** olarak görünür; terminalden `kelam-okur`.

**Qt güncellemesinden sonra:** paket, derlendiği Qt'nin ara sürümüne bağlıdır (ör. Qt 6.12 ile derlendiyse
`qt6-base>=6.12` ve `<6.13`). Okur'un orman çizimi Qt'nin sürümler arasında değişebilen bir parçasını kullandığı için
Qt'nin ara sürümü yükselince (ör. 6.12 → 6.13) Okur yeniden derlenmelidir. Bu yüzden `pacman -Syu` qt6-base'i yeni ara
sürüme yükseltmek isteyip Okur yüzünden durursa önce `sudo pacman -R kelam-okur-masaustu` ile Okur'u kaldırın,
güncellemeyi bitirin, sonra yukarıdaki 2. adımla Okur'u yeniden derleyip kurun (okuma verileriniz silinmez).
Yeniden derlenmemiş bir Okur yine açılır, ama Orman ekranında ormanın yerine "Bu bilgisayarda orman çizilemiyor" yazar.

Kaldırmak: `sudo pacman -R kelam-okur-masaustu` (okuma verileriniz `~/.local/share/kelam-okur` içinde kalır).

## macOS

1. Arşivi açın (Finder'da çift tık) ve Terminal'de açılan klasöre geçin:

   ```sh
   cd ~/Downloads/kelam-okur-masaustu-0.5.0
   ./mac-derle.sh --kendim-icin
   ```

   Betik uygulamayı derler ve `masaustu/dagitim/` altına `Okur.app` ile `Okur.dmg` koyar. İlk derleme Qt indirildiği
   için uzun sürebilir.
   - **Apple Silicon:** betik Homebrew'u ister (yoksa nasıl kurulacağını söyleyip durur) ve `qt qtkeychain openssl@3 cmake
     ninja` formüllerini kurar. Uygulama, derlendiği Mac'in macOS sürümünü ya da yenisini ister.
   - **Intel:** Homebrew gerekmez; önce bir kez `xcode-select --install` ile Apple'ın derleme araçlarını kurun. Betik Qt'nin
     resmî ikilisini indirir, OpenSSL ve QtKeychain'i kaynaktan derler. Çıkan dosyanın adı `Okur-intel.dmg`'dir; uygulama
     macOS 13 ya da yenisini ister. Klasörün yolunda boşluk olmasın.
2. `Okur.dmg`'yi (Intel: `Okur-intel.dmg`) açıp **Okur**'u Applications klasörüne sürükleyin.
3. **İlk açılış:** uygulama imzasızdır. macOS açmak istemediğini sorarsa Finder'da Applications içinde
   **Okur**'a **sağ tık → Aç**, çıkan pencerede yine **Aç**. Bundan sonra normal açılır. (macOS 15 ve sonrasında "Aç" düğmesi çıkmazsa: Sistem
   Ayarları › Gizlilik ve Güvenlik › aşağıda "Okur" için **Yine de Aç**.)

## İlk açılış: bağlanma

Uygulama bağlanmadan açılmaz; parola yoktur, hesap ve cihaz adı Orman Takip'te tanımlanır.

1. Bilgisayar tailnet'e (Tailscale) bağlı olmalı; eşitleme sunucusu oradadır.
2. Uygulamada veri paylaşım onayını okuyup **Kabul ediyorum**'a basın.
   İlk açılışta uygulama bağlantı dosyasını ister: sorumlunun verdiği `okur-baglanti.json` dosyasını
   **İçe aktar…** ile yükleyin. Dosyayı sonradan da Ayarlar › Eşitleme › Bağlantı dosyası bölümünden
   içe aktarabilirsiniz.
3. Orman Takip'te **Cihaz ekle**: yeni hesap ya da var olan hesap seçilir, cihaz adı yazılır (ör. "Mac" ya da
   "CachyOS"). Takip 8 haneli, 30 saniyede bir değişen bir kod gösterir.
4. Bu kodu masaüstündeki Bağlan ekranına yazıp **Bağlan**'a basın. Kod süresi dolduysa Takip'teki yeni kodu
   yazın.
5. **Bağlandı** ekranı bir anahtar parmak izi gösterir. Orman Takip'te aynı parmak izinin göründüğünü
   denetleyin, Takip'te **Onayla**'ya dokunun, sonra masaüstünde **Devam**'a basın.
6. Ardından eşitleme onayı gelir; kabul ederseniz kaldığınız yerler telefonla eşitlenir.

Sorun olursa: "Cihaz sınırı doldu" → Orman Takip'ten kullanılmayan bir cihazı çıkarın.

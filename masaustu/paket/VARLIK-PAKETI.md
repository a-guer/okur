# Özel varlık paketi

Herkul külliyatı, kapaklar ve Herkul yazı tipleri açık depoda yoktur; lisansları açık dağıtıma izin vermez. Derleme
onları `okur-varliklar/` dizininden alır. Dizin yoksa Lora (OFL) gömülür ve külliyat gelmez.

## CI kipleri (`.github/workflows/masaustu.yml`)

| Kip | Ne zaman | Sınamalar | Çıktı |
|---|---|---|---|
| `depo-ici` | varlıklar depoda (özel depo) | kabul kapısı açık: varlığa muhtaç sınama atlanamaz | Arch: olduğu gibi; Mac ve ARM Linux: şifreli |
| `paketli` | `OKUR_VARLIK_ANAHTARI` (ya da `OKUR_VARLIK_BELIRTECI`) sırrı var | aynı | Arch: herkese açık depoda yalnız **şifreli** yayın paketi; Mac ve ARM Linux: şifreli |
| `paketsiz` | hiçbir sır yok (çatal, istek koşusu) | varlığa muhtaç sınamalar nedeniyle atlanır | Arch: adı `-PAKETSIZ-yayimlanmaz` ile biter; Mac ve ARM Linux: yüklenmez |

Paketli koşu herkese açık depodaysa günlük külliyat metni basmaz: düşen sınamanın yalnız sınama ve işlev adı görünür
(`masaustu/araclar/ci-ctest.sh`). Ayrıntı için aynı sınama paketle yerelde koşulur.

Sır varken her aksaklık (SHA-256 tutmaması, eksik içerik, indirme hatası) işi düşürür; koşu paketsize dönmez. Depo adı
sırrı tanımlı olup anahtarı yoksa da iş düşer.

## Kurulum

Özel geliştirme deposunda bütün bu adımları (iki depo, anahtarlar, sırlar, özet, ilk itme) tek komut yapar:
`masaustu/araclar/acik-depo-kur.sh`; önce `--prova` ile koşun. Paket değişince aynı komut yeni etiketi koyar. Elle yapmak için:

1. Paketi özel geliştirme deposundan üretin:
   ```sh
   masaustu/araclar/acik-depo-hazirla.sh --varlik-paketi /gecici/okur-varliklar
   tar -C /gecici --sort=name --owner=0 --group=0 --numeric-owner --mtime=@0 --mode=u=rwX,go=rX -cf - okur-varliklar | gzip -n > okur-varliklar.tar.gz
   sha256sum okur-varliklar.tar.gz
   ```
   Aynı içerik her makinede aynı özeti verir.
2. Dosyayı gizli bir depoya, kök dizine commit'leyip `varlik-1` ile etiketleyin. GitHub 100 MiB'ı aşan dosyayı reddeder;
   paket büyürse `split -d -a 3 -b 95M okur-varliklar.tar.gz okur-varliklar.tar.gz.` ile bölün (`.000`, `.001`…). Özet
   bölünmemiş dosyanındır.
3. SHA-256'yı `.github/actions/varlik-paketi/action.yml` içindeki `sha256` girdisinin `default` değerine yazıp commit'leyin.
   Paket değişince etiketi (`surum`) ve özeti birlikte değiştirin.
4. Açık deponun Actions sırları (adlar yer tutucudur; değiştirirseniz iş akışında da değiştirin):
   - `OKUR_VARLIK_ANAHTARI`: gizli deponun **salt okunur** dağıtım anahtarının (Settings › Deploy keys, yazma izni kapalı)
     özel yarısı; `ssh-keygen -t ed25519 -N ""` ile üretilir. Yalnız o depoyu okur. Eylem GitHub'ın sunucu anahtarını sabit
     bilir (`al.sh`); GitHub onu değiştirirse iş düşer ve satır belgesinden yenilenir.
   - `OKUR_VARLIK_BELIRTECI` (anahtar yerine): yalnız gizli depoya, yalnız *Contents: read* yetkili belirteç; paketi etiketin
     sürüm ekinden alır
   - `OKUR_VARLIK_DEPOSU`: gizli deponun adı (`sahip/ad`); günlükte gizlensin diye sır

Paketli çıktı ticari yazı tiplerini ve külliyatı içerir: herkese açık sürüm olarak yayımlanmaz.

## Şifreli paketler (Mac, Arch ve ARM Linux)

Herkese açık deponun iş çıktısını her GitHub kullanıcısı indirebilir. Paketler bu yüzden yalnız bizim `age` açık
anahtarımıza şifrelenmiş hâliyle çıkar:

| Çıktı adı | İçindeki dosya | Paket |
|---|---|---|
| `okur-masaustu-mac-sifreli` | `okur-masaustu-<sürüm>-mac.dmg.age`, `okur-sunum-<sürüm>-mac.dmg.age` | `mac-derle.sh`'nin iki dmg'si (Apple Silicon: `Okur.dmg`, `Okur-Sunum.dmg`) |
| `okur-masaustu-mac-intel-sifreli` | `okur-masaustu-<sürüm>-mac-intel.dmg.age`, `okur-sunum-<sürüm>-mac-intel.dmg.age` | aynı betiğin Intel Mac'teki dmg'leri (`Okur-intel.dmg`, `Okur-Sunum-intel.dmg`) |
| `okur-masaustu-arch-sifreli` | `kelam-okur-masaustu-<sürüm>-1-x86_64.pkg.tar.zst.age`, `okur-sunum-<sürüm>-1-x86_64.pkg.tar.zst.age` | mağazanın yayın paketleri: `arch-yayin-paketi.sh`, genel x86-64 tabanı, işlemci taraması |
| `okur-masaustu-linux-arm-sifreli` | `okur-masaustu-<sürüm>-linux-arm64.tar.gz.age` | `linux-arm-derle.sh`'nin arşivi (Asahi); iki uygulama aynı arşivdedir |

Her koşu Okur'u ve Okur Sunum'u tek derlemeden üretir; ikisi aynı çıktıyla iner, ayrı ayrı çözülür (ARM Linux'ta tek
arşivdir). Okur Sunum'un Arch paketi
Okur paketine bağımlıdır: mağazaya **önce** `kelam-okur-masaustu` konur.

Mac ve ARM Linux paketleri varlıklı her koşuda, Arch paketi yalnız herkese açık depodaki paketli koşuda şifrelenir. İşi
`masaustu/araclar/sifreli-cikti.py` yapar; `age` sürümü ve SHA-256'ları o dosyada sabittir. Yüklemeden hemen önce yüklenecek
dizinde yalnız o paketlerin bulunduğu, her birinin adının paketine uyduğu, tek alıcılı bir age dosyası olduğu, boyunun paketinkine uyduğu ve
içinde düz paket verisi olmadığı denetlenir. Anlık görüntü taraması (`acik-depo-hazirla.sh`) iş akışında bunlardan ve simge
dosyalarından (aşağıda) başka bir şifreli yolu, şifresiz yüklemeyi, önbellek ya da sürüm eylemini reddeder.

1. Anahtarı kendi makinenizde bir kez üretin (`acik-depo-kur.sh` bunu yapar: `~/.config/okur-yayin/okur-paket.txt`); özel
   anahtar oradan çıkmaz, depoya ve Actions sırlarına konmaz. Bütün paketler aynı anahtarla açılır:
   ```sh
   masaustu/araclar/sifreli-cikti.py age-indir ~/.cache/okur-age      # age ve age-keygen, özeti denetlenmiş
   (umask 077; ~/.cache/okur-age/age-keygen -o <özel-dizin>/okur-paket.txt)
   ```
2. Yalnız **açık** anahtarı (`age1…`) açık deponun Actions **değişkenine** (sır değil) koyun. Değişken yoksa ya da bozuksa Mac,
   Arch ve ARM Linux işleri derlemeye başlamadan düşer:
   ```sh
   ~/.cache/okur-age/age-keygen -y <özel-dizin>/okur-paket.txt | gh variable set OKUR_PAKET_ACIK_ANAHTARI -R <açık-depo>
   ```
   Yalnız Intel Mac paketi için bütün işleri koşturmayın: `gh workflow run masaustu.yml -R <açık-depo> -f isler=mac-intel`;
   yalnız ARM Linux paketi için `-f isler=linux-arm`
3. Koşu bitince (çıktı 7 gün durur) indirip çözün; özet, o işin günlüğündeki "Çözülünce beklenen SHA-256" ile aynı olmalı:
   ```sh
   # Mac (Intel paketi: adlarda "mac" yerine "mac-intel"; Okur Sunum: dosya adlarında "okur-masaustu" yerine "okur-sunum")
   gh run download <koşu> -R <açık-depo> -n okur-masaustu-mac-sifreli
   ~/.cache/okur-age/age -d -i <özel-dizin>/okur-paket.txt -o okur-masaustu-<sürüm>-mac.dmg okur-masaustu-<sürüm>-mac.dmg.age
   sha256sum okur-masaustu-<sürüm>-mac.dmg
   # Arch: adı değiştirmeyin, yalnız .age düşer (Okur Sunum: p=okur-sunum-<sürüm>-1-x86_64.pkg.tar.zst)
   gh run download <koşu> -R <açık-depo> -n okur-masaustu-arch-sifreli
   p=kelam-okur-masaustu-<sürüm>-1-x86_64.pkg.tar.zst
   ~/.cache/okur-age/age -d -i <özel-dizin>/okur-paket.txt -o "$p" "$p.age"
   sha256sum "$p"
   # ARM Linux: ad burada da değişmez; -n okur-masaustu-linux-arm-sifreli, p=okur-masaustu-<sürüm>-linux-arm64.tar.gz
   ```

### Simge dosyaları (çökme kayıtları)

Hata özetindeki `okur.1a2b3c4d+0x…` adreslerini yalnız o derlemenin simge dosyası kaynak satırına çevirir; aynı kaynaktan yeniden
derlemek yerini tutmaz. Her sürümün her mimarisi için sürüm boyunca saklanır, pakete ve herkese açık yere konmaz. Derleme betikleri
dosyayı paketin yanına bırakır; adları ve kullanımı `araclar/cokme_yeri.py`'nin başındadır.

CI'da her paketin simge dosyası paketin yanında, aynı anahtara şifreli yüklenir ve o da 7 gün durur: yayımlanacak paketle aynı
koşudan, birlikte indirilip çözülür. Mac'inki bir `.dSYM` paketidir, açılıp kullanılır (`tar -xzf`). Gizli depodaki Arch
koşusunda `.debug` paketin çıktısının içindedir.

| Çıktı adı | İçindeki dosya |
|---|---|
| `okur-masaustu-mac-simgeler-sifreli` | `okur-masaustu-<sürüm>-mac.dSYM.tar.gz.age`, `okur-sunum-<sürüm>-mac.dSYM.tar.gz.age` |
| `okur-masaustu-mac-intel-simgeler-sifreli` | `okur-masaustu-<sürüm>-mac-intel.dSYM.tar.gz.age`, `okur-sunum-<sürüm>-mac-intel.dSYM.tar.gz.age` |
| `okur-masaustu-arch-simgeler-sifreli` | `kelam-okur-masaustu-<sürüm>-1-x86_64.debug.age`, `okur-sunum-<sürüm>-1-x86_64.debug.age` |
| `okur-masaustu-linux-arm-simgeler-sifreli` | `okur-masaustu-<sürüm>-linux-arm64.debug.age`, `okur-sunum-<sürüm>-linux-arm64.debug.age` |

Özel anahtar kaybolursa yeni anahtar üretilip değişken değiştirilir ve iş yeniden koşulur.

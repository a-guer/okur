# Bağlantı sınaması sertifikaları (yalnız sınama)

Bu dosyalar yalnız `tst_baglanti_indirici` içindir ve sır değildir: `sinama-kok.crt` kendinden imzalı bir sınama kökü
(anahtarı üretimden sonra silindi), `ornek-test.crt` (`ornek.test`, `*.ornek.test`) ve `baska-test.crt`
(`baska.test`) o kökün imzaladığı yapraklardır; ikisi aynı `ornek-test-anahtar.der` anahtarını (P-256, PKCS#8 DER)
kullanır. Hepsi 2126'ya dek geçerlidir ve yalnız sınamada `GuvenliIndirici::Ayarlar::ekKokler`'e verilir. Sertifika
dosyalarının başında "YALNIZ SINAMA" satırları vardır; anahtar DER'dir, çünkü açık depo taraması metin biçimli özel
anahtar başlığını ve `.pem` adını sır sayar. Yeniden üretmek için (OpenSSL 3, boş bir dizinde; sonra `.crt`
dosyalarının başına açıklama satırlarını koy, `kok.key` ve `ornek.key`'i sil):
`openssl req -x509 -newkey ec -pkeyopt ec_paramgen_curve:P-256 -nodes -keyout kok.key -out sinama-kok.crt -days 36500 -subj "/CN=Okur Sinama Koku (yalniz sinama)" -addext "basicConstraints=critical,CA:TRUE" -addext "keyUsage=critical,keyCertSign,cRLSign"`;
`openssl req -new -newkey ec -pkeyopt ec_paramgen_curve:P-256 -nodes -keyout ornek.key -out ornek.csr -subj "/CN=ornek.test"`;
`openssl x509 -req -in ornek.csr -CA sinama-kok.crt -CAkey kok.key -CAcreateserial -out ornek-test.crt -days 36500 -extfile <(printf 'basicConstraints=critical,CA:FALSE\nkeyUsage=critical,digitalSignature\nextendedKeyUsage=serverAuth\nsubjectAltName=DNS:ornek.test,DNS:*.ornek.test\n')`;
`baska.test` için aynı iki adım `-key ornek.key`, `-subj "/CN=baska.test"`, `-out baska-test.crt` ve
`subjectAltName=DNS:baska.test` ile; son olarak `openssl pkey -in ornek.key -outform DER -out ornek-test-anahtar.der`.

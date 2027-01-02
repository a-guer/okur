#pragma once

// Çökme kaydı (kayıt tasarımı A4). kur() önceden açılmış bir dosya ve beş ölümcül sinyale işleyici hazırlar; çökünce işleyici
// sinyali, zamanı, izleri ve modüle göre adresleri yazar, sonra bizden önceki işleyiciyi (olağanı: sistemin çökme raporu, core
// dökümü) geri koyup sinyali ona bırakır. Program sürdürülmez, yeniden başlatılmaz. Yakalanmamış istisnada std::terminate
// önce türün adını saklar, sonra bilinen yoldan (libstdc++'ın stderr satırı, abort) gider: kayıt SIGABRT'ta yazılır.
//
// İşleyici yalnız sinyalde güvenli çağrılar yapar (write, sigaction, clock_gettime, raise…): bellek ayırmaz, kilit almaz, Qt
// kullanmaz. Tek istisna backtrace()'tir; bu yüzden ilk satır (sinyal ve çöken adres) ondan önce yazılmıştır ve takılırsa
// alarm() süreci en geç 1 saniyede aynı sinyalle bitirir.
//
// Adresler `okur.<yapı kimliğinin ilk 8 hanesi>+0x<bağlama adresi>` biçimindedir; araclar/cokme_yeri.py saklanan simge
// dosyasıyla kaynak satırına çevirir. Dosya yolu, ad ya da ileti yazılmaz.

#include <QByteArray>
#include <QList>
#include <QString>

#include <atomic>

namespace kelam::cokme {

// backtrace(3) biçiminde yığın yürüyücü; sınamalar takılan ya da çöken bir tane verir.
using YiginIslevi = int (*)(void**, int);

// Süreçte bir kez, GUI iş parçacığında. izler ve hesap: HataGunlugu'nunkiler (çökerken okunur). Dosya açılamazsa false: işleyici de kurulmaz.
bool kur(const QString& dosya, const QByteArray& surum, const std::atomic<quint64>* izler, const std::atomic<quint64>* hesap,
         YiginIslevi yigin = nullptr);

struct Kayit {
    QString surum;
    qint64 an = 0;
    QString tur;       // istisna türü, yoksa sinyalin adı (SIGSEGV)
    QString yer;       // "-" ya da `|` ile ayrılmış en çok 5 adres: programın kendi kodu, ondan yeterince yoksa bütün modüller
    quint64 izler = 0;
    quint64 hesap = 0;   // çöken sürecin hesap izi (HataGunlugu)
};
// kur()'un dosyasındaki kayıtlar. Yarım kalmış ya da bozuk satır atlanır.
QList<Kayit> oku(const QByteArray& icerik);

// qFatal'dan önce: kaydın türü (yalnız sabit ad).
void turAyarla(const char* tur);

} // namespace kelam::cokme

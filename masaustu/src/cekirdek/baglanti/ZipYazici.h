#pragma once

// Okur'un `.textpack`'i (tasarım eki Karar B9, B20): sıkıştırmasız (STORED) ZIP, tarih 1980-01-01 00:00, ek alan yok,
// UTF-8 ad bayrağı, girdiler verildiği sırayla. Aynı içerik her zaman aynı baytları verir ve Android'in
// `textpackYaz`'ı (java.util.zip.ZipOutputStream) ile bayt bayt aynıdır: sürüm 10, bayrak 0x0800, veri tanımlayıcısı
// yok, merkezî dizinde "yapan sürüm" 10, açıklama yok. Ortak altın: app/src/test/resources/baglanti/
// {masaustu,android}-ornek.textpack (sunucu ikisini de dönüştürerek sınar).

#include <QByteArray>
#include <QList>
#include <QPair>
#include <QString>

namespace kelam::baglanti {

struct ZipGirdisi {
    QString ad;
    QByteArray veri;
};

// CRC-32 (IEEE 802.3, ZIP'in kullandığı): "123456789" → 0xCBF43926.
quint32 crc32(const QByteArray& veri);

// Girdiler 32 bit sınırlarına sığmalı (çağıran PAKET_AZAMI ile sınırlar); 65535'ten çok girdi yazılmaz.
QByteArray zipYaz(const QList<ZipGirdisi>& girdiler);

// `{"version":2,"type":"net.daringfireball.markdown","transient":false,"okur":{"baslik":…,"yazar":…}}`: anahtar sırası
// sabit; dizgelerde `"`, `\` ve U+0020 altı kaçırılır (\n \r \t \b \f, öbürleri \u00xx küçük harfle), gerisi olduğu
// gibi UTF-8 (Android `bilgiJson` ile aynı bayt).
QByteArray bilgiJson(const QString& baslik, const QString& yazar);

// Girdiler: `text.md` (UTF-8), `info.json`, `assets/<kimlik>` (resimler verildiği sırayla, uzantısız).
QByteArray textpackYaz(const QString& md, const QList<QPair<QString, QByteArray>>& resimler, const QString& baslik,
                       const QString& yazar);

} // namespace kelam::baglanti

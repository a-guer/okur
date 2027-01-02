#pragma once

// Külliyat okuyucusunun iç parçaları: bölüm metnini kuran MetinKurucu (HerkulCorpus.TextBuilder)
// ve Kotlin'in String/Char davranışını birebir taşıyan küçük yardımcılar.

#include "cekirdek/kulliyat/Modeller.h"

#include <QHash>
#include <QJsonValue>
#include <QStringList>

namespace kelam {

// Bölüm metnine ekler ve metindeki ofsetini bilen parçalar verir.
class MetinKurucu {
public:
    Parca parca(const QString& deger, ParcaTuru tur = ParcaTuru::Metin, const QString& anlam = {},
                bool kalin = false, bool egik = false, const QString& hedef = {})
    {
        Parca p{int(m_metin.size()), deger, tur, anlam, kalin, egik, hedef};
        m_metin += deger;
        return p;
    }
    void atla(const QString& deger) { m_metin += deger; }
    Parca satirSonu() const
    {
        Parca p;
        p.bas = int(m_metin.size());
        p.tur = ParcaTuru::SatirSonu;
        return p;
    }
    const QString& metin() const { return m_metin; }

private:
    QString m_metin;
};

namespace ic {

// Kotlin Char.isWhitespace (JVM: Character.isWhitespace || Character.isSpaceChar).
bool kotlinBosluk(QChar c);
// Kotlin CharSequence.isBlank (boş ya da yalnız kotlinBosluk).
bool kotlinBos(QStringView s);
// Kotlin String.trim().
QString kotlinKirp(QStringView s);
// Java Regex("\\s+") ile " " değişimi (\s = [ \t\n\x0B\f\r]).
QString javaBosluklariTekle(const QString& s);
// Kotlin'in `"$deger"` dizgi şablonu (null → "null", sayı, dizi, nesne).
QString kotlinMetni(const QJsonValue& deger);

// Dua, Arapça kitap ve tesbihat girdileri (IsaretliMetin.cpp): Herkul'ün +başlık+, >altbaşlık>,
// $vurgu$, *kalın* işaretli dizgileri.
void isaretli(const QJsonValue& deger, const QString& dil, MetinKurucu& metin, QList<Blok>& bloklar);
void tesbihat(const QJsonValue& deger, MetinKurucu& metin, QList<Blok>& bloklar);

// JSON metnindeki her nesnenin anahtarlarını yazıldığı sırayla verir; anahtar nesnenin JSON
// işaretçisidir ("" kök, "/pages/3/extras"). QJsonObject anahtarları sıraladığı için gerekir.
QHash<QString, QStringList> anahtarSiralari(QByteArrayView json);

} // namespace ic
} // namespace kelam

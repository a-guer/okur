#pragma once

// Anytype motoruyla (gRPC-Web) konuşmak için gereken en küçük protobuf (proto3) kodlayıcı/çözücü.
// Kitaplık yok: yalnız varint (0) ve uzunluk-önekli (2) alanları yazılır; okurken sabit genişlikli (1, 5)
// alanlar da tanınıp atlanır. Sıfır/boş değerler yazılmaz (proto3 varsayılanı); bu yüzden boş iç mesaj da yazılmaz.

#include <QByteArray>
#include <QList>
#include <QString>

#include <optional>

namespace kelam::anytype {

class ProtoYazici {
public:
    void varint(int alan, quint64 deger);         // 0 yazılmaz
    void metin(int alan, const QString& deger);   // boş yazılmaz; UTF-8
    void bayt(int alan, const QByteArray& deger); // boş yazılmaz
    void ic(int alan, const ProtoYazici& ic);     // boş iç mesaj yazılmaz
    void mantik(int alan, bool deger);            // false yazılmaz
    QByteArray bitir() const { return m_veri; }

private:
    void anahtar(int alan, int tel);
    void ham(quint64 deger);
    QByteArray m_veri;
};

class ProtoOkuyucu {
public:
    explicit ProtoOkuyucu(QByteArray veri);

    // Aynı alan birden çok geçerse sonuncusu kazanır (protobuf kuralı). Alan yoksa/türü uymuyorsa boş.
    std::optional<quint64> varint(int alan) const;
    QString metin(int alan) const;
    QByteArray bayt(int alan) const;
    QList<QByteArray> tekrarli(int alan) const;  // uzunluk-önekli alanın tüm geçişleri, sırayla
    ProtoOkuyucu ic(int alan) const;             // iç mesaj (yoksa boş ama geçerli okuyucu)
    bool gecerli() const { return m_gecerli; }

private:
    struct Alan {
        int numara = 0;
        int tel = 0;
        quint64 sayi = 0;
        QByteArray veri;
    };
    QList<Alan> m_alanlar;
    bool m_gecerli = true;
};

}  // namespace kelam::anytype

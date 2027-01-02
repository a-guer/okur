"""tst_sunum_sunucu'nun gerçek sunucusu: server/ kodunu 127.0.0.1'de, geçici dizinde, uydurma okurlarla açar.

Sunucunun kendi sınama yardımcıları kullanılır (server/test_sunum.SunumTemeli). Komutlar standart girdiden satır satır
JSON gelir, her birine tek satır JSON yanıt verilir; girdi kapanınca sunucu durur. İlk satır {"adres", "anahtar"}dır.

    python3 -B sunum_vekili.py <server dizini>
"""

import json
import sys
import unittest

sys.dont_write_bytecode = True
sys.path.insert(0, sys.argv[1])
YANIT, sys.stdout = sys.stdout, sys.stderr
import test_sunum as ts  # noqa: E402


class Vekil(ts.SunumTemeli, unittest.TestCase):
    def runTest(self):
        okurlar, sayac = {}, 0
        self.yanitla({"adres": self.base, "anahtar": ts.ANAHTAR})
        for satir in sys.stdin:
            k = json.loads(satir)
            is_, okur, sonuc = k["is"], okurlar.get(k.get("okur")), {}
            if is_ == "okur":
                okurlar[k["okur"]] = self.hesap(k["okur"].lower())
            elif is_ == "izin":
                self.assertEqual(200, self.izin(okur, acik=k["acik"], ad=k["okur"])[0])
            elif is_ == "onay":
                self.assertEqual(200, self.sync_consent(okur, accepted=k["acik"])[0])
            elif is_ == "yaz":
                degisiklikler = []
                for d in k["degisiklikler"]:
                    sayac += 1
                    degisiklikler.append(self.change(d["key"], self.hlc(ts.SAAT + sayac), d["doc"], d["ns"], d["doc"] is None))
                for i in range(0, len(degisiklikler), 100):
                    self.it(okur, *degisiklikler[i:i + 100])
            elif is_ == "kitap":
                sonuc["kitap"] = self.hazir_kitap(okur)
            elif is_ == "paylas":
                self.assertEqual(200, (self.paylas if k["acik"] else self.birak)(okur, k["kitap"])[0])
            elif is_ == "dokum":
                sonuc["dokum"] = ts.ozet("\n".join(self.dokum()))
            else:
                self.fail(is_)
            self.yanitla(sonuc)

    @staticmethod
    def yanitla(sonuc):
        YANIT.write(json.dumps({"tamam": True, **sonuc}) + "\n")
        YANIT.flush()


if __name__ == "__main__":
    sys.exit(not unittest.TextTestRunner(stream=sys.stderr).run(Vekil()).wasSuccessful())

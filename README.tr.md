<p align="center"><img src="assets/logo.svg" width="96" alt="FastDoc logosu"></p>

<h1 align="center">FastDoc</h1>

[English](README.md) | **Türkçe**

[![CI](https://github.com/barlasardic/fastdoc/actions/workflows/ci.yml/badge.svg)](https://github.com/barlasardic/fastdoc/actions/workflows/ci.yml)

Çok hafif PDF görüntüleyici (C++17 + Qt Widgets + Poppler). Pardus ve diğer Debian tabanlı sistemlerdeki akıllı tahtalar ve düşük donanımlı bilgisayarlar için yapıldı.

- Açılıp kapanan sayfa listesiyle **kesintisiz kaydırma**
- Butonlar, dokunmatik pinch ya da Ctrl+tekerlek ile **yakınlaştırma**
- Sayfa numarası yazarak **sayfaya gitme**
- **Kaldığı yerden devam**: PDF, en son kapatıldığı yerden açılır (son 50 dosya; yalnızca bu bilgisayarda, `~/.local/share/fastdoc/recent.ini` içinde tutulur)
- **Son açılanlar**: dosyasız açıldığında son açtığınız PDF'leri listeler; dokununca açılır
- **Kalem ve silgi**: sayfanın üstüne siyah kalemle yazılır (çizimler kaydedilmez, PDF değişmez)
- **İçindekiler bağlantıları**: PDF'in içindeki bağlantılara dokununca o bölüme gider
- Sayfalar arka planda hazırlanır: **pencere donmaz**, sonraki sayfa siz geçmeden hazır olur
- **Yeni sürüm uyarısı**: yeni sürüm çıkınca araç çubuğunda gösterir, kendiliğinden bir şey kurmaz
- İnternetsiz çalışır, **boştayken CPU kullanmaz**

## Neden

Pardus'lu akıllı tahtada denediğimiz her PDF okuyucu, hafif olduğu söylenenler bile, kasıyordu. FastDoc bunu çözmek için var: bir tahtanın ihtiyacı olanı (okuma, kaydırma, yakınlaştırma, sayfaya gitme, üstüne yazma) yapar, fazlasını yapmaz.

## Kurulum

```sh
curl -fsSL https://raw.githubusercontent.com/barlasardic/fastdoc/main/install.sh | sh
```

Betik şunları yapar:
- Eksikse derleme paketlerini `apt` ile kurar (sudo ister): `build-essential cmake pkg-config qt6-base-dev libpoppler-qt6-dev`.
- FastDoc'u Release kipinde derler ve `~/.local/bin/fastdoc` olarak kurar. Logosuyla birlikte uygulama menüsüne ve PDF'ler için "Birlikte aç" listesine ekler.
- Varsayılan PDF uygulamasını **değiştirmez**. Derleme başarısız olursa mevcut kurulum olduğu gibi kalır.

Seçenekler (`... | sh -s -- <seçenek>`):

| Seçenek | Etkisi |
|---|---|
| `--default` | FastDoc'u varsayılan PDF uygulaması da yap |
| `--python` | Bunun yerine eski Python/GTK sürümünü kur (karşılaştırma ya da geri dönüş için) |

## Komut satırı seçenekleri

| Komut | Etkisi |
|---|---|
| `fastdoc dosya.pdf` | PDF'i aç |
| `fastdoc --update` | GitHub'da yeni sürüm var mı bakar, yalnızca varsa yeniden kurar |
| `fastdoc --set-default` | Varsayılan PDF uygulaması yap (`xdg-mime`) |
| `fastdoc --version` | Sürümü göster |
| `fastdoc --help` | Kullanımı göster |

Ağ yalnızca sürüm kontrolü ve `--update` için kullanılır: uygulama açıldıktan sonra günde en fazla bir kez arka planda GitHub'daki sürüm numarasına bakılır (`curl` ile). İnternet yoksa sessizce geçilir. FastDoc sistem paketi olarak kurulduysa (`/usr/bin`), `--update` yalnızca yeni sürümü bildirir ve paketi güncellemenizi ister. Eski Python kurulumları `fastdoc --update` ile C++ sürümüne geçer.

## Kaldırma

```sh
curl -fsSL https://raw.githubusercontent.com/barlasardic/fastdoc/main/uninstall.sh | sh
```

## Kullanım

| İşlem | Nasıl |
|---|---|
| Gezinme | Sayfalar alt alta kesintisiz akar; tekerlek, dokunmatik kaydırma, `↑` `↓`, boşluk |
| Sayfa listesi (sol) | Buton veya `F9` ile aç/kapat; küçük resme dokununca o sayfaya gider |
| Sayfaya git | Kutuya numara yaz + Enter, ok butonları, `PgUp`/`PgDn`, `←`/`→`, `Home`/`End` |
| Yakınlaştır / uzaklaştır | `+` / `-` butonları, `+` `-` tuşları, Ctrl+tekerlek, dokunmatik pinch |
| Genişliğe sığdır | Buton veya `0` |
| Bölüme git | İçindekilerdeki satıra dokun (PDF'te bağlantı varsa; web adresleri açılmaz) |
| Kalem / silgi | Butonlar veya `K` / `S`; bırakmak için yeniden bas ya da `Esc`. Açıkken parmak kaydırmaz, yazar. Silgi yalnızca değdiği yeri siler |
| Aç | Buton veya Ctrl+O |

## Derleme (Release)

Bağımlılıklar (Debian / Pardus paket adları):

- Derleme: `build-essential cmake pkg-config qt6-base-dev libpoppler-qt6-dev`
- Çalışma: `libqt6widgets6 libpoppler-qt6-3`

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j"$(nproc)"
./build/fastdoc dosya.pdf
```

Gereksinimler: CMake ≥ 3.13, C++17 derleyici, Qt ≥ 6.4 (Widgets), poppler-qt6.

## Pardus paketi (.deb)

Çok sayıda tahtaya kurulum için (okul BT birimi, ETAP), `.deb` paketini **hedeflerin en eski sürümünde** (ör. Pardus 23) derleyin ve tahtalara o paketi kurun:

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX=/usr
cmake --build build -j"$(nproc)"
(cd build && cpack)                       # -> build/fastdoc_0.5.0_amd64.deb
sudo apt install ./build/fastdoc_0.5.0_amd64.deb
```

Hazır paket: CI her push'ta `.deb` paketini Debian 12'de (Pardus 23 ile aynı paketler) üretir (Actions → `fastdoc-deb` çıktısı); `v0.5.0` gibi etiketlerde paketi GitHub sürümüne ekler.

CPack, bağımlılıkları ikili dosyadan çıkarır (`dpkg-shlibdeps`). Paket `/usr/bin/fastdoc`, menü girişi ve simgeyi kurar. Varsayılan PDF uygulamasını değiştirmez; istenirse her kullanıcı `fastdoc --set-default` çalıştırabilir.

### Uyumluluk

| | Pardus 23 "yirmiuc" (Debian 12) | Pardus 25 "yirmibes" (Debian 13) |
|---|---|---|
| Qt 6 / poppler-qt6 | 6.4.2 / 22.12 | 6.8.2 / 25.03 |
| CMake | 3.25 | 3.31 |

- **Doğrulandı:** paket sürümleri resmî Pardus depo indekslerinden alındı (`depo.pardus.org.tr`, `*-deb` dalları, amd64). Pardus 25'teki `t64` kütüphaneleri eski adları `Provides` ile sağlıyor (`libqt6core6`, `libpoppler-qt6-3`). Bu yüzden Pardus 23'te derlenen bir paketin bağımlılıkları Pardus 25'te de karşılanıyor.
- **Doğrulandı:** Qt 6.10 + poppler-qt6 26.01 ile uyarısız derleniyor; `.deb` paketi CPack ile oluşuyor (Ubuntu 26.04).
- **CI ile doğrulandı:** Debian 12 (Qt 6.4.2, poppler 22.12) ve Debian 13 (Qt 6.8.2, poppler 25.03) üzerinde derleme ve ekransız duman testi; Debian 12 `.deb` paketinin ikisine de kurulması.
- **Doğrulanmadı:** gerçek bir Pardus/ETAP sisteminde derleme ve çalıştırma, gerçek tahta donanımında dokunmatik pinch ve kinetik kaydırma. Hedef tahtalardaki ETAP sürümü ve kurulu Qt kütüphaneleri bilinmiyor. Tahtalarda yeni bir Qt sürümü olduğunu varsaymayın.

## Performans

Ölçümler `tools/bench.cpp` (C++) ve `tools/bench_python.py` (Python 0.2.0, değiştirilmeden) ile yapıldı. İkisi de aynı senaryoları aynı koşullarda çalıştırır: 1000×700 pencere, genişliğe sığdırma, X11 (XWayland) üzerinde Xfce benzeri ortam, KDE entegrasyonu yok. Makine 16 çekirdekli bir masaüstü bilgisayardı ve dosyalar önbellekteydi; **akıllı tahta değil**. Tahtada mutlak süreler daha uzun olur; anlamlı olan karşılaştırmadır.

Test dosyaları: küçük metin PDF'i (3 sayfa), taranmış kitap (163 sayfa, 8 MB), büyük vektörel PDF (230 sayfa, 16 MB), büyük taranmış kitap (451 sayfa, 66 MB).

| | Python (GTK3) | C++ Qt 6 |
|---|---|---|
| Açılış → ilk sayfa, küçük PDF (5 ölçümün medyanı) | 576 ms | 305 ms |
| Açılış → ilk sayfa, 451 sayfalık tarama | 1011 ms | 318 ms |
| Sonraki sayfa, tarama 163 sf (medyan) | 131–137 ms, arayüz donuk | 2–3 ms (önceden hazır) |
| Sonraki sayfa, tarama 451 sf (medyan) | 311 ms, arayüz donuk | 2–4 ms |
| En uzun donma, 10 hızlı sayfa geçişi (451 sf) | 722 ms | 4 ms |
| En uzun donma, 4 adım yakınlaştırma (451 sf) | 204 ms | 5 ms |

### Bellek (MB)

Her hücre: açılıştan sonra PSS / tüm sayfalar gezildikten sonra PSS / tepe RSS. Koşullar yukarıdakiyle aynı.

| Dosya | Python (GTK3) | C++ Qt 6 |
|---|---|---|
| Küçük metin PDF'i (3 sf) | 60 / 78 / 123 | 31 / 39 / 89 |
| Taranmış kitap (163 sf) | 78 / 158 / 197 | 32 / 88 / 160 |
| Büyük vektörel PDF (230 sf) | 60 / 154 / 192 | 32 / 92 / 152 |
| Büyük taranmış kitap (451 sf) | 70 / 164 / 204 | 35 / 91 / 201 |

C++ rakamları son koddan (`src/common.h` içindeki bellek ayırıcı ayarlarıyla), Python rakamları değiştirilmemiş `fastdoc.py`'den. Tepe bellek Python ile yaklaşık aynı; sürekli kullanımdaki bellek belirgin biçimde düşük.

Notlar:
- "Sonraki sayfa" ölçümünde sayfalar arasında 300 ms okuma süresi bırakıldı; bu yüzden C++'ta sayfa arka planda önceden hazırlanmış oluyor. Bir sayfanın hazırlanmasından daha hızlı ilerlerseniz kısa süre bulanık bir önizleme (küçük resim varsa) ya da beyaz sayfa görürsünüz. Her iki durumda da arayüz donmaz.
- C++'ta yakınlaştırmadan sonra keskin görüntü, son adımdan 120–470 ms sonra gelir; bunun 150 ms'si hareketin bitmesini bekleyen bilinçli gecikmedir. Bu sürede mevcut görüntü ölçeklenerek gösterilir.
- PSS, paylaşılan kütüphane sayfalarını süreçler arasında bölüştürür; RSS bunları tam sayar.
- Qt 5 derlemesi de ölçüldü: hız aynı, ama bellek daha fazla (açılıştan sonra PSS yaklaşık 50 MB, tepe RSS 250 MB'a kadar). Bu yüzden FastDoc yalnızca Qt 6'yı hedefliyor.

## Nasıl çalışır

- Poppler belgesi **yalnızca** tek bir arka plan render iş parçacığında açılır ve kullanılır. Arayüz iş parçacığı belgeye hiç dokunmaz; bu yüzden aynı belge eşzamanlı kullanılmaz.
- Belge açılırken yalnızca sayfa boyutları okunur. Önce görünen sayfa, sonra görünen küçük resimler, en son düşük öncelikle sonraki sayfa hazırlanır.
- Her kaydırma, sayfa geçişi ve yakınlaştırma render kuyruğunu **baştan değiştirir**; eski istekler birikmez. Artık gerekmeyen ya da daha acil bir sayfayı bekleten render, Poppler'ın iptal geri çağrısıyla kesilir. Sonuçlar belge kimliği ve sayfa numarasıyla etiketlenir; eski bir sonuç yanlış belgeye ya da sayfaya çizilemez.
- Bitmap boyutu yakınlaştırmaya ve ekranın piksel ölçeğine göre belirlenir. Tam sayfa çok büyük olacaksa (yüksek zoom, 4K tahta) yalnızca görünen alan ve bir kenar payı hazırlanır.
- Hazırlanan sayfalar bayt sınırlı bir LRU önbelleğinde tutulur: en az 64 MB ya da büyük ekranlarda yaklaşık 4 ekranlık alan; küçük resimler için 8 MB.
- Belge değiştirilirken yenisi arka planda açılır. Eski belge, yenisi hazır olana kadar (ya da yenisi açılamazsa) kullanılmaya devam eder.

## Eski Python sürümü

`fastdoc.py` (Python + GTK3 + Poppler) karşılaştırma ve geri dönüş için korunuyor: `./install.sh --python`.

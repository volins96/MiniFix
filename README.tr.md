# MiniFix

Windows 11 için ücretsiz, açık kaynak ve hafif oyun araçları: mouse makrosu, klavye makrosu, Anti-AFK ve Auto-Farm tek bir küçük programda.

[English](README.md)

> **Bazı çevrim içi oyunlar ve sunucular makroyu yasaklar ve hesabını kapatabilir.** Kullanmadan önce oyunun kurallarına bak. MiniFix kendini hile korumasından gizlemez ve böyle bir özellik eklenmeyecek.

## Araçlar

- **Mouse makro**: Sol, sağ veya orta tuşa saniyede 5 ile 100 arası tıklar ya da tuşu basılı tutar (MiniFix her açıldığında kapalı gelir). Manuel ayarda tam hız, basılı kalma payı, değişken hız ve tıklama sınırı var.
- **Klavye makro**: Tuşları ve tıklamaları kaydeder. Her aksiyonu ve gecikmesini düzenleyebilirsin. Bir kez, belirli sayıda, tuş basılıyken veya tekrar basana kadar çalışır.
- **Anti-AFK**: Kendi hazırladığın tuş, tıklama, mouse hareketi ve bekleme adımlarını tekrarlar. Tekrar sayısı, süre veya sınırsız seçilir.
- **Auto-Farm**: Sen bir oyunu oynarken ikinci oyuna tıklama, tuş ve mouse hareketi gönderir. Her adımda tuşu seçtiğin süre kadar basılı tutup sonra bekleyebilir, örneğin taşı kırıp yenisini bekler. **Basılı tut**, seçtiğin tuşu sen durdurana kadar basılı tutar, örneğin kırık taş jeneratöründe. **Tarla**, Minecraft'ta en fazla 32 x 32 blokluk bir tarlayı biçip yeniden eker. İstersen sadece kırar veya sadece yerdekileri toplar. Kaç slotta tohum olacağını sen seçersin. Yürüme hızında çalışır, durdurursan kaldığı yerden devam eder (Minecraft Java 1.13 ve üstü). Farene ve öndeki oyuna dokunmaz. Her oyunda çalışmaz, bu yüzden önce **Dene**'ye bas. İkinci oyun ekranda açık kalmalı, küçültülmemeli. Minecraft başka pencereye geçince kendini duraklatır: bunu kapatmak için oyunda F3 ve P tuşlarına birlikte bas veya ücretsiz modumuz [No Pause Menu](https://www.curseforge.com/minecraft/mc-mods/no-pause-menu)'yü (Fabric) kullan.

Programda ayrıca:

- **Pencere kilidi**: İlk üç araç sadece seçtiğin oyunda çalışır. MiniFix her açıldığında kapalı gelir, seçtiğin oyun hatırlanır.
- **Panik tuşu**: Her şeyi anında durdurur, basılı tuşları bırakır. Sen değiştirene kadar F9 tuşudur.
- **Sesler**: Bir araç açılınca veya kapanınca kısa bir ses. MiniFix'in sesini veya kendi dosyanı kullanırsın. Sen açana kadar kapalıdır.
- **Profiller**: Her oyun için ayrı ayar, içe ve dışa aktarma.
- **Cihazlar**: Makroyu hangi fare veya klavyenin başlatabileceğini seçersin.
- İngilizce, Türkçe, İspanyolca ve Rusça, koyu ve açık tema, altı vurgu rengi.

## Kurulum

64 bit Windows 11 gerekir. [Yayınlar sayfasından](https://github.com/volins96/MiniFix/releases/latest) indirebilirsin. İki dosya var:

- `MiniFix-Setup.exe` programı senin kullanıcı hesabına kurar, yönetici izni istemez.
- `MiniFix.exe` kurulum olmadan çalışır. Ayarlar yanında dursun istersen (örneğin USB bellekte) aynı klasöre `portable.txt` adında boş bir dosya koy.

Dosyalar imzalı olmadığı için Windows ilk açılışta "bilinmeyen yayıncı" uyarısı gösterebilir.

## Bilmekte fayda var

- Makrolar MiniFix penceresinin içine asla tıklamaz. Başlat'a bas, sonra oyuna geç.
- Oyun yönetici olarak çalışıyorsa Windows normal programlardan gelen tuşları engeller. Böyle olunca MiniFix sana haber verir. MiniFix'i de yönetici olarak başlat.
- Bir araç çalışırken Windows kendiliğinden uyku moduna geçmez.
- Ayarlar iki kopya olarak saklanır. Dosya bozulursa MiniFix yedeği geri yükler ve sana haber verir.
- Pencereyi kapatınca MiniFix saatin yanında çalışmaya devam eder. Tamamen kapatmak için simgesine sağ tıkla.
- MiniFix günde bir kez GitHub'a yeni sürüm olup olmadığını sorar. Başka bir şey göndermez, kendini güncellemez.

## Lisans

Kod [GPL-3.0](LICENSE) lisanslıdır. MiniFix adı ve logosu bu lisansa dahil değildir, izinsiz kullanılamaz: [TRADEMARK.md](TRADEMARK.md).

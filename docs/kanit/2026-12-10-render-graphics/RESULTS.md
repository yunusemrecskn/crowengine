# Grafik API seçimi ve render ölçümleri — 10 Aralık 2026

Apple M4 (Mac16,12), macOS 27.2.1, AC güç. Her koşudan önce ısı durumu 0 beklendi; bütün
koşular 0'da bitti. Release, offscreen, 3 kare kuyruğu. Kaynak: `5b0cc1e` ve bu işin commit
edilmemiş değişiklikleri. macOS'ta Vulkan MoltenVK üzerinden çalışır: bu sonuçlar yerel
Windows/Linux Vulkan'ını kanıtlamaz. Ham veriler `build/` altındadır, depoya alınmadı.

İki yöntem kullanıldı:

- **Hızlı paket** (`tools/render_suite.py`, 720p, tam ölçüm, 3 tur): 26 Ekim tablosuyla aynı
  ölçüm kipi; dondurulmuş HEAD binary'siyle eşli karşılaştırma ve görüntü kapıları.
- **Eşli A/B** (`tools/render_ab.py`, 600 kare, `throughput` kipi, 3 tur): her turda her seçenek
  bir kez, sıra turdan tura döner. Oran, turların oranlarının medyanıdır; köşeli parantez en
  küçük ve en büyük tur. Ölçümler betiğin ilk sürümüyle alındı; depodaki sürüm aynı yöntemi
  komut satırı seçenekleriyle sunar.

## 1. Eski ölçümler ne kadar tutarlı?

HEAD (`5b0cc1e`) ile taze hızlı paket (54/54 koşu, görüntü kapıları geçti), 26 Ekim
tablosunun (git geçmişinde `1cfd44e`) 3 kare sütunlarıyla, FPS:

| Sahne | OpenGL 26 Eki → bugün | Metal | Vulkan |
|---|---|---|---|
| static 100k | 1731 → 1718 (−%0,8) | 2185 → 2212 (+%1,2) | 1659 → 1661 (+%0,1) |
| moving 100k | 708 → 722 (+%2,0) | 828 → 853 (+%3,0) | 781 → 808 (+%3,5) |
| sparse 100k | 2076 → 2066 (−%0,5) | 2418 → 2439 (+%0,9) | 2259 → 2262 (+%0,1) |
| multitex 10k | 344 → 349 (+%1,5) | 7594 → 7813 (+%2,9) | 4869 → 4651 (−%4,5) |
| lights 10k | **1683 → 6024 (3,58×)** | 5588 → 5747 (+%2,8) | **3497 → 3937 (+%12,6)** |
| glow 10k | 1385 → 1420 (+%2,5) | 2032 → 1984 (−%2,4) | 1393 → 1348 (−%3,2) |

- 18 hücrenin 16'sı ±%5 içinde: bu sahnelerde eski tablo hâlâ geçerli.
- OpenGL ve Vulkan ışık sayıları eskidi. 26 Ekim–5 Kasım değişiklikleri tek commit'te
  (`4f779a0`) olduğu için neden tek bir değişikliğe bağlanamadı.
- 29 Ekim 4K notunun "eski Metal" sütunu
  bugünkü varsayılanla tutarlı: static 1762/1748, moving 771/783, Y-sort 650/669, multitex
  4931/4929, glow 635/635. Lights 1328 hızlı `atan2` ile ölçülmüştü; aynı gün hassas `atan2`'ye
  geçildi (bugün 1100).
- Aynı nottaki adayların "moving +%18,7"si Metal 4 ya da hızlı sprite seçeneklerinden değil,
  adaylarla birlikte açılan GPU sırasından (`CROWENGINE_GPU_ORDER=1`) geliyordu; aynı binary
  içinde Metal 4 ve hızlı seçenekler moving'i değiştirmiyor (783 / 781 / 781, §3). Glow
  +%31,6 aynen tekrarlandı (635 → 836); kaynağı raster bloom.

## 2. Metal seçenekleri

Aynı binary, 10k/100k sprite (Y-sort 50k). Sütunlar sırayla eklenen seçeneklerdir: raster bloom,
hızlı sprite yolu, doğrusal sprite okuma.

| 4K | varsayılan | +raster | +yol | +doğrusal | raster | +yol | +doğrusal |
|---|---:|---:|---:|---:|---:|---:|---:|
| static | 1755 | 1753 | 1805 | 1839 | 1,004 | 1,037 | 1,054 |
| moving | 778 | 783 | 787 | 776 | 1,004 | 1,010 | 0,998 |
| ysort | 660 | 663 | 649 | 654 | 0,996 | 0,984 | 0,991 |
| multitex | 4868 | 4887 | 5010 | 4967 | 0,998 | 1,029 | 1,020 |
| glow | 632 | 826 | 831 | 832 | 1,305 | 1,314 | 1,316 |

| 720p | varsayılan | +raster | +yol | +doğrusal | raster | +yol | +doğrusal |
|---|---:|---:|---:|---:|---:|---:|---:|
| static | 2173 | 2150 | 2228 | 2114 | 0,988 | 1,023 | 0,974 |
| moving | 838 | 848 | 842 | 812 | 0,998 | 1,005 | 0,970 |
| ysort | 655 | 650 | 644 | 647 | 0,999 | 0,987 | 0,994 |
| multitex | 7611 | 7153 | 7031 | 7966 | 0,936 | 0,975 | 1,100 |
| glow | 1949 | 1623 | 1629 | 1660 | 0,841 | 0,840 | 0,851 |

Bloom geçiş noktası (glow 10k, raster/compute): 1600×900 0,927 [0,896..1,053], 1920×1080
0,923 [0,885..0,953], 2560×1440 1,117 [0,976..1,364], 4K 1,305, 720p 0,841.

Metal 4 API (4K, varsayılan / metal4 / legacy+hızlı): static 1748 / 1843 / 1854, moving
783 / 781 / 781, Y-sort 669 / 647 / 659, multitex 4929 / 5019 / 5066, lights 1100 / 1104 / 1099,
glow 635 / 836 / 835. Metal 4, aynı hızlı seçeneklerle legacy'den hızlı değil.

**Kararlar:** hızlı sprite yolu varsayılan (static +%2–4, multitex +%3; Y-sort −%1,3…1,6);
raster bloom 2560×1440 piksel ve üstünde (altında compute daha hızlı); doğrusal okuma kapalı
(720p'de static/moving −%3,5…4,8, multitex +%12,8 ama geniş aralık; 4K'da karışık); Metal 4
isteğe bağlı.

## 3. GPU sırası (doğrudan sprite akışı)

Aynı binary, varsayılan / `CROWENGINE_GPU_ORDER=1`:

| | Metal 720p | Metal 4K | Vulkan 720p | Vulkan 4K |
|---|---|---|---|---|
| static 100k | 0,990 [0,945..1,002] | 0,987 [0,946..1,036] | 1,002 [0,984..1,002] | 0,996 [0,994..0,999] |
| moving 100k | **1,219** [1,209..1,224] | **1,211** [1,199..1,217] | **1,221** [1,206..1,225] | **1,219** [1,190..1,222] |
| ysort 50k | 1,017 [1,014..1,027] | 1,014 [1,014..1,022] | 1,004 [1,004..1,006] | 1,011 [1,004..1,012] |

Moving'de kazanç işlemci tarafında: kare başına işlemci süresi Metal 1,00 → 0,77 ms, Vulkan
1,03 → 0,77 ms; yükleme (3125 KiB/kare) ve çizim sayısı (10) aynı. **Karar:** destekleyen
cihazda varsayılan; `CROWENGINE_GPU_ORDER=0` kapatır. `render_correctness` sıra geçişlerini
(hareket, görünüm, sıra kesişmesi, yenileme, eski akışa dönüş) üç API'de denetler.

## 4. Gölge açısı polinomu

Gölge haritası okunurken açı `atan2` yerine minimax polinomuyla hesaplanır (en büyük hata
3,4·10⁻⁶ rad; 1024 açılık haritada bir dilimin ~1/1800'i). Metal'de üç sürüm (lights 10k):

| | precise | fast | polinom | fast/precise | polinom/precise |
|---|---:|---:|---:|---|---|
| 4K | 1102 | 1351 | 1364 | 1,225 [1,224..1,225] | 1,237 [1,236..1,239] |
| 1080p | 3653 | 4436 | 4466 | 1,220 [1,212..1,225] | 1,227 [1,222..1,229] |

Polinom üç API'ye ve özel shader önekine uygulandı. Önce/sonra (lights 10k):

| | 720p | 1080p | 4K |
|---|---|---|---|
| Metal | 1,058 [0,930..1,071] | 1,219 [1,204..1,223] | 1,236 [1,233..1,238] |
| Vulkan (MoltenVK) | 1,083 [1,076..1,092] | 1,177 [1,173..1,179] | 1,207 [1,206..1,207] |
| OpenGL | 1,013 [1,007..1,033] | 1,016 [1,009..1,017] | 1,010 [1,009..1,011] |

Görüntü:

- `render_checks` ışık ve özel shader sahneleri her API'de öncekiyle bit bit aynı; eşlik
  sayıları değişmedi.
- 4K ışık sahnesinde aynı API'de 8.294.400 pikselden 46'sı değişti (en büyük kanal farkı 23):
  dilim sınırına düşen pikseller bir PCF örneği kaydı. 720p'de 1 piksel.
- API'ler arası en büyük fark (tolerans 2): önce Metal–Vulkan 1, Metal–OpenGL **18**; sonra
  1 ve 1. Değişen pikseller üç API'de aynı.

Precise yerine hızlı `atan2` 29 Ekim'de 4K'da MoltenVK'dan iki pikselde ayrılmıştı; sınır
korumalı iki deneme de yavaşladığı için reddedilmişti. Polinom hem daha hızlı hem de üç API'de
aynı aritmetiktir.

## 5. Bütün değişiklikler birlikte: dondurulmuş HEAD binary'sine karşı

`tools/render_suite.py`, 720p, tam ölçüm, 3 eşli tur; önce = `5b0cc1e` binary'si
(`3a559e2aa254…`), sonra = bu iş (`0e00c0ba2805…`). Işık sahnesi bu gruba alınmadı: gölge
polinomu aynı API'de 1 pikseli değiştirdiği için paketin aynı-API görüntü kapısı (tolerans 2)
onu ölçüme geçirmez; ışık sonucu §4'teki eşli ölçümdür. 90/90 koşu (bir ısı kesintisinden sonra
`--resume` ile tamamlandı), 25/25 görüntü karşılaştırması geçti, 45 gerileme denetiminde
tekrarlanan gerileme yok.

| Sahne | OpenGL | Metal | Vulkan |
|---|---|---|---|
| static 100k | 1,010 [1,001..1,050] | 1,020 [1,010..1,022] | 1,001 [0,997..1,008] |
| moving 100k | 0,996 [0,980..1,002] | **1,178** [1,162..1,216] | **1,172** [1,167..1,236] |
| sparse 100k | 1,012 [0,999..1,033] | 1,000 [0,982..1,001] | 0,996 [0,971..0,997] |
| multitex 10k | 1,021 [0,997..1,027] | 0,997 [0,985..1,005] | 1,018 [0,980..1,037] |
| glow 10k | 0,999 [0,969..1,005] | 1,008 [1,006..1,013] | 0,994 [0,993..0,994] |
| **Genel (geometrik)** | 1,01× [1,00, 1,01] | 1,04× [1,03, 1,04] | 1,03× [1,02, 1,04] |

OpenGL'in bu sahnelerdeki kodu değişmedi; ±%1–2'lik OpenGL farkları bu protokolün gürültüsünü
gösterir. Moving kazancı tam ölçüm kipinde A/B'dekinden (%21–22) küçüktür: ölçüm sayaçlarının
sabit maliyeti kareye eklenir.

## 6. 26 Ekim'deki Y-sort gerilemesi

26 Ekim kaydı 50k Y-sort, 720p'de Metal
621 → 553, Vulkan 601 → 534 FPS gerileme kaydetmişti. Bugün aynı sahne (`render_suite.py
--profile coverage --scenarios ysort --count 50000`, hızlı sınırlar: 360 kare / 1 sn / 3 tur, tam
ölçüm), dondurulmuş HEAD binary'sine karşı:

| | HEAD `5b0cc1e` | bu iş | oran |
|---|---:|---:|---|
| OpenGL | 622 | 626 | 1,006 [1,003..1,016] |
| Metal | 664 | 660 | 0,991 [0,977..0,995] |
| Vulkan | 645 | 651 | 1,011 [0,993..1,018] |

Gerileme bugün yok: iki API de 26 Ekim'in "önce" değerinin üstünde. Protokol 26 Ekim'dekiyle
birebir aynı değil (`render_performance.py` yerine `render_suite.py`, ikisi de tam ölçüm, ~1 sn,
3 tur), ama fark (+%19–22) protokol farkından çok büyük. Bu işin Y-sort'a etkisi ±%1: hızlı
sprite yolunun −%1,3'ünü GPU sırası büyük ölçüde karşılıyor. 5/5 görüntü karşılaştırması geçti.

## 7. Doğrulama

- Debug ve release derlemeleri temiz; CTest 40/40 (dil kataloğu dahil, 2241/2241 girdi).
- `test_scene_correctness`: 483 başarılı, 0 hata. Özellik tablosu, platform başına
  `game.renderer` okuma/yazma ve GPU sırasının varsayılan açık olduğu denetleniyor.
- `tools/render_checks.py`: 33/33. GPU doğruluk testleri Metal 266, Vulkan 263, OpenGL 260
  başarılı, 0 hata (GPU sıralama denetimleri dahil). API'ler arası görüntü farkı değişmedi
  (ışık 3013 piksel en çok 2, shader 1203 piksel en çok 1).
- Hızlı paket (§5) 90/90 koşu, 25/25 görüntü; Y-sort (§6) 18/18 koşu, 5/5 görüntü.
- `tools/sanitize.sh` (ASan + UBSan): CTest 40/40; fuzz hedefleri 30'ar sn çökmesiz (sahne 2794,
  paket 5360, project.json 53264 bozuk girdi; platform başına `game.renderer` okuması dahil).
- Editör ekran görüntüleri (Türkçe ve İngilizce): Proje › Grafik'in macOS ve Windows sekmeleri,
  Editör › Çizim. 1352×779 pencerede altı satırlık özellik tablosu kaydırmadan sığıyor; altındaki
  ortak özellikler satırı ve Editör › Çizim bağlantısı bu bilgisayarın sekmesinde kısa bir
  kaydırmayla görünüyor.

## 8. Sınırlar

- **Windows fiziksel olarak denenmedi.** Vulkan'ın önce denendiği otomatik sıra, yerel Vulkan
  sürücülerinde GPU sırası, gölge polinomu ve Grafik sayfasının Windows'taki görünümü gerçek
  donanımda doğrulanmalı. Windows paketi (CI) bu işle yeniden üretilmedi.
- **Vulkan sonuçları MoltenVK'dan.** Metal üzerine çevrilen Vulkan, yerel sürücünün oranlarını
  vermez.
- **Tek makine, kısa protokol.** Bütün sayılar bir M4'ten; hızlı paket ~1 sn × 3 tur, A/B 600
  kare × 3 tur. Köşeli parantezdeki tur aralığı bu yüzden verildi.
- **26 Ekim farkları ayrıştırılmadı.** OpenGL ışık sahnesinin 3,58 katı ve Vulkan ışığın +%12,6'sı
  hangi değişiklikten geliyor, araya giren commit'ler tek tek ölçülmedi.
- **Gölge polinomu görüntüyü çok az değiştirir.** Gölge kenarında açı bölmesi değişen pikseller:
  720p'de API başına 1 piksel, 4K'da 46 piksel (en çok 23 birim). Bu yüzden ışık sahnesi hızlı
  paketin görüntü kapısından çıkarılıp ayrı ölçüldü.
- **OpenGL'in sınırları API sürümünden.** macOS'ta 4.1, Windows'ta 3.3 core: depolama tamponu ve
  compute olmadığı için doğrudan sprite akışı ve bölgesel ışık listesi OpenGL'de yok.

# Piko Island (v4.0.0)

Windows 10/11 ve macOS 12.0+ (Universal: Intel & Apple Silicon) için **C++17 + Native OS UI (Win32/Direct2D & AppKit/CALayer/CoreText + CADisplayLink)** ile yazılmış, düşük boşta CPU/RAM tüketen ve akıcı animasyonlu "Dynamic Island" masaüstü yardımcısı.

## Özellikler

- **13 Dilli Arayüz & İlk Açılış Dil Seçimi:** `English`, `Türkçe` (vektörel bayrak simgeli), `Français`, `Italiano`, `Deutsch`, `Español (España)`, `Português (Brasil)`, `Polski`, `Русский`, `日本語`, `한국어`, `简体中文`, `繁體中文`. İlk kurulumda otomatik dil seçici ile açılır.
- **4 Yüzey Teması, GPU Kabuk, 4 Üst Konum & Bağımsız Boyutlar:**
  - `Ayarlar -> Tema`: `Siyah`, `Koyu Gri`, `Krem Kum`, `Beyaz` arka plan seçenekleri, **24 Ana Ekran Görünümü** (12 Normal + 12 parlayan **Neon** sürüm) ve **sürüklenebilir HSV gökkuşağı renk tayfı**.
  - Sekmeler arası boyut değişimlerinde üst çubuğu kaybetmeden orantılı ölçeklenen kesintisiz geçiş animasyonu.
  - `Ayarlar -> Boyut`: Tüm 12 sekme için bağımsız sekme boyutu (`0.75x`, `1x`, `1.25x`, `1.50x`) ve Küçük Hal yatay / dikey boyutları (`1x`, `1.5x`, `2x`).
  - `Üst Konum`: `0px` (düz kenar yukarıda, aşağıya doğru kayarak açılır), `2px (macOS)` (oval, varsayılan), `6px`, `12px`, `32px (macOS Notch)`.
  - Titreşimsiz `Üzerine gelince aç` mekaniği (klavye kısayoluyla açıldığında imleç uzaklaşsa da açık kalır).
- **11 Sekmeli Özelleştirilebilir Kontrol Paneli:**
  - `Ana (Home)`: `Saat`, `Özet`, `Kadranlar`, `Kısayollar`, `Zen`, `Bento`, `Analog`, `Ufuk`, `Nabız`, `Atmosfer`, `Terminal`, `Çift Panel` (her biri Normal ve `(Neon)` görünümle).
  - `Uygulamalar (Apps)`: `Ayarlar -> Uygulamalar` üzerinden 8 / 12 / 16 görünür uygulama sınırı ve üst çubuk sekme sırası düzenleme; `+ Ekle` ve raptiye ile sabitleme.
  - `Müzik (Music)`: Minimalist kart — şarkı adı, sanatçı, kaynak (Spotify, Apple Music, tarayıcılar) ve albüm kapağı.
  - `Piko`: Google Gemini (`gemini-4-hydrogen` / Hydrogen 4 varsayılan, SSE akışlı yanıt, 4 model önayarı) ve çevrimdışı uyarı ekranı.
  - `Saat (Clock)`: Sayaç & Kronometre (kompakt kapsül animasyonu ile).
  - `Modlar`: `Sessiz`, `Oyunlarda gizle`, `Üzerine gelince aç`.
  - `Pano`, `Tepsi` (sürükle-bırak), `Takvim` (`events.json`).
  - `Posta (Mail)`: Salt-okunur IMAPS üzerinden yalnızca **Birincil (`category:primary`)** son gelen uzun kart önizlemesi, sağda kaydırılabilir 9 ileti listesi, sağ altta `Birincil` / `Hesap` / `Yeni e-posta` düğmeleri ve çevrimdışı uyarı ekranı.
  - `Hava (Weather)`: Open-Meteo üzerinden 5 günlük renkli tahmin kartları (hissedilen sıcaklık, nem, rüzgar, yağış olasılığı, min/maks barı), şehir değişiminde otomatik güncelleme ve çevrimdışı uyarı ekranı.
  - `••• Ayarlar`: `Genel`, `Tema`, `Boyut`, `Uygulamalar`, `Piko AI`, `Gmail` ve `Kısayollar`.

## Global Kısayollar

| İşlem | Windows 10/11 | macOS |
| --- | --- | --- |
| Adayı Aç / Kapat | `Alt + Shift + Space` | `Ctrl + Option + Space` |
| Sayacı Başlat / Durdur | `Alt + Shift + T` | `Ctrl + Option + T` |
| Kronometre Başlat / Durdur | `Alt + Shift + S` | `Ctrl + Option + S` |
| Ekranı Piko'ya Sor | `Alt + Shift + A` | `Ctrl + Option + A` |
| Adayı Gizle / Göster | `Alt + Shift + I` | `Ctrl + Option + I` |
| Kapat (odaktayken) | `Esc` | `Esc` |

## Derleme

### Windows 10 / 11 (MSVC veya CMake + Inno Setup)
```bat
build_windows.bat
```
(Inno Setup `iscc` kuruluysa `build\PikoIsland-Setup-4.0.0-Windows.exe` kurulum dosyasını da otomatik üretir.)

### macOS 12.0+ (Universal: Intel & Apple Silicon)
```bash
./build_macos.sh
./package_macos_dmg.sh
open build/PikoIsland-4.0.0-macOS.dmg
```

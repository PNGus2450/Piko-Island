# Piko Island (v4.0.0)

[English](#english) · [Türkçe](#türkçe)

---

## English

A lightweight, native **C++17** Dynamic Island-style desktop assistant for **macOS 12.0+ (Universal: Apple Silicon `arm64` & Intel `x86_64`)** and **Windows 10/11 (x64)** built with **Native OS UI (AppKit / CALayer / CoreText + `CADisplayLink` on macOS 14+ with `NSTimer` fallback on macOS 12–13; Win32 / Direct2D on Windows)** for low idle CPU/RAM usage and smooth animations.

### Download

Prebuilt installers are available on [GitHub Releases](https://github.com/PNGus2450/Piko-Island/releases):
- **macOS (`macOS 12.0+`, Universal `arm64` + `x86_64`):** `PikoIsland-4.0.0-macOS.dmg`
- **Windows (`Windows 10/11` x64):** `PikoIsland-Setup-4.0.0-Windows.exe`

> **macOS First-Launch Note:** Since the app is ad-hoc signed, if macOS Gatekeeper warns on first launch, try opening the app once and click **Open Anyway** under **System Settings → Privacy & Security** (required on macOS 15+). Grant **Accessibility**, **Notifications**, and (only when using screen capture) **Screen Recording** permissions when prompted.

### Features

- **13 Languages & First-Run Picker:** `English`, `Türkçe`, `Français`, `Italiano`, `Deutsch`, `Español (España)`, `Português (Brasil)`, `Polski`, `Русский`, `日本語`, `한국어`, `简体中文`, `繁體中文` — automatically shown on first launch (`Settings -> General`).
- **4 Surface Themes, GPU Shell, 5 Top Positions & Independent Sizing:**
  - `Settings -> Theme`: `Black`, `Dark Gray`, `Warm Sand`, `White` backgrounds, **24 Home Looks** (12 Standard + 12 glowing **Neon**), and a draggable **HSV accent spectrum**.
  - `Settings -> Size`: Independent per-tab scale (`0.75x`, `1x`, `1.25x`, `1.50x`) for all 12 views plus horizontal/vertical compact (`Idle`) pill sizing (`1x`, `1.5x`, `2x`), with jitter-free fixed-envelope tab transitions.
  - `Top Position`: `0px` (flat-top slide-down), `2px (macOS)` (oval, default), `6px`, `12px`, `32px (macOS Notch)`.
  - Smooth `Hover Expand` behavior (stays open when launched via keyboard shortcut).
- **Compact Idle Capsules:** Subtle `+8pt` horizontal expansion per side when a Timer/Stopwatch is active or music is playing (showing album artwork on the left and Piko's eyes on the right).
- **Customizable 11-Tab Panel & Settings:**
  - `Home`: `Clock`, `Summary`, `Dials`, `Shortcuts`, `Zen`, `Bento`, `Analog`, `Horizon`, `Pulse`, `Atmosphere`, `Terminal`, `Split Deck` (Standard + `(Neon)`).
  - `Apps`: 8 / 12 / 16 quick-launch app slots (`Settings -> Apps`), pinning, `+ Add`, and custom top-bar tab ordering.
  - `Music`: Minimalist now-playing card (track title, artist, player source, album artwork).
  - `Piko` (Gemini AI): `gemini-4-hydrogen` (`Hydrogen 4`, default) + 4 model presets with SSE streaming, up to **8 multi-chat tabs** saved locally in `chats.json`, blinking input caret, toggleable single-window screenshot attachment (never records audio or video), desktop reply notifications (`UNUserNotificationCenter` / Windows tray balloon), and offline warning.
  - `Clock`: Focus timer & stopwatch with compact capsule sync.
  - `Modes`: `Quiet`, `Hide in games`, `Hover expand`.
  - `Clipboard`, `Tray` (drag-and-drop file shelf), and `Calendar` (`events.json`).
  - `Mail`: Read-only Gmail **Primary (`category:primary`)** inbox via IMAPS + App Password, long latest message preview + scrollable 9-item list, `Primary` / `Account` / `New email` actions, and offline detection.
  - `Weather`: 5-day colorful Open-Meteo forecast (feels-like, humidity, wind, precipitation probability, min/max bar), auto-sync on city change, and offline detection.
  - `••• Settings`: `General`, `Theme`, `Size`, `Apps`, `Piko AI`, `Gmail`, and `Shortcuts`.

### Global Shortcuts

| Action | Windows 10/11 | macOS |
| --- | --- | --- |
| Expand / Collapse Island | `Alt + Shift + Space` | `Ctrl + Option + Space` |
| Start / Pause Timer | `Alt + Shift + T` | `Ctrl + Option + T` |
| Start / Stop Stopwatch | `Alt + Shift + S` | `Ctrl + Option + S` |
| Ask Piko on Screen | `Alt + Shift + A` | `Ctrl + Option + A` |
| Hide / Show Island | `Alt + Shift + I` | `Ctrl + Option + I` |
| Close (when focused) | `Esc` | `Esc` |

### Build from Source

- **Windows 10 / 11 (MSVC or CMake + Inno Setup):**
  ```bat
  build_windows.bat
  ```
  *(Automatically builds `build\PikoIsland-Setup-4.0.0-Windows.exe` if Inno Setup `iscc` is installed.)*

- **macOS 12.0+ (Universal: Intel & Apple Silicon):**
  ```bash
  ./build_macos.sh
  ./package_macos_dmg.sh
  open build/PikoIsland-4.0.0-macOS.dmg
  ```

### License

MIT License — see [LICENSE](LICENSE).

---

## Türkçe

**macOS 12.0+ (Universal: Apple Silicon `arm64` & Intel `x86_64`)** ve **Windows 10/11 (x64)** için **C++17 + Native OS UI (macOS 14+'te AppKit/CALayer/CoreText + `CADisplayLink`, macOS 12–13'te `NSTimer` yedeği; Windows'ta Win32/Direct2D)** ile yazılmış, düşük boşta CPU/RAM tüketen ve akıcı animasyonlu "Dynamic Island" masaüstü yardımcısı.

### İndirme

Hazır kurulum dosyalarını [GitHub Releases](https://github.com/PNGus2450/Piko-Island/releases) sayfasından indirebilirsin:
- **macOS (`macOS 12.0+`, Universal `arm64` + `x86_64`):** `PikoIsland-4.0.0-macOS.dmg`
- **Windows (`Windows 10/11` x64):** `PikoIsland-Setup-4.0.0-Windows.exe`

> **macOS İlk Açılış Notu:** Uygulama ad-hoc (`-`) imzalı olduğu için ilk açılışta macOS Gatekeeper uyarısı çıkarsa uygulamayı bir kez açmayı deneyip **Sistem Ayarları → Gizlilik ve Güvenlik → Yine de Aç** düğmesini kullanabilirsin (macOS 15+ için gereklidir). İstendiğinde **Erişilebilirlik**, **Bildirimler** ve (ekran görüntüsü özelliğini kullanıyorsan) **Ekran Kaydı** izinlerini ver.

### Özellikler

- **13 Dilli Arayüz & İlk Açılış Dil Seçimi:** `English`, `Türkçe` (vektörel bayrak simgeli), `Français`, `Italiano`, `Deutsch`, `Español (España)`, `Português (Brasil)`, `Polski`, `Русский`, `日本語`, `한국어`, `简体中文`, `繁體中文`. İlk kurulumda otomatik dil seçici ile açılır.
- **4 Yüzey Teması, GPU Kabuk, 5 Üst Konum & Bağımsız Boyutlar:**
  - `Ayarlar -> Tema`: `Siyah`, `Koyu Gri`, `Krem Kum`, `Beyaz` arka plan seçenekleri, **24 Ana Ekran Görünümü** (12 Normal + 12 parlayan **Neon** sürüm) ve **sürüklenebilir HSV gökkuşağı renk tayfı**.
  - `Ayarlar -> Boyut`: Tüm 12 görünüm için bağımsız sekme boyutu (`0.75x`, `1x`, `1.25x`, `1.50x`) ve Küçük Hal yatay / dikey boyutları (`1x`, `1.5x`, `2x`), sekmeler arası titreşimsiz sabit zarf geçişiyle.
  - `Üst Konum`: `0px` (düz kenar yukarıda, aşağıya doğru kayarak açılır), `2px (macOS)` (oval, varsayılan), `6px`, `12px`, `32px (macOS Notch)`.
  - Titreşimsiz `Üzerine gelince aç` mekaniği (klavye kısayoluyla açıldığında imleç uzaklaşsa da açık kalır).
- **Kompakt Küçük Hal Kapsülleri:** Sayaç/kronometre çalışırken veya müzik çalarken her iki yandan yalnızca `+8pt` genişleyen kapsül (solda albüm kapağı, sağda Piko'nun gözleri).
- **11 Sekmeli Özelleştirilebilir Kontrol Paneli:**
  - `Ana (Home)`: `Saat`, `Özet`, `Kadranlar`, `Kısayollar`, `Zen`, `Bento`, `Analog`, `Ufuk`, `Nabız`, `Atmosfer`, `Terminal`, `Çift Panel` (her biri Normal ve `(Neon)` görünümle).
  - `Uygulamalar (Apps)`: `Ayarlar -> Uygulamalar` üzerinden 8 / 12 / 16 görünür uygulama sınırı ve üst çubuk sekme sırası düzenleme; `+ Ekle` ve raptiye ile sabitleme.
  - `Müzik (Music)`: Minimalist kart — şarkı adı, sanatçı, kaynak (Spotify, Apple Music, tarayıcılar) ve albüm kapağı.
  - `Piko` (Gemini AI): `gemini-4-hydrogen` (`Hydrogen 4`, varsayılan) + 4 model önayarı, SSE akışlı yanıt, yerelde `chats.json` içinde saklanan **8 sekmeye kadar çoklu sohbet**, yanıp sönen yazı imleci, aç/kapat tek kare ekran görüntüsü eki (ses/video kaydı yapmaz), masaüstü yanıt bildirimleri ve çevrimdışı uyarı ekranı.
  - `Saat (Clock)`: Sayaç & Kronometre (kompakt kapsül animasyonu ile).
  - `Modlar`: `Sessiz`, `Oyunlarda gizle`, `Üzerine gelince aç`.
  - `Pano`, `Tepsi` (sürükle-bırak), `Takvim` (`events.json`).
  - `Posta (Mail)`: Salt-okunur IMAPS üzerinden yalnızca **Birincil (`category:primary`)** son gelen uzun kart önizlemesi, sağda kaydırılabilir 9 ileti listesi, sağ altta `Birincil` / `Hesap` / `Yeni e-posta` düğmeleri ve çevrimdışı uyarı ekranı.
  - `Hava (Weather)`: Open-Meteo üzerinden 5 günlük renkli tahmin kartları (hissedilen sıcaklık, nem, rüzgar, yağış olasılığı, min/maks barı), şehir değişiminde otomatik güncelleme ve çevrimdışı uyarı ekranı.
  - `••• Ayarlar`: `Genel`, `Tema`, `Boyut`, `Uygulamalar`, `Piko AI`, `Gmail` ve `Kısayollar`.

### Global Kısayollar

| İşlem | Windows 10/11 | macOS |
| --- | --- | --- |
| Adayı Aç / Kapat | `Alt + Shift + Space` | `Ctrl + Option + Space` |
| Sayacı Başlat / Durdur | `Alt + Shift + T` | `Ctrl + Option + T` |
| Kronometre Başlat / Durdur | `Alt + Shift + S` | `Ctrl + Option + S` |
| Ekranı Piko'ya Sor | `Alt + Shift + A` | `Ctrl + Option + A` |
| Adayı Gizle / Göster | `Alt + Shift + I` | `Ctrl + Option + I` |
| Kapat (odaktayken) | `Esc` | `Esc` |

### Derleme

- **Windows 10 / 11 (MSVC veya CMake + Inno Setup):**
  ```bat
  build_windows.bat
  ```
  *(Inno Setup `iscc` kuruluysa `build\PikoIsland-Setup-4.0.0-Windows.exe` kurulum dosyasını da otomatik üretir.)*

- **macOS 12.0+ (Universal: Intel & Apple Silicon):**
  ```bash
  ./build_macos.sh
  ./package_macos_dmg.sh
  open build/PikoIsland-4.0.0-macOS.dmg
  ```

### Lisans

MIT Lisansı — ayrıntılar için [LICENSE](LICENSE).

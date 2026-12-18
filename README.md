
https://github.com/user-attachments/assets/470395d7-7be3-42be-b2b8-a9f1120a01f8
<p align="center">
  <img src="assets/cover.png" alt="Piko Island — Dynamic Island for macOS & Windows" width="100%">
</p>

# Piko Island (v4.0.0)

[English](#english) · [Türkçe](#türkçe)

---

## English

A lightweight, native **C++17** Dynamic Island-style desktop assistant for **macOS 12.0+ (Universal: Apple Silicon `arm64` & Intel `x86_64`)** and **Windows 10/11 (x64)** built with **Native OS UI (AppKit / CALayer / CoreText + `CADisplayLink` on macOS 14+ with `NSTimer` fallback on macOS 12–13; Win32 / Direct2D on Windows)** for low idle CPU/RAM usage and smooth animations.

### ⚡ ULTRA-LOW MEMORY & NATIVE OPTIMIZATION

> ### **WINDOWS IDLE RAM: 18.6 MB  ·  MACOS IDLE RAM: 23 MB**
>
> **ZERO ELECTRON. ZERO CHROMIUM. ZERO WEBVIEW.**  
> Built from the ground up in pure **C++17** with native OS APIs (**Win32 / Direct2D** on Windows, **AppKit / CALayer / CoreText** on macOS). The animation loop stops completely when idle — keeping CPU near **0%** and memory footprint minimal so Piko Island can stay running all day without slowing down your computer.

### Download & Install

Prebuilt installers are available on [GitHub Releases](https://github.com/PNGus2450/Piko-Island/releases):

- **macOS (`macOS 12.0+`, Universal `arm64` + `x86_64`):**
  1. Download `PikoIsland-4.0.0-macOS.dmg` and open it.
  2. Drag **PikoIsland.app** into **Applications**.
  3. Because the app is ad-hoc signed, if macOS Gatekeeper warns on first launch, try opening the app once and click **Open Anyway** under **System Settings → Privacy & Security** (required on macOS 15+).
  4. Grant **Accessibility**, **Notifications**, and (only if using screen capture) **Screen Recording** permissions when prompted.

- **Windows (`Windows 10/11` x64):**
  1. Download and run `PikoIsland-Setup-4.0.0-Windows.exe`.
  2. If Windows SmartScreen appears for an unsigned installer, click **More info → Run anyway**.
  - ▶ **Windows installation & walkthrough video:**

https://github.com/user-attachments/assets/4aadd78d-301c-4865-8748-2a9f6817ac2a



### Setup: Piko AI (API Key) & Gmail

#### 1. Piko AI (Gemini / OpenAI / Anthropic)
1. Open **Settings (`•••`) → Piko AI**.
2. Choose your provider (**Gemini** is selected by default) and click **`Get key ↗`** to create an API key (e.g., in Google AI Studio for Gemini).
3. Click the **`API Key:`** field, paste your key, click **`Save`**, and then **`Test`** to verify the connection.
4. *(Your API key is stored locally on your device and is sent only to your selected AI provider.)*
- ▶ **Piko AI API Key setup video:**

https://github.com/user-attachments/assets/f839285a-668a-42f6-acc9-75b43d53a3c4



#### 2. Gmail (Primary Inbox — Read-Only IMAPS)
1. Make sure **2-Step Verification** is enabled on your Google Account.
2. Open **Settings (`•••`) → Gmail** and click **`Get App Pass ↗`** to open Google App Passwords (`myaccount.google.com/apppasswords`).
3. Create an App Password (for example named `Piko Island`) and copy the 16-character password *(do not use your regular Gmail login password)*.
4. Enter your address in **`Email:`**, paste the 16-character App Password (spaces are stripped automatically), and click **`Connect & Sync`**.
5. *(Uses a read-only IMAPS connection; credentials stay local on your machine.)*
- ▶ **Gmail App Password setup video:**

https://github.com/user-attachments/assets/e2f17af8-1e21-4bc1-b7db-e0bdab846d86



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
  - `Piko`: `gemini-4-hydrogen` (`Hydrogen 4`, default) + 4 model presets with SSE streaming, up to **8 multi-chat tabs** saved locally in `chats.json`, blinking input caret, toggleable single-window screenshot attachment (never records audio or video), desktop reply notifications (`UNUserNotificationCenter` / Windows tray balloon), and offline warning.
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

### License

MIT License — see [LICENSE](LICENSE).

---

## Türkçe

**macOS 12.0+ (Universal: Apple Silicon `arm64` & Intel `x86_64`)** ve **Windows 10/11 (x64)** için **C++17 + Native OS UI (macOS 14+'te AppKit/CALayer/CoreText + `CADisplayLink`, macOS 12–13'te `NSTimer` yedeği; Windows'ta Win32/Direct2D)** ile yazılmış, düşük boşta CPU/RAM tüketen ve akıcı animasyonlu "Dynamic Island" masaüstü yardımcısı.

### ⚡ ULTRA DÜŞÜK RAM VE YÜKSEK OPTİMİZASYON

> ### **WINDOWS BOŞTA RAM: 18.6 MB  ·  MACOS BOŞTA RAM: 23 MB**
>
> **ELECTRON YOK. CHROMIUM YOK. WEBVIEW YOK.**  
> Saf **C++17** ve doğrudan işletim sisteminin kendi yerel arayüz katmanlarıyla (**Windows'ta Win32 / Direct2D**, **macOS'ta AppKit / CALayer / CoreText**) sıfırdan yazıldı. Animasyon döngüsü boşta tamamen durur; işlemci kullanımı **%0'a yakın** kalır ve bilgisayarını hiç yormadan tüm gün arka planda açık kalabilir.

### İndirme ve Kurulum

Hazır kurulum dosyalarını [GitHub Releases](https://github.com/PNGus2450/Piko-Island/releases) sayfasından indirebilirsin:

- **macOS (`macOS 12.0+`, Universal `arm64` + `x86_64`):**
  1. `PikoIsland-4.0.0-macOS.dmg` dosyasını indirip aç.
  2. **PikoIsland.app** uygulamasını **Uygulamalar (`Applications`)** klasörüne sürükle.
  3. Uygulama ad-hoc (`-`) imzalı olduğu için ilk açılışta macOS Gatekeeper uyarısı çıkarsa uygulamayı bir kez açmayı deneyip **Sistem Ayarları → Gizlilik ve Güvenlik → Yine de Aç** düğmesini kullan (macOS 15+ için gereklidir).
  4. İstendiğinde **Erişilebilirlik**, **Bildirimler** ve (yalnızca ekran görüntüsü özelliğini kullanıyorsan) **Ekran Kaydı** izinlerini ver.

- **Windows (`Windows 10/11` x64):**
  1. `PikoIsland-Setup-4.0.0-Windows.exe` kurulum dosyasını indirip çalıştır.
  2. İmzasız kurulum uyarısı (Windows SmartScreen) çıkarsa **Ek bilgi → Yine de çalıştır** seçeneğine tıkla.
  - ▶ **Windows kurulum ve kullanım videosu:**

https://github.com/user-attachments/assets/e2ea810e-9b2a-49e7-85a3-deb3d71ea107



### Kurulum Rehberi: Piko AI (API Anahtarı) ve Gmail

#### 1. Piko AI (Gemini / OpenAI / Anthropic) Bağlama
1. **Ayarlar (`•••`) → Piko AI** sekmesini aç.
2. Sağlayıcını seç (varsayılan **Gemini**'dir) ve sağ üstteki **`Anahtar al ↗`** bağlantısına tıklayarak API anahtarı oluştur (ör. Gemini için Google AI Studio'dan).
3. **`API Key:`** kutusuna tıklayıp anahtarını yapıştır, **`Kaydet`** düğmesine bas ve ardından **`Test`** ile bağlantıyı doğrula.
4. *(API anahtarın yalnızca cihazında yerel olarak saklanır ve sadece seçtiğin yapay zeka sağlayıcısına gönderilir.)*
- ▶ **Piko AI API anahtarı kurulum videosu:**

https://github.com/user-attachments/assets/c7dad5c0-9ddc-43bd-91de-763483163374



#### 2. Gmail (Birincil Gelen Kutusu — Salt Okunur IMAPS) Bağlama
1. Google hesabında **2 Adımlı Doğrulama**'nın açık olduğundan emin ol.
2. **Ayarlar (`•••`) → Gmail** sekmesini aç ve sağ üstteki **`Şifre Al ↗`** bağlantısına tıklayarak Google Uygulama Şifreleri (`myaccount.google.com/apppasswords`) sayfasını aç.
3. Yeni bir uygulama şifresi oluştur (ör. `Piko Island`) ve verilen 16 haneli kodu kopyala *(normal Gmail hesap şifrenle giriş yapılmaz)*.
4. **`E-posta:`** alanına Gmail adresini, altındaki şifre alanına 16 haneli uygulama şifreni yapıştır (boşluklar otomatik temizlenir) ve **`Bağlan ve Eşitle`** düğmesine bas.
5. *(Yalnızca salt okunur IMAPS bağlantısı kullanır; bilgilerin sadece kendi bilgisayarında saklanır.)*
- ▶ **Gmail uygulama şifresi kurulum videosu:**

https://github.com/user-attachments/assets/bf193b4f-320b-4509-8eeb-acadd1d2534b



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
  - `Piko`: `gemini-4-hydrogen` (`Hydrogen 4`, varsayılan) + 4 model önayarı, SSE akışlı yanıt, yerelde `chats.json` içinde saklanan **8 sekmeye kadar çoklu sohbet**, yanıp sönen yazı imleci, aç/kapat tek kare ekran görüntüsü eki (ses/video kaydı yapmaz), masaüstü yanıt bildirimleri ve çevrimdışı uyarı ekranı.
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

### Lisans

MIT Lisansı — ayrıntılar için [LICENSE](LICENSE).

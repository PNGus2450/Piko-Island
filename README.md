<p align="center">
  <img src="assets/cover.png" alt="Piko Island — Dynamic Island for macOS & Windows" width="100%">
</p>

# Piko Island (v5.3)

[English](#english) · [Türkçe](#türkçe)

---

## English

A lightweight, native **C++17** Dynamic Island desktop assistant for **macOS 12.0+ (Universal: Apple Silicon & Intel)** and **Windows 10/11 (x64)**. Built with real-time **Titanium Frosted Glass** and **120 FPS** hardware-accelerated animations — zero Electron, zero Chromium, zero WebView.

> **Ultra-Low Footprint:** Native Win32 / DirectComposition / Direct2D on Windows and AppKit / `NSVisualEffectView` / CoreAnimation on macOS. Idle animation pauses completely so CPU stays near **0%**.

### Features

- **Titanium Frosted Glass UI (120 FPS):** Real-time background blur with smooth spring morphing, `0–32 px` top offset slider, independent per-tab scaling, and compact horizontal/vertical sizing.
- **6 Minimal Home Layouts:** `Split`, `Monolith`, `Studio`, `Ribbon`, `Cinema`, and `Orbit` (continuous orbital seconds ring) — all with inline media controls.
- **Live Media & System Volume:** Real-time playback tracking (Windows SMTC + macOS Spotify/Music/Browsers), smooth scrub slider, track controls, corner-aligned live system volume bar, and a detached music bubble when a timer runs alongside music.
- **Instant File Share (`Tray`):** Drag & drop any file onto Piko to send it to your phone via **Same-Network Wi-Fi QR** (fast local server), **Different Network QR**, or **Gmail Email Attachment**.
- **Gmail Primary Inbox & Instant Push Alerts:** Real-time IMAPS IDLE notifications that expand automatically when new mail arrives — click to open directly in Gmail.
- **Hardware Mini-Island:** Zero-install native system telemetry showing live **CPU %**, **GPU %**, and **GPU °C** (Windows) / **CPU %** (macOS) as a sleek side island.
- **Piko AI:** Fast streaming **Gemini (`gemini-3.5-flash-lite`)**, OpenAI, and Anthropic chat with up to 8 local chat tabs and optional single-window screenshot Q&A.
- **Minimal Clock & Productivity:** Focus timer, stopwatch, quick app launcher (`8 / 12 / 16` slots), clipboard history, calendar, 5-day weather forecast, and **13 languages**.
- **Automatic GitHub Update Alerts & Notification Chime (v5.3):** Checks GitHub Releases at startup and every 2 hours; pops a sleek Dynamic Island alert card with a subtle chime (muted in Quiet Mode) and one-click update link.
- **Hardened Security (v5.2):** Strict `http://`/`https://` URL allowlist across calendar & platform openers, LAN-interface-scoped QR sharing (never `0.0.0.0`), encrypted credential storage (Windows DPAPI, macOS Keychain, authenticated local sealing), atomic `0600` writes, 128-bit expiring LAN QR tokens, authenticated IPC, Slowloris/connection-cap DoS protection, password-manager clipboard filtering, and explicit confirmation before public third-party QR uploads.
- **Direct Dock Reordering & Custom Shortcuts:** Drag and drop bottom-dock icons directly to reorder them, and customize any global hotkey interactively from Settings.

### Download & Install

Prebuilt packages are available on [GitHub Releases](https://github.com/PNGus2450/Piko-Island/releases):

- **macOS (`12.0+`, Universal):** Open `PikoIsland-5.3-macOS.dmg` and drag **PikoIsland.app** to **Applications**. *(First launch on macOS 15+: System Settings → Privacy & Security → Open Anyway.)*
- **Windows (`10/11` x64):** Run `PikoIsland-Setup-5.3-Windows.exe` or portable `piko-island.exe`. *(SmartScreen: More info → Run anyway.)*

### Quick Setup

- **Piko AI:** Open **Settings (⚙) → Piko AI**, choose your provider, paste your API key, and click **Save → Test**.
- **Gmail:** Enable Google 2-Step Verification, generate a 16-character App Password at `myaccount.google.com/apppasswords`, and connect in **Settings (⚙) → Gmail**. *(Credentials stay local on your machine.)*

### Global Shortcuts *(Customizable in Settings)*

| Action | Windows 10/11 | macOS |
| --- | --- | --- |
| Expand / Collapse Island | `Alt + Shift + Space` | `Ctrl + Option + Space` |
| Start / Pause Timer | `Alt + Shift + T` | `Ctrl + Option + T` |
| Start / Stop Stopwatch | `Alt + Shift + S` | `Ctrl + Option + S` |
| Ask Piko on Screen | `Alt + Shift + A` | `Ctrl + Option + A` |
| Hide / Show Island | `Alt + Shift + I` | `Ctrl + Option + I` |
| Close (when focused) | `Esc` | `Esc` |

### Build from Source

```bash
# macOS (builds PikoIsland.app + Universal DMG)
bash build_macos.sh && bash package_macos_dmg.sh

# Windows (MSVC / CMake)
build_windows.bat
```

### License

MIT License — see [LICENSE](LICENSE).

---

## Türkçe

**macOS 12.0+ (Universal: Apple Silicon & Intel)** ve **Windows 10/11 (x64)** için saf **C++17** ile yazılmış, hafif ve yerel Dynamic Island masaüstü yardımcısı. Canlı **Titanyum Buzlu Cam** arayüzü ve **120 FPS** donanım hızlandırmalı animasyonlarla gelir — Electron, Chromium veya WebView içermez.

> **Ultra Düşük Kaynak Tüketimi:** Windows'ta Win32 / DirectComposition / Direct2D, macOS'ta AppKit / `NSVisualEffectView` / CoreAnimation kullanır. Boştayken animasyon döngüsü tamamen durur ve CPU kullanımı **%0'a yakın** kalır.

### Özellikler

- **Titanyum Buzlu Cam Arayüz (120 FPS):** Anlık arka plan bulanıklığı, akıcı yay animasyonları, `0–32 px` üst konum kaydırıcısı, sekme bazlı ölçekleme ve küçük ada boyut ayarları.
- **6 Minimal Ana Ekran Düzeni:** `Bölünmüş`, `Monolit`, `Stüdyo`, `Şerit`, `Sinema` ve `Yörünge` (kesintisiz akan saniye halkası) — hepsinde doğrudan müzik kontrol düğmeleri.
- **Canlı Medya & Sistem Sesi:** Anlık parça takibi (Windows SMTC + macOS Spotify/Müzik/Tarayıcılar), akıcı zaman kaydırıcısı, parça kontrolleri, köşeye yaslı canlı sistem ses çubuğu ve sayaç ile müzik birlikte çalışırken ayrı yüzen müzik balonu.
- **Hızlı Dosya Paylaşımı (`Tepsi`):** Herhangi bir dosyayı Piko'ya sürükleyip bırakarak **Aynı Ağ Wi-Fi QR** (hızlı yerel aktarım), **Farklı Ağ QR** veya **Gmail E-posta Eki** ile telefonuna ya da başka birine saniyeler içinde gönder.
- **Gmail Birincil Gelen Kutusu & Anlık Bildirim:** Yeni mail geldiğinde IMAPS IDLE ile ada otomatik açılıp bildirimi gösterir; tek tıkla doğrudan ilgili maile gider.
- **Donanım Mini Adası:** Ek yazılım kurmadan yerel sensörlerden canlı **CPU %**, **GPU %** ve **GPU °C** (Windows) / **CPU %** (macOS) değerlerini yan mini adada gösterir.
- **Piko AI:** Hızlı akışlı **Gemini (`gemini-3.5-flash-lite`)**, OpenAI ve Anthropic sohbeti, 8 sekmeye kadar yerel sohbet geçmişi ve isteğe bağlı pencere ekran görüntüsüyle soru sorma.
- **Minimal Saat & Üretkenlik:** Sayaç, kronometre, hızlı uygulama başlatıcı (`8 / 12 / 16` yuva), pano geçmişi, takvim, 5 günlük hava durumu ve **13 dil desteği**.
- **Otomatik GitHub Güncelleme Bildirimi & Bildirim Sesi (v5.3):** Açılışta ve her 2 saatte bir GitHub Releases üzerinden yeni sürüm kontrolü yapar; yeni güncelleme veya yeni e-posta geldiğinde adada şık bildirim kartı ve hafif bildirim sesi çalar *(Sessiz Mod'da susar)*.
- **Güçlendirilmiş Güvenlik (v5.2):** Takvim ve tüm URL açıcılarında sıkı `http://`/`https://` izin listesi, yalnızca aktif LAN arayüzüne bağlanan QR sunucusu (`0.0.0.0` yok), şifreli kimlik bilgisi saklama (Windows DPAPI, macOS Keychain, doğrulanmış yerel şifreleme), atomik `0600` dosya izinleri, 128-bit süreli LAN QR tokenları, token doğrulamalı IPC, Slowloris DoS koruması, parola yöneticisi pano filtresi ve herkese açık 3. parti QR yüklemeleri öncesi açık onay.
- **Alt Çubuk Sıralama & Özel Kısayollar:** Alt çubuktaki sıralama düğmesiyle sekmeleri sürükle-bırak ile dilediğin gibi diz; tüm global kısayolları Ayarlar üzerinden üzerine tıklayarak özelleştir.

### İndirme ve Kurulum

Hazır sürümler [GitHub Releases](https://github.com/PNGus2450/Piko-Island/releases) sayfasında yer alır:

- **macOS (`12.0+`, Universal):** `PikoIsland-5.3-macOS.dmg` dosyasını aç ve **PikoIsland.app** uygulamasını **Uygulamalar**'a sürükle. *(macOS 15+ ilk açılışta: Sistem Ayarları → Gizlilik ve Güvenlik → Yine de Aç.)*
- **Windows (`10/11` x64):** `PikoIsland-Setup-5.3-Windows.exe` kurulumunu veya taşınabilir `piko-island.exe` dosyasını çalıştır. *(SmartScreen: Ek bilgi → Yine de çalıştır.)*

### Hızlı Kurulum

- **Piko AI:** **Ayarlar (⚙) → Piko AI** bölümünden sağlayıcını seç, API anahtarını yapıştır ve **Kaydet → Test** düğmesine bas.
- **Gmail:** Google hesabında 2 Adımlı Doğrulama'yı aç, `myaccount.google.com/apppasswords` adresinden 16 haneli Uygulama Şifresi oluştur ve **Ayarlar (⚙) → Gmail** üzerinden bağlan. *(Bilgilerin yalnızca cihazında saklanır.)*

### Global Kısayollar *(Ayarlar'dan değiştirilebilir)*

| İşlem | Windows 10/11 | macOS |
| --- | --- | --- |
| Adayı Aç / Kapat | `Alt + Shift + Space` | `Ctrl + Option + Space` |
| Sayacı Başlat / Durdur | `Alt + Shift + T` | `Ctrl + Option + T` |
| Kronometre Başlat / Durdur | `Alt + Shift + S` | `Ctrl + Option + S` |
| Ekranı Piko'ya Sor | `Alt + Shift + A` | `Ctrl + Option + A` |
| Adayı Gizle / Göster | `Alt + Shift + I` | `Ctrl + Option + I` |
| Kapat (odaktayken) | `Esc` | `Esc` |

### Kaynak Koddan Derleme

```bash
# macOS (PikoIsland.app + Universal DMG oluşturur)
bash build_macos.sh && bash package_macos_dmg.sh

# Windows (MSVC / CMake)
build_windows.bat
```

### Lisans

MIT Lisansı — ayrıntılar için [LICENSE](LICENSE).

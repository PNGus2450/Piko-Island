#include "i18n.hpp"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <string_view>
#include <unordered_map>

namespace piko {

namespace {

int clamp_lang(Language lang) {
    int idx = static_cast<int>(lang);
    return (idx >= 0 && idx < kLanguageCount) ? idx : 0;
}

std::string lower_ascii(const std::string& s) {
    std::string out = s;
    for (char& ch : out) {
        ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
    }
    return out;
}

struct TranslationRow {
    const char* en;
    const char* tr;
    const char* others[11]; // FR, IT, DE, ES, PT_BR, PL, RU, JA, KO, ZH_CN, ZH_TW
};

const TranslationRow kTranslations[] = {
    // Connectivity & Global Status
    {"Connect to the internet", "İnternete bağlanın",
     {"Connectez-vous à Internet", "Connettiti a Internet", "Mit dem Internet verbinden", "Conéctate a Internet", "Conecte-se à Internet", "Połącz z internetem", "Подключитесь к сети", "インターネットに接続", "인터넷에 연결하세요", "请连接互联网", "請連接網際網路"}},
    {"Waiting for network connection...", "Ağ bağlantısı bekleniyor...",
     {"En attente de connexion...", "In attesa di connessione...", "Warten auf Netzwerk...", "Esperando conexión de red...", "Aguardando conexão de rede...", "Oczekiwanie na sieć...", "Ожидание подключения...", "ネットワーク接続を待機中...", "네트워크 연결 대기 중...", "正在等待网络连接...", "正在等待網路連線..."}},
    {"Offline", "Çevrimdışı",
     {"Hors ligne", "Offline", "Offline", "Sin conexión", "Offline", "Offline", "Не в сети", "オフライン", "오프라인", "离线", "離線"}},
    {"offline", "çevrimdışı",
     {"hors ligne", "offline", "offline", "sin red", "offline", "offline", "не в сети", "オフライン", "오프라인", "离线", "離線"}},
    {"Syncing...", "Yükleniyor...",
     {"Synchro...", "Sincr...", "Laden...", "Sincr...", "Sincr...", "Synchr...", "Синхр...", "同期中...", "동기화 중...", "同步中...", "同步中..."}},
    {"pending", "bekleniyor",
     {"en attente", "in attesa", "wartend", "pendiente", "pendente", "oczekuje", "ожидание", "保留中", "대기 중", "等待中", "等待中"}},
    {"idle", "boşta",
     {"inactif", "inattivo", "bereit", "inactivo", "inativo", "spoczynek", "ожидание", "待機", "대기", "空闲", "閒置"}},
    {"not linked", "bağlı değil",
     {"non lié", "non collegato", "nicht verknüpft", "sin vincular", "não vinculado", "niepołączone", "не связано", "未連携", "연결 안 됨", "未连接", "未連接"}},
    {"Idle", "Boşta",
     {"Inactif", "Inattivo", "Bereit", "En espera", "Inativo", "Bezczynny", "Ожидание", "待機中", "대기", "空闲", "閒置"}},

    // Apps Tab & Launcher
    {"Apps", "Uygulamalar",
     {"Apps", "App", "Apps", "Apps", "Apps", "Apki", "Прилож.", "アプリ", "앱", "应用", "應用"}},
    {"Scanning...", "Taranıyor...",
     {"Analyse...", "Scansione...", "Suche...", "Buscando...", "Buscando...", "Skanowanie...", "Поиск...", "検索中...", "스캔 중...", "扫描中...", "掃描中..."}},
    {"apps", "uygulama",
     {"apps", "app", "Apps", "apps", "apps", "apek", "прилож.", "件のアプリ", "개 앱", "个应用", "個應用"}},
    {"+ Add", "+ Ekle",
     {"+ Ajouter", "+ Aggiungi", "+ Neu", "+ Añadir", "+ Adicionar", "+ Dodaj", "+ Доб.", "+ 追加", "+ 추가", "+ 添加", "+ 新增"}},
    {"No apps listed yet", "Henüz uygulama eklenmedi",
     {"Aucune app listée", "Nessuna app in elenco", "Noch keine Apps", "Sin apps en la lista", "Nenhum app listado", "Brak aplikacji", "Нет приложений", "アプリがありません", "등록된 앱이 없습니다", "暂无应用", "尚無應用"}},
    {"Add your favorite apps or scan the PC for frequent ones.", "Sık kullandığınız uygulamaları tarayın veya kendiniz ekleyin.",
     {"Ajoutez vos apps favorites ou lancez une analyse.", "Aggiungi le app preferite o avvia una scansione.", "Fügen Sie Lieblings-Apps hinzu oder scannen Sie den PC.", "Añade tus apps favoritas o analiza el equipo.", "Adicione seus apps favoritos ou escaneie o PC.", "Dodaj ulubione aplikacje lub przeskanuj komputer.", "Добавьте приложения или просканируйте ПК.", "お気に入りのアプリを追加するかPCをスキャンしてください。", "자주 쓰는 앱을 추가하거나 PC를 스캔하세요.", "添加常用应用或扫描电脑。", "新增常用應用或掃描電腦。"}},
    {"+ Add App", "+ Uygulama Ekle",
     {"+ Ajouter App", "+ Aggiungi App", "+ App hinzu", "+ Añadir App", "+ Add App", "+ Dodaj apkę", "+ Добавить", "+ アプリ追加", "+ 앱 추가", "+ 添加应用", "+ 新增應用"}},
    {"Pinned", "Sabitli",
     {"Épinglé", "Fissato", "Angeheftet", "Fijado", "Fixado", "Przypięte", "Закреплено", "固定", "고정됨", "已固定", "已釘選"}},
    {"quick apps", "hızlı erişim",
     {"accès rapide", "accesso rapido", "Schnellzugriff", "acceso rápido", "acesso rápido", "szybki start", "быстрый запуск", "クイック起動", "빠른 실행", "快捷应用", "快捷應用"}},

    // Settings > Theme & Looks
    {"Background:", "Arka Plan:",
     {"Fond :", "Sfondo:", "Hintergr.:", "Fondo:", "Fundo:", "Tło:", "Фон:", "背景:", "배경:", "背景:", "背景:"}},
    {"Black", "Siyah",
     {"Noir", "Nero", "Schwarz", "Negro", "Preto", "Czarny", "Чёрный", "ブラック", "블랙", "纯黑", "純黑"}},
    {"Dark Gray", "Koyu Gri",
     {"Gris foncé", "Grigio scuro", "Dunkelgrau", "Gris oscuro", "Cinza esc.", "Ciemnosz.", "Тёмно-сер.", "ダークグレー", "다크 그레이", "深灰", "深灰"}},
    {"Warm Sand", "Krem Kum",
     {"Sable doux", "Sabbia", "Sand", "Arena", "Areia", "Piaskowy", "Песочный", "サンド", "샌드", "暖沙", "暖沙"}},
    {"White", "Beyaz",
     {"Blanc", "Bianco", "Weiß", "Blanco", "Branco", "Biały", "Белый", "ホワイト", "화이트", "纯白", "純白"}},
    {"Accent:", "Renk:",
     {"Accent :", "Accento:", "Akzent:", "Acento:", "Destaque:", "Akcent:", "Акцент:", "アクセント:", "강조색:", "强调色:", "強調色:"}},
    {"Home Look", "Ana Ekran Görünümü",
     {"Style d'accueil", "Aspetto Home", "Start-Design", "Diseño Inicio", "Visual Inicial", "Wygląd startowy", "Вид экрана", "ホームデザイン", "홈 화면 스타일", "主屏外观", "主畫面外觀"}},
    {"12 Classic · 12 Neon (scroll)", "12 Klasik · 12 Neon (kaydırın)",
     {"12 Classiques · 12 Néon (défiler)", "12 Classici · 12 Neon (scorri)", "12 Klassisch · 12 Neon (scrollen)", "12 Clásicos · 12 Neón (desliza)", "12 Clássicos · 12 Neon (role)", "12 Klasycznych · 12 Neon (przewiń)", "12 Классика · 12 Неон (прокрутка)", "クラシック12種 · ネオン12種 (スクロール)", "클래식 12 · 네온 12 (스크롤)", "12 经典 · 12 霓虹 (滚动)", "12 經典 · 12 霓虹 (捲動)"}},
    {"Clock", "Saat",
     {"Horloge", "Orologio", "Uhr", "Reloj", "Relógio", "Zegar", "Часы", "時計", "시계", "时钟", "時鐘"}},
    {"Summary", "Özet",
     {"Résumé", "Riepilogo", "Übersicht", "Resumen", "Resumo", "Skrót", "Сводка", "サマリー", "요약", "摘要", "摘要"}},
    {"Dials", "Kadranlar",
     {"Cadrans", "Quadranti", "Zifferblatt", "Esferas", "Mostrador", "Tarcze", "Шкалы", "ダイヤル", "다이얼", "表盘", "錶盤"}},
    {"All tools", "Kısayollar",
     {"Outils", "Strumenti", "Werkzeuge", "Herram.", "Atalhos", "Narzędzia", "Инструм.", "ツール一覧", "모든 도구", "全部工具", "全部工具"}},
    {"Zen", "Zen",
     {"Zen", "Zen", "Zen", "Zen", "Zen", "Zen", "Дзен", "禅", "젠", "禅意", "禪意"}},
    {"Bento", "Bento",
     {"Bento", "Bento", "Bento", "Bento", "Bento", "Bento", "Бенто", "ベントー", "벤토", "便当盒", "便當格"}},
    {"Analog", "Analog",
     {"Analogique", "Analogico", "Analog", "Analógico", "Analógico", "Analogowy", "Аналог", "アナログ", "아날로그", "指针", "指針"}},
    {"Horizon", "Ufuk",
     {"Horizon", "Orizzonte", "Horizont", "Horizonte", "Horizonte", "Horyzont", "Горизонт", "ホライズン", "호라이즌", "地平线", "地平線"}},
    {"Pulse", "Nabız",
     {"Pouls", "Impulso", "Puls", "Pulso", "Pulso", "Puls", "Пульс", "パルス", "펄스", "律动", "律動"}},
    {"Atmosphere", "Atmosfer",
     {"Atmosphère", "Atmosfera", "Atmosphäre", "Atmósfera", "Atmosfera", "Atmosfera", "Атмосфера", "アトモスフィア", "분위기", "气象", "氣象"}},
    {"Terminal", "Terminal",
     {"Terminal", "Terminale", "Terminal", "Terminal", "Terminal", "Terminal", "Терминал", "ターミナル", "터미널", "终端", "終端機"}},
    {"Split Deck", "Çift Panel",
     {"Double panneau", "Doppio pannello", "Geteilt", "Panel doble", "Painel duplo", "Podwójny panel", "Двойная", "スプリット", "분할 덱", "双栏", "雙欄"}},

    // Home Looks Content
    {"No upcoming events", "Yaklaşan etkinlik yok",
     {"Aucun événement à venir", "Nessun evento", "Keine Termine", "Sin eventos próximos", "Sem próximos eventos", "Brak wydarzeń", "Нет событий", "予定はありません", "예정된 일정 없음", "暂无日程", "暫無行程"}},
    {" · in ", " · ",
     {" · dans ", " · tra ", " · in ", " · en ", " · em ", " · za ", " · через ", " · あと ", " · ", " · ", " · "}},
    {"Audio Pulse", "Ses Nabzı",
     {"Signal audio", "Impulso audio", "Audiopuls", "Pulso de audio", "Pulso de áudio", "Puls audio", "Аудиопульс", "オーディオパルス", "오디오 펄스", "音频脉动", "音訊脈動"}},
    {"Start a track in Spotify or browser", "Spotify veya tarayıcıda müzik açın",
     {"Lancez un titre sur Spotify ou navigateur", "Avvia un brano su Spotify o browser", "Starte einen Titel in Spotify oder Browser", "Reproduce un tema en Spotify o navegador", "Toque uma música no Spotify ou navegador", "Włącz utwór w Spotify lub przeglądarce", "Включите трек в Spotify или браузере", "Spotifyやブラウザで再生してください", "Spotify 또는 브라우저에서 재생하세요", "请在 Spotify 或浏览器中播放音乐", "請在 Spotify 或瀏覽器中播放音樂"}},
    {"Ask Piko →", "Piko'ya sor →",
     {"Demander à Piko →", "Chiedi a Piko →", "Piko fragen →", "Pregunta a Piko →", "Pergunte ao Piko →", "Zapytaj Piko →", "Спросить Piko →", "Pikoに質問 →", "Piko에게 묻기 →", "询问 Piko →", "詢問 Piko →"}},
    {"Nothing playing", "Çalan şarkı yok",
     {"Aucune lecture", "Nessun brano", "Keine Wiedergabe", "Nada sonando", "Nada tocando", "Nic nie gra", "Ничего не играет", "再生中の曲なし", "재생 중인 곡 없음", "暂无播放内容", "目前無播放內容"}},
    {"Music", "Müzik",
     {"Musique", "Musica", "Musik", "Música", "Música", "Muzyka", "Музыка", "音楽", "음악", "音乐", "音樂"}},
    {"Open Music →", "Müzik sekmesini aç →",
     {"Ouvrir Musique →", "Apri Musica →", "Musik öffnen →", "Abrir Música →", "Abrir Música →", "Otwórz Muzykę →", "Открыть Музыку →", "音楽を開く →", "음악 열기 →", "打开音乐 →", "開啟音樂 →"}},
    {"Stopwatch", "Kronometre",
     {"Chrono", "Cronometro", "Stoppuhr", "Cronómetro", "Cronômetro", "Stoper", "Секундомер", "ストップウォッチ", "스톱워치", "秒表", "碼錶"}},
    {"Timer", "Sayaç",
     {"Minuteur", "Timer", "Timer", "Temporiz.", "Timer", "Minutnik", "Таймер", "タイマー", "타이머", "计时器", "計時器"}},
    {"Open Apps →", "Uygulamalar →",
     {"Ouvrir Apps →", "Apri App →", "Apps öffnen →", "Abrir Apps →", "Abrir Apps →", "Otwórz Apki →", "Приложения →", "アプリ一覧 →", "앱 열기 →", "打开应用 →", "開啟應用 →"}},
    {"Watch ", "Krono ",
     {"Chrono ", "Crono ", "Uhr ", "Crono ", "Crono ", "Stoper ", "Секунд. ", "計測 ", "스톱워치 ", "秒表 ", "碼錶 "}},
    {"Timer ", "Sayaç ",
     {"Minut. ", "Timer ", "Timer ", "Temp. ", "Timer ", "Czas ", "Таймер ", "タイマー ", "타이머 ", "计时 ", "計時 "}},
    {" unread", " okunmamış",
     {" non lus", " non letti", " ungelesen", " sin leer", " não lidos", " nieprzecz.", " непрочит.", " 件未読", " 읽지 않음", " 封未读", " 封未讀"}},
    {" unread mail", " okunmamış posta",
     {" e-mails non lus", " email non lette", " ungelesene Mails", " correos sin leer", " e-mails não lidos", " nieprzecz. poczty", " непрочит. писем", " 件の未読メール", "통의 읽지 않은 메일", " 封未读邮件", " 封未讀郵件"}},
    {" new today", " yeni posta",
     {" nouveaux", " nuovi oggi", " neu heute", " nuevos hoy", " novos hoje", " nowych dziś", " новых за день", " 件の新着", " 오늘 새 메일", " 封新邮件", " 封新郵件"}},
    {"Good night", "İyi geceler",
     {"Bonne nuit", "Buonanotte", "Gute Nacht", "Buenas noches", "Boa noite", "Dobranoc", "Спокойной ночи", "おやすみなさい", "안녕히 주무세요", "晚安", "晚安"}},
    {"Good morning", "Günaydın",
     {"Bonjour", "Buongiorno", "Guten Morgen", "Buenos días", "Bom dia", "Dzień dobry", "Доброе утро", "おはようございます", "좋은 아침입니다", "早上好", "早安"}},
    {"Good afternoon", "İyi günler",
     {"Bon après-midi", "Buon pomeriggio", "Guten Tag", "Buenas tardes", "Boa tarde", "Miłego dnia", "Добрый день", "こんにちは", "좋은 오후입니다", "下午好", "午安"}},
    {"Good evening", "İyi akşamlar",
     {"Bonsoir", "Buonasera", "Guten Abend", "Buenas noches", "Boa noite", "Dobry wieczór", "Добрый вечер", "こんばんは", "좋은 저녁입니다", "晚上好", "晚安"}},
    {"Screen AI · Ctrl+Opt+A", "Ekran AI · Ctrl+Opt+A",
     {"IA Écran · Ctrl+Opt+A", "IA Schermo · Ctrl+Opt+A", "Screen KI · Ctrl+Opt+A", "IA Pantalla · Ctrl+Opt+A", "IA Tela · Ctrl+Opt+A", "AI Ekranu · Ctrl+Opt+A", "Экран ИИ · Ctrl+Opt+A", "画面AI · Ctrl+Opt+A", "화면 AI · Ctrl+Opt+A", "屏幕 AI · Ctrl+Opt+A", "螢幕 AI · Ctrl+Opt+A"}},
    {"Screen AI · Alt+Shift+A", "Ekran AI · Alt+Shift+A",
     {"IA Écran · Alt+Shift+A", "IA Schermo · Alt+Shift+A", "Screen KI · Alt+Shift+A", "IA Pantalla · Alt+Shift+A", "IA Tela · Alt+Shift+A", "AI Ekranu · Alt+Shift+A", "Экран ИИ · Alt+Shift+A", "画面AI · Alt+Shift+A", "화면 AI · Alt+Shift+A", "屏幕 AI · Alt+Shift+A", "螢幕 AI · Alt+Shift+A"}},
    {"Add app +", "Uygulama ekle +",
     {"Ajouter app +", "Aggiungi app +", "App hinzu +", "Añadir app +", "Add app +", "Dodaj apkę +", "Доб. прилож. +", "アプリ追加 +", "앱 추가 +", "添加应用 +", "新增應用 +"}},
    {"All Apps →", "Tümü →",
     {"Tout →", "Tutte →", "Alle →", "Todas →", "Todos →", "Wszystkie →", "Все →", "すべて →", "전체 앱 →", "全部 →", "全部 →"}},
    {"Open →", "Aç →",
     {"Ouvrir →", "Apri →", "Öffnen →", "Abrir →", "Abrir →", "Otwórz →", "Открыть →", "開く →", "열기 →", "打开 →", "開啟 →"}},
    {"Mail", "Posta",
     {"Mail", "Mail", "Mail", "Correo", "E-mail", "Poczta", "Почта", "メール", "메일", "邮件", "郵件"}},
    {"Tray", "Tepsi",
     {"Bac", "Vassoio", "Fach", "Bandeja", "Bandeja", "Tacka", "Лоток", "トレイ", "트레이", "托盘", "托盤"}},
    {"Clips", "Pano",
     {"Presse", "Appunti", "Ablage", "Portap.", "Clip", "Schowek", "Буфер", "クリップ", "클립보드", "剪贴板", "剪貼簿"}},
    {"Calendar", "Takvim",
     {"Agenda", "Calendario", "Kalender", "Agenda", "Agenda", "Kalendarz", "Календарь", "カレンダー", "캘린더", "日历", "日曆"}},
    {"Weather", "Hava",
     {"Météo", "Meteo", "Wetter", "Clima", "Clima", "Pogoda", "Погода", "天気", "날씨", "天气", "天氣"}},
    {"unread", "okunmamış",
     {"non lus", "non letti", "ungelesen", "sin leer", "não lidos", "nieprzecz.", "непрочит.", "未読", "읽지 않음", "未读", "未讀"}},
    {"laps", "tur",
     {"tours", "giri", "Runden", "vueltas", "voltas", "okr.", "круги", "周", "랩", "圈", "圈"}},
    {"min left", "dk kaldı",
     {"min rest.", "min rim.", "Min. übr.", "min rest.", "min rest.", "min zost.", "мин ост.", "分残り", "분 남음", "分钟剩余", "分鐘剩餘"}},
    {"Unread mail", "Okunmamış posta",
     {"Non lus", "Non lette", "Ungelesen", "Sin leer", "Não lidos", "Nieprzecz.", "Непрочит.", "未読メール", "읽지 않은 메일", "未读邮件", "未讀郵件"}},

    // Quick Menu & Idle Pill & Drop Target
    {"Talk", "Konuş",
     {"Parler", "Parla", "Sprechen", "Hablar", "Falar", "Mów", "Чат", "話す", "대화", "对话", "對話"}},
    {"Tuck away", "Gizle",
     {"Masquer", "Nascondi", "Verbergen", "Ocultar", "Ocultar", "Schowaj", "Скрыть", "隠す", "숨기기", "收起", "收起"}},
    {"Quiet", "Sessiz",
     {"Silence", "Silenzio", "Ruhe", "Silencio", "Silêncio", "Cichy", "Тихий", "マナー", "방해금지", "静音", "靜音"}},
    {"Settings", "Ayarlar",
     {"Réglages", "Impost.", "Einstell.", "Ajustes", "Ajustes", "Ustaw.", "Настр.", "設定", "설정", "设置", "設定"}},
    {"Open the island", "Adayı aç",
     {"Ouvrir l'île", "Apri l'isola", "Insel öffnen", "Abrir la isla", "Abrir a ilha", "Otwórz wyspę", "Открыть остров", "アイランドを開く", "아일랜드 열기", "打开灵动岛", "開啟靈動島"}},
    {"Hide in games", "Oyunlarda gizle",
     {"Masquer en jeu", "Nascondi in gioco", "In Spielen ausbl.", "Ocultar en juegos", "Ocultar em jogos", "Ukryj w grach", "Скрывать в играх", "ゲーム中は非表示", "게임 중 숨기기", "游戏中隐藏", "遊戲中隱藏"}},
    {"Open on hover", "Üzerine gelince aç",
     {"Ouvrir au survol", "Apri al passaggio", "Bei Hover öffnen", "Abrir al pasar", "Abrir ao passar", "Otwórz najeżdżając", "При наведении", "ホバーで開く", "마우스 올리면 열기", "悬停展开", "懸停展開"}},
    {"Quit Piko", "Piko'dan Çık",
     {"Quitter Piko", "Esci da Piko", "Piko beenden", "Salir de Piko", "Sair do Piko", "Zamknij Piko", "Выйти из Piko", "Pikoを終了", "Piko 종료", "退出 Piko", "結束 Piko"}},
    {"Watch", "Krono",
     {"Chrono", "Crono", "Stoppuhr", "Crono", "Crono", "Stoper", "Секунд.", "計測", "스톱워치", "秒表", "碼錶"}},
    {"Drop into Tray", "Tepsiye bırak",
     {"Déposer dans le bac", "Rilascia nel vassoio", "In Fach ziehen", "Soltar en bandeja", "Soltar na bandeja", "Upuść na tackę", "Бросьте в лоток", "トレイにドロップ", "트레이에 놓기", "拖放到托盘", "拖放到托盤"}},
    {"items ready to store", "öğe rafa eklenecek",
     {"éléments prêts", "elementi pronti", "Elemente bereit", "elementos listos", "itens prontos", "elementy gotowe", "элементов готово", "件のアイテムを保存", "개 항목 저장 준비", "个项目待存放", "個項目待存放"}},
    {"Release to place file or folder in Piko Tray", "Dosya veya klasörü rafa yerleştirmek için bırakın",
     {"Relâchez pour placer dans le bac Piko", "Rilascia per salvare nel vassoio Piko", "Loslassen zum Ablegen im Piko-Fach", "Suelta para guardar en la bandeja Piko", "Solte para salvar na bandeja Piko", "Puść, aby zapisać na tacce Piko", "Отпустите для сохранения в лоток Piko", "離すとPikoトレイに保存されます", "놓으면 Piko 트레이에 보관됩니다", "松手即可放入 Piko 托盘", "放開即可放入 Piko 托盤"}},

    // Music Tab
    {"Play music in Spotify, Apple Music, or a browser", "Spotify, Apple Music veya tarayıcıdan bir parça açın",
     {"Lancez une piste sur Spotify, Apple Music ou navigateur", "Riproduci su Spotify, Apple Music o browser", "Musik in Spotify, Apple Music oder Browser abspielen", "Reproduce música en Spotify, Apple Music o navegador", "Toque música no Spotify, Apple Music ou navegador", "Włącz muzykę w Spotify, Apple Music lub przeglądarce", "Включите музыку в Spotify, Apple Music или браузере", "Spotify、Apple Music、またはブラウザで再生してください", "Spotify, Apple Music 또는 브라우저에서 음악을 재생하세요", "请在 Spotify、Apple Music 或浏览器中播放音乐", "請在 Spotify、Apple Music 或瀏覽器中播放音樂"}},
    {"automation permission blocked", "otomasyon izni kapalı",
     {"autorisation d'automatisation bloquée", "permesso automazione bloccato", "Automations-Erlaubnis blockiert", "permiso de automatización bloqueado", "permissão de automação bloqueada", "zablokowane uprawnienie automatyzacji", "нет разрешения на автоматизацию", "オートメーション権限がブロック中", "자동화 권한이 차단됨", "自动化权限被阻止", "自動化權限已封鎖"}},
    {"Allow access to ", "Erişim izni verin: ",
     {"Autoriser l'accès à ", "Consenti accesso a ", "Zugriff erlauben für ", "Permitir acceso a ", "Permitir acesso a ", "Zezwól na dostęp: ", "Разрешить доступ к ", "アクセスを許可: ", "접근 허용: ", "允许访问 ", "允許存取 "}},
    {"Open Privacy Settings", "Gizlilik Ayarlarını Aç",
     {"Ouvrir Confidentialité", "Apri Privacy", "Datenschutz öffnen", "Abrir Privacidad", "Abrir Privacidade", "Otwórz Prywatność", "Настройки приватности", "プライバシー設定を開く", "개인정보 설정 열기", "打开隐私设置", "開啟隱私設定"}},
    {"Allow ", "İzin Ver: ",
     {"Autoriser ", "Consenti ", "Erlauben: ", "Permitir ", "Permitir ", "Zezwól ", "Разрешить ", "許可: ", "허용: ", "允许 ", "允許 "}},

    // Piko AI Tab
    {"What can I do for you?", "Senin için ne yapabilirim?",
     {"Que puis-je faire pour vous ?", "Cosa posso fare per te?", "Wie kann ich dir helfen?", "¿Qué puedo hacer por ti?", "Como posso ajudar você?", "W czym mogę Ci pomóc?", "Чем я могу помочь?", "お手伝いしましょうか？", "무엇을 도와드릴까요?", "有什么可以帮您？", "有什麼可以幫您？"}},
    {"New chat", "Yeni sohbet",
     {"Nouveau", "Nuova chat", "Neuer Chat", "Nuevo chat", "Novo chat", "Nowy czat", "Новый чат", "新しいチャット", "새 채팅", "新对话", "新對話"}},
    {"Chat", "Sohbet",
     {"Chat", "Chat", "Chat", "Chat", "Chat", "Czat", "Чат", "チャット", "채팅", "对话", "對話"}},
    {"Piko replied", "Piko yanıtladı",
     {"Piko a répondu", "Piko ha risposto", "Piko hat geantwortet", "Piko respondió", "Piko respondeu", "Piko odpowiedział", "Piko ответил", "Pikoが返信しました", "Piko가 답변했습니다", "Piko 已回复", "Piko 已回覆"}},
    {"Copied", "Kopyalandı",
     {"Copié", "Copiato", "Kopiert", "Copiado", "Copiado", "Skopiowano", "Скопировано", "コピーしました", "복사됨", "已复制", "已複製"}},
    {"Copy", "Kopyala",
     {"Copier", "Copia", "Kopieren", "Copiar", "Copiar", "Kopiuj", "Копир.", "コピー", "복사", "复制", "複製"}},
    {"Ask about this window...", "Pencere hakkında sor...",
     {"À propos de cette fenêtre...", "Chiedi su questa finestra...", "Über dieses Fenster fragen...", "Pregunta por esta ventana...", "Pergunte sobre esta janela...", "Zapytaj o to okno...", "Спросить об этом окне...", "このウィンドウについて質問...", "이 창에 대해 질문...", "询问此窗口...", "詢問此視窗..."}},
    {"Ask Piko something...", "Piko'ya bir şey sor...",
     {"Demander à Piko...", "Chiedi qualcosa a Piko...", "Frag Piko etwas...", "Pregunta algo a Piko...", "Pergunte algo ao Piko...", "Zapytaj Piko...", "Спросите Piko о чём-нибудь...", "Pikoに質問する...", "Piko에게 무엇이든 물어보세요...", "问 Piko 任何问题...", "問 Piko 任何問題..."}},
    {"Add API key", "API Key Ekle",
     {"Clé API", "Chiave API", "API-Key", "Clave API", "Chave API", "Klucz API", "API-ключ", "APIキー追加", "API 키 추가", "添加密钥", "新增金鑰"}},
    {"Thinking...", "Düşünüyor...",
     {"Réflexion...", "Sto pensando...", "Denkt nach...", "Pensando...", "Pensando...", "Myślę...", "Думает...", "考えています...", "생각 중...", "思考中...", "思考中..."}},
    {"Continue...", "Devam et...",
     {"Continuer...", "Continua...", "Weiter...", "Continuar...", "Continuar...", "Kontynuuj...", "Продолжить...", "続ける...", "계속 입력...", "继续对话...", "繼續對話..."}},
    {"Explain", "Açıkla",
     {"Expliquer", "Spiega", "Erklären", "Explicar", "Explicar", "Wyjaśnij", "Объяснить", "説明", "설명", "解释", "解釋"}},
    {"Check spelling", "Yazım Denetimi",
     {"Orthographe", "Ortografia", "Rechtschreib.", "Ortografía", "Ortografia", "Pisownia", "Орфография", "スペル確認", "맞춤법 검사", "拼写检查", "拼寫檢查"}},
    {"Translate", "Çevir",
     {"Traduire", "Traduci", "Übersetzen", "Traducir", "Traduzir", "Przetłumacz", "Перевести", "翻訳", "번역", "翻译", "翻譯"}},
    {"Summarize", "Özetle",
     {"Résumer", "Riassumi", "Zsfassen", "Resumir", "Resumir", "Podsumuj", "Кратко", "要約", "요약", "总结", "摘要"}},

    // Clock Tab
    {"+5 min", "+5 dk",
     {"+5 min", "+5 min", "+5 Min", "+5 min", "+5 min", "+5 min", "+5 мин", "+5分", "+5분", "+5分钟", "+5分鐘"}},
    {"min", "dk",
     {"min", "min", "Min", "min", "min", "min", "мин", "分", "분", "分", "分"}},
    {"Done at ", "Bitiş ",
     {"Fin à ", "Fine alle ", "Ende um ", "Fin a las ", "Fim às ", "Koniec o ", "Конец в ", "終了 ", "완료 ", "结束于 ", "結束於 "}},
    {"Reset", "Sıfırla",
     {"Réinit.", "Azzera", "Zurück", "Reiniciar", "Zerar", "Resetuj", "Сброс", "リセット", "초기화", "重置", "重設"}},
    {"Pause", "Duraklat",
     {"Pause", "Pausa", "Pause", "Pausa", "Pausar", "Pauza", "Пауза", "一時停止", "일시정지", "暂停", "暫停"}},
    {"Resume", "Devam",
     {"Reprendre", "Riprendi", "Weiter", "Reanudar", "Retomar", "Wznów", "Далее", "再開", "계속", "继续", "繼續"}},
    {"Start", "Başlat",
     {"Démarrer", "Avvia", "Start", "Iniciar", "Iniciar", "Start", "Старт", "開始", "시작", "开始", "開始"}},
    {"Counting", "Sayıyor",
     {"En cours", "Attivo", "Läuft", "Contando", "Contando", "Odliczanie", "Идёт отсчёт", "計測中", "측정 중", "计时中", "計時中"}},
    {"Ready", "Hazır",
     {"Prêt", "Pronto", "Bereit", "Listo", "Pronto", "Gotowy", "Готово", "準備完了", "준비됨", "就绪", "就緒"}},
    {"Laps", "Turlar",
     {"Tours", "Giri", "Runden", "Vueltas", "Voltas", "Okrążenia", "Круги", "ラップ", "랩", "计次", "計圈"}},
    {"Lap", "Tur",
     {"Tour", "Giro", "Runde", "Vuelta", "Volta", "Okr.", "Круг", "ラップ", "랩", "计次", "計圈"}},

    // Modes Tab
    {"Modes", "Modlar",
     {"Modes", "Modi", "Modi", "Modos", "Modos", "Tryby", "Режимы", "モード", "모드", "模式", "模式"}},
    {"Behavior & visibility", "Davranış ve görünürlük",
     {"Comportement et affichage", "Comportamento e visibilità", "Verhalten & Sichtbarkeit", "Comportamiento y vista", "Comportamento e visão", "Zachowanie i wygląd", "Поведение и видимость", "動作と表示", "동작 및 표시", "行为与可见性", "行為與可見度"}},
    {"Mute chimes & popups", "Sesleri ve uyarıları sustur",
     {"Couper sons et alertes", "Silenzia suoni e avvisi", "Töne & Meldungen stumm", "Silenciar avisos y tonos", "Silenciar sons e alertas", "Wycisz dźwięki i alerty", "Без звука и уведомлений", "通知音とポップアップを消音", "소리 및 알림 끄기", "静音提示音与弹窗", "靜音提示音與彈窗"}},
    {"Auto-hide on fullscreen", "Tam ekranda otomatik gizle",
     {"Masquer en plein écran", "Nascondi a schermo intero", "Im Vollbild ausblenden", "Ocultar en pantalla comp.", "Ocultar em tela cheia", "Ukryj na pełnym ekranie", "Скрывать на полном экране", "フルスクリーン時に自動で隠す", "전체 화면에서 자동 숨김", "全屏时自动隐藏", "全螢幕時自動隱藏"}},
    {"Expand idle pill on hover", "İmleçle adayı aç",
     {"Agrandir au survol", "Espandi al passaggio", "Beim Überfahren öffnen", "Expandir al pasar el ratón", "Expandir ao passar o mouse", "Rozwiń po najechaniu", "Раскрывать при наведении", "ホバーでアイランドを展開", "마우스를 올리면 확장", "鼠标悬停时展开灵动岛", "滑鼠懸停時展開靈動島"}},

    // Clips & Tray Tabs
    {"Clipboard", "Pano",
     {"Presse-papiers", "Appunti", "Zwischenablage", "Portapapeles", "Transferência", "Schowek", "Буфер обмена", "クリップボード", "클립보드", "剪贴板", "剪貼簿"}},
    {"items", "öğe",
     {"éléments", "elem.", "Einträge", "elem.", "itens", "elem.", "элем.", "件", "개", "项", "項"}},
    {"Clear history", "Temizle",
     {"Effacer", "Pulisci", "Leeren", "Limpiar", "Limpar", "Wyczyść", "Очистить", "履歴消去", "기록 지우기", "清空历史", "清空歷史"}},
    {"Copy text, code, links or #hex colours to see them here.", "Metin, kod, bağlantı veya #hex renk kopyalayın.",
     {"Copiez texte, code, liens ou couleurs #hex ici.", "Copia testo, codice, link o colori #hex.", "Kopiere Text, Code, Links oder #hex-Farben.", "Copia texto, código, enlaces o colores #hex.", "Copie texto, código, links ou cores #hex.", "Skopiuj tekst, kod, linki lub kolory #hex.", "Скопируйте текст, код, ссылки или #hex-цвет.", "テキスト、コード、リンク、#hex色をコピーして表示。", "텍스트, 코드, 링크 또는 #hex 색상을 복사하세요.", "复制文本、代码、链接或 #hex 颜色即可在此查看。", "複製文字、程式碼、連結或 #hex 顏色即可在此檢視。"}},
    {"folders", "klasör",
     {"dossiers", "cartelle", "Ordner", "carpetas", "pastas", "foldery", "папки", "フォルダ", "폴더", "文件夹", "資料夾"}},
    {"Clear all", "Temizle",
     {"Effacer", "Pulisci", "Alle leeren", "Borrar todo", "Limpar tudo", "Wyczyść", "Очистить", "すべて消去", "모두 비우기", "全部清除", "全部清除"}},
    {"Drop files or folders here from Finder / Explorer", "Dosya veya klasörleri buraya sürükleyip bırakın",
     {"Déposez des fichiers ou dossiers ici", "Trascina qui file o cartelle", "Dateien oder Ordner hierher ziehen", "Suelta aquí archivos o carpetas", "Solte arquivos ou pastas aqui", "Upuść tutaj pliki lub foldery", "Перетащите файлы или папки сюда", "ファイルやフォルダをここにドロップ", "파일이나 폴더를 여기에 놓으세요", "从访达 / 资源管理器拖放文件或文件夹至此", "從 Finder / 檔案總管拖放檔案或資料夾至此"}},
    {"Folder", "Klasör",
     {"Dossier", "Cartella", "Ordner", "Carpeta", "Pasta", "Folder", "Папка", "フォルダ", "폴더", "文件夹", "資料夾"}},
    {"File Shelf", "Dosya Rafı",
     {"Étagère", "Scaffale file", "Dateiablage", "Estante", "Prateleira", "Półka plików", "Полка файлов", "ファイル棚", "파일 선반", "文件架", "檔案架"}},
    {"Click any item to reveal, or copy all paths.", "Öğeye tıklayarak gösterin veya yolları kopyalayın.",
     {"Cliquez pour afficher ou copier les chemins.", "Clicca per aprire o copia i percorsi.", "Klicken zum Anzeigen oder Pfade kopieren.", "Haz clic para abrir o copiar las rutas.", "Clique para abrir ou copie os caminhos.", "Kliknij element lub skopiuj ścieżki.", "Нажмите, чтобы открыть, или скопируйте пути.", "クリックして表示、またはパスを一括コピー。", "항목을 클릭해 열거나 경로를 모두 복사하세요.", "点击项目即可在访达显示，或一键复制全部路径。", "點擊項目即可顯示，或一鍵複製全部路徑。"}},
    {"Copy paths", "Yolları Kopyala",
     {"Copier chemins", "Copia percorsi", "Pfade kopieren", "Copiar rutas", "Copiar caminhos", "Kopiuj ścieżki", "Копир. пути", "パスをコピー", "경로 복사", "复制路径", "複製路徑"}},

    // Calendar Tab
    {"Day", "Gün",
     {"Jour", "Giorno", "Tag", "Día", "Dia", "Dzień", "День", "日", "일", "日", "日"}},
    {"Month", "Ay",
     {"Mois", "Mese", "Monat", "Mes", "Mês", "Miesiąc", "Месяц", "月", "월", "月", "月"}},
    {"Event title...", "Etkinlik başlığı...",
     {"Titre...", "Titolo evento...", "Titel...", "Título evento...", "Título evento...", "Nazwa...", "Название...", "予定タイトル...", "일정 제목...", "日程标题...", "行程標題..."}},
    {"Add", "Ekle",
     {"Ajouter", "Aggiungi", "Hinzu", "Añadir", "Add", "Dodaj", "Доб.", "追加", "추가", "添加", "新增"}},
    {"Starts in", "Başlangıç",
     {"Début dans", "Tra", "Start in", "Empieza en", "Começa em", "Start za", "Начало ч/з", "開始まで", "시작 전", "距开始", "距開始"}},
    {"Join", "Katıl",
     {"Rejoindre", "Partecipa", "Beitreten", "Unirse", "Entrar", "Dołącz", "Войти", "参加", "참여", "加入", "加入"}},
    {"No events", "Etkinlik yok",
     {"Aucun événement", "Nessun evento", "Keine Termine", "Sin eventos", "Sem eventos", "Brak wydarzeń", "Нет событий", "予定なし", "일정 없음", "无日程", "無行程"}},

    // Mail Tab
    {"Not connected", "Bağlı değil",
     {"Non connecté", "Non connesso", "Nicht verb.", "No conectado", "Desconectado", "Niepołączono", "Нет связи", "未接続", "연결 안 됨", "未连接", "未連線"}},
    {"Today: ", "Bugün: ",
     {"Auj. : ", "Oggi: ", "Heute: ", "Hoy: ", "Hoje: ", "Dziś: ", "Сегодня: ", "今日: ", "오늘: ", "今日: ", "今日: "}},
    {"Unread: ", "Okunmamış: ",
     {"Non lus : ", "Non letti: ", "Ungelesen: ", "Sin leer: ", "Não lidos: ", "Nieprzecz.: ", "Непрочит.: ", "未読: ", "읽지 않음: ", "未读: ", "未讀: "}},
    {"Open Gmail ↗", "Gmail Aç ↗",
     {"Ouvrir Gmail ↗", "Apri Gmail ↗", "Gmail öffnen ↗", "Abrir Gmail ↗", "Abrir Gmail ↗", "Otwórz Gmail ↗", "Открыть Gmail ↗", "Gmailを開く ↗", "Gmail 열기 ↗", "打开 Gmail ↗", "開啟 Gmail ↗"}},
    {"Connect Gmail locally for unread counts", "Okunmamış sayılar için Gmail'i yerelde bağlayın",
     {"Connectez Gmail en local pour voir vos messages", "Collega Gmail localmente per i messaggi non letti", "Gmail lokal für ungelesene Mails verbinden", "Conecta Gmail localmente para ver no leídos", "Conecte o Gmail localmente para ver não lidos", "Połącz Gmail lokalnie, aby widzieć nieprzeczytane", "Подключите Gmail локально для просмотра писем", "未読数を確認するためローカルでGmailを接続します", "읽지 않은 메일을 보려면 로컬에 Gmail을 연결하세요", "在本地连接 Gmail 以查看未读邮件", "在本機連接 Gmail 以檢視未讀郵件"}},
    {"Connects locally with a 16-char Google App Password.", "16 haneli Google Uygulama Şifresi ile yerelde bağlanır.",
     {"Connexion locale avec un mot de passe d'application Google (16 car.).", "Connessione locale con password per le app Google a 16 caratteri.", "Lokale Verbindung über 16-stelliges Google App-Passwort.", "Se conecta en local con contraseña de aplicación Google de 16 dígitos.", "Conecta localmente com senha de app Google de 16 dígitos.", "Łączy lokalnie za pomocą 16-znakowego hasła aplikacji Google.", "Локальное подключение с 16-значным паролем приложения Google.", "16桁のGoogleアプリパスワードでローカル接続します。", "16자리 Google 앱 비밀번호로 로컬에 연결합니다.", "使用 16 位 Google 应用专用密码本地连接。", "使用 16 位 Google 應用程式密碼本機連線。"}},
    {"Connect Gmail", "Gmail Bağla",
     {"Connecter Gmail", "Collega Gmail", "Gmail verbinden", "Conectar Gmail", "Conectar Gmail", "Połącz Gmail", "Подкл. Gmail", "Gmail接続", "Gmail 연결", "连接 Gmail", "連接 Gmail"}},
    {"New mail", "Yeni e-posta",
     {"Nouveau", "Nuova mail", "Neue Mail", "Nuevo correo", "Novo e-mail", "Nowy mail", "Написать", "新規作成", "새 메일", "写邮件", "寫郵件"}},
    {"Syncing latest messages...", "Son postalar alınıyor...",
     {"Récupération des e-mails...", "Sincronizzazione messaggi...", "Neueste Mails werden geladen...", "Sincronizando mensajes...", "Sincronizando mensagens...", "Pobieranie wiadomości...", "Загрузка последних писем...", "最新メールを取得中...", "최신 메일 동기화 중...", "正在同步最新邮件...", "正在同步最新郵件..."}},
    {"No Primary messages", "Birincil gelen kutusunda mesaj yok",
     {"Aucun message Principal", "Nessun messaggio Principale", "Keine Haupt-Nachrichten", "Sin mensajes en Principal", "Sem mensagens em Principal", "Brak wiadomości Głównych", "Нет писем во входящих", "メイン受信トレイにメールなし", "기본 받은편지함에 메일 없음", "主要收件箱暂无邮件", "主要收件匣尚無郵件"}},
    {"LATEST", "SON GELEN",
     {"RÉCENT", "ULTIMO", "NEUESTE", "ÚLTIMO", "RECENTE", "OSTATNI", "ПОСЛЕДНЕЕ", "最新", "최신 메일", "最新", "最新"}},
    {"Unread", "Okunmadı",
     {"Non lu", "Non letto", "Ungelesen", "No leído", "Não lido", "Nieprzecz.", "Непрочит.", "未読", "읽지 않음", "未读", "未讀"}},
    {"Unknown", "Bilinmeyen",
     {"Inconnu", "Sconosciuto", "Unbekannt", "Desconocido", "Desconhecido", "Nieznany", "Неизвестно", "不明", "알 수 없음", "未知", "未知"}},
    {"(No subject)", "(Konu yok)",
     {"(Sans objet)", "(Nessun oggetto)", "(Kein Betreff)", "(Sin asunto)", "(Sem assunto)", "(Brak tematu)", "(Без темы)", "(件名なし)", "(제목 없음)", "(无主题)", "(無主旨)"}},
    {"Click to open in Gmail", "Gmail'de açmak için tıklayın",
     {"Cliquer pour ouvrir dans Gmail", "Clicca per aprire in Gmail", "Klicken zum Öffnen in Gmail", "Clic para abrir en Gmail", "Clique para abrir no Gmail", "Kliknij, aby otworzyć w Gmailu", "Нажмите, чтобы открыть в Gmail", "クリックしてGmailで開く", "클릭하여 Gmail에서 열기", "点击在 Gmail 中打开", "點擊在 Gmail 中開啟"}},
    {"No older messages", "Başka mesaj yok",
     {"Pas d'autres messages", "Nessun altro messaggio", "Keine weiteren Mails", "No hay más mensajes", "Sem outras mensagens", "Brak starszych wiadomości", "Других писем нет", "他のメールはありません", "이전 메일 없음", "没有更多邮件", "沒有更多郵件"}},
    {"Primary", "Birincil",
     {"Principal", "Principale", "Allgemein", "Principal", "Principal", "Główna", "Входящие", "メイン", "기본", "主要", "主要"}},
    {"Account", "Hesap",
     {"Compte", "Account", "Konto", "Cuenta", "Conta", "Konto", "Аккаунт", "アカウント", "계정", "账户", "帳戶"}},

    // Weather Tab
    {"Auto-sync", "Otomatik",
     {"Auto", "Auto", "Auto", "Auto", "Auto", "Auto", "Авто", "自動同期", "자동 동기화", "自动同步", "自動同步"}},
    {"Updated ", "Güncel ",
     {"À jour ", "Agg. ", "Akt. ", "Act. ", "Atual. ", "Akt. ", "Обн. ", "更新 ", "업데이트 ", "更新于 ", "更新於 "}},
    {"City not found", "Şehir bulunamadı",
     {"Ville introuvable", "Città non trovata", "Stadt nicht gefunden", "Ciudad no encontrada", "Cidade não encontrada", "Nie znaleziono miasta", "Город не найден", "都市が見つかりません", "도시를 찾을 수 없음", "未找到城市", "找不到城市"}},
    {"Change City", "Şehir Değiştir",
     {"Changer ville", "Cambia città", "Stadt ändern", "Cambiar ciudad", "Mudar cidade", "Zmień miasto", "Сменить город", "都市を変更", "도시 변경", "更改城市", "變更城市"}},
    {"Fetching 5-day forecast...", "5 günlük hava durumu alınıyor...",
     {"Prévisions sur 5 jours...", "Previsioni a 5 giorni...", "5-Tage-Vorhersage wird geladen...", "Obteniendo pronóstico de 5 días...", "Buscando previsão de 5 dias...", "Pobieranie prognozy 5-dniowej...", "Загрузка прогноза на 5 дней...", "5日間の天気予報を取得中...", "5일 날씨 예보 불러오는 중...", "正在获取 5 日天气预报...", "正在取得 5 日天氣預報..."}},
    {"Enable Weather in General settings", "Genel ayarlar'dan Hava Durumu'nu açın",
     {"Activez la météo dans Général", "Attiva Meteo in Generali", "Wetter unter Allgemein aktivieren", "Activa Clima en General", "Ative o Clima em Geral", "Włącz pogodę w Ogólnych", "Включите Погоду в Общих", "一般設定で天気をオンにしてください", "일반 설정에서 날씨를 켜세요", "请在通用设置中开启天气", "請在一般設定中開啟天氣"}},
    {"Weather Settings", "Hava Ayarları",
     {"Réglages météo", "Impost. meteo", "Wetter-Einst.", "Ajustes clima", "Config. clima", "Ustaw. pogody", "Настр. погоды", "天気設定", "날씨 설정", "天气设置", "天氣設定"}},
    {"Feels", "Hissedilen",
     {"Ressenti", "Percepita", "Gefühlt", "Sensac.", "Sens.", "Odczuw.", "Ощущ.", "体感", "체감", "体感", "體感"}},
    {"Hum.", "Nem",
     {"Hum.", "Umid.", "Luftf.", "Hum.", "Umid.", "Wilg.", "Влажн.", "湿度", "습도", "湿度", "濕度"}},
    {"Wind", "Rüzgar",
     {"Vent", "Vento", "Wind", "Viento", "Vento", "Wiatr", "Ветер", "風速", "바람", "风速", "風速"}},

    // Weather Conditions + Today + Weekdays
    {"Today", "Bugün",
     {"Auj.", "Oggi", "Heute", "Hoy", "Hoje", "Dziś", "Сегод.", "今日", "오늘", "今天", "今天"}},
    {"Sun", "Paz", {"Dim", "Dom", "So", "Dom", "Dom", "Nd", "Вс", "日", "일", "周日", "週日"}},
    {"Mon", "Pzt", {"Lun", "Lun", "Mo", "Lun", "Seg", "Pn", "Пн", "月", "월", "周一", "週一"}},
    {"Tue", "Sal", {"Mar", "Mar", "Di", "Mar", "Ter", "Wt", "Вт", "火", "화", "周二", "週二"}},
    {"Wed", "Çar", {"Mer", "Mer", "Mi", "Mié", "Qua", "Śr", "Ср", "水", "수", "周三", "週三"}},
    {"Thu", "Per", {"Jeu", "Gio", "Do", "Jue", "Qui", "Cz", "Чт", "木", "목", "周四", "週四"}},
    {"Fri", "Cum", {"Ven", "Ven", "Fr", "Vie", "Sex", "Pt", "Пт", "金", "금", "周五", "週五"}},
    {"Sat", "Cmt", {"Sam", "Sab", "Sa", "Sáb", "Sáb", "So", "Сб", "土", "토", "周六", "週六"}},
    {"Invalid weather data", "Hava verisi geçersiz",
     {"Données météo invalides", "Dati meteo non validi", "Ungültige Wetterdaten", "Datos de clima inválidos", "Dados de clima inválidos", "Błędne dane pogodowe", "Неверные данные погоды", "天気データが無効です", "날씨 데이터가 잘못됨", "天气数据无效", "天氣資料無效"}},
    {"Connection error", "Bağlantı hatası",
     {"Erreur de connexion", "Errore di connessione", "Verbindungsfehler", "Error de conexión", "Erro de conexão", "Błąd połączenia", "Ошибка соединения", "接続エラー", "연결 오류", "连接错误", "連線錯誤"}},
    {"Connect to the internet.", "İnternete bağlanın.",
     {"Connectez-vous à Internet.", "Connettiti a Internet.", "Mit dem Internet verbinden.", "Conéctate a Internet.", "Conecte-se à Internet.", "Połącz z internetem.", "Подключитесь к сети.", "インターネットに接続してください。", "인터넷에 연결하세요.", "请连接互联网。", "請連接網際網路。"}},
    {"Clear", "Açık",
     {"Dégagé", "Sereno", "Klar", "Despejado", "Limpo", "Bezchmurnie", "Ясно", "晴れ", "맑음", "晴", "晴"}},
    {"Partly Cloudy", "Parçalı Bulutlu",
     {"Peu nuageux", "Poco nuvoloso", "Teilw. bewölkt", "Poco nublado", "Parc. nublado", "Częściowo pochm.", "Перем. облач.", "一部曇り", "구름 조금", "多云", "多雲"}},
    {"Cloudy", "Bulutlu",
     {"Nuageux", "Nuvoloso", "Bewölkt", "Nublado", "Nublado", "Pochmurno", "Облачно", "曇り", "흐림", "阴", "陰"}},
    {"Overcast", "Bulutlu",
     {"Couvert", "Coperto", "Bedeckt", "Cubierto", "Encoberto", "Zachm. całk.", "Пасмурно", "本曇り", "매우 흐림", "阴天", "陰天"}},
    {"Foggy", "Sisli",
     {"Brumeux", "Nebbia", "Neblig", "Niebla", "Nevoeiro", "Mgła", "Туман", "霧", "안개", "有雾", "有霧"}},
    {"Rain", "Yağmurlu",
     {"Pluie", "Pioggia", "Regen", "Lluvia", "Chuva", "Deszcz", "Дождь", "雨", "비", "雨", "雨"}},
    {"Snow", "Karlı",
     {"Neige", "Neve", "Schnee", "Nieve", "Neve", "Śnieg", "Снег", "雪", "눈", "雪", "雪"}},
    {"Showers", "Sağanak",
     {"Averses", "Rovesci", "Schauer", "Chubascos", "Pancadas", "Przelotne op.", "Ливни", "にわか雨", "소나기", "阵雨", "陣雨"}},
    {"Storm", "Fırtına",
     {"Orage", "Temporale", "Gewitter", "Tormenta", "Tempestade", "Burza", "Гроза", "嵐", "뇌우", "雷暴", "雷暴"}},
    {"Fair", "Açık",
     {"Clair", "Sereno", "Heiter", "Bueno", "Bom", "Pogodnie", "Малообл.", "穏やか", "쾌청", "晴朗", "晴朗"}},

    // Settings Sub-Tabs
    {"General", "Genel",
     {"Général", "Generali", "Allgemein", "General", "Geral", "Ogólne", "Общие", "一般", "일반", "通用", "一般"}},
    {"Theme", "Tema",
     {"Thème", "Tema", "Design", "Tema", "Tema", "Motyw", "Тема", "テーマ", "테마", "主题", "主題"}},
    {"Size", "Boyut",
     {"Taille", "Dim.", "Größe", "Tamaño", "Tamanho", "Rozmiar", "Размер", "サイズ", "크기", "大小", "大小"}},
    {"Shortcuts", "Kısayollar",
     {"Raccourcis", "Scorc.", "Kürzel", "Atajos", "Atalhos", "Skróty", "Клавиши", "ショートカット", "단축키", "快捷键", "快速鍵"}},

    // Settings > General
    {"Sounds", "Sesler",
     {"Sons", "Suoni", "Töne", "Sonidos", "Sons", "Dźwięki", "Звуки", "サウンド", "사운드", "声音", "聲音"}},
    {"Hover Expand", "Üzerine Gelince Aç",
     {"Ouvrir au survol", "Espandi al pass.", "Hover-Öffnen", "Abrir al pasar", "Abrir ao passar", "Rozwiń kursorem", "По наведению", "ホバーで展開", "마우스 오버 열기", "悬停展开", "懸停展開"}},
    {"Launch at Login", "Açılışta Başlat",
     {"Lancer au dém.", "Avvia al login", "Beim Start öffnen", "Abrir al iniciar", "Iniciar no login", "Uruchom przy st.", "Автозапуск", "ログイン時起動", "로그인 시 실행", "开机自启", "開機自啟"}},
    {"City:", "Şehir:",
     {"Ville :", "Città:", "Stadt:", "Ciudad:", "Cidade:", "Miasto:", "Город:", "都市:", "도시:", "城市:", "城市:"}},
    {"Auto-syncs", "Otomatik",
     {"Synchro auto", "Auto", "Auto-Synch.", "Auto", "Auto", "Auto", "Авто", "自動同期", "자동 동기화", "自动同步", "自動同步"}},
    {"Top Position", "Üst Konum",
     {"Position haute", "Posizione alta", "Oben-Abstand", "Posición sup.", "Posição topo", "Pozycja góra", "Отступ сверху", "上部位置", "상단 위치", "顶部位置", "頂部位置"}},
    {"Language", "Dil",
     {"Langue", "Lingua", "Sprache", "Idioma", "Idioma", "Język", "Язык", "言語", "언어", "语言", "語言"}},

    // Settings > Size & Apps
    {"Compact:", "Küçük Hal:",
     {"Compact :", "Compatto:", "Kompakt:", "Compacto:", "Compacto:", "Kompakt:", "Компакт:", "小型:", "축소:", "收起尺寸:", "收起尺寸:"}},
    {"Width", "Yatay",
     {"Largeur", "Larg.", "Breite", "Ancho", "Largura", "Szer.", "Ширина", "幅", "너비", "宽度", "寬度"}},
    {"Height", "Dikey",
     {"Hauteur", "Altez.", "Höhe", "Alto", "Altura", "Wys.", "Высота", "高さ", "높이", "高度", "高度"}},
    {"Tab Sizes (each tab scales independently)", "Sekme Boyutları (her sekme bağımsız ölçeklenir)",
     {"Taille des onglets (réglage indépendant)", "Dimensione schede (scala indipendente)", "Tab-Größen (jeder Tab unabhängig)", "Tamaño de pestañas (escala independiente)", "Tamanho das abas (escala independente)", "Rozmiary kart (każda niezależna)", "Размеры вкладок (независимый масштаб)", "タブサイズ（各タブ個別に拡大縮小）", "탭 크기 (각 탭 개별 배율 설정)", "标签大小（各标签独立缩放）", "分頁大小（各分頁獨立縮放）"}},
    {"Visible Apps Count:", "Görünür Uygulama Sayısı:",
     {"Nombre d'apps visibles :", "App visibili:", "Sichtbare Apps:", "Apps visibles:", "Apps visíveis:", "Liczba aplikacji:", "Видимых прилож.:", "表示アプリ数:", "표시할 앱 수:", "显示应用数量:", "顯示應用數量:"}},
    {"Tab scale: Size tab", "Sekme boyutu: Boyut sekmesi",
     {"Échelle : onglet Taille", "Scala: scheda Dim.", "Skalierung: Tab Größe", "Escala: pestaña Tamaño", "Escala: aba Tamanho", "Skala: karta Rozmiar", "Масштаб: вкладка Размер", "倍率設定: サイズタブ", "크기 조절: 크기 탭", "缩放设置: 大小选项卡", "縮放設定: 大小分頁"}},
    {"Top Bar Tab Order", "Üst Çubuk Sekme Sırası",
     {"Ordre des onglets", "Ordine schede barra", "Reihenfolge oben", "Orden barra superior", "Ordem na barra sup.", "Kolejność paska", "Порядок вкладок", "上部バーの並び順", "상단 바 탭 순서", "顶部栏标签顺序", "頂部列分頁順序"}},
    {"Reset Order", "Sırayı Sıfırla",
     {"Réinitialiser", "Ripristina", "Zurücksetzen", "Restablecer", "Redefinir", "Resetuj", "Сбросить", "順序をリセット", "순서 재설정", "重置顺序", "重設順序"}},
    {"pinned", "sabit",
     {"fixe", "fisso", "fest", "fija", "fixa", "stała", "закр.", "固定", "고정", "固定", "固定"}},

    // Settings > Piko AI & Gmail & Shortcuts
    {"Provider:", "Sağlayıcı:",
     {"Fournisseur :", "Provider:", "Anbieter:", "Proveedor:", "Provedor:", "Dostawca:", "Провайдер:", "プロバイダ:", "제공자:", "服务商:", "服務商:"}},
    {"Get key ↗", "Anahtar al ↗",
     {"Obtenir clé ↗", "Ottieni chiave ↗", "Key holen ↗", "Obtener clave ↗", "Obter chave ↗", "Pobierz klucz ↗", "Ключ API ↗", "キー取得 ↗", "키 발급 ↗", "获取密钥 ↗", "取得金鑰 ↗"}},
    {"Click and paste API key...", "Tıklayıp API anahtarı yapıştırın...",
     {"Cliquez et collez la clé API...", "Clicca e incolla la chiave API...", "Klicken und API-Key einfügen...", "Haz clic y pega tu clave API...", "Clique e cole a chave API...", "Kliknij i wklej klucz API...", "Нажмите и вставьте API-ключ...", "クリックしてAPIキーを貼り付け...", "클릭하여 API 키를 붙여넣으세요...", "点击并粘贴 API 密钥...", "點擊並貼上 API 金鑰..."}},
    {"Save", "Kaydet",
     {"Enreg.", "Salva", "Speichern", "Guardar", "Salvar", "Zapisz", "Сохран.", "保存", "저장", "保存", "儲存"}},
    {"Tab size is now in Settings > Size.", "Sekme boyutu artık Ayarlar > Boyut altında.",
     {"La taille d'onglet est dans Réglages > Taille.", "La dimensione è ora in Impost. > Dim.", "Die Tab-Größe liegt unter Einstell. > Größe.", "El tamaño ahora está en Ajustes > Tamaño.", "O tamanho agora fica em Ajustes > Tamanho.", "Rozmiar jest teraz w Ustaw. > Rozmiar.", "Размер вкладок теперь в Настр. > Размер.", "タブサイズは 設定 > サイズ に移動しました。", "탭 크기는 이제 설정 > 크기에서 조절합니다.", "标签大小已移至 设置 > 大小。", "分頁大小已移至 設定 > 大小。"}},
    {"Stored locally in config.json (0600). Hydrogen 4 auto-falls back if busy.", "Anahtarlar yerelde (config.json) saklanır. Hydrogen 4 yoğunsa hızlı yedek modele geçer.",
     {"Stocké localement (config.json). Bascule auto si Hydrogen 4 est occupé.", "Salvata localmente in config.json. Hydrogen 4 cambia se occupato.", "Lokal in config.json gespeichert. Autom. Ausweichmodell bei Auslastung.", "Guardado en local (config.json). Hydrogen 4 cambia si está ocupado.", "Salvo localmente (config.json). Hydrogen 4 alterna se ocupado.", "Zapisano lokalnie (config.json). Auto-przełączanie przy obciążeniu.", "Хранится локально в config.json. Автозапас при загрузке.", "config.jsonにローカル保存。混雑時は自動で代替モデルへ切替。", "config.json에 로컬 저장됩니다. 혼잡 시 자동 대체됩니다.", "本地保存于 config.json。若 Hydrogen 4 繁忙将自动切换。", "本機儲存於 config.json。若 Hydrogen 4 繁忙將自動切換。"}},
    {"Testing connection...", "Bağlantı test ediliyor...",
     {"Test de connexion...", "Test connessione...", "Verbindung wird geprüft...", "Probando conexión...", "Testando conexão...", "Testowanie połączenia...", "Проверка соединения...", "接続をテスト中...", "연결 테스트 중...", "正在测试连接...", "正在測試連線..."}},
    {"Gmail (App Password / IMAPS)", "Gmail (Uygulama Şifresi / IMAPS)",
     {"Gmail (Mot de passe app / IMAPS)", "Gmail (Password app / IMAPS)", "Gmail (App-Passwort / IMAPS)", "Gmail (Contraseña app / IMAPS)", "Gmail (Senha de app / IMAPS)", "Gmail (Hasło aplikacji / IMAPS)", "Gmail (Пароль прилож. / IMAPS)", "Gmail (アプリパスワード / IMAPS)", "Gmail (앱 비밀번호 / IMAPS)", "Gmail（应用专用密码 / IMAPS）", "Gmail（應用程式密碼 / IMAPS）"}},
    {"Get App Pass ↗", "Şifre Al ↗",
     {"Mot de passe ↗", "Ottieni pass ↗", "App-Passw. ↗", "Obtener clave ↗", "Obter senha ↗", "Hasło apki ↗", "Пароль ↗", "パスワード ↗", "비밀번호 ↗", "获取密码 ↗", "取得密碼 ↗"}},
    {"Email:", "E-posta:",
     {"E-mail :", "Email:", "E-Mail:", "Correo:", "E-mail:", "E-mail:", "Почта:", "メール:", "이메일:", "邮箱:", "信箱:"}},
    {"App Pass:", "Uyg. Şifresi:",
     {"Mot passe :", "Pass app:", "App-Key:", "Clave app:", "Senha app:", "Hasło apki:", "Пароль:", "アプリPW:", "앱 비번:", "专用密码:", "專用密碼:"}},
    {"16-char Google App Password", "16 haneli Google Uygulama Şifresi",
     {"Mot de passe d'application à 16 car.", "Password per app Google a 16 caratteri", "16-stelliges Google App-Passwort", "Contraseña de app Google (16 dígitos)", "Senha de app do Google (16 caracteres)", "16-znakowe hasło aplikacji Google", "16-значный пароль приложения Google", "16桁のGoogleアプリパスワード", "16자리 Google 앱 비밀번호", "16位 Google 应用专用密码", "16位 Google 應用程式密碼"}},
    {"Connect & Sync", "Bağlan ve Eşitle",
     {"Connecter & Sync", "Collega e Sincr.", "Verbinden & Sync", "Conectar y Sinc.", "Conectar e Sinc.", "Połącz i synchr.", "Подключить", "接続して同期", "연결 및 동기화", "连接并同步", "連線並同步"}},
    {"Disconnect", "Bağlantıyı Kes",
     {"Déconnecter", "Disconnetti", "Trennen", "Desconectar", "Desconectar", "Rozłącz", "Отключить", "切断", "연결 해제", "断开连接", "中斷連線"}},
    {"Requires 2-Step Verification and a 16-char App Password (not regular password).", "2 Adımlı Doğrulama açık olmalı; normal şifre değil 16 haneli Uygulama Şifresi gerekir.",
     {"Nécessite la validation en 2 étapes et un mot de passe d'app à 16 caractères.", "Richiede verifica in 2 passaggi e password per le app a 16 caratteri.", "Erfordert Bestätigung in 2 Schritten & 16-stelliges App-Passwort.", "Requiere verificación en 2 pasos y contraseña de aplicación de 16 dígitos.", "Requer verificação em 2 etapas e senha de aplicativo de 16 caracteres.", "Wymaga weryfikacji 2-etapowej i 16-znakowego hasła aplikacji.", "Требуется 2FA и 16-значный пароль приложения (не обычный пароль).", "2段階認証と16桁のアプリパスワード（通常パス不可）が必要です。", "2단계 인증과 16자리 앱 비밀번호(일반 비밀번호 아님)가 필요합니다.", "需要开启两步验证并使用 16 位应用专用密码（非普通密码）。", "需要開啟兩步驟驗證並使用 16 位應用程式密碼（非一般密碼）。"}},
    {"Connecting via IMAPS (imap.gmail.com:993)...", "IMAPS ile bağlanılıyor...",
     {"Connexion IMAPS...", "Connessione IMAPS...", "Verbinde via IMAPS...", "Conectando por IMAPS...", "Conectando via IMAPS...", "Łączenie IMAPS...", "Подключение IMAPS...", "IMAPS接続中...", "IMAPS 연결 중...", "正在通过 IMAPS 连接...", "正在透過 IMAPS 連線..."}},
    {"Connected · Primary unread: ", "Bağlı · Birincil okunmamış: ",
     {"Connecté · Non lus : ", "Connesso · Non letti: ", "Verbunden · Ungelesen: ", "Conectado · Sin leer: ", "Conectado · Não lidos: ", "Połączono · Nieprzecz.: ", "Подкл. · Непрочит.: ", "接続済 · 未読: ", "연결됨 · 읽지 않음: ", "已连接 · 主要未读: ", "已連線 · 主要未讀: "}},
    {", Today: ", ", Bugün: ",
     {", Auj. : ", ", Oggi: ", ", Heute: ", ", Hoy: ", ", Hoje: ", ", Dziś: ", ", Сегодня: ", ", 今日: ", ", 오늘: ", ", 今日: ", ", 今日: "}},
    {"Expand / Collapse", "Aç / Kapat",
     {"Déplier / Replier", "Espandi / Riduci", "Öffnen / Schließen", "Abrir / Cerrar", "Abrir / Fechar", "Rozwiń / Zwiń", "Открыть / Свернуть", "展開 / 折りたたみ", "열기 / 닫기", "展开 / 收起", "展開 / 收起"}},
    {"Start / Pause Timer", "Sayacı Başlat / Durdur",
     {"Démarrer / Pause minuteur", "Avvia / Pausa timer", "Timer Start / Pause", "Iniciar / Pausar temp.", "Iniciar / Pausar timer", "Start / Pauza minutnika", "Старт / Пауза таймера", "タイマー開始 / 一時停止", "타이머 시작 / 일시정지", "开始 / 暂停计时器", "開始 / 暫停計時器"}},
    {"Start / Pause Watch", "Kronometre Başlat / Durdur",
     {"Démarrer / Pause chrono", "Avvia / Pausa cronometro", "Stoppuhr Start / Pause", "Iniciar / Pausar crono", "Iniciar / Pausar crono", "Start / Pauza stopera", "Старт / Пауза секундом.", "計測開始 / 一時停止", "스톱워치 시작 / 일시정지", "开始 / 暂停秒表", "開始 / 暫停碼錶"}},
    {"Ask Piko (Screen)", "Ekranı Piko'ya Sor",
     {"Demander (Écran)", "Chiedi (Schermo)", "Bildschirm fragen", "Preguntar pantalla", "Perguntar (Tela)", "Zapytaj o ekran", "Спросить по экрану", "画面について質問", "화면 AI 질문", "屏幕截图提问", "螢幕截圖提問"}},
    {"Hide / Show Island", "Gizle / Göster",
     {"Masquer / Afficher", "Mostra / Nascondi", "Aus- / Einblenden", "Ocultar / Mostrar", "Ocultar / Mostrar", "Ukryj / Pokaż", "Скрыть / Показать", "表示 / 非表示", "숨기기 / 표시", "隐藏 / 显示灵动岛", "隱藏 / 顯示靈動島"}},
    {"Click pill to open · Drop files/folders on pill for Tray · Right-click for Quick Menu",
     "Açmak için adaya tıklayın · Dosya/klasörü tepsiye sürükleyin · Sağ tık: Hızlı Menü",
     {"Clic pour ouvrir · Glissez des fichiers dans le bac · Clic droit : Menu rapide",
      "Clicca per aprire · Trascina file nel vassoio · Tasto destro: Menu",
      "Klick zum Öffnen · Dateien auf Insel ziehen · Rechtsklick: Menü",
      "Clic para abrir · Suelta archivos para bandeja · Clic derecho: Menú",
      "Clique para abrir · Solte arquivos na ilha · Botão direito: Menu",
      "Kliknij, aby otworzyć · Upuść pliki na wyspę · Prawy klik: Menu",
      "Нажмите для открытия · Бросьте файлы в лоток · ПКМ: Меню",
      "クリックで展開 · ファイルをドロップでトレイ · 右クリックでメニュー",
      "클릭하여 열기 · 파일 드롭으로 트레이 저장 · 우클릭: 빠른 메뉴",
      "点击灵动岛打开 · 拖放文件到托盘 · 右键打开快捷菜单",
      "點擊靈動島開啟 · 拖放檔案到托盤 · 右鍵開啟快捷選單"}},

    // AppController Dynamic Messages & Errors
    {"Accessibility required: remove old entry with '-' and re-add with '+'.", "Erişilebilirlik izni gerekli: Eski kaydı '-' ile silip '+' ile ekleyin.",
     {"Accessibilité requise : supprimez avec '-' et rajoutez avec '+'.", "Accessibilità richiesta: rimuovi con '-' e riaggiungi con '+'.", "Bedienungshilfe nötig: Alten Eintrag mit '-' löschen, mit '+' neu.", "Accesibilidad requerida: quita con '-' y vuelve a añadir con '+'.", "Acessibilidade necessária: remova com '-' e adicione com '+'.", "Wymagane Ułatwienia dostępu: usuń '-' i dodaj '+'.", "Нужен доступ: удалите '-' и снова добавьте '+'.", "アクセシビリティ権限が必要：'-'で削除し'+'で再追加してください。", "손쉬운 사용 권한 필요: '-'로 제거 후 '+'로 다시 추가하세요.", "需要辅助功能权限：请点 '-' 移除旧项后再点 '+' 添加。", "需要輔助使用權限：請點 '-' 移除舊項後再點 '+' 新增。"}},
    {"Re-add Accessibility (-/+) or enable Apple Events JS in browser.", "Erişilebilirlik iznini (-/+) yenileyin veya tarayıcıda Apple Events JS açın.",
     {"Réactivez l'accessibilité (-/+) ou Apple Events JS dans le navigateur.", "Rinnova Accessibilità (-/+) o attiva Apple Events JS nel browser.", "Bedienungshilfe (-/+) erneuern oder Apple Events JS aktivieren.", "Renueva Accesibilidad (-/+) o activa Apple Events JS.", "Renove Acessibilidade (-/+) ou ative Apple Events JS.", "Odnów Ułatwienia (-/+) lub włącz Apple Events JS.", "Обновите доступ (-/+) или включите Apple Events JS.", "アクセシビリティ(-/+)更新かブラウザのApple Events JSを有効にしてください。", "손쉬운 사용(-/+)을 다시 추가하거나 Apple Events JS를 켜세요.", "请重新授权辅助功能 (-/+) 或在浏览器启用 Apple Events JS。", "請重新授權輔助使用 (-/+) 或在瀏覽器啟用 Apple Events JS。"}},
    {"Automation permission denied (System Settings > Privacy > Automation).", "Otomasyon izni kapalı (Sistem Ayarları > Gizlilik > Otomasyon).",
     {"Automatisation refusée (Réglages Système > Confidentialité).", "Automazione negata (Impostazioni Sistema > Privacy).", "Automation verweigert (Systemeinstellungen > Datenschutz).", "Automatización denegada (Ajustes > Privacidad).", "Automação negada (Ajustes > Privacidade).", "Brak zgody Automatyzacji (Ustawienia > Prywatność).", "Нет прав автоматизации (Настройки > Конфиденциальность).", "オートメーション権限が拒否されました（システム設定 > プライバシー）。", "자동화 권한이 거부됨 (시스템 설정 > 개인정보 보호 > 자동화).", "自动化权限被拒绝（系统设置 > 隐私 > 自动化）。", "自動化權限被拒絕（系統設定 > 隱私權 > 自動化）。"}},
    {"Gmail connection failed.", "Gmail bağlantısı başarısız oldu.",
     {"Échec de connexion à Gmail.", "Connessione Gmail non riuscita.", "Gmail-Verbindung fehlgeschlagen.", "Error al conectar con Gmail.", "Falha na conexão com o Gmail.", "Błąd połączenia z Gmail.", "Ошибка подключения к Gmail.", "Gmail接続に失敗しました。", "Gmail 연결에 실패했습니다.", "Gmail 连接失败。", "Gmail 連線失敗。"}},
    {"Email and 16-char App Password are required.", "E-posta ve 16 haneli Uygulama Şifresi eksik.",
     {"E-mail et mot de passe d'app (16 car.) requis.", "Email e password app da 16 caratteri richiesti.", "E-Mail und 16-stelliges App-Passwort nötig.", "Se requiere correo y contraseña app de 16 dígitos.", "E-mail e senha de app de 16 dígitos são necessários.", "Wymagany e-mail i 16-znakowe hasło aplikacji.", "Нужны почта и 16-значный пароль приложения.", "メールと16桁のアプリパスワードが必要です。", "이메일과 16자리 앱 비밀번호가 필요합니다.", "需要填写邮箱和 16 位应用专用密码。", "需要填寫電子郵件與 16 位應用程式密碼。"}},
    {"Use a 16-character Google App Password (not your normal password).", "Normal şifre değil, 16 haneli Google Uygulama Şifresi gerekir.",
     {"Utilisez un mot de passe d'application Google à 16 car.", "Usa una password per app Google da 16 caratteri.", "16-stelliges App-Passwort verwenden (nicht das normale).", "Usa una contraseña de app de Google de 16 caracteres.", "Use uma senha de app Google de 16 dígitos.", "Użyj 16-znakowego hasła aplikacji Google.", "Нужен 16-значный пароль приложения Google.", "通常パスワードではなく16桁のアプリパスワードを使用してください。", "일반 비밀번호가 아닌 16자리 Google 앱 비밀번호를 사용하세요.", "请使用 16 位 Google 应用专用密码（非普通密码）。", "請使用 16 位 Google 應用程式密碼（非一般密碼）。"}},
    {"Invalid email or 16-char App Password. Ensure 2-Step Verification is enabled.", "E-posta veya 16 haneli Uygulama Şifresi hatalı. 2 Adımlı Doğrulama açık olmalı.",
     {"E-mail ou mot de passe d'app invalide. Activez la validation en 2 étapes.", "Email o password app errati. Attiva la verifica in 2 passaggi.", "Ungültige Daten. Bestätigung in 2 Schritten aktivieren.", "Correo o clave app incorrectos. Activa verificación en 2 pasos.", "E-mail ou senha incorretos. Ative verificação em 2 etapas.", "Błędny e-mail lub hasło aplikacji. Włącz weryfikację 2-etapową.", "Неверная почта или пароль. Включите 2FA.", "メールかパスワードが誤っています。2段階認証を確認してください。", "이메일 또는 앱 비밀번호가 잘못되었습니다. 2단계 인증을 확인하세요.", "邮箱或应用专用密码无效，请确认已开启两步验证。", "信箱或應用程式密碼無效，請確認已開啟兩步驟驗證。"}},
    {"Google requires extra verification; generate a new App Password in Google Account.", "Google ek doğrulama istedi; Google Hesabı > Uygulama Şifreleri bölümünden yeni şifre oluşturun.",
     {"Vérification Google requise ; créez un nouveau mot de passe d'app.", "Verifica Google richiesta; crea una nuova password per le app.", "Google verlangt Prüfung; neues App-Passwort erstellen.", "Google pide verificación; genera una nueva clave de aplicación.", "Google pede verificação; gere nova senha de app na Conta Google.", "Google wymaga weryfikacji; utwórz nowe hasło aplikacji.", "Google требует подтверждения; создайте новый пароль приложения.", "追加確認が必要です。Googleアカウントで新しいアプリパスワードを作成してください。", "Google 추가 인증이 필요합니다. Google 계정에서 새 앱 비밀번호를 생성하세요.", "Google 需要额外验证；请在 Google 账户中重新生成应用专用密码。", "Google 需要額外驗證；請在 Google 帳戶中重新產生應用程式密碼。"}},
    {"Connection timed out.", "Bağlantı zaman aşımına uğradı.",
     {"Délai de connexion dépassé.", "Connessione scaduta.", "Zeitüberschreitung der Verbindung.", "Tiempo de conexión agotado.", "Tempo limite esgotado.", "Upłynął limit czasu.", "Время ожидания истекло.", "接続がタイムアウトしました。", "연결 시간이 초과되었습니다.", "连接超时。", "連線逾時。"}},
    {"Timer Finished", "Sayaç Tamamlandı",
     {"Minuteur terminé", "Timer terminato", "Timer abgelaufen", "Temporizador listo", "Timer concluído", "Koniec odliczania", "Таймер завершён", "タイマー終了", "타이머 완료", "计时结束", "計時結束"}},
    {"Nice work. Time for a quick break.", "Kısa bir mola zamanı.",
     {"Bien joué. Prenez une courte pause.", "Ottimo lavoro. Fai una piccola pausa.", "Gut gemacht. Zeit für eine Pause.", "Buen trabajo. Hora de un descanso.", "Bom trabalho. Hora de descansar.", "Dobra robota. Czas na krótką przerwę.", "Отлично! Время для перерыва.", "お疲れ様でした。少し休憩しましょう。", "수고했습니다. 잠시 휴식을 취하세요.", "干得漂亮，休息一下吧。", "做得好，休息一下吧。"}},
    {"Weather unavailable", "Hava durumu alınamadı",
     {"Météo indisponible", "Meteo non disp.", "Wetter nicht abrufbar", "Clima no disponible", "Clima indisponível", "Pogoda niedostępna", "Погода недоступна", "天気を取得できません", "날씨 정보를 가져올 수 없음", "无法获取天气", "無法取得天氣"}},
    {"busy, answered via", "yoğun, yanıtlayan:",
     {"occupé, via", "occupato, via", "ausgelastet, via", "ocupado, vía", "ocupado, via", "zajęty, przez", "занят, ответ от", "混雑のため切替:", "혼잡하여 대체:", "繁忙，已切换至", "繁忙，已切換至"}},
    {"busy, fallback OK!", "yoğun, yedek OK!",
     {"occupé, secours OK !", "occupato, riserva OK!", "voll, Ausweichmodell OK!", "ocupado, respaldo OK!", "ocupado, reserva OK!", "zajęty, zapas OK!", "занят, резерв OK!", "混雑・予備OK！", "혼잡・대체 OK!", "繁忙，备用正常！", "繁忙，備用正常！"}},
    {"Connected!", "Bağlantı başarılı!",
     {"Connecté !", "Connesso!", "Verbunden!", "¡Conectado!", "Conectado!", "Połączono!", "Подключено!", "接続成功！", "연결 성공!", "连接成功！", "連線成功！"}},
    {"API key is empty.", "API anahtarı boş.",
     {"Clé API vide.", "Chiave API vuota.", "API-Key ist leer.", "La clave API está vacía.", "Chave API vazia.", "Brak klucza API.", "API-ключ пуст.", "APIキーが空です。", "API 키가 비어 있습니다.", "API 密钥为空。", "API 金鑰為空。"}},
    {"Testing...", "Test ediliyor...",
     {"Test...", "Verifica...", "Prüfung...", "Probando...", "Testando...", "Testowanie...", "Проверка...", "テスト中...", "테스트 중...", "测试中...", "測試中..."}},
    {"Add your API key in Settings (•••) -> Piko AI.", "Ayarlar (•••) -> Piko AI içinden API anahtarı ekleyin.",
     {"Ajoutez votre clé API dans Réglages (•••) -> Piko AI.", "Aggiungi la chiave API in Impostazioni (•••) -> Piko AI.", "API-Key in Einstellungen (•••) -> Piko AI hinzufügen.", "Añade tu clave API en Ajustes (•••) -> Piko AI.", "Adicione sua chave API em Ajustes (•••) -> Piko AI.", "Dodaj klucz API w Ustawienia (•••) -> Piko AI.", "Добавьте API-ключ в Настройках (•••) -> Piko AI.", "設定 (•••) -> Piko AI でAPIキーを追加してください。", "설정 (•••) -> Piko AI에서 API 키를 추가하세요.", "请在设置 (•••) -> Piko AI 中添加您的 API 密钥。", "請在設定 (•••) -> Piko AI 中新增您的 API 金鑰。"}},
    {"What is happening in this window? Summarize briefly.", "Bu ekranda ne oluyor? Kısaca açıkla.",
     {"Que se passe-t-il dans cette fenêtre ? Résume brièvement.", "Cosa succede in questa finestra? Riassumi brevemente.", "Was passiert in diesem Fenster? Kurz zusammenfassen.", "¿Qué pasa en esta ventana? Resume brevemente.", "O que está acontecendo nesta janela? Resuma brevemente.", "Co dzieje się w tym oknie? Podsumuj krótko.", "Что происходит в этом окне? Кратко объясни.", "このウィンドウの内容を簡潔に要約してください。", "이 창에서 무슨 일이 일어나고 있나요? 간단히 요약해 주세요.", "这个窗口中正在发生什么？请简要总结。", "這個視窗中正在發生什麼？請簡要總結。"}},
};

const std::unordered_map<std::string_view, const TranslationRow*>& translation_map() {
    static const auto* map_ptr = []() {
        auto* m = new std::unordered_map<std::string_view, const TranslationRow*>();
        m->reserve(sizeof(kTranslations) / sizeof(kTranslations[0]) * 2);
        for (const auto& row : kTranslations) {
            (*m)[std::string_view(row.en)] = &row;
        }
        return m;
    }();
    return *map_ptr;
}

} // namespace

const char* language_code(Language lang) {
    static constexpr const char* kCodes[kLanguageCount] = {
        "en", "tr", "fr", "it", "de", "es", "pt-BR", "pl", "ru", "ja", "ko", "zh-CN", "zh-TW"
    };
    return kCodes[clamp_lang(lang)];
}

Language language_from_code(const std::string& code) {
    std::string low = lower_ascii(code);
    if (low == "tr") return Language::TR;
    if (low == "fr") return Language::FR;
    if (low == "it") return Language::IT;
    if (low == "de") return Language::DE;
    if (low == "es" || low == "es-es") return Language::ES;
    if (low == "pt-br" || low == "pt" || low == "pt_br") return Language::PT_BR;
    if (low == "pl") return Language::PL;
    if (low == "ru") return Language::RU;
    if (low == "ja" || low == "jp") return Language::JA;
    if (low == "ko" || low == "kr") return Language::KO;
    if (low == "zh-cn" || low == "zh_cn" || low == "zh-hans" || low == "zh") return Language::ZH_CN;
    if (low == "zh-tw" || low == "zh_tw" || low == "zh-hant" || low == "zh-hk") return Language::ZH_TW;
    return Language::EN;
}

const char* language_native_name(Language lang) {
    static constexpr const char* kNames[kLanguageCount] = {
        "English",
        "Türkçe",
        "Français",
        "Italiano",
        "Deutsch",
        "Español (España)",
        "Português (Brasil)",
        "Polski",
        "Русский",
        "日本語",
        "한국어",
        "简体中文",
        "繁體中文"
    };
    return kNames[clamp_lang(lang)];
}

const char* language_short_code(Language lang) {
    static constexpr const char* kShort[kLanguageCount] = {
        "EN", "TR", "FR", "IT", "DE", "ES", "PT", "PL", "RU", "JA", "KO", "简", "繁"
    };
    return kShort[clamp_lang(lang)];
}

const char* weekday_short(Language lang, int wday0_sun) {
    int wd = std::max(0, std::min(6, wday0_sun));
    static constexpr const char* kWeekdays[kLanguageCount][7] = {
        {"Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat"},                 // EN
        {"Paz", "Pzt", "Sal", "Çar", "Per", "Cum", "Cmt"},                 // TR
        {"Dim", "Lun", "Mar", "Mer", "Jeu", "Ven", "Sam"},                 // FR
        {"Dom", "Lun", "Mar", "Mer", "Gio", "Ven", "Sab"},                 // IT
        {"So", "Mo", "Di", "Mi", "Do", "Fr", "Sa"},                        // DE
        {"Dom", "Lun", "Mar", "Mié", "Jue", "Vie", "Sáb"},                 // ES
        {"Dom", "Seg", "Ter", "Qua", "Qui", "Sex", "Sáb"},                 // PT_BR
        {"Nd", "Pn", "Wt", "Śr", "Cz", "Pt", "So"},                        // PL
        {"Вс", "Пн", "Вт", "Ср", "Чт", "Пт", "Сб"},                        // RU
        {"日", "月", "火", "水", "木", "金", "土"},                          // JA
        {"일", "월", "화", "수", "목", "금", "토"},                          // KO
        {"周日", "周一", "周二", "周三", "周四", "周五", "周六"},            // ZH_CN
        {"週日", "週一", "週二", "週三", "週四", "週五", "週六"}             // ZH_TW
    };
    return kWeekdays[clamp_lang(lang)][wd];
}

const char* weekday_initial(Language lang, int monday_idx) {
    int wday0 = (std::max(0, std::min(6, monday_idx)) + 1) % 7;
    if (lang == Language::EN) {
        static constexpr const char* kEn[7] = {"M", "T", "W", "T", "F", "S", "S"};
        return kEn[std::max(0, std::min(6, monday_idx))];
    }
    if (lang == Language::TR) {
        static constexpr const char* kTr[7] = {"P", "S", "Ç", "P", "C", "C", "P"};
        return kTr[std::max(0, std::min(6, monday_idx))];
    }
    if (lang == Language::ZH_CN || lang == Language::ZH_TW) {
        static constexpr const char* kZh[7] = {"一", "二", "三", "四", "五", "六", "日"};
        return kZh[std::max(0, std::min(6, monday_idx))];
    }
    return weekday_short(lang, wday0);
}

const char* month_short(Language lang, int mon0_jan) {
    int m = std::max(0, std::min(11, mon0_jan));
    static constexpr const char* kMonths[kLanguageCount][12] = {
        {"Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"},
        {"Oca", "Şub", "Mar", "Nis", "May", "Haz", "Tem", "Ağu", "Eyl", "Eki", "Kas", "Ara"},
        {"Jan", "Fév", "Mar", "Avr", "Mai", "Jun", "Jul", "Aoû", "Sep", "Oct", "Nov", "Déc"},
        {"Gen", "Feb", "Mar", "Apr", "Mag", "Giu", "Lug", "Ago", "Set", "Ott", "Nov", "Dic"},
        {"Jan", "Feb", "Mär", "Apr", "Mai", "Jun", "Jul", "Aug", "Sep", "Okt", "Nov", "Dez"},
        {"Ene", "Feb", "Mar", "Abr", "May", "Jun", "Jul", "Ago", "Sep", "Oct", "Nov", "Dic"},
        {"Jan", "Fev", "Mar", "Abr", "Mai", "Jun", "Jul", "Ago", "Set", "Out", "Nov", "Dez"},
        {"Sty", "Lut", "Mar", "Kwi", "Maj", "Cze", "Lip", "Sie", "Wrz", "Paź", "Lis", "Gru"},
        {"Янв", "Фев", "Мар", "Апр", "Май", "Июн", "Июл", "Авг", "Сен", "Окт", "Ноя", "Дек"},
        {"1月", "2月", "3月", "4月", "5月", "6月", "7月", "8月", "9月", "10月", "11月", "12月"},
        {"1월", "2월", "3월", "4월", "5월", "6월", "7월", "8월", "9월", "10월", "11월", "12월"},
        {"1月", "2月", "3月", "4月", "5月", "6月", "7月", "8月", "9月", "10月", "11月", "12月"},
        {"1月", "2月", "3月", "4月", "5月", "6月", "7月", "8月", "9月", "10月", "11月", "12月"}
    };
    return kMonths[clamp_lang(lang)][m];
}

std::string format_date_short(Language lang, int wday0_sun, int day, int mon0_jan) {
    char buf[48];
    const char* wd = weekday_short(lang, wday0_sun);
    const char* mn = month_short(lang, mon0_jan);
    if (lang == Language::JA) {
        std::snprintf(buf, sizeof(buf), "%s%d日(%s)", mn, day, wd);
    } else if (lang == Language::KO) {
        std::snprintf(buf, sizeof(buf), "%s %d일 (%s)", mn, day, wd);
    } else if (lang == Language::ZH_CN || lang == Language::ZH_TW) {
        std::snprintf(buf, sizeof(buf), "%s%d日 %s", mn, day, wd);
    } else {
        std::snprintf(buf, sizeof(buf), "%s %d %s", wd, day, mn);
    }
    return buf;
}

const char* tab_label_i18n(ExpandedTab tab, Language lang) {
    int ti = std::max(0, std::min(11, static_cast<int>(tab)));
    static constexpr const char* kTabs[12][kLanguageCount] = {
        {"Home", "Ana", "Accueil", "Home", "Start", "Inicio", "Início", "Główna", "Главная", "ホーム", "홈", "主页", "主頁"},
        {"Apps", "Uygulamalar", "Apps", "App", "Apps", "Apps", "Apps", "Apki", "Прилож.", "アプリ", "앱", "应用", "應用"},
        {"Music", "Müzik", "Musique", "Musica", "Musik", "Música", "Música", "Muzyka", "Музыка", "音楽", "음악", "音乐", "音樂"},
        {"Piko", "Piko", "Piko", "Piko", "Piko", "Piko", "Piko", "Piko", "Piko", "Piko", "Piko", "Piko", "Piko"},
        {"Clock", "Saat", "Horloge", "Orologio", "Uhr", "Reloj", "Relógio", "Zegar", "Часы", "時計", "시계", "时钟", "時鐘"},
        {"Modes", "Modlar", "Modes", "Modi", "Modi", "Modos", "Modos", "Tryby", "Режимы", "モード", "모드", "模式", "模式"},
        {"Clips", "Pano", "Presse", "Appunti", "Ablage", "Clip", "Clip", "Schowek", "Буфер", "クリップ", "클립", "剪贴板", "剪貼簿"},
        {"Tray", "Tepsi", "Bac", "Vassoio", "Fach", "Bandeja", "Bandeja", "Tacka", "Лоток", "トレイ", "트레이", "托盘", "托盤"},
        {"Calendar", "Takvim", "Agenda", "Calendario", "Kalender", "Agenda", "Agenda", "Kalend.", "Календ.", "予定", "달력", "日历", "日曆"},
        {"Mail", "Posta", "Mail", "Mail", "Mail", "Correo", "E-mail", "Poczta", "Почта", "メール", "메일", "邮件", "郵件"},
        {"Weather", "Hava", "Météo", "Meteo", "Wetter", "Clima", "Clima", "Pogoda", "Погода", "天気", "날씨", "天气", "天氣"},
        {"Settings", "Ayarlar", "Réglages", "Impost.", "Einst.", "Ajustes", "Ajustes", "Ustaw.", "Настр.", "設定", "설정", "设置", "設定"}
    };
    return kTabs[ti][clamp_lang(lang)];
}

const char* translate_ui(Language lang, const char* en, const char* tr) {
    if (!en) return tr ? tr : "";
    int idx = clamp_lang(lang);
    if (idx == 0) return en;
    if (idx == 1) return (tr && tr[0] != '\0') ? tr : en;
    const auto& m = translation_map();
    auto it = m.find(std::string_view(en));
    if (it != m.end() && it->second != nullptr) {
        const char* val = it->second->others[idx - 2];
        if (val && val[0] != '\0') return val;
    }
    return en;
}

} // namespace piko

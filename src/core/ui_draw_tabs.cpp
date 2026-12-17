#include "ui_draw_internal.hpp"
#include "config.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <ctime>

namespace piko {
namespace ui {

namespace {

std::string mask_secret(const std::string& key) {
    if (key.empty()) return "";
    if (key.size() <= 8) return std::string(key.size(), '*');
    return key.substr(0, 4) + "..." + key.substr(key.size() - 4);
}

std::string format_size_short(uint64_t bytes) {
    char buf[32];
    if (bytes >= 1024ULL * 1024ULL) {
        std::snprintf(buf, sizeof(buf), "%.1f MB", static_cast<double>(bytes) / (1024.0 * 1024.0));
    } else if (bytes >= 1024ULL) {
        std::snprintf(buf, sizeof(buf), "%llu KB", static_cast<unsigned long long>(bytes / 1024ULL));
    } else {
        std::snprintf(buf, sizeof(buf), "%llu B", static_cast<unsigned long long>(bytes));
    }
    return buf;
}

std::string format_age_short(int64_t created_epoch) {
    if (created_epoch <= 0) return "just now";
    int64_t diff = static_cast<int64_t>(std::time(nullptr)) - created_epoch;
    if (diff < 60) return "just now";
    if (diff < 3600) return std::to_string(diff / 60) + " min";
    return std::to_string(diff / 3600) + "h";
}

std::string first_utf8_glyph_upper(const std::string& s) {
    size_t i = 0;
    while (i < s.size() && (s[i] == ' ' || s[i] == '\t' || s[i] == '"' || s[i] == '\'')) ++i;
    if (i >= s.size()) return "?";
    unsigned char c0 = static_cast<unsigned char>(s[i]);
    if (c0 < 0x80) {
        return std::string(1, static_cast<char>(std::toupper(c0)));
    }
    size_t len = ((c0 & 0xE0) == 0xC0) ? 2 : (((c0 & 0xF0) == 0xE0) ? 3 : 4);
    if (i + len > s.size()) len = 1;
    std::string g = s.substr(i, len);
    if (g == "ç") return "Ç";
    if (g == "ğ") return "Ğ";
    if (g == "ı") return "I";
    if (g == "ö") return "Ö";
    if (g == "ş") return "Ş";
    if (g == "ü") return "Ü";
    return g;
}

Color avatar_color_for_sender(const std::string& s) {
    static const Color kPal[6] = {
        Color::rgba(59, 130, 246),
        Color::rgba(139, 92, 246),
        Color::rgba(16, 185, 129),
        Color::rgba(245, 158, 11),
        Color::rgba(236, 72, 153),
        Color::rgba(14, 165, 233),
    };
    unsigned h = 2166136261u;
    for (unsigned char c : s) h = (h ^ c) * 16777619u;
    return kPal[h % 6];
}

std::string format_mail_time(int64_t epoch, Language lang) {
    if (epoch <= 0) return "";
    std::time_t now_t = std::time(nullptr);
    std::time_t msg_t = static_cast<std::time_t>(epoch);
    std::tm now_tm {};
    std::tm msg_tm {};
#ifdef _WIN32
    if (localtime_s(&now_tm, &now_t) != 0 || localtime_s(&msg_tm, &msg_t) != 0) return "";
#else
    if (!localtime_r(&now_t, &now_tm) || !localtime_r(&msg_t, &msg_tm)) return "";
#endif
    char buf[24];
    if (msg_tm.tm_year == now_tm.tm_year && msg_tm.tm_yday == now_tm.tm_yday) {
        std::snprintf(buf, sizeof(buf), "%02d:%02d", msg_tm.tm_hour, msg_tm.tm_min);
        return buf;
    }
    int mi = std::max(0, std::min(11, msg_tm.tm_mon));
    const char* mname = month_short(lang, mi);
    std::snprintf(buf, sizeof(buf), "%d %s", msg_tm.tm_mday, mname);
    return buf;
}

} // namespace

static std::string weather_desc(int code, Language lang) {
    if (code == 0) return translate_ui(lang, "Clear", "Açık");
    if (code <= 2) return translate_ui(lang, "Partly Cloudy", "Parçalı Bulutlu");
    if (code <= 3) return translate_ui(lang, "Overcast", "Bulutlu");
    if (code == 45 || code == 48) return translate_ui(lang, "Foggy", "Sisli");
    if (code >= 51 && code <= 67) return translate_ui(lang, "Rain", "Yağmurlu");
    if (code >= 71 && code <= 77) return translate_ui(lang, "Snow", "Karlı");
    if (code >= 80 && code <= 82) return translate_ui(lang, "Showers", "Sağanak");
    if (code >= 95) return translate_ui(lang, "Storm", "Fırtına");
    return translate_ui(lang, "Fair", "Açık");
}

void draw_tab_music(Canvas& c, const AppState& s, Rect content, std::vector<HitRegion>* out_hits) {
    Language lang = s.settings.language;
    ThemePalette tp = resolve_theme_palette(s.settings.surface_theme);

    Rect card{content.x, content.y + 4.0f, content.w, content.h - 10.0f};
    c.fill_rounded_rect(card, 16, 16, 16, 16, tp.card);
    c.fill_radial_glow({card.x + 92.0f, card.y + card.h * 0.5f}, 185.0f,
                       tp.c_pink.with_alpha(tp.is_light ? 0.14f : 0.22f), Color{0, 0, 0, 0});
    c.stroke_rounded_rect(card, 16, 16, 16, 16, tp.border, 1.0f);

    float art_sz = std::min(154.0f, card.h - 28.0f);
    Rect art{card.x + 18.0f, card.y + (card.h - art_sz) * 0.5f, art_sz, art_sz};
    c.fill_rounded_rect_linear_gradient(
        art, 16, 16, 16, 16,
        {art.x, art.y}, {art.x + art.w, art.y + art.h},
        Color::rgba(244, 128, 110), Color::rgba(104, 72, 200));
    if (s.media.active && s.media.artwork_id != 0 && s.media.artwork_bytes && !s.media.artwork_bytes->empty()) {
        c.draw_image_data(s.media.artwork_id, s.media.artwork_bytes->data(), s.media.artwork_bytes->size(), art, 16.0f);
    } else {
        draw_nav_icon(c, ExpandedTab::Music, {art.x + art.w * 0.5f, art.y + art.h * 0.5f}, 36.0f,
                      Color::rgba(255, 255, 255, 0.85f));
    }
    c.stroke_rounded_rect(art, 16, 16, 16, 16, tp.border_strong, 1.0f);

    float rx = art.x + art.w + 26.0f;
    float rw = card.x + card.w - rx - 18.0f;

    if (!s.media.active || s.media.title.empty()) {
        draw_text_vcenter(c, tr_text(lang, "Nothing playing", "Çalan şarkı yok"),
                          Rect{rx, card.y + card.h * 0.5f - 28.0f, rw, 24.0f}, 17.0f, FontWeight::SemiBold, false, tp.text);
        draw_text_vcenter(c, tr_text(lang, "Play music in Spotify, Apple Music, or a browser",
                                     "Spotify, Apple Music veya tarayıcıdan bir parça açın"),
                          Rect{rx, card.y + card.h * 0.5f + 2.0f, rw, 20.0f}, 12.0f, FontWeight::Regular, false, tp.muted);

        if (!s.media.needs_permission_app.empty()) {
            std::string pmsg = s.media.permission_denied
                                   ? (s.media.needs_permission_app + " " + tr_text(lang, "automation permission blocked", "otomasyon izni kapalı"))
                                   : (tr_text(lang, "Allow access to ", "Erişim izni verin: ") + s.media.needs_permission_app);
            draw_text_vcenter(c, pmsg, Rect{rx, card.y + card.h * 0.5f + 28.0f, rw, 18.0f}, 11.0f, FontWeight::Medium, false, tp.c_amber);

            Rect r_perm{rx, card.y + card.h * 0.5f + 50.0f, 176.0f, 26.0f};
            if (s.media.permission_denied) {
                draw_pill_btn(c, r_perm, tr_text(lang, "Open Privacy Settings", "Gizlilik Ayarlarını Aç"),
                              tp.pill_active_bg, Color{0, 0, 0, 0}, tp.pill_active_text, 10.5f);
                add_hit(out_hits, r_perm, HitAction::OpenAutomationSettings);
            } else {
                std::string btn_lbl = tr_text(lang, "Allow ", "İzin Ver: ") + s.media.needs_permission_app;
                draw_pill_btn(c, r_perm, btn_lbl, tp.pill_active_bg, Color{0, 0, 0, 0}, tp.pill_active_text, 10.5f);
                add_hit(out_hits, r_perm, HitAction::MediaRequestPermission);
            }
        }
        return;
    }

    float title_h = std::max(26.0f, std::min(54.0f, c.measure_text_height(s.media.title, rw, 21.0f, FontWeight::Bold, false)));
    bool has_artist = !s.media.artist.empty();
    bool has_player = !s.media.player.empty();
    float block_h = title_h + (has_artist ? 28.0f : 0.0f) + (has_player ? 34.0f : 0.0f);
    float y0 = card.y + (card.h - block_h) * 0.5f;

    c.draw_text(s.media.title, Rect{rx, y0, rw, title_h + 6.0f}, 21.0f, FontWeight::Bold, false, tp.text, TextAlign::Left, true);
    float cur_y = y0 + title_h + 6.0f;

    if (has_artist) {
        draw_text_vcenter(c, s.media.artist, Rect{rx, cur_y, rw, 22.0f}, 14.5f, FontWeight::Medium, false, tp.muted);
        cur_y += 28.0f;
    }

    if (has_player) {
        Color src_dot = tp.c_purple;
        if (s.media.player.find("Spotify") != std::string::npos) src_dot = tp.c_green;
        else if (s.media.player.find("Music") != std::string::npos) src_dot = tp.c_pink;
        else if (s.media.is_browser) src_dot = tp.c_cyan;
        float pw = std::min(rw, std::max(84.0f, c.measure_text_width(s.media.player, 11.0f, FontWeight::SemiBold, false) + 36.0f));
        Rect r_src{rx, cur_y + 2.0f, pw, 26.0f};
        c.fill_rounded_rect(r_src, 13.0f, 13.0f, 13.0f, 13.0f, tp.pill_bg);
        c.stroke_rounded_rect(r_src, 13.0f, 13.0f, 13.0f, 13.0f, tp.border, 1.0f);
        c.fill_circle({r_src.x + 13.0f, r_src.y + 13.0f}, 3.5f, src_dot);
        draw_text_vcenter(c, s.media.player, Rect{r_src.x + 22.0f, r_src.y, r_src.w - 30.0f, r_src.h},
                          11.0f, FontWeight::SemiBold, false, tp.text);
    }
}

static std::string short_piko_provider_label(const AppState& s) {
    if (s.settings.ai_provider == AiProvider::OpenAI) return "via OpenAI";
    if (s.settings.ai_provider == AiProvider::Anthropic) return "via Claude";
    if (!s.chat.active_model_label.empty()) return "via " + s.chat.active_model_label;
    const std::string& m = s.settings.ai_model;
    if (m == "gemini-4-hydrogen") return "via Hydrogen 4";
    if (m == "gemini-4-carbon") return "via Carbon 4";
    if (m == "gemini-4-neon") return "via Neon 4";
    if (m == "gemini-3.5-flash-lite") return "via 3.5-lite";
    if (m == "gemini-3.1-flash-lite") return "via 3.1-lite";
    if (m == "gemini-flash-lite-latest") return "via Lite";
    return "via Gemini";
}

void draw_tab_piko(Canvas& c, const AppState& s, Rect content, std::vector<HitRegion>* out_hits, DrawMetrics* out_metrics) {
    if (out_metrics) out_metrics->chat_max_scroll = 0.0f;
    Language lang = s.settings.language;
    ThemePalette tp = resolve_theme_palette(s.settings.surface_theme);
    Color accent = resolve_accent_color(s.settings);
    bool neutral = is_neutral_accent(s.settings);
    Color white = tp.text;
    Color muted = tp.muted;

    bool show_tabs = (s.chat_sessions.size() > 1 || !s.chat.messages.empty());
    draw_text_vcenter(c, "Piko", Rect{content.x, content.y, 44.0f, 22.0f}, 13.5f, FontWeight::SemiBold, false, white);
    if (!show_tabs && s.chat.messages.empty()) {
        draw_text_vcenter(c, tr_text(lang, "What can I do for you?", "Senin için ne yapabilirim?"),
                          Rect{content.x + 48.0f, content.y, 260.0f, 22.0f}, 11.5f, FontWeight::Regular, false, muted);
    } else if (!s.chat.messages.empty()) {
        draw_eye_disc(c, {content.x + content.w * 0.5f, content.y + 11.0f}, 22.0f, s.mood, s.eyes_closed,
                      {s.eye_x_spring.value, s.eye_y_spring.value}, s.elapsed_anim_sec, true, s.settings.surface_theme);
    }

    if (!s.status_banner.empty()) {
        draw_text_vcenter(c, s.status_banner, Rect{content.x + content.w * 0.5f + 20.0f, content.y, 160.0f, 22.0f},
                          10.0f, FontWeight::Medium, false, tp.c_green, TextAlign::Right);
    }

    std::string via = short_piko_provider_label(s);
    Rect r_via{content.x + content.w - 148.0f, content.y, 144.0f, 22.0f};
    draw_text_vcenter(c, via, r_via, 10.5f, FontWeight::Medium, false,
                      s.settings.api_key.empty() ? tp.c_amber : muted, TextAlign::Right);
    add_hit(out_hits, r_via, HitAction::OpenAiSettings);

    if (!s.is_online) {
        draw_offline_panel(c, Rect{content.x, content.y + 28.0f, content.w, content.h - 28.0f}, lang, s.settings.surface_theme);
        return;
    }

    bool has_asst = false;
    for (const auto& m : s.chat.messages) {
        if (!m.is_user && !m.text.empty()) { has_asst = true; break; }
    }

    if (show_tabs) {
        float bar_y = content.y + 26.0f;
        float bar_h = 22.0f;
        float right_x = content.x + content.w;
        if (has_asst) {
            Rect r_cp{right_x - 66.0f, bar_y, 66.0f, bar_h};
            draw_pill_btn(c, r_cp, tr_text(lang, "Copy", "Kopyala"), tp.pill_bg, tp.border, muted, 9.8f);
            add_hit(out_hits, r_cp, HitAction::CopyLastReply);
            right_x -= 72.0f;
        }

        struct TabView {
            std::string title;
            bool active = false;
            bool loading = false;
            bool unread = false;
            int idx = 0;
        };
        std::vector<TabView> tabs;
        if (s.chat_sessions.empty()) {
            std::string t = tr_text(lang, "Chat", "Sohbet") + std::string(" 1");
            tabs.push_back(TabView{t, true, s.chat.loading, false, 0});
        } else {
            int act = std::max(0, std::min(static_cast<int>(s.chat_sessions.size()) - 1, s.active_chat_index));
            for (int i = 0; i < static_cast<int>(s.chat_sessions.size()); ++i) {
                const auto& cs = s.chat_sessions[i];
                std::string t = cs.title.empty()
                                    ? (tr_text(lang, "Chat", "Sohbet") + std::string(" ") + std::to_string(i + 1))
                                    : cs.title;
                tabs.push_back(TabView{t, i == act, cs.loading, cs.unread_reply && (i != act), i});
            }
        }

        int n_tabs = static_cast<int>(tabs.size());
        float plus_w = (n_tabs <= 3 && (right_x - content.x) >= 390.0f) ? 84.0f : 26.0f;
        float gap = 5.0f;
        float avail_for_tabs = std::max(80.0f, (right_x - content.x) - plus_w - static_cast<float>(n_tabs) * gap);
        float tab_w = std::max(70.0f, std::min(150.0f, avail_for_tabs / static_cast<float>(std::max(1, n_tabs))));

        float tx_tab = content.x;
        for (int i = 0; i < n_tabs; ++i) {
            const auto& tv = tabs[i];
            Rect rt{tx_tab, bar_y, tab_w, bar_h};
            bool hov = (!tv.active && s.hovered_action == HitAction::SelectChatSession && s.hovered_param == tv.idx);
            Color fill = tv.active ? tp.nav_active_bg : (hov ? tp.card_hover : tp.pill_bg);
            Color brd = tv.active ? (neutral ? tp.border_strong : accent.with_alpha(0.65f)) : tp.border;
            c.fill_rounded_rect(rt, 11.0f, 11.0f, 11.0f, 11.0f, fill);
            c.stroke_rounded_rect(rt, 11.0f, 11.0f, 11.0f, 11.0f, brd, 1.0f);

            float text_x = rt.x + 9.0f;
            if (tv.loading || tv.unread) {
                c.fill_circle({rt.x + 11.0f, rt.y + rt.h * 0.5f}, 2.6f, tv.loading ? tp.c_amber : tp.c_green);
                text_x += 9.0f;
            }
            float close_sz = 16.0f;
            Rect r_close{rt.x + rt.w - close_sz - 3.0f, rt.y + (rt.h - close_sz) * 0.5f, close_sz, close_sz};
            float lbl_w = std::max(18.0f, r_close.x - text_x - 2.0f);
            draw_text_vcenter(c, tv.title, Rect{text_x, rt.y, lbl_w, rt.h},
                              9.8f, tv.active ? FontWeight::SemiBold : FontWeight::Medium, false,
                              tv.active ? white : muted);

            bool hov_close = (s.hovered_action == HitAction::CloseChatSession && s.hovered_param == tv.idx);
            Color xcol = hov_close ? white : muted.with_alpha(0.85f);
            Point xc{r_close.x + r_close.w * 0.5f, r_close.y + r_close.h * 0.5f};
            c.draw_line({xc.x - 2.8f, xc.y - 2.8f}, {xc.x + 2.8f, xc.y + 2.8f}, xcol, 1.25f);
            c.draw_line({xc.x + 2.8f, xc.y - 2.8f}, {xc.x - 2.8f, xc.y + 2.8f}, xcol, 1.25f);

            add_hit(out_hits, rt, HitAction::SelectChatSession, tv.idx);
            add_hit(out_hits, r_close, HitAction::CloseChatSession, tv.idx);
            tx_tab += tab_w + gap;
        }

        if (tx_tab + 22.0f <= right_x + 2.0f) {
            float actual_pw = std::min(plus_w, std::max(22.0f, right_x - tx_tab));
            Rect r_new{tx_tab, bar_y, actual_pw, bar_h};
            std::string plbl = (actual_pw >= 72.0f) ? tr_text(lang, "New chat", "Yeni sohbet") : "+";
            draw_pill_btn(c, r_new, plbl, tp.pill_bg, tp.border, white, (actual_pw >= 72.0f) ? 9.8f : 13.0f);
            add_hit(out_hits, r_new, HitAction::NewChat);
        }
    }

    auto draw_input_contents = [&](Rect r_inp, float pad_l, float pad_r, float font_sz, const std::string& hint_txt) {
        bool focused = (s.focused_text_field == 4);
        Color brd = focused ? (neutral ? tp.border_strong : accent.with_alpha(0.75f)) : tp.border;
        float rad = r_inp.h * 0.5f;
        c.fill_rounded_rect(r_inp, rad, rad, rad, rad, tp.input_bg);
        c.stroke_rounded_rect(r_inp, rad, rad, rad, rad, brd, focused ? 1.3f : 1.0f);

        float tx = r_inp.x + pad_l;
        float tw = std::max(20.0f, r_inp.w - pad_l - pad_r);
        float caret_h = font_sz * 1.35f;
        float caret_y = r_inp.y + (r_inp.h - caret_h) * 0.5f;

        if (s.chat.input.empty()) {
            draw_text_vcenter(c, hint_txt, Rect{tx + (focused ? 3.0f : 0.0f), r_inp.y, tw - 3.0f, r_inp.h},
                              font_sz, FontWeight::Regular, false, muted);
            if (focused && s.caret_visible) {
                c.fill_rounded_rect(Rect{tx, caret_y, 1.8f, caret_h}, 0.9f, 0.9f, 0.9f, 0.9f, white);
            }
        } else {
            float mw = c.measure_text_width(s.chat.input, font_sz, FontWeight::Regular, false);
            float cl_w = std::min(tw - 2.0f, mw);
            if (focused && s.text_select_all) {
                c.fill_rounded_rect(Rect{tx - 2.0f, caret_y - 1.0f, std::min(tw, cl_w + 5.0f), caret_h + 2.0f},
                                    4.0f, 4.0f, 4.0f, 4.0f, tp.c_blue.with_alpha(0.24f));
            }
            draw_text_vcenter(c, s.chat.input, Rect{tx, r_inp.y, tw, r_inp.h},
                              font_sz, FontWeight::Regular, false, white);
            if (focused && s.caret_visible) {
                c.fill_rounded_rect(Rect{tx + cl_w + 1.5f, caret_y, 1.8f, caret_h}, 0.9f, 0.9f, 0.9f, 0.9f, white);
            }
        }
    };

    float top_y = content.y + (show_tabs ? 54.0f : 28.0f);

    if (s.chat.messages.empty()) {
        float mid_y = top_y + std::max(6.0f, ((content.y + content.h) - top_y - 146.0f) * 0.5f);
        Point disc_c{content.x + content.w * 0.5f, mid_y + 26.0f};
        draw_eye_disc(c, disc_c, 54.0f, s.mood, s.eyes_closed,
                      {s.eye_x_spring.value, s.eye_y_spring.value}, s.elapsed_anim_sec, true, s.settings.surface_theme);
        add_hit(out_hits, Rect{disc_c.x - 27.0f, disc_c.y - 27.0f, 54.0f, 54.0f}, HitAction::PokeMascot, 0, true);

        Rect r_inp{content.x + 48.0f, mid_y + 66.0f, content.w - 96.0f, 36.0f};
        std::string hint = s.chat.has_screenshot
                               ? (std::string("[") + s.chat.target_window + "] " + tr_text(lang, "Ask about this window...", "Pencere hakkında sor..."))
                               : tr_text(lang, "Ask Piko something...", "Piko'ya bir şey sor...");
        draw_input_contents(r_inp, 16.0f, 68.0f, 12.0f, hint);
        add_hit(out_hits, Rect{r_inp.x, r_inp.y, r_inp.w - 68.0f, r_inp.h}, HitAction::EditChatInput);

        Rect r_cam{r_inp.x + r_inp.w - 62.0f, r_inp.y + 6.0f, 24.0f, 24.0f};
        Color cam_col = s.chat.capturing ? tp.c_amber : (s.chat.has_screenshot ? tp.c_green : muted);
        draw_icon_camera(c, {r_cam.x + 12.0f, r_cam.y + 12.0f}, 14.0f, cam_col);
        add_hit(out_hits, r_cam, HitAction::CaptureFrontWindow);

        Rect r_send{r_inp.x + r_inp.w - 32.0f, r_inp.y + 4.0f, 28.0f, 28.0f};
        c.fill_circle({r_send.x + 14.0f, r_send.y + 14.0f}, 14.0f, tp.pill_active_bg);
        draw_icon_up_arrow(c, {r_send.x + 14.0f, r_send.y + 14.0f}, 13.5f, tp.pill_active_text);
        add_hit(out_hits, r_send, HitAction::SendChat);

        if (!s.chat.error.empty()) {
            bool no_key = s.settings.api_key.empty();
            float err_w = no_key ? (content.w - 216.0f) : (content.w - 96.0f);
            c.draw_text(s.chat.error, Rect{content.x + 48.0f, mid_y + 112.0f, err_w, 38.0f},
                        10.5f, FontWeight::Regular, false, tp.c_red,
                        no_key ? TextAlign::Left : TextAlign::Center, true);
            if (no_key) {
                Rect r_addk{content.x + content.w - 156.0f, mid_y + 114.0f, 108.0f, 24.0f};
                draw_pill_btn(c, r_addk, tr_text(lang, "Add API key", "API Key Ekle"),
                              tp.pill_active_bg, Color{0, 0, 0, 0}, tp.pill_active_text, 10.5f);
                add_hit(out_hits, r_addk, HitAction::OpenAiSettings);
            }
        } else {
            const char* chips_en[4] = {"Explain", "Check spelling", "Translate", "Summarize"};
            const char* chips_tr[4] = {"Açıkla", "Yazım Denetimi", "Çevir", "Özetle"};
            float cx = content.x + 56.0f;
            float cw = (content.w - 112.0f - 24.0f) / 4.0f;
            for (int i = 0; i < 4; ++i) {
                Rect rc{cx + static_cast<float>(i) * (cw + 8.0f), mid_y + 114.0f, cw, 26.0f};
                draw_pill_btn(c, rc, tr_text(lang, chips_en[i], chips_tr[i]),
                              tp.pill_bg, tp.border, white, 10.5f, FontWeight::Medium);
                add_hit(out_hits, rc, HitAction::QuickPromptChip, i);
            }
        }
        return;
    }

    // Full scrollable multi-message chat transcript
    Rect vp{content.x, top_y, content.w, std::max(60.0f, (content.y + content.h) - top_y - 40.0f)};
    c.fill_rounded_rect(vp, 12, 12, 12, 12, tp.card);
    c.stroke_rounded_rect(vp, 12, 12, 12, 12, tp.border, 1.0f);

    const float pad_x = 12.0f;
    const float pad_y = 8.0f;
    const float sb_w = 10.0f;
    const float text_w = vp.w - pad_x * 2.0f - sb_w;

    struct LaidMsg {
        bool is_user = false;
        float y = 0.0f;
        float h = 0.0f;
        float bubble_w = 0.0f;
        const std::string* text = nullptr;
    };
    std::vector<LaidMsg> laid;
    laid.reserve(s.chat.messages.size());

    float acc_y = 0.0f;
    for (size_t i = 0; i < s.chat.messages.size(); ++i) {
        const auto& m = s.chat.messages[i];
        LaidMsg lm;
        lm.is_user = m.is_user;
        lm.text = &m.text;
        lm.y = acc_y;
        if (m.is_user) {
            float raw_w = c.measure_text_width(m.text, 11.0f, FontWeight::Regular, false);
            lm.bubble_w = std::min(text_w * 0.80f, std::max(72.0f, raw_w + 24.0f));
            float th = c.measure_text_height(m.text, lm.bubble_w - 22.0f, 11.0f, FontWeight::Regular, false);
            lm.h = std::max(24.0f, th + 10.0f);
        } else {
            lm.bubble_w = text_w;
            float th = c.measure_text_height(m.text, text_w, 11.5f, FontWeight::Regular, false);
            lm.h = std::max(18.0f, th + 4.0f);
        }
        acc_y += lm.h + 10.0f;
        laid.push_back(lm);
    }

    float thinking_y = acc_y;
    if (s.chat.loading) acc_y += 26.0f;
    float err_y = acc_y;
    float err_h = 0.0f;
    if (!s.chat.error.empty()) {
        err_h = std::max(18.0f, c.measure_text_height(s.chat.error, text_w, 10.5f, FontWeight::Regular, false) + 4.0f);
        acc_y += err_h + 6.0f;
    }

    float total_h = (acc_y > 0.0f ? acc_y - 4.0f : 0.0f) + pad_y * 2.0f;
    float max_sc = std::max(0.0f, total_h - vp.h);
    if (out_metrics) out_metrics->chat_max_scroll = max_sc;
    float eff_scroll = s.chat.auto_scroll_bottom ? max_sc : std::max(0.0f, std::min(s.chat.scroll_y, max_sc));

    c.save();
    c.clip_rounded_rect(vp, 12, 12, 12, 12);
    for (const auto& lm : laid) {
        float y = vp.y + pad_y + lm.y - eff_scroll;
        if (y + lm.h < vp.y - 16.0f || y > vp.y + vp.h + 16.0f) continue;
        if (lm.is_user) {
            Rect ru{vp.x + pad_x, y, lm.bubble_w, lm.h};
            c.fill_rounded_rect(ru, 11, 11, 11, 11, tp.card_alt);
            c.stroke_rounded_rect(ru, 11, 11, 11, 11, tp.border, 1.0f);
            c.draw_text(*lm.text, Rect{ru.x + 11.0f, ru.y + 5.0f, ru.w - 22.0f, lm.h + 10.0f},
                        11.0f, FontWeight::Regular, false, white, TextAlign::Left, true);
        } else {
            c.draw_text(*lm.text, Rect{vp.x + pad_x, y, text_w, lm.h + 12.0f},
                        11.5f, FontWeight::Regular, false, white, TextAlign::Left, true);
        }
    }
    if (s.chat.loading) {
        float y = vp.y + pad_y + thinking_y - eff_scroll;
        draw_bouncing_dots(c, {vp.x + pad_x + 12.0f, y + 10.0f}, 2.4f, 6.0f, s.elapsed_anim_sec, muted);
        draw_text_vcenter(c, tr_text(lang, "Thinking...", "Düşünüyor..."),
                          Rect{vp.x + pad_x + 28.0f, y, 160.0f, 20.0f}, 11.0f, FontWeight::Medium, false, muted);
    }
    if (!s.chat.error.empty()) {
        float y = vp.y + pad_y + err_y - eff_scroll;
        c.draw_text(s.chat.error, Rect{vp.x + pad_x, y, text_w, err_h + 10.0f},
                    10.5f, FontWeight::Regular, false, tp.c_red, TextAlign::Left, true);
    }
    c.restore();

    if (max_sc > 1.0f) {
        Rect track{vp.x + vp.w - 6.0f, vp.y + 8.0f, 3.0f, vp.h - 16.0f};
        c.fill_rounded_rect(track, 1.5f, 1.5f, 1.5f, 1.5f, tp.scroll_track);
        float ratio = vp.h / std::max(vp.h + 1.0f, total_h);
        float thumb_h = std::max(22.0f, track.h * ratio);
        float thumb_y = track.y + (track.h - thumb_h) * (eff_scroll / max_sc);
        c.fill_rounded_rect(Rect{track.x, thumb_y, track.w, thumb_h},
                            1.5f, 1.5f, 1.5f, 1.5f, tp.scroll_thumb);
    }

    Rect r_inp{content.x, content.y + content.h - 34.0f, content.w, 34.0f};
    std::string cont_hint = s.chat.has_screenshot
                                ? (std::string("[") + s.chat.target_window + "] " + tr_text(lang, "Continue...", "Devam et..."))
                                : tr_text(lang, "Continue...", "Devam et...");
    draw_input_contents(r_inp, 15.0f, 66.0f, 11.5f, cont_hint);
    add_hit(out_hits, Rect{r_inp.x, r_inp.y, r_inp.w - 66.0f, r_inp.h}, HitAction::EditChatInput);

    Rect r_cam{r_inp.x + r_inp.w - 60.0f, r_inp.y + 5.0f, 24.0f, 24.0f};
    Color cam_col = s.chat.capturing ? tp.c_amber : (s.chat.has_screenshot ? tp.c_green : muted);
    draw_icon_camera(c, {r_cam.x + 12.0f, r_cam.y + 12.0f}, 14.0f, cam_col);
    add_hit(out_hits, r_cam, HitAction::CaptureFrontWindow);

    Rect r_send{r_inp.x + r_inp.w - 31.0f, r_inp.y + 3.5f, 27.0f, 27.0f};
    c.fill_circle({r_send.x + 13.5f, r_send.y + 13.5f}, 13.5f, tp.pill_active_bg);
    draw_icon_up_arrow(c, {r_send.x + 13.5f, r_send.y + 13.5f}, 13.0f, tp.pill_active_text);
    add_hit(out_hits, r_send, HitAction::SendChat);
}

void draw_tab_clock(Canvas& c, const AppState& s, Rect content, std::vector<HitRegion>* out_hits) {
    Language lang = s.settings.language;
    ThemePalette tp = resolve_theme_palette(s.settings.surface_theme);
    Color white = tp.text;
    Color muted = tp.muted;
    Color purple = tp.c_purple;
    Color cyan = tp.c_cyan;

    // Header: Segmented Timer / Stopwatch toggle
    Rect r_seg{content.x, content.y - 2.0f, 176.0f, 24.0f};
    c.fill_rounded_rect(r_seg, 12, 12, 12, 12, tp.card);
    c.stroke_rounded_rect(r_seg, 12, 12, 12, 12, tp.border, 1.0f);
    Rect r_tm{r_seg.x + 2.0f, r_seg.y + 2.0f, 80.0f, 20.0f};
    Rect r_sw{r_seg.x + 84.0f, r_seg.y + 2.0f, 90.0f, 20.0f};
    if (!s.clock_stopwatch_mode) c.fill_rounded_rect(r_tm, 10, 10, 10, 10, tp.nav_active_bg);
    else c.fill_rounded_rect(r_sw, 10, 10, 10, 10, tp.nav_active_bg);
    draw_text_vcenter(c, tr_text(lang, "Timer", "Sayaç"), r_tm, 10.5f, FontWeight::SemiBold, false,
                      !s.clock_stopwatch_mode ? white : muted, TextAlign::Center);
    draw_text_vcenter(c, tr_text(lang, "Stopwatch", "Kronometre"), r_sw, 10.5f, FontWeight::SemiBold, false,
                      s.clock_stopwatch_mode ? white : muted, TextAlign::Center);
    add_hit(out_hits, r_tm, HitAction::ClockSelectMode, 0);
    add_hit(out_hits, r_sw, HitAction::ClockSelectMode, 1);

    if (!s.clock_stopwatch_mode) {
        // TIMER MODE
        if (s.focus.running) {
            Rect r_add{content.x + content.w - 64.0f, content.y - 1.0f, 64.0f, 22.0f};
            draw_pill_btn(c, r_add, tr_text(lang, "+5 min", "+5 dk"), tp.pill_bg, tp.border, white, 10.5f);
            add_hit(out_hits, r_add, HitAction::FocusAdd5Min);
        } else {
            const char* pnames[5] = {"5", "15", "25", "45", "60"};
            for (int i = 0; i < 5; ++i) {
                Rect rp{content.x + content.w - 166.0f + static_cast<float>(i) * 27.0f, content.y - 1.0f, 25.0f, 22.0f};
                bool active = (s.focus.preset_index == i);
                if (active) c.fill_rounded_rect(rp, 6, 6, 6, 6, tp.nav_active_bg);
                draw_text_vcenter(c, pnames[i], rp, 11.0f, active ? FontWeight::Bold : FontWeight::Regular, true,
                                  active ? white : muted, TextAlign::Center);
                add_hit(out_hits, rp, HitAction::FocusSelectPreset, i);
            }
            draw_text_vcenter(c, tr_text(lang, "min", "dk"), Rect{content.x + content.w - 28.0f, content.y - 1.0f, 28.0f, 22.0f},
                              10.5f, FontWeight::Regular, false, muted, TextAlign::Right);
        }

        Point disc_c{content.x + 74.0f, content.y + 98.0f};
        draw_eye_disc(c, disc_c, 82.0f, s.mood, s.eyes_closed,
                      {s.eye_x_spring.value, s.eye_y_spring.value}, s.elapsed_anim_sec, true, s.settings.surface_theme);
        add_hit(out_hits, Rect{disc_c.x - 41.0f, disc_c.y - 41.0f, 82.0f, 82.0f}, HitAction::PokeMascot, 0, true);

        Point dial_c{content.x + content.w * 0.5f, content.y + 98.0f};
        float dial_r = 72.0f;
        c.fill_radial_glow(dial_c, dial_r + 18.0f, purple.with_alpha(s.focus.running ? 0.22f : 0.12f), Color{0, 0, 0, 0});
        for (int i = 0; i < 60; ++i) {
            float ang = static_cast<float>(i) * 6.0f * 3.14159265f / 180.0f;
            float r0 = dial_r - 2.0f;
            float r1 = dial_r + ((i % 5 == 0) ? 3.5f : 1.5f);
            c.draw_line({dial_c.x + std::cos(ang) * r0, dial_c.y + std::sin(ang) * r0},
                        {dial_c.x + std::cos(ang) * r1, dial_c.y + std::sin(ang) * r1},
                        tp.text.with_alpha((i % 5 == 0) ? 0.28f : 0.12f), 1.0f);
        }
        c.stroke_circle(dial_c, dial_r - 7.0f, tp.border, 2.5f);
        float frac = (s.focus.total_sec > 0) ? static_cast<float>(s.focus.remaining_sec) / static_cast<float>(s.focus.total_sec) : 0.0f;
        float sweep = 360.0f * frac;
        c.stroke_arc(dial_c, dial_r - 7.0f, -90.0f, sweep, purple, 2.8f);
        float tip_rad = (-90.0f + sweep) * 3.14159265f / 180.0f;
        c.fill_circle({dial_c.x + std::cos(tip_rad) * (dial_r - 7.0f), dial_c.y + std::sin(tip_rad) * (dial_r - 7.0f)}, 3.5f, white);

        draw_nav_icon(c, ExpandedTab::Modes, {dial_c.x, dial_c.y - 34.0f}, 11.0f, purple);
        draw_text_vcenter(c, format_mmss(s.focus.remaining_sec),
                          Rect{dial_c.x - 52.0f, dial_c.y - 20.0f, 104.0f, 34.0f}, 27.0f, FontWeight::Bold, false, white, TextAlign::Center);
        draw_text_vcenter(c, std::string(tr_text(lang, "Done at ", "Bitiş ")) + s.focus.done_at_text,
                          Rect{dial_c.x - 50.0f, dial_c.y + 16.0f, 100.0f, 16.0f}, 10.0f, FontWeight::Regular, false, muted, TextAlign::Center);

        bool paused_mid = (!s.focus.running && s.focus.remaining_sec < s.focus.total_sec);
        if (s.focus.running || paused_mid) {
            Point p_stop{content.x + content.w - 94.0f, content.y + 78.0f};
            Point p_main{content.x + content.w - 38.0f, content.y + 78.0f};
            c.fill_circle(p_stop, 20.0f, tp.pill_bg);
            c.stroke_circle(p_stop, 20.0f, tp.border, 1.0f);
            draw_icon_stop(c, p_stop, 12.0f, white);
            draw_text_vcenter(c, tr_text(lang, "Reset", "Sıfırla"), Rect{p_stop.x - 24.0f, p_stop.y + 24.0f, 48.0f, 16.0f},
                              10.0f, FontWeight::Medium, false, muted, TextAlign::Center);
            add_hit(out_hits, Rect{p_stop.x - 24.0f, p_stop.y - 24.0f, 48.0f, 64.0f}, HitAction::FocusStop);

            c.fill_circle(p_main, 22.0f, tp.pill_active_bg);
            if (s.focus.running) draw_icon_pause(c, p_main, 14.0f, tp.pill_active_text);
            else draw_icon_play(c, p_main, 14.0f, tp.pill_active_text);
            draw_text_vcenter(c, s.focus.running ? tr_text(lang, "Pause", "Duraklat") : tr_text(lang, "Resume", "Devam"),
                              Rect{p_main.x - 26.0f, p_main.y + 24.0f, 52.0f, 16.0f},
                              10.0f, FontWeight::Medium, false, white, TextAlign::Center);
            add_hit(out_hits, Rect{p_main.x - 24.0f, p_main.y - 24.0f, 48.0f, 64.0f}, HitAction::FocusToggle);
        } else {
            Point p_start{content.x + content.w - 58.0f, content.y + 78.0f};
            c.fill_circle(p_start, 22.0f, tp.pill_active_bg);
            draw_icon_play(c, p_start, 14.0f, tp.pill_active_text);
            draw_text_vcenter(c, tr_text(lang, "Start", "Başlat"), Rect{p_start.x - 26.0f, p_start.y + 24.0f, 52.0f, 16.0f},
                              10.5f, FontWeight::Medium, false, white, TextAlign::Center);
            add_hit(out_hits, Rect{p_start.x - 26.0f, p_start.y - 26.0f, 52.0f, 68.0f}, HitAction::FocusToggle);
        }
        return;
    }

    // STOPWATCH MODE
    draw_text_vcenter(c, s.stopwatch.running ? tr_text(lang, "Counting", "Sayıyor") : tr_text(lang, "Ready", "Hazır"),
                      Rect{content.x + content.w - 110.0f, content.y, 110.0f, 20.0f},
                      11.0f, FontWeight::Medium, false, s.stopwatch.running ? cyan : muted, TextAlign::Right);

    if (s.stopwatch.laps.empty()) {
        Point disc_c{content.x + 74.0f, content.y + 98.0f};
        draw_eye_disc(c, disc_c, 82.0f, s.mood, s.eyes_closed,
                      {s.eye_x_spring.value, s.eye_y_spring.value}, s.elapsed_anim_sec, true, s.settings.surface_theme);
        add_hit(out_hits, Rect{disc_c.x - 41.0f, disc_c.y - 41.0f, 82.0f, 82.0f}, HitAction::PokeMascot, 0, true);
    } else {
        Rect r_laps{content.x, content.y + 34.0f, 168.0f, content.h - 36.0f};
        c.fill_rounded_rect(r_laps, 12, 12, 12, 12, tp.card);
        c.stroke_rounded_rect(r_laps, 12, 12, 12, 12, tp.border, 1.0f);
        draw_text_vcenter(c, tr_text(lang, "Laps", "Turlar"), Rect{r_laps.x + 12.0f, r_laps.y + 8.0f, 90.0f, 14.0f},
                          10.5f, FontWeight::SemiBold, false, cyan);
        int max_l = std::min(5, static_cast<int>(s.stopwatch.laps.size()));
        int total_l = static_cast<int>(s.stopwatch.laps.size());
        for (int i = 0; i < max_l; ++i) {
            float ly = r_laps.y + 28.0f + static_cast<float>(i) * 23.0f;
            char lbuf[16];
            std::snprintf(lbuf, sizeof(lbuf), "%s %d", tr_text(lang, "Lap", "Tur"), total_l - i);
            draw_text_vcenter(c, lbuf, Rect{r_laps.x + 12.0f, ly, 60.0f, 16.0f}, 10.0f, FontWeight::Regular, false, muted);
            draw_text_vcenter(c, format_stopwatch(s.stopwatch.laps[i]), Rect{r_laps.x + 74.0f, ly, r_laps.w - 86.0f, 16.0f},
                              10.5f, FontWeight::SemiBold, true, white, TextAlign::Right);
        }
    }

    Point dial_c{content.x + content.w * 0.5f, content.y + 98.0f};
    float dial_r = 72.0f;
    c.fill_radial_glow(dial_c, dial_r + 18.0f, cyan.with_alpha(s.stopwatch.running ? 0.22f : 0.11f), Color{0, 0, 0, 0});
    for (int i = 0; i < 60; ++i) {
        float ang = static_cast<float>(i) * 6.0f * 3.14159265f / 180.0f;
        float r0 = dial_r - 2.0f;
        float r1 = dial_r + ((i % 5 == 0) ? 3.5f : 1.5f);
        c.draw_line({dial_c.x + std::cos(ang) * r0, dial_c.y + std::sin(ang) * r0},
                    {dial_c.x + std::cos(ang) * r1, dial_c.y + std::sin(ang) * r1},
                    tp.text.with_alpha((i % 5 == 0) ? 0.28f : 0.12f), 1.0f);
    }
    c.stroke_circle(dial_c, dial_r - 7.0f, tp.border, 2.5f);
    float sec_mod = static_cast<float>(std::fmod(s.stopwatch.elapsed_sec, 60.0));
    float sweep = (sec_mod / 60.0f) * 360.0f;
    if (s.stopwatch.elapsed_sec > 0.01) {
        c.stroke_arc(dial_c, dial_r - 7.0f, -90.0f, sweep, cyan, 2.8f);
    }
    float tip_rad = (-90.0f + sweep) * 3.14159265f / 180.0f;
    c.fill_circle({dial_c.x + std::cos(tip_rad) * (dial_r - 7.0f), dial_c.y + std::sin(tip_rad) * (dial_r - 7.0f)}, 3.5f, white);

    draw_nav_icon(c, ExpandedTab::Clock, {dial_c.x, dial_c.y - 34.0f}, 11.0f, cyan);
    draw_text_vcenter(c, format_stopwatch(s.stopwatch.elapsed_sec),
                      Rect{dial_c.x - 54.0f, dial_c.y - 20.0f, 108.0f, 34.0f}, 24.0f, FontWeight::Bold, false, white, TextAlign::Center);
    std::string lap_sub = std::to_string(s.stopwatch.laps.size()) + " " + tr_text(lang, "laps", "tur");
    draw_text_vcenter(c, lap_sub, Rect{dial_c.x - 50.0f, dial_c.y + 16.0f, 100.0f, 16.0f},
                      10.0f, FontWeight::Regular, false, muted, TextAlign::Center);

    if (s.stopwatch.running) {
        Point p_lap{content.x + content.w - 94.0f, content.y + 78.0f};
        Point p_pause{content.x + content.w - 38.0f, content.y + 78.0f};
        c.fill_circle(p_lap, 20.0f, tp.pill_bg);
        c.stroke_circle(p_lap, 20.0f, tp.border, 1.0f);
        draw_icon_plus(c, p_lap, 13.0f, white);
        draw_text_vcenter(c, tr_text(lang, "Lap", "Tur"), Rect{p_lap.x - 24.0f, p_lap.y + 24.0f, 48.0f, 16.0f},
                          10.0f, FontWeight::Medium, false, muted, TextAlign::Center);
        add_hit(out_hits, Rect{p_lap.x - 24.0f, p_lap.y - 24.0f, 48.0f, 64.0f}, HitAction::StopwatchLap);

        c.fill_circle(p_pause, 22.0f, tp.pill_active_bg);
        draw_icon_pause(c, p_pause, 14.0f, tp.pill_active_text);
        draw_text_vcenter(c, tr_text(lang, "Pause", "Duraklat"), Rect{p_pause.x - 26.0f, p_pause.y + 24.0f, 52.0f, 16.0f},
                          10.0f, FontWeight::Medium, false, white, TextAlign::Center);
        add_hit(out_hits, Rect{p_pause.x - 24.0f, p_pause.y - 24.0f, 48.0f, 64.0f}, HitAction::StopwatchToggle);
    } else if (s.stopwatch.elapsed_sec > 0.01) {
        Point p_reset{content.x + content.w - 94.0f, content.y + 78.0f};
        Point p_start{content.x + content.w - 38.0f, content.y + 78.0f};
        c.fill_circle(p_reset, 20.0f, tp.pill_bg);
        c.stroke_circle(p_reset, 20.0f, tp.border, 1.0f);
        draw_icon_stop(c, p_reset, 12.0f, white);
        draw_text_vcenter(c, tr_text(lang, "Reset", "Sıfırla"), Rect{p_reset.x - 24.0f, p_reset.y + 24.0f, 48.0f, 16.0f},
                          10.0f, FontWeight::Medium, false, muted, TextAlign::Center);
        add_hit(out_hits, Rect{p_reset.x - 24.0f, p_reset.y - 24.0f, 48.0f, 64.0f}, HitAction::StopwatchReset);

        c.fill_circle(p_start, 22.0f, tp.pill_active_bg);
        draw_icon_play(c, p_start, 14.0f, tp.pill_active_text);
        draw_text_vcenter(c, tr_text(lang, "Resume", "Devam"), Rect{p_start.x - 26.0f, p_start.y + 24.0f, 52.0f, 16.0f},
                          10.0f, FontWeight::Medium, false, white, TextAlign::Center);
        add_hit(out_hits, Rect{p_start.x - 24.0f, p_start.y - 24.0f, 48.0f, 64.0f}, HitAction::StopwatchToggle);
    } else {
        Point p_start{content.x + content.w - 58.0f, content.y + 78.0f};
        c.fill_circle(p_start, 22.0f, tp.pill_active_bg);
        draw_icon_play(c, p_start, 14.0f, tp.pill_active_text);
        draw_text_vcenter(c, tr_text(lang, "Start", "Başlat"), Rect{p_start.x - 26.0f, p_start.y + 24.0f, 52.0f, 16.0f},
                          10.5f, FontWeight::Medium, false, white, TextAlign::Center);
        add_hit(out_hits, Rect{p_start.x - 26.0f, p_start.y - 26.0f, 52.0f, 68.0f}, HitAction::StopwatchToggle);
    }
}

void draw_tab_modes(Canvas& c, const AppState& s, Rect content, std::vector<HitRegion>* out_hits) {
    Language lang = s.settings.language;
    ThemePalette tp = resolve_theme_palette(s.settings.surface_theme);
    Color white = tp.text;
    Color muted = tp.muted;

    draw_text_vcenter(c, tr_text(lang, "Modes", "Modlar"), Rect{content.x, content.y, 80.0f, 20.0f}, 13.0f, FontWeight::SemiBold, false, white);
    draw_text_vcenter(c, tr_text(lang, "Behavior & visibility", "Davranış ve görünürlük"),
                      Rect{content.x + 62.0f, content.y, 200.0f, 20.0f}, 11.5f, FontWeight::Regular, false, muted);

    struct ModeCard { const char* en; const char* tr; const char* sub_en; const char* sub_tr; bool on; HitAction act; };
    ModeCard cards[3] = {
        {"Quiet", "Sessiz", "Mute chimes & popups", "Sesleri ve uyarıları sustur", s.settings.quiet_mode, HitAction::ToggleQuiet},
        {"Hide in games", "Oyunlarda gizle", "Auto-hide on fullscreen", "Tam ekranda otomatik gizle", s.settings.hide_in_games, HitAction::ToggleHideInGames},
        {"Open on hover", "Üzerine gelince aç", "Expand idle pill on hover", "İmleçle adayı aç", s.settings.hover_to_expand, HitAction::ToggleHoverExpand},
    };

    float cw = (content.w - 20.0f) / 3.0f;
    for (int i = 0; i < 3; ++i) {
        Rect rc{content.x + static_cast<float>(i) * (cw + 10.0f), content.y + 30.0f, cw, content.h - 34.0f};
        c.fill_rounded_rect(rc, 14, 14, 14, 14, cards[i].on ? tp.card_hover : tp.card);
        c.stroke_rounded_rect(rc, 14, 14, 14, 14,
                              cards[i].on ? tp.c_purple.with_alpha(0.55f) : tp.border, 1.0f);
        draw_text_vcenter(c, tr_text(lang, cards[i].en, cards[i].tr), Rect{rc.x + 14.0f, rc.y + 14.0f, rc.w - 28.0f, 18.0f},
                          12.5f, FontWeight::SemiBold, false, white);
        c.draw_text(tr_text(lang, cards[i].sub_en, cards[i].sub_tr), Rect{rc.x + 14.0f, rc.y + 40.0f, rc.w - 28.0f, 38.0f},
                    11.0f, FontWeight::Regular, false, muted, TextAlign::Left, true);
        draw_ios_toggle(c, Rect{rc.x + 14.0f, rc.y + rc.h - 32.0f, 34.0f, 18.0f}, cards[i].on, tp.toggle_off);
        add_hit(out_hits, rc, cards[i].act);
    }
}

void draw_tab_clips(Canvas& c, const AppState& s, Rect content, std::vector<HitRegion>* out_hits) {
    Language lang = s.settings.language;
    ThemePalette tp = resolve_theme_palette(s.settings.surface_theme);
    Color white = tp.text;
    Color muted = tp.muted;

    draw_text_vcenter(c, tr_text(lang, "Clipboard", "Pano"), Rect{content.x, content.y, 76.0f, 20.0f},
                      13.0f, FontWeight::SemiBold, false, white);
    std::string cnt = std::to_string(s.clips.size()) + " " + tr_text(lang, "items", "öğe");
    draw_text_vcenter(c, cnt, Rect{content.x + 78.0f, content.y, 80.0f, 20.0f}, 11.5f, FontWeight::Regular, false, muted);

    if (!s.status_banner.empty()) {
        draw_text_vcenter(c, s.status_banner, Rect{content.x + 170.0f, content.y, 180.0f, 20.0f},
                          11.0f, FontWeight::Medium, false, tp.c_green, TextAlign::Center);
    }

    if (s.clips.size() > 4) {
        Rect r_l{content.x + content.w - 134.0f, content.y, 20.0f, 20.0f};
        Rect r_r{content.x + content.w - 110.0f, content.y, 20.0f, 20.0f};
        draw_text_vcenter(c, "<", r_l, 12.0f, FontWeight::Bold, false, muted, TextAlign::Center);
        draw_text_vcenter(c, ">", r_r, 12.0f, FontWeight::Bold, false, muted, TextAlign::Center);
        add_hit(out_hits, r_l, HitAction::ScrollClipsLeft);
        add_hit(out_hits, r_r, HitAction::ScrollClipsRight);
    }

    Rect r_clr{content.x + content.w - 88.0f, content.y, 88.0f, 20.0f};
    draw_text_vcenter(c, tr_text(lang, "Clear history", "Temizle"), r_clr, 11.0f, FontWeight::Medium, false, muted, TextAlign::Right);
    add_hit(out_hits, r_clr, HitAction::ClearClips);

    if (s.clips.empty()) {
        Rect empty_r{content.x, content.y + 28.0f, content.w, content.h - 30.0f};
        c.fill_rounded_rect(empty_r, 14, 14, 14, 14, tp.card);
        c.stroke_rounded_rect(empty_r, 14, 14, 14, 14, tp.border, 1.0f);
        draw_text_vcenter(c, tr_text(lang, "Copy text, code, links or #hex colours to see them here.",
                                     "Metin, kod, bağlantı veya #hex renk kopyalayın."),
                          empty_r, 12.0f, FontWeight::Regular, false, muted, TextAlign::Center);
        return;
    }

    float cw = (content.w - 30.0f) / 4.0f;
    for (int slot = 0; slot < 4; ++slot) {
        int idx = s.clips_scroll + slot;
        if (idx >= static_cast<int>(s.clips.size())) break;
        const ClipItem& item = s.clips[idx];
        Rect rc{content.x + static_cast<float>(slot) * (cw + 10.0f), content.y + 28.0f, cw, content.h - 30.0f};
        c.fill_rounded_rect(rc, 14, 14, 14, 14, tp.card);
        c.stroke_rounded_rect(rc, 14, 14, 14, 14, tp.border, 1.0f);

        const char* kind_lbl = "Text";
        if (item.kind == ClipKind::Code) kind_lbl = "Code";
        else if (item.kind == ClipKind::Colour) kind_lbl = "Colour";
        else if (item.kind == ClipKind::Link) kind_lbl = "Link";
        draw_text_vcenter(c, kind_lbl, Rect{rc.x + 12.0f, rc.y + 10.0f, 52.0f, 14.0f}, 9.5f, FontWeight::Medium, false, muted);
        draw_text_vcenter(c, format_age_short(item.created_epoch), Rect{rc.x + 64.0f, rc.y + 10.0f, rc.w - 76.0f, 14.0f},
                          9.5f, FontWeight::Regular, false, muted, TextAlign::Right);

        if (item.kind == ClipKind::Colour) {
            Rect sw{rc.x + 10.0f, rc.y + 30.0f, rc.w - 20.0f, rc.h - 58.0f};
            c.fill_rounded_rect(sw, 9, 9, 9, 9, item.swatch_color);
            draw_text_vcenter(c, item.text, Rect{rc.x + 10.0f, rc.y + rc.h - 24.0f, rc.w - 20.0f, 16.0f},
                              10.5f, FontWeight::Medium, true, white);
        } else {
            Rect tb{rc.x + 12.0f, rc.y + 30.0f, rc.w - 24.0f, rc.h - 40.0f};
            c.draw_text(item.text, tb, item.kind == ClipKind::Code ? 10.5f : 12.5f,
                        item.kind == ClipKind::Code ? FontWeight::Regular : FontWeight::Medium,
                        item.kind == ClipKind::Code, white, TextAlign::Left, true);
        }
        add_hit(out_hits, rc, HitAction::CopyClip, idx);
    }
}

void draw_tab_tray(Canvas& c, const AppState& s, Rect content, std::vector<HitRegion>* out_hits) {
    Language lang = s.settings.language;
    ThemePalette tp = resolve_theme_palette(s.settings.surface_theme);
    Color white = tp.text;
    Color muted = tp.muted;
    Color emerald = tp.c_green;

    uint64_t total_b = 0;
    int dir_cnt = 0;
    for (const auto& f : s.tray_files) {
        if (f.is_directory) ++dir_cnt;
        else total_b += f.size_bytes;
    }

    draw_text_vcenter(c, tr_text(lang, "Tray", "Tepsi"), Rect{content.x, content.y, 48.0f, 20.0f}, 13.0f, FontWeight::SemiBold, false, white);
    std::string meta = std::to_string(s.tray_files.size()) + " " + tr_text(lang, "items", "öğe");
    if (total_b > 0) meta += " · " + format_size_short(total_b);
    else if (dir_cnt > 0) meta += " · " + std::to_string(dir_cnt) + " " + tr_text(lang, "folders", "klasör");
    draw_text_vcenter(c, meta, Rect{content.x + 52.0f, content.y, 200.0f, 20.0f}, 11.5f, FontWeight::Regular, false, muted);

    Rect r_clr{content.x + content.w - 70.0f, content.y, 70.0f, 20.0f};
    draw_text_vcenter(c, tr_text(lang, "Clear all", "Temizle"), r_clr, 11.0f, FontWeight::Medium, false, muted, TextAlign::Right);
    add_hit(out_hits, r_clr, HitAction::ClearTray);

    Rect left_box{content.x, content.y + 28.0f, 384.0f, content.h - 30.0f};
    bool highlight_drop = s.file_drag_active || s.drop_flash_ttl > 0.0;
    c.fill_rounded_rect(left_box, 14, 14, 14, 14,
                        s.file_drag_active ? emerald.with_alpha(0.14f) : tp.card);
    c.stroke_rounded_rect(left_box, 14, 14, 14, 14,
                          highlight_drop ? emerald.with_alpha(0.85f) : tp.border,
                          highlight_drop ? 1.5f : 1.0f);

    if (s.tray_files.empty()) {
        draw_text_vcenter(c, tr_text(lang, "Drop files or folders here from Finder / Explorer",
                                     "Dosya veya klasörleri buraya sürükleyip bırakın"),
                          left_box, 12.0f, FontWeight::Regular, false, s.file_drag_active ? emerald : muted, TextAlign::Center);
    } else {
        float y = left_box.y + 12.0f;
        for (int i = 0; i < static_cast<int>(s.tray_files.size()) && i < 4; ++i) {
            const auto& f = s.tray_files[i];
            Rect rr{left_box.x + 10.0f, y, left_box.w - 20.0f, 30.0f};
            Color badge_bg = f.is_directory ? tp.c_amber.with_alpha(0.22f) : tp.pill_bg;
            Color badge_fg = f.is_directory ? tp.c_amber : white;
            c.fill_rounded_rect(Rect{rr.x, rr.y + 2.0f, 30.0f, 26.0f}, 6, 6, 6, 6, badge_bg);
            draw_text_vcenter(c, f.ext, Rect{rr.x, rr.y + 2.0f, 30.0f, 26.0f}, 8.0f, FontWeight::Bold, true, badge_fg, TextAlign::Center);
            draw_text_vcenter(c, f.name, Rect{rr.x + 38.0f, rr.y + 1.0f, rr.w - 68.0f, 15.0f}, 11.5f, FontWeight::SemiBold, false, white);

            std::string sub_f;
            if (f.is_directory) {
                sub_f = tr_text(lang, "Folder", "Klasör");
                if (f.item_count >= 0) {
                    sub_f += " · " + (f.item_count >= 100 ? std::string("99+") : std::to_string(f.item_count)) +
                             " " + tr_text(lang, "items", "öğe");
                }
            } else {
                sub_f = format_size_short(f.size_bytes);
            }
            draw_text_vcenter(c, sub_f, Rect{rr.x + 38.0f, rr.y + 16.0f, rr.w - 68.0f, 13.0f}, 9.5f, FontWeight::Regular, false, muted);
            add_hit(out_hits, Rect{rr.x, rr.y, rr.w - 24.0f, rr.h}, HitAction::RevealTrayFile, i);

            Rect r_rm{rr.x + rr.w - 20.0f, rr.y + 5.0f, 20.0f, 20.0f};
            draw_text_vcenter(c, "×", r_rm, 13.0f, FontWeight::Bold, false, muted, TextAlign::Center);
            add_hit(out_hits, r_rm, HitAction::RemoveTrayFile, i);
            y += 34.0f;
        }
    }

    Rect right_box{left_box.x + left_box.w + 12.0f, left_box.y, content.w - left_box.w - 12.0f, left_box.h};
    c.fill_rounded_rect(right_box, 14, 14, 14, 14, tp.card);
    c.stroke_rounded_rect(right_box, 14, 14, 14, 14, tp.border, 1.0f);
    draw_text_vcenter(c, tr_text(lang, "File Shelf", "Dosya Rafı"), Rect{right_box.x + 14.0f, right_box.y + 12.0f, right_box.w - 28.0f, 18.0f},
                      13.0f, FontWeight::SemiBold, false, white);
    c.draw_text(tr_text(lang, "Click any item to reveal, or copy all paths.", "Öğeye tıklayarak gösterin veya yolları kopyalayın."),
                Rect{right_box.x + 14.0f, right_box.y + 34.0f, right_box.w - 28.0f, 36.0f},
                10.5f, FontWeight::Regular, false, muted, TextAlign::Left, true);

    Rect r_cp{right_box.x + 14.0f, right_box.y + right_box.h - 40.0f, right_box.w - 28.0f, 28.0f};
    draw_pill_btn(c, r_cp, tr_text(lang, "Copy paths", "Yolları Kopyala"), tp.pill_active_bg, Color{0, 0, 0, 0}, tp.pill_active_text, 11.0f);
    add_hit(out_hits, r_cp, HitAction::CopyTrayPaths);
}

void draw_tab_calendar(Canvas& c, const AppState& s, Rect content, std::vector<HitRegion>* out_hits) {
    Language lang = s.settings.language;
    ThemePalette tp = resolve_theme_palette(s.settings.surface_theme);
    Color white = tp.text;
    Color muted = tp.muted;
    Color coral = tp.c_red;
    Color blue = tp.c_blue;
    Color on_coral = Color::rgba(255, 255, 255);

    Rect r_wl{content.x, content.y, 16.0f, 26.0f};
    draw_text_vcenter(c, "<", r_wl, 12.0f, FontWeight::Bold, false, muted, TextAlign::Center);
    add_hit(out_hits, r_wl, HitAction::ShiftCalendarWeek, -7);

    int base_day = std::max(1, s.current_day - 3 + s.week_offset_days);
    for (int i = 0; i < 7; ++i) {
        int day_num = ((base_day - 1 + i) % 31) + 1;
        float dx = content.x + 22.0f + static_cast<float>(i) * 34.0f;
        draw_text_vcenter(c, weekday_initial(lang, i), Rect{dx, content.y - 2.0f, 28.0f, 12.0f},
                          9.0f, FontWeight::Medium, false, muted, TextAlign::Center);
        bool sel = (day_num == s.selected_day);
        Rect rd{dx, content.y + 10.0f, 28.0f, 20.0f};
        if (sel) c.fill_circle({rd.x + 14.0f, rd.y + 10.0f}, 10.0f, coral);
        draw_text_vcenter(c, std::to_string(day_num), rd, 11.0f, sel ? FontWeight::Bold : FontWeight::SemiBold, true,
                          sel ? on_coral : white, TextAlign::Center);
        add_hit(out_hits, Rect{dx, content.y, 28.0f, 32.0f}, HitAction::SelectCalendarDay, day_num);
    }

    Rect r_wr{content.x + 264.0f, content.y, 16.0f, 26.0f};
    draw_text_vcenter(c, ">", r_wr, 12.0f, FontWeight::Bold, false, muted, TextAlign::Center);
    add_hit(out_hits, r_wr, HitAction::ShiftCalendarWeek, 7);

    Rect r_seg{content.x + content.w - 134.0f, content.y + 2.0f, 102.0f, 24.0f};
    c.fill_rounded_rect(r_seg, 12, 12, 12, 12, tp.card);
    c.stroke_rounded_rect(r_seg, 12, 12, 12, 12, tp.border, 1.0f);
    Rect r_day{r_seg.x + 2.0f, r_seg.y + 2.0f, 48.0f, 20.0f};
    Rect r_mon{r_seg.x + 52.0f, r_seg.y + 2.0f, 48.0f, 20.0f};
    if (!s.calendar_month_view) c.fill_rounded_rect(r_day, 10, 10, 10, 10, tp.nav_active_bg);
    else c.fill_rounded_rect(r_mon, 10, 10, 10, 10, tp.nav_active_bg);
    draw_text_vcenter(c, tr_text(lang, "Day", "Gün"), r_day, 10.5f, FontWeight::SemiBold, false, !s.calendar_month_view ? white : muted, TextAlign::Center);
    draw_text_vcenter(c, tr_text(lang, "Month", "Ay"), r_mon, 10.5f, FontWeight::SemiBold, false, s.calendar_month_view ? white : muted, TextAlign::Center);
    add_hit(out_hits, r_day, HitAction::ToggleCalendarView, 0);
    add_hit(out_hits, r_mon, HitAction::ToggleCalendarView, 1);

    Rect r_plus{content.x + content.w - 24.0f, content.y + 2.0f, 24.0f, 24.0f};
    c.fill_circle({r_plus.x + 12.0f, r_plus.y + 12.0f}, 12.0f, tp.pill_bg);
    c.stroke_circle({r_plus.x + 12.0f, r_plus.y + 12.0f}, 12.0f, tp.border, 1.0f);
    draw_icon_plus(c, {r_plus.x + 12.0f, r_plus.y + 12.0f}, 11.0f, white);
    add_hit(out_hits, r_plus, HitAction::ToggleAddEvent);

    if (s.calendar_adding_event) {
        Rect r_bar{content.x, content.y + 38.0f, content.w, 34.0f};
        c.fill_rounded_rect(r_bar, 12, 12, 12, 12, tp.card);
        c.stroke_rounded_rect(r_bar, 12, 12, 12, 12, tp.border, 1.0f);

        Rect r_t{r_bar.x + 8.0f, r_bar.y + 5.0f, 290.0f, 24.0f};
        c.fill_rounded_rect(r_t, 7, 7, 7, 7, tp.input_bg);
        c.stroke_rounded_rect(r_t, 7, 7, 7, 7, s.focused_text_field == 6 ? tp.border_strong : tp.border, 1.0f);
        draw_text_vcenter(c, s.new_event_title.empty() ? tr_text(lang, "Event title...", "Etkinlik başlığı...") : (s.new_event_title + (s.focused_text_field == 6 ? "|" : "")),
                          r_t.inset(8.0f, 0.0f), 11.0f, FontWeight::Regular, false, s.new_event_title.empty() ? muted : white);
        add_hit(out_hits, r_t, HitAction::EditEventTitle);

        Rect r_tm{r_bar.x + 306.0f, r_bar.y + 5.0f, 80.0f, 24.0f};
        c.fill_rounded_rect(r_tm, 7, 7, 7, 7, tp.input_bg);
        c.stroke_rounded_rect(r_tm, 7, 7, 7, 7, s.focused_text_field == 7 ? tp.border_strong : tp.border, 1.0f);
        draw_text_vcenter(c, s.new_event_time + (s.focused_text_field == 7 ? "|" : ""), r_tm.inset(8.0f, 0.0f), 11.0f, FontWeight::Medium, true, white);
        add_hit(out_hits, r_tm, HitAction::EditEventTime);

        Rect r_add{r_bar.x + r_bar.w - 76.0f, r_bar.y + 5.0f, 68.0f, 24.0f};
        draw_pill_btn(c, r_add, tr_text(lang, "Add", "Ekle"), tp.pill_active_bg, Color{0, 0, 0, 0}, tp.pill_active_text, 11.0f);
        add_hit(out_hits, r_add, HitAction::SubmitAddEvent);
        return;
    }

    Rect left_ev{content.x, content.y + 38.0f, 172.0f, content.h - 40.0f};
    c.fill_rounded_rect(left_ev, 14, 14, 14, 14, tp.card);
    c.stroke_rounded_rect(left_ev, 14, 14, 14, 14, tp.border, 1.0f);

    const CalendarEvent* next_ev = nullptr;
    for (const auto& ev : s.events) {
        if (ev.day_of_month == s.selected_day) {
            if (!next_ev || ev.start_min < next_ev->start_min) next_ev = &ev;
        }
    }

    if (next_ev) {
        c.fill_circle({left_ev.x + 20.0f, left_ev.y + 22.0f}, 9.0f, blue);
        draw_text_vcenter(c, tr_text(lang, "Starts in", "Başlangıç"), Rect{left_ev.x + 34.0f, left_ev.y + 10.0f, 96.0f, 12.0f},
                          9.5f, FontWeight::Regular, false, muted);
        int diff_m = std::max(0, next_ev->start_min - s.current_minute_of_day);
        std::string cd = (diff_m >= 60)
                             ? (std::to_string(diff_m / 60) + "h " + std::to_string(diff_m % 60) + "m")
                             : format_mmss(diff_m * 60);
        draw_text_vcenter(c, cd, Rect{left_ev.x + 34.0f, left_ev.y + 22.0f, 96.0f, 16.0f},
                          13.5f, FontWeight::Bold, false, white);
        draw_text_vcenter(c, next_ev->title, Rect{left_ev.x + 12.0f, left_ev.y + 44.0f, left_ev.w - 24.0f, 18.0f},
                          12.5f, FontWeight::SemiBold, false, white);
        draw_text_vcenter(c, format_hhmm(next_ev->start_min) + " - " + format_hhmm(next_ev->end_min),
                          Rect{left_ev.x + 12.0f, left_ev.y + 62.0f, left_ev.w - 24.0f, 14.0f}, 10.0f, FontWeight::Regular, true, muted);
        Rect r_join{left_ev.x + 12.0f, left_ev.y + left_ev.h - 30.0f, 64.0f, 22.0f};
        draw_pill_btn(c, r_join, tr_text(lang, "Join", "Katıl"), tp.pill_active_bg, Color{0, 0, 0, 0}, tp.pill_active_text, 10.5f);
        add_hit(out_hits, r_join, HitAction::JoinCalendarEvent);
    } else {
        draw_text_vcenter(c, tr_text(lang, "No events", "Etkinlik yok"), Rect{left_ev.x + 12.0f, left_ev.y + 38.0f, left_ev.w - 24.0f, 18.0f},
                          12.0f, FontWeight::SemiBold, false, muted, TextAlign::Center);
    }

    Rect right_cal{left_ev.x + left_ev.w + 10.0f, left_ev.y, content.w - left_ev.w - 10.0f, left_ev.h};
    c.fill_rounded_rect(right_cal, 14, 14, 14, 14, tp.card);
    c.stroke_rounded_rect(right_cal, 14, 14, 14, 14, tp.border, 1.0f);

    if (s.calendar_month_view) {
        for (int d = 1; d <= 31; ++d) {
            int col = (d - 1) % 7;
            int row = (d - 1) / 7;
            float cx = right_cal.x + 22.0f + static_cast<float>(col) * ((right_cal.w - 44.0f) / 6.0f);
            float cy = right_cal.y + 18.0f + static_cast<float>(row) * 19.0f;
            if (d == s.selected_day) c.fill_circle({cx, cy}, 8.5f, coral);
            draw_text_vcenter(c, std::to_string(d), Rect{cx - 12.0f, cy - 8.0f, 24.0f, 16.0f},
                              10.0f, d == s.selected_day ? FontWeight::Bold : FontWeight::Regular, true,
                              d == s.selected_day ? on_coral : white, TextAlign::Center);
            add_hit(out_hits, Rect{cx - 14.0f, cy - 9.0f, 28.0f, 18.0f}, HitAction::SelectCalendarDay, d);
        }
        return;
    }

    int start_hr = std::max(0, std::min(20, (s.current_minute_of_day / 60) - 1));
    float mins_since_start = static_cast<float>(std::max(0, std::min(180, s.current_minute_of_day - start_hr * 60)));
    float now_y = right_cal.y + 14.0f + (mins_since_start / 60.0f) * 24.0f;

    for (int i = 0; i < 4; ++i) {
        float ry = right_cal.y + 14.0f + static_cast<float>(i) * 24.0f;
        char hbuf[8];
        std::snprintf(hbuf, sizeof(hbuf), "%02d:00", start_hr + i);
        if (std::fabs(ry - now_y) >= 12.0f) {
            draw_text_vcenter(c, hbuf, Rect{right_cal.x + 10.0f, ry - 7.0f, 38.0f, 14.0f}, 9.5f, FontWeight::Regular, true, muted);
        }
        c.draw_line({right_cal.x + 54.0f, ry}, {right_cal.x + right_cal.w - 12.0f, ry}, tp.border, 1.0f);
    }

    for (const auto& ev : s.events) {
        if (ev.day_of_month != s.selected_day) continue;
        float ev_mins = static_cast<float>(std::max(0, std::min(195, ev.start_min - start_hr * 60)));
        float ey = right_cal.y + 14.0f + (ev_mins / 60.0f) * 24.0f;
        if (ey > right_cal.y + right_cal.h - 22.0f) ey = right_cal.y + right_cal.h - 22.0f;
        Color bar_bg = (ev.color_index == 1) ? tp.c_green.with_alpha(0.18f) : blue.with_alpha(0.18f);
        Color bar_ln = (ev.color_index == 1) ? tp.c_green : blue;
        Rect eb{right_cal.x + 56.0f, ey, right_cal.w - 70.0f, 19.0f};
        c.fill_rounded_rect(eb, 6, 6, 6, 6, bar_bg);
        c.fill_rounded_rect(Rect{eb.x, eb.y + 2.0f, 3.0f, eb.h - 4.0f}, 1.5f, 1.5f, 1.5f, 1.5f, bar_ln);
        draw_text_vcenter(c, ev.title + " · " + format_hhmm(ev.start_min),
                          Rect{eb.x + 10.0f, eb.y, eb.w - 16.0f, eb.h}, 10.5f, FontWeight::SemiBold, false, white);
    }

    c.fill_rounded_rect(Rect{right_cal.x + 8.0f, now_y - 7.0f, 40.0f, 14.0f}, 7, 7, 7, 7, coral);
    draw_text_vcenter(c, s.clock_text, Rect{right_cal.x + 8.0f, now_y - 7.0f, 40.0f, 14.0f},
                      8.5f, FontWeight::Bold, true, on_coral, TextAlign::Center);
    c.draw_line({right_cal.x + 52.0f, now_y}, {right_cal.x + right_cal.w - 10.0f, now_y}, coral, 1.2f);
}

void draw_tab_mail(Canvas& c, const AppState& s, Rect content, std::vector<HitRegion>* out_hits, DrawMetrics* out_metrics) {
    if (out_metrics) out_metrics->mail_max_scroll = 0.0f;
    Language lang = s.settings.language;
    ThemePalette tp = resolve_theme_palette(s.settings.surface_theme);
    Color white = tp.text;
    Color muted = tp.muted;
    Color dim = tp.dim;
    Color blue = tp.c_blue;
    Color amber = tp.c_amber;
    Color red = tp.c_red;

    draw_text_vcenter(c, tr_text(lang, "Mail", "Posta"), Rect{content.x, content.y, 46.0f, 20.0f}, 13.0f, FontWeight::SemiBold, false, white);
    std::string acct = s.mail.configured
                           ? s.mail.account_email
                           : tr_text(lang, "Not connected", "Bağlı değil");
    draw_text_vcenter(c, acct, Rect{content.x + 48.0f, content.y, 160.0f, 20.0f}, 10.5f, FontWeight::Regular, false, muted);

    if (s.mail.configured && s.mail.connected && s.is_online) {
        std::string tod_s = std::string(tr_text(lang, "Today: ", "Bugün: ")) + std::to_string(s.mail.today_unread);
        bool has_new = (s.mail.today_unread > 0);
        Rect r_tod{content.x + 214.0f, content.y - 1.0f, 88.0f, 22.0f};
        draw_pill_btn(c, r_tod, tod_s,
                      has_new ? blue.with_alpha(0.16f) : tp.pill_bg,
                      has_new ? blue.with_alpha(0.55f) : tp.border,
                      has_new ? white : muted, 10.0f, FontWeight::SemiBold);
        add_hit(out_hits, r_tod, HitAction::OpenMailFilter, 1);

        std::string un_s = std::string(tr_text(lang, "Unread: ", "Okunmamış: ")) +
                           format_compact_count(s.mail.unread_count, lang);
        Rect r_unr{content.x + 308.0f, content.y - 1.0f, 118.0f, 22.0f};
        draw_pill_btn(c, r_unr, un_s, tp.pill_bg, tp.border, white, 10.0f, FontWeight::Medium);
        add_hit(out_hits, r_unr, HitAction::OpenMailFilter, 0);
    }

    Rect r_open{content.x + content.w - 94.0f, content.y, 94.0f, 20.0f};
    draw_text_vcenter(c, tr_text(lang, "Open Gmail ↗", "Gmail Aç ↗"), r_open, 11.0f, FontWeight::Medium, false, muted, TextAlign::Right);
    add_hit(out_hits, r_open, HitAction::OpenMailUrl);

    if (!s.is_online) {
        draw_offline_panel(c, Rect{content.x, content.y + 28.0f, content.w, content.h - 28.0f}, lang, s.settings.surface_theme);
        return;
    }

    if (!s.mail.configured) {
        Rect box{content.x, content.y + 28.0f, content.w, content.h - 62.0f};
        c.fill_rounded_rect(box, 14, 14, 14, 14, tp.card);
        c.stroke_rounded_rect(box, 14, 14, 14, 14, tp.border, 1.0f);
        draw_eye_disc(c, {box.x + 44.0f, box.y + box.h * 0.5f}, 42.0f, MascotMood::Idle, false,
                      {s.eye_x_spring.value, s.eye_y_spring.value}, s.elapsed_anim_sec, true, s.settings.surface_theme);
        draw_text_vcenter(c, tr_text(lang, "Connect Gmail locally for unread counts",
                                     "Okunmamış sayılar için Gmail'i yerelde bağlayın"),
                          Rect{box.x + 76.0f, box.y + 18.0f, box.w - 216.0f, 20.0f}, 12.0f, FontWeight::SemiBold, false, white);
        draw_text_vcenter(c, tr_text(lang, "Connects locally with a 16-char Google App Password.",
                                     "16 haneli Google Uygulama Şifresi ile yerelde bağlanır."),
                          Rect{box.x + 76.0f, box.y + 42.0f, box.w - 216.0f, 18.0f}, 10.5f, FontWeight::Regular, false, muted);
        Rect r_conn{box.x + box.w - 134.0f, box.y + box.h * 0.5f - 14.0f, 118.0f, 28.0f};
        draw_pill_btn(c, r_conn, tr_text(lang, "Connect Gmail", "Gmail Bağla"), tp.pill_active_bg, Color{0, 0, 0, 0}, tp.pill_active_text, 11.0f);
        add_hit(out_hits, r_conn, HitAction::OpenGmailSettings);

        Rect r_new{content.x + content.w - 104.0f, content.y + content.h - 26.0f, 104.0f, 24.0f};
        draw_pill_btn(c, r_new, tr_text(lang, "New mail", "Yeni e-posta"), tp.pill_bg, tp.border, white, 10.5f);
        add_hit(out_hits, r_new, HitAction::NewMailUrl);
        return;
    }

    float top_y = content.y + 28.0f;
    float bar_y = content.y + content.h - 26.0f;
    float full_h = std::max(120.0f, (content.y + content.h - 2.0f) - top_y);
    float stack_h = std::max(64.0f, (bar_y - 8.0f) - top_y);

    if (s.mail.recent.empty()) {
        Rect area{content.x, top_y, content.w, stack_h};
        c.fill_rounded_rect(area, 14, 14, 14, 14, tp.card);
        c.stroke_rounded_rect(area, 14, 14, 14, 14, tp.border, 1.0f);
        if (s.mail.loading) {
            draw_bouncing_dots(c, {area.x + area.w * 0.5f, area.y + area.h * 0.42f}, 3.2f, 8.0f, s.elapsed_anim_sec, blue);
            draw_text_vcenter(c, tr_text(lang, "Syncing latest messages...", "Son postalar alınıyor..."),
                              Rect{area.x + 24.0f, area.y + area.h * 0.56f, area.w - 48.0f, 22.0f},
                              12.0f, FontWeight::Medium, false, muted, TextAlign::Center);
        } else {
            draw_eye_disc(c, {area.x + area.w * 0.5f, area.y + area.h * 0.40f}, 34.0f, MascotMood::Happy, false,
                          {s.eye_x_spring.value, s.eye_y_spring.value}, s.elapsed_anim_sec, true, s.settings.surface_theme);
            draw_text_vcenter(c, tr_text(lang, "No Primary messages", "Birincil gelen kutusunda mesaj yok"),
                              Rect{area.x + 24.0f, area.y + area.h * 0.62f, area.w - 48.0f, 22.0f},
                              12.0f, FontWeight::Medium, false, muted, TextAlign::Center);
        }
        if (!s.mail.error.empty()) {
            draw_text_vcenter(c, s.mail.error, Rect{content.x, bar_y, content.w - 252.0f, 24.0f},
                              10.5f, FontWeight::Regular, false, red);
        }
    } else {
        // Featured Latest Email
        const MailMessage& msg0 = s.mail.recent.front();
        float feat_w = std::round(content.w * 0.54f);
        Rect r_feat{content.x, top_y, feat_w, full_h};
        bool hov0 = (s.hovered_action == HitAction::OpenMailMessage && s.hovered_param == 0);
        c.fill_rounded_rect(r_feat, 14, 14, 14, 14, hov0 ? tp.card_hover : tp.card);
        c.fill_radial_glow({r_feat.x + 64.0f, r_feat.y + 22.0f}, 160.0f,
                           blue.with_alpha(hov0 ? 0.14f : 0.08f), Color{0, 0, 0, 0});
        c.stroke_rounded_rect(r_feat, 14, 14, 14, 14,
                              hov0 ? blue.with_alpha(0.55f) : tp.border, 1.0f);

        c.fill_circle({r_feat.x + 18.0f, r_feat.y + 18.0f}, 3.2f, blue);
        Rect r_lat{r_feat.x + 26.0f, r_feat.y + 10.0f, 76.0f, 16.0f};
        draw_pill_btn(c, r_lat, tr_text(lang, "LATEST", "SON GELEN"),
                      tp.pill_bg, tp.border, white, 8.5f, FontWeight::Bold);
        if (msg0.unread) {
            Rect r_un{r_feat.x + 108.0f, r_feat.y + 10.0f, 68.0f, 16.0f};
            draw_pill_btn(c, r_un, tr_text(lang, "Unread", "Okunmadı"),
                          blue.with_alpha(0.20f), blue.with_alpha(0.55f), blue, 8.5f, FontWeight::SemiBold);
        }
        std::string t0 = format_mail_time(msg0.timestamp_epoch, lang);
        std::string rt0 = t0.empty() ? "↗" : (t0 + " ↗");
        draw_text_vcenter(c, rt0, Rect{r_feat.x + r_feat.w - 104.0f, r_feat.y + 9.0f, 90.0f, 18.0f},
                          10.0f, FontWeight::Medium, false, hov0 ? white : muted, TextAlign::Right);

        Point av_c{r_feat.x + 26.0f, r_feat.y + 46.0f};
        Color av_col = avatar_color_for_sender(msg0.sender_name);
        c.fill_circle(av_c, 12.0f, av_col.with_alpha(tp.is_light ? 0.88f : 0.28f));
        c.stroke_circle(av_c, 12.0f, av_col.with_alpha(0.75f), 1.0f);
        draw_text_vcenter(c, first_utf8_glyph_upper(msg0.sender_name),
                          Rect{av_c.x - 12.0f, av_c.y - 12.0f, 24.0f, 24.0f},
                          11.0f, FontWeight::Bold, false, Color::rgba(255, 255, 255), TextAlign::Center);

        std::string sname0 = msg0.sender_name.empty() ? tr_text(lang, "Unknown", "Bilinmeyen") : msg0.sender_name;
        float nw0 = std::min(195.0f, std::max(54.0f, c.measure_text_width(sname0, 12.5f, FontWeight::Bold, false) + 4.0f));
        draw_text_vcenter(c, sname0, Rect{r_feat.x + 44.0f, r_feat.y + 35.0f, nw0, 22.0f},
                          12.5f, FontWeight::Bold, false, white);
        if (!msg0.sender_email.empty() && (r_feat.w - 58.0f - nw0) > 64.0f) {
            draw_text_vcenter(c, msg0.sender_email,
                              Rect{r_feat.x + 48.0f + nw0, r_feat.y + 36.0f, r_feat.w - 62.0f - nw0, 20.0f},
                              10.0f, FontWeight::Regular, false, muted);
        }

        std::string subj0 = msg0.subject.empty() ? tr_text(lang, "(No subject)", "(Konu yok)") : msg0.subject;
        float subj_h = std::max(40.0f, r_feat.h - 94.0f);
        c.draw_text(subj0, Rect{r_feat.x + 14.0f, r_feat.y + 66.0f, r_feat.w - 28.0f, subj_h},
                    12.0f, FontWeight::Medium, false, white, TextAlign::Left, true);

        if (!s.mail.error.empty()) {
            draw_text_vcenter(c, s.mail.error, Rect{r_feat.x + 14.0f, r_feat.y + r_feat.h - 24.0f, r_feat.w - 28.0f, 16.0f},
                              9.5f, FontWeight::Regular, false, red);
        } else {
            draw_text_vcenter(c, tr_text(lang, "Click to open in Gmail", "Gmail'de açmak için tıklayın"),
                              Rect{r_feat.x + 14.0f, r_feat.y + r_feat.h - 24.0f, r_feat.w - 48.0f, 16.0f},
                              9.8f, FontWeight::Medium, false, hov0 ? blue : dim);
        }
        if (msg0.starred) {
            draw_text_vcenter(c, "★", Rect{r_feat.x + r_feat.w - 30.0f, r_feat.y + r_feat.h - 24.0f, 16.0f, 16.0f},
                              11.0f, FontWeight::Bold, false, amber, TextAlign::Right);
        }
        add_hit(out_hits, r_feat, HitAction::OpenMailMessage, 0);

        // Right Stack
        float rx = content.x + feat_w + 10.0f;
        float rw = content.w - feat_w - 10.0f;
        Rect vp{rx, top_y, rw, stack_h};
        size_t list_count = (s.mail.recent.size() > 1) ? std::min<size_t>(9, s.mail.recent.size() - 1) : 0;
        if (list_count == 0) {
            c.fill_rounded_rect(vp, 12, 12, 12, 12, tp.card);
            c.stroke_rounded_rect(vp, 12, 12, 12, 12, tp.border, 1.0f);
            draw_text_vcenter(c, tr_text(lang, "No older messages", "Başka mesaj yok"),
                              vp.inset(12.0f, 0.0f), 11.0f, FontWeight::Regular, false, dim, TextAlign::Center);
        } else {
            const float row_h = 36.0f;
            const float gap = 4.0f;
            const float stride = row_h + gap;
            float total_h = static_cast<float>(list_count) * row_h + static_cast<float>(list_count - 1) * gap;
            float max_sc = std::max(0.0f, total_h - vp.h);
            if (out_metrics) out_metrics->mail_max_scroll = max_sc;
            float eff_scroll = std::max(0.0f, std::min(s.mail.scroll_y, max_sc));
            bool show_sb = (max_sc > 1.0f);
            float card_w = show_sb ? (vp.w - 8.0f) : vp.w;

            c.save();
            c.clip_rounded_rect(vp, 10, 10, 10, 10);
            for (size_t i = 1; i <= list_count; ++i) {
                float ry = vp.y + static_cast<float>(i - 1) * stride - eff_scroll;
                Rect rr{vp.x, ry, card_w, row_h};
                if (rr.y + rr.h < vp.y - 2.0f || rr.y > vp.y + vp.h + 2.0f) continue;

                const MailMessage& msg = s.mail.recent[i];
                bool hov = (s.hovered_action == HitAction::OpenMailMessage && s.hovered_param == static_cast<int>(i));
                c.fill_rounded_rect(rr, 9, 9, 9, 9, hov ? tp.card_hover : tp.card);
                c.stroke_rounded_rect(rr, 9, 9, 9, 9,
                                      hov ? blue.with_alpha(0.45f) : tp.border, 1.0f);
                c.fill_circle({rr.x + 10.5f, rr.y + 10.5f}, 2.3f,
                              msg.unread ? blue : tp.border_strong);

                std::string sn = msg.sender_name.empty() ? tr_text(lang, "Unknown", "Bilinmeyen") : msg.sender_name;
                draw_text_vcenter(c, sn, Rect{rr.x + 18.0f, rr.y + 3.0f, rr.w - 76.0f, 15.0f},
                                  10.5f, FontWeight::SemiBold, false, msg.unread ? white : muted);
                draw_text_vcenter(c, format_mail_time(msg.timestamp_epoch, lang),
                                  Rect{rr.x + rr.w - 56.0f, rr.y + 3.0f, 48.0f, 15.0f},
                                  9.5f, FontWeight::Regular, false, muted, TextAlign::Right);
                std::string sbj = msg.subject.empty() ? tr_text(lang, "(No subject)", "(Konu yok)") : msg.subject;
                draw_text_vcenter(c, sbj, Rect{rr.x + 18.0f, rr.y + 18.0f, rr.w - 28.0f, 14.0f},
                                  9.8f, FontWeight::Regular, false, muted);

                float hy0 = std::max(rr.y, vp.y);
                float hy1 = std::min(rr.y + rr.h, vp.y + vp.h);
                if (hy1 - hy0 >= 4.0f) {
                    add_hit(out_hits, Rect{rr.x, hy0, rr.w, hy1 - hy0}, HitAction::OpenMailMessage, static_cast<int>(i));
                }
            }
            if (eff_scroll > 2.0f) {
                c.fill_rounded_rect_linear_gradient(
                    Rect{vp.x, vp.y, card_w, 10.0f}, 0, 0, 0, 0,
                    {vp.x, vp.y}, {vp.x, vp.y + 10.0f},
                    tp.shell_top.with_alpha(0.84f), tp.shell_top.with_alpha(0.0f));
            }
            if (eff_scroll < max_sc - 2.0f) {
                c.fill_rounded_rect_linear_gradient(
                    Rect{vp.x, vp.y + vp.h - 10.0f, card_w, 10.0f}, 0, 0, 0, 0,
                    {vp.x, vp.y + vp.h - 10.0f}, {vp.x, vp.y + vp.h},
                    tp.shell_bot.with_alpha(0.0f), tp.shell_bot.with_alpha(0.86f));
            }
            c.restore();

            if (show_sb) {
                Rect track{vp.x + vp.w - 4.0f, vp.y + 4.0f, 3.0f, vp.h - 8.0f};
                c.fill_rounded_rect(track, 1.5f, 1.5f, 1.5f, 1.5f, tp.scroll_track);
                float ratio = vp.h / std::max(vp.h + 1.0f, total_h);
                float thumb_h = std::max(22.0f, track.h * ratio);
                float thumb_y = track.y + (track.h - thumb_h) * (eff_scroll / max_sc);
                c.fill_rounded_rect(Rect{track.x, thumb_y, track.w, thumb_h},
                                    1.5f, 1.5f, 1.5f, 1.5f, tp.scroll_thumb);
            }
        }
    }

    Rect r_new{content.x + content.w - 96.0f, bar_y, 96.0f, 24.0f};
    Rect r_cfg{r_new.x - 6.0f - 66.0f, bar_y, 66.0f, 24.0f};
    Rect r_pri{r_cfg.x - 6.0f - 68.0f, bar_y, 68.0f, 24.0f};
    bool h_pri = (s.hovered_action == HitAction::OpenMailUrl && s.hovered_param == 1);
    draw_pill_btn(c, r_pri, tr_text(lang, "Primary", "Birincil"),
                  h_pri ? tp.card_hover : tp.pill_bg,
                  h_pri ? tp.border_strong : tp.border,
                  h_pri ? white : muted, 10.0f, FontWeight::Medium);
    add_hit(out_hits, r_pri, HitAction::OpenMailUrl, 1);

    draw_pill_btn(c, r_cfg, tr_text(lang, "Account", "Hesap"), tp.pill_bg, tp.border, muted, 10.5f);
    add_hit(out_hits, r_cfg, HitAction::OpenGmailSettings);

    draw_pill_btn(c, r_new, tr_text(lang, "New mail", "Yeni e-posta"), tp.pill_active_bg, Color{0, 0, 0, 0}, tp.pill_active_text, 10.5f);
    add_hit(out_hits, r_new, HitAction::NewMailUrl);
}

void draw_tab_weather(Canvas& c, const AppState& s, Rect content, std::vector<HitRegion>* out_hits) {
    Language lang = s.settings.language;
    ThemePalette tp = resolve_theme_palette(s.settings.surface_theme);
    Color white = tp.text;
    Color muted = tp.muted;
    Color dim = tp.dim;
    Color cyan = tp.c_cyan;
    Color amber = tp.c_amber;
    Color border = tp.border;

    draw_text_vcenter(c, tr_text(lang, "Weather", "Hava Durumu"),
                      Rect{content.x, content.y, 106.0f, 22.0f}, 13.0f, FontWeight::SemiBold, false, white);

    std::string city_lbl = s.weather.city.empty() ? s.settings.weather_city : s.weather.city;
    if (!s.weather.country.empty() && s.weather.loaded) {
        city_lbl += ", " + s.weather.country;
    }
    city_lbl += " ✎";
    float city_w = std::min(260.0f, std::max(106.0f, c.measure_text_width(city_lbl, 10.5f, FontWeight::Medium, false) + 24.0f));
    Rect r_city{content.x + 110.0f, content.y - 1.0f, city_w, 22.0f};
    draw_pill_btn(c, r_city, city_lbl, tp.pill_bg, border, white, 10.5f, FontWeight::Medium);
    add_hit(out_hits, r_city, HitAction::OpenWeatherSettings);

    std::string upd = s.weather.updated_at.empty()
                          ? tr_text(lang, "Auto-sync", "Otomatik")
                          : (std::string(tr_text(lang, "Updated ", "Güncel ")) + s.weather.updated_at);
    draw_text_vcenter(c, upd, Rect{content.x + content.w - 150.0f, content.y, 150.0f, 22.0f},
                      10.0f, FontWeight::Regular, false, dim, TextAlign::Right);

    Rect body{content.x, content.y + 28.0f, content.w, content.h - 28.0f};
    if (!s.is_online) {
        draw_offline_panel(c, body, lang, s.settings.surface_theme);
        return;
    }

    if (s.weather.not_found) {
        c.fill_rounded_rect(body, 14, 14, 14, 14, tp.card);
        c.stroke_rounded_rect(body, 14, 14, 14, 14, border, 1.0f);
        draw_text_vcenter(c, tr_text(lang, "City not found", "Şehir bulunamadı"),
                          Rect{body.x + 24.0f, body.y + body.h * 0.5f - 26.0f, body.w - 48.0f, 22.0f},
                          14.0f, FontWeight::SemiBold, false, amber, TextAlign::Center);
        Rect r_chg{body.x + body.w * 0.5f - 76.0f, body.y + body.h * 0.5f + 6.0f, 152.0f, 28.0f};
        draw_pill_btn(c, r_chg, tr_text(lang, "Change City", "Şehir Değiştir"),
                      tp.pill_active_bg, Color{0, 0, 0, 0}, tp.pill_active_text, 11.0f);
        add_hit(out_hits, r_chg, HitAction::OpenWeatherSettings);
        return;
    }

    if (s.weather.loading && !s.weather.loaded) {
        c.fill_rounded_rect(body, 14, 14, 14, 14, tp.card);
        c.stroke_rounded_rect(body, 14, 14, 14, 14, border, 1.0f);
        draw_bouncing_dots(c, {body.x + body.w * 0.5f, body.y + body.h * 0.42f}, 3.2f, 8.0f, s.elapsed_anim_sec, cyan);
        draw_text_vcenter(c, tr_text(lang, "Fetching 5-day forecast...", "5 günlük hava durumu alınıyor..."),
                          Rect{body.x + 24.0f, body.y + body.h * 0.56f, body.w - 48.0f, 22.0f},
                          12.0f, FontWeight::Medium, false, muted, TextAlign::Center);
        return;
    }

    if (!s.weather.loaded) {
        c.fill_rounded_rect(body, 14, 14, 14, 14, tp.card);
        c.stroke_rounded_rect(body, 14, 14, 14, 14, border, 1.0f);
        std::string msg = !s.weather.error.empty()
                              ? s.weather.error
                              : tr_text(lang, "Enable Weather in General settings", "Genel ayarlar'dan Hava Durumu'nu açın");
        draw_text_vcenter(c, msg, Rect{body.x + 24.0f, body.y + body.h * 0.5f - 22.0f, body.w - 48.0f, 22.0f},
                          12.5f, FontWeight::Medium, false, muted, TextAlign::Center);
        Rect r_ws{body.x + body.w * 0.5f - 76.0f, body.y + body.h * 0.5f + 8.0f, 152.0f, 26.0f};
        draw_pill_btn(c, r_ws, tr_text(lang, "Weather Settings", "Hava Ayarları"),
                      tp.pill_bg, border, white, 10.5f);
        add_hit(out_hits, r_ws, HitAction::OpenWeatherSettings);
        return;
    }

    int wc = s.weather.weather_code;
    Color tint = (wc == 0) ? amber : ((wc >= 51 && wc <= 82) ? cyan : tp.c_purple);
    Rect hero{body.x, body.y, 232.0f, body.h};
    c.fill_rounded_rect_linear_gradient(
        hero, 15, 15, 15, 15, {hero.x, hero.y}, {hero.x + hero.w, hero.y + hero.h},
        Color::lerp(tp.card, tint, tp.is_light ? 0.14f : 0.22f), tp.card);
    c.stroke_rounded_rect(hero, 15, 15, 15, 15, tint.with_alpha(0.32f), 1.0f);

    draw_weather_icon(c, wc, {hero.x + 48.0f, hero.y + 44.0f}, 54.0f, tp.is_light);
    draw_text_vcenter(c, std::to_string(s.weather.current_temp) + "°",
                      Rect{hero.x + 88.0f, hero.y + 18.0f, hero.w - 100.0f, 46.0f}, 40.0f, FontWeight::Bold, false, white);
    draw_text_vcenter(c, weather_desc(wc, lang),
                      Rect{hero.x + 16.0f, hero.y + 84.0f, hero.w - 32.0f, 18.0f}, 12.5f, FontWeight::SemiBold, false, Color::lerp(white, tint, 0.35f));

    float sw = (hero.w - 32.0f) / 3.0f;
    struct WStat { const char* k_en; const char* k_tr; std::string v; };
    WStat stats[3] = {
        {"Feels", "Hissedilen", std::to_string(s.weather.feels_like) + "°"},
        {"Hum.", "Nem", std::to_string(s.weather.humidity) + "%"},
        {"Wind", "Rüzgar", std::to_string(s.weather.wind_kmh) + " km"},
    };
    for (int i = 0; i < 3; ++i) {
        Rect sb{hero.x + 10.0f + static_cast<float>(i) * (sw + 6.0f), hero.y + hero.h - 48.0f, sw, 38.0f};
        c.fill_rounded_rect(sb, 9, 9, 9, 9, tp.card_alt);
        draw_text_vcenter(c, tr_text(lang, stats[i].k_en, stats[i].k_tr),
                          Rect{sb.x + 2.0f, sb.y + 3.0f, sb.w - 4.0f, 14.0f}, 9.0f, FontWeight::Regular, false, muted, TextAlign::Center);
        draw_text_vcenter(c, stats[i].v,
                          Rect{sb.x + 2.0f, sb.y + 18.0f, sb.w - 4.0f, 16.0f}, 11.0f, FontWeight::Bold, false, white, TextAlign::Center);
    }

    int n_days = std::min(5, static_cast<int>(s.weather.daily.size()));
    float fx = hero.x + hero.w + 10.0f;
    float fw = body.x + body.w - fx;
    if (n_days <= 0) return;

    int gmin = s.weather.daily[0].temp_min;
    int gmax = s.weather.daily[0].temp_max;
    for (int i = 1; i < n_days; ++i) {
        gmin = std::min(gmin, s.weather.daily[i].temp_min);
        gmax = std::max(gmax, s.weather.daily[i].temp_max);
    }
    int gspan = std::max(4, gmax - gmin);

    float dgap = 7.0f;
    float dw = (fw - static_cast<float>(n_days - 1) * dgap) / static_cast<float>(n_days);
    for (int i = 0; i < n_days; ++i) {
        const auto& day = s.weather.daily[i];
        Rect dc{fx + static_cast<float>(i) * (dw + dgap), body.y, dw, body.h};
        c.fill_rounded_rect(dc, 13, 13, 13, 13, i == 0 ? tp.card_hover : tp.card);
        c.stroke_rounded_rect(dc, 13, 13, 13, 13, i == 0 ? tint.with_alpha(0.45f) : border, 1.0f);

        draw_text_vcenter(c, tr_text(lang, day.day_label_en.c_str(), day.day_label_tr.c_str()),
                          Rect{dc.x + 4.0f, dc.y + 10.0f, dc.w - 8.0f, 16.0f},
                          11.0f, FontWeight::SemiBold, false, i == 0 ? tint : white, TextAlign::Center);
        if (day.precip_prob > 0) {
            draw_text_vcenter(c, std::to_string(day.precip_prob) + "%",
                              Rect{dc.x + 4.0f, dc.y + 27.0f, dc.w - 8.0f, 13.0f},
                              9.5f, FontWeight::Medium, false, cyan, TextAlign::Center);
        }
        draw_weather_icon(c, day.weather_code, {dc.x + dc.w * 0.5f, dc.y + dc.h * 0.44f}, 28.0f, tp.is_light);

        draw_text_vcenter(c, std::to_string(day.temp_max) + "°",
                          Rect{dc.x + 4.0f, dc.y + dc.h - 52.0f, dc.w - 8.0f, 16.0f},
                          12.5f, FontWeight::Bold, false, white, TextAlign::Center);

        Rect rtrack{dc.x + 12.0f, dc.y + dc.h - 32.0f, dc.w - 24.0f, 5.0f};
        c.fill_rounded_rect(rtrack, 2.5f, 2.5f, 2.5f, 2.5f, tp.border);
        float f0 = std::max(0.0f, std::min(1.0f, static_cast<float>(day.temp_min - gmin) / static_cast<float>(gspan)));
        float f1 = std::max(f0 + 0.14f, std::min(1.0f, static_cast<float>(day.temp_max - gmin) / static_cast<float>(gspan)));
        float bx = rtrack.x + f0 * rtrack.w;
        float bw = std::max(8.0f, (f1 - f0) * rtrack.w);
        c.fill_rounded_rect_linear_gradient(
            Rect{bx, rtrack.y, std::min(bw, rtrack.x + rtrack.w - bx), rtrack.h}, 2.5f, 2.5f, 2.5f, 2.5f,
            {rtrack.x, rtrack.y}, {rtrack.x + rtrack.w, rtrack.y}, cyan, amber);

        draw_text_vcenter(c, std::to_string(day.temp_min) + "°",
                          Rect{dc.x + 4.0f, dc.y + dc.h - 22.0f, dc.w - 8.0f, 14.0f},
                          10.5f, FontWeight::Medium, false, muted, TextAlign::Center);
    }
}

void draw_tab_settings(Canvas& c, const AppState& s, Rect content, std::vector<HitRegion>* out_hits, DrawMetrics* out_metrics) {
    if (out_metrics) {
        out_metrics->home_looks_max_scroll = 0.0f;
        out_metrics->accent_spectrum_rect = Rect{};
    }
    Language lang = s.settings.language;
    ThemePalette tp = resolve_theme_palette(s.settings.surface_theme);
    Color white = tp.text;
    Color muted = tp.muted;
    Color dim = tp.dim;
    Color green = tp.c_green;
    Color red = tp.c_red;
    Color border = tp.border;
    Color sel_fill = tp.c_blue.with_alpha(0.22f);

    const char* tab_en[7] = {"General", "Theme", "Size", "Apps", "Piko AI", "Gmail", "Shortcuts"};
    const char* tab_tr[7] = {"Genel", "Tema", "Boyut", "Uygulamalar", "Piko AI", "Gmail", "Kısayollar"};
    float pill_w[7];
    float sum_w = 0.0f;
    for (int i = 0; i < 7; ++i) {
        const char* lbl = tr_text(lang, tab_en[i], tab_tr[i]);
        pill_w[i] = std::max(72.0f, c.measure_text_width(lbl, 10.5f, FontWeight::SemiBold, false) + 28.0f);
        sum_w += pill_w[i];
    }
    const float bar_gap = 6.0f;
    float extra = (content.w - 6.0f * bar_gap) - sum_w;
    float add_each = extra / 7.0f;
    float sx = content.x;
    for (int i = 0; i < 7; ++i) {
        float w = std::max(60.0f, pill_w[i] + add_each);
        bool active = (static_cast<int>(s.settings_tab) == i);
        Rect rt{sx, content.y, w, 24.0f};
        draw_pill_btn(c, rt, tr_text(lang, tab_en[i], tab_tr[i]),
                      active ? tp.pill_active_bg : tp.pill_bg,
                      active ? Color{0, 0, 0, 0} : border,
                      active ? tp.pill_active_text : muted, 10.5f);
        add_hit(out_hits, rt, HitAction::SettingsTabSelect, i);
        sx += w + bar_gap;
    }

    Rect body{content.x, content.y + 32.0f, content.w, content.h - 32.0f};
    c.fill_rounded_rect(body, 14, 14, 14, 14, tp.card);
    c.stroke_rounded_rect(body, 14, 14, 14, 14, border, 1.0f);

    if (s.settings_tab == SettingsTab::General) {
        struct Row { const char* en; const char* tr; bool val; int param; };
        Row rows[5] = {
            {"Sounds", "Sesler", s.settings.sound_enabled, 0},
            {"Hover Expand", "Üzerine Gelince Aç", s.settings.hover_to_expand, 2},
            {"Hide in games", "Oyunlarda gizle", s.settings.hide_in_games, 3},
            {"Weather", "Hava Durumu", s.settings.weather_enabled, 5},
            {"Launch at Login", "Açılışta Başlat", s.settings.launch_at_login, 6},
        };
        for (int i = 0; i < 5; ++i) {
            float cx = (i < 3) ? (body.x + 18.0f) : (body.x + 224.0f);
            float ry = body.y + 16.0f + static_cast<float>(i % 3) * 36.0f;
            draw_text_vcenter(c, tr_text(lang, rows[i].en, rows[i].tr), Rect{cx, ry, 140.0f, 20.0f}, 11.2f, FontWeight::Medium, false, white);
            Rect rt{cx + 144.0f, ry + 1.0f, 34.0f, 18.0f};
            draw_ios_toggle(c, rt, rows[i].val, tp.toggle_off);
            add_hit(out_hits, rt, HitAction::ToggleSettingBool, rows[i].param);
        }

        float rx = body.x + body.w - 252.0f;
        draw_text_vcenter(c, tr_text(lang, "Top Position", "Üst Konum"), Rect{rx, body.y + 12.0f, 180.0f, 14.0f}, 11.0f, FontWeight::Medium, false, muted);
        struct PosOpt { const char* label; int row; float w; };
        static constexpr PosOpt kPosOpts[5] = {
            {"0px", 0, 54.0f},
            {"2px (macOS)", 0, 120.0f},
            {"6px", 0, 54.0f},
            {"12px", 1, 68.0f},
            {"32px (macOS Notch)", 1, 164.0f},
        };
        float row_x[2] = {rx, rx};
        for (int i = 0; i < 5; ++i) {
            const auto& opt = kPosOpts[i];
            float py = body.y + (opt.row == 0 ? 29.0f : 55.0f);
            Rect rp{row_x[opt.row], py, opt.w, 22.0f};
            bool on = (s.settings.top_offset_mode == i);
            draw_pill_btn(c, rp, opt.label, on ? tp.pill_active_bg : tp.pill_bg, on ? Color{0, 0, 0, 0} : border,
                          on ? tp.pill_active_text : white, 9.8f);
            add_hit(out_hits, rp, HitAction::SelectTopOffset, i);
            row_x[opt.row] += opt.w + 4.0f;
        }

        draw_text_vcenter(c, tr_text(lang, "City:", "Şehir:"), Rect{rx, body.y + 83.0f, 64.0f, 15.0f}, 10.5f, FontWeight::Medium, false, muted);
        draw_text_vcenter(c, tr_text(lang, "Auto-syncs", "Otomatik"), Rect{rx + 120.0f, body.y + 83.0f, 116.0f, 15.0f},
                          9.8f, FontWeight::Regular, false, dim, TextAlign::Right);
        Rect r_city{rx, body.y + 100.0f, 236.0f, 23.0f};
        c.fill_rounded_rect(r_city, 7, 7, 7, 7, (s.focused_text_field == 3 && s.text_select_all) ? sel_fill : tp.input_bg);
        c.stroke_rounded_rect(r_city, 7, 7, 7, 7, s.focused_text_field == 3 ? tp.border_strong : border, 1.0f);
        draw_text_vcenter(c, s.settings.weather_city + (s.focused_text_field == 3 ? "|" : ""), r_city.inset(8.0f, 0.0f), 11.0f, FontWeight::Regular, false, white);
        add_hit(out_hits, r_city, HitAction::EditWeatherCity);

        draw_text_vcenter(c, tr_text(lang, "Language", "Dil"), Rect{body.x + 18.0f, body.y + 132.0f, 150.0f, 16.0f}, 10.8f, FontWeight::Medium, false, muted);

        static constexpr int kLangRows[3] = {5, 4, 4};
        static const Language kLangOrder[13] = {
            Language::EN, Language::TR, Language::FR, Language::IT, Language::DE,
            Language::ES, Language::PT_BR, Language::PL, Language::RU,
            Language::JA, Language::KO, Language::ZH_CN, Language::ZH_TW
        };
        static constexpr const char* kLangPill[13] = {
            "EN · English", "TR · Türkçe", "FR · Français", "IT · Italiano", "DE · Deutsch",
            "ES · Español (España)", "PT · Português (Brasil)", "PL · Polski", "RU · Русский",
            "JA · 日本語", "KO · 한국어", "简 · 简体中文", "繁 · 繁體中文"
        };
        float gx = body.x + 18.0f;
        float gw = body.w - 36.0f;
        float gy = body.y + 152.0f;
        float pill_h = 26.0f;
        float row_gap = 6.0f;
        int lidx = 0;
        for (int r = 0; r < 3; ++r) {
            int cols = kLangRows[r];
            float col_gap = 6.0f;
            float pw = (gw - static_cast<float>(cols - 1) * col_gap) / static_cast<float>(cols);
            float ry = gy + static_cast<float>(r) * (pill_h + row_gap);
            for (int k = 0; k < cols; ++k) {
                Language lg = kLangOrder[lidx];
                int lid = static_cast<int>(lg);
                bool on = (lang == lg);
                bool hov = (!on && s.hovered_action == HitAction::SelectLanguage && s.hovered_param == lid);
                Rect rp{gx + static_cast<float>(k) * (pw + col_gap), ry, pw, pill_h};
                c.fill_rounded_rect(rp, 10.0f, 10.0f, 10.0f, 10.0f,
                                    on ? tp.pill_active_bg : (hov ? tp.card_hover : tp.pill_bg));
                c.stroke_rounded_rect(rp, 10.0f, 10.0f, 10.0f, 10.0f,
                                      on ? tp.pill_active_bg : border, 1.0f);
                Color tc = on ? tp.pill_active_text : white;
                if (lg == Language::TR) {
                    float fw = 15.0f;
                    float fh = 10.0f;
                    float gap = 6.0f;
                    float tw = c.measure_text_width(kLangPill[lidx], 9.6f, FontWeight::Medium, false);
                    float fx = std::max(rp.x + 6.0f, rp.x + (rp.w - (fw + gap + tw)) * 0.5f);
                    draw_turkish_flag(c, Rect{fx, rp.y + (rp.h - fh) * 0.5f, fw, fh});
                    draw_text_vcenter(c, kLangPill[lidx],
                                      Rect{fx + fw + gap, rp.y, std::max(10.0f, rp.x + rp.w - (fx + fw + gap) - 4.0f), rp.h},
                                      9.6f, FontWeight::Medium, false, tc, TextAlign::Left);
                } else {
                    draw_text_vcenter(c, kLangPill[lidx], rp.inset(4.0f, 0.0f),
                                      9.6f, FontWeight::Medium, false, tc, TextAlign::Center);
                }
                add_hit(out_hits, rp, HitAction::SelectLanguage, lid);
                ++lidx;
            }
        }
    } else if (s.settings_tab == SettingsTab::Theme) {
        draw_home_look_picker(c, s, body.inset(12.0f, 10.0f), out_hits, out_metrics);
    } else if (s.settings_tab == SettingsTab::Size) {
        // Row 1: Compact horizontal / vertical size
        draw_text_vcenter(c, tr_text(lang, "Compact:", "Küçük Hal:"), Rect{body.x + 16.0f, body.y + 12.0f, 74.0f, 24.0f},
                          11.0f, FontWeight::SemiBold, false, white);
        const char* comp_opts[3] = {"1x", "1.5x", "2x"};
        draw_text_vcenter(c, tr_text(lang, "Width", "Yatay"), Rect{body.x + 94.0f, body.y + 12.0f, 44.0f, 24.0f},
                          10.5f, FontWeight::Medium, false, muted);
        for (int i = 0; i < 3; ++i) {
            Rect r_cx{body.x + 140.0f + static_cast<float>(i) * 46.0f, body.y + 12.0f, 42.0f, 24.0f};
            bool on = (s.settings.idle_scale_x_mode == i);
            draw_pill_btn(c, r_cx, comp_opts[i], on ? tp.pill_active_bg : tp.pill_bg,
                          on ? Color{0, 0, 0, 0} : border, on ? tp.pill_active_text : white, 10.0f);
            add_hit(out_hits, r_cx, HitAction::SelectIdleScaleX, i);
        }
        draw_text_vcenter(c, tr_text(lang, "Height", "Dikey"), Rect{body.x + 296.0f, body.y + 12.0f, 44.0f, 24.0f},
                          10.5f, FontWeight::Medium, false, muted);
        for (int i = 0; i < 3; ++i) {
            Rect r_cy{body.x + 342.0f + static_cast<float>(i) * 46.0f, body.y + 12.0f, 42.0f, 24.0f};
            bool on = (s.settings.idle_scale_y_mode == i);
            draw_pill_btn(c, r_cy, comp_opts[i], on ? tp.pill_active_bg : tp.pill_bg,
                          on ? Color{0, 0, 0, 0} : border, on ? tp.pill_active_text : white, 10.0f);
            add_hit(out_hits, r_cy, HitAction::SelectIdleScaleY, i);
        }

        c.draw_line({body.x + 16.0f, body.y + 44.0f}, {body.x + body.w - 16.0f, body.y + 44.0f}, border, 1.0f);
        draw_text_vcenter(c, tr_text(lang, "Tab Sizes (each tab scales independently)", "Sekme Boyutları (her sekme bağımsız ölçeklenir)"),
                          Rect{body.x + 16.0f, body.y + 49.0f, body.w - 32.0f, 18.0f},
                          10.5f, FontWeight::Medium, false, muted);

        const char* tab_sz[4] = {"0.75x", "1x", "1.25x", "1.50x"};
        float col_w = (body.w - 44.0f) * 0.5f;
        for (int ti = 0; ti < 12; ++ti) {
            int col = ti / 6;
            int row = ti % 6;
            float rx = body.x + 14.0f + static_cast<float>(col) * (col_w + 16.0f);
            float ry = body.y + 72.0f + static_cast<float>(row) * 30.0f;
            ExpandedTab tab = static_cast<ExpandedTab>(ti);
            draw_nav_icon(c, tab, {rx + 10.0f, ry + 12.0f}, 12.0f, muted);
            draw_text_vcenter(c, tab_label(tab, lang), Rect{rx + 24.0f, ry, 100.0f, 24.0f},
                              10.5f, FontWeight::SemiBold, false, white);
            for (int m = 0; m < 4; ++m) {
                Rect r_ts{rx + 128.0f + static_cast<float>(m) * 52.0f, ry + 1.0f, 48.0f, 22.0f};
                bool on = (s.settings.tab_scale_mode[ti] == m);
                draw_pill_btn(c, r_ts, tab_sz[m], on ? tp.pill_active_bg : tp.pill_bg,
                              on ? Color{0, 0, 0, 0} : border,
                              on ? tp.pill_active_text : white, 9.5f);
                add_hit(out_hits, r_ts, HitAction::SelectTabScale, ti * 4 + m);
            }
        }
    } else if (s.settings_tab == SettingsTab::Apps) {
        draw_text_vcenter(c, tr_text(lang, "Visible Apps Count:", "Görünür Uygulama Sayısı:"),
                          Rect{body.x + 16.0f, body.y + 14.0f, 168.0f, 26.0f}, 11.5f, FontWeight::SemiBold, false, white);
        int cur_cap = sanitize_apps_max_count(s.settings.apps_max_count);
        const int cap_vals[3] = {8, 12, 16};
        for (int i = 0; i < 3; ++i) {
            Rect rc{body.x + 190.0f + static_cast<float>(i) * 60.0f, body.y + 14.0f, 52.0f, 26.0f};
            bool on = (cur_cap == cap_vals[i]);
            draw_pill_btn(c, rc, std::to_string(cap_vals[i]), on ? tp.pill_active_bg : tp.pill_bg,
                          on ? Color{0, 0, 0, 0} : border, on ? tp.pill_active_text : white, 10.5f);
            add_hit(out_hits, rc, HitAction::SelectAppsMaxCount, cap_vals[i]);
        }
        draw_text_vcenter(c, tr_text(lang, "Tab scale: Size tab", "Sekme boyutu: Boyut sekmesi"),
                          Rect{body.x + body.w - 230.0f, body.y + 14.0f, 214.0f, 26.0f},
                          10.0f, FontWeight::Regular, false, muted, TextAlign::Right);

        c.draw_line({body.x + 16.0f, body.y + 48.0f}, {body.x + body.w - 16.0f, body.y + 48.0f}, border, 1.0f);
        draw_text_vcenter(c, tr_text(lang, "Top Bar Tab Order", "Üst Çubuk Sekme Sırası"),
                          Rect{body.x + 16.0f, body.y + 55.0f, 240.0f, 22.0f}, 11.5f, FontWeight::SemiBold, false, white);
        Rect r_rst{body.x + body.w - 130.0f, body.y + 55.0f, 114.0f, 22.0f};
        draw_pill_btn(c, r_rst, tr_text(lang, "Reset Order", "Sırayı Sıfırla"), tp.pill_bg, border, white, 10.0f);
        add_hit(out_hits, r_rst, HitAction::ResetTabOrder);

        int ord[11];
        for (int i = 0; i < 11; ++i) ord[i] = s.settings.tab_order[i];
        sanitize_tab_order(ord);

        const float gap_x = 8.0f;
        const float gap_y = 10.0f;
        const float cw = (body.w - 28.0f - 5.0f * gap_x) / 6.0f;
        const float ch = 78.0f;
        for (int slot = 0; slot < 12; ++slot) {
            int row = slot / 6;
            int col = slot % 6;
            Rect card{body.x + 14.0f + static_cast<float>(col) * (cw + gap_x),
                      body.y + 84.0f + static_cast<float>(row) * (ch + gap_y),
                      cw, ch};
            bool is_settings_slot = (slot == 11);
            c.fill_rounded_rect(card, 10.0f, 10.0f, 10.0f, 10.0f, is_settings_slot ? tp.card : tp.card_alt);
            c.stroke_rounded_rect(card, 10.0f, 10.0f, 10.0f, 10.0f, border, 1.0f);

            ExpandedTab tab = is_settings_slot ? ExpandedTab::Settings : static_cast<ExpandedTab>(ord[slot]);
            draw_text_vcenter(c, std::to_string(slot + 1), Rect{card.x + 7.0f, card.y + 5.0f, 20.0f, 14.0f},
                              9.0f, FontWeight::Bold, true, dim);
            draw_nav_icon(c, tab, {card.x + cw * 0.5f, card.y + 20.0f}, 13.5f, is_settings_slot ? muted : white);
            draw_text_vcenter(c, tab_label(tab, lang), Rect{card.x + 4.0f, card.y + 32.0f, cw - 8.0f, 16.0f},
                              9.8f, FontWeight::SemiBold, false, is_settings_slot ? muted : white, TextAlign::Center);

            if (is_settings_slot) {
                draw_text_vcenter(c, tr_text(lang, "pinned", "sabit"), Rect{card.x + 6.0f, card.y + ch - 23.0f, cw - 12.0f, 18.0f},
                                  9.2f, FontWeight::Medium, false, dim, TextAlign::Center);
            } else {
                float bw = (cw - 14.0f) * 0.5f;
                Rect r_l{card.x + 5.0f, card.y + ch - 24.0f, bw, 19.0f};
                Rect r_r{card.x + 9.0f + bw, card.y + ch - 24.0f, bw, 19.0f};
                bool can_l = (slot > 0);
                bool can_r = (slot < 10);
                draw_pill_btn(c, r_l, "<", can_l ? tp.pill_bg : tp.card, border, can_l ? white : dim, 10.0f);
                draw_pill_btn(c, r_r, ">", can_r ? tp.pill_bg : tp.card, border, can_r ? white : dim, 10.0f);
                if (can_l) add_hit(out_hits, r_l, HitAction::MoveTabOrder, slot * 2 + 0);
                if (can_r) add_hit(out_hits, r_r, HitAction::MoveTabOrder, slot * 2 + 1);
            }
        }
    } else if (s.settings_tab == SettingsTab::PikoAI) {
        draw_text_vcenter(c, tr_text(lang, "Provider:", "Sağlayıcı:"), Rect{body.x + 18.0f, body.y + 18.0f, 74.0f, 24.0f}, 11.0f, FontWeight::Medium, false, muted);
        const char* provs[3] = {"Gemini", "OpenAI", "Anthropic"};
        for (int i = 0; i < 3; ++i) {
            bool active = (static_cast<int>(s.settings.ai_provider) == i);
            Rect rp{body.x + 94.0f + static_cast<float>(i) * 88.0f, body.y + 18.0f, 82.0f, 24.0f};
            draw_pill_btn(c, rp, provs[i], active ? tp.pill_active_bg : tp.pill_bg, active ? Color{0, 0, 0, 0} : border,
                          active ? tp.pill_active_text : white, 10.5f);
            add_hit(out_hits, rp, HitAction::SelectAiProvider, i);
        }

        Rect r_getk{body.x + body.w - 122.0f, body.y + 18.0f, 106.0f, 24.0f};
        draw_text_vcenter(c, tr_text(lang, "Get key ↗", "Anahtar al ↗"), r_getk, 10.5f, FontWeight::Medium, false, muted, TextAlign::Right);
        add_hit(out_hits, r_getk, HitAction::OpenAiKeyUrl);

        draw_text_vcenter(c, "API Key:", Rect{body.x + 18.0f, body.y + 60.0f, 74.0f, 26.0f}, 11.0f, FontWeight::Medium, false, muted);
        Rect r_key{body.x + 94.0f, body.y + 59.0f, body.w - 282.0f, 26.0f};
        c.fill_rounded_rect(r_key, 8, 8, 8, 8, (s.focused_text_field == 1 && s.text_select_all) ? sel_fill : tp.input_bg);
        c.stroke_rounded_rect(r_key, 8, 8, 8, 8, s.focused_text_field == 1 ? tp.border_strong : border, 1.0f);
        std::string kd = s.settings.api_key.empty() ? tr_text(lang, "Click and paste API key...", "Tıklayıp API anahtarı yapıştırın...")
                                                  : (mask_secret(s.settings.api_key) + (s.focused_text_field == 1 ? "|" : ""));
        draw_text_vcenter(c, kd, r_key.inset(8.0f, 0.0f), 10.5f, FontWeight::Regular, !s.settings.api_key.empty(), s.settings.api_key.empty() ? muted : white);
        add_hit(out_hits, r_key, HitAction::EditApiKey);

        Rect r_clr{r_key.x + r_key.w + 6.0f, body.y + 59.0f, 28.0f, 26.0f};
        draw_pill_btn(c, r_clr, "×", tp.pill_bg, border, muted, 12.0f);
        add_hit(out_hits, r_clr, HitAction::ClearApiKey);

        Rect r_save{r_clr.x + 34.0f, body.y + 59.0f, 68.0f, 26.0f};
        draw_pill_btn(c, r_save, tr_text(lang, "Save", "Kaydet"), tp.pill_active_bg, Color{0, 0, 0, 0}, tp.pill_active_text, 10.5f);
        add_hit(out_hits, r_save, HitAction::SaveAiSettings);

        Rect r_test{r_save.x + 74.0f, body.y + 59.0f, 62.0f, 26.0f};
        draw_pill_btn(c, r_test, "Test", tp.pill_bg, border, white, 10.5f);
        add_hit(out_hits, r_test, HitAction::TestAiSettings);

        draw_text_vcenter(c, "Model:", Rect{body.x + 18.0f, body.y + 102.0f, 74.0f, 26.0f}, 11.0f, FontWeight::Medium, false, muted);
        float mod_w = (s.settings.ai_provider == AiProvider::Gemini) ? 210.0f : 260.0f;
        Rect r_mod{body.x + 94.0f, body.y + 101.0f, mod_w, 26.0f};
        c.fill_rounded_rect(r_mod, 8, 8, 8, 8, (s.focused_text_field == 2 && s.text_select_all) ? sel_fill : tp.input_bg);
        c.stroke_rounded_rect(r_mod, 8, 8, 8, 8, s.focused_text_field == 2 ? tp.border_strong : border, 1.0f);
        draw_text_vcenter(c, s.settings.ai_model + (s.focused_text_field == 2 ? "|" : ""), r_mod.inset(8.0f, 0.0f), 10.5f, FontWeight::Regular, true, white);
        add_hit(out_hits, r_mod, HitAction::EditAiModel);

        if (s.settings.ai_provider == AiProvider::Gemini) {
            static constexpr const char* kPreLbl[4] = {"Hydrogen 4", "Carbon 4", "3.5-lite", "3.1-lite"};
            static constexpr const char* kPreMod[4] = {"gemini-4-hydrogen", "gemini-4-carbon", "gemini-3.5-flash-lite", "gemini-3.1-flash-lite"};
            float px = body.x + 314.0f;
            float pw[4] = {92.0f, 78.0f, 76.0f, 76.0f};
            for (int i = 0; i < 4; ++i) {
                Rect r_pr{px, body.y + 102.0f, pw[i], 24.0f};
                bool on = (s.settings.ai_model == kPreMod[i]);
                draw_pill_btn(c, r_pr, kPreLbl[i], on ? tp.pill_active_bg : tp.pill_bg,
                              on ? Color{0, 0, 0, 0} : border,
                              on ? tp.pill_active_text : muted, 9.5f);
                add_hit(out_hits, r_pr, HitAction::SelectAiModelPreset, i);
                px += pw[i] + 6.0f;
            }
        }

        draw_text_vcenter(c, tr_text(lang, "Tab size is now in Settings > Size.", "Sekme boyutu artık Ayarlar > Boyut altında."),
                          Rect{body.x + 18.0f, body.y + 146.0f, body.w - 36.0f, 18.0f}, 10.5f, FontWeight::Regular, false, dim);

        std::string st_txt = tr_text(lang, "Stored locally in config.json (0600). Hydrogen 4 auto-falls back if busy.",
                                     "Anahtarlar yerelde (config.json) saklanır. Hydrogen 4 yoğunsa hızlı yedek modele geçer.");
        Color st_col = muted;
        if (s.ai_testing) {
            st_txt = tr_text(lang, "Testing connection...", "Bağlantı test ediliyor...");
            st_col = white;
        } else if (!s.ai_test_status.empty()) {
            st_txt = s.ai_test_status;
            st_col = s.ai_test_ok ? green : red;
        }
        c.draw_text(st_txt, Rect{body.x + 18.0f, body.y + body.h - 42.0f, body.w - 36.0f, 34.0f},
                    10.0f, FontWeight::Medium, false, st_col, TextAlign::Left, true);
    } else if (s.settings_tab == SettingsTab::Gmail) {
        draw_text_vcenter(c, tr_text(lang, "Gmail (App Password / IMAPS)", "Gmail (Uygulama Şifresi / IMAPS)"),
                          Rect{body.x + 18.0f, body.y + 16.0f, body.w - 160.0f, 24.0f},
                          11.5f, FontWeight::SemiBold, false, white);

        Rect r_apurl{body.x + body.w - 134.0f, body.y + 16.0f, 118.0f, 24.0f};
        draw_text_vcenter(c, tr_text(lang, "Get App Pass ↗", "Şifre Al ↗"), r_apurl, 10.0f, FontWeight::Medium, false, muted, TextAlign::Right);
        add_hit(out_hits, r_apurl, HitAction::OpenAppPasswordUrl);

        draw_text_vcenter(c, tr_text(lang, "Email:", "E-posta:"), Rect{body.x + 18.0f, body.y + 56.0f, 76.0f, 24.0f}, 10.5f, FontWeight::Medium, false, muted);
        Rect r_em{body.x + 96.0f, body.y + 55.0f, body.w - 114.0f, 24.0f};
        c.fill_rounded_rect(r_em, 7, 7, 7, 7, (s.focused_text_field == 8 && s.text_select_all) ? sel_fill : tp.input_bg);
        c.stroke_rounded_rect(r_em, 7, 7, 7, 7, s.focused_text_field == 8 ? tp.border_strong : border, 1.0f);
        std::string emd = s.settings.gmail_email.empty() ? "name@gmail.com" : (s.settings.gmail_email + (s.focused_text_field == 8 ? "|" : ""));
        draw_text_vcenter(c, emd, r_em.inset(8.0f, 0.0f), 10.5f, FontWeight::Regular, false, s.settings.gmail_email.empty() ? muted : white);
        add_hit(out_hits, r_em, HitAction::EditGmailEmail);

        draw_text_vcenter(c, tr_text(lang, "App Pass:", "Uyg. Şifresi:"), Rect{body.x + 18.0f, body.y + 92.0f, 76.0f, 24.0f}, 10.5f, FontWeight::Medium, false, muted);
        Rect r_pw{body.x + 96.0f, body.y + 91.0f, body.w - 148.0f, 24.0f};
        c.fill_rounded_rect(r_pw, 7, 7, 7, 7, (s.focused_text_field == 9 && s.text_select_all) ? sel_fill : tp.input_bg);
        c.stroke_rounded_rect(r_pw, 7, 7, 7, 7, s.focused_text_field == 9 ? tp.border_strong : border, 1.0f);
        std::string pwd = s.settings.gmail_app_password.empty()
                              ? tr_text(lang, "16-char Google App Password", "16 haneli Google Uygulama Şifresi")
                              : (mask_secret(s.settings.gmail_app_password) + (s.focused_text_field == 9 ? "|" : ""));
        draw_text_vcenter(c, pwd, r_pw.inset(8.0f, 0.0f), 10.5f, FontWeight::Regular, !s.settings.gmail_app_password.empty(),
                          s.settings.gmail_app_password.empty() ? muted : white);
        add_hit(out_hits, r_pw, HitAction::EditGmailPassword);

        Rect r_pclr{r_pw.x + r_pw.w + 6.0f, body.y + 91.0f, 28.0f, 24.0f};
        draw_pill_btn(c, r_pclr, "×", tp.pill_bg, border, muted, 11.5f);
        add_hit(out_hits, r_pclr, HitAction::ClearGmailPassword);

        Rect r_sync{body.x + 96.0f, body.y + 130.0f, 148.0f, 26.0f};
        draw_pill_btn(c, r_sync, tr_text(lang, "Connect & Sync", "Bağlan ve Eşitle"), tp.pill_active_bg, Color{0, 0, 0, 0}, tp.pill_active_text, 10.5f);
        add_hit(out_hits, r_sync, HitAction::SaveAndSyncGmail);

        if (s.mail.configured || !s.settings.gmail_email.empty()) {
            Rect r_disc{body.x + 252.0f, body.y + 130.0f, 112.0f, 26.0f};
            draw_pill_btn(c, r_disc, tr_text(lang, "Disconnect", "Bağlantıyı Kes"), tp.pill_bg, border, muted, 10.5f);
            add_hit(out_hits, r_disc, HitAction::DisconnectGmail);
        }

        draw_text_vcenter(c, tr_text(lang, "Tab size is now in Settings > Size.", "Sekme boyutu artık Ayarlar > Boyut altında."),
                          Rect{body.x + 18.0f, body.y + 170.0f, body.w - 36.0f, 18.0f}, 10.0f, FontWeight::Regular, false, dim);

        std::string g_st = tr_text(lang, "Requires 2-Step Verification and a 16-char App Password (not regular password).",
                                   "2 Adımlı Doğrulama açık olmalı; normal şifre değil 16 haneli Uygulama Şifresi gerekir.");
        Color g_col = muted;
        if (s.mail.loading) {
            g_st = tr_text(lang, "Connecting via IMAPS (imap.gmail.com:993)...", "IMAPS ile bağlanılıyor...");
            g_col = white;
        } else if (!s.mail.error.empty()) {
            g_st = s.mail.error;
            g_col = red;
        } else if (s.mail.connected) {
            g_st = tr_text(lang, "Connected · Primary unread: ", "Bağlı · Birincil okunmamış: ") + std::to_string(s.mail.unread_count) +
                   tr_text(lang, ", Today: ", ", Bugün: ") + std::to_string(s.mail.today_unread);
            g_col = green;
        }
        c.draw_text(g_st, Rect{body.x + 18.0f, body.y + body.h - 42.0f, body.w - 36.0f, 34.0f},
                    10.0f, FontWeight::Medium, false, g_col, TextAlign::Left, true);
    } else {
        struct Sc { const char* mk; const char* wk; const char* en; const char* tr; int id; };
        Sc sc[5] = {
            {"Ctrl+Opt+Space", "Alt+Shift+Space", "Expand / Collapse", "Aç / Kapat", 1},
            {"Ctrl+Opt+T", "Alt+Shift+T", "Start / Pause Timer", "Sayacı Başlat / Durdur", 2},
            {"Ctrl+Opt+S", "Alt+Shift+S", "Start / Pause Watch", "Kronometre Başlat / Durdur", 3},
            {"Ctrl+Opt+A", "Alt+Shift+A", "Ask Piko (Screen)", "Ekranı Piko'ya Sor", 4},
            {"Ctrl+Opt+I", "Alt+Shift+I", "Hide / Show Island", "Gizle / Göster", 5},
        };
        for (int i = 0; i < 5; ++i) {
            float cx = (i < 3) ? (body.x + 18.0f) : (body.x + body.w * 0.5f + 8.0f);
            float ry = body.y + 24.0f + static_cast<float>(i % 3) * 46.0f;
            bool ok = s.hotkey_bound[sc[i].id];
            c.fill_circle({cx + 6.0f, ry + 10.0f}, 3.5f, ok ? green : red);
            draw_text_vcenter(c, s.is_macos ? sc[i].mk : sc[i].wk, Rect{cx + 18.0f, ry, 126.0f, 20.0f}, 10.5f, FontWeight::SemiBold, true, white);
            draw_text_vcenter(c, tr_text(lang, sc[i].en, sc[i].tr), Rect{cx + 146.0f, ry, 180.0f, 20.0f}, 10.5f, FontWeight::Regular, false, muted);
        }
        draw_text_vcenter(c, tr_text(lang, "Click pill to open · Drop files/folders on pill for Tray · Right-click for Quick Menu",
                                     "Açmak için adaya tıklayın · Dosya/klasörü tepsiye sürükleyin · Sağ tık: Hızlı Menü"),
                          Rect{body.x + 14.0f, body.y + body.h - 26.0f, body.w - 28.0f, 16.0f}, 10.0f, FontWeight::Regular, false, muted, TextAlign::Center);
    }

    if (!s.status_banner.empty() && s.settings_tab != SettingsTab::Theme) {
        draw_text_vcenter(c, s.status_banner, Rect{body.x + body.w - 190.0f, body.y + body.h - 24.0f, 174.0f, 16.0f},
                          9.8f, FontWeight::SemiBold, false, green, TextAlign::Right);
    }
}

} // namespace ui
} // namespace piko

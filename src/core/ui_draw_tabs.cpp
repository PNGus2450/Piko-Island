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
    ThemePalette tp = resolve_glass_palette();

    Rect card{content.x, content.y + 2.0f, content.w, content.h - 4.0f};
    draw_glass_card(c, card, 16.0f, false, (s.media.active && s.media.playing));

    float art_sz = std::min(148.0f, card.h - 28.0f);
    Rect art{card.x + 18.0f, card.y + (card.h - art_sz) * 0.5f, art_sz, art_sz};
    c.fill_rounded_rect_linear_gradient(
        art, 16, 16, 16, 16,
        {art.x, art.y}, {art.x + art.w, art.y + art.h},
        Color::rgba(255, 255, 255, 0.14f), Color::rgba(255, 255, 255, 0.03f));
    if (s.media.active && s.media.artwork_id != 0 && s.media.artwork_bytes && !s.media.artwork_bytes->empty()) {
        c.draw_image_data(s.media.artwork_id, s.media.artwork_bytes->data(), s.media.artwork_bytes->size(), art, 16.0f);
    } else {
        Point ac{art.x + art.w * 0.5f, art.y + art.h * 0.5f};
        c.stroke_circle(ac, art_sz * 0.36f, Color::rgba(255, 255, 255, 0.16f), 1.0f);
        c.stroke_circle(ac, art_sz * 0.24f, Color::rgba(255, 255, 255, 0.12f), 1.0f);
        draw_nav_icon(c, ExpandedTab::Music, ac, 34.0f, tp.hi);
    }
    c.stroke_rounded_rect(art, 16, 16, 16, 16, tp.border_strong, 1.0f);

    float rx = art.x + art.w + 22.0f;
    float rw = card.x + card.w - rx - 18.0f;

    // Corner-anchored bottom-right Volume Control Glass Capsule (shared across active & idle states)
    const float ctrl_cy = card.y + card.h - 33.0f;
    const float tbar_w = 152.0f;
    const float gap_tv = 14.0f;
    const float right_edge = card.x + card.w - 12.0f;
    const float vbar_w = std::min(200.0f, std::max(136.0f, (right_edge - rx) - tbar_w - gap_tv));
    Rect vbar{right_edge - vbar_w, ctrl_cy - 22.0f, vbar_w, 44.0f};

    auto draw_volume_capsule = [&]() {
        float raw_v = s.system_muted ? 0.0f : std::max(0.0f, std::min(1.0f, s.system_volume));
        float v_frac = (s.dragging_volume_slider || std::fabs(s.volume_spring.velocity) > 0.0008f)
                           ? std::max(0.0f, std::min(1.0f, s.volume_spring.value))
                           : raw_v;
        bool is_muted = s.system_muted || (raw_v <= 0.005f);
        bool mute_hov = (s.hovered_action == HitAction::VolumeToggleMute);
        bool track_hot = s.dragging_volume_slider || (s.hovered_action == HitAction::VolumeSliderTrack);

        c.fill_rounded_rect(vbar, 22.0f, 22.0f, 22.0f, 22.0f, tp.input_bg);
        c.stroke_rounded_rect(vbar, 22.0f, 22.0f, 22.0f, 22.0f,
                              (track_hot || mute_hov) ? tp.border_strong : tp.border, 1.0f);

        Rect r_mute{vbar.x + 7.0f, ctrl_cy - 14.0f, 28.0f, 28.0f};
        if (mute_hov) {
            c.fill_circle({r_mute.x + 14.0f, ctrl_cy}, 13.0f, tp.pill_bg);
        }
        draw_icon_volume(c, {r_mute.x + 14.0f, ctrl_cy}, 14.0f, v_frac, is_muted,
                         is_muted ? tp.muted : (mute_hov ? tp.hi : tp.text));
        add_hit(out_hits, r_mute, HitAction::VolumeToggleMute, 0);

        float vtx = vbar.x + 39.0f;
        float vtw = std::max(32.0f, (vbar.x + vbar.w - 43.0f) - vtx);
        Rect vtrack{vtx, ctrl_cy - 2.25f, vtw, 4.5f};
        c.fill_rounded_rect(vtrack, 2.25f, 2.25f, 2.25f, 2.25f, tp.slider_track);
        c.stroke_rounded_rect(vtrack, 2.25f, 2.25f, 2.25f, 2.25f, tp.border, 0.75f);
        if (v_frac > 0.004f) {
            c.fill_rounded_rect(Rect{vtrack.x, vtrack.y, std::max(4.5f, vtrack.w * v_frac), vtrack.h},
                                2.25f, 2.25f, 2.25f, 2.25f, tp.slider_fill);
        }
        float vkx = vtrack.x + vtrack.w * v_frac;
        if (track_hot) {
            c.fill_circle({vkx, ctrl_cy}, s.dragging_volume_slider ? 9.5f : 7.8f, tp.text.with_alpha(0.16f));
        }
        float vr = s.dragging_volume_slider ? 6.6f : (track_hot ? 6.0f : 5.4f);
        c.fill_circle({vkx, ctrl_cy}, vr, tp.slider_thumb);
        c.stroke_circle({vkx, ctrl_cy}, vr, tp.is_light ? Color::rgba(255, 255, 255, 0.40f) : Color::rgba(0, 0, 0, 0.24f), 0.8f);
        add_hit(out_hits, Rect{vtrack.x, vbar.y + 4.0f, vtrack.w, vbar.h - 8.0f},
                HitAction::VolumeSliderTrack, 0);

        int vpct = is_muted ? 0 : std::max(0, std::min(100, static_cast<int>(std::lround(v_frac * 100.0f))));
        draw_text_vcenter(c, std::to_string(vpct) + "%",
                          Rect{vbar.x + vbar.w - 39.0f, vbar.y, 29.0f, vbar.h},
                          9.4f, FontWeight::SemiBold, true,
                          s.dragging_volume_slider ? tp.text : (is_muted ? tp.dim : tp.muted),
                          TextAlign::Right);
    };

    if (!s.media.active || s.media.title.empty()) {
        draw_text_vcenter(c, tr_text(lang, "Nothing playing", "Çalan şarkı yok"),
                          Rect{rx, card.y + card.h * 0.5f - 34.0f, rw, 24.0f}, 17.5f, FontWeight::SemiBold, false, tp.text);
        draw_text_vcenter(c, tr_text(lang, "Play music in Spotify, Apple Music, or a browser",
                                     "Spotify, Apple Music veya tarayıcıdan bir parça açın"),
                          Rect{rx, card.y + card.h * 0.5f - 4.0f, rw, 20.0f}, 12.0f, FontWeight::Regular, false, tp.muted);

        if (!s.media.needs_permission_app.empty()) {
            std::string pmsg = s.media.permission_denied
                                   ? (s.media.needs_permission_app + " " + tr_text(lang, "automation permission blocked", "otomasyon izni kapalı"))
                                   : (tr_text(lang, "Allow access to ", "Erişim izni verin: ") + s.media.needs_permission_app);
            draw_text_vcenter(c, pmsg, Rect{rx, card.y + card.h * 0.5f + 22.0f, rw, 18.0f}, 11.0f, FontWeight::Medium, false, tp.mid);

            Rect r_perm{rx, card.y + card.h * 0.5f + 44.0f, 176.0f, 26.0f};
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
        draw_volume_capsule();
        return;
    }

    // Monochrome Source Badge
    float badge_w = 0.0f;
    if (!s.media.player.empty()) {
        badge_w = std::min(146.0f, std::max(74.0f, c.measure_text_width(s.media.player, 10.0f, FontWeight::SemiBold, false) + 32.0f));
        Rect r_src{card.x + card.w - badge_w - 16.0f, card.y + 18.0f, badge_w, 22.0f};
        c.fill_rounded_rect(r_src, 11.0f, 11.0f, 11.0f, 11.0f, tp.pill_bg);
        c.stroke_rounded_rect(r_src, 11.0f, 11.0f, 11.0f, 11.0f, tp.border, 1.0f);
        c.fill_circle({r_src.x + 11.0f, r_src.y + 11.0f}, 3.0f, s.media.playing ? tp.hi : tp.soft);
        draw_text_vcenter(c, s.media.player, Rect{r_src.x + 19.0f, r_src.y, r_src.w - 25.0f, r_src.h},
                          10.0f, FontWeight::SemiBold, false, tp.text);
    }

    float title_w = (badge_w > 0.0f) ? std::max(120.0f, rw - badge_w - 10.0f) : rw;
    draw_text_vcenter(c, s.media.title, Rect{rx, card.y + 16.0f, title_w, 24.0f}, 18.0f, FontWeight::Bold, false, tp.text);
    if (!s.media.artist.empty()) {
        draw_text_vcenter(c, s.media.artist, Rect{rx, card.y + 42.0f, rw, 18.0f}, 13.0f, FontWeight::Medium, false, tp.muted);
    }

    // Smooth Draggable Timeline Scrubber (matches reference slider)
    float prog_y = card.y + card.h - 78.0f;
    float raw_frac = (s.media.duration_sec > 1.0)
                         ? std::max(0.0f, std::min(1.0f, static_cast<float>(s.media.elapsed_sec / s.media.duration_sec)))
                         : 0.0f;
    float frac = raw_frac;
    if (s.media.duration_sec > 1.0) {
        if (s.dragging_music_slider || std::fabs(s.music_thumb_spring.velocity) > 0.0008f) {
            frac = std::max(0.0f, std::min(1.0f, s.music_thumb_spring.value));
        }
    }
    double shown_elapsed = (s.media.duration_sec > 1.0)
                               ? (static_cast<double>(frac) * s.media.duration_sec)
                               : std::max(0.0, s.media.elapsed_sec);
    std::string el_str = format_mmss(static_cast<int>(std::max(0.0, shown_elapsed)));
    std::string dur_str = (s.media.duration_sec > 1.0)
                              ? format_mmss(static_cast<int>(s.media.duration_sec))
                              : "--:--";
    draw_text_vcenter(c, el_str, Rect{rx, prog_y - 7.0f, 40.0f, 16.0f}, 10.0f, FontWeight::SemiBold, true, tp.muted);
    draw_text_vcenter(c, dur_str, Rect{rx + rw - 40.0f, prog_y - 7.0f, 40.0f, 16.0f}, 10.0f, FontWeight::SemiBold, true, tp.muted, TextAlign::Right);

    Rect track{rx + 46.0f, prog_y, std::max(40.0f, rw - 92.0f), 4.5f};
    c.fill_rounded_rect(track, 2.25f, 2.25f, 2.25f, 2.25f, tp.slider_track);
    c.stroke_rounded_rect(track, 2.25f, 2.25f, 2.25f, 2.25f, tp.border, 0.75f);
    if (frac > 0.003f) {
        c.fill_rounded_rect(Rect{track.x, track.y, std::max(4.5f, track.w * frac), track.h},
                            2.25f, 2.25f, 2.25f, 2.25f, tp.slider_fill);
    }
    if (s.media.duration_sec > 1.0) {
        float kx = track.x + track.w * frac;
        float ky = track.y + track.h * 0.5f;
        bool thumb_hot = s.dragging_music_slider || (s.hovered_action == HitAction::MediaSeekTrack);
        if (thumb_hot) {
            c.fill_circle({kx, ky}, s.dragging_music_slider ? 10.5f : 8.5f, tp.text.with_alpha(0.16f));
        }
        float thumb_r = s.dragging_music_slider ? 7.2f : (thumb_hot ? 6.6f : 6.0f);
        c.fill_circle({kx, ky}, thumb_r, tp.slider_thumb);
        c.stroke_circle({kx, ky}, thumb_r, tp.is_light ? Color::rgba(255, 255, 255, 0.40f) : Color::rgba(0, 0, 0, 0.24f), 0.8f);
        add_hit(out_hits, Rect{track.x - 8.0f, track.y - 11.0f, track.w + 16.0f, 26.0f},
                HitAction::MediaSeekTrack, 0);
    }

    // Minimal Symmetrical Transport Bar (Prev | Play/Pause | Next) + Right Corner Volume Capsule
    float tbar_avail = std::max(tbar_w, (vbar.x - gap_tv) - rx);
    float cx = rx + tbar_avail * 0.5f;
    Rect tbar{cx - tbar_w * 0.5f, ctrl_cy - 22.0f, tbar_w, 44.0f};
    c.fill_rounded_rect(tbar, 22.0f, 22.0f, 22.0f, 22.0f, tp.input_bg);
    c.stroke_rounded_rect(tbar, 22.0f, 22.0f, 22.0f, 22.0f, tp.border, 1.0f);

    bool hov_prev = (s.hovered_action == HitAction::MediaPrev);
    bool hov_play = (s.hovered_action == HitAction::MediaPlayPause);
    bool hov_next = (s.hovered_action == HitAction::MediaNext);

    Rect r_prev{cx - 64.0f, ctrl_cy - 15.0f, 36.0f, 30.0f};
    c.fill_rounded_rect(r_prev, 15.0f, 15.0f, 15.0f, 15.0f, hov_prev ? tp.card_hover : tp.pill_bg);
    c.stroke_rounded_rect(r_prev, 15.0f, 15.0f, 15.0f, 15.0f, hov_prev ? tp.border_strong : tp.border, 1.0f);
    draw_icon_prev(c, {r_prev.x + 18.0f, ctrl_cy}, 11.5f, hov_prev ? tp.hi : tp.text);
    add_hit(out_hits, r_prev, HitAction::MediaPrev);

    Rect r_play{cx - 19.0f, ctrl_cy - 19.0f, 38.0f, 38.0f};
    c.fill_circle({cx, ctrl_cy}, 19.0f, hov_play ? tp.hi : tp.pill_active_bg);
    if (s.media.playing) {
        draw_icon_pause(c, {cx, ctrl_cy}, 14.0f, tp.pill_active_text);
    } else {
        draw_icon_play(c, {cx + 1.5f, ctrl_cy}, 14.0f, tp.pill_active_text);
    }
    add_hit(out_hits, r_play, HitAction::MediaPlayPause);

    Rect r_next{cx + 28.0f, ctrl_cy - 15.0f, 36.0f, 30.0f};
    c.fill_rounded_rect(r_next, 15.0f, 15.0f, 15.0f, 15.0f, hov_next ? tp.card_hover : tp.pill_bg);
    c.stroke_rounded_rect(r_next, 15.0f, 15.0f, 15.0f, 15.0f, hov_next ? tp.border_strong : tp.border, 1.0f);
    draw_icon_next(c, {r_next.x + 18.0f, ctrl_cy}, 11.5f, hov_next ? tp.hi : tp.text);
    add_hit(out_hits, r_next, HitAction::MediaNext);

    draw_volume_capsule();

    if (!s.media.control_error.empty()) {
        draw_text_vcenter(c, s.media.control_error, Rect{rx, card.y + 62.0f, rw, 15.0f}, 9.5f, FontWeight::Medium, false, tp.mid);
    } else if (s.media.control_needs_accessibility && s.is_macos) {
        Rect r_ax{rx, card.y + 61.0f, 200.0f, 17.0f};
        draw_text_vcenter(c, tr_text(lang, "Enable Accessibility for media keys →", "Medya tuşları için Erişilebilirlik izni →"),
                          r_ax, 9.5f, FontWeight::Medium, false, tp.mid);
        add_hit(out_hits, r_ax, HitAction::MediaRequestAccessibility);
    }
}

static std::string short_piko_provider_label(const AppState& s) {
    if (s.settings.ai_provider == AiProvider::OpenAI) return "via OpenAI";
    if (s.settings.ai_provider == AiProvider::Anthropic) return "via Claude";
    return "via 3.5 Flash-Lite";
}

void draw_tab_piko(Canvas& c, const AppState& s, Rect content, std::vector<HitRegion>* out_hits, DrawMetrics* out_metrics) {
    if (out_metrics) out_metrics->chat_max_scroll = 0.0f;
    Language lang = s.settings.language;
    ThemePalette tp = resolve_glass_palette();
    Color white = tp.text;
    Color muted = tp.muted;

    bool show_tabs = (s.chat_sessions.size() > 1 || !s.chat.messages.empty());
    if (!show_tabs && s.chat.messages.empty()) {
        draw_text_vcenter(c, tr_text(lang, "What can I do for you?", "Senin için ne yapabilirim?"),
                          Rect{content.x, content.y, 280.0f, 22.0f}, 12.0f, FontWeight::Medium, false, muted);
    }

    std::string via = short_piko_provider_label(s);
    Rect r_via{content.x + content.w - 156.0f, content.y, 152.0f, 22.0f};
    draw_text_vcenter(c, via, r_via, 10.5f, FontWeight::Medium, false,
                      s.settings.api_key.empty() ? tp.hi : muted, TextAlign::Right);
    add_hit(out_hits, r_via, HitAction::OpenAiSettings);

    if (!s.is_online) {
        draw_offline_panel(c, Rect{content.x, content.y + 28.0f, content.w, content.h - 28.0f}, lang);
        return;
    }

    bool has_asst = false;
    for (const auto& m : s.chat.messages) {
        if (!m.is_user && !m.text.empty()) { has_asst = true; break; }
    }

    if (show_tabs) {
        float bar_y = content.y + 24.0f;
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
            Color fill = tv.active ? tp.card_hover : (hov ? tp.card_alt : tp.pill_bg);
            Color brd = tv.active ? tp.border_strong : tp.border;
            c.fill_rounded_rect(rt, 11.0f, 11.0f, 11.0f, 11.0f, fill);
            c.stroke_rounded_rect(rt, 11.0f, 11.0f, 11.0f, 11.0f, brd, 1.0f);

            float text_x = rt.x + 9.0f;
            if (tv.loading || tv.unread) {
                c.fill_circle({rt.x + 11.0f, rt.y + rt.h * 0.5f}, 2.6f, tv.loading ? tp.mid : tp.hi);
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
        Color brd = focused ? tp.border_strong : tp.border;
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
                                    4.0f, 4.0f, 4.0f, 4.0f, tp.text.with_alpha(0.22f));
            }
            draw_text_vcenter(c, s.chat.input, Rect{tx, r_inp.y, tw, r_inp.h},
                              font_sz, FontWeight::Regular, false, white);
            if (focused && s.caret_visible) {
                c.fill_rounded_rect(Rect{tx + cl_w + 1.5f, caret_y, 1.8f, caret_h}, 0.9f, 0.9f, 0.9f, 0.9f, white);
            }
        }
    };

    float top_y = content.y + (show_tabs ? 52.0f : 26.0f);

    if (s.chat.messages.empty()) {
        float mid_y = top_y + std::max(8.0f, ((content.y + content.h) - top_y - 152.0f) * 0.5f);
        Point disc_c{content.x + content.w * 0.5f, mid_y + 26.0f};
        c.fill_radial_glow(disc_c, 48.0f, Color::rgba(255, 255, 255, 0.08f), Color{0, 0, 0, 0});
        draw_eye_disc(c, disc_c, 56.0f, s.mood, s.eyes_closed,
                      {s.eye_x_spring.value, s.eye_y_spring.value}, s.elapsed_anim_sec, true);
        add_hit(out_hits, Rect{disc_c.x - 28.0f, disc_c.y - 28.0f, 56.0f, 56.0f}, HitAction::PokeMascot, 0, true);

        Rect r_inp{content.x + 48.0f, mid_y + 68.0f, content.w - 96.0f, 38.0f};
        std::string hint = s.chat.has_screenshot
                               ? (std::string("[") + s.chat.target_window + "] " + tr_text(lang, "Ask about this window...", "Pencere hakkında sor..."))
                               : tr_text(lang, "Ask Piko something...", "Piko'ya bir şey sor...");
        draw_input_contents(r_inp, 16.0f, 70.0f, 12.0f, hint);
        add_hit(out_hits, Rect{r_inp.x, r_inp.y, r_inp.w - 70.0f, r_inp.h}, HitAction::EditChatInput);

        Rect r_cam{r_inp.x + r_inp.w - 64.0f, r_inp.y + 7.0f, 24.0f, 24.0f};
        Color cam_col = (s.chat.capturing || s.chat.has_screenshot) ? tp.hi : muted;
        draw_icon_camera(c, {r_cam.x + 12.0f, r_cam.y + 12.0f}, 14.0f, cam_col);
        if (s.chat.has_screenshot) {
            c.fill_circle({r_cam.x + 20.0f, r_cam.y + 5.0f}, 2.3f, tp.hi);
        }
        add_hit(out_hits, r_cam, HitAction::CaptureFrontWindow);

        Rect r_send{r_inp.x + r_inp.w - 33.0f, r_inp.y + 5.0f, 28.0f, 28.0f};
        c.fill_circle({r_send.x + 14.0f, r_send.y + 14.0f}, 14.0f, tp.pill_active_bg);
        draw_icon_up_arrow(c, {r_send.x + 14.0f, r_send.y + 14.0f}, 13.5f, tp.pill_active_text);
        add_hit(out_hits, r_send, HitAction::SendChat);

        if (!s.chat.error.empty()) {
            bool no_key = s.settings.api_key.empty();
            float err_w = no_key ? (content.w - 216.0f) : (content.w - 96.0f);
            c.draw_text(s.chat.error, Rect{content.x + 48.0f, mid_y + 116.0f, err_w, 38.0f},
                        10.5f, FontWeight::Regular, false, tp.mid,
                        no_key ? TextAlign::Left : TextAlign::Center, true);
            if (no_key) {
                Rect r_addk{content.x + content.w - 156.0f, mid_y + 118.0f, 108.0f, 24.0f};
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
                Rect rc{cx + static_cast<float>(i) * (cw + 8.0f), mid_y + 118.0f, cw, 26.0f};
                draw_pill_btn(c, rc, tr_text(lang, chips_en[i], chips_tr[i]),
                              tp.pill_bg, tp.border, white, 10.5f, FontWeight::Medium);
                add_hit(out_hits, rc, HitAction::QuickPromptChip, i);
            }
        }
        return;
    }

    // Full scrollable multi-message chat transcript
    Rect vp{content.x, top_y, content.w, std::max(60.0f, (content.y + content.h) - top_y - 42.0f)};
    draw_glass_card(c, vp, 14.0f, false, false);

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
    float eff_scroll = s.chat.auto_scroll_bottom ? max_sc : std::max(0.0f, std::min(s.chat.visual_scroll_y, max_sc));

    c.save();
    c.clip_rounded_rect(vp, 14, 14, 14, 14);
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
                    10.5f, FontWeight::Regular, false, tp.mid, TextAlign::Left, true);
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

    Rect r_inp{content.x, content.y + content.h - 36.0f, content.w, 36.0f};
    std::string cont_hint = s.chat.has_screenshot
                                ? (std::string("[") + s.chat.target_window + "] " + tr_text(lang, "Continue...", "Devam et..."))
                                : tr_text(lang, "Continue...", "Devam et...");
    draw_input_contents(r_inp, 15.0f, 68.0f, 11.5f, cont_hint);
    add_hit(out_hits, Rect{r_inp.x, r_inp.y, r_inp.w - 68.0f, r_inp.h}, HitAction::EditChatInput);

    Rect r_cam{r_inp.x + r_inp.w - 62.0f, r_inp.y + 6.0f, 24.0f, 24.0f};
    Color cam_col = (s.chat.capturing || s.chat.has_screenshot) ? tp.hi : muted;
    draw_icon_camera(c, {r_cam.x + 12.0f, r_cam.y + 12.0f}, 14.0f, cam_col);
    if (s.chat.has_screenshot) {
        c.fill_circle({r_cam.x + 20.0f, r_cam.y + 5.0f}, 2.3f, tp.hi);
    }
    add_hit(out_hits, r_cam, HitAction::CaptureFrontWindow);

    Rect r_send{r_inp.x + r_inp.w - 32.0f, r_inp.y + 4.0f, 28.0f, 28.0f};
    c.fill_circle({r_send.x + 14.0f, r_send.y + 14.0f}, 14.0f, tp.pill_active_bg);
    draw_icon_up_arrow(c, {r_send.x + 14.0f, r_send.y + 14.0f}, 13.0f, tp.pill_active_text);
    add_hit(out_hits, r_send, HitAction::SendChat);
}

void draw_tab_clock(Canvas& c, const AppState& s, Rect content, std::vector<HitRegion>* out_hits) {
    Language lang = s.settings.language;
    ThemePalette tp = resolve_glass_palette();
    Color white = tp.text;
    Color muted = tp.muted;
    Color dim = tp.dim;

    const float gap = 12.0f;
    const float hero_w = std::round((content.w - gap) * 0.60f);
    Rect hero{content.x, content.y + 2.0f, hero_w, content.h - 4.0f};
    Rect side{hero.x + hero.w + gap, content.y + 2.0f, content.w - hero_w - gap, content.h - 4.0f};

    bool is_sw = s.clock_stopwatch_mode;
    bool running_now = is_sw ? s.stopwatch.running : s.focus.running;
    bool paused_mid = is_sw ? (!s.stopwatch.running && s.stopwatch.elapsed_sec > 0.01)
                            : (!s.focus.running && s.focus.remaining_sec < s.focus.total_sec);

    draw_glass_card(c, hero, 16.0f, false, running_now);
    draw_glass_card(c, side, 16.0f, false, false);

    // Hero Top Row: Clean Segmented Mode Switch only (ultra-minimal, no status pill)
    Rect r_seg{hero.x + 16.0f, hero.y + 14.0f, 180.0f, 26.0f};
    c.fill_rounded_rect(r_seg, 13.0f, 13.0f, 13.0f, 13.0f, tp.input_bg);
    c.stroke_rounded_rect(r_seg, 13.0f, 13.0f, 13.0f, 13.0f, tp.border, 1.0f);
    Rect r_tm{r_seg.x + 2.0f, r_seg.y + 2.0f, 84.0f, 22.0f};
    Rect r_sw{r_seg.x + 88.0f, r_seg.y + 2.0f, 90.0f, 22.0f};
    if (!is_sw) c.fill_rounded_rect(r_tm, 11.0f, 11.0f, 11.0f, 11.0f, tp.nav_active_bg);
    else c.fill_rounded_rect(r_sw, 11.0f, 11.0f, 11.0f, 11.0f, tp.nav_active_bg);
    draw_text_vcenter(c, tr_text(lang, "Timer", "Sayaç"), r_tm, 10.5f, FontWeight::SemiBold, false,
                      !is_sw ? tp.pill_active_text : muted, TextAlign::Center);
    draw_text_vcenter(c, tr_text(lang, "Stopwatch", "Kronometre"), r_sw, 10.5f, FontWeight::SemiBold, false,
                      is_sw ? tp.pill_active_text : muted, TextAlign::Center);
    add_hit(out_hits, r_tm, HitAction::ClockSelectMode, 0);
    add_hit(out_hits, r_sw, HitAction::ClockSelectMode, 1);

    // Minimal Typographic Center Stage (no 100% dial, no bottom ruler bar)
    std::string main_time = is_sw ? format_stopwatch(s.stopwatch.elapsed_sec)
                                  : format_mmss(s.focus.remaining_sec);
    float ctrl_y = hero.y + hero.h - 44.0f;
    float ctrl_h = 30.0f;
    float stage_top = r_seg.y + r_seg.h + 4.0f;
    float stage_h = std::max(54.0f, ctrl_y - stage_top - 4.0f);
    draw_text_vcenter(c, main_time, Rect{hero.x + 18.0f, stage_top, hero.w - 36.0f, stage_h},
                      is_sw ? 48.0f : 56.0f, FontWeight::Bold, true, white);

    // Hero Bottom Action Dock: Primary Control + Secondary Action + Quiet Telemetry
    Rect r_pri{hero.x + 16.0f, ctrl_y, 118.0f, ctrl_h};
    c.fill_rounded_rect(r_pri, 15.0f, 15.0f, 15.0f, 15.0f, tp.pill_active_bg);
    if (running_now) {
        draw_icon_pause(c, {r_pri.x + 21.0f, r_pri.y + ctrl_h * 0.5f}, 11.5f, tp.pill_active_text);
    } else {
        draw_icon_play(c, {r_pri.x + 22.0f, r_pri.y + ctrl_h * 0.5f}, 11.5f, tp.pill_active_text);
    }
    const char* pri_lbl = running_now ? tr_text(lang, "Pause", "Duraklat")
                                      : (paused_mid ? tr_text(lang, "Resume", "Devam")
                                                    : tr_text(lang, "Start", "Başlat"));
    draw_text_vcenter(c, pri_lbl, Rect{r_pri.x + 32.0f, r_pri.y, r_pri.w - 40.0f, ctrl_h},
                      11.2f, FontWeight::Bold, false, tp.pill_active_text, TextAlign::Center);
    add_hit(out_hits, r_pri, is_sw ? HitAction::StopwatchToggle : HitAction::FocusToggle);

    float next_x = r_pri.x + r_pri.w + 8.0f;
    if (!is_sw) {
        if (running_now || paused_mid) {
            Rect r_rst{next_x, ctrl_y, 82.0f, ctrl_h};
            bool hov_rst = (s.hovered_action == HitAction::FocusStop);
            draw_pill_btn(c, r_rst, tr_text(lang, "Reset", "Sıfırla"),
                          hov_rst ? tp.card_hover : tp.pill_bg,
                          hov_rst ? tp.border_strong : tp.border, white, 10.6f, FontWeight::SemiBold);
            add_hit(out_hits, r_rst, HitAction::FocusStop);
            next_x += 90.0f;
        }
        Rect r_add{next_x, ctrl_y, 68.0f, ctrl_h};
        bool hov_add = (s.hovered_action == HitAction::FocusAdd5Min);
        draw_pill_btn(c, r_add, tr_text(lang, "+5 min", "+5 dk"),
                      hov_add ? tp.card_hover : tp.pill_bg,
                      hov_add ? tp.border_strong : tp.border, white, 10.6f, FontWeight::SemiBold);
        add_hit(out_hits, r_add, HitAction::FocusAdd5Min);
        next_x += 76.0f;

        std::string end_meta = std::string(tr_text(lang, "Done at ", "Bitiş ")) + s.focus.done_at_text;
        draw_text_vcenter(c, end_meta, Rect{next_x, ctrl_y, std::max(40.0f, (hero.x + hero.w - 16.0f) - next_x), ctrl_h},
                          10.4f, FontWeight::Medium, true, muted, TextAlign::Right);
    } else {
        if (running_now) {
            Rect r_lap{next_x, ctrl_y, 84.0f, ctrl_h};
            bool hov_lap = (s.hovered_action == HitAction::StopwatchLap);
            draw_pill_btn(c, r_lap, std::string("+ ") + tr_text(lang, "Lap", "Tur"),
                          hov_lap ? tp.card_hover : tp.pill_bg,
                          hov_lap ? tp.border_strong : tp.border, white, 10.6f, FontWeight::SemiBold);
            add_hit(out_hits, r_lap, HitAction::StopwatchLap);
            next_x += 92.0f;
        } else if (paused_mid) {
            Rect r_rst{next_x, ctrl_y, 84.0f, ctrl_h};
            bool hov_rst = (s.hovered_action == HitAction::StopwatchReset);
            draw_pill_btn(c, r_rst, tr_text(lang, "Reset", "Sıfırla"),
                          hov_rst ? tp.card_hover : tp.pill_bg,
                          hov_rst ? tp.border_strong : tp.border, white, 10.6f, FontWeight::SemiBold);
            add_hit(out_hits, r_rst, HitAction::StopwatchReset);
            next_x += 92.0f;
        }
        std::string lap_meta = std::to_string(s.stopwatch.laps.size()) + " " + tr_text(lang, "laps", "tur");
        draw_text_vcenter(c, lap_meta, Rect{next_x, ctrl_y, std::max(40.0f, (hero.x + hero.w - 16.0f) - next_x), ctrl_h},
                          10.4f, FontWeight::Medium, true, muted, TextAlign::Right);
    }

    // Right Companion Panel (clean header without redundant wall-clock time)
    if (!is_sw) {
        draw_text_vcenter(c, tr_text(lang, "Quick Presets", "Hızlı Süreler"),
                          Rect{side.x + 14.0f, side.y + 13.0f, side.w - 28.0f, 18.0f},
                          11.2f, FontWeight::SemiBold, false, white);
        c.draw_line({side.x + 14.0f, side.y + 37.0f}, {side.x + side.w - 14.0f, side.y + 37.0f}, tp.border, 0.9f);

        static constexpr const char* kPresVals[5] = {"5", "15", "25", "45", "60"};
        const float pg = 8.0f;
        const float pw = (side.w - 28.0f - pg * 2.0f) / 3.0f;
        const float avail_h = std::max(84.0f, side.h - 56.0f);
        const float ph = std::min(58.0f, (avail_h - pg) * 0.5f);
        const float py0 = side.y + 38.0f + std::max(8.0f, ((side.h - 46.0f) - (ph * 2.0f + pg)) * 0.5f);

        for (int i = 0; i < 6; ++i) {
            int row = i / 3;
            int col = i % 3;
            Rect tile{side.x + 14.0f + static_cast<float>(col) * (pw + pg),
                      py0 + static_cast<float>(row) * (ph + pg),
                      pw, ph};
            if (i < 5) {
                bool sel = (s.focus.preset_index == i && !running_now);
                bool hov = (s.hovered_action == HitAction::FocusSelectPreset && s.hovered_param == i);
                Color bg = sel ? tp.pill_active_bg : (hov ? tp.card_hover : tp.input_bg);
                Color brd = sel ? tp.pill_active_bg : (hov ? tp.border_strong : tp.border);
                Color tc = sel ? tp.pill_active_text : white;
                Color sc = sel ? tp.pill_active_text.with_alpha(0.75f) : muted;
                c.fill_rounded_rect(tile, 11.0f, 11.0f, 11.0f, 11.0f, bg);
                c.stroke_rounded_rect(tile, 11.0f, 11.0f, 11.0f, 11.0f, brd, 1.0f);
                draw_text_vcenter(c, kPresVals[i], Rect{tile.x, tile.y + (ph - 36.0f) * 0.5f, tile.w, 22.0f},
                                  16.5f, FontWeight::Bold, true, tc, TextAlign::Center);
                draw_text_vcenter(c, tr_text(lang, "min", "dk"), Rect{tile.x, tile.y + (ph - 36.0f) * 0.5f + 22.0f, tile.w, 14.0f},
                                  9.2f, FontWeight::Medium, false, sc, TextAlign::Center);
                add_hit(out_hits, tile, HitAction::FocusSelectPreset, i);
            } else {
                bool hov = (s.hovered_action == HitAction::FocusAdd5Min);
                c.fill_rounded_rect(tile, 11.0f, 11.0f, 11.0f, 11.0f, hov ? tp.card_hover : tp.pill_bg);
                c.stroke_rounded_rect(tile, 11.0f, 11.0f, 11.0f, 11.0f, hov ? tp.border_strong : tp.border, 1.0f);
                draw_text_vcenter(c, "+5", Rect{tile.x, tile.y + (ph - 36.0f) * 0.5f, tile.w, 22.0f},
                                  16.0f, FontWeight::Bold, true, white, TextAlign::Center);
                draw_text_vcenter(c, tr_text(lang, "min", "dk"), Rect{tile.x, tile.y + (ph - 36.0f) * 0.5f + 22.0f, tile.w, 14.0f},
                                  9.2f, FontWeight::Medium, false, muted, TextAlign::Center);
                add_hit(out_hits, tile, HitAction::FocusAdd5Min);
            }
        }
    } else {
        draw_text_vcenter(c, tr_text(lang, "Lap Splits", "Tur Geçmişi"),
                          Rect{side.x + 14.0f, side.y + 13.0f, side.w - 86.0f, 18.0f},
                          11.2f, FontWeight::SemiBold, false, white);
        std::string cnt_str = std::to_string(s.stopwatch.laps.size()) + " " + tr_text(lang, "laps", "tur");
        draw_text_vcenter(c, cnt_str,
                          Rect{side.x + side.w - 76.0f, side.y + 13.0f, 62.0f, 18.0f},
                          10.0f, FontWeight::Medium, true, dim, TextAlign::Right);
        c.draw_line({side.x + 14.0f, side.y + 37.0f}, {side.x + side.w - 14.0f, side.y + 37.0f}, tp.border, 0.9f);

        if (s.stopwatch.laps.empty()) {
            Point ic{side.x + side.w * 0.5f, side.y + 88.0f};
            c.fill_circle(ic, 20.0f, tp.input_bg);
            c.stroke_circle(ic, 20.0f, tp.border, 1.0f);
            draw_nav_icon(c, ExpandedTab::Clock, ic, 17.0f, muted);
            draw_text_vcenter(c, tr_text(lang, "No laps recorded", "Henüz tur kaydedilmedi"),
                              Rect{side.x + 14.0f, side.y + 116.0f, side.w - 28.0f, 18.0f},
                              11.2f, FontWeight::SemiBold, false, white, TextAlign::Center);
            draw_text_vcenter(c, tr_text(lang, "Press + Lap while running", "Çalışırken + Tur ile kaydedin"),
                              Rect{side.x + 14.0f, side.y + 136.0f, side.w - 28.0f, 16.0f},
                              9.8f, FontWeight::Regular, false, muted, TextAlign::Center);
        } else {
            int max_l = std::min(5, static_cast<int>(s.stopwatch.laps.size()));
            int total_l = static_cast<int>(s.stopwatch.laps.size());
            const float row_h = 24.0f;
            const float row_gap = 4.0f;
            float ry = side.y + 45.0f;
            for (int i = 0; i < max_l; ++i) {
                Rect rr{side.x + 12.0f, ry + static_cast<float>(i) * (row_h + row_gap), side.w - 24.0f, row_h};
                c.fill_rounded_rect(rr, 7.0f, 7.0f, 7.0f, 7.0f, (i == 0) ? tp.card_hover : tp.input_bg);
                if (i == 0) {
                    c.stroke_rounded_rect(rr, 7.0f, 7.0f, 7.0f, 7.0f, tp.border_strong, 0.8f);
                }
                char lbuf[20];
                std::snprintf(lbuf, sizeof(lbuf), "#%d", total_l - i);
                draw_text_vcenter(c, lbuf, Rect{rr.x + 9.0f, rr.y, 32.0f, rr.h},
                                  10.2f, FontWeight::Bold, true, (i == 0) ? tp.hi : muted);
                double prev_t = (i + 1 < total_l) ? s.stopwatch.laps[i + 1] : 0.0;
                double delta_t = std::max(0.0, s.stopwatch.laps[i] - prev_t);
                draw_text_vcenter(c, std::string("+") + format_stopwatch(delta_t),
                                  Rect{rr.x + 42.0f, rr.y, 76.0f, rr.h},
                                  9.8f, FontWeight::Regular, true, muted, TextAlign::Center);
                draw_text_vcenter(c, format_stopwatch(s.stopwatch.laps[i]),
                                  Rect{rr.x + rr.w - 86.0f, rr.y, 77.0f, rr.h},
                                  10.6f, FontWeight::SemiBold, true, white, TextAlign::Right);
            }
        }
    }
}

void draw_tab_clips(Canvas& c, const AppState& s, Rect content, std::vector<HitRegion>* out_hits) {
    Language lang = s.settings.language;
    ThemePalette tp = resolve_glass_palette();
    Color white = tp.text;
    Color muted = tp.muted;

    std::string cnt = std::to_string(s.clips.size()) + " " + tr_text(lang, "items", "öğe");
    draw_text_vcenter(c, cnt, Rect{content.x, content.y, 120.0f, 20.0f}, 11.5f, FontWeight::Medium, false, muted);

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
        draw_glass_card(c, empty_r, 15.0f, false, false);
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
        draw_glass_card(c, rc, 14.0f, false, false);

        const char* kind_lbl = "TEXT";
        if (item.kind == ClipKind::Code) kind_lbl = "CODE";
        else if (item.kind == ClipKind::Colour) kind_lbl = "COLOUR";
        else if (item.kind == ClipKind::Link) kind_lbl = "LINK";
        draw_text_vcenter(c, kind_lbl, Rect{rc.x + 12.0f, rc.y + 11.0f, 56.0f, 14.0f}, 9.0f, FontWeight::Bold, false, tp.mid);
        draw_text_vcenter(c, format_age_short(item.created_epoch), Rect{rc.x + 68.0f, rc.y + 11.0f, rc.w - 80.0f, 14.0f},
                          9.5f, FontWeight::Regular, false, muted, TextAlign::Right);

        if (item.kind == ClipKind::Colour) {
            Rect sw{rc.x + 10.0f, rc.y + 32.0f, rc.w - 20.0f, rc.h - 60.0f};
            c.fill_rounded_rect(sw, 9, 9, 9, 9, item.swatch_color);
            draw_text_vcenter(c, item.text, Rect{rc.x + 10.0f, rc.y + rc.h - 24.0f, rc.w - 20.0f, 16.0f},
                              10.5f, FontWeight::Medium, true, white);
        } else {
            Rect tb{rc.x + 12.0f, rc.y + 32.0f, rc.w - 24.0f, rc.h - 42.0f};
            c.draw_text(item.text, tb, item.kind == ClipKind::Code ? 10.5f : 12.5f,
                        item.kind == ClipKind::Code ? FontWeight::Regular : FontWeight::Medium,
                        item.kind == ClipKind::Code, white, TextAlign::Left, true);
        }
        add_hit(out_hits, rc, HitAction::CopyClip, idx);
    }
}

void draw_tab_tray(Canvas& c, const AppState& s, Rect content, std::vector<HitRegion>* out_hits) {
    Language lang = s.settings.language;
    ThemePalette tp = resolve_glass_palette();
    Color white = tp.text;
    Color muted = tp.muted;

    if (!s.tray.has_file) {
        draw_text_vcenter(c, tr_text(lang, "Share File", "Dosya Gönder"),
                          Rect{content.x, content.y, 200.0f, 22.0f}, 13.0f, FontWeight::SemiBold, false, white);
        draw_text_vcenter(c, tr_text(lang, "Wi-Fi QR · Email", "Wi-Fi QR · E-posta"),
                          Rect{content.x + content.w - 220.0f, content.y, 220.0f, 22.0f},
                          11.0f, FontWeight::Regular, false, muted, TextAlign::Right);

        Rect drop_card{content.x, content.y + 28.0f, content.w, content.h - 32.0f};
        bool hi = s.file_drag_active || s.drop_flash_ttl > 0.0;
        draw_glass_card(c, drop_card, 16.0f, hi, hi);

        draw_text_vcenter(c, tr_text(lang, "Drop a file onto Piko to send it",
                                     "Göndermek için bir dosyayı Piko'ya sürükleyin"),
                          Rect{drop_card.x + 20.0f, drop_card.y + 28.0f, drop_card.w - 40.0f, 22.0f},
                          14.5f, FontWeight::SemiBold, false, hi ? tp.hi : white, TextAlign::Center);
        draw_text_vcenter(c, tr_text(lang, "Share via Wi-Fi QR (same or different network) or Email attachment.",
                                     "Wi-Fi QR (aynı veya farklı ağ) ya da E-posta eki olarak gönderin."),
                          Rect{drop_card.x + 24.0f, drop_card.y + 56.0f, drop_card.w - 48.0f, 18.0f},
                          11.0f, FontWeight::Regular, false, muted, TextAlign::Center);

        if (!s.tray.qr_error.empty()) {
            draw_text_vcenter(c, s.tray.qr_error,
                              Rect{drop_card.x + 24.0f, drop_card.y + 78.0f, drop_card.w - 48.0f, 16.0f},
                              10.0f, FontWeight::Medium, false, tp.mid, TextAlign::Center);
        }

        Rect r_pick{drop_card.x + (drop_card.w - 152.0f) * 0.5f, drop_card.y + drop_card.h - 46.0f, 152.0f, 30.0f};
        draw_pill_btn(c, r_pick, tr_text(lang, "+ Pick File", "+ Dosya Seç"),
                      tp.pill_active_bg, Color{0, 0, 0, 0}, tp.pill_active_text, 11.5f);
        add_hit(out_hits, r_pick, HitAction::TrayPickFile);
        return;
    }

    // Header bar with active file info & 2-mode switch (Wi-Fi QR | Email)
    Rect fbadge{content.x, content.y + 1.0f, 36.0f, 24.0f};
    c.fill_rounded_rect(fbadge, 7, 7, 7, 7, tp.pill_bg);
    c.stroke_rounded_rect(fbadge, 7, 7, 7, 7, tp.border_strong, 1.0f);
    draw_text_vcenter(c, s.tray.ext, fbadge, 8.5f, FontWeight::Bold, true, white, TextAlign::Center);

    std::string fmeta = s.tray.file_name + "  ·  " + format_size_short(s.tray.size_bytes);
    draw_text_vcenter(c, fmeta, Rect{content.x + 44.0f, content.y + 1.0f, std::max(80.0f, content.w - 294.0f), 24.0f},
                      11.8f, FontWeight::SemiBold, false, white);

    bool is_qr = (s.tray.mode == TrayShareMode::QrPhone);
    bool is_em = (s.tray.mode == TrayShareMode::Email);

    Rect r_mqr{content.x + content.w - 242.0f, content.y + 1.0f, 86.0f, 24.0f};
    draw_pill_btn(c, r_mqr, tr_text(lang, "Wi-Fi QR", "Wi-Fi QR"),
                  is_qr ? tp.pill_active_bg : tp.pill_bg,
                  is_qr ? Color{0, 0, 0, 0} : tp.border,
                  is_qr ? tp.pill_active_text : white, 10.2f);
    add_hit(out_hits, r_mqr, HitAction::TraySetMode, 0);

    Rect r_mem{content.x + content.w - 150.0f, content.y + 1.0f, 72.0f, 24.0f};
    draw_pill_btn(c, r_mem, tr_text(lang, "Email", "E-posta"),
                  is_em ? tp.pill_active_bg : tp.pill_bg,
                  is_em ? Color{0, 0, 0, 0} : tp.border,
                  is_em ? tp.pill_active_text : white, 10.2f);
    add_hit(out_hits, r_mem, HitAction::TraySetMode, 1);

    Rect r_chg{content.x + content.w - 72.0f, content.y + 1.0f, 42.0f, 24.0f};
    draw_pill_btn(c, r_chg, "...", tp.pill_bg, tp.border, muted, 11.0f);
    add_hit(out_hits, r_chg, HitAction::TrayPickFile);

    Rect r_clr{content.x + content.w - 24.0f, content.y + 1.0f, 24.0f, 24.0f};
    draw_pill_btn(c, r_clr, "×", tp.pill_bg, tp.border, muted, 12.0f);
    add_hit(out_hits, r_clr, HitAction::ClearTray);

    Rect body{content.x, content.y + 32.0f, content.w, content.h - 34.0f};

    if (is_qr) {
        float qr_card_sz = std::min(148.0f, body.h);
        Rect qr_card{body.x, body.y + (body.h - qr_card_sz) * 0.5f, qr_card_sz, qr_card_sz};
        c.fill_rounded_rect(qr_card, 14, 14, 14, 14, Color::rgba(255, 255, 255));
        c.stroke_rounded_rect(qr_card, 14, 14, 14, 14, tp.border_strong, 1.0f);

        if (s.tray.qr_uploading) {
            draw_bouncing_dots(c, {qr_card.x + qr_card.w * 0.5f, qr_card.y + qr_card.h * 0.44f},
                               3.2f, 8.0f, s.elapsed_anim_sec, Color::rgba(24, 24, 28));
            draw_text_vcenter(c, tr_text(lang, "Uploading...", "Yükleniyor..."),
                              Rect{qr_card.x + 8.0f, qr_card.y + qr_card.h * 0.56f, qr_card.w - 16.0f, 18.0f},
                              10.2f, FontWeight::SemiBold, false, Color::rgba(56, 56, 62), TextAlign::Center);
        } else if (s.tray.qr_active && s.tray.qr_size > 0 &&
            s.tray.qr_modules.size() == static_cast<size_t>(s.tray.qr_size * s.tray.qr_size)) {
            float pad = 10.0f;
            float avail = qr_card_sz - pad * 2.0f;
            float cell = avail / static_cast<float>(s.tray.qr_size);
            Color dark_mod = Color::rgba(10, 10, 12);
            for (int y = 0; y < s.tray.qr_size; ++y) {
                for (int x = 0; x < s.tray.qr_size; ++x) {
                    if (s.tray.qr_modules[static_cast<size_t>(y * s.tray.qr_size + x)] != 0) {
                        Rect mr{
                            qr_card.x + pad + static_cast<float>(x) * cell,
                            qr_card.y + pad + static_cast<float>(y) * cell,
                            cell + 0.35f,
                            cell + 0.35f
                        };
                        c.fill_rounded_rect(mr, 0, 0, 0, 0, dark_mod);
                    }
                }
            }
        } else {
            draw_text_vcenter(c, s.tray.qr_uploading
                                     ? "..."
                                     : (s.tray.qr_internet_mode
                                            ? tr_text(lang, "Confirm", "Onay")
                                            : (s.tray.qr_active ? "..." : tr_text(lang, "Paused", "Durduruldu"))),
                              qr_card, 11.5f, FontWeight::SemiBold, false, Color::rgba(56, 56, 62), TextAlign::Center);
        }

        float ix = qr_card.x + qr_card.w + 14.0f;
        Rect info{ix, body.y, body.x + body.w - ix, body.h};
        draw_glass_card(c, info, 15.0f, false, s.tray.qr_active);

        // Network mode sub-toggle: Same Network (Fast) vs Different Network (Slow)
        Rect net_seg{info.x + 14.0f, info.y + 11.0f, info.w - 28.0f, 25.0f};
        c.fill_rounded_rect(net_seg, 12.5f, 12.5f, 12.5f, 12.5f, tp.input_bg);
        c.stroke_rounded_rect(net_seg, 12.5f, 12.5f, 12.5f, 12.5f, tp.border, 1.0f);
        float half_n = (net_seg.w - 6.0f) * 0.5f;
        Rect r_lan{net_seg.x + 2.0f, net_seg.y + 2.0f, half_n, net_seg.h - 4.0f};
        Rect r_net{net_seg.x + 4.0f + half_n, net_seg.y + 2.0f, half_n, net_seg.h - 4.0f};
        if (!s.tray.qr_internet_mode) {
            c.fill_rounded_rect(r_lan, 10.5f, 10.5f, 10.5f, 10.5f, tp.pill_active_bg);
        } else {
            c.fill_rounded_rect(r_net, 10.5f, 10.5f, 10.5f, 10.5f, tp.pill_active_bg);
        }
        draw_text_vcenter(c, tr_text(lang, "Same Network (Fast)", "Aynı Ağ (Hızlı)"), r_lan,
                          9.8f, FontWeight::SemiBold, false,
                          !s.tray.qr_internet_mode ? tp.pill_active_text : muted, TextAlign::Center);
        draw_text_vcenter(c, tr_text(lang, "Different Network (Slow)", "Farklı Ağ (Yavaş)"), r_net,
                          9.8f, FontWeight::SemiBold, false,
                          s.tray.qr_internet_mode ? tp.pill_active_text : muted, TextAlign::Center);
        add_hit(out_hits, r_lan, HitAction::TraySetQrNetworkMode, 0);
        add_hit(out_hits, r_net, HitAction::TraySetQrNetworkMode, 1);

        draw_text_vcenter(c, s.tray.qr_internet_mode
                                 ? tr_text(lang, "Public 3rd-party host (1h, unencrypted) · Avoid private files.",
                                           "Herkese açık 3. parti sunucu (1 saat, şifresiz) · Gizli dosya atmayın.")
                                 : tr_text(lang, "Private local transfer · Keep both devices on the same Wi-Fi.",
                                           "Yerel güvenli aktarım · İki cihaz aynı Wi-Fi ağında olmalıdır."),
                          Rect{info.x + 14.0f, info.y + 41.0f, info.w - 28.0f, 16.0f},
                          9.6f, FontWeight::Medium, false, s.tray.qr_internet_mode ? white : muted);

        if (!s.tray.qr_url.empty()) {
            Rect r_url{info.x + 14.0f, info.y + 62.0f, info.w - 28.0f, 26.0f};
            c.fill_rounded_rect(r_url, 8, 8, 8, 8, tp.input_bg);
            c.stroke_rounded_rect(r_url, 8, 8, 8, 8, tp.border, 1.0f);
            draw_text_vcenter(c, s.tray.qr_url, r_url.inset(10.0f, 0.0f), 9.8f, FontWeight::Medium, true, white);
            add_hit(out_hits, r_url, HitAction::TrayCopyQrUrl);
        }

        if (!s.tray.qr_error.empty()) {
            draw_text_vcenter(c, s.tray.qr_error, Rect{info.x + 14.0f, info.y + 92.0f, info.w - 28.0f, 16.0f},
                              9.8f, FontWeight::Medium, false, tp.mid);
        }

        float by = info.y + info.h - 36.0f;
        c.fill_circle({info.x + 20.0f, by + 13.0f}, 3.5f, (s.tray.qr_active || s.tray.qr_uploading) ? tp.hi : tp.soft);
        std::string st_txt;
        if (s.tray.qr_uploading) {
            st_txt = tr_text(lang, "Uploading temporary link...", "Geçici link oluşturuluyor...");
        } else if (s.tray.qr_internet_mode) {
            st_txt = s.tray.qr_active ? tr_text(lang, "Public 3rd-party QR (1h)", "Herkese açık QR (1 saat)")
                                      : tr_text(lang, "Uploads to public temp host", "3. parti sunucuya yükler");
        } else {
            st_txt = s.tray.qr_active
                         ? (tr_text(lang, "Sharing active", "Paylaşım aktif") +
                            (s.tray.qr_downloads > 0
                                 ? (" · " + std::to_string(s.tray.qr_downloads) + "× " + tr_text(lang, "downloaded", "indirildi"))
                                 : ""))
                         : tr_text(lang, "Sharing paused", "Paylaşım durduruldu");
        }
        draw_text_vcenter(c, st_txt, Rect{info.x + 30.0f, by, std::max(60.0f, info.w - 216.0f), 26.0f},
                          10.2f, FontWeight::Medium, false, s.tray.qr_active ? white : muted);

        if (!s.tray.qr_url.empty()) {
            Rect r_cp{info.x + info.w - 180.0f, by, 82.0f, 26.0f};
            draw_pill_btn(c, r_cp, tr_text(lang, "Copy URL", "Link Kopyala"), tp.pill_bg, tp.border, white, 9.8f);
            add_hit(out_hits, r_cp, HitAction::TrayCopyQrUrl);
        }
        Rect r_tog{info.x + info.w - 92.0f, by, 78.0f, 26.0f};
        std::string tog_lbl = s.tray.qr_internet_mode
                                  ? (s.tray.qr_active ? tr_text(lang, "Refresh", "Yenile") : tr_text(lang, "Upload", "Yükle"))
                                  : (s.tray.qr_active ? tr_text(lang, "Stop", "Durdur") : tr_text(lang, "Start", "Başlat"));
        bool act_style = !s.tray.qr_active;
        draw_pill_btn(c, r_tog, tog_lbl,
                      act_style ? tp.pill_active_bg : tp.pill_bg,
                      act_style ? Color{0, 0, 0, 0} : tp.border,
                      act_style ? tp.pill_active_text : white, 10.2f);
        add_hit(out_hits, r_tog, HitAction::TrayToggleQr);
    } else {
        Rect ecard = body;
        draw_glass_card(c, ecard, 15.0f, false, false);

        draw_text_vcenter(c, tr_text(lang, "Send file as an email attachment", "Dosyayı e-posta eki olarak gönder"),
                          Rect{ecard.x + 16.0f, ecard.y + 14.0f, ecard.w - 180.0f, 20.0f},
                          13.0f, FontWeight::SemiBold, false, white);

        if (s.settings.gmail_email.empty() || s.settings.gmail_app_password.empty()) {
            Rect r_cfg{ecard.x + ecard.w - 164.0f, ecard.y + 12.0f, 148.0f, 24.0f};
            draw_pill_btn(c, r_cfg, tr_text(lang, "Setup Gmail →", "Gmail Bağla →"),
                          tp.pill_bg, tp.border_strong, white, 10.0f);
            add_hit(out_hits, r_cfg, HitAction::OpenGmailSettings);
        } else {
            draw_text_vcenter(c, tr_text(lang, "From: ", "Gönderen: ") + s.settings.gmail_email,
                              Rect{ecard.x + ecard.w - 250.0f, ecard.y + 14.0f, 234.0f, 20.0f},
                              10.0f, FontWeight::Regular, false, muted, TextAlign::Right);
        }

        draw_text_vcenter(c, tr_text(lang, "To:", "Alıcı:"),
                          Rect{ecard.x + 16.0f, ecard.y + 50.0f, 52.0f, 28.0f}, 11.5f, FontWeight::Medium, false, muted);

        Color sel_fill = tp.text.with_alpha(0.20f);
        Rect r_to{ecard.x + 70.0f, ecard.y + 50.0f, ecard.w - 86.0f, 28.0f};
        c.fill_rounded_rect(r_to, 9, 9, 9, 9,
                            (s.focused_text_field == 10 && s.text_select_all) ? sel_fill : tp.input_bg);
        c.stroke_rounded_rect(r_to, 9, 9, 9, 9,
                              s.focused_text_field == 10 ? tp.border_strong : tp.border, 1.0f);
        std::string to_disp = s.tray.email_to.empty()
                                  ? tr_text(lang, "recipient@example.com", "alici@ornek.com")
                                  : (s.tray.email_to + (s.focused_text_field == 10 ? "|" : ""));
        draw_text_vcenter(c, to_disp, r_to.inset(10.0f, 0.0f), 11.0f, FontWeight::Regular, false,
                          s.tray.email_to.empty() ? muted : white);
        add_hit(out_hits, r_to, HitAction::TrayEditEmailTo);

        float by = ecard.y + ecard.h - 42.0f;
        Rect r_send{ecard.x + ecard.w - 146.0f, by, 130.0f, 28.0f};
        draw_pill_btn(c, r_send,
                      s.tray.email_sending ? tr_text(lang, "Sending...", "Gönderiliyor...")
                                           : tr_text(lang, "Send Email", "E-posta Gönder"),
                      tp.pill_active_bg, Color{0, 0, 0, 0}, tp.pill_active_text, 11.0f);
        if (!s.tray.email_sending) {
            add_hit(out_hits, r_send, HitAction::TraySendEmail);
        }

        if (!s.tray.email_status.empty()) {
            Color stc = (s.tray.email_sending || s.tray.email_sent_ok) ? white : tp.mid;
            draw_text_vcenter(c, s.tray.email_status,
                              Rect{ecard.x + 16.0f, by, ecard.w - 174.0f, 28.0f},
                              10.5f, FontWeight::Medium, false, stc);
        } else {
            draw_text_vcenter(c, tr_text(lang, "Attachment: ", "Ek: ") + s.tray.file_name,
                              Rect{ecard.x + 16.0f, by, ecard.w - 174.0f, 28.0f},
                              10.5f, FontWeight::Regular, false, muted);
        }
    }
}

void draw_tab_calendar(Canvas& c, const AppState& s, Rect content, std::vector<HitRegion>* out_hits) {
    Language lang = s.settings.language;
    ThemePalette tp = resolve_glass_palette();
    Color white = tp.text;
    Color muted = tp.muted;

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
        if (sel) c.fill_circle({rd.x + 14.0f, rd.y + 10.0f}, 10.0f, tp.pill_active_bg);
        draw_text_vcenter(c, std::to_string(day_num), rd, 11.0f, sel ? FontWeight::Bold : FontWeight::SemiBold, true,
                          sel ? tp.pill_active_text : white, TextAlign::Center);
        add_hit(out_hits, Rect{dx, content.y, 28.0f, 32.0f}, HitAction::SelectCalendarDay, day_num);
    }

    Rect r_wr{content.x + 264.0f, content.y, 16.0f, 26.0f};
    draw_text_vcenter(c, ">", r_wr, 12.0f, FontWeight::Bold, false, muted, TextAlign::Center);
    add_hit(out_hits, r_wr, HitAction::ShiftCalendarWeek, 7);

    Rect r_seg{content.x + content.w - 134.0f, content.y + 2.0f, 102.0f, 24.0f};
    c.fill_rounded_rect(r_seg, 12, 12, 12, 12, tp.input_bg);
    c.stroke_rounded_rect(r_seg, 12, 12, 12, 12, tp.border, 1.0f);
    Rect r_day{r_seg.x + 2.0f, r_seg.y + 2.0f, 48.0f, 20.0f};
    Rect r_mon{r_seg.x + 52.0f, r_seg.y + 2.0f, 48.0f, 20.0f};
    if (!s.calendar_month_view) c.fill_rounded_rect(r_day, 10, 10, 10, 10, tp.nav_active_bg);
    else c.fill_rounded_rect(r_mon, 10, 10, 10, 10, tp.nav_active_bg);
    draw_text_vcenter(c, tr_text(lang, "Day", "Gün"), r_day, 10.5f, FontWeight::SemiBold, false,
                      !s.calendar_month_view ? tp.pill_active_text : muted, TextAlign::Center);
    draw_text_vcenter(c, tr_text(lang, "Month", "Ay"), r_mon, 10.5f, FontWeight::SemiBold, false,
                      s.calendar_month_view ? tp.pill_active_text : muted, TextAlign::Center);
    add_hit(out_hits, r_day, HitAction::ToggleCalendarView, 0);
    add_hit(out_hits, r_mon, HitAction::ToggleCalendarView, 1);

    Rect r_plus{content.x + content.w - 24.0f, content.y + 2.0f, 24.0f, 24.0f};
    c.fill_circle({r_plus.x + 12.0f, r_plus.y + 12.0f}, 12.0f, tp.pill_bg);
    c.stroke_circle({r_plus.x + 12.0f, r_plus.y + 12.0f}, 12.0f, tp.border, 1.0f);
    draw_icon_plus(c, {r_plus.x + 12.0f, r_plus.y + 12.0f}, 11.0f, white);
    add_hit(out_hits, r_plus, HitAction::ToggleAddEvent);

    if (s.calendar_adding_event) {
        Rect r_bar{content.x, content.y + 38.0f, content.w, 34.0f};
        draw_glass_card(c, r_bar, 12.0f, false, false);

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

    Rect left_ev{content.x, content.y + 38.0f, 180.0f, content.h - 40.0f};
    draw_glass_card(c, left_ev, 14.0f, false, false);

    const CalendarEvent* next_ev = nullptr;
    for (const auto& ev : s.events) {
        if (ev.day_of_month == s.selected_day) {
            if (!next_ev || ev.start_min < next_ev->start_min) next_ev = &ev;
        }
    }

    if (next_ev) {
        c.fill_circle({left_ev.x + 20.0f, left_ev.y + 22.0f}, 8.5f, tp.pill_bg);
        c.stroke_circle({left_ev.x + 20.0f, left_ev.y + 22.0f}, 8.5f, tp.border_strong, 1.0f);
        c.fill_circle({left_ev.x + 20.0f, left_ev.y + 22.0f}, 3.0f, tp.hi);
        draw_text_vcenter(c, tr_text(lang, "Starts in", "Başlangıç"), Rect{left_ev.x + 34.0f, left_ev.y + 10.0f, 110.0f, 12.0f},
                          9.5f, FontWeight::Regular, false, muted);
        int diff_m = std::max(0, next_ev->start_min - s.current_minute_of_day);
        std::string cd = (diff_m >= 60)
                             ? (std::to_string(diff_m / 60) + "h " + std::to_string(diff_m % 60) + "m")
                             : format_mmss(diff_m * 60);
        draw_text_vcenter(c, cd, Rect{left_ev.x + 34.0f, left_ev.y + 22.0f, 110.0f, 16.0f},
                          13.5f, FontWeight::Bold, false, white);
        draw_text_vcenter(c, next_ev->title, Rect{left_ev.x + 12.0f, left_ev.y + 46.0f, left_ev.w - 24.0f, 18.0f},
                          12.5f, FontWeight::SemiBold, false, white);
        draw_text_vcenter(c, format_hhmm(next_ev->start_min) + " - " + format_hhmm(next_ev->end_min),
                          Rect{left_ev.x + 12.0f, left_ev.y + 66.0f, left_ev.w - 24.0f, 14.0f}, 10.0f, FontWeight::Regular, true, muted);
        Rect r_join{left_ev.x + 12.0f, left_ev.y + left_ev.h - 32.0f, 68.0f, 22.0f};
        draw_pill_btn(c, r_join, tr_text(lang, "Join", "Katıl"), tp.pill_active_bg, Color{0, 0, 0, 0}, tp.pill_active_text, 10.5f);
        add_hit(out_hits, r_join, HitAction::JoinCalendarEvent);
    } else {
        draw_text_vcenter(c, tr_text(lang, "No events", "Etkinlik yok"), Rect{left_ev.x + 12.0f, left_ev.y + 44.0f, left_ev.w - 24.0f, 18.0f},
                          12.0f, FontWeight::SemiBold, false, muted, TextAlign::Center);
    }

    Rect right_cal{left_ev.x + left_ev.w + 10.0f, left_ev.y, content.w - left_ev.w - 10.0f, left_ev.h};
    draw_glass_card(c, right_cal, 14.0f, false, false);

    if (s.calendar_month_view) {
        for (int d = 1; d <= 31; ++d) {
            int col = (d - 1) % 7;
            int row = (d - 1) / 7;
            float cx = right_cal.x + 22.0f + static_cast<float>(col) * ((right_cal.w - 44.0f) / 6.0f);
            float cy = right_cal.y + 20.0f + static_cast<float>(row) * 20.0f;
            if (d == s.selected_day) c.fill_circle({cx, cy}, 8.5f, tp.pill_active_bg);
            draw_text_vcenter(c, std::to_string(d), Rect{cx - 12.0f, cy - 8.0f, 24.0f, 16.0f},
                              10.0f, d == s.selected_day ? FontWeight::Bold : FontWeight::Regular, true,
                              d == s.selected_day ? tp.pill_active_text : white, TextAlign::Center);
            add_hit(out_hits, Rect{cx - 14.0f, cy - 9.0f, 28.0f, 18.0f}, HitAction::SelectCalendarDay, d);
        }
        return;
    }

    int start_hr = std::max(0, std::min(20, (s.current_minute_of_day / 60) - 1));
    float mins_since_start = static_cast<float>(std::max(0, std::min(180, s.current_minute_of_day - start_hr * 60)));
    float now_y = right_cal.y + 16.0f + (mins_since_start / 60.0f) * 26.0f;

    for (int i = 0; i < 4; ++i) {
        float ry = right_cal.y + 16.0f + static_cast<float>(i) * 26.0f;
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
        float ey = right_cal.y + 16.0f + (ev_mins / 60.0f) * 26.0f;
        if (ey > right_cal.y + right_cal.h - 22.0f) ey = right_cal.y + right_cal.h - 22.0f;
        Rect eb{right_cal.x + 56.0f, ey, right_cal.w - 70.0f, 20.0f};
        c.fill_rounded_rect(eb, 6, 6, 6, 6, tp.card_alt);
        c.fill_rounded_rect(Rect{eb.x, eb.y + 2.0f, 3.0f, eb.h - 4.0f}, 1.5f, 1.5f, 1.5f, 1.5f,
                            (ev.color_index == 1) ? tp.mid : tp.hi);
        draw_text_vcenter(c, ev.title + " · " + format_hhmm(ev.start_min),
                          Rect{eb.x + 10.0f, eb.y, eb.w - 16.0f, eb.h}, 10.5f, FontWeight::SemiBold, false, white);
    }

    c.fill_rounded_rect(Rect{right_cal.x + 8.0f, now_y - 7.0f, 40.0f, 14.0f}, 7, 7, 7, 7, tp.pill_active_bg);
    draw_text_vcenter(c, s.clock_text, Rect{right_cal.x + 8.0f, now_y - 7.0f, 40.0f, 14.0f},
                      8.5f, FontWeight::Bold, true, tp.pill_active_text, TextAlign::Center);
    c.draw_line({right_cal.x + 52.0f, now_y}, {right_cal.x + right_cal.w - 10.0f, now_y}, tp.hi, 1.2f);
}

void draw_tab_mail(Canvas& c, const AppState& s, Rect content, std::vector<HitRegion>* out_hits, DrawMetrics* out_metrics) {
    if (out_metrics) out_metrics->mail_max_scroll = 0.0f;
    Language lang = s.settings.language;
    ThemePalette tp = resolve_glass_palette();
    Color white = tp.text;
    Color muted = tp.muted;
    Color dim = tp.dim;

    std::string acct = s.mail.configured
                           ? s.mail.account_email
                           : tr_text(lang, "Not connected", "Bağlı değil");
    draw_text_vcenter(c, acct, Rect{content.x, content.y, 196.0f, 20.0f}, 11.0f, FontWeight::Medium, false, muted);

    if (s.mail.configured && s.mail.connected && s.is_online) {
        std::string tod_s = std::string(tr_text(lang, "Today: ", "Bugün: ")) + std::to_string(s.mail.today_unread);
        bool has_new = (s.mail.today_unread > 0);
        Rect r_tod{content.x + 206.0f, content.y - 1.0f, 88.0f, 22.0f};
        draw_pill_btn(c, r_tod, tod_s,
                      has_new ? tp.pill_active_bg : tp.pill_bg,
                      has_new ? Color{0, 0, 0, 0} : tp.border,
                      has_new ? tp.pill_active_text : muted, 10.0f, FontWeight::SemiBold);
        add_hit(out_hits, r_tod, HitAction::OpenMailFilter, 1);

        std::string un_s = std::string(tr_text(lang, "Unread: ", "Okunmamış: ")) +
                           format_compact_count(s.mail.unread_count, lang);
        Rect r_unr{content.x + 300.0f, content.y - 1.0f, 118.0f, 22.0f};
        draw_pill_btn(c, r_unr, un_s, tp.pill_bg, tp.border, white, 10.0f, FontWeight::Medium);
        add_hit(out_hits, r_unr, HitAction::OpenMailFilter, 0);
    }

    Rect r_open{content.x + content.w - 94.0f, content.y, 94.0f, 20.0f};
    draw_text_vcenter(c, tr_text(lang, "Open Gmail ↗", "Gmail Aç ↗"), r_open, 11.0f, FontWeight::Medium, false, muted, TextAlign::Right);
    add_hit(out_hits, r_open, HitAction::OpenMailUrl);

    if (!s.is_online) {
        draw_offline_panel(c, Rect{content.x, content.y + 28.0f, content.w, content.h - 28.0f}, lang);
        return;
    }

    if (!s.mail.configured) {
        Rect box{content.x, content.y + 28.0f, content.w, content.h - 64.0f};
        draw_glass_card(c, box, 15.0f, false, false);
        draw_eye_disc(c, {box.x + 44.0f, box.y + box.h * 0.5f}, 42.0f, MascotMood::Idle, false,
                      {s.eye_x_spring.value, s.eye_y_spring.value}, s.elapsed_anim_sec, true);
        draw_text_vcenter(c, tr_text(lang, "Connect Gmail locally for unread counts",
                                     "Okunmamış sayılar için Gmail'i yerelde bağlayın"),
                          Rect{box.x + 78.0f, box.y + box.h * 0.5f - 22.0f, box.w - 226.0f, 20.0f}, 12.5f, FontWeight::SemiBold, false, white);
        draw_text_vcenter(c, tr_text(lang, "Connects locally with a 16-char Google App Password.",
                                     "16 haneli Google Uygulama Şifresi ile yerelde bağlanır."),
                          Rect{box.x + 78.0f, box.y + box.h * 0.5f + 2.0f, box.w - 226.0f, 18.0f}, 10.5f, FontWeight::Regular, false, muted);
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
        draw_glass_card(c, area, 15.0f, false, false);
        if (s.mail.loading) {
            draw_bouncing_dots(c, {area.x + area.w * 0.5f, area.y + area.h * 0.42f}, 3.2f, 8.0f, s.elapsed_anim_sec, tp.hi);
            draw_text_vcenter(c, tr_text(lang, "Syncing latest messages...", "Son postalar alınıyor..."),
                              Rect{area.x + 24.0f, area.y + area.h * 0.56f, area.w - 48.0f, 22.0f},
                              12.0f, FontWeight::Medium, false, muted, TextAlign::Center);
        } else {
            draw_eye_disc(c, {area.x + area.w * 0.5f, area.y + area.h * 0.40f}, 34.0f, MascotMood::Happy, false,
                          {s.eye_x_spring.value, s.eye_y_spring.value}, s.elapsed_anim_sec, true);
            draw_text_vcenter(c, tr_text(lang, "No Primary messages", "Birincil gelen kutusunda mesaj yok"),
                              Rect{area.x + 24.0f, area.y + area.h * 0.62f, area.w - 48.0f, 22.0f},
                              12.0f, FontWeight::Medium, false, muted, TextAlign::Center);
        }
        if (!s.mail.error.empty()) {
            draw_text_vcenter(c, s.mail.error, Rect{content.x, bar_y, content.w - 252.0f, 24.0f},
                              10.5f, FontWeight::Regular, false, tp.mid);
        }
    } else {
        const MailMessage& msg0 = s.mail.recent.front();
        float feat_w = std::round(content.w * 0.54f);
        Rect r_feat{content.x, top_y, feat_w, full_h};
        bool hov0 = (s.hovered_action == HitAction::OpenMailMessage && s.hovered_param == 0);
        draw_glass_card(c, r_feat, 15.0f, hov0, hov0);

        c.fill_circle({r_feat.x + 18.0f, r_feat.y + 18.0f}, 3.0f, tp.hi);
        Rect r_lat{r_feat.x + 26.0f, r_feat.y + 10.0f, 76.0f, 16.0f};
        draw_pill_btn(c, r_lat, tr_text(lang, "LATEST", "SON GELEN"),
                      tp.pill_bg, tp.border, white, 8.5f, FontWeight::Bold);
        if (msg0.unread) {
            Rect r_un{r_feat.x + 108.0f, r_feat.y + 10.0f, 68.0f, 16.0f};
            draw_pill_btn(c, r_un, tr_text(lang, "Unread", "Okunmadı"),
                          tp.pill_active_bg, Color{0, 0, 0, 0}, tp.pill_active_text, 8.5f, FontWeight::SemiBold);
        }
        std::string t0 = format_mail_time(msg0.timestamp_epoch, lang);
        std::string rt0 = t0.empty() ? "↗" : (t0 + " ↗");
        draw_text_vcenter(c, rt0, Rect{r_feat.x + r_feat.w - 104.0f, r_feat.y + 9.0f, 90.0f, 18.0f},
                          10.0f, FontWeight::Medium, false, hov0 ? white : muted, TextAlign::Right);

        Point av_c{r_feat.x + 26.0f, r_feat.y + 46.0f};
        c.fill_circle(av_c, 12.0f, tp.card_hover);
        c.stroke_circle(av_c, 12.0f, tp.border_strong, 1.0f);
        draw_text_vcenter(c, first_utf8_glyph_upper(msg0.sender_name),
                          Rect{av_c.x - 12.0f, av_c.y - 12.0f, 24.0f, 24.0f},
                          11.0f, FontWeight::Bold, false, tp.hi, TextAlign::Center);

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
                              9.5f, FontWeight::Regular, false, tp.mid);
        } else {
            draw_text_vcenter(c, tr_text(lang, "Click to open in Gmail", "Gmail'de açmak için tıklayın"),
                              Rect{r_feat.x + 14.0f, r_feat.y + r_feat.h - 24.0f, r_feat.w - 48.0f, 16.0f},
                              9.8f, FontWeight::Medium, false, hov0 ? white : dim);
        }
        if (msg0.starred) {
            draw_text_vcenter(c, "★", Rect{r_feat.x + r_feat.w - 30.0f, r_feat.y + r_feat.h - 24.0f, 16.0f, 16.0f},
                              11.0f, FontWeight::Bold, false, tp.hi, TextAlign::Right);
        }
        add_hit(out_hits, r_feat, HitAction::OpenMailMessage, 0);

        float rx = content.x + feat_w + 10.0f;
        float rw = content.w - feat_w - 10.0f;
        Rect vp{rx, top_y, rw, stack_h};
        size_t list_count = (s.mail.recent.size() > 1) ? std::min<size_t>(9, s.mail.recent.size() - 1) : 0;
        if (list_count == 0) {
            draw_glass_card(c, vp, 13.0f, false, false);
            draw_text_vcenter(c, tr_text(lang, "No older messages", "Başka mesaj yok"),
                              vp.inset(12.0f, 0.0f), 11.0f, FontWeight::Regular, false, dim, TextAlign::Center);
        } else {
            const float row_h = 38.0f;
            const float gap = 5.0f;
            const float stride = row_h + gap;
            float total_h = static_cast<float>(list_count) * row_h + static_cast<float>(list_count - 1) * gap;
            float max_sc = std::max(0.0f, total_h - vp.h);
            if (out_metrics) out_metrics->mail_max_scroll = max_sc;
            float eff_scroll = std::max(0.0f, std::min(s.mail.visual_scroll_y, max_sc));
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
                draw_glass_card(c, rr, 10.0f, hov, hov);
                c.fill_circle({rr.x + 11.0f, rr.y + 11.0f}, 2.4f,
                              msg.unread ? tp.hi : tp.border_strong);

                std::string sn = msg.sender_name.empty() ? tr_text(lang, "Unknown", "Bilinmeyen") : msg.sender_name;
                draw_text_vcenter(c, sn, Rect{rr.x + 19.0f, rr.y + 3.5f, rr.w - 76.0f, 15.0f},
                                  10.5f, FontWeight::SemiBold, false, msg.unread ? white : muted);
                draw_text_vcenter(c, format_mail_time(msg.timestamp_epoch, lang),
                                  Rect{rr.x + rr.w - 56.0f, rr.y + 3.5f, 48.0f, 15.0f},
                                  9.5f, FontWeight::Regular, false, muted, TextAlign::Right);
                std::string sbj = msg.subject.empty() ? tr_text(lang, "(No subject)", "(Konu yok)") : msg.subject;
                draw_text_vcenter(c, sbj, Rect{rr.x + 19.0f, rr.y + 19.5f, rr.w - 28.0f, 14.0f},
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
    ThemePalette tp = resolve_glass_palette();
    Color white = tp.text;
    Color muted = tp.muted;
    Color dim = tp.dim;
    Color border = tp.border;

    std::string city_lbl = s.weather.city.empty() ? s.settings.weather_city : s.weather.city;
    if (!s.weather.country.empty() && s.weather.loaded) {
        city_lbl += ", " + s.weather.country;
    }
    city_lbl += " ✎";
    float city_w = std::min(260.0f, std::max(106.0f, c.measure_text_width(city_lbl, 10.5f, FontWeight::Medium, false) + 24.0f));
    Rect r_city{content.x, content.y - 1.0f, city_w, 22.0f};
    draw_pill_btn(c, r_city, city_lbl, tp.pill_bg, border, white, 10.5f, FontWeight::Medium);
    add_hit(out_hits, r_city, HitAction::OpenWeatherSettings);

    std::string upd = s.weather.updated_at.empty()
                          ? tr_text(lang, "Auto-sync", "Otomatik")
                          : (std::string(tr_text(lang, "Updated ", "Güncel ")) + s.weather.updated_at);
    draw_text_vcenter(c, upd, Rect{content.x + content.w - 150.0f, content.y, 150.0f, 22.0f},
                      10.0f, FontWeight::Regular, false, dim, TextAlign::Right);

    Rect body{content.x, content.y + 28.0f, content.w, content.h - 28.0f};
    if (!s.is_online) {
        draw_offline_panel(c, body, lang);
        return;
    }

    if (s.weather.not_found) {
        draw_glass_card(c, body, 15.0f, false, false);
        draw_text_vcenter(c, tr_text(lang, "City not found", "Şehir bulunamadı"),
                          Rect{body.x + 24.0f, body.y + body.h * 0.5f - 26.0f, body.w - 48.0f, 22.0f},
                          14.0f, FontWeight::SemiBold, false, tp.mid, TextAlign::Center);
        Rect r_chg{body.x + body.w * 0.5f - 76.0f, body.y + body.h * 0.5f + 6.0f, 152.0f, 28.0f};
        draw_pill_btn(c, r_chg, tr_text(lang, "Change City", "Şehir Değiştir"),
                      tp.pill_active_bg, Color{0, 0, 0, 0}, tp.pill_active_text, 11.0f);
        add_hit(out_hits, r_chg, HitAction::OpenWeatherSettings);
        return;
    }

    if (s.weather.loading && !s.weather.loaded) {
        draw_glass_card(c, body, 15.0f, false, false);
        draw_bouncing_dots(c, {body.x + body.w * 0.5f, body.y + body.h * 0.42f}, 3.2f, 8.0f, s.elapsed_anim_sec, tp.hi);
        draw_text_vcenter(c, tr_text(lang, "Fetching 5-day forecast...", "5 günlük hava durumu alınıyor..."),
                          Rect{body.x + 24.0f, body.y + body.h * 0.56f, body.w - 48.0f, 22.0f},
                          12.0f, FontWeight::Medium, false, muted, TextAlign::Center);
        return;
    }

    if (!s.weather.loaded) {
        draw_glass_card(c, body, 15.0f, false, false);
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
    Rect hero{body.x, body.y, 240.0f, body.h};
    draw_glass_card(c, hero, 15.0f, false, true);

    draw_weather_icon(c, wc, {hero.x + 48.0f, hero.y + 46.0f}, 54.0f);
    draw_text_vcenter(c, std::to_string(s.weather.current_temp) + "°",
                      Rect{hero.x + 90.0f, hero.y + 20.0f, hero.w - 102.0f, 48.0f}, 42.0f, FontWeight::Bold, false, white);
    draw_text_vcenter(c, weather_desc(wc, lang),
                      Rect{hero.x + 16.0f, hero.y + 84.0f, hero.w - 32.0f, 18.0f}, 12.5f, FontWeight::SemiBold, false, tp.mid);

    float sw = (hero.w - 32.0f) / 3.0f;
    struct WStat { const char* k_en; const char* k_tr; std::string v; };
    WStat stats[3] = {
        {"Feels", "Hissedilen", std::to_string(s.weather.feels_like) + "°"},
        {"Hum.", "Nem", std::to_string(s.weather.humidity) + "%"},
        {"Wind", "Rüzgar", std::to_string(s.weather.wind_kmh) + " km"},
    };
    for (int i = 0; i < 3; ++i) {
        Rect sb{hero.x + 10.0f + static_cast<float>(i) * (sw + 6.0f), hero.y + hero.h - 48.0f, sw, 38.0f};
        c.fill_rounded_rect(sb, 9, 9, 9, 9, tp.input_bg);
        c.stroke_rounded_rect(sb, 9, 9, 9, 9, tp.border, 0.8f);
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
        draw_glass_card(c, dc, 14.0f, i == 0, i == 0);

        draw_text_vcenter(c, tr_text(lang, day.day_label_en.c_str(), day.day_label_tr.c_str()),
                          Rect{dc.x + 4.0f, dc.y + 10.0f, dc.w - 8.0f, 16.0f},
                          11.0f, FontWeight::SemiBold, false, i == 0 ? tp.hi : white, TextAlign::Center);
        if (day.precip_prob > 0) {
            draw_text_vcenter(c, std::to_string(day.precip_prob) + "%",
                              Rect{dc.x + 4.0f, dc.y + 27.0f, dc.w - 8.0f, 13.0f},
                              9.5f, FontWeight::Medium, false, muted, TextAlign::Center);
        }
        draw_weather_icon(c, day.weather_code, {dc.x + dc.w * 0.5f, dc.y + dc.h * 0.44f}, 28.0f);

        draw_text_vcenter(c, std::to_string(day.temp_max) + "°",
                          Rect{dc.x + 4.0f, dc.y + dc.h - 52.0f, dc.w - 8.0f, 16.0f},
                          12.5f, FontWeight::Bold, false, white, TextAlign::Center);

        Rect rtrack{dc.x + 12.0f, dc.y + dc.h - 32.0f, dc.w - 24.0f, 5.0f};
        c.fill_rounded_rect(rtrack, 2.5f, 2.5f, 2.5f, 2.5f, tp.input_bg);
        float f0 = std::max(0.0f, std::min(1.0f, static_cast<float>(day.temp_min - gmin) / static_cast<float>(gspan)));
        float f1 = std::max(f0 + 0.14f, std::min(1.0f, static_cast<float>(day.temp_max - gmin) / static_cast<float>(gspan)));
        float bx = rtrack.x + f0 * rtrack.w;
        float bw = std::max(8.0f, (f1 - f0) * rtrack.w);
        c.fill_rounded_rect_linear_gradient(
            Rect{bx, rtrack.y, std::min(bw, rtrack.x + rtrack.w - bx), rtrack.h}, 2.5f, 2.5f, 2.5f, 2.5f,
            {rtrack.x, rtrack.y}, {rtrack.x + rtrack.w, rtrack.y}, tp.soft, tp.hi);

        draw_text_vcenter(c, std::to_string(day.temp_min) + "°",
                          Rect{dc.x + 4.0f, dc.y + dc.h - 22.0f, dc.w - 8.0f, 14.0f},
                          10.5f, FontWeight::Medium, false, muted, TextAlign::Center);
    }
}

static void draw_settings_nav_icon(Canvas& c, int tab_idx, Point center, float sz, Color col) {
    float r = sz * 0.42f;
    switch (tab_idx) {
        case 0: { // General: minimal two-slider lines
            c.draw_line({center.x - r, center.y - r * 0.45f}, {center.x + r, center.y - r * 0.45f}, col, 1.3f);
            c.fill_circle({center.x - r * 0.35f, center.y - r * 0.45f}, 1.9f, col);
            c.draw_line({center.x - r, center.y + r * 0.45f}, {center.x + r, center.y + r * 0.45f}, col, 1.3f);
            c.fill_circle({center.x + r * 0.35f, center.y + r * 0.45f}, 1.9f, col);
            break;
        }
        case 1: { // Layout: 2x2 grid
            float b = r * 0.72f;
            c.stroke_rounded_rect(Rect{center.x - r, center.y - r, b, b}, 1.5f, 1.5f, 1.5f, 1.5f, col, 1.2f);
            c.stroke_rounded_rect(Rect{center.x + r - b, center.y - r, b, b}, 1.5f, 1.5f, 1.5f, 1.5f, col, 1.2f);
            c.stroke_rounded_rect(Rect{center.x - r, center.y + r - b, b, b}, 1.5f, 1.5f, 1.5f, 1.5f, col, 1.2f);
            c.stroke_rounded_rect(Rect{center.x + r - b, center.y + r - b, b, b}, 1.5f, 1.5f, 1.5f, 1.5f, col, 1.2f);
            break;
        }
        case 2: { // Size: expand frame
            c.stroke_rounded_rect(Rect{center.x - r, center.y - r * 0.72f, r * 2.0f, r * 1.44f}, 2.2f, 2.2f, 2.2f, 2.2f, col, 1.25f);
            c.draw_line({center.x - r * 0.45f, center.y}, {center.x + r * 0.45f, center.y}, col, 1.2f);
            break;
        }
        case 3: { // Apps: 4 dots grid
            float d = r * 0.55f;
            c.fill_circle({center.x - d, center.y - d}, 1.65f, col);
            c.fill_circle({center.x + d, center.y - d}, 1.65f, col);
            c.fill_circle({center.x - d, center.y + d}, 1.65f, col);
            c.fill_circle({center.x + d, center.y + d}, 1.65f, col);
            break;
        }
        case 4: { // Piko AI: clean 4-point star
            c.draw_line({center.x, center.y - r * 1.05f}, {center.x, center.y + r * 1.05f}, col, 1.3f);
            c.draw_line({center.x - r * 1.05f, center.y}, {center.x + r * 1.05f, center.y}, col, 1.3f);
            c.fill_circle(center, 2.0f, col);
            break;
        }
        case 5: { // Gmail: clean envelope
            Rect er{center.x - r, center.y - r * 0.68f, r * 2.0f, r * 1.36f};
            c.stroke_rounded_rect(er, 1.8f, 1.8f, 1.8f, 1.8f, col, 1.25f);
            c.draw_line({er.x + 1.0f, er.y + 1.5f}, {center.x, center.y + 0.5f}, col, 1.15f);
            c.draw_line({er.x + er.w - 1.0f, er.y + 1.5f}, {center.x, center.y + 0.5f}, col, 1.15f);
            break;
        }
        case 6: { // Shortcuts: minimal keycap
            c.stroke_rounded_rect(Rect{center.x - r, center.y - r * 0.72f, r * 2.0f, r * 1.44f}, 2.4f, 2.4f, 2.4f, 2.4f, col, 1.25f);
            c.fill_circle(center, 1.5f, col);
            break;
        }
        default: { // Hardware (7): crisp microchip/CPU die + pins
            float b = r * 0.64f;
            c.stroke_rounded_rect(Rect{center.x - b, center.y - b, b * 2.0f, b * 2.0f}, 1.8f, 1.8f, 1.8f, 1.8f, col, 1.25f);
            c.fill_rounded_rect(Rect{center.x - b * 0.38f, center.y - b * 0.38f, b * 0.76f, b * 0.76f}, 0.8f, 0.8f, 0.8f, 0.8f, col);
            float pin = r * 0.42f;
            for (float sgn : {-0.38f, 0.38f}) {
                c.draw_line({center.x + b * sgn, center.y - b}, {center.x + b * sgn, center.y - b - pin}, col, 1.1f);
                c.draw_line({center.x + b * sgn, center.y + b}, {center.x + b * sgn, center.y + b + pin}, col, 1.1f);
                c.draw_line({center.x - b, center.y + b * sgn}, {center.x - b - pin, center.y + b * sgn}, col, 1.1f);
                c.draw_line({center.x + b, center.y + b * sgn}, {center.x + b + pin, center.y + b * sgn}, col, 1.1f);
            }
            break;
        }
    }
}

static void draw_segmented_capsule(
    Canvas& c,
    const AppState& s,
    Rect track,
    const char* const* labels,
    int count,
    int active_idx,
    HitAction action,
    const int* params,
    float font_sz,
    std::vector<HitRegion>* out_hits) {
    if (count <= 0) return;
    ThemePalette tp = resolve_glass_palette();
    float rad = std::min(12.0f, track.h * 0.5f);
    c.fill_rounded_rect(track, rad, rad, rad, rad, tp.input_bg);
    c.stroke_rounded_rect(track, rad, rad, rad, rad, tp.border, 1.0f);

    float pad = 2.0f;
    float gap = 2.0f;
    float seg_w = (track.w - pad * 2.0f - gap * static_cast<float>(count - 1)) / static_cast<float>(count);
    float seg_h = track.h - pad * 2.0f;
    float seg_r = std::max(4.0f, rad - 2.0f);
    for (int i = 0; i < count; ++i) {
        int param = params ? params[i] : i;
        bool on = (active_idx == i);
        bool hov = (!on && s.hovered_action == action && s.hovered_param == param);
        Rect sr{track.x + pad + static_cast<float>(i) * (seg_w + gap), track.y + pad, seg_w, seg_h};
        if (on) {
            c.fill_rounded_rect(sr, seg_r, seg_r, seg_r, seg_r, tp.pill_active_bg);
        } else if (hov) {
            c.fill_rounded_rect(sr, seg_r, seg_r, seg_r, seg_r, tp.card_hover);
        }
        draw_text_vcenter(c, labels[i], sr.inset(2.0f, 0.0f), font_sz,
                          on ? FontWeight::SemiBold : FontWeight::Medium, false,
                          on ? tp.pill_active_text : (hov ? tp.text : tp.muted), TextAlign::Center);
        add_hit(out_hits, sr, action, param);
    }
}

void draw_tab_settings(Canvas& c, const AppState& s, Rect content, std::vector<HitRegion>* out_hits, DrawMetrics* out_metrics) {
    if (out_metrics) {
        out_metrics->home_looks_max_scroll = 0.0f;
    }
    Language lang = s.settings.language;
    ThemePalette tp = resolve_glass_palette();
    Color white = tp.text;
    Color muted = tp.muted;
    Color dim = tp.dim;
    Color border = tp.border;
    Color sel_fill = tp.text.with_alpha(0.20f);

    // Split-Pane Studio Layout: calm left sidebar rail + structured right inset cards
    const float rail_w = 136.0f;
    Rect rail{content.x, content.y, rail_w, content.h};
    draw_glass_card(c, rail, 14.0f, false, false);

    const char* tab_en[8] = {"General", "Layout", "Size", "Apps", "Piko AI", "Gmail", "Shortcuts", "Hardware"};
    const char* tab_tr[8] = {"Genel", "Düzen", "Boyut", "Uygulamalar", "Piko AI", "Gmail", "Kısayollar", "Donanım"};
    // Smooth 120fps sliding active sidebar highlight pill
    {
        float glide_idx = std::max(0.0f, std::min(7.0f, s.settings_pill_y_spring.value));
        Rect active_pill{rail.x + 8.0f, rail.y + 8.0f + glide_idx * 33.5f, rail.w - 16.0f, 30.5f};
        c.fill_rounded_rect(active_pill, 9.0f, 9.0f, 9.0f, 9.0f, tp.pill_active_bg);
    }
    for (int i = 0; i < 8; ++i) {
        bool active = (static_cast<int>(s.settings_tab) == i);
        bool hov = (!active && s.hovered_action == HitAction::SettingsTabSelect && s.hovered_param == i);
        Rect item{rail.x + 8.0f, rail.y + 8.0f + static_cast<float>(i) * 33.5f, rail.w - 16.0f, 30.5f};
        if (hov) {
            c.fill_rounded_rect(item, 9.0f, 9.0f, 9.0f, 9.0f, tp.card_hover);
        }
        Color fg = active ? tp.pill_active_text : (hov ? white : muted);
        draw_settings_nav_icon(c, i, {item.x + 15.0f, item.y + item.h * 0.5f}, 12.5f, fg);
        draw_text_vcenter(c, tr_text(lang, tab_en[i], tab_tr[i]),
                          Rect{item.x + 30.0f, item.y, item.w - 36.0f, item.h},
                          10.6f, active ? FontWeight::SemiBold : FontWeight::Medium, false, fg);
        add_hit(out_hits, item, HitAction::SettingsTabSelect, i);
    }

    Rect detail{content.x + rail_w + 10.0f, content.y, content.w - rail_w - 10.0f, content.h};

    if (s.settings_tab == SettingsTab::General) {
        const float left_w = 278.0f;
        const float right_w = detail.w - left_w - 10.0f;
        const float right_x = detail.x + left_w + 10.0f;

        draw_text_vcenter(c, tr_text(lang, "Behavior", "Davranış"),
                          Rect{detail.x + 4.0f, detail.y, left_w - 8.0f, 15.0f},
                          10.2f, FontWeight::SemiBold, false, muted);
        Rect card_beh{detail.x, detail.y + 18.0f, left_w, 168.0f};
        draw_glass_card(c, card_beh, 13.0f, false, false);

        struct Row { const char* en; const char* tr; bool val; int param; };
        Row rows[6] = {
            {"Quiet", "Sessiz Mod", s.settings.quiet_mode, 1},
            {"Hover Expand", "Üzerine Gelince Aç", s.settings.hover_to_expand, 2},
            {"Hide in games", "Oyunlarda gizle", s.settings.hide_in_games, 3},
            {"Spotlight Button", "Spotlight Butonu", s.settings.show_spotlight_button, 7},
            {"Weather", "Hava Durumu", s.settings.weather_enabled, 5},
            {"Launch at Login", "Açılışta Başlat", s.settings.launch_at_login, 6},
        };
        const float row_h = card_beh.h / 6.0f;
        for (int i = 0; i < 6; ++i) {
            float ry = card_beh.y + static_cast<float>(i) * row_h;
            if (i > 0) {
                c.draw_line({card_beh.x + 12.0f, ry}, {card_beh.x + card_beh.w - 12.0f, ry}, border, 1.0f);
            }
            draw_text_vcenter(c, tr_text(lang, rows[i].en, rows[i].tr),
                              Rect{card_beh.x + 12.0f, ry, card_beh.w - 58.0f, row_h},
                              10.4f, FontWeight::Medium, false, white);
            Rect rt{card_beh.x + card_beh.w - 44.0f, ry + (row_h - 17.0f) * 0.5f, 32.0f, 17.0f};
            draw_ios_toggle(c, rt, rows[i].val, tp.toggle_off);
            add_hit(out_hits, rt, HitAction::ToggleSettingBool, rows[i].param);
        }

        draw_text_vcenter(c, tr_text(lang, "Position & Weather", "Konum ve Hava"),
                          Rect{right_x + 4.0f, detail.y, right_w - 8.0f, 15.0f},
                          10.2f, FontWeight::SemiBold, false, muted);
        Rect card_pw{right_x, detail.y + 18.0f, right_w, 168.0f};
        draw_glass_card(c, card_pw, 13.0f, false, false);

        // Smooth 0..32px Top Position Slider (matches reference Image 1)
        int top_px = std::max(0, std::min(32, s.settings.top_offset_px));
        float slider_px = (s.dragging_top_offset_slider || std::fabs(s.top_offset_spring.velocity) > 0.05f)
                              ? std::max(0.0f, std::min(32.0f, s.top_offset_spring.value))
                              : static_cast<float>(top_px);
        float pfrac = slider_px / 32.0f;

        draw_text_vcenter(c, tr_text(lang, "Top Position", "Üst Konum"),
                          Rect{card_pw.x + 14.0f, card_pw.y + 12.0f, 130.0f, 18.0f},
                          10.8f, FontWeight::Medium, false, white);
        Rect r_pxb{card_pw.x + card_pw.w - 62.0f, card_pw.y + 11.0f, 48.0f, 20.0f};
        c.fill_rounded_rect(r_pxb, 10.0f, 10.0f, 10.0f, 10.0f, tp.pill_bg);
        c.stroke_rounded_rect(r_pxb, 10.0f, 10.0f, 10.0f, 10.0f, border, 0.9f);
        draw_text_vcenter(c, std::to_string(top_px) + "px", r_pxb,
                          9.8f, FontWeight::SemiBold, true, white, TextAlign::Center);

        Rect pos_tr{card_pw.x + 18.0f, card_pw.y + 46.0f, card_pw.w - 36.0f, 4.5f};
        c.fill_rounded_rect(pos_tr, 2.25f, 2.25f, 2.25f, 2.25f, tp.slider_track);
        c.stroke_rounded_rect(pos_tr, 2.25f, 2.25f, 2.25f, 2.25f, tp.border, 0.75f);
        if (pfrac > 0.005f) {
            c.fill_rounded_rect(Rect{pos_tr.x, pos_tr.y, std::max(4.5f, pos_tr.w * pfrac), pos_tr.h},
                                2.25f, 2.25f, 2.25f, 2.25f, tp.slider_fill);
        }
        float pkx = pos_tr.x + pos_tr.w * pfrac;
        float pky = pos_tr.y + pos_tr.h * 0.5f;
        bool phot = s.dragging_top_offset_slider || (s.hovered_action == HitAction::TopOffsetSliderTrack);
        if (phot) {
            c.fill_circle({pkx, pky}, s.dragging_top_offset_slider ? 10.5f : 8.5f, tp.text.with_alpha(0.16f));
        }
        float pr = s.dragging_top_offset_slider ? 7.2f : (phot ? 6.6f : 6.0f);
        c.fill_circle({pkx, pky}, pr, tp.slider_thumb);
        c.stroke_circle({pkx, pky}, pr, tp.is_light ? Color::rgba(255, 255, 255, 0.40f) : Color::rgba(0, 0, 0, 0.24f), 0.8f);
        add_hit(out_hits, Rect{pos_tr.x - 8.0f, pos_tr.y - 11.0f, pos_tr.w + 16.0f, 26.0f},
                HitAction::TopOffsetSliderTrack, 0);

        draw_text_vcenter(c, "0", Rect{pos_tr.x - 2.0f, pos_tr.y + 11.0f, 24.0f, 13.0f}, 9.0f, FontWeight::Regular, true, dim);
        draw_text_vcenter(c, "16", Rect{pos_tr.x + pos_tr.w * 0.5f - 12.0f, pos_tr.y + 11.0f, 24.0f, 13.0f}, 9.0f, FontWeight::Regular, true, dim, TextAlign::Center);
        draw_text_vcenter(c, "32", Rect{pos_tr.x + pos_tr.w - 22.0f, pos_tr.y + 11.0f, 24.0f, 13.0f}, 9.0f, FontWeight::Regular, true, dim, TextAlign::Right);

        c.draw_line({card_pw.x + 14.0f, card_pw.y + 84.0f}, {card_pw.x + card_pw.w - 14.0f, card_pw.y + 84.0f}, border, 1.0f);

        draw_text_vcenter(c, tr_text(lang, "City:", "Şehir:"),
                          Rect{card_pw.x + 14.0f, card_pw.y + 94.0f, 100.0f, 16.0f},
                          10.5f, FontWeight::Medium, false, white);
        draw_text_vcenter(c, tr_text(lang, "Auto-syncs", "Otomatik"),
                          Rect{card_pw.x + card_pw.w - 112.0f, card_pw.y + 94.0f, 98.0f, 16.0f},
                          9.5f, FontWeight::Regular, false, dim, TextAlign::Right);

        Rect r_city{card_pw.x + 14.0f, card_pw.y + 118.0f, card_pw.w - 28.0f, 28.0f};
        c.fill_rounded_rect(r_city, 8.0f, 8.0f, 8.0f, 8.0f,
                            (s.focused_text_field == 3 && s.text_select_all) ? sel_fill : tp.input_bg);
        c.stroke_rounded_rect(r_city, 8.0f, 8.0f, 8.0f, 8.0f,
                              s.focused_text_field == 3 ? tp.border_strong : border, 1.0f);
        draw_text_vcenter(c, s.settings.weather_city + (s.focused_text_field == 3 ? "|" : ""),
                          r_city.inset(10.0f, 0.0f), 11.0f, FontWeight::Regular, false, white);
        add_hit(out_hits, r_city, HitAction::EditWeatherCity);

        // Bottom row: Left = Compact Language selector (aligned with Behavior), Right = Updates card (aligned with Position & Weather)
        Rect card_lang{detail.x, detail.y + 196.0f, left_w, 46.0f};
        draw_glass_card(c, card_lang, 13.0f, false, s.lang_dropdown_open);

        draw_text_vcenter(c, tr_text(lang, "Language", "Dil"),
                          Rect{card_lang.x + 12.0f, card_lang.y, 76.0f, card_lang.h},
                          10.6f, FontWeight::Medium, false, white);

        std::string cur_lang_lbl = std::string(language_short_code(lang)) + " · " + language_native_name(lang);
        float lbtn_w = std::max(138.0f, std::min(card_lang.w - 94.0f, c.measure_text_width(cur_lang_lbl, 10.2f, FontWeight::SemiBold, false) + 50.0f));
        Rect r_ldrop{card_lang.x + card_lang.w - lbtn_w - 10.0f, card_lang.y + 9.0f, lbtn_w, 28.0f};
        bool lhov = (s.hovered_action == HitAction::ToggleLangDropdown);
        c.fill_rounded_rect(r_ldrop, 9.0f, 9.0f, 9.0f, 9.0f,
                            s.lang_dropdown_open ? tp.pill_active_bg : (lhov ? tp.card_hover : tp.input_bg));
        c.stroke_rounded_rect(r_ldrop, 9.0f, 9.0f, 9.0f, 9.0f,
                              s.lang_dropdown_open ? tp.pill_active_bg : border, 1.0f);
        Color lfg = s.lang_dropdown_open ? tp.pill_active_text : white;
        if (lang == Language::TR) {
            draw_turkish_flag(c, Rect{r_ldrop.x + 10.0f, r_ldrop.y + 9.0f, 14.0f, 9.5f});
            draw_text_vcenter(c, cur_lang_lbl, Rect{r_ldrop.x + 28.0f, r_ldrop.y, r_ldrop.w - 46.0f, r_ldrop.h},
                              10.1f, FontWeight::SemiBold, false, lfg);
        } else {
            draw_text_vcenter(c, cur_lang_lbl, Rect{r_ldrop.x + 11.0f, r_ldrop.y, r_ldrop.w - 31.0f, r_ldrop.h},
                              10.1f, FontWeight::SemiBold, false, lfg);
        }
        draw_text_vcenter(c, s.lang_dropdown_open ? "▴" : "▾",
                          Rect{r_ldrop.x + r_ldrop.w - 20.0f, r_ldrop.y, 15.0f, r_ldrop.h},
                          10.2f, FontWeight::Bold, false, lfg, TextAlign::Center);
        add_hit(out_hits, r_ldrop, HitAction::ToggleLangDropdown);

        // Right bottom card: Software Update status + manual Check / Update button
        Rect card_upd{right_x, detail.y + 196.0f, right_w, 46.0f};
        bool upd_avail = (s.update.available || s.update.check_state == UpdateCheckState::UpdateAvailable);
        bool upd_checking = (s.update.check_state == UpdateCheckState::Checking);
        draw_glass_card(c, card_upd, 13.0f, false, upd_avail);

        std::string upd_btn_lbl = upd_checking
                                      ? "..."
                                      : (upd_avail ? std::string(tr_text(lang, "Update ↗", "Güncelle ↗"))
                                                   : std::string(tr_text(lang, "Check", "Kontrol Et")));
        float ubtn_w = std::max(84.0f, std::min(116.0f, c.measure_text_width(upd_btn_lbl, 10.0f, FontWeight::SemiBold, false) + 26.0f));
        Rect r_ubtn{card_upd.x + card_upd.w - ubtn_w - 10.0f, card_upd.y + 9.0f, ubtn_w, 28.0f};
        HitAction uact = upd_avail ? HitAction::OpenUpdateRelease : HitAction::CheckForUpdates;
        bool uhov = (!upd_checking && s.hovered_action == uact);
        Color ubg = upd_avail
                        ? (uhov ? tp.hi : tp.pill_active_bg)
                        : (uhov ? tp.card_hover : tp.input_bg);
        Color ufg = upd_avail ? tp.pill_active_text : (upd_checking ? dim : white);
        c.fill_rounded_rect(r_ubtn, 9.0f, 9.0f, 9.0f, 9.0f, ubg);
        c.stroke_rounded_rect(r_ubtn, 9.0f, 9.0f, 9.0f, 9.0f,
                              upd_avail ? ubg : (uhov ? tp.border_strong : border), 1.0f);
        draw_text_vcenter(c, upd_btn_lbl, r_ubtn.inset(4.0f, 0.0f),
                          10.0f, FontWeight::SemiBold, false, ufg, TextAlign::Center);
        if (!upd_checking) {
            add_hit(out_hits, r_ubtn, uact);
        }

        float utx = card_upd.x + 12.0f;
        float utw = std::max(40.0f, r_ubtn.x - utx - 8.0f);
        std::string upd_title = std::string(tr_text(lang, "Updates", "Güncelleme")) + " · v" + kAppVersion;
        draw_text_vcenter(c, upd_title, Rect{utx, card_upd.y + 7.0f, utw, 15.0f},
                          10.3f, FontWeight::Medium, false, white);

        std::string upd_sub;
        Color upd_sub_col = muted;
        switch (s.update.check_state) {
            case UpdateCheckState::Checking:
                upd_sub = tr_text(lang, "Checking...", "Kontrol ediliyor...");
                upd_sub_col = tp.mid;
                break;
            case UpdateCheckState::UpToDate:
                upd_sub = tr_text(lang, "Up to date", "En güncel sürümde");
                upd_sub_col = tp.hi;
                break;
            case UpdateCheckState::UpdateAvailable:
                upd_sub = std::string(tr_text(lang, "New", "Yeni")) + ": " +
                          (s.update.version_tag.empty() ? "GitHub" : s.update.version_tag);
                upd_sub_col = white;
                break;
            case UpdateCheckState::Offline:
                upd_sub = tr_text(lang, "No connection", "Bağlantı yok");
                upd_sub_col = dim;
                break;
            case UpdateCheckState::Error:
                upd_sub = tr_text(lang, "Check failed", "Kontrol edilemedi");
                upd_sub_col = dim;
                break;
            default:
                upd_sub = tr_text(lang, "Auto-check on", "Otomatik kontrol açık");
                upd_sub_col = dim;
                break;
        }
        draw_text_vcenter(c, upd_sub, Rect{utx, card_upd.y + 23.0f, utw, 15.0f},
                          9.3f, FontWeight::Regular, false, upd_sub_col);

        // Floating 13-language frosted glass popover when expanded
        if (s.lang_dropdown_open) {
            Rect pop{detail.x + 8.0f, detail.y + 38.0f, detail.w - 16.0f, 150.0f};
            c.fill_rounded_rect(pop, 14.0f, 14.0f, 14.0f, 14.0f, tp.popover_bg);
            c.stroke_rounded_rect(pop, 14.0f, 14.0f, 14.0f, 14.0f, tp.border_strong, 1.2f);
            draw_text_vcenter(c, tr_text(lang, "Select Language", "Dil Seçin"),
                              Rect{pop.x + 14.0f, pop.y + 8.0f, 200.0f, 16.0f},
                              10.2f, FontWeight::SemiBold, false, muted);

            static constexpr int kLangRows[3] = {5, 4, 4};
            static const Language kLangOrder[13] = {
                Language::EN, Language::TR, Language::FR, Language::IT, Language::DE,
                Language::ES, Language::PT_BR, Language::PL, Language::RU,
                Language::JA, Language::KO, Language::ZH_CN, Language::ZH_TW
            };
            static constexpr const char* kLangPill[13] = {
                "EN · English", "TR · Türkçe", "FR · Français", "IT · Italiano", "DE · Deutsch",
                "ES · Español", "PT · Português", "PL · Polski", "RU · Русский",
                "JA · 日本語", "KO · 한국어", "简 · 简体中文", "繁 · 繁體中文"
            };
            float gx = pop.x + 12.0f;
            float gw = pop.w - 24.0f;
            float gy = pop.y + 28.0f;
            float row_gap = 6.0f;
            float pill_h = (pop.h - 38.0f - row_gap * 2.0f) / 3.0f;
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
                    c.fill_rounded_rect(rp, 8.5f, 8.5f, 8.5f, 8.5f,
                                        on ? tp.pill_active_bg : (hov ? tp.card_hover : tp.pill_bg));
                    c.stroke_rounded_rect(rp, 8.5f, 8.5f, 8.5f, 8.5f,
                                          on ? tp.pill_active_bg : border, 1.0f);
                    Color tc = on ? tp.pill_active_text : (hov ? white : muted);
                    if (lg == Language::TR) {
                        float fw = 14.0f, fh = 9.5f, gap = 5.0f;
                        float tw = c.measure_text_width(kLangPill[lidx], 9.4f, FontWeight::Medium, false);
                        float fx = std::max(rp.x + 6.0f, rp.x + (rp.w - (fw + gap + tw)) * 0.5f);
                        draw_turkish_flag(c, Rect{fx, rp.y + (rp.h - fh) * 0.5f, fw, fh});
                        draw_text_vcenter(c, kLangPill[lidx],
                                          Rect{fx + fw + gap, rp.y, std::max(10.0f, rp.x + rp.w - (fx + fw + gap) - 4.0f), rp.h},
                                          9.4f, on ? FontWeight::SemiBold : FontWeight::Medium, false, tc, TextAlign::Left);
                    } else {
                        draw_text_vcenter(c, kLangPill[lidx], rp.inset(4.0f, 0.0f),
                                          9.4f, on ? FontWeight::SemiBold : FontWeight::Medium, false, tc, TextAlign::Center);
                    }
                    add_hit(out_hits, rp, HitAction::SelectLanguage, lid);
                    ++lidx;
                }
            }
        }
    } else if (s.settings_tab == SettingsTab::Layout) {
        Rect card_lay{detail.x, detail.y, detail.w, detail.h};
        draw_glass_card(c, card_lay, 14.0f, false, false);
        draw_home_look_picker(c, s, card_lay.inset(14.0f, 10.0f), out_hits, out_metrics);
    } else if (s.settings_tab == SettingsTab::Size) {
        // Collapsible dropdown chip style: show only currently selected scale until clicked
        auto draw_size_chip = [&](Rect r, const char* lbl, int drop_id) {
            bool open = (s.open_size_dropdown == drop_id);
            bool hov = (!open && s.hovered_action == HitAction::ToggleSizeDropdown && s.hovered_param == drop_id);
            c.fill_rounded_rect(r, 8.5f, 8.5f, 8.5f, 8.5f,
                                open ? tp.pill_active_bg : (hov ? tp.card_hover : tp.input_bg));
            c.stroke_rounded_rect(r, 8.5f, 8.5f, 8.5f, 8.5f,
                                  open ? tp.pill_active_bg : border, 1.0f);
            Color fg = open ? tp.pill_active_text : white;
            draw_text_vcenter(c, std::string(lbl) + (open ? " ▴" : " ▾"), r.inset(6.0f, 0.0f),
                              10.0f, FontWeight::SemiBold, true, fg, TextAlign::Center);
            add_hit(out_hits, r, HitAction::ToggleSizeDropdown, drop_id);
        };

        draw_text_vcenter(c, tr_text(lang, "Compact Pill", "Küçük Hal"),
                          Rect{detail.x + 4.0f, detail.y, 240.0f, 15.0f},
                          10.2f, FontWeight::SemiBold, false, muted);
        Rect card_comp{detail.x, detail.y + 18.0f, detail.w, 46.0f};
        draw_glass_card(c, card_comp, 13.0f, false, false);

        const float half_w = card_comp.w * 0.5f;
        const char* comp_w_opts[3] = {"1x", "1.5x", "2x"};
        const char* comp_h_opts[3] = {"1x", "1.15x", "1.25x"};
        int w_idx = std::max(0, std::min(2, s.settings.idle_scale_x_mode));
        int h_idx = std::max(0, std::min(2, s.settings.idle_scale_y_mode));

        draw_text_vcenter(c, tr_text(lang, "Width", "Yatay"),
                          Rect{card_comp.x + 14.0f, card_comp.y, 110.0f, card_comp.h},
                          11.0f, FontWeight::Medium, false, white);
        Rect chip_w{card_comp.x + half_w - 94.0f, card_comp.y + 10.0f, 80.0f, 26.0f};
        draw_size_chip(chip_w, comp_w_opts[w_idx], 100);

        c.draw_line({card_comp.x + half_w, card_comp.y + 10.0f},
                    {card_comp.x + half_w, card_comp.y + card_comp.h - 10.0f}, border, 1.0f);

        draw_text_vcenter(c, tr_text(lang, "Height", "Dikey"),
                          Rect{card_comp.x + half_w + 14.0f, card_comp.y, 110.0f, card_comp.h},
                          11.0f, FontWeight::Medium, false, white);
        Rect chip_h{card_comp.x + card_comp.w - 94.0f, card_comp.y + 10.0f, 80.0f, 26.0f};
        draw_size_chip(chip_h, comp_h_opts[h_idx], 101);

        draw_text_vcenter(c, tr_text(lang, "Tab Scales", "Sekme Ölçekleri"),
                          Rect{detail.x + 4.0f, detail.y + 72.0f, 340.0f, 15.0f},
                          10.2f, FontWeight::SemiBold, false, muted);
        Rect card_tabs{detail.x, detail.y + 90.0f, detail.w, detail.h - 90.0f};
        draw_glass_card(c, card_tabs, 13.0f, false, false);

        const char* tab_sz[4] = {"0.75x", "1x", "1.25x", "1.5x"};
        const char* tab_sz_labels[5] = {"0.75x", "1x", "1.25x", "1.5x", "1.15x"};
        static constexpr int kActiveTabs[11] = {0, 1, 2, 3, 4, 6, 7, 8, 9, 10, 11};
        const float col_w = card_tabs.w * 0.5f;
        const float row_h = card_tabs.h / 6.0f;
        c.draw_line({card_tabs.x + col_w, card_tabs.y + 8.0f},
                    {card_tabs.x + col_w, card_tabs.y + card_tabs.h - 8.0f}, border, 1.0f);

        Rect anchor_chip{};
        bool has_anchor = false;
        if (s.open_size_dropdown == 100) { anchor_chip = chip_w; has_anchor = true; }
        else if (s.open_size_dropdown == 101) { anchor_chip = chip_h; has_anchor = true; }

        for (int idx = 0; idx < 11; ++idx) {
            int ti = kActiveTabs[idx];
            int col = idx / 6;
            int row = idx % 6;
            float cx = card_tabs.x + static_cast<float>(col) * col_w;
            float ry = card_tabs.y + static_cast<float>(row) * row_h;
            if (row > 0) {
                c.draw_line({cx + 12.0f, ry}, {cx + col_w - 12.0f, ry}, border, 1.0f);
            }
            ExpandedTab tab = static_cast<ExpandedTab>(ti);
            draw_nav_icon(c, tab, {cx + 20.0f, ry + row_h * 0.5f}, 11.5f, muted);
            draw_text_vcenter(c, tab_label(tab, lang),
                              Rect{cx + 34.0f, ry, col_w - 124.0f, row_h},
                              10.5f, FontWeight::Medium, false, white);
            int cur_m = std::max(0, std::min(4, s.settings.tab_scale_mode[ti]));
            Rect chip_t{cx + col_w - 86.0f, ry + (row_h - 22.0f) * 0.5f, 74.0f, 22.0f};
            draw_size_chip(chip_t, tab_sz_labels[cur_m], ti);
            if (s.open_size_dropdown == ti) {
                anchor_chip = chip_t;
                has_anchor = true;
            }
        }

        // Floating option strip popover for the open size dropdown
        if (has_anchor) {
            bool is_w = (s.open_size_dropdown == 100);
            bool is_h = (s.open_size_dropdown == 101);
            bool is_mail = (s.open_size_dropdown == static_cast<int>(ExpandedTab::Mail));
            float pop_w = (is_w || is_h) ? 176.0f : (is_mail ? 256.0f : 212.0f);
            float pop_h = 34.0f;
            float px = std::max(detail.x + 6.0f, std::min(detail.x + detail.w - pop_w - 6.0f,
                                                          anchor_chip.x + anchor_chip.w - pop_w));
            float py = anchor_chip.y + anchor_chip.h + 4.0f;
            if (py + pop_h > detail.y + detail.h - 2.0f) {
                py = anchor_chip.y - pop_h - 4.0f;
            }
            Rect pop{px, py, pop_w, pop_h};
            c.fill_rounded_rect(pop, 10.5f, 10.5f, 10.5f, 10.5f, tp.popover_bg);
            c.stroke_rounded_rect(pop, 10.5f, 10.5f, 10.5f, 10.5f, tp.border_strong, 1.2f);
            if (is_w) {
                draw_segmented_capsule(c, s, pop.inset(3.0f, 3.0f), comp_w_opts, 3, w_idx,
                                       HitAction::SelectIdleScaleX, nullptr, 10.0f, out_hits);
            } else if (is_h) {
                draw_segmented_capsule(c, s, pop.inset(3.0f, 3.0f), comp_h_opts, 3, h_idx,
                                       HitAction::SelectIdleScaleY, nullptr, 9.8f, out_hits);
            } else if (is_mail) {
                int ti = static_cast<int>(ExpandedTab::Mail);
                const char* mail_sz[5] = {"0.75x", "1x", "1.15x", "1.25x", "1.5x"};
                int params[5] = {ti * 5 + 0, ti * 5 + 1, ti * 5 + 4, ti * 5 + 2, ti * 5 + 3};
                int cur_m = std::max(0, std::min(4, s.settings.tab_scale_mode[ti]));
                int active_pos = (cur_m == 4) ? 2 : (cur_m >= 2 ? cur_m + 1 : cur_m);
                draw_segmented_capsule(c, s, pop.inset(3.0f, 3.0f), mail_sz, 5, active_pos,
                                       HitAction::SelectTabScale, params, 9.5f, out_hits);
            } else if (s.open_size_dropdown >= 0 && s.open_size_dropdown < 12) {
                int ti = s.open_size_dropdown;
                int params[4] = {ti * 5 + 0, ti * 5 + 1, ti * 5 + 2, ti * 5 + 3};
                int cur_m = std::max(0, std::min(3, s.settings.tab_scale_mode[ti]));
                draw_segmented_capsule(c, s, pop.inset(3.0f, 3.0f), tab_sz, 4, cur_m,
                                       HitAction::SelectTabScale, params, 9.8f, out_hits);
            }
        }
    } else if (s.settings_tab == SettingsTab::Apps) {
        draw_text_vcenter(c, tr_text(lang, "Visible Apps", "Görünür Uygulamalar"),
                          Rect{detail.x + 4.0f, detail.y, 240.0f, 15.0f},
                          10.2f, FontWeight::SemiBold, false, muted);
        Rect card_cap{detail.x, detail.y + 18.0f, detail.w, 48.0f};
        draw_glass_card(c, card_cap, 13.0f, false, false);

        draw_text_vcenter(c, tr_text(lang, "Visible Apps Count:", "Görünür Uygulama Sayısı:"),
                          Rect{card_cap.x + 14.0f, card_cap.y, 260.0f, card_cap.h},
                          11.0f, FontWeight::Medium, false, white);
        int cur_cap = sanitize_apps_max_count(s.settings.apps_max_count);
        const char* cap_lbls[3] = {"8", "12", "16"};
        const int cap_vals[3] = {8, 12, 16};
        int cur_idx = (cur_cap == 16) ? 2 : (cur_cap == 12 ? 1 : 0);
        Rect cap_seg{card_cap.x + card_cap.w - 180.0f, card_cap.y + 11.0f, 166.0f, 26.0f};
        draw_segmented_capsule(c, s, cap_seg, cap_lbls, 3, cur_idx,
                               HitAction::SelectAppsMaxCount, cap_vals, 10.2f, out_hits);

        // Clean tip explaining direct interactive bottom dock drag-and-drop reordering
        Rect card_tip{detail.x, detail.y + 80.0f, detail.w, 92.0f};
        draw_glass_card(c, card_tip, 13.0f, false, false);
        Point ic{card_tip.x + 30.0f, card_tip.y + 34.0f};
        c.fill_circle(ic, 14.0f, tp.pill_bg);
        c.stroke_circle(ic, 14.0f, tp.border_strong, 1.0f);
        c.draw_line({ic.x - 5.0f, ic.y - 2.4f}, {ic.x + 5.0f, ic.y - 2.4f}, white, 1.3f);
        c.draw_line({ic.x + 2.5f, ic.y - 4.6f}, {ic.x + 5.0f, ic.y - 2.4f}, white, 1.3f);
        c.draw_line({ic.x - 5.0f, ic.y + 2.4f}, {ic.x + 5.0f, ic.y + 2.4f}, white, 1.3f);
        c.draw_line({ic.x - 2.5f, ic.y + 4.6f}, {ic.x - 5.0f, ic.y + 2.4f}, white, 1.3f);

        draw_text_vcenter(c, tr_text(lang, "Arrange Bottom Dock Directly", "Alt Çubuğu Doğrudan Düzenleyin"),
                          Rect{card_tip.x + 54.0f, card_tip.y + 14.0f, card_tip.w - 70.0f, 18.0f},
                          11.8f, FontWeight::SemiBold, false, white);
        c.draw_text(tr_text(lang, "Tap the circular reorder button at the far right of the bottom dock, then drag icons left or right.",
                            "Alt çubuğun en sağındaki yuvarlak sıralama tuşuna basın, ardından simgeleri sağa sola sürükleyip bırakın."),
                    Rect{card_tip.x + 54.0f, card_tip.y + 35.0f, card_tip.w - 70.0f, 44.0f},
                    10.4f, FontWeight::Regular, false, muted, TextAlign::Left, true);
    } else if (s.settings_tab == SettingsTab::PikoAI) {
        draw_text_vcenter(c, "Piko AI", Rect{detail.x + 4.0f, detail.y, 180.0f, 16.0f},
                          10.2f, FontWeight::SemiBold, false, muted);
        Rect r_getk{detail.x + detail.w - 118.0f, detail.y, 114.0f, 16.0f};
        draw_text_vcenter(c, tr_text(lang, "Get key ↗", "Anahtar al ↗"), r_getk,
                          10.2f, FontWeight::Medium, false, muted, TextAlign::Right);
        add_hit(out_hits, r_getk, HitAction::OpenAiKeyUrl);

        Rect card_ai{detail.x, detail.y + 20.0f, detail.w, 150.0f};
        draw_glass_card(c, card_ai, 13.0f, false, false);

        // Row 1: Provider segmented capsule
        draw_text_vcenter(c, tr_text(lang, "Provider:", "Sağlayıcı:"),
                          Rect{card_ai.x + 14.0f, card_ai.y + 11.0f, 90.0f, 26.0f}, 11.0f, FontWeight::Medium, false, white);
        const char* provs[3] = {"Gemini", "OpenAI", "Anthropic"};
        Rect prov_cap{card_ai.x + 110.0f, card_ai.y + 11.0f, 276.0f, 26.0f};
        draw_segmented_capsule(c, s, prov_cap, provs, 3, static_cast<int>(s.settings.ai_provider),
                               HitAction::SelectAiProvider, nullptr, 10.2f, out_hits);

        c.draw_line({card_ai.x + 14.0f, card_ai.y + 49.0f}, {card_ai.x + card_ai.w - 14.0f, card_ai.y + 49.0f}, border, 1.0f);

        // Row 2: API Key
        draw_text_vcenter(c, "API Key:", Rect{card_ai.x + 14.0f, card_ai.y + 60.0f, 90.0f, 28.0f}, 11.0f, FontWeight::Medium, false, white);
        Rect r_key{card_ai.x + 110.0f, card_ai.y + 60.0f, card_ai.w - 294.0f, 28.0f};
        c.fill_rounded_rect(r_key, 8.0f, 8.0f, 8.0f, 8.0f,
                            (s.focused_text_field == 1 && s.text_select_all) ? sel_fill : tp.input_bg);
        c.stroke_rounded_rect(r_key, 8.0f, 8.0f, 8.0f, 8.0f,
                              s.focused_text_field == 1 ? tp.border_strong : border, 1.0f);
        std::string kd = s.settings.api_key.empty()
                             ? tr_text(lang, "Click and paste API key...", "Tıklayıp API anahtarı yapıştırın...")
                             : (mask_secret(s.settings.api_key) + (s.focused_text_field == 1 ? "|" : ""));
        draw_text_vcenter(c, kd, r_key.inset(10.0f, 0.0f), 10.5f, FontWeight::Regular,
                          !s.settings.api_key.empty(), s.settings.api_key.empty() ? muted : white);
        add_hit(out_hits, r_key, HitAction::EditApiKey);

        Rect r_clr{r_key.x + r_key.w + 6.0f, card_ai.y + 60.0f, 28.0f, 28.0f};
        draw_pill_btn(c, r_clr, "×", tp.pill_bg, border, muted, 12.0f);
        add_hit(out_hits, r_clr, HitAction::ClearApiKey);

        Rect r_save{r_clr.x + 34.0f, card_ai.y + 60.0f, 70.0f, 28.0f};
        draw_pill_btn(c, r_save, tr_text(lang, "Save", "Kaydet"), tp.pill_active_bg, Color{0, 0, 0, 0}, tp.pill_active_text, 10.5f);
        add_hit(out_hits, r_save, HitAction::SaveAiSettings);

        Rect r_test{r_save.x + 76.0f, card_ai.y + 60.0f, 60.0f, 28.0f};
        draw_pill_btn(c, r_test, "Test", tp.pill_bg, border, white, 10.5f);
        add_hit(out_hits, r_test, HitAction::TestAiSettings);

        c.draw_line({card_ai.x + 14.0f, card_ai.y + 100.0f}, {card_ai.x + card_ai.w - 14.0f, card_ai.y + 100.0f}, border, 1.0f);

        // Row 3: Model
        draw_text_vcenter(c, "Model:", Rect{card_ai.x + 14.0f, card_ai.y + 111.0f, 90.0f, 28.0f}, 11.0f, FontWeight::Medium, false, white);
        if (s.settings.ai_provider == AiProvider::Gemini) {
            Rect r_mod{card_ai.x + 110.0f, card_ai.y + 111.0f, 240.0f, 28.0f};
            c.fill_rounded_rect(r_mod, 8.0f, 8.0f, 8.0f, 8.0f, tp.pill_bg);
            c.stroke_rounded_rect(r_mod, 8.0f, 8.0f, 8.0f, 8.0f, border, 1.0f);
            c.fill_circle({r_mod.x + 14.0f, r_mod.y + 14.0f}, 3.5f, tp.hi);
            draw_text_vcenter(c, "Gemini 3.5 Flash-Lite",
                              Rect{r_mod.x + 24.0f, r_mod.y, r_mod.w - 32.0f, r_mod.h},
                              10.5f, FontWeight::SemiBold, true, white);
        } else {
            Rect r_mod{card_ai.x + 110.0f, card_ai.y + 111.0f, 276.0f, 28.0f};
            c.fill_rounded_rect(r_mod, 8.0f, 8.0f, 8.0f, 8.0f,
                                (s.focused_text_field == 2 && s.text_select_all) ? sel_fill : tp.input_bg);
            c.stroke_rounded_rect(r_mod, 8.0f, 8.0f, 8.0f, 8.0f,
                                  s.focused_text_field == 2 ? tp.border_strong : border, 1.0f);
            draw_text_vcenter(c, s.settings.ai_model + (s.focused_text_field == 2 ? "|" : ""),
                              r_mod.inset(10.0f, 0.0f), 10.5f, FontWeight::Regular, true, white);
            add_hit(out_hits, r_mod, HitAction::EditAiModel);
        }

        Rect card_st{detail.x, detail.y + 182.0f, detail.w, detail.h - 182.0f};
        draw_glass_card(c, card_st, 13.0f, false, false);
        std::string st_txt = tr_text(lang, "Stored locally in config.json (0600). Gemini always uses 3.5 Flash-Lite for fast replies.",
                                     "Anahtarlar yerelde (config.json) saklanır. Gemini hızlı yanıt için her zaman 3.5 Flash-Lite kullanır.");
        Color st_col = muted;
        if (s.ai_testing) {
            st_txt = tr_text(lang, "Testing connection...", "Bağlantı test ediliyor...");
            st_col = white;
        } else if (!s.ai_test_status.empty()) {
            st_txt = s.ai_test_status;
            st_col = s.ai_test_ok ? tp.hi : tp.mid;
        }
        c.fill_circle({card_st.x + 18.0f, card_st.y + 24.0f}, 3.5f, s.ai_test_ok ? tp.hi : tp.soft);
        c.draw_text(st_txt, Rect{card_st.x + 30.0f, card_st.y + 15.0f, card_st.w - 46.0f, card_st.h - 24.0f},
                    10.5f, FontWeight::Medium, false, st_col, TextAlign::Left, true);
    } else if (s.settings_tab == SettingsTab::Gmail) {
        draw_text_vcenter(c, tr_text(lang, "Gmail (App Password / IMAPS)", "Gmail (Uygulama Şifresi / IMAPS)"),
                          Rect{detail.x + 4.0f, detail.y, detail.w - 130.0f, 16.0f},
                          10.2f, FontWeight::SemiBold, false, muted);
        Rect r_apurl{detail.x + detail.w - 122.0f, detail.y, 118.0f, 16.0f};
        draw_text_vcenter(c, tr_text(lang, "Get App Pass ↗", "Şifre Al ↗"), r_apurl,
                          10.2f, FontWeight::Medium, false, muted, TextAlign::Right);
        add_hit(out_hits, r_apurl, HitAction::OpenAppPasswordUrl);

        Rect card_gm{detail.x, detail.y + 20.0f, detail.w, 152.0f};
        draw_glass_card(c, card_gm, 13.0f, false, false);

        draw_text_vcenter(c, tr_text(lang, "Email:", "E-posta:"),
                          Rect{card_gm.x + 14.0f, card_gm.y + 11.0f, 86.0f, 28.0f}, 11.0f, FontWeight::Medium, false, white);
        Rect r_em{card_gm.x + 104.0f, card_gm.y + 11.0f, card_gm.w - 118.0f, 28.0f};
        c.fill_rounded_rect(r_em, 8.0f, 8.0f, 8.0f, 8.0f,
                            (s.focused_text_field == 8 && s.text_select_all) ? sel_fill : tp.input_bg);
        c.stroke_rounded_rect(r_em, 8.0f, 8.0f, 8.0f, 8.0f,
                              s.focused_text_field == 8 ? tp.border_strong : border, 1.0f);
        std::string emd = s.settings.gmail_email.empty() ? "name@gmail.com"
                                                         : (s.settings.gmail_email + (s.focused_text_field == 8 ? "|" : ""));
        draw_text_vcenter(c, emd, r_em.inset(10.0f, 0.0f), 10.8f, FontWeight::Regular, false,
                          s.settings.gmail_email.empty() ? muted : white);
        add_hit(out_hits, r_em, HitAction::EditGmailEmail);

        c.draw_line({card_gm.x + 14.0f, card_gm.y + 50.0f}, {card_gm.x + card_gm.w - 14.0f, card_gm.y + 50.0f}, border, 1.0f);

        draw_text_vcenter(c, tr_text(lang, "App Pass:", "Uyg. Şifresi:"),
                          Rect{card_gm.x + 14.0f, card_gm.y + 61.0f, 86.0f, 28.0f}, 11.0f, FontWeight::Medium, false, white);
        Rect r_pw{card_gm.x + 104.0f, card_gm.y + 61.0f, card_gm.w - 152.0f, 28.0f};
        c.fill_rounded_rect(r_pw, 8.0f, 8.0f, 8.0f, 8.0f,
                            (s.focused_text_field == 9 && s.text_select_all) ? sel_fill : tp.input_bg);
        c.stroke_rounded_rect(r_pw, 8.0f, 8.0f, 8.0f, 8.0f,
                              s.focused_text_field == 9 ? tp.border_strong : border, 1.0f);
        std::string pwd = s.settings.gmail_app_password.empty()
                              ? tr_text(lang, "16-char Google App Password", "16 haneli Google Uygulama Şifresi")
                              : (mask_secret(s.settings.gmail_app_password) + (s.focused_text_field == 9 ? "|" : ""));
        draw_text_vcenter(c, pwd, r_pw.inset(10.0f, 0.0f), 10.5f, FontWeight::Regular,
                          !s.settings.gmail_app_password.empty(),
                          s.settings.gmail_app_password.empty() ? muted : white);
        add_hit(out_hits, r_pw, HitAction::EditGmailPassword);

        Rect r_pclr{r_pw.x + r_pw.w + 6.0f, card_gm.y + 61.0f, 28.0f, 28.0f};
        draw_pill_btn(c, r_pclr, "×", tp.pill_bg, border, muted, 12.0f);
        add_hit(out_hits, r_pclr, HitAction::ClearGmailPassword);

        c.draw_line({card_gm.x + 14.0f, card_gm.y + 101.0f}, {card_gm.x + card_gm.w - 14.0f, card_gm.y + 101.0f}, border, 1.0f);

        Rect r_sync{card_gm.x + 14.0f, card_gm.y + 112.0f, 152.0f, 28.0f};
        draw_pill_btn(c, r_sync, tr_text(lang, "Connect & Sync", "Bağlan ve Eşitle"),
                      tp.pill_active_bg, Color{0, 0, 0, 0}, tp.pill_active_text, 10.8f);
        add_hit(out_hits, r_sync, HitAction::SaveAndSyncGmail);

        if (s.mail.configured || !s.settings.gmail_email.empty()) {
            Rect r_disc{card_gm.x + 174.0f, card_gm.y + 112.0f, 120.0f, 28.0f};
            draw_pill_btn(c, r_disc, tr_text(lang, "Disconnect", "Bağlantıyı Kes"), tp.pill_bg, border, muted, 10.5f);
            add_hit(out_hits, r_disc, HitAction::DisconnectGmail);
        }

        Rect card_gst{detail.x, detail.y + 184.0f, detail.w, detail.h - 184.0f};
        draw_glass_card(c, card_gst, 13.0f, false, false);
        std::string g_st = tr_text(lang, "Requires 2-Step Verification and a 16-char App Password (not regular password).",
                                   "2 Adımlı Doğrulama açık olmalı; normal şifre değil 16 haneli Uygulama Şifresi gerekir.");
        Color g_col = muted;
        if (s.mail.loading) {
            g_st = tr_text(lang, "Connecting via IMAPS (imap.gmail.com:993)...", "IMAPS ile bağlanılıyor...");
            g_col = white;
        } else if (!s.mail.error.empty()) {
            g_st = s.mail.error;
            g_col = tp.mid;
        } else if (s.mail.connected) {
            g_st = tr_text(lang, "Connected · Primary unread: ", "Bağlı · Birincil okunmamış: ") + std::to_string(s.mail.unread_count) +
                   tr_text(lang, ", Today: ", ", Bugün: ") + std::to_string(s.mail.today_unread);
            g_col = tp.hi;
        }
        c.fill_circle({card_gst.x + 18.0f, card_gst.y + 24.0f}, 3.5f, s.mail.connected ? tp.hi : tp.soft);
        c.draw_text(g_st, Rect{card_gst.x + 30.0f, card_gst.y + 15.0f, card_gst.w - 46.0f, card_gst.h - 24.0f},
                    10.5f, FontWeight::Medium, false, g_col, TextAlign::Left, true);
    } else if (s.settings_tab == SettingsTab::Shortcuts) {
        draw_text_vcenter(c, tr_text(lang, "Global Shortcuts", "Genel Kısayollar"),
                          Rect{detail.x + 4.0f, detail.y, 240.0f, 16.0f},
                          10.2f, FontWeight::SemiBold, false, muted);
        draw_text_vcenter(c, tr_text(lang, "Click any row to change", "Değiştirmek için tıklayın"),
                          Rect{detail.x + detail.w - 220.0f, detail.y, 216.0f, 16.0f},
                          9.6f, FontWeight::Regular, false, dim, TextAlign::Right);
        Rect card_sc{detail.x, detail.y + 20.0f, detail.w, 238.0f};
        draw_glass_card(c, card_sc, 13.0f, false, false);

        struct Sc { const char* en; const char* tr; int id; };
        Sc sc[kHotkeyCount] = {
            {"Open Spotlight Search", "Spotlight Aramasını Aç", 6},
            {"Expand / Collapse", "Aç / Kapat", 1},
            {"Start / Pause Timer", "Sayacı Başlat / Durdur", 2},
            {"Start / Pause Watch", "Kronometre Başlat / Durdur", 3},
            {"Ask Piko (Screen)", "Ekranı Piko'ya Sor", 4},
            {"Hide / Show Island", "Gizle / Göster", 5},
        };
        const float row_h = card_sc.h / static_cast<float>(kHotkeyCount);
        for (int i = 0; i < kHotkeyCount; ++i) {
            float ry = card_sc.y + static_cast<float>(i) * row_h;
            Rect r_row{card_sc.x + 4.0f, ry + 2.0f, card_sc.w - 8.0f, row_h - 4.0f};
            bool rec = (s.recording_hotkey_id == sc[i].id);
            bool hov = (!rec && s.hovered_action == HitAction::StartRecordHotkey && s.hovered_param == sc[i].id);
            if (i > 0) {
                c.draw_line({card_sc.x + 14.0f, ry}, {card_sc.x + card_sc.w - 14.0f, ry}, border, 1.0f);
            }
            if (rec || hov) {
                c.fill_rounded_rect(r_row, 8.0f, 8.0f, 8.0f, 8.0f,
                                    rec ? tp.card_hover : tp.card_alt);
            }
            bool ok = s.hotkey_bound[sc[i].id];
            if (rec) {
                float pulse = 0.55f + 0.45f * std::sin(static_cast<float>(s.elapsed_anim_sec) * 6.5f);
                c.fill_circle({card_sc.x + 22.0f, ry + row_h * 0.5f}, 4.0f, Color::rgba(10, 132, 255, pulse));
            } else if (ok) {
                c.fill_circle({card_sc.x + 22.0f, ry + row_h * 0.5f}, 3.6f, tp.hi);
            } else {
                c.stroke_circle({card_sc.x + 22.0f, ry + row_h * 0.5f}, 3.6f, dim, 1.2f);
            }
            draw_text_vcenter(c, tr_text(lang, sc[i].en, sc[i].tr),
                              Rect{card_sc.x + 36.0f, ry, card_sc.w - 230.0f, row_h},
                              10.9f, FontWeight::Medium, false, white);

            std::string key_str = rec
                                      ? tr_text(lang, "Press keys... (Esc)", "Tuşlara basın... (Esc)")
                                      : format_hotkey_binding(s.settings.hotkeys[sc[i].id - 1], sc[i].id, s.is_macos);
            float kw = std::max(122.0f, c.measure_text_width(key_str, 10.0f, FontWeight::SemiBold, !rec) + 22.0f);
            Rect r_kbd{card_sc.x + card_sc.w - kw - 14.0f, ry + (row_h - 23.0f) * 0.5f, kw, 23.0f};
            c.fill_rounded_rect(r_kbd, 7.5f, 7.5f, 7.5f, 7.5f,
                                rec ? Color::rgba(10, 132, 255, 0.28f) : (hov ? tp.card_hover : tp.input_bg));
            c.stroke_rounded_rect(r_kbd, 7.5f, 7.5f, 7.5f, 7.5f,
                                  rec ? Color::rgba(10, 132, 255, 0.95f) : (hov ? tp.border_strong : border),
                                  rec ? 1.35f : 1.0f);
            draw_text_vcenter(c, key_str, r_kbd, 9.8f, FontWeight::SemiBold, !rec, white, TextAlign::Center);
            add_hit(out_hits, r_row, HitAction::StartRecordHotkey, sc[i].id);
        }

        draw_text_vcenter(c, tr_text(lang, "Click any shortcut to customize · Drop files on pill for Tray · Right-click for Quick Menu",
                                     "Değiştirmek için kısayola tıklayın · Dosyayı tepsiye sürükleyin · Sağ tık: Hızlı Menü"),
                          Rect{detail.x + 6.0f, detail.y + 264.0f, detail.w - 12.0f, 20.0f},
                          9.8f, FontWeight::Regular, false, dim, TextAlign::Center);
    } else {
        // SettingsTab::Hardware (Pure Zero-Install Native System CPU % + GPU % + GPU °C)
        Rect card_live{detail.x, detail.y, detail.w, 86.0f};
        draw_glass_card(c, card_live, 13.0f, false, s.hw.hwinfo_connected);

        c.fill_circle({card_live.x + 16.0f, card_live.y + 18.0f}, 3.6f, s.hw.hwinfo_connected ? tp.hi : tp.soft);
        const char* hw_title = s.hw.hwinfo_connected
                                   ? tr_text(lang, "System Sensors Active", "Sistem Sensörleri Aktif")
                                   : tr_text(lang, "Waiting for Sensors", "Sensörler Bekleniyor");
        draw_text_vcenter(c, hw_title,
                          Rect{card_live.x + 26.0f, card_live.y + 9.0f, 210.0f, 18.0f},
                          11.0f, FontWeight::SemiBold, false, white);
        std::string tip_str;
        if (s.hw.hwinfo_connected) {
            tip_str = s.hw.gpu_name.empty()
                          ? std::string(tr_text(lang, "Live", "Canlı Veri"))
                          : (s.hw.gpu_name + " · " + tr_text(lang, "Live", "Canlı Veri"));
        } else {
            tip_str = tr_text(lang, "Direct Windows Telemetry", "Doğrudan Sistem Verisi");
        }
        draw_text_vcenter(c, tip_str,
                          Rect{card_live.x + 236.0f, card_live.y + 9.0f, card_live.w - 250.0f, 18.0f},
                          9.5f, FontWeight::Medium, false, s.hw.hwinfo_connected ? tp.hi : dim, TextAlign::Right);

        struct LiveBox {
            const char* label;
            std::string val;
            bool enabled;
            bool has_data;
        };
        LiveBox lboxes[3] = {
            {"CPU %", (s.hw.hwinfo_connected && s.hw.has_cpu_usage) ? (std::to_string(s.hw.cpu_usage_pct) + "%") : "--%",
             s.settings.hw_show_cpu_usage, s.hw.hwinfo_connected && s.hw.has_cpu_usage},
            {"GPU %", (s.hw.hwinfo_connected && s.hw.has_gpu_usage) ? (std::to_string(s.hw.gpu_usage_pct) + "%") : "--%",
             s.settings.hw_show_gpu_usage, s.hw.hwinfo_connected && s.hw.has_gpu_usage},
            {"GPU °C", (s.hw.hwinfo_connected && s.hw.has_gpu_temp) ? (std::to_string(s.hw.gpu_temp_c) + "°C") : "--°C",
             s.settings.hw_show_gpu_temp, s.hw.hwinfo_connected && s.hw.has_gpu_temp},
        };
        const float bgap = 8.0f;
        const float bw = (card_live.w - 24.0f - bgap * 2.0f) / 3.0f;
        for (int i = 0; i < 3; ++i) {
            Rect lb{card_live.x + 12.0f + static_cast<float>(i) * (bw + bgap), card_live.y + 34.0f, bw, 42.0f};
            c.fill_rounded_rect(lb, 9.0f, 9.0f, 9.0f, 9.0f, lboxes[i].enabled ? tp.card_alt : tp.input_bg);
            c.stroke_rounded_rect(lb, 9.0f, 9.0f, 9.0f, 9.0f, lboxes[i].enabled ? tp.border_strong : border, 0.9f);
            draw_text_vcenter(c, lboxes[i].label, Rect{lb.x + 6.0f, lb.y + 4.0f, lb.w - 12.0f, 13.0f},
                              8.8f, FontWeight::SemiBold, true, lboxes[i].enabled ? muted : dim, TextAlign::Center);
            draw_text_vcenter(c, lboxes[i].val, Rect{lb.x + 6.0f, lb.y + 18.0f, lb.w - 12.0f, 19.0f},
                              13.0f, FontWeight::Bold, true,
                              lboxes[i].has_data ? white : (lboxes[i].enabled ? muted : dim), TextAlign::Center);
        }

        const float split_y = detail.y + 96.0f;
        const float split_h = detail.h - 96.0f;
        const float left_w = std::round((detail.w - 10.0f) * 0.47f);
        const float right_w = detail.w - left_w - 10.0f;
        const float right_x = detail.x + left_w + 10.0f;

        draw_text_vcenter(c, tr_text(lang, "Side Island", "Mini Ada"),
                          Rect{detail.x + 4.0f, split_y, left_w - 8.0f, 15.0f},
                          10.2f, FontWeight::SemiBold, false, muted);
        Rect card_isl{detail.x, split_y + 18.0f, left_w, split_h - 18.0f};
        draw_glass_card(c, card_isl, 13.0f, false, false);

        const float irh = card_isl.h * 0.5f;
        draw_text_vcenter(c, tr_text(lang, "Show on Compact Island", "Küçük Adada Göster"),
                          Rect{card_isl.x + 12.0f, card_isl.y, card_isl.w - 58.0f, irh},
                          10.6f, FontWeight::Medium, false, white);
        Rect r_shw{card_isl.x + card_isl.w - 44.0f, card_isl.y + (irh - 17.0f) * 0.5f, 32.0f, 17.0f};
        draw_ios_toggle(c, r_shw, s.settings.hw_show_island, tp.toggle_off);
        add_hit(out_hits, r_shw, HitAction::ToggleHwSetting, 0);

        c.draw_line({card_isl.x + 12.0f, card_isl.y + irh}, {card_isl.x + card_isl.w - 12.0f, card_isl.y + irh}, border, 1.0f);

        draw_text_vcenter(c, tr_text(lang, "Position", "Konum"),
                          Rect{card_isl.x + 12.0f, card_isl.y + irh, 80.0f, irh},
                          10.6f, FontWeight::Medium, false, white);
        const char* pos_lbls[2] = {tr_text(lang, "Left", "Sol"), tr_text(lang, "Right", "Sağ")};
        const int pos_params[2] = {6, 5};
        Rect pos_seg{card_isl.x + card_isl.w - 124.0f, card_isl.y + irh + (irh - 26.0f) * 0.5f, 112.0f, 26.0f};
        draw_segmented_capsule(c, s, pos_seg, pos_lbls, 2, s.settings.hw_on_left ? 0 : 1,
                               HitAction::ToggleHwSetting, pos_params, 10.0f, out_hits);

        draw_text_vcenter(c, tr_text(lang, "Metrics", "Göstergeler"),
                          Rect{right_x + 4.0f, split_y, right_w - 8.0f, 15.0f},
                          10.2f, FontWeight::SemiBold, false, muted);
        Rect card_met{right_x, split_y + 18.0f, right_w, split_h - 18.0f};
        draw_glass_card(c, card_met, 13.0f, false, false);

        struct MetRow { const char* en; const char* tr; bool val; int param; };
        MetRow mrows[3] = {
            {"CPU Usage (%)", "CPU Kullanımı (%)", s.settings.hw_show_cpu_usage, 1},
            {"GPU Usage (%)", "GPU Kullanımı (%)", s.settings.hw_show_gpu_usage, 3},
            {"GPU Temp (°C)", "GPU Sıcaklığı (°C)", s.settings.hw_show_gpu_temp, 4},
        };
        const float mrh = card_met.h / 3.0f;
        for (int i = 0; i < 3; ++i) {
            float ry = card_met.y + static_cast<float>(i) * mrh;
            if (i > 0) {
                c.draw_line({card_met.x + 12.0f, ry}, {card_met.x + card_met.w - 12.0f, ry}, border, 1.0f);
            }
            draw_text_vcenter(c, tr_text(lang, mrows[i].en, mrows[i].tr),
                              Rect{card_met.x + 12.0f, ry, card_met.w - 58.0f, mrh},
                              10.6f, FontWeight::Medium, false, white);
            Rect rt{card_met.x + card_met.w - 44.0f, ry + (mrh - 17.0f) * 0.5f, 32.0f, 17.0f};
            draw_ios_toggle(c, rt, mrows[i].val, tp.toggle_off);
            add_hit(out_hits, rt, HitAction::ToggleHwSetting, mrows[i].param);
        }
    }
}

} // namespace ui
} // namespace piko

#include <ul/menu/ui/ui_NxSettings.hpp>
#include <ul/menu/ui/ui_SettingsMenuLayout.hpp>
#include <ul/menu/ui/ui_MenuApplication.hpp>
#include <ul/menu/ui/ui_MainMenuLayout.hpp>
#include <ul/menu/ui/ui_Common.hpp>
#include <ul/menu/ui/ui_NxDashText.hpp>
#include <ul/util/util_String.hpp>
#include <ul/menu/nxdash_Clock.hpp>
#include <ul/menu/bt/bt_Manager.hpp>
#include <ul/nxdash/nxdash_Config.hpp>
#include <ul/acc/acc_Accounts.hpp>
#include <ul/net/net_Service.hpp>
#include <ul/ul_Result.hpp>
#include <dirent.h>
#include <sys/stat.h>
#include <unistd.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <ctime>

extern ul::menu::ui::GlobalSettings g_GlobalSettings;
extern ul::menu::ui::MenuApplication::Ref g_MenuApplication;

namespace ul::menu::ui {

    namespace {

        constexpr u32 SleepFlag_SleepsWhilePlayingMedia = BIT(0);
        constexpr u32 SleepFlag_WakesAtPowerStateChange = BIT(1);

        // ---------- look ----------

        constexpr pu::ui::Color White = { 0xFF, 0xFF, 0xFF, 0xFF };
        constexpr pu::ui::Color Dim = { 0xA9, 0xAE, 0xC4, 0xFF };
        constexpr pu::ui::Color Faint = { 0x80, 0x86, 0xA0, 0xFF };
        constexpr pu::ui::Color Accent = { 0x8F, 0xA2, 0xFF, 0xFF };
        constexpr pu::ui::Color Red = { 0xFF, 0x6B, 0x5E, 0xFF };
        constexpr pu::ui::Color Green = { 0x5B, 0xE3, 0x8A, 0xFF };

        constexpr u32 FontFoot = 24;
        constexpr u32 FontValue = 27;
        constexpr u32 FontRow = 30;
        constexpr u32 FontPage = 37;
        constexpr u32 FontTitle = 45;
        constexpr u32 FontBig = 72;

        constexpr s32 SideX = 72;
        constexpr s32 SideY = 150;
        constexpr s32 SideW = 540;
        constexpr s32 SideH = 808;
        constexpr s32 MainX = 648;
        constexpr s32 MainY = 150;
        constexpr s32 MainW = 1200;
        constexpr s32 MainH = 808;
        constexpr s32 HeadH = 104;
        constexpr s32 PadX = 44;
        constexpr s32 RowH = 84;
        constexpr s32 RowSubH = 108;
        constexpr s32 SecH = 62;
        constexpr s32 SecTop = SideY + 150;

        struct Section {
            const char *id;
            const char *key;
            const char *icon;
            pu::ui::Color color;
        };

        constexpr Section Sections[] = {
            { "general", "sec_general", "general", { 0x6F, 0x75, 0x90, 0xFF } },
            { "display", "sec_display", "display", { 0x2B, 0x6B, 0xFF, 0xFF } },
            { "bluetooth", "sec_bluetooth", "bluetooth", { 0x3D, 0x7B, 0xFF, 0xFF } },
            { "controllers", "sec_controllers", "controllers", { 0xE8, 0x40, 0x8F, 0xFF } },
            { "network", "sec_network", "network", { 0x0F, 0xB0, 0xCF, 0xFF } },
            { "battery", "sec_battery", "battery", { 0x1F, 0xA3, 0x5B, 0xFF } },
            { "storage", "sec_storage", "storage", { 0xFF, 0x8A, 0x45, 0xFF } },
            { "users", "sec_users", "users", { 0x9B, 0x5C, 0xFF, 0xFF } },
            { "nxdash", "sec_nxdash", "nxdash", { 0x5A, 0x46, 0xFF, 0xFF } },
            { "advanced", "sec_advanced", "advanced", { 0x4A, 0x4F, 0x63, 0xFF } }
        };
        constexpr s32 SectionCount = sizeof(Sections) / sizeof(Sections[0]);

        inline std::string L(const std::string &key) {
            return GetLanguageString("nx_s_" + key);
        }

        // ---------- shapes ----------

        SDL_Texture *g_Corner[4] = {};
        SDL_Texture *g_Blob = nullptr;
        bool g_ShapesReady = false;
        bool g_FontsReady = false;

        SDL_Texture *MakeAlpha(const s32 w, const s32 h, const std::function<double(s32, s32)> &fn) {
            auto surface = SDL_CreateRGBSurfaceWithFormat(0, w, h, 32, SDL_PIXELFORMAT_RGBA32);
            if(surface == nullptr) {
                return nullptr;
            }
            SDL_LockSurface(surface);
            for(s32 py = 0; py < h; py++) {
                auto row = reinterpret_cast<u8*>(surface->pixels) + py * surface->pitch;
                for(s32 px = 0; px < w; px++) {
                    row[px * 4 + 0] = 0xFF;
                    row[px * 4 + 1] = 0xFF;
                    row[px * 4 + 2] = 0xFF;
                    row[px * 4 + 3] = (u8)std::clamp(fn(px, py) * 255.0, 0.0, 255.0);
                }
            }
            SDL_UnlockSurface(surface);
            auto tex = SDL_CreateTextureFromSurface(pu::ui::render::GetMainRenderer(), surface);
            SDL_FreeSurface(surface);
            if(tex != nullptr) {
                SDL_SetTextureBlendMode(tex, SDL_BLENDMODE_BLEND);
            }
            return tex;
        }

        void EnsureShapes() {
            if(g_ShapesReady) {
                return;
            }
            g_ShapesReady = true;
            constexpr s32 R = 48;
            for(s32 c = 0; c < 4; c++) {
                const double ccx = ((c == 0) || (c == 2)) ? (double)R : 0.0;
                const double ccy = (c < 2) ? (double)R : 0.0;
                g_Corner[c] = MakeAlpha(R, R, [&](const s32 px, const s32 py) {
                    const auto dx = (px + 0.5) - ccx;
                    const auto dy = (py + 0.5) - ccy;
                    return (double)R - std::sqrt(dx * dx + dy * dy) + 0.5;
                });
            }
            g_Blob = MakeAlpha(128, 128, [](const s32 px, const s32 py) {
                const auto dx = ((px + 0.5) - 64.0) / 64.0;
                const auto dy = ((py + 0.5) - 64.0) / 64.0;
                const auto d2 = dx * dx + dy * dy;
                return (d2 >= 1.0) ? 0.0 : (1.0 - d2) * (1.0 - d2);
            });
        }

        void EnsureFonts() {
            if(g_FontsReady) {
                return;
            }
            g_FontsReady = true;
            for(const auto size: { FontFoot, FontBig }) {
                auto font = std::make_shared<pu::ttf::Font>(size);
                if(pu::ui::render::LoadSingleSharedFontInFont(font, PlSharedFontType_Standard)) {
                    pu::ui::render::AddDefaultFont(font);
                }
            }
        }

        void FillRR(pu::ui::render::Renderer::Ref &drawer, const pu::ui::Color clr, const s32 x, const s32 y, const s32 w, const s32 h, const s32 radius) {
            if((w <= 0) || (h <= 0) || (clr.a == 0)) {
                return;
            }
            EnsureShapes();
            const auto r = std::min({ radius, w / 2, h / 2 });
            if((r <= 2) || (g_Corner[0] == nullptr)) {
                drawer->RenderRectangleFill(clr, x, y, w, h);
                return;
            }
            const s32 xs[4] = { x, x + w - r, x, x + w - r };
            const s32 ys[4] = { y, y, y + h - r, y + h - r };
            for(s32 c = 0; c < 4; c++) {
                SDL_SetTextureColorMod(g_Corner[c], clr.r, clr.g, clr.b);
                drawer->RenderTexture(g_Corner[c], xs[c], ys[c], pu::ui::render::TextureRenderOptions(clr.a, r, r, {}, {}, {}));
            }
            if(w > 2 * r) {
                drawer->RenderRectangleFill(clr, x + r, y, w - 2 * r, r);
                drawer->RenderRectangleFill(clr, x + r, y + h - r, w - 2 * r, r);
            }
            if(h > 2 * r) {
                drawer->RenderRectangleFill(clr, x, y + r, w, h - 2 * r);
            }
        }

        void Glass(pu::ui::render::Renderer::Ref &drawer, const s32 x, const s32 y, const s32 w, const s32 h, const s32 r, const u8 body) {
            FillRR(drawer, { 0xFF, 0xFF, 0xFF, 58 }, x - 1, y - 1, w + 2, h + 2, r + 1);
            FillRR(drawer, { 0x14, 0x16, 0x1E, body }, x, y, w, h, r);
            FillRR(drawer, { 0xFF, 0xFF, 0xFF, 14 }, x, y, w, h, r);
            if(w > 2 * r + 8) {
                drawer->RenderRectangleFill({ 0xFF, 0xFF, 0xFF, 70 }, x + r, y + 1, w - 2 * r, 1);
                drawer->RenderRectangleFill({ 0xFF, 0xFF, 0xFF, 22 }, x + r, y + 2, w - 2 * r, 1);
            }
        }

        // The NX Dash focus lens: a lighter glass slab under the focused item
        void Lens(pu::ui::render::Renderer::Ref &drawer, const s32 x, const s32 y, const s32 w, const s32 h, const s32 r) {
            FillRR(drawer, { 0xFF, 0xFF, 0xFF, 210 }, x - 3, y - 3, w + 6, h + 6, r + 3);
            FillRR(drawer, { 0x2A, 0x2D, 0x40, 255 }, x, y, w, h, r);
            FillRR(drawer, { 0xFF, 0xFF, 0xFF, 26 }, x, y, w, h / 2, r);
        }

        inline s32 TW(pu::sdl2::Texture t) {
            return (t != nullptr) ? pu::ui::render::GetTextureWidth(t) : 0;
        }

        inline s32 TH(pu::sdl2::Texture t) {
            return (t != nullptr) ? pu::ui::render::GetTextureHeight(t) : 0;
        }

        void Draw(pu::ui::render::Renderer::Ref &drawer, pu::sdl2::Texture t, const s32 x, const s32 y, const pu::ui::Color clr) {
            if(t == nullptr) {
                return;
            }
            SDL_SetTextureColorMod(t, clr.r, clr.g, clr.b);
            drawer->RenderTexture(t, x, y, pu::ui::render::TextureRenderOptions(clr.a, {}, {}, {}, {}, {}));
            SDL_SetTextureColorMod(t, 0xFF, 0xFF, 0xFF);
        }

        void DrawSized(pu::ui::render::Renderer::Ref &drawer, pu::sdl2::Texture t, const s32 x, const s32 y, const s32 w, const s32 h, const pu::ui::Color clr) {
            if(t == nullptr) {
                return;
            }
            SDL_SetTextureColorMod(t, clr.r, clr.g, clr.b);
            drawer->RenderTexture(t, x, y, pu::ui::render::TextureRenderOptions(clr.a, w, h, {}, {}, {}));
            SDL_SetTextureColorMod(t, 0xFF, 0xFF, 0xFF);
        }

        // ---------- small helpers for the console's state ----------

        bool g_LblOk = false;
        bool g_AudOk = false;
        AudioTarget g_AudTarget = AudioTarget_Speaker;
        s32 g_VolMax = 15;

        float GetBrightness() {
            float v = 0.5f;
            if(g_LblOk) {
                lblGetCurrentBrightnessSetting(&v);
            }
            return v;
        }

        void SetBrightness(const double v) {
            if(g_LblOk) {
                lblSetCurrentBrightnessSetting((float)std::clamp(v, 0.05, 1.0));
            }
        }

        double GetVolume() {
            s32 vol = 0;
            if(g_AudOk && R_SUCCEEDED(audctlGetDefaultTarget(&g_AudTarget)) && R_SUCCEEDED(audctlGetTargetVolume(&vol, g_AudTarget))) {
                if(R_FAILED(audctlGetTargetVolumeMax(&g_VolMax)) || (g_VolMax <= 0)) {
                    g_VolMax = 15;
                }
                return (double)vol / (double)g_VolMax;
            }
            return 0.0;
        }

        void SetVolume(const double v) {
            if(g_AudOk) {
                audctlSetTargetVolume(g_AudTarget, (s32)std::lround(std::clamp(v, 0.0, 1.0) * g_VolMax));
            }
        }

        bool GetAutoBrightness() {
            bool on = false;
            if(g_LblOk) {
                lblIsAutoBrightnessControlEnabled(&on);
            }
            return on;
        }

        void SetAutoBrightness(const bool on) {
            if(g_LblOk) {
                if(on) {
                    lblEnableAutoBrightnessControl();
                }
                else {
                    lblDisableAutoBrightnessControl();
                }
            }
        }

        bool GetConfigBool(const cfg::ConfigEntryId id) {
            bool v = false;
            g_GlobalSettings.config.GetEntry(id, v);
            return v;
        }

        // nxdash.ini: replace or append one "key=value" line, keeping everything else
        void SetIni(const std::string &key, const std::string &value) {
            std::vector<std::string> lines;
            if(auto f = fopen(ul::nxdash::ConfigPath, "r")) {
                char buf[256];
                while(fgets(buf, sizeof(buf), f) != nullptr) {
                    std::string line(buf);
                    while(!line.empty() && ((line.back() == '\n') || (line.back() == '\r'))) {
                        line.pop_back();
                    }
                    lines.push_back(line);
                }
                fclose(f);
            }
            bool found = false;
            for(auto &line: lines) {
                const auto eq = line.find('=');
                if(eq == std::string::npos) {
                    continue;
                }
                auto k = line.substr(0, eq);
                while(!k.empty() && ((k.back() == ' ') || (k.back() == '\t'))) {
                    k.pop_back();
                }
                while(!k.empty() && ((k.front() == ' ') || (k.front() == '\t'))) {
                    k.erase(k.begin());
                }
                if(k == key) {
                    line = key + "=" + value;
                    found = true;
                }
            }
            if(!found) {
                lines.push_back(key + "=" + value);
            }
            if(auto f = fopen(ul::nxdash::ConfigPath, "w")) {
                for(const auto &line: lines) {
                    fprintf(f, "%s\n", line.c_str());
                }
                fclose(f);
            }
            ul::nxdash::ConfigValues()[key] = atoi(value.c_str());
            ul::nxdash::ConfigTexts()[key] = value;
        }

        u64 DirSize(const std::string &path) {
            u64 total = 0;
            if(auto d = opendir(path.c_str())) {
                while(auto e = readdir(d)) {
                    if((strcmp(e->d_name, ".") == 0) || (strcmp(e->d_name, "..") == 0)) {
                        continue;
                    }
                    const auto sub = path + "/" + e->d_name;
                    struct stat st;
                    if(stat(sub.c_str(), &st) == 0) {
                        total += S_ISDIR(st.st_mode) ? DirSize(sub) : (u64)st.st_size;
                    }
                }
                closedir(d);
            }
            return total;
        }

        void EmptyDir(const std::string &path) {
            if(auto d = opendir(path.c_str())) {
                std::vector<std::string> names;
                while(auto e = readdir(d)) {
                    if((strcmp(e->d_name, ".") != 0) && (strcmp(e->d_name, "..") != 0)) {
                        names.push_back(e->d_name);
                    }
                }
                closedir(d);
                for(const auto &n: names) {
                    const auto sub = path + "/" + n;
                    struct stat st;
                    if(stat(sub.c_str(), &st) == 0) {
                        if(S_ISDIR(st.st_mode)) {
                            EmptyDir(sub);
                            rmdir(sub.c_str());
                        }
                        else {
                            remove(sub.c_str());
                        }
                    }
                }
            }
        }

        constexpr const char *JunkDirs[] = {
            "sdmc:/atmosphere/crash_reports",
            "sdmc:/atmosphere/erpt_reports",
            "sdmc:/atmosphere/fatal_reports"
        };

        u64 JunkSize() {
            u64 total = 0;
            for(const auto d: JunkDirs) {
                total += DirSize(d);
            }
            return total;
        }

        std::string FormatSize(const s64 bytes) {
            char out[32];
            const double gb = (double)bytes / (1024.0 * 1024.0 * 1024.0);
            if(gb >= 100.0) {
                snprintf(out, sizeof(out), "%.0f GB", gb);
            }
            else if(gb >= 1.0) {
                snprintf(out, sizeof(out), "%.1f GB", gb);
            }
            else {
                snprintf(out, sizeof(out), "%.0f MB", (double)bytes / (1024.0 * 1024.0));
            }
            return out;
        }

        bool NintendoBlocked() {
            bool blocked = false;
            if(auto f = fopen("sdmc:/atmosphere/hosts/default.txt", "r")) {
                char buf[256];
                while(fgets(buf, sizeof(buf), f) != nullptr) {
                    if((buf[0] != '#') && (strstr(buf, "nintendo") != nullptr)) {
                        blocked = true;
                        break;
                    }
                }
                fclose(f);
            }
            return blocked;
        }

        std::string ConnectedSsid() {
            NifmNetworkProfileData prof = {};
            if(R_SUCCEEDED(nifmGetCurrentNetworkProfile(&prof)) && (prof.wireless_setting_data.ssid[0] != '\0')) {
                return prof.wireless_setting_data.ssid;
            }
            return "";
        }

        std::string UserName(const AccountUid &uid) {
            std::string name;
            acc::GetAccountName(uid, name);
            return name;
        }

        std::string Lower(std::string s) {
            for(auto &c: s) {
                c = (char)tolower((unsigned char)c);
            }
            return s;
        }

        // Sleep plans, written the same way the old settings rows did
        constexpr SetSysHandheldSleepPlan HandPlans[] = { SetSysHandheldSleepPlan_1Min, SetSysHandheldSleepPlan_3Min, SetSysHandheldSleepPlan_5Min, SetSysHandheldSleepPlan_10Min, SetSysHandheldSleepPlan_30Min, SetSysHandheldSleepPlan_Never };
        constexpr const char *HandKeys[] = { "sleep_1m", "sleep_3m", "sleep_5m", "sleep_10m", "sleep_30m", "never" };
        constexpr SetSysConsoleSleepPlan TvPlans[] = { SetSysConsoleSleepPlan_1Hour, SetSysConsoleSleepPlan_2Hour, SetSysConsoleSleepPlan_3Hour, SetSysConsoleSleepPlan_6Hour, SetSysConsoleSleepPlan_12Hour, SetSysConsoleSleepPlan_Never };
        constexpr const char *TvKeys[] = { "sleep_1h", "sleep_2h", "sleep_3h", "sleep_6h", "sleep_12h", "never" };

        NxSettings::Row MakeRow(const NxSettings::RowKind kind, std::function<std::string()> label) {
            NxSettings::Row r = {};
            r.kind = kind;
            r.label = label;
            r.step = 0.05;
            r.icon_bg = { 0, 0, 0, 0 };
            r.dot = false;
            r.picked = false;
            return r;
        }

        NxSettings::Row Nav(const std::string &label, std::function<std::string()> value, const std::string &page) {
            auto r = MakeRow(NxSettings::RowKind::Nav, [label]() { return label; });
            r.value = value;
            r.page = page;
            return r;
        }

        NxSettings::Row NavRun(const std::string &label, std::function<std::string()> value, std::function<void()> run) {
            auto r = MakeRow(NxSettings::RowKind::Nav, [label]() { return label; });
            r.value = value;
            r.run = run;
            return r;
        }

        NxSettings::Row Toggle(const std::string &label, std::function<bool()> get, std::function<void(bool)> set) {
            auto r = MakeRow(NxSettings::RowKind::Toggle, [label]() { return label; });
            r.get = get;
            r.set = set;
            return r;
        }

        // A toggle backed by one of uLaunch's own setting rows (its action flips the value)
        NxSettings::Row ToggleSetting(const std::string &label, std::function<bool()> get, const Setting setting) {
            return Toggle(label, get, [setting](bool) {
                SettingsRun(setting);
            });
        }

        NxSettings::Row Value(const std::string &label, std::function<std::string()> value) {
            auto r = MakeRow(NxSettings::RowKind::Value, [label]() { return label; });
            r.value = value;
            return r;
        }

        NxSettings::Row Act(const std::string &label, std::function<void()> run, const bool danger = false) {
            auto r = MakeRow(danger ? NxSettings::RowKind::Danger : NxSettings::RowKind::Action, [label]() { return label; });
            r.run = run;
            return r;
        }

        NxSettings::Row Pick(const std::string &label, const bool picked, std::function<void()> run) {
            auto r = MakeRow(NxSettings::RowKind::Pick, [label]() { return label; });
            r.picked = picked;
            r.run = run;
            return r;
        }

        NxSettings::Group G(std::vector<NxSettings::Row> rows, const std::string &title = "", const std::string &foot = "") {
            return { title, foot, NxSettings::CardKind::None, rows };
        }

        NxSettings::Group Card(const NxSettings::CardKind card, const std::string &title = "") {
            return { title, "", card, {} };
        }

        bool Confirm(const std::string &title, const std::string &text, const std::string &ok) {
            return g_MenuApplication->DisplayDialog(title, text, { ok, GetLanguageString("cancel") }, true) == 0;
        }

        void SyncClock() {
            g_MenuApplication->ShowNotification(L("clock_syncing"), 1500);
            u64 t = 0;
            std::string source;
            auto rc = nxdash::clock::FetchInternetTime(t, source);
            const auto fetched = R_SUCCEEDED(rc);
            if(fetched) {
                rc = nxdash::clock::SetConsoleTime(t);
            }
            if(R_SUCCEEDED(rc)) {
                g_MenuApplication->ShowNotification(GetLanguageString("nx_clock_synced") + " " + nxdash::clock::FormatNow(), 3000);
                return;
            }
            char code[32];
            snprintf(code, sizeof(code), " (0x%X)", rc);
            g_MenuApplication->DisplayDialog(L("datetime"), GetLanguageString(fetched ? "nx_clock_set_failed" : "nx_clock_sync_failed") + code, { GetLanguageString("ok") }, true);
        }

        void SetClockByHand() {
            SwkbdConfig swkbd;
            if(R_FAILED(swkbdCreate(&swkbd, 0))) {
                return;
            }
            swkbdConfigMakePresetDefault(&swkbd);
            swkbdConfigSetType(&swkbd, SwkbdType_All);
            swkbdConfigSetGuideText(&swkbd, GetLanguageString("nx_clock_manual_guide").c_str());
            std::string initial;
            for(const auto c: nxdash::clock::FormatNow()) {
                if(!((c == ' ') && !initial.empty() && (initial.back() == ' '))) {
                    initial += c;
                }
            }
            swkbdConfigSetInitialText(&swkbd, initial.c_str());
            swkbdConfigSetStringLenMax(&swkbd, 20);
            char input[64] = {};
            const auto rc = ShowSwkbd(&swkbd, input, sizeof(input));
            swkbdClose(&swkbd);
            if(R_FAILED(rc)) {
                return;
            }
            int d = 0, m = 0, y = 0, hh = 0, mm = 0;
            u64 t = 0;
            if((sscanf(input, "%d/%d/%d %d:%d", &d, &m, &y, &hh, &mm) == 5) && (d >= 1) && (d <= 31) && (m >= 1) && (m <= 12) && (y >= 2024) && (y <= 2099) && (hh >= 0) && (hh <= 23) && (mm >= 0) && (mm <= 59) && R_SUCCEEDED(nxdash::clock::LocalToPosix(y, m, d, hh, mm, t))) {
                const auto set_rc = nxdash::clock::SetConsoleTime(t);
                if(R_SUCCEEDED(set_rc)) {
                    g_MenuApplication->ShowNotification(GetLanguageString("nx_clock_synced") + " " + nxdash::clock::FormatNow(), 3000);
                }
                else {
                    char code[32];
                    snprintf(code, sizeof(code), " (0x%X)", set_rc);
                    g_MenuApplication->DisplayDialog(L("datetime"), GetLanguageString("nx_clock_set_failed") + code, { GetLanguageString("ok") }, true);
                }
                return;
            }
            g_MenuApplication->ShowNotification(GetLanguageString("nx_clock_manual_bad"), 3000);
        }

    }

    // ---------- element ----------

    NxSettings::NxSettings() : sec(0), in_main(false), focus(0), dirty(true), scroll(0), scroll_target(0), lens_y(0), lens_init(false), side_lens_y(SecTop), last_tick(0), refresh_t(0), held_frames(0), held_key(0), touch_was(false), show_serial(false), discovering(false), services_ok(false), acting(false) {
        EnsureFonts();
        g_LblOk = R_SUCCEEDED(lblInitialize());
        g_AudOk = R_SUCCEEDED(audctlInitialize());
        this->services_ok = true;
    }

    NxSettings::~NxSettings() {
        this->Close();
        this->ClearTextCache();
        for(auto &[name, tex]: this->icons) {
            pu::ui::render::DeleteTexture(tex);
        }
        this->icons.clear();
        if(this->services_ok) {
            if(g_LblOk) {
                lblExit();
            }
            if(g_AudOk) {
                audctlExit();
            }
            g_LblOk = false;
            g_AudOk = false;
            this->services_ok = false;
        }
    }

    void NxSettings::Close() {
        if(this->discovering) {
            bt::StopAudioDeviceDiscovery();
            this->discovering = false;
        }
    }

    void NxSettings::Reset() {
        this->Close();
        this->sec = 0;
        this->in_main = false;
        this->stack.clear();
        this->focus = 0;
        this->scroll = 0;
        this->scroll_target = 0;
        this->lens_init = false;
        this->show_serial = false;
        this->dirty = true;
        this->ClearTextCache();
    }

    void NxSettings::OpenPage(const std::string &section, const std::string &page) {
        for(s32 i = 0; i < SectionCount; i++) {
            if(section == Sections[i].id) {
                this->SetSection(i);
                this->side_lens_y = SecTop + i * SecH;
            }
        }
        this->in_main = true;
        if(!page.empty()) {
            this->Push(page);
        }
    }

    void NxSettings::Refresh() {
        this->dirty = true;
    }

    void NxSettings::ClearTextCache() {
        for(auto &[key, tex]: this->text_cache) {
            pu::ui::render::DeleteTexture(tex);
        }
        this->text_cache.clear();
    }

    pu::sdl2::Texture NxSettings::GetText(const u32 size, const std::string &text) {
        if(text.empty()) {
            return nullptr;
        }
        const auto key = std::to_string(size) + "|" + text;
        auto it = this->text_cache.find(key);
        if(it != this->text_cache.end()) {
            return it->second;
        }
        if(this->text_cache.size() > 500) {
            this->ClearTextCache();
        }
        auto tex = pu::ui::render::RenderText(pu::ui::MakeDefaultFontName(size), text, White);
        this->text_cache[key] = tex;
        return tex;
    }

    pu::sdl2::Texture NxSettings::GetIcon(const std::string &name) {
        auto it = this->icons.find(name);
        if(it != this->icons.end()) {
            return it->second;
        }
        auto tex = TryFindLoadImage("ui/Settings/NxDash/" + name);
        this->icons[name] = tex;
        return tex;
    }

    std::string NxSettings::PageTitle(const std::string &id) {
        if(id == "datetime") return L("datetime");
        if(id == "about") return L("about");
        if(id == "pair") return L("bt_pair");
        if(id == "logs") return L("logs");
        if(id == "pick:hand") return L("sleep_hand");
        if(id == "pick:tv") return L("sleep_tv");
        if(id == "pick:album") return L("captures");
        if(id == "pick:user") return L("default_user");
        if(id == "pick:nxlang") return L("menu_lang");
        if(id.rfind("bt:", 0) == 0) {
            const auto idx = (u32)atoi(id.c_str() + 3);
            const auto devs = bt::ListPairedAudioDevices();
            return (idx < devs.size()) ? std::string(devs.at(idx).name) : L("sec_bluetooth");
        }
        for(s32 i = 0; i < SectionCount; i++) {
            if(id == Sections[i].id) {
                return L(Sections[i].key);
            }
        }
        return "";
    }

    std::vector<NxSettings::Group> NxSettings::BuildPage(const std::string &id) {
        std::vector<Group> out;
        auto self = this;

        if(id == "general") {
            auto dt = Nav(L("datetime"), []() { return nxdash::clock::FormatNow(); }, "datetime");
            dt.icon = "clock";
            dt.icon_bg = { 0x2B, 0x6B, 0xFF, 0xFF };
            auto lang = NavRun(L("console_lang"), []() { return SettingsValue(Setting::ConsoleLanguage); }, []() { SettingsRun(Setting::ConsoleLanguage); });
            lang.icon = "globe";
            lang.icon_bg = { 0x3F, 0xC9, 0xA0, 0xFF };
            auto nick = NavRun(L("console_name"), []() { return SettingsValue(Setting::ConsoleNickname); }, []() { SettingsRun(Setting::ConsoleNickname); });
            nick.icon = "tag";
            nick.icon_bg = { 0x9B, 0x5C, 0xFF, 0xFF };
            auto about = Nav(L("about"), []() { return std::string(); }, "about");
            about.icon = "info";
            about.icon_bg = { 0x6F, 0x75, 0x90, 0xFF };
            out.push_back(G({ dt, lang, nick, about }));
            out.push_back(G({
                Act(L("restart"), []() {
                    if(Confirm(L("restart_q"), L("restart_info"), L("restart"))) {
                        RebootSystem();
                    }
                }),
                Act(L("power_off"), []() {
                    if(Confirm(L("power_off_q"), L("restart_info"), L("power_off"))) {
                        ShutdownSystem();
                    }
                }, true)
            }, L("power")));
        }
        else if(id == "datetime") {
            out.push_back(Card(CardKind::Clock));
            out.push_back(G({
                Act(L("clock_sync"), []() { SyncClock(); }),
                Act(L("clock_manual"), []() { SetClockByHand(); })
            }, "", L("clock_foot")));
            out.push_back(G({
                NavRun(L("time_zone"), []() { return std::string(g_GlobalSettings.timezone.name); }, []() { SettingsRun(Setting::ConsoleTimezone); })
            }));
        }
        else if(id == "about") {
            auto serial = NavRun(L("serial"), [self]() { return self->show_serial ? SettingsValue(Setting::ConsoleSerialNumber) : L("tap_to_show"); }, [self]() { self->show_serial = !self->show_serial; });
            out.push_back(G({
                Value(L("system_version"), []() { return std::string(g_GlobalSettings.fw_version.display_version); }),
                Value("Atmosphère", []() { return SettingsValue(Setting::AtmosphereFirmware); }),
                Value(L("mode"), []() { return std::string(g_GlobalSettings.ams_is_emummc ? "emuMMC" : "sysMMC"); }),
                Value(L("region"), []() { return SettingsValue(Setting::ConsoleRegion); }),
                serial,
                Value(L("battery_lot"), []() { return SettingsValue(Setting::BatteryLot); })
            }));
            out.push_back(G({
                Value("NX Dash", []() { return std::string("37"); }),
                Value("uLaunch", []() { return SettingsValue(Setting::uLaunchVersion); }),
                Value(L("audio_service"), []() { return SettingsValue(Setting::AudioService); })
            }));
        }
        else if(id == "display") {
            auto bright = MakeRow(RowKind::Slider, []() { return L("brightness"); });
            bright.sget = []() { return (double)GetBrightness(); };
            bright.sset = [](double v) { SetBrightness(v); };
            bright.step = 0.05;
            bright.slider_lo = "sunlo";
            bright.slider_hi = "sunhi";
            auto vol = MakeRow(RowKind::Slider, []() { return L("volume"); });
            vol.sget = []() { return GetVolume(); };
            vol.sset = [](double v) { SetVolume(v); };
            vol.step = 1.0 / 15.0;
            vol.slider_lo = "vollo";
            vol.slider_hi = "volhi";
            out.push_back(G({ bright, Toggle(L("auto_brightness"), []() { return GetAutoBrightness(); }, [](bool v) { SetAutoBrightness(v); }) }));
            out.push_back(G({ vol, Toggle(L("nx_sounds"), []() { return ul::nxdash::On("sounds"); }, [](bool v) { SetIni("sounds", v ? "1" : "0"); }) }));
            auto themes = NavRun(L("themes"), []() { return std::string(); }, []() { ShowThemesMenu(); });
            themes.icon = "palette";
            themes.icon_bg = { 0xE8, 0x40, 0x8F, 0xFF };
            out.push_back(G({ themes }));
        }
        else if(id == "bluetooth") {
            out.push_back(G({ ToggleSetting("Bluetooth", []() { return g_GlobalSettings.bluetooth_enabled; }, Setting::BluetoothEnabled) }));
            if(g_GlobalSettings.bluetooth_enabled) {
                const auto devs = bt::ListPairedAudioDevices();
                const auto cur = bt::GetConnectedAudioDevice();
                std::vector<Row> rows;
                for(u32 i = 0; i < devs.size(); i++) {
                    const auto connected = (cur.name[0] != '\0') && bt::AudioDevicesEqual(cur, devs.at(i));
                    auto r = Nav(devs.at(i).name, [connected]() { return connected ? L("connected") : L("not_connected"); }, "bt:" + std::to_string(i));
                    r.dot = connected;
                    rows.push_back(r);
                }
                if(rows.empty()) {
                    rows.push_back(Value(L("bt_none"), []() { return std::string(); }));
                }
                out.push_back(G(rows, L("bt_devices")));
                auto pair = Nav(L("bt_pair"), []() { return std::string(); }, "pair");
                pair.kind = RowKind::Nav;
                out.push_back(G({ pair }, "", L("bt_foot")));
            }
            else {
                Group g = G({}, "", L("bt_off_foot"));
                out.push_back(g);
            }
        }
        else if(id.rfind("bt:", 0) == 0) {
            const auto idx = (u32)atoi(id.c_str() + 3);
            const auto devs = bt::ListPairedAudioDevices();
            if(idx < devs.size()) {
                const auto dev = devs.at(idx);
                const auto cur = bt::GetConnectedAudioDevice();
                const auto connected = (cur.name[0] != '\0') && bt::AudioDevicesEqual(cur, dev);
                out.push_back(G({ Value(L("status"), [connected]() { return connected ? L("connected") : L("not_connected"); }) }));
                out.push_back(G({
                    Act(connected ? L("disconnect") : L("connect"), [dev, connected]() {
                        g_MenuApplication->ShowNotification(connected ? GetLanguageString("bt_audio_device_disconnect_start") : GetLanguageString("bt_audio_device_connect_start"));
                        const auto rc = connected ? bt::DisconnectAudioDevice(dev) : bt::ConnectAudioDevice(dev);
                        if(R_FAILED(rc)) {
                            g_MenuApplication->DisplayDialog(dev.name, L("bt_failed") + " " + util::FormatResultDisplay(rc), { GetLanguageString("ok") }, true);
                        }
                    }),
                    Act(L("forget"), [dev, self]() {
                        if(Confirm(L("forget_q"), L("forget_info"), L("forget"))) {
                            const auto rc = bt::UnpairAudioDevice(dev);
                            if(R_FAILED(rc)) {
                                g_MenuApplication->DisplayDialog(dev.name, L("bt_failed") + " " + util::FormatResultDisplay(rc), { GetLanguageString("ok") }, true);
                            }
                            else {
                                g_MenuApplication->ShowNotification(L("forgotten"));
                                self->Pop();
                            }
                        }
                    }, true)
                }));
            }
        }
        else if(id == "pair") {
            const auto devs = bt::ListDiscoveredAudioDevices();
            std::vector<Row> rows;
            for(const auto &dev: devs) {
                rows.push_back(Act(dev.name, [dev, self]() {
                    g_MenuApplication->ShowNotification(GetLanguageString("bt_audio_device_connect_start"));
                    const auto rc = bt::ConnectAudioDevice(dev);
                    if(R_FAILED(rc)) {
                        g_MenuApplication->DisplayDialog(dev.name, L("bt_failed") + " " + util::FormatResultDisplay(rc), { GetLanguageString("ok") }, true);
                    }
                    else {
                        self->Pop();
                    }
                }));
            }
            if(rows.empty()) {
                rows.push_back(Value(L("searching"), []() { return std::string(); }));
            }
            out.push_back(G(rows, "", L("pair_foot")));
        }
        else if(id == "controllers") {
            out.push_back(G({ Act(L("controllers_open"), []() { ShowController(); }) }, "", L("controllers_foot")));
            out.push_back(G({ Toggle(L("vibration"), []() {
                float v = 1.0f;
                setsysGetVibrationMasterVolume(&v);
                return v > 0.01f;
            }, [](bool on) {
                setsysSetVibrationMasterVolume(on ? 1.0f : 0.0f);
            }) }));
        }
        else if(id == "network") {
            out.push_back(G({ ToggleSetting("Wi-Fi", []() { return g_GlobalSettings.wireless_lan_enabled; }, Setting::WirelessLanEnabled) }));
            if(g_GlobalSettings.wireless_lan_enabled) {
                const auto ssid = ConnectedSsid();
                auto net = NavRun(ssid.empty() ? L("no_network") : ssid, [ssid]() { return ssid.empty() ? L("connect") : L("connected"); }, []() { ShowNetConnect(); });
                net.dot = !ssid.empty();
                out.push_back(G({
                    net,
                    Value(L("ip"), []() { return SettingsValue(Setting::IpAddress); }),
                    Value(L("mac"), []() { return SettingsValue(Setting::MacAddress); }),
                    Act(L("test_connection"), []() {
                        NifmInternetConnectionType type;
                        u32 strength = 0;
                        NifmInternetConnectionStatus status;
                        if(R_SUCCEEDED(nifmGetInternetConnectionStatus(&type, &strength, &status)) && (status == NifmInternetConnectionStatus_Connected)) {
                            g_MenuApplication->ShowNotification(L("test_ok") + " " + std::to_string(strength) + "/3", 3000);
                        }
                        else {
                            g_MenuApplication->ShowNotification(L("test_bad"), 3000);
                        }
                    })
                }, L("network")));
            }
            auto block = MakeRow(RowKind::Locked, []() { return L("nintendo_block"); });
            const auto blocked = NintendoBlocked();
            block.value = [blocked]() { return blocked ? L("on") : L("off"); };
            block.dot = blocked;
            out.push_back(G({ block }, L("protection"), L("block_foot")));
        }
        else if(id == "battery") {
            out.push_back(Card(CardKind::Battery));
            std::vector<Row> rows;
            {
                u32 hand = 0;
                for(u32 i = 0; i < 6; i++) {
                    if(HandPlans[i] == (SetSysHandheldSleepPlan)g_GlobalSettings.sleep_settings.handheld_sleep_plan) {
                        hand = i;
                    }
                }
                u32 tv = 0;
                for(u32 i = 0; i < 6; i++) {
                    if(TvPlans[i] == (SetSysConsoleSleepPlan)g_GlobalSettings.sleep_settings.console_sleep_plan) {
                        tv = i;
                    }
                }
                const std::string hk = HandKeys[hand];
                const std::string tk = TvKeys[tv];
                rows.push_back(Nav(L("sleep_hand"), [hk]() { return L(hk); }, "pick:hand"));
                rows.push_back(Nav(L("sleep_tv"), [tk]() { return L(tk); }, "pick:tv"));
            }
            out.push_back(G(rows, L("auto_sleep")));
            out.push_back(G({
                ToggleSetting(L("sleep_media"), []() { return (g_GlobalSettings.sleep_settings.flags & SleepFlag_SleepsWhilePlayingMedia) != 0; }, Setting::SleepWhilePlayingMedia),
                ToggleSetting(L("wake_dock"), []() { return (g_GlobalSettings.sleep_settings.flags & SleepFlag_WakesAtPowerStateChange) != 0; }, Setting::SleepWakesAtPowerStateChange)
            }));
        }
        else if(id == "pick:hand") {
            std::vector<Row> rows;
            for(u32 i = 0; i < 6; i++) {
                const auto plan = HandPlans[i];
                rows.push_back(Pick(L(HandKeys[i]), plan == (SetSysHandheldSleepPlan)g_GlobalSettings.sleep_settings.handheld_sleep_plan, [plan]() {
                    g_GlobalSettings.sleep_settings.handheld_sleep_plan = plan;
                    g_GlobalSettings.UpdateSleepSettings();
                }));
            }
            out.push_back(G(rows));
        }
        else if(id == "pick:tv") {
            std::vector<Row> rows;
            for(u32 i = 0; i < 6; i++) {
                const auto plan = TvPlans[i];
                rows.push_back(Pick(L(TvKeys[i]), plan == (SetSysConsoleSleepPlan)g_GlobalSettings.sleep_settings.console_sleep_plan, [plan]() {
                    g_GlobalSettings.sleep_settings.console_sleep_plan = plan;
                    g_GlobalSettings.UpdateSleepSettings();
                }));
            }
            out.push_back(G(rows));
        }
        else if(id == "storage") {
            out.push_back(Card(CardKind::StorageSd, L("sd_card")));
            out.push_back(Card(CardKind::StorageNand, L("system_memory")));
            const auto junk = JunkSize();
            out.push_back(G({
                Nav(L("captures"), []() { return g_GlobalSettings.album_storage == SetSysPrimaryAlbumStorage_SdCard ? L("sd_card") : L("system_memory"); }, "pick:album"),
                Act((junk > 0) ? (L("cleanup") + " (" + FormatSize((s64)junk) + ")") : L("cleanup_none"), [junk]() {
                    if(junk == 0) {
                        return;
                    }
                    if(Confirm(L("cleanup"), L("cleanup_info"), L("cleanup_ok"))) {
                        for(const auto d: JunkDirs) {
                            EmptyDir(d);
                        }
                        g_MenuApplication->ShowNotification(L("cleanup_done") + " " + FormatSize((s64)junk), 3000);
                    }
                })
            }, "", L("cleanup_foot")));
        }
        else if(id == "pick:album") {
            out.push_back(G({
                Pick(L("sd_card"), g_GlobalSettings.album_storage == SetSysPrimaryAlbumStorage_SdCard, []() {
                    g_GlobalSettings.album_storage = SetSysPrimaryAlbumStorage_SdCard;
                    setsysSetPrimaryAlbumStorage(g_GlobalSettings.album_storage);
                }),
                Pick(L("system_memory"), g_GlobalSettings.album_storage == SetSysPrimaryAlbumStorage_Nand, []() {
                    g_GlobalSettings.album_storage = SetSysPrimaryAlbumStorage_Nand;
                    setsysSetPrimaryAlbumStorage(g_GlobalSettings.album_storage);
                })
            }));
        }
        else if(id == "users") {
            const auto def = ul::nxdash::Text("default_user");
            out.push_back(G({
                Nav(L("default_user"), [def]() { return def.empty() ? L("always_ask") : def; }, "pick:user")
            }, "", L("default_user_foot")));
            out.push_back(G({
                Act(L("switch_user"), []() { g_MenuApplication->GetMainMenuLayout()->LogOff(); })
            }, "", L("switch_user_foot")));
            out.push_back(G({
                Toggle(L("intro"), []() { return ul::nxdash::On("intro", true); }, [](bool v) { SetIni("intro", v ? "1" : "0"); }),
                ToggleSetting(L("lock_screen"), []() { return GetConfigBool(cfg::ConfigEntryId::LockscreenEnabled); }, Setting::LockscreenEnabled)
            }));
        }
        else if(id == "pick:user") {
            const auto def = Lower(ul::nxdash::Text("default_user"));
            std::vector<Row> rows;
            std::vector<AccountUid> uids;
            acc::ListAccounts(uids);
            for(const auto &uid: uids) {
                const auto name = UserName(uid);
                if(name.empty()) {
                    continue;
                }
                rows.push_back(Pick(name, Lower(name) == def, [name]() { SetIni("default_user", name); }));
            }
            rows.push_back(Pick(L("always_ask"), def.empty(), []() { SetIni("default_user", ""); }));
            out.push_back(G(rows, "", L("default_user_foot")));
        }
        else if(id == "nxdash") {
            out.push_back(G({
                Nav(L("menu_lang"), []() { return SettingsValue(Setting::NxDashLanguage); }, "pick:nxlang")
            }));
            out.push_back(G({
                NavRun(L("hb_game"), []() { return SettingsValue(Setting::HomebrewApplicationTakeover); }, []() { SettingsRun(Setting::HomebrewApplicationTakeover); }),
                ToggleSetting(L("hb_default"), []() { return GetConfigBool(cfg::ConfigEntryId::LaunchHomebrewApplicationByDefault); }, Setting::LaunchHomebrewApplicationByDefault)
            }, "Homebrew", L("hb_foot")));
            out.push_back(G({
                ToggleSetting(L("usb_capture"), []() { return GetConfigBool(cfg::ConfigEntryId::UsbScreenCaptureEnabled); }, Setting::UsbScreenCaptureEnabled)
            }));
        }
        else if(id == "pick:nxlang") {
            const auto cur = nxt::GetProfileLanguage(g_GlobalSettings.system_status.selected_user);
            const std::pair<std::string, std::string> opts[] = { { "", L("follow_console") }, { "en", "English" }, { "es", "Español" } };
            std::vector<Row> rows;
            for(const auto &[code, label]: opts) {
                const auto c = code;
                rows.push_back(Pick(label, cur == code, [c, self]() {
                    nxt::SetProfileLanguage(g_GlobalSettings.system_status.selected_user, c);
                    nxt::ApplyProfileLanguage();
                    self->ClearTextCache();
                }));
            }
            out.push_back(G(rows));
        }
        else if(id == "advanced") {
            auto lock_row = [](const std::string &label, const bool on, const Setting setting) {
                if(on) {
                    auto r = Act(label + ": " + L("on") + " · " + L("turn_off"), [setting]() { SettingsRun(setting); }, true);
                    return r;
                }
                auto r = MakeRow(RowKind::Locked, [label]() { return label; });
                r.value = []() { return L("always_off"); };
                return r;
            };
            out.push_back(G({
                lock_row(L("sys_updates"), g_GlobalSettings.auto_update_enabled, Setting::ConsoleAutoUpdateEnabled),
                lock_row(L("send_data"), g_GlobalSettings.console_info_upload_enabled, Setting::ConsoleInformationUploadEnabled),
                lock_row(L("auto_downloads"), g_GlobalSettings.auto_app_download_enabled, Setting::AutomaticApplicationDownloadEnabled)
            }, "Nintendo", L("nintendo_foot")));
            out.push_back(G({
                ToggleSetting("USB 3.0", []() { return g_GlobalSettings.usb30_enabled; }, Setting::Usb30Enabled),
                ToggleSetting("NFC (amiibo)", []() { return g_GlobalSettings.nfc_enabled; }, Setting::NfcEnabled)
            }));
            out.push_back(G({ Nav(L("logs"), []() { return std::string(); }, "logs") }));
        }
        else if(id == "logs") {
            out.push_back(Card(CardKind::Log));
        }
        return out;
    }

    void NxSettings::EnterPage(const std::string &id) {
        if(id == "pair") {
            bt::HasDiscoveredAudioDeviceChanges();
            bt::StartAudioDeviceDiscovery();
            this->discovering = true;
        }
        else if(id == "logs") {
            this->log_lines.clear();
            if(auto f = fopen("sdmc:/ulaunch/log_uMenu.log", "r")) {
                char buf[512];
                std::vector<std::string> all;
                while(fgets(buf, sizeof(buf), f) != nullptr) {
                    std::string line(buf);
                    while(!line.empty() && ((line.back() == '\n') || (line.back() == '\r'))) {
                        line.pop_back();
                    }
                    if(line.size() > 96) {
                        line = line.substr(0, 96) + "...";
                    }
                    all.push_back(line);
                }
                fclose(f);
                const auto start = (all.size() > 22) ? (all.size() - 22) : 0;
                this->log_lines.assign(all.begin() + start, all.end());
            }
        }
    }

    void NxSettings::ExitPage(const std::string &id) {
        if((id == "pair") && this->discovering) {
            bt::StopAudioDeviceDiscovery();
            this->discovering = false;
        }
    }

    void NxSettings::Push(const std::string &id) {
        this->stack.push_back(id);
        this->focus = 0;
        this->scroll_target = 0;
        this->scroll = 0;
        this->lens_init = false;
        this->EnterPage(id);
        this->dirty = true;
    }

    void NxSettings::Pop() {
        if(this->stack.empty()) {
            this->in_main = false;
            return;
        }
        this->ExitPage(this->stack.back());
        this->stack.pop_back();
        this->focus = 0;
        this->scroll_target = 0;
        this->scroll = 0;
        this->lens_init = false;
        this->dirty = true;
    }

    void NxSettings::SetSection(const s32 new_sec) {
        while(!this->stack.empty()) {
            this->ExitPage(this->stack.back());
            this->stack.pop_back();
        }
        this->sec = (new_sec + SectionCount) % SectionCount;
        this->focus = 0;
        this->scroll = 0;
        this->scroll_target = 0;
        this->lens_init = false;
        this->dirty = true;
    }

    void NxSettings::Rebuild() {
        const auto id = this->stack.empty() ? std::string(Sections[this->sec].id) : this->stack.back();
        this->groups = this->BuildPage(id);
        this->flat.clear();
        for(auto &g: this->groups) {
            for(auto &r: g.rows) {
                if((r.kind != RowKind::Value) && (r.kind != RowKind::Locked)) {
                    this->flat.push_back(&r);
                }
            }
        }
        if(this->focus >= (s32)this->flat.size()) {
            this->focus = std::max(0, (s32)this->flat.size() - 1);
        }
        this->dirty = false;
    }

    void NxSettings::Activate(Row *row) {
        if(row == nullptr) {
            return;
        }
        // Copy what the row needs: a dialog inside the action keeps rendering, and the page must not be
        // rebuilt (freeing this row) while its action is still running
        const auto kind = row->kind;
        const auto page = row->page;
        auto run = row->run;
        auto set = row->set;
        auto get = row->get;
        this->acting = true;
        switch(kind) {
            case RowKind::Toggle: {
                if(set && get) {
                    set(!get());
                }
                g_GlobalSettings.SaveConfig();
                break;
            }
            case RowKind::Pick: {
                if(run) {
                    run();
                }
                g_GlobalSettings.SaveConfig();
                this->Pop();
                break;
            }
            case RowKind::Nav: {
                if(!page.empty()) {
                    this->acting = false;
                    this->Push(page);
                    return;
                }
                if(run) {
                    run();
                }
                break;
            }
            case RowKind::Action:
            case RowKind::Danger: {
                if(run) {
                    run();
                }
                break;
            }
            default:
                break;
        }
        this->acting = false;
        this->dirty = true;
    }

    void NxSettings::Move(const s32 dir) {
        if(!this->in_main) {
            this->SetSection(this->sec + dir);
            return;
        }
        const auto n = (s32)this->flat.size();
        if(n == 0) {
            return;
        }
        this->focus = std::clamp(this->focus + dir, 0, n - 1);
    }

    // ---------- rendering ----------

    void NxSettings::RenderSide(pu::ui::render::Renderer::Ref &drawer) {
        Glass(drawer, SideX, SideY, SideW, SideH, 34, 118);

        // Who is using it
        const auto name = UserName(g_GlobalSettings.system_status.selected_user);
        const s32 ax = SideX + 32;
        const s32 ay = SideY + 32;
        FillRR(drawer, { 0xFF, 0xFF, 0xFF, 90 }, ax - 2, ay - 2, 80, 80, 40);
        FillRR(drawer, { 0x9B, 0x46, 0xD8, 0xFF }, ax, ay, 76, 76, 38);
        FillRR(drawer, { 0xE8, 0x40, 0x8F, 0xA0 }, ax, ay, 76, 38, 38);
        const auto initial = name.empty() ? std::string("?") : name.substr(0, 1);
        auto it = this->GetText(FontPage, initial);
        Draw(drawer, it, ax + (76 - TW(it)) / 2, ay + (76 - TH(it)) / 2, White);
        auto nt = this->GetText(FontPage, name.empty() ? L("sec_users") : name);
        Draw(drawer, nt, ax + 100, ay + 2, White);
        auto ct = this->GetText(FontFoot, std::string(g_GlobalSettings.nickname.nickname));
        Draw(drawer, ct, ax + 100, ay + 46, Dim);
        drawer->RenderRectangleFill({ 0xFF, 0xFF, 0xFF, 20 }, SideX + 18, SideY + 132, SideW - 36, 1);

        // Sections
        const auto tgt = (double)(SecTop + this->sec * SecH);
        this->side_lens_y += (tgt - this->side_lens_y) * 0.3;
        if(this->in_main) {
            FillRR(drawer, { 0xFF, 0xFF, 0xFF, 30 }, SideX + 18, (s32)this->side_lens_y, SideW - 36, SecH, 20);
        }
        else {
            Lens(drawer, SideX + 18, (s32)this->side_lens_y, SideW - 36, SecH, 20);
        }
        for(s32 i = 0; i < SectionCount; i++) {
            const s32 y = SecTop + i * SecH;
            const s32 tx = SideX + 34;
            FillRR(drawer, Sections[i].color, tx, y + 9, 44, 44, 12);
            FillRR(drawer, { 0xFF, 0xFF, 0xFF, 40 }, tx, y + 9, 44, 22, 12);
            DrawSized(drawer, this->GetIcon(Sections[i].icon), tx + 8, y + 17, 28, 28, White);
            auto t = this->GetText(FontValue, L(Sections[i].key));
            Draw(drawer, t, tx + 64, y + (SecH - TH(t)) / 2, White);
            this->hits.push_back({ 0, i, SideX + 18, y, SideW - 36, SecH });
        }
    }

    s32 NxSettings::RenderCard(pu::ui::render::Renderer::Ref &drawer, const CardKind card, const s32 x, const s32 y, const s32 w) {
        s32 h = 0;
        if(card == CardKind::Clock) {
            h = 170;
            FillRR(drawer, { 0xFF, 0xFF, 0xFF, 14 }, x, y, w, h, 26);
            const auto now = ::time(nullptr);
            struct tm lt;
            localtime_r(&now, &lt);
            char tbuf[16];
            strftime(tbuf, sizeof(tbuf), "%H:%M", &lt);
            char dbuf[64];
            strftime(dbuf, sizeof(dbuf), "%A, %B %d, %Y", &lt);
            auto tt = this->GetText(FontBig, tbuf);
            Draw(drawer, tt, x + 30, y + 20, White);
            auto dt = this->GetText(FontValue, dbuf);
            Draw(drawer, dt, x + 30 + TW(tt) + 24, y + 20 + TH(tt) - TH(dt) - 10, Dim);
            auto zt = this->GetText(FontFoot, std::string(g_GlobalSettings.timezone.name));
            Draw(drawer, zt, x + 30, y + 120, Faint);
        }
        else if(card == CardKind::Battery) {
            h = 170;
            FillRR(drawer, { 0xFF, 0xFF, 0xFF, 14 }, x, y, w, h, 26);
            u32 pct = 0;
            psmGetBatteryChargePercentage(&pct);
            auto charger = PsmChargerType_Unconnected;
            psmGetChargerType(&charger);
            auto pt = this->GetText(FontBig, std::to_string(pct) + "%");
            Draw(drawer, pt, x + 30, y + 14, White);
            auto st = this->GetText(FontValue, (charger != PsmChargerType_Unconnected) ? L("charging") : L("on_battery"));
            Draw(drawer, st, x + 30 + TW(pt) + 24, y + 14 + TH(pt) - TH(st) - 10, Dim);
            const s32 bw = w - 60;
            FillRR(drawer, { 0xFF, 0xFF, 0xFF, 30 }, x + 30, y + 120, bw, 20, 10);
            const pu::ui::Color bc = (pct <= 15) ? Red : Green;
            FillRR(drawer, bc, x + 30, y + 120, std::max(20, (s32)(bw * pct / 100)), 20, 10);
        }
        else if((card == CardKind::StorageSd) || (card == CardKind::StorageNand)) {
            h = 160;
            FillRR(drawer, { 0xFF, 0xFF, 0xFF, 14 }, x, y, w, h, 26);
            const auto sid = (card == CardKind::StorageSd) ? NcmStorageId_SdCard : NcmStorageId_BuiltInUser;
            s64 total = 0;
            s64 free_sz = 0;
            nsGetTotalSpaceSize(sid, &total);
            nsGetFreeSpaceSize(sid, &free_sz);
            auto ft = this->GetText(FontTitle, FormatSize(free_sz));
            Draw(drawer, ft, x + 30, y + 20, White);
            auto of = this->GetText(FontValue, L("free_of") + " " + FormatSize(total));
            Draw(drawer, of, x + 30 + TW(ft) + 18, y + 20 + TH(ft) - TH(of) - 4, Dim);
            const s32 bw = w - 60;
            FillRR(drawer, { 0xFF, 0xFF, 0xFF, 30 }, x + 30, y + 104, bw, 20, 10);
            if(total > 0) {
                const auto used = std::max<s64>(0, total - free_sz);
                FillRR(drawer, { 0x5A, 0x46, 0xFF, 0xFF }, x + 30, y + 104, std::max(20, (s32)((double)bw * (double)used / (double)total)), 20, 10);
            }
        }
        else if(card == CardKind::Log) {
            const s32 lh = 30;
            h = 40 + std::max(1, (s32)this->log_lines.size()) * lh;
            FillRR(drawer, { 0x00, 0x00, 0x00, 70 }, x, y, w, h, 26);
            if(this->log_lines.empty()) {
                Draw(drawer, this->GetText(FontFoot, L("no_logs")), x + 26, y + 20, Dim);
            }
            for(u32 i = 0; i < this->log_lines.size(); i++) {
                const auto &line = this->log_lines.at(i);
                const auto warn = (line.find("[WARN]") != std::string::npos) || (line.find("[ERROR]") != std::string::npos);
                Draw(drawer, this->GetText(FontFoot, line), x + 26, y + 20 + i * lh, warn ? pu::ui::Color{ 0xE9, 0xB3, 0x3C, 0xFF } : Dim);
            }
        }
        return h;
    }

    void NxSettings::RenderRow(pu::ui::render::Renderer::Ref &drawer, Row &row, const s32 x, const s32 y, const s32 w, const s32 h, const bool focused) {
        s32 lx = x + 26;
        if(!row.icon.empty()) {
            FillRR(drawer, row.icon_bg, lx - 6, y + (h - 44) / 2, 44, 44, 12);
            FillRR(drawer, { 0xFF, 0xFF, 0xFF, 40 }, lx - 6, y + (h - 44) / 2, 44, 22, 12);
            DrawSized(drawer, this->GetIcon(row.icon), lx + 2, y + (h - 28) / 2, 28, 28, White);
            lx += 58;
        }
        pu::ui::Color lc = White;
        if(row.kind == RowKind::Action) {
            lc = Accent;
        }
        else if(row.kind == RowKind::Danger) {
            lc = Red;
        }
        auto lt = this->GetText(FontRow, row.label ? row.label() : "");
        std::string sub = row.sub ? row.sub() : "";
        if(sub.empty()) {
            Draw(drawer, lt, lx, y + (h - TH(lt)) / 2, lc);
        }
        else {
            Draw(drawer, lt, lx, y + 18, lc);
            Draw(drawer, this->GetText(FontFoot, sub), lx, y + 18 + TH(lt) + 2, Dim);
        }

        s32 rx = x + w - 26;
        switch(row.kind) {
            case RowKind::Nav:
            case RowKind::Value:
            case RowKind::Locked: {
                if(row.kind == RowKind::Nav) {
                    auto ch = this->GetIcon("chevron");
                    DrawSized(drawer, ch, rx - 24, y + (h - 30) / 2, 30, 30, Faint);
                    rx -= 38;
                }
                else if(row.kind == RowKind::Locked) {
                    DrawSized(drawer, this->GetIcon("lock"), rx - 26, y + (h - 28) / 2, 28, 28, Faint);
                    rx -= 40;
                }
                const auto val = row.value ? row.value() : "";
                if(!val.empty()) {
                    auto vt = this->GetText(FontValue, val);
                    const auto max_vw = std::max(80, w - (lx - x) - TW(lt) - 120);
                    const auto vw = std::min(TW(vt), max_vw);
                    const auto vh = (TW(vt) > 0) ? (TH(vt) * vw / TW(vt)) : 0;
                    SDL_SetTextureColorMod(vt, Dim.r, Dim.g, Dim.b);
                    drawer->RenderTexture(vt, rx - vw, y + (h - vh) / 2, pu::ui::render::TextureRenderOptions(255, vw, vh, {}, {}, {}));
                    SDL_SetTextureColorMod(vt, 0xFF, 0xFF, 0xFF);
                    rx -= vw + 14;
                }
                if(row.dot) {
                    FillRR(drawer, { Green.r, Green.g, Green.b, 70 }, rx - 18, y + h / 2 - 9, 18, 18, 9);
                    FillRR(drawer, Green, rx - 15, y + h / 2 - 6, 12, 12, 6);
                }
                break;
            }
            case RowKind::Toggle: {
                const auto on = row.get ? row.get() : false;
                const s32 tw = 80;
                const s32 th = 46;
                const s32 tx = rx - tw;
                const s32 ty = y + (h - th) / 2;
                FillRR(drawer, on ? Green : pu::ui::Color{ 0xFF, 0xFF, 0xFF, 42 }, tx, ty, tw, th, th / 2);
                const s32 kx = on ? (tx + tw - 42) : (tx + 4);
                FillRR(drawer, { 0x00, 0x00, 0x00, 60 }, kx, ty + 6, 38, 38, 19);
                FillRR(drawer, White, kx, ty + 4, 38, 38, 19);
                break;
            }
            case RowKind::Slider: {
                const auto v = std::clamp(row.sget ? row.sget() : 0.0, 0.0, 1.0);
                const s32 sw = 470;
                const s32 sx = rx - sw;
                DrawSized(drawer, this->GetIcon(row.slider_lo), sx, y + (h - 30) / 2, 30, 30, Dim);
                DrawSized(drawer, this->GetIcon(row.slider_hi), rx - 30, y + (h - 30) / 2, 30, 30, Dim);
                const s32 bx = sx + 50;
                const s32 bw = sw - 100;
                const s32 by = y + h / 2 - 4;
                FillRR(drawer, { 0xFF, 0xFF, 0xFF, 42 }, bx, by, bw, 8, 4);
                FillRR(drawer, White, bx, by, std::max(8, (s32)(bw * v)), 8, 4);
                const s32 kx = bx + (s32)(bw * v) - 17;
                FillRR(drawer, { 0x00, 0x00, 0x00, 70 }, kx, by - 12, 34, 34, 17);
                FillRR(drawer, White, kx, by - 14, 34, 34, 17);
                (void)focused;
                break;
            }
            case RowKind::Pick: {
                if(row.picked) {
                    DrawSized(drawer, this->GetIcon("check"), rx - 34, y + (h - 34) / 2, 34, 34, Green);
                }
                break;
            }
            default:
                break;
        }
    }

    void NxSettings::RenderMain(pu::ui::render::Renderer::Ref &drawer, const double dt) {
        Glass(drawer, MainX, MainY, MainW, MainH, 34, 118);

        // Header: back crumb and title
        const auto page_id = this->stack.empty() ? std::string(Sections[this->sec].id) : this->stack.back();
        s32 hx = MainX + PadX;
        if(!this->stack.empty()) {
            const auto parent = (this->stack.size() > 1) ? this->stack.at(this->stack.size() - 2) : std::string(Sections[this->sec].id);
            auto ch = this->GetIcon("chevron");
            if(ch != nullptr) {
                SDL_SetTextureColorMod(ch, Accent.r, Accent.g, Accent.b);
                drawer->RenderTexture(ch, hx - 6, MainY + (HeadH - 30) / 2, pu::ui::render::TextureRenderOptions(255, 30, 30, 180.0f, {}, {}));
                SDL_SetTextureColorMod(ch, 0xFF, 0xFF, 0xFF);
            }
            auto ct = this->GetText(FontValue, this->PageTitle(parent));
            Draw(drawer, ct, hx + 26, MainY + (HeadH - TH(ct)) / 2, Accent);
            this->hits.push_back({ 2, 0, hx - 10, MainY + 10, TW(ct) + 46, HeadH - 20 });
            hx += TW(ct) + 26 + 22;
        }
        auto ht = this->GetText(FontPage, this->PageTitle(page_id));
        Draw(drawer, ht, hx, MainY + (HeadH - TH(ht)) / 2, White);
        drawer->RenderRectangleFill({ 0xFF, 0xFF, 0xFF, 20 }, MainX + 2, MainY + HeadH, MainW - 4, 1);

        // Layout pass: where every group and row goes
        const s32 cx = MainX + PadX;
        const s32 cw = MainW - PadX * 2;
        const s32 top = MainY + HeadH + 1;
        const s32 bottom = MainY + MainH - 6;
        s32 y = 26;
        struct Placed {
            Row *row;
            s32 y;
            s32 h;
        };
        std::vector<Placed> placed;
        std::vector<std::pair<s32, s32>> group_boxes;
        std::vector<std::pair<s32, Group*>> titles;
        std::vector<std::pair<s32, Group*>> feet;
        std::vector<std::pair<s32, Group*>> cards;
        for(auto &g: this->groups) {
            if(!g.title.empty()) {
                titles.push_back({ y, &g });
                y += 48;
            }
            if(g.card != CardKind::None) {
                cards.push_back({ y, &g });
                y += (g.card == CardKind::Log) ? (40 + std::max<s32>(1, this->log_lines.size()) * 30) : ((g.card == CardKind::StorageSd || g.card == CardKind::StorageNand) ? 160 : 170);
                y += 22;
            }
            if(!g.rows.empty()) {
                const auto gy = y;
                for(auto &r: g.rows) {
                    const auto has_sub = r.sub && !r.sub().empty();
                    const auto h = has_sub ? RowSubH : RowH;
                    placed.push_back({ &r, y, h });
                    y += h;
                }
                group_boxes.push_back({ gy, y - gy });
                y += g.foot.empty() ? 22 : 12;
            }
            if(!g.foot.empty()) {
                feet.push_back({ y, &g });
                auto ft = this->GetText(FontFoot, g.foot);
                (void)ft;
                y += 30 * (1 + (s32)(TW(ft) / std::max(1, cw - 44))) + 26;
            }
        }
        const s32 content_h = y + 40;
        const s32 view_h = bottom - top;

        // Keep the focused row in view
        s32 fy = -1;
        s32 fh = 0;
        if(this->in_main && (this->focus < (s32)this->flat.size())) {
            for(const auto &p: placed) {
                if(p.row == this->flat.at(this->focus)) {
                    fy = p.y;
                    fh = p.h;
                }
            }
        }
        if(fy >= 0) {
            if((fy - this->scroll_target) < 20) {
                this->scroll_target = fy - 20;
            }
            if((fy + fh - this->scroll_target) > (view_h - 20)) {
                this->scroll_target = fy + fh - view_h + 20;
            }
        }
        this->scroll_target = std::clamp(this->scroll_target, 0.0, (double)std::max(0, content_h - view_h));
        this->scroll += (this->scroll_target - this->scroll) * std::min(1.0, dt * 14.0);
        const s32 oy = top - (s32)this->scroll;

        SDL_Rect clip = { MainX, top, MainW, view_h };
        SDL_RenderSetClipRect(pu::ui::render::GetMainRenderer(), &clip);

        for(const auto &[ty, g]: titles) {
            auto t = this->GetText(FontFoot, g->title);
            Draw(drawer, t, cx + 22, oy + ty + 12, Faint);
        }
        for(const auto &[cy, g]: cards) {
            this->RenderCard(drawer, g->card, cx, oy + cy, cw);
        }
        for(const auto &[gy, gh]: group_boxes) {
            FillRR(drawer, { 0xFF, 0xFF, 0xFF, 14 }, cx, oy + gy, cw, gh, 26);
        }
        // Lens under the focused row
        if(fy >= 0) {
            const auto tgt = (double)fy;
            if(!this->lens_init) {
                this->lens_init = true;
                this->lens_y = tgt;
            }
            this->lens_y += (tgt - this->lens_y) * std::min(1.0, dt * 18.0);
            Lens(drawer, cx + 4, oy + (s32)this->lens_y + 4, cw - 8, fh - 8, 20);
        }
        Row *focused = (this->in_main && (this->focus < (s32)this->flat.size())) ? this->flat.at(this->focus) : nullptr;
        for(u32 i = 0; i < placed.size(); i++) {
            const auto &p = placed.at(i);
            const auto ry = oy + p.y;
            if((ry + p.h < top) || (ry > bottom)) {
                continue;
            }
            // Separator between rows of the same group
            if((i > 0) && (placed.at(i - 1).y + placed.at(i - 1).h == p.y) && (p.row != focused) && (placed.at(i - 1).row != focused)) {
                drawer->RenderRectangleFill({ 0xFF, 0xFF, 0xFF, 20 }, cx + 26, ry, cw - 26, 1);
            }
            this->RenderRow(drawer, *p.row, cx, ry, cw, p.h, p.row == focused);
            for(u32 fi = 0; fi < this->flat.size(); fi++) {
                if(this->flat.at(fi) == p.row) {
                    this->hits.push_back({ 1, (s32)fi, cx, std::max(ry, top), cw, std::min(ry + p.h, bottom) - std::max(ry, top) });
                }
            }
        }
        for(const auto &[fy2, g]: feet) {
            const auto key = std::string("wrap|") + g->foot;
            auto it = this->text_cache.find(key);
            pu::sdl2::Texture t = nullptr;
            if(it != this->text_cache.end()) {
                t = it->second;
            }
            else {
                t = pu::ui::render::RenderText(pu::ui::MakeDefaultFontName(FontFoot), g->foot, White, cw - 44);
                this->text_cache[key] = t;
            }
            Draw(drawer, t, cx + 22, oy + fy2, Faint);
        }
        SDL_RenderSetClipRect(pu::ui::render::GetMainRenderer(), nullptr);
    }

    void NxSettings::OnRender(pu::ui::render::Renderer::Ref &drawer, const s32, const s32) {
        const auto tick = armGetSystemTick();
        double dt = (this->last_tick == 0) ? (1.0 / 60.0) : ((double)armTicksToNs(tick - this->last_tick) / 1e9);
        dt = std::clamp(dt, 0.0, 0.1);
        this->last_tick = tick;

        // Live values (clock, battery, Bluetooth) refresh once a second; Bluetooth also on its own changes
        this->refresh_t += dt;
        if(this->refresh_t > 1.0) {
            this->refresh_t = 0;
            const auto page = this->stack.empty() ? std::string(Sections[this->sec].id) : this->stack.back();
            if((page == "bluetooth") || (page.rfind("bt:", 0) == 0)) {
                if(bt::HasPairedAudioDeviceChanges() | bt::HasConnectedAudioDeviceChanges()) {
                    this->dirty = true;
                }
            }
            else if(page == "pair") {
                if(bt::HasDiscoveredAudioDeviceChanges()) {
                    this->dirty = true;
                }
            }
        }
        if(this->dirty && !this->acting) {
            this->Rebuild();
        }
        this->hits.clear();

        const s32 sw = pu::ui::render::ScreenWidth;
        const s32 sh = pu::ui::render::ScreenHeight;
        // Ambient light behind the glass
        EnsureShapes();
        drawer->RenderRectangleFill({ 0x0B, 0x0C, 0x14, 255 }, 0, 0, sw, sh);
        if(g_Blob != nullptr) {
            const struct { s32 x, y, w, h; pu::ui::Color c; } blobs[] = {
                { -360, -420, 1500, 1200, { 0x5A, 0x46, 0xFF, 150 } },
                { 1150, 120, 1200, 1100, { 0x0F, 0xB0, 0xCF, 95 } },
                { 420, 640, 1200, 900, { 0xE8, 0x40, 0x8F, 70 } }
            };
            for(const auto &b: blobs) {
                SDL_SetTextureColorMod(g_Blob, b.c.r, b.c.g, b.c.b);
                drawer->RenderTexture(g_Blob, b.x, b.y, pu::ui::render::TextureRenderOptions(b.c.a, b.w, b.h, {}, {}, {}));
            }
            SDL_SetTextureColorMod(g_Blob, 0xFF, 0xFF, 0xFF);
        }

        // Top bar
        auto title = this->GetText(FontTitle, L("title"));
        Draw(drawer, title, SideX, 58, White);
        {
            const auto now = ::time(nullptr);
            struct tm lt;
            localtime_r(&now, &lt);
            char tbuf[16];
            strftime(tbuf, sizeof(tbuf), "%H:%M", &lt);
            u32 pct = 0;
            psmGetBatteryChargePercentage(&pct);
            auto bt_ = this->GetText(FontRow, std::to_string(pct) + "%");
            const s32 bx = sw - SideX - 58;
            FillRR(drawer, White, bx, 70, 50, 26, 7);
            FillRR(drawer, { 0x0B, 0x0C, 0x14, 255 }, bx + 3, 73, 44, 20, 5);
            FillRR(drawer, (pct <= 15) ? Red : White, bx + 6, 76, std::max(4, 38 * (s32)pct / 100), 14, 3);
            FillRR(drawer, White, bx + 51, 77, 4, 12, 2);
            Draw(drawer, bt_, bx - 14 - TW(bt_), 83 - TH(bt_) / 2, White);
            auto tt = this->GetText(FontRow, tbuf);
            Draw(drawer, tt, bx - 14 - TW(bt_) - 34 - TW(tt), 83 - TH(tt) / 2, White);
        }

        this->RenderSide(drawer);
        this->RenderMain(drawer, dt);

        // Button hints
        {
            Row *f = (this->in_main && (this->focus < (s32)this->flat.size())) ? this->flat.at(this->focus) : nullptr;
            std::string a = L("hint_select");
            if((f != nullptr) && (f->kind == RowKind::Toggle)) {
                a = L("hint_toggle");
            }
            else if((f != nullptr) && (f->kind == RowKind::Slider)) {
                a = L("hint_adjust");
            }
            const std::pair<std::string, std::string> hints[] = { { "A", a }, { "B", L("hint_back") }, { "L R", L("hint_section") } };
            s32 x = sw - SideX;
            for(s32 i = 2; i >= 0; i--) {
                auto t = this->GetText(FontValue, hints[i].second);
                x -= TW(t);
                Draw(drawer, t, x, 1030 - TH(t) / 2, { 0xD8, 0xDC, 0xEC, 0xFF });
                auto bt2 = this->GetText(FontFoot, hints[i].first);
                const s32 bw = std::max(36, TW(bt2) + 18);
                x -= 10 + bw;
                FillRR(drawer, { 0xFF, 0xFF, 0xFF, 230 }, x, 1012, bw, 36, 18);
                Draw(drawer, bt2, x + (bw - TW(bt2)) / 2, 1030 - TH(bt2) / 2, { 0x14, 0x16, 0x1F, 0xFF });
                x -= 34;
            }
        }
    }

    void NxSettings::OnInput(const u64 keys_down, const u64, const u64 keys_held, const pu::ui::TouchPoint touch_pos) {
        if(this->dirty) {
            this->Rebuild();
        }
        constexpr u64 Up = HidNpadButton_Up | HidNpadButton_StickLUp;
        constexpr u64 Down = HidNpadButton_Down | HidNpadButton_StickLDown;
        constexpr u64 Left = HidNpadButton_Left | HidNpadButton_StickLLeft;
        constexpr u64 Right = HidNpadButton_Right | HidNpadButton_StickLRight;

        // Held direction repeats after a short wait
        u64 pressed = keys_down;
        const auto dir_held = keys_held & (Up | Down | Left | Right);
        if(dir_held != 0) {
            if(dir_held == this->held_key) {
                this->held_frames++;
                if((this->held_frames > 20) && ((this->held_frames % 5) == 0)) {
                    pressed |= dir_held;
                }
            }
            else {
                this->held_key = dir_held;
                this->held_frames = 0;
            }
        }
        else {
            this->held_key = 0;
            this->held_frames = 0;
        }

        Row *row = (this->in_main && (this->focus < (s32)this->flat.size())) ? this->flat.at(this->focus) : nullptr;

        if(pressed & (HidNpadButton_L | HidNpadButton_ZL)) {
            this->SetSection(this->sec - 1);
        }
        else if(pressed & (HidNpadButton_R | HidNpadButton_ZR)) {
            this->SetSection(this->sec + 1);
        }
        else if(pressed & Up) {
            this->Move(-1);
        }
        else if(pressed & Down) {
            this->Move(1);
        }
        else if(pressed & Left) {
            if((row != nullptr) && (row->kind == RowKind::Slider)) {
                row->sset(std::clamp(row->sget() - row->step, 0.0, 1.0));
            }
            else if(this->in_main) {
                if(!this->stack.empty()) {
                    this->Pop();
                }
                else {
                    this->in_main = false;
                }
            }
        }
        else if(pressed & Right) {
            if(!this->in_main) {
                this->in_main = true;
                this->focus = 0;
                this->lens_init = false;
            }
            else if((row != nullptr) && (row->kind == RowKind::Slider)) {
                row->sset(std::clamp(row->sget() + row->step, 0.0, 1.0));
            }
            else if((row != nullptr) && (row->kind == RowKind::Nav) && !row->page.empty()) {
                this->Activate(row);
            }
        }
        else if(keys_down & HidNpadButton_A) {
            if(!this->in_main) {
                this->in_main = true;
                this->focus = 0;
                this->lens_init = false;
            }
            else {
                this->Activate(row);
            }
        }
        else if(keys_down & HidNpadButton_B) {
            if(this->in_main) {
                if(!this->stack.empty()) {
                    this->Pop();
                }
                else {
                    this->in_main = false;
                }
            }
            else if(this->on_exit) {
                this->Close();
                this->on_exit();
                return;
            }
        }
        else if(keys_down & HidNpadButton_Plus) {
            if(this->on_exit) {
                this->Close();
                this->on_exit();
                return;
            }
        }

        // Touch: act on the first frame of a tap
        const auto touching = !touch_pos.IsEmpty();
        if(touching && !this->touch_was) {
            for(const auto &h: this->hits) {
                if((touch_pos.x >= h.x) && (touch_pos.x < h.x + h.w) && (touch_pos.y >= h.y) && (touch_pos.y < h.y + h.h)) {
                    if(h.kind == 0) {
                        this->SetSection(h.index);
                        this->in_main = true;
                    }
                    else if(h.kind == 2) {
                        this->Pop();
                    }
                    else if((h.kind == 1) && (h.index < (s32)this->flat.size())) {
                        this->in_main = true;
                        this->focus = h.index;
                        auto r = this->flat.at(h.index);
                        if(r->kind == RowKind::Slider) {
                            const s32 bx = MainX + PadX + (MainW - PadX * 2) - 26 - 470 + 50;
                            const s32 bw = 470 - 100;
                            r->sset(std::clamp((double)(touch_pos.x - bx) / (double)bw, 0.0, 1.0));
                        }
                        else {
                            this->Activate(r);
                        }
                    }
                    break;
                }
            }
        }
        else if(touching && this->in_main && (row != nullptr) && (row->kind == RowKind::Slider)) {
            // Dragging a slider
            const s32 bx = MainX + PadX + (MainW - PadX * 2) - 26 - 470 + 50;
            const s32 bw = 470 - 100;
            if((touch_pos.x > bx - 60) && (touch_pos.x < bx + bw + 60)) {
                row->sset(std::clamp((double)(touch_pos.x - bx) / (double)bw, 0.0, 1.0));
            }
        }
        this->touch_was = touching;
    }

}

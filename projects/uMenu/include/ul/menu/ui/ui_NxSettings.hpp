
#pragma once
#include <pu/Plutonium>
#include <functional>
#include <map>
#include <string>
#include <vector>

// NX Dash Settings: a sidebar of sections and grouped rows on the right (toggles, sliders, choices,
// pages that open inside), drawn in the Vidrio NX glass style. Replaces uLaunch's tabbed settings list.
// Rows reuse the existing setting actions (SettingsRun / SettingsValue) wherever uLaunch already had one.

namespace ul::menu::ui {

    class NxSettings : public pu::ui::elm::Element {
        public:
            enum class RowKind {
                Nav,      // opens a page or runs something, shows a value and a chevron
                Toggle,
                Slider,
                Value,    // read only
                Action,   // accent-coloured text
                Danger,   // red text
                Locked,   // read only, with a lock
                Pick      // an option inside a choice page, with a check mark
            };

            struct Row {
                RowKind kind;
                std::function<std::string()> label;
                std::function<std::string()> value;
                std::function<std::string()> sub;
                std::function<bool()> get;
                std::function<void(bool)> set;
                std::function<double()> sget;
                std::function<void(double)> sset;
                double step;
                std::function<void()> run;
                std::string page;
                std::string icon;
                pu::ui::Color icon_bg;
                bool dot;
                bool picked;
                std::string slider_lo;
                std::string slider_hi;
            };

            enum class CardKind {
                None,
                Clock,
                Battery,
                StorageSd,
                StorageNand,
                Log
            };

            struct Group {
                std::string title;
                std::string foot;
                CardKind card;
                std::vector<Row> rows;
            };

            struct HitBox {
                s32 kind;   // 0 section, 1 row, 2 back
                s32 index;
                s32 x;
                s32 y;
                s32 w;
                s32 h;
            };

        private:
            s32 sec;
            bool in_main;
            std::vector<std::string> stack;
            s32 focus;
            std::vector<Group> groups;
            std::vector<Row*> flat;
            bool dirty;
            double scroll;
            double scroll_target;
            double lens_y;
            bool lens_init;
            double side_lens_y;
            u64 last_tick;
            double refresh_t;
            s32 held_frames;
            u64 held_key;
            bool touch_was;
            std::vector<HitBox> hits;
            std::map<std::string, pu::sdl2::Texture> text_cache;
            std::map<std::string, pu::sdl2::Texture> icons;
            bool show_serial;
            bool discovering;
            bool services_ok;
            bool acting;
            std::vector<std::string> log_lines;
            std::function<void()> on_exit;

            pu::sdl2::Texture GetText(const u32 size, const std::string &text);
            pu::sdl2::Texture GetIcon(const std::string &name);
            void ClearTextCache();

            void Rebuild();
            std::vector<Group> BuildPage(const std::string &id);
            std::string PageTitle(const std::string &id);
            void Push(const std::string &id);
            void Pop();
            void Activate(Row *row);
            void SetSection(const s32 new_sec);
            void Move(const s32 dir);
            void ExitPage(const std::string &id);
            void EnterPage(const std::string &id);

            void RenderSide(pu::ui::render::Renderer::Ref &drawer);
            void RenderMain(pu::ui::render::Renderer::Ref &drawer, const double dt);
            s32 RenderCard(pu::ui::render::Renderer::Ref &drawer, const CardKind card, const s32 x, const s32 y, const s32 w);
            void RenderRow(pu::ui::render::Renderer::Ref &drawer, Row &row, const s32 x, const s32 y, const s32 w, const s32 h, const bool focused);

        public:
            NxSettings();
            ~NxSettings();
            PU_SMART_CTOR(NxSettings)

            inline void SetOnExit(std::function<void()> cb) {
                this->on_exit = cb;
            }

            void Reset();
            void OpenPage(const std::string &section, const std::string &page);
            void Refresh();
            void Close();

            s32 GetX() override {
                return 0;
            }

            s32 GetY() override {
                return 0;
            }

            s32 GetWidth() override {
                return pu::ui::render::ScreenWidth;
            }

            s32 GetHeight() override {
                return pu::ui::render::ScreenHeight;
            }

            void OnRender(pu::ui::render::Renderer::Ref &drawer, const s32 x, const s32 y) override;
            void OnInput(const u64 keys_down, const u64 keys_up, const u64 keys_held, const pu::ui::TouchPoint touch_pos) override;
    };

}

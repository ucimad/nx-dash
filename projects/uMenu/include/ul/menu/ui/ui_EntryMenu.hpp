
#pragma once
#include <ul/menu/menu_Entries.hpp>
#include <ul/ul_Result.hpp>
#include <ul/util/util_Enum.hpp>
#include <pu/Plutonium>
#include <map>
#include <ul/nxdash/nxdash_Config.hpp>
#include <cmath>

namespace ul::menu::ui {

    // NX Dash sound effects: move, not possible, confirm, open, close, shelf, hint, done
    constexpr u32 NxSfxCount = 8;

    // Reads the game's save and stores what the guide needs (sdmc:/ulaunch/nxdash_guides/<APPID>.progress.json)
    bool NxGuideSync(const u64 app_id);

    class EntryMenu : public pu::ui::elm::Element {
        public:
            struct GameOption {
                std::string group;     // section title, shown when it differs from the previous row's
                std::string label;
                std::string sub;       // one quiet line under the label (optional)
                bool danger;           // red text
                bool confirm;          // asks "press A again" before running
                s32 id;
            };
            using GameOptionCallback = std::function<void(const s32)>;
            enum class SwipeMode {
                None,
                LeftSingle,
                RightSingle,
                LeftPage,
                RightPage,
                Rewind
            };

            static constexpr u32 HorizontalSideMargin = 60;
            static constexpr u32 VerticalSideMargin = 35;
            static constexpr u32 EntryVerticalMargin = 32;
            static constexpr u32 CursorTransitionIncrementSteps = 6;

            static constexpr u32 DefaultEntrySize = 256;
            static constexpr u32 MinScalableEntrySize = DefaultEntrySize * 1.5; // Equivalent to keeping 256x256 in 1280x720 resolution (otherwise they would be too small in 1080p)
            static constexpr u32 V2MinScalableEntrySize = DefaultEntrySize; // Old scale size used in theme v2

            static constexpr u32 DefaultOverTextSideMargin = 15;
            static constexpr u32 DefaultProgressBarHeight = 25;
            static constexpr pu::ui::Color ProgressBackgroundColor = { 0, 0, 0, 215 };
            static constexpr pu::ui::Color ProgressForegroundColor = { 0, 210, 210, 215 };
            static constexpr u8 MoveOverIconAlpha = 220;
            static constexpr u32 DefaultMoveOverIconOffset = 8;
            static constexpr u32 EntryShowIncrementSteps = 4;
            static constexpr u32 EntriesSwipePageIncrementSteps = 20;
            static constexpr u32 EntriesSwipeSingleIncrementSteps = 6;
            static constexpr u32 EntriesSwipeRewindIncrementSteps = 36;

            using FocusedEntryInputPressedCallback = std::function<void(const u64)>;
            using FocusedEntryChangedCallback = std::function<void(const bool, const bool, const bool)>;
            using FocusedEntryChangeStartedCallback = std::function<void()>;

            // NX Dash callbacks into the main layout
            enum class SheetAction : u32 { Resume = 0, Close = 1, Album = 2, Library = 3, PlayOther = 4, BluetoothPair = 5, Homebrew = 6 };
            using SheetActionCallback = std::function<void(const SheetAction)>;
            using ShelfFolderCallback = std::function<void(const std::string&, const std::string&)>;

        private:
            s32 x;
            s32 y;
            u32 entry_width_count;
            u32 entry_size;
            u32 base_entry_idx_x;
            u32 cur_entry_idx;
            s32 cursor_transition_x;
            pu::ui::SigmoidIncrementer<s32> cursor_transition_x_incr;
            s32 cursor_transition_y;
            pu::ui::SigmoidIncrementer<s32> cursor_transition_y_incr;
            s32 pre_transition_base_entry_idx_x;
            s32 pre_transition_entry_idx;
            s32 after_transition_base_entry_idx_x;
            s32 after_transition_entry_idx;
            pu::sdl2::Texture cursor_over_icon;
            u32 cursor_size;
            pu::sdl2::Texture border_over_icon;
            u32 border_size;
            pu::sdl2::Texture suspended_over_icon;
            u32 suspended_size;
            pu::sdl2::Texture selected_over_icon;
            u32 selected_size;
            pu::sdl2::Texture hb_takeover_app_over_icon;
            u32 hb_takeover_app_size;
            pu::sdl2::Texture gamecard_over_icon;
            u32 gamecard_size;
            pu::sdl2::Texture corrupted_over_icon;
            u32 corrupted_size;
            pu::sdl2::Texture not_launchable_over_icon;
            u32 not_launchable_size;
            pu::sdl2::Texture needs_update_over_icon;
            u32 needs_update_size;
            std::vector<pu::sdl2::TextureHandle::Ref> entry_icons;
            std::vector<pu::sdl2::Texture> entry_over_texts;
            std::vector<float> entry_progresses;
            std::vector<u8> load_img_entry_alphas;
            std::vector<pu::ui::SigmoidIncrementer<u8>> load_img_entry_incrs;
            std::string cur_path;
            std::vector<Entry> cur_entries;
            pu::sdl2::Texture entry_info_bg;
            std::stack<u32> entry_idx_stack;
            FocusedEntryInputPressedCallback cur_entry_input_cb;
            FocusedEntryChangedCallback cur_entry_changed_cb;
            FocusedEntryChangeStartedCallback cur_entry_change_started_cb;
            SheetActionCallback sheet_action_cb;
            ShelfFolderCallback shelf_folder_cb;
            bool enabled;
            s32 selected_entry_idx;
            pu::sdl2::TextureHandle::Ref empty_entry_icon;
            pu::sdl2::TextureHandle::Ref folder_entry_icon;
            pu::sdl2::TextureHandle::Ref selected_entry_icon;
            u32 entry_h_margin;
            u32 v_side_margin;
            std::vector<Entry> entries_to_add;
            std::vector<Entry> entries_to_remove;
            u32 pending_load_img_entry_start_idx;
            u32 pending_load_img_entry_ext_idx;
            bool pending_load_img_done;
            u32 entry_page_count;
            u32 entry_total_count;
            SwipeMode swipe_mode;
            u32 entries_base_swipe_neg_offset;
            pu::ui::SigmoidIncrementer<u32> entries_base_swipe_neg_offset_incr;
            u32 extra_entry_swipe_show_h_count;

            // ---- NX Dash: shelf mode (curved row of game cases) ----
            static constexpr bool ShelfMode = true;
            double shelf_s = 0.0;
            s32 shelf_target = 0;
            bool shelf_synced = false;
            u32 shelf_hold_frames = 0;
            std::vector<u32> shelf_valid;
            std::vector<pu::sdl2::Texture> shelf_title_texts;
            std::vector<double> shelf_xs;
            double shelf_xs_u = 0.0;
            void ShelfRebuildValid();
            void ShelfClearTitles();
            void ShelfMove(const s32 dir);
            void ShelfRender(pu::ui::render::Renderer::Ref &drawer, const s32 x, const s32 y);
            void ShelfInput(const u64 keys_down, const u64 keys_held, const pu::ui::TouchPoint touch_pos);
            struct ShelfHit {
                s32 pos;
                s32 x;
                s32 y;
                s32 w;
                s32 h;
            };
            std::vector<ShelfHit> shelf_hits;
            double shelf_step_px = 40.0;
            bool shelf_touching = false;
            bool shelf_touch_moved = false;
            s32 shelf_touch_start_x = 0;
            s32 shelf_touch_last_x = 0;
            s32 shelf_touch_last_y = 0;
            s32 shelf_touch_applied = 0;
            void ShelfMoveToPos(const s32 pos);

            // ---- NX Dash: category shelves (Up/Down) ----
            enum class ShelfFilter : u32 { Games, Folder, Homebrew, System, Recent };
            struct ShelfCategory {
                std::string name;
                std::string path;
                ShelfFilter filter;
            };
            std::vector<ShelfCategory> shelf_cats;
            std::string shelf_cats_sig;
            u32 lang_gen = 0;
            bool shelf_root_loaded = false;
            bool shelf_restore_pending = false;
            s32 shelf_cat = 0;
            ShelfFilter shelf_root_filter = ShelfFilter::Games;
            std::vector<std::pair<std::string, std::string>> shelf_root_folders;
            bool shelf_root_has_hb = false;
            bool shelf_root_has_special = false;
            bool shelf_root_has_recent = false;
            std::map<std::string, s32> shelf_cat_pos;
            double shelf_vy = 0.0;
            double shelf_press = 0.0;

            // ---- NX Dash: motion (time based, so it stays even if a frame is dropped) ----
            u64 fx_last_tick = 0;
            double fx_dt = 1.0 / 60.0;
            double fx_k = 1.0;
            double fx_time = 0.0;
            double shelf_intro = 0.0;
            double shelf_intro_dir = 1.0;
            double shelf_sheen = 1.0;
            bool shelf_sheen_pending = true;
            bool tab_hl_init = false;
            bool tab_off_init = false;
            bool tab_roll_init = false;
            double tab_roll = 0.0;
            double tab_vel = 0.0;
            double resheen_t = 0.0;
            s64 tab_u = 0;
            double tab_off = 0.0;
            double tab_hl_x = 0.0;
            double tab_hl_w = 0.0;
            double sheet_sel_y = -1.0;
            inline double FxApproach(const double cur, const double target, const double rate) {
                return cur + (target - cur) * (1.0 - std::pow(1.0 - rate, this->fx_k));
            }

            // ---- NX Dash: ambient light from the focused cover ----
            SDL_Texture *amb_cur = nullptr;
            SDL_Texture *amb_prev = nullptr;
            double amb_fade = 1.0;
            s32 amb_idx = -2;
            std::string amb_path;
            bool amb_failed = false;
            bool shelf_held = false;
            std::vector<pu::sdl2::Texture> shelf_tab_texts;
            std::vector<std::string> shelf_tab_names;
            std::vector<ShelfHit> shelf_tab_hits;
            pu::sdl2::Texture shelf_empty_text = nullptr;
            void ShelfRebuildCategories();
            bool ShelfEntryMatches(const Entry &entry);
            void ShelfSwitchCategory(const s32 dir);
            void ShelfGoToCategory(const s32 idx);
            std::string ShelfCatKey();

            // ---- NX Dash: focused game info under the shelf ----
            s32 shelf_info_idx = -1;
            std::string shelf_info_path;
            pu::sdl2::Texture shelf_info_title = nullptr;
            pu::sdl2::Texture shelf_info_meta = nullptr;
            void ShelfClearInfo();
            void ShelfRenderInfo(pu::ui::render::Renderer::Ref &drawer, const s32 x, const s32 y);

            // ---- NX Dash: fast HOME (the entry list is loaded after the pause sheet is already on screen) ----
            bool defer_pending = false;
            bool defer_used = false;
            u32 defer_last_idx = 0;
            std::string defer_path;
            u32 defer_frames = 0;
            void DeferredLoadNow();
            void FocusSuspendedEntry();
            void DescribeSuspended(std::string &out_title, std::string &out_meta);
            void RenderSkeleton(pu::ui::render::Renderer::Ref &drawer, const s32 x, const s32 y);

            // ---- NX Dash: rumble and extra sounds ----
            struct Buzz {
                double at;
                double dur;
                float amp;
                float freq;
            };
            std::vector<Buzz> hap_queue;
            bool hap_init = false;
            bool hap_ok = false;
            bool hap_sets[2] = {};
            HidVibrationDeviceHandle hap_handles[4] = {};
            double hap_off_at = -1.0;
            void Haptic(const float amp, const float freq, const double dur, const double delay = 0.0);
            void HapticUpdate();
            pu::audio::Sfx nx_sfx[NxSfxCount] = {};
            bool nx_sfx_loaded = false;
            void NxSfx(const u32 which);

            // ---- NX Dash: idle camera drift ----
            double idle_t = 0.0;
            bool saver_on = false;
            double saver_step_t = 0.0;
            double saver_fade = 0.0;
            s32 saver_dir = 1;
            s32 saver_saved_pos = 0;
            void SaverStop();
            void ShelfStepSilent(const s32 dir);

            // ---- NX Dash: lock screen (after waking up on the menu) ----
            bool lock_open = false;
            double lock_anim = 0.0;
            double lock_out = -1.0;
            u64 lock_btn = 0;
            u32 lock_count = 0;
            double lock_last = 0.0;
            double lock_pop = 0.0;
            u64 lock_choice = 0;
            float lock_bright = 0.5f;
            s32 lock_vol = 0;
            s32 lock_vol_max = 15;
            u32 lock_audio_target = 0;
            bool lock_lbl_ok = false;
            bool lock_aud_ok = false;
            bool lock_svc_init = false;
            bool lock_font_ready = false;
            std::string lock_time_str;
            std::string lock_bt_str;
            pu::sdl2::Texture lock_time_tex = nullptr;
            pu::sdl2::Texture lock_date_tex = nullptr;
            pu::sdl2::Texture lock_title_tex = nullptr;
            pu::sdl2::Texture lock_played_tex = nullptr;
            pu::sdl2::Texture lock_badge_tex = nullptr;
            pu::sdl2::Texture lock_hint_tex = nullptr;
            pu::sdl2::Texture lock_bt_tex = nullptr;
            pu::sdl2::Texture lock_bt_sub_tex = nullptr;
            pu::sdl2::Texture lock_ctl_texs[2] = {};
            std::vector<pu::sdl2::Texture> lock_opt_texs;
            std::vector<pu::sdl2::Texture> lock_key_texs;
            std::vector<u64> lock_opt_keys;
            std::vector<ShelfHit> lock_hits;
            s32 lock_drag = -1;
            bool lock_touching = false;
            s32 lock_tx = 0;
            s32 lock_ty = 0;
            double lock_bt_poll = 0.0;
            s32 lock_sel = 0;
            double lock_lens_y = 0.0;
            double lock_lens_h = 0.0;
            bool lock_lens_init = false;
            bool lock_bt_connected = false;
            bool lock_bt_paired = false;
            std::string lock_bt_sub_str;
            std::string lock_hint_str;
            std::string lock_val_str[2];
            pu::sdl2::Texture lock_val_texs[2] = {};
            pu::sdl2::Texture sheet_icons_lock[7] = {};
            void LockActivate();
            void LockFree();
            void LockInput(const u64 keys_down, const pu::ui::TouchPoint touch_pos);
            void LockPress(const u64 key);
            void LockBluetooth();
            void LockSetBrightness(const float value);
            void LockSetVolume(const s32 value);
            void LockRefreshBluetooth(const bool force);
            void RenderLock(pu::ui::render::Renderer::Ref &drawer);

            // ---- NX Dash: the back of the case ----
            bool flip_open = false;
            double flip_anim = 0.0;
            pu::sdl2::Texture flip_title = nullptr;
            pu::sdl2::Texture flip_hint = nullptr;
            pu::sdl2::Texture flip_chart_title = nullptr;
            std::vector<pu::sdl2::Texture> flip_lines;
            pu::sdl2::Texture flip_days[7] = {};
            u32 flip_week[7] = {};
            pu::sdl2::TextureHandle::Ref flip_icon = nullptr;
            pu::ui::Color flip_clr = {};
            std::vector<ShelfHit> flip_hits;
            bool flip_touching = false;
            s32 flip_tx = 0;
            s32 flip_ty = 0;
            void FlipFree();
            void FlipInput(const u64 keys_down, const pu::ui::TouchPoint touch_pos);
            void RenderFlip(pu::ui::render::Renderer::Ref &drawer);

            // ---- NX Dash: "which game?" duel (Y) ----
            bool duel_open = false;
            double duel_anim = 0.0;
            double duel_spin = 1.0;
            s32 duel_pos[2] = { -1, -1 };
            s32 duel_show[2] = { -1, -1 };
            s32 duel_sel = 0;
            u32 duel_rolls = 0;
            u32 duel_tick = 0;
            double duel_tick_t = 0.0;
            bool duel_tired = false;
            pu::sdl2::Texture duel_title = nullptr;
            pu::sdl2::Texture duel_hint = nullptr;
            pu::sdl2::Texture duel_msg = nullptr;
            pu::sdl2::Texture duel_vs = nullptr;
            pu::sdl2::Texture duel_names[2] = {};
            std::vector<ShelfHit> duel_hits;
            bool duel_touching = false;
            s32 duel_tx = 0;
            s32 duel_ty = 0;
            // Bracket mode
            bool br_open = false;
            double br_anim = 0.0;
            std::vector<std::vector<s32>> br_rounds;
            s32 br_round = 0;
            s32 br_match = 0;
            s32 br_sel = 0;
            s32 br_picked = 0;
            s32 br_champ = -1;
            double br_pop = 0.0;
            double br_launch_t = 0.0;
            s32 br_launch_pos = -1;
            pu::sdl2::Texture br_title = nullptr;
            pu::sdl2::Texture br_sub = nullptr;
            pu::sdl2::Texture br_hint = nullptr;
            pu::sdl2::Texture br_vs = nullptr;
            pu::sdl2::Texture br_names[2] = {};
            std::string br_hint_str;
            std::string br_title_str;
            std::vector<ShelfHit> br_hits;
            bool br_touching = false;
            s32 br_tx = 0;
            s32 br_ty = 0;
            void BracketFree();
            void BracketOpen();
            void BracketRefreshMatch();
            void BracketPick();
            void BracketUndo();
            void BracketPlay();
            void BracketInput(const u64 keys_down, const pu::ui::TouchPoint touch_pos);
            void RenderBracket(pu::ui::render::Renderer::Ref &drawer);
            void DuelOpen();
            void DuelRoll();
            void DuelFree();
            void DuelClose(const bool pick);
            void DuelInput(const u64 keys_down, const pu::ui::TouchPoint touch_pos);
            void RenderDuel(pu::ui::render::Renderer::Ref &drawer);

            // NX Dash: per-game options (X), a glass sheet with grouped quiet rows
            bool gopt_open = false;
            double gopt_anim = 0.0;
            s32 gopt_sel = 0;
            s32 gopt_confirm = -1;
            double gopt_ly = 0.0;
            bool gopt_ly_init = false;
            bool gopt_touching = false;
            s32 gopt_tx = 0;
            s32 gopt_ty = 0;
            std::vector<ShelfHit> gopt_hits;
            std::vector<GameOption> gopt_items;
            GameOptionCallback gopt_cb;
            pu::sdl2::TextureHandle::Ref gopt_icon;
            pu::sdl2::Texture gopt_title = nullptr;
            pu::sdl2::Texture gopt_info = nullptr;
            pu::sdl2::Texture gopt_hint = nullptr;
            pu::sdl2::Texture gopt_sure = nullptr;
            std::vector<pu::sdl2::Texture> gopt_labels;
            std::vector<pu::sdl2::Texture> gopt_subs;
            std::vector<pu::sdl2::Texture> gopt_groups;
            void GameOptionsFree();
            void GameOptionsInput(const u64 keys_down, const pu::ui::TouchPoint touch_pos);
            void GameOptionsChoose(const s32 idx);
            void RenderGameOptions(pu::ui::render::Renderer::Ref &drawer);
            pu::sdl2::TextureHandle::Ref IconForPos(const s32 pos, const bool load);

            // ---- NX Dash: easter eggs ----
            double domino_t = -1.0;
            u32 rs_last_dir = 0;
            u32 rs_steps = 0;
            s32 rs_sign = 0;
            double rs_last_t = 0.0;
            bool tip_combo_down = false;
            std::vector<s8> collector;
            u32 collector_next = 0;
            bool pdm_init = false;
            bool pdm_ok = false;
            u32 QueryLaunches(const Entry &entry, u64 *out_seconds = nullptr, s64 *out_last_posix = nullptr);

            // ---- NX Dash: "12 / 68" position counter ----
            pu::sdl2::Texture shelf_count_tex = nullptr;
            s32 shelf_count_key = -1;

            // ---- NX Dash: launch transition ----
            double launch_t = -1.0;
            double launch_cx = 0.0;
            double launch_cy = 0.0;
            double launch_s = 0.0;
            pu::sdl2::TextureHandle::Ref launch_icon = nullptr;
            bool sheet_intro_dim = false;

            // ---- NX Dash: HOME game sheet ----
            bool sheet_checked = false;
            bool sheet_open = false;
            double sheet_anim = 0.0;
            s32 sheet_sel = 0;
            std::vector<u32> sheet_actions;
            std::vector<pu::sdl2::Texture> sheet_opt_texts;
            pu::sdl2::Texture sheet_title = nullptr;
            pu::sdl2::Texture sheet_meta = nullptr;
            pu::sdl2::Texture sheet_badge = nullptr;
            pu::sdl2::Texture sheet_time = nullptr;
            pu::sdl2::Texture sheet_hint = nullptr;
            std::vector<ShelfHit> sheet_hits;
            bool sheet_touching = false;
            s32 sheet_touch_x = 0;
            s32 sheet_touch_y = 0;
            void SheetOpen();
            void SheetFree();
            void SheetInput(const u64 keys_down, const pu::ui::TouchPoint touch_pos);
            void SheetExecute(const u32 action);
            // Pause panel: 0 continue, 1 icon row, 2 play something else
            s32 sheet_zone = 0;          // 0 continue, 1 icons, 2 other games, 3 brightness, 4 volume
            pu::sdl2::Texture sheet_ctl_texs[2] = {};
            pu::sdl2::Texture sheet_ctl_val_texs[2] = {};
            std::string sheet_ctl_val_str[2];
            s32 sheet_ctl_tx = 0;
            s32 sheet_ctl_tw = 1;
            void NxReadControls();
            bool SheetAdjustControl(const s32 zone, const s32 dir);
            void SheetSetControlFromX(const s32 zone, const s32 x);
            inline std::vector<s32> SheetZoneOrder() {
                std::vector<s32> order = { 0, 1, 3, 4 };
                if(!this->sheet_other_ids.empty()) {
                    order.push_back(2);
                }
                return order;
            }
            s32 sheet_icon_sel = 0;
            s32 sheet_other_sel = 0;
            double sheet_lx = 0.0;
            double sheet_ly = 0.0;
            double sheet_lw = 0.0;
            double sheet_lh = 0.0;
            bool sheet_lens_init = false;
            pu::sdl2::Texture sheet_cont_tex = nullptr;
            pu::sdl2::Texture sheet_other_label = nullptr;
            pu::sdl2::Texture sheet_icon_label = nullptr;
            std::string sheet_icon_label_str;
            std::string sheet_hint_str;
            pu::sdl2::Texture sheet_icons[13] = {};
            // PICO PARK 2: the guide button becomes a message that opens a green terminal:
            // pick 2 or more names and a roulette decides whose fault it was
            bool kai_open = false;
            double kai_t = 0.0;
            s32 kai_mode = 0;          // 0 picking names, 1 spinning / verdict
            s32 kai_cursor = 0;
            std::vector<std::string> kai_names;
            std::vector<bool> kai_picked;
            std::vector<std::string> kai_phrases;
            std::vector<s32> kai_pool;     // indices of the picked names
            std::vector<double> kai_steps; // when each roulette step happens
            double kai_spin_t = 0.0;
            s32 kai_start = 0;
            s32 kai_phrase_start = 0;
            std::map<std::string, pu::sdl2::Texture> kai_tex;
            bool KaiGame();
            void KaiOpen();
            void KaiClose();
            void KaiLoad();
            void KaiSave();
            void KaiSpin();
            void KaiAddName();
            void KaiInput(const u64 keys_down, const pu::ui::TouchPoint touch_pos);
            pu::sdl2::Texture KaiText(const pu::ui::DefaultFontSize size, const std::string &text);
            void RenderKai(pu::ui::render::Renderer::Ref &drawer);
            bool sheet_icons_loaded = false;
            std::vector<u64> sheet_other_ids;
            std::vector<pu::sdl2::TextureHandle::Ref> sheet_other_icons;
            std::vector<std::string> sheet_other_names;
            u64 sheet_play_other = 0;
            std::string sheet_bt_name;
            bool sheet_bt_connected = false;
            bool sheet_bt_paired = false;
            double sheet_bt_poll = 0.0;
            void SheetActivate();
            // Bluetooth: one shared request state for the panel and the lock screen
            enum class BtState { Idle, Connected, Connecting, Disconnecting, Failed };
            bool bt_pending = false;
            bool bt_pending_connect = false;
            BtdrvAddress bt_pending_addr = {};
            std::string bt_pending_name;
            double bt_pending_t = 0.0;
            BtdrvAddress bt_failed_addr = {};
            double bt_failed_t = 0.0;
            void BtRequest(const BtmAudioDevice &dev, const bool connect);
            void BtUpdate();
            BtState BtStateFor(const BtmAudioDevice &dev);
            bool sheet_bt_open = false;
            s32 sheet_bt_sel = 0;
            double sheet_btl_y = 0.0;
            bool sheet_btl_init = false;
            std::vector<BtmAudioDevice> sheet_bt_devs;
            std::vector<pu::sdl2::Texture> sheet_bt_dev_texs;
            std::string sheet_bt_devs_sig;
            pu::sdl2::Texture sheet_bt_title_tex = nullptr;
            pu::sdl2::Texture sheet_bt_pair_tex = nullptr;
            pu::sdl2::Texture sheet_bt_none_tex = nullptr;
            pu::sdl2::Texture sheet_bt_st_texs[4] = {};
            void SheetBtOpen();
            void SheetBtActivate();
            void SheetBtInput(const u64 keys_down);
            void SheetRenderBluetooth(pu::ui::render::Renderer::Ref &drawer, const s32 ix, const s32 iw, const s32 y0, const s32 hint_y, const double a, const std::function<u8(double)> &ca);
            void SheetRefreshBluetooth();
            // Guide: per-game notes read from sdmc:/ulaunch/nxdash_guides/<APPID>.json
            struct GuideRow {
                std::string text;
                std::string sub;
                std::string zone;
                std::string pos;    // where in the area: NW N NE W C E SW S SE, comma separated
                std::string mark;
                std::vector<std::string> hints;
                std::string id;
                bool manual = false;
            };
            struct GuideTab {
                std::string title;
                std::vector<GuideRow> rows;
            };
            struct GuideRowTex {
                pu::sdl2::Texture title = nullptr;
                pu::sdl2::Texture zone = nullptr;
                std::vector<pu::sdl2::Texture> sub;
                std::vector<std::vector<pu::sdl2::Texture>> hints;
            };
            bool guide_avail = false;
            std::string guide_status;
            std::vector<std::vector<std::string>> guide_stats;
            std::vector<GuideTab> guide_tabs;
            bool sheet_guide_open = false;
            bool guide_sync_failed = false;
            bool guide_has_save = false;
            std::vector<std::string> guide_checks;
            std::string guide_hint_line;
            void GuideToggleCheck();
            std::string guide_sync_str;
            s32 guide_tab = 0;
            s32 guide_sel = 0;
            s32 guide_built_tab = -1;
            std::vector<s32> guide_rev;
            double guide_ly = 0.0;
            double guide_lh = 0.0;
            double guide_scroll = 0.0;
            double guide_tx = 0.0;
            double guide_tw = 0.0;
            bool guide_init = false;
            double sheet_pw = 640.0;
            pu::sdl2::Texture guide_icon = nullptr;
            pu::sdl2::Texture guide_title_tex = nullptr;
            pu::sdl2::Texture guide_game_tex = nullptr;
            pu::sdl2::Texture guide_status_tex = nullptr;
            pu::sdl2::Texture guide_lr_tex = nullptr;
            pu::sdl2::Texture guide_more_tex = nullptr;
            std::string guide_more_str;
            std::vector<pu::sdl2::Texture> guide_stat_texs;
            std::vector<pu::sdl2::Texture> guide_tab_texs;
            std::vector<GuideRowTex> guide_row_texs;
            void GuideLoad(const u64 app_id);
            // Icon row: album, library, (guide), bluetooth, close
            // Icon ids: 0 homebrew menu, 1 home (library), 2 guide, 3 bluetooth, 4 close game.
            // On screen: home first, then homebrew, guide (when the game has one), bluetooth, close.
            inline s32 SheetIconCount() {
                return (this->guide_avail || this->KaiGame()) ? 5 : 4;
            }
            inline s32 SheetIconId(const s32 slot) {
                static constexpr s32 Order[5] = { 1, 0, 2, 3, 4 };
                s32 k = 0;
                for(const auto id : Order) {
                    if((id == 2) && !this->guide_avail && !this->KaiGame()) {
                        continue;
                    }
                    if(k == slot) {
                        return id;
                    }
                    k++;
                }
                return 4;
            }
            void GuideFreeTextures();
            void GuideFreeRows();
            void GuideBuildRows();
            void GuideOpen();
            void GuideRefresh(const bool keep_place, const bool do_sync = true);
            void GuideSetTab(const s32 tab);
            void GuideActivate();
            void GuideInput(const u64 keys_down);
            void SheetRenderGuide(pu::ui::render::Renderer::Ref &drawer, const s32 px, const s32 py, const s32 pw, const s32 ph, const double a, const std::function<u8(double)> &ca);

            inline bool IsNotInSwipe() {
                return this->swipe_mode == SwipeMode::None;
            }

            inline bool IsNotInLargeSwipe() {
                return (this->swipe_mode != SwipeMode::LeftPage) && (this->swipe_mode != SwipeMode::RightPage) && (this->swipe_mode != SwipeMode::Rewind);
            }

            void SwipeSingleLeft();
            void SwipeSingleRight();
            void SwipeToPreviousPage();
            void SwipeToNextPage();
            void SwipeRewind();

            pu::sdl2::TextureHandle::Ref LoadEntryIconTexture(const Entry &entry);
            void CleanOverTexts();
            void LoadOverText(const u32 idx);
            bool LoadEntry(const u32 idx);

            void NotifyFocusedEntryChanged(const s32 prev_entry_idx, const s32 is_prev_entry_suspended_override = -1);

            inline bool IsCursorInTransition() {
                return !this->cursor_transition_x_incr.IsDone() || !this->cursor_transition_y_incr.IsDone();
            }

            inline void ComputeSizes(const u32 entry_height_count) {
                this->entry_size = (u32)((double)(this->GetHeight() - 2 * VerticalSideMargin - (entry_height_count - 1) * EntryVerticalMargin) / (double)entry_height_count);
                // Let's not overscale icons, avoid them looking too ugly
                if(this->entry_size > MinScalableEntrySize) {
                    this->entry_size = MinScalableEntrySize;
                }
                this->v_side_margin = (u32)((double)(this->GetHeight() - entry_height_count * this->entry_size - (entry_height_count - 1) * EntryVerticalMargin) / 2.0f);

                this->entry_width_count = (u32)((double)(this->GetWidth() - 2 * HorizontalSideMargin + EntryVerticalMargin) / (double)(this->entry_size + EntryVerticalMargin));
                this->entry_h_margin = (u32)((double)(this->GetWidth() - 2 * HorizontalSideMargin - this->entry_width_count * this->entry_size) / (double)(this->entry_width_count - 1));

                this->entry_page_count = this->entry_width_count * entry_height_count;
                this->entry_total_count = ((this->cur_entries.size() / this->entry_page_count) + 1) * this->entry_page_count;

                #define _COMPUTE_OVER_SIZE(name) { \
                    const auto over_def_size = pu::ui::render::GetTextureWidth(this->name##_over_icon); \
                    auto factor = ((double)over_def_size / (double)MinScalableEntrySize); \
                    if(factor < 1.0f) { \
                        factor = ((double)over_def_size / (double)V2MinScalableEntrySize); \
                    } \
                    this->name##_size = (u32)((double)this->entry_size * factor); \
                }

                _COMPUTE_OVER_SIZE(cursor)
                _COMPUTE_OVER_SIZE(border)
                _COMPUTE_OVER_SIZE(suspended)
                _COMPUTE_OVER_SIZE(selected)
                _COMPUTE_OVER_SIZE(hb_takeover_app)
                _COMPUTE_OVER_SIZE(gamecard)
                _COMPUTE_OVER_SIZE(corrupted)
                _COMPUTE_OVER_SIZE(not_launchable)
                _COMPUTE_OVER_SIZE(needs_update)
            }

            void SetFocusedEntryIndex(const u32 idx);
            Entry &GetEntry(const s32 index);

            void OrganizeEntries();

        public:
            EntryMenu(const s32 x, const s32 y, const std::string &path, FocusedEntryInputPressedCallback cur_entry_input_cb, FocusedEntryChangedCallback cur_entry_changed_cb, FocusedEntryChangeStartedCallback cur_entry_change_started_cb);
            PU_SMART_CTOR(EntryMenu)

            void Initialize(const u32 last_idx, const std::string &new_path = "");

            inline s32 GetX() override {
                return this->x;
            }

            inline s32 GetY() override {
                return this->y;
            }

            inline void SetX(const s32 x) {
                this->x = x;
            }

            inline void SetY(const s32 y) {
                this->y = y;
            }

            inline constexpr s32 GetWidth() override {
                return pu::ui::render::ScreenWidth - this->x;
            }

            inline s32 GetHeight() override {
                return pu::ui::render::ScreenHeight - this->y;
            }

            inline void SetEnabled(const bool enabled) {
                this->enabled = enabled;
            }

            inline std::string &GetPath() {
                return this->cur_path;
            }

            inline std::vector<Entry> &GetEntries() {
                return this->cur_entries;
            }

            bool IsInRoot();

            inline void SetNxDashCallbacks(SheetActionCallback sheet_cb, ShelfFolderCallback folder_cb) {
                this->sheet_action_cb = sheet_cb;
                this->shelf_folder_cb = folder_cb;
            }

            void FocusAppEntry(const u64 app_id);

            inline u64 GetPlayOtherAppId() {
                return this->sheet_play_other;
            }

            inline bool IsSheetOpen() {
                return this->sheet_open;
            }

            inline void CloseSheetForResume() {
                this->sheet_open = false;
                this->sheet_anim = 0.0;
            }

            void RenderOverlay(pu::ui::render::Renderer::Ref &drawer);
            void RenderBackdrop(pu::ui::render::Renderer::Ref &drawer);
            void RenderLaunch(pu::ui::render::Renderer::Ref &drawer);

            void OnWake();
            void OpenLock();
            void ToggleFlip();
            void RenderLayers(pu::ui::render::Renderer::Ref &drawer);

            void GameOptionsOpen(pu::sdl2::TextureHandle::Ref icon, const std::string &title, const std::string &info, const std::vector<GameOption> &opts, GameOptionCallback cb);
            inline bool IsGameOptionsOpen() {
                return this->gopt_open;
            }
            inline bool IsModalOpen() {
                return this->kai_open || this->sheet_open || this->lock_open || this->flip_open || this->duel_open || this->br_open || this->gopt_open || (this->launch_t >= 0.0);
            }

            inline bool IsLockOpen() {
                return this->lock_open;
            }

            inline void StartLaunchAnim() {
                this->launch_t = 0.0;
            }

            inline bool IsLaunchAnimRunning() {
                return (this->launch_t >= 0.0) && (this->launch_t < 1.08);
            }

            inline void ResetLaunchAnim() {
                this->launch_t = -1.0;
            }

            inline bool IsMenuStart() {
                return this->base_entry_idx_x == 0;
            }

            void OnRender(pu::ui::render::Renderer::Ref &drawer, const s32 x, const s32 y) override;
            void OnInput(const u64 keys_down, const u64 keys_up, const u64 keys_held, const pu::ui::TouchPoint touch_pos) override;

            void MoveTo(const std::string &new_path = "", const bool force_pop_idx = false);

            void OrganizeUpdateEntries(const s32 prev_entry_suspended_override = -1);
            void NotifyEntryAdded(const Entry &entry);
            void NotifyEntryRemoved(const Entry &entry);

            inline u32 GetFocusedEntryIndex() {
                return this->cur_entry_idx;
            }

            bool IsFocusedNonemptyEntry();

            inline Entry &GetFocusedEntry() {
                return this->GetEntry(this->cur_entry_idx);
            }

            void UpdateEntryProgress(const u32 idx, const float progress = NAN);

            inline bool IsFocusedEntryInProgress() {
                return !std::isnan(this->entry_progresses.at(this->cur_entry_idx));
            }

            void IncrementEntryHeightCount();
            bool CanDecrementEntryHeightCount();
            void DecrementEntryHeightCount();

            bool MoveToPreviousPage();
            bool MoveToNextPage();
            void Rewind();

            void ResetSelection();
            void SetEntrySelected(const u32 idx, const bool selected);
            bool IsEntrySelected(const u32 idx);
            bool IsAnySelected();

            inline Entry &GetSelectedEntry() {
                return this->GetEntry(this->selected_entry_idx);
            }

            bool IsFocusedEntrySuspended();

            inline void ToggleFocusedEntrySelected() {
                this->SetEntrySelected(this->cur_entry_idx, !this->IsEntrySelected(this->cur_entry_idx));
            }

            inline void SetFocusedEntrySelected(const bool selected) {
                this->SetEntrySelected(this->cur_entry_idx, selected);
            }

            inline bool IsFocusedEntrySelected() {
                return this->IsEntrySelected(this->cur_entry_idx);
            }
    };


    // Draws the HOME game sheet above the screen capture background
    class EntryMenuOverlay : public pu::ui::elm::Element {
        private:
            EntryMenu::Ref menu;
        public:
            EntryMenuOverlay(EntryMenu::Ref menu) : menu(menu) {}
            PU_SMART_CTOR(EntryMenuOverlay)
            inline s32 GetX() override { return 0; }
            inline s32 GetY() override { return 0; }
            inline s32 GetWidth() override { return pu::ui::render::ScreenWidth; }
            inline s32 GetHeight() override { return pu::ui::render::ScreenHeight; }
            void OnRender(pu::ui::render::Renderer::Ref &drawer, const s32 x, const s32 y) override {
                this->menu->RenderOverlay(drawer);
                this->menu->RenderLayers(drawer);
                this->menu->RenderLaunch(drawer);
            }
            void OnInput(const u64 keys_down, const u64 keys_up, const u64 keys_held, const pu::ui::TouchPoint touch_pos) override {}
    };

    // Draws the ambient light behind everything else (the entry menu is created later, hence the pointer)
    class EntryMenuBackdrop : public pu::ui::elm::Element {
        private:
            EntryMenu::Ref *menu;
        public:
            EntryMenuBackdrop(EntryMenu::Ref *menu) : menu(menu) {}
            PU_SMART_CTOR(EntryMenuBackdrop)
            inline s32 GetX() override { return 0; }
            inline s32 GetY() override { return 0; }
            inline s32 GetWidth() override { return pu::ui::render::ScreenWidth; }
            inline s32 GetHeight() override { return pu::ui::render::ScreenHeight; }
            void OnRender(pu::ui::render::Renderer::Ref &drawer, const s32 x, const s32 y) override {
                if((this->menu != nullptr) && (*this->menu != nullptr)) {
                    (*this->menu)->RenderBackdrop(drawer);
                }
            }
            void OnInput(const u64 keys_down, const u64 keys_up, const u64 keys_held, const pu::ui::TouchPoint touch_pos) override {}
    };

}

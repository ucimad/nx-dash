#include <ul/menu/ui/ui_StartupMenuLayout.hpp>
#include <ul/menu/ui/ui_MenuApplication.hpp>
#include <ul/fs/fs_Stdio.hpp>
#include <ul/acc/acc_Accounts.hpp>
#include <ul/menu/smi/smi_Commands.hpp>
#include <ul/menu/ui/ui_NxIntro.hpp>
#include <ul/nxdash/nxdash_Config.hpp>

extern ul::menu::ui::GlobalSettings g_GlobalSettings;
extern ul::menu::ui::MenuApplication::Ref g_MenuApplication;

namespace ul::menu::ui {

    void StartupMenuLayout::user_DefaultKey(const AccountUid uid) {
        // Note: menu loading is invoked below instead of here so that the main menu doesn't also register the button input which caused this action...
        this->load_menu = true;
        pu::audio::PlaySfx(this->user_select_sfx);
        g_GlobalSettings.SetSelectedUser(uid);

        auto &main_menu_lyt = g_MenuApplication->GetMainMenuLayout();
        if(main_menu_lyt != nullptr) {
            main_menu_lyt->NotifyNextReloadUserChanged();
        }
        g_MenuApplication->LoadMenu(MenuType::Main);
    }

    void StartupMenuLayout::create_DefaultKey() {
        pu::audio::PlaySfx(this->user_create_sfx);

        g_MenuApplication->FadeOutToLibraryApplet(AppletId_LibraryAppletMyPage);
        UL_RC_ASSERT(smi::OpenAddUser());
        g_MenuApplication->Finalize();
    }

    StartupMenuLayout::StartupMenuLayout() : IMenuLayout() {
        this->load_menu = false;

        this->user_create_sfx = nullptr;
        this->user_select_sfx = nullptr;

        this->info_text = pu::ui::elm::TextBlock::New(0, 0, GetLanguageString("startup_welcome_info"));
        this->info_text->SetColor(g_MenuApplication->GetTextColor());
        g_GlobalSettings.ApplyConfigForElement("startup_menu", "info_text", this->info_text);
        this->Add(this->info_text);

        this->users_menu = pu::ui::elm::Menu::New(0, 0, UsersMenuWidth, g_MenuApplication->GetMenuBackgroundColor(), g_MenuApplication->GetMenuFocusColor(), UsersMenuItemSize, UsersMenuItemsToShow);
        g_GlobalSettings.ApplyConfigForElement("startup_menu", "users_menu", this->users_menu);
        this->Add(this->users_menu);

        this->Add(GetScreenCaptureBackground());

        // NX Dash: the boot intro plays here, before the profile picker, which stays hidden until it ends
        auto intro = NxIntro::New();
        intro->HideWhilePlaying(this->users_menu);
        this->Add(intro);
    }

    void StartupMenuLayout::LoadSfx() {
        this->user_create_sfx = pu::audio::LoadSfx(TryGetActiveThemeResource("sound/Startup/UserCreate.wav"));
        this->user_select_sfx = pu::audio::LoadSfx(TryGetActiveThemeResource("sound/Startup/UserSelect.wav"));
    }
    
    void StartupMenuLayout::DisposeSfx() {
        pu::audio::DestroySfx(this->user_create_sfx);
        pu::audio::DestroySfx(this->user_select_sfx);
    }

    namespace {

        // NX Dash: after a console boot, enter straight into the profile named in nxdash.ini
        // ("default_user=Uci"). Only once per boot, so "change user" still shows the picker,
        // and holding L or R while the intro plays shows the picker too.
        bool g_AutoUserDone = false;
        bool g_AutoUserSkip = false;

        std::string Lower(std::string s) {
            for(auto &c: s) {
                if((c >= 'A') && (c <= 'Z')) {
                    c = c - 'A' + 'a';
                }
            }
            return s;
        }

    }

    void StartupMenuLayout::OnMenuInput(const u64 keys_down, const u64 keys_up, const u64 keys_held, const pu::ui::TouchPoint touch_pos) {
        UpdateScreenCaptureBackground(false);

        if(keys_held & (HidNpadButton_L | HidNpadButton_R)) {
            g_AutoUserSkip = true;
        }
        if(g_AutoUserDone || !nxdash::g_IntroFinished) {
            return;
        }
        g_AutoUserDone = true;
        if(g_AutoUserSkip || this->load_menu || (g_MenuApplication->GetStartMode() != smi::MenuStartMode::StartupMenuPostBoot)) {
            return;
        }
        const auto wanted = Lower(nxdash::Text("default_user"));
        if(wanted.empty()) {
            return;
        }
        std::vector<AccountUid> user_ids;
        if(R_FAILED(acc::ListAccounts(user_ids))) {
            return;
        }
        for(const auto &user_id: user_ids) {
            std::string name;
            if(R_SUCCEEDED(acc::GetAccountName(user_id, name)) && (Lower(name) == wanted)) {
                this->users_menu->SetVisible(false);
                this->user_DefaultKey(user_id);
                return;
            }
        }
    }

    bool StartupMenuLayout::OnHomeButtonPress() {
        // ...
        return true;
    }

    void StartupMenuLayout::ReloadMenu() {
        this->users_menu->ClearItems();
        // The automatic login hides the list right before entering; coming back here (log off) must show it again
        if(!nxdash::g_IntroActive) {
            this->users_menu->SetVisible(true);
        }

        std::vector<AccountUid> user_ids;
        UL_RC_ASSERT(acc::ListAccounts(user_ids));
        for(const auto &user_id: user_ids) {
            std::string name;
            if(R_SUCCEEDED(acc::GetAccountName(user_id, name))) {
                auto user_item = pu::ui::elm::MenuItem::New(name);

                u8 *user_icon_buf = nullptr;
                size_t user_icon_size = 0;
                UL_RC_ASSERT(acc::LoadAccountImage(user_id, user_icon_buf, user_icon_size));
                auto user_icon = pu::sdl2::TextureHandle::New(pu::ui::render::LoadImageFromBuffer(user_icon_buf, user_icon_size));
                delete[] user_icon_buf;
                user_item->SetIcon(user_icon);

                user_item->AddOnKey(std::bind(&StartupMenuLayout::user_DefaultKey, this, user_id));
                user_item->SetColor(g_MenuApplication->GetTextColor());
                this->users_menu->AddItem(user_item);
            }
        }

        auto create_user_item = pu::ui::elm::MenuItem::New(GetLanguageString("startup_add_user"));
        create_user_item->SetColor(g_MenuApplication->GetTextColor());
        create_user_item->AddOnKey(std::bind(&StartupMenuLayout::create_DefaultKey, this));
        this->users_menu->AddItem(create_user_item);

        this->users_menu->SetSelectedIndex(0);
    }

}

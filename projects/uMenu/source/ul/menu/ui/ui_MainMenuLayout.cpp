#include <ul/menu/ui/ui_NxDashSession.hpp>
#include <ul/menu/ui/ui_MainMenuLayout.hpp>
#include <ul/menu/ui/ui_NxDashText.hpp>
#include <ul/menu/ui/ui_NxIntro.hpp>
#include <ul/menu/ui/ui_MenuApplication.hpp>
#include <ul/fs/fs_Stdio.hpp>
#include <ul/menu/menu_Cache.hpp>
#include <ul/menu/smi/smi_Commands.hpp>
#include <ul/util/util_String.hpp>
#include <ul/net/net_Service.hpp>
#include <ul/acc/acc_Accounts.hpp>
#include <ul/os/os_System.hpp>
#include <ul/os/os_Applications.hpp>

extern ul::menu::ui::GlobalSettings g_GlobalSettings;
extern ul::menu::ui::MenuApplication::Ref g_MenuApplication;


namespace {

    // NX Dash: explains why the console refuses to launch an application, piece by piece
    // (base game, update, DLC): where it is installed and whether its files are really there.
    std::string NxDiagnoseApplication(const u64 app_id, bool &out_found_problem) {
        using namespace ul::menu::ui;
        out_found_problem = false;
        std::string out;
        NsApplicationContentMetaStatus st[32] = {};
        s32 n = 0;
        if(R_FAILED(nsListApplicationContentMetaStatus(app_id, 0, st, 32, &n)) || (n <= 0)) {
            out_found_problem = true;
            return nxt::T("diag_no_meta");
        }
        const bool ncm_ok = R_SUCCEEDED(ncmInitialize());
        for(s32 i = 0; i < n; i++) {
            const auto &m = st[i];
            std::string kind;
            switch(m.meta_type) {
                case NcmContentMetaType_Application: kind = nxt::T("diag_base"); break;
                case NcmContentMetaType_Patch: kind = nxt::T("diag_update"); break;
                case NcmContentMetaType_AddOnContent: kind = nxt::T("diag_dlc"); break;
                default: kind = nxt::T("diag_other"); break;
            }
            char ver[32];
            snprintf(ver, sizeof(ver), " v%u", m.version >> 16);
            std::string where;
            switch(m.storageID) {
                case NcmStorageId_BuiltInUser: where = nxt::T("diag_nand"); break;
                case NcmStorageId_SdCard: where = nxt::T("diag_sd"); break;
                case NcmStorageId_GameCard: where = nxt::T("diag_card"); break;
                default: where = ""; break;
            }
            std::string state;
            if(where.empty()) {
                state = nxt::T("diag_not_installed");
                out_found_problem = true;
            }
            else if(ncm_ok && (m.storageID != NcmStorageId_GameCard)) {
                NcmContentMetaDatabase db = {};
                NcmContentStorage cs = {};
                const auto sid = static_cast<NcmStorageId>(m.storageID);
                if(R_SUCCEEDED(ncmOpenContentMetaDatabase(&db, sid))) {
                    if(R_SUCCEEDED(ncmOpenContentStorage(&cs, sid))) {
                        NcmContentMetaKey key = {};
                        if(R_SUCCEEDED(ncmContentMetaDatabaseGetLatestContentMetaKey(&db, &key, m.application_id))) {
                            NcmContentInfo infos[16] = {};
                            s32 c = 0;
                            ncmContentMetaDatabaseListContentInfo(&db, &c, infos, 16, &key, 0);
                            s32 missing = 0;
                            for(s32 j = 0; j < c; j++) {
                                bool has = false;
                                if(R_FAILED(ncmContentStorageHas(&cs, &has, &infos[j].content_id)) || !has) {
                                    missing++;
                                }
                            }
                            if(missing > 0) {
                                state = nxt::Sub(nxt::T("diag_missing"), "n", std::to_string(missing) + "/" + std::to_string(c));
                                out_found_problem = true;
                            }
                            else {
                                state = nxt::T("diag_ok");
                            }
                        }
                        else {
                            state = nxt::T("diag_no_record");
                            out_found_problem = true;
                        }
                        ncmContentStorageClose(&cs);
                    }
                    ncmContentMetaDatabaseClose(&db);
                }
            }
            else {
                state = nxt::T("diag_ok");
            }
            out += "• " + kind + ver + (where.empty() ? "" : " (" + where + ")") + ": " + state + "\n";
        }
        if(ncm_ok) {
            ncmExit();
        }
        return out;
    }

}

namespace ul::menu::ui {

    namespace {

        inline loader::TargetInput CreateLaunchTargetInput(const loader::TargetInput &base_params) {
            loader::TargetInput ipt = {};
            util::CopyToStringBuffer(ipt.nro_path, base_params.nro_path);
            if(strlen(base_params.nro_argv) > 0) {
                const auto default_argv = std::string(base_params.nro_path) + " " + base_params.nro_argv;
                util::CopyToStringBuffer(ipt.nro_argv, default_argv);
            }
            else {
                util::CopyToStringBuffer(ipt.nro_argv, base_params.nro_path);
            }
            return ipt;
        }

        inline bool IsNroNonRemovable(const char *nro_path) {
            if(strcmp(nro_path, ul::HbmenuPath) == 0) {
                return true;
            }
            if(strcmp(nro_path, ul::ManagerPath) == 0) {
                return true;
            }

            return false;
        }

        inline bool IsEntryNonRemovable(const Entry &entry) {
            return entry.IsSpecial() || IsNroNonRemovable(entry.hb_info.nro_target.nro_path);
        }

        std::string g_UserName;

        char g_MenuFsPathBuffer[FS_MAX_PATH] = {};
        char g_MenuPathBuffer[FS_MAX_PATH] = {};

    }

    void MainMenuLayout::DoMoveTo(const std::string &new_path) {
        // Empty path used as a "reload" argumnet
        if(!new_path.empty()) {
            util::CopyToStringBuffer(g_MenuFsPathBuffer, new_path);
            util::CopyToStringBuffer(g_MenuPathBuffer, this->cur_folder_path);
            UL_RC_ASSERT(smi::UpdateMenuPaths(g_MenuFsPathBuffer, g_MenuPathBuffer));
        }

        this->entry_menu->MoveTo(new_path);
    }

    void MainMenuLayout::menu_EntryInputPressed(const u64 keys_down) {
        if(keys_down & HidNpadButton_B) {
            if(this->entry_menu->IsAnySelected()) {
                pu::audio::PlaySfx(this->entry_cancel_select_sfx);
                
                this->StopSelection();
            }
            else if(this->entry_menu->IsInRoot()) {
                const auto option = g_MenuApplication->DisplayDialog(GetLanguageString("user_logoff"), GetLanguageString("user_logoff_opt"), { GetLanguageString("yes"), GetLanguageString("cancel") }, true );
                if(option == 0) {
                    auto log_off = false;
                    if(g_GlobalSettings.IsSuspended()) {
                        const auto option_2 = g_MenuApplication->DisplayDialog(GetLanguageString("suspended_app"), GetLanguageString("user_logoff_app_suspended"), { GetLanguageString("yes"), GetLanguageString("cancel") }, true);
                        if(option_2 == 0) {
                            log_off = true;
                        }
                    }
                    else {
                        log_off = true;
                    }

                    if(log_off) {
                        if(g_GlobalSettings.IsSuspended()) {
                            this->DoTerminateApplication();
                        }

                        pu::audio::PlaySfx(this->logoff_sfx);

                        g_GlobalSettings.system_status.selected_user = {};
                        g_MenuApplication->LoadMenu(MenuType::Startup, true, [&]() {
                            this->MoveToRoot(false);
                        });
                    }
                }
            }
            else {
                const auto parent_path = fs::GetBaseDirectory(this->entry_menu->GetPath());
                this->PopFolder();
                this->cur_path_text->SetText(this->cur_folder_path);
                this->MoveTo(parent_path, true);
            }
        }
        else if(keys_down & HidNpadButton_A) {
            if(this->entry_menu->IsFocusedNonemptyEntry()) {
                auto &cur_entry = this->entry_menu->GetFocusedEntry();
                if(this->entry_menu->IsAnySelected()) {
                    auto do_swap = true;
                    if(cur_entry.Is<EntryType::Folder>()) {
                        do_swap = false;
                        if(this->entry_menu->IsFocusedEntrySelected()) {
                            g_MenuApplication->ShowNotification(GetLanguageString("menu_move_folder_itself"));
                        }
                        else {
                            const auto option = g_MenuApplication->DisplayDialog(GetLanguageString("menu_selection"), GetLanguageString("menu_move_conf"), { GetLanguageString("menu_move_into_folder"), GetLanguageString("menu_move_swap"), GetLanguageString("cancel") }, true);
                            if(option == 0) {
                                auto &sel_entry = this->entry_menu->GetSelectedEntry();

                                Entry sel_entry_copy(sel_entry);
                                sel_entry_copy.MoveTo(cur_entry.GetFolderPath());
                                pu::audio::PlaySfx(this->entry_move_into_sfx);
                                this->StopSelection();
                                this->entry_menu->NotifyEntryRemoved(sel_entry);
                                this->entry_menu->OrganizeUpdateEntries();
                            }
                            else if(option == 1) {
                                do_swap = true;
                            }
                        }
                    }

                    if(do_swap) {
                        auto &sel_entry = this->entry_menu->GetSelectedEntry();
                        Entry old_cur_entry(cur_entry);
                        Entry old_sel_entry(sel_entry);
                        cur_entry.OrderSwap(sel_entry);
                        pu::audio::PlaySfx(this->entry_swap_sfx);
                        this->StopSelection();
                        this->entry_menu->NotifyEntryRemoved(old_cur_entry);
                        this->entry_menu->NotifyEntryRemoved(old_sel_entry);
                        this->entry_menu->NotifyEntryAdded(cur_entry);
                        this->entry_menu->NotifyEntryAdded(sel_entry);
                        this->entry_menu->OrganizeUpdateEntries();
                    }
                }
                else {
                    if(cur_entry.Is<EntryType::Folder>()) {
                        this->PushFolder(cur_entry.folder_info.name);
                        this->MoveTo(cur_entry.GetFolderPath(), true);
                        this->cur_path_text->SetText(this->cur_folder_path);
                    }
                    else if(cur_entry.Is<EntryType::Application>() || cur_entry.Is<EntryType::Homebrew>()) {
                        auto do_launch_entry = true;

                        if(g_GlobalSettings.IsSuspended()) {
                            // Play animations, then resume the suspended hb/app
                            if(g_GlobalSettings.IsEntrySuspended(cur_entry)) {
                                if(IsScreenCaptureBackgroundFocused()) {
                                    this->StartResume();
                                }
                                do_launch_entry = false;
                            }

                            // If the suspended entry is another one, ask the user to close it beforehand
                            // Homebrew launching code already does this checks later, this do this check only with apps
                            if(do_launch_entry && cur_entry.Is<EntryType::Application>()) {
                                do_launch_entry = false;
                                this->HandleCloseSuspended();
                                do_launch_entry = !g_GlobalSettings.IsSuspended();
                            }
                        }

                        if(do_launch_entry && cur_entry.Is<EntryType::Application>()) {
                            if(cur_entry.app_info.NeedsVerify()) {
                                pu::audio::PlaySfx(this->error_sfx);

                                auto is_being_verified = false;
                                for(const auto app_id: g_GlobalSettings.in_verify_app_ids) {
                                    if(app_id == cur_entry.app_info.app_id) {
                                        g_MenuApplication->ShowNotification(GetLanguageString("app_verify_wait"));
                                        is_being_verified = true;
                                        break;
                                    }
                                }

                                if(!is_being_verified) {
                                    const auto opt = g_MenuApplication->DisplayDialog(GetLanguageString("app_launch"), GetLanguageString("app_corrupted"), { GetLanguageString("yes"), GetLanguageString("cancel") }, true);
                                    if(opt == 0) {
                                        UL_RC_ASSERT(smi::StartVerifyApplication(cur_entry.app_info.app_id));
                                        g_GlobalSettings.in_verify_app_ids.push_back(cur_entry.app_info.app_id);
                                    }
                                }

                                do_launch_entry = false;
                            }
                            else if(cur_entry.app_info.IsGameCardNotInserted()) {
                                pu::audio::PlaySfx(this->error_sfx);
                                g_MenuApplication->ShowNotification(GetLanguageString("app_no_gamecard"));
                                do_launch_entry = false;
                            }
                            else if(!cur_entry.app_info.HasContents()) {
                                pu::audio::PlaySfx(this->error_sfx);
                                g_MenuApplication->ShowNotification(GetLanguageString("app_no_contents"));
                                do_launch_entry = false;
                            }
                            else if(!cur_entry.app_info.CanBeLaunched()) {
                                UL_LOG_WARN("Tried to launch non-launchable application 0x%016lX with record last event %d and view flags 0x%D", cur_entry.app_info.app_id, cur_entry.app_info.record.last_event, cur_entry.app_info.view.flags);
                                pu::audio::PlaySfx(this->error_sfx);
                                bool problem = false;
                                const auto report = NxDiagnoseApplication(cur_entry.app_info.app_id, problem);
                                const auto opt = g_MenuApplication->DisplayDialog(nxt::T("diag_title"), nxt::T("diag_intro") + "\n\n" + report + "\n" + nxt::T(problem ? "diag_fix" : "diag_try_verify"), { nxt::T("diag_verify"), GetLanguageString("ok") }, true, LoadApplicationIconTexture(cur_entry.app_info.app_id));
                                if(opt == 0) {
                                    this->NxStartVerify(cur_entry.app_info.app_id);
                                }
                                do_launch_entry = false;
                            }
                            else {
                                // Check if it can be launched
                                if(cur_entry.app_info.IsNotUpdated()) {
                                    pu::audio::PlaySfx(this->error_sfx);
                                    const auto fail_rc = nsCheckApplicationLaunchVersion(cur_entry.app_info.app_id);
                                    g_MenuApplication->ShowNotification(GetLanguageString("app_needs_update_cannot_launch") + ": " + util::FormatResultDisplay(fail_rc));
                                    do_launch_entry = false;
                                }
                                /*
                                else {
                                    const auto option = g_MenuApplication->DisplayDialog(GetLanguageString("app_launch"), GetLanguageString("app_needs_update_can_launch"), { GetLanguageString("ok"), GetLanguageString("cancel") }, true);
                                    do_launch_entry = option == 0;
                                }
                                */
                            }
                        }

                        if(do_launch_entry) {
                            if(cur_entry.Is<EntryType::Homebrew>()) {
                                this->HandleHomebrewLaunch(cur_entry);
                            }
                            else {
                                pu::audio::PlaySfx(this->launch_app_sfx);

                                this->PlayLaunchTransition();
                                const auto rc = smi::LaunchApplication(cur_entry.app_info.app_id);
                                if(R_SUCCEEDED(rc)) {
                                    session::Start(cur_entry.app_info.app_id);
                                    g_MenuApplication->Finalize();
                                    return;
                                }
                                else {
                                    this->entry_menu->ResetLaunchAnim();
                                    g_MenuApplication->FadeIn();
                                    g_MenuApplication->ResetFade();
                                    g_MenuApplication->ShowNotification(GetLanguageString("app_launch_error") + ": " + util::FormatResultDisplay(rc));
                                }
                            }
                        }
                    }
                    else {
                        switch(cur_entry.type) {
                            case EntryType::SpecialEntryMiiEdit: {
                                pu::audio::PlaySfx(this->open_mii_edit_sfx);
                                ShowMiiEdit();
                                break;
                            }
                            case EntryType::SpecialEntryWebBrowser: {
                                pu::audio::PlaySfx(this->open_web_browser_sfx);
                                ShowWebPage();
                                break;
                            }
                            case EntryType::SpecialEntryUserPage: {
                                pu::audio::PlaySfx(this->open_user_page_sfx);
                                ShowUserPage();
                                break;
                            }
                            case EntryType::SpecialEntrySettings: {
                                pu::audio::PlaySfx(this->open_settings_sfx);
                                ShowSettingsMenu();
                                break;
                            }
                            case EntryType::SpecialEntryThemes: {
                                pu::audio::PlaySfx(this->open_themes_sfx);
                                ShowThemesMenu();
                                break;
                            }
                            case EntryType::SpecialEntryControllers: {
                                pu::audio::PlaySfx(this->open_controllers_sfx);
                                ShowController();
                                break;
                            }
                            case EntryType::SpecialEntryAlbum: {
                                pu::audio::PlaySfx(this->open_album_sfx);
                                ShowAlbum();
                                break;
                            }
                            case EntryType::SpecialEntryAmiibo: {
                                pu::audio::PlaySfx(this->open_amiibo_sfx);

                                ShowCabinet();
                                break;
                            }
                            default:
                                break;
                        }
                    }
                }
            }
            else {
                // Move entry to a currently empty position
                if(this->entry_menu->IsAnySelected()) {
                    auto &sel_entry = this->entry_menu->GetSelectedEntry();
                    Entry prev_entry(sel_entry);
                    pu::audio::PlaySfx(this->entry_move_sfx);
                    if(sel_entry.MoveToIndex(this->entry_menu->GetFocusedEntryIndex())) {
                        this->StopSelection();
                        this->entry_menu->NotifyEntryRemoved(prev_entry);
                        this->entry_menu->NotifyEntryAdded(sel_entry);
                        this->entry_menu->OrganizeUpdateEntries();
                    }
                    else {
                        // Should not happen...
                    }
                }
                else {
                    const auto option = g_MenuApplication->DisplayDialog(GetLanguageString("menu_new_entry"), GetLanguageString("menu_new_entry_conf"), { GetLanguageString("menu_new_folder"), GetLanguageString("menu_add_hb"), GetLanguageString("cancel") }, true);
                    if(option == 0) {
                        SwkbdConfig swkbd;
                        UL_RC_ASSERT(swkbdCreate(&swkbd, 0));
                        swkbdConfigMakePresetDefault(&swkbd);
                        swkbdConfigSetType(&swkbd, SwkbdType_All);
                        swkbdConfigSetGuideText(&swkbd, GetLanguageString("swkbd_folder_name_guide").c_str());
                        char new_folder_name_buf[500] = {};
                        const auto rc = ShowSwkbd(&swkbd, new_folder_name_buf, sizeof(new_folder_name_buf));
                        swkbdClose(&swkbd);

                        std::string new_folder_name(new_folder_name_buf);
                        while(!new_folder_name.empty() && new_folder_name.at(0) == ' ') {
                            new_folder_name.erase(new_folder_name.begin());
                        }
                        if(R_SUCCEEDED(rc) && !new_folder_name.empty()) {
                            pu::audio::PlaySfx(this->create_folder_sfx);

                            const auto folder_entry = CreateFolderEntry(this->entry_menu->GetPath(), new_folder_name, this->entry_menu->GetFocusedEntryIndex());
                            this->entry_menu->NotifyEntryAdded(folder_entry);
                            this->entry_menu->OrganizeUpdateEntries();
                            g_MenuApplication->ShowNotification(GetLanguageString("menu_folder_created"));
                        }
                    }
                    else if(option == 1) {
                        g_MenuApplication->FadeOutToNonLibraryApplet();
                        UL_RC_ASSERT(smi::ChooseHomebrew());
                        g_MenuApplication->Finalize();
                    }
                }
            }
        }
        else if(keys_down & HidNpadButton_Y) {
            if(!this->entry_menu->IsAnySelected() && this->entry_menu->IsFocusedNonemptyEntry()) {
                pu::audio::PlaySfx(this->entry_select_sfx);
                this->entry_menu->ToggleFocusedEntrySelected();
            }
        }
        else if(keys_down & HidNpadButton_X) {
            if(this->entry_menu->IsAnySelected()) {
                pu::audio::PlaySfx(this->entry_cancel_select_sfx);
                
                this->StopSelection();
            }
            else if(this->entry_menu->IsFocusedNonemptyEntry()) {
                auto &cur_entry = this->entry_menu->GetFocusedEntry();

                if(g_GlobalSettings.IsSuspended() && g_GlobalSettings.IsEntrySuspended(cur_entry)) {
                    this->HandleCloseSuspended();
                }
                else {
                    if(cur_entry.Is<EntryType::Folder>()) {
                        std::vector<std::string> options = { GetLanguageString("entry_folder_rename"), GetLanguageString("entry_remove") };
                        if(!this->entry_menu->IsInRoot()) {
                            options.push_back(GetLanguageString("entry_move_parent"));
                            options.push_back(GetLanguageString("entry_move_root"));
                        }
                        options.push_back(GetLanguageString("cancel"));
                        const auto option = g_MenuApplication->DisplayDialog(GetLanguageString("entry_options"), GetLanguageString("entry_action"), options, true);
                        if(option == 0) {
                            SwkbdConfig swkbd;
                            UL_RC_ASSERT(swkbdCreate(&swkbd, 0));
                            swkbdConfigMakePresetDefault(&swkbd);
                            swkbdConfigSetType(&swkbd, SwkbdType_All);
                            swkbdConfigSetInitialText(&swkbd, cur_entry.folder_info.name);
                            swkbdConfigSetGuideText(&swkbd, GetLanguageString("swkbd_folder_name_guide").c_str());
                            char new_folder_name[500] = {};
                            const auto rc = ShowSwkbd(&swkbd, new_folder_name, sizeof(new_folder_name));
                            swkbdClose(&swkbd);
                            
                            if(R_SUCCEEDED(rc)) {
                                util::CopyToStringBuffer(cur_entry.folder_info.name, new_folder_name);
                                cur_entry.Save();
                                this->entry_menu->OrganizeUpdateEntries();
                                g_MenuApplication->ShowNotification(GetLanguageString("menu_folder_renamed"));
                            }
                        }
                        else if(option == 1) {
                            const auto option_2 = g_MenuApplication->DisplayDialog(GetLanguageString("entry_remove"), GetLanguageString("entry_remove_conf"), { GetLanguageString("yes"), GetLanguageString("no") }, true);
                            if(option_2 == 0) {
                                this->RemoveEntry(cur_entry);
                                g_MenuApplication->ShowNotification(GetLanguageString("entry_remove_ok"));
                            }
                        }
                        else if(option == 2) {
                            this->MoveEntryToParentFolder(cur_entry);
                        }
                        else if(option == 3) {
                            this->MoveEntryToRoot(cur_entry);
                        }
                    }
                    else if(cur_entry.Is<EntryType::Homebrew>()) {
                        std::vector<std::string> options = { GetLanguageString("entry_remove") };
                        if(!this->entry_menu->IsInRoot()) {
                            options.push_back(GetLanguageString("entry_move_parent"));
                            options.push_back(GetLanguageString("entry_move_root"));
                        }
                        options.push_back(GetLanguageString("cancel"));
                        const auto option = g_MenuApplication->DisplayDialog(GetLanguageString("entry_options"), GetLanguageString("entry_action"), options, true);
                        if(option == 0) {
                            if(IsEntryNonRemovable(cur_entry)) {
                                g_MenuApplication->ShowNotification(GetLanguageString("entry_remove_special"));
                            }
                            else {
                                const auto option_2 = g_MenuApplication->DisplayDialog(GetLanguageString("entry_remove"), GetLanguageString("entry_remove_conf"), { GetLanguageString("yes"), GetLanguageString("cancel") }, true);
                                if(option_2 == 0) {
                                    this->RemoveEntry(cur_entry);
                                    g_MenuApplication->ShowNotification(GetLanguageString("entry_remove_ok"));
                                }
                            }
                        }
                        else if(option == 1) {
                            this->MoveEntryToParentFolder(cur_entry);
                        }
                        else if(option == 2) {
                            this->MoveEntryToRoot(cur_entry);
                        }
                    }
                    else if(cur_entry.Is<EntryType::Application>()) {
                        // NX Dash: the game's options, as the console's own HOME used to offer them
                        // (minus the online ones), plus the shelf ones, in one glass sheet
                        const auto app_id = cur_entry.app_info.app_id;
                        const auto in_root = this->entry_menu->IsInRoot();
                        const auto has_take_over = g_GlobalSettings.cache_hb_takeover_app_id != cur_entry.app_info.app_id;
                        enum : s32 { OptMove = 1, OptNew, OptRemoveShelf, OptVerify, OptArchive, OptDelete, OptTakeOver };
                        std::vector<EntryMenu::GameOption> opts;
                        const auto g_shelf = nxt::T("gopt_g_shelf");
                        const auto g_data = nxt::T("gopt_g_data");
                        const auto g_more = nxt::T("gopt_g_more");
                        opts.push_back({ g_shelf, nxt::T("opt_move"), "", false, false, OptMove });
                        opts.push_back({ g_shelf, nxt::T("opt_new"), "", false, false, OptNew });
                        if(!in_root) {
                            opts.push_back({ g_shelf, nxt::T("opt_remove"), "", false, false, OptRemoveShelf });
                        }
                        opts.push_back({ g_data, nxt::T("diag_verify"), nxt::T("gopt_verify_sub"), false, false, OptVerify });
                        opts.push_back({ g_data, nxt::T("gopt_archive"), nxt::T("gopt_archive_sub"), false, true, OptArchive });
                        opts.push_back({ g_data, nxt::T("gopt_delete"), nxt::T("gopt_delete_sub"), true, true, OptDelete });
                        if(has_take_over) {
                            opts.push_back({ g_more, nxt::T("gopt_takeover"), nxt::T("gopt_takeover_sub"), false, false, OptTakeOver });
                        }

                        // One line of facts: version, space used and where it lives
                        std::string info = cur_entry.control.version.empty() ? std::string() : ("v" + cur_entry.control.version);
                        {
                            NsApplicationOccupiedSize occ = {};
                            if(R_SUCCEEDED(nsCalculateApplicationOccupiedSize(app_id, &occ))) {
                                u64 total = 0;
                                bool on_sd = false;
                                bool on_nand = false;
                                for(u32 i = 0; i < 4; i++) {
                                    const auto base = occ.unk_x0 + i * 0x20;
                                    const auto storage = base[0];
                                    u64 a = 0, p = 0, c = 0;
                                    memcpy(&a, base + 0x08, sizeof(u64));
                                    memcpy(&p, base + 0x10, sizeof(u64));
                                    memcpy(&c, base + 0x18, sizeof(u64));
                                    const auto sz = a + p + c;
                                    if(sz == 0) {
                                        continue;
                                    }
                                    total += sz;
                                    if(storage == NcmStorageId_SdCard) {
                                        on_sd = true;
                                    }
                                    else if(storage == NcmStorageId_BuiltInUser) {
                                        on_nand = true;
                                    }
                                }
                                if(total > 0) {
                                    char buf[64];
                                    const auto gb = (double)total / (1024.0 * 1024.0 * 1024.0);
                                    if(gb >= 1.0) {
                                        snprintf(buf, sizeof(buf), "%.1f GB", gb);
                                    }
                                    else {
                                        snprintf(buf, sizeof(buf), "%.0f MB", (double)total / (1024.0 * 1024.0));
                                    }
                                    info += (info.empty() ? "" : "   ·   ") + std::string(buf);
                                    if(on_sd || on_nand) {
                                        info += "   ·   " + nxt::T((on_sd && !on_nand) ? "gopt_on_sd" : ((on_nand && !on_sd) ? "gopt_on_nand" : "gopt_on_both"));
                                    }
                                }
                            }
                        }

                        const auto title = cur_entry.control.name;
                        this->entry_menu->GameOptionsOpen(LoadApplicationIconTexture(app_id), title, info, opts, [this, app_id, cur_entry](const s32 id) {
                            auto entry = cur_entry;
                            switch(id) {
                                case OptMove: this->ShelfMoveEntryToCategory(entry); break;
                                case OptNew: this->ShelfNewCategoryWithEntry(entry); break;
                                case OptRemoveShelf: this->MoveEntryToRoot(entry); break;
                                case OptVerify: this->NxStartVerify(app_id); break;
                                case OptArchive:
                                case OptDelete: {
                                    if(g_GlobalSettings.IsSuspended() && (g_GlobalSettings.system_status.suspended_app_id == app_id)) {
                                        pu::audio::PlaySfx(this->error_sfx);
                                        g_MenuApplication->ShowNotification(nxt::T("gopt_close_first"));
                                        break;
                                    }
                                    const auto rc = (id == OptArchive) ? nsDeleteApplicationEntity(app_id) : nsDeleteApplicationCompletely(app_id);
                                    if(R_SUCCEEDED(rc)) {
                                        g_MenuApplication->ShowNotification(nxt::T((id == OptArchive) ? "gopt_archived" : "gopt_deleted"));
                                        this->Reload();
                                    }
                                    else {
                                        pu::audio::PlaySfx(this->error_sfx);
                                        g_MenuApplication->ShowNotification(nxt::T("gopt_failed") + " " + util::FormatResultDisplay(rc));
                                    }
                                    break;
                                }
                                case OptTakeOver: {
                                    g_GlobalSettings.SetHomebrewTakeoverApplicationId(entry.app_info.record.id);
                                    g_MenuApplication->ShowNotification(GetLanguageString("app_take_over_done"));
                                    break;
                                }
                            }
                        });
                    }
                    else if(cur_entry.IsSpecial()) {
                        std::vector<std::string> options = { };
                        if(!this->entry_menu->IsInRoot()) {
                            options.push_back(GetLanguageString("entry_move_parent"));
                            options.push_back(GetLanguageString("entry_move_root"));
                        }
                        options.push_back(GetLanguageString("cancel"));
                        const auto option = g_MenuApplication->DisplayDialog(GetLanguageString("entry_options"), GetLanguageString("entry_action"), options, true);
                        if(option == 0) {
                            this->MoveEntryToParentFolder(cur_entry);
                        }
                        else if(option == 1) {
                            this->MoveEntryToRoot(cur_entry);
                        }
                    }
                }
            }
        }
        else if(keys_down & HidNpadButton_L) {
            if(this->entry_menu->MoveToPreviousPage()) {
                pu::audio::PlaySfx(this->page_move_sfx);
            }
        }
        else if(keys_down & HidNpadButton_R) {
            if(this->entry_menu->MoveToNextPage()) {
                pu::audio::PlaySfx(this->page_move_sfx);
            }
        }
    }

    void MainMenuLayout::menu_FocusedEntryChanged(const bool has_prev_entry, const bool is_prev_entry_suspended, const bool is_cur_entry_suspended) {
        this->cur_entry_main_text->SetVisible(true);
        this->cur_entry_sub_text->SetVisible(true);
        this->input_bar_changed = true;

        this->entry_menu_left_icon->SetVisible(!this->entry_menu->IsMenuStart());

        g_GlobalSettings.UpdateMenuIndex(this->entry_menu->GetFocusedEntryIndex());

        if(this->entry_menu->IsFocusedNonemptyEntry()) {
            auto &cur_entry = this->entry_menu->GetFocusedEntry();
            if(cur_entry.Is<EntryType::Folder>()) {
                this->SetTopMenuFolder();
                // TODO: show folder entry count?
                // this->cur_entry_author_text->SetText(std::to_string(folder_entry_count) + " " + ((folder_entry_count == 1) ? "One entry" : "Multiple entries";
                this->cur_entry_main_text->SetText(cur_entry.folder_info.name);
                this->cur_entry_sub_text->SetVisible(false);
            }
            else if(cur_entry.Is<EntryType::SpecialEntryMiiEdit>()) {
                this->SetTopMenuDefault();
                this->cur_entry_main_text->SetText(GetLanguageString("special_entry_text_mii_edit"));
                this->cur_entry_sub_text->SetVisible(false);
            }
            else if(cur_entry.Is<EntryType::SpecialEntryWebBrowser>()) {
                this->SetTopMenuDefault();
                this->cur_entry_main_text->SetText(GetLanguageString("special_entry_text_web_browser"));
                this->cur_entry_sub_text->SetVisible(false);
            }
            else if(cur_entry.Is<EntryType::SpecialEntryUserPage>()) {
                this->SetTopMenuDefault();
                this->cur_entry_main_text->SetText(g_UserName);
                this->cur_entry_sub_text->SetVisible(false);
            }
            else if(cur_entry.Is<EntryType::SpecialEntrySettings>()) {
                this->SetTopMenuDefault();
                this->cur_entry_main_text->SetText(GetLanguageString("special_entry_text_settings"));
                this->cur_entry_sub_text->SetVisible(false);
            }
            else if(cur_entry.Is<EntryType::SpecialEntryThemes>()) {
                this->SetTopMenuDefault();
                this->cur_entry_main_text->SetText(GetLanguageString("special_entry_text_themes"));
                this->cur_entry_sub_text->SetVisible(false);
            }
            else if(cur_entry.Is<EntryType::SpecialEntryControllers>()) {
                this->SetTopMenuDefault();
                this->cur_entry_main_text->SetText(GetLanguageString("special_entry_text_controllers"));
                this->cur_entry_sub_text->SetVisible(false);
            }
            else if(cur_entry.Is<EntryType::SpecialEntryAlbum>()) {
                this->SetTopMenuDefault();
                this->cur_entry_main_text->SetText(GetLanguageString("special_entry_text_album"));
                this->cur_entry_sub_text->SetVisible(false);
            }
            else if(cur_entry.Is<EntryType::SpecialEntryAmiibo>()) {
                this->SetTopMenuDefault();
                this->cur_entry_main_text->SetText(GetLanguageString("special_entry_text_amiibo"));
                this->cur_entry_sub_text->SetVisible(false);
            }
            else {
                if(cur_entry.Is<EntryType::Application>()) {
                    this->SetTopMenuApplication();
                }
                else {
                    this->SetTopMenuHomebrew();
                }

                cur_entry.TryLoadNacp();

                if(!cur_entry.control.name.empty()) {
                    this->cur_entry_main_text->SetText(cur_entry.control.name);
                }
                else {
                    this->cur_entry_main_text->SetText("???");
                }

                if(!cur_entry.control.author.empty()) {
                    if(!cur_entry.control.version.empty()) {
                        this->cur_entry_sub_text->SetText(cur_entry.control.version + ", " + cur_entry.control.author);
                    }
                    else {
                        this->cur_entry_sub_text->SetText(cur_entry.control.author);
                    }
                }
                else {
                    if(!cur_entry.control.version.empty()) {
                        this->cur_entry_sub_text->SetText(cur_entry.control.version);
                    }
                    else {
                        this->cur_entry_sub_text->SetText("???");
                    }
                }
            }
        }
        else {
            this->SetTopMenuDefault();
            this->cur_entry_main_text->SetVisible(false);
            this->cur_entry_sub_text->SetVisible(false);
        }

        if(g_GlobalSettings.IsSuspended() && has_prev_entry) {
            if(is_prev_entry_suspended && !is_cur_entry_suspended) {
                RequestHideLoseFocusScreenCaptureBackground();
            }
            else if(!is_prev_entry_suspended && is_cur_entry_suspended) {
                RequestShowGainFocusScreenCaptureBackground();
            }
        }
    }

    void MainMenuLayout::LaunchHomebrewApplication(const Entry &hb_entry) {
        // Take care if there is a suspended app
        auto do_launch = true;
        if(g_GlobalSettings.IsSuspended()) {
            do_launch = false;
            this->HandleCloseSuspended();
            if(!g_GlobalSettings.IsSuspended()) {
                do_launch = true;
            }
        }

        if(do_launch) {
            pu::audio::PlaySfx(this->launch_hb_sfx);
            
            const auto ipt = CreateLaunchTargetInput(hb_entry.hb_info.nro_target);

            this->PlayLaunchTransition();
            const auto rc = smi::LaunchHomebrewApplication(ipt.nro_path, ipt.nro_argv);
            if(R_SUCCEEDED(rc)) {
                session::Start();
                g_MenuApplication->Finalize();
                return;
            }
            else {
                this->entry_menu->ResetLaunchAnim();
                g_MenuApplication->FadeIn();
                g_MenuApplication->ResetFade();
                g_MenuApplication->ShowNotification(GetLanguageString("app_launch_error") + ": " + util::FormatResultDisplay(rc));
            }
        }
    }

    MainMenuLayout::MainMenuLayout() : IMenuLayout(), last_quick_menu_on(false), start_time_elapsed(false), is_incrementing_decrementing(false), next_reload_user_changed(false) {
        UL_LOG_INFO("Creating MainMenuLayout...");
        const auto time = std::chrono::system_clock::now();
        // TODO (low priority): like nxlink but for sending themes and quickly being able to test them?
        this->cur_folder_path = g_GlobalSettings.system_status.last_menu_path;

        this->quick_menu = nullptr;

        this->post_suspend_sfx = nullptr;
        this->cursor_move_sfx = nullptr;
        this->page_move_sfx = nullptr;
        this->entry_select_sfx = nullptr;
        this->entry_move_sfx = nullptr;
        this->entry_swap_sfx = nullptr;
        this->entry_cancel_select_sfx = nullptr;
        this->entry_move_into_sfx = nullptr;
        this->home_press_sfx = nullptr;
        this->logoff_sfx = nullptr;
        this->launch_app_sfx = nullptr;
        this->launch_hb_sfx = nullptr;
        this->close_suspended_sfx = nullptr;
        this->open_folder_sfx = nullptr;
        this->close_folder_sfx = nullptr;
        this->open_mii_edit_sfx = nullptr;
        this->open_web_browser_sfx = nullptr;
        this->open_user_page_sfx = nullptr;
        this->open_settings_sfx = nullptr;
        this->open_themes_sfx = nullptr;
        this->open_controllers_sfx = nullptr;
        this->open_album_sfx = nullptr;
        this->open_amiibo_sfx = nullptr;
        this->open_quick_menu_sfx = nullptr;
        this->close_quick_menu_sfx = nullptr;
        this->resume_app_sfx = nullptr;
        this->create_folder_sfx = nullptr;
        this->create_hb_entry_sfx = nullptr;
        this->entry_remove_sfx = nullptr;
        this->error_sfx = nullptr;
        this->menu_increment_sfx = nullptr;
        this->menu_decrement_sfx = nullptr;

        // Load banners first
        this->Add(EntryMenuBackdrop::New(&this->entry_menu));

        this->top_menu_default_bg = pu::ui::elm::Image::New(0, 0, TryFindLoadImageHandle("ui/Main/TopMenuBackground/Default"));
        this->top_menu_folder_bg = pu::ui::elm::Image::New(0, 0, TryFindLoadImageHandle("ui/Main/TopMenuBackground/Folder"));
        this->top_menu_app_bg = pu::ui::elm::Image::New(0, 0, TryFindLoadImageHandle("ui/Main/TopMenuBackground/Application"));
        this->top_menu_hb_bg = pu::ui::elm::Image::New(0, 0, TryFindLoadImageHandle("ui/Main/TopMenuBackground/Homebrew"));
        g_GlobalSettings.ApplyConfigForElement("main_menu", "top_menu_bg", this->top_menu_default_bg);
        g_GlobalSettings.ApplyConfigForElement("main_menu", "top_menu_bg", this->top_menu_folder_bg);
        g_GlobalSettings.ApplyConfigForElement("main_menu", "top_menu_bg", this->top_menu_app_bg);
        g_GlobalSettings.ApplyConfigForElement("main_menu", "top_menu_bg", this->top_menu_hb_bg);
        this->Add(this->top_menu_default_bg);
        this->Add(this->top_menu_folder_bg);
        this->Add(this->top_menu_app_bg);
        this->Add(this->top_menu_hb_bg);

        // Then load buttons and other UI elements
        this->logo_top_icon = ClickableImage::New(0, 0, GetLogoTexture());
        this->logo_top_icon->SetWidth(LogoSize);
        this->logo_top_icon->SetHeight(LogoSize);
        this->logo_top_icon->SetOnClick(&ShowAboutDialog);
        g_GlobalSettings.ApplyConfigForElement("main_menu", "logo_top_icon", this->logo_top_icon, false); // Sorry theme makers... uLaunch's logo must be visible, but can be moved
        this->Add(this->logo_top_icon);

        this->connection_top_icon = pu::ui::elm::Image::New(0, 0, TryFindLoadImageHandle("ui/Main/TopIcon/Connection/None"));
        g_GlobalSettings.ApplyConfigForElement("main_menu", "connection_top_icon", this->connection_top_icon);
        this->Add(this->connection_top_icon);

        this->InitializeTimeText(this->time_mtext, "main_menu", "time_text");

        this->date_text = pu::ui::elm::TextBlock::New(0, 0, "...");
        this->date_text->SetColor(g_MenuApplication->GetTextColor());
        g_GlobalSettings.ApplyConfigForElement("main_menu", "date_text", this->date_text);
        this->Add(this->date_text);

        this->battery_text = pu::ui::elm::TextBlock::New(0, 0, "...");
        this->battery_text->SetColor(g_MenuApplication->GetTextColor());
        g_GlobalSettings.ApplyConfigForElement("main_menu", "battery_text", this->battery_text);
        this->Add(this->battery_text);

        this->battery_top_icon = pu::ui::elm::Image::New(0, 0, TryFindLoadImageHandle("ui/Main/TopIcon/Battery/100"));
        this->battery_charging_top_icon = pu::ui::elm::Image::New(0, 0, TryFindLoadImageHandle("ui/Main/TopIcon/Battery/Charging"));
        this->battery_charging_top_icon->SetVisible(false);
        g_GlobalSettings.ApplyConfigForElement("main_menu", "battery_top_icon", this->battery_top_icon);
        g_GlobalSettings.ApplyConfigForElement("main_menu", "battery_top_icon", this->battery_charging_top_icon);
        this->Add(this->battery_top_icon);
        this->Add(this->battery_charging_top_icon);

        this->input_bar = InputBar::New(0, 0, "ui/Main/InputBarBackground");
        g_GlobalSettings.ApplyConfigForElement("main_menu", "input_bar", this->input_bar);
        this->Add(this->input_bar);
        this->input_bar_changed = true;

        this->cur_path_text = pu::ui::elm::TextBlock::New(0, 0, this->cur_folder_path);
        this->cur_path_text->SetColor(g_MenuApplication->GetTextColor());
        g_GlobalSettings.ApplyConfigForElement("main_menu", "cur_path_text", this->cur_path_text);

        this->cur_entry_main_text = pu::ui::elm::TextBlock::New(0, 0, "...");
        this->cur_entry_main_text->SetColor(g_MenuApplication->GetTextColor());
        g_GlobalSettings.ApplyConfigForElement("main_menu", "cur_entry_main_text", this->cur_entry_main_text);

        this->cur_entry_sub_text = pu::ui::elm::TextBlock::New(0, 0, "...");
        this->cur_entry_sub_text->SetColor(g_MenuApplication->GetTextColor());
        g_GlobalSettings.ApplyConfigForElement("main_menu", "cur_entry_sub_text", this->cur_entry_sub_text);

        this->entry_menu_bg = pu::ui::elm::Image::New(0, 0, TryFindLoadImageHandle("ui/Main/EntryMenuBackground"));
        g_GlobalSettings.ApplyConfigForElement("main_menu", "entry_menu_bg", this->entry_menu_bg);
        this->Add(this->entry_menu_bg);

        this->entry_menu_left_icon = pu::ui::elm::Image::New(0, 0, TryFindLoadImageHandle("ui/Main/EntryMenuLeftIcon"));
        g_GlobalSettings.ApplyConfigForElement("main_menu", "entry_menu_left_icon", this->entry_menu_left_icon);
        this->Add(this->entry_menu_left_icon);

        this->entry_menu_right_icon = pu::ui::elm::Image::New(0, 0, TryFindLoadImageHandle("ui/Main/EntryMenuRightIcon"));
        g_GlobalSettings.ApplyConfigForElement("main_menu", "entry_menu_right_icon", this->entry_menu_right_icon);
        this->Add(this->entry_menu_right_icon);

        this->Add(this->cur_entry_main_text);
        this->Add(this->cur_entry_sub_text);

        this->Add(this->cur_path_text);
        UL_LOG_INFO("MainMenuLayout create: done before entry menu, so far %lld ms", std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::system_clock::now() - time).count());

        this->entry_menu = EntryMenu::New(0, 0, g_GlobalSettings.system_status.last_menu_fs_path, std::bind(&MainMenuLayout::menu_EntryInputPressed, this, std::placeholders::_1), std::bind(&MainMenuLayout::menu_FocusedEntryChanged, this, std::placeholders::_1, std::placeholders::_2, std::placeholders::_3), [&]() {
            pu::audio::PlaySfx(this->cursor_move_sfx);
        });
        g_GlobalSettings.ApplyConfigForElement("main_menu", "entry_menu", this->entry_menu);
        this->entry_menu->SetNxDashCallbacks([&](const EntryMenu::SheetAction action) {
            switch(action) {
                case EntryMenu::SheetAction::Resume: {
                    this->StartResume();
                    break;
                }
                case EntryMenu::SheetAction::Close: {
                    this->HandleCloseSuspended();
                    break;
                }
                case EntryMenu::SheetAction::Album: {
                    pu::audio::PlaySfx(this->open_album_sfx);
                    ShowAlbum();
                    break;
                }
                case EntryMenu::SheetAction::Homebrew: {
                    // The homebrew menu opens through the Album slot (Atmosphère's override), the same proven
                    // path the old Album icon used: works with a game paused. Loading hbmenu directly as an
                    // applet crashed uLoader (2347-0005) while a game held the memory.
                    pu::audio::PlaySfx(this->launch_hb_sfx);
                    ShowAlbum();
                    break;
                }
                case EntryMenu::SheetAction::BluetoothPair: {
                    // Pairing lives in Settings: open its device search directly
                    ShowSettingsMenu();
                    g_MenuApplication->GetSettingsMenuLayout()->OpenSubmenu(SettingMenu::Bluetooth, SettingSubmenu::Bluetooth_BluetoothAudioDiscover);
                    break;
                }
                case EntryMenu::SheetAction::PlayOther: {
                    // Close the paused game and start the chosen one, no detour through the shelf
                    const auto app_id = this->entry_menu->GetPlayOtherAppId();
                    if(app_id == 0) {
                        break;
                    }
                    this->DoTerminateApplication();
                    this->entry_menu->CloseSheetForResume();
                    this->entry_menu->FocusAppEntry(app_id);
                    pu::audio::PlaySfx(this->launch_app_sfx);
                    this->PlayLaunchTransition();
                    const auto rc = smi::LaunchApplication(app_id);
                    if(R_SUCCEEDED(rc)) {
                        session::Start(app_id);
                        g_MenuApplication->Finalize();
                    }
                    else {
                        this->entry_menu->ResetLaunchAnim();
                        g_MenuApplication->FadeIn();
                        g_MenuApplication->ResetFade();
                        g_MenuApplication->ShowNotification(GetLanguageString("app_launch_error") + ": " + util::FormatResultDisplay(rc));
                    }
                    break;
                }
                default:
                    break;
            }
        }, [&](const std::string &fs_path, const std::string &name) {
            if(name.empty()) {
                this->MoveToRoot(false);
            }
            else {
                this->cur_folder_path = "";
                this->PushFolder(name);
                this->cur_path_text->SetText(this->cur_folder_path);
                this->MoveTo(fs_path, false);
            }
        });
        this->Add(this->entry_menu);

        this->Add(GetScreenCaptureBackground());
        this->Add(EntryMenuOverlay::New(this->entry_menu));

        this->quick_menu = QuickMenu::New();
        this->Add(this->quick_menu);

        // NX Dash: the intro goes last so it covers everything, including the quick menu
        this->Add(NxIntro::New());

        this->startup_tp = std::chrono::steady_clock::now();
        UL_LOG_INFO("MainMenuLayout created in %lld ms", std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::system_clock::now() - time).count());
    }

    void MainMenuLayout::NxStartVerify(const u64 app_id) {
        for(const auto id: g_GlobalSettings.in_verify_app_ids) {
            if(id == app_id) {
                g_MenuApplication->ShowNotification(GetLanguageString("app_verify_wait"));
                return;
            }
        }
        if(R_SUCCEEDED(smi::StartVerifyApplication(app_id))) {
            g_GlobalSettings.in_verify_app_ids.push_back(app_id);
            g_MenuApplication->ShowNotification(nxt::T("diag_verify_started"));
        }
        else {
            pu::audio::PlaySfx(this->error_sfx);
            g_MenuApplication->ShowNotification(GetLanguageString("app_verify_error"));
        }
    }

    void MainMenuLayout::LoadSfx() {
        this->post_suspend_sfx = pu::audio::LoadSfx(TryGetActiveThemeResource("sound/Main/PostSuspend.wav"));
        this->cursor_move_sfx = pu::audio::LoadSfx(TryGetActiveThemeResource("sound/Main/CursorMove.wav"));
        this->page_move_sfx = pu::audio::LoadSfx(TryGetActiveThemeResource("sound/Main/PageMove.wav"));
        this->entry_select_sfx = pu::audio::LoadSfx(TryGetActiveThemeResource("sound/Main/EntrySelect.wav"));
        this->entry_move_sfx = pu::audio::LoadSfx(TryGetActiveThemeResource("sound/Main/EntryMove.wav"));
        this->entry_swap_sfx = pu::audio::LoadSfx(TryGetActiveThemeResource("sound/Main/EntrySwap.wav"));
        this->entry_cancel_select_sfx = pu::audio::LoadSfx(TryGetActiveThemeResource("sound/Main/EntryCancelSelect.wav"));
        this->entry_move_into_sfx = pu::audio::LoadSfx(TryGetActiveThemeResource("sound/Main/EntryMoveInto.wav"));
        this->home_press_sfx = pu::audio::LoadSfx(TryGetActiveThemeResource("sound/Main/HomePress.wav"));
        this->logoff_sfx = pu::audio::LoadSfx(TryGetActiveThemeResource("sound/Main/Logoff.wav"));
        this->launch_app_sfx = pu::audio::LoadSfx(TryGetActiveThemeResource("sound/Main/LaunchApplication.wav"));
        this->launch_hb_sfx = pu::audio::LoadSfx(TryGetActiveThemeResource("sound/Main/LaunchHomebrew.wav"));
        this->close_suspended_sfx = pu::audio::LoadSfx(TryGetActiveThemeResource("sound/Main/CloseSuspended.wav"));
        this->open_folder_sfx = pu::audio::LoadSfx(TryGetActiveThemeResource("sound/Main/OpenFolder.wav"));
        this->close_folder_sfx = pu::audio::LoadSfx(TryGetActiveThemeResource("sound/Main/CloseFolder.wav"));
        this->open_mii_edit_sfx = pu::audio::LoadSfx(TryGetActiveThemeResource("sound/Main/OpenMiiEdit.wav"));
        this->open_web_browser_sfx = pu::audio::LoadSfx(TryGetActiveThemeResource("sound/Main/OpenWebBrowser.wav"));
        this->open_user_page_sfx = pu::audio::LoadSfx(TryGetActiveThemeResource("sound/Main/OpenUserPage.wav"));
        this->open_settings_sfx = pu::audio::LoadSfx(TryGetActiveThemeResource("sound/Main/OpenSettings.wav"));
        this->open_themes_sfx = pu::audio::LoadSfx(TryGetActiveThemeResource("sound/Main/OpenThemes.wav"));
        this->open_controllers_sfx = pu::audio::LoadSfx(TryGetActiveThemeResource("sound/Main/OpenControllers.wav"));
        this->open_album_sfx = pu::audio::LoadSfx(TryGetActiveThemeResource("sound/Main/OpenAlbum.wav"));
        this->open_amiibo_sfx = pu::audio::LoadSfx(TryGetActiveThemeResource("sound/Main/OpenAmiibo.wav"));
        this->open_quick_menu_sfx = pu::audio::LoadSfx(TryGetActiveThemeResource("sound/Main/OpenQuickMenu.wav"));
        this->close_quick_menu_sfx = pu::audio::LoadSfx(TryGetActiveThemeResource("sound/Main/CloseQuickMenu.wav"));
        this->resume_app_sfx = pu::audio::LoadSfx(TryGetActiveThemeResource("sound/Main/ResumeApplication.wav"));
        this->create_folder_sfx = pu::audio::LoadSfx(TryGetActiveThemeResource("sound/Main/CreateFolder.wav"));
        this->create_hb_entry_sfx = pu::audio::LoadSfx(TryGetActiveThemeResource("sound/Main/CreateHomebrewEntry.wav"));
        this->entry_remove_sfx = pu::audio::LoadSfx(TryGetActiveThemeResource("sound/Main/EntryRemove.wav"));
        this->error_sfx = pu::audio::LoadSfx(TryGetActiveThemeResource("sound/Main/Error.wav"));
        this->menu_increment_sfx = pu::audio::LoadSfx(TryGetActiveThemeResource("sound/Main/MenuIncrement.wav"));
        this->menu_decrement_sfx = pu::audio::LoadSfx(TryGetActiveThemeResource("sound/Main/MenuDecrement.wav"));
    }

    void MainMenuLayout::DisposeSfx() {
        pu::audio::DestroySfx(this->post_suspend_sfx);
        pu::audio::DestroySfx(this->cursor_move_sfx);
        pu::audio::DestroySfx(this->page_move_sfx);
        pu::audio::DestroySfx(this->entry_select_sfx);
        pu::audio::DestroySfx(this->entry_move_sfx);
        pu::audio::DestroySfx(this->entry_swap_sfx);
        pu::audio::DestroySfx(this->entry_cancel_select_sfx);
        pu::audio::DestroySfx(this->entry_move_into_sfx);
        pu::audio::DestroySfx(this->home_press_sfx);
        pu::audio::DestroySfx(this->logoff_sfx);
        pu::audio::DestroySfx(this->launch_app_sfx);
        pu::audio::DestroySfx(this->launch_hb_sfx);
        pu::audio::DestroySfx(this->close_suspended_sfx);
        pu::audio::DestroySfx(this->open_folder_sfx);
        pu::audio::DestroySfx(this->close_folder_sfx);
        pu::audio::DestroySfx(this->open_mii_edit_sfx);
        pu::audio::DestroySfx(this->open_web_browser_sfx);
        pu::audio::DestroySfx(this->open_user_page_sfx);
        pu::audio::DestroySfx(this->open_settings_sfx);
        pu::audio::DestroySfx(this->open_themes_sfx);
        pu::audio::DestroySfx(this->open_controllers_sfx);
        pu::audio::DestroySfx(this->open_album_sfx);
        pu::audio::DestroySfx(this->open_quick_menu_sfx);
        pu::audio::DestroySfx(this->close_quick_menu_sfx);
        pu::audio::DestroySfx(this->resume_app_sfx);
        pu::audio::DestroySfx(this->create_folder_sfx);
        pu::audio::DestroySfx(this->create_hb_entry_sfx);
        pu::audio::DestroySfx(this->entry_remove_sfx);
        pu::audio::DestroySfx(this->error_sfx);
    }

    void MainMenuLayout::OnMenuInput(const u64 keys_down, const u64 keys_up, const u64 keys_held, const pu::ui::TouchPoint touch_pos) {
        const auto quick_menu_on = this->quick_menu->IsOn();
        if(this->last_quick_menu_on != quick_menu_on) {
            this->last_quick_menu_on = quick_menu_on;
            this->entry_menu->SetEnabled(!quick_menu_on);

            if(quick_menu_on) {
                pu::audio::PlaySfx(this->open_quick_menu_sfx);
            }
            else {
                pu::audio::PlaySfx(this->close_quick_menu_sfx);
            }
        }
        if(quick_menu_on) {
            return;
        }

        ////////////////////////////////////////////////////////

        if(this->input_bar_changed) {
            this->input_bar_changed = false;
            this->input_bar->ClearInputs();

            if(this->entry_menu->IsFocusedNonemptyEntry()) {
                if(this->entry_menu->IsAnySelected()) {
                    this->input_bar->AddSetInput(HidNpadButton_A, GetLanguageString("input_move_selected"));
                }
                else if(this->entry_menu->IsFocusedEntrySuspended()) {
                    this->input_bar->AddSetInput(HidNpadButton_A | InputBar::MetaHomeNpadButton, GetLanguageString("input_resume_suspended"));
                }
                else {
                    const auto &cur_entry = this->entry_menu->GetFocusedEntry();
                    if(cur_entry.Is<EntryType::Folder>()) {
                        this->input_bar->AddSetInput(HidNpadButton_A, GetLanguageString("input_open_folder"));
                    }
                    else {
                        this->input_bar->AddSetInput(HidNpadButton_A, GetLanguageString("input_launch_entry"));
                    }
                }

                if(this->entry_menu->IsAnySelected()) {
                    this->input_bar->AddSetInput(HidNpadButton_X, GetLanguageString("input_cancel_selection"));
                }
                else if(this->entry_menu->IsFocusedEntrySuspended()) {
                    this->input_bar->AddSetInput(HidNpadButton_X, GetLanguageString("input_close_suspended"));
                }
                else if(this->entry_menu->IsFocusedNonemptyEntry()) {
                    const auto &cur_entry = this->entry_menu->GetFocusedEntry();
                    if(!cur_entry.IsSpecial()) {
                        this->input_bar->AddSetInput(HidNpadButton_X, GetLanguageString("input_entry_options"));
                    }
                }

                if(!this->entry_menu->IsAnySelected()) {
                    this->input_bar->AddSetInput(HidNpadButton_Y, nxdash::On("roulette") ? nxt::T("in_roulette") : GetLanguageString("input_select_entry"));
                }

                if(this->entry_menu->IsAnySelected()) {
                    this->input_bar->AddSetInput(HidNpadButton_B, GetLanguageString("input_cancel_selection"));
                }
                else if(!this->entry_menu->IsInRoot()) {
                    this->input_bar->AddSetInput(HidNpadButton_B, GetLanguageString("input_folder_back"));
                }
            }
            else {
                if(this->entry_menu->IsAnySelected()) {
                    this->input_bar->AddSetInput(HidNpadButton_A, GetLanguageString("input_move_selected"));
                    this->input_bar->AddSetInput(HidNpadButton_B, GetLanguageString("input_cancel_selection"));
                    this->input_bar->AddSetInput(HidNpadButton_X, GetLanguageString("input_cancel_selection"));
                }
                else {
                    this->input_bar->AddSetInput(HidNpadButton_A, GetLanguageString("input_new_entry"));
                }
            }

            if(this->entry_menu->IsMenuStart()) {
                this->input_bar->AddSetInput(InputBar::MetaDpadNpadButton | InputBar::MetaAnyStickNpadButton | HidNpadButton_R, GetLanguageString("input_navigate"));
            }
            else {
                this->input_bar->AddSetInput(InputBar::MetaDpadNpadButton | InputBar::MetaAnyStickNpadButton | HidNpadButton_L | HidNpadButton_R, GetLanguageString("input_navigate"));
            }

            if(this->entry_menu->IsInRoot() && !this->entry_menu->IsAnySelected()) {
                this->input_bar->AddSetInput(HidNpadButton_B, GetLanguageString("input_logoff"));
            }

            if(g_GlobalSettings.IsSuspended() && !this->entry_menu->IsFocusedEntrySuspended()) {
                this->input_bar->AddSetInput(InputBar::MetaHomeNpadButton, GetLanguageString("input_resume_suspended"));
            }

            this->input_bar->AddSetInput(HidNpadButton_Minus, nxt::T("in_flip"));

            this->input_bar->AddSetInput(HidNpadButton_ZL | HidNpadButton_ZR, GetLanguageString("input_quick_menu"));
        }

        ///////////////////////////////

        const auto now_tp = std::chrono::steady_clock::now();

        this->UpdateConnectionTopIcon(this->connection_top_icon);
        this->UpdateTimeText(this->time_mtext);
        this->UpdateDateText(this->date_text);
        this->UpdateBatteryTextAndTopIcons(this->battery_text, this->battery_top_icon, this->battery_charging_top_icon);
        UpdateScreenCaptureBackground(this->entry_menu->IsFocusedEntrySuspended());

        if(!this->start_time_elapsed) {
            // Wait a bit before handling sent messages
            if(std::chrono::duration_cast<std::chrono::seconds>(now_tp - this->startup_tp).count() >= MessagesWaitTimeSeconds) {
                this->start_time_elapsed = true;
            }
        }

        if(this->start_time_elapsed && IsScreenCaptureBackgroundNotTransitioning()) {
            if(g_MenuApplication->GetConsumeLastLaunchFailed()) {
                pu::audio::PlaySfx(this->error_sfx);
                g_MenuApplication->DisplayDialog(GetLanguageString("app_launch"), GetLanguageString("app_unexpected_error"), { GetLanguageString("ok") }, true);
            }
            else if(g_MenuApplication->HasChosenHomebrew()) {
                const auto nro_path = g_MenuApplication->GetConsumeChosenHomebrew();
                if(IsNroNonRemovable(nro_path.c_str())) {
                    g_MenuApplication->ShowNotification(GetLanguageString("menu_chosen_hb_special"));
                }
                else {
                    pu::audio::PlaySfx(this->create_hb_entry_sfx);

                    // TODO (low priority): custom argv option?
                    const auto hb_entry = CreateHomebrewEntry(g_GlobalSettings.initial_last_menu_fs_path, nro_path, nro_path, g_GlobalSettings.initial_last_menu_index);
                    this->entry_menu->NotifyEntryAdded(hb_entry);
                    this->entry_menu->OrganizeUpdateEntries();
                    g_MenuApplication->ShowNotification(GetLanguageString("menu_chosen_hb_added"));
                }
            }
            else if(g_MenuApplication->HasGameCardMountFailure()) {
                pu::audio::PlaySfx(this->error_sfx);

                const auto gc_rc = g_MenuApplication->GetConsumeGameCardMountFailure();
                g_MenuApplication->DisplayDialog(GetLanguageString("gamecard"), GetLanguageString("gamecard_mount_failed") + " " + util::FormatResultDisplay(gc_rc), { GetLanguageString("ok") }, true);
            }
            else if(g_MenuApplication->HasActiveThemeLoadFailure()) {
                pu::audio::PlaySfx(this->error_sfx);

                const auto theme_rc = g_MenuApplication->GetConsumeActiveThemeLoadFailure();
                g_MenuApplication->DisplayDialog(GetLanguageString("theme_active"), GetLanguageString("theme_load_failed") + " " + util::FormatResultDisplay(theme_rc), { GetLanguageString("ok") }, true);
            }
            else if(g_MenuApplication->HasActiveThemeOutdated()) {
                g_MenuApplication->ConsumeActiveThemeOutdated();

                if(!g_GlobalSettings.system_status.warned_about_outdated_theme) {
                    pu::audio::PlaySfx(this->error_sfx);
                    UL_RC_ASSERT(smi::NotifyWarnedAboutOutdatedTheme());
                    g_MenuApplication->DisplayDialog(GetLanguageString("theme_active"), GetLanguageString("theme_outdated"), { GetLanguageString("ok") }, true);
                }
            }
        }

        if(g_MenuApplication->GetConsumeApplicationRecordReloadNeeded()) {
            // Reload just entry infos
            ReloadApplicationEntryInfos(this->entry_menu->GetEntries());
        }

        if(g_MenuApplication->GetConsumeApplicationEntryReloadNeeded()) {
            // Reload entries
            this->MoveTo("", true);
        }

        if(g_MenuApplication->HasVerifyFinishedPending()) {
            const auto app_id = g_MenuApplication->GetConsumeVerifyFinishedApplicationId();
            const auto rc = g_MenuApplication->GetConsumeVerifyResult();
            const auto detail_rc = g_MenuApplication->GetConsumeVerifyDetailResult();

            if(R_SUCCEEDED(rc) && R_SUCCEEDED(detail_rc)) {
                g_MenuApplication->DisplayDialog(GetLanguageString("app_verify"), GetLanguageString("app_verify_ok"), { GetLanguageString("ok") }, true, LoadApplicationIconTexture(app_id));
            }
            else {
                g_MenuApplication->DisplayDialog(GetLanguageString("app_verify"), GetLanguageString("app_verify_error") + ":\n\n" + util::FormatResultDisplay(rc) + "\n" + util::FormatResultDisplay(detail_rc), { GetLanguageString("ok") }, true);
            }

            auto it = std::find(g_GlobalSettings.in_verify_app_ids.begin(), g_GlobalSettings.in_verify_app_ids.end(), app_id);
            if(it != g_GlobalSettings.in_verify_app_ids.end()) {
                g_GlobalSettings.in_verify_app_ids.erase(it);
            }
            ReloadApplicationEntryInfos(this->entry_menu->GetEntries());
        }

        if(nxdash::g_IntroActive || (nxdash::g_Modal && !(keys_down & HidNpadButton_Minus))) {
            // An NX Dash overlay is up: nothing else here should react
        }
        else if(keys_down & (HidNpadButton_Minus | HidNpadButton_Plus)) {
            // NX Dash: the shelf has no grid to resize; minus turns the focused case around instead
            if((keys_down & HidNpadButton_Minus) && nxdash::On("flip")) {
                this->entry_menu->ToggleFlip();
            }
        }
        else if(keys_down & HidNpadButton_Minus) {
            if(!this->is_incrementing_decrementing && this->entry_menu->CanDecrementEntryHeightCount()) {
                pu::audio::PlaySfx(this->menu_decrement_sfx);
                this->is_incrementing_decrementing = true;
                this->entry_menu->DecrementEntryHeightCount();
                this->is_incrementing_decrementing = false;
            }
        }
        else if(keys_down & HidNpadButton_Plus) {
            if(!this->is_incrementing_decrementing) {
                pu::audio::PlaySfx(this->menu_increment_sfx);
                this->is_incrementing_decrementing = true;
                this->entry_menu->IncrementEntryHeightCount();
                this->is_incrementing_decrementing = false;
            }
        }
    }

    void MainMenuLayout::OnMenuUpdate() {
        
    }

    void MainMenuLayout::OnWake() {
        this->entry_menu->OnWake();
    }

    bool MainMenuLayout::OnHomeButtonPress() {
        UL_LOG_INFO("[nxdash] HOME (lock=%d suspended=%d)", this->entry_menu->IsLockOpen(), g_GlobalSettings.IsSuspended());
        if(this->entry_menu->IsLockOpen()) {
            // The lock screen is only left with its own three presses
            return true;
        }
        pu::audio::PlaySfx(this->home_press_sfx);

        if(g_GlobalSettings.IsSuspended()) {
            this->entry_menu->CloseSheetForResume();
            this->StartResume();
        }
        else {
            if(!this->entry_menu->IsInRoot() && this->entry_menu->IsMenuStart()) {
                this->MoveToRoot(true);
            }

            this->entry_menu->Rewind();
        }

        return true;
    }

    void MainMenuLayout::MoveTo(const std::string &new_path, const bool fade, std::function<void()> action) {
        if(fade) {
            g_MenuApplication->SetBackgroundFade();
            g_MenuApplication->FadeOut();

            if(action) {
                action();
            }
            this->DoMoveTo(new_path);

            g_MenuApplication->FadeIn();
        }
        else {
            this->DoMoveTo(new_path);
        }
    }

    void MainMenuLayout::Initialize() {
        if(HasScreenCaptureBackground()) {
            pu::audio::PlaySfx(this->post_suspend_sfx);
        }

        g_GlobalSettings.InitializeEntries();
    }

    void MainMenuLayout::Reload() {
        UL_RC_ASSERT(acc::GetAccountName(g_GlobalSettings.system_status.selected_user, g_UserName));
        this->entry_menu->Initialize(g_GlobalSettings.system_status.last_menu_index, this->next_reload_user_changed ? g_GlobalSettings.system_status.last_menu_fs_path : "");
        this->quick_menu->UpdateItems();
        this->next_reload_user_changed = false;
    }

    void MainMenuLayout::HandleCloseSuspended() {
        const auto option = g_MenuApplication->DisplayDialog(GetLanguageString("suspended_app"), GetLanguageString("suspended_app_close"), { GetLanguageString("yes"), GetLanguageString("no") }, true);
        if(option == 0) {
            this->DoTerminateApplication();
            this->input_bar_changed = true;
        }
    }

    void MainMenuLayout::HandleHomebrewLaunch(const Entry &hb_entry) {
        const auto can_launch_as_app = g_GlobalSettings.cache_hb_takeover_app_id != os::InvalidApplicationId;
        if(can_launch_as_app) {
            bool def_launch_as_app = false;
            UL_ASSERT_TRUE(g_GlobalSettings.config.GetEntry(cfg::ConfigEntryId::LaunchHomebrewApplicationByDefault, def_launch_as_app));
            if(def_launch_as_app) {
                this->LaunchHomebrewApplication(hb_entry);
                return;
            }
        }

        const auto option = g_MenuApplication->DisplayDialog(GetLanguageString("hb_launch"), GetLanguageString("hb_launch_conf"), { GetLanguageString("hb_applet"), GetLanguageString("hb_app"), GetLanguageString("cancel") }, true);
        if(option == 0) {
            pu::audio::PlaySfx(this->launch_hb_sfx);
            
            const auto proper_ipt = CreateLaunchTargetInput(hb_entry.hb_info.nro_target);

            g_MenuApplication->FadeOutToNonLibraryApplet();
            UL_RC_ASSERT(smi::LaunchHomebrewLibraryApplet(proper_ipt.nro_path, proper_ipt.nro_argv));
            g_MenuApplication->Finalize();
        }
        else if(option == 1) {
            if(can_launch_as_app) {
                this->LaunchHomebrewApplication(hb_entry);
            }
            else {
                g_MenuApplication->DisplayDialog(GetLanguageString("app_launch"), GetLanguageString("app_no_take_over_app"), { GetLanguageString("ok") }, true);
            }
        }
    }

    void MainMenuLayout::StopSelection() {
        this->entry_menu->ResetSelection();
    }

    void MainMenuLayout::DoTerminateApplication() {
        pu::audio::PlaySfx(this->close_suspended_sfx);

        auto &entries = this->entry_menu->GetEntries();
        u32 i = 0;
        for(const auto &entry : entries) {
            if(g_GlobalSettings.IsEntrySuspended(entry)) {
                break;
            }
            i++;
        }

        const auto closed_app_id = g_GlobalSettings.system_status.suspended_app_id;
        UL_RC_ASSERT(smi::TerminateApplication());
        session::Clear();
        // The game no longer holds its save: refresh its guide progress (no-op without a guide)
        NxGuideSync(closed_app_id);

        if(i < entries.size()) {
            // We need to reload the application record since its kind/type changed after closing it
            // (only if the entry is loaded, aka in the current folder)
            entries.at(i).ReloadApplicationInfo();
        }

        g_GlobalSettings.ResetSuspendedApplication();

        RequestHideScreenCaptureBackground();
    }

    void MainMenuLayout::ShelfMoveEntryToCategory(Entry &entry) {
        std::vector<Entry> folders;
        for(const auto &root_entry : LoadEntries(GetActiveMenuPath())) {
            if(root_entry.Is<EntryType::Folder>() && (root_entry.GetFolderPath() != this->entry_menu->GetPath())) {
                folders.push_back(root_entry);
            }
        }
        if(folders.empty()) {
            g_MenuApplication->ShowNotification(nxt::T("no_cats"));
            return;
        }
        // Dialogs only fit a handful of options
        if(folders.size() > 6) {
            folders.resize(6);
        }

        std::vector<std::string> options;
        for(const auto &folder : folders) {
            options.push_back(folder.folder_info.name);
        }
        options.push_back(GetLanguageString("cancel"));
        const auto option = g_MenuApplication->DisplayDialog(nxt::T("move_title"), nxt::T("move_q"), options, true);
        if((option >= 0) && (option < (s32)folders.size())) {
            Entry entry_copy(entry);
            entry_copy.MoveTo(folders.at(option).GetFolderPath());
            pu::audio::PlaySfx(this->entry_move_into_sfx);
            this->entry_menu->NotifyEntryRemoved(entry);
            this->entry_menu->OrganizeUpdateEntries();
            g_MenuApplication->ShowNotification(nxt::Sub(nxt::T("moved"), "name", std::string(folders.at(option).folder_info.name)));
        }
    }

    void MainMenuLayout::ShelfNewCategoryWithEntry(Entry &entry) {
        SwkbdConfig swkbd;
        UL_RC_ASSERT(swkbdCreate(&swkbd, 0));
        swkbdConfigMakePresetDefault(&swkbd);
        swkbdConfigSetType(&swkbd, SwkbdType_All);
        swkbdConfigSetGuideText(&swkbd, nxt::T("cat_name").c_str());
        char name_buf[500] = {};
        const auto rc = ShowSwkbd(&swkbd, name_buf, sizeof(name_buf));
        swkbdClose(&swkbd);

        std::string name(name_buf);
        while(!name.empty() && (name.at(0) == ' ')) {
            name.erase(name.begin());
        }
        if(R_FAILED(rc) || name.empty()) {
            return;
        }

        pu::audio::PlaySfx(this->create_folder_sfx);
        const auto folder_entry = CreateFolderEntry(GetActiveMenuPath(), name);
        if(this->entry_menu->IsInRoot()) {
            this->entry_menu->NotifyEntryAdded(folder_entry);
        }

        Entry entry_copy(entry);
        entry_copy.MoveTo(folder_entry.GetFolderPath());
        this->entry_menu->NotifyEntryRemoved(entry);
        this->entry_menu->OrganizeUpdateEntries();
        g_MenuApplication->ShowNotification(nxt::Sub(nxt::T("cat_created"), "name", name));
    }

    void MainMenuLayout::PlayLaunchTransition() {
        // The cover flies into the screen and everything ends on black; only then the game is asked to start
        this->entry_menu->StartLaunchAnim();
        while(this->entry_menu->IsLaunchAnimRunning()) {
            g_MenuApplication->CallForRender();
        }
        g_MenuApplication->FinishTransitionOnBlack();
    }

}

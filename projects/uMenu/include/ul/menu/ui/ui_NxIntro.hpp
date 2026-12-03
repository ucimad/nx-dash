#pragma once
#include <pu/Plutonium>
#include <ul/nxdash/nxdash_Config.hpp>
#include <SDL2/SDL_mixer.h>
#include <chrono>
#include <cstdio>
#include <ctime>
#include <vector>

// NX Dash intro: a short video (JPEG frames + WAV) played once per console boot,
// over everything, as the first thing NX Dash shows after the console boots (before the
// profile picker; if that is skipped, on the main menu). Any button skips it.
//
// Files on the SD card (so the video can be swapped without a new build):
//   sdmc:/ulaunch/nxdash_intro/intro.ini      frames=<count>  fps=<rate>
//   sdmc:/ulaunch/nxdash_intro/frames/0001.jpg ...
//   sdmc:/ulaunch/nxdash_intro/intro.wav      (optional)
// Turn it off with "intro=0" in sdmc:/ulaunch/nxdash.ini.

namespace ul::nxdash {
    inline bool g_IntroActive = false;
}

namespace ul::menu::ui {

    class NxIntro : public pu::ui::elm::Element {
        private:
            static constexpr const char *Dir = "sdmc:/ulaunch/nxdash_intro";
            static constexpr double FadeSeconds = 0.45;

            int state = 0;  // 0 not decided yet, 1 playing, 2 fading out, 3 finished
            int count = 0;
            double fps = 30.0;
            int cur = -1;
            pu::sdl2::Texture tex = nullptr;
            Mix_Chunk *chunk = nullptr;
            int chan = -1;
            std::chrono::steady_clock::time_point t0;
            std::chrono::steady_clock::time_point fade_t0;
            std::vector<pu::ui::elm::Element::Ref> hidden;   // elements kept hidden (no drawing, no input) while the video plays

            void SetHiddenVisible(const bool visible) {
                for(auto &e: this->hidden) {
                    e->SetVisible(visible);
                }
            }

            static double Seconds(const std::chrono::steady_clock::time_point &from) {
                return std::chrono::duration<double>(std::chrono::steady_clock::now() - from).count();
            }

            // The moment this boot started, from the clock minus the uptime: equal for the whole boot,
            // different after a restart, and unaffected by uMenu restarting (theme or language changes).
            static long long BootStamp() {
                const auto up = (long long)(armTicksToNs(armGetSystemTick()) / 1000000000ull);
                return (long long)::time(nullptr) - up;
            }

            bool AlreadyPlayedThisBoot() {
                const auto boot = BootStamp();
                char path[128];
                snprintf(path, sizeof(path), "%s/.played", Dir);
                long long stored = 0;
                if(auto f = fopen(path, "r")) {
                    if(fscanf(f, "%lld", &stored) != 1) {
                        stored = 0;
                    }
                    fclose(f);
                }
                const auto diff = boot - stored;
                if((stored != 0) && (diff > -20) && (diff < 20)) {
                    return true;
                }
                if(auto f = fopen(path, "w")) {
                    fprintf(f, "%lld\n", boot);
                    fclose(f);
                }
                return false;
            }

            bool Decide() {
                if(!nxdash::On("intro", true)) {
                    return false;
                }
                char path[128];
                snprintf(path, sizeof(path), "%s/intro.ini", Dir);
                auto f = fopen(path, "r");
                if(f == nullptr) {
                    return false;
                }
                char line[96];
                while(fgets(line, sizeof(line), f)) {
                    int iv = 0;
                    double dv = 0;
                    if(sscanf(line, "frames=%d", &iv) == 1) {
                        this->count = iv;
                    }
                    else if(sscanf(line, "fps=%lf", &dv) == 1) {
                        this->fps = dv;
                    }
                }
                fclose(f);
                if((this->count <= 0) || (this->fps <= 0.0) || (this->fps > 60.0)) {
                    return false;
                }
                if(this->AlreadyPlayedThisBoot()) {
                    return false;
                }
                snprintf(path, sizeof(path), "%s/intro.wav", Dir);
                this->chunk = Mix_LoadWAV(path);
                return true;
            }

            void ShowFrame(const int idx) {
                char path[128];
                snprintf(path, sizeof(path), "%s/frames/%04d.jpg", Dir, idx + 1);
                auto next = pu::ui::render::LoadImageFromFile(path);
                if(next != nullptr) {
                    if(this->tex != nullptr) {
                        pu::ui::render::DeleteTexture(this->tex);
                    }
                    this->tex = next;
                }
                this->cur = idx;
            }

            void BeginFade() {
                if(this->state == 1) {
                    this->state = 2;
                    this->fade_t0 = std::chrono::steady_clock::now();
                    this->SetHiddenVisible(true);
                    if(this->chan >= 0) {
                        Mix_FadeOutChannel(this->chan, (int)(FadeSeconds * 1000));
                    }
                }
            }

            void Finish() {
                const bool was_playing = (this->state == 1) || (this->state == 2);
                this->state = 3;
                nxdash::g_IntroActive = false;
                nxdash::g_IntroFinished = true;
                if(was_playing) {
                    this->SetHiddenVisible(true);
                }
                if(this->tex != nullptr) {
                    pu::ui::render::DeleteTexture(this->tex);
                    this->tex = nullptr;
                }
                if(this->chunk != nullptr) {
                    if(this->chan >= 0) {
                        Mix_HaltChannel(this->chan);
                    }
                    Mix_FreeChunk(this->chunk);
                    this->chunk = nullptr;
                }
            }

        public:
            NxIntro() {}
            PU_SMART_CTOR(NxIntro)

            // Elements that must not show or react while the video is on screen (e.g. the profile picker)
            void HideWhilePlaying(pu::ui::elm::Element::Ref elem) {
                this->hidden.push_back(elem);
            }
            ~NxIntro() {
                if(this->state != 3) {
                    this->Finish();
                }
            }

            inline s32 GetX() override { return 0; }
            inline s32 GetY() override { return 0; }
            inline s32 GetWidth() override { return pu::ui::render::ScreenWidth; }
            inline s32 GetHeight() override { return pu::ui::render::ScreenHeight; }

            void OnRender(pu::ui::render::Renderer::Ref &drawer, const s32 x, const s32 y) override {
                if(this->state == 3) {
                    return;
                }
                if(this->state == 0) {
                    if(!this->Decide()) {
                        this->Finish();
                        return;
                    }
                    this->state = 1;
                    nxdash::g_IntroActive = true;
                    this->SetHiddenVisible(false);
                    this->ShowFrame(0);
                    if(this->chunk != nullptr) {
                        this->chan = Mix_PlayChannel(-1, this->chunk, 0);
                    }
                    this->t0 = std::chrono::steady_clock::now();
                }

                double alpha = 1.0;
                if(this->state == 1) {
                    const auto frame = (int)(Seconds(this->t0) * this->fps);
                    if(frame >= this->count) {
                        this->BeginFade();
                    }
                    else if(frame != this->cur) {
                        // If a frame decodes late, the next ones are skipped so the picture stays in sync with the sound
                        this->ShowFrame(frame);
                    }
                }
                if(this->state == 2) {
                    alpha = 1.0 - (Seconds(this->fade_t0) / FadeSeconds);
                    if(alpha <= 0.0) {
                        this->Finish();
                        return;
                    }
                }

                const auto a = (u8)(alpha * 255.0);
                drawer->RenderRectangleFill({ 0, 0, 0, a }, 0, 0, pu::ui::render::ScreenWidth, pu::ui::render::ScreenHeight);
                if(this->tex != nullptr) {
                    drawer->RenderTexture(this->tex, 0, 0, pu::ui::render::TextureRenderOptions(a, (s32)pu::ui::render::ScreenWidth, (s32)pu::ui::render::ScreenHeight, {}, {}, {}));
                }
            }

            void OnInput(const u64 keys_down, const u64 keys_up, const u64 keys_held, const pu::ui::TouchPoint touch_pos) override {
                if((this->state == 1) && ((keys_down != 0) || !touch_pos.IsEmpty())) {
                    this->BeginFade();
                }
            }
    };

}

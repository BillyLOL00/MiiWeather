#pragma once
#include <vpad/input.h>
#include <padscore/kpad.h>
#include <padscore/wpad.h>
#include <SDL2/SDL.h>
#include <SDL2/SDL_ttf.h>
#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

struct UnifiedInput {
    bool left = false;
    bool right = false;
    bool up = false;
    bool down = false;
    bool btnA = false;
    bool btnB = false;
    bool btnX = false;
    bool btnY = false;
    bool btnL = false;
    bool btnR = false;
    bool btnPlus = false;
    bool hasTouch = false;
    int touchX = 0;
    int touchY = 0;
    bool hasActiveWiimote = false;
    bool hasIR = false;
    int irX = 640;
    int irY = 360;
};

inline float g_rumbleTimer = 0.0f;

inline void InitAllWiiUControllers() {
    VPADInit();
    KPADInit();
    WPADEnableURCC(1);
    WPADEnableWiiRemote(1);
}

inline void ShutdownAllWiiUControllers() {
    uint8_t zeroPat[15] = { 0 };
    VPADControlMotor(VPAD_CHAN_0, zeroPat, 0);
    for (int i = 0; i < 4; i++) {
        WPADControlMotor(static_cast<WPADChan>(i), 0);
    }
    KPADShutdown();
    VPADShutdown();
}

inline void TriggerFullControllerRumble(float durationSeconds = 0.45f) {
    g_rumbleTimer = std::max(g_rumbleTimer, durationSeconds);
    uint8_t fullPat[15];
    for (int i = 0; i < 15; i++) fullPat[i] = 0xFF;
    VPADControlMotor(VPAD_CHAN_0, fullPat, 120);
    for (int i = 0; i < 4; i++) {
        WPADControlMotor(static_cast<WPADChan>(i), 1);
    }
}

inline void UpdateControllerRumble(float dt) {
    if (g_rumbleTimer > 0.0f) {
        g_rumbleTimer -= dt;
        if (g_rumbleTimer <= 0.0f) {
            g_rumbleTimer = 0.0f;
            uint8_t zeroPat[15] = { 0 };
            VPADControlMotor(VPAD_CHAN_0, zeroPat, 0);
            for (int i = 0; i < 4; i++) {
                WPADControlMotor(static_cast<WPADChan>(i), 0);
            }
        }
    }
}

inline UnifiedInput PollAllControllers() {
    UnifiedInput in;

    SDL_Event ev;
    while (SDL_PollEvent(&ev)) {}

    // 1. Wii U GamePad Buttons + Exact Calibrated 1280x720 Touchscreen
    VPADStatus vpad{};
    VPADReadError vErr = VPAD_READ_NO_SAMPLES;
    if (VPADRead(VPAD_CHAN_0, &vpad, 1, &vErr) > 0 && vErr == VPAD_READ_SUCCESS) {
        if (vpad.trigger & VPAD_BUTTON_UP)    in.up = true;
        if (vpad.trigger & VPAD_BUTTON_DOWN)  in.down = true;
        if (vpad.trigger & VPAD_BUTTON_LEFT)  in.left = true;
        if (vpad.trigger & VPAD_BUTTON_RIGHT) in.right = true;
        if (vpad.trigger & VPAD_BUTTON_A)     in.btnA = true;
        if (vpad.trigger & VPAD_BUTTON_B)     in.btnB = true;
        if (vpad.trigger & VPAD_BUTTON_X)     in.btnX = true;
        if (vpad.trigger & VPAD_BUTTON_Y)     in.btnY = true;
        if (vpad.trigger & VPAD_BUTTON_L)     in.btnL = true;
        if (vpad.trigger & VPAD_BUTTON_R)     in.btnR = true;
        if (vpad.trigger & VPAD_BUTTON_PLUS)  in.btnPlus = true;

        VPADTouchData tp{};
        VPADGetTPCalibratedPoint(VPAD_CHAN_0, &tp, &vpad.tpNormal);
        static bool wasTouched = false;
        if (tp.touched && tp.validity == VPAD_VALID) {
            if (!wasTouched) {
                in.hasTouch = true;
                in.touchX = std::max(0, std::min(1279, static_cast<int>(tp.x)));
                in.touchY = std::max(0, std::min(719,  static_cast<int>(tp.y)));
            }
            wasTouched = true;
        } else {
            wasTouched = false;
        }
    }

    // 2. Wii Remotes, Nunchuk, Classic Controller & Wii U Pro Controller
    KPADStatus kpad{};
    KPADError kErr = KPAD_ERROR_NO_SAMPLES;
    for (int chan = 0; chan < 4; chan++) {
        WPADExtensionType ext = WPAD_EXT_CORE;
        if (WPADProbe(static_cast<WPADChan>(chan), &ext) == 0) {
            if (ext == WPAD_EXT_CORE || ext == WPAD_EXT_NUNCHUK || ext == WPAD_EXT_MPLUS || ext == WPAD_EXT_MPLUS_NUNCHUK) {
                in.hasActiveWiimote = true;
            }
        }
        if (KPADReadEx(static_cast<KPADChan>(chan), &kpad, 1, &kErr) > 0 && kErr == KPAD_ERROR_OK) {
            if (kpad.extensionType == WPAD_EXT_CORE || kpad.extensionType == WPAD_EXT_NUNCHUK ||
                kpad.extensionType == WPAD_EXT_MPLUS || kpad.extensionType == WPAD_EXT_MPLUS_NUNCHUK) {
                in.hasActiveWiimote = true;
            }

            if (kpad.trigger & WPAD_BUTTON_UP)    in.up = true;
            if (kpad.trigger & WPAD_BUTTON_DOWN)  in.down = true;
            if (kpad.trigger & WPAD_BUTTON_LEFT)  in.left = true;
            if (kpad.trigger & WPAD_BUTTON_RIGHT) in.right = true;
            if (kpad.trigger & WPAD_BUTTON_A)     in.btnA = true;
            if (kpad.trigger & WPAD_BUTTON_B)     in.btnB = true;
            if (kpad.trigger & WPAD_BUTTON_1)     in.btnY = true;
            if (kpad.trigger & WPAD_BUTTON_2)     in.btnX = true;
            if (kpad.trigger & WPAD_BUTTON_MINUS) in.btnL = true;
            if (kpad.trigger & WPAD_BUTTON_PLUS)  in.btnR = true;

            if (kpad.posValid > 0) {
                in.hasIR = true;
                in.irX = std::max(0, std::min(1279, static_cast<int>((kpad.pos.x + 1.0f) * 0.5f * 1280.0f)));
                in.irY = std::max(0, std::min(719,  static_cast<int>((kpad.pos.y + 1.0f) * 0.5f * 720.0f)));
            }

            if (kpad.extensionType == WPAD_EXT_CLASSIC || kpad.extensionType == WPAD_EXT_PRO_CONTROLLER) {
                uint32_t cTrig = kpad.classic.trigger;
                if (cTrig & WPAD_CLASSIC_BUTTON_UP)    in.up = true;
                if (cTrig & WPAD_CLASSIC_BUTTON_DOWN)  in.down = true;
                if (cTrig & WPAD_CLASSIC_BUTTON_LEFT)  in.left = true;
                if (cTrig & WPAD_CLASSIC_BUTTON_RIGHT) in.right = true;
                if (cTrig & WPAD_CLASSIC_BUTTON_A)     in.btnA = true;
                if (cTrig & WPAD_CLASSIC_BUTTON_B)     in.btnB = true;
                if (cTrig & WPAD_CLASSIC_BUTTON_X)     in.btnX = true;
                if (cTrig & WPAD_CLASSIC_BUTTON_Y)     in.btnY = true;
                if (cTrig & WPAD_CLASSIC_BUTTON_L)     in.btnL = true;
                if (cTrig & WPAD_CLASSIC_BUTTON_R)     in.btnR = true;
                if (cTrig & WPAD_CLASSIC_BUTTON_PLUS)  in.btnPlus = true;
            }
        }
    }
    return in;
}
inline std::string ShowSleekGlassKeyboard(SDL_Renderer* tvRenderer, SDL_Renderer* drcRenderer,
                                          TTF_Font* fontLarge, TTF_Font* fontMed, TTF_Font* fontSmall,
                                          const std::string& promptTitle) {
    const std::vector<std::vector<std::string>> rows = {
        { "1", "2", "3", "4", "5", "6", "7", "8", "9", "0" },
        { "Q", "W", "E", "R", "T", "Y", "U", "I", "O", "P" },
        { "A", "S", "D", "F", "G", "H", "J", "K", "L", "-" },
        { "Z", "X", "C", "V", "B", "N", "M", "SPACE", "DEL", "OK" }
    };

    int selRow = 1, selCol = 0;
    std::string text;

    auto DrawKeyText = [&](SDL_Renderer* r, TTF_Font* f, const std::string& str, int cx, int cy, SDL_Color col) {
        if (!r || !f || str.empty()) return;
        SDL_Surface* s = TTF_RenderUTF8_Blended(f, str.c_str(), col);
        if (!s) return;
        SDL_Texture* t = SDL_CreateTextureFromSurface(r, s);
        SDL_Rect dst = { cx - s->w / 2, cy - s->h / 2, s->w, s->h };
        SDL_FreeSurface(s);
        if (t) {
            SDL_RenderCopy(r, t, nullptr, &dst);
            SDL_DestroyTexture(t);
        }
    };

    auto RenderKeyboardToTarget = [&](SDL_Renderer* r, bool wiimoteMode, bool hasIR, int irX, int irY) {
        if (!r) return;
        const int startX = 165, startY = 258, keyW = 86, keyH = 66, gap = 10;

        SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);
        SDL_SetRenderDrawColor(r, 6, 18, 42, 232);
        SDL_Rect full = { 0, 0, 1280, 720 };
        SDL_RenderFillRect(r, &full);

        SDL_SetRenderDrawColor(r, 20, 62, 138, 175);
        SDL_Rect frame = { 120, 56, 1040, 540 };
        SDL_RenderFillRect(r, &frame);
        SDL_SetRenderDrawColor(r, 160, 225, 255, 220);
        SDL_RenderDrawRect(r, &frame);

        DrawKeyText(r, fontMed, promptTitle, 640, 96, { 215, 242, 255, 255 });

        SDL_SetRenderDrawColor(r, 10, 28, 68, 220);
        SDL_Rect inputBox = { 165, 146, 765, 60 };
        SDL_RenderFillRect(r, &inputBox);
        SDL_SetRenderDrawColor(r, 120, 210, 255, 235);
        SDL_RenderDrawRect(r, &inputBox);

        std::string displayStr = text.empty()
            ? (wiimoteMode ? "Point Wii Remote or use D-Pad..." : "Tap keys on GamePad or use D-Pad...")
            : (text + "_");
        SDL_Color txtCol = text.empty() ? SDL_Color{ 145, 185, 225, 200 } : SDL_Color{ 255, 255, 255, 255 };
        DrawKeyText(r, fontLarge, displayStr, 547, 176, txtCol);

        SDL_SetRenderDrawColor(r, 175, 48, 62, 235);
        SDL_Rect cancelBtn = { 950, 146, 175, 60 };
        SDL_RenderFillRect(r, &cancelBtn);
        SDL_SetRenderDrawColor(r, 255, 170, 180, 240);
        SDL_RenderDrawRect(r, &cancelBtn);
        DrawKeyText(r, fontMed, "CANCEL", 1037, 176, { 255, 255, 255, 255 });

        for (int row = 0; row < 4; row++) {
            for (int col = 0; col < 10; col++) {
                int kx = startX + col * (keyW + gap);
                int ky = startY + row * (keyH + gap);
                bool selected = (row == selRow && col == selCol);
                const std::string& label = rows[row][col];

                if (selected) {
                    SDL_SetRenderDrawColor(r, 64, 175, 255, 245);
                } else if (label == "OK") {
                    SDL_SetRenderDrawColor(r, 34, 155, 96, 220);
                } else if (label == "DEL") {
                    SDL_SetRenderDrawColor(r, 175, 58, 68, 220);
                } else {
                    SDL_SetRenderDrawColor(r, 28, 78, 165, 185);
                }
                SDL_Rect kRect = { kx, ky, keyW, keyH };
                SDL_RenderFillRect(r, &kRect);

                SDL_SetRenderDrawColor(r, selected ? 255 : 175, selected ? 255 : 225, 255, 230);
                SDL_RenderDrawRect(r, &kRect);

                TTF_Font* kFont = (label.size() > 1) ? fontSmall : fontMed;
                DrawKeyText(r, kFont, label, kx + keyW / 2, ky + keyH / 2, { 255, 255, 255, 255 });
            }
        }

        const char* hint = wiimoteMode
            ? "Point & [A] Type   [2] Delete   [B] Cancel   [+] Search"
            : "Touch Key or [A] Type   [X] Delete   [B] Cancel   [+] Search";
        DrawKeyText(r, fontSmall, hint, 640, 636, { 205, 232, 255, 255 });

        if (wiimoteMode && hasIR) {
            SDL_SetRenderDrawColor(r, 40, 195, 255, 230);
            SDL_Rect pOuter = { irX - 9, irY - 9, 18, 18 };
            SDL_RenderDrawRect(r, &pOuter);
            SDL_SetRenderDrawColor(r, 255, 255, 255, 255);
            SDL_Rect pInner = { irX - 3, irY - 3, 6, 6 };
            SDL_RenderFillRect(r, &pInner);
        }

        SDL_RenderPresent(r);
    };

    while (true) {
        UnifiedInput in = PollAllControllers();

        const int startX = 165, startY = 258, keyW = 86, keyH = 66, gap = 10;
        if (in.hasTouch) {
            if (in.touchX >= 950 && in.touchX <= 1125 && in.touchY >= 146 && in.touchY <= 206) {
                return "";
            }
            for (int r = 0; r < 4; r++) {
                for (int c = 0; c < 10; c++) {
                    int kx = startX + c * (keyW + gap);
                    int ky = startY + r * (keyH + gap);
                    if (in.touchX >= kx && in.touchX <= kx + keyW &&
                        in.touchY >= ky && in.touchY <= ky + keyH) {
                        selRow = r;
                        selCol = c;
                        in.btnA = true;
                    }
                }
            }
        } else if (in.hasActiveWiimote && in.hasIR) {
            for (int r = 0; r < 4; r++) {
                for (int c = 0; c < 10; c++) {
                    int kx = startX + c * (keyW + gap);
                    int ky = startY + r * (keyH + gap);
                    if (in.irX >= kx && in.irX <= kx + keyW &&
                        in.irY >= ky && in.irY <= ky + keyH) {
                        selRow = r;
                        selCol = c;
                    }
                }
            }
            if (in.btnA && in.irX >= 950 && in.irX <= 1125 && in.irY >= 146 && in.irY <= 206) {
                return "";
            }
        }

        if (in.up)    selRow = (selRow + 3) % 4;
        if (in.down)  selRow = (selRow + 1) % 4;
        if (in.left)  selCol = (selCol + 9) % 10;
        if (in.right) selCol = (selCol + 1) % 10;
        if (in.btnX && !text.empty()) text.pop_back();
        if (in.btnB) return "";
        if (in.btnPlus) return text;

        if (in.btnA) {
            const std::string& key = rows[selRow][selCol];
            if (key == "OK") return text;
            if (key == "DEL") {
                if (!text.empty()) text.pop_back();
            } else if (key == "SPACE") {
                if (text.size() < 28) text.push_back(' ');
            } else {
                if (text.size() < 28) text += key;
            }
        }

        RenderKeyboardToTarget(tvRenderer, in.hasActiveWiimote, in.hasIR, in.irX, in.irY);
        RenderKeyboardToTarget(drcRenderer, false, false, 0, 0);
        SDL_Delay(16);
    }
}

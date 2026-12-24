#pragma once
#include <vpad/input.h>
#include <padscore/kpad.h>
#include <padscore/wpad.h>
#include <whb/proc.h>
#include <SDL2/SDL.h>
#include <SDL2/SDL_ttf.h>
#include <algorithm>
#include <cmath>
#include <cstring>
#include <string>

struct UnifiedInput {
    bool up = false;
    bool down = false;
    bool left = false;
    bool right = false;
    bool btnA = false;
    bool btnB = false;
    bool btnX = false;
    bool btnY = false;
    bool btnL = false;
    bool btnR = false;
    bool btnPlus = false;
    bool hasTouch = false;
    int touchX = -1;
    int touchY = -1;
};

inline float g_rumbleTimer = 0.0f;

inline void InitAllWiiUControllers() {
    KPADInit();
    WPADEnableURCC(1);
}

inline void ShutdownAllWiiUControllers() {
    uint8_t stopPattern[15]{};
    VPADControlMotor(VPAD_CHAN_0, stopPattern, 120);
    for (int chan = 0; chan < 4; chan++) {
        WPADControlMotor(static_cast<WPADChan>(chan), 0);
    }
    KPADShutdown();
}

inline void TriggerFullControllerRumble(float durationSeconds = 0.45f) {
    g_rumbleTimer = durationSeconds;
    uint8_t maxPattern[15];
    std::memset(maxPattern, 0xFF, sizeof(maxPattern));
    VPADControlMotor(VPAD_CHAN_0, maxPattern, 120);
    for (int chan = 0; chan < 4; chan++) {
        WPADControlMotor(static_cast<WPADChan>(chan), 1);
    }
}

inline void UpdateControllerRumble(float dt) {
    if (g_rumbleTimer > 0.0f) {
        g_rumbleTimer -= dt;
        if (g_rumbleTimer <= 0.0f) {
            g_rumbleTimer = 0.0f;
            uint8_t stopPattern[15]{};
            VPADControlMotor(VPAD_CHAN_0, stopPattern, 120);
            for (int chan = 0; chan < 4; chan++) {
                WPADControlMotor(static_cast<WPADChan>(chan), 0);
            }
        }
    }
}

inline UnifiedInput PollAllControllers() {
    UnifiedInput in{};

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

        // Accurate GamePad Touchscreen -> 1280x720 SDL2 Coordinates (flips VPAD bottom-up Y!)
        VPADTouchData tp{};
        VPADGetTPCalibratedPoint(VPAD_CHAN_0, &tp, &vpad.tpNormal);
        static bool wasTouched = false;
            // Accurate GamePad Touchscreen (854x480 calibrated) -> 1280x720 SDL2 Canvas
        VPADTouchData tp{};
        VPADGetTPCalibratedPoint(VPAD_CHAN_0, &tp, &vpad.tpNormal);
        static bool wasTouched = false;
        if (tp.touched && tp.validity == VPAD_VALID) {
            if (!wasTouched) {
                in.hasTouch = true;
                in.touchX = std::max(0, std::min(1279, (static_cast<int>(tp.x) * 1280) / 854));
                in.touchY = std::max(0, std::min(719,  (static_cast<int>(tp.y) * 720) / 480));
            }
            wasTouched = true;
        } else {
            wasTouched = false;
        }

    KPADStatus kpad{};
    KPADError kErr = KPAD_ERROR_NO_SAMPLES;
    for (int chan = 0; chan < 4; chan++) {
        if (KPADReadEx(static_cast<KPADChan>(chan), &kpad, 1, &kErr) > 0 && kErr == KPAD_ERROR_OK) {
            if (kpad.trigger & WPAD_BUTTON_UP)    in.up = true;
            if (kpad.trigger & WPAD_BUTTON_DOWN)  in.down = true;
            if (kpad.trigger & WPAD_BUTTON_LEFT)  in.left = true;
            if (kpad.trigger & WPAD_BUTTON_RIGHT) in.right = true;
            if (kpad.trigger & (WPAD_BUTTON_A | WPAD_BUTTON_2)) in.btnA = true;
            if (kpad.trigger & WPAD_BUTTON_B)     in.btnB = true;
            if (kpad.trigger & WPAD_BUTTON_1)     in.btnX = true;
            if (kpad.trigger & WPAD_BUTTON_PLUS)  in.btnY = true;
            if (kpad.trigger & WPAD_BUTTON_MINUS) in.btnL = true;
            if (kpad.trigger & WPAD_BUTTON_HOME)  in.btnPlus = true;

            if (kpad.extensionType == WPAD_EXT_PRO_CONTROLLER) {
                uint32_t trig = kpad.pro.trigger;
                if (trig & WPAD_PRO_BUTTON_UP)     in.up = true;
                if (trig & WPAD_PRO_BUTTON_DOWN)   in.down = true;
                if (trig & WPAD_PRO_BUTTON_LEFT)   in.left = true;
                if (trig & WPAD_PRO_BUTTON_RIGHT)  in.right = true;
                if (trig & WPAD_PRO_BUTTON_A)      in.btnA = true;
                if (trig & WPAD_PRO_BUTTON_B)      in.btnB = true;
                if (trig & WPAD_PRO_BUTTON_X)      in.btnX = true;
                if (trig & WPAD_PRO_BUTTON_tnY = true;
                if (trig & WPAD_PRO_TRIGGER_L)     in.btnL = true;
                if (trig & WPAD_PRO_TRIGGER_R)     in.btnR = true;
                if (trig & WPAD_PRO_BUTTON_PLUS)   in.btnPlus = true;
            }
            else if (kpad.extensionType == WPAD_EXT_CLASSIC) {
                uint32_t trig = kpad.classic.trigger;
                if (trig & WPAD_CLASSIC_BUTTON_UP)     in.up = true;
                if (trig & WPAD_CLASSIC_BUTTON_DOWN)   in.down = true;
                if (trig & WPAD_CLASSIC_BUTTON_LEFT)   in.left = true;
                if (trig & WPAD_CLASSIC_BUTTON_RIGHT)  in.right = true;
                if (trig & WPAD_CLASSIC_BUTTON_A)      in.btnA = true;
                if (trig & WPAD_CLASSIC_BUTTON_B)      in.btnB = true;
                if (trig & WPAD_CLASSIC_BUTTON_X)      in.btnX = true;
                if (trig & WPAD_CLASSIC_BUTTON_Y)      in.btnY = true;
                if (trig & WPAD_CLASSIC_BUTTON_L)      in.btnL = true;
                if (trig & WPAD_CLASSIC_BUTTON_R)      in.btnR = true;
                if (trig & WPAD_CLASSIC_BUTTON_PLUS)   in.btnPlus = true;
            }
        }
    }

    return in;
}
// Sleek Built-In Liquid Glass QWERTY + Number Keyboard (Touchscreen + D-Pad + All Controllers!)
inline std::string ShowSleekGlassKeyboard(SDL_Renderer* renderer, TTF_Font* fontLarge,
                                          TTF_Font* fontMed, TTF_Font* fontSmall,
                                          const std::string& promptTitle) {
    const char* rows[4][10] = {
        { "1", "2", "3", "4", "5", "6", "7", "8", "9", "0" },
        { "Q", "W", "E", "R", "T", "Y", "U", "I", "O", "P" },
        { "A", "S", "D", "F", "G", "H", "J", "K", "L", "-" },
        { "Z", "X", "C", "V", "B", "N", "M", "SPACE", "DEL", "OK" }
    };

    auto drawRound = [&](SDL_Rect r, int rad, SDL_Color c) {
        SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
        SDL_SetRenderDrawColor(renderer, c.r, c.g, c.b, c.a);
        SDL_Rect midV = { r.x + rad, r.y, r.w - rad * 2, r.h };
        SDL_Rect midL = { r.x, r.y + rad, rad, r.h - rad * 2 };
        SDL_Rect midR = { r.x + r.w - rad, r.y + rad, rad, r.h - rad * 2 };
        SDL_RenderFillRect(renderer, &midV);
        SDL_RenderFillRect(renderer, &midL);
        SDL_RenderFillRect(renderer, &midR);
        for (int dy = 0; dy < rad; dy++) {
            int off = rad - static_cast<int>(std::sqrt(rad * rad - (rad - dy) * (rad - dy)));
            SDL_RenderDrawLine(renderer, r.x + off, r.y + dy, r.x + r.w - 1 - off, r.y + dy);
            SDL_RenderDrawLine(renderer, r.x + off, r.y + r.h - 1 - dy, r.x + r.w - 1 - off, r.y + r.h - 1 - dy);
        }
    };

    auto drawText = [&](TTF_Font* f, const std::string& txt, int cx, int y, SDL_Color col, bool center = true) {
        if (!f || txt.empty()) return;
        SDL_Surface* s = TTF_RenderUTF8_Blended(f, txt.c_str(), col);
        if (!s) return;
        SDL_Texture* t = SDL_CreateTextureFromSurface(renderer, s);
        SDL_Rect dst = { center ? (cx - s->w / 2) : cx, y, s->w, s->h };
        SDL_FreeSurface(s);
        if (t) {
            SDL_RenderCopy(renderer, t, nullptr, &dst);
            SDL_DestroyTexture(t);
        }
    };

    std::string text;
    int selRow = 0, selCol = 0;
    float cursorBlink = 0.0f;
    Uint64 prev = SDL_GetPerformanceCounter();

    while (WHBProcIsRunning()) {
        Uint64 now = SDL_GetPerformanceCounter();
        float dt = static_cast<float>(now - prev) / static_cast<float>(SDL_GetPerformanceFrequency());
        prev = now;
        cursorBlink += dt;

        UnifiedInput in = PollAllControllers();
        if (in.up)    selRow = (selRow + 3) % 4;
        if (in.down)  selRow = (selRow + 1) % 4;
        if (in.left)  selCol = (selCol + 9) % 10;
        if (in.right) selCol = (selCol + 1) % 10;

        if (in.btnB) return "";
        if (in.btnX && !text.empty()) text.pop_back();
        if (in.btnPlus && !text.empty()) return text;

        auto activateKey = [&](int r, int c) -> bool {
            std::string k = rows[r][c];
            if (k == "OK") return true;
            if (k == "DEL") {
                if (!text.empty()) text.pop_back();
            } else if (k == "SPACE") {
                if (!text.empty() && text.size() < 28) text.push_back(' ');
            } else {
                if (text.size() < 28) text += k;
            }
            return false;
        };

        if (in.btnA) {
            if (activateKey(selRow, selCol)) return text;
        }

        // Smooth Sky Gradient Backdrop
        for (int y = 0; y < 720; y += 4) {
            float ratio = static_cast<float>(y) / 720.0f;
            SDL_SetRenderDrawColor(renderer,
                static_cast<Uint8>(18 + ratio * 34),
                static_cast<Uint8>(64 + ratio * 58),
                static_cast<Uint8>(145 + ratio * 55), 255);
            SDL_Rect band = { 0, y, 1280, 4 };
            SDL_RenderFillRect(renderer, &band);
        }

        // Main Frosted Glass Keyboard Frame
        drawRound({ 124, 54, 1032, 616 }, 26, { 10, 26, 62, 130 });
        drawRound({ 120, 48, 1032, 616 }, 26, { 26, 84, 175, 165 });

        drawText(fontMed, promptTitle, 640, 68, { 215, 242, 255, 255 }, true);

        // Touch-clickable Cancel pill in top-right of keyboard frame
        SDL_Rect cancelRect = { 1010, 62, 118, 38 };
        drawRound(cancelRect, 14, { 155, 48, 62, 210 });
        drawText(fontSmall, "CANCEL", cancelRect.x + cancelRect.w / 2, cancelRect.y + 9, { 255, 255, 255, 255 }, true);
        if (in.hasTouch &&
            in.touchX >= cancelRect.x && in.touchX <= cancelRect.x + cancelRect.w &&
            in.touchY >= cancelRect.y && in.touchY <= cancelRect.y + cancelRect.h) {
            return "";
        }

        // Luminous Glass Text Input Box
        drawRound({ 180, 114, 912, 64 }, 18, { 12, 34, 78, 215 });
        std::string displayStr = text + ((std::fmod(cursorBlink, 1.0f) < 0.5f) ? "|" : "");
        if (text.empty()) {
            drawText(fontLarge, "Tap keys below to type city or ZIP...", 206, 128, { 145, 185, 225, 180 }, false);
        } else {
            drawText(fontLarge, displayStr, 206, 128, { 255, 255, 255, 255 }, false);
        }

        // 4 x 10 Rounded Glass Keys (Tap any key directly on GamePad touchscreen!)
        int keyW = 84, keyH = 82, gapX = 10, gapY = 12;
        int startX = 172, startY = 204;
        for (int r = 0; r < 4; r++) {
            for (int c = 0; c < 10; c++) {
                SDL_Rect kRect = { startX + c * (keyW + gapX), startY + r * (keyH + gapY), keyW, keyH };

                if (in.hasTouch &&
                    in.touchX >= kRect.x && in.touchX <= kRect.x + kRect.w &&
                    in.touchY >= kRect.y && in.touchY <= kRect.y + kRect.h) {
                    selRow = r;
                    selCol = c;
                    if (activateKey(r, c)) return text;
                }

                bool selected = (r == selRow && c == selCol);
                std::string label = rows[r][c];
                SDL_Color kCol = { 42, 112, 205, 185 };
                if (label == "OK")  kCol = { 28, 165, 98, 225 };
                if (label == "DEL") kCol = { 185, 58, 68, 215 };
                if (selected)       kCol = { 85, 185, 255, 245 };

                drawRound({ kRect.x + 2, kRect.y + 3, kRect.w, kRect.h }, 14, { 8, 18, 44, 110 });
                drawRound(kRect, 14, kCol);

                TTF_Font* kFont = (label.size() > 1) ? fontSmall : fontLarge;
                int yOff = (label.size() > 1) ? 29 : 21;
                drawText(kFont, label, kRect.x + kRect.w / 2, kRect.y + yOff, { 255, 255, 255, 255 }, true);
            }
        }

        drawText(fontSmall, "[Tap Screen / D-Pad + A] Type    [X] Backspace    [+] Search    [B] Cancel",
                 640, 610, { 205, 235, 255, 255 }, true);

        SDL_RenderPresent(renderer);
    }
    return "";
}

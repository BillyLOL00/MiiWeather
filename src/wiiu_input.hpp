#pragma once
#include <vpad/input.h>
#include <padscore/kpad.h>
#include <padscore/wpad.h>
#include <nn/swkbd.h>
#include <nn/erreula.h>
#include <coreinit/filesystem.h>
#include <whb/proc.h>
#include <SDL2/SDL.h>
#include <cstdlib>
#include <cstring>
#include <malloc.h>
#include <string>

struct UnifiedInput {
    bool left = false;
    bool right = false;
    bool btnA = false;
    bool btnY = false;
    bool btnL = false;
    bool btnR = false;
};

inline void InitAllWiiUControllers() {
    KPADInit();
    WPADEnableURCC(1);
}

inline void ShutdownAllWiiUControllers() {
    KPADShutdown();
}

inline UnifiedInput PollAllControllers(VPADStatus* outVpad = nullptr, KPADStatus* outKpad = nullptr) {
    UnifiedInput in{};

    VPADStatus vpad{};
    VPADReadError vErr = VPAD_READ_NO_SAMPLES;
    if (VPADRead(VPAD_CHAN_0, &vpad, 1, &vErr) > 0 && vErr == VPAD_READ_SUCCESS) {
        if (outVpad) *outVpad = vpad;
        if (vpad.trigger & VPAD_BUTTON_LEFT)  in.left = true;
        if (vpad.trigger & VPAD_BUTTON_RIGHT) in.right = true;
        if (vpad.trigger & VPAD_BUTTON_A)     in.btnA = true;
        if (vpad.trigger & VPAD_BUTTON_Y)     in.btnY = true;
        if (vpad.trigger & VPAD_BUTTON_L)     in.btnL = true;
        if (vpad.trigger & VPAD_BUTTON_R)     in.btnR = true;
    }

    KPADStatus kpad{};
    KPADError kErr = KPAD_ERROR_NO_SAMPLES;
    for (int chan = 0; chan < 4; chan++) {
        if (KPADReadEx(static_cast<KPADChan>(chan), &kpad, 1, &kErr) > 0 && kErr == KPAD_ERROR_OK) {
            if (chan == 0 && outKpad) *outKpad = kpad;

            if (kpad.trigger & WPAD_BUTTON_LEFT)  in.left = true;
            if (kpad.trigger & WPAD_BUTTON_RIGHT) in.right = true;
            if (kpad.trigger & (WPAD_BUTTON_A | WPAD_BUTTON_2)) in.btnA = true;
            if (kpad.trigger & (WPAD_BUTTON_B | WPAD_BUTTON_PLUS)) in.btnY = true;
            if (kpad.trigger & WPAD_BUTTON_MINUS) in.btnL = true;
            if (kpad.trigger & WPAD_BUTTON_1)     in.btnR = true;

            if (kpad.extensionType == WPAD_EXT_PRO_CONTROLLER) {
                uint32_t trig = kpad.pro.trigger;
                if (trig & WPAD_PRO_BUTTON_LEFT)   in.left = true;
                if (trig & WPAD_PRO_BUTTON_RIGHT)  in.right = true;
                if (trig & WPAD_PRO_BUTTON_A)      in.btnA = true;
                if (trig & WPAD_PRO_BUTTON_Y)      in.btnY = true;
                if (trig & WPAD_PRO_TRIGGER_L)     in.btnL = true;
                if (trig & WPAD_PRO_TRIGGER_R)     in.btnR = true;
            }
            else if (kpad.extensionType == WPAD_EXT_CLASSIC) {
                uint32_t trig = kpad.classic.trigger;
                if (trig & WPAD_CLASSIC_BUTTON_LEFT)   in.left = true;
                if (trig & WPAD_CLASSIC_BUTTON_RIGHT)  in.right = true;
                if (trig & WPAD_CLASSIC_BUTTON_A)      in.btnA = true;
                if (trig & WPAD_CLASSIC_BUTTON_Y)      in.btnY = true;
                if (trig & WPAD_CLASSIC_BUTTON_L)      in.btnL = true;
                if (trig & WPAD_CLASSIC_BUTTON_R)      in.btnR = true;
            }
        }
    }

    return in;
}

inline std::string ShowNativeWiiUKeyboard(SDL_Renderer* renderer, const char16_t* hintText) {
    FSInit();
    FSClient* fsClient = static_cast<FSClient*>(std::malloc(sizeof(FSClient)));
    if (!fsClient) return "";
    std::memset(fsClient, 0, sizeof(FSClient));
    FSAddClient(fsClient, FS_ERROR_FLAG_NONE);

    uint32_t workMemSize = nn::swkbd::GetWorkMemorySize(0);
    void* workMem = memalign(0x40, workMemSize);
    if (!workMem) {
        FSDelClient(fsClient, FS_ERROR_FLAG_NONE);
        std::free(fsClient);
        return "";
    }

    nn::swkbd::CreateArg createArg{};
    createArg.regionType = nn::swkbd::RegionType::USA;
    createArg.workMemory = workMem;
    createArg.fsClient = fsClient;

    if (!nn::swkbd::Create(createArg)) {
        std::free(workMem);
        FSDelClient(fsClient, FS_ERROR_FLAG_NONE);
        std::free(fsClient);
        return "";
    }

    nn::swkbd::AppearArg appearArg{};
    appearArg.keyboardArg.configArg.languageType = nn::swkbd::LanguageType::English;
    appearArg.inputFormArg.hintText = hintText;
    appearArg.inputFormArg.maxTextLength = 32;
    nn::swkbd::AppearInputForm(appearArg);

    std::string resultUtf8;
    while (WHBProcIsRunning()) {
        VPADStatus vpad{};
        KPADStatus kpad{};
        PollAllControllers(&vpad, &kpad);

        nn::swkbd::ControllerInfo info{};
        info.vpad = &vpad;
        info.kpad[0] = &kpad;
        nn::swkbd::Calc(info);

        if (nn::swkbd::IsDecideOkButton(nullptr)) {
            const char16_t* res16 = nn::swkbd::GetInputFormString();
            if (res16) {
                for (size_t i = 0; res16[i] != 0; i++) {
                    if (res16[i] > 0 && res16[i] < 0x80) {
                        resultUtf8.push_back(static_cast<char>(res16[i]));
                    }
                }
            }
            nn::swkbd::DisappearInputForm();
            break;
        }
        if (nn::swkbd::IsDecideCancelButton(nullptr)) {
            nn::swkbd::DisappearInputForm();
            break;
        }

        nn::swkbd::CalcSubThreadFont();
        nn::swkbd::CalcSubThreadPredict();

        SDL_SetRenderDrawColor(renderer, 12, 28, 68, 255);
        SDL_RenderClear(renderer);
        nn::swkbd::DrawTV();
        nn::swkbd::DrawDRC();
        SDL_RenderPresent(renderer);
    }

    nn::swkbd::Destroy();
    std::free(workMem);
    FSDelClient(fsClient, FS_ERROR_FLAG_NONE);
    std::free(fsClient);
    return resultUtf8;
}

inline void ShowNativeWiiUError(SDL_Renderer* renderer, const char16_t* errorTitle, const char16_t* errorMessage) {
    FSInit();
    FSClient* fsClient = static_cast<FSClient*>(std::malloc(sizeof(FSClient)));
    if (!fsClient) return;
    std::memset(fsClient, 0, sizeof(FSClient));
    FSAddClient(fsClient, FS_ERROR_FLAG_NONE);

    uint32_t workMemSize = nn::erreula::GetWorkMemorySize();
    void* workMem = memalign(0x40, workMemSize);
    if (!workMem) {
        FSDelClient(fsClient, FS_ERROR_FLAG_NONE);
        std::free(fsClient);
        return;
    }

    nn::erreula::CreateArg createArg{};
    createArg.region = nn::erreula::RegionType::USA;
    createArg.language = nn::erreula::LangType::English;
    createArg.workMemory = workMem;
    createArg.fsClient = fsClient;

    if (!nn::erreula::Create(createArg)) {
        std::free(workMem);
        FSDelClient(fsClient, FS_ERROR_FLAG_NONE);
        std::free(fsClient);
        return;
    }

    nn::erreula::AppearArg appearArg{};
    appearArg.errorArg.errorType = nn::erreula::ErrorType::Message;
    appearArg.errorArg.renderTarget = nn::erreula::RenderTarget::Both;
    appearArg.errorArg.controllerType = nn::erreula::ControllerType::All;
    appearArg.errorArg.errorTitle = errorTitle;
    appearArg.errorArg.errorMessage = errorMessage;
    appearArg.errorArg.button1Label = u"OK";
    nn::erreula::AppearErrorViewer(appearArg);

    while (WHBProcIsRunning()) {
        VPADStatus vpad{};
        KPADStatus kpad{};
        PollAllControllers(&vpad, &kpad);

        nn::erreula::ControllerInfo info{};
        info.vpad = &vpad;
        info.kpad[0] = &kpad;
        nn::erreula::Calc(info);

        if (nn::erreula::IsDecideSelectButtonError(nullptr) ||
            nn::erreula::IsDecideSelectLeftButtonError(nullptr) ||
            nn::erreula::IsDecideSelectRightButtonError(nullptr)) {
            nn::erreula::DisappearErrorViewer();
            break;
        }

        SDL_SetRenderDrawColor(renderer, 12, 28, 68, 255);
        SDL_RenderClear(renderer);
        nn::erreula::DrawTV();
        nn::erreula::DrawDRC();
        SDL_RenderPresent(renderer);
    }

    nn::erreula::Destroy();
    std::free(workMem);
    FSDelClient(fsClient, FS_ERROR_FLAG_NONE);
    std::free(fsClient);
}

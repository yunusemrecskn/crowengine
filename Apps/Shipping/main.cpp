#include "Runtime/GameLauncher.h"
#include <string_view>
#if defined(CROWENGINE_STEAM_APP_ID)
#include <steam/steam_api.h>
#include <SDL2/SDL.h>
#include <cstdio>
#endif

#if !defined(CROWENGINE_SHIPPING) || !defined(NDEBUG) || defined(CROWENGINE_SCRIPT_HOST)
#error The shipping player requires a static Release runtime.
#endif

int main(int argc, char** argv) {
    GameLauncher::prepareProcess();
    const bool verify = argc == 2 && std::string_view(argv[1]) == "--verify-content";
    if (argc > 1 && !verify) {
#if defined(__APPLE__)
        if (argc != 2 || std::string_view(argv[1]).find("-psn_") != 0) return 2;
#else
        return 2;
#endif
    }
#if defined(CROWENGINE_STEAM_APP_ID)
    // Kurulum denetimi hiçbir zaman Steam'i açmaz. Etkin AppID'yi yayın
    // aracı da karşılaştırır. İstemciye gizli bir yayıncı anahtarı girmez.
    if (verify) {
        std::puts("CROW_STEAM_APPID=" CROWENGINE_STEAM_ID_TEXT);
    } else {
        constexpr AppId_t app = CROWENGINE_STEAM_APP_ID;
        if (SteamAPI_RestartAppIfNecessary(app)) return 0;
        struct Session {
            bool active = SteamAPI_Init();
            ~Session() { if (active) SteamAPI_Shutdown(); }
        } session;
        if (!session.active || !SteamUtils() || SteamUtils()->GetAppID() != app) {
            SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "Steam", "Oyunu Steam kütüphanenizden başlatın.", nullptr);
            return 1;
        }
        return GameLauncher::runSealed(CROWENGINE_CONTENT_SHA256, false, [] { SteamAPI_RunCallbacks(); });
    }
#endif
    return GameLauncher::runSealed(CROWENGINE_CONTENT_SHA256, verify);
}

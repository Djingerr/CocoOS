#pragma once

// Session factice : StreamMenu n'a besoin que du flux en cours et de son overlay.
#include <SDL.h>
#include <atomic>
#include <string_view>

namespace Overlay {
enum OverlayType { OverlayDebug };
struct OverlayManager {
    // L'opacité du coin de l'image posée : 255, le PC est caché ; 0, il se voit (ou rien n'est posé).
    static inline std::atomic<int> s_cover { 0 };
    static inline std::atomic<int> s_images { 0 };      // images posées
    static inline std::atomic<size_t> s_hash { 0 };     // …et le contenu de la dernière
    void setOverlaySurface(OverlayType, SDL_Surface* surface)
    {
        Uint8 r, g, b, alpha = 0;
        if (surface != nullptr) SDL_GetRGBA(*static_cast<Uint32*>(surface->pixels), surface->format, &r, &g, &b, &alpha);
        s_cover = alpha;
        if (surface != nullptr) s_hash = std::hash<std::string_view>()({ static_cast<char*>(surface->pixels), size_t(surface->h) * surface->pitch });
        s_images++;
        SDL_FreeSurface(surface);
    }
};
}

class Session
{
public:
    static Session* get() { return s_current; }
    Overlay::OverlayManager& getOverlayManager() { return m_overlay; }
    static inline Session* s_current = nullptr;

private:
    Overlay::OverlayManager m_overlay;
};

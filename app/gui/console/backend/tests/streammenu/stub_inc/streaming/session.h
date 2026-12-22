#pragma once

// Session factice : StreamMenu n'a besoin que du flux en cours et de son overlay.
#include <SDL.h>

namespace Overlay {
enum OverlayType { OverlayDebug };
struct OverlayManager {
    void setOverlaySurface(OverlayType, SDL_Surface* surface) { SDL_FreeSurface(surface); }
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

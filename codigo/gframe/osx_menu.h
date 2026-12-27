#ifndef EDOPRO_OSX_MENU_H
#define EDOPRO_OSX_MENU_H
#include <string>

void EDOPRO_SetupMenuBar(void (*callback)(void));
void EDOPRO_ToggleFullScreen();
std::string EDOPRO_GetWindowRect(void* _window);
void EDOPRO_SetWindowRect(void* _window, const char* rect_string);
float EDOPRO_GetBackingScaleFactor();
void EDOPRO_SyncCursor(bool wantIBeam);
void EDOPRO_SetSwapInterval(void* _context, int interval);
double EDOPRO_GetDisplayRefreshRate(void* _window);
// 0 = activa/primer plano, 1 = visible sin foco, 2 = minimizada/oculta/ocluida
int EDOPRO_GetWindowVisibilityState(void* _window);
// Captura nativa de scroll horizontal en macOS (trackpad / Magic Mouse / Shift+rueda)
// que Irrlicht 1.9 descarta al leer unicamente scrollingDeltaY.
void EDOPRO_InstallScrollHook();
void EDOPRO_ConsumeHorizontalScroll(float& preciseDelta, float& discreteDelta);
bool EDOPRO_LastScrollWasHorizontal();
bool EDOPRO_LastScrollWasPrecise();

#endif /* EDOPRO_OSX_MENU_H */

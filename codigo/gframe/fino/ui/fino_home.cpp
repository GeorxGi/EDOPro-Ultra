#include "../fino_internal.h"

namespace ygo {
namespace fino {

// fino_home.cpp: Menu Principal 100% personalizado estilo Master Duel (Glassmorphism GPU, bilingue EN/ES).
// Sustituye la ventana gris legacy wMainMenu, la barra gris mTopMenu y el engranaje viejo wBtnSettings
// manteniendo intactos todos los handlers, subventanas, ajustes y automatizaciones de EDOPro.
namespace {

struct HomeItem {
	irr::core::recti rect;
	irr::gui::IGUIButton* target; // boton Irrlicht subyacente (o nullptr para acciones propias como Info)
	int actionId;                 // 0=online, 1=deck, 2=lan, 3=replay, 4=puzzle, 5=settings, 6=info, 7=exit
	int iconCell;
	std::wstring title;
	std::wstring subtitle;
	SColor accent;
	bool hero;
	bool enabled;
};

struct HomeState {
	std::vector<HomeItem> items;
	float hover[10] = {};
	int pressedIdx = -1;
	float enterT = 0.f;
	float mouseSmoothX = 0.f;
	float mouseSmoothY = 0.f;
	bool wasActive = false;
	bool showInfo = false;
	bool showLegacyTopBar = false;
	irr::core::recti infoModalRect;
	irr::core::recti infoCloseRect;
	irr::core::recti infoReposBtnRect;
	irr::gui::CGUITTFont* fTitle = nullptr;
	float fTitleH = 0.f;
} HM;

bool HayModalSobreInicio() {
	auto g = mainGame;
	if(!g) return false;
	auto vis = [](irr::gui::IGUIElement* el) { return el && el->isVisible(); };
	return vis(g->gSettings.window) || vis(g->wMessage) || vis(g->wCommitsLog) ||
		   vis(g->wQuery) || vis(g->wFileSave) || vis(g->wRules) || vis(g->wOptions);
}

bool MenuInicioActivoInterno() {
	auto g = mainGame;
	if(!g || g->dInfo.isInDuel || g->is_building || g->dInfo.isInLobby)
		return false;
	if(!g->wMainMenu || !g->wMainMenu->isVisible())
		return false;
	for(const auto& f : g->fadingList)
		if(f.guiFading == g->wMainMenu)
			return false;
	auto vis = [](irr::gui::IGUIElement* el) { return el && el->isVisible(); };
	if(vis(g->wRoomListPlaceholder) || vis(g->wLanWindow) || vis(g->wSinglePlay) ||
	   vis(g->wReplay) || vis(g->wCreateHost) || vis(g->wHostPrepare))
		return false;
	return true;
}

void SincronizarWidgetsInicio(bool activo) {
	auto g = mainGame;
	if(!g) return;
	if(activo) {
		OcultarOriginal(g->wMainMenu);
		if(g->wBtnSettings && g->wBtnSettings->isVisible())
			g->wBtnSettings->setVisible(false);
		if(g->mTopMenu)
			g->mTopMenu->setVisible(HM.showLegacyTopBar);
		if(!HM.wasActive) {
			HM.wasActive = true;
			HM.enterT = 0.f;
			HM.pressedIdx = -1;
			for(float& h : HM.hover) h = 0.f;
		}
	} else if(HM.wasActive) {
		HM.wasActive = false;
		HM.showInfo = false;
		HM.pressedIdx = -1;
		RestaurarOriginal(g->wMainMenu);
		if(g->mTopMenu && !g->dInfo.isInDuel && !g->is_building)
			g->mTopMenu->setVisible(false);
	}
}

void DispararBotonHome(irr::gui::IGUIButton* bt) {
	if(!bt || !bt->isEnabled() || !mainGame || !mainGame->device)
		return;
	SonidoMomento("boton_raton");
	irr::SEvent e{};
	e.EventType = irr::EET_GUI_EVENT;
	e.GUIEvent.Caller = bt;
	e.GUIEvent.Element = nullptr;
	e.GUIEvent.EventType = irr::gui::EGET_BUTTON_CLICKED;
	mainGame->device->postEventFromUser(e);
}

void ConstruirItemsInicio() {
	auto g = mainGame;
	HM.items.clear();
	if(!g) return;

	const SColor cOro(255, 240, 194, 72);
	const SColor cVerde(255, 68, 210, 152);
	const SColor cCian(255, 86, 198, 245);
	const SColor cVioleta(255, 174, 148, 248);
	const SColor cAmbar(255, 244, 174, 72);
	const SColor cPlata(255, 178, 196, 228);
	const SColor cRojo(255, 236, 92, 106);

	// 0: Hero Primary CTA — Jugar Online
	HM.items.push_back({
		g->Resize(402, 92, 990, 246),
		g->btnOnlineMode, 0, 47,
		Tr(L"Play Online", L"Jugar Online"),
		Tr(L"Browse live servers, create rooms & duel players worldwide", L"Explora servidores en vivo, crea salas y reta a otros duelistas"),
		cOro, true, !g->btnOnlineMode || g->btnOnlineMode->isEnabled()
	});

	// 1..4: Cuadricula 2x2 — Mazos, LAN + IA, Repeticiones, Puzzles
	HM.items.push_back({
		g->Resize(402, 264, 688, 404),
		g->btnDeckEdit, 1, 55,
		Tr(L"Deck Builder", L"Editor de Mazos"),
		Tr(L"Build, filter & test your decks", L"Crea, filtra y prueba tus mazos"),
		cVerde, false, !g->btnDeckEdit || g->btnDeckEdit->isEnabled()
	});

	HM.items.push_back({
		g->Resize(704, 264, 990, 404),
		g->btnLanMode, 2, 56,
		Tr(L"LAN & AI Bots", L"LAN y Bots IA"),
		Tr(L"Host LAN matches or duel AI", L"Crea salas LAN o practica vs IA"),
		cCian, false, !g->btnLanMode || g->btnLanMode->isEnabled()
	});

	HM.items.push_back({
		g->Resize(402, 420, 688, 560),
		g->btnReplayMode, 3, 57,
		Tr(L"Replays", L"Repeticiones"),
		Tr(L"Watch saved duels & combos", L"Revive duelos guardados y jugadas"),
		cVioleta, false, !g->btnReplayMode || g->btnReplayMode->isEnabled()
	});

	const bool singleOk = g->btnSingleMode && g->btnSingleMode->isEnabled();
	HM.items.push_back({
		g->Resize(704, 420, 990, 560),
		g->btnSingleMode, 4, 58,
		Tr(L"Puzzles", L"Modo Puzzle"),
		singleOk
			? Tr(L"Solve single-turn challenges", L"Resuelve retos tácticos en 1 turno")
			: Tr(L"Loading duel core...", L"Cargando motor de duelo..."),
		cAmbar, false, singleOk
	});

	const int topOff = HM.showLegacyTopBar ? 20 : 0;
	// 5: Ajustes (barra superior derecha — reemplaza el viejo engranaje gris)
	HM.items.push_back({
		g->Resize(744, 18 + topOff, 868, 52 + topOff),
		g->btnSettings, 5, 59,
		Tr(L"Settings", L"Ajustes"),
		L"", cOro, false, true
	});

	// 6: Info / Version (barra superior derecha)
	HM.items.push_back({
		g->Resize(878, 18 + topOff, 990, 52 + topOff),
		nullptr, 6, 60,
		Tr(L"Info", L"Info"),
		L"", cPlata, false, true
	});

	// 7: Salir (parte inferior del panel izquierdo de marca)
	HM.items.push_back({
		g->Resize(56, 502, 356, 540),
		g->btnModeExit, 7, 61,
		Tr(L"Exit Game", L"Salir del juego"),
		L"", cRojo, false, true
	});
}

SColor MezclaHome(SColor a, SColor b, float k) {
	k = clamp01(k);
	return SColor(
		(irr::u32)(a.getAlpha() + (b.getAlpha() - a.getAlpha()) * k),
		(irr::u32)(a.getRed() + (b.getRed() - a.getRed()) * k),
		(irr::u32)(a.getGreen() + (b.getGreen() - a.getGreen()) * k),
		(irr::u32)(a.getBlue() + (b.getBlue() - a.getBlue()) * k));
}

void DibujarModalInfoHome(float s) {
	auto g = mainGame;
	if(!HM.showInfo || !g) return;
	const auto sz = g->driver->getScreenSize();
	const float W = (float)sz.Width, H = (float)sz.Height;

	// Velo oscuro detras del modal
	RectV(0, 0, W, H, SColor(155, 3, 5, 10), SColor(185, 3, 5, 10));

	const auto R = g->Resize(232, 118, 792, 522);
	HM.infoModalRect = R;
	const float X0 = (float)R.UpperLeftCorner.X, Y0 = (float)R.UpperLeftCorner.Y;
	const float X1 = (float)R.LowerRightCorner.X, Y1 = (float)R.LowerRightCorner.Y;

	if(!PanelVidrio(X0, Y0, X1, Y1, SColor(208, 15, 20, 34), SColor(232, 8, 11, 20), SColor(210, 236, 192, 82), 14.f, 1.f, 1.0f)) {
		RectV(X0, Y0, X1, Y1, SColor(246, 16, 20, 34), SColor(250, 9, 12, 22));
		Contorno(X0, Y0, X1 - 1, Y1 - 1, 1, SColor(210, 236, 192, 82));
	}

	const auto raton = g->device->getCursorControl()->getPosition();

	// Cabecera con logo mini + titulo + boton cerrar
	if(auto* logo = TexFino("logo_ultra"))
		Icono(logo, X0 + 34 * s, Y0 + 34 * s, 40 * s, SColor(255, 255, 255, 255));
	if(fNom)
		Texto(fNom, L"EDOPro Ultra", irr::core::recti((int)(X0 + 62 * s), (int)(Y0 + 16 * s), (int)(X1 - 60 * s), (int)(Y0 + 40 * s)), SColor(255, 250, 226, 146), false);
	if(fMini)
		Texto(fMini, Tr(L"Version & Project Credits", L"Versión y créditos del proyecto"),
			  irr::core::recti((int)(X0 + 62 * s), (int)(Y0 + 38 * s), (int)(X1 - 60 * s), (int)(Y0 + 56 * s)),
			  SColor(200, 178, 190, 218), false);

	HM.infoCloseRect = irr::core::recti((int)(X1 - 42 * s), (int)(Y0 + 14 * s), (int)(X1 - 14 * s), (int)(Y0 + 42 * s));
	const bool hovClose = HM.infoCloseRect.isPointInside(raton);
	if(!PillSDF((float)HM.infoCloseRect.UpperLeftCorner.X, (float)HM.infoCloseRect.UpperLeftCorner.Y,
				(float)HM.infoCloseRect.LowerRightCorner.X, (float)HM.infoCloseRect.LowerRightCorner.Y,
				hovClose ? SColor(190, 225, 82, 96) : SColor(115, 36, 44, 64),
				hovClose ? SColor(210, 165, 48, 60) : SColor(135, 22, 28, 42),
				hovClose ? SColor(235, 248, 130, 142) : SColor(110, 145, 162, 196),
				8.f * s, std::max(1.f, s), 0.45f))
		RectV((float)HM.infoCloseRect.UpperLeftCorner.X, (float)HM.infoCloseRect.UpperLeftCorner.Y,
			  (float)HM.infoCloseRect.LowerRightCorner.X, (float)HM.infoCloseRect.LowerRightCorner.Y,
			  SColor(180, 42, 48, 66), SColor(195, 24, 28, 42));
	IconoAtlas(52, (float)HM.infoCloseRect.getCenter().X, (float)HM.infoCloseRect.getCenter().Y, 13 * s, SColor(245, 244, 246, 252));

	RectH(X0 + 20 * s, Y0 + 64 * s, X1 - 20 * s, Y0 + 65 * s, SColor(125, 232, 188, 82), SColor(20, 232, 188, 82));

	// Bloque de versiones
	float y = Y0 + 78 * s;
	auto lineaInfo = [&](const std::wstring& k, const std::wstring& v, SColor vc) {
		if(v.empty() || !fMini) return;
		Texto(fMini, k, irr::core::recti((int)(X0 + 24 * s), (int)y, (int)(X0 + 160 * s), (int)(y + 20 * s)), SColor(195, 162, 176, 206), false);
		Texto(fMini, v, irr::core::recti((int)(X0 + 162 * s), (int)y, (int)(X1 - 24 * s), (int)(y + 20 * s)), vc, false);
		y += 22 * s;
	};
	const std::wstring clientVer = (g->stVersion && g->stVersion->getText()) ? std::wstring(g->stVersion->getText()) : std::wstring(EDOPRO_VERSION_STRING);
	const std::wstring coreVer = (g->stCoreVersion && g->stCoreVersion->getText() && g->stCoreVersion->getText()[0])
		? std::wstring(g->stCoreVersion->getText())
		: std::wstring(g->coreloaded ? Tr(L"Loaded", L"Cargado") : Tr(L"Loading...", L"Cargando..."));
	lineaInfo(Tr(L"Client Base:", L"Base cliente:"), clientVer, SColor(245, 244, 238, 220));
	lineaInfo(Tr(L"Duel Engine:", L"Motor duelo:"), coreVer, SColor(235, 118, 224, 178));
	lineaInfo(Tr(L"Renderer:", L"Gráficos:"), L"OpenGL GPU Shaders · Glassmorphism & Bloom", SColor(235, 134, 208, 248));

	y += 8 * s;
	RectH(X0 + 20 * s, y, X1 - 20 * s, y + 1 * s, SColor(75, 160, 178, 212), SColor(15, 160, 178, 212));
	y += 12 * s;

	if(fMini) {
		const std::wstring desc = Tr(
			L"Based on Project Ignis: EDOPro (edo9300 & contributors) and EDOPro Fino, modernized with GPU shaders, frosted glass UI and beginner-friendly duel guidance.\n\nLicensed under GNU AGPL-3.0. Yu-Gi-Oh! is a trademark of Konami / Shueisha.",
			L"Basado en Project Ignis: EDOPro (edo9300 y colaboradores) y EDOPro Fino, modernizado con shaders GPU, interfaz Glassmorphism y ayudas de aprendizaje en duelo.\n\nLicencia GNU AGPL-3.0. Yu-Gi-Oh! es marca registrada de Konami / Shueisha.");
		const auto lines = Envolver(fMini, desc, (int)(X1 - X0 - 48 * s));
		for(const auto& l : lines) {
			if(y > Y1 - 68 * s) break;
			Texto(fMini, l, irr::core::recti((int)(X0 + 24 * s), (int)y, (int)(X1 - 24 * s), (int)(y + 18 * s)), SColor(218, 206, 214, 232), false);
			y += 18 * s;
		}
	}

	// Boton inferior para mostrar/ocultar barra clasica de Repositorios/Commits si se necesita
	HM.infoReposBtnRect = irr::core::recti((int)(X0 + 24 * s), (int)(Y1 - 48 * s), (int)(X1 - 24 * s), (int)(Y1 - 16 * s));
	const bool hovRepos = HM.infoReposBtnRect.isPointInside(raton);
	const SColor rTop = HM.showLegacyTopBar
		? SColor(195, 76, 62, 30)
		: (hovRepos ? SColor(185, 42, 54, 80) : SColor(145, 24, 30, 48));
	const SColor rBot = HM.showLegacyTopBar
		? SColor(215, 46, 36, 18)
		: (hovRepos ? SColor(200, 26, 34, 52) : SColor(165, 15, 19, 32));
	const SColor rBdr = HM.showLegacyTopBar
		? SColor(225, 240, 196, 82)
		: (hovRepos ? SColor(195, 148, 178, 224) : SColor(105, 130, 152, 190));
	if(!PillSDF((float)HM.infoReposBtnRect.UpperLeftCorner.X, (float)HM.infoReposBtnRect.UpperLeftCorner.Y,
				(float)HM.infoReposBtnRect.LowerRightCorner.X, (float)HM.infoReposBtnRect.LowerRightCorner.Y,
				rTop, rBot, rBdr, 8.f * s, std::max(1.f, s), 0.45f))
		RectV((float)HM.infoReposBtnRect.UpperLeftCorner.X, (float)HM.infoReposBtnRect.UpperLeftCorner.Y,
			  (float)HM.infoReposBtnRect.LowerRightCorner.X, (float)HM.infoReposBtnRect.LowerRightCorner.Y, rTop, rBot);
	if(fMini)
		Texto(fMini,
			  HM.showLegacyTopBar
				  ? Tr(L"Hide Repositories Bar (Top Menu)", L"Ocultar barra de Repositorios (menú superior)")
				  : Tr(L"Show Repositories Bar (Commits & Changelogs)", L"Mostrar barra de Repositorios (commits y actualizaciones)"),
			  HM.infoReposBtnRect,
			  HM.showLegacyTopBar ? SColor(255, 250, 224, 136) : SColor(232, 220, 228, 244), true);
}

} // namespace

bool IsMainMenuActive() {
	return MenuInicioActivoInterno();
}

bool DrawModernMenuBackground() {
	auto g = mainGame;
	if(!g || !g->driver || !g->device)
		return false;
	const auto sz = g->driver->getScreenSize();
	if(sz.Width < 2 || sz.Height < 2)
		return false;
	const auto m = g->device->getCursorControl()->getPosition();
	const float tx = ((float)m.X / (float)sz.Width) * 2.f - 1.f;
	const float ty = ((float)m.Y / (float)sz.Height) * 2.f - 1.f;
	const float dt = (float)std::min<uint32_t>(g->delta_time, 50);
	const float k = 1.f - std::exp(-dt / 180.f);
	HM.mouseSmoothX += (tx - HM.mouseSmoothX) * k;
	HM.mouseSmoothY += (ty - HM.mouseSmoothY) * k;
	const float tSec = TiempoSegundos();
	const bool wantBlur = !gGameConfig || gGameConfig->ultra_glass_blur;
	return shaders::DrawMenuBackground(g->driver, tSec, HM.mouseSmoothX, HM.mouseSmoothY, wantBlur);
}

void DrawMainMenu() {
	auto g = mainGame;
	const bool activo = MenuInicioActivoInterno();
	SincronizarWidgetsInicio(activo);
	if(!activo)
		return;

	TexturasHUD();
	FuentesHUD();
	FuentesPanel();
	ConstruirItemsInicio();

	const auto sz = g->driver->getScreenSize();
	const float H = (float)sz.Height;
	const float s = H / 640.f;
	if(!HM.fTitle || std::fabs(H - HM.fTitleH) > 1.f) {
		HM.fTitleH = H;
		HM.fTitle = Fuente(BuscarFuenteSistema(EstiloFuente::BLACK), H * 0.036f);
	}

	const float dt = (float)std::min<uint32_t>(g->delta_time, 50);
	HM.enterT = std::min(1.f, HM.enterT + dt / 280.f);
	const float aEnter = easeOutCubic(HM.enterT);
	const float tSec = TiempoSegundos();
	const auto raton = g->device->getCursorControl()->getPosition();
	const bool bloq = HM.showInfo || HayModalSobreInicio();

	// 1) Pastilla superior izquierda: estado del motor (OCGCore)
	{
		const int topOff = HM.showLegacyTopBar ? 20 : 0;
		const auto rSt = g->Resize(34, 18 + topOff, 306, 52 + topOff);
		const float x0 = (float)rSt.UpperLeftCorner.X, y0 = (float)rSt.UpperLeftCorner.Y;
		const float x1 = (float)rSt.LowerRightCorner.X, y1 = (float)rSt.LowerRightCorner.Y;
		const SColor dotCol = g->coreloaded ? SColor(255, 72, 220, 156) : SColor(255, 242, 188, 72);
		if(!PanelVidrio(x0, y0, x1, y1, SColor(156, 14, 18, 30), SColor(188, 8, 11, 20), SColor(95, 160, 178, 214), 17.f, aEnter, 0.72f)) {
			RectV(x0, y0, x1, y1, SColor(210, 14, 18, 30), SColor(225, 9, 12, 20));
			Contorno(x0, y0, x1 - 1, y1 - 1, 1, SColor(95, 160, 178, 214));
		}
		const float pulse = 0.65f + 0.35f * std::sin(tSec * 2.8f);
		const float dx = x0 + 18 * s, dy = (y0 + y1) * 0.5f;
		Brillo({ dx, dy }, 18 * s, escala(dotCol, 0.55f * pulse * aEnter));
		if(!PillSDF(dx - 4 * s, dy - 4 * s, dx + 4 * s, dy + 4 * s, dotCol, dotCol, SColor(0, 0, 0, 0), 4 * s, 0.f, 0.f, aEnter))
			Icono(tDisco, dx, dy, 8 * s, dotCol);
		if(fMini) {
			const std::wstring stTxt = g->coreloaded
				? Tr(L"Duel Core Ready  ·  OCGCore", L"Motor listo  ·  OCGCore")
				: Tr(L"Initializing Duel Core...", L"Iniciando motor de duelo...");
			Texto(fMini, stTxt, irr::core::recti((int)(x0 + 30 * s), (int)y0, (int)(x1 - 12 * s), (int)y1),
				  SColor((irr::u32)(230 * aEnter), 214, 224, 242), false);
		}
	}

	// 2) Columna Izquierda: Tarjeta de Identidad EDOPro Ultra + Logo Kuriboh Alado
	{
		const auto rL = g->Resize(34, 92, 378, 560);
		const float slideX = -(1.f - aEnter) * 18 * s;
		const float X0 = (float)rL.UpperLeftCorner.X + slideX, Y0 = (float)rL.UpperLeftCorner.Y;
		const float X1 = (float)rL.LowerRightCorner.X + slideX, Y1 = (float)rL.LowerRightCorner.Y;
		const float CX = (X0 + X1) * 0.5f;

		if(!PanelVidrio(X0, Y0, X1, Y1, SColor(168, 15, 20, 34), SColor(208, 8, 11, 20), SColor(145, 224, 184, 86), 16.f, aEnter, 0.95f)) {
			RectV(X0, Y0, X1, Y1, SColor(235, 16, 20, 34), SColor(244, 9, 12, 20));
			Contorno(X0, Y0, X1 - 1, Y1 - 1, 1, SColor(145, 224, 184, 86));
		}

		// Halo dorado respirando detras del Kuriboh Alado
		const float bob = std::sin(tSec * 1.85f) * 5.0f * s;
		const float logoY = Y0 + 114 * s + bob;
		Brillo({ CX, logoY }, 210 * s, escala(SColor(255, 242, 192, 74), (0.28f + 0.06f * std::sin(tSec * 2.1f)) * aEnter));
		Brillo({ CX, logoY }, 118 * s, escala(SColor(255, 110, 178, 255), 0.16f * aEnter));
		if(auto* logo = TexFino("logo_ultra")) {
			Icono(logo, CX, logoY, 134 * s, SColor((irr::u32)(255 * aEnter), 255, 255, 255));
		}

		// Titulo de marca EDOPRO ULTRA
		if(HM.fTitle) {
			const irr::core::recti rT((int)(X0 + 14 * s), (int)(Y0 + 196 * s), (int)(X1 - 14 * s), (int)(Y0 + 236 * s));
			Texto(HM.fTitle, L"EDOPRO ULTRA", rT, SColor((irr::u32)(255 * aEnter), 252, 228, 148), true);
		} else if(fNom) {
			const irr::core::recti rT((int)(X0 + 14 * s), (int)(Y0 + 196 * s), (int)(X1 - 14 * s), (int)(Y0 + 232 * s));
			Texto(fNom, L"EDOPRO ULTRA", rT, SColor((irr::u32)(255 * aEnter), 252, 228, 148), true);
		}
		if(fMini) {
			Texto(fMini, Tr(L"YU-GI-OH! DUEL SIMULATOR", L"SIMULADOR DE DUELOS YU-GI-OH!"),
				  irr::core::recti((int)(X0 + 16 * s), (int)(Y0 + 238 * s), (int)(X1 - 16 * s), (int)(Y0 + 258 * s)),
				  SColor((irr::u32)(198 * aEnter), 184, 198, 224), true);
		}

		// Linea dorada central
		const float lineY = Y0 + 274 * s;
		RectH(CX - 96 * s, lineY, CX, lineY + 1.2f * s, SColor(15, 236, 192, 82), SColor((irr::u32)(185 * aEnter), 236, 192, 82));
		RectH(CX, lineY, CX + 96 * s, lineY + 1.2f * s, SColor((irr::u32)(185 * aEnter), 236, 192, 82), SColor(15, 236, 192, 82));

		// Tarjeta interna de perfil / mazo activo
		const float bx0 = X0 + 22 * s, bx1 = X1 - 22 * s, by0 = Y0 + 296 * s, by1 = Y0 + 382 * s;
		if(!PillSDF(bx0, by0, bx1, by1, SColor(115, 22, 28, 44), SColor(145, 12, 16, 28), SColor(72, 164, 182, 218), 10.f * s, std::max(1.f, s), 0.35f, aEnter)) {
			RectV(bx0, by0, bx1, by1, SColor(140, 20, 25, 40), SColor(160, 12, 15, 26));
			Contorno(bx0, by0, bx1 - 1, by1 - 1, 1, SColor(72, 164, 182, 218));
		}
		if(fMini) {
			const std::wstring nick = (gGameConfig && !gGameConfig->nickname.empty()) ? gGameConfig->nickname : L"Duelist";
			std::wstring deck = (gGameConfig && !gGameConfig->lastdeck.empty())
				? gGameConfig->lastdeck
				: std::wstring(Tr(L"None selected", L"Ninguno seleccionado"));
			const int maxW = (int)(bx1 - bx0 - 96 * s);
			while(deck.size() > 4 && AnchoTexto(fMini, deck) > maxW)
				deck = deck.substr(0, deck.size() - 4) + L"…";

			Texto(fMini, Tr(L"DUELIST", L"DUELISTA"),
				  irr::core::recti((int)(bx0 + 14 * s), (int)(by0 + 11 * s), (int)(bx0 + 100 * s), (int)(by0 + 29 * s)),
				  SColor((irr::u32)(170 * aEnter), 162, 176, 208), false);
			Texto(fMini, nick,
				  irr::core::recti((int)(bx0 + 92 * s), (int)(by0 + 11 * s), (int)(bx1 - 12 * s), (int)(by0 + 29 * s)),
				  SColor((irr::u32)(245 * aEnter), 246, 224, 152), false);

			RectH(bx0 + 14 * s, by0 + 42 * s, bx1 - 14 * s, by0 + 43 * s, SColor(55, 160, 178, 214), SColor(15, 160, 178, 214));

			Texto(fMini, Tr(L"DECK", L"MAZO"),
				  irr::core::recti((int)(bx0 + 14 * s), (int)(by0 + 52 * s), (int)(bx0 + 100 * s), (int)(by0 + 70 * s)),
				  SColor((irr::u32)(170 * aEnter), 162, 176, 208), false);
			Texto(fMini, deck,
				  irr::core::recti((int)(bx0 + 92 * s), (int)(by0 + 52 * s), (int)(bx1 - 12 * s), (int)(by0 + 70 * s)),
				  SColor((irr::u32)(235 * aEnter), 220, 232, 248), false);
		}

		// Etiqueta discreta de version encima de Salir
		if(fMini) {
			const std::wstring ver = (g->stVersion && g->stVersion->getText()) ? std::wstring(g->stVersion->getText()) : std::wstring(EDOPRO_VERSION_STRING);
			Texto(fMini, ver,
				  irr::core::recti((int)(X0 + 18 * s), (int)(Y0 + 390 * s), (int)(X1 - 18 * s), (int)(Y0 + 408 * s)),
				  SColor((irr::u32)(135 * aEnter), 160, 174, 204), true);
		}
	}

	// 3) Renderizar tarjetas de accion (Hero Online + 2x2 + Ajustes + Info + Salir)
	static int ultHoverHome = -1;
	int curHoverHome = -1;
	for(size_t i = 0; i < HM.items.size(); ++i) {
		const auto& it = HM.items[i];
		const bool encima = !bloq && it.enabled && it.rect.isPointInside(raton);
		if(encima)
			curHoverHome = (int)i;
		float& hv = HM.hover[std::min<size_t>(i, 9)];
		hv = clamp01(hv + (encima ? dt / 65.f : -dt / 140.f));
		const float he = easeOutCubic(hv);
		const bool hundido = (HM.pressedIdx == (int)i) && encima;

		const float liftY = hundido ? 1.5f * s : (-2.5f * s * he);
		const float x0 = (float)it.rect.UpperLeftCorner.X;
		const float y0 = (float)it.rect.UpperLeftCorner.Y + liftY;
		const float x1 = (float)it.rect.LowerRightCorner.X;
		const float y1 = (float)it.rect.LowerRightCorner.Y + liftY;
		const float cx = (x0 + x1) * 0.5f, cy = (y0 + y1) * 0.5f;

		const float alphaItem = aEnter * (it.enabled ? 1.f : 0.52f);

		if(it.actionId == 5 || it.actionId == 6) {
			// Chips Glassmorphism superiores (Ajustes / Info)
			const SColor topC = MezclaHome(SColor(160, 15, 20, 34), SColor(206, 26 + (irr::u32)(it.accent.getRed() * 0.22f), 28 + (irr::u32)(it.accent.getGreen() * 0.22f), 42 + (irr::u32)(it.accent.getBlue() * 0.22f)), he);
			const SColor botC = MezclaHome(SColor(192, 9, 12, 22), SColor(224, 14 + (irr::u32)(it.accent.getRed() * 0.14f), 16 + (irr::u32)(it.accent.getGreen() * 0.14f), 26 + (irr::u32)(it.accent.getBlue() * 0.14f)), he);
			const SColor bdrC = MezclaHome(SColor(105, 168, 184, 218), SColor(235, it.accent.getRed(), it.accent.getGreen(), it.accent.getBlue()), he);
			if(he > 0.02f)
				Brillo({ cx, cy }, (x1 - x0) * 0.85f, escala(it.accent, 0.20f * he * alphaItem));
			if(!PanelVidrio(x0, y0, x1, y1, topC, botC, bdrC, 17.f, alphaItem, 0.80f + 0.25f * he)) {
				RectV(x0, y0, x1, y1, topC, botC);
				Contorno(x0, y0, x1 - 1, y1 - 1, 1, bdrC);
			}
			const float ix = x0 + 20 * s;
			IconoAtlas(it.iconCell, ix, cy, 16 * s, MezclaHome(SColor(225, 212, 222, 240), SColor(255, 255, 246, 215), he));
			if(fMini)
				Texto(fMini, it.title, irr::core::recti((int)(x0 + 34 * s), (int)y0, (int)(x1 - 10 * s), (int)y1),
					  MezclaHome(SColor(232, 224, 232, 246), SColor(255, 255, 248, 225), he), false);
			continue;
		}

		if(it.actionId == 7) {
			// Boton discreto de Salir dentro de la columna izquierda
			const SColor topC = MezclaHome(SColor(120, 40, 22, 28), SColor(205, 138, 36, 48), he);
			const SColor botC = MezclaHome(SColor(148, 24, 13, 18), SColor(222, 92, 22, 32), he);
			const SColor bdrC = MezclaHome(SColor(95, 210, 92, 106), SColor(235, 246, 112, 126), he);
			if(!PillSDF(x0, y0, x1, y1, topC, botC, bdrC, 10.f * s, std::max(1.f, s), 0.42f + 0.30f * he, alphaItem)) {
				RectV(x0, y0, x1, y1, topC, botC);
				Contorno(x0, y0, x1 - 1, y1 - 1, 1, bdrC);
			}
			const float tw = fMini ? (float)AnchoTexto(fMini, it.title) : 60.f * s;
			const float totalW = 18 * s + 8 * s + tw;
			const float sx = cx - totalW * 0.5f;
			IconoAtlas(it.iconCell, sx + 8 * s, cy, 15 * s, MezclaHome(SColor(225, 242, 170, 178), SColor(255, 255, 242, 244), he));
			if(fMini)
				Texto(fMini, it.title, irr::core::recti((int)(sx + 22 * s), (int)y0, (int)x1, (int)y1),
					  MezclaHome(SColor(230, 240, 200, 206), SColor(255, 255, 246, 248), he), false);
			continue;
		}

		if(it.hero) {
			// Tarjeta Hero Principal: Jugar Online (dorada luminosa Glassmorphism)
			const SColor topC = MezclaHome(SColor(172, 42, 34, 22), SColor(198, 78, 58, 24), he);
			const SColor botC = MezclaHome(SColor(210, 18, 17, 22), SColor(222, 36, 28, 16), he);
			const SColor bdrC = MezclaHome(SColor(190, 236, 192, 78), SColor(255, 255, 224, 124), he);
			Brillo({ cx, cy }, (x1 - x0) * 0.65f, escala(it.accent, (0.14f + 0.22f * he) * alphaItem));
			if(!PanelVidrio(x0, y0, x1, y1, topC, botC, bdrC, 16.f, alphaItem, 1.0f + 0.35f * he)) {
				RectV(x0, y0, x1, y1, topC, botC);
				Contorno(x0, y0, x1 - 1, y1 - 1, 2, bdrC);
			}

			// Barra de acento dorada a la izquierda
			const float barH = (y1 - y0) * (0.46f + 0.20f * he);
			if(!PillSDF(x0 + 10 * s, cy - barH * 0.5f, x0 + 14.5f * s, cy + barH * 0.5f, SColor(255, 255, 226, 128), SColor(255, 212, 152, 40), SColor(0, 0, 0, 0), 2.5f * s, 0.f, 0.f, alphaItem))
				RectV(x0 + 10 * s, cy - barH * 0.5f, x0 + 14.5f * s, cy + barH * 0.5f, SColor(255, 255, 226, 128), SColor(255, 212, 152, 40));

			// Medallon icono HD (Espadas Cruzadas)
			const float iconSize = 62 * s;
			const float ix = x0 + 62 * s, iy = cy;
			Brillo({ ix, iy }, iconSize * 1.6f, escala(it.accent, (0.28f + 0.22f * he) * alphaItem));
			if(!PillSDF(ix - iconSize * 0.5f, iy - iconSize * 0.5f, ix + iconSize * 0.5f, iy + iconSize * 0.5f,
						SColor(235, 246, 200, 82), SColor(242, 186, 134, 34), SColor(250, 255, 236, 164),
						18.f * s, std::max(1.2f, 1.4f * s), 0.85f, alphaItem))
				Icono(tDisco, ix, iy, iconSize, SColor(255, 224, 174, 56));
			IconoAtlas(it.iconCell, ix, iy, iconSize * 0.56f, SColor((irr::u32)(255 * alphaItem), 26, 18, 6));

			// Titulo + subtitulo
			const float tx0 = x0 + 112 * s;
			const float ctaW = 104 * s, ctaH = 34 * s;
			const float ctaX1 = x1 - 24 * s + 4 * s * he, ctaX0 = ctaX1 - ctaW;
			const float tx1 = ctaX0 - 14 * s;
			if(fNom)
				Texto(fNom, it.title, irr::core::recti((int)tx0, (int)(y0 + 38 * s), (int)tx1, (int)(y0 + 70 * s)),
					  SColor((irr::u32)(255 * alphaItem), 255, 236, 174), false);
			if(fMini) {
				const auto subLines = Envolver(fMini, it.subtitle, std::max(80, (int)(tx1 - tx0)));
				float sy = y0 + 74 * s;
				for(const auto& l : subLines) {
					Texto(fMini, l, irr::core::recti((int)tx0, (int)sy, (int)tx1, (int)(sy + 18 * s)),
						  SColor((irr::u32)(225 * alphaItem), 226, 228, 236), false);
					sy += 18 * s;
				}
			}

			// Pastilla CTA dorada a la derecha ("PLAY ->" / "JUGAR ->")
			const float ctaY0 = cy - ctaH * 0.5f, ctaY1 = cy + ctaH * 0.5f;
			if(!PillSDF(ctaX0, ctaY0, ctaX1, ctaY1,
						MezclaHome(SColor(235, 238, 192, 72), SColor(255, 255, 218, 108), he),
						MezclaHome(SColor(242, 188, 136, 36), SColor(255, 220, 166, 48), he),
						SColor(250, 255, 238, 174), 17.f * s, std::max(1.f, 1.2f * s), 0.75f, alphaItem))
				RectV(ctaX0, ctaY0, ctaX1, ctaY1, SColor(240, 234, 184, 64), SColor(245, 188, 136, 36));
			if(fMini)
				Texto(fMini, Tr(L"PLAY  →", L"JUGAR  →"),
					  irr::core::recti((int)ctaX0, (int)ctaY0, (int)ctaX1, (int)ctaY1),
					  SColor((irr::u32)(255 * alphaItem), 24, 18, 8), true);
			continue;
		}

		// Tarjetas de cuadricula 2x2 (Mazos, LAN+IA, Repeticiones, Puzzles)
		const SColor topC = MezclaHome(
			SColor(164, 15, 20, 34),
			SColor(196, 22 + (irr::u32)(it.accent.getRed() * 0.18f), 26 + (irr::u32)(it.accent.getGreen() * 0.18f), 40 + (irr::u32)(it.accent.getBlue() * 0.18f)),
			he);
		const SColor botC = MezclaHome(
			SColor(202, 8, 11, 20),
			SColor(220, 12 + (irr::u32)(it.accent.getRed() * 0.10f), 15 + (irr::u32)(it.accent.getGreen() * 0.10f), 24 + (irr::u32)(it.accent.getBlue() * 0.10f)),
			he);
		const SColor bdrC = MezclaHome(
			SColor(95, (irr::u32)(110 + it.accent.getRed() * 0.35f), (irr::u32)(120 + it.accent.getGreen() * 0.35f), (irr::u32)(140 + it.accent.getBlue() * 0.35f)),
			SColor(245, it.accent.getRed(), it.accent.getGreen(), it.accent.getBlue()),
			he);

		if(he > 0.02f)
			Brillo({ cx, cy }, (x1 - x0) * 0.72f, escala(it.accent, 0.18f * he * alphaItem));

		if(!PanelVidrio(x0, y0, x1, y1, topC, botC, bdrC, 14.f, alphaItem, 0.85f + 0.30f * he)) {
			RectV(x0, y0, x1, y1, topC, botC);
			Contorno(x0, y0, x1 - 1, y1 - 1, 1, bdrC);
		}

		// Acento superior fino al hacer hover
		if(he > 0.02f)
			RectH(x0 + 18 * s, y0 + 1.5f * s, x1 - 18 * s, y0 + 3.f * s,
				  SColor((irr::u32)(220 * he * alphaItem), it.accent.getRed(), it.accent.getGreen(), it.accent.getBlue()),
				  SColor((irr::u32)(40 * he * alphaItem), it.accent.getRed(), it.accent.getGreen(), it.accent.getBlue()));

		// Medallon icono HD arriba a la izquierda de la tarjeta
		const float icD = 42 * s;
		const float ix = x0 + 38 * s, iy = y0 + 38 * s;
		const SColor icTop = MezclaHome(
			SColor(135, 22 + (irr::u32)(it.accent.getRed() * 0.22f), 26 + (irr::u32)(it.accent.getGreen() * 0.22f), 40 + (irr::u32)(it.accent.getBlue() * 0.22f)),
			SColor(220, 32 + (irr::u32)(it.accent.getRed() * 0.45f), 34 + (irr::u32)(it.accent.getGreen() * 0.45f), 44 + (irr::u32)(it.accent.getBlue() * 0.45f)),
			he);
		const SColor icBot = MezclaHome(
			SColor(160, 12 + (irr::u32)(it.accent.getRed() * 0.12f), 15 + (irr::u32)(it.accent.getGreen() * 0.12f), 24 + (irr::u32)(it.accent.getBlue() * 0.12f)),
			SColor(232, 18 + (irr::u32)(it.accent.getRed() * 0.28f), 20 + (irr::u32)(it.accent.getGreen() * 0.28f), 28 + (irr::u32)(it.accent.getBlue() * 0.28f)),
			he);
		const SColor icBdr = MezclaHome(SColor(135, it.accent.getRed(), it.accent.getGreen(), it.accent.getBlue()), SColor(250, 255, 255, 255), he * 0.45f);
		if(!PillSDF(ix - icD * 0.5f, iy - icD * 0.5f, ix + icD * 0.5f, iy + icD * 0.5f, icTop, icBot, icBdr, 12.f * s, std::max(1.f, 1.15f * s), 0.55f + 0.30f * he, alphaItem))
			RectV(ix - icD * 0.5f, iy - icD * 0.5f, ix + icD * 0.5f, iy + icD * 0.5f, icTop, icBot);
		IconoAtlas(it.iconCell, ix, iy, icD * 0.56f,
				   MezclaHome(SColor((irr::u32)(240 * alphaItem), (irr::u32)(190 + it.accent.getRed() * 0.25f), (irr::u32)(194 + it.accent.getGreen() * 0.25f), (irr::u32)(206 + it.accent.getBlue() * 0.25f)),
							  SColor((irr::u32)(255 * alphaItem), 255, 255, 255), he));

		// Flecha sutil arriba a la derecha al pasar el cursor
		if(fMini && he > 0.04f) {
			Texto(fMini, L"→",
				  irr::core::recti((int)(x1 - 32 * s + 4 * s * he), (int)(y0 + 18 * s), (int)(x1 - 12 * s + 4 * s * he), (int)(y0 + 40 * s)),
				  SColor((irr::u32)(235 * he * alphaItem), it.accent.getRed(), it.accent.getGreen(), it.accent.getBlue()), true);
		}

		// Titulo y subtitulo
		if(fNom)
			Texto(fNom, it.title,
				  irr::core::recti((int)(x0 + 18 * s), (int)(y0 + 70 * s), (int)(x1 - 16 * s), (int)(y0 + 96 * s)),
				  MezclaHome(SColor((irr::u32)(245 * alphaItem), 236, 240, 250), SColor((irr::u32)(255 * alphaItem), 255, 252, 240), he), false);
		if(fMini && !it.subtitle.empty()) {
			const auto subLines = Envolver(fMini, it.subtitle, std::max(80, (int)(x1 - x0 - 34 * s)));
			float sy = y0 + 98 * s;
			for(const auto& l : subLines) {
				Texto(fMini, l, irr::core::recti((int)(x0 + 18 * s), (int)sy, (int)(x1 - 16 * s), (int)(sy + 17 * s)),
					  SColor((irr::u32)(196 * alphaItem), 178, 190, 218), false);
				sy += 17 * s;
			}
		}
	}

	// 4) Modal Glassmorphism de Info / Version / Repositorios
	if(curHoverHome != ultHoverHome) {
		if(curHoverHome >= 0)
			SonidoUltra("ui_hover", 55.f);
		ultHoverHome = curHoverHome;
	}
	if(HM.showInfo)
		DibujarModalInfoHome(s);
}

bool MainMenuEvent(const irr::SEvent& ev) {
	if(!MenuInicioActivoInterno())
		return false;
	if(HayModalSobreInicio())
		return false;

	// Escape cierra el modal de Info si esta abierto
	if(ev.EventType == irr::EET_KEY_INPUT_EVENT && ev.KeyInput.PressedDown && ev.KeyInput.Key == irr::KEY_ESCAPE) {
		if(HM.showInfo) {
			HM.showInfo = false;
			return true;
		}
		return false;
	}

	if(ev.EventType != irr::EET_MOUSE_INPUT_EVENT)
		return false;

	const irr::core::vector2di p(ev.MouseInput.X, ev.MouseInput.Y);

	// Eventos dentro del modal de Info
	if(HM.showInfo) {
		if(ev.MouseInput.Event == irr::EMIE_LMOUSE_LEFT_UP) {
			if(HM.infoCloseRect.isPointInside(p) || !HM.infoModalRect.isPointInside(p)) {
				HM.showInfo = false;
				return true;
			}
			if(HM.infoReposBtnRect.isPointInside(p)) {
				HM.showLegacyTopBar = !HM.showLegacyTopBar;
				if(mainGame && mainGame->mTopMenu)
					mainGame->mTopMenu->setVisible(HM.showLegacyTopBar);
				SonidoMomento("boton_raton");
				return true;
			}
		}
		return true; // bloquear clics debajo mientras el modal Info esta abierto
	}

	// Si la barra superior legacy esta visible y el clic esta en ella, ceder a Irrlicht
	if(HM.showLegacyTopBar && mainGame && mainGame->mTopMenu && mainGame->mTopMenu->isVisible()) {
		if(mainGame->mTopMenu->getAbsolutePosition().isPointInside(p))
			return false;
		// Tambien ceder si un submenu desplegado esta abierto
		if(mainGame->env && mainGame->env->getRootGUIElement()) {
			auto* el = mainGame->env->getRootGUIElement()->getElementFromPoint(p);
			if(el && el != mainGame->env->getRootGUIElement() && el != mainGame->fpsCounter)
				return false;
		}
	}

	int hit = -1;
	for(size_t i = 0; i < HM.items.size(); ++i) {
		if(HM.items[i].enabled && HM.items[i].rect.isPointInside(p)) {
			hit = (int)i;
			break;
		}
	}

	switch(ev.MouseInput.Event) {
	case irr::EMIE_LMOUSE_PRESSED_DOWN:
		if(hit < 0)
			return false;
		HM.pressedIdx = hit;
		return true;
	case irr::EMIE_LMOUSE_LEFT_UP: {
		const int a = HM.pressedIdx;
		HM.pressedIdx = -1;
		if(a < 0)
			return false;
		if(a == hit && a < (int)HM.items.size()) {
			const auto& it = HM.items[a];
			if(it.actionId == 5) {
				// Abrir Ajustes directamente (wBtnSettings esta oculto y OnCommonEvent ignora botones invisibles)
				SonidoMomento("boton_raton");
				if(mainGame && mainGame->gSettings.window) {
					if(!mainGame->gSettings.window->isVisible())
						mainGame->PopupElement(mainGame->gSettings.window);
					mainGame->env->setFocus(mainGame->gSettings.window);
				}
			} else if(it.actionId == 6) {
				HM.showInfo = true;
				SonidoMomento("boton_raton");
			} else if(it.target) {
				DispararBotonHome(it.target);
			}
		}
		return true;
	}
	default:
		return false;
	}
}

} // namespace fino
} // namespace ygo

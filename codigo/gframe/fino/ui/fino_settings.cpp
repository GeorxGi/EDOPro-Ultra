// ============================================================================
// Etapa 6 — Menú Global de Ajustes Glassmorphism + Visuales GPU Ultra
// Reemplaza visualmente la ventana gris legacy gSettings.window en toda la app
// (Menú Principal, Deck Builder, Servidores, Sala y Duelo), manteniendo todos
// los controles reales de gSettings y SaveConfig() 100% sincronizados.
// ============================================================================

#include "../fino_internal.h"
#include "utils.h"
#if EDOPRO_MACOS
#include "osx_menu.h"
#endif

namespace ygo {
namespace fino {
namespace {

enum class SettingsCat : int {
	ULTRA = 0,
	CLIENT = 1,
	DUEL = 2,
	AUDIO = 3,
	GRAPHICS = 4,
	SYSTEM = 5,
	COUNT = 6
};

enum class RowKind : uint8_t {
	SECTION,
	TOGGLE_CHK,     // Enlazado a IGUICheckBox real de gSettings
	TOGGLE_BOOL,    // Enlazado a bool* en gGameConfig (Ultra)
	SLIDER_SCR,     // Enlazado a IGUIScrollBar real (Sound / Music)
	SLIDER_INT,     // Enlazado a int* en gGameConfig (0..100, Ultra)
	DROPDOWN,       // Enlazado a IGUIComboBox real (+ boton opcional)
	NUMBER_STEP,    // Enlazado a IGUIEditBox numerico con - / + / teclado (+ boton opcional)
	FPS_CAP,        // Límite de FPS con presets rapidos (60/120/144/∞) + input + Aplicar
	ACTION_BTN      // Boton de accion (ej. Restaurar valores Ultra)
};

struct SettingsRow {
	RowKind kind = RowKind::SECTION;
	std::wstring label;
	std::wstring subtitle;
	SColor accent{ 255, 244, 200, 82 };
	bool needsRestart = false;
	bool enabled = true;

	irr::gui::IGUICheckBox* chk = nullptr;
	bool* boolPtr = nullptr;
	irr::gui::IGUIScrollBar* scr = nullptr;
	int* intPtr = nullptr;
	bool isMusicSlider = false;

	irr::gui::IGUIComboBox* cb = nullptr;
	irr::gui::IGUIEditBox* eb = nullptr;
	irr::gui::IGUIButton* actionBtn = nullptr;
	std::wstring actionLabel;
	int minVal = 0;
	int maxVal = 100;
	int stepVal = 1;
	bool msaaSteps = false;
	std::wstring unitSuffix;
	int actionId = 0; // 1 = reset ultra defaults
};

struct HitControl {
	irr::core::recti rect;
	int type = 0; // 0=toggle_chk, 1=toggle_bool, 2=slider_scr, 3=slider_int, 4=dropdown, 5=btn, 6=step_minus, 7=step_plus, 8=num_edit, 9=fps_preset, 10=ultra_reset
	irr::gui::IGUICheckBox* chk = nullptr;
	bool* boolPtr = nullptr;
	irr::gui::IGUIScrollBar* scr = nullptr;
	int* intPtr = nullptr;
	bool isMusic = false;
	irr::gui::IGUIComboBox* cb = nullptr;
	irr::gui::IGUIEditBox* eb = nullptr;
	irr::gui::IGUIButton* btn = nullptr;
	irr::core::recti track;
	int minVal = 0;
	int maxVal = 100;
	int stepVal = 1;
	bool msaaSteps = false;
	int presetVal = 0;
	std::wstring title;
};

struct SettingsModalUI {
	bool was_visible = false;
	float open_a = 0.f;
	SettingsCat cat = SettingsCat::ULTRA;

	// Scroll del panel derecho
	float scroll = 0.f;
	float scroll_obj = 0.f;
	float max_scroll = 0.f;
	float view_h = 300.f;
	bool dragging_scroll = false;

	// Animacion suave de interruptores
	std::unordered_map<const void*, float> toggle_anim;

	// Arrastre activo de slider
	bool dragging_slider = false;
	irr::gui::IGUIScrollBar* drag_scr = nullptr;
	int* drag_int = nullptr;
	bool drag_music = false;
	irr::core::recti drag_track;

	// Dropdown flotante abierto
	irr::gui::IGUIComboBox* open_cb = nullptr;
	irr::core::recti open_cb_anchor;
	irr::core::recti pop_rect;
	irr::core::recti pop_scroll_track;
	float pop_scroll = 0.f;
	float pop_scroll_obj = 0.f;
	float pop_max_scroll = 0.f;
	bool pop_dragging_scroll = false;

	// Edicion numerica por teclado
	irr::gui::IGUIEditBox* edit_eb = nullptr;
	std::wstring edit_buf;
	bool edit_allow_neg = false;
	int edit_min = 0;
	int edit_max = 9999;
	float caret_t = 0.f;

	// Geometria y hitboxes del ultimo frame
	irr::core::recti modal_rect;
	irr::core::recti close_rect;
	irr::core::recti save_close_rect;
	irr::core::recti content_rect;
	irr::core::recti scroll_track;
	irr::core::recti cat_rects[(int)SettingsCat::COUNT];
	std::vector<HitControl> hits;
} GS;

std::wstring TruncarSet(irr::gui::CGUITTFont* f, const std::wstring& s, int maxW) {
	if(!f || maxW <= 8 || AnchoTexto(f, s) <= maxW)
		return s;
	std::wstring out = s;
	while(out.size() > 1 && AnchoTexto(f, out + L"…") > maxW)
		out.pop_back();
	return out + L"…";
}

SColor MezclaSet(SColor a, SColor b, float k) {
	k = clamp01(k);
	return SColor(
		(irr::u32)(a.getAlpha() + (b.getAlpha() - a.getAlpha()) * k),
		(irr::u32)(a.getRed() + (b.getRed() - a.getRed()) * k),
		(irr::u32)(a.getGreen() + (b.getGreen() - a.getGreen()) * k),
		(irr::u32)(a.getBlue() + (b.getBlue() - a.getBlue()) * k));
}

bool VentanaSettingsActiva() {
	auto g = mainGame;
	if(!g || !g->gSettings.window || !g->gSettings.window->isVisible())
		return false;
	for(const auto& f : g->fadingList) {
		if(f.guiFading == g->gSettings.window && !f.isFadein)
			return false;
	}
	return true;
}

void OcultarVentanaSettingsLegacy() {
	auto g = mainGame;
	if(!g || !g->gSettings.window)
		return;
	OcultarOriginal(g->gSettings.window);
	for(auto& f : g->fadingList) {
		if(f.guiFading == g->gSettings.window && f.fadingSize.UpperLeftCorner.X > -5000) {
			const irr::core::vector2di off(-20000, 0);
			f.fadingSize += off;
			f.fadingUL += off;
			f.fadingLR += off;
		}
	}
}

void EjecutarBotonSettings(irr::gui::IGUIButton* btn) {
	auto g = mainGame;
	if(!btn || !g)
		return;
	if(btn == g->gSettings.btnReloadSkin) {
		g->should_reload_skin = true;
		return;
	}
	if(btn == g->gSettings.btnRestart) {
		try {
			gGameConfig->dpi_scale = static_cast<uint32_t>(std::stol(g->gSettings.ebDpiScale->getText())) / 100.0;
			g->SaveConfig();
			g->restart = true;
		} catch(...) {}
		return;
	}
	if(btn == g->gSettings.btnFPSCap) {
		try {
			gGameConfig->maxFPS = static_cast<int32_t>(std::stol(g->gSettings.ebFPSCap->getText()));
		} catch(...) {
			g->gSettings.ebFPSCap->setText(std::to_wstring(gGameConfig->maxFPS).c_str());
		}
		return;
	}
	GUIUtils::ClickButton(g->device, btn);
}

void ConfirmarEdicionNumerica() {
	auto g = mainGame;
	if(!GS.edit_eb || !g) {
		GS.edit_eb = nullptr;
		return;
	}
	auto* eb = GS.edit_eb;
	GS.edit_eb = nullptr;

	int val = GS.edit_min;
	try {
		if(!GS.edit_buf.empty() && GS.edit_buf != L"-")
			val = (int)std::stol(GS.edit_buf);
	} catch(...) {
		val = GS.edit_min;
	}
	if(GS.edit_allow_neg && val < 0)
		val = -1;
	else
		val = std::max(GS.edit_min, std::min(GS.edit_max, val));

	eb->setText(std::to_wstring(val).c_str());
	if(eb == g->gSettings.ebFPSCap && g->gSettings.btnFPSCap)
		EjecutarBotonSettings(g->gSettings.btnFPSCap);
}

void CerrarModalSettings() {
	auto g = mainGame;
	ConfirmarEdicionNumerica();
	GS.open_cb = nullptr;
	GS.dragging_slider = false;
	GS.dragging_scroll = false;
	GS.pop_dragging_scroll = false;
	if(!g || !g->gSettings.window)
		return;
	g->SaveConfig();
	for(auto it = g->fadingList.begin(); it != g->fadingList.end();) {
		if(it->guiFading == g->gSettings.window)
			it = g->fadingList.erase(it);
		else
			++it;
	}
	g->gSettings.window->setVisible(false);
	RestaurarOriginal(g->gSettings.window);
	if(g->env && g->env->getFocus() == g->gSettings.window)
		g->env->removeFocus(g->gSettings.window);
}

int LeerNumeroEditBox(irr::gui::IGUIEditBox* eb, int fallback) {
	if(!eb || !eb->getText())
		return fallback;
	try {
		const std::wstring txt(eb->getText());
		if(txt.empty())
			return fallback;
		return (int)std::stol(txt);
	} catch(...) {
		return fallback;
	}
}

int SiguientePasoMSAA(int cur, int dir) {
	static const int vals[5] = { 0, 2, 4, 8, 16 };
	int idx = 0;
	for(int i = 0; i < 5; ++i) {
		if(cur >= vals[i])
			idx = i;
	}
	if(dir > 0)
		return vals[std::min(4, idx + 1)];
	if(cur > vals[idx])
		return vals[idx];
	return vals[std::max(0, idx - 1)];
}

void AplicarSliderDesdeX(int mx) {
	if(GS.drag_track.getWidth() <= 0)
		return;
	const float t = clamp01((float)(mx - GS.drag_track.UpperLeftCorner.X) / (float)GS.drag_track.getWidth());
	const int v = (int)std::lround(t * 100.f);
	if(GS.drag_scr) {
		if(GS.drag_scr->getPos() != v) {
			GS.drag_scr->setPos(v);
			GUIUtils::TriggerEvent(mainGame->device, GS.drag_scr, irr::gui::EGET_SCROLL_BAR_CHANGED);
			if(GS.drag_music && mainGame->dInfo.isInDuel)
				gSoundManager->SetMusicVolume(v / 100.0 * 0.5);
		}
	} else if(GS.drag_int) {
		*GS.drag_int = v;
	}
}

void SeleccionarCombo(irr::gui::IGUIComboBox* cb, irr::s32 idx) {
	if(!cb || idx < 0 || idx >= (irr::s32)cb->getItemCount())
		return;
	cb->setSelected(idx);
	if(cb->getID() != -1)
		GUIUtils::TriggerEvent(mainGame->device, cb, irr::gui::EGET_COMBO_BOX_CHANGED);
}

struct CatMeta {
	SettingsCat id;
	int icono;
	const wchar_t* en;
	const wchar_t* es;
	const wchar_t* descEn;
	const wchar_t* descEs;
	SColor accent;
};

const CatMeta& MetaCategoria(SettingsCat c) {
	static const CatMeta metas[(int)SettingsCat::COUNT] = {
		{
			SettingsCat::ULTRA, 49,
			L"Ultra Visuals", L"Visuales Ultra",
			L"Real-time GPU effects: duel bloom, 3D card foil, and frosted glass blur.",
			L"Efectos GPU en vivo: resplandor de duelo, cartas 3D/foil y blur Glassmorphism.",
			SColor(255, 244, 200, 82)
		},
		{
			SettingsCat::CLIENT, 59,
			L"Client", L"Cliente",
			L"Language, skin, UI scaling, deck builder helpers, and card labels.",
			L"Idioma, tema visual, escala de pantalla, ayudas de mazos y etiquetas de cartas.",
			SColor(255, 92, 202, 248)
		},
		{
			SettingsCat::DUEL, 47,
			L"Duel", L"Duelo",
			L"Animations, camera angle, chains, auto-placement, and duel chat filters.",
			L"Animaciones, ángulo de cámara, cadenas, colocación automática y filtros de chat.",
			SColor(255, 244, 170, 68)
		},
		{
			SettingsCat::AUDIO, 39,
			L"Audio", L"Audio",
			L"Sound effects, background music volume, looping, and audio backend.",
			L"Efectos de sonido, volumen de música, reproducción en bucle y motor de audio.",
			SColor(255, 178, 148, 248)
		},
		{
			SettingsCat::GRAPHICS, 53,
			L"Graphics", L"Gráficos",
			L"VSync, FPS limit, MSAA anti-aliasing, video driver, and backgrounds.",
			L"VSync, límite de FPS, suavizado MSAA, controlador de video y fondos.",
			SColor(255, 84, 214, 156)
		},
		{
			SettingsCat::SYSTEM, 35,
			L"System", L"Sistema",
			L"Window mode, diagnostics, image threads, Discord presence, and GPU selection.",
			L"Modo de ventana, diagnóstico, hilos de imágenes, Discord y selección de GPU.",
			SColor(255, 138, 166, 248)
		}
	};
	return metas[(int)c];
}

std::vector<SettingsRow> ConstruirFilasCategoria(SettingsCat cat) {
	std::vector<SettingsRow> rows;
	auto g = mainGame;
	if(!g)
		return rows;
	auto& gs = g->gSettings;
	const SColor acc = MetaCategoria(cat).accent;

	auto AddSection = [&](const wchar_t* en, const wchar_t* es, SColor col) {
		SettingsRow r;
		r.kind = RowKind::SECTION;
		r.label = Tr(en, es);
		r.accent = col;
		rows.push_back(std::move(r));
	};
	auto AddToggleChk = [&](irr::gui::IGUICheckBox* chk, const wchar_t* en, const wchar_t* es, const wchar_t* subEn = L"", const wchar_t* subEs = L"", bool restart = false) {
		if(!chk) return;
		SettingsRow r;
		r.kind = RowKind::TOGGLE_CHK;
		r.label = Tr(en, es);
		r.subtitle = Tr(subEn, subEs);
		r.accent = acc;
		r.chk = chk;
		r.enabled = chk->isEnabled();
		r.needsRestart = restart;
		rows.push_back(std::move(r));
	};
	auto AddToggleBool = [&](bool* ptr, const wchar_t* en, const wchar_t* es, const wchar_t* subEn, const wchar_t* subEs) {
		if(!ptr) return;
		SettingsRow r;
		r.kind = RowKind::TOGGLE_BOOL;
		r.label = Tr(en, es);
		r.subtitle = Tr(subEn, subEs);
		r.accent = acc;
		r.boolPtr = ptr;
		r.enabled = true;
		rows.push_back(std::move(r));
	};
	auto AddSliderInt = [&](int* ptr, bool enabled, const wchar_t* en, const wchar_t* es, const wchar_t* subEn = L"", const wchar_t* subEs = L"") {
		if(!ptr) return;
		SettingsRow r;
		r.kind = RowKind::SLIDER_INT;
		r.label = Tr(en, es);
		r.subtitle = Tr(subEn, subEs);
		r.accent = acc;
		r.intPtr = ptr;
		r.enabled = enabled;
		rows.push_back(std::move(r));
	};
	auto AddSliderScr = [&](irr::gui::IGUIScrollBar* scr, bool isMusic, const wchar_t* en, const wchar_t* es) {
		if(!scr) return;
		SettingsRow r;
		r.kind = RowKind::SLIDER_SCR;
		r.label = Tr(en, es);
		r.accent = acc;
		r.scr = scr;
		r.isMusicSlider = isMusic;
		r.enabled = scr->isEnabled();
		rows.push_back(std::move(r));
	};
	auto AddDropdown = [&](irr::gui::IGUIComboBox* cb, const wchar_t* en, const wchar_t* es, bool restart = false, irr::gui::IGUIButton* btn = nullptr, const wchar_t* btnEn = L"", const wchar_t* btnEs = L"") {
		if(!cb) return;
		SettingsRow r;
		r.kind = RowKind::DROPDOWN;
		r.label = Tr(en, es);
		r.accent = acc;
		r.cb = cb;
		r.enabled = cb->isEnabled();
		r.needsRestart = restart;
		r.actionBtn = btn;
		r.actionLabel = Tr(btnEn, btnEs);
		rows.push_back(std::move(r));
	};
	auto AddNumber = [&](irr::gui::IGUIEditBox* eb, const wchar_t* en, const wchar_t* es, int mn, int mx, int step, const wchar_t* suffix, bool restart = false, bool msaa = false, irr::gui::IGUIButton* btn = nullptr, const wchar_t* btnEn = L"", const wchar_t* btnEs = L"") {
		if(!eb) return;
		SettingsRow r;
		r.kind = RowKind::NUMBER_STEP;
		r.label = Tr(en, es);
		r.accent = acc;
		r.eb = eb;
		r.enabled = eb->isEnabled();
		r.minVal = mn;
		r.maxVal = mx;
		r.stepVal = step;
		r.msaaSteps = msaa;
		r.unitSuffix = suffix ? suffix : L"";
		r.needsRestart = restart;
		r.actionBtn = btn;
		r.actionLabel = Tr(btnEn, btnEs);
		rows.push_back(std::move(r));
	};

	switch(cat) {
	case SettingsCat::ULTRA: {
		AddSection(L"GPU Post-Processing", L"Post-procesado GPU", SColor(255, 244, 200, 82));
		AddToggleBool(&gGameConfig->ultra_bloom,
					  L"Duel Bloom / Glow", L"Bloom / Resplandor en duelo",
					  L"Adds soft luminous glow to summons, auras, and chain links.",
					  L"Añade resplandor luminoso a invocaciones, auras y cadenas.");
		AddSliderInt(&gGameConfig->ultra_bloom_intensity, gGameConfig->ultra_bloom,
					 L"Bloom intensity", L"Intensidad del Bloom",
					 L"Controls the brightness of the duel glow effect.",
					 L"Ajusta la fuerza del resplandor durante el duelo.");
		AddToggleBool(&gGameConfig->ultra_glass_blur,
					  L"Real Glassmorphism blur", L"Glassmorphism con blur real",
					  L"Frosted glass blur behind UI panels (turn off for crisp solid panels).",
					  L"Desenfoque real detrás de paneles (desactívalo para paneles sólidos).");
		AddToggleBool(&gGameConfig->ultra_duel_vfx,
					  L"GPU duel VFX shaders", L"Shaders GPU de efectos de duelo",
					  L"Energy dissolve on destruction, boss summon shockwaves, and animated GPU arena.",
					  L"Disolución energética al destruir cartas, onda expansiva en invocaciones y arena GPU animada.");

		AddSection(L"3D Cards & Holographic Foil", L"Cartas 3D y Foil holográfico", SColor(255, 96, 206, 248));
		AddToggleBool(&gGameConfig->ultra_card_3d,
					  L"3D card tilt & shaders", L"Efecto 3D y shaders en cartas",
					  L"Perspective tilt on hover, rounded card corners, and GPU foil.",
					  L"Inclinación 3D al pasar el cursor, esquinas redondeadas y foil GPU.");
		AddSliderInt(&gGameConfig->ultra_foil_intensity, gGameConfig->ultra_card_3d,
					 L"Foil & shimmer intensity", L"Intensidad de foil y brillo",
					 L"Controls holographic reflection strength on ace & Extra Deck cards.",
					 L"Controla el brillo holográfico en cartas jefas y del Deck Extra.");

		AddSection(L"Card Reading & Learning", L"Lectura y aprendizaje de cartas", SColor(255, 114, 236, 178));
		AddToggleBool(&gGameConfig->ultra_card_keywords,
					  L"Keyword highlights & tooltips", L"Resaltado de palabras clave y tooltips",
					  L"Color-codes key Yu-Gi-Oh! terms in card text with hover explanations.",
					  L"Colorea términos clave en las cartas con explicaciones al pasar el ratón.");

		SettingsRow rst;
		rst.kind = RowKind::ACTION_BTN;
		rst.label = Tr(L"Restore Ultra defaults", L"Restaurar valores Ultra por defecto");
		rst.subtitle = Tr(L"Bloom 42% · 3D Foil 100% · Blur, VFX & Keywords ON", L"Bloom 42% · Foil 3D 100% · Blur, VFX y palabras clave activados");
		rst.accent = SColor(255, 244, 200, 82);
		rst.actionId = 1;
		rows.push_back(std::move(rst));
		break;
	}
	case SettingsCat::CLIENT: {
		AddSection(L"Language & Appearance", L"Idioma y apariencia", SColor(255, 92, 202, 248));
		AddDropdown(gs.cbCurrentLocale, L"Language", L"Idioma");
		AddDropdown(gs.cbCurrentSkin, L"Theme / Skin", L"Tema / Skin", false, gs.btnReloadSkin, L"Reload", L"Recargar");
		AddNumber(gs.ebDpiScale, L"UI scale (DPI)", L"Escala de interfaz (DPI)", 50, 300, 25, L"%", true, false, gs.btnRestart, L"Apply & Restart", L"Aplicar y reiniciar");

		AddSection(L"Interface & Card Labels", L"Interfaz y etiquetas", SColor(255, 134, 198, 248));
		AddToggleChk(gs.chkShowFPS, L"Show FPS counter", L"Mostrar contador de FPS");
		AddToggleChk(gs.chkShowScopeLabel, L"Show scope label (OCG / TCG)", L"Mostrar etiqueta de formato (OCG / TCG)");
		AddToggleChk(gs.chkHideSetname, L"Hide archetype names", L"Ocultar nombres de arquetipo");
		AddToggleChk(gs.chkHidePasscodeScope, L"Hide passcode & scope", L"Ocultar código y formato");

		AddSection(L"Decks, Bots & Replays", L"Mazos, Bots y Repeticiones", SColor(255, 108, 214, 184));
		AddToggleChk(gs.chkFilterBot, L"Filter AI bots by Master Rule", L"Filtrar bots IA por Master Rule");
		AddToggleChk(gs.chkHideHandsInReplays, L"Hide hands in replays", L"Ocultar manos en repeticiones");
		AddToggleChk(gs.chkConfirmDeckClear, L"Confirm before clearing deck", L"Confirmar antes de vaciar el mazo");
		AddToggleChk(gs.chkIgnoreDeckContents, L"Ignore deck contents when searching", L"Ignorar contenido del mazo al buscar");
		AddToggleChk(gs.chkAddCardNamesInDeckList, L"Include card names in deck list", L"Incluir nombres de carta en lista de mazo");
#ifdef UPDATE_URL
		AddToggleChk(gs.chkUpdates, L"Disable automatic client updates", L"Desactivar actualizaciones del cliente");
#endif
		break;
	}
	case SettingsCat::DUEL: {
		AddSection(L"Camera & Presentation", L"Cámara y presentación", SColor(255, 244, 174, 68));
		AddToggleChk(gs.chkQuickAnimation, L"Quick animations", L"Animaciones rápidas",
					 L"Skips long card travel and summon animations.", L"Acorta las animaciones de cartas e invocaciones.");
		AddToggleChk(gs.chkTopdown, L"Top-down camera", L"Cámara cenital");
		AddToggleChk(gs.chkKeepFieldRatio, L"Keep field aspect ratio", L"Mantener proporción del tablero");
		AddToggleChk(gs.chkKeepCardRatio, L"Keep card info aspect ratio", L"Mantener proporción del panel de carta");
		AddToggleChk(gs.chkAlternativePhaseLayout, L"Alternative phase layout", L"Diseño alternativo de fases");
		AddToggleChk(gs.chkDottedLines, L"Dotted target lines", L"Líneas punteadas de objetivo");

		AddSection(L"Chains & Automation", L"Cadenas y automatización", SColor(255, 246, 204, 82));
		AddToggleChk(gs.chkHideChainButtons, L"Hide chain timing buttons", L"Ocultar botones de cadena");
		AddToggleChk(gs.chkAutoChainOrder, L"Auto chain order", L"Orden de cadena automático");
		AddToggleChk(gs.chkNoChainDelay, L"Skip chain delay", L"Sin demora de cadena");
		AddToggleChk(gs.chkMAutoPos, L"Auto monster placement", L"Colocación automática de monstruos");
		AddToggleChk(gs.chkSTAutoPos, L"Auto Spell/Trap placement", L"Colocación automática de Mágicas/Trampas");
		AddToggleChk(gs.chkRandomPos, L"Randomize auto-placement zones", L"Orden aleatorio al colocar automáticamente");
		AddToggleChk(gs.chkAutoRPS, L"Auto Rock-Paper-Scissors", L"Piedra-Papel-Tijera automático");

		AddSection(L"Duel Chat Filters", L"Filtros del chat de duelo", SColor(255, 86, 210, 156));
		AddToggleChk(gs.chkIgnoreOpponents, L"Mute opponent messages", L"Silenciar mensajes del rival");
		AddToggleChk(gs.chkIgnoreSpectators, L"Mute spectator messages", L"Silenciar mensajes de espectadores");
		break;
	}
	case SettingsCat::AUDIO: {
		AddSection(L"Sound Effects & Music", L"Efectos de sonido y música", SColor(255, 178, 148, 248));
		if constexpr(SoundManager::HasMultipleBackends()) {
			AddDropdown(gs.cbAudioBackend, L"Audio backend", L"Motor de audio", true);
		}
		AddToggleChk(gs.chkEnableSound, L"Enable sound effects", L"Activar efectos de sonido");
		AddSliderScr(gs.scrSoundVolume, false, L"Sound effects volume", L"Volumen de efectos");
		AddToggleChk(gs.chkEnableMusic, L"Enable background music", L"Activar música de fondo");
		AddSliderScr(gs.scrMusicVolume, true, L"Music volume", L"Volumen de música");
		AddToggleChk(gs.chkLoopMusic, L"Loop background music", L"Repetir música en bucle");

		AddSection(L"EDOPro Ultra Tactile SFX", L"SFX táctiles de EDOPro Ultra", SColor(255, 238, 194, 86));
		AddToggleBool(&gGameConfig->ultra_ui_sfx,
					  L"Card & UI tactile SFX",
					  L"Sonidos táctiles de cartas e interfaz",
					  L"Card hover slides, action chimes, chain reaction alerts and synced attack hits.",
					  L"Roce al pasar sobre cartas, menú de acciones, alerta de cadenas e impactos sincronizados.");
		break;
	}
	case SettingsCat::GRAPHICS: {
		AddSection(L"Frame Rate & Rendering", L"Rendimiento y renderizado", SColor(255, 84, 214, 156));
		AddDropdown(gs.cbVSync, L"Vertical sync (VSync)", L"Sincronización vertical (VSync)");
#if EDOPRO_MACOS
		if(!rows.empty() && rows.back().cb == gs.cbVSync && g->driver) {
			const int hz = (int)std::round(EDOPRO_GetDisplayRefreshRate(g->driver->getExposedVideoData().OpenGLOSX.Window));
			rows.back().subtitle = epro::format(
				Tr(L"Native macOS VSync ({} Hz display) · Auto power-save in background.",
				   L"VSync nativo en macOS (pantalla {} Hz) · Ahorro automático en segundo plano."), hz);
		}
#endif
		if(gs.ebFPSCap) {
			SettingsRow fps;
			fps.kind = RowKind::FPS_CAP;
			fps.label = Tr(L"FPS limit", L"Límite de FPS");
			fps.subtitle = Tr(L"Applies when VSync is None (-1 = unlimited).", L"Aplica con VSync en Ninguno (-1 = ilimitado).");
			fps.accent = acc;
			fps.eb = gs.ebFPSCap;
			fps.actionBtn = gs.btnFPSCap;
			fps.minVal = -1;
			fps.maxVal = 500;
			rows.push_back(std::move(fps));
		}
		AddNumber(gs.ebAntiAlias, L"Anti-Aliasing (MSAA)", L"Suavizado (MSAA)", 0, 16, 2, L"x", true, true);
		AddDropdown(gs.cbVideoDriver, L"Video driver", L"Controlador de video", true);

		AddSection(L"Background Rendering", L"Fondos", SColor(255, 112, 206, 232));
		AddToggleChk(gs.chkScaleBackground, L"Scale background to window", L"Escalar fondo a la ventana");
		AddToggleChk(gs.chkAccurateBackgroundResize, L"Accurate background resize", L"Reescalado preciso de fondo");
		AddToggleChk(gs.chkDrawFieldSpells, L"Draw Field Spell artwork", L"Mostrar arte de Mágicas de Campo");
		break;
	}
	case SettingsCat::SYSTEM: {
		AddSection(L"Window & Diagnostics", L"Ventana y diagnóstico", SColor(255, 138, 166, 248));
		AddToggleChk(gs.chkFullscreen, L"Fullscreen mode", L"Modo pantalla completa",
#if EDOPRO_MACOS
					 L"Managed via macOS green window button.", L"En macOS usa el botón verde de la ventana."
#else
					 L"", L""
#endif
		);
		AddToggleChk(gs.chkShowConsole, L"Show debug console", L"Mostrar consola de depuración",
#if !EDOPRO_WINDOWS
					 L"Available on Windows builds only.", L"Disponible únicamente en Windows."
#else
					 L"", L""
#endif
		);
		AddDropdown(gs.cbCoreLogOutput, L"Core log output", L"Salida de logs del motor");
		AddToggleChk(gs.chkLogDownloadErrors, L"Log image download errors", L"Registrar errores de descarga de imágenes");
#ifdef DISCORD_APP_ID
		AddToggleChk(gs.chkDiscordIntegration, L"Discord Rich Presence", L"Integración con Discord");
#endif
#if EDOPRO_MACOS && (IRRLICHT_VERSION_MAJOR==1 && IRRLICHT_VERSION_MINOR==9)
		AddToggleChk(gs.chkIntegratedGPU, L"Prefer integrated GPU", L"Preferir GPU integrada", L"", L"", true);
#endif

		AddSection(L"Image Loading & Threads", L"Carga de imágenes e hilos", SColor(255, 108, 198, 244));
		AddNumber(gs.ebMaxImagesPerFrame, L"Max images per frame", L"Imágenes máx. por fotograma", 1, 250, 5, L"");
		AddNumber(gs.ebImageLoadThreads, L"Image load threads", L"Hilos de carga de imágenes", 1, 32, 1, L"");
		AddNumber(gs.ebImageDownloadThreads, L"Image download threads", L"Hilos de descarga de imágenes", 1, 32, 1, L"");
		break;
	}
	default:
		break;
	}
	return rows;
}

float AlturaFilaSet(const SettingsRow& r, float s) {
	switch(r.kind) {
	case RowKind::SECTION:     return 28.f * s;
	case RowKind::FPS_CAP:     return 68.f * s;
	case RowKind::SLIDER_INT:
	case RowKind::SLIDER_SCR:  return r.subtitle.empty() ? 42.f * s : 52.f * s;
	case RowKind::ACTION_BTN:  return 54.f * s;
	default:                   return r.subtitle.empty() ? 38.f * s : 48.f * s;
	}
}

void DibujarDropdownPopup(irr::gui::CGUITTFont* fBody, float s, float a, const irr::core::vector2di& raton) {
	if(!GS.open_cb)
		return;
	auto* cb = GS.open_cb;
	const int cnt = (int)cb->getItemCount();
	if(cnt <= 0) {
		GS.open_cb = nullptr;
		return;
	}
	const auto sz = mainGame->driver->getScreenSize();
	const float H = (float)sz.Height;
	const float rowH = 26.f * s;
	const int maxVis = std::min(cnt, 7);
	const float popH = maxVis * rowH + 10.f * s;
	const float px0 = (float)GS.open_cb_anchor.UpperLeftCorner.X;
	const float px1 = (float)GS.open_cb_anchor.LowerRightCorner.X;
	float py0 = (float)GS.open_cb_anchor.LowerRightCorner.Y + 4.f * s;
	if(py0 + popH > H - 12.f * s)
		py0 = std::max(12.f * s, (float)GS.open_cb_anchor.UpperLeftCorner.Y - popH - 4.f * s);
	const float py1 = py0 + popH;
	GS.pop_rect = irr::core::recti((int)px0, (int)py0, (int)px1, (int)py1);

	const SColor acc = MetaCategoria(GS.cat).accent;
	if(!PanelVidrio(px0, py0, px1, py1, SColor(225, 16, 20, 34), SColor(242, 9, 12, 22),
					SColor((irr::u32)(225 * a), acc.getRed(), acc.getGreen(), acc.getBlue()), 9.f, a, 0.95f)) {
		RectV(px0, py0, px1, py1, SColor((irr::u32)(246 * a), 16, 20, 34), SColor((irr::u32)(250 * a), 9, 12, 22));
		Contorno(px0, py0, px1 - 1, py1 - 1, 1, SColor((irr::u32)(225 * a), acc.getRed(), acc.getGreen(), acc.getBlue()));
	}

	const bool needSB = cnt > maxVis;
	const float sbPad = needSB ? 12.f * s : 4.f * s;
	const irr::core::recti clip((int)(px0 + 5.f * s), (int)(py0 + 5.f * s), (int)(px1 - sbPad), (int)(py1 - 5.f * s));
	const float totalH = cnt * rowH;
	GS.pop_max_scroll = std::max(0.f, totalH - (float)clip.getHeight());
	GS.pop_scroll_obj = std::max(0.f, std::min(GS.pop_scroll_obj, GS.pop_max_scroll));
	if(GS.pop_dragging_scroll)
		GS.pop_scroll = GS.pop_scroll_obj;
	else
		GS.pop_scroll += (GS.pop_scroll_obj - GS.pop_scroll) * 0.32f;

	const irr::s32 sel = cb->getSelected();
	for(int i = 0; i < cnt; ++i) {
		const float iy0 = (float)clip.UpperLeftCorner.Y + i * rowH - GS.pop_scroll;
		const float iy1 = iy0 + rowH - 2.f * s;
		if(iy1 < (float)clip.UpperLeftCorner.Y || iy0 > (float)clip.LowerRightCorner.Y)
			continue;
		const float cy0 = std::max(iy0, (float)clip.UpperLeftCorner.Y);
		const float cy1 = std::min(iy1, (float)clip.LowerRightCorner.Y);
		const irr::core::recti itemVis(clip.UpperLeftCorner.X, (int)cy0, clip.LowerRightCorner.X, (int)cy1);
		const bool hov = itemVis.isPointInside(raton);
		const bool isSel = (i == sel);
		if(isSel || hov) {
			const SColor top = isSel ? SColor(220, (irr::u32)(28 + acc.getRed() * 0.34f), (irr::u32)(32 + acc.getGreen() * 0.34f), (irr::u32)(44 + acc.getBlue() * 0.34f))
									 : SColor(175, 42, 50, 72);
			const SColor bot = isSel ? SColor(235, (irr::u32)(16 + acc.getRed() * 0.22f), (irr::u32)(18 + acc.getGreen() * 0.22f), (irr::u32)(28 + acc.getBlue() * 0.22f))
									 : SColor(190, 26, 32, 50);
			if(!PillSDF((float)clip.UpperLeftCorner.X, cy0, (float)clip.LowerRightCorner.X, cy1, top, bot,
						isSel ? SColor(220, acc.getRed(), acc.getGreen(), acc.getBlue()) : SColor(80, 150, 170, 204), 6.f * s, std::max(1.f, s), 0.35f, a))
				RectV((float)clip.UpperLeftCorner.X, cy0, (float)clip.LowerRightCorner.X, cy1, top, bot);
		}
		const wchar_t* raw = cb->getItem((irr::u32)i);
		const std::wstring lbl = TruncarSet(fBody, raw ? std::wstring(raw) : L"", clip.getWidth() - (int)(16.f * s));
		Texto(fBody, lbl, irr::core::recti(clip.UpperLeftCorner.X + (int)(8.f * s), (int)iy0, clip.LowerRightCorner.X - (int)(6.f * s), (int)iy1),
			  isSel ? SColor((irr::u32)(255 * a), 255, 246, 214) : SColor((irr::u32)((hov ? 255 : 216) * a), 226, 234, 248), false, &clip);
	}

	if(needSB && GS.pop_max_scroll > 0.5f) {
		const float sx = px1 - 6.f * s;
		const float sy0 = (float)clip.UpperLeftCorner.Y, sy1 = (float)clip.LowerRightCorner.Y;
		GS.pop_scroll_track = irr::core::recti((int)(sx - 5.f * s), (int)sy0, (int)(sx + 5.f * s), (int)sy1);
		const bool sbHov = GS.pop_dragging_scroll || GS.pop_scroll_track.isPointInside(raton);
		const float hw = sbHov ? std::max(2.2f, 2.2f * s) : std::max(1.4f, 1.4f * s);
		const float th = sy1 - sy0;
		const float thumbH = std::max(20.f * s, th * ((float)clip.getHeight() / std::max(1.f, totalH)));
		const float thumbY = sy0 + (th - thumbH) * (GS.pop_scroll / GS.pop_max_scroll);
		RectV(sx - hw, sy0, sx + hw, sy1, SColor((irr::u32)(68 * a), 185, 198, 220), SColor((irr::u32)(68 * a), 185, 198, 220));
		RectV(sx - hw, thumbY, sx + hw, thumbY + thumbH,
			  SColor((irr::u32)(240 * a), acc.getRed(), acc.getGreen(), acc.getBlue()),
			  SColor((irr::u32)(240 * a), (irr::u32)(acc.getRed() * 0.72f), (irr::u32)(acc.getGreen() * 0.72f), (irr::u32)(acc.getBlue() * 0.72f)));
	} else {
		GS.pop_scroll_track = irr::core::recti();
	}
}

} // namespace

bool IsSettingsOpen() {
	return VentanaSettingsActiva();
}

void PrepareSettingsWindow() {
	if(VentanaSettingsActiva())
		OcultarVentanaSettingsLegacy();
}

void DrawSettingsModal() {
	auto g = mainGame;
	if(!g || !g->driver)
		return;
	const bool open = VentanaSettingsActiva();
	const float dt = (float)std::min<uint32_t>(g->delta_time, 50);

	if(open) {
		OcultarVentanaSettingsLegacy();
		if(!GS.was_visible) {
			GS.was_visible = true;
			GS.open_cb = nullptr;
			GS.edit_eb = nullptr;
			GS.dragging_slider = false;
			GS.dragging_scroll = false;
			GS.scroll = GS.scroll_obj = 0.f;
		}
		GS.open_a = clamp01(GS.open_a + dt / 155.f);
	} else {
		if(GS.was_visible) {
			GS.was_visible = false;
			GS.open_cb = nullptr;
			GS.edit_eb = nullptr;
			GS.dragging_slider = false;
			GS.dragging_scroll = false;
			RestaurarOriginal(g->gSettings.window);
		}
		GS.open_a = clamp01(GS.open_a - dt / 130.f);
		if(GS.open_a < 0.01f)
			return;
	}

	TexturasHUD();
	FuentesHUD();
	FuentesPanel();
	auto* fBody = fMini ? fMini : fTexto;
	auto* fTitle = fPan ? fPan : fBody;
	auto* fBig = fNom ? fNom : fTitle;
	if(!fBody)
		return;

	const auto sz = g->driver->getScreenSize();
	const float W = (float)sz.Width, H = (float)sz.Height, s = H / 640.f;
	const float a = easeOutCubic(GS.open_a);
	const auto raton = g->device->getCursorControl()->getPosition();
	if(GS.edit_eb)
		GS.caret_t += dt / 1000.f;

	// 1) Velo oscuro sobre toda la pantalla
	RectV(0, 0, W, H, SColor((irr::u32)(154 * a), 4, 6, 12), SColor((irr::u32)(186 * a), 2, 4, 9));

	// 2) Caja principal Glassmorphism (800x532 en base 1024x640)
	irr::core::recti R = g->Resize(112, 54, 912, 586);
	const int slideY = (int)((1.f - a) * 14.f * s);
	R += irr::core::vector2di(0, slideY);
	GS.modal_rect = R;

	const float X0 = (float)R.UpperLeftCorner.X, Y0 = (float)R.UpperLeftCorner.Y;
	const float X1 = (float)R.LowerRightCorner.X, Y1 = (float)R.LowerRightCorner.Y;
	const float sideW = 194.f * s;
	const float sideX1 = X0 + sideW;
	const SColor curAcc = MetaCategoria(GS.cat).accent;

	if(!PanelVidrio(X0, Y0, X1, Y1,
					SColor(198, 14, 18, 32), SColor(232, 8, 11, 21),
					SColor((irr::u32)(205 * a), curAcc.getRed(), curAcc.getGreen(), curAcc.getBlue()),
					14.f, a, 0.96f)) {
		RectV(X0, Y0, X1, Y1, SColor((irr::u32)(242 * a), 14, 18, 32), SColor((irr::u32)(248 * a), 8, 11, 21));
		Contorno(X0, Y0, X1 - 1, Y1 - 1, 1, SColor((irr::u32)(205 * a), curAcc.getRed(), curAcc.getGreen(), curAcc.getBlue()));
	}

	// Fondo ligeramente mas profundo para la barra lateral izquierda + divisor vertical
	if(!PillSDF(X0 + 2.f * s, Y0 + 2.f * s, sideX1, Y1 - 2.f * s,
				SColor(110, 7, 10, 19), SColor(145, 5, 7, 14), SColor(0, 0, 0, 0), 12.f * s, 0.f, 0.f, a))
		RectV(X0 + 2.f * s, Y0 + 2.f * s, sideX1, Y1 - 2.f * s, SColor((irr::u32)(120 * a), 7, 10, 19), SColor((irr::u32)(150 * a), 5, 7, 14));
	RectV(sideX1, Y0 + 14.f * s, sideX1 + std::max(1.f, s), Y1 - 14.f * s,
		  SColor((irr::u32)(85 * a), 160, 178, 214), SColor((irr::u32)(25 * a), 160, 178, 214));

	// 3) Cabecera de la barra lateral
	IconoAtlas(59, X0 + 28.f * s, Y0 + 32.f * s, 22.f * s, SColor((irr::u32)(250 * a), 246, 208, 96));
	Texto(fBig, Tr(L"Settings", L"Ajustes"),
		  irr::core::recti((int)(X0 + 46.f * s), (int)(Y0 + 15.f * s), (int)(sideX1 - 10.f * s), (int)(Y0 + 38.f * s)),
		  SColor((irr::u32)(252 * a), 246, 248, 255), false, &R);
	Texto(fBody, L"EDOPro Ultra",
		  irr::core::recti((int)(X0 + 46.f * s), (int)(Y0 + 36.f * s), (int)(sideX1 - 10.f * s), (int)(Y0 + 52.f * s)),
		  SColor((irr::u32)(175 * a), 236, 198, 92), false, &R);
	RectH(X0 + 16.f * s, Y0 + 62.f * s, sideX1 - 16.f * s, Y0 + 63.f * s,
		  SColor((irr::u32)(95 * a), 236, 198, 92), SColor((irr::u32)(16 * a), 236, 198, 92));

	// 4) Pestanas de categoria en la barra lateral
	const bool popupBloq = (GS.open_cb != nullptr);
	const float catY0 = Y0 + 74.f * s;
	const float catH = 38.f * s;
	const float catGap = 6.f * s;
	for(int i = 0; i < (int)SettingsCat::COUNT; ++i) {
		const auto& meta = MetaCategoria((SettingsCat)i);
		const float cy0 = catY0 + i * (catH + catGap);
		const float cy1 = cy0 + catH;
		const float cx0 = X0 + 12.f * s, cx1 = sideX1 - 12.f * s;
		GS.cat_rects[i] = irr::core::recti((int)cx0, (int)cy0, (int)cx1, (int)cy1);
		const bool act = (GS.cat == (SettingsCat)i);
		const bool hov = !popupBloq && GS.cat_rects[i].isPointInside(raton);
		const SColor ac = meta.accent;

		if(act || hov) {
			const SColor top = act ? SColor(215, (irr::u32)(24 + ac.getRed() * 0.30f), (irr::u32)(28 + ac.getGreen() * 0.30f), (irr::u32)(40 + ac.getBlue() * 0.30f))
								   : SColor(135, 32, 40, 58);
			const SColor bot = act ? SColor(232, (irr::u32)(14 + ac.getRed() * 0.18f), (irr::u32)(16 + ac.getGreen() * 0.18f), (irr::u32)(24 + ac.getBlue() * 0.18f))
								   : SColor(150, 20, 26, 40);
			const SColor bdr = act ? SColor(225, ac.getRed(), ac.getGreen(), ac.getBlue())
								   : SColor(90, ac.getRed(), ac.getGreen(), ac.getBlue());
			if(!PillSDF(cx0, cy0, cx1, cy1, top, bot, bdr, 9.f * s, std::max(1.f, s), act ? 0.50f : 0.22f, a))
				RectV(cx0, cy0, cx1, cy1, top, bot);
		}
		if(act) {
			const float bh = catH * 0.52f;
			if(!PillSDF(cx0 + 3.f * s, (cy0 + cy1 - bh) * 0.5f, cx0 + 6.5f * s, (cy0 + cy1 + bh) * 0.5f, ac, Oscuro(ac, 0.72f), SColor(0, 0, 0, 0), 1.8f * s, 0.f, 0.f, a))
				RectV(cx0 + 3.f * s, (cy0 + cy1 - bh) * 0.5f, cx0 + 6.5f * s, (cy0 + cy1 + bh) * 0.5f, ac, Oscuro(ac, 0.72f));
		}
		IconoAtlas(meta.icono, cx0 + 22.f * s, (cy0 + cy1) * 0.5f, 16.f * s,
				   act ? SColor((irr::u32)(255 * a), ac.getRed(), ac.getGreen(), ac.getBlue())
					   : SColor((irr::u32)((hov ? 240 : 182) * a), 196, 208, 232));
		Texto(fTitle, Tr(meta.en, meta.es),
			  irr::core::recti((int)(cx0 + 38.f * s), (int)cy0, (int)(cx1 - 8.f * s), (int)cy1),
			  act ? SColor((irr::u32)(255 * a), 255, 248, 224) : SColor((irr::u32)((hov ? 248 : 200) * a), 212, 222, 240), false, &R);
	}

	// Pie de la barra lateral: nota + boton Guardar y cerrar
	Texto(fBody, Tr(L"Saved automatically", L"Guardado automático"),
		  irr::core::recti((int)(X0 + 12.f * s), (int)(Y1 - 68.f * s), (int)(sideX1 - 12.f * s), (int)(Y1 - 50.f * s)),
		  SColor((irr::u32)(150 * a), 166, 180, 208), true, &R);
	GS.save_close_rect = irr::core::recti((int)(X0 + 14.f * s), (int)(Y1 - 46.f * s), (int)(sideX1 - 14.f * s), (int)(Y1 - 14.f * s));
	const bool hovSave = !popupBloq && GS.save_close_rect.isPointInside(raton);
	if(!PillSDF((float)GS.save_close_rect.UpperLeftCorner.X, (float)GS.save_close_rect.UpperLeftCorner.Y,
				(float)GS.save_close_rect.LowerRightCorner.X, (float)GS.save_close_rect.LowerRightCorner.Y,
				hovSave ? SColor(255, 250, 212, 104) : SColor(240, 232, 186, 72),
				hovSave ? SColor(255, 216, 166, 52) : SColor(245, 182, 134, 38),
				SColor(255, 255, 236, 168), 9.f * s, std::max(1.f, s), 0.60f, a))
		RectV((float)GS.save_close_rect.UpperLeftCorner.X, (float)GS.save_close_rect.UpperLeftCorner.Y,
			  (float)GS.save_close_rect.LowerRightCorner.X, (float)GS.save_close_rect.LowerRightCorner.Y, SColor(240, 232, 186, 72), SColor(245, 182, 134, 38));
	Texto(fTitle, Tr(L"Save & Close", L"Guardar y cerrar"), GS.save_close_rect, SColor((irr::u32)(255 * a), 22, 17, 8), true);

	// 5) Cabecera del area derecha
	const float rx0 = sideX1 + 20.f * s;
	const float rx1 = X1 - 20.f * s;
	const auto& meta = MetaCategoria(GS.cat);
	Texto(fBig, Tr(meta.en, meta.es),
		  irr::core::recti((int)rx0, (int)(Y0 + 14.f * s), (int)(rx1 - 44.f * s), (int)(Y0 + 40.f * s)),
		  SColor((irr::u32)(252 * a), 248, 246, 238), false, &R);
	Texto(fBody, Tr(meta.descEn, meta.descEs),
		  irr::core::recti((int)rx0, (int)(Y0 + 39.f * s), (int)(rx1 - 44.f * s), (int)(Y0 + 57.f * s)),
		  SColor((irr::u32)(185 * a), 178, 192, 220), false, &R);

	// Boton cerrar (X) arriba a la derecha
	GS.close_rect = irr::core::recti((int)(X1 - 42.f * s), (int)(Y0 + 16.f * s), (int)(X1 - 14.f * s), (int)(Y0 + 44.f * s));
	const bool hovClose = !popupBloq && GS.close_rect.isPointInside(raton);
	if(!PillSDF((float)GS.close_rect.UpperLeftCorner.X, (float)GS.close_rect.UpperLeftCorner.Y,
				(float)GS.close_rect.LowerRightCorner.X, (float)GS.close_rect.LowerRightCorner.Y,
				hovClose ? SColor(210, 206, 66, 80) : SColor(115, 30, 36, 54),
				hovClose ? SColor(225, 152, 40, 52) : SColor(135, 18, 23, 36),
				hovClose ? SColor(240, 252, 134, 146) : SColor(95, 142, 160, 194), 8.f * s, std::max(1.f, s), 0.35f, a))
		RectV((float)GS.close_rect.UpperLeftCorner.X, (float)GS.close_rect.UpperLeftCorner.Y,
			  (float)GS.close_rect.LowerRightCorner.X, (float)GS.close_rect.LowerRightCorner.Y, SColor(145, 30, 36, 54), SColor(165, 18, 23, 36));
	IconoAtlas(52, (float)GS.close_rect.getCenter().X, (float)GS.close_rect.getCenter().Y, 12.f * s, SColor((irr::u32)((hovClose ? 255 : 220) * a), 244, 246, 252));

	RectH(rx0, Y0 + 62.f * s, rx1, Y0 + 63.f * s,
		  SColor((irr::u32)(105 * a), curAcc.getRed(), curAcc.getGreen(), curAcc.getBlue()),
		  SColor((irr::u32)(15 * a), curAcc.getRed(), curAcc.getGreen(), curAcc.getBlue()));

	// 6) Lista scrollable de controles de la categoria activa
	const float sbW = 14.f * s;
	GS.content_rect = irr::core::recti((int)rx0, (int)(Y0 + 70.f * s), (int)(rx1 - sbW), (int)(Y1 - 14.f * s));
	const float cTop = (float)GS.content_rect.UpperLeftCorner.Y;
	const float cBot = (float)GS.content_rect.LowerRightCorner.Y;
	const float cx0 = (float)GS.content_rect.UpperLeftCorner.X;
	const float cx1 = (float)GS.content_rect.LowerRightCorner.X;

	const auto rows = ConstruirFilasCategoria(GS.cat);
	const float rowGap = 6.f * s;
	float totalH = 0.f;
	for(const auto& r : rows)
		totalH += AlturaFilaSet(r, s) + rowGap;
	if(!rows.empty())
		totalH -= rowGap;

	GS.view_h = std::max(60.f, cBot - cTop);
	GS.max_scroll = std::max(0.f, totalH - GS.view_h);
	GS.scroll_obj = std::max(0.f, std::min(GS.scroll_obj, GS.max_scroll));
	if(GS.dragging_scroll)
		GS.scroll = GS.scroll_obj;
	else
		GS.scroll += (GS.scroll_obj - GS.scroll) * std::min(1.f, dt / 60.f);

	GS.hits.clear();
	const bool inList = !popupBloq && GS.content_rect.isPointInside(raton);
	float y = cTop - GS.scroll;

	auto DibujarChipReinicio = [&](float rightX, float midY) {
		const std::wstring tag = Tr(L"Restart", L"Reinicio");
		const float tw = (float)AnchoTexto(fBody, tag) + 12.f * s;
		const float h = 16.f * s;
		const float by0 = std::max(midY - h * 0.5f, cTop);
		const float by1 = std::min(midY + h * 0.5f, cBot);
		if(by1 > by0) {
			if(!PillSDF(rightX - tw, by0, rightX, by1, SColor(175, 76, 54, 18), SColor(195, 52, 36, 12), SColor(195, 242, 182, 72), 6.f * s, std::max(1.f, s), 0.25f, a))
				RectV(rightX - tw, by0, rightX, by1, SColor((irr::u32)(185 * a), 76, 54, 18), SColor((irr::u32)(200 * a), 52, 36, 12));
		}
		Texto(fBody, tag, irr::core::recti((int)(rightX - tw), (int)(midY - h * 0.5f), (int)rightX, (int)(midY + h * 0.5f)),
			  SColor((irr::u32)(245 * a), 252, 212, 114), true, &GS.content_rect);
		return tw + 8.f * s;
	};

	for(const auto& r : rows) {
		const float rh = AlturaFilaSet(r, s);
		const float ry1 = y + rh;
		if(ry1 >= cTop && y <= cBot) {
			const float cy0 = std::max(y, cTop);
			const float cy1 = std::min(ry1, cBot);
			const irr::core::recti visRow((int)cx0, (int)cy0, (int)cx1, (int)cy1);

			if(r.kind == RowKind::SECTION) {
				const float sy = y + rh * 0.56f;
				const int lw = AnchoTexto(fBody, r.label);
				Texto(fBody, r.label, irr::core::recti((int)(cx0 + 2.f * s), (int)(y + 4.f * s), (int)cx1, (int)ry1),
					  SColor((irr::u32)(238 * a), r.accent.getRed(), r.accent.getGreen(), r.accent.getBlue()), false, &GS.content_rect);
				if(sy >= cTop && sy <= cBot) {
					RectH(cx0 + lw + 10.f * s, sy, cx1 - 2.f * s, sy + 1.f,
						  SColor((irr::u32)(95 * a), r.accent.getRed(), r.accent.getGreen(), r.accent.getBlue()),
						  SColor(0, r.accent.getRed(), r.accent.getGreen(), r.accent.getBlue()));
				}
			} else if(r.kind == RowKind::TOGGLE_CHK || r.kind == RowKind::TOGGLE_BOOL) {
				const bool isOn = (r.kind == RowKind::TOGGLE_CHK) ? (r.chk && r.chk->isChecked()) : (r.boolPtr && *r.boolPtr);
				const void* key = (r.kind == RowKind::TOGGLE_CHK) ? (const void*)r.chk : (const void*)r.boolPtr;
				float& an = GS.toggle_anim[key];
				an = clamp01(an + (isOn ? dt / 110.f : -dt / 110.f));
				const float k = easeOutCubic(an);

				const bool hov = inList && r.enabled && visRow.isPointInside(raton);
				const float al = r.enabled ? 1.f : 0.44f;

				if(cy1 > cy0) {
					const SColor bgT = hov ? SColor(180, 32, 40, 60) : SColor(128, 19, 24, 38);
					const SColor bgB = hov ? SColor(200, 20, 26, 42) : SColor(152, 12, 16, 28);
					const SColor bdr = hov ? SColor(175, r.accent.getRed(), r.accent.getGreen(), r.accent.getBlue()) : SColor(65, 118, 136, 170);
					if(!PillSDF(cx0, cy0, cx1, cy1, bgT, bgB, bdr, 9.f * s, std::max(1.f, s), hov ? 0.42f : 0.20f, a))
						RectV(cx0, cy0, cx1, cy1, bgT, bgB);
				}

				const float swW = 38.f * s, swH = 20.f * s;
				const float swX1 = cx1 - 12.f * s, swX0 = swX1 - swW;
				const float midY = (y + ry1) * 0.5f;
				float textRight = swX0 - 12.f * s;
				if(r.needsRestart)
					textRight -= DibujarChipReinicio(textRight, midY);

				if(r.subtitle.empty()) {
					Texto(fTitle, TruncarSet(fTitle, r.label, (int)(textRight - cx0 - 14.f * s)),
						  irr::core::recti((int)(cx0 + 13.f * s), (int)y, (int)textRight, (int)ry1),
						  SColor((irr::u32)((hov ? 255 : 235) * a * al), 236, 242, 252), false, &GS.content_rect);
				} else {
					Texto(fTitle, TruncarSet(fTitle, r.label, (int)(textRight - cx0 - 14.f * s)),
						  irr::core::recti((int)(cx0 + 13.f * s), (int)(y + 6.f * s), (int)textRight, (int)(y + 25.f * s)),
						  SColor((irr::u32)((hov ? 255 : 238) * a * al), 238, 244, 255), false, &GS.content_rect);
					Texto(fBody, TruncarSet(fBody, r.subtitle, (int)(textRight - cx0 - 14.f * s)),
						  irr::core::recti((int)(cx0 + 13.f * s), (int)(y + 25.f * s), (int)textRight, (int)(ry1 - 4.f * s)),
						  SColor((irr::u32)(165 * a * al), 174, 188, 216), false, &GS.content_rect);
				}

				// Switch pill animado
				const float sy0 = std::max(midY - swH * 0.5f, cTop);
				const float sy1 = std::min(midY + swH * 0.5f, cBot);
				if(sy1 > sy0) {
					const SColor offT(155, 42, 48, 66);
					const SColor onT(245, r.accent.getRed(), r.accent.getGreen(), r.accent.getBlue());
					const SColor pillT = MezclaSet(offT, onT, k);
					const SColor pillB = Oscuro(pillT, 0.72f);
					const SColor pillBdr = MezclaSet(SColor(110, 128, 144, 178), SColor(250, 255, 244, 200), k);
					if(!PillSDF(swX0, sy0, swX1, sy1, pillT, pillB, pillBdr, swH * 0.5f, std::max(1.f, s), 0.40f, a * al))
						RectV(swX0, sy0, swX1, sy1, pillT, pillB);
					if(midY >= cTop + 4.f && midY <= cBot - 4.f) {
						const float kx = swX0 + swH * 0.5f + (swW - swH) * k;
						if(k > 0.1f)
							Brillo({ kx, midY }, swH * 1.15f, escala(r.accent, 0.30f * k * a * al));
						Icono(tDisco, kx, midY, swH * 0.76f, SColor((irr::u32)(255 * a * al), 252, 252, 255));
					}
				}

				if(r.enabled && visRow.getHeight() > 0) {
					HitControl h;
					h.rect = visRow;
					h.type = (r.kind == RowKind::TOGGLE_CHK) ? 0 : 1;
					h.chk = r.chk;
					h.boolPtr = r.boolPtr;
					GS.hits.push_back(h);
				}

			} else if(r.kind == RowKind::SLIDER_SCR || r.kind == RowKind::SLIDER_INT) {
				const int curVal = (r.kind == RowKind::SLIDER_SCR)
					? (r.scr ? r.scr->getPos() : 0)
					: (r.intPtr ? std::max(0, std::min(100, *r.intPtr)) : 0);
				const float frac = clamp01(curVal / 100.f);
				const float al = r.enabled ? 1.f : 0.42f;
				const bool hov = inList && r.enabled && visRow.isPointInside(raton);

				if(cy1 > cy0) {
					if(!PillSDF(cx0, cy0, cx1, cy1,
								hov ? SColor(168, 28, 35, 54) : SColor(128, 19, 24, 38),
								hov ? SColor(188, 18, 23, 38) : SColor(152, 12, 16, 28),
								hov ? SColor(160, r.accent.getRed(), r.accent.getGreen(), r.accent.getBlue()) : SColor(65, 118, 136, 170),
								9.f * s, std::max(1.f, s), 0.25f, a))
						RectV(cx0, cy0, cx1, cy1, SColor(135, 19, 24, 38), SColor(155, 12, 16, 28));
				}

				const float midY = (y + ry1) * 0.5f;
				const float pctW = 46.f * s;
				const float trW = 196.f * s;
				const float pctX0 = cx1 - 12.f * s - pctW;
				const float trX1 = pctX0 - 12.f * s;
				const float trX0 = trX1 - trW;

				if(r.subtitle.empty()) {
					Texto(fTitle, TruncarSet(fTitle, r.label, (int)(trX0 - cx0 - 20.f * s)),
						  irr::core::recti((int)(cx0 + 13.f * s), (int)y, (int)(trX0 - 10.f * s), (int)ry1),
						  SColor((irr::u32)(238 * a * al), 236, 242, 252), false, &GS.content_rect);
				} else {
					Texto(fTitle, TruncarSet(fTitle, r.label, (int)(trX0 - cx0 - 20.f * s)),
						  irr::core::recti((int)(cx0 + 13.f * s), (int)(y + 6.f * s), (int)(trX0 - 10.f * s), (int)(y + 26.f * s)),
						  SColor((irr::u32)(240 * a * al), 238, 244, 255), false, &GS.content_rect);
					Texto(fBody, TruncarSet(fBody, r.subtitle, (int)(trX0 - cx0 - 20.f * s)),
						  irr::core::recti((int)(cx0 + 13.f * s), (int)(y + 27.f * s), (int)(trX0 - 10.f * s), (int)(ry1 - 4.f * s)),
						  SColor((irr::u32)(165 * a * al), 174, 188, 216), false, &GS.content_rect);
				}

				// Pista + barra activa + perilla
				if(midY >= cTop + 3.f && midY <= cBot - 3.f) {
					const float knobX = trX0 + (trX1 - trX0) * frac;
					if(!PillSDF(trX0, midY - 3.f * s, trX1, midY + 3.f * s, SColor(155, 54, 64, 86), SColor(170, 36, 42, 60), SColor(75, 136, 154, 188), 3.f * s, 0.f, 0.f, a * al))
						RectV(trX0, midY - 2.5f * s, trX1, midY + 2.5f * s, SColor((irr::u32)(185 * a * al), 54, 64, 86), SColor((irr::u32)(185 * a * al), 36, 42, 60));
					if(knobX > trX0 + 2.f) {
						if(!PillSDF(trX0, midY - 3.f * s, knobX, midY + 3.f * s, r.accent, Oscuro(r.accent, 0.72f), SColor(0, 0, 0, 0), 3.f * s, 0.f, 0.45f, a * al))
							RectV(trX0, midY - 2.5f * s, knobX, midY + 2.5f * s, r.accent, Oscuro(r.accent, 0.72f));
					}
					if(r.enabled)
						Brillo({ knobX, midY }, 15.f * s, escala(r.accent, 0.36f * a));
					Icono(tDisco, knobX, midY, 13.f * s, SColor((irr::u32)(255 * a * al), 252, 248, 238));
				}

				// Chip numerico %
				const float py0 = std::max(midY - 10.f * s, cTop);
				const float py1 = std::min(midY + 10.f * s, cBot);
				if(py1 > py0) {
					if(!PillSDF(pctX0, py0, cx1 - 10.f * s, py1, SColor(145, 22, 28, 44), SColor(165, 14, 18, 30), SColor(90, r.accent.getRed(), r.accent.getGreen(), r.accent.getBlue()), 6.f * s, std::max(1.f, s), 0.25f, a * al))
						RectV(pctX0, py0, cx1 - 10.f * s, py1, SColor((irr::u32)(155 * a * al), 22, 28, 44), SColor((irr::u32)(175 * a * al), 14, 18, 30));
				}
				Texto(fBody, std::to_wstring(curVal) + L"%",
					  irr::core::recti((int)pctX0, (int)(midY - 10.f * s), (int)(cx1 - 10.f * s), (int)(midY + 10.f * s)),
					  SColor((irr::u32)(245 * a * al), 240, 244, 254), true, &GS.content_rect);

				if(r.enabled && visRow.getHeight() > 0) {
					HitControl h;
					h.rect = irr::core::recti((int)(trX0 - 8.f * s), (int)cy0, (int)(trX1 + 8.f * s), (int)cy1);
					h.track = irr::core::recti((int)trX0, (int)cy0, (int)trX1, (int)cy1);
					h.type = (r.kind == RowKind::SLIDER_SCR) ? 2 : 3;
					h.scr = r.scr;
					h.intPtr = r.intPtr;
					h.isMusic = r.isMusicSlider;
					GS.hits.push_back(h);
				}

			} else if(r.kind == RowKind::DROPDOWN) {
				const float midY = (y + ry1) * 0.5f;
				const bool hasBtn = (r.actionBtn != nullptr && !r.actionLabel.empty());
				const float btnW = hasBtn ? std::max(74.f * s, (float)AnchoTexto(fBody, r.actionLabel) + 22.f * s) : 0.f;
				const float ddW = hasBtn ? 186.f * s : 220.f * s;
				const float rightEdge = cx1 - 10.f * s;
				const float btnX0 = rightEdge - btnW;
				const float ddX1 = hasBtn ? (btnX0 - 8.f * s) : rightEdge;
				const float ddX0 = ddX1 - ddW;

				if(cy1 > cy0) {
					if(!PillSDF(cx0, cy0, cx1, cy1, SColor(128, 19, 24, 38), SColor(152, 12, 16, 28), SColor(65, 118, 136, 170), 9.f * s, std::max(1.f, s), 0.20f, a))
						RectV(cx0, cy0, cx1, cy1, SColor(135, 19, 24, 38), SColor(155, 12, 16, 28));
				}

				float textRight = ddX0 - 10.f * s;
				if(r.needsRestart)
					textRight -= DibujarChipReinicio(textRight, midY);

				if(r.subtitle.empty()) {
					Texto(fTitle, TruncarSet(fTitle, r.label, (int)(textRight - cx0 - 14.f * s)),
						  irr::core::recti((int)(cx0 + 13.f * s), (int)y, (int)textRight, (int)ry1),
						  SColor((irr::u32)(238 * a), 236, 242, 252), false, &GS.content_rect);
				} else {
					Texto(fTitle, TruncarSet(fTitle, r.label, (int)(textRight - cx0 - 14.f * s)),
						  irr::core::recti((int)(cx0 + 13.f * s), (int)(y + 6.f * s), (int)textRight, (int)(y + 25.f * s)),
						  SColor((irr::u32)(238 * a), 236, 242, 252), false, &GS.content_rect);
					Texto(fBody, TruncarSet(fBody, r.subtitle, (int)(textRight - cx0 - 14.f * s)),
						  irr::core::recti((int)(cx0 + 13.f * s), (int)(y + 25.f * s), (int)textRight, (int)(ry1 - 4.f * s)),
						  SColor((irr::u32)(165 * a), 166, 178, 202), false, &GS.content_rect);
				}

				const float py0 = std::max(y + 6.f * s, cTop);
				const float py1 = std::min(ry1 - 6.f * s, cBot);
				const irr::core::recti ddVis((int)ddX0, (int)py0, (int)ddX1, (int)py1);
				const bool ddOpen = (GS.open_cb == r.cb);
				const bool ddHov = inList && ddVis.isPointInside(raton);
				if(py1 > py0) {
					if(!PillSDF(ddX0, py0, ddX1, py1,
								(ddOpen || ddHov) ? SColor(200, 32, 40, 62) : SColor(165, 22, 28, 44),
								(ddOpen || ddHov) ? SColor(218, 20, 26, 44) : SColor(185, 14, 18, 30),
								(ddOpen || ddHov) ? SColor(235, r.accent.getRed(), r.accent.getGreen(), r.accent.getBlue()) : SColor(105, 136, 156, 190),
								7.f * s, std::max(1.f, s), ddOpen ? 0.50f : 0.30f, a))
						RectV(ddX0, py0, ddX1, py1, SColor(175, 22, 28, 44), SColor(195, 14, 18, 30));
				}
				const irr::s32 sel = r.cb ? r.cb->getSelected() : -1;
				const wchar_t* curTxt = (r.cb && sel >= 0) ? r.cb->getItem((irr::u32)sel) : L"-";
				const std::wstring fitCur = TruncarSet(fBody, curTxt ? std::wstring(curTxt) : L"-", (int)(ddW - 28.f * s));
				Texto(fBody, fitCur, irr::core::recti((int)(ddX0 + 10.f * s), (int)(y + 6.f * s), (int)(ddX1 - 20.f * s), (int)(ry1 - 6.f * s)),
					  SColor((irr::u32)(245 * a), 238, 244, 255), false, &GS.content_rect);
				Texto(fBody, ddOpen ? L"▴" : L"▾", irr::core::recti((int)(ddX1 - 20.f * s), (int)(y + 6.f * s), (int)(ddX1 - 5.f * s), (int)(ry1 - 6.f * s)),
					  SColor((irr::u32)(220 * a), r.accent.getRed(), r.accent.getGreen(), r.accent.getBlue()), true, &GS.content_rect);

				if(ddVis.getHeight() > 0) {
					HitControl h;
					h.rect = ddVis;
					h.type = 4;
					h.cb = r.cb;
					h.track = irr::core::recti((int)ddX0, (int)(y + 6.f * s), (int)ddX1, (int)(ry1 - 6.f * s));
					GS.hits.push_back(h);
				}

				if(hasBtn) {
					const irr::core::recti btnVis((int)btnX0, (int)py0, (int)rightEdge, (int)py1);
					const bool bHov = inList && btnVis.isPointInside(raton);
					const bool accentHighlight = (r.actionBtn == g->gSettings.btnReloadSkin && g->should_reload_skin);
					if(py1 > py0) {
						const SColor top = accentHighlight
							? (bHov ? SColor(250, 248, 208, 98) : SColor(235, 228, 182, 72))
							: (bHov ? SColor(200, 46, 56, 82) : SColor(150, 28, 36, 54));
						const SColor bot = accentHighlight
							? (bHov ? SColor(255, 212, 162, 48) : SColor(245, 180, 132, 36))
							: (bHov ? SColor(215, 30, 38, 58) : SColor(170, 18, 24, 38));
						const SColor bdr = accentHighlight ? SColor(255, 255, 234, 162) : (bHov ? SColor(215, r.accent.getRed(), r.accent.getGreen(), r.accent.getBlue()) : SColor(100, 136, 156, 190));
						if(!PillSDF(btnX0, py0, rightEdge, py1, top, bot, bdr, 7.f * s, std::max(1.f, s), 0.42f, a))
							RectV(btnX0, py0, rightEdge, py1, top, bot);
					}
					Texto(fBody, r.actionLabel, irr::core::recti((int)btnX0, (int)(y + 6.f * s), (int)rightEdge, (int)(ry1 - 6.f * s)),
						  accentHighlight ? SColor((irr::u32)(255 * a), 22, 17, 8) : SColor((irr::u32)((bHov ? 255 : 225) * a), 232, 238, 250), true, &GS.content_rect);
					if(btnVis.getHeight() > 0) {
						HitControl hb;
						hb.rect = btnVis;
						hb.type = 5;
						hb.btn = r.actionBtn;
						GS.hits.push_back(hb);
					}
				}

			} else if(r.kind == RowKind::NUMBER_STEP) {
				const float midY = (y + ry1) * 0.5f;
				const bool hasBtn = (r.actionBtn != nullptr && !r.actionLabel.empty());
				const float btnW = hasBtn ? std::max(96.f * s, (float)AnchoTexto(fBody, r.actionLabel) + 20.f * s) : 0.f;
				const float rightEdge = cx1 - 10.f * s;
				const float btnX0 = rightEdge - btnW;
				const float stepX1 = hasBtn ? (btnX0 - 8.f * s) : rightEdge;
				const float sbBtnW = 24.f * s;
				const float valW = 58.f * s;
				const float stepX0 = stepX1 - sbBtnW * 2.f - valW - 8.f * s;

				if(cy1 > cy0) {
					if(!PillSDF(cx0, cy0, cx1, cy1, SColor(128, 19, 24, 38), SColor(152, 12, 16, 28), SColor(65, 118, 136, 170), 9.f * s, std::max(1.f, s), 0.20f, a))
						RectV(cx0, cy0, cx1, cy1, SColor(135, 19, 24, 38), SColor(155, 12, 16, 28));
				}

				float textRight = stepX0 - 10.f * s;
				if(r.needsRestart)
					textRight -= DibujarChipReinicio(textRight, midY);

				Texto(fTitle, TruncarSet(fTitle, r.label, (int)(textRight - cx0 - 14.f * s)),
					  irr::core::recti((int)(cx0 + 13.f * s), (int)y, (int)textRight, (int)ry1),
					  SColor((irr::u32)(238 * a), 236, 242, 252), false, &GS.content_rect);

				const float py0 = std::max(y + 6.f * s, cTop);
				const float py1 = std::min(ry1 - 6.f * s, cBot);
				const irr::core::recti minusR((int)stepX0, (int)py0, (int)(stepX0 + sbBtnW), (int)py1);
				const irr::core::recti valR((int)(stepX0 + sbBtnW + 4.f * s), (int)py0, (int)(stepX0 + sbBtnW + 4.f * s + valW), (int)py1);
				const irr::core::recti plusR((int)(stepX1 - sbBtnW), (int)py0, (int)stepX1, (int)py1);

				const bool hMin = inList && minusR.isPointInside(raton);
				const bool hPlu = inList && plusR.isPointInside(raton);
				const bool editing = (GS.edit_eb == r.eb);
				const bool hVal = inList && valR.isPointInside(raton);

				if(py1 > py0) {
					auto DrawStepBtn = [&](const irr::core::recti& br, const wchar_t* sym, bool hov) {
						if(!PillSDF((float)br.UpperLeftCorner.X, (float)br.UpperLeftCorner.Y, (float)br.LowerRightCorner.X, (float)br.LowerRightCorner.Y,
									hov ? SColor(195, 48, 58, 84) : SColor(150, 26, 33, 50),
									hov ? SColor(210, 30, 38, 58) : SColor(170, 16, 21, 34),
									hov ? SColor(225, r.accent.getRed(), r.accent.getGreen(), r.accent.getBlue()) : SColor(95, 134, 152, 186),
									6.f * s, std::max(1.f, s), 0.30f, a))
							RectV((float)br.UpperLeftCorner.X, (float)br.UpperLeftCorner.Y, (float)br.LowerRightCorner.X, (float)br.LowerRightCorner.Y, SColor(160, 26, 33, 50), SColor(180, 16, 21, 34));
						Texto(fTitle, sym, br, SColor((irr::u32)((hov ? 255 : 225) * a), 240, 244, 255), true, &GS.content_rect);
					};
					DrawStepBtn(minusR, L"−", hMin);
					DrawStepBtn(plusR, L"+", hPlu);

					if(!PillSDF((float)valR.UpperLeftCorner.X, (float)valR.UpperLeftCorner.Y, (float)valR.LowerRightCorner.X, (float)valR.LowerRightCorner.Y,
								editing ? SColor(220, 24, 30, 50) : SColor(160, 18, 23, 38),
								editing ? SColor(235, 15, 20, 34) : SColor(180, 11, 15, 26),
								editing ? SColor(245, 246, 206, 86) : (hVal ? SColor(185, r.accent.getRed(), r.accent.getGreen(), r.accent.getBlue()) : SColor(95, 134, 152, 186)),
								6.f * s, std::max(1.f, s), editing ? 0.50f : 0.25f, a))
						RectV((float)valR.UpperLeftCorner.X, (float)valR.UpperLeftCorner.Y, (float)valR.LowerRightCorner.X, (float)valR.LowerRightCorner.Y, SColor(170, 18, 23, 38), SColor(190, 11, 15, 26));
				}

				const std::wstring disp = editing
					? (GS.edit_buf + (std::fmod(GS.caret_t, 1.f) < 0.55f ? L"|" : L""))
					: (std::to_wstring(LeerNumeroEditBox(r.eb, r.minVal)) + r.unitSuffix);
				Texto(fBody, disp, irr::core::recti(valR.UpperLeftCorner.X, (int)(y + 6.f * s), valR.LowerRightCorner.X, (int)(ry1 - 6.f * s)),
					  editing ? SColor((irr::u32)(255 * a), 255, 236, 150) : SColor((irr::u32)(245 * a), 238, 244, 255), true, &GS.content_rect);

				if(py1 > py0) {
					HitControl hm; hm.rect = minusR; hm.type = 6; hm.eb = r.eb; hm.minVal = r.minVal; hm.maxVal = r.maxVal; hm.stepVal = r.stepVal; hm.msaaSteps = r.msaaSteps; GS.hits.push_back(hm);
					HitControl hp; hp.rect = plusR;  hp.type = 7; hp.eb = r.eb; hp.minVal = r.minVal; hp.maxVal = r.maxVal; hp.stepVal = r.stepVal; hp.msaaSteps = r.msaaSteps; GS.hits.push_back(hp);
					HitControl hv; hv.rect = valR;   hv.type = 8; hv.eb = r.eb; hv.minVal = r.minVal; hv.maxVal = r.maxVal; GS.hits.push_back(hv);
				}

				if(hasBtn) {
					const irr::core::recti btnVis((int)btnX0, (int)py0, (int)rightEdge, (int)py1);
					const bool bHov = inList && btnVis.isPointInside(raton);
					if(py1 > py0) {
						if(!PillSDF(btnX0, py0, rightEdge, py1,
									bHov ? SColor(245, 244, 200, 88) : SColor(195, 42, 50, 74),
									bHov ? SColor(250, 206, 156, 44) : SColor(210, 26, 32, 50),
									bHov ? SColor(255, 255, 234, 162) : SColor(145, 232, 188, 78), 7.f * s, std::max(1.f, s), 0.40f, a))
							RectV(btnX0, py0, rightEdge, py1, SColor(195, 42, 50, 74), SColor(210, 26, 32, 50));
					}
					Texto(fBody, r.actionLabel, irr::core::recti((int)btnX0, (int)(y + 6.f * s), (int)rightEdge, (int)(ry1 - 6.f * s)),
						  bHov ? SColor((irr::u32)(255 * a), 22, 17, 8) : SColor((irr::u32)(242 * a), 248, 224, 146), true, &GS.content_rect);
					if(btnVis.getHeight() > 0) {
						HitControl hb; hb.rect = btnVis; hb.type = 5; hb.btn = r.actionBtn; GS.hits.push_back(hb);
					}
				}

			} else if(r.kind == RowKind::FPS_CAP) {
				if(cy1 > cy0) {
					if(!PillSDF(cx0, cy0, cx1, cy1, SColor(128, 19, 24, 38), SColor(152, 12, 16, 28), SColor(65, 118, 136, 170), 9.f * s, std::max(1.f, s), 0.22f, a))
						RectV(cx0, cy0, cx1, cy1, SColor(135, 19, 24, 38), SColor(155, 12, 16, 28));
				}

				const int curFPS = LeerNumeroEditBox(r.eb, gGameConfig->maxFPS);
				const float topY0 = y + 6.f * s, topY1 = y + 32.f * s;
				const float rightEdge = cx1 - 10.f * s;
				const float applyW = 68.f * s;
				const float inputW = 62.f * s;
				const float applyX0 = rightEdge - applyW;
				const float inX1 = applyX0 - 6.f * s;
				const float inX0 = inX1 - inputW;

				Texto(fTitle, r.label, irr::core::recti((int)(cx0 + 13.f * s), (int)topY0, (int)(inX0 - 8.f * s), (int)topY1),
					  SColor((irr::u32)(240 * a), 238, 244, 255), false, &GS.content_rect);

				const float iy0 = std::max(topY0, cTop), iy1 = std::min(topY1, cBot);
				const irr::core::recti inVis((int)inX0, (int)iy0, (int)inX1, (int)iy1);
				const irr::core::recti apVis((int)applyX0, (int)iy0, (int)rightEdge, (int)iy1);
				const bool editing = (GS.edit_eb == r.eb);
				const bool hIn = inList && inVis.isPointInside(raton);
				const bool hAp = inList && apVis.isPointInside(raton);

				if(iy1 > iy0) {
					if(!PillSDF(inX0, iy0, inX1, iy1, editing ? SColor(220, 24, 30, 50) : SColor(160, 18, 23, 38),
								editing ? SColor(235, 15, 20, 34) : SColor(180, 11, 15, 26),
								editing ? SColor(245, 246, 206, 86) : (hIn ? SColor(185, r.accent.getRed(), r.accent.getGreen(), r.accent.getBlue()) : SColor(95, 134, 152, 186)),
								6.f * s, std::max(1.f, s), 0.30f, a))
						RectV(inX0, iy0, inX1, iy1, SColor(170, 18, 23, 38), SColor(190, 11, 15, 26));
					if(!PillSDF(applyX0, iy0, rightEdge, iy1,
								hAp ? SColor(240, 84, 214, 156) : SColor(165, 26, 56, 46),
								hAp ? SColor(248, 52, 168, 118) : SColor(185, 16, 38, 32),
								SColor(215, 84, 214, 156), 6.f * s, std::max(1.f, s), 0.35f, a))
						RectV(applyX0, iy0, rightEdge, iy1, SColor(175, 26, 56, 46), SColor(195, 16, 38, 32));
				}
				const std::wstring disp = editing
					? (GS.edit_buf + (std::fmod(GS.caret_t, 1.f) < 0.55f ? L"|" : L""))
					: (curFPS < 0 ? std::wstring(L"∞ (-1)") : std::to_wstring(curFPS));
				Texto(fBody, disp, irr::core::recti((int)inX0, (int)topY0, (int)inX1, (int)topY1),
					  editing ? SColor((irr::u32)(255 * a), 255, 236, 150) : SColor((irr::u32)(245 * a), 238, 244, 255), true, &GS.content_rect);
				Texto(fBody, Tr(L"Apply", L"Aplicar"), irr::core::recti((int)applyX0, (int)topY0, (int)rightEdge, (int)topY1),
					  hAp ? SColor((irr::u32)(255 * a), 14, 26, 20) : SColor((irr::u32)(242 * a), 168, 246, 208), true, &GS.content_rect);

				if(iy1 > iy0) {
					HitControl hi; hi.rect = inVis; hi.type = 8; hi.eb = r.eb; hi.minVal = -1; hi.maxVal = 500; GS.hits.push_back(hi);
					HitControl ha; ha.rect = apVis; ha.type = 5; ha.btn = r.actionBtn; GS.hits.push_back(ha);
				}

				// Fila inferior: presets rapidos de FPS
				const float botY0 = y + 38.f * s, botY1 = ry1 - 6.f * s;
				const float py0 = std::max(botY0, cTop), py1 = std::min(botY1, cBot);
				Texto(fBody, Tr(L"Presets:", L"Rápido:"), irr::core::recti((int)(cx0 + 13.f * s), (int)botY0, (int)(cx0 + 76.f * s), (int)botY1),
					  SColor((irr::u32)(165 * a), 174, 188, 216), false, &GS.content_rect);
				static const int presets[4] = { 60, 120, 144, -1 };
				const wchar_t* pLabels[4] = { L"60 FPS", L"120 FPS", L"144 FPS", Tr(L"Unlimited", L"Ilimitado") };
				float px = cx0 + 78.f * s;
				for(int pi = 0; pi < 4; ++pi) {
					const float pw = (pi == 3 ? 78.f : 62.f) * s;
					const irr::core::recti pVis((int)px, (int)py0, (int)(px + pw), (int)py1);
					const bool act = (curFPS == presets[pi]);
					const bool hP = inList && pVis.isPointInside(raton);
					if(py1 > py0) {
						const SColor top = act ? SColor(225, 42, 118, 86) : (hP ? SColor(175, 38, 48, 68) : SColor(125, 22, 28, 42));
						const SColor bot = act ? SColor(238, 26, 84, 60) : (hP ? SColor(190, 24, 32, 48) : SColor(145, 14, 18, 30));
						const SColor bdr = act ? SColor(235, 84, 214, 156) : (hP ? SColor(175, 84, 214, 156) : SColor(75, 126, 144, 178));
						if(!PillSDF(px, py0, px + pw, py1, top, bot, bdr, 6.f * s, std::max(1.f, s), act ? 0.45f : 0.20f, a))
							RectV(px, py0, px + pw, py1, top, bot);
					}
					Texto(fBody, pLabels[pi], irr::core::recti((int)px, (int)botY0, (int)(px + pw), (int)botY1),
						  act ? SColor((irr::u32)(255 * a), 220, 255, 236) : SColor((irr::u32)((hP ? 250 : 195) * a), 208, 220, 238), true, &GS.content_rect);
					if(py1 > py0) {
						HitControl hp; hp.rect = pVis; hp.type = 9; hp.eb = r.eb; hp.btn = r.actionBtn; hp.presetVal = presets[pi]; GS.hits.push_back(hp);
					}
					px += pw + 6.f * s;
				}

			} else if(r.kind == RowKind::ACTION_BTN) {
				const float py0 = std::max(y + 6.f * s, cTop);
				const float py1 = std::min(ry1 - 6.f * s, cBot);
				const irr::core::recti bVis((int)cx0, (int)py0, (int)cx1, (int)py1);
				const bool hov = inList && bVis.isPointInside(raton);
				if(py1 > py0) {
					if(!PillSDF(cx0, py0, cx1, py1,
								hov ? SColor(195, 58, 48, 26) : SColor(125, 28, 26, 22),
								hov ? SColor(215, 38, 30, 16) : SColor(145, 18, 17, 15),
								hov ? SColor(235, 244, 200, 82) : SColor(120, 212, 172, 72), 9.f * s, std::max(1.f, s), 0.35f, a))
						RectV(cx0, py0, cx1, py1, SColor(140, 28, 26, 22), SColor(160, 18, 17, 15));
				}
				Texto(fTitle, r.label, irr::core::recti((int)(cx0 + 14.f * s), (int)(y + 8.f * s), (int)(cx1 - 14.f * s), (int)(y + 28.f * s)),
					  SColor((irr::u32)((hov ? 255 : 235) * a), 252, 224, 134), true, &GS.content_rect);
				Texto(fBody, r.subtitle, irr::core::recti((int)(cx0 + 14.f * s), (int)(y + 27.f * s), (int)(cx1 - 14.f * s), (int)(ry1 - 7.f * s)),
					  SColor((irr::u32)(165 * a), 192, 198, 218), true, &GS.content_rect);
				if(py1 > py0) {
					HitControl hr; hr.rect = bVis; hr.type = 10; GS.hits.push_back(hr);
				}
			}
		}
		y += rh + rowGap;
	}

	// 7) Scrollbar arrastrable del area de contenido
	if(GS.max_scroll > 0.5f) {
		const float sx = rx1 - 5.f * s;
		const float padSB = std::max(5.f, 6.f * s);
		GS.scroll_track = irr::core::recti((int)(sx - padSB), (int)cTop, (int)(sx + padSB), (int)cBot);
		const bool sbHov = !popupBloq && (GS.dragging_scroll || GS.scroll_track.isPointInside(raton));
		const float hw = sbHov ? std::max(2.4f, 2.4f * s) : std::max(1.5f, 1.5f * s);
		const float th = cBot - cTop;
		const float thumbH = std::max(28.f * s, th * (GS.view_h / std::max(1.f, totalH)));
		const float thumbY = cTop + (th - thumbH) * (GS.scroll / GS.max_scroll);
		RectV(sx - hw, cTop, sx + hw, cBot, SColor((irr::u32)((sbHov ? 92 : 55) * a), 185, 198, 220), SColor((irr::u32)((sbHov ? 92 : 55) * a), 185, 198, 220));
		RectV(sx - hw, thumbY, sx + hw, thumbY + thumbH,
			  SColor((irr::u32)(242 * a), curAcc.getRed(), curAcc.getGreen(), curAcc.getBlue()),
			  SColor((irr::u32)(242 * a), (irr::u32)(curAcc.getRed() * 0.72f), (irr::u32)(curAcc.getGreen() * 0.72f), (irr::u32)(curAcc.getBlue() * 0.72f)));
	} else {
		GS.scroll_track = irr::core::recti();
		GS.dragging_scroll = false;
	}

	// 8) Popup flotante de dropdown encima de todo el modal
	if(GS.open_cb)
		DibujarDropdownPopup(fBody, s, a, raton);
}

bool SettingsEvent(const irr::SEvent& ev) {
	if(!VentanaSettingsActiva())
		return false;
	auto g = mainGame;
	if(!g)
		return false;

	// Dejar pasar eventos GUI sinteticos (SetCheckbox, ClickButton, TriggerEvent) hacia EDOPro
	if(ev.EventType != irr::EET_MOUSE_INPUT_EVENT && ev.EventType != irr::EET_KEY_INPUT_EVENT)
		return false;

	// ---- 1) Teclado ----
	if(ev.EventType == irr::EET_KEY_INPUT_EVENT) {
		if(!ev.KeyInput.PressedDown)
			return true;
		const auto k = ev.KeyInput.Key;
		if(GS.edit_eb) {
			GS.caret_t = 0.f;
			if(k == irr::KEY_ESCAPE) {
				GS.edit_eb = nullptr;
				return true;
			}
			if(k == irr::KEY_RETURN) {
				ConfirmarEdicionNumerica();
				return true;
			}
			if(k == irr::KEY_BACK) {
				if(!GS.edit_buf.empty())
					GS.edit_buf.pop_back();
				return true;
			}
			const wchar_t ch = ev.KeyInput.Char;
			if(ch >= L'0' && ch <= L'9' && GS.edit_buf.size() < 5) {
				GS.edit_buf.push_back(ch);
				return true;
			}
			if(GS.edit_allow_neg && ch == L'-' && GS.edit_buf.empty()) {
				GS.edit_buf.push_back(L'-');
				return true;
			}
			return true;
		}
		if(k == irr::KEY_ESCAPE) {
			if(GS.open_cb) {
				GS.open_cb = nullptr;
				return true;
			}
			SonidoMomento("boton_raton");
			CerrarModalSettings();
			return true;
		}
		return true;
	}

	// ---- 2) Raton ----
	const auto sz = g->driver->getScreenSize();
	const float s = (float)sz.Height / 640.f;
	const irr::core::vector2di p(ev.MouseInput.X, ev.MouseInput.Y);

	// Arrastre activo de slider
	if(GS.dragging_slider) {
		if(ev.MouseInput.Event == irr::EMIE_LMOUSE_LEFT_UP || !ev.MouseInput.isLeftPressed()) {
			GS.dragging_slider = false;
			GS.drag_scr = nullptr;
			GS.drag_int = nullptr;
			return true;
		}
		if(ev.MouseInput.Event == irr::EMIE_MOUSE_MOVED)
			AplicarSliderDesdeX(p.X);
		return true;
	}

	// Arrastre activo de scrollbar del dropdown
	auto DragPopSB = [&](int my) {
		if(GS.pop_max_scroll <= 0.f) return;
		const float sy0 = (float)GS.pop_scroll_track.UpperLeftCorner.Y;
		const float th = std::max(1.f, (float)GS.pop_scroll_track.getHeight());
		const float view = th;
		const float thumbH = std::max(20.f * s, th * (view / std::max(1.f, view + GS.pop_max_scroll)));
		const float usable = std::max(1.f, th - thumbH);
		const float frac = clamp01(((float)my - sy0 - thumbH * 0.5f) / usable);
		GS.pop_scroll = GS.pop_scroll_obj = frac * GS.pop_max_scroll;
	};
	if(GS.pop_dragging_scroll) {
		if(ev.MouseInput.Event == irr::EMIE_LMOUSE_LEFT_UP || !ev.MouseInput.isLeftPressed()) {
			GS.pop_dragging_scroll = false;
			return true;
		}
		if(ev.MouseInput.Event == irr::EMIE_MOUSE_MOVED)
			DragPopSB(p.Y);
		return true;
	}

	// Arrastre activo de scrollbar principal
	auto DragMainSB = [&](int my) {
		if(GS.max_scroll <= 0.f) return;
		const float sy0 = (float)GS.scroll_track.UpperLeftCorner.Y;
		const float th = std::max(1.f, (float)GS.scroll_track.getHeight());
		const float thumbH = std::max(28.f * s, th * (GS.view_h / std::max(1.f, GS.view_h + GS.max_scroll)));
		const float usable = std::max(1.f, th - thumbH);
		const float frac = clamp01(((float)my - sy0 - thumbH * 0.5f) / usable);
		GS.scroll = GS.scroll_obj = frac * GS.max_scroll;
	};
	if(GS.dragging_scroll) {
		if(ev.MouseInput.Event == irr::EMIE_LMOUSE_LEFT_UP || !ev.MouseInput.isLeftPressed()) {
			GS.dragging_scroll = false;
			return true;
		}
		if(ev.MouseInput.Event == irr::EMIE_MOUSE_MOVED)
			DragMainSB(p.Y);
		return true;
	}

	// Interaccion con dropdown abierto
	if(GS.open_cb) {
		if(ev.MouseInput.Event == irr::EMIE_MOUSE_WHEEL) {
			if(GS.pop_rect.isPointInside(p) && GS.pop_max_scroll > 0.f) {
				const float d = std::max(-2.5f, std::min(2.5f, ev.MouseInput.Wheel));
				GS.pop_scroll_obj = std::max(0.f, std::min(GS.pop_scroll_obj - d * 36.f * s, GS.pop_max_scroll));
			}
			return true;
		}
		if(ev.MouseInput.Event == irr::EMIE_LMOUSE_PRESSED_DOWN) {
			if(!GS.pop_rect.isPointInside(p)) {
				GS.open_cb = nullptr;
				return true;
			}
			if(GS.pop_max_scroll > 0.f && GS.pop_scroll_track.isPointInside(p)) {
				GS.pop_dragging_scroll = true;
				DragPopSB(p.Y);
				return true;
			}
			const float rowH = 26.f * s;
			const float relY = (float)(p.Y - GS.pop_rect.UpperLeftCorner.Y) - 5.f * s + GS.pop_scroll;
			const int idx = (int)std::floor(relY / rowH);
			if(idx >= 0 && idx < (int)GS.open_cb->getItemCount()) {
				SonidoMomento("boton_raton");
				SeleccionarCombo(GS.open_cb, idx);
			}
			GS.open_cb = nullptr;
			return true;
		}
		return true;
	}

	// Rueda del raton sobre la lista (o sobre sliders para ajuste fino)
	if(ev.MouseInput.Event == irr::EMIE_MOUSE_WHEEL) {
		if(GS.content_rect.isPointInside(p) && GS.max_scroll > 0.f) {
			const float d = std::max(-2.5f, std::min(2.5f, ev.MouseInput.Wheel));
			GS.scroll_obj = std::max(0.f, std::min(GS.scroll_obj - d * 46.f * s, GS.max_scroll));
		}
		return true;
	}

	if(ev.MouseInput.Event == irr::EMIE_RMOUSE_LEFT_UP) {
		if(!GS.modal_rect.isPointInside(p)) {
			CerrarModalSettings();
		}
		return true;
	}

	if(ev.MouseInput.Event == irr::EMIE_LMOUSE_PRESSED_DOWN) {
		// Si estabamos editando un campo numerico y hacemos clic fuera de el, confirmar
		if(GS.edit_eb) {
			bool enMismo = false;
			for(const auto& h : GS.hits) {
				if(h.type == 8 && h.eb == GS.edit_eb && h.rect.isPointInside(p)) {
					enMismo = true;
					break;
				}
			}
			if(!enMismo)
				ConfirmarEdicionNumerica();
		}

		// Clic fuera del modal cierra guardando
		if(!GS.modal_rect.isPointInside(p)) {
			if(!SonidoUltra("ui_cancel", 60.f)) SonidoMomento("boton_raton");
			CerrarModalSettings();
			return true;
		}
		if(GS.close_rect.isPointInside(p) || GS.save_close_rect.isPointInside(p)) {
			if(!SonidoUltra("ui_cancel", 60.f)) SonidoMomento("boton_raton");
			CerrarModalSettings();
			return true;
		}
		// Cambio de categoria en la barra lateral
		for(int i = 0; i < (int)SettingsCat::COUNT; ++i) {
			if(GS.cat_rects[i].isPointInside(p)) {
				if(GS.cat != (SettingsCat)i) {
					if(!SonidoUltra("action_select", 45.f)) SonidoMomento("boton_raton");
					GS.cat = (SettingsCat)i;
					GS.scroll = GS.scroll_obj = 0.f;
				}
				return true;
			}
		}
		// Scrollbar principal
		if(GS.max_scroll > 0.f && GS.scroll_track.isPointInside(p)) {
			GS.dragging_scroll = true;
			DragMainSB(p.Y);
			return true;
		}
		// Controles dentro del contenido
		for(const auto& h : GS.hits) {
			if(!h.rect.isPointInside(p))
				continue;
			if(h.type == 0 || h.type == 1) {
				if(!SonidoUltra("ui_toggle", 45.f)) SonidoMomento("boton_raton");
			} else {
				if(!SonidoUltra("action_select", 45.f)) SonidoMomento("boton_raton");
			}
			switch(h.type) {
			case 0: // TOGGLE_CHK
				if(h.chk && h.chk->isEnabled()) {
					if(h.chk->getID() != -1)
						GUIUtils::SetCheckbox(g->device, h.chk, !h.chk->isChecked());
					else
						h.chk->setChecked(!h.chk->isChecked());
				}
				break;
			case 1: // TOGGLE_BOOL (Ultra)
				if(h.boolPtr)
					*h.boolPtr = !(*h.boolPtr);
				break;
			case 2: // SLIDER_SCR
				if(h.scr) {
					GS.dragging_slider = true;
					GS.drag_scr = h.scr;
					GS.drag_int = nullptr;
					GS.drag_music = h.isMusic;
					GS.drag_track = h.track;
					AplicarSliderDesdeX(p.X);
				}
				break;
			case 3: // SLIDER_INT (Ultra)
				if(h.intPtr) {
					GS.dragging_slider = true;
					GS.drag_scr = nullptr;
					GS.drag_int = h.intPtr;
					GS.drag_music = false;
					GS.drag_track = h.track;
					AplicarSliderDesdeX(p.X);
				}
				break;
			case 4: // DROPDOWN
				if(h.cb) {
					GS.open_cb = h.cb;
					GS.open_cb_anchor = h.track;
					GS.pop_scroll = GS.pop_scroll_obj = 0.f;
				}
				break;
			case 5: // ACTION BUTTON
				if(h.btn)
					EjecutarBotonSettings(h.btn);
				break;
			case 6: // STEP MINUS
			case 7: // STEP PLUS
				if(h.eb) {
					const int cur = LeerNumeroEditBox(h.eb, h.minVal);
					const int dir = (h.type == 7) ? 1 : -1;
					const int next = h.msaaSteps
						? SiguientePasoMSAA(cur, dir)
						: std::max(h.minVal, std::min(h.maxVal, cur + dir * h.stepVal));
					h.eb->setText(std::to_wstring(next).c_str());
				}
				break;
			case 8: // DIRECT NUMERIC EDIT
				if(h.eb) {
					GS.edit_eb = h.eb;
					GS.edit_buf = h.eb->getText() ? std::wstring(h.eb->getText()) : L"";
					GS.edit_allow_neg = (h.minVal < 0);
					GS.edit_min = h.minVal;
					GS.edit_max = h.maxVal;
					GS.caret_t = 0.f;
				}
				break;
			case 9: // FPS PRESET
				if(h.eb && h.btn) {
					h.eb->setText(std::to_wstring(h.presetVal).c_str());
					EjecutarBotonSettings(h.btn);
				}
				break;
			case 10: // RESET ULTRA DEFAULTS
				if(gGameConfig) {
					gGameConfig->ultra_bloom = true;
					gGameConfig->ultra_bloom_intensity = 42;
					gGameConfig->ultra_card_3d = true;
					gGameConfig->ultra_foil_intensity = 100;
					gGameConfig->ultra_glass_blur = true;
					gGameConfig->ultra_card_keywords = true;
					gGameConfig->ultra_duel_vfx = true;
					gGameConfig->ultra_ui_sfx = true;
				}
				break;
			}
			return true;
		}
		return true;
	}

	// Absorber el resto de eventos de raton para que nada debajo reaccione
	return true;
}

} // namespace fino
} // namespace ygo

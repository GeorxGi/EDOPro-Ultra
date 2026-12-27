#include "../fino_internal.h"
#include "file_stream.h"
#if EDOPRO_MACOS
#include "osx_menu.h"
#elif defined(_WIN32)
#include <commdlg.h>
#ifdef _MSC_VER
#pragma comment(lib, "comdlg32.lib")
#endif
#endif

namespace ygo {
namespace fino {

// fino_deck.cpp: Editor de Mazos 100% personalizado, minimalista, bilingue (EN/ES) estilo Master Duel.
// Oculta las cajas grises legacy de Irrlicht y renderiza 3 columnas limpias + dialogo moderno de filtros.
namespace {

enum DeckPopup {
	DP_NONE = 0,
	DP_DECKS,
	DP_BANLIST,
	DP_MORE,
	DP_SAVE_AS,
	DP_RENAME,
	DP_ADV_FILTER
};

// Tr(en, es) y EsEspanol() definidos en fino_fx.cpp para toda la capa Fino/Ultra.

struct DeckBtn {
	irr::core::recti rect;
	std::wstring label;
	int kind;       // 0=top_action, 1=cat, 2=sub, 3=inspector_add, 4=search_action
	uint32_t id;
	SColor accent;
	bool primary;
	bool active;
};

struct AdvFilterChip {
	irr::core::recti rect;
	std::wstring label;
	int kind;       // 0=cat, 1=sub, 2=attr, 3=level, 4=limit, 5=action(reset/done/effects/marks/anime)
	uint32_t val;
	SColor accent;
	bool primary;
	bool active;
};

struct DeckCanvasUI {
	bool activo = false;
	bool orig_guardados = false;
	irr::core::recti eb_card_orig;
	irr::core::recti eb_deck_orig;
	irr::core::recti eb_atk_orig;
	irr::core::recti eb_def_orig;
	irr::core::recti eb_scl_orig;
	irr::core::recti wfilter_orig;

	irr::core::vector2di mouse{ -1, -1 };
	DeckPopup popup = DP_NONE;

	// Scroll suave del catalogo visual (4 columnas)
	float grid_scroll = 0.f;
	float grid_scroll_obj = 0.f;
	float grid_max_scroll = 0.f;
	bool dragging_grid_scroll = false;

	// Scroll suave de los dropdowns flotantes (Mazos / Banlists)
	float pop_scroll = 0.f;
	float pop_scroll_obj = 0.f;
	float pop_max_scroll = 0.f;
	bool dragging_pop_scroll = false;

	// Inspector izquierdo (carta HD + texto scrollable)
	uint32_t insp_code = 0;
	float insp_fade = 0.f;
	float insp_scroll = 0.f;
	float insp_scroll_obj = 0.f;
	float insp_max_scroll = 0.f;
	float insp_line_h = 16.f;
	float insp_view_h = 160.f;
	bool dragging_insp_scroll = false;
	irr::core::recti insp_track_rect{ 0, 0, 0, 0 };
	RichCardTextCache insp_rich;

	// Toast breve de confirmacion
	std::wstring toast_msg;
	float toast_t = 0.f;

	std::vector<DeckBtn> botones;
	std::vector<AdvFilterChip> adv_chips;
} DC;

// --- Constantes de geometria virtual (1024x640) compartidas entre Render y HitTest ---
constexpr int DK_MAIN_X0 = 256, DK_MAIN_X1 = 720, DK_MAIN_Y0 = 84, DK_MAIN_Y1 = 376;
constexpr int DK_EXTRA_Y0 = 422, DK_EXTRA_Y1 = 492;
constexpr int DK_SIDE_Y0 = 540, DK_SIDE_Y1 = 610;
constexpr int DK_CARD_W = 44, DK_CARD_H = 64, DK_ROW_STEP = 72;

constexpr int DK_GRID_X0 = 744, DK_GRID_X1 = 1006, DK_GRID_Y0 = 164, DK_GRID_Y1 = 624;
constexpr int DK_GRID_COLS = 4;
constexpr int DK_GRID_CW = 61, DK_GRID_CH = 88;
constexpr int DK_GRID_DX = 65, DK_GRID_DY = 94;

void MostrarToast(const std::wstring& msg) {
	DC.toast_msg = msg;
	DC.toast_t = 1800.f;
}

void DispararComboDeck(irr::gui::IGUIElement* el) {
	if(!el)
		return;
	irr::SEvent e{};
	e.EventType = irr::EET_GUI_EVENT;
	e.GUIEvent.Caller = el;
	e.GUIEvent.EventType = irr::gui::EGET_COMBO_BOX_CHANGED;
	mainGame->deckBuilder.OnEvent(e);
}

void SeleccionarComboPorData(irr::gui::IGUIComboBox* cb, uint32_t data) {
	if(!cb)
		return;
	for(irr::u32 i = 0; i < cb->getItemCount(); ++i) {
		if(cb->getItemData(i) == data) {
			cb->setSelected((irr::s32)i);
			return;
		}
	}
	cb->setSelected(0);
}

void HabilitarControlesMonstruo(bool si) {
	auto g = mainGame;
	if(!g)
		return;
	g->cbRace->setEnabled(si);
	g->cbAttribute->setEnabled(si);
	g->ebAttack->setEnabled(si);
	g->ebDefense->setEnabled(si);
	g->ebStar->setEnabled(si);
	g->ebScale->setEnabled(si);
}

bool HayModalEDOProAbierto() {
	auto g = mainGame;
	if(!g)
		return false;
	return (g->wCategories && g->wCategories->isVisible()) ||
		   (g->wLinkMarks && g->wLinkMarks->isVisible()) ||
		   (g->wHandTest && g->wHandTest->isVisible()) ||
		   (g->wYdkeManage && g->wYdkeManage->isVisible()) ||
		   (g->wQuery && g->wQuery->isVisible());
}

// Oculta toda la interfaz legacy gris de Irrlicht y posiciona unicamente los inputs de texto activos
void SincronizarWidgetsDeck() {
	auto g = mainGame;
	if(!g || !g->is_building)
		return;
	if(!DC.orig_guardados) {
		if(g->ebCardName) DC.eb_card_orig = g->ebCardName->getRelativePosition();
		if(g->ebDeckname) DC.eb_deck_orig = g->ebDeckname->getRelativePosition();
		if(g->ebAttack) DC.eb_atk_orig = g->ebAttack->getRelativePosition();
		if(g->ebDefense) DC.eb_def_orig = g->ebDefense->getRelativePosition();
		if(g->ebScale) DC.eb_scl_orig = g->ebScale->getRelativePosition();
		if(g->wFilter) DC.wfilter_orig = g->wFilter->getRelativePosition();
		DC.orig_guardados = true;
	}

	auto Ocultar = [](irr::gui::IGUIElement* el) {
		if(el && el->isVisible())
			el->setVisible(false);
	};
	Ocultar(g->wCardImg);
	Ocultar(g->wInfos);
	Ocultar(g->wSort);
	Ocultar(g->scrFilter);
	Ocultar(g->btnLeaveGame);
	Ocultar(g->btnHandTest);
	Ocultar(g->btnHandTestSettings);
	Ocultar(g->btnYdkeManage);
	Ocultar(g->btnSideOK);
	Ocultar(g->btnSideShuffle);
	Ocultar(g->btnSideSort);
	Ocultar(g->btnSideReload);

	const bool modalEdo = HayModalEDOProAbierto();
	const bool mostrarAdv = (DC.popup == DP_ADV_FILTER) && !modalEdo;
	const bool mostrarNameDlg = (DC.popup == DP_SAVE_AS || DC.popup == DP_RENAME) && !modalEdo;

	// wDeckEdit: contenedor transparente solo para ebDeckname cuando el dialogo Guardar como / Renombrar esta abierto
	if(g->wDeckEdit) {
		g->wDeckEdit->setVisible(mostrarNameDlg);
		g->wDeckEdit->setDrawBackground(false);
		g->wDeckEdit->setDrawBorder(false);
		if(mostrarNameDlg) {
			g->wDeckEdit->setRelativePosition(g->Resize(352, 240, 672, 370));
			irr::gui::IGUIElement* hijosDeck[] = {
				g->stBanlist, g->cbDBLFList, g->stDeck, g->cbDBDecks,
				g->btnSaveDeck, g->btnRenameDeck, g->btnSaveDeckAs,
				g->btnShuffleDeck, g->btnSortDeck, g->btnClearDeck, g->btnDeleteDeck
			};
			for(auto* h : hijosDeck) Ocultar(h);
			if(g->ebDeckname) {
				g->ebDeckname->setVisible(true);
				g->ebDeckname->setRelativePosition(g->Resize(20, 48, 300, 76));
			}
		}
	}

	// wFilter: siempre transparente; en modo normal solo muestra ebCardName en la barra de busqueda;
	// en modo DP_ADV_FILTER solo muestra ebAttack / ebDefense / ebScale dentro de nuestro dialogo moderno
	if(g->wFilter) {
		const bool bloquear = modalEdo || (DC.popup != DP_NONE && DC.popup != DP_ADV_FILTER);
		g->wFilter->setVisible(!bloquear);
		g->wFilter->setDrawBackground(false);
		g->wFilter->setDrawBorder(false);

		irr::gui::IGUIElement* siempreOcultos[] = {
			g->stCategory, g->cbCardType, g->cbCardType2, g->chkAnime,
			g->stLimit, g->cbLimit, g->stAttribute, g->cbAttribute,
			g->stRace, g->cbRace, g->stAttack, g->stDefense,
			g->stStar, g->ebStar, g->stScale, g->stSearch,
			g->btnEffectFilter, g->btnStartFilter, g->btnClearFilter, g->btnMarksFilter
		};
		for(auto* h : siempreOcultos) Ocultar(h);

		if(mostrarAdv) {
			// Solo expone la franja de inputs ATK / DEF / Scale dentro del dialogo (y: 472..498)
			g->wFilter->setRelativePosition(g->Resize(214, 472, 540, 498));
			if(g->ebCardName) g->ebCardName->setVisible(false);
			if(g->ebAttack) {
				g->ebAttack->setVisible(true);
				g->ebAttack->setEnabled(true);
				g->ebAttack->setRelativePosition(g->Resize(34, 0, 114, 24));
			}
			if(g->ebDefense) {
				g->ebDefense->setVisible(true);
				g->ebDefense->setEnabled(true);
				g->ebDefense->setRelativePosition(g->Resize(158, 0, 238, 24));
			}
			if(g->ebScale) {
				g->ebScale->setVisible(true);
				g->ebScale->setEnabled(true);
				g->ebScale->setRelativePosition(g->Resize(284, 0, 324, 24));
			}
		} else {
			g->wFilter->setRelativePosition(g->Resize(744, 62, 938, 86));
			if(g->ebAttack) g->ebAttack->setVisible(false);
			if(g->ebDefense) g->ebDefense->setVisible(false);
			if(g->ebScale) g->ebScale->setVisible(false);
			if(g->ebCardName) {
				g->ebCardName->setVisible(!bloquear);
				g->ebCardName->setRelativePosition(g->Resize(0, 0, 194, 24));
			}
		}
	}
}

void RestaurarWidgetsDeck() {
	auto g = mainGame;
	if(!g || !DC.orig_guardados)
		return;
	if(g->wDeckEdit) {
		g->wDeckEdit->setDrawBackground(true);
		g->wDeckEdit->setDrawBorder(true);
		g->wDeckEdit->setRelativePosition(g->Scale(309, 8, 605, 130));
		irr::gui::IGUIElement* hijosDeck[] = {
			g->stBanlist, g->cbDBLFList, g->stDeck, g->cbDBDecks,
			g->btnSaveDeck, g->btnRenameDeck, g->btnSaveDeckAs,
			g->btnShuffleDeck, g->btnSortDeck, g->btnClearDeck, g->btnDeleteDeck
		};
		for(auto* h : hijosDeck) if(h) h->setVisible(true);
		if(g->ebDeckname) {
			g->ebDeckname->setVisible(true);
			g->ebDeckname->setRelativePosition(DC.eb_deck_orig);
		}
	}
	if(g->wFilter) {
		g->wFilter->setDrawBackground(true);
		g->wFilter->setDrawBorder(true);
		g->wFilter->setRelativePosition(DC.wfilter_orig);
		irr::gui::IGUIElement* hijosFilt[] = {
			g->stCategory, g->cbCardType, g->cbCardType2, g->chkAnime,
			g->stLimit, g->cbLimit, g->stAttribute, g->cbAttribute,
			g->stRace, g->cbRace, g->stAttack, g->ebAttack,
			g->stDefense, g->ebDefense, g->stStar, g->ebStar,
			g->stScale, g->ebScale, g->stSearch,
			g->btnEffectFilter, g->btnStartFilter, g->btnClearFilter, g->btnMarksFilter
		};
		for(auto* h : hijosFilt) if(h) h->setVisible(true);
		if(g->ebCardName) { g->ebCardName->setVisible(true); g->ebCardName->setRelativePosition(DC.eb_card_orig); }
		if(g->ebAttack) { g->ebAttack->setRelativePosition(DC.eb_atk_orig); }
		if(g->ebDefense) { g->ebDefense->setRelativePosition(DC.eb_def_orig); }
		if(g->ebScale) { g->ebScale->setRelativePosition(DC.eb_scl_orig); }
	}
}

void DibujarCartaGrid(const CardDataC* cp, const irr::core::recti& dest, LFList* lflist, const irr::core::recti* clip, bool loadImg, bool hover) {
	if(!cp)
		return;
	auto g = mainGame;
	irr::video::ITexture* img = loadImg ? g->imageManager.GetTextureCard(cp->code, imgType::THUMB) : g->imageManager.tUnknown;
	if(!img)
		return;
	const float s = (float)g->driver->getScreenSize().Height / 640.f;
	irr::core::recti r = dest;
	if(hover)
		r -= irr::core::vector2di(0, (irr::s32)std::max(1.f, 2.f * s));

	const float x0 = (float)r.UpperLeftCorner.X, y0 = (float)r.UpperLeftCorner.Y;
	const float x1 = (float)r.LowerRightCorner.X, y1 = (float)r.LowerRightCorner.Y;
	const float rh = y1 - y0;
	if(x1 <= x0 || rh <= 0.5f)
		return;

	const float clipTop = clip ? (float)clip->UpperLeftCorner.Y : -1e9f;
	const float clipBot = clip ? (float)clip->LowerRightCorner.Y :  1e9f;
	const float vy0 = std::max(y0, clipTop);
	const float vy1 = std::min(y1, clipBot);
	if(vy1 <= vy0 + 0.5f)
		return;

	// Sombra suave recortada al contenedor
	{
		const float shY0 = std::max(y0 + 2.5f * s, clipTop);
		const float shY1 = std::min(y1 + 2.5f * s, clipBot);
		if(shY1 > shY0)
			RectV(x0 + 2.f * s, shY0, x1 + 2.f * s, shY1, SColor(112, 0, 0, 0), SColor(112, 0, 0, 0));
	}

	// Render directo en GPU con filtrado bilineal y clipping UV exacto (inmune a resize/maximizado)
	{
		const auto orig = img->getOriginalSize();
		const auto texSz = img->getSize();
		const float uMax = (float)orig.Width / (float)std::max<irr::u32>(1u, texSz.Width);
		const float vMax = (float)orig.Height / (float)std::max<irr::u32>(1u, texSz.Height);
		const float v0 = ((vy0 - y0) / rh) * vMax;
		const float v1 = ((vy1 - y0) / rh) * vMax;
		const vector2df q[4] = { { x0, vy0 }, { x1, vy0 }, { x0, vy1 }, { x1, vy1 } };
		const SColor white(255, 255, 255, 255);
		const SColor cols[4] = { white, white, white, white };
		Quad4(img, q, cols, false, irr::core::rectf(0.f, v0, uMax, v1));
	}

	if(!g->is_siding && lflist && g->imageManager.tLim) {
		auto flit = lflist->GetLimitationIterator(cp);
		int lim = 3;
		if(flit == lflist->content.end()) {
			if(lflist->whitelist) lim = -1;
		} else {
			lim = flit->second;
		}
		if(lim <= 2) {
			const float bs = std::max(14.f * s, (x1 - x0) * 0.34f);
			const float lx0 = x0 + 1.f * s, ly0 = y0 + 1.f * s;
			const float lx1 = lx0 + bs, ly1 = ly0 + bs;
			const float lvy0 = std::max(ly0, clipTop);
			const float lvy1 = std::min(ly1, clipBot);
			if(lvy1 > lvy0 + 0.5f) {
				const float baseU0 = (lim == 1) ? 0.5f : 0.f;
				const float baseV0 = (lim == 2) ? 0.5f : 0.f;
				const float lv0 = baseV0 + ((lvy0 - ly0) / bs) * 0.5f;
				const float lv1 = baseV0 + ((lvy1 - ly0) / bs) * 0.5f;
				const vector2df lq[4] = { { lx0, lvy0 }, { lx1, lvy0 }, { lx0, lvy1 }, { lx1, lvy1 } };
				const SColor white(255, 255, 255, 255);
				const SColor cols[4] = { white, white, white, white };
				alfa_textura = true;
				Quad4(g->imageManager.tLim, lq, cols, false, irr::core::rectf(baseU0, lv0, baseU0 + 0.5f, lv1));
				alfa_textura = false;
			}
		}
	}

	if(hover && (!clip || (y0 >= clipTop && y1 <= clipBot))) {
		if(!PillSDF(x0 - 1.5f * s, y0 - 1.5f * s, x1 + 1.5f * s, y1 + 1.5f * s,
					SColor(0, 0, 0, 0), SColor(0, 0, 0, 0), SColor(255, 250, 212, 92),
					3.5f * s, std::max(1.8f, 1.8f * s), 0.25f, 1.f))
			Contorno(x0 - 1, y0 - 1, x1 + 1, y1 + 1, 2, SColor(255, 248, 206, 86));
	}
}

void ConstruirBotonesDeck() {
	DC.botones.clear();
	auto g = mainGame;
	if(!g || !g->is_building)
		return;
	const SColor oro(255, 230, 184, 74);
	const SColor slate(255, 140, 156, 188);
	const SColor indigo(255, 118, 168, 245);
	const SColor cMon(255, 232, 148, 66);
	const SColor cMag(255, 58, 192, 142);
	const SColor cTra(255, 208, 84, 158);

	// --- 1. Barra Superior (y: 0..46) ---
	if(!g->is_siding) {
		DC.botones.push_back({ g->Resize(10, 8, 92, 38), Tr(L"← Back", L"← Volver"), 0, 1, oro, false, false });

		std::wstring deckName = Tr(L"No Deck", L"Sin mazo");
		if(g->cbDBDecks && g->cbDBDecks->getSelected() >= 0) {
			const wchar_t* s = g->cbDBDecks->getItem(g->cbDBDecks->getSelected());
			if(s && s[0]) deckName = s;
		}
		DC.botones.push_back({ g->Resize(100, 8, 294, 38), deckName + L"  ▾", 0, 2, oro, false, DC.popup == DP_DECKS });

		std::wstring lfName = L"Banlist";
		if(g->cbDBLFList && g->cbDBLFList->getSelected() >= 0) {
			const wchar_t* s = g->cbDBLFList->getItem(g->cbDBLFList->getSelected());
			if(s && s[0]) lfName = s;
		}
		DC.botones.push_back({ g->Resize(302, 8, 466, 38), lfName + L"  ▾", 0, 3, slate, false, DC.popup == DP_BANLIST });

		DC.botones.push_back({ g->Resize(554, 8, 620, 38), Tr(L"Sort", L"Ordenar"), 0, 4, slate, false, false });
		DC.botones.push_back({ g->Resize(626, 8, 692, 38), Tr(L"Shuffle", L"Mezclar"), 0, 5, slate, false, false });
		DC.botones.push_back({ g->Resize(698, 8, 762, 38), Tr(L"Test", L"Probar"), 0, 6, indigo, false, false });
		DC.botones.push_back({ g->Resize(768, 8, 850, 38), Tr(L"Import", L"Importar"), 0, 11, SColor(255, 68, 188, 224), false, false });
		DC.botones.push_back({ g->Resize(856, 8, 938, 38), Tr(L"Save", L"Guardar"), 0, 7, oro, true, false });
		DC.botones.push_back({ g->Resize(944, 8, 1014, 38), Tr(L"More  ▾", L"Más  ▾"), 0, 8, oro, false, DC.popup == DP_MORE });
	} else {
		DC.botones.push_back({ g->Resize(638, 8, 712, 38), Tr(L"Sort", L"Ordenar"), 0, 4, slate, false, false });
		DC.botones.push_back({ g->Resize(718, 8, 792, 38), Tr(L"Shuffle", L"Mezclar"), 0, 5, slate, false, false });
		DC.botones.push_back({ g->Resize(798, 8, 878, 38), Tr(L"Reload", L"Reiniciar"), 0, 9, slate, false, false });
		DC.botones.push_back({ g->Resize(884, 8, 1014, 38), Tr(L"Done Siding", L"Listo (Siding)"), 0, 10, oro, true, false });
	}

	// --- 2. Botones rapidos del Inspector Izquierdo ---
	if(!g->is_siding && g->showingcard) {
		DC.botones.push_back({ g->Resize(18, 594, 121, 622), Tr(L"+ To Deck", L"+ Al Mazo"), 3, 1, oro, true, false });
		DC.botones.push_back({ g->Resize(127, 594, 230, 622), Tr(L"+ To Side", L"+ Al Side"), 3, 2, indigo, false, false });
	}

	// --- 3. Controles de Busqueda y Filtros Rapidos (Columna Derecha) ---
	DC.botones.push_back({ g->Resize(942, 62, 964, 86), L"×", 4, 1, SColor(255, 224, 96, 88), false, false });
	const wchar_t* sortLbls[4] = { Tr(L"Lv ▾", L"Nv ▾"), L"ATK ▾", L"DEF ▾", L"A-Z ▾" };
	const int sortIdx = (g->cbSortType && g->cbSortType->getSelected() >= 0 && g->cbSortType->getSelected() < 4) ? g->cbSortType->getSelected() : 0;
	DC.botones.push_back({ g->Resize(968, 62, 1008, 86), sortLbls[sortIdx], 4, 2, slate, false, false });

	const int cat = g->cbCardType ? g->cbCardType->getSelected() : 0;
	const uint32_t sub = g->cbCardType2 ? g->cbCardType2->getItemData(g->cbCardType2->getSelected()) : 0;
	struct CatDef { const wchar_t* lbl; uint32_t id; SColor col; };
	const CatDef cats[] = {
		{ Tr(L"All", L"Todos"), 0, oro },
		{ Tr(L"Monster", L"Monstruo"), 1, cMon },
		{ Tr(L"Spell", L"Magia"), 2, cMag },
		{ Tr(L"Trap", L"Trampa"), 3, cTra }
	};
	const int gx0 = 744, gx1 = 1008, gap = 4;
	const int cw = (gx1 - gx0 - gap * 3) / 4;
	for(int i = 0; i < 4; ++i) {
		const int x = gx0 + i * (cw + gap);
		DC.botones.push_back({ g->Resize(x, 93, x + cw, 114), cats[i].lbl, 1, cats[i].id, cats[i].col, false, cat == (int)cats[i].id });
	}

	struct SubDef { const wchar_t* lbl; uint32_t data; SColor col; };
	if(cat == 2) {
		const SubDef subs[] = {
			{ L"Normal", TYPE_SPELL, cMag },
			{ Tr(L"Quick", L"Rápida"), TYPE_SPELL + TYPE_QUICKPLAY, cMag },
			{ Tr(L"Cont.", L"Cont."), TYPE_SPELL + TYPE_CONTINUOUS, cMag },
			{ Tr(L"Equip", L"Equipo"), TYPE_SPELL + TYPE_EQUIP, cMag },
			{ Tr(L"Field", L"Campo"), TYPE_SPELL + TYPE_FIELD, cMag }
		};
		const int n = 5, w = (gx1 - gx0 - 3 * (n - 1)) / n;
		for(int i = 0; i < n; ++i)
			DC.botones.push_back({ g->Resize(gx0 + i * (w + 3), 119, gx0 + i * (w + 3) + w, 138), subs[i].lbl, 2, subs[i].data, subs[i].col, false, sub == subs[i].data });
	} else if(cat == 3) {
		const SubDef subs[] = {
			{ L"Normal", TYPE_TRAP, cTra },
			{ Tr(L"Continuous", L"Continua"), TYPE_TRAP + TYPE_CONTINUOUS, cTra },
			{ Tr(L"Counter", L"Contraefecto"), TYPE_TRAP + TYPE_COUNTER, cTra }
		};
		const int n = 3, w = (gx1 - gx0 - 4 * (n - 1)) / n;
		for(int i = 0; i < n; ++i)
			DC.botones.push_back({ g->Resize(gx0 + i * (w + 4), 119, gx0 + i * (w + 4) + w, 138), subs[i].lbl, 2, subs[i].data, subs[i].col, false, sub == subs[i].data });
	} else {
		const SubDef subs[] = {
			{ Tr(L"Effect", L"Efecto"), TYPE_MONSTER + TYPE_EFFECT, cMon },
			{ Tr(L"Fusion", L"Fusión"), TYPE_MONSTER + TYPE_FUSION, SColor(255, 178, 108, 224) },
			{ Tr(L"Synchro", L"Sincro"), TYPE_MONSTER + TYPE_SYNCHRO, SColor(255, 228, 232, 240) },
			{ L"Xyz", TYPE_MONSTER + TYPE_XYZ, SColor(255, 148, 156, 174) },
			{ L"Link", TYPE_MONSTER + TYPE_LINK, SColor(255, 78, 158, 242) },
			{ L"Tuner", TYPE_MONSTER + TYPE_TUNER, indigo }
		};
		const int n = 6, w = (gx1 - gx0 - 3 * (n - 1)) / n;
		for(int i = 0; i < n; ++i)
			DC.botones.push_back({ g->Resize(gx0 + i * (w + 3), 119, gx0 + i * (w + 3) + w, 138), subs[i].lbl, 2, subs[i].data, subs[i].col, false, cat == 1 && sub == subs[i].data });
	}

	DC.botones.push_back({ g->Resize(908, 143, 1008, 160), Tr(L"⚙ Filters", L"⚙ Filtros"), 4, 3, oro, false, DC.popup == DP_ADV_FILTER });
}

void ConstruirChipsFiltroAvanzado() {
	DC.adv_chips.clear();
	auto g = mainGame;
	if(!g || DC.popup != DP_ADV_FILTER)
		return;
	const SColor oro(255, 230, 184, 74);
	const SColor slate(255, 140, 156, 188);
	const SColor indigo(255, 118, 168, 245);
	const SColor cMon(255, 232, 148, 66);
	const SColor cMag(255, 58, 192, 142);
	const SColor cTra(255, 208, 84, 158);

	const int x0 = 214, x1 = 810;
	const int cat = g->cbCardType ? g->cbCardType->getSelected() : 0;
	const uint32_t sub = g->cbCardType2 ? g->cbCardType2->getItemData(g->cbCardType2->getSelected()) : 0;
	const uint32_t attr = g->cbAttribute ? g->cbAttribute->getItemData(g->cbAttribute->getSelected()) : 0;
	const uint32_t lim = g->cbLimit ? g->cbLimit->getItemData(g->cbLimit->getSelected()) : 0;
	const std::wstring curLv = g->ebStar ? g->ebStar->getText() : L"";

	// Botones de cabecera: Reset / Done
	DC.adv_chips.push_back({ g->Resize(650, 88, 728, 114), Tr(L"Reset All", L"Limpiar"), 5, 1, SColor(255, 224, 96, 88), false, false });
	DC.adv_chips.push_back({ g->Resize(736, 88, 810, 114), Tr(L"Done", L"Listo"), 5, 2, oro, true, false });

	// 1. Categoria (y: 146..170)
	struct Item { const wchar_t* lbl; uint32_t val; SColor col; };
	const Item cats[] = {
		{ Tr(L"All", L"Todos"), 0, oro },
		{ Tr(L"Monster", L"Monstruo"), 1, cMon },
		{ Tr(L"Spell", L"Magia"), 2, cMag },
		{ Tr(L"Trap", L"Trampa"), 3, cTra }
	};
	for(int i = 0; i < 4; ++i) {
		const int w = (x1 - x0 - 18) / 4;
		DC.adv_chips.push_back({ g->Resize(x0 + i * (w + 6), 146, x0 + i * (w + 6) + w, 170), cats[i].lbl, 0, cats[i].val, cats[i].col, false, cat == (int)cats[i].val });
	}

	// 2. Subtipo (y: 196..248)
	if(cat == 2) {
		const Item subs[] = {
			{ L"Normal", TYPE_SPELL, cMag },
			{ Tr(L"Quick-Play", L"Juego Rápido"), TYPE_SPELL + TYPE_QUICKPLAY, cMag },
			{ Tr(L"Continuous", L"Continua"), TYPE_SPELL + TYPE_CONTINUOUS, cMag },
			{ Tr(L"Equip", L"Equipo"), TYPE_SPELL + TYPE_EQUIP, cMag },
			{ Tr(L"Field", L"Campo"), TYPE_SPELL + TYPE_FIELD, cMag },
			{ L"Ritual", TYPE_SPELL + TYPE_RITUAL, cMag }
		};
		const int n = 6, w = (x1 - x0 - 5 * 5) / n;
		for(int i = 0; i < n; ++i)
			DC.adv_chips.push_back({ g->Resize(x0 + i * (w + 5), 196, x0 + i * (w + 5) + w, 220), subs[i].lbl, 1, subs[i].val, subs[i].col, false, sub == subs[i].val });
	} else if(cat == 3) {
		const Item subs[] = {
			{ L"Normal", TYPE_TRAP, cTra },
			{ Tr(L"Continuous", L"Continua"), TYPE_TRAP + TYPE_CONTINUOUS, cTra },
			{ Tr(L"Counter", L"Contraefecto"), TYPE_TRAP + TYPE_COUNTER, cTra }
		};
		const int n = 3, w = (x1 - x0 - 2 * 6) / n;
		for(int i = 0; i < n; ++i)
			DC.adv_chips.push_back({ g->Resize(x0 + i * (w + 6), 196, x0 + i * (w + 6) + w, 220), subs[i].lbl, 1, subs[i].val, subs[i].col, false, sub == subs[i].val });
	} else {
		const Item subs[] = {
			{ L"Normal", TYPE_MONSTER + TYPE_NORMAL, oro },
			{ Tr(L"Effect", L"Efecto"), TYPE_MONSTER + TYPE_EFFECT, cMon },
			{ Tr(L"Fusion", L"Fusión"), TYPE_MONSTER + TYPE_FUSION, SColor(255, 178, 108, 224) },
			{ L"Ritual", TYPE_MONSTER + TYPE_RITUAL, SColor(255, 118, 162, 235) },
			{ Tr(L"Synchro", L"Sincro"), TYPE_MONSTER + TYPE_SYNCHRO, SColor(255, 228, 232, 240) },
			{ L"Xyz", TYPE_MONSTER + TYPE_XYZ, SColor(255, 148, 156, 174) },
			{ Tr(L"Pendulum", L"Péndulo"), TYPE_MONSTER + TYPE_PENDULUM, SColor(255, 82, 198, 168) },
			{ L"Link", TYPE_MONSTER + TYPE_LINK, SColor(255, 78, 158, 242) },
			{ L"Tuner", TYPE_MONSTER + TYPE_TUNER, indigo },
			{ Tr(L"Flip", L"Volteo"), TYPE_MONSTER + TYPE_FLIP, slate },
			{ L"Toon", TYPE_MONSTER + TYPE_TOON, slate },
			{ Tr(L"Spirit", L"Espíritu"), TYPE_MONSTER + TYPE_SPIRIT, slate },
			{ Tr(L"Union", L"Unión"), TYPE_MONSTER + TYPE_UNION, slate },
			{ Tr(L"Gemini", L"Géminis"), TYPE_MONSTER + TYPE_GEMINI, slate }
		};
		const int perRow = 7, w = (x1 - x0 - 6 * 5) / perRow;
		for(int i = 0; i < 14; ++i) {
			const int row = i / perRow, col = i % perRow;
			const int y = 196 + row * 28;
			DC.adv_chips.push_back({ g->Resize(x0 + col * (w + 5), y, x0 + col * (w + 5) + w, y + 22), subs[i].lbl, 1, subs[i].val, subs[i].col, false, cat == 1 && sub == subs[i].val });
		}
	}

	// 3. Atributo (y: 276..300)
	const Item attrs[] = {
		{ Tr(L"DARK", L"OSCURIDAD"), ATTRIBUTE_DARK, SColor(255, 170, 96, 215) },
		{ Tr(L"LIGHT", L"LUZ"), ATTRIBUTE_LIGHT, SColor(255, 242, 212, 92) },
		{ Tr(L"EARTH", L"TIERRA"), ATTRIBUTE_EARTH, SColor(255, 196, 146, 86) },
		{ Tr(L"WATER", L"AGUA"), ATTRIBUTE_WATER, SColor(255, 68, 176, 236) },
		{ Tr(L"FIRE", L"FUEGO"), ATTRIBUTE_FIRE, SColor(255, 235, 96, 68) },
		{ Tr(L"WIND", L"VIENTO"), ATTRIBUTE_WIND, SColor(255, 86, 206, 134) },
		{ Tr(L"DIVINE", L"DIVINO"), ATTRIBUTE_DIVINE, SColor(255, 245, 196, 82) }
	};
	{
		const int n = 7, w = (x1 - x0 - 6 * 5) / n;
		for(int i = 0; i < n; ++i)
			DC.adv_chips.push_back({ g->Resize(x0 + i * (w + 5), 276, x0 + i * (w + 5) + w, 300), attrs[i].lbl, 2, attrs[i].val, attrs[i].col, false, cat == 1 && attr == attrs[i].val });
	}

	// 4. Nivel / Rango / Link 1..12 (y: 332..356)
	{
		const int n = 13, w = (x1 - x0 - 12 * 4) / n;
		DC.adv_chips.push_back({ g->Resize(x0, 332, x0 + w, 356), Tr(L"Any", L"Todos"), 3, 0, oro, false, curLv.empty() });
		for(int lv = 1; lv <= 12; ++lv) {
			const int x = x0 + lv * (w + 4);
			const std::wstring s = std::to_wstring(lv);
			DC.adv_chips.push_back({ g->Resize(x, 332, x + w, 356), s, 3, (uint32_t)lv, oro, false, curLv == s });
		}
	}

	// 5. Banlist / Formato (y: 388..412)
	const Item lims[] = {
		{ Tr(L"Any", L"Todos"), DeckBuilder::LIMITATION_FILTER_NONE, oro },
		{ Tr(L"Forbidden", L"Prohibidas"), DeckBuilder::LIMITATION_FILTER_BANNED, SColor(255, 232, 82, 78) },
		{ Tr(L"Limited", L"Limitadas"), DeckBuilder::LIMITATION_FILTER_LIMITED, SColor(255, 238, 148, 62) },
		{ Tr(L"Semi-Lim", L"Semi-Lim"), DeckBuilder::LIMITATION_FILTER_SEMI_LIMITED, SColor(255, 232, 206, 78) },
		{ Tr(L"Unlimited", L"Ilimitadas"), DeckBuilder::LIMITATION_FILTER_UNLIMITED, SColor(255, 86, 206, 134) },
		{ L"OCG", DeckBuilder::LIMITATION_FILTER_OCG, indigo },
		{ L"TCG", DeckBuilder::LIMITATION_FILTER_TCG, indigo }
	};
	{
		const int n = 7, w = (x1 - x0 - 6 * 5) / n;
		for(int i = 0; i < n; ++i)
			DC.adv_chips.push_back({ g->Resize(x0 + i * (w + 5), 388, x0 + i * (w + 5) + w, 412), lims[i].lbl, 4, lims[i].val, lims[i].col, false, lim == lims[i].val });
	}

	// 6. Extras en la fila de stats (y: 472..498 y 512..538)
	DC.adv_chips.push_back({ g->Resize(558, 472, 680, 498), Tr(L"Effect Tags...", L"Efectos..."), 5, 3, indigo, false, false });
	DC.adv_chips.push_back({ g->Resize(688, 472, 810, 498), Tr(L"Link Arrows...", L"Flechas Link..."), 5, 4, SColor(255, 78, 158, 242), false, false });

	const bool animeOn = g->chkAnime && g->chkAnime->isChecked();
	DC.adv_chips.push_back({ g->Resize(214, 514, 460, 538),
							 std::wstring(animeOn ? L"☑  " : L"☐  ") + Tr(L"Show Anime / Unofficial cards", L"Mostrar cartas Anime / No oficiales"),
							 5, 5, cMag, false, animeOn });
}

struct CardBanInfo {
	bool restricted = false;
	bool violates = false;
	int max_copies = 3;
	int in_deck = 0;
	SColor accent{ 255, 230, 184, 74 };
	std::wstring badge_title;
	std::wstring detail_line;
	std::wstring violation_line;
};

int ContarCopiasEnMazo(uint32_t code, uint32_t alias) {
	auto g = mainGame;
	if(!g) return 0;
	const uint32_t key = alias ? alias : code;
	const auto& dk = g->deckBuilder.GetCurrentDeck();
	int cnt = 0;
	auto check = [&](const CardDataC* c) {
		if(!c) return;
		const uint32_t ck = c->alias ? c->alias : c->code;
		if(ck == key || c->code == code) ++cnt;
	};
	for(const auto* c : dk.main) check(c);
	for(const auto* c : dk.extra) check(c);
	for(const auto* c : dk.side) check(c);
	return cnt;
}

CardBanInfo EvaluarRestriccionCarta(const CardDataC* cd, LFList* lf) {
	CardBanInfo info;
	if(!cd)
		return info;
	info.in_deck = ContarCopiasEnMazo(cd->code, cd->IsInArtworkOffsetRange() ? cd->alias : 0);
	const std::wstring lfName = (lf && !lf->listName.empty()) ? lf->listName : std::wstring(L"Banlist");

	int lim = 3;
	if(lf) {
		auto flit = lf->GetLimitationIterator(cd);
		if(flit == lf->content.end()) {
			if(lf->whitelist) lim = -1;
		} else {
			lim = flit->second;
		}
	}

	if(lim == -1) {
		info.restricted = true;
		info.max_copies = 0;
		info.accent = SColor(255, 232, 78, 74);
		info.badge_title = Tr(L"Not Legal (0 max)", L"No legal (0 máx.)");
		info.detail_line = epro::format(Tr(L"Not allowed in {} format", L"No permitida en el formato {}"), lfName);
	} else if(lim == 0) {
		info.restricted = true;
		info.max_copies = 0;
		info.accent = SColor(255, 232, 78, 74);
		info.badge_title = Tr(L"Forbidden (0 max)", L"Prohibida (0 máx.)");
		info.detail_line = epro::format(Tr(L"Banned in {}", L"Prohibida en {}"), lfName);
	} else if(lim == 1) {
		info.restricted = true;
		info.max_copies = 1;
		info.accent = SColor(255, 240, 146, 54);
		info.badge_title = Tr(L"Limited (1 max)", L"Limitada (1 máx.)");
		info.detail_line = epro::format(Tr(L"Max 1 copy allowed in {}", L"Máx. 1 copia en {}"), lfName);
	} else if(lim == 2) {
		info.restricted = true;
		info.max_copies = 2;
		info.accent = SColor(255, 236, 204, 68);
		info.badge_title = Tr(L"Semi-Limited (2 max)", L"Semi-Limitada (2 máx.)");
		info.detail_line = epro::format(Tr(L"Max 2 copies allowed in {}", L"Máx. 2 copias en {}"), lfName);
	} else if(cd->ot & SCOPE_LEGEND) {
		info.restricted = true;
		info.max_copies = 1;
		info.accent = SColor(255, 236, 194, 72);
		info.badge_title = Tr(L"Legend Card (1 max)", L"Carta Leyenda (1 máx.)");
		info.detail_line = Tr(L"Max 1 Legend card of this type", L"Máx. 1 Leyenda de este tipo");
	}

	// Verificar si el origen/scope choca con la banlist (ej. carta exclusiva OCG en banlist TCG o carta Anime/Pre-release)
	const std::wstring scopeStr = gDataManager->FormatScope(cd->ot, true);
	if(!scopeStr.empty()) {
		const bool lfIsTCG = lfName.find(L"TCG") != std::wstring::npos && lfName.find(L"OCG") == std::wstring::npos;
		const bool lfIsOCG = lfName.find(L"OCG") != std::wstring::npos && lfName.find(L"TCG") == std::wstring::npos;
		const bool ocgOnly = (cd->ot & SCOPE_OCG) && !(cd->ot & SCOPE_TCG);
		const bool tcgOnly = (cd->ot & SCOPE_TCG) && !(cd->ot & SCOPE_OCG);
		const bool specialScope = (cd->ot & (SCOPE_ANIME | SCOPE_ILLEGAL | SCOPE_CUSTOM | SCOPE_PRERELEASE)) != 0;
		if(!info.restricted && ((lfIsTCG && ocgOnly) || (lfIsOCG && tcgOnly) || specialScope)) {
			info.restricted = true;
			info.accent = specialScope ? SColor(255, 178, 122, 238) : SColor(255, 240, 146, 54);
			info.badge_title = epro::format(Tr(L"Format note [{}]", L"Aviso de formato [{}]"), scopeStr);
			if(lfIsTCG && ocgOnly)
				info.detail_line = epro::format(Tr(L"OCG-only card (not released in {})", L"Solo OCG (no salida en {})"), lfName);
			else if(lfIsOCG && tcgOnly)
				info.detail_line = epro::format(Tr(L"TCG-only card (not released in {})", L"Solo TCG (no salida en {})"), lfName);
			else
				info.detail_line = epro::format(Tr(L"Non-standard card ({})", L"Carta no estándar ({})"), scopeStr);
		} else if(info.restricted) {
			info.detail_line += epro::format(L"  [{}]", scopeStr);
		}
	}

	if(info.in_deck > info.max_copies) {
		info.violates = true;
		info.violation_line = epro::format(Tr(L"In deck: {}/{} allowed", L"En mazo: {}/{} permitidas"), info.in_deck, info.max_copies);
	}
	return info;
}

void DibujarTooltipBanlist() {
	auto g = mainGame;
	if(!g || !g->is_building || g->is_siding || g->deckBuilder.is_draging)
		return;
	if(DC.popup != DP_NONE || HayModalEDOProAbierto() || !fMini)
		return;
	const uint32_t code = g->deckBuilder.hovered_code;
	if(!code)
		return;
	const auto* cd = gDataManager->GetCardData(code);
	if(!cd)
		return;
	const auto info = EvaluarRestriccionCarta(cd, g->deckBuilder.filterList);
	if(!info.restricted && !info.violates)
		return;

	const int padX = g->Scale(10);
	const int padY = g->Scale(7);
	const int lineH = std::max(g->Scale(16), (int)fMini->getDimensionustring(irr::core::ustring(L"Ag")).Height + g->Scale(2));
	int maxW = std::max(AnchoTexto(fMini, info.badge_title), AnchoTexto(fMini, info.detail_line));
	int lines = 2;
	if(info.violates) {
		maxW = std::max(maxW, AnchoTexto(fMini, info.violation_line));
		lines = 3;
	}
	const int boxW = maxW + padX * 2 + g->Scale(6);
	const int boxH = lines * lineH + padY * 2;
	const auto sz = g->driver->getScreenSize();

	int x0 = DC.mouse.X + g->Scale(16);
	int y0 = DC.mouse.Y + g->Scale(18);
	if(x0 + boxW > (int)sz.Width - g->Scale(8))
		x0 = DC.mouse.X - boxW - g->Scale(12);
	if(y0 + boxH > (int)sz.Height - g->Scale(8))
		y0 = DC.mouse.Y - boxH - g->Scale(12);
	x0 = std::max(g->Scale(8), x0);
	y0 = std::max(g->Scale(8), y0);

	const float s = (float)sz.Height / 640.f;
	const int x1 = x0 + boxW, y1 = y0 + boxH;
	if(!PanelVidrio((float)x0, (float)y0, (float)x1, (float)y1, SColor(208, 16, 20, 34), SColor(232, 9, 12, 22),
					SColor(205, info.accent.getRed(), info.accent.getGreen(), info.accent.getBlue()), 9.f, 1.f, 0.92f)) {
		RectV((float)x0, (float)y0, (float)x1, (float)y1, SColor(246, 18, 22, 34), SColor(250, 11, 14, 22));
		Contorno((float)x0, (float)y0, (float)(x1 - 1), (float)(y1 - 1), 1, SColor(185, info.accent.getRed(), info.accent.getGreen(), info.accent.getBlue()));
	}
	if(!PillSDF((float)x0 + 4.f * s, (float)y0 + 6.f * s, (float)x0 + 7.f * s, (float)y1 - 6.f * s,
				info.accent, Oscuro(info.accent, 0.70f), SColor(0, 0, 0, 0), 1.5f * s, 0.f, 0.f))
		RectV((float)x0, (float)y0, (float)(x0 + g->Scale(3)), (float)y1, info.accent, Oscuro(info.accent, 0.65f));

	const int tx0 = x0 + padX + g->Scale(3);
	const int tx1 = x1 - padX;
	Texto(fMini, info.badge_title, irr::core::recti(tx0, y0 + padY, tx1, y0 + padY + lineH), info.accent, false);
	Texto(fMini, info.detail_line, irr::core::recti(tx0, y0 + padY + lineH, tx1, y0 + padY + lineH * 2), SColor(235, 224, 228, 238), false);
	if(info.violates)
		Texto(fMini, info.violation_line, irr::core::recti(tx0, y0 + padY + lineH * 2, tx1, y0 + padY + lineH * 3), SColor(255, 255, 118, 108), false);
}

void DibujarInspectorIzquierdo(float dt) {
	auto g = mainGame;
	const auto R = g->Resize(10, 54, 238, 630);
	const float X0 = (float)R.UpperLeftCorner.X, Y0 = (float)R.UpperLeftCorner.Y;
	const float X1 = (float)R.LowerRightCorner.X, Y1 = (float)R.LowerRightCorner.Y;

	if(!PanelVidrio(X0, Y0, X1, Y1, SColor(172, 15, 19, 32), SColor(204, 9, 12, 22), SColor(102, 212, 174, 92), 10.f, 1.f, 0.90f)) {
		RectV(X0, Y0, X1, Y1, SColor(232, 15, 19, 30), SColor(242, 9, 12, 20));
		Contorno(X0, Y0, X1 - 1, Y1 - 1, 1, SColor(72, 190, 165, 98));
	}

	const uint32_t code = g->showingcard;
	if(code != DC.insp_code) {
		DC.insp_code = code;
		DC.insp_fade = 0.f;
		DC.insp_scroll = DC.insp_scroll_obj = 0.f;
		DC.dragging_insp_scroll = false;
		DC.insp_rich.Invalidate();
	}
	if(!code) {
		if(fMini)
			Texto(fMini, Tr(L"Hover a card to inspect", L"Pasa el cursor sobre una carta"), R, SColor(150, 180, 188, 208), true);
		return;
	}

	DC.insp_fade = std::min(1.f, DC.insp_fade + dt / 140.f);
	if(DC.dragging_insp_scroll)
		DC.insp_scroll = DC.insp_scroll_obj;
	else
		DC.insp_scroll += (DC.insp_scroll_obj - DC.insp_scroll) * std::min(1.f, dt / 75.f);
	const float a = easeOutCubic(DC.insp_fade);

	const auto* cd = gDataManager->GetCardData(code);
	const uint32_t tipo = cd ? cd->type : 0;
	const SColor marco = ColorMarco(tipo);

	RectH(X0 + 1, Y0 + 1, X1 - 1, Y0 + 4.f, marco, Oscuro(marco, 0.55f));

	const auto rArt = g->Resize(42, 66, 206, 304);
	{
		auto tex = g->imageManager.GetTextureCard(code, imgType::ART);
		CartaPanel3D(1, tex, (float)rArt.UpperLeftCorner.X, (float)rArt.UpperLeftCorner.Y,
					 (float)rArt.getWidth(), (float)rArt.getHeight(), code, a, true, 1.f, true);
	}

	const auto rNom = g->Resize(18, 312, 202, 336);
	uint32_t tmp_code = code;
	if(cd && cd->IsInArtworkOffsetRange())
		tmp_code = cd->alias;
	const auto nomv = gDataManager->GetName(tmp_code);
	const std::wstring nom(nomv.data(), nomv.size());
	if(fPan && fMini) {
		auto fu = AnchoTexto(fPan, nom) > rNom.getWidth() ? fMini : fPan;
		Texto(fu, nom, rNom, SColor((irr::u32)(255 * a), 250, 248, 242), false, &rNom);
	}
	{
		const auto rMed = g->Resize(208, 312, 232, 336);
		const float cx = (rMed.UpperLeftCorner.X + rMed.LowerRightCorner.X) * 0.5f;
		const float cy = (rMed.UpperLeftCorner.Y + rMed.LowerRightCorner.Y) * 0.5f;
		const float d = (float)rMed.getWidth();
		const char* na = NombreAtributo(tipo, cd ? cd->attribute : 0);
		if(auto tm = na ? TexFino(std::string("info/") + na) : nullptr)
			MedallaInfo(tm, cx, cy, d, a);
		else
			DibujarAtributo(tipo, cd ? cd->attribute : 0, cx, cy, d, a);
	}

	const float sUI = (float)g->driver->getScreenSize().Height / 640.f;
	const auto rSt = g->Resize(18, 340, 230, 366);
	if(!PillSDF((float)rSt.UpperLeftCorner.X, (float)rSt.UpperLeftCorner.Y, (float)rSt.LowerRightCorner.X, (float)rSt.LowerRightCorner.Y,
				SColor(205, (irr::u32)(18 + marco.getRed() * 0.24f), (irr::u32)(22 + marco.getGreen() * 0.24f), (irr::u32)(32 + marco.getBlue() * 0.24f)),
				SColor(220, 14, 17, 27), SColor(145, marco.getRed(), marco.getGreen(), marco.getBlue()), 7.f * sUI, std::max(1.f, sUI), 0.32f)) {
		RectH((float)rSt.UpperLeftCorner.X, (float)rSt.UpperLeftCorner.Y, (float)rSt.LowerRightCorner.X, (float)rSt.LowerRightCorner.Y,
			  SColor(210, Oscuro(marco, 0.35f).getRed(), Oscuro(marco, 0.35f).getGreen(), Oscuro(marco, 0.35f).getBlue()),
			  SColor(210, 18, 22, 32));
		Contorno((float)rSt.UpperLeftCorner.X, (float)rSt.UpperLeftCorner.Y, (float)rSt.LowerRightCorner.X - 1, (float)rSt.LowerRightCorner.Y - 1, 1,
				 SColor(110, marco.getRed(), marco.getGreen(), marco.getBlue()));
	}
	if(cd && fMini) {
		std::wstring st;
		if(tipo & TYPE_MONSTER) {
			const int lv = (int)(cd->level & 0xff);
			auto num = [](int32_t v) { return v < 0 ? std::wstring(L"?") : std::to_wstring(v); };
			if(tipo & TYPE_LINK)
				st = epro::format(L"LINK-{}  ·  {}  ·  ATK {}", lv, gDataManager->FormatRace(cd->race), num(cd->attack));
			else if(tipo & TYPE_XYZ)
				st = epro::format(L"☆{}  ·  {}  ·  {}/{}", lv, gDataManager->FormatRace(cd->race), num(cd->attack), num(cd->defense));
			else
				st = epro::format(L"★{}  ·  {}  ·  {}/{}", lv, gDataManager->FormatRace(cd->race), num(cd->attack), num(cd->defense));
		} else {
			std::wstring t = gDataManager->FormatType(tipo);
			for(auto& ch : t) if(ch == L'|') ch = L' ';
			st = t;
		}
		const irr::core::recti rStIn(rSt.UpperLeftCorner.X + 6, rSt.UpperLeftCorner.Y, rSt.LowerRightCorner.X - 6, rSt.LowerRightCorner.Y);
		Texto(fMini, st, rStIn, SColor(245, 245, 228, 178), false, &rStIn);
	}

	// Pastilla de estado de Banlist dentro del Inspector (si tiene restriccion o exceso de copias)
	const auto banInfo = (!g->is_siding && cd) ? EvaluarRestriccionCarta(cd, g->deckBuilder.filterList) : CardBanInfo{};
	int txtTopY = 374;
	if(banInfo.restricted || banInfo.violates) {
		const auto rBan = g->Resize(18, 370, 230, 392);
		const SColor ac = banInfo.violates ? SColor(255, 236, 82, 76) : banInfo.accent;
		if(!PillSDF((float)rBan.UpperLeftCorner.X, (float)rBan.UpperLeftCorner.Y, (float)rBan.LowerRightCorner.X, (float)rBan.LowerRightCorner.Y,
					SColor(215, (irr::u32)(ac.getRed() * 0.28f), (irr::u32)(ac.getGreen() * 0.28f), (irr::u32)(ac.getBlue() * 0.28f)),
					SColor(225, 16, 18, 28), SColor(180, ac.getRed(), ac.getGreen(), ac.getBlue()), 6.5f * sUI, std::max(1.f, sUI), 0.30f)) {
			RectH((float)rBan.UpperLeftCorner.X, (float)rBan.UpperLeftCorner.Y, (float)rBan.LowerRightCorner.X, (float)rBan.LowerRightCorner.Y,
				  SColor(220, (irr::u32)(ac.getRed() * 0.28f), (irr::u32)(ac.getGreen() * 0.28f), (irr::u32)(ac.getBlue() * 0.28f)),
				  SColor(220, 16, 18, 28));
			Contorno((float)rBan.UpperLeftCorner.X, (float)rBan.UpperLeftCorner.Y, (float)rBan.LowerRightCorner.X - 1, (float)rBan.LowerRightCorner.Y - 1, 1,
					 SColor(145, ac.getRed(), ac.getGreen(), ac.getBlue()));
		}
		if(fMini) {
			const std::wstring pillTxt = banInfo.violates ? (banInfo.badge_title + L"  ·  " + banInfo.violation_line) : banInfo.badge_title;
			const irr::core::recti rBanIn(rBan.UpperLeftCorner.X + g->Scale(7), rBan.UpperLeftCorner.Y, rBan.LowerRightCorner.X - g->Scale(4), rBan.LowerRightCorner.Y);
			Texto(fMini, pillTxt, rBanIn, SColor(255, 252, 236, 210), false, &rBanIn);
		}
		txtTopY = 398;
	}

	const auto rTxt = g->Resize(18, txtTopY, 224, g->is_siding ? 620 : 586);
	if(fTexto) {
		const auto txtv = gDataManager->GetText(code);
		const std::wstring txt(txtv.data(), txtv.size());
		float totalH = 0.f, lhF = 16.f;
		PrepareRichCardText(DC.insp_rich, fTexto, code, txt, rTxt.getWidth(), 1.15f, totalH, lhF);
		DC.insp_line_h = lhF;
		DC.insp_view_h = (float)rTxt.getHeight();
		DC.insp_max_scroll = std::max(0.f, totalH - (float)rTxt.getHeight());
		DC.insp_scroll_obj = std::min(DC.insp_scroll_obj, DC.insp_max_scroll);
		const bool allowKwHover = !IsSettingsOpen() && !IsFileSaveOpen() && DC.popup == DP_NONE &&
								  !HayModalEDOProAbierto() && !DC.dragging_insp_scroll && !g->deckBuilder.is_draging;
		DrawRichCardText(DC.insp_rich, fTexto, rTxt, R, DC.insp_scroll, a, SColor(238, 228, 232, 242), lhF, allowKwHover);
		if(DC.insp_max_scroll > 0) {
			const int tx0 = rTxt.LowerRightCorner.X + g->Scale(2);
			const int tx1 = rTxt.LowerRightCorner.X + g->Scale(10);
			DC.insp_track_rect = irr::core::recti(tx0, rTxt.UpperLeftCorner.Y, tx1, rTxt.LowerRightCorner.Y);
			const bool sbHov = DC.dragging_insp_scroll || DC.insp_track_rect.isPointInside(DC.mouse);
			const float cx = (float)(tx0 + tx1) * 0.5f;
			const float halfW = sbHov ? g->Scale(2.5f) : g->Scale(1.5f);
			const float sy0 = (float)rTxt.UpperLeftCorner.Y, sy1 = (float)rTxt.LowerRightCorner.Y;
			const float trackH = sy1 - sy0;
			const float thumbH = std::max(20.f, trackH * ((float)rTxt.getHeight() / totalH));
			const float thumbY = sy0 + (trackH - thumbH) * (DC.insp_scroll / DC.insp_max_scroll);
			RectV(cx - halfW, sy0, cx + halfW, sy1, SColor(sbHov ? 80 : 50, 180, 190, 210), SColor(sbHov ? 80 : 50, 180, 190, 210));
			RectV(cx - halfW, thumbY, cx + halfW, thumbY + thumbH,
				  sbHov ? SColor(240, 248, 212, 104) : SColor(195, 232, 186, 78),
				  sbHov ? SColor(240, 212, 164, 58) : SColor(195, 192, 148, 52));
		} else {
			DC.insp_track_rect = irr::core::recti(0, 0, 0, 0);
		}
	}
}

void DibujarCabeceraSeccion(int kind, int total, const std::wstring& sizeStr, int c1, int c2, int c3, int c4, int c5) {
	auto g = mainGame;
	int y0 = 54, y1 = 78;
	std::wstring titulo;
	SColor acento(255, 232, 184, 72);
	SColor countCol(255, 240, 244, 250);
	if(kind == 0) {
		y0 = 54; y1 = 78;
		titulo = L"MAIN DECK";
		acento = SColor(255, 232, 184, 72);
		if(total < 40) countCol = SColor(255, 248, 198, 86);
		else if(total > 60) countCol = SColor(255, 245, 96, 86);
		else countCol = SColor(255, 108, 232, 168);
	} else if(kind == 1) {
		y0 = 392; y1 = 414;
		titulo = L"EXTRA DECK";
		acento = SColor(255, 174, 118, 238);
		if(total > 15) countCol = SColor(255, 245, 96, 86);
	} else {
		y0 = 510; y1 = 532;
		titulo = L"SIDE DECK";
		acento = SColor(255, 86, 190, 236);
		if(total > 15) countCol = SColor(255, 245, 96, 86);
	}

	const float s = (float)g->driver->getScreenSize().Height / 640.f;
	const auto r = g->Resize(248, y0, 728, y1);
	const float rx0 = (float)r.UpperLeftCorner.X, ry0 = (float)r.UpperLeftCorner.Y;
	const float rx1 = (float)r.LowerRightCorner.X, ry1 = (float)r.LowerRightCorner.Y;
	if(!PillSDF(rx0, ry0, rx1, ry1, SColor(200, 22, 27, 42), SColor(220, 13, 17, 28),
				SColor(115, acento.getRed(), acento.getGreen(), acento.getBlue()), 7.f * s, std::max(1.f, s), 0.30f)) {
		RectV(rx0, ry0, rx1, ry1, SColor(220, 22, 26, 38), SColor(225, 14, 17, 26));
		Contorno(rx0, ry0, rx1 - 1, ry1 - 1, 1, SColor(65, acento.getRed(), acento.getGreen(), acento.getBlue()));
	}
	if(!PillSDF(rx0 + 3.f * s, ry0 + 4.f * s, rx0 + 6.5f * s, ry1 - 4.f * s, acento, Oscuro(acento, 0.72f), SColor(0, 0, 0, 0), 1.8f * s, 0.f, 0.f))
		RectV(rx0, ry0, rx0 + 3.f, ry1, acento, acento);

	if(fMini) {
		Texto(fMini, titulo, g->Resize(258, y0, 340, y1), SColor(235, 224, 218, 200), false);
		const std::wstring cntFull = g->is_siding ? sizeStr : (sizeStr + (kind == 0 ? L" / 60" : L" / 15"));
		Texto(fMini, cntFull, g->Resize(336, y0, 412, y1), countCol, false);

		if((kind == 0 || kind == 2) && total > 0) {
			const auto rBar = g->Resize(416, y0 + 8, 526, y1 - 8);
			const float bx0 = (float)rBar.UpperLeftCorner.X, by0 = (float)rBar.UpperLeftCorner.Y;
			const float bw = (float)rBar.getWidth(), by1 = (float)rBar.LowerRightCorner.Y;
			RectV(bx0, by0, bx0 + bw, by1, SColor(180, 10, 12, 18), SColor(180, 10, 12, 18));
			const float fM = (float)c1 / (float)total;
			const float fS = (float)c2 / (float)total;
			const float fT = (float)c3 / (float)total;
			float cx = bx0;
			if(fM > 0) { RectV(cx, by0, cx + bw * fM, by1, SColor(250, 232, 148, 64), SColor(250, 196, 112, 38)); cx += bw * fM; }
			if(fS > 0) { RectV(cx, by0, cx + bw * fS, by1, SColor(250, 58, 194, 142), SColor(250, 36, 152, 106)); cx += bw * fS; }
			if(fT > 0) { RectV(cx, by0, cx + bw * fT, by1, SColor(250, 212, 84, 162), SColor(250, 162, 52, 118)); }
		}

		std::wstring resumen;
		if(kind == 0 || kind == 2) {
			resumen = epro::format(L"{} {}  ·  {} {}  ·  {} {}",
								   Tr(L"M", L"M"), c1, Tr(L"S", L"Mag"), c2, Tr(L"T", L"Tra"), c3);
		} else {
			resumen = epro::format(L"Fus {}  ·  Xyz {}  ·  {} {}  ·  Lnk {}", c1, c2, Tr(L"Syn", L"Sin"), c3, c4);
			if(c5 > 0) resumen += epro::format(L"  ·  Rit {}", c5);
		}
		const int tw = AnchoTexto(fMini, resumen);
		Texto(fMini, resumen, irr::core::recti(r.LowerRightCorner.X - tw - 10, r.UpperLeftCorner.Y, r.LowerRightCorner.X - 6, r.LowerRightCorner.Y),
			  SColor(200, 196, 202, 218), false);
	}
}

void DibujarZonaMazoCentral() {
	auto g = mainGame;
	const auto& deck = g->deckBuilder.GetCurrentDeck();
	auto GetSizeStr = [&](const Deck::Vector& d, const Deck::Vector& pre) -> std::wstring {
		return g->is_siding ? epro::format(L"{} ({})", d.size(), pre.size()) : epro::to_wstring(d.size());
	};

	auto CajaCanvas = [&](int y0, int y1) {
		const auto r = g->Resize(248, y0, 728, y1);
		if(!PanelVidrio((float)r.UpperLeftCorner.X, (float)r.UpperLeftCorner.Y, (float)r.LowerRightCorner.X, (float)r.LowerRightCorner.Y,
						SColor(158, 13, 17, 28), SColor(186, 8, 11, 19), SColor(78, 162, 180, 216), 8.f, 1.f, 0.65f)) {
			RectV((float)r.UpperLeftCorner.X, (float)r.UpperLeftCorner.Y, (float)r.LowerRightCorner.X, (float)r.LowerRightCorner.Y,
				  SColor(205, 13, 16, 25), SColor(218, 9, 11, 18));
			Contorno((float)r.UpperLeftCorner.X, (float)r.UpperLeftCorner.Y, (float)r.LowerRightCorner.X - 1, (float)r.LowerRightCorner.Y - 1, 1, SColor(58, 150, 165, 198));
		}
	};

	DibujarCabeceraSeccion(0, (int)deck.main.size(), GetSizeStr(deck.main, gdeckManager->pre_deck.main),
						   g->deckBuilder.main_monster_count, g->deckBuilder.main_spell_count, g->deckBuilder.main_trap_count, 0, 0);
	CajaCanvas(78, 382);
	{
		const int n = (int)deck.main.size();
		const int perRow = (n > 40) ? ((n - 41) / 4 + 11) : 10;
		const float dx = (float)(DK_MAIN_X1 - DK_MAIN_X0 - DK_CARD_W) / (float)(perRow - 1);
		for(int i = 0; i < n; ++i) {
			const int x = DK_MAIN_X0 + (int)((i % perRow) * dx);
			const int y = DK_MAIN_Y0 + (i / perRow) * DK_ROW_STEP;
			const bool hov = (g->deckBuilder.hovered_pos == 1 && g->deckBuilder.hovered_seq == i);
			DibujarCartaGrid(deck.main[i], g->Resize(x, y, x + DK_CARD_W, y + DK_CARD_H), g->deckBuilder.filterList, nullptr, true, hov);
		}
	}

	DibujarCabeceraSeccion(1, (int)deck.extra.size(), GetSizeStr(deck.extra, gdeckManager->pre_deck.extra),
						   g->deckBuilder.extra_fusion_count, g->deckBuilder.extra_xyz_count, g->deckBuilder.extra_synchro_count,
						   g->deckBuilder.extra_link_count, g->deckBuilder.extra_rush_ritual_count);
	CajaCanvas(414, 500);
	{
		const int n = (int)deck.extra.size();
		const float dx = (n <= 10) ? ((float)(DK_MAIN_X1 - DK_MAIN_X0 - DK_CARD_W) / 9.f) : ((float)(DK_MAIN_X1 - DK_MAIN_X0 - DK_CARD_W) / (float)(n - 1));
		for(int i = 0; i < n; ++i) {
			const int x = DK_MAIN_X0 + (int)(i * dx);
			const bool hov = (g->deckBuilder.hovered_pos == 2 && g->deckBuilder.hovered_seq == i);
			DibujarCartaGrid(deck.extra[i], g->Resize(x, DK_EXTRA_Y0, x + DK_CARD_W, DK_EXTRA_Y0 + DK_CARD_H), g->deckBuilder.filterList, nullptr, true, hov);
		}
	}

	DibujarCabeceraSeccion(2, (int)deck.side.size(), GetSizeStr(deck.side, gdeckManager->pre_deck.side),
						   g->deckBuilder.side_monster_count, g->deckBuilder.side_spell_count, g->deckBuilder.side_trap_count, 0, 0);
	CajaCanvas(532, 630);
	{
		const int n = (int)deck.side.size();
		const float dx = (n <= 10) ? ((float)(DK_MAIN_X1 - DK_MAIN_X0 - DK_CARD_W) / 9.f) : ((float)(DK_MAIN_X1 - DK_MAIN_X0 - DK_CARD_W) / (float)(n - 1));
		for(int i = 0; i < n; ++i) {
			const int x = DK_MAIN_X0 + (int)(i * dx);
			const bool hov = (g->deckBuilder.hovered_pos == 3 && g->deckBuilder.hovered_seq == i);
			DibujarCartaGrid(deck.side[i], g->Resize(x, DK_SIDE_Y0, x + DK_CARD_W, DK_SIDE_Y0 + DK_CARD_H), g->deckBuilder.filterList, nullptr, true, hov);
		}
	}
}

void DibujarCatalogoDerecho(float dt) {
	auto g = mainGame;
	const auto R = g->Resize(738, 54, 1014, 630);
	if(!PanelVidrio((float)R.UpperLeftCorner.X, (float)R.UpperLeftCorner.Y, (float)R.LowerRightCorner.X, (float)R.LowerRightCorner.Y,
					SColor(170, 15, 19, 32), SColor(202, 9, 12, 22), SColor(106, 216, 178, 84), 10.f, 1.f, 0.90f)) {
		RectV((float)R.UpperLeftCorner.X, (float)R.UpperLeftCorner.Y, (float)R.LowerRightCorner.X, (float)R.LowerRightCorner.Y,
			  SColor(226, 15, 19, 30), SColor(238, 9, 12, 20));
		Contorno((float)R.UpperLeftCorner.X, (float)R.UpperLeftCorner.Y, (float)R.LowerRightCorner.X - 1, (float)R.LowerRightCorner.Y - 1, 1, SColor(78, 212, 174, 78));
	}

	const auto& res = g->deckBuilder.results;
	if(fMini) {
		const std::wstring cnt = epro::format(L"{} {}", res.size(), Tr(L"cards", L"cartas"));
		Texto(fMini, cnt, g->Resize(746, 143, 902, 160), SColor(195, 190, 198, 216), false);
	}
	const auto rSep = g->Resize(744, 161, 1008, 162);
	RectH((float)rSep.UpperLeftCorner.X, (float)rSep.UpperLeftCorner.Y, (float)rSep.LowerRightCorner.X, (float)rSep.LowerRightCorner.Y,
		  SColor(85, 224, 180, 78), SColor(15, 224, 180, 78));

	std::unordered_map<uint32_t, int> copias;
	const auto& dk = g->deckBuilder.GetCurrentDeck();
	for(const auto* c : dk.main) if(c) ++copias[c->code];
	for(const auto* c : dk.extra) if(c) ++copias[c->code];
	for(const auto* c : dk.side) if(c) ++copias[c->code];

	const int totalRows = ((int)res.size() + DK_GRID_COLS - 1) / DK_GRID_COLS;
	const float totalVirtualH = (float)(totalRows * DK_GRID_DY);
	const float viewVirtualH = (float)(DK_GRID_Y1 - DK_GRID_Y0);
	DC.grid_max_scroll = std::max(0.f, totalVirtualH - viewVirtualH);
	DC.grid_scroll_obj = std::min(std::max(DC.grid_scroll_obj, 0.f), DC.grid_max_scroll);
	if(DC.dragging_grid_scroll)
		DC.grid_scroll = DC.grid_scroll_obj;
	else
		DC.grid_scroll += (DC.grid_scroll_obj - DC.grid_scroll) * std::min(1.f, dt / 65.f);

	const irr::core::recti clip = g->Resize(DK_GRID_X0 - 2, DK_GRID_Y0, DK_GRID_X1 + 2, DK_GRID_Y1);
	const int firstRow = std::max(0, (int)(DC.grid_scroll / DK_GRID_DY) - 1);
	const int lastRow = std::min(totalRows - 1, firstRow + 7);
	const bool fastScroll = std::fabs(DC.grid_scroll_obj - DC.grid_scroll) > 380.f;

	for(int row = firstRow; row <= lastRow; ++row) {
		for(int col = 0; col < DK_GRID_COLS; ++col) {
			const int idx = row * DK_GRID_COLS + col;
			if(idx >= (int)res.size())
				break;
			const int vx = DK_GRID_X0 + col * DK_GRID_DX;
			const int vy = DK_GRID_Y0 + row * DK_GRID_DY - (int)DC.grid_scroll;
			const auto cardRect = g->Resize(vx, vy, vx + DK_GRID_CW, vy + DK_GRID_CH);
			const bool hov = (g->deckBuilder.hovered_pos == 4 && g->deckBuilder.hovered_seq == idx);
			DibujarCartaGrid(res[idx], cardRect, g->deckBuilder.filterList, &clip, !fastScroll, hov);

			auto it = copias.find(res[idx]->code);
			if(it != copias.end() && it->second > 0 && fMini) {
				const int cnt = it->second;
				const std::wstring btxt = epro::format(L"×{}", cnt);
				const int pw = std::max(g->Scale(20), AnchoTexto(fMini, btxt) + g->Scale(8));
				const int ph = g->Scale(15);
				const int bx1 = cardRect.LowerRightCorner.X - g->Scale(2);
				const int by1 = cardRect.LowerRightCorner.Y - g->Scale(2);
				const int bx0 = bx1 - pw, by0 = by1 - ph;
				if(by0 >= clip.UpperLeftCorner.Y && by1 <= clip.LowerRightCorner.Y) {
					const float s = (float)g->driver->getScreenSize().Height / 640.f;
					const SColor bg = (cnt >= 3) ? SColor(245, 240, 192, 68) : SColor(240, 68, 166, 240);
					const SColor tc = (cnt >= 3) ? SColor(255, 18, 14, 10) : SColor(255, 250, 252, 255);
					if(!PillSDF((float)bx0, (float)by0, (float)bx1, (float)by1, bg, Oscuro(bg, 0.72f), SColor(240, 255, 244, 194), 5.5f * s, std::max(1.f, s), 0.45f)) {
						RectV((float)bx0, (float)by0, (float)bx1, (float)by1, bg, Oscuro(bg, 0.72f));
						Contorno((float)bx0, (float)by0, (float)bx1 - 1, (float)by1 - 1, 1, SColor(240, 255, 240, 182));
					}
					Texto(fMini, btxt, irr::core::recti(bx0, by0, bx1, by1), tc, true);
				}
			}
		}
	}

	if(DC.grid_max_scroll > 0.f) {
		const auto rTr = g->Resize(1004, DK_GRID_Y0 + 2, 1014, DK_GRID_Y1 - 2);
		const bool sbHov = DC.dragging_grid_scroll || (DC.popup == DP_NONE && rTr.isPointInside(DC.mouse));
		const float cx = (float)(rTr.UpperLeftCorner.X + rTr.LowerRightCorner.X) * 0.5f;
		const float halfW = sbHov ? g->Scale(3.f) : g->Scale(2.f);
		const float sy0 = (float)rTr.UpperLeftCorner.Y, sy1 = (float)rTr.LowerRightCorner.Y;
		const float th = sy1 - sy0;
		const float bh = std::max(24.f, th * (viewVirtualH / totalVirtualH));
		const float by = sy0 + (th - bh) * (DC.grid_scroll / DC.grid_max_scroll);
		RectV(cx - halfW, sy0, cx + halfW, sy1, SColor(sbHov ? 85 : 55, 160, 175, 205), SColor(sbHov ? 85 : 55, 160, 175, 205));
		RectV(cx - halfW, by, cx + halfW, by + bh,
			  sbHov ? SColor(245, 250, 214, 108) : SColor(210, 232, 186, 78),
			  sbHov ? SColor(245, 218, 168, 62) : SColor(210, 188, 142, 48));
	}
}

irr::core::recti RectPopupActual() {
	auto g = mainGame;
	switch(DC.popup) {
	case DP_DECKS:      return g->Resize(100, 42, 354, 420);
	case DP_BANLIST:    return g->Resize(302, 42, 542, 400);
	case DP_MORE:       return g->Resize(808, 42, 1014, 266);
	case DP_SAVE_AS:
	case DP_RENAME:     return g->Resize(352, 240, 672, 370);
	case DP_ADV_FILTER: return g->Resize(196, 76, 828, 558);
	default:            return irr::core::recti(0, 0, 0, 0);
	}
}

// Abre el buscador nativo de archivos del sistema filtrado a .ydk y .ydke (seleccion multiple)
std::vector<std::wstring> AbrirSelectorArchivosMazo() {
	std::vector<std::wstring> rutas;
#if EDOPRO_MACOS
	const bool es = EsEspanol();
	const auto raw = EDOPRO_OpenDeckFilesDialog(
		es ? "Importar mazo(s)" : "Import Deck(s)",
		es ? "Selecciona uno o más archivos de mazo de EDOPro (.ydk, .ydke)" : "Select one or more EDOPro deck files (.ydk, .ydke)",
		es ? "Importar" : "Import");
	rutas.reserve(raw.size());
	for(const auto& p : raw) {
		if(!p.empty())
			rutas.push_back(BufferIO::DecodeUTF8(p));
	}
#elif defined(_WIN32)
	const bool es = EsEspanol();
	std::vector<wchar_t> buf(65536, L'\0');
	OPENFILENAMEW ofn{};
	ofn.lStructSize = sizeof(ofn);
	ofn.lpstrFilter = es
		? L"Mazos de EDOPro (*.ydk;*.ydke)\0*.ydk;*.ydke\0Mazos YDK (*.ydk)\0*.ydk\0Enlaces YDKE (*.ydke)\0*.ydke\0\0"
		: L"EDOPro Decks (*.ydk;*.ydke)\0*.ydk;*.ydke\0YDK Decks (*.ydk)\0*.ydk\0YDKE Files (*.ydke)\0*.ydke\0\0";
	ofn.lpstrFile = buf.data();
	ofn.nMaxFile = (DWORD)buf.size();
	ofn.lpstrTitle = es ? L"Importar mazo(s)" : L"Import Deck(s)";
	ofn.Flags = OFN_ALLOWMULTISELECT | OFN_EXPLORER | OFN_FILEMUSTEXIST | OFN_HIDEREADONLY | OFN_NOCHANGEDIR;
	if(GetOpenFileNameW(&ofn)) {
		const wchar_t* p = buf.data();
		const std::wstring dir = p;
		p += dir.size() + 1;
		if(*p == L'\0') {
			rutas.push_back(dir);
		} else {
			while(*p) {
				const std::wstring fname = p;
				rutas.push_back(dir + L"\\" + fname);
				p += fname.size() + 1;
			}
		}
	}
#else
	if(FILE* fp = popen("zenity --file-selection --multiple --separator='\n' --file-filter='EDOPro Decks | *.ydk *.ydke' 2>/dev/null", "r")) {
		char line[4096];
		while(fgets(line, sizeof(line), fp)) {
			std::string s(line);
			while(!s.empty() && (s.back() == '\n' || s.back() == '\r'))
				s.pop_back();
			if(!s.empty())
				rutas.push_back(BufferIO::DecodeUTF8(s));
		}
		pclose(fp);
	}
#endif
	return rutas;
}

bool CargarArchivoMazoExterno(const std::wstring& ruta, Deck& out) {
	out.clear();
	const auto ext = Utils::GetFileExtension(ruta);
	if(ext == L"ydk") {
		if(!DeckManager::LoadDeckFromFile(Utils::ToPathString(ruta), out, true))
			return false;
		return !(out.main.empty() && out.extra.empty() && out.side.empty());
	}
	if(ext == L"ydke") {
		FileStream fs{ Utils::ToPathString(ruta), FileStream::in };
		if(!fs.good())
			return false;
		std::string raw((std::istreambuf_iterator<char>(fs)), std::istreambuf_iterator<char>());
		if(raw.size() >= 3 && (unsigned char)raw[0] == 0xEF && (unsigned char)raw[1] == 0xBB && (unsigned char)raw[2] == 0xBF)
			raw.erase(0, 3);
		std::wstring content = BufferIO::DecodeUTF8(raw);
		const auto pos = content.find(L"ydke://");
		if(pos != std::wstring::npos) {
			size_t end = pos;
			while(end < content.size() && content[end] != L' ' && content[end] != L'\t' && content[end] != L'\r' && content[end] != L'\n')
				++end;
			const std::wstring token = content.substr(pos, end - pos);
			DeckManager::ImportDeckBase64(out, token.c_str());
		} else {
			auto isWs = [](wchar_t c) { return c == L' ' || c == L'\t' || c == L'\r' || c == L'\n'; };
			size_t b = 0, e = content.size();
			while(b < e && isWs(content[b])) ++b;
			while(e > b && isWs(content[e - 1])) --e;
			if(b < e)
				DeckManager::ImportDeckBase64Omega(out, epro::wstringview(content.data() + b, e - b));
		}
		return !(out.main.empty() && out.extra.empty() && out.side.empty());
	}
	return false;
}

std::wstring SanitizarNombreMazo(const std::wstring& crudo) {
	std::wstring limpio;
	limpio.reserve(crudo.size());
	for(wchar_t c : crudo) {
		if(c < 32 || c == L'<' || c == L'>' || c == L':' || c == L'"' || c == L'/' || c == L'\\' || c == L'|' || c == L'?' || c == L'*')
			continue;
		limpio.push_back(c);
	}
	while(!limpio.empty() && (limpio.front() == L' ' || limpio.front() == L'\t'))
		limpio.erase(limpio.begin());
	while(!limpio.empty() && (limpio.back() == L' ' || limpio.back() == L'\t' || limpio.back() == L'.'))
		limpio.pop_back();
	if(limpio.empty())
		limpio = Tr(L"Imported Deck", L"Mazo importado");
	return limpio;
}

std::wstring NombreMazoUnico(const std::wstring& baseRaw, const std::vector<std::wstring>& recienCreados) {
	auto g = mainGame;
	const std::wstring base = SanitizarNombreMazo(baseRaw);
	auto existe = [&](const std::wstring& cand) -> bool {
		if(g && g->cbDBDecks) {
			for(irr::u32 i = 0; i < g->cbDBDecks->getItemCount(); ++i) {
				const wchar_t* item = g->cbDBDecks->getItem(i);
				if(item && Utils::EqualIgnoreCase<epro::wstringview>(cand, item))
					return true;
			}
		}
		for(const auto& prev : recienCreados) {
			if(Utils::EqualIgnoreCase<epro::wstringview>(cand, prev))
				return true;
		}
		return Utils::FileExists(epro::format(EPRO_TEXT("./deck/{}.ydk"), Utils::ToPathString(cand)));
	};
	if(!existe(base))
		return base;
	for(int n = 2; n < 1000; ++n) {
		const std::wstring cand = epro::format(L"{} ({})", base, n);
		if(!existe(cand))
			return cand;
	}
	return epro::format(L"{} ({})", base, (unsigned)std::time(nullptr));
}

void ImportarMazosDesdeArchivos() {
	auto g = mainGame;
	if(!g || g->is_siding)
		return;
	DC.popup = DP_NONE;
	SincronizarWidgetsDeck();

	const auto rutas = AbrirSelectorArchivosMazo();
	if(rutas.empty())
		return;

	Utils::MakeDirectory(EPRO_TEXT("./deck"));
	std::vector<std::wstring> recienCreados;
	std::wstring ultimoNombre;
	int importados = 0;
	int fallidos = 0;

	for(const auto& ruta : rutas) {
		Deck tmp;
		if(!CargarArchivoMazoExterno(ruta, tmp)) {
			++fallidos;
			continue;
		}
		const std::wstring stem = Utils::GetFileName(ruta);
		const std::wstring finalName = NombreMazoUnico(stem, recienCreados);
		if(DeckManager::SaveDeck(Utils::ToPathString(finalName), tmp)) {
			recienCreados.push_back(finalName);
			ultimoNombre = finalName;
			++importados;
		} else {
			++fallidos;
		}
	}

	if(importados > 0) {
		SonidoUltra("ui_confirm", 80.f);
		gGameConfig->lastdeck = ultimoNombre;
		if(g->cbDBDecks) {
			g->RefreshDeck(g->cbDBDecks);
			DispararComboDeck(g->cbDBDecks);
		}
		const auto& loaded = g->deckBuilder.GetCurrentDeck();
		if(!loaded.main.empty())
			g->ShowCardInfo(loaded.main[0]->code);
		else if(!loaded.extra.empty())
			g->ShowCardInfo(loaded.extra[0]->code);
		else if(!loaded.side.empty())
			g->ShowCardInfo(loaded.side[0]->code);
		if(importados == 1 && fallidos == 0) {
			MostrarToast(epro::format(L"{}: {}", Tr(L"Deck imported", L"Mazo importado"), ultimoNombre));
		} else if(fallidos == 0) {
			MostrarToast(epro::format(Tr(L"Imported {} decks", L"Se importaron {} mazos"), importados));
		} else {
			MostrarToast(epro::format(Tr(L"Imported {} decks ({} skipped)", L"Importados {} mazos ({} omitidos)"), importados, fallidos));
		}
	} else if(fallidos > 0) {
		MostrarToast(Tr(L"Could not import selected deck file(s)", L"No se pudo importar el archivo de mazo"));
	}
}

void DibujarTooltipImportar() {
	auto g = mainGame;
	if(!g || g->is_siding || !fMini || DC.popup != DP_NONE || HayModalEDOProAbierto())
		return;
	const auto rBtn = g->Resize(768, 8, 850, 38);
	if(!rBtn.isPointInside(DC.mouse))
		return;
	const std::wstring t1 = Tr(L"Import deck from file", L"Importar mazo desde archivo");
	const std::wstring t2 = Tr(L"Choose one or more .ydk / .ydke files", L"Elige uno o más archivos .ydk / .ydke");
	const int pad = g->Scale(10);
	const int tw = std::max(AnchoTexto(fMini, t1), AnchoTexto(fMini, t2)) + pad * 2;
	const int lh = std::max(14, g->Scale(16));
	const int th = lh * 2 + pad * 2;
	const auto sz = g->driver->getScreenSize();
	int tx = (rBtn.UpperLeftCorner.X + rBtn.LowerRightCorner.X - tw) / 2;
	tx = std::max(g->Scale(8), std::min(tx, (int)sz.Width - tw - g->Scale(8)));
	const int ty = rBtn.LowerRightCorner.Y + g->Scale(8);
	if(!PanelVidrio((float)tx, (float)ty, (float)(tx + tw), (float)(ty + th),
					SColor(220, 16, 22, 36), SColor(240, 10, 13, 24), SColor(200, 96, 206, 238), 9.f, 1.f, 0.94f)) {
		RectV((float)tx, (float)ty, (float)(tx + tw), (float)(ty + th), SColor(246, 16, 22, 36), SColor(250, 10, 13, 24));
		Contorno((float)tx, (float)ty, (float)(tx + tw - 1), (float)(ty + th - 1), 1, SColor(200, 96, 206, 238));
	}
	Texto(fMini, t1, irr::core::recti(tx + pad, ty + pad, tx + tw - pad, ty + pad + lh), SColor(255, 220, 244, 255), false);
	Texto(fMini, t2, irr::core::recti(tx + pad, ty + pad + lh, tx + tw - pad, ty + th - pad), SColor(225, 184, 198, 222), false);
}

void DibujarDropdownsDeck(float dt) {
	auto g = mainGame;
	if(!fMini)
		return;
	const auto R = RectPopupActual();
	const float X0 = (float)R.UpperLeftCorner.X, Y0 = (float)R.UpperLeftCorner.Y;
	const float X1 = (float)R.LowerRightCorner.X, Y1 = (float)R.LowerRightCorner.Y;

	if(!PanelVidrio(X0, Y0, X1, Y1, SColor(218, 16, 20, 34), SColor(238, 9, 12, 22), SColor(210, 236, 192, 82), 10.f, 1.f, 0.94f)) {
		RectV(X0, Y0, X1, Y1, SColor(248, 19, 23, 35), SColor(252, 12, 15, 24));
		Contorno(X0, Y0, X1 - 1, Y1 - 1, 1, SColor(190, 224, 180, 74));
	}

	if(DC.popup == DP_DECKS || DC.popup == DP_BANLIST) {
		auto* cb = (DC.popup == DP_DECKS) ? g->cbDBDecks : g->cbDBLFList;
		if(!cb) return;
		const int n = (int)cb->getItemCount();
		const int sel = cb->getSelected();
		const int rowH = std::max(24, g->ResizeY(26));
		const int sbPad = g->Scale(14);
		const irr::core::recti clip(R.UpperLeftCorner.X + 4, R.UpperLeftCorner.Y + 6, R.LowerRightCorner.X - sbPad, R.LowerRightCorner.Y - 6);
		const float totalH = (float)(n * rowH);
		DC.pop_max_scroll = std::max(0.f, totalH - (float)clip.getHeight());
		DC.pop_scroll_obj = std::min(std::max(DC.pop_scroll_obj, 0.f), DC.pop_max_scroll);
		if(DC.dragging_pop_scroll)
			DC.pop_scroll = DC.pop_scroll_obj;
		else
			DC.pop_scroll += (DC.pop_scroll_obj - DC.pop_scroll) * std::min(1.f, dt / 65.f);

		for(int i = 0; i < n; ++i) {
			const int y = clip.UpperLeftCorner.Y + i * rowH - (int)DC.pop_scroll;
			if(y + rowH < clip.UpperLeftCorner.Y || y > clip.LowerRightCorner.Y)
				continue;
			const irr::core::recti itemR(clip.UpperLeftCorner.X, y, clip.LowerRightCorner.X, y + rowH - 2);
			irr::core::recti visR = itemR;
			visR.clipAgainst(clip);
			if(visR.getHeight() <= 0) continue;
			const float s = (float)g->driver->getScreenSize().Height / 640.f;
			const bool hov = !DC.dragging_pop_scroll && visR.isPointInside(DC.mouse);
			if(i == sel || hov) {
				const SColor top = (i == sel) ? SColor(225, 112, 92, 42) : SColor(175, 42, 50, 72);
				const SColor bot = (i == sel) ? SColor(238, 72, 58, 26) : SColor(190, 26, 32, 50);
				const SColor bdr = (i == sel) ? SColor(230, 240, 196, 82) : SColor(90, 150, 170, 204);
				if(!PillSDF((float)visR.UpperLeftCorner.X, (float)visR.UpperLeftCorner.Y, (float)visR.LowerRightCorner.X, (float)visR.LowerRightCorner.Y, top, bot, bdr, 6.f * s, std::max(1.f, s), 0.35f))
					RectV((float)visR.UpperLeftCorner.X, (float)visR.UpperLeftCorner.Y, (float)visR.LowerRightCorner.X, (float)visR.LowerRightCorner.Y, top, bot);
			}
			const wchar_t* sTxt = cb->getItem(i);
			const std::wstring lbl = (i == sel ? L"✓  " : L"    ") + std::wstring(sTxt ? sTxt : L"");
			const SColor tc = (i == sel) ? SColor(255, 255, 244, 206) : SColor(240, 232, 235, 244);
			Texto(fMini, lbl, itemR, tc, false, &clip);
		}
		if(DC.pop_max_scroll > 0.f) {
			const float sx0 = (float)(R.LowerRightCorner.X - g->Scale(9));
			const float sx1 = (float)(R.LowerRightCorner.X - g->Scale(4));
			const float sy0 = (float)(R.UpperLeftCorner.Y + 6);
			const float sy1 = (float)(R.LowerRightCorner.Y - 6);
			const float th = sy1 - sy0;
			const float bh = std::max(24.f, th * ((float)clip.getHeight() / totalH));
			const float by = sy0 + (th - bh) * (DC.pop_scroll / DC.pop_max_scroll);
			const bool sbHov = DC.dragging_pop_scroll || (DC.mouse.X >= R.LowerRightCorner.X - sbPad && DC.mouse.X <= R.LowerRightCorner.X && DC.mouse.Y >= (int)sy0 && DC.mouse.Y <= (int)sy1);
			RectV(sx0, sy0, sx1, sy1, SColor(65, 160, 175, 205), SColor(65, 160, 175, 205));
			RectV(sx0, by, sx1, by + bh,
				  sbHov ? SColor(245, 248, 210, 104) : SColor(210, 232, 186, 78),
				  sbHov ? SColor(245, 214, 164, 58) : SColor(210, 188, 142, 48));
		}
	} else if(DC.popup == DP_MORE) {
		const wchar_t* items[] = {
			Tr(L"Save deck as...", L"Guardar como..."),
			Tr(L"Rename deck...", L"Renombrar mazo..."),
			Tr(L"Clear deck", L"Limpiar mazo"),
			Tr(L"Delete deck", L"Eliminar mazo"),
			Tr(L"Import / Export YDKE", L"Importar / Exportar YDKE"),
			Tr(L"Hand Test settings", L"Ajustes de Probar Mano"),
			Tr(L"Advanced filters", L"Filtros avanzados")
		};
		const float s = (float)g->driver->getScreenSize().Height / 640.f;
		const int rowH = (R.getHeight() - 12) / 7;
		for(int i = 0; i < 7; ++i) {
			const irr::core::recti ir(R.UpperLeftCorner.X + 6, R.UpperLeftCorner.Y + 6 + i * rowH, R.LowerRightCorner.X - 6, R.UpperLeftCorner.Y + 6 + (i + 1) * rowH - 2);
			const bool hov = ir.isPointInside(DC.mouse);
			if(hov) {
				const SColor top = (i == 3) ? SColor(205, 178, 52, 62) : SColor(185, 42, 50, 72);
				const SColor bot = (i == 3) ? SColor(220, 124, 32, 40) : SColor(200, 26, 32, 50);
				const SColor bdr = (i == 3) ? SColor(235, 248, 124, 134) : SColor(140, 236, 192, 82);
				if(!PillSDF((float)ir.UpperLeftCorner.X, (float)ir.UpperLeftCorner.Y, (float)ir.LowerRightCorner.X, (float)ir.LowerRightCorner.Y, top, bot, bdr, 6.5f * s, std::max(1.f, s), 0.35f))
					RectV((float)ir.UpperLeftCorner.X, (float)ir.UpperLeftCorner.Y, (float)ir.LowerRightCorner.X, (float)ir.LowerRightCorner.Y, top, bot);
			}
			const SColor tc = (i == 3) ? SColor(255, 248, 146, 140) : SColor(242, 234, 238, 248);
			Texto(fMini, items[i], irr::core::recti(ir.UpperLeftCorner.X + 10, ir.UpperLeftCorner.Y, ir.LowerRightCorner.X - 6, ir.LowerRightCorner.Y), tc, false);
		}
	}
}

void DibujarModalFiltroAvanzadoContenido() {
	auto g = mainGame;
	ConstruirChipsFiltroAvanzado();
	const auto R = RectPopupActual();
	(void)R;

	// Cabecera y divisores
	if(fPan)
		Texto(fPan, Tr(L"Advanced Filters", L"Filtros avanzados"), g->Resize(214, 86, 560, 114), SColor(255, 248, 240, 214), false);
	const auto rLine = g->Resize(214, 120, 810, 121);
	RectH((float)rLine.UpperLeftCorner.X, (float)rLine.UpperLeftCorner.Y, (float)rLine.LowerRightCorner.X, (float)rLine.LowerRightCorner.Y,
		  SColor(110, 230, 184, 74), SColor(20, 230, 184, 74));

	if(fMini) {
		const SColor lblCol(215, 172, 184, 212);
		Texto(fMini, Tr(L"CATEGORY", L"CATEGORÍA"), g->Resize(214, 128, 420, 144), lblCol, false);
		Texto(fMini, Tr(L"SUBTYPE", L"SUBTIPO"), g->Resize(214, 178, 420, 194), lblCol, false);
		Texto(fMini, Tr(L"ATTRIBUTE", L"ATRIBUTO"), g->Resize(214, 258, 420, 274), lblCol, false);
		Texto(fMini, Tr(L"LEVEL / RANK / LINK", L"NIVEL / RANGO / LINK"), g->Resize(214, 314, 480, 330), lblCol, false);
		Texto(fMini, Tr(L"BANLIST / FORMAT", L"BANLIST / FORMATO"), g->Resize(214, 370, 480, 386), lblCol, false);
		Texto(fMini, Tr(L"STATS & EXTRA  (supports =, >=, <=, >, <, ?)", L"ESTADÍSTICAS Y EXTRAS  (soporta =, >=, <=, >, <, ?)"),
			  g->Resize(214, 444, 740, 462), lblCol, false);

		// Etiquetas ATK / DEF / Scale junto a los 3 inputs de Irrlicht
		Texto(fMini, L"ATK", g->Resize(214, 472, 246, 496), SColor(240, 235, 188, 86), false);
		Texto(fMini, L"DEF", g->Resize(338, 472, 370, 496), SColor(240, 128, 178, 242), false);
		Texto(fMini, Tr(L"Scale", L"Esc."), g->Resize(462, 472, 496, 496), SColor(240, 96, 206, 176), false);
	}

	// Marcos limpios alrededor de los 3 inputs
	auto MarcoInput = [&](int x0, int x1) {
		const auto ri = g->Resize(x0, 471, x1, 497);
		Contorno((float)ri.UpperLeftCorner.X, (float)ri.UpperLeftCorner.Y, (float)ri.LowerRightCorner.X - 1, (float)ri.LowerRightCorner.Y - 1, 1, SColor(140, 224, 180, 74));
	};
	MarcoInput(247, 329);
	MarcoInput(371, 453);
	MarcoInput(497, 539);

	for(const auto& c : DC.adv_chips)
		PintarPillRect(c.rect, c.label, c.accent, c.primary, c.active, c.rect.isPointInside(DC.mouse));
}

} // namespace

void DeckInit() {
	DC.activo = true;
	DC.popup = DP_NONE;
	DC.grid_scroll = DC.grid_scroll_obj = 0.f;
	DC.pop_scroll = DC.pop_scroll_obj = 0.f;
	DC.dragging_grid_scroll = false;
	DC.dragging_insp_scroll = false;
	DC.dragging_pop_scroll = false;
	DC.insp_code = 0;
	DC.toast_t = 0.f;
	SincronizarWidgetsDeck();
}

void DeckEnd() {
	DC.activo = false;
	DC.popup = DP_NONE;
	DC.botones.clear();
	DC.adv_chips.clear();
	RestaurarWidgetsDeck();
}

void DeckResetScroll() {
	DC.grid_scroll = DC.grid_scroll_obj = 0.f;
}

bool DeckEscape() {
	if(DC.popup != DP_NONE) {
		DC.popup = DP_NONE;
		SincronizarWidgetsDeck();
		return true;
	}
	return false;
}

bool DeckHitTest(int rx, int ry, int& out_pos, int& out_seq, uint32_t& out_code, int& out_is_lastcard) {
	auto g = mainGame;
	if(!g || !g->is_building || DC.popup != DP_NONE || HayModalEDOProAbierto())
		return false;

	const auto& deck = g->deckBuilder.GetCurrentDeck();
	const auto& res = g->deckBuilder.results;

	if(rx >= DK_GRID_X0 && rx <= DK_GRID_X1 && ry >= DK_GRID_Y0 && ry <= DK_GRID_Y1) {
		out_pos = 4;
		if(res.empty()) return true;
		const int col = (rx - DK_GRID_X0) / DK_GRID_DX;
		const int inCellX = (rx - DK_GRID_X0) % DK_GRID_DX;
		const int yAdj = (ry - DK_GRID_Y0) + (int)DC.grid_scroll;
		const int row = yAdj / DK_GRID_DY;
		const int inCellY = yAdj % DK_GRID_DY;
		if(col >= 0 && col < DK_GRID_COLS && row >= 0 && inCellX <= DK_GRID_CW && inCellY <= DK_GRID_CH) {
			const int idx = row * DK_GRID_COLS + col;
			if(idx >= 0 && idx < (int)res.size()) {
				out_seq = idx;
				out_code = res[idx]->code;
			}
		}
		return true;
	}

	if(rx < DK_MAIN_X0 || rx > DK_MAIN_X1)
		return false;

	if(ry >= DK_MAIN_Y0 && ry <= DK_MAIN_Y1) {
		out_pos = 1;
		const int n = (int)deck.main.size();
		if(n == 0) return true;
		const int perRow = (n > 40) ? ((n - 41) / 4 + 11) : 10;
		const float dx = (float)(DK_MAIN_X1 - DK_MAIN_X0 - DK_CARD_W) / (float)(perRow - 1);
		const int row = (ry - DK_MAIN_Y0) / DK_ROW_STEP;
		int col = perRow - 1;
		if(rx < DK_MAIN_X1 - DK_CARD_W)
			col = (int)((rx - DK_MAIN_X0) / dx);
		col = std::max(0, std::min(perRow - 1, col));
		int seq = row * perRow + col;
		if(seq >= n) {
			const int rowStart = row * perRow;
			if(rowStart >= n) return true;
			const int lastCol = n - 1 - rowStart;
			const float lastRight = lastCol * dx + DK_CARD_W;
			if((rx - DK_MAIN_X0) > lastRight) return true;
			seq = n - 1;
		}
		out_seq = seq;
		out_code = deck.main[seq]->code;
		return true;
	}

	if(ry >= DK_EXTRA_Y0 && ry <= DK_EXTRA_Y1) {
		out_pos = 2;
		const int n = (int)deck.extra.size();
		if(n == 0) return true;
		const float dx = (n <= 10) ? ((float)(DK_MAIN_X1 - DK_MAIN_X0 - DK_CARD_W) / 9.f) : ((float)(DK_MAIN_X1 - DK_MAIN_X0 - DK_CARD_W) / (float)(n - 1));
		int seq = n - 1;
		if(rx < DK_MAIN_X1 - DK_CARD_W)
			seq = (int)((rx - DK_MAIN_X0) / dx);
		if(seq < 0 || seq >= n) {
			if(seq >= n && (rx - DK_MAIN_X0) <= (n - 1) * dx + DK_CARD_W)
				seq = n - 1;
			else
				return true;
		}
		out_seq = seq;
		out_code = deck.extra[seq]->code;
		out_is_lastcard = (rx >= DK_MAIN_X1 - DK_CARD_W / 2) ? 1 : 0;
		return true;
	}

	if(ry >= DK_SIDE_Y0 && ry <= DK_SIDE_Y1) {
		out_pos = 3;
		const int n = (int)deck.side.size();
		if(n == 0) return true;
		const float dx = (n <= 10) ? ((float)(DK_MAIN_X1 - DK_MAIN_X0 - DK_CARD_W) / 9.f) : ((float)(DK_MAIN_X1 - DK_MAIN_X0 - DK_CARD_W) / (float)(n - 1));
		int seq = n - 1;
		if(rx < DK_MAIN_X1 - DK_CARD_W)
			seq = (int)((rx - DK_MAIN_X0) / dx);
		if(seq < 0 || seq >= n) {
			if(seq >= n && (rx - DK_MAIN_X0) <= (n - 1) * dx + DK_CARD_W)
				seq = n - 1;
			else
				return true;
		}
		out_seq = seq;
		out_code = deck.side[seq]->code;
		out_is_lastcard = (rx >= DK_MAIN_X1 - DK_CARD_W / 2) ? 1 : 0;
		return true;
	}

	return false;
}

void DrawModernDeckBuilder() {
	auto g = mainGame;
	if(!g || !g->is_building)
		return;
	TexturasHUD();
	TexturasPanel();
	FuentesHUD();
	FuentesPanel();
	SincronizarWidgetsDeck();
	ConstruirBotonesDeck();

	const float dt = (float)std::min<uint32_t>(g->delta_time, 50);
	const auto sz = g->driver->getScreenSize();
	const float W = (float)sz.Width, H = (float)sz.Height;

	const bool conBlur = shaders::HasBackdropBlur();
	RectV(0, 0, W, H, conBlur ? SColor(156, 10, 14, 24) : SColor(246, 11, 14, 23),
		  conBlur ? SColor(186, 6, 8, 16) : SColor(252, 6, 8, 14));
	Brillo({ W * 0.5f, 0.f }, W * 0.55f, SColor(24, 232, 184, 72));

	const auto rTop = g->Resize(0, 0, 1024, 46);
	if(!PanelVidrio(0, 0, W, (float)rTop.LowerRightCorner.Y, SColor(182, 14, 18, 30), SColor(206, 10, 13, 22), SColor(0, 0, 0, 0), 0.f, 1.f, 0.72f))
		RectV(0, 0, W, (float)rTop.LowerRightCorner.Y, SColor(245, 15, 18, 28), SColor(245, 11, 13, 21));
	RectH(0, (float)rTop.LowerRightCorner.Y - 1, W, (float)rTop.LowerRightCorner.Y, SColor(90, 224, 180, 74), SColor(35, 224, 180, 74));

	if(g->is_siding && fPan)
		Texto(fPan, Tr(L"SIDING MODE", L"MODO SIDING"), g->Resize(18, 8, 220, 38), SColor(255, 236, 192, 82), false);

	DibujarInspectorIzquierdo(dt);
	DibujarZonaMazoCentral();
	DibujarCatalogoDerecho(dt);

	const bool bloqueado = (DC.popup != DP_NONE) || HayModalEDOProAbierto();
	for(const auto& b : DC.botones)
		PintarPillRect(b.rect, b.label, b.accent, b.primary, b.active, !bloqueado && b.rect.isPointInside(DC.mouse));

	if(!bloqueado) {
		const float s = (float)g->driver->getScreenSize().Height / 640.f;
		const auto rs = g->Resize(743, 61, 939, 87);
		if(!PillSDF((float)rs.UpperLeftCorner.X, (float)rs.UpperLeftCorner.Y, (float)rs.LowerRightCorner.X, (float)rs.LowerRightCorner.Y,
					SColor(0, 0, 0, 0), SColor(0, 0, 0, 0), SColor(165, 236, 192, 82), 6.f * s, std::max(1.f, s), 0.15f))
			Contorno((float)rs.UpperLeftCorner.X, (float)rs.UpperLeftCorner.Y, (float)rs.LowerRightCorner.X - 1, (float)rs.LowerRightCorner.Y - 1, 1, SColor(145, 224, 180, 74));
	}

	// Fondo de modales que alojan inputs Irrlicht (se pinta antes de DrawGUI para que el EditBox quede encima)
	if(!HayModalEDOProAbierto() && (DC.popup == DP_SAVE_AS || DC.popup == DP_RENAME || DC.popup == DP_ADV_FILTER)) {
		RectV(0, 0, W, H, SColor(165, 4, 6, 12), SColor(190, 4, 6, 12));
		const auto R = RectPopupActual();
		if(!PanelVidrio((float)R.UpperLeftCorner.X, (float)R.UpperLeftCorner.Y, (float)R.LowerRightCorner.X, (float)R.LowerRightCorner.Y,
						SColor(212, 15, 19, 34), SColor(235, 9, 12, 22), SColor(215, 236, 192, 82), 12.f, 1.f, 0.96f))
			RectV((float)R.UpperLeftCorner.X, (float)R.UpperLeftCorner.Y, (float)R.LowerRightCorner.X, (float)R.LowerRightCorner.Y, SColor(248, 17, 21, 33), SColor(252, 11, 14, 22));
	}

	if(g->deckBuilder.is_draging && g->deckBuilder.dragging_pointer)
		g->DrawThumb(g->deckBuilder.dragging_pointer,
					 irr::core::vector2di(g->deckBuilder.dragx - g->Scale(CARD_THUMB_WIDTH / 2), g->deckBuilder.dragy - g->Scale(CARD_THUMB_HEIGHT / 2)),
					 g->deckBuilder.filterList, true);
}

void DrawDeckOverlay() {
	auto g = mainGame;
	if(!g || !g->is_building)
		return;
	const float dt = (float)std::min<uint32_t>(g->delta_time, 50);

	if(!HayModalEDOProAbierto()) {
		if(DC.popup == DP_DECKS || DC.popup == DP_BANLIST || DC.popup == DP_MORE) {
			DibujarDropdownsDeck(dt);
		} else if(DC.popup == DP_SAVE_AS || DC.popup == DP_RENAME) {
			const std::wstring titulo = (DC.popup == DP_SAVE_AS) ? Tr(L"Save deck as...", L"Guardar mazo como...") : Tr(L"Rename deck", L"Renombrar mazo");
			if(fPan)
				Texto(fPan, titulo, g->Resize(372, 250, 652, 278), SColor(255, 246, 238, 212), false);
			const auto rCancel = g->Resize(458, 326, 552, 356);
			const auto rOk = g->Resize(560, 326, 654, 356);
			PintarPillRect(rCancel, Tr(L"Cancel", L"Cancelar"), SColor(255, 145, 160, 190), false, false, rCancel.isPointInside(DC.mouse));
			PintarPillRect(rOk, Tr(L"Confirm", L"Confirmar"), SColor(255, 232, 184, 72), true, false, rOk.isPointInside(DC.mouse));
		} else if(DC.popup == DP_ADV_FILTER) {
			DibujarModalFiltroAvanzadoContenido();
		}
	}

	DibujarTooltipBanlist();
	DibujarTooltipImportar();

	if(DC.toast_t > 0.f && fMini) {
		DC.toast_t = std::max(0.f, DC.toast_t - dt);
		const float a = std::min(1.f, DC.toast_t / 300.f);
		const int tw = AnchoTexto(fMini, DC.toast_msg) + g->Scale(28);
		const auto sz = g->driver->getScreenSize();
		const int cx = (int)sz.Width / 2;
		const int y0 = g->ResizeY(54);
		const irr::core::recti tr(cx - tw / 2, y0, cx + tw / 2, y0 + g->Scale(28));
		if(!PanelVidrio((float)tr.UpperLeftCorner.X, (float)tr.UpperLeftCorner.Y, (float)tr.LowerRightCorner.X, (float)tr.LowerRightCorner.Y,
						SColor(210, 22, 28, 44), SColor(232, 12, 16, 28), SColor(220, 240, 196, 82), 12.f, a, 0.90f)) {
			RectV((float)tr.UpperLeftCorner.X, (float)tr.UpperLeftCorner.Y, (float)tr.LowerRightCorner.X, (float)tr.LowerRightCorner.Y,
				  SColor((irr::u32)(235 * a), 26, 32, 46), SColor((irr::u32)(240 * a), 16, 20, 30));
			Contorno((float)tr.UpperLeftCorner.X, (float)tr.UpperLeftCorner.Y, (float)tr.LowerRightCorner.X - 1, (float)tr.LowerRightCorner.Y - 1, 1,
					 SColor((irr::u32)(220 * a), 232, 184, 72));
		}
		Texto(fMini, DC.toast_msg, tr, SColor((irr::u32)(255 * a), 248, 244, 232), true);
	}
}

bool DeckEvent(const irr::SEvent& ev) {
	auto g = mainGame;
	if(!g || !g->is_building)
		return false;

	if(ev.EventType == irr::EET_MOUSE_INPUT_EVENT) {
		DC.mouse.set(ev.MouseInput.X, ev.MouseInput.Y);

		auto AplicarDragScroll = [](int my, float sy0, float th, float viewH, float& scroll, float& scrollObj, float maxScroll, float minThumb) {
			if(maxScroll <= 0.f) return;
			const float totalH = viewH + maxScroll;
			const float bh = std::max(minThumb, th * (viewH / totalH));
			const float usable = std::max(1.f, th - bh);
			const float frac = std::min(1.f, std::max(0.f, ((float)my - sy0 - bh * 0.5f) / usable));
			scroll = scrollObj = frac * maxScroll;
		};

		if(ev.MouseInput.Event == irr::EMIE_LMOUSE_LEFT_UP) {
			if(DC.dragging_grid_scroll || DC.dragging_insp_scroll || DC.dragging_pop_scroll) {
				DC.dragging_grid_scroll = false;
				DC.dragging_insp_scroll = false;
				DC.dragging_pop_scroll = false;
				return true;
			}
		}

		if(ev.MouseInput.Event == irr::EMIE_MOUSE_MOVED) {
			if(DC.dragging_grid_scroll) {
				if(!ev.MouseInput.isLeftPressed()) { DC.dragging_grid_scroll = false; }
				else {
					const auto rTr = g->Resize(1004, DK_GRID_Y0 + 2, 1014, DK_GRID_Y1 - 2);
					AplicarDragScroll(DC.mouse.Y, (float)rTr.UpperLeftCorner.Y, std::max(1.f, (float)rTr.getHeight()),
									  (float)(DK_GRID_Y1 - DK_GRID_Y0), DC.grid_scroll, DC.grid_scroll_obj, DC.grid_max_scroll, 24.f);
					return true;
				}
			}
			if(DC.dragging_insp_scroll) {
				if(!ev.MouseInput.isLeftPressed()) { DC.dragging_insp_scroll = false; }
				else {
					const float th = std::max(1.f, (float)DC.insp_track_rect.getHeight());
					AplicarDragScroll(DC.mouse.Y, (float)DC.insp_track_rect.UpperLeftCorner.Y, th, th,
									  DC.insp_scroll, DC.insp_scroll_obj, DC.insp_max_scroll, 20.f);
					return true;
				}
			}
			if(DC.dragging_pop_scroll) {
				if(!ev.MouseInput.isLeftPressed()) { DC.dragging_pop_scroll = false; }
				else {
					const auto R = RectPopupActual();
					const float th = std::max(1.f, (float)(R.getHeight() - 12));
					AplicarDragScroll(DC.mouse.Y, (float)(R.UpperLeftCorner.Y + 6), th, th,
									  DC.pop_scroll, DC.pop_scroll_obj, DC.pop_max_scroll, 24.f);
					return true;
				}
			}
		}

		if(ev.MouseInput.Event == irr::EMIE_MOUSE_WHEEL) {
			const float delta = ev.MouseInput.Wheel;
			if(DC.popup == DP_DECKS || DC.popup == DP_BANLIST) {
				DC.pop_scroll_obj = std::min(std::max(DC.pop_scroll_obj - delta * 72.f, 0.f), DC.pop_max_scroll);
				return true;
			}
			if(DC.popup != DP_NONE || HayModalEDOProAbierto())
				return false;
			if(g->Resize(10, 370, 238, 592).isPointInside(DC.mouse)) {
				const float d = std::max(-2.5f, std::min(2.5f, delta));
				const float maxStep = DC.insp_view_h > 20.f ? DC.insp_view_h * 0.45f : DC.insp_line_h * 4.f;
				const float paso = std::min(DC.insp_line_h * 2.2f, maxStep);
				DC.insp_scroll_obj = std::min(std::max(DC.insp_scroll_obj - d * paso, 0.f), DC.insp_max_scroll);
				return true;
			}
			if(g->Resize(738, 160, 1014, 630).isPointInside(DC.mouse)) {
				DC.grid_scroll_obj = std::min(std::max(DC.grid_scroll_obj - delta * (float)DK_GRID_DY * 1.4f, 0.f), DC.grid_max_scroll);
				return true;
			}
			return false;
		}

		if(ev.MouseInput.Event == irr::EMIE_LMOUSE_PRESSED_DOWN) {
			if(HayModalEDOProAbierto())
				return false;

			if(DC.popup != DP_NONE) {
				const auto R = RectPopupActual();
				if(!R.isPointInside(DC.mouse)) {
					DC.popup = DP_NONE;
					SincronizarWidgetsDeck();
					return true;
				}
				if(DC.popup == DP_DECKS || DC.popup == DP_BANLIST) {
					if(DC.pop_max_scroll > 0.f && DC.mouse.X >= R.LowerRightCorner.X - g->Scale(14)) {
						DC.dragging_pop_scroll = true;
						const float th = std::max(1.f, (float)(R.getHeight() - 12));
						AplicarDragScroll(DC.mouse.Y, (float)(R.UpperLeftCorner.Y + 6), th, th,
										  DC.pop_scroll, DC.pop_scroll_obj, DC.pop_max_scroll, 24.f);
						return true;
					}
					auto* cb = (DC.popup == DP_DECKS) ? g->cbDBDecks : g->cbDBLFList;
					if(cb) {
						const int rowH = std::max(24, g->ResizeY(26));
						const int idx = (DC.mouse.Y - (R.UpperLeftCorner.Y + 6) + (int)DC.pop_scroll) / rowH;
						if(idx >= 0 && idx < (int)cb->getItemCount()) {
							cb->setSelected(idx);
							DispararComboDeck(cb);
						}
					}
					DC.popup = DP_NONE;
					SincronizarWidgetsDeck();
					return true;
				}
				if(DC.popup == DP_MORE) {
					const int rowH = (R.getHeight() - 12) / 7;
					const int idx = (DC.mouse.Y - (R.UpperLeftCorner.Y + 6)) / rowH;
					DC.popup = DP_NONE;
					if(idx == 0) {
						DC.popup = DP_SAVE_AS;
						if(g->ebDeckname && g->cbDBDecks && g->cbDBDecks->getSelected() >= 0)
							g->ebDeckname->setText(g->cbDBDecks->getItem(g->cbDBDecks->getSelected()));
					} else if(idx == 1) {
						DC.popup = DP_RENAME;
						if(g->ebDeckname && g->cbDBDecks && g->cbDBDecks->getSelected() >= 0)
							g->ebDeckname->setText(g->cbDBDecks->getItem(g->cbDBDecks->getSelected()));
					} else if(idx == 2) {
						g->deckBuilder.TriggerButton(BUTTON_CLEAR_DECK);
						MostrarToast(Tr(L"Deck cleared", L"Mazo limpiado"));
					} else if(idx == 3) {
						g->deckBuilder.TriggerButton(BUTTON_DELETE_DECK);
					} else if(idx == 4) {
						g->deckBuilder.TriggerButton(BUTTON_DECK_YDKE_MANAGE);
					} else if(idx == 5) {
						g->deckBuilder.TriggerButton(BUTTON_HAND_TEST_SETTINGS);
					} else if(idx == 6) {
						DC.popup = DP_ADV_FILTER;
					}
					SincronizarWidgetsDeck();
					return true;
				}
				if(DC.popup == DP_SAVE_AS || DC.popup == DP_RENAME) {
					if(g->Resize(458, 326, 552, 356).isPointInside(DC.mouse)) {
						DC.popup = DP_NONE;
						SincronizarWidgetsDeck();
						return true;
					}
					if(g->Resize(560, 326, 654, 356).isPointInside(DC.mouse)) {
						const bool isSaveAs = (DC.popup == DP_SAVE_AS);
						DC.popup = DP_NONE;
						SincronizarWidgetsDeck();
						g->deckBuilder.TriggerButton(isSaveAs ? BUTTON_SAVE_DECK_AS : BUTTON_RENAME_DECK);
						MostrarToast(isSaveAs ? Tr(L"Deck saved", L"Mazo guardado") : Tr(L"Deck renamed", L"Mazo renombrado"));
						return true;
					}
					return false;
				}
				if(DC.popup == DP_ADV_FILTER) {
					for(const auto& c : DC.adv_chips) {
						if(!c.rect.isPointInside(DC.mouse))
							continue;
						if(c.kind == 0) {
							g->cbCardType->setSelected((irr::s32)c.val);
							g->ReloadCBCardType2();
							g->cbCardType2->setSelected(0);
							g->cbAttribute->setSelected(0);
							HabilitarControlesMonstruo(c.val == 1);
							g->deckBuilder.StartFilter(true);
						} else if(c.kind == 1) {
							const int curCat = g->cbCardType ? g->cbCardType->getSelected() : 0;
							const int targetCat = (curCat == 2 || curCat == 3) ? curCat : 1;
							if(curCat != targetCat) {
								g->cbCardType->setSelected(targetCat);
								g->ReloadCBCardType2();
								HabilitarControlesMonstruo(targetCat == 1);
							}
							const uint32_t actual = g->cbCardType2->getItemData(g->cbCardType2->getSelected());
							if(actual == c.val && c.val != 0)
								g->cbCardType2->setSelected(0);
							else
								SeleccionarComboPorData(g->cbCardType2, c.val);
							g->deckBuilder.StartFilter(true);
						} else if(c.kind == 2) {
							if(g->cbCardType->getSelected() != 1) {
								g->cbCardType->setSelected(1);
								g->ReloadCBCardType2();
								HabilitarControlesMonstruo(true);
							}
							const uint32_t actual = g->cbAttribute->getItemData(g->cbAttribute->getSelected());
							if(actual == c.val && c.val != 0)
								g->cbAttribute->setSelected(0);
							else
								SeleccionarComboPorData(g->cbAttribute, c.val);
							g->deckBuilder.StartFilter(true);
						} else if(c.kind == 3) {
							if(g->cbCardType->getSelected() != 1 && c.val != 0) {
								g->cbCardType->setSelected(1);
								g->ReloadCBCardType2();
								HabilitarControlesMonstruo(true);
							}
							if(g->ebStar) {
								const std::wstring s = (c.val == 0) ? L"" : std::to_wstring(c.val);
								const std::wstring cur = g->ebStar->getText();
								g->ebStar->setText(cur == s ? L"" : s.c_str());
							}
							g->deckBuilder.StartFilter(true);
						} else if(c.kind == 4) {
							SeleccionarComboPorData(g->cbLimit, c.val);
							g->deckBuilder.StartFilter(true);
						} else if(c.kind == 5) {
							if(c.val == 1) {
								g->deckBuilder.TriggerButton(BUTTON_CLEAR_FILTER);
								MostrarToast(Tr(L"Filters reset", L"Filtros limpiados"));
							} else if(c.val == 2) {
								DC.popup = DP_NONE;
								SincronizarWidgetsDeck();
							} else if(c.val == 3) {
								g->deckBuilder.TriggerButton(BUTTON_EFFECT_FILTER);
							} else if(c.val == 4) {
								g->deckBuilder.TriggerButton(BUTTON_MARKS_FILTER);
							} else if(c.val == 5 && g->chkAnime) {
								g->chkAnime->setChecked(!g->chkAnime->isChecked());
								int prevLim = g->cbLimit->getSelected();
								g->ReloadCBLimit();
								if(prevLim < 8) g->cbLimit->setSelected(prevLim);
								g->deckBuilder.StartFilter(true);
							}
						}
						return true;
					}
					return false; // deja pasar clics a ebAttack / ebDefense / ebScale
				}
			}

			// Scrollbar arrastrable del catalogo derecho
			if(DC.grid_max_scroll > 0.f && g->Resize(1004, DK_GRID_Y0 + 2, 1014, DK_GRID_Y1 - 2).isPointInside(DC.mouse)) {
				DC.dragging_grid_scroll = true;
				const auto rTr = g->Resize(1004, DK_GRID_Y0 + 2, 1014, DK_GRID_Y1 - 2);
				AplicarDragScroll(DC.mouse.Y, (float)rTr.UpperLeftCorner.Y, std::max(1.f, (float)rTr.getHeight()),
								  (float)(DK_GRID_Y1 - DK_GRID_Y0), DC.grid_scroll, DC.grid_scroll_obj, DC.grid_max_scroll, 24.f);
				return true;
			}
			// Scrollbar arrastrable del texto del inspector izquierdo
			if(DC.insp_max_scroll > 0.f && DC.insp_track_rect.isPointInside(DC.mouse)) {
				DC.dragging_insp_scroll = true;
				const float th = std::max(1.f, (float)DC.insp_track_rect.getHeight());
				AplicarDragScroll(DC.mouse.Y, (float)DC.insp_track_rect.UpperLeftCorner.Y, th, th,
								  DC.insp_scroll, DC.insp_scroll_obj, DC.insp_max_scroll, 20.f);
				return true;
			}

			for(const auto& b : DC.botones) {
				if(!b.rect.isPointInside(DC.mouse))
					continue;
				if(b.kind == 0) {
					if(b.id == 1) { SonidoUltra("ui_cancel", 55.f); g->deckBuilder.Terminate(); return true; }
					if(b.id == 2) { SonidoUltra("action_select", 45.f); DC.popup = DP_DECKS; DC.pop_scroll = DC.pop_scroll_obj = 0.f; SincronizarWidgetsDeck(); return true; }
					if(b.id == 3) { SonidoUltra("action_select", 45.f); DC.popup = DP_BANLIST; DC.pop_scroll = DC.pop_scroll_obj = 0.f; SincronizarWidgetsDeck(); return true; }
					if(b.id == 4) { SonidoUltra("card_remove", 55.f); g->deckBuilder.TriggerButton(BUTTON_SORT_DECK); return true; }
					if(b.id == 5) { SonidoUltra("card_remove", 55.f); g->deckBuilder.TriggerButton(BUTTON_SHUFFLE_DECK); return true; }
					if(b.id == 6) { SonidoUltra("action_select", 45.f); g->deckBuilder.TriggerButton(BUTTON_HAND_TEST); return true; }
					if(b.id == 11) { SonidoUltra("action_select", 45.f); ImportarMazosDesdeArchivos(); return true; }
					if(b.id == 7) { SonidoUltra("ui_confirm", 70.f); g->deckBuilder.TriggerButton(BUTTON_SAVE_DECK); MostrarToast(Tr(L"Deck saved", L"Mazo guardado")); return true; }
					if(b.id == 8) { SonidoUltra("action_select", 45.f); DC.popup = DP_MORE; SincronizarWidgetsDeck(); return true; }
					if(b.id == 9) { SonidoUltra("card_remove", 55.f); g->deckBuilder.TriggerButton(BUTTON_SIDE_RELOAD); return true; }
					if(b.id == 10) { SonidoUltra("ui_confirm", 70.f); g->deckBuilder.TriggerButton(BUTTON_SIDE_OK); return true; }
				} else if(b.kind == 1) {
					SonidoUltra("action_select", 45.f);
					const int cat = (int)b.id;
					g->cbCardType->setSelected(cat);
					g->ReloadCBCardType2();
					g->cbCardType2->setSelected(0);
					g->cbAttribute->setSelected(0);
					HabilitarControlesMonstruo(cat == 1);
					g->deckBuilder.StartFilter(true);
					return true;
				} else if(b.kind == 2) {
					SonidoUltra("action_select", 45.f);
					const int curCat = g->cbCardType ? g->cbCardType->getSelected() : 0;
					const int targetCat = (curCat == 2 || curCat == 3) ? curCat : 1;
					if(curCat != targetCat) {
						g->cbCardType->setSelected(targetCat);
						g->ReloadCBCardType2();
						HabilitarControlesMonstruo(targetCat == 1);
					}
					const uint32_t actual = g->cbCardType2->getItemData(g->cbCardType2->getSelected());
					if(actual == b.id && b.id != 0)
						g->cbCardType2->setSelected(0);
					else
						SeleccionarComboPorData(g->cbCardType2, b.id);
					g->deckBuilder.StartFilter(true);
					return true;
				} else if(b.kind == 3) {
					if(g->showingcard && g->deckBuilder.QuickAddCard(g->showingcard, b.id == 2))
						MostrarToast(b.id == 2 ? Tr(L"Added to Side Deck", L"Añadida al Side Deck") : Tr(L"Added to Deck", L"Añadida al Mazo"));
					return true;
				} else if(b.kind == 4) {
					SonidoUltra(b.id == 1 ? "ui_cancel" : "action_select", 45.f);
					if(b.id == 1) {
						if(g->ebCardName) g->ebCardName->setText(L"");
						g->deckBuilder.StartFilter(true);
					} else if(b.id == 2 && g->cbSortType) {
						const int next = (g->cbSortType->getSelected() + 1) % std::max<int>(1, (int)g->cbSortType->getItemCount());
						g->cbSortType->setSelected(next);
						DispararComboDeck(g->cbSortType);
					} else if(b.id == 3) {
						DC.popup = (DC.popup == DP_ADV_FILTER) ? DP_NONE : DP_ADV_FILTER;
						SincronizarWidgetsDeck();
					}
					return true;
				}
			}
		}
	}
	return false;
}

} // namespace fino
} // namespace ygo
